# The Direct3D 9 backend (experimental)

`gpu::d3d9::Backend` (`itc_recomp/src/gpu/d3d9/backend.h`, `backend.cpp`) is
`gpu::Backend` over plain Direct3D 9.0c with shader model 3: an experiment for
shader model 3 GPUs (GeForce 6/7, Radeon X1000). It's Windows only and works
on the `d3d9-experimental` branch. It's chosen with `--renderer=d3d9` (or
`renderer = "d3d9"` in `itc.toml`), like `"d3d11"`, and never chosen
automatically, never as a fallback.

The game code and `gpu::Backend`'s interface are unchanged: the backend
implements the same interface as the Vulkan and D3D11 backends. Its shaders
are the hand-written SM3 set in `itc_recomp/src/native/d3d9_shaders/`
(`docs/d3d9-shaders.md` is their spec).

## Status (2026-12-21)

Steps 1-4 of the plan are done; step 5 is left (see "Step 5: what's left"
below). MSAA is set aside for later (decided 2026-12-21): the backend keeps
one sample, and its notes are under "Later: MSAA via StretchRect".

| Step | What | State |
|---|---|---|
| 1 | Device, swap chain, present, clear | Done |
| 2 | The backend's own passes (blit, resolve, swizzle, movie, gamma, clear, id) | Done |
| 3 | UI, sprites, shadows, post | Done |
| 4 | Cars, then the course | Done |
| 5 | Half-pixel offset | Done (the position fix, below) |
| later | MSAA via StretchRect | **Set aside**: one sample |
| 5 | Device lost and reset, window resize | **Not done**: logged only |

Checked under Wine with attract races and frame dumps at tick 300, at
1280x720 with motion blur on, against a Vulkan dump at the same settings
(`compare_pfm.py` on `shown.pfm`):

| D3D9 | Mean difference | Pixels differing by more than 1/255 | Errors in the log |
|---|---|---|---|
| DXVK's `d3d9.dll` (the prefix's default) | 0.000264 | 1.2% | 0 |
| wined3d (`WINEDLLOVERRIDES` with `d3d9=b`) | 0.000371 | 2.2% | 0 |

The differing pixels are scattered single pixels and car edges (rasterization
rules and the motion blur's velocity), nothing missing or misplaced. Both runs
hold 30 fps. Not yet run on real SM3 hardware.

## How the renderer hands over shaders

`ShaderDesc::hlsl` carries the SM3 string when D3D9 runs; there's no second
field and no lookup table in the backend (only one backend runs at a time).
`Renderer::Init` (`native/renderer.cpp`) calls
`native::scene_programs::SetShaderModel3(true)` before any shader is made, and
every site that sets `hlsl` picks the SM3 table when `ShaderModel3()` is true:

- `native/scene/{cars,post,shadows,sprites,ui}.cpp`: `FillShaders` with
  `d3d9::scene_X::kHlsl` instead of `scene_X::kHlsl`;
- `native/scene_programs.cpp`: the course's `d3d9::scene_course::kHlsl`;
- `native/scene_draws.cpp`: `d3d9::k_sm3_scene_test_vert` and `_frag`.

The SM3 tables line up with the D3D11 tables index for index.

Shaders are compiled by `D3DCompile` (`d3dcompiler_47.dll`, loaded at start)
as `vs_3_0` and `ps_3_0` at their first use. They're kept on disk in
`cache/d3d9_shaders/<hash>.bin`, so later runs skip the compile.

## What Direct3D 9 lacks, and how the backend copes

- **Texture arrays**: none. `MaxArrayLayers()` returns 1, so
  `LayerArrays::Init` caps each texture class at one layer and every other
  material takes the existing "drawn alone" path (`kGameTexture`,
  `material::kAlone`). A one-layer array is a plain 2D texture. The log
  warns once per class ("class N's array is full at 1 layers"); that's
  expected.
- **Constant buffers**: none. Each SM3 shader declares its blocks (b0-b3) as
  float4 arrays at fixed `c` registers; `CreateShader` finds them in the HLSL
  by array name (`BlockOfName`: `pass_slots`, `car_object`, `light_slots`,
  `material_slots` and the like) and `UploadConstants` copies each block into
  a shadow and then `SetVertex/PixelShaderConstantF`. `texture_sizes[]` (post,
  UI) is filled from the bound textures' sizes (SM3 can't query them).
  `dx9_position_fix` (c255) is the backend's own and skipped by the parser.
