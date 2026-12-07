#include "ui/App.h"
#include "ui/Tabs.h"
#include "ui/Widgets.h"

#include "game/MtfBridge.h"
#include "model/Describe.h"

namespace mtfui::ui {
    using namespace ImGuiMCP;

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
            const std::string title = st.slot == 0 ? T("$MTFUI_Tier_Default") : TF("$MTFUI_Tiers_RowTitle", st.slot, model::SlotLabel(p, st.slot));
            if (active) {
                PushStyleColor(ImGuiCol_Text, kAccent);
            }
            const bool open = CollapsingHeader((title + "###slot" + std::to_string(st.slot)).c_str(),
                active ? ImGuiTreeNodeFlags_DefaultOpen : 0);
            if (active) {
                PopStyleColor();
            }
            if (!open) {
                continue;
            }
            if (st.slot > 0) {
                TextDisabled("%s", st.condsMet ? T("$MTFUI_Activity_CondsMet") : T("$MTFUI_Activity_CondsFail"));
                for (std::size_t c = 0; c < slot.conditions.size() && c < st.condPass.size(); ++c) {
                    if (slot.conditions[c].pluginId.empty()) {
                        continue;
                    }
                    const bool pass = st.condPass[c];
                    TextColored(pass ? kGood : kError, "%s", pass ? T("$MTFUI_Activity_Pass") : T("$MTFUI_Activity_Fail"));
                    SameLine();
                    TextUnformatted(model::DescribeCondition(app.cat, slot.conditions[c]).c_str());
                }
            } else {
                TextDisabled("%s", T("$MTFUI_Activity_DefaultFallback"));
            }
            if (slot.effects.empty()) {
                TextDisabled("%s", T("$MTFUI_Activity_NoEffects"));
            } else {
                for (const auto& fx : slot.effects) {
                    const bool fxActive = active && winning >= 0;
                    TextColored(fxActive ? kGood : kMuted, "%s", fxActive ? T("$MTFUI_Activity_EffectActive") : T("$MTFUI_Activity_EffectIdle"));
                    SameLine();
                    TextUnformatted(model::DescribeEffect(app.cat, fx).c_str());
                    if (const auto* entry = app.cat.FindEffect(fx.key); entry && entry->kind == "burst") {
                        SameLine();
                        TextDisabled("%s", T("$MTFUI_Activity_Burst"));
                    }
                }
            }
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
