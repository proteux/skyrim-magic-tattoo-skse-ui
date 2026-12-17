# Changelog

Version 1.10.0

New: Import overlays button on the Tattoos tab. It lists the overlays your installed mods add to RaceMenu, such as tattoo, warpaint and scar packs, and turns the ones you choose into visual packs, so you can use them in presets. Load a game first. Importing again later only adds what's new, and your presets keep their tattoos.


Version 1.9.5

New: the spell picker for Cast a spell / Cast an aura lists the Magic Tattoos Spellbook spells you've learned, so one tattoo can put on another. Turn on Show awkward spells to see them. Casting them needs MTF Plugin - Skyrim 0.3.28 or later. They're marked with a warning, because two tattoos that cast each other can stay on forever.


Version 1.9.4

New: Debug button on the target bar opens an Activity panel for the open preset on the current target. It shows which tier is winning and why, which conditions pass or fail, persist and cooldown timers, which effects are active, and a log of tier changes.
New: the Activity panel shows live health, magicka and stamina next to the threshold a condition needs.
New: the Activity panel explains why MTF's cloaks, Cast a spell or Cast an aura aren't hitting anyone, such as not being in combat or nobody in range matching Targets.


Version 1.8.32

Fix: the General tab overlay slot map follows the current target, so yellow cells show overlays other mods drew on NPCs too (NFF Adventures scars/washes, RaceMenu paint, etc.). The start slider stays player-only.


Version 1.8.31

New: Spells tab for Magic Tattoos Spellbook — up to 20 hex/blessing spells plus Dispel (name, preset, cast type, school, cost, duration). New/Remove, Learn/Forget, Save/Revert
New: Spell picker for Cast a spell / Cast an aura — searchable load-order table with school, type, cost, duration, harmful/helpful, plugin filter
New: `CastAs` / `CastAsScaled` so Spellbook hexes and auras use the caster's perks and Fortify School. Tips match the Skyrim connector.
New: `GetSlotPreset` / `IsSlotPermanent` for Spellbook; Spells tab hides if ESP and UI layout versions disagree.
Change: Hand FX follow school and Hex/Blessing. Warns on shared presets; save toasts for forget/re-equip. spells.json under MagicTattoosSpellbook (one-time copy from Tactical).
Fix: CastAs no longer crashes on AE Fortify School or leaves vestigial projectile durations.


Version 1.6.8

Fix: applied tattoos that were being previewed would get dropped when the menu closed
New: gradient effects blend color settings from a low-end color to a high-end color, such as RaceMenu's hair color turning from brown to white as health drops.


Version 1.6.6

New: Gradient tiers builds a ladder of tiers from health, magicka, stamina or any threshold condition, quickly building all of the tiers necessary.
New: gradients can ramp tattoo tint.
New: gradients can ramp glow strength, opacity, pulse speed, depth and pause, and switch pulse shape at the low end.
New: gradients can ramp effects too, such as RaceMenu's actor scale growing as health drops.
New: gradient settings are saved in the preset and reopen with it.
New: presets can have more than 7 tiers, up to MTF's iMaxConditions. Extra tiers work in game but only show in this editor. (Do not save them in the MTF MCM, they will drop all tiers after 7)
New: a check warns about tiers past MTF's iMaxConditions limit.
Fixed: text boxes that confirm on Enter losing what you typed when you click away.


Version 1.5.5

Added Translations: The UI now uses Skyrim's language setting, with English, French, German, Italian, Russian, and Spanish included. All text is translatable: menus, the tier sentence summaries, the checks panel, and messages.
Font warning: If the menu font can't show a language's characters (Russian, for example), the UI says so and explains which font setting to change.
License files: The download now includes the GPL-3.0 license and a readme with the copyright notice and source link, in `Data/SKSE/Plugins/MagicTattoosUI`.
For translators: Translation files are UTF-16 LE text files in `Interface/Translations`, named `MagicTattoosUI_<LANGUAGE>.txt`. To add a language, copy the English file and translate the values. The README has the details.
Typographic characters that the menu font can't draw, such as curly quotes and dashes, are swapped for plain ASCII when the text is displayed.
The translation work is _very_ rough, please report issues


Version 1.4.3

New: the General tab shows which overlay slots your tattoos use, and lets you move them off other mods' overlays.
New: support for more overlay slots, which now also works on existing saves.
New: the preset loaded in MTF's MCM now shows under Applied and can be cleared there. An * on the Applied button means one is active.
Fixed: tattoos disappearing after moving slots, after loading some saves, or when newly applied.


Version 1.2.12

Holding a follower was resulting in them waiting even after you left the zone. Hold now immobilizes them (still plays animations so that MTF updates), but doesn't tell them to Wait
