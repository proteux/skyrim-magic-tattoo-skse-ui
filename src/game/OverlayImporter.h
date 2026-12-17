#pragma once

#include "model/OverlayImport.h"

namespace mtfui::game {
    // Finds the overlays installed mods register with RaceMenu, by reading their loader scripts.
    class OverlayImporter {
    public:
        enum class Status { Idle, Scanning, Done, Failed };

        static OverlayImporter& Get();

        // Needs a loaded game: that is when the loader scripts are in memory. Ignored while a scan runs.
        void Scan();

        struct View {
            Status status = Status::Idle;
            int checked = 0;  // textures
            int total = 0;  // 0 until the scripts are read
            int scan = 0;  // goes up with every finished scan
        };
        View Progress() const;
        std::vector<model::PaintSource> Results() const;

    private:
        struct Loader {
            std::string script;
            std::string plugin;  // without its extension; empty when no quest carries the script
        };
        static std::vector<Loader> FindLoaders();  // game thread
        void Read(std::vector<Loader> loaders);  // worker thread
        void Finish(Status status, std::vector<model::PaintSource> results = {});

        mutable std::mutex mutex_;
        View view_;
        std::vector<model::PaintSource> results_;
    };
}
