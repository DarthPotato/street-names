# Developing Street Names

A ViceHook plugin that shows the street you're on in the bottom right corner, GTA V style, with the crossing street at junctions.
It asks the game for a street code and looks the name up in a table built into the plugin. On the water it shows the river, lake or bay.

What players see (settings, install) is in [README.md](README.md). This file is for whoever changes the code.
State described: 0.8.2, for game 1.0.2.1. "Unverified" marks what nobody has checked.

## Source files

| File | What it does |
| --- | --- |
| `src/streetnames.cpp` | Everything: table, street lookup, when to show, drawing, map markers, settings, log |
| `src/fonts.h` | The fonts to choose from: finding one, making it with ViceHook, its size and baseline |
| `src/waters.h`, `src/waters.inc` | The water at a spot. The `.inc` is generated: 66 outlines of 65 waters (the Kalaga River has two), 1233 points, about 5 KB |
| `src/font.rc`, `third_party/` | The font that comes with the plugin, Yellowtail (Apache 2.0) |
| `src/streets.inc` | Generated: the game's 409 roads and 66 waters as `{code, text key hash, "name"}`, English |
| `src/menu_switch.h` | Switches, choices and numbers in ViceMenu and Kerosene. The Fair Profile mod has an older one with switches only |
| `src/kerosene_off.h` | Kerosene's Off switch. Kerosene only tells the addon to stop, and says nothing at all at a start while it's off; ViceHook runs our script on. So the script asks this file, which looks in Kerosene's own `settings.ini` at the start (`addons_enabled`, `addon_disabled`). The same file in all three mods (Street Names, Fair Profile, Bumper Stickers) |
| `src/files.h` | The plugin's files next to the `.asi`, with wide paths |
| `tools/make_table.py` | Makes a `StreetNames.txt` from the game's files (any language) |
| `tools/table_to_inc.py` | Turns that into `src/streets.inc` |
| `tools/make_waters.py` | Makes `src/waters.inc` from the game's map layer of waters |
| `StreetNames.ini` | An example with comments. The plugin writes its own, slightly different one: see `scriptMain` |
| `tests/` | Offline tests: a stand-in `ViceHook.dll` and a runner for the built plugin |
| `pengvin/` | The native Linux version: see [below](#the-linux-version-pengvin) |
| `sdk/` | ViceHook SDK and Kerosene's addon header, with their licences |

There are no hooks, no fixed addresses and no memory writes. It only uses natives and ViceHook's functions.

## How it works

### From a spot to a name

1. `PATHFIND::GET_STREET_NAME_AT_COORD` (0x4B3E1B3FD14BEF8D) writes two codes: the street and the crossing street. Each gets a
   32-byte buffer, in case the game writes more than one cell. Both are 0 off the road. At a junction the game may give only the crossing,
   which is then shown as the street.
2. A code is the joaat of a road's key in `common.rpf/data/levels/americas/locationnamelookups.meta`, under `<RoadNames>`.
3. That road's `<Name>` is a text key such as `STREET_SHOREDRIVE_NAME`. Its joaat finds the name in the game's text.

We know no native that turns a text key into text, so the names are built in. The text key hash is kept as well, because map markers are
named with it.

**Water.** The native never gives a water (2026-12-24, 5 spots in open water: no code; 4 in water near a road: the road). The same `.meta` has
`<RiverNames>`, 66 rivers, lakes, bays and the ocean, and the outlines are in a layer of the game's map:
`levels.rpf/levels/americas/gameshapes/americascommon.rpf/americascommon/map_regions_97_water/all.zmt`, 66 shapes whose `_0x9FEAE987` is the joaat of the same
key. `waterOf` decides whether the player is on the water, `waters::at` which one it is (the smallest shape around the spot).

- The shapes are rough and reach onto land: the save's first street lies in "Vice City River". So never ask for a player who isn't in or on the water.
- Swimming or in a boat, the water goes before a road (a bridge overhead). Wading, or in a car in the water, the road does.
- Two shapes don't lead to a name: the bay around Catalan Key and the one beside Peregrine Pass. `<RiverNames>` has a Catalan Bay and a Peregrine Bay
  without a shape, so those are theirs (`SAME_AS` in `make_waters.py`). `REGION_LAKETALLOKO_NAME` has no text; the game's other texts call it
  Lake Tallaloko (`OWN_TEXTS` in `make_table.py`).
- A model key is 64 bits. `natives.h` cuts it to 32, and `IS_THIS_MODEL_A_BOAT` then never says yes: call it with `vh::invoke<uint64_t>`.

**Codes without a name.** The game also gives codes that are in neither list, on land and on water. Up to 0.7.3 they showed as
`street 0x........`. `named` now turns them into 0, "no street", where they come in (`streetAt`), so nothing after it has to know about them. Each is
logged once with its spot. A line in `StreetNames.txt` can still name one.

### The loop (`scriptMain`)

One script on ViceHook's script thread. No threads of its own.

- **Every 250 ms:** the player's position, the street there, whether they sit in a vehicle, and the waypoint. When the game gives
  no street, the last one is kept for 4 seconds (junctions, car parks).
- **Every frame:** the trigger, the phone check, drawing. The trigger has to be asked each frame, because "just pressed" is true for one
  frame only.

The corner shows for 6 seconds and fades in the last one. What makes it show:

- getting into a vehicle
- the game's own `INPUT_REVEAL_HUD` action (0xCF8A4ECA) with `IS_CONTROL_JUST_PRESSED(0, ...)`. We use the action and not the d-pad,
  because menus and the phone take that button for themselves, and because keyboard players get it too
- `trigger=dpad`: the raw d-pad instead, through `getPadState`
- `on_turn=1`: turning onto another street in a vehicle
- changing a setting in a menu, so the player sees what it does. Off the road the words "Street Names" stand in

**`Turn`** decides when a street counts as new. At a junction the game can name the other street for a moment, or for as long as you wait
there, and the old street is then the crossing. So a turn counts only when the old street is neither, for one second.

**The phone** sits in the same corner. Nothing is drawn while `IS_PED_RUNNING_MOBILE_PHONE_TASK` is true, asked with both values of its
second argument. A waypoint set on the phone shows when the phone is put away.

**Map dots** (`map_dots=1`): one marker where you entered each street, the newest 16, and one on the waypoint. They are ViceHook
markers, named with the text key hash. A plugin reload removes them.

### Font, shadow and place

- **`fonts.h`** makes the font with ViceHook's `createFont` (0.15), which takes a family in Windows or a font file. Everything is looked up with
  `GetProcAddress`. ViceHook 0.11 to 0.14 only has the built-in ones (`builtIn`), 0.10 none. What can't be had draws as Plain (`drawText`, ViceHook's own font), and the player is told why.
  A message stays for 4.5 seconds, and at the start the save is still fading in: `g_again` says it once more, with the first name shown 15 seconds or more after the start.
