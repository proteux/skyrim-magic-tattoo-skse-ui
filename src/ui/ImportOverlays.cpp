#include "game/OverlayImporter.h"
#include "io/JsonStore.h"
#include "ui/App.h"
#include "ui/Tabs.h"
#include "ui/Widgets.h"

#include <set>

namespace mtfui::ui {
    using namespace ImGuiMCP;

    namespace {
        constexpr float kWidth = 660.0f;  // the window sizes itself to this as the scan moves along

        struct ImportState {
            std::vector<model::PaintSource> sources;
            std::vector<model::ImportPack> packs;
            std::set<std::string> selected;  // pack ids
            int scan = -1;  // the scan and catalog the plan was made from
            int catalog = -1;
        };
        ImportState g;

        void Plan(App& app, int scan) {
            if (g.scan == scan && g.catalog == app.cat.generation) {
                return;
            }
            if (g.scan != scan) {
                g.sources = game::OverlayImporter::Get().Results();
            }
            g.scan = scan;
            g.catalog = app.cat.generation;
            g.packs = model::PlanImport(g.sources, app.cat.packs);
            std::erase_if(g.selected, [](const std::string& id) {
                return std::none_of(g.packs.begin(), g.packs.end(), [&](const model::ImportPack& p) { return p.packId == id && !p.fresh.empty(); });
            });
        }

        void Import(App& app) {
            std::vector<std::string> written;
            std::size_t tattoos = 0;
            for (const auto& p : g.packs) {
                if (!g.selected.contains(p.packId)) {
                    continue;
                }
                const auto path = app.cat.root / "visuals" / (p.packId + ".json");
                std::string error;
                nlohmann::json existing;
                std::error_code ec;
                bool ok = true;
                if (fs::exists(path, ec)) {
                    auto j = io::ReadJson(path, &error);
                    ok = j.has_value();
                    if (ok) {
                        existing = std::move(*j);
                    }
                }
                if (ok) {
                    const auto json = model::BuildImportPack(p, existing);
                    ok = json && io::WriteJsonStyled(path, *json, &error);
                }
                if (!ok) {
                    if (error.empty()) {
                        error = T("$MTFUI_Import_BadPack");
                    }
                    logger::error("Could not import {}: {}", p.packId, error);
                    app.Toast(TF("$MTFUI_Toast_ImportFailed", p.label, error), true);
                    continue;
                }
                logger::info("Imported {} overlays into {}", p.fresh.size(), p.packId);
                written.push_back(p.packId);
                tattoos += p.fresh.size();
            }
            if (written.empty()) {
                return;
            }
            g.selected.clear();
            game::MtfBridge::Get().ReloadVisualPacks(written);
            app.ReloadAll();
            app.Toast(TF("$MTFUI_Toast_Imported", tattoos));
        }

        void DrawPacks() {
            if (!BeginTable("##importpacks", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerV, ImVec2{ kWidth, 320 })) {
                return;
            }
            TableSetupColumn(T("$MTFUI_Import_Mod"), ImGuiTableColumnFlags_WidthStretch);
            TableSetupColumn(T("$MTFUI_Import_New"), ImGuiTableColumnFlags_WidthFixed, 60.0f);
            TableSetupColumn(T("$MTFUI_Import_Status"), ImGuiTableColumnFlags_WidthFixed, 220.0f);
            TableHeadersRow();
            for (const auto& p : g.packs) {
                TableNextRow();
                TableNextColumn();
                BeginDisabled(p.fresh.empty());
                bool on = g.selected.contains(p.packId);
                if (Checkbox((p.label + "##" + p.packId).c_str(), &on)) {
                    if (on) {
                        g.selected.insert(p.packId);
                    } else {
                        g.selected.erase(p.packId);
                    }
                }
                EndDisabled();
                TableNextColumn();
                Text("%d", static_cast<int>(p.fresh.size()));
                TableNextColumn();
                if (p.fresh.empty()) {
                    TextDisabled("%s", T("$MTFUI_Import_StatusAll"));
                } else if (p.exists) {
                    TextDisabled("%s", T("$MTFUI_Import_StatusUpdate"));
                } else if (p.covered > 0) {
                    TextDisabled("%s", TF("$MTFUI_Import_StatusHave", p.covered).c_str());
                }
            }
            EndTable();
        }

