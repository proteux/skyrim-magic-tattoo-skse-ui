#pragma once

#include "model/VisualPacks.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Turns the overlays other mods register with RaceMenu into MTF visual packs.
namespace mtfui::model {
    // MTF_MainQuest keeps its packs in 32-element arrays and ignores the rest.
    inline constexpr std::size_t kMaxVisualPacks = 32;

    // One AddBodyPaint / AddHandPaint / AddFeetPaint / AddFacePaint call.
    struct Paint {
        std::string area;  // Body, Face, Hands, Feet
        std::string name;
        std::string texture;  // relative to Data/textures, backslashes
    };

    struct PaintScan {
        std::vector<Paint> paints;
        int unresolved = 0;  // calls whose texture is worked out while the script runs
    };

    // Reads the paint calls out of a compiled Papyrus script. nullopt when it isn't a readable Skyrim .pex.
    // Warpaints are left out: they are opaque tint masks, which show as a black face on an overlay.
    std::optional<PaintScan> ScanPaintScript(std::string_view pex);

    // Backslashes, and no leading "data\" or "textures\".
    std::string OverlayTexture(std::string path);

    // The paints of one mod that passed the texture check.
    struct PaintSource {
        std::string name;  // plugin file without its extension, or the script when no quest carries it
        std::vector<Paint> paints;
        int unresolved = 0;
        int missing = 0;  // texture not installed
        int opaque = 0;  // no transparency, so it would cover the skin
    };

    // One pack the user can import: a mod's paints for one area.
    struct ImportPack {
        std::string packId;
        std::string label;
        std::string area;
        bool exists = false;  // imported before; new paints are added to it
        std::vector<Paint> fresh;  // in no installed pack yet
        int covered = 0;  // already in an installed pack
    };

    std::vector<ImportPack> PlanImport(const std::vector<PaintSource>& sources, const std::vector<VisualPack>& installed);

    // The pack's JSON. Entries already in existing keep their ids and any edits, since presets refer to them by id.
    // nullopt when existing isn't a visual pack.
    std::optional<nlohmann::json> BuildImportPack(const ImportPack& pack, const nlohmann::json& existing = nullptr);
}
