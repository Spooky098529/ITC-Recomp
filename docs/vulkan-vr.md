# The VR renderer (`--renderer=vulkan-vr`)

**Status: works, experimental (2026-12-23).** Races are drawn from the cockpit for both eyes, in a headset through
OpenXR or, without one, side by side in the window; menus are a flat panel. The game is played with
a pad or the keyboard: a headset's own controllers aren't used. It's on `main` and in `itcconfig`'s
renderer list (Vulkan VR); its own settings are on its panel in the game (F1), not in `itcconfig`.

## The plan (the user's)

- **Menus** are a floating screen in the headset.
- **Races** are drawn in VR, with the camera held to the cockpit view (view 1,
  `ViewCamera1`). The race's other cameras aren't driving views: the intro (3), replays and TV
  (4) and the rival's cutscene (5) go on the floating screen too.

## The backend

| | |
|---|---|
| Folder | `itc_recomp/src/gpu/vulkan-vr/`, copied from `src/gpu/vulkan-enhanced/` |
| Namespace | `gpu::vulkan_vr`, its `vk::` function table inside it |
| Chosen in | `src/native/renderer.cpp` |
| Built in | the builds the enhanced renderer is in (`ITC_ENHANCED_RENDERING`) |
| Pipeline cache | `cache/pipelines_vr.bin` |

A fix made to the Vulkan or the enhanced backend has to be made here too.

**Kept from the enhanced renderer:** the street lamps' and headlights' light, shadows and cones
([vulkan-enhanced.md](vulkan-enhanced.md)). The light and the shadow maps are the world's, so both
eyes can share them. The shaders are the enhanced renderer's own.

**Left out:**

| What | Why |
|---|---|
| FSR | needs a history and motion for each eye; MSAA suits a headset better |
| Screen-space car reflections | what's found on the screen differs between the eyes |
| Motion blur, the game's own too | unpleasant in a headset |
| Ambient occlusion | could be done for each eye later |

`Renderer::Init` turns their settings off (`upscaler`, `car_screen_reflections`, `motion_blur`,
`ao`), whatever `itc.toml` says.

