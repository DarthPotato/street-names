# Developing Street Names

A ViceHook plugin that shows the street you're on in the bottom right corner, GTA V style, with the crossing street at junctions.
It asks the game for a street code and looks the name up in a table built into the plugin.

What players see (settings, install) is in [README.md](README.md). This file is for whoever changes the code.
State described: 0.7.3, for game 1.0.2.1. "Unverified" marks what nobody has checked.

## Source files

| File | What it does |
| --- | --- |
| `src/streetnames.cpp` | Everything: table, street lookup, when to show, drawing, map markers, settings, log |
| `src/streets.inc` | Generated: the game's 409 roads as `{code, text key hash, "name"}`, English |
| `src/menu_switch.h` | On/off switches in ViceMenu and Kerosene. The same helper is used in the Fair Profile mod |
| `src/files.h` | The plugin's files next to the `.asi`, with wide paths |
| `tools/make_table.py` | Makes a `StreetNames.txt` from the game's files (any language) |
| `tools/table_to_inc.py` | Turns that into `src/streets.inc` |
| `StreetNames.ini` | An example with comments. The plugin writes its own, slightly different one: see `scriptMain` |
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
named with it. A code that isn't in the table shows as `street 0x........` and is logged once.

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
- switching one of the two switches on in a menu, so the player sees what it does

**`Turn`** decides when a street counts as new. At a junction the game can name the other street for a moment, or for as long as you wait
there, and the old street is then the crossing. So a turn counts only when the old street is neither, for one second.

**The phone** sits in the same corner. Nothing is drawn while `IS_PED_RUNNING_MOBILE_PHONE_TASK` is true, asked with both values of its
second argument. A waypoint set on the phone shows when the phone is put away.

**Map dots** (`map_dots=1`): one marker where you entered each street, the newest 16, and one on the waypoint. They are ViceHook
markers, named with the text key hash. A plugin reload removes them.

### The switches (`menu_switch.h`)

- **ViceMenu > Plugins:** `menuPageAdd`, `menuItemAdd` and `menuItemSet` (ViceHook 0.12), looked up with `GetProcAddress`. On an older ViceHook the
  page is missing and the rest works. The log says which.
- **Kerosene > Addons:** Kerosene finds the plugin by the three `kerosene_addon_*` exports at the end of the header. It can ask for
  the values before our script has started, so `readOnce` reads the settings on the first question.
- A switch changed in one menu is changed in the other. Kerosene's items are only changed from its own tick, on its own fiber
  (`g_keroWant`).
- To use the header in another plugin: define `kMenuMod`, `kMenuSwitches` and `kMenuSwitchCount` (at most 4), call `menuSwitchAdd` once from
  the script, and `menuSwitchSync` after changing a setting some other way.

## Build

`build.bat` needs MSVC 2022 Build Tools (x64). The path to `vcvars64.bat` is written in it; change it if yours is elsewhere. Output:
`build\StreetNames.asi`, with the C runtime linked in. `build\` is ignored by git.

A new table (another game version or language), with [vicerpf](https://github.com/0x000NULL/vicerpf) and Python 3:

1. `vicerpf cat <game>\common.rpf/data/levels/americas/locationnamelookups.meta`, saved to a file
2. `vicerpf lang export <game> american -o american.po`
3. `python tools/make_table.py locationnamelookups.meta american.po StreetNames.txt`. For 1.0.2.1 all 409 roads have a text.
4. `python tools/table_to_inc.py StreetNames.txt src/streets.inc`

Don't commit the `.meta`, `.po` or other game files.

## Tests

There are no offline tests. `Turn` and `loadTable` don't need the game and would be the first things to test.

In the game, on a copy of a save, before a release:

1. `StreetNames.log` names the right version, 409 streets, and whether the ViceMenu page was added.
2. Get into a vehicle: the name shows and fades. At a junction the crossing street is under it.
3. D-pad down, and the same action on the keyboard: it shows. In a menu and on the phone it doesn't.
4. Take the phone out while the name shows: it goes away.
5. Both switches in ViceMenu and in Kerosene: each shows its effect, is saved in the `.ini`, and the other menu follows.
6. "Show on a new street" on: drive through some junctions, wait at one, then turn. It shows only after the turn.
7. "Waypoint street" on: set a waypoint on a street, one off the road, and one on the phone.
8. `map_dots=1`: hover a dot on the pause map. Reload the plugins (Insert): the dots are gone.
9. Delete the `.ini` and start: it is made again. Start with one from an older version: `on_turn=0` is added.
10. Frame time: `getPluginTime`, shown on ViceMenu's Mods page.

## Files it reads and writes

All next to the `.asi`, with fixed names. Wide paths, so any folder name works.

- **`StreetNames.ini`**, section `[StreetNames]`: `waypoint`, `on_turn`, `map_dots` (0 or 1) and `trigger` (`game` or `dpad`). Made if missing,
  read at the start. The menus write `waypoint` and `on_turn` back.
- **`StreetNames.txt`**, optional, read only: `code<TAB>text key hash<TAB>name`, the first two as hex, `#` for comments. Its lines replace or
  add single names. A line that can't be read is skipped and the built-in name stays.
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
- 0.7.1 to 0.7.3 were tested on VODKA. The last full test on larp-more-better was 0.7.0.
- The waypoint line in its present style, and the switch pages themselves, weren't looked at when they were made: unverified.
- There is no check of the game version. On another version the plugin runs as long as the native exists, and roads that changed would show a code.

## Traps: these failed before

- **Codes are not text keys.** A map marker named with the code shows nothing. Use the text key hash.
- **The raw d-pad** also fires while the player uses the phone. That is why the game's action is the default.
- **ANSI paths** broke the settings in folders with letters outside the PC's code page. Only use `files.h`.
- **A damaged `StreetNames.txt`** used to turn names into codes. The built-in table is now always loaded first.
- **New settings:** older `.ini` files don't have them. Add the line, as `readSwitches` does for `on_turn`.

## Release steps

1. Change the version in `src/streetnames.cpp` in all places: the first line, the "loaded" log line, both notifications, and `kMenuMod`.
   In `README.md`: the version line, the zip's name in the install text, and Changes.
2. Run `build.bat`, then the game checklist.
3. Package. The maintainer's packaging script writes `street-names-<version>.zip` and a `.sha256`, and refuses a plugin that has a private
   path in it. The zip holds only `vicemod.json` and `asi/StreetNames.asi`. ViceHook's installer accepts nothing besides
   `vicemod.json`, `asi/`, `scripts/<id>/` and `data/`. The `.ini` is not in the zip, the plugin makes it.
4. `vicemod.json`: `id` street-names, `name`, `version`, `author`, `game_build` 1.0.2.1, `needs.vicehook` 0.10.1.
5. Check that the `.asi` in the zip is the one you tested. Tag `v<version>` and attach the zip and the `.sha256` to the release.
6. Never commit game files, saves, logs or private paths. The maintainer decides when to push and release.

This repo is the source. An older working copy elsewhere is behind it: don't copy from it.

## Dropped ideas

- **Names written on the pause map itself:** no way known. The map dots are the substitute.
- **Map dots on by default:** they stay around on the map, so they are a setting now.
- **The waypoint's street on by default:** it was until 0.7.0, and is a switch now.
- **"No street there" for a waypoint off the road:** removed in 0.6.1. Nothing is shown.
- **An installer that builds the table on the player's PC:** replaced by the built-in table, so one file is enough.

More on the game's data: [gta6-mod-research](https://github.com/DarthPotato/gta6-mod-research), "Street names" and "What a native call costs a
plugin".