- **Integer formats and attributes**: the id target is R32F
  (`Convert::kUintToFloat`); an R32Uint attribute (the car part index) is
  read as UBYTE4 (its low byte); uint words holding float bits as FLOATn.
  RGBA8 attributes are UBYTE4N, RG16F/RGBA16F are FLOAT16_2/4.
- **Formats without a D3D9 twin** are converted at upload (`Convert`):
  RGBA8 to A8R8G8B8 (red and blue exchanged), RG8 and R8 to BGRA, BC1-3 with
  a top level not a multiple of 4 and BC5 decoded to BGRA, A2B10G10R10 to
  BGRA where it can't be sampled. Targets in formats the GPU can't draw into
  are widened (R16F to G16R16F to A16B16G16R16F, `Convert::kWidened`).
- **View swizzles**: a swizzled view is a copy drawn through `swizzle_frag`,
  redrawn when the image's generation moves (as on D3D11).
- **Vertex ids**: vs_3_0 has none. The full-screen triangle (`resolve_vert`
  reads the index as a float in TEXCOORD0) and the billboards (`vertex_id` in
  TEXCOORD3) get a stream of indices from the backend; instanced draws are
  indexed draws with `SetStreamSourceFreq`, stream 0 the indices and the
  renderer's binding n on stream n + 1.
- **Sampled depth**: INTZ textures where the driver has them, D24S8 surfaces
  otherwise (logged). Depth-only passes draw into a `NULL` FOURCC dummy color
  target where there is one.
- **Clears**: `Clear` takes a D3DCOLOR (8 bits a channel), so a value not
  exact in 8 bits is cleared by a draw (`clear_` own pass).
- **Index buffers**: typed 16 or 32 bits at creation (two D3D9 buffers per
  renderer buffer, made lazily); no offset, so it's folded into the start
  index.
- **Depth bias** is in depth units (constant / 2^24). Cull mode is by screen
  winding.
- **Readbacks** (`CopyImageToBuffer`, the frame dumps) are synchronous
  `GetRenderTargetData`; depth goes through a resolve into R32F first.
- `StretchRect`, `GetRenderTargetData` and `Present` run outside
  `BeginScene`/`EndScene` (`EnterScene`/`LeaveScene`). `SetRenderTarget`
  resets the viewport and scissor, so `ApplyTargets` sets them again.

## Viewports and the half pixel: the position fix

The renderer sets viewports larger than their target (for example
-12288,-12288 24576x24576), which D3D9 refuses, and D3D9's pixel centers are
half a pixel off D3D10's. Every SM3 vertex shader but `resolve_vert` ends with

```hlsl
gl_Position.xy = gl_Position.xy * dx9_position_fix.xy + dx9_position_fix.zw * gl_Position.w;
```

(the billboard shader the same on `output.position`), with
`float4 dx9_position_fix : register(c255)`. `ApplyViewportAndScissor` clamps
the wanted viewport to whole pixels within the bound target and sets c255 so
the wanted viewport maps onto the given one, half a pixel over:
x' = x · (W / w) + (2 (X − x0) + W) / w − 1 − 1 / w (times clip w), y the same
with the sign flipped (X, W the wanted viewport, x0, w the given one). The
scissor is clamped to the target too. Before the fix, an offset copy of the
scene showed as an inset on screen.

The own passes use VPOS and viewports always inside their target, so
`resolve_vert` has no fix.

## Logs

At start the backend logs the adapter, the shader models, the largest
texture, vertex constants, anisotropy and how depth is kept, then a "D3D9:
the GPU lacks: ..." warning listing what's missing among INTZ,
UBYTE4/UBYTE4N/FLOAT16 declarations, stream offsets, 32-bit indices,
separate alpha blend, blend factor, blend ops, mirror-once, border, scissor,
depth bias, the target and filter formats, and DXT. Every 300 frames it logs
counts: draws, own draws, constant uploads, texture sets and swizzled copies.
Anything it can't do is warned once (`WarnOnce`).

