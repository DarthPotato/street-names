# Street Names

A [ViceHook](https://github.com/0x000NULL/vicehook) plugin for GTA VI story mode: the street you're on, in the bottom
right corner, GTA V style.

- It shows for a few seconds when you get into a vehicle, and when you press **down on the d-pad**, with the
  crossing street at junctions.
- With a waypoint set, its street shows too.
- Optional (`StreetNames.ini`, `map_dots=1`): named markers on the map where you entered each street; hover one on
  the pause map to see the street's name.

**Status: test build (0.4).** Tested in game. Made for GTA VI 1.0.2.1 (Xbox Series build) on PC under larp and its
forks (VODKA, larp-more-better). Not affiliated with Rockstar Games or Take-Two.

## Install

Needs **ViceHook 0.10.1 or newer** in your layer's mods folder
([releases](https://github.com/0x000NULL/vicehook/releases)). Copy `StreetNames.asi`, `StreetNames.ini` and
`StreetNames.txt` next to `ViceHook.dll`.

`StreetNames.txt` (the table of the game's 409 roads and their names) is built from your own game files, so no game
text ships with the mod: `tools/make_table.py` builds it from `locationnamelookups.meta` and the game's text
(`vicerpf lang export`). An installer that does this for you is coming with the first release.

## How it works

`PATHFIND::GET_STREET_NAME_AT_COORD` gives a code for the street at a spot: the joaat of the road's key in
`common.rpf/data/levels/americas/locationnamelookups.meta` (`<RoadNames>`), whose `<Name>` is the text key of the
street's name. Details: [gta6-mod-research](https://github.com/DarthPotato/gta6-mod-research) (Street names).

## Build

`build.bat` (MSVC 2022 Build Tools, x64) builds `build\StreetNames.asi` from `src\streetnames.cpp` against the
ViceHook SDK in `sdk\`.

## License

MIT (LICENSE). The ViceHook SDK in `sdk\` is MIT (`sdk/LICENSE-ViceHook`); its `natives.h` is adapted from the GTA VI
NativeDB (CC BY 4.0), see `sdk/NOTICE-ViceHook.md`.
