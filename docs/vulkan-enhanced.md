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
| Built in | the builds the ray tracing renderer is in (`ITC_RAY_TRACING`) |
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
- It fades out from 60 to 120 m.

It costs about 0.7 ms of GPU time at 1920x1080 on the development PC (0.8 to 0.9 ms a frame
without it), measured with a reach of 1 m.

## Order of work

| Step | What | Checked by |
|---|---|---|
| 1 (done) | The copy | tick 300 of an attract race (`--delta_time=false --msaa=4x`): all 20 dumped images identical to plain Vulkan's, two runs of each |
| 2 (built) | FSR, and the cars' motion | tick 300 at quality, 1920x1080: the picture, and `--upscaler_debug` (the car's body goes with the camera, its wheels turn); the user says it looks good in motion |
| 3 (built) | The settings over the game (F1), `itcconfig`, `itc.toml` | a race with the panel open and `--upscaler_test`: every quality switched to, no errors; the user used the panel in a race. To do: `itcconfig`'s tab |
| 4 (built) | Ambient occlusion | tick 300: off, all 20 images identical to plain Vulkan's; on, with 4x MSAA and with FSR at quality, the picture and `--ao_debug`; the user says it looks fine in motion |
