// Offline checks against copies of real MTF data in tests/fixtures.
#include "io/DdsHeader.h"
#include "io/JsonStore.h"
#include "io/StyledJson.h"
#include "io/Translations.h"
#include "io/UiSettings.h"
#include "model/Catalogs.h"
#include "model/Describe.h"
#include "model/Gradient.h"
#include "model/Lint.h"
#include "model/OverlayImport.h"
#include "model/Preset.h"
#include "model/Slots.h"
#include "model/SpellbookConfig.h"
#include "model/SpellbookLayout.h"
#include "model/Text.h"
#include "model/Usage.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <string>
#include <thread>

namespace fs = std::filesystem;
using namespace mtfui;

namespace {
    int g_failures = 0;

    void Check(bool ok, const std::string& what) {
        if (!ok) {
            ++g_failures;
            std::printf("FAIL: %s\n", what.c_str());
        }
    }

    void RoundTripPresets(const fs::path& fixtures) {
        int count = 0;
        for (const auto& e : fs::directory_iterator(fixtures / "presets")) {
            const auto original = io::ReadText(e.path());
            Check(original.has_value(), "read " + e.path().string());
            if (!original) {
                continue;
            }
            const auto j = nlohmann::json::parse(*original);
            Check(io::WriteStyled(j) == *original, "raw byte round-trip of " + e.path().filename().string());

            const auto preset = model::PresetFromJson(e.path().stem().string(), j);
            const auto rewritten = io::WriteStyled(model::PresetToJson(preset));
            Check(rewritten == *original, "typed model round-trip of " + e.path().filename().string());
            if (rewritten != *original) {
                std::size_t i = 0;
                while (i < rewritten.size() && i < original->size() && rewritten[i] == (*original)[i]) {
                    ++i;
                }
                const auto from = i > 80 ? i - 80 : 0;
                std::printf("  first difference at byte %zu\n  expected: %s\n  actual:   %s\n", i,
                    original->substr(from, 160).c_str(), rewritten.substr(from, 160).c_str());
            }

            const auto reparsed = model::PresetFromJson(preset.name, nlohmann::json::parse(rewritten));
            Check(reparsed == preset, "typed equality after reload of " + e.path().filename().string());
            ++count;
        }
        Check(count > 0, "fixtures contain presets");
    }

    void Groups(const fs::path& fixtures) {
        const auto j = *io::ReadJson(fixtures / "presets" / "riDDEN_WET.json");
        auto preset = model::PresetFromJson("riDDEN_WET", j);
        Check(preset.group.empty(), "fixture presets have no group");
        Check(!model::PresetToJson(preset).contains(model::kGroupKey), "an empty group writes no key");
        preset.group = "Combat";
        const auto grouped = model::PresetToJson(preset);
        Check(grouped.value(model::kGroupKey, std::string{}) == "Combat", "group is written");
        Check(model::PresetFromJson("riDDEN_WET", grouped) == preset, "group survives a reload");
        auto ungrouped = model::PresetFromJson("riDDEN_WET", grouped);
        ungrouped.group.clear();
        Check(!model::PresetToJson(ungrouped).contains(model::kGroupKey), "clearing the group removes the key");

        const auto dir = fs::temp_directory_path() / "mtfui_group_test";
        fs::remove_all(dir);
        fs::copy(fixtures, dir, fs::copy_options::recursive);
        io::WriteJsonStyled(dir / "presets" / "riDDEN_WET.json", grouped);
        model::Catalogs cat;
        cat.Load(dir);
        const auto list = cat.ListPresets(false);
        const auto it = std::find_if(list.begin(), list.end(), [](const model::PresetFileInfo& i) { return i.name == "riDDEN_WET"; });
        Check(it != list.end() && it->group == "Combat", "the library reads the group");
        fs::remove_all(dir);
    }

    void Formatting() {
        Check(io::FormatDouble(1.0) == "1.0", "1.0 formats as 1.0");
        Check(io::FormatDouble(static_cast<float>(0.6)) == "0.60000002384185791", "float 0.6 widens like JsonUtil");
        Check(io::WriteStyled(nlohmann::json::array({ 1, 2 })) == "[ 1, 2 ]", "short arrays stay on one line");
        Check(io::WriteStyled(nlohmann::json::object()) == "{}", "empty object");
        Check(model::SanitizePresetName("B&H - Dragon") == "B_H_-_Dragon", "sanitize matches MTF");
        Check(model::SanitizePresetName(std::string(40, 'a')).size() == 32, "sanitize caps at 32");
        Check(model::FormatHexColor(0xAD0073) == "#AD0073", "hex color format");
        Check(model::ParseHexColor(nlohmann::json("#cc0033"), 0) == 0xCC0033, "hex color parse");
    }

    void Catalogs(const fs::path& fixtures) {
        model::Catalogs cat;
        cat.Load(fixtures);
        Check(cat.plugins.size() >= 8, "plugin catalogs load");
        Check(cat.loadErrors.empty(), "fixture catalogs load cleanly" + (cat.loadErrors.empty() ? std::string{} : ": " + cat.loadErrors.front()));
        Check(!cat.packs.empty() && !cat.packs.front().entries.empty(), "visual pack loads");
        Check(cat.FindCondition("mtf.ostim:Excitement") != nullptr, "case-insensitive condition lookup");
        Check(cat.FindCondition("mtf.base:combat.in") != nullptr, "legacy condition key resolves through module map");
        Check(cat.FindEntry("mtf.lyru-1", "lyrudragonfront") != nullptr, "case-insensitive entry lookup");

        const auto* heartbeat = cat.FindWaveform("heartbeat");
        Check(heartbeat && std::abs(heartbeat->Sample(0.08) - 1.0) < 1e-9, "keyframe waveform peak");
        Check(heartbeat && std::abs(heartbeat->Sample(0.04) - 0.5) < 1e-9, "keyframe waveform lerp");
        model::Waveform cosine;
        Check(std::abs(cosine.Sample(0.5) - 1.0) < 1e-9 && std::abs(cosine.Sample(0.0)) < 1e-9, "built-in cosine");
        Check(std::abs(model::PulseMultiplier(cosine, 1.0, 70, 0.0, 0.0) - 0.3) < 1e-9, "pulse trough = 1 - depth");
        Check(std::abs(model::PulseMultiplier(cosine, 1.0, 70, 0.5, 1.2) - 0.3) < 1e-9, "pulse holds through pause");

        const auto dragon = model::PresetFromJson("B_H_-_DRAGON", *io::ReadJson(fixtures / "presets" / "B_H_-_DRAGON.json"));
        const auto summary = model::DescribeSlot(cat, dragon, 1);
        Check(summary.find("50") != std::string::npos, "tier summary includes threshold: " + summary);
        Check(model::DescribeVisual(cat, dragon, 1).find("(from Default)") != std::string::npos, "inherited visual is labelled");

        const auto issues = model::LintPreset(cat, dragon, {});
        bool shadow = false;
        for (const auto& i : issues) {
            shadow = shadow || (i.slot == 2 && i.message.find("never activate") != std::string::npos);
        }
        Check(shadow, "lint flags a higher threshold placed below a lower one");

        auto fixed = dragon;
        std::swap(fixed.slots[1], fixed.slots[2]);
        for (const auto& i : model::LintPreset(cat, fixed, {})) {
            Check(i.message.find("never activate") == std::string::npos, "no shadow once reordered: " + i.message);
        }

        auto rebased = model::NewPreset("Rebased", "Rebased");
        rebased.slots[0].packId = "other.pack";
        rebased.slots[0].entryId = "otherentry";
        rebased.slots[0].layers[0].tint = 0x123456;
        model::CopyTiers(rebased, dragon);
        Check(rebased.slots.size() == dragon.slots.size(), "copied tiers keep the source's tier count");
        Check(std::equal(dragon.slots.begin() + 1, dragon.slots.end(), rebased.slots.begin() + 1), "copied tiers match the source");
        Check(rebased.slots[0].packId == "other.pack" && rebased.slots[0].entryId == "otherentry" && rebased.slots[0].layers[0].tint == 0x123456,
            "copying tiers keeps the Default look");
        Check(rebased.slots[0].effects == dragon.slots[0].effects, "copying tiers takes Default's effects");
        Check(model::ResolveVisual(rebased, 1).packId == "other.pack", "inheriting tiers follow the new Default tattoo");

        const auto presets = cat.ListPresets(false);
        Check(presets.size() == 6, "lists the fixture presets");
        const auto usage = model::BuildUsage(cat, presets);
        Check(!usage.entries.empty(), "usage index finds tattoo entries");
        const auto* ostim = usage.Plugin("mtf.ostim");
        Check(ostim && !ostim->empty(), "usage index finds plugin users");
    }

