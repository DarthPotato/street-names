# Street Names

A [ViceHook](https://github.com/0x000NULL/vicehook) plugin for GTA VI story mode: the street you're on, in the bottom
right corner, GTA V style.

![Street Names showing NW 3rd St, under the street's own sign](docs/screenshot.jpg)

- It shows for a few seconds when you get into a vehicle, and whenever the game shows its HUD (**d-pad down**, or its
  key on keyboard; in menus and on the phone d-pad down does other things and doesn't trigger it), with the
  crossing street at junctions.
- It hides while your phone is out.
- It can also show the street your waypoint is on (off by default). Switch it in game: **ViceMenu > Plugins > Street Names** or
  **Kerosene > Addons > Street Names**. Without a menu: `waypoint=1` in `StreetNames.ini`.
- It can also show the name when you turn onto another street in a vehicle (off by default): the switch **Show on a new street** in the
  same place, or `on_turn=1`.
- The game has a Street Names setting of its own, which shows the name when you enter a different street, in another spot. The two
  work side by side. For everything in one corner, turn the game's off and this mod's switch on.
- Setting (`StreetNames.ini`): `trigger=dpad` uses the raw d-pad instead of
  the game's HUD button.
- Optional (`StreetNames.ini`, `map_dots=1`): named markers on the map where you entered each street; hover one on
  the pause map to see the street's name.

**Version 0.7.3.** Tested in game. Made for GTA VI 1.0.2.1 (Xbox Series build) on PC under larp and its
forks (VODKA, larp-more-better). Not affiliated with Rockstar Games or Take-Two.

## Install

You need [ViceHook](https://github.com/0x000NULL/vicehook/releases/latest) 0.10.1 or newer (or VISE). Kerosene and ViceMenu installs already
have ViceHook. Close the game first.

**Easiest:** download [`street-names-0.7.3.zip`](https://github.com/DarthPotato/street-names/releases/latest) and drop it, still zipped, onto
`install.bat` in the ViceHook folder you unzipped (ViceHook 0.30 or newer).

**By hand, one file:** open the zip and copy `asi\StreetNames.asi` into

- your launcher's `mods` folder, next to `ViceHook.dll`, or
- if you use VISE: its `plugins` folder, next to `vise_core.dll`.

**Remove:** delete `StreetNames.asi`, or run `install.bat -RemoveMod street-names`.

The game's 409 roads and their English names are built into the plugin. `StreetNames.ini` appears next to the
plugin the first time you play: change a line, save, and restart the game. Lines of a `StreetNames.txt` beside it (from
`tools/make_table.py`, another language for example) replace or add single names.

## How it works

`PATHFIND::GET_STREET_NAME_AT_COORD` gives a code for the street at a spot: the joaat of the road's key in
`common.rpf/data/levels/americas/locationnamelookups.meta` (`<RoadNames>`), whose `<Name>` is the text key of the
street's name. Details: [gta6-mod-research](https://github.com/DarthPotato/gta6-mod-research) (Street names).

## Changes

- **0.7.3:** a switch to also show the name when you turn onto another street in a vehicle. Works in folders with any letters in their name (a user name in another alphabet, say), makes its settings file by itself,
  tells you when a setting can't be saved, and a damaged translation file no longer turns the names into codes.
- **0.7.2:** the waypoint switch in ViceMenu and Kerosene.

## Build

Working on the code? Read [DEVELOPMENT.md](DEVELOPMENT.md) first.

`build.bat` (MSVC 2022 Build Tools, x64) builds `build\StreetNames.asi` from `src\streetnames.cpp` against the
ViceHook SDK in `sdk\`. The built-in table: `tools\make_table.py` (from `locationnamelookups.meta` and
`vicerpf lang export`), then `tools\table_to_inc.py` writes `src\streets.inc`.

## License

MIT (LICENSE). The ViceHook SDK in `sdk\` is MIT (`sdk/LICENSE-ViceHook`); its `natives.h` is adapted from the GTA VI
NativeDB (CC BY 4.0), see `sdk/NOTICE-ViceHook.md`. Kerosene's addon header in `sdk\kerosene` is MIT (`sdk/kerosene/LICENSE`).