## Testing under Wine

Cross-build with the `win-amd64-cross-release` preset (`docs/windows.md`):

```sh
(cd itc_recomp && cmake --preset win-amd64-cross-release)
cmake --build itc_recomp/out/build/win-amd64-cross-release -j$(nproc)
```

An attract race with a dump at tick 300 (from the repo root; `S` a scratch
folder; `D3D9_OVERRIDE=d3d9=b` for wined3d, empty for DXVK):

```sh
B=itc_recomp/out/build/win-amd64-cross-release
export WINEPREFIX=$PWD/itc_recomp/out/wineprefix XDG_DATA_DIRS=/usr/local/share:/usr/share
export WINEDLLOVERRIDES="mscoree,mshtml=${D3D9_OVERRIDE:+;$D3D9_OVERRIDE}"
G="Z:$(pwd | tr / '\\')\\itc\\Import Tuner Challenge (USA)"
D="Z:$(echo $S/d3d9 | tr / '\\')"
timeout 60 wine $B/itc.exe --native_audio=true --game_data_root="$G" \
  --fullscreen=false --exclusive_fullscreen=false --log_fps=true --log_level=info \
  --skip_intro --attract_after_s=1 --replay_filters=false --renderer=d3d9 \
  --width=1280 --height=720 --motion_blur=true --msaa=off \
  --native_renderer_dump="$D" --native_renderer_dump_at_tick=300
wineserver -k
python3 -I itc_recomp/tools/pfm_to_png.py $S/d3d9/0
```

The Vulkan reference, same tick and settings:
`itc_recomp/tools/attract_race.sh 50 --native_renderer_dump=$S/vk
--native_renderer_dump_at_tick=300 --width=1280 --height=720
--motion_blur=true --msaa=off`, then
`python3 -I itc_recomp/tools/compare_pfm.py $S/vk/0/shown.pfm $S/d3d9/0/shown.pfm`.

Watch for: the Windows build folder's own `itc.toml` sets 3840x2160 and
`motion_blur = false`, so pass the settings above to compare with the Linux
build's (1280x720, motion blur on). Without motion blur the dump has one
resolve fewer (the velocity target, Xenos format 4 at 640x360); that's the
setting, not the backend. `tools/wine_race.sh` runs the compat build with
`--renderer=d3d11`; it can be used with `ITC_EXE=` and `--renderer=d3d9`
last. Logs are in `$B/logs/`, newest by `ls -t`.

## Step 5: what's left

### Device lost and reset, window resize

Now: `EndFrame` logs "the device was lost (not handled yet: step 5)" once on
`D3DERR_DEVICELOST` from `Present`, and on `WindowResized` it warns that the
back buffer keeps its size (Present stretches it). Plain D3D9 (not 9Ex) loses
the device on alt-tab out of exclusive fullscreen, on lock screens and on
mode changes; then every `D3DPOOL_DEFAULT` resource has to be released before
`Reset`, and made again after.

What's in the default pool: render target textures and surfaces, depth
textures (INTZ) and surfaces, the dummy `NULL` targets (`dummy_targets_`),
the swizzled copies (`ViewObject::copy`), `resolve_temp_`, `gamma_source_`,
the event queries (`Frame::done`), and the back buffer pointer
(`back_buffer_`). Managed textures and buffers (`D3DPOOL_MANAGED`) survive.
Shaders, declarations and state blocks survive too, but device state
(render states, sampler states, constants, bound targets) is reset: clear
the caches (`ForgetState`, `render_states_`, `sampler_states_`,
`textures_`, the bound shader/declaration/targets, the constant shadows'
"last uploaded" knowledge, `position_fix_` zeroed so c255 is set again).

To do:

- In `EndFrame` (or `BeginFrame`), when `Present` returns
  `D3DERR_DEVICELOST` or `TestCooperativeLevel` isn't `D3D_OK`: stop drawing
  (return false from `EndFrame`, keep `BeginFrame` cheap) until
  `TestCooperativeLevel` returns `D3DERR_DEVICENOTRESET`.
