# Street Names

![Street Names: the street you are on, in the bottom right corner](docs/title.jpg)

A [ViceHook](https://github.com/0x000NULL/vicehook) plugin for GTA VI story mode: the street you're on, in the bottom
right corner, GTA V style.

![On a boat in Catalan Bay, with the name in the default font](docs/boat.jpg)

![NW 3rd St, under the street's own sign, in the Plain font](docs/screenshot.jpg)

- It shows for a few seconds when you get into a vehicle, and whenever the game shows its HUD (**d-pad down**, or its
  key on keyboard; in menus and on the phone d-pad down does other things and doesn't trigger it), with the
  crossing street at junctions.
- **On the water** it shows the river, lake, bay or ocean you're swimming in or boating on: all 65 that the game's map has.
- It hides while your phone is out.
- **Your look, your spot:** pick the font, its size, the shadow and the place on the screen, in game. See [Fonts](#fonts).
- It can also show the street your waypoint is on (off by default). Switch it in game: **ViceMenu > Plugins > Street Names** or
  **Kerosene > Addons > Street Names**. Without a menu: `waypoint=1` in `StreetNames.ini`.
- It can also show the name when you turn onto another street in a vehicle (off by default): the switch **Show on a new street** in the
  same place, or `on_turn=1`.
- The game has a Street Names setting of its own, which shows the name when you enter a different street, in another spot. The two
  work side by side. For everything in one corner, turn the game's off and this mod's switch on.
- Where it is: **Left - right** and **Up - down** in the same menus, or `x` and `y` (0 to 100) in `StreetNames.ini`.
- Setting (`StreetNames.ini`): `trigger=dpad` uses the raw d-pad instead of
  the game's HUD button.
- Optional (`StreetNames.ini`, `map_dots=1`): named markers on the map where you entered each street; hover one on
  the pause map to see the street's name.

**Version 0.8.2.** Tested in game on VODKA and larp-more-better (0.8.1 and 0.9.1), with ViceHook and with VISE. Made for GTA VI 1.0.2.1 (Xbox Series build) on PC under larp and its
forks (VODKA, larp-more-better). Not affiliated with Rockstar Games or Take-Two.

## Install

**Linux with PengVIn:** there is a [native test version](pengvin/README.md). The rest of this section is for ViceHook and VISE.

You need [ViceHook](https://github.com/0x000NULL/vicehook/releases/latest) 0.10.1 or newer (or VISE). Kerosene and ViceMenu installs already
have ViceHook. Close the game first.

**Easiest:** download [`street-names-0.8.2.zip`](https://github.com/DarthPotato/street-names/releases/latest) and drop it, still zipped, onto
`install.bat` in the ViceHook folder you unzipped (ViceHook 0.30 or newer).

**By hand, one file:** open the zip and copy `asi\StreetNames.asi` into

- your launcher's `mods` folder, next to `ViceHook.dll`, or
- if you use VISE: its `plugins` folder, next to `vise_core.dll`.

**Remove:** delete `StreetNames.asi` (and the other `StreetNames` files next to it), or run `install.bat -RemoveMod street-names`.

The game's 409 roads and 66 waters and their English names are built into the plugin, and so is its font. `StreetNames.ini`, the font's
file `StreetNames.ttf` and its licence appear next to the plugin the first time you play: change a line of the `.ini`, save, and restart the game. Lines of a `StreetNames.txt` beside it (from
`tools/make_table.py`, another language for example) replace or add single names.

## Fonts

**ViceMenu > Plugins > Street Names > Font**, or **Kerosene > Addons > Street Names > Font**. Without a menu: `font=` in `StreetNames.ini`.

- **Vice City**, the default: a brush script that comes with the mod (Yellowtail). **Plain** is the look from before 0.8.0.
- **From Windows, nothing to install:** Segoe Script, Segoe Print, Ink Free, Gabriola, Comic Sans, Franklin Gothic, Bahnschrift, Impact and
  Georgia.
- **SignPainter** (House Script), the lettering of GTA V's street names. It's a commercial font by House Industries, so it doesn't come with the
  mod: put your own copy (`signpainter....otf` or `.ttf`) next to `StreetNames.asi`, or install it in Windows, and choose SignPainter.
- **Your own:** put a font file (`.ttf` or `.otf`) next to `StreetNames.asi`, write its name in `StreetNames.ini` (`font=MyFont.ttf`) and restart the
  game. It's then a choice in the menus too. For a font that's installed in Windows, write its name (`font=Trebuchet MS`).
- **Size:** 50 to 200 percent.
- **Shadow:** Off, Normal or Strong. Strong adds an outline, which helps thin fonts on a bright sky.

Fonts need ViceHook 0.15 or newer (or VISE). Older ones, like the one in Kerosene 0.13.1, only have Plain, Bahnschrift, Impact and Georgia: the default looks
as before there. Updating Kerosene or ViceHook brings the rest.

## How it works

`PATHFIND::GET_STREET_NAME_AT_COORD` gives a code for the street at a spot: the joaat of the road's key in
`common.rpf/data/levels/americas/locationnamelookups.meta` (`<RoadNames>`), whose `<Name>` is the text key of the
street's name. The game also gives codes it never names anywhere; the mod shows nothing
for those. It never gives a code for water: the outlines of the rivers, lakes and bays come from a layer of the game's own map
(`map_regions_97_water`), and the mod looks up the one you're in. Details: [gta6-mod-research](https://github.com/DarthPotato/gta6-mod-research) (Street names).

## Changes

- **0.8.2:** Kerosene's Off switch really turns it off, and in Kerosene's clean recording mode nothing is drawn. A place or size changed right before you reload your mods is saved.
  A damaged line in `StreetNames.txt` no longer spoils a good name. Empty lines in `StreetNames.ini` mean the usual value, and a font's name with an accent works. After loading a save in a car, or changing to a character who sits in one, the name shows.
  Shorter help lines, so they fit in ViceMenu.
- **0.8.1:** says on the screen when your ViceHook is too old for the new fonts (the default looks like the old one then), and what to update:
  when the game starts, and once more with the first name that shows 15 seconds later or after. A boat on land no longer shows a water's name on a PC that has been on for 25 days.
- **0.8.0:** the name of the river, lake, bay or ocean you're on. A new look by default (**Plain** is the old one), and fonts, their size, a stronger
  shadow and the place on the screen in the menus. No more codes like `street 0x781644...`: where the game has no name for a place, the mod shows nothing.
  Safer with Kerosene when you reload your mods while playing.
- **0.7.3:** a switch to also show the name when you turn onto another street in a vehicle. Works in folders with any letters in their name (a user name in another alphabet, say), makes its settings file by itself,
  tells you when a setting can't be saved, and a damaged translation file no longer turns the names into codes.
- **0.7.2:** the waypoint switch in ViceMenu and Kerosene.

## Build

Working on the code? Read [DEVELOPMENT.md](DEVELOPMENT.md) first.

`build.bat` (MSVC 2022 Build Tools, x64) builds `build\StreetNames.asi` from `src\streetnames.cpp` against the
ViceHook SDK in `sdk\`. The built-in table: `tools\make_table.py` (from `locationnamelookups.meta` and
`vicerpf lang export`), then `tools\table_to_inc.py` writes `src\streets.inc` and `tools\make_waters.py` writes `src\waters.inc`.

The native Linux version for PengVIn is in [`pengvin/`](pengvin/README.md).

## License

MIT (LICENSE). The ViceHook SDK in `sdk\` is MIT (`sdk/LICENSE-ViceHook`); its `natives.h` is adapted from the GTA VI
NativeDB (CC BY 4.0), see `sdk/NOTICE-ViceHook.md`. Kerosene's addon header in `sdk\kerosene` is MIT (`sdk/kerosene/LICENSE`).
The font Yellowtail in `third_party\`, which is built into the plugin, is by Astigmatic (Brian J. Bonislawsky), Apache License 2.0
(`third_party/Yellowtail-LICENSE.txt`).
