# The enhanced Vulkan renderer (`--renderer=vulkan-enhanced`)

**Status: built, 2026-12-23**: the copy draws what plain Vulkan does, FSR runs in races, and its
settings are over the game (F1) and in `itcconfig`. The user says races look good (quality and
native, with the panel used in play). Ambient occlusion with FSR looks fine to
the user too, in a session at 144 fps through the garage, a parking area and races (FSR didn't
run in the parking areas before 2026-12-23). Not looked at: `itcconfig`'s Enhancements tab.

The game's own graphics, as the Vulkan backend draws them, with AMD's FSR 3.1 and ambient
occlusion on top: the ray tracing renderer (`ray-tracing.md`) without its rays. It needs no ray
tracing GPU.

## The backend

| | |
|---|---|
| Folder | `itc_recomp/src/gpu/vulkan-enhanced/`, copied from `src/gpu/vulkan-rt/` with the rays, denoiser, and background compiles taken out; its settings panel (`gpu/vulkan-rt/panel.cpp`) is shared, showing the upscaling and the ambient occlusion |
| Namespace | `gpu::vulkan_enhanced`, its `vk::` function table inside it |
| Chosen in | `src/native/renderer.cpp` |
| Built in | the builds the ray tracing renderer is in (`ITC_ENHANCED_RENDERING`): not the Windows compat and 32-bit ones |
| Pipeline cache | `cache/pipelines_enhanced.bin` |
| Swapchain | 4 images, or 2 with vsync (`--swapchain_images` is the Vulkan backend's alone) |

A fix made to the Vulkan backend has to be made here too.

## Upscaling

As the ray tracing renderer's (`ray-tracing.md`, step 17): the same `--upscaler`,
`--upscaler_quality` and `--upscaler_debug`, the 3D view of races, parking areas and the garage
drawn smaller, with one sample while FSR is on (`--msaa` is for when it's off). `Passes` knows
either renderer's scene as a `MainView` (`native/main_view.h`).

- **The scene** (`native/upscale_scene.cpp`): what `RtScene` does for FSR, without what rays need:
  the camera of this frame and the last, cuts, and how far each of the cars' parts moved.
- **Motion** (`glsl/enhanced/`): `motion.comp` gives every pixel the camera's move, from the
  view's depth. The ray tracing renderer finds the cars' parts with a ray a pixel. Here the parts
  that moved are drawn again over that (`part_motion.vert`, `.frag`), each with its place then
  minus its place now. A pixel is written only where the part's distance is the view's depth's
  (within 1 cm + 0.2%), so there's no depth test and what's hidden stays out. Parts that are
  see-through but write depth, and skinned ones, count too: the rays' scene leaves them out.
- **FSR** (`gpu/vulkan-enhanced/upscale.cpp`): the same library and glue as the ray tracing
  renderer's (`gpu/vulkan-rt/fsr/`). Each backend has a Vulkan function table of its own, so it
  hands the glue its functions first (`fsr/device_functions.h`).

Known: the garage's upside-down car (its floor's reflection) gets the camera's move alone.
See-through things (smoke, light trails) have no mask for FSR, as in the ray tracing renderer.

**Checked against the rays' motion** (the same tick, quality, `--upscaler_debug` in both): the
median difference is 0, and 2% of the pixels are off by more than one, on the car's glass, rims
and outlines. The rays give the glass and rims the background's motion; here they go with the car.

**Signs are softer than with ray tracing** at the same quality, mostly by their light: the
game's own overexposes them (57% of the yellow sign's pixels clipped, 3% with ray tracing),
which eats thin letters. Others were about 10% softer too, unexplained; it isn't the motion.

**Sharpening** (`--upscaler_sharpness`, percent, 0 by default; the ray tracing renderer has it too)
is FSR's own last step (RCAS), which doesn't run at 0. Its weakest is already a quarter of its
strongest, so there's a small jump from 0 to the slider's first step.

## Ambient occlusion

`--ao` (off by default): soft shadows in corners, at the foot of walls and under cars, from the
view's depth. `--ao_strength` (percent), `--ao_radius` (how far apart things darken each other,
in centimeters, 400 by default, up to 1000) and `--ao_debug` (it alone, white where nothing is darkened).