- **Size and baseline.** ViceHook draws a text from the top of its line, and fonts differ in how far down their letters start and how large they
  are. `make` reads the font's own measures with DirectWrite: the baseline is `ascent + lineGap` below the top (without the gap Gabriola and
  Bahnschrift sit wrong), and the size is scaled until capitals and small letters are as high as Segoe UI's. `larger` is a hand-set extra for narrow fonts.
- **Vice City** is Yellowtail, a resource in the `.asi`. ViceHook makes fonts from files only, so `bundled()` writes it next to the plugin as
  `StreetNames.ttf` when it's chosen and not there. `font=default` means this one.
- **SignPainter** is a commercial font (House Industries). Don't put it in the repo or the zip. `signPainter()` looks for the player's own: `signpainter*`
  next to the plugin, then installed. It looks again each time it's chosen.
- **`font=`** that isn't one of the choices is taken as a family or a file, and becomes one more choice in the menus.
- **Place.** `x` and `y` are 0 to 100. 100, 100 is the corner it always had. In between, the space left over beside the text is split, so a
  long name can't leave the screen. Saved one second after the last step, not at each one.
- With `Plain`, `Normal`, size 100 and 100, 100 the drawing calls are the same as in 0.7.3. The offline tests check that.

### The menus (`menu_switch.h`)

- **ViceMenu > Plugins:** `menuPageAdd`, `menuItemAdd` and `menuItemSet` (ViceHook 0.12), looked up with `GetProcAddress`. On an older ViceHook the
  page is missing and the rest works. The log says which.
- **Kerosene > Addons:** Kerosene finds the plugin by the three `kerosene_addon_*` exports at the end of the header. It can ask for
  the values before our script has started, so `readSettings` reads them on the first question.
