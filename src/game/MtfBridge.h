#pragma once

#include "model/Slots.h"

namespace mtfui::game {
    inline constexpr const char* kMtfPlugin = "MagicTattoosFramework.esp";
    inline constexpr RE::FormID kMainQuestLocalId = 0x803;
    inline constexpr const char* kMainQuestScript = "MTF_MainQuest";
    inline constexpr const char* kMcmScript = "MTF_MCMQuest";

    // Overlay areas in the order MTF names them for SetOverlaySlot.
    inline constexpr std::array<const char*, 4> kAreas{ "Body", "Face", "Hands", "Feet" };

    struct MtfSnapshot {
        bool loaded = false;  // quest found and script bound
        bool fresh = false;  // at least one refresh completed
        bool modActive = false;
        bool debugMode = false;
        float updateInterval = 0.1f;
        std::array<int, 4> overlayStart{ 2, 0, 0, 0 };
        int visualPackCount = 0;
        bool rescanOnLoad = true;
        bool skyrimNet = false;
        bool snPersist = false;
        int pluginCount = 0;
        std::map<std::string, bool> pluginEnabled;  // lowercase plugin id
        std::vector<std::string> registeredPlugins;  // lowercase plugin ids
        std::string mcmEditing;  // preset the MCM has loaded for editing
    };

    // One actor's overlay slots: RaceMenu's counts, MTF's blocks and what is drawn in each slot.
    struct SlotUsage {
        RE::FormID actor = 0;
        std::array<model::AreaSlots, 4> areas;  // in kAreas order
        // MTF caches RaceMenu's counts in its save the first time it asks and never asks again, so a raised
        // iNumOverlays went unnoticed. Reading corrects the cache; this is what it held when it was wrong, else -1.
        std::array<int, 4> staleCounts{ -1, -1, -1, -1 };
    };

    // Everything the UI asks of MTF's Papyrus side. Calls are queued to the game thread;
    // results are handed back through PostToUi so UI state is only touched while rendering.
    class MtfBridge {
    public:
        static MtfBridge& Get();

        void OnDataLoaded();
        bool Installed() const { return quest_ != nullptr; }
        RE::TESQuest* Quest() const { return quest_; }

        const MtfSnapshot& Snapshot() const { return snap_; }  // UI thread only
        void Refresh();
        void RefreshPlugins(const std::vector<std::string>& pluginIds);

        void SetModActive(bool on);
        void SetDebugMode(bool on);
        void SetUpdateInterval(float seconds);
        // Moves MTF's start slot and repacks the presets applied to the player above it, keeping their state.
        void MoveOverlayStart(int area, int start, std::function<void()> done);
        // Empties the preset loaded in MTF's MCM (the MTF preset) as the MCM's "New preset" does,
        // and repacks the presets applied to the player into the slots it held. The preset's file stays on disk.
        void ClearMcmPreset(std::function<void()> done);
        // Reads overlay occupancy for actor (player or NPC). The MCM start block is only filled for the player.
        void ReadSlotUsage(RE::FormID actor, std::function<void(SlotUsage)> done);
        // changed: pack files (without .json) that were rewritten, so PapyrusUtil drops the copies it has in memory.
        void ReloadVisualPacks(const std::vector<std::string>& changed = {});
        void SetRescanOnLoad(bool on);
        void SetPluginEnabled(const std::string& pluginId, bool on);
        void SetSkyrimNetPersist(bool on);
        void StopShadersOn(RE::FormID actor);

        // After a preset file changes on disk: drop PapyrusUtil's cached copy and MTF's parsed
        // copy so actors wearing it pick up the edit, and refresh MTF's own editor if it has it loaded.
        void PresetChanged(const std::string& name, bool builtin, std::function<void()> done = {});

        void Apply(RE::FormID actor, const std::string& name, std::function<void(int)> done);
        void Remove(RE::FormID actor, const std::string& name, std::function<void()> done);
        void ListApplied(RE::FormID actor, std::function<void(std::vector<std::string>)> done);