- **When**: before the 3D view's first draw that's blended and tested against the depth
  (`Passes::State::DrawOcclusion`), once a frame. In races, parking areas and the garage every
  solid draw comes before it, and light trails, smoke, lamps' glows and glass after, so those
  aren't darkened.
- **The passes** (`gpu/vulkan-enhanced/occlusion.cpp`, `glsl/enhanced/occlusion*`), at the 3D
  view's size, FSR on or off:
  1. `occlusion_depth.comp`: the depth as meters from the eye (with MSAA, the first sample's).
  2. `occlusion.comp`: "visibility bitmasks" (Therrien, Levesque and Gilet, 2023), GTAO with the
     covered part of each slice kept as 32 bits: 2 slices of 12 samples (24 past a reach of 4 m), turned by a 4x4
     pattern, and each frame too with FSR, which takes the frames' mean.
  3. `occlusion_blur.comp`: the pattern's mean over the same surface.
  4. `occlusion.frag`: the color multiplied by it, every sample alike.
- **The camera** is `UpscaleScene`'s, found without an upscaler too. Places are worked out from
  the eye, in doubles on the CPU: world places in floats are too coarse for a normal.
- **Direct light isn't darkened.** The game paints its lights into the same color, so a bright or
  strongly colored pixel is left as it is (`occlusion_blur.comp`): without that the neon under
  the cars was much duller.
- **Meshes**: a place with something nearer to both sides of it within 3 pixels, in two
  directions or more, isn't darkened. Fences otherwise made a dark dot of each hole.
- **Road markings**: they're sheets a few centimeters over the road, so what's less than 12 cm over a
  level place doesn't darken it (`kSheets`, `occlusion.comp`), or each had a dark line along its edge.
- It fades out from 60 to 120 m.

It costs about 0.7 ms of GPU time at 1920x1080 on the development PC (0.8 to 0.9 ms a frame
without it), measured with a reach of 1 m.

## Per-object motion blur

`--motion_blur_style=per_object` (`original` by default) with `--motion_blur` on: each thing
blurred by its own motion, in place of the game's blur. `--motion_blur_strength` (percent, 100)
and `--motion_blur_debug` (each pixel's blur alone, red across and green up and down).

- **The game's own** (`post_effects/record.cpp`, pair 33) takes 3 samples one way along the
  scenery's motion, and is drawn into the 3D view before the glow, so before an upscaler too.
- **When**: as the view goes into the frame (`Passes::State::ResolveIntoTarget`): after FSR, which
  wants a sharp picture, and before the HUD. `MotionBlur::Record` marks its packet
  (`draws::MarkObjectBlur`, with the time the race moved on); its quad and velocity draws are then
  left out. Races and replays only, as the game's.
- **The motion** (`gpu/vulkan-enhanced/motion.cpp`) is made by the passes FSR's is, into an image
  of its own, FSR on or off and with MSAA (`-DMULTISAMPLED`), and each pixel's distance with it.
  Parts go along the line they're on at that moment (`UpscaleScene::DescribeBlur`), not straight
  from their last place as for FSR: a wheel would blur across itself. A part's turn is held to a
  third of a radian to each side.
- **The passes** (`motion_blur.cpp`, `glsl/enhanced/motion_blur*`): the longest blur in each tile,
  then in the tiles around it, then 24 samples along it, each counted by whether it's in front and
  reaches the pixel, or is behind and the pixel's own blur opens it up (McGuire and others, 2012
  and 2013). With a view smaller than the frame, outlines mix the four nearest places, or they
  have steps.
- **Length**: 1/60 s of motion at 100%, at any frame rate, at most a 27th of the picture's height
  to each side.
- **Limits**: smoke, light trails and glass blur with what's behind them, and shadows and neon on
  the road with the road. Past half a turn a frame (a wheel at 30 fps, at speed) the measured turn
  is wrong, so the wheel's blur may be too short or none in some frames.

It costs about 0.4 ms a frame more than the game's own at 1920x1080 on the development PC
(attract races, uncapped, without FSR).

## Street lamps and headlights

Three switches, all off by default (the original's look), in the F1 panel, `itcconfig` and
`itc.toml`: `lamp_light` ("Enhanced dynamic lighting"), `lamp_beams` ("Street lamp cones") and
`headlight_beams` ("Headlight cones"). The lamps' places
come from the course's light meshes (`native/lamp_beams.cpp`, `LampBeams`): 7,224 of them, 3,529 in
tunnels. All of it is this backend's own, the ray tracing renderer's lamps apart.

### Lamp light

`--lamp_light`: the lamps light the course and the cars as real lights, and the light painted into
the course's vertices is left out (`--lamp_light_baked`, percent, brings it back).

- `native/lamp_light.cpp` packs the lamps near the eye into a grid of 32 m squares: every
  one in it, up to 8,192 (some 2,400 around a tunnel; a limit of 1,024 left tunnels dark); `gpu/vulkan-enhanced/lamp_light.cpp` gives it to the shaders as set 0.
- `glsl/enhanced/course_lamps.*` replaces the course's shaders, `car_lamps.frag` the cars'. The
  cars' headlights are ours too (below); the game's directional light and ambient light on them don't.
- An even fill stands for the sky and the city (`--lamp_light_fill`, percent), or what no lamp
  reaches would be black. `--lamp_light_brightness` (percent, a slider) is the lamps', the tunnels' too.

### Light cones

`--lamp_beams`: a cone of lit haze under each street lamp near, in place of most of its glow
sprite, which shrinks to the lamp's core (`lamp_glow.vert`). `lamp_beams.frag` takes 8 samples
along each view ray through a cone and stops at the view's depth. Drawn where the ambient
occlusion is, after the solid draws. `--lamp_beams_strength` (percent, 100).

### Lamp shadows

`--lamp_shadows` (on by default, with either of the two above): the course and the cars throw
shadows in the street lamps' light and cones. In the tunnels' lamps' light only the cars do.

- A map looks straight down from its lamp, 78 degrees to each side, 16-bit depth
  (`gpu/vulkan-enhanced/lamp_shadows.cpp`). Needs `shaderOutputLayer`; without it everything's lit.
- **The course's**: 512x512 for each of the nearest 128 lamps within 250 m. Drawn once and kept, at
  most 8 a frame; drawn again when a piece of the course not seen before is near. The pieces
  (`native/lamp_shadows.cpp`) are kept from the draws they're first seen in, so what the camera
  hasn't seen yet throws no shadow. Fences and other alpha-tested draws throw none.
- **The cars'**: 1024x1024 for the nearest 48 lamps with a car within 45 m (a tunnel's: 22 m),
  every frame.
- **The game's own shadow under each car** (a picture of the cars from above that the road's
  shaders subtract) is left out with `lamp_light` on, unless there are no shadow maps (`more.x` in
  `lamp_light.glsl`). What darkens the road right under a car is then the ambient occlusion; with
  `ao` off the car looks a little as if it floats.
