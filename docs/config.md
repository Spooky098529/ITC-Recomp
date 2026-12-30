# Settings

Settings are in `itc.toml`, next to `itc`. There are three ways to change them:

- **The settings window**, `itcconfig` (`itcconfig.exe` on Windows). It opens the first time you start
  the game, and you can run it again any time. On Linux it needs Qt 6 (`qt6-base` on most distros).
- **A text editor.** Every setting is explained in the file. Start the game again afterward.
- **The command line**, which wins over the file: `./itc --max_fps=0`.

With the Vulkan RT, Vulkan Enhanced and Vulkan VR renderers, F1 opens a panel in the game that
changes their settings as you play. With mods loaded, F2 opens the mods' options.

By default the game runs in a 1280x720 window at 30 fps, as on the console. Races fill screens and
windows from 5:4 to 21:9 (`fill_screen`); menus and movies are 16:9.

The Windows compat and Windows XP builds don't have the Vulkan RT, Vulkan Enhanced and Vulkan VR
renderers or their settings, and don't load mods. The XP build has Direct3D 9 alone.

## Frame rate and window

| Setting | Default | What it does |
|---|---|---|
| `delta_time` | `false` | Unlock FPS: races move every frame instead of 30 times a second. Menus, the garage and parking areas stay at 30 fps. Experimental. |
| `max_fps` | `144` | The frame rate cap with `delta_time`; `0` is unlimited. |
| `vsync` | `false` | Each frame waits for the screen's refresh. Try it if races seem to drop to 30 fps for a few seconds at a time. |
| `width`, `height` | `1280`, `720` | The window's size, and the resolution the game is drawn at. Set one to `0` and it follows the other; with both at `0`, 1280x720, or the screen's resolution in fullscreen. |
| `fullscreen` | `false` | Fills the screen (borderless), drawn at `width` and `height` and scaled to the screen. |
| `exclusive_fullscreen` | `false` | In fullscreen, switches the screen's display mode instead. |
| `fill_screen` | `true` | Draws the game in the screen's shape, from 5:4 to 21:9: wider screens show more at the sides, narrower ones more above and below. Menus and movies stay 16:9, in the middle. `false`: 16:9 with black bars. Not in VR. |
| `hud_position` | `"edges"` | Where the race's HUD goes with `fill_screen` on a screen that isn't 16:9: `"edges"` (the screen's edges) or `"center"` (as at 16:9, in the middle). |
| `capture_mouse` | `false` | Hides the mouse cursor and keeps it in the window. |

## Renderer

| Setting | Default | What it does |
|---|---|---|
| `renderer` | `"vulkan"` | `"vulkan"`; `"vulkan-enhanced"`, the game's own graphics with upscaling and optional extras; `"vulkan-rt"`, ray tracing (experimental, for fast GPUs with ray tracing); `"vulkan-vr"`, races from the cockpit in a VR headset (experimental, needs an OpenXR runtime such as SteamVR, and a gamepad); on Windows also `"d3d11"`, and `"d3d9"` for very old GPUs (experimental). |
| `d3d11_submit_thread` | `true` | Direct3D 11's calls on a thread of their own. On a 2-core CPU try `false`. |

## Graphics

| Setting | Default | What it does |
|---|---|---|
| `msaa` | `"game"` | Anti-aliasing: `"game"` (as the game does it), `"off"`, `"2x"`, `"4x"` or `"8x"`. Not used on the 3D view with `upscaler` on. |
| `texture_filtering` | `"16x"` | The course's and cars' textures: `"game"` (2x anisotropic on the course, trilinear on the cars), `"bilinear"`, `"trilinear"`, or anisotropic `"2x"`, `"4x"`, `"8x"` or `"16x"`. |
| `texture_quality` | `"high"` | `"high"`, `"medium"` or `"low"`: smaller textures for less video memory. |
| `shadow_resolution` | `"default"` | The shadows' resolution: `"default"` (goes with the screen's), or a scale of the game's own such as `"0.5x"`, `"1x"` or `"2x"`. |
| `reflection_resolution` | `"default"` | The same for the car reflections and the rear-view mirror. |
| `car_reflections` | `true` | The reflections on the cars and in the wing mirrors. Off is lighter on the CPU. |
| `reflection_rate` | `"full"` | With `delta_time`, how often the car reflections are drawn: `"full"` (every frame) or `"reduced"` (30 times a second, lighter). |
| `hud_mirror` | `true` | The rear-view mirror in the in-car views. Off is lighter on the CPU. |
| `motion_blur` | `true` | The blur of the picture at speed. |
| `light_bloom` | `true` | The glow around bright lights. |
| `light_trails` | `true` | The smear behind bright lights. |
| `car_light_trails` | `true` | The red trails behind the cars' lights. |
| `hdr` | `true` | The 3D view drawn in floating point, as the game does. Off is lighter on the GPU. |
| `filter_ui_sprites` | `true` | Filters the HUD's and menus' 2D elements, which look blocky above 720p without it. |
| `ui_sprite_filter` | `"bilinear"` | How: `"bilinear"`, `"sharp_bilinear"` or `"bicubic"`. |
| `replay_filters` | `true` | The color filters in replays and the attract mode. |
| `xbox_gamma` | `"off"` | `"off"`, or the Xbox 360's gamma for an HDTV (`"hdtv"`) or a display with a set gamma power (`"power"`). |

