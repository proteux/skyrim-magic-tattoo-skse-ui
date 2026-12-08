#pragma once

#include "game/MtfBridge.h"
#include "game/SpellbookBridge.h"
#include "io/UiSettings.h"
#include "model/Catalogs.h"
#include "model/Lint.h"
#include "model/Preset.h"
#include "model/Usage.h"

namespace mtfui::ui {
    namespace fs = std::filesystem;

    struct Paths {
        fs::path data;  // <game>/Data
        fs::path mtfRoot;  // StorageUtilData/MagicTattoosFramework
        fs::path uiDir;  // SKSE/Plugins/MagicTattoosUI
    };

    struct Editor {
        std::optional<model::Preset> preset;  // working copy
        model::Preset saved;  // as on disk
        model::Preset committed;  // last undo checkpoint
        bool isNew = false;  // not written yet
        bool builtin = false;  // read-only preset shipped with MTF
        int slot = 0;
        std::vector<model::Preset> undo;
        std::vector<model::Preset> redo;
    };

    enum class Tab { Presets, Tattoos, General, Plugins, Spells };

    // Copied parts of a tier, for pasting into another tier or preset.
    struct TierClipboard {
        std::optional<model::Slot> tier;
        model::ResolvedVisual tierVisual;
        std::optional<model::Layer> layer;
        std::optional<model::Pulse> pulse;
    };

    // <game>/Data, from the executable's folder rather than the working directory.
    fs::path GameDataDir();

    class App {
    public:
        static App& Get();

        void Init();
        void SetWindow(SKSEMenuFramework::Model::WindowInterface* window) { window_ = window; }
        void DrawSection();
        void DrawWindow();
        void OnMenuOpen();
        void OnMenuClose();  // the framework's main menu; the editor windows may stay open without it
        void OnGameLoaded();
        void OnSaving();  // game thread, right before a save is written

        // Shared state for the tabs.
        Paths paths;
        model::Catalogs cat;
        io::UiSettings settings;
        int maxSlots = model::kMaxSlotsFallback;  // Default + tiers MTF evaluates, from its iMaxConditions
        std::vector<model::PresetFileInfo> library;
        std::vector<model::PresetFileInfo> hiddenPresets;  // soft-deleted user presets
        model::UsageIndex usage;  // user presets only
        Editor ed;
        std::vector<model::LintIssue> issues;

        RE::FormID targetId = 0x14;
        std::string targetName = "You";
        std::vector<std::string> applied;
        bool appliedKnown = false;
        bool livePreview = false;
        bool previewEffects = false;
        bool debugInspect = false;  // top-nav Debug: inspect open preset on target

        bool DebugInspecting() const { return debugInspect; }
        // Winning tier for the open preset on the target while Debug is on; -1 when unknown.
        int DebugActiveTier() const { return debugActiveTier_; }
        // Eval-based winner (conditions + persist/cool); may differ from stored MTF tier.
        int DebugEvalTier() const { return debugEvalTier_; }
        enum class DebugWinKind { Unknown, Default, Conditions, Persist, PersistLocked };
        DebugWinKind GetDebugWinKind() const { return debugWinKind_; }
        bool DebugPresetApplied() const { return debugPresetApplied_; }
        const std::vector<std::string>& DebugLog() const { return debugLog_; }
        enum class DebugCondStatus { Fail, Pass, Missing, Disabled };
        // Per configured slot: condition results and persist/cool state.
        struct DebugSlotState {
            int slot = 0;
            std::vector<bool> condPass;
            std::vector<DebugCondStatus> condStatus;
            std::vector<bool> condHasLive;
            std::vector<float> condLivePercent;
            bool condsMet = false;
            bool inPersist = false;
            bool inCool = false;
            float persistMinsLeft = 0.0f;
            float coolMinsLeft = 0.0f;
        };
        const std::vector<DebugSlotState>& DebugSlots() const { return debugSlots_; }
        const game::MtfBridge::AuraRuntime& DebugAuras() const { return debugAuras_; }
        void SetDebugInspect(bool on);
        void ClearDebugLog();
        // Selects the tier and opens the tier editor on the given tab.
        void FocusTier(int slot, model::LintTab tab);