- ViceMenu doesn't wrap a help line: `menuAdd` cuts it into pieces of at most 44 letters.
- **Kerosene's Off** (`kerosene_off.h`): `switchedOff` stops the lookups and the drawing and takes the map dots away, until it's on again.
- **Kerosene's clean recording mode:** nothing may be drawn over the game. The tick notes it in `kerooff::g_clean`, and the script draws and says nothing then (`tell`).
- A setting changed in one menu is changed in the other. Kerosene's items are only changed from its own tick, on its own fiber
  (`g_keroWant`).
- To use the header in another plugin: define `kMenuMod`, `kMenuItems` and `kMenuItemCount` (at most 8), call `menuAdd` once from
  the script, and `menuSync` after changing a setting some other way.

## Build

`build.bat` needs MSVC 2022 Build Tools (x64). The path to `vcvars64.bat` is written in it; change it if yours is elsewhere. Output:
`build\StreetNames.asi`, with the C runtime linked in. `build\` is ignored by git.

A new table (another game version or language), with [vicerpf](https://github.com/0x000NULL/vicerpf) and Python 3:

1. `vicerpf cat <game>\common.rpf/data/levels/americas/locationnamelookups.meta`, saved to a file
2. `vicerpf lang export <game> american -o american.po`
3. `python tools/make_table.py locationnamelookups.meta american.po StreetNames.txt`. For 1.0.2.1 it writes 475 names: 409 roads and 66 waters.
4. `python tools/table_to_inc.py StreetNames.txt src/streets.inc`
5. `vicerpf convert <game>\levels.rpf/levels/americas/gameshapes/americascommon.rpf/americascommon/map_regions_97_water/all.zmt`, then
   `python tools/make_waters.py all.zmt.xml StreetNames.txt src/waters.inc`. For 1.0.2.1: 66 outlines of 65 waters, none without a name.

Don't commit the `.meta`, `.po` or other game files.

## The Linux version (`pengvin/`)

PengVIn loads only native `.so` mods, through an interface of its own ("mod ABI v1"). `pengvin/streetnames.cpp` has the same rules as
`src/streetnames.cpp`, written again for it. It shares `src/streets.inc`, `src/waters.h` and Yellowtail. **A change to when or what is shown belongs in both.**

- `pengvin_abi.h` describes the part of the interface that the mod uses, in our own words, so the mod stays MIT: PengVIn's C++ helper
  `pengvin_mod.hpp` is GPL. On 2026-12-28 each offset and each function's type was compared with PengVIn's `pengvin_mod.h` for ABI 1.4 and 1.9: the same.
- `tick()` runs on the game's script thread, `overlay()` on PengVIn's drawing thread. Between them is `g_shown`, under a lock. PengVIn may change a setting on any thread.
- `text.h` draws each line, with its shadow, into one picture (`stb_truetype`). It's made again only when the text, a setting or the screen's size changes.
  If PengVIn takes no pictures, its own font is used.
- Taken from other published PengVIn mods, not from documentation: an entity and a place are two cells each, a picture's colour isn't multiplied by its
  alpha, and `mod.toml`'s lines.
- `.github/workflows/pengvin.yml` builds it as released and runs `test.cpp` on Linux, a stand-in for PengVIn, also with the address and undefined-behaviour sanitizers.
  The library in a release is the one from that run.
- **Never run in the game** (2026-12-28): unverified there are the calls into the game, the place and look on the screen, and the settings in the launcher.
- Release: `v<version>-pengvin<n>`, marked as a pre-release and never as the latest, because the links to the Windows version go to `releases/latest`.

## Tests

**Offline:** `tests\test.bat [a SignPainter font file, or -] [a picture to make] [its background]`, after `build.bat`. It loads the built
`.asi` into a stand-in `ViceHook.dll` that answers the natives, runs it on a clock of its own and checks what it draws, saves and says: once as a new
ViceHook, once as one without `createFont`. The picture shows every font with both shadows.

In the game, on a copy of a save, before a release:

1. `StreetNames.log` names the right version, 475 names, and whether the ViceMenu page was added.
2. Get into a vehicle: the name shows and fades. At a junction the crossing street is under it.
3. D-pad down, and the same action on the keyboard: it shows. In a menu and on the phone it doesn't.
4. Take the phone out while the name shows: it goes away.
5. Every setting in ViceMenu and in Kerosene: each shows its effect, is saved in the `.ini`, and the other menu follows.
6. "Show on a new street" on: drive through some junctions, wait at one, then turn. It shows only after the turn.
7. "Waypoint street" on: set a waypoint on a street, one off the road, and one on the phone.
8. `map_dots=1`: hover a dot on the pause map. Reload the plugins (Insert): the dots are gone.
9. Delete the `.ini` and start: it is made again. Start with one from an older version: the new lines are added.
10. On the water, swimming and in a boat: the river, lake or bay shows, also under a bridge.
11. Frame time: `getPluginTime`, shown on ViceMenu's Mods page.

## Files it reads and writes

All next to the `.asi`, with fixed names. Wide paths, so any folder name works.

- **`StreetNames.ini`**, section `[StreetNames]`: `waypoint`, `on_turn`, `map_dots` (0 or 1), `trigger` (`game` or `dpad`), `font`, `size` (50 to 200), `shadow` (`off`,
  `normal`, `strong`), `x` and `y` (0 to 100). Made if missing, read at the start. The menus write all but `map_dots` and `trigger` back.
- Windows reads an `.ini` in the PC's own code page or in UTF-16. One saved as UTF-8 (with the editor's mark, or with letters that aren't plain) is made UTF-16 at the start, with
  everything in it (`fromUtf8`). Any other file is left as it is.
- **`StreetNames.ttf`** and **`StreetNames-font-license.txt`:** the font that comes with the plugin and its licence, written when it's chosen and they're missing.
- **`signpainter*.otf`, `.ttf`, `.ttc`**, or the file `font=` names: optional, read only.
- **`StreetNames.txt`**, optional, read only: `code<TAB>text key hash<TAB>name`, the first two as hex, `#` for comments. Its lines replace or
  add single names. A line that isn't exactly that, or is longer than 255 bytes, is skipped and the built-in name stays.