## Upscaling

With the Vulkan Enhanced and Vulkan RT renderers.

| Setting | Default | What it does |
|---|---|---|
| `upscaler` | `"off"` | `"off"` or `"fsr"` (AMD FSR 3.1): the 3D view drawn smaller and upscaled, which is faster and a little softer. |
| `upscaler_quality` | `"quality"` | The size it's drawn at, of each side: `"native"` (100%), `"quality"` (67%), `"balanced"` (59%), `"performance"` (50%) or `"ultra_performance"` (33%). |
| `upscaler_sharpness` | `0` | How much the result is sharpened, in percent (0 to 100). |
| `precise_vertices` | `true` | Enhanced vertex precision (Vulkan Enhanced, RT and VR; not an upscaling setting, but beside it in the launcher; for VR only here and on the F1 panel): the cockpit, its needles and the cars stay steady far from the map's middle, where they judder in the original. |

## Vulkan Enhanced

With `renderer = "vulkan-enhanced"`. All of these are off or as the original by default.

| Setting | Default | What it does |
|---|---|---|
| `ao` | `false` | Ambient occlusion: soft shadows in corners, at the foot of walls and under cars. |
| `ao_strength` | `100` | How dark it is, in percent (0 to 200). |
| `ao_radius` | `400` | How far apart things darken each other, in centimeters (25 to 1000). |
| `lamp_light` | `false` | Enhanced dynamic lighting: the street lamps and the cars' lights light the road, the buildings and the cars, with shadows. |
| `lamp_light_brightness` | `100` | How bright the street and tunnel lamps are, in percent (0 to 200). |
| `lamp_beams` | `false` | Cones of light under the street lamps, in place of the original's glows. |
| `headlight_beams` | `false` | Cones of light from the cars' headlights. |
| `headlight_brightness` | `100` | How bright the headlights and their cones are, in percent (0 to 300). |
| `headlight_distance` | `30` | How far the headlights and their cones reach, in meters (20 to 200). |
| `headlight_width`, `headlight_height` | `100`, `100` | The size of the headlights' light and cones, in percent (25 to 300). |
| `tail_light_brightness` | `40` | How bright the light from the tail and brake lights is, in percent (0 to 300). |
| `car_screen_reflections` | `false` | Enhanced car reflections: the paint and windows reflect what's on the screen. |
| `motion_blur_style` | `"original"` | With `motion_blur`: `"original"`, or `"per_object"`, each thing blurred by its own motion. |
| `motion_blur_strength` | `100` | How long the per-object blur is, in percent (0 to 200). |

## Vulkan VR

With `renderer = "vulkan-vr"`.

| Setting | Default | What it does |
|---|---|---|
| `vr_scale` | `100` | Headset resolution: each side of the picture, in percent of what the headset asks for (25 to 300). Higher is sharper and slower. The headset's software has a largest size, often near 200%. `width` and `height` set only the window's size. |
| `vr_garage_interior` | `false` | Full car interior: the garage's detailed car is drawn around the race's cockpit, which has little behind the seats. On the panel in the game too. |
| `vr_steering_wheel` | `true` | The steering wheel in the cockpit; it doesn't turn. On the panel in the game too. |

The rest (the seat, the HUD, the screen, reflections) is on the panel F1 opens in the game.

## Vulkan RT

With `renderer = "vulkan-rt"`. `light_bloom`, `shadow_resolution` and `reflection_rate` do nothing in
races with it.