- `gpu::Backend::KnowsView` is why `UpscaleScene` (the view's camera, the lamps) is made
  without an upscaler.
- The lamps' shaders have the car reflections' two images in their set, so `lamp_light.cpp` binds
  one texel each, never read.

## The view

`src/vr/vr.{h,cpp}` holds what the game's thread and the renderer share: the head, the eyes and
their matrices. With a headset they're OpenXR's answers (below); what follows on the mouse and the
stick is without one.

- **The cockpit is held** in `DirectorUpdate` (`camera_modes/director.cpp`): views 0 and 2 become 1.
  `DirectorRelease` doesn't save it, so the player's own view stays in the save.
- **Looking around** is `FollowHead` (`camera_modes/chase.cpp`), at the end of `View1Update`: the
  game's camera itself turns, level with the car, so its culling follows. The right mouse button
  held turns the head, the middle one looks ahead again; the right stick looks to the side (the
  game's own look) and up and down.
- **The seat** is ahead of and above the game's cockpit camera, which is far back for a headset:
  `vr_seat_forward` (27 cm), `vr_seat_height` (8) and `vr_seat_right` (0), on the settings' panel;
  Page Up and Page Down, Insert and Delete move it too.
- **The steering wheel** (`vr_steering_wheel`, on, in the launcher and on the panel): the cockpit's interior has one, which the game
  leaves out in a race (`InteriorPoints::DrawRace`); it's drawn (`vr::SteeringWheel`). It doesn't turn.
  `--vr_whole_car` (off) draws the race's car, as the chase camera's, in place of the cockpit's model
  (`Car::DrawUpdate`): its wheel comes with the driver's arms, but its doors, floor and console are
  darker and plainer, and the cockpit's model has the seats, rear and roof too.
- **The garage's cabin around the cockpit's** (`vr_garage_interior`, off, "Full car interior" in the
  launcher and on the panel, where it changes at once: the garage's parts are loaded either way;
  `vr/garage_cabin.cpp`): most cars' cockpit cabin ends 35 to 100 centimeters behind the car's middle,
  with nothing behind the seats; the garage's goes on to the rear window. The garage's (file 891 + 226 x
  block + 219 + 2) is drawn first and whole, through the interior's one record
  (`InteriorPoints::DrawRace`), and 1% deeper (`kDeeper`, its clip space's z, `cars.cpp`), so it's seen
  only where the cockpit's has nothing and never flickers through it. Its textures (891 + 226 x block) go
  in the cockpit's second XPR2 slot, which the game leaves empty. The dials, seats and roll cage
  are the cockpit's; the steering wheel is the garage's (+ 219 + 5), drawn in place of the cockpit's.
  The garage's body shell (+ 192), fenders (+ 193, by those fitted) and engine (+ 199, by the car's
  tuning stage) are drawn as deep as the cabin (`SceneCockpit::DrawBody`), painted with the cockpit's
  parts, to fill the gaps in the cockpit's model: the 180SX's shows the road under its hood. Neither the
  race's car nor the cockpit has an engine. The user raced the 180SX (no attract
  race has it) with it: works.
  The garage's texture (`_inte_off`) is painted lighter than the cockpit's (`_inte_on`), 1 to 10 times by
  the car, with the same materials and light, so its materials' color is scaled by `kBrightness`, by car
  and interior color. `itc_recomp/tools/measure_garage_cabins.py` works the table out from the asset
  cache. Looked at on blocks 1 and 7 only. Block 7's roof is black in front, as the game paints it.
- **The cars' reflections** (`vr::View::around`): the game draws one picture for them (camera pass 4,
  looking back past the camera), read by the view's axes, which has little of what a hood shows its
  driver and turns with the head. From the cockpit that pass is drawn all around instead, a cube map
  in one picture:
  - Each of its draws is issued six times (`SceneDraws::DrawAround`), each moved to a face along the
    world's axes by the eyes' push constant (`vr::AroundMatrix`), into 3x2 tiles of 512x768 of the
    pass's own target. Faces see a little past their sides, so no seams. The game still records one
    pass; its shapes aren't left out by where it looks (`vr::SeesAround`, asked by
    `scenery_lists/model_draws.cpp`).
  - The paint's shaders (`glsl/enhanced/car_lamps.frag` with `CAR_CUBE`, compiled by hand into
    `native/generated_vr_car_cube.h`; `LampLight::Around`) read it by the reflected direction in the
    world, from each eye's own place (`View::eye_places`, the pass's eye at +400, not the camera's
    position at +272, which the passes don't use).
  - `vr_reflection_strength` ("Reflection strength" on the panel, percent, 25, the user's pick; 100 is the game's): the
    game's strengths were for a picture mostly black. The paint without the game's `FRESNEL` gets its
    curve too: less seen straight on, more along the surface.
  - At 0 the pass isn't drawn at all (`vr::PaintBare`, asked by `CameraPasses::EnableForView`) and the
    paint is bare.
  - The camera is a meter ahead of the eye in the car (`AimReflections` in `chase.cpp`).
  - As in the game: no sky and no cars in it, and the parts that ask for a real cube
    (`car_ps_18`) reflect nothing. Reflections are as if from far away.
- **The game's view is wider than the eyes'**: `cameras.cpp` sets the main pass's field of view
  outright, since no zoom gives one past 90 degrees (`PassSetZoom`'s angle, the whole height's, is
  an arc tangent).
- **A frame is for both eyes** when its packet's `vr.on` is set (`vr::FrameView`): the race's camera
  is the cockpit's. Every other frame is flat.

## Both eyes

Each half of the 3D view's target is an eye's. `SceneDraws::DrawEyes` issues every draw twice, with
the half's viewport and a matrix from the game's camera's clip space to the eye's, so the draws the
game hands over stay as they are:

| What | Matrix |
|---|---|
| The world (course, cars, shadows, sprites in the 3D view) | `vr::EyeMatrix` |
| The HUD | `vr::PanelMatrix`: a panel fixed to the car, where `vr_screen_*` put it |
| Post effects and fades over the whole screen | none, drawn once over both halves |

- The matrix reaches the shaders without new versions of them: the backend's `CreateShader` adds it
  to a vertex shader's SPIR-V (`eye_matrix.cpp`: a push constant, multiplied in before each return).
  Shaders with push constants of their own can't take it; those make their modules themselves.
- The lamps' cones are drawn once an eye (`BeamRun`'s `eye`, `UpscaleScene::SeeFrom`).
- `vr_hud=false` leaves out the race's HUD: `RaceHudMachine`'s handlers mark its draws as they're
  added (`draws::ui::HudScope`, `Draw::hud`), so it runs as ever and the menus, the wrong-way warning
  and the countdown's numbers still show.
- Flat frames are blitted onto a panel in each half in `EndFrame`, so a frame dump doesn't show it.

Known limits: glow is blurred over the picture's middle, from one eye's half into the other's, and
the nitrous' distortion bends both halves as one picture.

Flags: `--vr_look_yaw`, `--vr_look_pitch`, `--vr_look_roll` (degrees, for tests),
`--vr_eye_distance` (millimeters).

## The settings' panel

