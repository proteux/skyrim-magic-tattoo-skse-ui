#include "model/OverlayImport.h"

#include "io/UiSettings.h"
#include "model/Catalogs.h"

#include <algorithm>
#include <map>
#include <set>
#include <stdexcept>

namespace mtfui::model {
    namespace {
        // Compiled Skyrim scripts are big-endian.
        class Reader {
        public:
            explicit Reader(std::string_view data) : data_(data) {}

            std::uint64_t Int(int bytes) {
                std::uint64_t v = 0;
                for (const unsigned char c : Bytes(static_cast<std::size_t>(bytes))) {
                    v = (v << 8) | c;
                }
                return v;
            }
            std::uint8_t U8() { return static_cast<std::uint8_t>(Int(1)); }
            std::uint16_t U16() { return static_cast<std::uint16_t>(Int(2)); }
            std::uint32_t U32() { return static_cast<std::uint32_t>(Int(4)); }
            std::string Text() { return std::string(Bytes(U16())); }
            std::string_view Bytes(std::size_t n) {
                if (n > data_.size() - at_) {
                    throw std::runtime_error("script ends early");
                }
                const auto out = data_.substr(at_, n);
                at_ += n;
                return out;
            }

        private:
            std::string_view data_;
            std::size_t at_ = 0;
        };

        struct Value {
            enum class Kind { Other, Identifier, String, Int } kind = Kind::Other;
            std::string text;
            std::uint32_t number = 0;
        };

        using Strings = std::map<std::string, std::string>;  // variable, lowercase -> text known at this point

        struct Op {
            int args;
            int dest;  // argument that receives the result, or -1
            bool variadic = false;
        };

        constexpr int kAssign = 0x0D, kCast = 0x0E, kCallMethod = 0x17, kCallParent = 0x18, kStrCat = 0x1B;

        Op OpInfo(int code) {
            switch (code) {
                case 0x00: return { 0, -1 };  // nop
                case 0x0A: case 0x0B: case 0x0C: case kAssign: case kCast: return { 2, 0 };  // not, negate, assign, cast
                case 0x14: return { 1, -1 };  // jump
                case 0x15: case 0x16: return { 2, -1 };  // jump if true / false
                case kCallMethod: return { 3, 2, true };
                case kCallParent: return { 2, 1, true };
                case 0x19: return { 3, 2, true };  // static call
                case 0x1A: return { 1, -1 };  // return
                case 0x1C: return { 3, 2 };  // property get
                case 0x1D: return { 3, -1 };  // property set
                case 0x1E: case 0x1F: return { 2, 0 };  // array create, length
                case 0x21: return { 3, -1 };  // array element set
                case 0x22: case 0x23: return { 4, 1 };  // array find, reverse find
                default:
                    if (code <= 0x20) {  // arithmetic, comparisons, string join, array element get
                        return { 3, 0 };
                    }
                    throw std::runtime_error("unknown instruction");
            }
        }

        const char* PaintArea(const std::string& function) {
            // The Ex versions take more texture slots after the first; only the first is the visible design.
            static const std::map<std::string, const char*> kAreas = { { "addbodypaint", "Body" }, { "addbodypaintex", "Body" },
                { "addhandpaint", "Hands" }, { "addhandpaintex", "Hands" }, { "addfeetpaint", "Feet" }, { "addfeetpaintex", "Feet" },
                { "addfacepaint", "Face" }, { "addfacepaintex", "Face" } };
            const auto it = kAreas.find(io::ToLower(function));
            return it == kAreas.end() ? nullptr : it->second;
        }

        class PexScanner {
        public:
            explicit PexScanner(std::string_view data) : in_(data) {}

            PaintScan Run() {
                if (in_.U32() != 0xFA57C0DE) {
                    throw std::runtime_error("not a Skyrim script");
                }
                in_.Bytes(2 + 2 + 8);  // version, game, compile time
                for (int i = 0; i < 3; ++i) {
                    in_.Text();  // source, user, machine
                }
                names_.resize(in_.U16());
                for (auto& n : names_) {
                    n = in_.Text();
                }
                if (in_.U8() != 0) {  // debug info
                    in_.Bytes(8);
                    for (int n = in_.U16(); n > 0; --n) {
                        in_.Bytes(2 + 2 + 2 + 1);
                        in_.Bytes(std::size_t{ in_.U16() } * 2);
                    }
                }
                in_.Bytes(std::size_t{ in_.U16() } * 3);  // user flags
                for (int n = in_.U16(); n > 0; --n) {
                    Object();
                }
                return std::move(out_);
            }

