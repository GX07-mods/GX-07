# GX-07 - source code

A mod for GTA San Andreas (PC, version 1.0 US): a flying bike that is also a submarine and a winged jetpack.
This is the complete source of `GX-07.asi` 3.8.2, the file in the Nexus Mods download.

## Build it

1. Install Python 3.
2. Install the compiler: `python -m pip install ziglang==0.17.1`
3. Run `build.bat` (Windows) or `sh build.sh` (Linux). The result is `src/GX-07.asi`.

The command it runs, inside `src`:

    python -m ziglang cc -target x86-windows-gnu -mcpu=pentium4 -O2 -shared -s -Wno-microsoft -o GX-07.asi plugin.c -lwinmm -luser32

## Compare it with the download

The published `GX-07.asi` (8,823,296 bytes) has this SHA-256:

    189702a9a1106e50e0bb45fb6007251b9d50888868ccee6e2580f5ee2f81bf21

The build is repeatable. Building this source on Linux with ziglang 0.17.1 gives the same file, byte for byte.

## What is in here

| File | What it is |
|---|---|
| `src/plugin.c` | the mod itself: hooks into the game, drawing, weapons, sound, controls |
| `src/flight.h` | how the bike flies, floats and dives |
| `src/glide.h` | how the jetpack and its wings fly |
| `src/pose.h` | where every moving part goes |
| `assets/gx07.rwclump`, `assets/gx07.rwtex` | the 3D model and its textures, in the game's own format |
| `assets/gx07.sounds` | the eight sounds: a 16-byte title, then eight plain WAV files one after another (`EMBED_PART` in `plugin.c` lists where each one starts) |

The assets are built into the `.asi`, which is why it is over 8 MB. Nothing is packed, encrypted or downloaded.

## What it does on the computer

- It runs only inside `gta_sa.exe`, and changes that program's memory to add the bike. That is what `VirtualProtect` is for.
- It reads the keyboard and mouse buttons (`GetAsyncKeyState`) for its controls, only while the game window is in front.
- It reads `GX-07.ini` and writes `GX-07.log`, both next to the `.asi`. It writes no other files.
- It does not use the internet, start other programs or touch the registry.

## Permissions

You may modify, translate, convert and re-upload this mod without asking, as long as you credit GX-07 and link to its Nexus Mods page.
You may not sell it, put it behind a paywall, or earn money from it in any form. It comes without any warranty.

## AI disclosure

The code, model, textures, sounds and this text were made with generative AI (Claude, by Anthropic).
