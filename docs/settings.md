# Settings and flags

Every setting is a flag in our own registry (`itc_recomp/src/base/flags.*`):
it can be given on the command line (`--name=value`) or in `itc.toml` next to
the executable, and the command line wins. The shipped `itc.toml`
(`itc_recomp/itc.toml`, copied into every release zip by CI) holds the
player settings with comments; `itcconfig`, the settings window next to
`itc`, edits that file for players and opens on the first launch. The same
mechanism carries many developer flags (logging, frame dumps, test aids),
which players never need.

## How flags and itc.toml combine

`main` (`itc_recomp/src/app/main.cpp`) does, in order:

1. `base::flags::ParseCommandLine`: `--name=value`, `--name value`, and for
   booleans `--name` or `--no-name`; the last of a repeated flag wins.
2. `base::flags::LoadConfig(<executable's folder>/itc.toml)`: each
   `name = value` line sets that flag unless the command line already did.
   A `[table]` header prefixes the keys after it (`[hotkeys]` then
   `quit = ...` is the flag `hotkeys.quit`). Any registered flag may be set
   there, not only the ones the shipped file lists. Values are TOML basic or
   literal strings or bare words (booleans, numbers); `#` starts a comment.
3. If `first_time_launch` is true, `itcconfig` is started in the game's
   place (below).
4. The game's files are found: `game_data_root` (command line or
   `itc.toml`), else the executable's folder. A missing folder, or one
   without the files every start needs (`DATA\DEBUG\DEBFONT.XPR` and the
   `BUILD` and `BUILD_CRS` archives; `CheckGameData` in `src/app/main.cpp`),
   stops the program with a message box. The error is logged too, to
   `logs/error.log` with `log_level = "off"`.
   A file that can't be opened or read later, while the game runs, stops it
   the same way (`app::StopForReadError`, in place of the Xbox's dirty disc
   screen); the log names the file.
5. The log opens (unless `log_level = "off"`), and only then are problems
   reported as warnings: unknown flags on the command line, and unknown
   settings or bad values in `itc.toml` (`flags: itc.toml: unknown setting
   ...`). The game runs on regardless. `--log_flags` logs every flag's
   value.