- **`StreetNames.log`:** each new street with its position, codes not in the table, switches. The file stays open, because opening it for each line was slow,
  and others can read it meanwhile. It is added to forever and never shortened. The lines also go to `ViceHook.log`.

Players' logs hold where they drove. Never put one in the repo or an issue.

## Launchers and script hosts

- **ViceHook 0.10.1 or newer** is what we declare. Anything newer than that must be looked up, not linked, or the plugin won't load there.
- **VISE** loads it through its ViceHook bridge, from VISE's `plugins` folder. ViceHook's installer skips launchers with VISE, so those players copy the
  file by hand.
- **Installed twice** (a `mods` folder and VISE's `plugins`): from the code, nothing stops the second copy, so both would draw and write.
- **The game's own Street Names setting** draws in another spot. Both can be on.
- ViceHook loads a copy of the plugin, but `GetModuleFileName` still gives the mods folder, which `files.h` relies on.

## Speed

Measured in game: 0.024 to 0.08 ms a frame. The price of a native changes with every start of the game (about 1 to 28 microseconds each under
ViceHook 0.31), so keep the number asked every frame small and look at several starts. Don't open files in the loop.

## Known limits and what was never tested

- The names are English. Another language needs a `StreetNames.txt`. Trying one in the game isn't in our notes: unverified.
- "Show on a new street" was tested by moving the car onto another street with a console command. A real drive with it: unverified.
- The waypoint line in its present style, and the switch pages themselves, weren't looked at when they were made: unverified.
- 0.8.0 in game (2026-12-24, VODKA 0.9.2 with VISE 0.9.8 and 0.9.9, on a copy of a save): 49 of the 66 waters shown with the right name, swimming; the other 17 test
  spots were dry ground. In the five pictures with the game's own label (blue, bottom left), it said the same. In a dinghy, a jet ski, a motorboat and a sailboat the bay came up
  on getting in. Every font, size and shadow was set through ViceMenu's registry.
- 0.8.0 on VODKA with ViceHook 0.32 and no VISE (2026-12-24): names, boats, settings and a reload were right in the log. The text on the screen wasn't looked at.
- 0.8.1 in game (2026-12-25, on copies of a save). VODKA 0.9.2 with VISE 1.0.0 and Kerosene 0.14.5: nine places, four boats, every font, size and shadow, a reload.
  larp-more-better 0.8.1 with ViceHook 0.13 and Kerosene 0.13.1: the same places and boats, Plain in place of the fonts it can't make, the message about it on the screen.
  0.020 ms a frame there (most 0.082).
- 0.8.2 in game (2026-12-26, VODKA, copy of a save, made-up pad). Kerosene 0.15.0 with ViceHook 0.34.0: update from 0.8.1 while playing with the settings kept, the name with
  the game's HUD and with the raw d-pad, hidden during a phone call, off and on in Kerosene, still off after a reload and after a restart, nothing drawn in clean recording mode.
  0.06 to 0.07 ms a frame (most 0.44). Kerosene 0.13.5 with ViceHook 0.15.0: start, off, reload, on, the name with the raw d-pad. Offline only: the start of a load in a car,
  changing the character, a UTF-8 `StreetNames.ini`, damaged lines in `StreetNames.txt`.
- 0.8.2 again the same day, copies of a save, three plugin reloads each, off and on in Kerosene, streets and the font found: VODKA with ViceHook 0.35.0, larp-more-better 0.8.1
  with VISE 1.0.1, VODKA with VISE 0.9.9 and Kerosene 0.13.1. No faults.
- One 0.8.1 run on VISE 1.0.0 stopped in the middle: the scripts no longer ran during an autosave that didn't end, while the game went on drawing. The same run again was
  fine, with two autosaves in it. Cause unknown.
- `menuLeave()`: offline only. Three reloads in game gave no fault, but an addon without the fix gave none either. The fault itself was seen once, with Fair Profile 0.5.2.
- "Peregrine Bay" is our reading of a shape without a code, from its place. The game shows "Shoeless Keys" there.
- There is no check of the game version. On another version the plugin runs as long as the native exists, and roads that changed would show nothing.

## Traps: these failed before

- **Kerosene's tick after a reload.** Kerosene notices a second late that a plugin is gone, and calls its tick until then: a fault each time, and it switches
  an addon off after a few. So `menuLeave()` takes the tick back in the unload handler. VISE runs that handler on its own thread.
- **Codes are not text keys.** A map marker named with the code shows nothing. Use the text key hash.
- **The raw d-pad** also fires while the player uses the phone. That is why the game's action is the default.
- **ANSI paths** broke the settings in folders with letters outside the PC's code page. Only use `files.h`.
- **A damaged `StreetNames.txt`** used to turn names into codes. The built-in table is now always loaded first.
- **New settings:** older `.ini` files don't have them. Add the line, as `readSettings` does (`added`).

## Release steps

1. Change the version in `src/streetnames.cpp` in all places: the first line, the "loaded" log line, both notifications, and `kMenuMod`.
   In `README.md`: the version line, the zip's name in the install text, and Changes.
2. Run `build.bat`, `tests\test.bat`, then the game checklist.
3. Package. The maintainer's packaging script writes `street-names-<version>.zip` and a `.sha256`, and refuses a plugin that has a private
   path in it. The zip holds only `vicemod.json` and `asi/StreetNames.asi` (the font and its licence are in the plugin). ViceHook's installer accepts nothing besides
   `vicemod.json`, `asi/`, `scripts/<id>/` and `data/`. The `.ini` is not in the zip, the plugin makes it.
4. `vicemod.json`: `id` street-names, `name`, `version`, `author`, `game_build` 1.0.2.1, `needs.vicehook` 0.10.1.
5. Check that the `.asi` in the zip is the one you tested. Tag `v<version>` and attach the zip and the `.sha256` to the release.
6. Never commit game files, saves, logs or private paths. The maintainer decides when to push and release.

This repo is the source. An older working copy elsewhere is behind it: don't copy from it.

## Later

- **The game's own fonts.** Its library `gfxfontlib_efigs.gfx` has 17: the menus use the GTA Art Deco family (`gta_art_deco_bold`), and `rage_italic` is the old
  Vice City logo's. ViceHook can draw them from the player's game files (`gameAtlasSdf`, since 0.20, but it needs vicerpf before 0.32, which wasn't released
  on 2026-12-24), and VISE's bridge only has empty stand-ins (0.9.10). It was written once, but never tried in game, so it isn't in this repository.
  Don't ship the fonts themselves: they're Rockstar's.

## Dropped ideas

- **Names written on the pause map itself:** no way known. The map dots are the substitute.
- **Map dots on by default:** they stay around on the map, so they are a setting now.
- **The waypoint's street on by default:** it was until 0.7.0, and is a switch now.
- **"No street there" for a waypoint off the road:** removed in 0.6.1. Nothing is shown.
- **An installer that builds the table on the player's PC:** replaced by the built-in table, so one file is enough.

More on the game's data: [gta6-mod-research](https://github.com/DarthPotato/gta6-mod-research), "Street names" and "What a native call costs a
plugin".
