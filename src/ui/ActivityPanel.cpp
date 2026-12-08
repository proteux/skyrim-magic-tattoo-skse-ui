#include "ui/App.h"
#include "ui/Tabs.h"
#include "ui/Widgets.h"

#include "game/MtfBridge.h"
#include "model/Describe.h"
#include "model/Gradient.h"

namespace mtfui::ui {
    using namespace ImGuiMCP;

    namespace {
        const char* WinReasonText(App::DebugWinKind reason) {
            switch (reason) {
                case App::DebugWinKind::Conditions: return T("$MTFUI_Activity_ReasonConditions");
                case App::DebugWinKind::Persist: return T("$MTFUI_Activity_ReasonPersist");
                case App::DebugWinKind::PersistLocked: return T("$MTFUI_Activity_ReasonPersistLocked");
                case App::DebugWinKind::Default: return T("$MTFUI_Activity_ReasonDefault");
                default: return T("$MTFUI_Activity_ReasonUnknown");
            }
        }

        const char* CondStatusText(App::DebugCondStatus status) {
            switch (status) {
                case App::DebugCondStatus::Pass: return T("$MTFUI_Activity_Pass");
                case App::DebugCondStatus::Missing: return T("$MTFUI_Activity_Missing");
                case App::DebugCondStatus::Disabled: return T("$MTFUI_Activity_Disabled");
                default: return T("$MTFUI_Activity_Fail");
            }
        }

        ImVec4 CondStatusColor(App::DebugCondStatus status) {
            switch (status) {
                case App::DebugCondStatus::Pass: return kGood;
                case App::DebugCondStatus::Missing:
                case App::DebugCondStatus::Disabled: return kWarn;
                default: return kError;
            }
        }

        std::string FormatMins(float mins) {
            if (mins >= 60.0f) {
                return std::format("{:.1f} h", mins / 60.0f);
            }
            if (mins >= 1.0f) {
                return std::format("{:.1f} min", mins);
            }
            return std::format("{:.0f} s", mins * 60.0f);
        }

        std::string LiveVsThreshold(const App& app, const model::ConditionItem& cond, float live) {
            const auto* entry = app.cat.FindCondition(cond.pluginId);
            const int threshold = static_cast<int>(model::ParamInt(cond.param));
            const bool below = entry && model::IsBelowCondition(*entry);
            return std::format("{:.0f}% · {} {}", live, below ? T("$MTFUI_Activity_NeedsAtMost") : T("$MTFUI_Activity_NeedsAtLeast"),
                threshold);
        }

        const game::MtfBridge::CloakRuntime* CloakForEffect(const game::MtfBridge::AuraRuntime& auras, const std::string& key) {
            const auto [plugin, id] = model::SplitKey(key);
            if (!model::IEquals(plugin, "mtf.magic")) {
                return nullptr;
            }
            if (model::IEquals(id, "spell.flameCloak")) {
                return &auras.flame;
            }
            if (model::IEquals(id, "spell.frostCloak")) {
                return &auras.frost;
            }
            if (model::IEquals(id, "spell.lightningCloak")) {
                return &auras.lightning;
            }
            return nullptr;
        }