| Setting | Default | What it does |
|---|---|---|
| `rt_denoise` | `true` | Cleans up the traced light, so a ray or two a pixel are enough. |
| `rt_bounces` | `1` | How many times light bounces (0 to 8). |
| `rt_bounce_resolution` | `100` | The resolution bounced light is traced at, in percent (25 to 100), with `rt_denoise`. |
| `rt_around_rays` | `1` | Rays a pixel for the sky's and bounced light on the course (0 to 64). |
| `rt_car_around_rays` | `2` | The same on the cars (0 to 64). |
| `rt_car_rays` | `100` | How many of the extra rays a car in view takes are traced, in percent (25 to 100): the light on it and on what it reflects, and the soft shadows near it. Lower is faster. |
| `rt_reflection_rays` | `1` | Rays a pixel for the road's reflections (0 to 64). |
| `rt_reflection_resolution` | `100` | The resolution of the road's reflections, in percent (25 to 100; 0 for none), with `rt_denoise`. |
| `rt_shadow_rays` | `4` | Rays for each lamp's soft shadows near cars (1 to 64). |
| `rt_lamp_limit` | `0` | How many lamps are checked for shadows at each place (1 to 30; 0 for all). Fewer is faster. |
| `rt_light_distance` | `0` | How far from the camera street and tunnel lamps still light anything, in meters (0 for all). Lower is faster, but what's farther away gets darker. |
| `rt_car_reflections` | `"rt"` | What the cars reflect: `"rt"` (what's really there, ray traced) or `"original"` (the game's own picture, faster). |
| `rt_wing_mirrors` | `"rt"` | What the wing mirrors show: `"rt"` (what's beside and behind each, ray traced) or `"original"` (the game's rear-view picture, the same in both). |
| `rt_distance` | `150` | How far the cars' reflections are traced, in meters. |
| `rt_reflect_scenery` | `false` | Past that, the cars reflect the real sky and far buildings instead of the game's own picture. |
| `rt_vrs` | `false` | Variable rate shading: the course and the cars are lit once for 2 or 4 pixels where the picture has little detail or moves fast. Faster, a little softer. Needs a GPU that can, and `upscaler = "fsr"` (at any quality, `"native"` too). |
| `rt_vrs_strength` | `100` | How much detail may be lost to it, in percent (50 to 1000). Higher is faster. |
| `rt_random_lamp` | `false` | With `rt_denoise`: one lamp, picked at random, lights each bounce and each thing the road reflects. Faster, a little noisier. |
| `rt_cheap_bounce` | `false` | Faster, less exact shadows in bounced light. |
| `rt_cheap_reflections` | `false` | Faster, less exact light in the road's reflections. |
| `rt_bounce` | `100` | How strong the bounced light is, in percent; the settings below are in percent too. |
| `rt_ambient` | `100` | The sky's light. |
| `rt_ambient_shadows` | `100` | How dark the shadows in that light are. |
| `rt_road_reflections` | `100` | How much the road reflects. |
| `rt_glass_reflections` | `100` | How much the buildings' glass reflects. |
| `rt_lamp_brightness` | `100` | The street lamps. |
| `rt_tunnel_brightness` | `100` | The tunnels' lamps. |
| `rt_sign_brightness` | `100` | The light from signs and billboards. |
| `rt_headlight_brightness` | `100` | The headlights. |
| `rt_brake_light_brightness` | `40` | The tail and brake lights. |
| `rt_neon_brightness` | `100` | The neon under the cars. |
| `rt_headlight_distance` | `30` | How far the headlights reach, in meters (20 to 200). |

## Game tweaks

| Setting | Default | What it does |
|---|---|---|
| `smooth_chase_camera` | `false` | Smooths out the chase camera moving in and out at high speed. |
| `apply_saved_volumes` | `false` | Sets your saved music and effects volumes as soon as the save loads. The original waits until you open the options. |
| `still_parked_rims` | `false` | Draws the parked cars' rims in parking areas still instead of motion-blurred. |
| `scenery_draw_distance` | `100` | How much of the course is loaded at once, the nearest first, in percent of the original's (100 to 400). Higher makes buildings and roads appear farther away, and takes more memory and GPU time. |

## Other

| Setting | Default | What it does |
|---|---|---|
| `first_time_launch` | `true` | The settings window opens in the game's place. Its **Save config and launch** button turns this off. |
| `asset_cache` | `false` | Unpacks the game's data ahead of time, for less loading work on slow CPUs. Takes about 7.5 GB of disk space, in `cache/assets/`. |
| `log_level` | `"off"` | `"info"` writes logs to `logs/`, for reporting problems (also `"warn"` and `"debug"`). |
| `input_type` | `"gamepad"` | `"gamepad"`, or `"keyboard"` for player 1 to play with the keyboard alone. |