    void Gradients(const fs::path& fixtures) {
        model::Catalogs cat;
        cat.Load(fixtures);
        const auto* below = cat.FindCondition("mtf.attributes:health.below");
        const auto* above = cat.FindCondition("mtf.attributes:health");
        Check(below && model::IsBelowCondition(*below), "health.below reads as a below condition");
        Check(above && !model::IsBelowCondition(*above), "health reads as an at-or-above condition");
        const auto conditions = model::GradientConditions(cat);
        Check(!conditions.empty() && model::IEquals(conditions.front().plugin->pluginId, "mtf.attributes"), "attribute conditions are listed first");

        model::GradientSpec spec;
        spec.conditionId = "mtf.attributes:health.below";
        spec.steps = 4;
        spec.tintStops = { { 0.0, 0xFF0000 }, { 1.0, 0x00FF00 } };
        spec.emissiveStops = { { 0.0, 0x0000FF }, { 1.0, 0xFFFFFF } };
        auto plan = model::PlanGradient(spec);
        Check(plan.tiers.size() == 4, "4 steps make 4 tiers");
        if (plan.tiers.size() == 4) {
            Check(plan.tiers[0].threshold == 20 && plan.tiers[3].threshold == 80, "below: thresholds rise from tier 1");
            Check(plan.tiers[0].t == 0.0 && plan.tiers[3].t == 0.75 && plan.defaultT == 1.0, "below: Default holds the top band");
        }
        spec.below = false;
        plan = model::PlanGradient(spec);
        if (plan.tiers.size() == 4) {
            Check(plan.tiers[0].threshold == 80 && plan.tiers[3].threshold == 20, "above: thresholds fall from tier 1");
            Check(plan.tiers[0].t == 1.0 && plan.tiers[3].t == 0.25 && plan.defaultT == 0.0, "above: Default holds the bottom band");
        }
        spec.steps = 500;
        plan = model::PlanGradient(spec);
        bool rising = true;
        for (std::size_t i = 1; i < plan.tiers.size(); ++i) {
            rising = rising && plan.tiers[i].threshold < plan.tiers[i - 1].threshold;
        }
        Check(plan.tiers.size() <= 100 && rising, "more steps than values merge equal thresholds");

        Check(model::SampleGradient(spec.tintStops, 0.0) == 0xFF0000 && model::SampleGradient(spec.tintStops, 1.0) == 0x00FF00, "gradient ends are the stops");
        const auto mid = model::SampleGradient(spec.tintStops, 0.5);
        Check(((mid >> 16) & 0xFF) > 0x80 && ((mid >> 8) & 0xFF) > 0x80 && (mid & 0xFF) < 0x50, "red to green passes through yellow");

        const auto dragon = model::PresetFromJson("B_H_-_DRAGON", *io::ReadJson(fixtures / "presets" / "B_H_-_DRAGON.json"));
        auto p = dragon;
        spec.below = true;
        spec.steps = 20;
        spec.emissiveMult = model::Ramp{ 0.5, 2.0 };
        spec.pulseRate = model::Ramp{ 3.0, 0.5 };
        spec.pulseDepth = model::Ramp{ 80.0, 20.0 };
        spec.pulsePause = model::Ramp{ 0.0, 1.2 };
        spec.lowWaveform = "heartbeat";
        model::ApplyGradient(cat, p, spec, model::kMaxSlotsFallback);
        Check(p.slots.size() == 21, "20 steps make Default plus 20 tiers");
        Check(p.slots[0].packId == dragon.slots[0].packId && p.slots[0].effects == dragon.slots[0].effects, "Default keeps its tattoo and effects");
        Check(p.slots[0].layers[0].tint == 0x00FF00 && p.slots[1].layers[0].tint == 0xFF0000, "Default and tier 1 take the end tints");
        Check(p.slots[0].layers[0].emissive == 0xFFFFFF && p.slots[1].layers[0].emissive == 0x0000FF, "glow colors follow their own stops");

        auto glowOnly = dragon;
        auto glowSpec = spec;
        glowSpec.tintStops.clear();
        model::ApplyGradient(cat, glowOnly, glowSpec, model::kMaxSlotsFallback);
        Check(glowOnly.slots[1].layers[0].tint == dragon.slots[0].layers[0].tint && glowOnly.slots[1].layers[0].emissive == 0x0000FF,
            "without tint stops, tiers keep Default's tint");
        Check(std::abs(p.slots[1].layers[0].emissiveMult - 0.5) < 1e-9 && std::abs(p.slots[0].layers[0].emissiveMult - 2.0) < 1e-9, "glow ramp");
        Check(p.slots[1].pulse.rate == 3.0 && p.slots[1].pulse.depth == 80 && p.slots[1].pulse.pause == 0.0, "tier 1 takes the low-end pulse");
        Check(p.slots[0].pulse.rate == 0.5 && p.slots[0].pulse.depth == 20 && p.slots[0].pulse.pause == static_cast<float>(1.2),
            "Default takes the high-end pulse");
        Check(p.slots[6].pulse.waveform == "heartbeat" && p.slots[7].pulse.waveform == dragon.slots[0].pulse.waveform,
            "the low-end waveform stops at its cutoff");
        bool inherit = true;
        for (std::size_t i = 1; i < p.slots.size(); ++i) {
            inherit = inherit && p.slots[i].packId.empty() && p.slots[i].effects.empty() && p.slots[i].Configured();
        }
        Check(inherit, "generated tiers inherit Default's tattoo");
        for (const auto& issue : model::LintPreset(cat, p, {})) {
            Check(issue.severity == model::Severity::Info, "no warnings on a generated gradient: " + issue.message);
        }
        Check(model::PresetFromJson(p.name, nlohmann::json::parse(io::WriteStyled(model::PresetToJson(p)))) == p, "20-tier preset round-trips");

        auto capped = dragon;
        model::ApplyGradient(cat, capped, spec, model::kSlotCount);
        Check(capped.slots.size() == model::kSlotCount, "the tier cap limits the steps");

        auto lint = p;
        lint.slots.resize(12);
        model::LintContext ctx;
        ctx.maxSlots = 10;
        bool past = false;
        for (const auto& issue : model::LintPreset(cat, lint, ctx)) {
            past = past || (issue.slot == 10 && issue.severity == model::Severity::Warning);
        }
        Check(past, "lint flags tiers past iMaxConditions");

        model::GradientSettings settings;
        settings.conditionId = "mtf.attributes:health.below";
        settings.steps = 6;
        settings.tintColors = { 0xFF0000, 0x00FF00 };
        settings.pulseRate = true;
        settings.lowWave = true;
        auto made = dragon;
        model::ApplyGradient(cat, made, model::SpecFromSettings(settings), model::kMaxSlotsFallback);
        made.gradient = model::GradientSettingsToJson(settings, model::TiersFingerprint(made));
        const auto reloaded = model::PresetFromJson(made.name, nlohmann::json::parse(io::WriteStyled(model::PresetToJson(made))));
        Check(reloaded == made, "gradient settings survive a save");
        const auto back = model::GradientSettingsFromJson(reloaded.gradient);
        Check(back && *back == settings, "gradient settings read back unchanged");
        Check(!model::GradientTiersEdited(reloaded), "a saved gradient's tiers match their fingerprint");
        auto edited = reloaded;
        edited.slots[2].layers[0].tint = 0x123456;
        Check(model::GradientTiersEdited(edited), "editing a generated tier is noticed");
        auto newBase = reloaded;
        newBase.slots[0].packId = "mtf.lyru-1";
        Check(!model::GradientTiersEdited(newBase), "changing Default's tattoo isn't an edit to the tiers");
        Check(!model::PresetToJson(dragon).contains(model::kGradientKey), "presets without gradient settings write no key");

        auto copied = dragon;
        model::CopyTiers(copied, made);
        Check(copied.gradient == made.gradient, "copied tiers bring their gradient settings");

        const auto inferred = model::InferGradient(cat, made);
        Check(inferred && inferred->below && inferred->steps == 6 && inferred->lo == 0 && inferred->hi == 100, "inference reads the condition and range");
        Check(inferred && inferred->tint && inferred->tintColors == std::vector<std::uint32_t>{ 0xFF0000, 0x00FF00 }, "inference reads the end colors");
        Check(inferred && inferred->pulseRate && inferred->rateLow == 3.0f && inferred->rateHigh == 0.5f, "inference reads the pulse ramp");
        Check(inferred && inferred->lowWave && inferred->lowWaveform == "heartbeat", "inference reads the low-end pulse shape");
        auto mixed = made;
        mixed.slots[3].conditions.front().pluginId = "mtf.attributes:health";
        Check(!model::InferGradient(cat, mixed), "tiers on mixed conditions aren't read as a gradient");

        model::GradientSettings bodySettings;
        bodySettings.conditionId = "mtf.attributes:health.below";
        bodySettings.steps = 4;
        model::EffectRamp scale;
        scale.key = "test.ramp:size";
        scale.low = { std::int64_t{ 150 }, std::int64_t{ 5 }, std::int64_t{ 0 }, std::int64_t{ 0 }, std::int64_t{ 0 } };
        scale.high = { std::int64_t{ 100 }, std::int64_t{ 5 }, std::int64_t{ 0 }, std::int64_t{ 0 }, std::int64_t{ 0 } };
        model::EffectRamp shape;
        shape.key = "test.ramp:shape";
        shape.low = { std::string("a"), std::int64_t{ 100 }, std::int64_t{ 5 }, std::int64_t{ 0 }, std::int64_t{ 0 } };
        shape.high = { std::string("b"), std::int64_t{ 20 }, std::int64_t{ 5 }, std::int64_t{ 0 }, std::int64_t{ 0 } };
        bodySettings.effects = { scale, shape };
        auto body = dragon;
        model::ApplyGradient(cat, body, model::SpecFromSettings(bodySettings), model::kMaxSlotsFallback);
        auto fxParam = [&](int slot, std::size_t fx, int param) { return body.slots[slot].effects[fx].params[param]; };
        const auto defaultFx = dragon.slots[0].effects.size();
        const bool fourTiers = body.slots[4].Configured() && !body.slots[5].Configured();
        Check(fourTiers && body.slots[1].effects.size() == 2 && body.slots[4].effects.size() == 2 && body.slots[5].effects.empty(),
            "every tier gets the ramped effects");
        if (fourTiers && body.slots[4].effects.size() == 2 && body.slots[0].effects.size() == defaultFx + 2) {
            Check(model::ParamInt(fxParam(1, 0, 0)) == 150 && model::ParamInt(fxParam(4, 0, 0)) == 115, "effect sliders ramp and snap to their step");
            Check(model::ParamInt(fxParam(2, 1, 1)) == 80 && model::ParamInt(fxParam(4, 1, 1)) == 40, "each slider ramps on its own");
            Check(model::ParamStr(fxParam(4, 1, 0)) == "a", "menu parameters keep the low end's choice");
            Check(model::ParamInt(fxParam(0, defaultFx, 0)) == 100 && model::ParamInt(fxParam(0, defaultFx + 1, 1)) == 20,
                "Default gets the effects at its end of the range");
            Check(std::equal(dragon.slots[0].effects.begin(), dragon.slots[0].effects.end(), body.slots[0].effects.begin()), "Default keeps its other effects");
        } else {
            Check(false, "Default gets the ramped effects added");
        }
        auto again = body;
        model::ApplyGradient(cat, again, model::SpecFromSettings(bodySettings), model::kMaxSlotsFallback);
        Check(again.slots[0].effects == body.slots[0].effects, "making the tiers again replaces Default's ramped effects");
        for (const auto& issue : model::LintPreset(cat, body, {})) {
            Check(issue.severity == model::Severity::Info, "no warnings on a gradient with effects: " + issue.message);
        }

        body.gradient = model::GradientSettingsToJson(bodySettings, model::TiersFingerprint(body));
        const auto bodyReloaded = model::PresetFromJson(body.name, nlohmann::json::parse(io::WriteStyled(model::PresetToJson(body))));
        const auto bodyBack = model::GradientSettingsFromJson(bodyReloaded.gradient);
        Check(bodyBack && *bodyBack == bodySettings, "effect ramps survive a save");
        Check(!model::GradientTiersEdited(bodyReloaded), "a gradient with effects matches its fingerprint");
        auto bodyEdited = bodyReloaded;
        bodyEdited.slots[2].effects[0].params[0] = std::int64_t{ 145 };
        Check(model::GradientTiersEdited(bodyEdited), "editing a generated effect is noticed");

        auto bodyBare = body;
        bodyBare.gradient = nullptr;
        const auto bodyInferred = model::InferGradient(cat, bodyBare);
        Check(bodyInferred && bodyInferred->effects.size() == 2 && bodyInferred->effectsOnDefault, "inference reads the effects");
        if (bodyInferred && bodyInferred->effects.size() == 2) {
            const auto& s = bodyInferred->effects[0];
            const auto& b = bodyInferred->effects[1];
            Check(model::ParamInt(s.low[0]) == 150 && model::ParamInt(s.high[0]) == 100, "inference reads an effect ramp's ends");
            Check(model::ParamStr(b.low[0]) == "a" && model::ParamInt(b.low[1]) == 100 && model::ParamInt(b.high[1]) == 20, "inference reads every parameter");
        }
        auto tiersOnly = dragon;
        bodySettings.effectsOnDefault = false;
        model::ApplyGradient(cat, tiersOnly, model::SpecFromSettings(bodySettings), model::kMaxSlotsFallback);
        Check(tiersOnly.slots[0].effects == dragon.slots[0].effects, "Default can be left without the effects");
        const auto tiersOnlyInferred = model::InferGradient(cat, tiersOnly);
        Check(tiersOnlyInferred && !tiersOnlyInferred->effectsOnDefault && tiersOnlyInferred->effects.size() == 2 &&
                  model::ParamInt(tiersOnlyInferred->effects[1].high[1]) == 20,
            "without Default, inference extends the ramp from the outer tiers");

        model::GradientSettings hairSettings;
        hairSettings.conditionId = "mtf.attributes:health.below";
        hairSettings.steps = 4;
        model::EffectRamp hairRamp;
        hairRamp.key = "test.ramp:hair";
        hairRamp.low = { std::int64_t{ 0xFF0000 }, std::int64_t{ 0 }, std::int64_t{ 0 }, std::int64_t{ 0 }, std::int64_t{ 0 } };
        hairRamp.high = { std::int64_t{ 0x0000FF }, std::int64_t{ 20 }, std::int64_t{ 0 }, std::int64_t{ 0 }, std::int64_t{ 0 } };
        hairSettings.effects = { hairRamp };
        auto hair = dragon;
        model::ApplyGradient(cat, hair, model::SpecFromSettings(hairSettings), model::kMaxSlotsFallback);
        const bool hairTiers = hair.slots[4].Configured() && hair.slots[3].effects.size() == 1 && hair.slots[0].effects.size() == defaultFx + 1;
        Check(hairTiers, "every tier gets the color effect");
        if (hairTiers) {
            auto hairParam = [&](int slot, std::size_t fx, int param) { return model::ParamInt(hair.slots[slot].effects[fx].params[param]); };
            Check(hairParam(1, 0, 0) == 0xFF0000 && hairParam(0, defaultFx, 0) == 0x0000FF, "effect colors run from the low-end color to the high-end color");
            Check(hairParam(3, 0, 0) == static_cast<std::int64_t>(model::SampleGradient({ { 0.0, 0xFF0000 }, { 1.0, 0x0000FF } }, 0.5)) &&
                      hairParam(3, 0, 0) != 0xFF0000 && hairParam(3, 0, 0) != 0x0000FF,
                "effect colors blend between the ends");
            Check(hairParam(3, 0, 1) == 10, "a slider beside a color still ramps");
        }
        hair.gradient = model::GradientSettingsToJson(hairSettings, model::TiersFingerprint(hair));
        const auto hairReloaded = model::PresetFromJson(hair.name, nlohmann::json::parse(io::WriteStyled(model::PresetToJson(hair))));
        const auto hairBack = model::GradientSettingsFromJson(hairReloaded.gradient);
        Check(hairBack && *hairBack == hairSettings, "color ramps survive a save");
        Check(!model::GradientTiersEdited(hairReloaded), "a gradient with a color effect matches its fingerprint");
        auto hairBare = hair;
        hairBare.gradient = nullptr;
        const auto hairInferred = model::InferGradient(cat, hairBare);
        Check(hairInferred && hairInferred->effects.size() == 1 && model::ParamInt(hairInferred->effects[0].low[0]) == 0xFF0000 &&
                  model::ParamInt(hairInferred->effects[0].high[0]) == 0x0000FF,
            "inference reads a color ramp's ends");

        auto trimmed = dragon;
        trimmed.slots.resize(11, model::DefaultSlot());
        model::TrimTrailingEmptySlots(trimmed);
        Check(trimmed.slots.size() == model::kSlotCount, "empty trailing tiers are trimmed down to the MCM's count");
    }

