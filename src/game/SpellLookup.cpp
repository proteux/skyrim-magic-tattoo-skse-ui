#include "game/SpellLookup.h"

#include "game/MtfBridge.h"
#include "game/SpellbookForms.h"
#include "io/UiSettings.h"
#include "model/PluginCatalog.h"

namespace mtfui::game {
    namespace {
        int SchoolOf(RE::ActorValue skill) {
            switch (skill) {
                case RE::ActorValue::kAlteration: return 0;
                case RE::ActorValue::kConjuration: return 1;
                case RE::ActorValue::kDestruction: return 2;
                case RE::ActorValue::kIllusion: return 3;
                case RE::ActorValue::kRestoration: return 4;
                default: return -1;
            }
        }

        int LevelOf(std::int32_t minimumSkill) {
            return minimumSkill < 25 ? 0 : minimumSkill < 50 ? 1 : minimumSkill < 75 ? 2 : minimumSkill < 100 ? 3 : 4;
        }

        SpellCaveat CaveatOf(const RE::EffectSetting& effect) {
            using A = RE::EffectSetting::Archetype;
            if (effect.data.primaryAV == RE::ActorValue::kWardPower) {
                return SpellCaveat::Ward;
            }
            switch (effect.GetArchetype()) {
                // Cloaks count as helpful and land on the wearer's side via Cast an aura — not awkward.
                case A::kSummonCreature:
                case A::kBoundWeapon:
                case A::kCommandSummoned: return SpellCaveat::Summon;
                case A::kReanimate: return SpellCaveat::Corpse;
                case A::kTelekinesis:
                case A::kLight:
                case A::kGuide:
                case A::kOpen:
                case A::kSpawnHazard: return SpellCaveat::CasterOnly;
                default: return SpellCaveat::None;
            }
        }

        // "skyrim.esm|4045" for "Skyrim.esm|0x012FCD", so case and leading zeros don't matter. Empty when the value
        // isn't a plugin and a hex FormID.
        std::string Normalize(std::string_view value) {
            const auto bar = value.find('|');
            if (bar == std::string_view::npos || bar == 0) {
                return {};
            }
            auto trim = [](std::string_view s) {
                while (!s.empty() && s.front() == ' ') {
                    s.remove_prefix(1);
                }
                while (!s.empty() && s.back() == ' ') {
                    s.remove_suffix(1);
                }
                return s;
            };
            const auto plugin = trim(value.substr(0, bar));
            auto id = trim(value.substr(bar + 1));
            if (id.size() > 2 && id[0] == '0' && (id[1] == 'x' || id[1] == 'X')) {
                id.remove_prefix(2);
            }
            if (plugin.empty() || id.empty() || id.size() > 8) {
                return {};
            }
            std::uint32_t n = 0;
            for (const char c : id) {
                int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
                if (d < 0) {
                    return {};
                }
                n = n * 16 + static_cast<std::uint32_t>(d);
            }
            return io::ToLower(std::string(plugin)) + "|" + std::to_string(n);
        }

        // Nothing for abilities, powers, nameless spells and the like. Game thread.
        std::optional<SpellEntry> EntryOf(RE::SpellItem* spell) {
            if (!spell || spell->GetSpellType() != RE::MagicSystem::SpellType::kSpell || spell->effects.empty()) {
                return std::nullopt;
            }
            const char* name = spell->GetFullName();
            auto* file = spell->GetFile(0);
            if (!name || !*name || !file) {
                return std::nullopt;
            }
            SpellEntry e;
            e.name = name;
            e.plugin = std::string(file->GetFilename());
            e.formId = spell->GetFormID();
            const auto local = file->IsLight() ? e.formId & 0xFFF : e.formId & 0xFFFFFF;
            e.value = std::format("{}|0x{:06X}", e.plugin, local);
            if (_stricmp(e.plugin.c_str(), kSpellbookPlugin) == 0) {
                // The decay timers are internal, and share their names with the spells that start them.
                if (local >= SpellbookDecaySpell(0) && local < SpellbookDecaySpell(model::kSpellbookSlots)) {
                    return std::nullopt;
                }
                // These put presets on, so a tier casting one can end up keeping its own preset on.
                e.caveat = SpellCaveat::Spellbook;
            }
            e.concentration = spell->GetCastingType() == RE::MagicSystem::CastingType::kConcentration;
            e.delivery = static_cast<int>(spell->GetDelivery());
            e.cost = static_cast<int>(std::lround(spell->CalculateMagickaCost(nullptr)));
            if (auto* costliest = spell->GetCostliestEffectItem(); costliest && costliest->baseEffect) {
                const auto& base = *costliest->baseEffect;
                e.school = SchoolOf(base.data.associatedSkill);
                e.level = e.school < 0 ? -1 : LevelOf(base.GetMinimumSkillLevel());
                e.harmful = base.IsHostile();
            }
            for (auto* effect : spell->effects) {
                if (!effect || !effect->baseEffect) {
                    continue;
                }
                const auto& base = *effect->baseEffect;
                if (e.caveat == SpellCaveat::None) {
                    e.caveat = CaveatOf(base);
                }
                const char* effectName = base.GetFullName();
                if (!effectName || !*effectName) {
                    continue;
                }
                using F = RE::EffectSetting::EffectSettingData::Flag;
                SpellEffectInfo info;
                info.name = effectName;
                info.magnitude = base.data.flags.any(F::kNoMagnitude) ? 0.0f : effect->effectItem.magnitude;
                info.area = base.data.flags.any(F::kNoArea) ? 0 : effect->effectItem.area;
                info.duration = base.data.flags.any(F::kNoDuration) ? 0 : effect->effectItem.duration;
                if (info.duration > e.duration) {
                    e.duration = info.duration;
                }
                e.effects.push_back(std::move(info));
            }
            return e;
        }
    }