- Then: release every default-pool object (keep their `ImageObject`s and
  descriptions: the renderer holds pointers to them), `Reset` with the
  present parameters, `GetBackBuffer` again, remake each default-pool image
  by `MakeImage` with its desc, bump each image's `generation` (swizzled
  copies redraw), then `ForgetState`. Keep a list (or set) of live
  `ImageObject`s for this; `CreateImage`/`DestroyImage` maintain it.
- Target contents are lost on reset; the renderer redraws its targets each
  frame, so that's fine, but log it once.
- Window resize: on `window_resized_`, read the window's size
  (`SDL_GetWindowSizeInPixels`), set `present_.BackBufferWidth/Height`,
  and do the same release/Reset/remake (a resize needs a Reset too).
  Update `output_size_` and `shared_output_size_` so `OutputSize()`
  reports the new size.
- Check with logs: add an info line per reset (reason, new size, images
  remade). Under Wine, resizing the window (`--fullscreen=false`) is the
  easiest trigger. A lost device can be forced in a test by calling `Reset`
  from a debug flag, or by alt-tabbing out of `--exclusive_fullscreen=true`
  (the user can try that one).

### Then

- `renderer = "d3d9"` in `itc_recomp/itc.toml`'s comment for `renderer`
  (the row in `docs/settings.md` is written).
- `docs/old-hardware.md` says Direct3D 9 was "assessed, not worth it":
  update it with this backend's state once step 5 is in.
- Performance only at the end (the brief): the counts lines show about
  1,800 draws and 7,000 constant uploads a frame in a race, most of the
  uploads repeats; caching blocks by content is the first thing to try.

## Later: MSAA via StretchRect

Set aside for now (2026-12-21). Now: `MaxSamples` returns 1 (warned once), `MakeImage` makes every image with
one sample (`D3DMULTISAMPLE_NONE`; warnings "a multisampled image (no MSAA
yet)" and "a multisampled depth image"), and `ResolveImage` is a plain
`CopyImage`. The renderer asks `MaxSamples(format, wanted)` per target format
(`native/passes.cpp`, `TargetSamples`; `--msaa` is `"game"`, `"off"` and the
like: `PlayerSamples`), so the backend only has to report and honor it.

To do:

- `MaxSamples`: the most of `wanted` (2 or 4) that
  `CheckDeviceMultiSampleType` allows for the format, as a target, windowed,
  and for D24S8 (the depth that goes with it). Ask once per format and cache.
- `MakeImage`: a multisampled color target is a `CreateRenderTarget` surface
  with that `D3DMULTISAMPLE_TYPE` (not sampleable: no texture, `base`
  null); multisampled depth a `CreateDepthStencilSurface` with the same
  type (INTZ can't be multisampled; it's never sampled before its resolve).
  The color and depth of a pass must have the same sample count.
- `ResolveImage(source, dest, w, h)`: `StretchRect` from the multisampled
  surface into the dest's level 0 surface (outside the scene: `LeaveScene`
  first), `D3DTEXF_NONE`, same size. Only color: D3D9 can't resolve depth
  by StretchRect. If the renderer resolves a multisampled depth image, warn
  once and look at what it needs from it (log first).
- `DrawResolve` reads `source.base`: a multisampled source has none. Check
  in the log whether the renderer ever hands a multisampled source to
  `DrawResolve`; if so, StretchRect it into a one-sample temp
  (`resolve_temp_` exists for this kind of use) and draw from that.
- `CopyImage`, `BlitImage` and `CopyImageToBuffer` with a multisampled source:
  resolve into a temp first.
- Test with `--msaa=game` (the Linux build's setting): the log's "color
  target: surface ..." lines should show "2 samples" and "4 samples" where
  Vulkan's do, and the dump should match Vulkan's run at the same `--msaa`.
  The D3D11 backend (`src/gpu/d3d11/backend.cpp`, `ResolveImage` and
  `MaxSamples`) is the model.