        // Tattoos tab in "pick for this tier" mode.
        bool picking = false;
        int pickSlot = 0;
        TierClipboard clip;
        std::optional<model::LintTab> inspectorTab;  // tab the tier editor switches to next frame
        bool focusSearch = false;  // Ctrl+F: the preset list's search box takes focus next frame
        // Spells tab (Magic Tattoos Spellbook): the setup being edited, and what the player knows, once read this load.
        std::optional<model::SpellbookConfig> spellsDraft;
        std::optional<game::KnownSpells> spellsKnown;
        bool inGame = false;  // a save or new game has loaded this session
        void RequestTab(Tab tab) { requestedTab_ = tab; }
        void ResetPanelLayout() { resetLayout_ = true; }

        void Toast(std::string text, bool error = false);
        void Toast(std::string text, bool error, std::string actionLabel, std::function<void()> action);
        void ReloadAll();
        void ReloadLibrary();
        bool Dirty() const;
        bool HasPreset() const { return ed.preset.has_value(); }
        model::Preset& Preset() { return *ed.preset; }

        void Open(const std::string& name);  // asks to save first when dirty
        void WhenSafe(std::function<void()> then);  // runs then now, or after the unsaved-changes prompt
        void CreateNew(const std::string& displayName, const std::string& packId = {}, const std::string& entryId = {});  // tattoo goes on Default
        void Duplicate(const std::string& displayName, const std::string& source = {});  // source "" = the open preset, edits included
        void Delete(const std::string& name);
        bool Save();
        void Revert();
        void Undo();
        void Redo();
        void Relint();
        bool RestoreBackup(const fs::path& backup, const std::string& name);
        bool Undelete(const std::string& name);
        void ExportToClipboard();
        void ImportFromClipboard();
        void ApplyLintFix(const model::LintIssue& issue);
        void MoveTier(int from, int to);  // keeps the moved tier selected
        void CopyTiersFrom(const std::string& target, const std::string& source);  // opens target, unsaved and undoable
        void SetGroup(const std::string& name, std::string group);  // writes the file now; open edits are kept
        std::vector<std::string> Groups() const;  // sorted, user presets only

        void SetTarget(RE::FormID id, std::string name);
        void ApplyToTarget(const std::string& name);
        void RemoveFromTarget(const std::string& name);
        void RemoveAllFromTarget();
        void RefreshApplied();
        // The MTF preset: the one loaded in MTF's MCM, drawn on the player outside the applied list.
        bool HasMtfPreset() const;
        std::string MtfPresetName() const;  // empty when the MCM's setup was never saved as a preset
        void RemoveMtfPreset();
        // MTF's start slot only places the player's tattoos. Refused when the MCM block and the applied presets
        // wouldn't fit from the new start, since MTF would quietly cut them off.
        void MoveOverlayStart(int area, int start);
        bool OverlayMoveBusy() const { return overlayMove_.has_value(); }
        std::optional<int> OverlayMoveTarget(int area) const;
        // The current target's overlay slots as last read; nullptr until the first read answers.
        const game::SlotUsage* SlotUsage() const { return slotUsage_ ? &*slotUsage_ : nullptr; }
        void WantSlotUsage();  // rereads when the last read is a few seconds old or the target changed
        void SlotUsageChanged() { slotUsageRead_ = -100.0; }
        void UpdatePreview();
        void SaveSettings();

        const model::PresetFileInfo* FindLibrary(const std::string& name) const;
        bool IsApplied(const std::string& name) const;  // on the current target
        bool BuiltinNameTaken(const std::string& name) const;
        std::string UniqueName(const std::string& displayName) const;
        model::LintContext LintCtx() const;
        void UseEntry(int slot, const std::string& packId, const std::string& entryId);

