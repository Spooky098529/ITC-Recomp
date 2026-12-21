# Older hardware

This page covers which GPUs and APIs the game supports now, and which ways
of reaching older hardware were considered. The Vulkan backend needs Vulkan
1.3 with dynamic rendering, on Linux and Windows. On Windows, the Direct3D
11 backend (`renderer = "d3d11"`) also reaches GPUs that have no usable
Vulkan driver, down to Direct3D 10-class hardware (feature level 10_0). The
cheapest next step for older GPUs would be lowering the Vulkan floor to 1.1
or 1.2; that hasn't been started. An OpenGL backend isn't worth it while
D3D11 covers Windows. A Direct3D 9 backend was assessed (2026-12-19) as
not worth doing; an experimental one exists anyway on the
`d3d9-experimental` branch (below).

## What's supported now

### Vulkan (Linux and Windows, the default)

Device setup is in `src/gpu/vulkan/backend.cpp` (paths here are under
`itc_recomp/`):

- **Hard requirements.** `apiVersion` must be at least 1.3, or the
  renderer logs "native renderer: needs Vulkan 1.3" and stops. The
  `dynamicRendering` feature is required too ("needs dynamic rendering").
  The instance asks for `min(loader version, 1.3)`, so an older loader
  isn't the problem.
- **BC1/2/3/5 textures** are used with no fallback (`src/native/textures.cpp`,
  `src/gpu/vulkan/types.h`). The device's `textureCompressionBC` feature is
  neither checked nor enabled at device creation. The drivers it has run
  on so far all have BC and accept this. A GPU without BC (Mali, for
  example) would probably fail when textures are made, with no clear
  message.
- **Used where present, skipped where not:** `shaderDemoteToHelperInvocation`
  (1.3), `samplerMirrorClampToEdge` (1.2), and from 1.0 clip and cull
  distance, `fullDrawIndexUint32`, independent blend, anisotropy, and cube
  arrays.
- **Vertex inputs:** fewer than 24 vertex attributes or bindings is only
  logged as an error; the device isn't refused.
- **Shaders** are SPIR-V compiled ahead of time from our GLSL with
  `glslc --target-env=vulkan1.3` (`src/native/glsl/compile.sh`,
  `glsl/scene/compile_scene.py`) and checked in as `generated_*.h`
  ([shaders.md](shaders.md)).
- **Texture arrays** are required: the merged course draws sample their
  textures from arrays grouped by class ([draws.md](draws.md),
  [textures.md](textures.md)). The array size is capped at the device's
  `maxImageArrayLayers`.

### Direct3D 11 (Windows only)

The device is made in `Backend::CreateDeviceAndSwapchain`
(`src/gpu/d3d11/backend.cpp`). It asks for feature levels 11_1, 11_0, 10_1
and 10_0, in that order. Without D3D11.1's runtime (Windows 7 without its
Platform Update) a list that names 11_1 is refused, so the backend retries
without 11_1. The start-up line names the level it got. More detail is in
[d3d11-backend.md](d3d11-backend.md).

| Feature level | Example GPUs | Shader model | What changes |
|---|---|---|---|
| 11_1, 11_0 | anything DX11: NVIDIA Fermi (GeForce 400/500) and later, AMD HD 5000 and later | 5.0 | everything; 2048 array layers, 16384-texel images |
| 10_1 | AMD HD 3000/4000, NVIDIA GeForce 200 (some) | 4.1 | no compute shaders, so `--xbox_gamma` is skipped (logged once); 512 array layers, 8192-texel images (the resolution scale is capped to fit) |
| 10_0 | NVIDIA GeForce 8/9/200, AMD HD 2000 | 4.0 | as 10_1, and MSAA is off (a shader can't read a multisampled depth image at 10_0, which the game's resolve needs); `msaa` gives 1 sample with a warning |

The Windows-version paths are separate from the feature level. Without
D3D11.1 constant buffer offsets (Windows 7), each draw's constant blocks go
into buffers of their own. Without the flip model (Windows 7), the swap
chain uses bitblt.

Flags for testing these paths (all in `src/native/renderer.cpp`):

- `--d3d11_feature_level=11_0|10_1|10_0` (empty by default: the highest
  the GPU has) makes the device at that one level.
- `--d3d11_warp` (off) makes the device on WARP, Microsoft's software
  rasterizer, which enforces each level's rules. It only works on real
  Windows.
- `--d3d11_as_windows_7` (off) leaves out D3D11.1 and the flip model even
  where they're present.