        void DrawCloakRuntime(const App& app, const game::MtfBridge::CloakRuntime& cloak, bool tierActive) {
            const auto& auras = app.DebugAuras();
            if (!tierActive) {
                TextDisabled("%s", T("$MTFUI_Activity_AuraIdleTier"));
                return;
            }
            if (!cloak.armed) {
                TextColored(kWarn, "%s", T("$MTFUI_Activity_AuraNotArmed"));
                if (IsItemHovered()) {
                    SetTooltip("%s", T("$MTFUI_Activity_AuraNotArmedTip"));
                }
                return;
            }
            TextColored(kGood, "%s",
                TF("$MTFUI_Activity_AuraArmed", static_cast<int>(cloak.damage), static_cast<int>(cloak.radiusFt)).c_str());
            if (!cloak.effectOnActor) {
                TextColored(kWarn, "%s", T("$MTFUI_Activity_AuraNoMgef"));
                if (IsItemHovered()) {
                    SetTooltip("%s", T("$MTFUI_Activity_AuraNoMgefTip"));
                }
            }
            if (!auras.inCombat) {
                TextColored(kWarn, "%s", T("$MTFUI_Activity_AuraNotInCombat"));
                if (IsItemHovered()) {
                    SetTooltip("%s", T("$MTFUI_Activity_AuraNotInCombatTip"));
                }
            } else if (cloak.hostilesInRadius <= 0) {
                TextColored(kWarn, "%s", TF("$MTFUI_Activity_AuraNoHostiles", cloak.actorsInRadius).c_str());
                if (IsItemHovered()) {
                    SetTooltip("%s", T("$MTFUI_Activity_AuraNoHostilesTip"));
                }
            } else {
                TextColored(kGood, "%s",
                    TF("$MTFUI_Activity_AuraHitting", cloak.hostilesInRadius,
                        static_cast<int>(cloak.nearestHostileFt + 0.5f))
                        .c_str());
            }
        }

        const game::MtfBridge::SpellAuraRuntime* SpellAuraFor(const game::MtfBridge::AuraRuntime& auras, int slot,
            int effectIdx) {
            for (const auto& row : auras.spellAuras) {
                if (row.slot == slot && row.effectIdx == effectIdx) {
                    return &row;
                }
            }
            return nullptr;
        }

        void DrawSpellAuraRuntime(const game::MtfBridge::SpellAuraRuntime& aura, bool tierActive) {
            if (!tierActive) {
                TextDisabled("%s", T("$MTFUI_Activity_SpellAuraIdleTier"));
                return;
            }
            if (!aura.armed) {
                TextColored(kWarn, "%s", T("$MTFUI_Activity_SpellAuraNotArmed"));
                if (IsItemHovered()) {
                    SetTooltip("%s", T("$MTFUI_Activity_SpellAuraNotArmedTip"));
                }
                return;
            }
            if (aura.castNotAura) {
                TextColored(kGood, "%s", TF("$MTFUI_Activity_SpellCastArmed", aura.spellText).c_str());
                return;
            }
            TextColored(kGood, "%s",
                TF("$MTFUI_Activity_SpellAuraArmed", aura.spellText, static_cast<int>(aura.radiusM + 0.5f), aura.filter)
                    .c_str());
            TextDisabled("%s", T("$MTFUI_Activity_SpellAuraNoCombatGate"));
            if (aura.matchingInRadius <= 0) {
                TextColored(kWarn, "%s", TF("$MTFUI_Activity_SpellAuraNoMatch", aura.actorsInRadius, aura.filter).c_str());
                if (IsItemHovered()) {
                    SetTooltip("%s", T("$MTFUI_Activity_SpellAuraNoMatchTip"));
                }
            } else {
                TextColored(kGood, "%s",
                    TF("$MTFUI_Activity_SpellAuraHitting", aura.matchingInRadius,
                        static_cast<int>(aura.nearestMatchM + 0.5f))
                        .c_str());
            }
        }
    }

