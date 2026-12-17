# Magic Tattoos UI

A friendlier editor for Magic Tattoos Framework, with previews.

## Description

[Magic Tattoos Framework](https://www.nexusmods.com/skyrimspecialedition/mods/180775) (MTF) makes tattoos react to what is happening to the wearer: arousal, combat, magicka, the time of day, and anything else its plugins can detect. Setting it up through MTF's own menu means scrolling through long pages of sliders and remembering which tier is which.

Magic Tattoos UI replaces those pages with one window in the [SKSE Menu Framework](https://www.nexusmods.com/skyrimspecialedition/mods/120352) menu. You see a whole preset at once as a ladder of tiers, each described in a plain sentence. You pick tattoos from a thumbnail browser and watch the result on a 2D preview, or live on yourself or an NPC, before you save.

It edits the same preset files MTF uses, so everything you make works with MTF's own menu, its mod events, and other mods that apply presets.

## Requirements

- [SKSE64](https://skse.silverlock.org/)
- [Address Library for SKSE Plugins](https://www.nexusmods.com/skyrimspecialedition/mods/32444)
- [SKSE Menu Framework](https://www.nexusmods.com/skyrimspecialedition/mods/120352)
- [Magic Tattoos Framework](https://www.nexusmods.com/skyrimspecialedition/mods/180775) and its requirements (RaceMenu, PapyrusUtil SE)

Built for Skyrim SE/AE 1.6.1170 with CommonLibSSE-NG, which also supports 1.5.97.

## Installation

### Install with Vortex

1. Install the requirements above.
2. Drag the downloaded archive onto Vortex's **Mods** page, enable **Magic Tattoos UI**, and click **Deploy**.

### Manual install

Extract the archive into `Skyrim Special Edition/Data`, so that `SKSE/Plugins/MagicTattoosUI.dll` ends up inside `Data`.

There is no plugin file, so it takes no load order slot.

## Opening it

Open the SKSE Menu Framework menu (F1 by default) and choose **Magic Tattoos**. Click **Open editor windows** to edit presets over the game. Presets, Tiers, and Tier editor open as separate panels you can drag around the target, and a strip at the top holds the target picker and live preview. Holding **Hold to peek** on the strip hides the panels for a moment. The layout is remembered. The tattoo browser, General, and Plugins stay as tabs in the menu. General > This menu has the panel opacity, a layout reset, and a switch back to one tabbed window. Esc closes the editor windows.

## Main features

### Presets

- **Groups.** Right-click a preset and choose **Move to group** to sort your library into folders, or **Duplicate...** to copy it under a new name. **Copy tiers from** gives a preset another preset's tiers but keeps its own Default tattoo.
- **The whole preset on one screen.** Tiers are listed in priority order, top wins, with Default at the bottom. Each one has a sentence summary like "When the wearer is at least 50% aroused: Dragon Coil, pulsing at 1.2/s, 2 effects", plus a thumbnail of its tattoo.
- **Drag tiers to reorder them**, or select one and press Alt+Up / Alt+Down. Right-click a tier to move it, clear it, copy another tier's look, or copy it and paste it into another tier or preset, whole or just its look, conditions, effects, or timing.
- **Gradient tiers.** MTF can't map a value straight to a color, so **Gradient tiers...** builds the ladder for you. Pick a value (health, magicka, stamina, or any condition with a threshold slider), a range, how many tiers, and two to four colors each for the tint and the glow (either can be left alone). It writes one tier per step, each a shade along the colors, with optional glow and opacity ramps. Pulse speed, depth and pause can ramp too, and the lowest tiers can switch to another pulse shape, so the tattoo can beat faster as health drops. Effects can ramp as well: each tier gets the effects you add, with their sliders set along the range and their colors blended from a low-end color to a high-end one, so with the RaceMenu connector the actor can grow or bulk up, or their hair can turn from brown to white, as health drops. A red, yellow, green "health bar" is one click. Raise the preset's transition to a second or so and the color slides between tiers instead of jumping. The settings are saved in the preset, so reopening **Gradient tiers...** shows what made its tiers and says so if they were edited since. For a gradient preset without saved settings (made with an older version, or saved from MTF's menu), the window reads them back from the tiers.
- **More than 7 tiers.** MTF's own menu shows 7 tiers, but MTF itself checks up to `iMaxConditions` in `Data/SKSE/Plugins/MagicTattoosFramework.ini` (32 by default, counting Default). **Add tier** goes past 7 here, and Gradient tiers can make more than 7. The extra tiers work in game; edit them here, since MTF's menu doesn't show them (saving from it keeps them).
- **Copy and paste layers and pulses.** Right-click a layer header to copy, paste, or use its colors on every layer, and use **Copy pulse** / **Paste pulse** on the Pulse tab. Color pickers have a **Palette** button with MTF's named colors.
- **An inspector for the selected tier** with Condition, Appearance, Pulse, Effects, and Timing tabs. Every condition and effect comes from the installed plugin catalogs, with its own sliders and menus, and is described in plain words as you edit it. Effects that take a spell, such as Cast a spell and Cast an aura in MTF Plugin - Skyrim, get a spell picker listing every spell in your load order with its school, type, magicka cost, effect duration, and whether it's harmful or helpful (level still shows on hover and in search). It sorts by any column, has a search box, school and plugin filters, a "Known by player" filter (on by default), and a "Show awkward spells" toggle (off by default) for wards, summons, the Magic Tattoos Spellbook spells you've learned, and similar, and shows each spell's effects when you hover it. Awkward spells are marked with the reason when shown. Cloaks show in the normal list: Cast an aura puts them on the wearer's side.
- **Built-in checks.** The editor warns about mistakes MTF won't tell you about:
  - a tier that can never activate because a higher tier always wins first (for example "at least 50%" above "at least 80%");
  - a tier without a condition;
  - plugins that are missing or turned off;
  - tattoos or textures that aren't installed;
  - layers that overflow your RaceMenu overlay slots;
  - a pulse that has nothing to animate;
  - tiers past the count MTF checks.

  Click a check's tier button to jump to the tab where it can be fixed. Some checks have a one-click fix: **Move it up** for a tier hidden by a higher one, and **Enable it** for a plugin that's turned off.
- **Undo and redo** (Ctrl+Z, Ctrl+Y), **Save** (Ctrl+S), and **Revert**. Every save keeps a backup of the previous file.
- **Your work isn't lost.** Opening another preset, starting a new one, or reverting a new one asks whether to save, discard, or cancel first. Unsaved edits are also written to a draft every few seconds, and if the game closes before you save, the editor offers to restore them next time.
- **Shortcuts:** Ctrl+S save, Ctrl+Z / Ctrl+Y undo and redo, Ctrl+N new preset, Ctrl+D duplicate, Ctrl+F search presets, F5 apply to the target, Alt+Up / Alt+Down move the selected tier. Hover the version in the status line for the list.

### Tattoos

- **A thumbnail browser** for every installed visual pack, with search, filters for area, subject, style, and placement, favorites, and a recently used list. Right-click a tattoo to start a new preset with it as the Default look.
- Each tattoo shows a large preview in the selected tier's colors, its details, and which of your presets already use it.
- Double-click a tattoo, or use **Use for...**, to put it on a tier.
- **Import overlays** lists the overlays your installed mods add to RaceMenu and turns the ones you choose into visual packs. It needs a loaded game. Textures aren't copied, so keep the mods installed. MTF loads at most 32 packs, and each mod needs one per body area. To undo an import, delete its `mtf.import-*.json` from `Data/SKSE/Plugins/StorageUtilData/MagicTattoosFramework/visuals`.

### Previews

- **2D preview** on the Appearance tab. It shows the tattoo over the target's skin texture with each layer's tint, opacity, and glow, and animates the pulse with the chosen waveform. Scroll to zoom, drag to pan, and double-click to reset.
- **Live preview** shows the tier you're editing on the selected target in the game while you edit it. It updates a moment after each change. Turn on **with effects** to also run the tier's effects. The preview is removed when you close the menu, and also on the next load if the game exits first.

### Targets

- Pick a target at the top of the window: yourself, the actor under your crosshair, the console selection, or anyone nearby.
- **Apply to target** puts the open preset on them for real, saving it first if needed. The **Applied** list shows what they're wearing and lets you open or remove each preset.
- Saving a preset that the target is wearing refreshes it on them right away.

### General and Plugins

- MTF's settings: on/off, debug messages, update interval, rescan visual packs, and the SkyrimNet option when SkyrimNet is installed.
- **An overlay slot map** for body, face, hands, and feet. It shows which RaceMenu overlay slots MTF uses, compared with how many your `skee64.ini` provides.
- **Plugins:** turn each MTF plugin on or off, see what conditions and effects it provides, and which of your presets use it.
- **Deleted presets and backups:** restore a deleted preset, or any of the last 10 backups of each preset, from the General tab. Restoring backs up the file it replaces first. **Copy as JSON** (under Preset options) and **Paste a preset from the clipboard** share presets as text.

### Spells (with Magic Tattoos Spellbook)

When [Magic Tattoos Spellbook](https://github.com/proteux/skyrim-magic-tattoo-spellbook) is installed, a **Spells** tab sets up its hex and blessing spells and its Dispel spell. **New spell** adds one, up to 20, and **Remove** clears one. Each spell gets a name, a preset, how it's cast (self, self channeled, touch channeled, or ranged), whether it's a Hex (hostile when seen; quiet while sneaking undetected) or a friendly Blessing, its magicka cost and school, and how long the tattoo lasts, or Permanent. The hand glow and projectile follow the school and Hex or Blessing, using vanilla casting art. Two spells that share a preset get a warning: the last cast owns the tattoo. **Save spells**, then **Learn** the ones this character should know; **Forget** takes one back. Saving also tells you if a cleared preset made this character forget a spell, or if a cast-type change needs you to equip again. Learned spells belong to the save, so each character knows their own. The setup is kept in `Data/SKSE/Plugins/StorageUtilData/MagicTattoosSpellbook/spells.json` and is shared by every save.

## Notes

- Built-in presets that ship with MTF are read-only. Use **Duplicate** to make your own copy.
- Deleting a preset works like MTF's own delete: the file is kept but hidden, and General > Deleted presets brings it back. A backup also goes to `Data/SKSE/Plugins/MagicTattoosUI/backups`.
- The UI keeps its own settings in `Data/SKSE/Plugins/MagicTattoosUI/settings.json` and unsaved drafts in `drafts/` next to it. It never changes MTF's files except the presets you save, delete, or restore.
- Saving the game while an NPC is held in place releases them first, so a frozen NPC is never written into the save.
- The UI follows the game's language. It ships in English, French, German, Italian, Spanish and Russian. Russian needs `EnableCyrillic = true` under `[Fonts]` in `Data/SKSE/Plugins/SKSEMenuFramework.ini`; until then the menu stays in English and its status line says what to change. To translate it, copy `Data/Interface/Translations/MagicTattoosUI_ENGLISH.txt` to `MagicTattoosUI_<LANGUAGE>.txt` (for example `MagicTattoosUI_FRENCH.txt`, matching `sLanguage` in `Skyrim.ini`) and translate the text after each tab. Keep the `{}` placeholders and the key before the tab. Any line you leave out stays English. The log lists keys it couldn't use.

## Troubleshooting

The log is at `Documents/My Games/Skyrim Special Edition/SKSE/MagicTattoosUI.log`. Include it when reporting a problem.

- **"Magic Tattoos Framework is not loaded."** `MagicTattoosFramework.esp` isn't enabled. You can still edit preset files, but applying, previews, and settings need MTF.
- **"No free overlay slots" when applying.** Lower MTF's overlay start on the General tab, or raise `iNumOverlays` in `skee64.ini`.
- **A tattoo stays glowing after its tier ended.** Use **Clear stuck effects** on the General tab, or in the **Applied** list.

## Building from source

Needs Visual Studio 2022 or later (or the standalone Build Tools with the C++ workload), [vcpkg](https://github.com/microsoft/vcpkg), and a Papyrus compiler for `scripts/Source/MagicTattoosUI.psc`: by default the one Nemesis installs under `Data/Nemesis_Engine`, or set `PAPYRUS_COMPILER`, along with the Creation Kit's `TESV_Papyrus_Flags.flg` in `Data/Source/Scripts` or `Data/Scripts/Source`. `build.sh` finds vcpkg through `VCPKG_ROOT` or your `PATH`. To set paths without touching the environment, create a `build.local.sh` next to `build.sh` (it's gitignored), for example:

```
VCPKG_ROOT="C:/vcpkg"
SKYRIM_DIR="/d/SteamLibrary/steamapps/common/Skyrim Special Edition"
```

```
make            # same as make live
make live       # build, run tests, copy straight into Skyrim's Data folder
make staging    # build, run tests, copy to the Vortex staging folder
make test       # build and run the offline tests only
make package    # dist/MagicTattoosUI-<version>.zip
```

`make live` stops before building if Skyrim is running, because Skyrim locks the DLL. Quit to desktop and rerun it. While using `live`, keep the mod disabled in Vortex, or a Vortex deploy overwrites the files. `SKYRIM_DIR` and `VORTEX_STAGING` override the default install paths. The offline tests in `tests/` check that saved presets match PapyrusUtil's JSON output byte for byte, using copies of real presets in `tests/fixtures`. They also cover the checks, tier copy and move, waveforms, the DDS header shrinking, settings, and backups.

See `docs/lessons.md` for how MTF applies preset changes and other notes for working on this.

## Credits

- [levchimik](https://www.nexusmods.com/profile/levchimik/mods?gameId=1704), for Magic Tattoos Framework
- [SkyrimThiago](https://www.nexusmods.com/profile/SkyrimThiago?gameId=1704), for SKSE Menu Framework
- [Lyru](https://www.nexusmods.com/profile/ItsLyru/mods?gameId=1704), for the tattoo packs shown in the screenshots
- [Caenarvon](https://www.nexusmods.com/profile/Caenarvon/mods?gameId=1704), for the clothing in the sample screenshot
- The CommonLibSSE-NG contributors

## License

Copyright (C) 2026 Jack Whitehouse (proteux)

This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version. It is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See [`LICENSE`](LICENSE) for the full text of the GPL-3.0.

The release zip includes the license and this notice as `SKSE/Plugins/MagicTattoosUI/LICENSE.txt` and `README.txt`.
