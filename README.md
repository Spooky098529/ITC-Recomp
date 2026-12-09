# Import Tuner Challenge Static Recompilation

A native Linux and Windows port of *Import Tuner Challenge* (Xbox 360, 2006).
It started as a static recompilation of the game's PowerPC code to x86-64 with
[ReXGlue](https://github.com/rexglue/rexglue-sdk); since v0.9.0 the whole game
is native C++, and neither recompiled code nor the ReXGlue SDK is part of it.

Built with AI assistance (Claude Code).

## Features

- **PC-style renderer.** The game is drawn with Vulkan, or with Direct3D 11
  on Windows (`renderer = "d3d11"` in `itc.toml`, for GPUs and drivers where
  Vulkan doesn't work well). Its shaders are GLSL (and HLSL for Direct3D 11),
  derived from [SBX-Recomp](https://github.com/ludusregard/SBX-Recomp)'s.
- **Frame interpolation in races.** Game logic still runs at its original
  30 Hz, and frames are blended between ticks, so races play smoothly at an uncapped FPS (`--max_fps=0`), or with a cap set in `itc.toml` (`max_fps`). `interpolate_draw_state = false` and `max_fps = 30` there give the original
  30 fps game. Be aware that the internal game logic is still expecting a consistent 30hz update rate, if your machine cannot keep up, the game will run in slow motion.

## Requirements

- Linux, or Windows 7 or newer (experimental, see below), on a 64-bit x86
  CPU. Linux needs SSE4.2 (most CPUs from 2009 on); on Windows, CPUs
  without it (such as AMD's Phenom and Athlon II) run `itc-compat.exe`,
  started automatically.
- A GPU and driver supporting Vulkan 1.3 or newer with up-to-date drivers, that should include for example:
  - NVIDIA GeForce GTX 750 Ti, GTX 900 series or newer
  - AMD Radeon RX 400 series or newer
  - Intel Iris Xe (11th-gen Core laptops) or Arc
  - Steam Deck

  On Windows, Direct3D 11 (`renderer = "d3d11"`) also runs on older GPUs
  without Vulkan 1.3, such as NVIDIA's GeForce 400 and 500 series.
  Only the Steam Deck and a Radeon RX 7900 XT have been tested so far.
- Your own copy of the game, extracted from a backup.

## Install

1. Extract the game's files from your backup into a folder.
2. Download the latest zip for your system from
   [Releases](https://github.com/Spooky098529/ITC-Recomp/releases)
   (`linux-amd64` or `win-amd64`) and extract its files into that folder,
   next to its `DATA` folder.
3. Run `./itc` on Linux, or `itc.exe` on Windows.

## Settings

Settings are in `itc.toml`, next to `itc`; each is explained in the file.
Edit it and start the game again.

| Setting | What it does |
|---|---|
| `interpolate_draw_state` | Frame interpolation in races (`true` by default). |
| `max_fps` | The frame cap (144 by default); `0` is unlimited. |
| `width`, `height` | A bigger window, drawn at that resolution instead of the game's 1280x720. |
| `fullscreen` | Fills the screen, drawn at the screen's resolution. With `width`/`height`, drawn at that resolution and scaled to the screen. |
| `renderer` | `"vulkan"` (the default), or `"d3d11"` on Windows. |
| `motion_blur` | The game's blur of the picture at speed (`true` by default). |
| `msaa` | Anti-aliasing: `"game"` (as the game does it, the default), `"off"`, `"2x"`, `"4x"` or `"8x"`. |
| `car_reflections` | The reflections on the cars and in the wing mirrors (`true` by default); off is lighter on the CPU. |
| `hud_mirror` | The rear-view mirror in the in-car views (`true` by default); off is lighter on the CPU. |
| `xbox_gamma` | `"off"`, or the Xbox 360's gamma for an HDTV (`"hdtv"`) or a set gamma power (`"power"`). |
| `log_level` | `"off"`, or `"info"` to write logs to `logs/`. |

For the original 30 fps game, set `interpolate_draw_state = false` and
`max_fps = 30`. By default the game runs in a 1280x720 window at its own
resolution, as on the console. Screens and windows that aren't 16:9 get
black bars.

Options given on the command line win over the file, e.g.
`./itc --max_fps=0`. `./itc --skip_intro` skips the Ubisoft logo movie and
speeds through the Genki logo and the title screen's intro; now and then the
game hangs at startup with it; if it does, close it and start it again.

## Known limitations

- Only races are interpolated; menus run at 30 fps, and HUD animations
  advance at 30 Hz (including cockpit elements such as the tachometer).
- Tested on Linux on my PC (9800x3d, 7900XT) and the Steam Deck; the
  Windows build is tested only under Wine.
- Some 2d elements flicker when races are paused when unlocking the framerate, like logos above cars or smoke trails
- Some timing issues remain, menu music sometimes doesn't play after finishing races that end with a load to the garage/parking area

## Reporting problems

Set `log_level = "info"` in `itc.toml`, play, then open an
[issue](https://github.com/Spooky098529/ITC-Recomp/issues) describing what
you saw, and attach the newest file from the `logs` folder.

## Building from source

You need clang, lld, CMake (3.25 or newer), Ninja, Python 3 and the Vulkan
SDK, and on Linux the development packages SDL needs (X11, Wayland, ALSA,
PulseAudio, PipeWire). The third-party libraries (SDL, FFmpeg, xxHash, simde,
Vulkan-Headers) are submodules in `itc_recomp/thirdparty/`.

```sh
git clone --recursive https://github.com/Spooky098529/ITC-Recomp.git
cd ITC-Recomp/itc_recomp
cmake --preset linux-amd64-release
cmake --build out/build/linux-amd64-release
```

This builds `itc_recomp/out/build/linux-amd64-release/itc`. Put it in the
game folder with `itc_recomp/itc.toml`.

The Windows version is cross-compiled on Linux (clang and Microsoft's
libraries fetched with xwin); see [docs/windows.md](docs/windows.md).

## Documentation (This is written by LLMs primarily for LLMs)

- [docs/functions/](docs/functions/functions.md): what's known about the game's
  functions (their table, split by subsystem).
- [docs/known-data.md](docs/known-data.md): the game's globals and object
  fields worked out so far.
- [docs/frame-interpolation.md](docs/frame-interpolation.md): how frame
  interpolation works, and the diagnostic options.
- [docs/title-screen.md](docs/title-screen.md): the boot and the attract race.
- [docs/known-issues.md](docs/known-issues.md): known issues.
- [docs/gpu-functions.md](docs/gpu-functions.md): how the game drives the
  GPU.
- [docs/native-renderer.md](docs/native-renderer.md): the native renderer's
  design and progress.
- [docs/pc-renderer.md](docs/pc-renderer.md): the PC-style renderer that
  followed it, and [docs/shaders.md](docs/shaders.md) its shaders.
- [docs/d3d11-backend.md](docs/d3d11-backend.md): the Direct3D 11 renderer,
  Windows 7 and older GPUs.
- [docs/native-audio.md](docs/native-audio.md): how the game's audio works
  and how it was made native.
- [docs/unlocked-res.md](docs/unlocked-res.md): drawing at other
  resolutions.
- [docs/windows.md](docs/windows.md): the Windows build, how it's made and
  tested.
- [docs/rexglue-removal.md](docs/rexglue-removal.md): how the port was
  made native without ReXGlue.
- [docs/e5-native.md](docs/e5-native.md): the game's objects and memory
  made native, the last step.