        void DrawResults(App& app) {
            if (g.packs.empty()) {
                TextUnformatted(T("$MTFUI_Import_NoneFound"));
            } else {
                DrawPacks();
                if (SmallButton(T("$MTFUI_Import_SelectAll"))) {
                    for (const auto& p : g.packs) {
                        if (!p.fresh.empty()) {
                            g.selected.insert(p.packId);
                        }
                    }
                }
                SameLine();
                if (SmallButton(T("$MTFUI_Import_SelectNone"))) {
                    g.selected.clear();
                }
            }

            int missing = 0, opaque = 0, unresolved = 0;
            for (const auto& s : g.sources) {
                missing += s.missing;
                opaque += s.opaque;
                unresolved += s.unresolved;
            }
            if (opaque > 0) {
                TextDisabled("%s", TF("$MTFUI_Import_SkippedOpaque", opaque).c_str());
            }
            if (missing > 0) {
                TextDisabled("%s", TF("$MTFUI_Import_SkippedMissing", missing).c_str());
            }
            if (unresolved > 0) {
                TextDisabled("%s", TF("$MTFUI_Import_SkippedUnresolved", unresolved).c_str());
            }

            std::size_t after = app.cat.packs.size();
            bool face = false, adds = false;
            for (const auto& p : g.packs) {
                if (g.selected.contains(p.packId)) {
                    after += p.exists ? 0 : 1;
                    adds = adds || !p.exists;
                    face = face || p.area == "Face";
                }
            }
            const bool tooMany = adds && after > model::kMaxVisualPacks;
            if (face) {
                TextColored(kWarn, "%s", T("$MTFUI_Import_FaceNote"));
            }
            TextUnformatted(TF("$MTFUI_Import_PackCount", after, model::kMaxVisualPacks).c_str());
            if (tooMany) {
                TextColored(kError, "%s", TF("$MTFUI_Import_TooMany", model::kMaxVisualPacks).c_str());
            }

            Spacing();
            BeginDisabled(g.selected.empty() || tooMany);
            if (Button(T("$MTFUI_Import_Import"), ImVec2{ 110, 0 })) {
                Import(app);
            }
            EndDisabled();
            SameLine();
        }
    }

    void DrawImportOverlays(App& app) {
        auto& importer = game::OverlayImporter::Get();
        const char* title = T("$MTFUI_Import_Title");
        if (Button(T("$MTFUI_Import_Button"))) {
            OpenPopup(title);
            if (app.inGame && importer.Progress().status != game::OverlayImporter::Status::Done) {
                importer.Scan();
            }
        }
        if (IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
            SetTooltip("%s", T("$MTFUI_Import_ButtonTip"));
        }
        if (!BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            return;
        }
        PushTextWrapPos(GetCursorPosX() + kWidth);
        TextUnformatted(T("$MTFUI_Import_Intro"));
        Spacing();

        const auto progress = importer.Progress();
        using Status = game::OverlayImporter::Status;
        if (progress.status == Status::Scanning) {
            if (progress.total == 0) {
                TextDisabled("%s", T("$MTFUI_Import_ReadingScripts"));
            } else {
                TextDisabled("%s", TF("$MTFUI_Import_Checking", progress.checked, progress.total).c_str());
                ProgressBar(static_cast<float>(progress.checked) / static_cast<float>(progress.total), ImVec2{ kWidth, 0 }, "");
            }
        } else if (!app.inGame) {
            TextUnformatted(T("$MTFUI_Import_NoGame"));
        } else if (progress.status == Status::Failed) {
            TextColored(kError, "%s", T("$MTFUI_Import_Failed"));
        } else if (progress.status == Status::Done) {
            Plan(app, progress.scan);
            DrawResults(app);
        }
        if (app.inGame && progress.status != Status::Scanning) {
            if (Button(T("$MTFUI_Import_Rescan"))) {
                importer.Scan();
            }
            SameLine();
        }
        if (Button(T("$MTFUI_Import_Close"), ImVec2{ 110, 0 })) {
            CloseCurrentPopup();
        }
        PopTextWrapPos();
        EndPopup();
    }
}