Under Wine, DXVK runs all three levels, but it doesn't enforce the 10_x
rules (it sits on a full Vulkan driver). Those runs show that the paths are
taken, not that a 10_x driver accepts them. No real Direct3D 10-class GPU
and no WARP run has checked them yet. Fermi on Windows 7 is checked through
the Windows 7 test PC ([windows.md](windows.md)). Players with such GPUs set
`renderer = "d3d11"` in `itc.toml` themselves. There's no automatic
fallback from Vulkan (the user's call).

### CPUs

x86-64-v2 for the Linux and main Windows builds. On Windows, the compat
build needs only x86-64 with SSE3 (AMD K10, Intel's Pentium D and newer). ARM builds need ARMv8-A ([windows.md](windows.md),
[arm-port.md](arm-port.md)).

## Plan: Vulkan 1.1/1.2 (not started)

This would reach GPUs whose drivers stopped at Vulkan 1.1 or 1.2 (from
memory, not checked: NVIDIA Kepler, older AMD GCN and older Intel iGPUs on
Windows drivers). On Windows, D3D11 already covers those GPUs, so the gain
is mostly on Linux, where Mesa already gives 1.3 to many of them anyway.
Wait until a player reports a GPU that falls in the gap.

1. **Log first.** Have the log name the device's `apiVersion` and driver
   version, and whether it has `VK_KHR_dynamic_rendering`, demote to helper
   and mirror clamp. Then get logs from testers who have such GPUs. Wine
   can't stand in, because it uses the host's Vulkan driver.
2. **Dynamic rendering.** It's used at two pipeline creation sites
   (`VkPipelineRenderingCreateInfo`) and one `vkCmdBeginRendering` site in
   `src/gpu/vulkan/backend.cpp`. There are two ways to handle it:
   - `VK_KHR_dynamic_rendering` below 1.3: enable the extension, chain its
     features struct, and load `vkCmdBeginRenderingKHR`/`EndRenderingKHR`
     in `src/gpu/vulkan/functions.h`, which loads only core names today.
     This is small, but drivers that stopped at 1.1/1.2 often lack the
     extension.
   - `VkRenderPass` + `VkFramebuffer`: works on every Vulkan 1.0 device,
     but needs render passes and framebuffers cached per attachment set.
3. **SPIR-V version.** The checked-in SPIR-V targets Vulkan 1.3. Supporting
   1.1 or 1.2 means compiling the shaders again for the lower target (the
   shader generators run only when the user asks) and keying the pipeline
   cache by it.
4. **Optional features** below 1.3 come from extensions:
   `VK_EXT_shader_demote_to_helper_invocation` and
   `VK_KHR_sampler_mirror_clamp_to_edge` (on 1.1). Both are already
   optional.
5. **BC textures.** Check `textureCompressionBC` and refuse the device with
   a clear message when it's missing (or add a software BC decoder, which
   would be a separate piece of work).
6. Update the error message and the README's requirement.

## Why not OpenGL

- **Windows doesn't need it.** GPUs with no Vulkan driver there (Fermi,
  TeraScale, the GeForce 8 to 200 series) have D3D11 at 10_0 or better.
- **It would only be for Linux GPUs with no Vulkan** (NVIDIA Fermi and
  older on nouveau, AMD TeraScale on r600). Those come with old CPUs, and
  their GL drivers have a high CPU cost per draw.
- **It's cheaper than it used to be, but still a second backend.** The
  renderer now talks only to `gpu::Backend` (`src/gpu/backend.h`), and
  every shader is our own GLSL with HLSL generated through SPIRV-Cross, so
  a GL backend could take GLSL from SPIRV-Cross the same way. Even so, it
  would be a third implementation of every backend call (descriptor-style
  bindings, uniform blocks kept on the GPU, texture arrays, resolves),
  tested on hardware nobody here has.
- **Floor.** Drawing needs texture arrays and uniform buffers (GL 3.x
  level). Storage buffers are used only by the optional `--xbox_gamma`
  compute pass.

Only consider it if a Linux player shows up with a GPU that has no Vulkan
driver and a GL driver that can keep up with the game's draw count.

## Direct3D 9 (assessed 2026-12-19: not worth doing)

A Direct3D 9 backend would add GPUs older than Direct3D 10 (shader model 3
parts such as the GeForce 6/7 and Radeon X1000). It isn't worth doing:

- **The CPUs mostly don't qualify or are too slow.** Many machines with
  those GPUs have CPUs that fail even the compat build's baseline (x86-64
  with SSE3), such as 32-bit-only CPUs and early Athlon 64s without SSE3.
  Those that pass (Pentium D, later Athlon 64, early Core 2) are slower
  than the K10 test PC, which is already CPU-bound in races.
- **No texture arrays.** Direct3D 9 has none, and the merged course draws
  depend on them. It would need a separate unmerged draw path, or atlases.
- **A whole shader set for shader model 3.** Every shader would need an SM3
  version: SPIRV-Cross's HLSL output for SM3 is limited, there are no
  integer operations, and register limits are tight.
- **The route, if it's ever wanted:** feature level 9_3 inside the existing
  D3D11 backend, not a separate D3D9 backend. That keeps one Windows
  backend and is the same API with fewer features (still no texture arrays
  in shaders, and shader model 4.0 level 9_3 profiles).
- **Tried anyway (2026-12-21):** the `d3d9-experimental` branch has a
  shader model 3 set ([d3d9-shaders.md](d3d9-shaders.md)) and a Direct3D 9
  backend (`renderer = "d3d9"`, [d3d9-backend.md](d3d9-backend.md)) that
  draws the game, survives a lost device and window resizes, and matches
  Vulkan's frames under Wine (DXVK and wined3d). Without texture arrays
  every material that shares no texture draws alone (about 1,800 draws a
  frame in a race), and it has one sample (no MSAA yet). Not yet run on
  real SM3 hardware, so the CPU and draw-count points above still stand.

History: [archived_docs/old-hardware.md](archived_docs/old-hardware.md)
(the original 2026-10 assessment, written when the SDK's shader translator
and the replay still existed).