    void DrawActivityPanel(App& app) {
        if (!app.HasPreset()) {
            TextWrapped("%s", T("$MTFUI_Activity_NoPreset"));
            return;
        }
        if (!game::MtfBridge::Get().Installed()) {
            TextColored(kError, "%s", T("$MTFUI_Status_NoMtf"));
            return;
        }

        auto& p = app.Preset();
        const std::string display = p.displayName.empty() ? p.name : p.displayName;
        const int winning = app.DebugActiveTier();
        const int evalTier = app.DebugEvalTier();
        const std::string tierLabel = winning < 0 ? std::string(T("$MTFUI_Activity_TierUnknown"))
                                                 : (winning == 0 ? std::string(T("$MTFUI_Tier_Default")) : std::to_string(winning));
        TextUnformatted(std::format("{} - {} - {}", app.targetName, tierLabel, display).c_str());
        if (!app.DebugPresetApplied()) {
            SameLine();
            TextDisabled("%s", T("$MTFUI_Activity_NotApplied"));
            if (IsItemHovered()) {
                SetTooltip("%s", T("$MTFUI_Activity_NotAppliedTip"));
            }
        }
        HelpMarker(T("$MTFUI_Activity_Help"));

        if (winning >= 0) {
            TextDisabled("%s", WinReasonText(app.GetDebugWinKind()));
        }
        if (evalTier >= 0 && evalTier != winning) {
            const std::string evalLabel =
                evalTier == 0 ? std::string(T("$MTFUI_Tier_Default")) : std::to_string(evalTier);
            TextColored(kWarn, "%s", TF("$MTFUI_Activity_EvalDiffers", evalLabel).c_str());
            if (IsItemHovered()) {
                SetTooltip("%s", T("$MTFUI_Activity_EvalDiffersTip"));
            }
        }

        Separator();
        BeginChild("##activity_states", ImVec2{ 0, -GetFrameHeightWithSpacing() * 6.0f }, ImGuiChildFlags_None);
        const auto& states = app.DebugSlots();
        if (states.empty()) {
            TextDisabled("%s", T("$MTFUI_Activity_Waiting"));
        }
        for (const auto& st : states) {
            if (st.slot < 0 || st.slot >= static_cast<int>(p.slots.size())) {
                continue;
            }
            const auto& slot = p.slots[st.slot];
            const bool active = st.slot == winning;
            PushID(st.slot);
            const std::string title = st.slot == 0 ? T("$MTFUI_Tier_Default") : TF("$MTFUI_Tiers_RowTitle", st.slot, model::SlotLabel(p, st.slot));
            if (active) {
                PushStyleColor(ImGuiCol_Text, kAccent);
            }
            const bool open = CollapsingHeader((title + "###slot").c_str(), active ? ImGuiTreeNodeFlags_DefaultOpen : 0);
            if (active) {
                PopStyleColor();
            }
            if (!open) {
                PopID();
                continue;
            }
            if (SmallButton(T("$MTFUI_Activity_Edit"))) {
                app.FocusTier(st.slot, st.slot == 0 ? model::LintTab::Look : model::LintTab::Condition);
            }
            if (IsItemHovered()) {
                SetTooltip("%s", T("$MTFUI_Activity_EditTip"));
            }
            if (st.slot > 0) {
                if (st.inPersist) {
                    BeginGroup();
                    TextColored(kAccent, "%s",
                        TF("$MTFUI_Activity_InPersist", FormatMins(st.persistMinsLeft),
                            slot.allowOverride == 0 ? T("$MTFUI_Activity_Locked") : T("$MTFUI_Activity_Interruptible"))
                            .c_str());
                    EndGroup();
                    if (IsItemClicked()) {
                        app.FocusTier(st.slot, model::LintTab::Timing);
                    }
                }
                if (st.inCool) {
                    BeginGroup();
                    TextColored(kWarn, "%s", TF("$MTFUI_Activity_InCool", FormatMins(st.coolMinsLeft)).c_str());
                    EndGroup();
                    if (IsItemClicked()) {
                        app.FocusTier(st.slot, model::LintTab::Timing);
                    }
                }
                TextDisabled("%s", st.condsMet ? T("$MTFUI_Activity_CondsMet") : T("$MTFUI_Activity_CondsFail"));
                for (std::size_t c = 0; c < slot.conditions.size() && c < st.condPass.size(); ++c) {
                    if (slot.conditions[c].pluginId.empty()) {
                        continue;
                    }
                    PushID(static_cast<int>(c));
                    const auto status = c < st.condStatus.size() ? st.condStatus[c] : App::DebugCondStatus::Fail;
                    BeginGroup();
                    TextColored(CondStatusColor(status), "%s", CondStatusText(status));
                    SameLine();
                    TextUnformatted(model::DescribeCondition(app.cat, slot.conditions[c]).c_str());
                    if (c < st.condHasLive.size() && st.condHasLive[c]) {
                        SameLine();
                        TextDisabled("(%s)", LiveVsThreshold(app, slot.conditions[c], st.condLivePercent[c]).c_str());
                    }
                    EndGroup();
                    if (IsItemClicked()) {
                        app.FocusTier(st.slot, model::LintTab::Condition);
                    }
                    PopID();
                }
            } else {
                TextDisabled("%s", T("$MTFUI_Activity_DefaultFallback"));
            }
            if (slot.effects.empty()) {
                TextDisabled("%s", T("$MTFUI_Activity_NoEffects"));
            } else {
                for (std::size_t e = 0; e < slot.effects.size(); ++e) {
                    const auto& fx = slot.effects[e];
                    PushID(static_cast<int>(e) + 1000);
                    const bool fxActive = active && winning >= 0;
                    const auto* cloak = CloakForEffect(app.DebugAuras(), fx.key);
                    const auto* spellAura = SpellAuraFor(app.DebugAuras(), st.slot, static_cast<int>(e));
                    BeginGroup();
                    if (cloak && fxActive) {
                        const char* status = !cloak->armed                         ? T("$MTFUI_Activity_EffectIdle")
                                             : !app.DebugAuras().inCombat          ? T("$MTFUI_Activity_EffectGated")
                                             : cloak->hostilesInRadius > 0         ? T("$MTFUI_Activity_EffectActive")
                                                                                   : T("$MTFUI_Activity_EffectGated");
                        const ImVec4 color = !cloak->armed                 ? kMuted
                                            : cloak->hostilesInRadius > 0 && app.DebugAuras().inCombat ? kGood
                                                                                                       : kWarn;
                        TextColored(color, "%s", status);
                    } else if (spellAura && fxActive) {
                        const char* status = !spellAura->armed                                              ? T("$MTFUI_Activity_EffectIdle")
                                             : spellAura->castNotAura                                       ? T("$MTFUI_Activity_EffectActive")
                                             : spellAura->matchingInRadius > 0                              ? T("$MTFUI_Activity_EffectActive")
                                                                                                            : T("$MTFUI_Activity_EffectGated");
                        const ImVec4 color = !spellAura->armed                         ? kMuted
                                            : spellAura->castNotAura || spellAura->matchingInRadius > 0 ? kGood
                                                                                                         : kWarn;
                        TextColored(color, "%s", status);
                    } else {
                        TextColored(fxActive ? kGood : kMuted, "%s",
                            fxActive ? T("$MTFUI_Activity_EffectActive") : T("$MTFUI_Activity_EffectIdle"));
                    }
                    SameLine();
                    TextUnformatted(model::DescribeEffect(app.cat, fx).c_str());
                    if (const auto* entry = app.cat.FindEffect(fx.key); entry && entry->kind == "burst") {
                        SameLine();
                        TextDisabled("%s", T("$MTFUI_Activity_Burst"));
                    }
                    EndGroup();
                    if (IsItemClicked()) {
                        app.FocusTier(st.slot, model::LintTab::Effects);
                    }
                    if (cloak) {
                        Indent();
                        DrawCloakRuntime(app, *cloak, fxActive);
                        Unindent();
                    } else if (spellAura) {
                        Indent();
                        DrawSpellAuraRuntime(*spellAura, fxActive);
                        Unindent();
                    }
                    PopID();
                }
            }
            PopID();
        }
        EndChild();

        SeparatorText(T("$MTFUI_Activity_Log"));
        if (SmallButton(T("$MTFUI_Activity_ClearLog"))) {
            app.ClearDebugLog();
        }
        BeginChild("##activity_log", ImVec2{ 0, 0 }, ImGuiChildFlags_Border);
        const auto& log = app.DebugLog();
        if (log.empty()) {
            TextDisabled("%s", T("$MTFUI_Activity_LogEmpty"));
        } else {
            for (const auto& line : log) {
                TextUnformatted(line.c_str());
            }
            if (GetScrollY() >= GetScrollMaxY() - 4.0f) {
                SetScrollHereY(1.0f);
            }
        }
        EndChild();
    }
}
