# The enhanced Vulkan renderer (`--renderer=vulkan-enhanced`)

**Status: step 1 done, 2026-12-23**: the copy runs and draws what plain Vulkan does.
Nothing is upscaled yet.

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

## Upscaling (to do)

As the ray tracing renderer's (`ray-tracing.md`, step 17): the same `--upscaler` and
`--upscaler_quality`, the 3D view drawn smaller, with one sample while FSR is on
(`--msaa` is for when it's off).

What can't be copied is the cars' motion: `glsl/rt/motion.comp` finds which part a
pixel shows with a ray. Here the cars' parts are to be drawn once more into the motion
image, with this frame's and the last frame's matrices.

## Order of work

| Step | What | Checked by |
|---|---|---|
| 1 (done) | The copy | tick 300 of an attract race (`--delta_time=false --msaa=4x`): all 20 dumped images identical to plain Vulkan's, two runs of each |
| 2 | FSR, and the cars' motion | `--upscaler_debug`, frame dumps, then the user in motion |
| 3 | The settings over the game (F1), `itcconfig`, `itc.toml` | the user |
