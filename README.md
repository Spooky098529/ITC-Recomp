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
- **Broad Hardware Support** Runs on PCs from around 2006 and up (Windows Vista
  and Direct3D 10-class GPUs included) + ARM
  - Windows XP and DirectX 9 support currently [WIP](https://github.com/Spooky098529/ITC-Recomp/releases/tag/experimental-xp-support-3)
  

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

Settings are in `itc.toml`, next to `itc`; each is explained in the file.
The settings window, `itcconfig` (`itcconfig.exe` on Windows), edits the
video, game tweaks, input and key binding settings for you: it opens the first time
you start the game, and you can run it again any time. On Linux it needs
Qt 6 (`qt6-base` on most distros). Or edit the file and start the game
again.

| Setting | What it does |
|---|---|
| `delta_time` | Unlock FPS: races stepped every frame instead of at the game's 30 Hz (`false` by default; experimental). |
| `max_fps` | The frame cap with Unlock FPS (144 by default); `0` is unlimited. |
| `vsync` | Vsync (`false` by default). |
| `width`, `height` | A bigger window, drawn at that resolution instead of the game's 1280x720. |
| `fullscreen` | Fills the screen (borderless), drawn at the screen's resolution. With `width`/`height`, drawn at that resolution and scaled to the screen. |
| `exclusive_fullscreen` | In fullscreen, switches the screen's display mode instead (`false` by default). |
| `capture_mouse` | Hides the mouse cursor and keeps it in the window (`false` by default). |
| `renderer` | `"vulkan"` (the default), or `"d3d11"` on Windows. |
| `d3d11_submit_thread` | Direct3D 11's calls on a thread of their own (`true` by default); on a 2-core CPU try `false`. |
| `motion_blur` | The game's blur of the picture at speed (`true` by default). |
| `hdr` | The 3D view drawn in floating point, as the game does (`true` by default); off is lighter on the GPU. |
| `light_trails`, `car_light_trails`, `light_bloom` | The smear behind bright lights, the red trails behind the cars' lights, and the glow around lights (all `true` by default). |
| `msaa` | Anti-aliasing: `"game"` (as the game does it, the default), `"off"`, `"2x"`, `"4x"` or `"8x"`. |
| `texture_filtering` | The course's and the cars' textures: `"game"` (2x anisotropic on the course, trilinear on the cars), `"bilinear"`, `"trilinear"`, or anisotropic `"2x"`, `"4x"`, `"8x"` or `"16x"` (the default). |
| `texture_quality` | `"high"` (the default), `"medium"` or `"low"`: smaller textures for less video memory. |
| `shadow_resolution`, `reflection_resolution` | The shadows' and the reflections' resolution: `"default"` (matches the screen), or a scale such as `"0.5x"` or `"2x"`. |
| `car_reflections` | The reflections on the cars and in the wing mirrors (`true` by default); off is lighter on the CPU. |
| `reflection_rate` | With Unlock FPS, the car reflections drawn every frame (`"full"`, the default) or 30 times a second (`"reduced"`, lighter). |
| `hud_mirror` | The rear-view mirror in the in-car views (`true` by default); off is lighter on the CPU. |
| `filter_ui_sprites`, `ui_sprite_filter` | Filters the HUD's and menus' 2D elements above 720p (`true`, `"bilinear"` by default; also `"sharp_bilinear"` or `"bicubic"`). |
| `replay_filters` | The attract mode's and replays' color filters (`true` by default). |
| `smooth_chase_camera` | Smooths out the chase camera moving in and out at high speed (`false` by default: the game's own camera). |
| `apply_saved_volumes` | Sets your saved music and effects volumes as soon as the save loads (`false` by default: the original game only sets them once you open the options). |
| `lift_pod_needles` | Keeps the cockpit's three small gauge needles from flickering into their dials (`true` by default). |
| `still_parked_rims` | Draws the parking areas' parked cars' rims still instead of motion-blurred (`false` by default: the game's own look). |
| `input_type` | `"gamepad"` (the default) or `"keyboard"`. |
| `xbox_gamma` | `"off"`, or the Xbox 360's gamma for an HDTV (`"hdtv"`) or a set gamma power (`"power"`). |
| `log_level` | `"off"`, or `"info"` to write logs to `logs/` (also `"warn"` and `"debug"`). |

The keyboard's key bindings are in the file's `[keyboard_menu]` (menus)
and `[keyboard_race]` (racing) sections, named for the game's actions, and
the hotkeys (fullscreen, quit) in `[hotkeys]`.

Races run at the game's own 30 ticks a second unless `delta_time` ("Unlock
FPS" in the settings window) is on. By default the game runs in a 1280x720 window at its own
resolution, as on the console. Screens and windows that aren't 16:9 get
black bars.

Options given on the command line win over the file, e.g.
`./itc --max_fps=0`. `./itc --skip_intro` skips the Ubisoft logo movie and
speeds through the Genki logo and the title screen's intro; now and then the
game hangs at startup with it; if it does, close it and start it again.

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
- [docs/input.md](docs/input.md) and [docs/settings.md](docs/settings.md):
  controls and every setting.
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
