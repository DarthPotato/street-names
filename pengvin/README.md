# Street Names for PengVIn (Linux)

The street you're on, in the bottom right corner, GTA V style: the [Street Names](../README.md) mod as a native Linux mod for PengVIn.

> **Test version.** It was built and tried on Linux with a stand-in for PengVIn, but nobody has run it in the game yet. It only
> reads from the game and draws text: it changes no game file, no game code and no save. Tell me how it went in an
> [issue](https://github.com/DarthPotato/street-names/issues), best with the log (see below).

On Windows, or with ViceHook or VISE? Then you want the [normal version](https://github.com/DarthPotato/street-names/releases/latest).

## Install

You need PengVIn with mod ABI 1.4 or newer, and GTA VI 1.0.2.1. No ViceHook, VISE or Kerosene.

1. Close the game.
2. Unzip `street-names-0.8.2-pengvin1.zip` into your mods folder, so that you have `street-names/mod.toml` and
   `street-names/libstreetnames.so` there. The mods folder is the one set on the **Mods** tab of PengVIn's launcher, usually
   `~/.local/share/PengVIn/mods`.
3. On that tab, switch **Street Names** on and start the game.

To remove it, delete the `street-names` folder.

## What it does

- The name shows for a few seconds when you get into a vehicle and with the game's HUD (d-pad down, or its key on the
  keyboard), with the crossing street at junctions. On the water: the river, lake, bay or ocean.
- It hides while your phone is out.

The settings are in PengVIn's launcher, with the mod:

- **Waypoint street** and **Show on a new street**, both off at first.
- **Shows:** with the game's HUD, or on d-pad down.
- **Font:** Vice City, Plain, or **Own font file**: put one `.ttf` or `.otf` file into the `street-names` folder and restart the game.
- **Size, Shadow, Left - right, Up - down.**

A `StreetNames.txt` in the folder replaces single names, for example with another language: see
[DEVELOPMENT.md](../DEVELOPMENT.md#files-it-reads-and-writes). Map dots are only in the Windows version.

## If something is wrong

The log is `.pengvin/logs/street-names.log` in your mods folder. It has the places where you were driving in it, so look through it
before you post it.

## Build

`./build.sh` with g++, or with `CXX="python3 -m ziglang c++ -target x86_64-linux-gnu.2.31"` as it is released. It also runs the tests.

## License

MIT, as the rest. Built in: the font Yellowtail (Apache License 2.0, `third_party/Yellowtail-LICENSE.txt`), the font Selawik Semibold by Microsoft
(SIL Open Font License 1.1, `pengvin/third_party/Selawik-LICENSE.txt`) and Sean Barrett's `stb_truetype.h` (MIT or public domain). `pengvin_abi.h`
describes PengVIn's mod interface in our own words; nothing of PengVIn's code is in here. Not affiliated with PengVIn, Rockstar Games or Take-Two.

By DarthPotato and Claude.
