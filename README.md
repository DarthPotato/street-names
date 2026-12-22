# Street Names

A [ViceHook](https://github.com/0x000NULL/vicehook) plugin for GTA VI story mode: the street you're on, in the bottom
right corner, GTA V style.

![Street Names showing NW 3rd St, under the street's own sign](docs/screenshot.jpg)

- It shows for a few seconds when you get into a vehicle, and whenever the game shows its HUD (**d-pad down**, or its
  key on keyboard; in menus and on the phone d-pad down does other things and doesn't trigger it), with the
  crossing street at junctions.
- With a waypoint set, its street shows too.
- Settings (`StreetNames.ini`): `waypoint=0` hides the waypoint's street; `trigger=dpad` uses the raw d-pad instead of
  the game's HUD button.
- Optional (`StreetNames.ini`, `map_dots=1`): named markers on the map where you entered each street; hover one on
  the pause map to see the street's name.

**Version 0.7.0.** Tested in game. Made for GTA VI 1.0.2.1 (Xbox Series build) on PC under larp and its
forks (VODKA, larp-more-better). Not affiliated with Rockstar Games or Take-Two.

## Install

Needs **ViceHook 0.10.1 or newer** in your layer's mods folder
([releases](https://github.com/0x000NULL/vicehook/releases); Kerosene and ViceMenu installs already have it).

- **Easiest:** download `street-names-0.7.0.zip` from this repo's Releases, then run ViceHook's installer with it (from
  ViceHook 0.14's release zip, in a command prompt in its folder): `install.bat -Mod path\to\street-names-0.7.0.zip`. It puts
  the plugin into every launcher's mods folder it finds. `install.bat -RemoveMod street-names` takes it out again.
  Launchers on any drive are found, larp-more-better too (tested with ViceHook 0.30). If yours isn't, add
  `-ModsFolder <its mods folder>`.
- **By hand:** open the zip and copy `asi\StreetNames.asi` into your layer's mods folder, next to `ViceHook.dll`.
- **If you use VISE:** ViceHook's installer skips that launcher. Copy `asi\StreetNames.asi` into VISE's `plugins` folder
  (next to `vise_core.dll`) instead.

The game's 409 roads and their English names are built into the plugin. Optional: `StreetNames.ini` from this repo
beside it, to turn the map markers on; a `StreetNames.txt` beside it (from `tools/make_table.py`, another language
for example) replaces the built-in table.

## How it works

`PATHFIND::GET_STREET_NAME_AT_COORD` gives a code for the street at a spot: the joaat of the road's key in
`common.rpf/data/levels/americas/locationnamelookups.meta` (`<RoadNames>`), whose `<Name>` is the text key of the
street's name. Details: [gta6-mod-research](https://github.com/DarthPotato/gta6-mod-research) (Street names).

## Build

`build.bat` (MSVC 2022 Build Tools, x64) builds `build\StreetNames.asi` from `src\streetnames.cpp` against the
ViceHook SDK in `sdk\`. The built-in table: `tools\make_table.py` (from `locationnamelookups.meta` and
`vicerpf lang export`), then `tools\table_to_inc.py` writes `src\streets.inc`.

## License

MIT (LICENSE). The ViceHook SDK in `sdk\` is MIT (`sdk/LICENSE-ViceHook`); its `natives.h` is adapted from the GTA VI
NativeDB (CC BY 4.0), see `sdk/NOTICE-ViceHook.md`.