    void AtomicWrite() {
        const auto dir = fs::temp_directory_path() / "mtfui_tests";
        fs::remove_all(dir);
        fs::create_directories(dir);
        const auto file = dir / "atomic.json";
        Check(io::WriteTextAtomic(file, "one"), "atomic write creates");
        Check(io::WriteTextAtomic(file, "two"), "atomic write replaces");
        Check(io::ReadText(file).value_or("") == "two", "atomic write content");
        Check(!fs::exists(dir / "atomic.json.tmp"), "atomic write leaves no temp file");

        const auto backups = dir / "backups";
        for (int i = 0; i < 3; ++i) {
            Check(io::Backup(file, backups, 2), "backup");
        }
        Check(io::ListBackups(backups).size() == 1, "identical backups are skipped");
        for (const char* text : { "three", "four", "five" }) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            io::WriteTextAtomic(file, text);
            Check(io::Backup(file, backups, 2), std::string("backup of ") + text);
        }
        const auto list = io::ListBackups(backups);
        Check(list.size() == 2, "backups are pruned to keep=2, found " + std::to_string(list.size()));
        Check(!list.empty() && list.front().stem == "atomic", "backup stem is the file name");
        Check(!list.empty() && io::ReadText(list.front().path).value_or("") == "five", "newest backup first");
        Check(list.size() == 2 && list.front().stamp > list.back().stamp, "backups sorted newest first");
        Check(io::Backup(dir / "missing.json", backups, 2), "backing up a missing file is a no-op success");