    private:
        void BeginFrame();
        void Draw(bool presetsTab, bool targetBar);
        bool DrawPanels();  // false once the main strip's X is clicked
        void DrawPanel(const char* key, const char* title, const std::function<void()>& body, ImGuiMCP::ImGuiWindowFlags flags = 0);
        io::PanelState& Panel(const std::string& key);
        void HandlePanelRequests();
        void ShowEditorWindows(bool show);
        void OnEditorClose();  // lets the target go and stops the preview
        void DrawStatus();
        void DrawModals();
        void CommitFrame();
        void HandleShortcuts();
        void HandlePlainShortcuts();
        void LoadPresetNow(const std::string& name);
        void CreateNewNow(const std::string& displayName, const std::string& packId, const std::string& entryId);
        void DuplicateNow(model::Preset copy, const std::string& displayName);
        void ClearEditor();
        // Unsaved edits survive a game exit in drafts/current.json.
        fs::path DraftPath() const;
        void WriteDraft();
        void DiscardDraft();
        void RestoreDraft();
        void HoldVanityCamera(bool hold);
        void HoldActor(RE::FormID id);  // 0 releases
        void RunOverlayMove();  // once the live preview is off the player
        void CheckTranslationFont();  // needs a frame, for the menu font

        SKSEMenuFramework::Model::WindowInterface* window_ = nullptr;
        std::optional<Tab> requestedTab_;
        std::function<void()> pendingAction_;  // runs once the unsaved-changes prompt is answered
        bool confirmOpen_ = false;
        bool draftPending_ = false;  // edits not yet in the draft file
        double lastDraft_ = 0.0;
        bool draftOffer_ = false;  // ask whether to restore a draft from an earlier session
        std::string draftName_;
        struct ToastMsg {
            std::string text;
            bool error;
            double until;
            std::string actionLabel;
            std::function<void()> action;
        };
        std::vector<ToastMsg> toasts_;
        double lastLint_ = 0.0;
        bool initialized_ = false;
        bool vanityHeld_ = false;
        RE::FormID holdWanted_ = 0;
        double lastHoldCheck_ = 0.0;
        bool resetLayout_ = false;
        bool placeAlways_ = false;  // this frame, saved panel rects override wherever the user dragged them
        bool peeking_ = false;
        bool pickHintShown_ = false;
        int lastSectionFrame_ = -100;
        int beganFrame_ = -1;
        std::string language_;  // sLanguage, upper case
        bool fontChecked_ = false;
        std::string fontNotice_;  // the menu font can't draw the translation, so it's in English
        std::string fontFix_;
        int committedFrame_ = -1;
        int modalsFrame_ = -1;
        struct PreviewInputs {
            RE::FormID target = 0;
            int slot = -1;
            bool effects = false;
            model::Slot tier;
            model::Slot base;  // Default, which the tier may inherit its tattoo from
            std::vector<std::string> suspend;
            bool operator==(const PreviewInputs&) const = default;
        };
        std::optional<PreviewInputs> previewInputs_;
        // Applied presets the preview takes off while it runs: the open preset, and any showing the same tattoo.
        std::vector<std::string> PreviewSuspends(int slot);
        // Tattoos ("pack/entry", lowercase) each applied preset can show, read once per library reload.
        std::map<std::string, std::vector<std::string>> appliedLooks_;
        struct LintInputs {
            std::uint64_t textures = 0;
            bool fresh = false;
            std::map<std::string, bool> pluginEnabled;
            std::array<int, 4> overlayStart{};
            bool operator==(const LintInputs&) const = default;
        };
        LintInputs lintInputs_;
        std::map<std::string, int> overlayCapacity_;
        struct OverlayMove {
            int area = 0;
            int start = 0;
        };
        std::optional<OverlayMove> overlayMove_;  // set until MTF has repacked
        bool overlayMoving_ = false;
        std::optional<game::SlotUsage> slotUsage_;
        double slotUsageRead_ = -100.0;
        bool slotUsageBusy_ = false;
        void ReadSlotUsage();
        void TickDebugInspect();
        void RetargetDebugCombo();

        int debugActiveTier_ = -1;
        int debugEvalTier_ = -1;
        DebugWinKind debugWinKind_ = DebugWinKind::Unknown;
        bool debugPresetApplied_ = false;
        std::vector<DebugSlotState> debugSlots_;
        game::MtfBridge::AuraRuntime debugAuras_;
        std::vector<std::string> debugLog_;
        int debugLastTier_ = -2;  // last logged tier; -2 = none yet
        RE::FormID debugComboActor_ = 0;
        std::string debugComboPreset_;
        bool debugPollBusy_ = false;
        double debugLastPoll_ = 0.0;
        bool debugStashLivePreview_ = false;
        bool debugStashPreviewEffects_ = false;
        bool debugHasStash_ = false;
    };
}
