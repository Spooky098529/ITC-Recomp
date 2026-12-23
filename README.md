# Import Tuner Challenge Static Recompilation

A native Linux and Windows port of *Import Tuner Challenge* (Xbox 360, 2006).
Started as a static recompilation with
[ReXGlue](https://github.com/rexglue/rexglue-sdk); the game is now native C++
and code lifted from the recompilation, with no recompiled code or SDK built.

Uses AI assistance (Claude Code).

## Features

- **Native Vulkan and Direct3D 11 renderers.** The game is drawn with
  Vulkan, or with Direct3D 11 on Windows
- **Ray Tracing** An optional Vulkan RT renderer
- **Unlocked FPS** The game's engine has been reworked to support framerates above 30fps
- **Broad Hardware Support** Runs on PCs from around 2004 and up (Windows XP
  and Direct3D 9-class GPUs included) + ARM
  

## Requirements

- Linux, or Windows Vista or newer on a 64-bit x86
  CPU (Vista: SP2 with the Platform Update, `renderer = "d3d11"`). Linux needs SSE4.2 (most CPUs from 2009 on); on Windows, CPUs
  without it (eg. Athlon II, Phenom II, Core 2)
  can run `win-amd64-compat` zip (the one for Vista), which only requires SSE3 but lacks some speedups offered by newer instruction sets.
- A GPU and driver supporting Vulkan 1.3 or newer with up-to-date drivers is recommended, that should include for example:
  - NVIDIA GeForce GTX 750 Ti, GTX 900 series or newer
  - AMD Radeon RX 400 series or newer
  - Intel Iris Xe (11th-gen Core laptops) or Arc
  - Steam Deck

  On Windows, Direct3D 11 (`renderer = "d3d11"`) also runs on older GPUs
  without Vulkan 1.3, such as NVIDIA's GeForce 400 and 500 series, and
  Direct3D 10-class GPUs (GeForce 8 to 200 series, Radeon HD 2000 to
  4000; no MSAA on Direct3D 10.0 GPUs).

- Your own copy of the game, extracted from a backup.

## Install

1. Extract the game's files from your backup into a folder.
2. Download the latest zip for your system from
   [Releases](https://github.com/Spooky098529/ITC-Recomp/releases)
   (`linux-amd64`, `win-amd64`, or `win-amd64-compat` for older CPUs) and
   extract its files into that folder,
   next to its `DATA` folder.
3. Run `./itc` on Linux, or `itc.exe` on Windows. The first time, the
   settings window opens; **Save config and launch** starts the game.

## Settings

The settings window opens the first time you start the game; run `itcconfig`
(`itcconfig.exe` on Windows) to open it again. Everything in it is also in
`itc.toml`, next to `itc`. [docs/config.md](docs/config.md) lists every
setting and the keyboard's keys.

## Known limitations

- Possible HFR bugs
- I have not extensively playtested the entire game

## Reporting problems

Set `log_level = "info"` in `itc.toml`, play, then open an
[issue](https://github.com/Spooky098529/ITC-Recomp/issues) describing what
you saw, and attach the newest file from the `logs` folder.

## Building from source

You need clang, lld, CMake (3.25 or newer), Ninja, Python 3 and the Vulkan
SDK, and on Linux the development packages SDL needs (X11, Wayland, ALSA,
PulseAudio, PipeWire). The third-party libraries (SDL, FFmpeg, xxHash, simde,
Vulkan-Headers) are submodules in `itc_recomp/thirdparty/`; stb_dxt is a file there.

```sh
git clone --recursive https://github.com/Spooky098529/ITC-Recomp.git
cd ITC-Recomp/itc_recomp
cmake --preset linux-amd64-release
cmake --build out/build/linux-amd64-release
```

This builds `itc_recomp/out/build/linux-amd64-release/itc` (and the settings
window, `itcconfig`, when Qt 6 is installed). Put them in the game folder
with `itc_recomp/itc.toml`.

The Windows version is cross-compiled on Linux (clang and Microsoft's
libraries fetched with xwin); see [docs/windows.md](docs/windows.md).

## Documentation

- [docs/renderer.md](docs/renderer.md): the renderer (Vulkan and Direct3D 11),
  its frame and settings; [docs/draws.md](docs/draws.md),
  [docs/textures.md](docs/textures.md) and [docs/shaders.md](docs/shaders.md)
  what it draws and how.
- [docs/d3d11-backend.md](docs/d3d11-backend.md): the Direct3D 11 renderer,
  Windows 7 and older GPUs; [docs/old-hardware.md](docs/old-hardware.md) which
  GPUs are supported.
- [docs/delta-time.md](docs/delta-time.md): Unlock FPS, the race simulation
  stepped every frame, and [docs/unit-tests.md](docs/unit-tests.md) the
  physics' unit tests.
- [docs/audio.md](docs/audio.md) and [docs/movies.md](docs/movies.md): sound
  and the movies.
- [docs/config.md](docs/config.md): every setting, for players;
  [docs/input.md](docs/input.md) and [docs/settings.md](docs/settings.md) how
  the controls and settings work.
- [docs/windows.md](docs/windows.md): the Windows build, how it's made and
  tested, and [docs/arm-port.md](docs/arm-port.md) the ARM Linux build.
- [docs/code-layout.md](docs/code-layout.md) and [docs/memory.md](docs/memory.md):
  how the code is organized.
- [docs/known-issues.md](docs/known-issues.md): known issues.
- [docs/functions/](docs/functions/functions.md): what's known about the game's
  functions; [docs/known-data.md](docs/known-data.md) its globals and object
  fields.
- [docs/archived_docs/](docs/archived_docs/): the history: how the port was
  made (ReXGlue's removal, the earlier renderers, frame interpolation) and
  older plans and measurements.