## Mods

Mods change how the game plays, or replace its files. Many are small programs, which can do anything
on your PC that you can, so only use ones you trust. Put a mod's files (or its folder) in the `mods` folder next to the game (the settings
window's **Mods** tab opens it), then check it in that tab.

| Setting | Default | What it does |
|---|---|---|
| `enable_mods` | `false` | Loads mods. |
| `mods` | `""` | The mods to load, in order: their folders' names, separated by commas (`"engine_torque, parking_walk"`). Where two change the same thing, the later one has the last word. |

A mod's own options are in the window F2 opens in the game. They're kept in `mods/<mod>.toml`.

[logic-mods.md](logic-mods.md) has more, and how to make one.

## Multiplayer

Battles against another player over the internet, through a server that anyone can run. The main
menu's **Multiplayer** is grayed out until both settings are filled in, and while any mod is loaded.

| Setting | Default | What it does |
|---|---|---|
| `multiplayer_server` | `""` | The server's address: a name or an IPv4 address, with `:port` after it (`"example.com"`, `"192.0.2.1:5000"`). The port can be left out, and is then 21006, the usual one. Both players need the same server. |
| `player_name` | `""` | The name other players see: 1 to 15 plain characters (no accents), with no space at either end. A name belongs to the first player who uses it on a server. |
| `player_flag` | `""` | The flag beside your name: `"AU"`, `"AT"`, `"BE"`, `"CA"`, `"CN"`, `"DK"`, `"FI"`, `"FR"`, `"DE"`, `"HK"`, `"IE"`, `"IT"`, `"JP"`, `"KR"`, `"MX"`, `"NL"`, `"NZ"`, `"NO"`, `"SG"`, `"ES"`, `"SE"`, `"CH"`, `"TW"`, `"GB"` or `"US"`, the ones the game has. Empty: a globe. |

How to play, and how to run a server yourself: [multiplayer.md](multiplayer.md).

The first time you go online the game makes a file, `multiplayer.key`, next to `itc.toml`. It's what
proves a name is yours: keep it when you move to another PC, and don't give it to anyone. Your points
from ranked matches are kept by the server, under that key: each server has a leaderboard of its own.

## Keys

Each key setting takes one or more key names, separated by commas (`"Up, W"`), or `""` for none.

In menus, `[keyboard_menu]`:

| Setting | Default | Controller button |
|---|---|---|
| `up`, `down`, `left`, `right` | `Up, W`; `Down, S`; `Left, A`; `Right, D` | D-pad |
| `confirm` | `Return, Space` | A |
| `back` | `Escape, Backspace` | B |
| `option_1` | `X` | X |
| `option_2` | `Y` | Y |
| `previous_page` | `Q` | LB |
| `next_page` | `E` | RB |
| `jump_first` | `Home, Z` | LT |
| `jump_last` | `End, C` | RT |
| `pause` | `Tab` | START |
| `move_up`, `move_down`, `move_left`, `move_right` | `I`; `K`; `J`; `L` | Left stick |

While racing, `[keyboard_race]`:

| Setting | Default | Action |
|---|---|---|
| `steer_left`, `steer_right` | `A, Left`; `D, Right` | Steer |
| `accel` | `W, Up` | Accelerate |
| `brake` | `S, Down` | Brake |
| `hand_brake` | `Space` | Handbrake |
| `nitro` | `Left Shift` | Nitro |
| `shift_up`, `shift_down` | `E`; `Q` | Change gear |
| `view_change` | `V` | Change the view |
| `back_view` | `B` | Look back |
| `swing_left`, `swing_right` | `Z`; `X` | Look aside |
| `horn` | `H` | Horn |
| `passing` | `F` | Flash the headlights |
| `pause` | `Escape, P` | Pause |

Hotkeys, `[hotkeys]`, with a gamepad too. These can take Ctrl, Alt or Shift in front:

| Setting | Default | Action |
|---|---|---|
| `quit` | `Ctrl+Q` | Quit the game |
| `mod_options` | `F2` | The mods' options, with a mod loaded |
| `rt_panel` | `F1` | The Vulkan RT, Vulkan Enhanced and Vulkan VR renderers' settings panel |

## Skipping the intro

`./itc --skip_intro` skips the Ubisoft logo movie and speeds through the Genki logo and the title
screen's intro. Now and then the game hangs at startup with it; if it does, close it and start it again.