The code's defaults and the shipped `itc.toml` differ in a few places, which
matters when running without that file (a build folder, or a file that
doesn't list the setting):

| Flag | Code default | Shipped `itc.toml` |
| --- | --- | --- |
| `first_time_launch` | false | true |
| `max_fps` | 0 (unlimited) | 144 |
| `fullscreen` | true | false |
| `log_level` | `"info"` (logs written) | `"off"` |

The build folder's own `itc.toml` (under `itc_recomp/out/`, not in git) is
the one test runs read; it may hold settings since removed, which are
warned about as unknown and ignored.

## The player settings (itc_recomp/itc.toml)

In the file's order. All take effect at the next start. "Default" in these
tables is the shipped `itc.toml`'s value; where the code's own default
differs, it's in the table above.

### Launch

| Setting | Default | Meaning |
| --- | --- | --- |
| `first_time_launch` | true | `itc` opens `itcconfig` in its place while true; "Save config and launch" sets it false |

### Frame rate

| Setting | Default | Meaning |
| --- | --- | --- |
| `delta_time` | false | "Unlock FPS": the race's simulation (cars, physics, cameras) steps every frame by the frame's time instead of the fixed 30 Hz tick. Off, the game runs at 30 fps (`max_fps` set to 30 at start-up). Experimental; `docs/delta-time.md` |
| `max_fps` | 144 | Frame rate cap; 0 for unlimited. Only with `delta_time`: without it the game sets 30 at start-up |
| `vsync` | false | Each frame waits for its own screen refresh, so none is replaced before it's shown. Suggested when races look like they drop to 30 fps for seconds at a time |

### Window and resolution

| Setting | Default | Meaning |
| --- | --- | --- |
| `width`, `height` | 1280, 720 (0, 0 without `itc.toml`) | The window's size; the game draws at that resolution. One alone sets the other at 16:9. The 3D view is always drawn at the frame's full resolution (the console's 1024x576 view and upscale aren't kept). Windows and screens that aren't 16:9: `fill_screen`. 0 and 0: a 1280x720 window, but the screen's resolution in fullscreen (itcconfig shows and saves them as 1280x720) |
| `fullscreen` | false | Fill the screen, borderless at the desktop's mode, drawn at the screen's resolution; with `width`/`height`, drawn at that resolution and scaled to the screen |
| `exclusive_fullscreen` | false | In fullscreen, switch the display mode instead: `width`/`height`'s resolution (else the screen's own) at its highest refresh rate, and on Windows take the API's exclusive fullscreen (D3D11's DXGI exclusive state; D3D9's exclusive device; Vulkan's `VK_EXT_full_screen_exclusive` where the driver has it), entered again after Alt+Tab. On Wayland the compositor scales instead |
| `fill_screen` | true | The frame in the window's shape, 5:4 to 21:9 (bars past those): the main camera sees more at the sides or above and below; menus and movies stay 16:9, in the middle. false: 16:9 with black bars. Read at start-up; not in VR |
| `hud_position` | `"edges"` | The race HUD's place then: `"edges"`, or `"center"` (in the middle 16:9) |
| `capture_mouse` | false | Hide the cursor and keep it inside the window while it has focus (the game doesn't use the mouse) |

See `docs/renderer.md` for how the resolution and black bars are drawn.

### Graphics

| Setting | Default | Meaning |
| --- | --- | --- |
| `renderer` | `"vulkan"` | `"vulkan"`, `"vulkan-enhanced"` (the game's own graphics with upscaling and ambient occlusion, [vulkan-enhanced.md](vulkan-enhanced.md)), `"d3d11"` (Windows only, for drivers where Vulkan works badly; never chosen automatically), or `"d3d9"` (Windows only, `d3d9-experimental` branch: an experiment for shader model 3 GPUs; [d3d9-backend.md](d3d9-backend.md)). On Linux `"vulkan"` or `"vulkan-rt"` (Vulkan with ray tracing, experimental, Linux only so far; [ray-tracing.md](ray-tracing.md)). `docs/d3d11-backend.md` |
| `rt_*` | in `itc.toml` | The ray tracing renderer's rays a pixel, reach and each light's strength in percent, listed in `itc.toml` ([ray-tracing.md](ray-tracing.md)) |
| `d3d11_submit_thread` | true | D3D11 only (the launcher's "D3D11 Threaded Rendering", greyed out on Vulkan): the Direct3D calls made on a submit thread of their own, recorded by the render thread. Frees about a quarter of the render thread on old 4-core CPUs; on 2 cores it's a third busy thread, so false may be faster (`docs/less-threads.md`, item 6). [d3d11-backend.md](d3d11-backend.md) |
| `motion_blur` | true | The game's blur at speed. false: a sharp picture; the blur's full-screen quad and its velocity pass's scene draws are skipped ([renderer.md](renderer.md)). The glow around lights is set by `light_bloom`. With Vulkan Enhanced, `motion_blur_style` picks the game's or a per-object one ([vulkan-enhanced.md](vulkan-enhanced.md)) |
| `light_trails` | true | The trails behind lights: the glow's afterimage, the smear behind every bright light. false: none (the glow's history blend skipped, the history only each frame's glow copied, the star streaks' source) |
| `car_light_trails` | true | The red trails behind the cars' lights (particle effect C, emitted at the model's points 14-17). false: none, and none of their work (`CarOverlays::UpdateParticlesC`'s emits, `ParticlesC::Update` and `ParticlesC::Record` skipped) |
| `light_bloom` | true | The glow around lights: its halo and star streaks (and with them the afterimage). false: no glow, and none of its work (its chunk submitted empty, `post_effects::GlowRecord`) |
| `hdr` | true | The 3D view drawn in floating point as the game does, keeping the brightest lights above white for the glow and blur. false: 8-bit color, lighter on the GPU, the glow a little dimmer |
| `filter_ui_sprites` | true | Filter all the HUD's and menus' 2D elements (the game draws many unfiltered, made for 1:1 pixels at 720p, so they look blocky above it) |
| `ui_sprite_filter` | `"bilinear"` | How filtered 2D elements are drawn: `"bilinear"` (the game's), `"sharp_bilinear"` (close to unfiltered without jagged edges), `"bicubic"` |
| `msaa` | `"game"` | Anti-aliasing where the game uses it (3D view, mirror, reflections, minimap, menus' 3D pictures): `"game"` (2x for the 3D view, 4x for the rest), `"off"`, or `"2x"`, `"4x"`, `"8x"` everywhere (as far as the GPU goes) |
| `texture_filtering` | `"16x"` | The course's and cars' textures: `"game"` (2x anisotropic on the course, trilinear on the cars), `"bilinear"`, `"trilinear"`, or `"2x"` to `"16x"` anisotropic. Other textures stay as the game sets them |
| `texture_quality` | `"high"` | The course's and cars' textures: `"high"` (as the game's files have them), `"medium"` (their largest mip level dropped: half the width and height, about a quarter of the video memory), `"low"` (two levels dropped). Never below 128 pixels on the longer side; the UI, HUD, fonts and small textures stay as they are. Read at start-up: restart the game to change it ([textures.md](textures.md)) |
| `car_reflections` | true | The reflections on every car (paint, windows, wheels) and the picture in the wing mirrors. Each draws the scene again: a large part of the CPU's work a frame |
| `hud_mirror` | true | The rear-view mirror in the in-car views (also a second scene draw) |
| `shadow_resolution` | `"default"` | The shadow maps' and ground shadows' resolution: `"default"` (the screen's: the game's sizes times the resolution scale), or a scale of the game's sizes, `"1x"` the 360's (any positive number, e.g. `"0.5x"`, `"2x"`, `"1.75"`). With Direct3D 9, `"0.75x"` is `"1x"` with 8 shadow taps rather than 16 (`EightShadowTaps`, [d3d9-shaders.md](d3d9-shaders.md), "Loops"). Read at start-up ([renderer.md](renderer.md), "Resolution, fullscreen and the window") |
| `reflection_resolution` | `"default"` | The same for the car reflections and the rear-view mirror |
| `reflection_rate` | `"full"` | How often the car reflections are drawn with Unlock FPS: `"full"` (every frame) or `"reduced"` (only on frames that run a game tick, 30 a second; the others keep the last image). The same without Unlock FPS ([draws.md](draws.md), "Settings that change how much is drawn") |
| `xbox_gamma` | `"off"` | The 360's output gamma table: `"off"` (as made for a PC monitor), `"hdtv"` (darker mid-tones and shadows, as on an HDTV), `"power"` (lighter shadows) |

Texture and shader details: `docs/textures.md`, `docs/shaders.md`.

### Game tweaks

Changes to the game's own behavior, each named for what it fixes:

| Setting | Default | Meaning |
| --- | --- | --- |
| `smooth_chase_camera` | false | The chase camera moves in and out with tiny per-tick speed wobbles at high speed (the game's behavior); true smooths that out, real braking and accelerating still move it |
| `apply_saved_volumes` | false | The game applies the saved music and effects volumes only when the options screen opens, so music plays at full volume after a boot; true applies them as the save loads |
| `still_parked_rims` | false | Parked cars in the parking areas are drawn with the blurred fast-spinning rim look (the game's behavior); true draws them still |
| `replay_filters` | true | The attract mode's and replays' random black-and-white, sepia or bright filter over each TV camera shot; false leaves the picture unfiltered (test runs always pass false) |
| `scenery_draw_distance` | 100 | How many of the course's streamed models are loaded at once, the nearest first, in percent of the original's 16, at most 6 of them road (11 in split screen); both scale (`ScaledCount`, `src/course_scenery/course_scenery.cpp`). 100 to 400: a visible area has room for 64 models. The count is read as a course loads. `--log_course_models=true` logs the models in range, kept and loaded |

### Mods

Not in the Windows compat and 32-bit builds (`ITC_MODDING_ENABLED`,
[windows.md](windows.md)).

| Setting | Default | Meaning |
| --- | --- | --- |
| `enable_mods` | false | Loads the mods `mods` lists |
| `mods` | `""` | Names of the folders with a `MOD.xml` in `mods/` (next to `itc`), separated by commas, in load order: the last has the last word. The loader logs each it loads or refuses, and why (`src/mods/loader.cpp`) |

### Multiplayer

| Setting | Default | Meaning |
| --- | --- | --- |
| `multiplayer_server` | `""` | The server: `host` or `host:port`, IPv4. Without a port, 21006 (`src/multiplayer/client.h`) |
| `player_name` | `""` | The name other players see: 1 to 15 printable ASCII characters, no space at either end (`net::GoodName`) |
| `player_flag` | `""` | The flag beside the name, two letters (`src/multiplayer/player_flags.h`); empty or unknown: a globe. Takes the place of the Xbox profile's region (`CopyRegion`, `src/hooks/network.cpp`) |

`multiplayer::Available()` (`src/multiplayer/available.cpp`, where both flags are) checks them once:
without a good value for each, or with a mod loaded, the main menu's Multiplayer item is grayed out
and the log says why (`multiplayer: off, ...`). It doesn't look the server up.

### Logging

| Setting | Default | Meaning |
| --- | --- | --- |
| `log_level` | `"off"` | `"off"`, or `"info"` to write logs to `logs/itc_<n>.log` next to `itc` (one file a run, the next number). The flag also takes `trace`, `debug`, `warn`, `error`, `critical` |

### Controls

| Setting | Default | Meaning |
| --- | --- | --- |
| `input_type` | `"gamepad"` | `"gamepad"`, or `"keyboard"`: player 1 plays with the keyboard alone, by the bindings below |
| `[keyboard_menu]` | (17 actions) | Keys for the menus' actions (`up` ... `move_right`); they press the pad controls the menus read |
| `[keyboard_race]` | (15 actions) | Keys for the race's actions (`steer_left` ... `pause`), followed whatever buttons the game's options give them |
| `[hotkeys]` | `quit = "Ctrl+Q"`, `mod_options = "F2"`, `rt_panel = "F1"` | PC hotkeys, with either input type; a key may take `Ctrl+`, `Alt+`, `Shift+` and then needs exactly those held |

Key names are SDL's ("Return", "Left Shift", "Keypad 8"), comma-separated,
`""` for none. The full tables with defaults are in `docs/input.md`.

## The settings window (itcconfig)

A separate program next to `itc`, in `itc_recomp/launcher/`. It only edits
`itc.toml` in its own folder; it never talks to the game.

- Linux: Qt 6 Widgets (`launcher/main_qt.cpp`). CMake builds it when it
  finds Qt 6 (any version; CI's Ubuntu 22.04 has 6.2), else skips it with a
  status line. It links the system's Qt dynamically, so players need Qt 6
  installed to run it (the game doesn't). CI's Linux zips (x86-64 and ARM64)
  carry it.
- Windows: a second implementation in plain Win32 (`launcher/main_win32.cpp`,
  `itcconfig.exe`, Windows 7 and later), always built, with its manifest
  (`launcher/itcconfig.manifest`, embedded by `launcher/itcconfig.rc`;
  themed controls, dpi awareness) and the C runtime linked in. The compat zip
  carries the compat build's copy (`docs/windows.md`).
- Shared by both: `launcher/settings.h` (the binding actions and their
  defaults, the choices and labels, the resolutions), `launcher/config_file.*`
  (the `itc.toml` editor) and `launcher/key_names.*` (key names through SDL's
  own scancode tables, via the shim in `launcher/sdl_shim/`).

Five tabs, Mods where the build has mods, and Ray tracing with the ray tracing renderer (Linux's window only so far):

- **Video**: resolution (1280x720, 1600x900, 1920x1080, 2560x1440,
  3840x2160, or custom `width`/`height`), `fullscreen`, "Fullscreen mode"
  (`exclusive_fullscreen`: Borderless or Exclusive, a list;
  Windows only, not in the Linux
  launcher), `fill_screen`, `hud_position`, `capture_mouse`, `vsync`; "Unlock FPS"
  (`delta_time`) with `max_fps`, greyed out until it's ticked; `renderer`
  and `d3d11_submit_thread` ("D3D11 Threaded Rendering", greyed out unless
  the renderer is D3D11; both Windows only), `msaa`, `texture_filtering`, `texture_quality`, `xbox_gamma`, `motion_blur`, `light_trails`, `car_light_trails`, `light_bloom`,
  `hdr`, `car_reflections`, `hud_mirror`, `reflection_rate` (Full,
  Reduced), `shadow_resolution` and `reflection_resolution` (lists: Match
  the screen, 0.5x, 1x (Xbox 360), 1.5x, 2x, 3x, 4x, and 0.75x for the
  shadows; a number from the
  file not in the list is kept), `ui_sprite_filter`, `filter_ui_sprites`.
  The settings read only at start-up (`texture_quality` and the two
  resolutions) have no note in the window.
  `renderer` has Vulkan Enhanced, RT and VR too (not in the Windows compat and 32-bit builds). VR
  has no tab: with it the Video tab has the headset's resolution (`vr_scale`), "Full car interior"
  (`vr_garage_interior`, off) and "Steering wheel" (`vr_steering_wheel`, on), and the rest is on its panel in the game ([vulkan-vr.md](vulkan-vr.md)). RT hides what does
  nothing in races with it: `light_bloom`, `reflection_rate` and `shadow_resolution` (their
  values are kept). `car_reflections`, `hud_mirror` and `reflection_resolution` stay: the wing
  mirrors, the HUD's mirror and reflections past the rays' reach still use those pictures.
- **Ray tracing** (hidden with the other renderers): a list for the cars' reflections (`rt_car_reflections`: `rt` or `original`), one for the wing mirrors (`rt_wing_mirrors`, the same), check boxes for the denoiser (`rt_denoise`), one random
  lamp per bounce (`rt_random_lamp`, off) and the cheaper light (`rt_cheap_bounce`, `rt_cheap_reflections`, off), "Cars reflect scenery"
  (`rt_reflect_scenery`, off), the upscaler (`upscaler`, off), its sharpening (`upscaler_sharpness`, 0) and its size (`upscaler_quality`; with an
  upscaler on, `msaa` is hidden on the Video tab and keeps its value),
  a slider for each of the other `rt_` settings in `itc.toml`, "Enhanced vertex precision" (`precise_vertices`, on) and variable rate shading (`rt_vrs`, off, and `rt_vrs_strength`; only with the ray tracing renderer) under "Tweaks" and "Reset to defaults". They're listed in `launcher/settings.h`
  (`kRayCountSliders`, `kRayLightSliders`); a default changes there, in `itc.toml` and in the
  flag (`native/rt_scene.cpp`). A value of the file's between or past a slider's steps stays
  until it's moved.
  With Vulkan Enhanced the tab is "Enhancements": the upscaler, under "Tweaks" "Enhanced vertex precision"
  (`precise_vertices`, on; `kPreciseCheck`; [camera-relative.md](camera-relative.md)), and ambient occlusion (`ao`, off,
  `ao_strength`, `ao_radius`; `kOcclusionSliders`), the per-object motion blur's strength
  (`motion_blur_strength`, 100), the lighting's: enhanced dynamic lighting
  (`lamp_light`, off), street lamp cones (`lamp_beams`, off) and headlight cones (`headlight_beams`, off), enhanced car reflections (`car_screen_reflections`, off;
  `kLightingChecks`), and the lamps' and headlights' brightness (`lamp_light_brightness`,
  `headlight_brightness`, 100) and the headlights' reach in meters
  (`headlight_distance`, 30) and size (`headlight_width`, `headlight_height`,
  100) and the tail lights' brightness (`tail_light_brightness`, 40; `kLightingSliders`), and none of the `rt_` settings. On the Video tab the motion blur's checkbox becomes a list
  (Off, Original, Per-object: `kMotionBlurModes`), which sets `motion_blur` and `motion_blur_style`.
- **Input**: `input_type`.
- **Keybinding**: `[keyboard_menu]`, `[keyboard_race]` and `[hotkeys]`, two
  keys shown per action. Clicking one waits for a key and binds it (Clear and
  Cancel are mouse-only, so Escape and Tab can be bound); hotkeys take Ctrl,
  Alt and Shift held with the key. Keys past the second that the file lists
  are kept. The prompt names the physical key as SDL does whatever the
  layout; keys SDL can't name, or whose name holds a comma, are refused.
- **Game options**: the "Game tweaks" above, `log_level` (Off,
  Warnings, Info, Debug; the file's other levels are kept), and "Loading":
  `asset_cache` ("Cache assets"; `itc` makes the cache at its next start,
  [asset-cache.md](asset-cache.md)).
- **Multiplayer**: `multiplayer_server` and `player_name`, boxes that take plain ASCII only, and `player_flag`, a list.
- **Mods**: `enable_mods`, and the folders with a `MOD.xml` in `mods/` with a check box each: the
  enabled ones in load order, then the rest by name (`launcher/mod_list.h`). Its
  order is the order they load in, numbered in the Load order column. A name, version,
  author and description come from `MOD.xml`; the launcher never loads a mod. One that's enabled
  but gone is shown as missing.

**Save config and launch** writes every setting, sets
`first_time_launch = false`, and starts `itc`. Closing the window saves
nothing. The file is edited line by line: a value is replaced in place
keeping its comment, a missing setting is added after its table's last
setting (or in a new table at the end), and the file is written beside
itself and renamed over it.

### The first launch

While `first_time_launch` is true, `itc` starts `itcconfig` right after
reading `itc.toml` (`src/app/launcher_start.cpp`), passing its own arguments
after `--`: on Linux in its place (`execv`), on Windows beside it
(`CreateProcessW`, then `itc.exe` exits). `itcconfig` passes them back to
`itc` with `--first_time_launch=false` last, so a `--first_time_launch=true`
on the command line doesn't bring the window back. Without `itcconfig` next
to `itc`, the game just starts.

## Developer flags

Not for players; all off or neutral by default. Grep
`ITC_FLAG_(BOOL|INT32|STRING)(<name>` under `itc_recomp/src` for the exact
description. The test command in `CLAUDE.md` ("Build and run") shows the
usual set.

### Start-up and paths

| Flag | Default | Does |
| --- | --- | --- |
| `--game_data_root=<dir>` | `""` (executable's folder) | The game's files |
| `--log_file=<path>` | `""` (`logs/itc_<n>.log`) | The log's path |
| `--log_verbose` | false | Trace-level logging when `log_level` is info |
| `--log_flags` | false | Every flag's value at start-up |
| `--video_driver=<name>` | `""` | SDL video driver (`wayland`, `x11`) |
| `--mod_options` | false | The mods' options (F2) open from the start |
| `--audio_mute` | false | Mute the audio output (test launches use it in the build folder's `itc.toml`) |
| `--audio_maxqframes=<n>` | 8 | Audio frames buffered (4-64; `docs/audio.md`) |
| `--check_call_targets=<file>` | `""` | Look up a list of addresses (from `itc_recomp/tools/call_targets.py`) in the dispatch table, log those missing, exit (`docs/code-layout.md`) |
| `--crash_test=<kind>` | `""` | Windows: crash on purpose to test the crash log (`access`, `abort`, `terminate`, `thread`) |

### Automated runs and the title screen

`--skip_intro`, `--attract_race`, `--attract_after_s`, `--attract_seed`, `--log_boot_modes`: see `docs/input.md`. Also
`--pad_ticks_record=<file>`, `--pad_ticks_play=<file>` (the pad by tick),
`--state_digest` (a hash of the racers' state each race tick, to compare
runs) and `--log_race_changes` (races entered and left): `docs/testing.md`.

### Performance logs

| Flag | Logs |
| --- | --- |
| `--log_fps` | Frames and game ticks a second |
| `--log_frame_times` | Where frame time goes (main thread, waits, render thread, present), every 2 s |
| `--log_thread_cpu` | Each busy thread's CPU use by name, every 2 s |
| `--log_render_phases` | Mean cycles a frame per phase of the render and main threads |
| `--log_gpu_frame_time` | The GPU's time a frame (timestamp queries) |
| `--log_frame_costs` | Each frame's kind and its render thread, submit thread and GPU time |
| `--log_slow_frames` | In races, frames much slower than their neighbors, with what happened |
| `--log_memory_use`, `--log_gpu_memory` | Resident memory by block, and the renderer's GPU memory, every 5 s |
| `--profile_samples=<file>` | Thread sampling for `itc_recomp/tools/samples_report.py` (`--profile_samples_rate`, 1000) |

See `docs/performance.md`.

### Renderer debugging

| Flag | Default | Does |
| --- | --- | --- |
| `--native_renderer_dump=<dir>` | `""` | Dump frames as PFM files 600 race frames into a race, and whenever `<dir>/now` appears ([renderer.md](renderer.md)) |
| `--native_renderer_dump_at_tick=<n>` | 0 | Dump at that race tick instead |
| `--native_renderer_dump_every=<s>` | 0 | Dump the shown image every s seconds of a race |
| `--tick_replay_dump_frames=<n>` | 0 | Dump n consecutive frames into the dump folder's `sequence/` |
| `--native_renderer_validation` | false | The Vulkan validation layer (or the D3D11 debug layer) |
| `--native_renderer_disk_cache` | true | Keep compiled pipelines in `cache/` next to the executable |
| `--asset_cache` | false | Load assets from `cache/assets/` when it's made ([asset-cache.md](asset-cache.md)) |
| `--asset_cache_meshes_mb` | 32 | How much of the cars' converted meshes read last stays in memory |
| `--build_asset_cache` | false | Make that cache with no window, and exit |
| `--swapchain_images=<n>` | 0 (2 with vsync, else 4) | Swapchain images to ask Vulkan for |
| `--d3d11_feature_level`, `--d3d11_warp`, `--d3d11_as_windows_7` | | Force D3D11's lower paths: `docs/d3d11-backend.md` |
| `--texture_staging_kb=<n>` | 0 (32 MB) | Texture upload staging per frame in flight; a small size loads textures in parts over frames ([textures.md](textures.md)) |

Never use `--native_renderer_verify_textures`: it breaks rendering. Shader
and draw debugging flags (`scene_*`) are in `docs/draws.md`.

### Game-logic logs and scanners

`--log_file_opens` (every file the game opens), `--log_keyboard`,
`--log_gamepads`, `--log_menu_presses`, `--log_input*`, `--log_pause_menu`
(`docs/input.md`), `--log_xma` (`docs/audio.md`), `--log_imports`,
`--log_overlay_records` (once a second, the race overlays' records by kind:
trails, smoke, sparks, particles B and C, light and model sprites, markers,
with their live counts; how to tell which car effect is on screen), and the
memory scanners in `src/debug/` (`--find_idle_timer`, `--find_menu_selection`,
`--find_per_frame_state`, `--watch_addresses`) used to find game variables.

### Frame-rate workarounds (on by default)

`--input_mappers_by_tick`, `--game_rand_by_tick` and the `per_tick_*` flags
(`src/frame_pacing/per_frame_logic.cpp`) keep game state that should change
once a tick from changing on render-only passes. They're not player
settings; turn one off only to see what it fixes.

### `native_*` flags

About 200 `--native_<subsystem>` flags, on by default, are left from the
port's subsystem-by-subsystem migration (each chose between our plain C++
and the translated code; `docs/functions/` names them per subsystem). Turning
one off falls back to lifted code where a fallback still exists; they aren't
tested off and aren't meant to be changed. `--native_audio=false` is
ignored with a warning.

## Known limits

- Settings are read once at start-up; nothing changes while running, except
  fullscreen through its hotkey.
- Unknown settings and bad values only produce log warnings, which players
  with `log_level = "off"` never see.

History: the settings window as first written, with its Win32 manifest
problem, is in `docs/archived_docs/launcher.md`; the flag parser's move off
the SDK in `docs/archived_docs/rexglue-removal.md` (A4).
