# The Direct3D 9 backend (experimental)

`gpu::d3d9::Backend` (`itc_recomp/src/gpu/d3d9/backend.h`, `backend.cpp`) is
`gpu::Backend` over plain Direct3D 9.0c with shader model 3: an experiment for
shader model 3 GPUs (GeForce 6/7, Radeon X1000). It's Windows only and works
on the `d3d9-experimental` branch. It's chosen with `--renderer=d3d9` (or
`renderer = "d3d9"` in `itc.toml`), like `"d3d11"`, and never chosen
automatically, never as a fallback. The 32-bit Windows XP build
(`win-x86-cross-release`, `build-windows-xp.yml`; `docs/windows.md`, "The
32-bit build") has no other backend: its `itc.toml` sets `renderer = "d3d9"`
and its itcconfig offers Direct3D 9 alone.

The game code and `gpu::Backend`'s interface are unchanged: the backend
implements the same interface as the Vulkan and D3D11 backends. Its shaders
are the hand-written SM3 set in `itc_recomp/src/native/d3d9_shaders/`
(`docs/d3d9-shaders.md` is their spec).

## Status (2026-12-21)

Steps 1-6 of the plan are done; step 6 is MSAA and performance
(below).

| Step | What | State |
|---|---|---|
| 1 | Device, swap chain, present, clear | Done |
| 2 | The backend's own passes (blit, resolve, swizzle, movie, gamma, clear, id) | Done |
| 3 | UI, sprites, shadows, post | Done |
| 4 | Cars, then the course | Done |
| 5 | Half-pixel offset | Done (the position fix, below) |
| 5 | Device lost and reset, window resize | Done (below); alt-tab out of exclusive fullscreen came back black on Windows, fixed by calling `Reset` on the window's thread (confirmed on Windows) |
| 6 | MSAA via StretchRect | Done (below) |
| 6 | Performance | Constant uploads skipped where unchanged (+42% under wined3d); repeated stream, index, viewport and scissor sets skipped (~+1%); materials drawn alone stay (atlases ruled out) |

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

Nothing is compiled at run time: `CreateShader` takes each shader's
`vs_3_0`/`ps_3_0` bytecode from `native/d3d9_shaders/sm3_bytecode.h`,
compiled ahead of time by `tools/d3d9_bytecode.py` and keyed by an FNV-1a
hash of the HLSL. A shader edited since the tool last ran isn't found: the
log warns ("not in the embedded set") and only then is the compiler loaded
(`d3dcompiler_47`, or `d3dcompiler_43` in the XP build) and the shader
compiled and kept in `cache/d3d9_shaders/<hash>.bin`. Details in
`docs/d3d9-shaders.md`, "Embedded bytecode".

## What Direct3D 9 lacks, and how the backend copes

- **Texture arrays**: none (`MaxArrayLayers()` returns 1), so the course
  isn't merged at all: with `renderer = "d3d9"` (and always in the 32-bit
  build) `native::TextureLayers_Merging()` is false, read from the setting
  so it holds before the renderer starts. Then `MakeGroups` makes no
  groups (every material drawn alone: `kGameTexture`, `material::kAlone`),
  the course meshes have no group index regions and no layer words
  (`course_meshes::VertexBytes`, 48 bytes a vertex, one binding), and the
  course programs take binding 0 only. The SM3 course vertex shaders read
  the material's offsets (`material_slots[8]`) with no vertex input for
  them. In a 720p attract race this took the GPU's mesh vertices from 90
  to 53 MB and indices from 11 to 5 MB, and system memory about 36 MB
  (2026-12-21).
