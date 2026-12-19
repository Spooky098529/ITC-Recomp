# Import Tuner Challenge Static Recompilation

A native Linux and Windows port of *Import Tuner Challenge* (Xbox 360, 2006).
Started as a static recompilation with
[ReXGlue](https://github.com/rexglue/rexglue-sdk); the game is now native C++
and code lifted from the recompilation, with no recompiled code or SDK built.

Uses AI assistance (Claude Code).

## Features

- **Native Vulkan and Direct3D 11 renderers.** The game is drawn with
  Vulkan, or with Direct3D 11 on Windows
- **Unlocked FPS** The game's engine has been reworked to support framerates above 30fps
- **Broad Hardware Support** Runs on PCs from around 2010 and up + ARM

## Requirements

- Linux, or Windows 7 or newer on a 64-bit x86
  CPU. Linux needs SSE4.2 (most CPUs from 2009 on); on Windows, CPUs
  without it (such as AMD's Athlon II and Phenom II) need the
  `win-amd64-compat` zip.
- A GPU and driver supporting Vulkan 1.3 or newer with up-to-date drivers, that should include for example:
  - NVIDIA GeForce GTX 750 Ti, GTX 900 series or newer
  - AMD Radeon RX 400 series or newer
  - Intel Iris Xe (11th-gen Core laptops) or Arc
  - Steam Deck

  On Windows, Direct3D 11 (`renderer = "d3d11"`) also runs on older GPUs
  without Vulkan 1.3, such as NVIDIA's GeForce 400 and 500 series, and
  Direct3D 10-class GPUs (GeForce 8 to 200 series, Radeon HD 2000 to
  4000; untested on real hardware, no MSAA on Direct3D 10.0 GPUs).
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
| `motion_blur` | The game's blur of the picture at speed (`true` by default). |
| `hdr` | The 3D view drawn in floating point, as the game does (`true` by default); off is lighter on the GPU. |
| `msaa` | Anti-aliasing: `"game"` (as the game does it, the default), `"off"`, `"2x"`, `"4x"` or `"8x"`. |
| `texture_filtering` | The course's and the cars' textures: `"game"` (2x anisotropic on the course, trilinear on the cars), `"bilinear"`, `"trilinear"`, or anisotropic `"2x"`, `"4x"`, `"8x"` or `"16x"` (the default). |
| `car_reflections` | The reflections on the cars and in the wing mirrors (`true` by default); off is lighter on the CPU. |
| `hud_mirror` | The rear-view mirror in the in-car views (`true` by default); off is lighter on the CPU. |
| `filter_ui_sprites`, `ui_sprite_filter` | Filters the HUD's and menus' 2D elements above 720p (`true`, `"bilinear"` by default; also `"sharp_bilinear"` or `"bicubic"`). |
| `replay_filters` | The attract mode's and replays' color filters (`true` by default). |
| `smooth_chase_camera` | Smooths out the chase camera moving in and out at high speed (`false` by default: the game's own camera). |
| `apply_saved_volumes` | Sets your saved music and effects volumes as soon as the save loads (`false` by default: the original game only sets them once you open the options). |
| `lift_pod_needles` | Keeps the cockpit's three small gauge needles from flickering into their dials (`true` by default). |
| `still_parked_rims` | Draws the parking areas' parked cars' rims still instead of motion-blurred (`false` by default: the game's own look). |
| `input_type` | `"gamepad"` (the default) or `"keyboard"`. |
| `xbox_gamma` | `"off"`, or the Xbox 360's gamma for an HDTV (`"hdtv"`) or a set gamma power (`"power"`). |
| `log_level` | `"off"`, or `"info"` to write logs to `logs/`. |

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

This builds `itc_recomp/out/build/linux-amd64-release/itc` (and the settings
window, `itcconfig`, when Qt 6 is installed). Put them in the game folder
with `itc_recomp/itc.toml`.

The Windows version is cross-compiled on Linux (clang and Microsoft's
libraries fetched with xwin); see [docs/archived_docs/windows.md](docs/archived_docs/windows.md).

## Documentation

- [docs/functions/](docs/functions/functions.md): what's known about the game's
  functions (their table, split by subsystem).
- [docs/known-data.md](docs/known-data.md): the game's globals and object
  fields worked out so far.
- [docs/archived_docs/delta-time.md](docs/archived_docs/delta-time.md): Unlock FPS, the race
  simulation stepped every frame, and
  [docs/archived_docs/unit-tests.md](docs/archived_docs/unit-tests.md) the physics' unit tests.
- [docs/archived_docs/frame-interpolation.md](docs/archived_docs/frame-interpolation.md): how frame
  interpolation worked, before v0.9.9.
- [docs/archived_docs/title-screen.md](docs/archived_docs/title-screen.md): the boot and the attract race.
- [docs/archived_docs/known-issues.md](docs/archived_docs/known-issues.md): known issues.
- [docs/archived_docs/gpu-functions.md](docs/archived_docs/gpu-functions.md): how the game drives the
  GPU.
- [docs/archived_docs/native-renderer.md](docs/archived_docs/native-renderer.md): the native renderer's
  design and progress.
- [docs/archived_docs/pc-renderer.md](docs/archived_docs/pc-renderer.md): the renderer that replaced
  it, and [docs/archived_docs/shaders.md](docs/archived_docs/shaders.md) its shaders.
- [docs/archived_docs/shader-rework.md](docs/archived_docs/shader-rework.md): the game drawing through
  our renderer directly, and [docs/archived_docs/scenery-batches.md](docs/archived_docs/scenery-batches.md)
  the merged draws.
- [docs/d3d11-backend.md](docs/d3d11-backend.md): the Direct3D 11 renderer,
  Windows 7 and older GPUs.
- [docs/archived_docs/native-audio.md](docs/archived_docs/native-audio.md): how the game's audio works
  and how it was made native.
- [docs/archived_docs/unlocked-res.md](docs/archived_docs/unlocked-res.md): drawing at other
  resolutions.
- [docs/archived_docs/windows.md](docs/archived_docs/windows.md): the Windows build, how it's made and
  tested, and [docs/archived_docs/arm-port.md](docs/archived_docs/arm-port.md) the ARM Linux build.
- [docs/archived_docs/launcher.md](docs/archived_docs/launcher.md): the settings window, and
  [docs/archived_docs/keyboard.md](docs/archived_docs/keyboard.md) the keyboard controls.
- [docs/archived_docs/rexglue-removal.md](docs/archived_docs/rexglue-removal.md): how the port was
  made native without ReXGlue.
- [docs/archived_docs/e5-native.md](docs/archived_docs/e5-native.md): the game's objects and memory
  made native, the last step.