    SpellLookup& SpellLookup::Get() {
        static SpellLookup instance;
        return instance;
    }

    void SpellLookup::OnDataLoaded() {
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data) {
            return;
        }
        spells_.clear();
        for (auto* spell : data->GetFormArray<RE::SpellItem>()) {
            if (auto e = EntryOf(spell)) {
                spells_.push_back(std::move(*e));
            }
        }
        Index();
        ready_ = true;
        logger::info("Spell picker: {} spells", spells_.size());

        model::SetLookupResolver([this](std::string_view kind, std::string_view value) {
            model::LookupResult r;
            if (kind != "spell" || !ready_) {
                return r;
            }
            if (const auto* e = Find(value)) {
                r.state = model::LookupState::Found;
                r.name = e->name;
            } else if (!Normalize(value).empty()) {
                r.state = model::LookupState::Missing;
            }
            return r;
        });
    }

    void SpellLookup::Index() {
        std::ranges::stable_sort(spells_, [](const SpellEntry& a, const SpellEntry& b) { return _stricmp(a.name.c_str(), b.name.c_str()) < 0; });
        byValue_.clear();
        for (std::size_t i = 0; i < spells_.size(); ++i) {
            byValue_.emplace(Normalize(spells_[i].value), i);
        }
    }

    void SpellLookup::RefreshSpellbook() {
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data || !ready_) {
            return;
        }
        std::vector<SpellEntry> fresh;
        for (auto* spell : data->GetFormArray<RE::SpellItem>()) {
            if (auto e = EntryOf(spell); e && e->caveat == SpellCaveat::Spellbook) {
                fresh.push_back(std::move(*e));
            }
        }
        MtfBridge::PostToUi([this, fresh = std::move(fresh)] {
            std::erase_if(spells_, [](const SpellEntry& e) { return e.caveat == SpellCaveat::Spellbook; });
            spells_.insert(spells_.end(), fresh.begin(), fresh.end());
            Index();
        });
    }

    // A typed name, without a plugin, is matched as Papyrus matches it: the first spell with that name.
    const SpellEntry* SpellLookup::Find(std::string_view value) const {
        if (const auto key = Normalize(value); !key.empty()) {
            const auto it = byValue_.find(key);
            return it == byValue_.end() ? nullptr : &spells_[it->second];
        }
        for (const auto& e : spells_) {
            if (e.name.size() == value.size() && _strnicmp(e.name.c_str(), value.data(), value.size()) == 0) {
                return &e;
            }
        }
        return nullptr;
    }

    void SpellLookup::ReadKnown(std::function<void(std::unordered_set<RE::FormID>)> done) const {
        if (!done) {
            return;
        }
        // Copied here, since RefreshSpellbook can replace entries on the UI thread while the game thread reads.
        std::vector<RE::FormID> ids;
        ids.reserve(spells_.size());
        for (const auto& e : spells_) {
            ids.push_back(e.formId);
        }
        MtfBridge::RunOnGame([ids = std::move(ids), session = MtfBridge::Session(), done = std::move(done)] {
            std::unordered_set<RE::FormID> known;
            if (auto* player = RE::PlayerCharacter::GetSingleton()) {
                for (const auto id : ids) {
                    if (auto* spell = RE::TESForm::LookupByID<RE::SpellItem>(id); spell && player->HasSpell(spell)) {
                        known.insert(id);
                    }
                }
            }
            MtfBridge::PostToUi([session, done, known = std::move(known)] {
                if (session == MtfBridge::Session()) {
                    done(known);
                }
            });
        });
    }
}