        private:
            const std::string& Name() {
                const auto i = in_.U16();
                if (i >= names_.size()) {
                    throw std::runtime_error("bad string index");
                }
                return names_[i];
            }

            Value Data() {
                Value v;
                switch (in_.U8()) {
                    case 0: break;
                    case 1: v = { Value::Kind::Identifier, io::ToLower(Name()) }; break;
                    case 2: v = { Value::Kind::String, Name() }; break;
                    case 3: v = { Value::Kind::Int, {}, in_.U32() }; break;
                    case 4: in_.Bytes(4); break;
                    case 5: in_.Bytes(1); break;
                    default: throw std::runtime_error("unknown value type");
                }
                return v;
            }

            void Object() {
                in_.Bytes(2 + 4 + 2 + 2 + 4 + 2);  // name, size, parent, doc, flags, auto state
                members_.clear();
                for (int n = in_.U16(); n > 0; --n) {
                    const auto name = io::ToLower(Name());
                    in_.Bytes(2 + 4);
                    if (auto v = Data(); v.kind == Value::Kind::String) {
                        members_[name] = std::move(v.text);
                    }
                }
                for (int n = in_.U16(); n > 0; --n) {
                    in_.Bytes(2 + 2 + 2 + 4);
                    const int flags = in_.U8();
                    if (flags & 4) {
                        in_.Bytes(2);  // auto property: the variable behind it
                        continue;
                    }
                    if (flags & 1) {
                        Function();
                    }
                    if (flags & 2) {
                        Function();
                    }
                }
                for (int states = in_.U16(); states > 0; --states) {
                    in_.Bytes(2);
                    for (int n = in_.U16(); n > 0; --n) {
                        in_.Bytes(2);
                        Function();
                    }
                }
            }

            // Follows string variables straight down the function, which covers loaders that build a path from a folder
            // and a file name. Anything that depends on a loop or a call counts as unresolved.
            void Function() {
                in_.Bytes(2 + 2 + 4 + 1);
                Strings vars = members_;
                for (int lists = 0; lists < 2; ++lists) {  // parameters, then locals; either can hide a member
                    for (int n = in_.U16(); n > 0; --n) {
                        vars.erase(io::ToLower(Name()));
                        in_.Bytes(2);
                    }
                }
                const auto known = [&](const Value& v) -> std::optional<std::string> {
                    if (v.kind == Value::Kind::String) {
                        return v.text;
                    }
                    const auto it = v.kind == Value::Kind::Identifier ? vars.find(v.text) : vars.end();
                    return it == vars.end() ? std::nullopt : std::optional(it->second);
                };
                for (int n = in_.U16(); n > 0; --n) {
                    const int code = in_.U8();
                    const auto op = OpInfo(code);
                    std::vector<Value> args;
                    for (int i = 0; i < op.args; ++i) {
                        args.push_back(Data());
                    }
                    std::vector<Value> call;
                    if (op.variadic) {
                        const auto count = Data();
                        if (count.kind != Value::Kind::Int) {
                            throw std::runtime_error("bad argument count");
                        }
                        for (std::uint32_t i = 0; i < count.number; ++i) {
                            call.push_back(Data());
                        }
                    }
                    if ((code == kCallMethod || code == kCallParent) && call.size() >= 2) {
                        if (const char* area = PaintArea(args[0].text)) {
                            AddPaint(area, known(call[0]), known(call[1]));
                        }
                    }
                    if (op.dest < 0 || args[op.dest].kind != Value::Kind::Identifier) {
                        continue;
                    }
                    std::optional<std::string> result;
                    if (code == kAssign || code == kCast) {
                        result = known(args[1]);
                    } else if (code == kStrCat) {
                        const auto a = known(args[1]), b = known(args[2]);
                        if (a && b) {
                            result = *a + *b;
                        }
                    }
                    if (result) {
                        vars[args[op.dest].text] = std::move(*result);
                    } else {
                        vars.erase(args[op.dest].text);
                    }
                }
            }

            void AddPaint(const char* area, const std::optional<std::string>& name, const std::optional<std::string>& texture) {
                if (!texture) {
                    ++out_.unresolved;
                } else if (!texture->empty()) {  // some loaders add textureless lines as headings
                    out_.paints.push_back({ area, name.value_or(""), OverlayTexture(*texture) });
                }
            }

            Reader in_;
            std::vector<std::string> names_;
            Strings members_;
            PaintScan out_;
        };

        bool ValidUtf8(const std::string& s) {
            try {
                (void)nlohmann::json(s).dump();
                return true;
            } catch (const nlohmann::json::exception&) {
                return false;
            }
        }