- **Constant buffers**: none. Each SM3 shader declares its blocks (b0-b3) as
  float4 arrays at fixed `c` registers; `CreateShader` finds them in the
  bytecode's constant table (CTAB; until 2026-12-22 by regexes over the HLSL,
  on the render thread) by array name (`BlockOfName`: `pass_slots`, `car_object`, `light_slots`,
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

With `--log_memory_use`, the renderer's "driver memory" line (every 5 s,
`DescribeMemoryBudget`) gives what D3D9 holds in system memory: the managed
textures (D3D9 keeps a system memory copy of each beside the GPU's) by
kind, the targets (default pool, GPU only), the buffers' own copies
(`BufferObject::memory`, every buffer's, the host-visible staging among
them), the managed vertex and index buffers made from them (D3D9's copy
again), and `GetAvailableTextureMem`. In a 720p attract race under wined3d
(2026-12-21): managed textures 114 MB, targets 85 MB, buffers' own copies
167 MB (65 MB of it texture staging), managed vertex buffers 66 MB and
index buffers 8 MB: the meshes were in system memory twice (ours and
D3D9's), and the textures once, where Vulkan and D3D11 keep neither.

Since then a GPU buffer's own copy is freed once its first D3D9 buffer is
made (`DropOwnCopy`): its later uploads go to the D3D9 buffers alone (as
they did besides ours), and a D3D9 buffer made after (another type, or the
other index width) is filled from one made before (`FillFrom`; those are
made without `D3DUSAGE_WRITEONLY` so they can be read). Host-visible and
constant buffers keep theirs (`KeepsOwnCopy`). The buffers' own copies went
from 167 to about 94 MB (65 MB of it texture staging). The textures stay
managed: that's what lets D3D9 page them when video memory runs short (a
256 MB card wouldn't hold the textures, targets and buffers otherwise).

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

## Device lost and reset, window resize (step 5)

Plain D3D9 (not 9Ex) loses the device on alt-tab out of exclusive
fullscreen, on lock screens and on mode changes, and a window resize needs a
`Reset` too (for the back buffer's new size). Either way every
`D3DPOOL_DEFAULT` object is released before `Reset` and made again after.

What's in the default pool: render target textures and surfaces, depth
textures (INTZ) and surfaces, the dummy `NULL` targets (`dummy_targets_`),
the swizzled copies (`ViewObject::copy`), `gamma_source_`, the event
queries (`Frame::done`), and the back buffer pointer (`back_buffer_`).
Managed textures and buffers (`D3DPOOL_MANAGED`), shaders, declarations and
the system-memory readback surfaces survive. Device state doesn't.

How it's done (`EndFrame`, `ResetDevice`, `backend.cpp`):

- **The window's thread:** `Reset` and `TestCooperativeLevel` run on the
  thread that made the device (`OnWindowThread`, `SDL_RunOnMainThread`)
  while the render thread waits. Windows' D3D9 fails `Reset` on any other
  thread; Wine doesn't, so tests under Wine passed with it on the render
  thread, while on Windows an alt-tab out of exclusive fullscreen came back
  black. The window's thread must never wait for the render thread. While it
  doesn't handle events (a window border being dragged), a reset waits.
- **Lost:** `Present` returning `D3DERR_DEVICELOST` (or `DEVICENOTRESET`)
  sets `device_lost_` (logged). Each later `EndFrame` asks
  `TestCooperativeLevel`: still lost, nothing is presented, it returns false
  and sleeps 10 ms (no busy loop while away); `D3DERR_DEVICENOTRESET`, it
  resets ("the device was lost") and draws the frame. Draw calls in between
  go to the lost device, which ignores them. While lost, `CreateImage` keeps
  a target it couldn't make (empty, made at the reset) rather than fail.
- **Resize:** on `WindowResized`, after the frame is presented, the window's
  size in pixels (`SDL_GetWindowSizeInPixels`; skipped at 0, a minimized
  window, or when unchanged) goes into `present_` and the device is reset
  ("the window was resized"). `output_size_` and `shared_output_size_`
  follow, so `OutputSize()` reports the new size; the renderer's own
  resolution doesn't change (the frame is fitted into the back buffer as
  before).
- **`ResetDevice`:** leaves the scene, unbinds the textures, depth and
  color target, drops the queries, `dummy_targets_` and every target
  image's texture and surface (the live images are kept in `images_`,
  which `CreateImage` and `DestroyImage` maintain; the `ImageObject`s
  stay, since the renderer holds pointers to them), releases the back
  buffer and calls `Reset(&present_)`. Then: `GetBackBuffer`, `MakeImage`
  again for each target image (its desc unchanged), every image's
  `generation` bumped (swizzled copies redraw), the queries remade, and
  everything known about the device forgotten: `ForgetState`, the
  constant shadows zeroed, `position_fix_` zeroed so c255 is set again.
  `gamma_source_` is made through `CreateImage`, so it's in `images_`.
- A failed `Reset` is tried again every 50 ms, inside `ResetDevice`, until
  it succeeds: after one, D3D9 allows only `Reset`, `TestCooperativeLevel`
  and releases, so the render thread does nothing else. It's logged as an
  error once per `HRESULT`, with the thread it ran on and the device's
  (`D3DERR_INVALIDCALL`: a default-pool object left unreleased, or the wrong
  thread).
- Target contents are lost on a reset; the renderer draws its targets
  again each frame (logged once, at the first reset).

Logs: an info line per reset, "D3D9: device reset #n (reason) on thread T
(the device's: T): back buffer WxH, N target images remade" (and how many couldn't be, if any).

### Exclusive fullscreen (2026-12-21)

With `--fullscreen --exclusive_fullscreen` the device itself is exclusive
(`Windowed = FALSE`), so `--vsync`'s `D3DPRESENT_INTERVAL_ONE` waits for the
screen's refresh without a compositor. Before, the device was always
windowed and SDL changed the display mode. `TakeDisplayMode` gets the mode
before the device is made (SDL keeps the window borderless at the desktop's
mode); `PresentExclusive` picks the listed D3D9 mode of that size with the
nearest refresh rate. No such mode, a window off the primary screen (the
device is always the default adapter's) or a refused `CreateDevice`: logged,
and the device is windowed (borderless) for the run. Every `Reset` uses the
same `present_`, so an alt-tab comes back exclusive. While exclusive, window
resizes (and `--d3d9_test_resize_every_s`) are ignored: the back buffer is
the mode's size.

Checked under wined3d in a Wine virtual desktop (`wine explorer
/desktop=<name>,1280x720`, which keeps mode changes off the real screen):
an attract race with vsync at 30 fps, six `--d3d9_test_reset_every_s=8`
resets, no errors. Not yet checked on Windows: tearing, and alt-tab.

### Debug flags

- `--d3d9_test_reset_every_s=<n>`: every n seconds, the full release,
  `Reset` and remake, as after a lost device.
- `--d3d9_test_resize_every_s=<n>`: every n seconds, the back buffer reset
  to 960x540 and then back to the window's size, as a window resize does.
  The window itself isn't touched: under Wine here it's minimized
  (`SDL_WINDOW_MINIMIZED`), and SDL doesn't resize a minimized window
  (tried: `SDL_SetWindowSize` from the main thread returned true and the
  size stayed).

### Checked (2026-12-21)

Attract races under Wine at 1280x720, motion blur on, `--msaa=off`, with a
dump at tick 600 (about a second after a reset), each flag at 4 s, against
a run of the same build without the flags:

| D3D9 | Flag | Resets | Errors | Frame rate | `shown.pfm` against no resets |
|---|---|---|---|---|---|
| DXVK | `--d3d9_test_reset_every_s=4` | 18 | 0 | 30 | identical (0 pixels differ) |
| DXVK | `--d3d9_test_resize_every_s=4` | 18 | 0 | 30 | identical |
| wined3d | `--d3d9_test_reset_every_s=4` | 19 | 0 | 30 | identical |
| wined3d | `--d3d9_test_resize_every_s=4` | 19 | 0 | 30 | identical |

About 92-99 target images are remade each time; no new warnings.

Played under wined3d (2026-12-21) in exclusive fullscreen at 3840x2160:
toggling fullscreen and resizing the window by hand gave 17 resets (one per
new size), no errors, 30 fps, and everything looked normal. wined3d doesn't
lose the device on leaving fullscreen, so it can't show a real lost device.

With `Reset` on the window's thread (wined3d, 2026-12-21): 13 resets from both
flags together, no errors, 30 fps; and a temporary build that pretended the
device was lost every 4 s, with the first three tries of each `Reset`
failing, recovered all 10 times.

## Step 6: MSAA and performance

### Performance

Measured under Wine (2026-12-21): attract races uncapped
(`--delta_time=true --max_fps=0`), 1280x720, motion blur on, `--msaa=off`,
fps the median of the race's once-a-second lines, "draw" the frame times'
render thread draw. The render thread is what holds D3D9 back.

| D3D9 | Before | Constant uploads skipped |
|---|---|---|
| wined3d | 345 fps, draw 3.13 ms | 490 fps, draw 2.11 ms |
| DXVK | ~1,270 fps, draw 0.82 ms | ~1,300 fps, draw 0.80 ms |

D3D11 on the same build under DXVK: ~2,130 fps, draw ~0.5 ms.

**Benchmark D3D9 under wined3d only** (`D3D9_OVERRIDE=d3d9=b`, "Testing
under Wine" above), one run of the old build against one of the new. It
mirrors Windows XP's D3D9 runtime more closely: each call goes through its
command queue with its data copied, where DXVK's constant call is a copy
into its own state, so DXVK hides costs a real runtime has (the skipped
uploads show nothing under it). DXVK is fine for checking frames.

**Constant uploads (done).** D3D9 has no constant buffers, so every bind
copies each block the shader reads into `c` registers. A race made about
7,050 uploads a frame (133,000 registers, about 2 MB), and 87% of the
uploads repeated the bytes already on the device. `UploadConstants`
compares each block with the shadows (`vertex_constants_`,
`pixel_constants_`, what the device holds) and sends only the registers
from the first to the last that differ, nothing when all match: about
1,260 uploads and 3,900 registers a frame now (the counts line, every 300
frames, gives both). Whatever else writes constants keeps the shadows
right: `SetTextureSizes`, the id pass's c0 (`SetDrawIdConstant`), the own
passes (they put pixel c0 onward back from the shadow), and
`ForgetState`, which zeroes the constants on the device and in the
shadows (start-up and each reset). A first version that copied each block
before comparing was about 3% slower under DXVK; comparing the whole block
in place first fixed that.

**Repeated sets (done).** Stream sources, the index buffer, the viewport
and the scissor are kept as last set (`bound_streams_`, `bound_indices_`,
`bound_viewport_`, `bound_scissor_`; `SetStream`, `SetIndexBuffer`,
`SetDeviceViewport`, `SetDeviceScissor`) and a set that repeats them is
skipped: about 2,250 of 2,450 stream sets a frame, 950 index sets and
1,200 each of viewports and scissors repeated (`SetScissor` sets the
viewport again too). `SetRenderTarget` puts the device's viewport and
scissor at the whole target, so `SetColorTarget` forgets those two;
`ForgetState` forgets all four. Under wined3d: 371 to 375 fps (median),
draw 2.69 to 2.64 ms, about the size of the noise; it saves runtime calls
on any CPU (each check is a few compares, about 300 bytes of state).

**Pixel shader loops (done).** Unrolled where they fit in 512 slots, and
the shadow taps skipped outside the light's view, and the lights of the lit
course and car shaders worked out at once: about 60% fewer instructions (`docs/d3d9-shaders.md`, "Loops").
**Format filtering** is kept per image (`ImageObject::filterable`) rather
than looked up for every texture of every draw.

Left:

- **Materials drawn alone.** With no texture arrays (`MaxArrayLayers` 1),
  the course merges only materials sharing one texture; every other
  material is a draw of its own (the log's "class N's array is full at 1
  layers" lines). Counted at tick 300 of the attract race (2026-12-21,
  temporary counters): D3D9 1,749 draws, Vulkan 1,256 at the same tick.
  The difference is all the course's: on D3D9 0 merged and 1,130 drawn
  alone (375 textures in 52 classes); on Vulkan 179 merged and 458 alone.
  Cars, shadows, sprites and post are the same on both. No two alone
  materials of one shape share a texture, so merging by texture rather
  than class would gain nothing, and sorting alone draws by texture
  little (a pipeline and texture set repeat in about a quarter of a
  list's alone draws; coplanar decals rely on order). A D3D9 draw in a
  list costs about 0.7 µs under wined3d, half of it wined3d's draw call
  (it applies the state set since the last draw), so the extra draws are
  about 0.35 ms of the 2.15 ms. Texture atlases per class would bring
  them back (tiles 4-texel aligned within 4096, the vertex layer a tile
  index, the SM3 course shaders wrapping stages 0 and 1 in the shader with
  `tex2Dgrad` for the mips, gutters and a mip cap per tile), but they're
  **ruled out** (the user's call, 2026-12-21): they'd be built at run time
  as the course streams, CPU copies into managed textures, which old PCs
  can't afford. The extra draws stay.
- **Not measured on real hardware** (Windows XP or a shader model 3 GPU).

Not a cost: readbacks (`CopyImageToBuffer`) wait for the GPU, but the
renderer only reads back for frame dumps (`--native_renderer_dump`,
`RecordDump` in `native/passes.cpp`).

### MSAA via StretchRect (done)

`--msaa` works as on the other renderers (`docs/renderer.md`, "MSAA").

- **`MaxSamples`** asks `CheckDeviceMultiSampleType` (`SamplesOf`) for the
  format, D24S8 for depth; the renderer takes the lower of the two. The caps
  line at start-up gives the most for RGBA8, RGBA16F and depth. A GPU that
  can't multisample RGBA16F (probably GeForce 6/7) gets one sample with HDR
  on, with a warning, and MSAA with `--hdr=false`.
- **`MakeImage`:** a multisampled color target is a `CreateRenderTarget`
  surface (no texture), multisampled depth a D24S8 surface (INTZ can't be
  multisampled). `DummyTarget` matches the depth's samples.
- **Resolves:** D3D9 shaders can't read samples; `StretchRect` averages them.
  `DrawResolve` goes straight into the destination when it's a plain copy of
  one format. Anything else that reads a multisampled target (a resolve with
  a scale or swap, blits, read backs) goes through `Readable`, which resolves
  it into a one-sample copy (`ImageObject::resolved`), made when first needed
  and released on a device reset.
- **Depth** can't be resolved by `StretchRect`. The game never asks: in 150
  logs of the Vulkan build every multisampled resolve is of color. If it did,
  `DrawResolve` warns and draws nothing.

Checked under wined3d (2026-12-21, attract race, tick 300): `--msaa=game` (2x
view, 4x reflections) against Vulkan at the same setting, mean difference
0.00026, the same as with MSAA off on both; `--msaa=4x --hdr=false` with
`--d3d9_test_reset_every_s=5`, 7 resets; no errors, 30 fps. The menus' tiled
targets (4x) weren't reached by the attract race.

## Hitches while the course loads

`--log_slow_frames` ends its "slow frame" and "streaming frame" lines with
this backend's own costs: buffers made, the draw calls, shaders and states
set, textures set, swizzled copies, and the lists' textures found and draws
made. On the XP test PC (2026-12-22) making a shader took about 10 ms in the
driver, and the first draw with one under 1 ms; the device's shaders are
shared by the programs using the same HLSL, and all are made at start with
`--asset_cache` (`docs/asset-cache.md`).

The hitches left were pieces of the course drawn in the frame they had loaded:
up to 50 textures made in it (about 0.2 ms each) and first drawn with (about
0.65 ms each, by a first fit over the log's frames; what it is, below), their meshes made, and an old piece's textures destroyed (up
to 18 ms). With `--throttle_streaming` ("Throttle Streaming", off by default, Direct3D 9 only,
`src/native/stream_ahead.h`) a piece that loads while the course is on screen
is drawn once its meshes are made and its textures sent (`Scenery::Update`
asks `PieceReady`), at most 20 updates later for the
textures, and without waiting for them within 250 units:

- textures made ahead for 4 ms a frame at most (`ProcessXprs`), each sent with
  `PreLoad` (`Backend::SendImage`);
- the pieces' meshes handed over 1 MB a packet (`course_meshes::FlushPending`);
- retired textures destroyed for 1 ms a frame.

`--log_slow_frames` logs how long each piece waited. A car that loads in a race
(about 50 meshes, 2 MB) has its parts' meshes made 512 KB a packet, each part
drawn once it has its own (`TakeCarMesh`), but not in a race's first 3 seconds.
On the XP test PC the first of these builds took frames over 40 ms from 39 to
20 in 85 s of driving, before the cars' part.

The throttling spreads the work more than it removes it: on that PC, whose
normal frames are near 16.7 ms already, the long hitches became runs of
slightly late frames.

**The source of the hitch** (XP test PC, 2026-12-22, `--throttle_streaming`
off): the driver's put-off work for each new texture. The time in the lists'
draws that nothing explained (about 20 ms of a 66 ms frame) is a few single
D3D9 calls a frame that block for up to 27 ms, while the frame's other 1,500
draws take their usual time. Which call blocks varies (a draw, constants, a
render state): whichever comes when the driver does the work.

- The blocked time follows the textures *made* in the frame: about 0.47 ms
  each (R2 0.90 over 98 frames), on top of about 0.2 ms in `CreateTexture`. A
  piece of the course brings 40-60, so 20-30 ms. It follows their MB less
  well (R2 0.65), and comes also in frames that draw with none of them yet.
- It isn't the loader thread (R2 0.01), the buffers made (R2 0.03), our own
  code around the calls, or the log (1-3 lines from the render thread in most
  such frames).
- The asset cache can't help: it readies the files' data, and the D3D9 objects
  are made again each run. Nor can another thread: D3D9's multithreaded flag
  is one lock around every call.

`tools/d3d9_texture_test.cpp` reproduces it outside the game. On that PC, 50
textures arriving in one frame, ms over a normal frame (medians of 20):

| | Their own calls | The whole frame | Letting them go |
|---|---|---|---|
| New managed textures (what the game does) | 9.5 | 29.3 | 5.8 |
| The same, never filled | 6.6 | 25.6 | 5.8 |
| Managed textures used before, refilled | 2.9 | 16.9 | 0 |
| New video memory textures, `UpdateTexture` | 5.9 | 27.8 | 1.7 |
| Video memory textures used before, `UpdateTexture` | 2.9 | 16.7 | 0 |

So most of it is making the textures, not their data, and none of it waits for
a later frame. Reusing textures would take about half of it away (0.70 ms a
texture with its release to 0.33); refilling one still has about 0.28 ms put
off, not explained yet.

### Textures by their contents

What's done about it. Most textures a race loads are repeats: the course's
pieces and the cars each bring copies, and pieces come back (1,952 of 2,186 in
an attract race; the game's files have 33,703 textures, 4,457 of them
different). So the backend keeps its D3D9 textures in a table by the hash the
renderer passes (`ImageDesc::contents`, from the asset cache), size, layers,
levels, type and format (`SharedTexture`, `MakeSharedImage`). An image whose
contents are there uses that texture: nothing is made, locked or sent.

- A texture no image uses is kept, up to `--d3d9_unused_textures_mb` (96) of
  them; past that the longest unused go, two a frame (`DropUnusedTextures`).
- `ForgetContents` gives an image a texture of its own, before something else is
  uploaded into it.
- `--d3d9_share_textures=false` turns it off. Without `--asset_cache` there are no
  hashes, so nothing is shared.

Driving in an attract race (its start left out): 497 textures made without it,
97 with it; frames making 10 or more, 19 and 2. An area seen for the first time
still makes its own.

On the XP test PC (2026-12-22, a drive each on the same stretch, 60 fps, the
first 5 s of the race left out, `--throttle_streaming` off):

| | Before | With it |
|---|---|---|
| Textures made a minute | 530 | 125 |
| Frames drawn in over 30 ms, a minute | 16 | 8 |
| Frames drawn in over 40 ms, a minute | 10 | 2 |
| The longest frame's drawing | 76 ms | 56 ms |
| Time past 16.7 ms, frames that loaded something, a minute | 1.06 s | 0.70 s |

Most long frames left are rival cars loading: 50-84 meshes in one frame. The
longest: 4.2 MB of meshes (14.7 ms, most of the 9.8 ms making buffers within
it) and a 1024x1024 uncompressed texture that isn't from an XPR (9.4 ms with two
others). On average (11 such frames): 2.0 MB, 7.6 ms, and 6 ms more than usual
drawing the lists; 34 ms drawn in all.

Car meshes repeat too: in that drive (its first 5 s left out) 189 assets were
unpacked, 54 of them different, the cars' over and over (one car's body and parts
18 times), and in an attract race 176 of the 367 car meshes made (12 of 32 MB) had
been made before. The course's repeat little by size (3 of 151 MB). The last 48
of a car vertex's 160 bytes are always 0 (`draws/cars/car.h`: layers, offsets,
part).

### Meshes by their contents

Car meshes with the same hash (`BufferDesc::contents`, from the asset cache:
[asset-cache.md](asset-cache.md), "Converted car meshes"), size and usage are one
buffer (`shared_buffers_`): a car that comes back makes and sends nothing. One
nothing uses is kept, up to `--d3d9_unused_meshes_mb` (32), the longest unused
going first, two a frame. `--d3d9_share_meshes=false` turns it off.

The wheels aren't in the cache; theirs is a hash of what they're made from, taken
as the game thread converts them (`PartMeshFor`), so a returning car's fitted
wheels are shared too. They're most of what repeats within a race.

In 100 s of attract races under wined3d: 648 buffers shared, 1,032 filled
(course included); without it 1,497 filled. Later cars made about half the
buffers (30 of 54 in one frame).

On the XP test PC (2026-12-22, one drive each, 60 fps, the first 5 s of the race
left out; before: textures shared, meshes not):

| | Before | With it |
|---|---|---|
| Mesh buffers filled a minute (course included) | 773 | 454 |
| Their time a minute | 170 ms | 135 ms |
| Frames drawn in over 30 ms, a minute | 8 | 6 |
| Frames drawn in over 40 ms | 3 in 78 s | 1 in 55 s |
| Frames filling 20 or more, drawn in on average | 34 ms (11) | 30 ms (6) |

The longest in both drives (56 and 51 ms) is a rival loading with the same three
textures that aren't from XPRs, one 1024x1024 uncompressed (4.3 MB, 9.4-9.6 ms); its
meshes went from 14.7 to 9.2 ms. The game's own tick took 32 ms there in both.

Possible speedup, not done: the wheels blended in the vertex shader. The game
fits them to each car on the CPU (`Morph::SetUp`, `Morph::Blend`,
`second_set/morph.cpp`): the base shape plus up to 7 weighted differences to
other shapes (the tires have 5), once at set-up for most, at each draw for some.
So it isn't a plain scale, but the base and those shapes could be sent once as
vertex streams with the weights as constants, and no wheel sent again. It has
to fit in shader model 3's 16 vertex inputs; whether the tires need all 5 at a
time isn't known.

`--log_slow_frames` times each step of the lists' draws, the steps over about
half a millisecond ("stalls"), and the draws with a new texture or mesh apart
from the rest ("steps:" at the end of its lines; the frame meshes count as new
ones every frame).

The texture test, built from `itc_recomp/` (it loads on XP; results in
`texture_test.txt` beside it):

```sh
clang++ --target=i686-pc-windows-msvc -march=prescott -mfpmath=sse \
  -DITC_WIN_X86=1 -Isrc -Xmicrosoft-windows-sys-root "$PWD/out/xwin-sdk-x86" \
  -O2 -std=gnu++23 -fms-runtime-lib=static -D_CRT_SECURE_NO_WARNINGS \
  tools/d3d9_texture_test.cpp src/base/xp_imports_win.cpp -o out/texture_test.exe \
  -fuse-ld=lld -Xlinker /SUBSYSTEM:WINDOWS,5.01 -ld3d9 -luser32 -lwinmm -lgdi32 -ladvapi32
```
