# The enhanced Vulkan renderer (`--renderer=vulkan-enhanced`)

**Status: steps 1 and 2 built, 2026-12-23**: the copy runs and draws what plain Vulkan does,
and FSR runs in races. FSR in motion, the parking areas and the garage haven't been looked at.

The game's own graphics, as the Vulkan backend draws them, with AMD's FSR 3.1 on
top: the ray tracing renderer (`ray-tracing.md`) without its rays. It needs no ray
tracing GPU.

## The backend

| | |
|---|---|
| Folder | `itc_recomp/src/gpu/vulkan-enhanced/`, copied from `src/gpu/vulkan-rt/` with the rays, denoiser, background compiles and settings panel taken out |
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

## Order of work

| Step | What | Checked by |
|---|---|---|
| 1 (done) | The copy | tick 300 of an attract race (`--delta_time=false --msaa=4x`): all 20 dumped images identical to plain Vulkan's, two runs of each |
| 2 (built) | FSR, and the cars' motion | tick 300 at quality, 1920x1080: the picture, and `--upscaler_debug` (the car's body goes with the camera, its wheels turn). To do: the user in motion |
| 3 | The settings over the game (F1), `itcconfig`, `itc.toml` | the user |
