# The VR renderer (`--renderer=vulkan-vr`)

**Status: begun, 2026-12-23.** The backend is a copy of the enhanced one and draws the same
picture on the monitor. Nothing of VR is there yet. It's on the local branch `vulkan-vr`, and
isn't in `itcconfig` or `itc.toml`'s comments until there's something to play.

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
`ao`), whatever `itc.toml` says, and the F1 panel neither shows nor saves them here.

- `gpu::Backend::KnowsView` is why `UpscaleScene` (the view's camera, the lamps) is made
  without an upscaler.
- The lamps' shaders have the car reflections' two images in their set, so `lamp_light.cpp` binds
  one texel each, never read.

## Order of work

| Step | What | Checked by |
|---|---|---|
| 1 (done) | The copy | tick 420 of an attract race (`--attract_seed=1 --delta_time=false --msaa=4x`, the left-out settings off in both): all 20 dumped images identical to the enhanced renderer's, with the lamps' light, cones and shadows off and on. To do: a run with Vulkan's validation layer (not installed on the development PC) |
| 2 | The cockpit view held in races, looking around with the stick or mouse, and a wider culling view | whether the interiors hold up when looked around in |
| 3 | Both eyes, side by side on the monitor | |
| 4 | OpenXR: the floating screen first, then races | a headset |
| 5 | The HUD on a panel, recentering, comfort (no camera shake, a level horizon) | a headset |