`src/gpu/vulkan-vr/panel.{h,cpp}`, the VR renderer's own: the ray tracing and enhanced renderers' panel
(`gpu/vulkan-rt/panel.h`) has nothing of VR. The same hotkey, `hotkeys.rt_panel` (F1), opens
whichever renderer's is running (`app/hotkeys.cpp`); `--vr_panel=true` starts with it open. It has the
seat, the HUD's switch, the reflections' strength, the HUD's and menus' screen (`vr_screen_distance`, `vr_screen_width`, `vr_screen_height`),
"Reset" (the way the head faces becomes straight ahead), under "Tweaks" "Enhanced vertex precision" (`precise_vertices`, on;
[camera-relative.md](camera-relative.md)) and the lighting, and saves them to `itc.toml`.

It's drawn into an image of its own, which the window shows in its corner and the headset as a panel
to the left in the car (a second quad layer), with a pointer of its own for the mouse.

## The headset

`src/vr/openxr.{h,cpp}`. OpenXR's runtime (SteamVR, Monado) knows the hardware and does the lenses,
the reprojection and the showing; nothing here is about one headset. Its loader is opened at run
time (`libopenxr_loader.so.1`, `openxr_loader.dll`), so a PC without it starts as before; the
headers are the `OpenXR-SDK` submodule's. The runtime used is the system's active one
(`active_runtime.json`). On Linux the loader is the system's; Windows has none, so the normal
Windows build makes `openxr_loader.dll` from the submodule and its zip ships it
([windows.md](windows.md)). Plain Wine has no runtime, so there the eyes go side by side in
the window. Proton has one (`wineopenxr`, which hands the calls to Linux's active runtime): the
Windows zip played in the headset under Proton 11 through SteamVR, races at the headset's 80 fps.
Not tried yet on Windows itself.

- **Vulkan**: the runtime names the instance's and device's extensions and the GPU
  (`XR_KHR_vulkan_enable`), so `Connect` comes before the backend makes its instance.
- **One image for both eyes**, a half each, in the game's 16:9: the resolution scale is set so each
  half is at least what the headset asks for (`--vr_scale`, percent). The window shows the same.
  Both eyes share one image, so the runtime's largest one limits it (SteamVR: 8192 wide, 203% with
  2016 an eye; the log says when). It's read at start-up, so its slider is in `itcconfig` ("Headset
  resolution", in the window's resolution's place with this renderer), not on the panel.
- **The colors** are a screen's (sRGB) already, so the frame is scaled into an image of ours and
  copied as it is: a blit into an sRGB image would convert them again.
- **Pacing**: `xrWaitFrame` at the end of `EndFrame`, before the game's thread goes on, so races run
  at the headset's rate. `delta_time` is turned on for it (`main.cpp`) and `max_fps` raised.
- **The head** is located on the game's thread (`Look`) for when the frame after the one being drawn
  is shown, and that same pose goes with the frame to the runtime, which makes up for moves since.
- **Straight ahead** is where the head looks when the headset is put on, when both sticks are
  pressed in, on Home, the middle mouse button or the runtime's own recentering.
- **Flat frames** are a quad where `vr_screen_*` put it: 2 m ahead, 2.6 m wide.
- A headset whose screens are turned outward gets a wider picture that holds what each sees, as both
  eyes are drawn looking where the head does.
- `--vr_headset=false` leaves the headset alone (for tests: it also leaves `delta_time` as it is).

## Order of work

| Step | What | Checked by |
|---|---|---|
| 1 (done) | The copy | tick 420 of an attract race (`--attract_seed=1 --delta_time=false --msaa=4x`, the left-out settings off in both): all 20 dumped images identical to the enhanced renderer's, with the lamps' light, cones and shadows off and on. To do: a run with Vulkan's validation layer (not installed on the development PC) |
| 2 (done) | The cockpit view held in races, looking around with the stick or mouse, and a wider culling view | attract races (`--attract_view=1`) dumped at tick 300, looking ahead, 75 degrees left, 60 right (up and leaned), and 170 around: the interior is whole in all of them and nothing is culled that shows. To do: the mouse and stick, by the user |
| 3 (done) | Both eyes, side by side on the monitor | the same frames: what's near is shifted between the eyes, what's far isn't; the lamps' cones are at their lamps in both; every vertex shader the matrix is added to passes `spirv-val`. The user has seen the garage flat in both halves and a race from it, which looks correct |
| 4 (done) | OpenXR: the floating screen and races | an attract race with a Rift S on SteamVR: a steady 80 fps, the head tracked, both eyes at its resolution. Played in the headset by the user: the garage, races, the settings' panel, the HUD's switch and sound work |
| 5 | The HUD's panel, comfort (no camera shake, a level horizon) | a headset |