        // Debug inspect: stored winning tier for one (actor, preset). -1 if unknown / not applied.
        // When actor is the player and presetName matches the MCM editing name, also tries GetCurrentTier.
        void ReadPresetTier(RE::FormID actor, const std::string& presetName, std::function<void(int tier)> done);
        // One MTF `_checkOneCond` call. Params mirror ConditionItem (int and string forms).
        struct CondCheckItem {
            std::string pluginId;
            std::int32_t param = 0;
            std::int32_t param2 = 0;
            std::int32_t param3 = 0;
            std::string paramStr;
            std::string param2Str;
            std::string param3Str;
        };
        // Pass/fail plus optional live ActorValue % for known mtf.attributes thresholds.
        struct CondCheckResult {
            bool pass = false;
            bool hasLivePercent = false;
            float livePercent = 0.0f;
        };
        // Serialized so checks do not race on MTF's eval-param scratch.
        void CheckConditions(RE::FormID actor, std::vector<CondCheckItem> items,
            std::function<void(std::vector<CondCheckResult>)> done);
        // Persist/cool until game-times for the listed slots. playerLive uses the MCM quest keys;
        // otherwise the per-(actor, preset, slot) StorageUtil keys.
        struct SlotTimer {
            int slot = 0;
            float persistUntil = 0.0f;
            float coolUntil = 0.0f;
        };
        struct TimerSnapshot {
            float now = 0.0f;
            std::vector<SlotTimer> slots;
        };
        void ReadSlotTimers(RE::FormID actor, const std::string& presetName, std::vector<int> slots, bool playerLive,
            std::function<void(TimerSnapshot)> done);

        // Cloak runtime for MTF's built-in mtf.magic flame/frost/lightning cloaks.
        // Those cloaks hard-gate on IsInCombat (use Cast an aura from the Skyrim connector for out-of-combat).
        struct CloakRuntime {
            bool armed = false;  // mtf.shift.*.active
            float damage = 0.0f;
            float radiusFt = 0.0f;
            bool effectOnActor = false;  // outer cloak MGEF currently on the actor
            int hostilesInRadius = 0;
            int actorsInRadius = 0;
            float nearestHostileFt = -1.0f;
            float nearestActorFt = -1.0f;
        };
        // Cast an aura / Cast a spell from proteux-mtf.skyrim (no combat gate; Targets filter decides).
        struct SpellAuraRuntime {
            int slot = -1;
            int effectIdx = -1;
            bool castNotAura = false;  // spell.cast vs spell.aura
            bool armed = false;
            std::string spellText;
            std::string filter;  // everyone / allies / enemies (aura only)
            float radiusM = 0.0f;
            int matchingInRadius = 0;
            int actorsInRadius = 0;
            float nearestMatchM = -1.0f;
        };
        struct AuraRuntime {
            bool inCombat = false;
            CloakRuntime flame;
            CloakRuntime frost;
            CloakRuntime lightning;
            std::vector<SpellAuraRuntime> spellAuras;
        };
        struct SpellAuraQuery {
            int slot = 0;
            int effectIdx = 0;
            bool castNotAura = false;
        };
        void ReadAuraRuntime(RE::FormID actor, std::vector<SpellAuraQuery> spellQueries,
            std::function<void(AuraRuntime)> done);

        // Presets the live preview took off an actor, stored on the actor with StorageUtil so the list lives in the
        // save: a save made mid-preview gets them back on load, and older saves never see the list.
        void WriteSuspended(RE::FormID actor, std::vector<std::string> names, std::function<void()> done = {});
        void ReadSuspended(RE::FormID actor, std::function<void(std::vector<std::string>)> done);

        // Thread hand-off.
        static void RunOnGame(std::function<void()> fn);
        static void PostToUi(std::function<void()> fn);
        static void DrainUi();
        // After a save loads: callbacks from calls started earlier are dropped instead of run.
        static void NewSession();
        static int Session();  // changes with every NewSession

    private:
        RE::TESQuest* quest_ = nullptr;
        RE::TESQuest* mcmQuest_ = nullptr;
        MtfSnapshot snap_;
    };

    // Formats an AddAppliedPreset return code for the user.
    std::string ApplyResultText(int rc, bool onPlayer = true);
}