- What's less than 35 cm over a place throws no course shadow on it: the road's markings are
  sheets up to 25 cm over the road.

### Headlights

With `--lamp_light` every car's headlights light the course and the other cars from where each lamp
is, in place of the game's one light a car from its middle (`--headlights=false`: the game's).

- **Which:** the packet's (`draws::CarLight`, `car_scene_draw/car_lights.cpp`): place, aim, color,
  falloff and cone, the standard or the full beam's as the car has it. The nearest 48 within 250 m
  (`native/headlights.cpp`), in the lamps' buffer. `--headlight_brightness` (percent, 100) is both
  stages', and their cones'.
- **The beam's shape** is worked out (`head_picture` in `headlights.glsl`) after the game's picture
  of it (`plmask00`: two bright spots for the car's one light, and a dim light on the road before
  it): one spot a lamp, a little out to its side, as the game's are.
- **Shadows** (`gpu/vulkan-enhanced/headlights.cpp`, with `--lamp_shadows`): the nearest 16 lamps
  have a 1024x1024 map each, drawn every frame: the course and the other cars as far as
  the light reaches. Not the road nor what's flat on it (`headlight_maps.frag`: the light only grazes it),
  nor the car's own body, fences or other alpha-tested draws.
- **Cones** (`--headlight_beams`): `headlight_beams.frag`, 24 samples a view ray through the
  beam, blocked by the same maps, as far as the light; brighter for an eye the light comes toward. Drawn
  with the street lamps' (`lamp_beams.cpp`), with or without them.
