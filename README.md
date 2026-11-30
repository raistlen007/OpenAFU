# OpenAFU

**Play *Star Trek: The Next Generation – A Final Unity* (Spectrum HoloByte, 1995) on modern computers, without DOSBox.**

OpenAFU runs the original game, from your own copy, in a normal window. It does not need an installer or any setup. It also adds a few optional improvements, such as space combat drawn by your graphics card at full resolution.

> **Version 0.1.0-alpha.** This is an early test release. The whole game should be playable, but expect bugs. Please report them (see below).

OpenAFU contains **no game files**. You need your own copy of the game: the CD-ROM, a CD image, or the GOG release.

## Getting started

1. Download the zip for your system from the [Releases](https://github.com/raistlen007/OpenAFU/releases) page.
2. Unzip it into any folder you like. OpenAFU keeps everything it writes in that folder (settings, saved games, log). Nothing is installed.
3. Start `openafu.exe` (on Linux: `openafu`).
4. The first time, OpenAFU asks where your game is. You can choose any of these:
   - a **folder**: your CD drive, a folder with the CD's files, or your GOG game folder;
   - a **CD image**: `.cue`, `.bin`, `.iso`, or GOG's `.gog`/`.inst` files.

   OpenAFU finds the game files by itself and remembers your choice. **Hold Shift while starting** to choose again.

Your original game files are never changed. Saved games go into the `save` folder next to the program.

## What's different from the original

All of these can be switched off in `openafu.ini` (see below). Without them, the game behaves as it did in 1995.

- **Space combat on the graphics card.** Your graphics card draws the ships, shields and explosions sharply at your window's full size, with smoothed edges. It uses the game's own textures, lighting and colours. Everything else looks exactly as it did originally.
- **Skippable title card.** Any key or click ends the *A Final Unity* title card. The Spectrum HoloByte logo and the opening film then play as usual.
- **Windowed or borderless fullscreen.** The game runs in a resizable window. **F11** or **Alt+Enter** switches to borderless fullscreen and back.
- **Smooth speed.** The emulated processor speeds up when the game has work to do, such as battles, and does nothing while the game waits.

## Keys

| Key | What it does |
|---|---|
| F11 or Alt+Enter | Fullscreen (borderless) on/off |
| F12 | Saves a snapshot for bug reports (`save/snapshot.state`) |
| Shift (held while starting) | Choose the game copy again |

All other keys and the mouse work as in the original game.

## Settings (`openafu.ini`)

OpenAFU writes this file next to the program the first time it starts. You can add these lines to it:

| Line | Effect |
|---|---|
| `skip_title=0` | The title card waits for Esc, as originally |
| `hires3d=0` | Space combat drawn by the game itself, at the original resolution |
| `cpu=30000` | Fixed emulated processor speed (default: adapts by itself) |

## Known problems

- Battles with several ships can still be slow. The game's own calculations, not the drawing, are the bottleneck.
- The **Linux** version is new and has not been tested with the game yet. Opening the game-picker dialog there may need `zenity` or an XDG desktop portal.
- There is no **Mac** version yet.
- This is an alpha, so other bugs are likely.

## Reporting a problem

Please open an [issue](https://github.com/raistlen007/OpenAFU/issues) and attach:
- `openafu.log` from the program's folder. It shows what happened, and the log of the run before is kept as `openafu-previous.log`.
- If you can, a snapshot: press **F12** right when the problem is visible, then attach `save/snapshot.state`. When the window is closed, OpenAFU also saves `save/last.state`.

Do not attach any of the game's own files.

## How it works (for the curious)

OpenAFU does not use DOSBox. It contains its own small 32-bit x86 interpreter and a minimal DOS/DPMI environment, just enough for the game's program (`STTNG.OVL`). It reads the game's files straight from your folder or CD image. Graphics, sound (Sound Blaster), mouse and keyboard go through SDL3.

Improvements are made by watching the original program at known places, never by changing your files. For space combat, OpenAFU picks up every polygon the game's 3D engine is about to draw and draws it on the graphics card instead (OpenGL 3.3). It then tells the game's depth buffer about it, so phaser beams and sparks still disappear behind ships correctly.

## Building from source

You need CMake 3.24 or newer and a C++20 compiler. SDL3 is downloaded automatically.

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

On Linux you also need the usual SDL3 development packages: X11/Wayland, ALSA/PulseAudio, and OpenGL (`libgl1-mesa-dev`). See `.github/workflows/build.yml`.

| Folder | Contents |
|---|---|
| `src/machine` | x86 interpreter, memory, FPU |
| `src/dos` | DOS/DPMI host, Sound Blaster, game-file reading, combat 3D capture (`scene3d`) |
| `src/platform` | The window: SDL3 input, sound, OpenGL drawing |
| `src/formats`, `src/game` | Loaders for the game's file formats and a reimplementation of its script engine (work in progress) |
| `tests` | Unit tests and a headless runner for testing with the original game |
| `docs` | Notes on the game's formats and the engine |

## License

GPL-3.0-or-later. See `LICENSE`.

*Star Trek* and *Star Trek: The Next Generation* are trademarks of CBS Studios / Paramount. *A Final Unity* was published by Spectrum HoloByte. OpenAFU is a fan project. It is not affiliated with or endorsed by any of them, and it contains none of their files.
