#include "game/OverlayImporter.h"

#include "game/MtfBridge.h"
#include "game/Papyrus.h"
#include "io/UiSettings.h"
#include "render/DdsCache.h"

#include <thread>

namespace mtfui::game {
    namespace {
        constexpr const char* kBaseScript = "RaceMenuBase";

        // Loose or from a BSA, like the game itself loads it.
        std::string ReadScript(const std::string& name) {
            RE::BSResourceNiBinaryStream stream(("scripts\\" + name + ".pex").c_str());
            if (!stream.good() || !stream.stream) {
                return {};
            }
            std::string bytes(stream.stream->totalSize, '\0');
            if (!stream.read(bytes.data(), static_cast<std::uint32_t>(bytes.size()))) {
                return {};
            }
            return bytes;
        }
    }

    OverlayImporter& OverlayImporter::Get() {
        // Never destroyed: a scan may still be running when the game exits.
        static auto* instance = new OverlayImporter();
        return *instance;
    }

    OverlayImporter::View OverlayImporter::Progress() const {
        std::scoped_lock lock(mutex_);
        return view_;
    }

    std::vector<model::PaintSource> OverlayImporter::Results() const {
        std::scoped_lock lock(mutex_);
        return results_;
    }

    void OverlayImporter::Finish(Status status, std::vector<model::PaintSource> results) {
        std::scoped_lock lock(mutex_);
        view_.status = status;
        ++view_.scan;
        results_ = std::move(results);
    }

    void OverlayImporter::Scan() {
        {
            std::scoped_lock lock(mutex_);
            if (view_.status == Status::Scanning) {
                return;
            }
            view_.status = Status::Scanning;
            view_.checked = view_.total = 0;
        }
        MtfBridge::RunOnGame([this] {
            std::thread([this, loaders = FindLoaders()]() mutable {
                try {
                    Read(std::move(loaders));
                } catch (const std::exception& e) {
                    logger::error("Overlay scan failed: {}", e.what());
                    Finish(Status::Failed);
                }
            }).detach();
        });
    }

    std::vector<OverlayImporter::Loader> OverlayImporter::FindLoaders() {
        std::vector<Loader> out;
        auto* vm = VM();
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!vm || !data) {
            return out;
        }
        {
            RE::BSSpinLockGuard lock(vm->typeInfoLock);
            for (const auto& [name, type] : vm->objectTypeMap) {
                for (const RE::BSScript::ObjectTypeInfo* t = type ? type->GetParent() : nullptr; t; t = t->GetParent()) {
                    if (_stricmp(t->GetName(), kBaseScript) == 0) {
                        out.push_back({ name.c_str(), {} });
                        break;
                    }
                }
            }
        }
        // The plugin name reads better than the script's, and stays the same when a mod renames or splits its scripts.
        std::size_t unnamed = out.size();
        for (auto* quest : data->GetFormArray<RE::TESQuest>()) {
            if (unnamed == 0) {
                break;
            }
            const auto handle = HandleFor(quest);
            const auto* file = quest ? quest->GetFile(0) : nullptr;
            if (handle == 0 || !file) {
                continue;
            }
            for (auto& l : out) {
                RE::BSTSmartPointer<RE::BSScript::Object> object;
                if (l.plugin.empty() && vm->FindBoundObject(handle, l.script.c_str(), object) && object) {
                    const std::string_view name = file->GetFilename();
                    l.plugin = name.substr(0, name.find_last_of('.'));
                    --unnamed;
                }
            }
        }
        std::sort(out.begin(), out.end(), [](const Loader& a, const Loader& b) { return io::ToLower(a.script) < io::ToLower(b.script); });
        return out;
    }

    void OverlayImporter::Read(std::vector<Loader> loaders) {
        std::map<std::string, model::PaintSource> byMod;  // lowercase name; a mod with several loaders gets one entry
        for (const auto& l : loaders) {
            const auto scan = model::ScanPaintScript(ReadScript(l.script));
            if (!scan) {
                logger::warn("Overlay scan: could not read {}.pex", l.script);
                continue;
            }
            if (scan->paints.empty() && scan->unresolved == 0) {
                continue;  // sliders only
            }
            logger::info("Overlay scan: {} ({}) lists {} overlays, {} unresolved", l.script, l.plugin.empty() ? "no quest" : l.plugin, scan->paints.size(),
                scan->unresolved);
            const auto& name = l.plugin.empty() ? l.script : l.plugin;
            auto& mod = byMod[io::ToLower(name)];
            mod.name = name;
            mod.unresolved += scan->unresolved;
            mod.paints.insert(mod.paints.end(), scan->paints.begin(), scan->paints.end());
        }

        int total = 0;
        for (const auto& [_, mod] : byMod) {
            total += static_cast<int>(mod.paints.size());
        }
        {
            std::scoped_lock lock(mutex_);
            view_.total = total;
        }

        std::map<std::string, render::OverlayCheck> checks;  // male and female lists often share textures
        std::vector<model::PaintSource> results;
        for (auto& [_, mod] : byMod) {
            std::erase_if(mod.paints, [&](const model::Paint& p) {
                const auto key = io::ToLower(p.texture);
                auto it = checks.find(key);
                if (it == checks.end()) {
                    it = checks.emplace(key, render::CheckOverlay(p.texture)).first;
                }
                {
                    std::scoped_lock lock(mutex_);
                    ++view_.checked;
                }
                mod.missing += it->second == render::OverlayCheck::Missing;
                mod.opaque += it->second == render::OverlayCheck::Opaque;
                return it->second != render::OverlayCheck::Good;
            });
            logger::info("Overlay scan: {} has {} usable overlays, {} missing, {} without transparency", mod.name, mod.paints.size(), mod.missing, mod.opaque);
            results.push_back(std::move(mod));
        }
        Finish(Status::Done, std::move(results));
    }
}