- **Reach:** `--headlight_distance` (30 m, the user's pick): the light, its shadows and the cones fade to nothing
  there. At 150 m, the first try, the shadows looked far too long to the user.
- **Size:** `--headlight_width` and `--headlight_height` (percent, 100) stretch the light on things
  and the cones alike; the shadow maps widen to hold it, so they're coarser over 100.

### Tail and brake lights

The game's light nothing. With `--lamp_light` (and `--tail_lights`, on) each car has a red light a
side (`Headlights::AddRear`): its tail lamps', and its brake lamps' while it brakes, merged, their
strengths added. How bright they are, by the angle and the distance, and the 20 m they reach are the
ray tracing renderer's (`docs/ray-tracing.md`, step 5). They're in the headlights' list, after them
(`wide.x` 0 tells one), so they light the course and the other cars in the same code, and the nearest
16 have shadow maps (layers 16 to 31), as far to the sides as `kRearHalf`; past that nothing's in
their way. No cones. `--tail_light_brightness` (percent, 40, the user's pick; the ray tracing renderer's too).

## Car reflections

`--car_screen_reflections` ("Enhanced car reflections", off by default), in races and replays: the
paint and glass that reflect (`car_lamps.frag`'s programs with `ENV_SPHERE`) show what's on the
screen, in place of the game's one small round picture, where the screen has it.

- **The picture** is the last frame's 3D view as it's in the frame (upscaled or not, with the lamps'
  glows, before the motion blur and the HUD) and each pixel's distance, copied by
  `gpu/vulkan-enhanced/car_mirror.cpp` (`Passes::State::KeepCarMirror`). Not used across a cut.
- **The ray** (`glsl/enhanced/car_mirror.glsl`): 64 even steps on the screen up to 200 m, then six
  halvings. With nothing hit, the sky or what's far where the ray ends up. It fades out near the
  picture's edges and as it turns back toward the eye; the game's picture is there instead.
- **The car itself** is left out: what's seen inside its box, where it was in that picture. The box is
  measured from the meshes that share the body's matrix (`UpscaleScene::FindCars`; x is along the
  car, z across).
- **The game's picture** (256x256) is drawn at 4 times its size with it, unless
  `--reflection_resolution` is set.
- **The light**: with `--lamp_light` off the same shader runs with the game's own light (`kOwnLight`).
- **Limits**: only what the last frame shows, so a rear bumper in the chase view has mostly the
  game's picture. Edges can be a little jagged: one ray a pixel, not smoothed.

`--car_screen_reflections_debug`: what's found on the screen alone. Cost not measured.

## Order of work

| Step | What | Checked by |
|---|---|---|
| 1 (done) | The copy | tick 300 of an attract race (`--delta_time=false --msaa=4x`): all 20 dumped images identical to plain Vulkan's, two runs of each |
| 2 (built) | FSR, and the cars' motion | tick 300 at quality, 1920x1080: the picture, and `--upscaler_debug` (the car's body goes with the camera, its wheels turn); the user says it looks good in motion |
| 3 (built) | The settings over the game (F1), `itcconfig`, `itc.toml` | a race with the panel open and `--upscaler_test`: every quality switched to, no errors; the user used the panel in a race. To do: `itcconfig`'s tab |
| 4 (built) | Ambient occlusion | tick 300: off, all 20 images identical to plain Vulkan's; on, with 4x MSAA and with FSR at quality, the picture and `--ao_debug`; the user says it looks fine in motion |
| 5 (built) | Per-object motion blur | tick 300: `original`, all 21 images identical to plain Vulkan's; `per_object` with 4x MSAA, with FSR at quality, and at 144 fps, the picture and `--motion_blur_debug`; a race with `--upscaler_test`, no errors. To do: seen in motion |
| 6 (built) | Street lamps: light, cones, shadows, and their two settings | ticks 420 and 600 from the chase camera: with all of it off and no FSR, the picture identical to plain Vulkan's (before the shadows); the user says the light and the shadows look good; a tunnel (`--attract_seed=3`, tick 400): about as bright as the original, the car's soft shadow in place of the game's |
| 7 (built) | Headlights: light, shadows, cones | tick 420 of `--attract_seed=1` from the chase camera, against the game's; the user drove with it. To do: full beam checked by me |