        std::string error;
        Check(!io::ReadJson(dir / "nothing.json", &error) && !error.empty(), "missing file reports an error");
        io::WriteTextAtomic(dir / "bad.json", "{ \"a\": 1,, }");
        error.clear();
        Check(!io::ReadJson(dir / "bad.json", &error) && !error.empty(), "malformed JSON reports an error: " + error);
        fs::remove_all(dir);
    }

    model::ConditionItem Cond(const std::string& id, std::int64_t value = 0) {
        model::ConditionItem c;
        c.pluginId = id;
        c.param = value;
        return c;
    }

    bool HasIssue(const std::vector<model::LintIssue>& issues, int slot, const std::string& text) {
        return std::any_of(issues.begin(), issues.end(), [&](const model::LintIssue& i) { return i.slot == slot && i.message.find(text) != std::string::npos; });
    }

    void LintRules(const fs::path& fixtures) {
        model::Catalogs cat;
        cat.Load(fixtures);
        const auto excite = [](std::int64_t v) { return Cond("mtf.ostim:Excitement", v); };
        const auto combat = Cond("mtf.combat:combat.in");

        auto shadowed = [&](int earlierOp, std::vector<model::ConditionItem> earlier, int laterOp, std::vector<model::ConditionItem> later) {
            auto p = model::NewPreset("T", "T");
            p.slots[1].op = earlierOp;
            p.slots[1].conditions = std::move(earlier);
            p.slots[2].op = laterOp;
            p.slots[2].conditions = std::move(later);
            return HasIssue(model::LintPreset(cat, p, {}), 2, "never activate");
        };
        Check(shadowed(0, { excite(50) }, 0, { excite(80), combat }), "AND tier with a lower bound shadows a stricter AND tier");
        Check(!shadowed(0, { excite(50), combat }, 0, { excite(80) }), "AND tier with an extra condition does not shadow");
        Check(shadowed(1, { excite(50), combat }, 0, { combat }), "OR tier shadows a tier that needs one of its branches");
        Check(!shadowed(0, { excite(50) }, 1, { excite(80), combat }), "a later OR tier can still activate through another branch");
        Check(shadowed(1, { excite(50), combat }, 1, { excite(80), combat }), "OR tier covering every later branch shadows it");
        Check(!shadowed(0, { excite(80) }, 0, { excite(50) }), "a higher bound above a lower one is fine");

        const auto dragon = model::PresetFromJson("B_H_-_DRAGON", *io::ReadJson(fixtures / "presets" / "B_H_-_DRAGON.json"));
        const auto issues = model::LintPreset(cat, dragon, {});
        const auto shadow = std::find_if(issues.begin(), issues.end(), [](const model::LintIssue& i) { return i.message.find("never activate") != std::string::npos; });
        Check(shadow != issues.end() && shadow->fix.kind == model::LintFix::Kind::MoveAbove && shadow->fix.targetSlot == 1,
            "shadowed tier offers moving above the tier that hides it");
        Check(shadow != issues.end() && shadow->tab == model::LintTab::Condition, "shadow issue points at the Condition tab");
        auto fixed = dragon;
        Check(model::MoveTier(fixed, 2, 1), "MoveTier moves a tier up");
        Check(!HasIssue(model::LintPreset(cat, fixed, {}), 1, "never activate") && !HasIssue(model::LintPreset(cat, fixed, {}), 2, "never activate"),
            "applying the fix clears the shadow");
        Check(!model::MoveTier(fixed, 0, 1) && !model::MoveTier(fixed, 1, 0) && !model::MoveTier(fixed, 1, 99), "MoveTier never moves Default or out of range");

        auto noCond = model::NewPreset("T", "T");
        noCond.slots[1].effects.push_back({});
        Check(HasIssue(model::LintPreset(cat, noCond, {}), 1, "no condition"), "content without a condition is flagged");

        auto missing = model::NewPreset("T", "T");
        missing.slots[1].conditions = { Cond("mtf.nothing:here") };
        missing.slots[1].effects.push_back({ "mtf.nothing:fx" });
        missing.slots[0].packId = "mtf.nopack";
        missing.slots[0].entryId = "x";
        const auto missingIssues = model::LintPreset(cat, missing, {});
        Check(HasIssue(missingIssues, 1, "is not installed; this tier"), "missing condition is an error");
        Check(HasIssue(missingIssues, 1, "Effect 'mtf.nothing:fx' is not installed"), "missing effect is an error");
        Check(HasIssue(missingIssues, 0, "Tattoo pack 'mtf.nopack'"), "missing pack is an error");

        model::LintContext disabled;
        disabled.pluginEnabled = [](const std::string& pid) { return !model::IEquals(pid, "mtf.ostim"); };
        const auto off = model::LintPreset(cat, dragon, disabled);
        const auto offIssue = std::find_if(off.begin(), off.end(), [](const model::LintIssue& i) { return i.fix.kind == model::LintFix::Kind::EnablePlugin; });
        Check(offIssue != off.end() && model::IEquals(offIssue->fix.pluginId, "mtf.ostim"), "disabled plugin offers enabling it");

        auto pulse = model::NewPreset("T", "T");
        pulse.slots[0].pulse.depth = 50;
        pulse.slots[0].pulse.waveform = "nonexistent";
        const auto pulseIssues = model::LintPreset(cat, pulse, {});
        Check(HasIssue(pulseIssues, 0, "rate is 0"), "pulse depth without rate is flagged");
        Check(HasIssue(pulseIssues, 0, "Waveform 'nonexistent'"), "missing waveform is flagged");
        Check(std::all_of(pulseIssues.begin(), pulseIssues.end(), [](const model::LintIssue& i) { return i.slot != 0 || i.tab == model::LintTab::Pulse; }),
            "pulse issues point at the Pulse tab");

        // Only the layers the tattoo uses count: a one-texture tattoo with layer 1 hidden is invisible, whatever layer 2 says.
        auto clear = dragon;
        const auto* entry = cat.FindEntry(clear.slots[0].packId, clear.slots[0].entryId);
        if (entry && entry->textures.size() == 1) {
            clear.slots[0].layers[0].alpha = 0;
            clear.slots[0].layers[1].alpha = 100;
            Check(HasIssue(model::LintPreset(cat, clear, {}), 0, "layer is fully transparent"), "transparent check uses the tattoo's layers only");
            clear.slots[0].layers[0].alpha = 10;
            Check(!HasIssue(model::LintPreset(cat, clear, {}), 0, "transparent"), "a visible layer clears the transparent check");
        }

        auto badName = model::NewPreset("bad name!", "");
        const auto nameIssues = model::LintPreset(cat, badName, {});
        Check(HasIssue(nameIssues, -1, "File name"), "invalid file name is an error");
        Check(HasIssue(nameIssues, -1, "Display name is empty"), "empty display name is noted");
    }

    void LookAndDescribe(const fs::path& fixtures) {
        model::Catalogs cat;
        cat.Load(fixtures);
        auto p = model::PresetFromJson("B_H_-_DRAGON", *io::ReadJson(fixtures / "presets" / "B_H_-_DRAGON.json"));

        // Tier 1 inherits Default's tattoo; copying its look onto tier 2 keeps inheriting, onto Default it is explicit.
        p.slots[1].layers[0].tint = 0x123456;
        model::CopyLook(p, 1, 2);
        Check(p.slots[2].packId.empty() && p.slots[2].layers[0].tint == 0x123456, "look copied tier to tier keeps inheriting");
        auto withNone = p;
        withNone.slots[0].packId.clear();
        model::CopyLook(withNone, 0, 3);
        Check(withNone.slots[3].packId == model::kNoTexture, "copying an empty Default onto a tier hides the tattoo");
        p.slots[3].packId = "mtf.lyru-1";
        p.slots[3].entryId = "other";
        model::CopyLook(p, 3, 0);
        Check(p.slots[0].packId == "mtf.lyru-1" && p.slots[0].entryId == "other", "copying onto Default takes the tattoo");

        auto tinted = model::NewPreset("T", "T");
        tinted.slots[0].packId = "mtf.lyru-1";
        tinted.slots[0].entryId = "LyruDragonFront";
        tinted.slots[0].layers[0].tint = 0xFF0000;
        tinted.slots[0].layers[0].emissiveMult = 1.0;
        tinted.slots[0].layers[0].emissive = 0x00FF00;
        const auto summary = model::DescribeSlot(cat, tinted, 0);
        Check(summary.find("tinted") != std::string::npos && summary.find("glowing") != std::string::npos, "summary names tint and glow: " + summary);
        Check(model::DescribeSlot(cat, model::NewPreset("T", "T"), 1) == "Unused", "unconfigured tier is Unused");

        const auto* exc = cat.FindCondition("mtf.ostim:Excitement");
        if (exc) {
            model::ConditionItem c;
            model::ApplyConditionDefaults(*exc, c);
            Check(c.param == exc->params[0].def, "condition defaults come from the catalog");
        }
        const model::PluginCatalog* owner = nullptr;
        for (const auto& plugin : cat.plugins) {
            for (const auto& e : plugin.effects) {
                if (!owner && e.ParamCount() > 0) {
                    owner = &plugin;
                    model::Effect fx;
                    model::ApplyEffectDefaults(e, fx);
                    Check(fx.params[0] == e.params[0].def, "effect defaults come from the catalog");
                }
            }
        }
        Check(owner != nullptr, "fixtures have an effect with parameters");
    }

    void Waveforms() {
        model::Waveform w;
        w.kind = model::Waveform::Kind::Triangle;
        Check(std::abs(w.Sample(0.25) - 0.5) < 1e-9 && std::abs(w.Sample(0.5) - 1.0) < 1e-9 && std::abs(w.Sample(0.75) - 0.5) < 1e-9, "triangle");
        w.kind = model::Waveform::Kind::Square;
        w.shape = 0.3;
        Check(w.Sample(0.2) == 1.0 && w.Sample(0.5) == 0.0, "square duty cycle");
        w.kind = model::Waveform::Kind::Sawtooth;
        Check(std::abs(w.Sample(1.25) - 0.25) < 1e-9, "phase wraps above 1");
        w.kind = model::Waveform::Kind::Cos;
        Check(std::abs(w.Sample(-0.5) - 1.0) < 1e-9, "phase wraps below 0");
        w.kind = model::Waveform::Kind::Keyframes;
        Check(w.Sample(0.5) == 0.0, "empty keyframes are flat");
        w.points = { { 0.2, 0.4 }, { 0.2, 0.9 }, { 0.6, 0.1 } };
        Check(w.Sample(0.1) == 0.4 && w.Sample(0.9) == 0.1, "keyframes hold their ends");
        Check(std::isfinite(w.Sample(0.2)), "zero-length keyframe span does not divide by zero");
        Check(std::abs(model::PulseMultiplier(w, 0.0, 50, 0.0, 3.0) - 1.0) < 1e-9, "rate 0 does not pulse");
    }

    void Params() {
        model::ParamSpec slider;
        slider.kind = model::ParamKind::Slider;
        Check(model::ParamInt(slider.Coerce(model::ParamValue{ std::string("42") })) == 42, "slider coerces a stored string");
        Check(std::holds_alternative<std::int64_t>(slider.Coerce(model::ParamValue{ std::string("7") })), "slider writes an int");
        model::ParamSpec menu;
        menu.kind = model::ParamKind::Menu;
        Check(model::ParamStr(menu.Coerce(model::ParamValue{ std::int64_t{ 3 } })) == "3", "menu coerces a stored int");

        Check(model::SliderPrintfFormat("") == "%d", "empty slider format");
        Check(model::SliderPrintfFormat("{0}% aroused") == "%d%% aroused", "percent signs are escaped");
        Check(model::SliderPrintfFormat("%d m") == "%d m", "printf-style placeholder is kept");
        Check(model::SliderPrintfFormat("%s {0} %n") == "%%s %d %%n", "other conversions are neutralized");
        Check(model::SliderPrintfFormat("meters") == "%d meters", "format without a placeholder gets one");
        Check(model::SliderPrintfFormat("{0} {0}") == "%d {0}", "only one conversion");

        const auto taken = [](const std::string& n) { return n == "Dragon" || n == "Dragon_2"; };
        Check(model::NextFreeName("Dragon", taken) == "Dragon_3", "next free name");
        Check(model::NextFreeName("Free", taken) == "Free", "free name kept");
        const std::string longName(32, 'a');
        Check(model::NextFreeName(longName, [&](const std::string& n) { return n == longName; }).size() == 32, "suffix stays within 32 characters");

        Check(model::MatchesSearch("Lyru Dragon Front", "dragon lyru"), "search words in any order");
        Check(!model::MatchesSearch("Lyru Dragon Front", "dragon back"), "every search word must match");
        Check(model::MatchesSearch("anything", "  "), "blank search matches");

        std::string error;
        Check(!model::ParsePresetText("not json", &error) && !error.empty(), "clipboard import rejects non-JSON");
        Check(!model::ParsePresetText("{\"a\":1}", &error), "clipboard import rejects non-presets");
        Check(model::ParsePresetText("{\"slot\":[]}", &error).has_value(), "clipboard import accepts a preset");

        const auto catalogFile = fs::temp_directory_path() / "mtfui_lookup_catalog.json";
        std::ofstream(catalogFile) << R"({"pluginid":"t","effects":[{"id":"e","param1":{"label":"Spell","text":true,"lookup":"spell","default":"Skyrim.esm|0x012FCD"}}]})";
        const auto catalog = model::LoadPluginCatalog(catalogFile);
        fs::remove(catalogFile);
        Check(catalog && catalog->effects.size() == 1, "a catalog with a lookup param loads");
        if (!catalog || catalog->effects.empty()) {
            return;
        }
        const auto& spell = catalog->effects[0].params[0];
        Check(spell.kind == model::ParamKind::Lookup && spell.lookup == "spell", "lookup wins over text");
        Check(spell.IsString() && model::ParamStr(spell.def) == "Skyrim.esm|0x012FCD", "a lookup stores its default as a string");
        Check(spell.Display(spell.def) == "Skyrim.esm|0x012FCD", "without the game's list a lookup shows its raw value");
        model::SetLookupResolver([](std::string_view kind, std::string_view value) {
            if (kind == "spell" && value == "Skyrim.esm|0x012FCD") {
                return model::LookupResult{ model::LookupState::Found, "Flames" };
            }
            return model::LookupResult{ model::LookupState::Missing, {} };
        });
        Check(spell.Display(spell.def) == "Flames", "a found lookup shows its name");
        Check(spell.Display(model::ParamValue{ std::string("Gone.esp|0x800") }) == "Gone.esp|0x800", "a missing lookup shows its raw value");
        Check(spell.Display(model::ParamValue{ std::string() }) == "(none)", "an empty lookup shows none");
        model::SetLookupResolver(nullptr);
    }

    std::vector<std::uint8_t> DdsHeader(std::uint32_t w, std::uint32_t h, std::uint32_t mips, const char* fourcc, std::uint32_t dxgi = 0) {
        std::vector<std::uint8_t> d(4 + 124 + (dxgi ? 20 : 0), 0);
        auto put = [&](std::size_t at, std::uint32_t v) { std::memcpy(d.data() + at, &v, 4); };
        std::memcpy(d.data(), "DDS ", 4);
        put(4, 124);
        put(4 + 4, 0x1007 | (mips > 1 ? 0x20000u : 0u));
        put(4 + 8, h);
        put(4 + 12, w);
        put(4 + 24, mips);
        put(4 + 76, 0x4);
        std::memcpy(d.data() + 4 + 80, dxgi ? "DX10" : fourcc, 4);
        if (dxgi) {
            put(4 + 124, dxgi);
            put(4 + 124 + 4, 3);  // 2D
            put(4 + 124 + 12, 1);  // array size
        }
        return d;
    }

    void Dds() {
        std::size_t skip = 0, keep = 0;
        auto bc1 = io::ShrinkDds(DdsHeader(256, 256, 9, "DXT1"), 64, &skip, &keep);
        Check(bc1.has_value(), "BC1 header shrinks");
        Check(skip == 32768 + 8192, "BC1 skips the two large mips, skipped " + std::to_string(skip));
        Check(keep == 2048 + 512 + 128 + 32 + 8 + 8 + 8, "BC1 keeps the rest, kept " + std::to_string(keep));
        if (bc1) {
            std::uint32_t w = 0, mips = 0;
            std::memcpy(&w, bc1->data() + 4 + 12, 4);
            std::memcpy(&mips, bc1->data() + 4 + 24, 4);
            Check(w == 64 && mips == 7, "BC1 header rewritten to 64 px and 7 mips");
        }

        auto bc7 = io::ShrinkDds(DdsHeader(128, 128, 2, nullptr, 98), 64, &skip, &keep);
        Check(bc7 && bc7->size() == 4 + 124 + 20, "BC7 keeps the DX10 header");
        Check(skip == 16384 && keep == 4096, "BC7 mip sizes");

        auto small = io::ShrinkDds(DdsHeader(32, 32, 1, "DXT5"), 64, &skip, &keep);
        Check(small && skip == 0 && keep == 1024, "small texture is kept whole");

        auto truncated = DdsHeader(128, 128, 2, nullptr, 98);
        truncated.resize(4 + 124);
        Check(!io::ShrinkDds(truncated, 64, &skip, &keep), "DX10 header cut short is rejected");
        Check(!io::ShrinkDds(std::vector<std::uint8_t>(10, 0), 64, &skip, &keep), "truncated header is rejected");
        auto cube = DdsHeader(64, 64, 1, "DXT1");
        const std::uint32_t caps2 = 0x200;
        std::memcpy(cube.data() + 4 + 108, &caps2, 4);
        Check(!io::ShrinkDds(cube, 64, &skip, &keep), "cubemap is rejected");
        Check(!io::ShrinkDds(DdsHeader(64, 64, 1, "ZZZZ"), 64, &skip, &keep), "unknown format is rejected");
    }

    void Settings() {
        const auto dir = fs::temp_directory_path() / "mtfui_settings_test";
        fs::remove_all(dir);
        io::UiSettings s;
        s.favorites = { "a/b" };
        s.recents = { "c/d", "e/f" };
        s.pauseGame = false;
        s.thumbSize = 150;
        s.panelOpacity = 40;
        s.panels["tiers"] = { 1, 2, 300, 400, true };
        s.lastPreset = "Dragon";
        s.previewActors = { 0x14, 0xABC };
        s.heldActors = { 0x1234, 0x5678 };
        Check(s.Save(dir / "settings.json"), "settings save");
        io::UiSettings r;
        r.Load(dir / "settings.json");
        Check(r.favorites == s.favorites && r.recents == s.recents && r.pauseGame == s.pauseGame && r.thumbSize == s.thumbSize &&
                  r.panelOpacity == s.panelOpacity && r.lastPreset == s.lastPreset && r.previewActors == s.previewActors && r.heldActors == s.heldActors,
            "settings round-trip");
        Check(r.panels.contains("tiers") && r.panels["tiers"].w == 300 && r.panels["tiers"].open, "panel layout round-trip");

        io::WriteTextAtomic(dir / "bad.json", R"({"thumbSize":"big","pauseGame":3,"favorites":{"x":1},"panelOpacity":1e99,"lastPreset":7})");
        io::UiSettings bad;
        bad.Load(dir / "bad.json");
        const io::UiSettings defaults;
        Check(bad.thumbSize == defaults.thumbSize && bad.pauseGame == defaults.pauseGame && bad.favorites.empty() && bad.panelOpacity == defaults.panelOpacity &&
                  bad.lastPreset.empty(),
            "wrong-typed settings fall back to defaults");
        io::WriteTextAtomic(dir / "broken.json", "{");
        io::UiSettings broken;
        broken.Load(dir / "broken.json");
        Check(broken.thumbSize == defaults.thumbSize, "unreadable settings load as defaults");
        fs::remove_all(dir);
    }

    void HiddenPresets(const fs::path& fixtures) {
        const auto dir = fs::temp_directory_path() / "mtfui_hidden_test";
        fs::remove_all(dir);
        fs::copy(fixtures, dir, fs::copy_options::recursive);
        auto j = *io::ReadJson(dir / "presets" / "riDDEN_WET.json");
        j["hidden"] = 1;
        io::WriteJsonStyled(dir / "presets" / "riDDEN_WET.json", j);
        model::Catalogs cat;
        cat.Load(dir);
        std::vector<model::PresetFileInfo> hidden;
        const auto shown = cat.ListPresets(false, &hidden);
        Check(shown.size() == 5, "hidden preset is left out of the list");
        Check(hidden.size() == 1 && hidden.front().name == "riDDEN_WET", "hidden preset is reported separately");
        Check(std::none_of(shown.begin(), shown.end(), [](const model::PresetFileInfo& i) { return i.json.is_null(); }), "listed presets keep their parsed JSON");

        io::WriteTextAtomic(dir / "plugins" / "broken.json", "{ not json");
        model::Catalogs withBroken;
        withBroken.Load(dir);
        Check(!withBroken.loadErrors.empty(), "a broken catalog file is reported");
        Check(withBroken.plugins.size() == cat.plugins.size(), "a broken catalog file doesn't stop the others loading");
        fs::remove_all(dir);
    }

    void OverlaySlots() {
        // 12 Body slots: the MCM preset wants 2 at start 0, Dragon has 3, Back has 1 but was left at an old base.
        model::AreaSlots a;
        a.total = 12;
        a.start = 0;
        a.mcmWant = 2;
        a.presets = { { "Dragon", 2, 3 }, { "Back", 8, 1 } };
        a.textures.assign(12, "");
        a.textures[0] = "mtf\\a.dds";
        a.textures[2] = "mtf\\dragon.dds";
        a.textures[8] = "mtf\\back.dds";
        a.textures[6] = "racemenu\\paint.dds";
        a.textures[11] = "racemenu\\top.dds";

        const auto now = model::CurrentSlots(a);
        Check(now.size() == 12, "one cell per RaceMenu slot");
        Check(now[0].use == model::SlotUse::Mcm && now[1].use == model::SlotUse::Mcm, "the MCM block sits at the start");
        Check(now[4].use == model::SlotUse::Preset && now[4].preset == "Dragon", "a preset fills its stored range");
        Check(now[8].use == model::SlotUse::Preset && now[8].preset == "Back", "a preset left at an old base shows where it is");
        Check(now[6].other && now[11].other && !now[2].other && !now[5].other, "only textures outside MTF's blocks are someone else's");

        auto plan = model::PlanStart(a, 0);
        Check(plan.fits && plan.needed == 6, "MCM block and both presets need 6 slots");
        Check(plan.cells[5].use == model::SlotUse::Preset && plan.cells[5].preset == "Back", "presets pack tight above the MCM block");
        Check(plan.covered.empty() && plan.exposed.size() == 2 && plan.exposed[0] == 6, "other overlays above MTF are exposed to the next preset");

        plan = model::PlanStart(a, 5);
        Check(plan.fits, "start 5 still fits in 12 slots");
        Check(plan.covered.size() == 1 && plan.covered[0] == 6, "moving onto another overlay reports it covered");
        Check(plan.cells[0].use == model::SlotUse::Free && plan.cells[0].texture.empty(), "MTF's old slots are freed in the plan");

        plan = model::PlanStart(a, 9);
        Check(!plan.fits && plan.needed == 6, "start 9 doesn't leave room for 6 slots");
        Check(model::McmLayersAt(a, 11) == 1, "the MCM block is capped to the slots left, like MTF does");

        plan = model::PlanStart(a, 7, "back");
        Check(plan.fits && plan.needed == 5, "a skipped preset (the live preview) is left out, ignoring case");

        Check(model::ListSlots({ 3 }) == "3" && model::ListSlots({ 3, 5 }) == "3 and 5" && model::ListSlots({ 3, 5, 7 }) == "3, 5 and 7", "slot lists read naturally");
    }

    void TranslationParsing() {
        // UTF-16 LE with a BOM, as Skyrim's own translation files are saved.
        const std::string utf8 = "$A\tCaf\xC3\xA9\r\n; not a key\n$B \tline\\none\\ttab\\\\\n$C\t\xF0\x9F\x90\x89\n$NoTab\n";
        std::string utf16 = "\xFF\xFE";
        for (std::size_t i = 0; i < utf8.size();) {
            const auto c = static_cast<unsigned char>(utf8[i]);
            std::uint32_t cp = c;
            int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
            if (extra) {
                cp = c & (0x3F >> extra);
            }
            for (int k = 1; k <= extra; ++k) {
                cp = (cp << 6) | (static_cast<unsigned char>(utf8[i + k]) & 0x3F);
            }
            i += extra + 1;
            auto put = [&](std::uint32_t u) {
                utf16 += static_cast<char>(u & 0xFF);
                utf16 += static_cast<char>(u >> 8);
            };
            if (cp >= 0x10000) {
                put(0xD800 + ((cp - 0x10000) >> 10));
                put(0xDC00 + ((cp - 0x10000) & 0x3FF));
            } else {
                put(cp);
            }
        }
        for (const auto& bytes : { utf8, utf16, "\xEF\xBB\xBF" + utf8 }) {
            const auto t = io::ParseTranslations(bytes);
            Check(t.size() == 3, "translation lines without a $key and a tab are skipped");
            Check(t.contains("$A") && t.at("$A") == "Caf\xC3\xA9", "accents survive the file encoding");
            Check(t.contains("$B") && t.at("$B") == "line\none\ttab\\", "escapes and a padded key");
            Check(t.contains("$C") && t.at("$C") == "\xF0\x9F\x90\x89", "surrogate pairs decode");
        }

        Check(io::PrintfSpecs("%d%% of %.1f s") == std::vector<std::string>{ "%d", "%.1f" }, "printf specs skip %%");

        auto& tr = io::Translations::Get();
        const std::string english = "$X_Fmt\t%d ms\n$Y\t{} of {}\n$Z\tPlain\n";
        tr.SetEnglish(english);
        const auto load = tr.Overlay("$X_Fmt\t%s ms\n$Y\t{1} sur {0}\n$Z\t100% s\xC3\xBBr\n$Gone\tx\n");
        Check(load.loaded == 2 && load.rejected == std::vector<std::string>{ "$X_Fmt" } && load.unknown == std::vector<std::string>{ "$Gone" },
            "a printf format that changes placeholders is kept in English, unknown keys ignored");
        Check(std::string(T("$X_Fmt")) == "%d ms" && std::string(T("$Z")) == "100% s\xC3\xBBr", "only _Fmt keys are checked as printf formats");
        Check(TF("$Y", 3, 5) == "5 sur 3", "translations can reorder placeholders");
        Check(std::string(T("$Missing")) == "$Missing", "an unknown key shows itself");
        tr.Overlay("$Y\t{} of {\n");
        Check(TF("$Y", 3, 5) == "3 of 5", "a broken format falls back to English");

        // The UI checks these against the menu font, swaps typography it lacks, and drops a script it can't draw.
        tr.SetEnglish(english);
        tr.Overlay("$Y\t{}\xC2\xA0sur\xC2\xA0{}\xE2\x80\xA6\n$Z\t\xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82 \xE2\x80\x94 ok\n");
        const auto cps = tr.ActiveCodepoints();
        Check(cps == std::vector<char32_t>{ 0xA0, 0x41F, 0x432, 0x435, 0x438, 0x440, 0x442, 0x2014, 0x2026 }, "the translation's non-ASCII characters, once each");
        for (const auto cp : { char32_t{ 0xA0 }, char32_t{ 0x2014 }, char32_t{ 0x2026 } }) {
            Check(!io::PlainStandIn(cp).empty(), "typography has a plain stand-in");
            tr.ReplaceInActive(cp, io::PlainStandIn(cp));
        }
        Check(io::PlainStandIn(0x41F).empty(), "letters have no stand-in");
        Check(TF("$Y", 3, 5) == "3 sur 5...", "stand-ins replace typography the font lacks");
        Check(std::string(T("$Z")) == "\xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82 - ok", "letters are kept when only typography is swapped");
        tr.DropActive();
        Check(std::string(T("$Z")) == "Plain" && tr.ActiveCodepoints().empty(), "dropping the translation leaves English");
    }

    // Magic Tattoos Spellbook's spells.json: the scripts read it with JsonUtil, so the layout and keys are fixed.
    void Spellbook() {
        model::SpellbookConfig c;
        auto& s = c.slots[3];
        s.name = "Mark of Ruin";
        s.preset = "ruin_mark";
        s.cast = model::CastType::Touch;
        s.hostile = false;
        s.cost = 12;
        s.school = model::School::Restoration;
        s.decay = 45.5;
        s.permanent = true;
        c.dispel = { "Cleanse", model::CastType::SelfInstant, 40, model::School::Conjuration };

        const auto j = model::SpellbookToJson(c);
        Check(j["string"]["slot3.preset"] == "ruin_mark" && j["int"]["slot3.cast"] == 2 && j["int"]["slot3.permanent"] == 1 &&
                  j["float"]["slot3.decay"] == 45.5 && j["string"]["dispel.name"] == "Cleanse",
            "spellbook config uses PapyrusUtil's typed sections and the keys the scripts read");
        const auto text = io::WriteStyled(j);
        Check(model::SpellbookFromJson(nlohmann::json::parse(text)) == c, "spellbook config survives a write and reload");
        Check(io::WriteStyled(model::SpellbookToJson(model::SpellbookFromJson(nlohmann::json::parse(text)))) == text,
            "spellbook config rewrites byte for byte");

        Check(model::SpellbookFromJson(nlohmann::json::object()) == model::SpellbookConfig{}, "a missing file gives the defaults");
        auto bad = j;
        bad["int"]["slot3.cast"] = 9;
        bad["int"]["slot3.cost"] = 99999;
        bad["float"]["slot3.decay"] = 0.0;
        bad["int"]["dispel.cast"] = 1;
        bad["string"]["slot3.preset"] = 5;
        const auto clamped = model::SpellbookFromJson(bad);
        Check(clamped.slots[3].cast == model::CastType::Ranged, "an unknown cast type keeps the default");
        Check(clamped.slots[3].cost == model::kSpellbookCostMax, "cost is clamped");
        Check(clamped.slots[3].decay == model::kDecayMin, "decay is clamped");
        Check(clamped.slots[3].preset.empty(), "a preset of the wrong type is ignored");
        Check(clamped.dispel.cast == model::CastType::SelfInstant, "a channeled Dispel becomes a self cast");
        Check(model::DispelVersion(model::CastType::Touch) == 1 && model::DispelVersion(model::CastType::Ranged) == 2 &&
                  model::DispelVersion(model::CastType::SelfInstant) == 0,
            "Dispel versions follow the ESP's order");
        Check(model::IsChanneled(model::CastType::Touch) && model::IsChanneled(model::CastType::SelfChannel) &&
                  !model::IsChanneled(model::CastType::Ranged),
            "touch and self channeled are the channeled cast types");

        model::SpellbookConfig shared;
        shared.slots[0].preset = "ruin_mark";
        shared.slots[5].preset = "ruin_mark";
        shared.slots[2].preset = "other";
        Check(model::DuplicatePresetSlot(shared, 0) == 5, "duplicate preset finds the other slot");
        Check(model::DuplicatePresetSlot(shared, 5) == 0, "duplicate preset is symmetric");
        Check(model::DuplicatePresetSlot(shared, 2) < 0, "a unique preset has no duplicate");
        Check(model::DuplicatePresetSlot(shared, 1) < 0, "an empty preset has no duplicate");
    }

    // FormID layout must match skyrim-magic-tattoo-spellbook/tools/EspGen/layout.json. Copy that file here when it changes.
    void SpellbookLayout(const fs::path& root) {
        const auto path = root / "tests" / "fixtures" / "spellbook-layout.json";
        const auto j = io::ReadJson(path);
        Check(j.has_value(), "spellbook-layout.json is readable (copy tools/EspGen/layout.json from Spellbook)");
        if (!j) {
            return;
        }
        auto hex = [&](const char* key) -> std::uint32_t {
            Check(j->contains(key) && (*j)[key].is_string(), std::string(key) + " is a hex string in spellbook-layout.json");
            return static_cast<std::uint32_t>(std::stoul((*j)[key].get<std::string>(), nullptr, 0));
        };
        Check((*j)["layoutVersion"].get<int>() == model::kSpellbookLayoutVersion, "layoutVersion matches SpellbookLayout.h");
        Check((*j)["slots"].get<int>() == model::kSpellbookSlots, "slots matches kSpellbookSlots");
        Check((*j)["castTypes"].get<int>() == model::kCastTypeCount, "castTypes matches kCastTypeCount");
        Check(hex("quest") == model::kSpellbookQuest, "quest FormID matches");
        Check(hex("layoutVersionGlobal") == model::kSpellbookLayoutVersionGlobal, "layoutVersionGlobal FormID matches");
        Check(hex("castEffectBase") == model::kCastEffectBase, "castEffectBase matches");
        Check(hex("castSpellBase") == model::kCastSpellBase, "castSpellBase matches");
        Check(hex("decayEffectBase") == model::kDecayEffectBase, "decayEffectBase matches");
        Check(hex("decaySpellBase") == model::kDecaySpellBase, "decaySpellBase matches");
        Check(hex("dispelEffectBase") == model::kDispelEffectBase, "dispelEffectBase matches");
        Check(hex("dispelSpellBase") == model::kDispelSpellBase, "dispelSpellBase matches");
        Check(hex("castStride") == model::kCastStride, "castStride matches");
        Check(model::SpellbookCastSpellId(0, 0) == 0x900 && model::SpellbookCastSpellId(3, 19) == 0x900 + 3 * 0x20 + 19,
            "cast spell FormID formula matches EspGen");
        Check(model::SpellbookDecaySpellId(7) == 0x987 && model::SpellbookDispelSpellId(2) == 0xA05, "decay and dispel FormIDs match EspGen");
    }

    // Every key the code uses has English text, and the files only hold keys the code uses.
    void TranslationFiles(const fs::path& root) {
        const auto english = io::ReadText(root / "translations" / "MagicTattoosUI_ENGLISH.txt");
        Check(english.has_value(), "the English translation file is readable");
        if (!english) {
            return;
        }
        const auto table = io::ParseTranslations(*english);
        std::set<std::string> used;
        const std::regex key(R"re("(\$MTFUI_[A-Za-z0-9_]+)")re");
        for (const auto& e : fs::recursive_directory_iterator(root / "src")) {
            if (e.path().extension() != ".cpp" && e.path().extension() != ".h") {
                continue;
            }
            const auto text = io::ReadText(e.path()).value_or("");
            for (auto it = std::sregex_iterator(text.begin(), text.end(), key); it != std::sregex_iterator(); ++it) {
                used.insert((*it)[1]);
            }
        }
        Check(used.size() > 400, "the source scan finds the translated strings");
        for (const auto& k : used) {
            Check(table.contains(k), k + " has English text");
        }
        for (const auto& [k, text] : table) {
            Check(used.contains(k), k + " is used by the code");
            Check(!text.empty(), k + " is not empty");
        }

        auto& tr = io::Translations::Get();
        for (const auto& e : fs::directory_iterator(root / "translations")) {
            tr.SetEnglish(*english);
            const auto load = tr.Overlay(io::ReadText(e.path()).value_or(""));
            for (const auto& k : load.rejected) {
                Check(false, e.path().filename().string() + ": " + k + " changes the printf placeholders");
            }
            for (const auto& k : load.unknown) {
                Check(false, e.path().filename().string() + ": " + k + " is not a key the code uses");
            }
        }
        tr.SetEnglish(*english);
    }

    // Writes just enough of a compiled script: one object with one variable and one function.
    struct PexWriter {
        std::string code;
        std::vector<std::string> names;
        int instructions = 0;

        static void Int(std::string& to, std::uint64_t v, int bytes) {
            for (int i = bytes - 1; i >= 0; --i) {
                to += static_cast<char>((v >> (i * 8)) & 0xFF);
            }
        }
        static void Text(std::string& to, const std::string& s) {
            Int(to, s.size(), 2);
            to += s;
        }
        int Name(const std::string& s) {
            const auto it = std::find(names.begin(), names.end(), s);
            if (it != names.end()) {
                return static_cast<int>(it - names.begin());
            }
            names.push_back(s);
            return static_cast<int>(names.size()) - 1;
        }
        // "text" in quotes is a string, anything else an identifier.
        void Arg(const std::string& a) {
            const bool text = a.front() == '"';
            Int(code, text ? 2 : 1, 1);
            Int(code, Name(text ? a.substr(1, a.size() - 2) : a), 2);
        }
        void Op(int op, const std::vector<std::string>& args) {
            ++instructions;
            Int(code, op, 1);
            for (const auto& a : args) {
                Arg(a);
            }
        }
        void Call(const std::string& function, const std::vector<std::string>& args) {
            Op(0x17, { function, "self", "::nonevar" });
            Int(code, 3, 1);
            Int(code, args.size(), 4);
            for (const auto& a : args) {
                Arg(a);
            }
        }
        std::string Finish() {
            std::string body;
            Int(body, Name("Loader"), 2);
            Int(body, 0, 4);
            Int(body, Name("RaceMenuBase"), 2);
            Int(body, Name(""), 2);
            Int(body, 0, 4);
            Int(body, Name(""), 2);
            Int(body, 1, 2);  // variables
            Int(body, Name("Folder"), 2);
            Int(body, Name("String"), 2);
            Int(body, 0, 4);
            Int(body, 2, 1);
            Int(body, Name("Actors\\Pack\\"), 2);
            Int(body, 0, 2);  // properties
            Int(body, 1, 2);  // states
            Int(body, Name(""), 2);
            Int(body, 1, 2);
            Int(body, Name("OnBodyPaintRequest"), 2);
            Int(body, Name("None"), 2);
            Int(body, Name(""), 2);
            Int(body, 0, 5);
            Int(body, 0, 2);  // parameters
            Int(body, 0, 2);  // locals
            Int(body, instructions, 2);
            body += code;

            std::string out;
            Int(out, 0xFA57C0DE, 4);
            Int(out, 0, 12);
            for (int i = 0; i < 3; ++i) {
                Text(out, "x");
            }
            Int(out, names.size(), 2);
            for (const auto& n : names) {
                Text(out, n);
            }
            Int(out, 0, 1);  // debug info
            Int(out, 0, 2);  // user flags
            Int(out, 1, 2);  // objects
            return out + body;
        }
    };

    void OverlayImport() {
        PexWriter w;
        w.Call("AddBodyPaint", { "\"Wolf Back\"", "\"textures/Actors//Pack/Wolf.dds\"" });
        w.Call("addFacePaint", { "\"$KEY\"", "\"Actors\\Pack\\Face Scar.dds\"" });
        w.Call("AddWarpaint", { "\"Mask\"", "\"Actors\\Pack\\Mask.dds\"" });
        w.Op(0x1B, { "::temp0", "folder", "\"Bear.dds\"" });
        w.Call("AddBodyPaintEx", { "\"Wolf Back\"", "::temp0", "\"ignore\"" });
        w.Op(0x20, { "::temp0", "files", "i" });  // array element: known only while the script runs
        w.Call("AddHandPaint", { "\"Claw\"", "::temp0" });
        w.Call("AddBodyPaint", { "\"--- heading ---\"", "\"\"" });
        const auto pex = w.Finish();

        const auto scan = model::ScanPaintScript(pex);
        Check(scan.has_value(), "loader script parses");
        if (!scan) {
            return;
        }
        Check(scan->paints.size() == 3 && scan->unresolved == 1, "warpaints and headings are skipped, runtime paths counted");
        if (scan->paints.size() != 3) {
            return;
        }
        Check(scan->paints[0].texture == "Actors\\Pack\\Wolf.dds", "texture path is normalized: " + scan->paints[0].texture);
        Check(scan->paints[1].area == "Face", "function names ignore case");
        Check(scan->paints[2].area == "Body" && scan->paints[2].texture == "Actors\\Pack\\Bear.dds", "joined paths are followed: " + scan->paints[2].texture);
        for (std::size_t n = 0; n < pex.size(); ++n) {
            Check(!model::ScanPaintScript(std::string_view(pex).substr(0, n)), "cut-off script is refused");
        }

        const model::PaintSource source{ "My_Pack", scan->paints };
        auto plan = model::PlanImport({ source }, {});
        Check(plan.size() == 2 && plan[0].packId == "mtf.import-my-pack-body" && plan[0].label == "My Pack (Body)" && plan[0].fresh.size() == 2, "one pack per area");
        if (plan.size() != 2) {
            return;
        }
        auto built = model::BuildImportPack(plan[0]);
        Check(built && (*built)["entries"][0]["id"] == "wolf-back" && (*built)["entries"][1]["id"] == "wolf-back-2", "duplicate names get separate ids");
        Check(built && (*built)["entries"][0]["layers"][0]["texture"] == "Actors\\Pack\\Wolf.dds", "entry points at the texture");
        const auto face = model::BuildImportPack(plan[1]);
        Check(face && (*face)["entries"][0]["label"] == "Face Scar", "translation keys fall back to the file name");

        // A later import, after the mod added a design and the user renamed one.
        const auto dir = fs::temp_directory_path() / "mtfui_import_test";
        const auto file = dir / (plan[0].packId + ".json");
        (*built)["entries"][0]["label"] = "Renamed";
        Check(io::WriteJsonStyled(file, *built), "write imported pack");
        const auto loaded = model::LoadVisualPack(file);
        Check(loaded && loaded->packId == plan[0].packId && loaded->area == "Body" && loaded->entries.size() == 2, "imported pack loads");
        auto more = source;
        more.paints.insert(more.paints.begin(), { "Body", "Wolf Back", "Actors\\Pack\\New.dds" });
        more.paints.push_back({ "Body", "Same file", "actors/pack/WOLF.dds" });
        if (loaded) {
            plan = model::PlanImport({ more }, { *loaded });
            Check(plan[0].exists && plan[0].fresh.size() == 1 && plan[0].covered == 2, "only new designs are added");
            const auto updated = model::BuildImportPack(plan[0], *io::ReadJson(file));
            Check(updated && (*updated)["entries"].size() == 3 && (*updated)["entries"][0]["id"] == "wolf-back" && (*updated)["entries"][0]["label"] == "Renamed" &&
                      (*updated)["entries"][2]["id"] == "wolf-back-3",
                "re-import keeps ids and edits");
        }
        Check(!model::BuildImportPack(plan[0], nlohmann::json::array()), "a file that isn't a pack is left alone");
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
}

int main(int argc, char** argv) {
    const fs::path fixtures = argc > 1 ? argv[1] : "tests/fixtures";
    const fs::path root = argc > 2 ? argv[2] : ".";
    TranslationParsing();
    TranslationFiles(root);
    Formatting();
    RoundTripPresets(fixtures);
    Groups(fixtures);
    Catalogs(fixtures);
    Gradients(fixtures);
    AtomicWrite();
    LintRules(fixtures);
    LookAndDescribe(fixtures);
    Waveforms();
    Params();
    Dds();
    Settings();
    HiddenPresets(fixtures);
    OverlaySlots();
    Spellbook();
    SpellbookLayout(root);
    OverlayImport();
    if (g_failures == 0) {
        std::printf("All tests passed\n");
        return 0;
    }
    std::printf("%d failure(s)\n", g_failures);
    return 1;
}
