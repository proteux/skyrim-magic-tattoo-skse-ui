#pragma once

namespace mtfui::ui {
    class App;

    void DrawTargetBar(App& app);
    void DrawPresetsTab(App& app);
    void DrawTattoosTab(App& app);
    void DrawGeneralTab(App& app);
    void DrawPluginsTab(App& app);
    void DrawSpellsTab(App& app);  // only while Magic Tattoos Spellbook is loaded

    // Pieces of the Presets tab that also stand alone as panels of the split layout.
    void DrawLibraryPanel(App& app);
    void DrawTiersPanel(App& app);
    void DrawInspectorPanel(App& app);
    // Button that opens the window for turning other mods' RaceMenu overlays into visual packs.
    void DrawImportOverlays(App& app);
    void DrawActivityPanel(App& app);  // Debug inspect for the open preset on the target
}