        std::string Stem(const std::string& texture) {
            const auto file = texture.substr(texture.find_last_of('\\') + 1);
            return file.substr(0, file.find_last_of('.'));
        }

        std::string Slug(const std::string& s) {
            std::string out;
            for (const char c : io::ToLower(s)) {
                if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
                    out += c;
                } else if (!out.empty() && out.back() != '-') {
                    out += '-';
                }
            }
            while (!out.empty() && out.back() == '-') {
                out.pop_back();
            }
            return out;
        }

        // A RaceMenu name can be a "$KEY" for its own translation file, or text in an old code page. The file name does then.
        std::string Label(const Paint& p) {
            const auto first = p.name.find_first_not_of(" \t");
            if (first == std::string::npos || p.name[first] == '$' || !ValidUtf8(p.name)) {
                return Stem(p.texture);
            }
            return p.name.substr(first, p.name.find_last_not_of(" \t") - first + 1);
        }

        std::string TextureKey(const std::string& path) { return io::ToLower(OverlayTexture(path)); }
    }

    std::string OverlayTexture(std::string path) {
        std::replace(path.begin(), path.end(), '/', '\\');
        // Also collapses doubled separators, which the game accepts.
        path.erase(std::unique(path.begin(), path.end(), [](char a, char b) { return a == '\\' && b == '\\'; }), path.end());
        for (const std::string_view prefix : { "\\", "data\\", "textures\\" }) {
            if (io::ToLower(path.substr(0, prefix.size())) == prefix) {
                path.erase(0, prefix.size());
            }
        }
        return path;
    }

    std::optional<PaintScan> ScanPaintScript(std::string_view pex) {
        try {
            return PexScanner(pex).Run();
        } catch (const std::runtime_error&) {
            return std::nullopt;
        }
    }

    std::vector<ImportPack> PlanImport(const std::vector<PaintSource>& sources, const std::vector<VisualPack>& installed) {
        std::set<std::string> have;
        for (const auto& p : installed) {
            for (const auto& e : p.entries) {
                for (const auto& t : e.textures) {
                    have.insert(p.area + "|" + TextureKey(t));
                }
            }
        }
        std::vector<ImportPack> out;
        for (const auto& s : sources) {
            std::string shown = ValidUtf8(s.name) ? s.name : Slug(s.name);
            std::replace(shown.begin(), shown.end(), '_', ' ');
            for (const char* area : { "Body", "Face", "Hands", "Feet" }) {
                ImportPack pack;
                pack.area = area;
                pack.packId = "mtf.import-" + Slug(s.name) + "-" + io::ToLower(area);
                pack.label = shown + " (" + area + ")";
                pack.exists = std::any_of(installed.begin(), installed.end(), [&](const VisualPack& p) { return IEquals(p.packId, pack.packId); });
                std::set<std::string> seen;
                for (const auto& p : s.paints) {
                    if (p.area != area || !ValidUtf8(p.texture)) {
                        continue;
                    }
                    const auto key = TextureKey(p.texture);
                    if (!seen.insert(key).second) {
                        continue;
                    }
                    if (have.contains(pack.area + "|" + key)) {
                        ++pack.covered;
                    } else {
                        pack.fresh.push_back(p);
                    }
                }
                if (!pack.fresh.empty() || pack.covered > 0) {
                    out.push_back(std::move(pack));
                }
            }
        }
        return out;
    }

    std::optional<nlohmann::json> BuildImportPack(const ImportPack& pack, const nlohmann::json& existing) {
        nlohmann::json j = existing;
        if (j.is_null()) {
            j = { { "schemaVersion", 3 }, { "packId", pack.packId }, { "label", pack.label }, { "area", pack.area }, { "entries", nlohmann::json::array() } };
        }
        if (!j.is_object() || !j.contains("entries") || !j["entries"].is_array()) {
            return std::nullopt;
        }
        auto& entries = j["entries"];
        std::set<std::string> ids;
        for (const auto& e : entries) {
            if (const auto id = e.is_object() ? e.find("id") : e.end(); e.is_object() && id != e.end() && id->is_string()) {
                ids.insert(io::ToLower(id->get<std::string>()));
            }
        }
        for (const auto& p : pack.fresh) {
            const auto label = Label(p);
            std::string base = Slug(label);
            if (base.empty()) {
                base = Slug(Stem(p.texture));
            }
            if (base.empty()) {
                base = "design";
            }
            std::string id = base;
            for (int n = 2; !ids.insert(id).second; ++n) {
                id = base + "-" + std::to_string(n);
            }
            entries.push_back({ { "id", id }, { "label", label }, { "layers", nlohmann::json::array({ { { "texture", p.texture } } }) } });
        }
        return j;
    }
}
