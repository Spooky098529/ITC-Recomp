# A Direct3D 11 backend (done: steps 1 to 6)

Written 2026-11-27 on `d3d11` (branched from `main` at `c37e7acd`, the PC
renderer's merge). Steps 2 and 3 are done (below): the renderer holds only
`gpu::Backend` and `gpu::` types, the Vulkan calls all in
`src/gpu/vulkan/`.

## The goal

The user, 2026-11-27: a Direct3D 11 renderer beside the Vulkan one. The PC
renderer (`docs/pc-renderer.md`) made it possible: the game no longer talks
to anything 360-shaped, its replay handlers call our own interface
(`render::`; since the shader rework, the game hands over lists of draws,
`src/draws/`), every shader is our GLSL, and the ReXGlue SDK is gone. What a
second backend needs is below that interface.

Vulkan stays the default on Linux and Windows; D3D11 is chosen with a flag
(and `itc.toml`), Windows only.

## How it's built today

**Now (2026-12-19):** the game hands our renderer lists of draws
(`src/draws/`, since the shader rework's step 5, `docs/shader-rework.md`);
the renderer's logic (`src/native/`: `passes.cpp`, `textures.cpp`,
`renderer.cpp`, `scene_draws.cpp`, `scene_programs.cpp`, `native/scene/`)
talks only to `gpu::Backend` (`src/gpu/backend.h`), with the Vulkan and
D3D11 backends in `src/gpu/vulkan/` and `src/gpu/d3d11/` (its submit
thread in `submit_thread.*`). The shaders are hand-written GLSL by system
(`src/native/glsl/scene/`), compiled by `compile_scene.py` into
`generated_scene_*.h` with SPIR-V and HLSL (SPIRV-Cross) side by side.
The command list, its replay, `shader_ports.cpp`, `port_spirv.cpp`, the
vertex arena and `generated_game_shaders.h` below are deleted, and the
render queue is now `draws::DrawOrder` (`src/draws/draw_order.*`).

What follows is how it was when this was written (2026-11-27).


Above the seam, backend-neutral already:

- the game's command list and its replay (`src/command_list/`,
  `src/graphics/render_queue.cpp`, `replay_commands.cpp`,
  `single_commands.cpp`);
- `render::` (`src/render/state.{h,cpp}`): what the handlers set, as values
  (render states, blend, samplers, the bound shaders, declaration, streams,
  index buffer, targets, viewport, constants), and the draws, clears and
  resolves passed on. Its values were Vulkan's enums, by the PC renderer
  plan's design; since step 2 they're our own (`src/gpu/types.h`).

Below it, one Vulkan renderer (`src/native/`), its logic and its API calls
mixed:

| File | Lines | Vulkan references | What |
|---|---|---|---|
| `passes.cpp` | 4,917 | 957 | the draw (`State::Draw`, ~800 lines), targets keyed by surface, resolves (hand-over, copies, MSAA), tiling, pipelines and their disk cache, descriptor sets, the constant ring, the gamma, movie and resolve passes, the dumps and diagnostics |
| `textures.cpp` | 2,047 | 187 | the texture cache: layouts, untiling, byte swaps, formats, uploads, XPR files, resolve destinations, samplers |
| `renderer.cpp` | 1,251 | 168 | the window, instance, device, swapchain, frames in flight, present |
| `vertex_arena.cpp` | 769 | 70 | the vertex and index data in one device-local buffer, the held models |
| `buffers.cpp`, `shaders.cpp`, `shader_ports.cpp`, `port_spirv.cpp`, `draw_registers.cpp` | ~1,400 | ~0 | memcpy's write tracking, the shader table, fitting a port to its draw (by editing its SPIR-V), the draw's fetch block |

The shaders are GLSL compiled offline to SPIR-V (`generated_game_shaders.h`)
and fitted at run time by writing specialization constants and
interpolator locations into a copy of the SPIR-V (`port_spirv.cpp`).

## The design

### A backend interface under the renderer's logic

The renderer's logic (what to draw into, when a resolve hands its image
over or copies, which pipeline state a draw needs, constant packing,
vertex placement, texture decoding) stays one piece of code. Its API calls
go through an interface (`src/gpu/backend.h`, new) with a Vulkan
implementation (today's calls, moved) and a D3D11 one. Roughly:

- **Resources:** images (2D, 2D array, cube; color or depth; sampled,
  render target or both; MSAA), buffers (vertex/index, uniform ring,
  staging), uploads, views with a swizzle, samplers from a description,
  destruction deferred past the frames in flight.
- **Shaders and state:** a shader from a port and its fit; the draw's state
  as one description (shaders, vertex input, topology, blend, depth,
  raster, target formats, samples), which Vulkan makes a pipeline and D3D11
  a set of state objects and an input layout.
- **Recording:** begin and end a pass (targets, clears), viewport, scissor,
  depth bias, blend constants, bind state, vertex and index buffers,
  textures and samplers by stage, constant blocks by offset, draw, draw
  indexed, copy an image (or a region), resolve MSAA, a full-screen pass,
  a compute dispatch (the gamma).
- **Frames:** begin a frame (its slot's work finished), submit, present,
  the window's size changes.

Vulkan's image layouts and barriers stay inside its implementation; D3D11
has none. `render::`'s Vulkan enums become our own (`src/gpu/types.h`),
mapped by each backend.

How that's done (decided at step 3's start, 2026-11-27):

- **Usage, not layouts.** The renderer says what an image is about to be
  used for (`Use(image, Usage)`: sampled, color target, depth target, copy
  source, copy destination, shown), as D3D12's resource states do; the
  Vulkan backend keeps each image's layout and records a barrier only when
  the usage changes, and the D3D11 backend does nothing. Tracking it
  wholly inside the backend (as DXVK does) can't work here without moving
  the renderer's pass logic too: a texture bound inside a dynamic rendering
  pass can't be transitioned there, so the renderer must say it before the
  pass, as it does today with its `Transition` calls.
- **Handles:** `gpu::Image`, `gpu::Buffer`, `gpu::Sampler`, `gpu::Shader`,
  `gpu::Pipeline` are opaque objects each backend derives from (both
  backends are built into the Windows executable, so no shared
  definitions).
- **One command stream:** the backend owns the frame's recording; the
  renderer's calls don't pass a command buffer. Uploads (the texture cache's
  and the arena's) go through the backend, which orders them before the
  frame's drawing (Vulkan: their own command buffers submitted first;
  D3D11: `UpdateSubresource` or a staging copy in place).
- **In between:** the Vulkan implementation is a class of its own
  (`gpu::vulkan::Backend`, `src/gpu/vulkan/`). While pieces move, code not
  yet moved reaches Vulkan through a few Vulkan-only accessors on that class
  (the device context, the frame's command buffer), which shrink as pieces
  move, until the renderer holds only a `gpu::Backend`.

### Shaders for D3D11

From the SPIR-V we already make: SPIRV-Cross (its command line tool, like
glslangValidator an offline tool from the Vulkan SDK) writes each shader as
HLSL (Shader Model 5) in `compile_game.py`, checked in beside the SPIR-V.
The run-time fit becomes defines: SPIRV-Cross turns each specialization
constant into a `SPIRV_CROSS_CONSTANT_ID_n` macro, and the interpolators'
places become their semantics. D3D11 compiles each fitted shader once
(`D3DCompile`, `d3dcompiler_47.dll`, part of Windows 10 and later and of
Wine; shipped in the zip since part 2, for Windows 7), kept in the disk
cache as the pipelines are.

### Testing

There is no Windows machine (`docs/windows.md`): the D3D11 backend is
tested under Wine, whose D3D11 is wined3d (to OpenGL or Vulkan) or DXVK (to
Vulkan). Both are worth a run: they differ in what they accept.
DXVK-native (a Linux build of DXVK) could run the D3D11 backend in the
Linux build too, but would be a test-only dependency: decided at step 5.

Frames are checked against the Vulkan backend's with the frame dumps
(`--native_renderer_dump`, made backend-neutral in step 3) at the same
moment (`--attract_seed`, `--max_fps=30`, no interpolation), and by a drive.

## The steps

| Step | What | Checked by |
|---|---|---|
| **1** | **The Windows build again.** It has failed on CI since the E steps, whose code is Linux-only by the user's call (memory mapping, `madvise`, `mincore`, and what else the cross-build finds). Make it build and run under Wine with the Vulkan backend | CI; an attract race and the pad replay under Wine |
| **2** | **`render::`'s own types.** Our enums in place of Vulkan's in `render::` and the handlers, mapped to Vulkan's in the renderer | Frame dumps pixel for pixel; the tick replay |
| **3** | **The backend interface.** The Vulkan calls moved behind it in pieces: the device, swapchain and frames; images, buffers, uploads and samplers (the texture cache, the arena, targets); shaders and draw state; recording (passes, binds, draws, copies, resolves); the full-screen and compute passes; the dumps. No visible change | Frame dumps pixel for pixel after each piece; the tick and pad replays; a drive at the end |
| **4** | **HLSL.** `compile_game.py` writes every shader as HLSL too (SPIRV-Cross), with the fit as defines; checked by compiling them all (`D3DCompile` under Wine, or vkd3d-shader on Linux) | Every shader compiles; a sample compared by eye |
| **5** | **The D3D11 backend.** `--renderer=d3d11` (Windows), the device and swapchain, resources, state objects, shaders, recording, the special passes | Under Wine: an attract race's frame against Vulkan's at the same moment, the pad replay, a drive by the user |
| **6** | **Clean-up.** The docs, `itc.toml`'s setting, CI, a Windows test zip | |

No profiling until the end, as with the PC renderer: then one profile of
each backend.

## Step 1: the Windows build again (done 2026-11-27)

The user's go-ahead, 2026-11-27. `itc.exe` cross-
builds again and runs under Wine (details and checks in `docs/windows.md`,
"Status"): the game's memory blocks through `src/base/os_memory`
(VirtualAlloc on Windows), simde given `<cmath>` first, the executable's
folder found on Windows, and the Vulkan backend starting without a
swapchain until the window can show one (a fullscreen window under Wine).
The tick replay runs under Wine (`ITC_WINE=1`) and matches Linux's
baseline for race 0, tick for tick; CI packages `itc.exe` with the Visual
C++ runtime DLLs (and what those import). Found on the way, not this
plan's: a new career stops in the car dealer (`docs/known-issues.md`).

## Step 2: `render::`'s own types (done 2026-11-27)

- `src/gpu/types.h` holds the renderer's own values for what `render::`
  held as Vulkan's: `CompareOp` (in the GPU's order, D3D's minus one: the
  draw constants' alpha test flag passes it to the shaders as is),
  `BlendFactor`, `BlendOp`, `CullMode` (bits: front 1, back 2; both culls
  everything, which D3D11 lacks: its backend will skip such draws, as the
  draw already takes no depth bias for them), `Filter`, `MipMode`,
  `AddressMode` (`kMirrorClampToEdge` is D3D11's `MIRROR_ONCE`) and
  `BorderColor`.
- `render::` (`state.{h,cpp}`) and the handlers no longer include anything
  of Vulkan's. The pipeline key carries the `gpu::` values; the Vulkan code
  maps them where it makes a pipeline (the draw's and the ID pass's) or a
  sampler (`src/native/vulkan_types.h`, now `src/gpu/vulkan/types.h`). The pipeline disk cache is the
  driver's `VkPipelineCache` blob, not our keys, so it's unaffected.
  `passes.cpp`'s own copies of the blend factor and op maps had no callers:
  gone.
- Checked: an attract race's dump against the build before's at the same
  moment (2,654 draws; all 59 images 0.0000% of pixels off, `draws.txt` the
  same), the tick replay (both races match, 0 error lines).

## Step 3: the backend interface (done 2026-11-27)

- **The device, swapchain and frames (2026-11-27).** `src/gpu/backend.h`
  (`gpu::Backend`: the window's flags, what's made on the main thread once
  the window is, the device, the output size, a frame's begin and end with
  the shown image fitted with black bars, waiting for the GPU) and its
  Vulkan implementation `src/gpu/vulkan/backend.{h,cpp}`
  (`gpu::vulkan::Backend`): the instance and surface, the device and its
  features (`native::DeviceContext`, still handed to the code not yet
  moved), the swapchain, the frames' command buffers, fences and
  semaphores, the blit to the swapchain image, the submit (the uploads'
  command buffers first) and the present, moved from `renderer.cpp`
  unchanged. `renderer.cpp` keeps the window (made with the backend's
  flags), the dumps, the cycle and the stats; it reaches the frame's
  command buffer through the backend (`commands()`, for the passes not yet
  moved). Checked: an attract race's dump against the build before's at
  the same moment (all 59 images 0.0000% off; `draws.txt` the same but for
  inline draws' vertex addresses, 16 MB apart: which of the game's two
  command list buffers the frame used), the tick replay (both races
  match).
- **Samplers (2026-11-27).** `gpu::SamplerDesc` (`src/gpu/types.h`) and
  `Backend::CreateSampler`; the Vulkan backend applies the device's limits
  (no anisotropy where it's missing, then linear filters with it; the most
  anisotropy; mirrored repeat for a missing mirror clamp to edge), which the
  texture cache did. The texture cache keeps its sampler cache, keyed by the
  description; `passes.cpp`'s three fixed samplers (the resolve's, the
  movie's, the linear placeholder's) come from the backend too.
  `Passes::Init` and `TextureCache::Init` take the backend. Checked as
  before (dump 0.0000%, the tick replay matching).
- **Images, first part (2026-11-27).** `gpu::Format`, `ImageDesc` and
  `Usage` (`src/gpu/types.h`); `Backend::CreateImage` (with initial texels,
  then ready to sample), `DestroyImage`, `Describe`, `MemorySize` and
  `Use`. The Vulkan backend's image (`gpu::vulkan::ImageObject`) holds its
  image, memory, views (all of it; a depth image's depth alone) and its
  layout; `Use` records the renderer's full barrier (all stages, all
  access) only when the layout changes, as `Transition` did, and
  `Usage::kUndefined` forgets the layout without a barrier (the ID pass's
  images, drawn from nothing each frame). On it so far: the six
  placeholders (made with their texels, no longer cleared by hand), the
  shown image (`Backend::EndFrame` takes it), the ID pass's images, the
  movie planes, and the render targets with the images they hand to
  resolve destinations: the texture cache carries a handed image as its
  `gpu::Image` (`HandedImage::object`), gives it back as such, and has the
  backend destroy it when retired. The cache's own images (textures,
  resolve destinations' own) are still its raw Vulkan ones; the dump's and
  `--native_renderer_show_resolve`'s transitions of resolve images still go
  out and back by hand (they leave the tracked layout as it was). Checked:
  the dump identical, the tick replay, the pad replay with dumps (the
  tuning shop's and garage's tiled views; 8 hand-overs and 4 copy-backs a
  frame in the menus), the boot movie, `--xbox_gamma=hdtv`.
- **Images, second part (2026-11-27).** The texture cache's own images
  (loaded textures, resolve destinations) come from the backend too
  (`TextureCache::State::CreateTexture`); a resolve destination's own view
  is its object's, and `ResolveDestination::object` lets the resolve say
  its uses (`Use`) instead of working out its layout from `fresh`. Every
  retired texture's image is the backend's to destroy. Uploads still
  record their own barriers in the cache's upload command buffer and set
  the object's layout after (until uploads move); the swizzled views are
  still the cache's own Vulkan views. Checked: the dump identical, the tick
  replay, the pad replay (no errors).
- **Views (2026-11-27).** `gpu::ViewDesc` (a view type, a swizzle of the
  image's components or constants, a depth image's depth alone) and
  `Backend::CreateView` and `DestroyView`: the texture cache's swizzled
  views are made and destroyed through them. Checked: the dump identical,
  the pad replay without errors.
- **Buffers (2026-11-27).** `gpu::BufferDesc` (size; vertex, index,
  uniform, storage, copy source and destination; host-visible and mapped
  for its life, or device-local) and `Backend::CreateBuffer`,
  `DestroyBuffer`, `Mapped`, `MemorySize`: every buffer the renderer made
  itself (the arena, its and the texture cache's staging, the constant
  blocks, the movie staging, the gamma table, the dump buffer) comes from
  them; `VertexArena::Init` takes the backend. Checked: the dump identical,
  `--xbox_gamma=hdtv` and the boot movie without errors.
- **Uploads (2026-11-27).** `gpu::ImageUpload` and `BufferUpload`, and
  `Backend::UploadImage` and `UploadBuffer`: copies from a client's staging
  buffer, recorded into one upload command buffer of the backend's per
  frame slot, submitted before the frame's (opened at the first upload,
  which for the arena's built-in index lists is before the first frame; a
  slot's stream is reset at its frame's start only when it isn't already
  open). An image goes from its tracked layout (undefined before its first
  upload, else sampled) to the copy and back to sampled, with the cache's
  old barriers; the buffer copies wait for earlier frames' reads once and
  end with the arena's old barrier for vertex input. The clients keep their
  own staging and its sizes ("staging full: next frame" unchanged); the
  texture cache's and the arena's own command pools are gone, with
  `Backend::SubmitBefore`. The movie planes' copies (made in the frame, as
  the movie is drawn) wait for the recording piece. Checked: the dump
  identical, the tick replay, the pad replay without errors.
- **Shaders (2026-11-27).** `gpu::ShaderDesc` (stage, SPIR-V, the
  textures' types and the sampler count of its stage's set, a vertex
  shader's vertex input) and `Backend::CreateShader`: the Vulkan backend's
  shader (`ShaderObject`) holds the module, the texture set layout (shared
  by stage, types and count, as `passes.cpp` shared them) and the vertex
  input. The game's shaders (`TranslatedShader::gpu`) are made through it
  at their first draw; `passes.cpp`'s pipeline code still reads the module,
  layouts and vertex input from the object (until pipelines move). The
  resolve, movie, gamma and ID pass shaders are still `passes.cpp`'s own
  modules. Checked: the dump identical, the tick replay, the pad replay
  without errors.
- **The pipeline disk cache (2026-11-27).** `Backend::OpenDiskCache`
  (where the backend keeps what it makes once for this device and driver);
  the Vulkan backend's `VkPipelineCache` and `cache/pipelines.bin`, read at
  start and saved at most every 10 s as it grows, moved from `passes.cpp`
  unchanged (`MaybeSaveDiskCache` is told the pipelines made until the
  backend makes them itself). Checked: the dump identical, the cache loaded
  and written.
- **Pipelines (2026-11-27).** `gpu::PipelineDesc` (`src/gpu/types.h`:
  the two shaders and the fixed-function state, field for field the
  draw's old `PipelineKey`, plain 32-bit fields hashed as bytes) and
  `Backend::GetPipeline`: the Vulkan backend owns sets 0 (empty) and 1 (the
  constant blocks), derives the pipeline layout from the shaders' texture
  sets (shared by layout pair, as before), and caches the pipelines by
  description; its `PipelineObject` gives `passes.cpp` the pipeline, its
  layout and its set layouts for binding (until binding moves). The draw
  ID pass makes its push-constant layouts from those set layouts. Gone from
  `passes.cpp`: `GetPipeline`, `GetPipelineLayout`, `GetModule`, the vertex
  inputs and the texture layouts. Checked: the dump identical (the ID pass's
  image too), the tick replay, the pad replay without errors.
- **Passes (2026-11-27).** `gpu::PassTarget` (an image, its load: kept,
  cleared or dropped, its store, the clear value as bits), `gpu::Rect`, and
  `Backend::BeginPass` and `EndPass`: the draws' passes, the resolve's, the
  movie's and the ID pass's (`vkCmdBeginRendering` and `vkCmdEndRendering`
  are the backend's alone). Checked: the dump identical (the ID pass's
  image too), the tick replay, the pad replay, the boot movie drawn.
- **Copies and clears in the frame (2026-11-27).** `Backend::ClearColor`,
  `ClearDepthStencil` (depth and/or stencil), `CopyImage`, `BlitImage`,
  `ResolveImage` (MSAA) and `CopyBufferToImage` (in the frame, unlike the
  uploads): the targets' clears, the copy back of a handed image, the
  movie planes' copies, and what's shown made from the front buffer or the
  main view (or cleared). Left for the dumps piece: the two debugging aids'
  (`--native_renderer_show_resolve`'s blit and the dump's read-back).
  Checked: the dump identical, the tick replay, the pad replay, the boot
  movie without errors.
- **The draw's binds and draws (2026-11-27).** `gpu::Viewport` and
  `Backend::SetViewport`, `SetScissor`, `SetDepthBias`,
  `SetBlendConstants`, `BindPipeline`, `BindVertexBuffers` (one buffer, an
  offset a binding), `BindIndexBuffer`, `Draw` and `DrawIndexed`: the game's
  draws record through them (the repeated-state skipping stays in
  `passes.cpp`, comparing what it asks for). Checked: the dump identical,
  the tick replay, the pad replay without errors.
- **Texture sets (2026-11-27).** `Backend::MakeTextureSet` (a stage's
  views and samplers for a shader, one set per distinct contents a frame):
  the per-frame set cache (`FrameSetCache`, keyed as before) and the
  frames' descriptor pools moved from `passes.cpp` into the Vulkan backend,
  reset at the slot's frame start. `passes.cpp` keeps the last-set reuse by
  fetch constants and generations (the renderer's logic). Checked: the dump
  identical, the tick replay, the pad replay without errors.
- **Binding the sets (2026-11-27).** `Backend::DescribeConstants` (a
  uniform buffer as the four constant blocks, their ranges given once) and
  `BindResources` (the pipeline's texture sets and constant blocks at their
  offsets): set 0's empty set and each block's set 1 are the backend's.
  Checked: the dump identical, the tick replay, the pad replay without
  errors.
- **The renderer's own passes (2026-11-27).** Decided: the resolve, movie
  and gamma passes are high-level operations each backend draws with its
  own shaders (made from the same GLSL, `src/native/glsl`), not a general
  full-screen-pass or compute interface: `Backend::DrawResolve`
  (`gpu::ResolveDraw`: source, destination, area, offset, samples to
  average, scale, red and blue exchanged), `DrawMovie` (three planes, a
  target, an area) and `ApplyGamma` (an image in its storage usage, its
  size, the table). The renderer says the images' uses before and after;
  the backend makes the pass, pipeline, set and push constants. The draw
  ID pass stays on the draw's calls: `GetIdPipeline` (the draw's
  `PipelineDesc`: its vertex shader, geometry and depth state, writing into
  R32Uint) and `SetDrawId` (D3D11: a small constant buffer); its draws
  bind no pixel textures (`BindResources` binds the empty set for a null
  texture set). The Vulkan backend owns the shaders, layouts, samplers,
  the pipelines by format, the per-frame pass sets (reset at the frame's
  start) and the gamma table (made at its first use); it saves its disk
  cache itself, counting every pipeline (`MaybeSaveDiskCache` and
  `pipeline_cache()` gone from the in-between accessors). Checked: the dump
  identical (the ID pass's image too), `--xbox_gamma=hdtv` at a reference
  moment (the images it doesn't touch identical, `shown` the reference's
  through the table, 0.0000% off), the boot movie drawn, the tick replay,
  the pad replay without errors.
- **The dumps and showing a resolve (2026-11-27).**
  `Backend::CopyImageToBuffer` (a depth image's depth): the dump's
  read-back goes through it, the resolves' images taken out of their
  sampled use and back with `Use` (no more hand-made transitions beside the
  tracked layout), and `--native_renderer_show_resolve` blits with
  `BlitImage`. The frame's resolves carry their `gpu::Image`
  (`TextureCache::HoldsHanded` takes one). `passes.cpp` makes no `vkCmd*`
  call now. Checked: the dump identical, a shown resolve equal to its own
  dumped image, the pad replay with dumps in the menus (the garage's
  frame drawn; the replay then drifted into the known `8219BCC0` stop, as
  dump stalls do) and without (no errors), the tick replay.
- **The in-between accessors gone (2026-11-27).** The renderer
  (`passes.cpp`, `textures.cpp`, `vertex_arena.cpp`, `renderer.cpp`) holds
  only `gpu::Backend` and `gpu::` types: formats are `gpu::Format`
  (`Target`, the texture cache's formats, the dump's), samples a count,
  extents, viewports and scissors `gpu::Extent2D`, `Viewport` and `Rect`,
  clears a value of our own, the shaders' declared texture types
  `gpu::ImageType`, views, samplers and texture sets the backend's objects
  (the placeholders' views made with `CreateView`); the texture cache's
  `ResolveDestination` and `HandedImage` carry the image and its format
  alone. No command buffer is passed around: the backend records. Three
  questions the renderer asked the device are the backend's:
  `ConstantsAlignment`, `CanFilter` (the depth hand-over) and
  `ResourceLayout` (which pipelines keep the bound resources, for the
  repeated-state skip). `vulkan_functions`, `vulkan_types.h` and
  `device_context.h` moved to `src/gpu/vulkan/` (`functions`, `types.h`,
  `device_context.h`); `renderer.cpp` names `gpu::vulkan::Backend` only
  where it makes it. Checked: the dump identical (`draws.txt`'s declared
  texture types now `gpu::ImageType`'s numbers: 2D arrays 1, not 5), the
  tick replay, the pad replay without errors, `--xbox_gamma=hdtv` at a
  reference moment (`shown` the reference's through the table), the boot
  movie drawn. A drive is welcome.
- *(D3D11 later: `UpdateSubresource` from the staging memory for the
  uploads.)*
- **Dump runs:** a run lands on one of at least four moments (2,654,
  2,669, 2,381 and 2,338 draws seen): take runs until one has the reference's
  line count. `draws.txt`'s inline vertex addresses may differ between
  runs of one build.

## Step 4: HLSL (done 2026-11-27)

- **SPIRV-Cross.** Not in Artix's repos: `itc_recomp/tools/build_spirv_cross.sh`
  builds its command-line tool (tag `vulkan-sdk-1.4.363.0`, the installed
  glslang's and spirv-tools' SDK) into `itc_recomp/out/tools/spirv-cross/`
  (the user's call, 2026-11-27). `compile_game.py` and `compile.sh` find it
  there (or `$SPIRV_CROSS`, or the PATH).
- **Output.** `compile_game.py` writes every game shader as Shader Model 5
  HLSL into `src/native/generated_game_shaders_hlsl.h` (`k_hlsl_game_<name>`,
  raw string literals, ~2.4 MB), cross-compiled from the same GLSL compiled
  again with its names (readable HLSL; the SPIR-V header is unchanged);
  `compile.sh` writes the backend's own (`generated_<name>_hlsl.h`,
  `k_hlsl_<name>`). Vertex shaders have Y flipped to D3D's clip space
  (`--flip-vert-y`: D3D's NDC has +Y up, Vulkan's down; Z is 0 to 1 in both,
  and the pixel position's origin is the top left in both).
- **The fit as defines.** Each specialization constant is
  `SPIRV_CROSS_CONSTANT_ID_n` (SPIRV-Cross's own, its value in the GLSL the
  default). The interpolators were first given semantics by define
  (`XE_INTERPOLATOR_n`); step 5 replaced that with fixed slots (below,
  "Interpolators").
- **Bindings as SPIRV-Cross writes them.** The constant blocks are `b0`
  (the draw constants), `b1` or `b2` (the vertex or pixel float constants),
  `b3` (bools and loops); a stage's views and samplers keep their bindings
  (`tN`, `sN`: views first, then samplers, the highest sampler `s13`, inside
  D3D11's 16). The own shaders' push constants are a `cbuffer Constants`
  with no register (the only one in each, so `b0`); combined samplers become
  a view and a sampler at the same number; the gamma's storage image is
  `u0`, its table a `ByteAddressBuffer` at `t1`.
- **Changed for HLSL** (no visible change: the frame dump identical, 59 of
  59 images 0.0000% off):
  - The draw constants (`XeDrawConstants`) were a scalar-layout block (a vec3
    across a 16-byte boundary, a float array with a 4-byte stride), which
    HLSL's packing can't express: now `vec4 xe_draw[11]` (std140) read at
    the same byte offsets through `xe_draw_*()` functions; `DrawConstants`
    (`draw_constants.h`) unchanged.
  - The ports' jumps were `pc = N; continue;` inside `switch (pc)` in a
    loop; HLSL has no `continue` in a switch (3 shaders failed). Now
    `pc = N; break;`, the end `pc = -1; break;`, and the loop leaves on
    `pc < 0`: the generator (`ucode_to_glsl.py`) and the 49 ports with jumps
    alike (the generator gives the ports' control flow exactly, checked on
    the 121 it ports before an older, unrelated stop on its texture tuples).
- **Checked: every shader compiles** with Microsoft's `D3DCompile`:
  `itc_recomp/tools/hlsl_check` (`hlsl_check.exe`, built with the cross
  toolchain by its `build.sh`) under Wine; `compile_game.py --check-hlsl` and
  `compile.sh --check-hlsl` run it (151 game shaders and 6 own ones, 0
  failed). Wine's own `d3dcompiler_47.dll` is vkd3d-shader's HLSL compiler,
  which refuses valid HLSL (139 of the 151: `SampleGrad` on a 2D array's
  float2 gradients, dynamic vector stores, constant expressions), so the test
  prefix has Microsoft's (`winetricks d3dcompiler_47`, a native override).
  That's also what the D3D11 backend compiles with under Wine in step 5,
  with DXVK running the result (or wined3d), as Windows' own
  `d3dcompiler_47.dll` is Microsoft's.
- **Next:** step 5.

## Step 5: the D3D11 backend (done 2026-11-28)

- **`gpu::d3d11::Backend`** (`src/gpu/d3d11/backend.{h,cpp}`, Windows only,
  linking `d3d11` and `dxgi`): `--renderer=d3d11` (`renderer.cpp`; anything
  else, or D3D11 on Linux, is Vulkan, named in the log). Direct3D 11.1:
  the draws' four constant blocks are ranges of one buffer
  (`*SetConstantBuffers1`, offsets of 256 bytes), copied from our memory
  into a dynamic buffer at each `BindResources` (`MAP_WRITE_NO_OVERWRITE`:
  no frame in flight reads the slot's ranges; since 2026-12-19 the frame's
  first map is a `DISCARD`, see "Frames in flight" below). The device and
  swapchain (flip discard, tearing allowed where DXGI has it) are made on
  the window's thread (`AttachWindow`), used on the render thread; frames in
  flight were event queries waited for at the slot's next `BeginFrame`
  (until 2026-12-19). Uploads are
  `UpdateSubresource` in place (D3D11 orders them with the draws).
- **Shaders.** Each port's HLSL is found by its SPIR-V array
  (`kGamePortsHlsl`, written by `compile_game.py`; linked in on Windows
  only), compiled once with its fit's defines (`TranslatedShader::hlsl_defines`,
  carried on `gpu::ShaderDesc`) by `D3DCompile` from `d3dcompiler_47.dll`
  (loaded at start; Windows has it), kept in memory and on disk
  (`cache/d3d11_shaders/<hash>.dxbc`, by the hash of the HLSL, profile,
  compiler flags and defines). Compiled at `D3DCOMPILE_OPTIMIZATION_LEVEL3`
  (`kCompileFlags`; 2026-12-20, before that the default level 1). Vertex inputs are `TEXCOORD<location>`; the input layout is made
  with each pipeline.
- **Interpolators.** D3D links a vertex shader's outputs to a pixel shader's
  inputs by register, which follows declaration order (Vulkan by location):
  `to_hlsl` makes both stages declare the same 16 slots (`TEXCOORD0`-`15`,
  first), each interpolator copied to or from its slot (`XE_SLOT_n`, on with
  `XE_SLOT_n_ON`; an array input, the course's `v_mask[4]`, an element a
  slot). The renderer keeps the defaults, slot n for interpolator n:
  `SpecializePort` moves a pair's locations in both stages alike, so n
  always pairs with n (in the mask or not). Without the slots the buildings
  came out green and yellow.
- **Vertex and instance indices.** D3D's `SV_VertexID` and `SV_InstanceID`
  leave out the base vertex and first instance, which Vulkan's include (the
  shaders pass the index on as `r0`): the vertex shaders add them from a
  constant block at `b4` (SPIRV-Cross's
  `--hlsl-support-nonzero-basevertex-baseinstance`), set per draw (a
  non-indexed draw's vertex ID already counts from its first vertex). Only
  vertex shaders whose HLSL names `SPIRV_Cross_BaseVertex` or
  `BaseInstance` read it (only `resolve_vert` today; `reads_vertex_info`),
  so it's written only for them, when its values change (2026-12-20; ~390
  writes a frame before). Viewports and scissors are set only when they
  change. The 5-second counts show both ("vertex info updates (N skipped,
  unread)", "viewports (N the same as set)").
- **What D3D11 lacks, done in the backend:**
  - views' swizzles (open question 4): a swizzled view is a copy of its
    image through `swizzle.frag`, drawn again (every level and layer) at the
    first bind after the image is written (each image counts its writes);
    compressed images' copies are RGBA8 (RG8 for BC5), a depth image's
    RGBA32F. A swizzle that differs only in components the format doesn't
    have counts as none (`CreateView`, `Components`; 2026-12-20): they read
    as 0, 0, 1 either way, so RG16F with blue and alpha 1 and a depth as
    RRRR (its readers use only `.x`) get the plain view. Copied in races:
    red and blue exchanged (RGBA8, A2B10G10R10), about two a frame; the
    5-second counts log "swizzled view copies" and their pixels, and each
    format and swizzle is logged once as "(plain view)" or "(by copy)". A view of
    some layers of a 2D array (`ViewDesc`'s `base_layer` and `layers`,
    `FirstArraySlice` and `ArraySize`: a texture stored in its layer array's
    layer, docs/textures.md) is copied with those layers only;
  - scaled copies: `BlitImage` and the shown frame fitted to the window are
    draws (`blit.frag`), so an image that's a copy source is also sampled;
    a resolve or MSAA resolve between sizes goes through an image of the
    source's size; depth and multisampled copies are whole images (D3D11's
    rule);
  - triangle fans: non-indexed ones drawn as lists of indices made per draw;
    indexed ones aren't drawn (logged once; none seen in races or menus);
  - BC textures whose top level isn't a multiple of 4 (1x1 placeholders):
    kept decoded (RGBA8, RG8 for BC5), their uploads decoded on the CPU;
  - the alpha constant for color blending: the blend factor's color set to
    its alpha for such pipelines; alpha factors that name a color use its
    alpha; depth bias is whole units (D3D's `DepthBias` is an integer);
  - an upload's row length 0 is tightly packed, as Vulkan's (the movies were
    distorted without it).
- **The renderer's own passes** (`DrawResolve`, `DrawMovie`, `ApplyGamma`,
  the ID pass) use the HLSL of the same GLSL; the gamma needs typed UAV
  loads of RGBA16F (logged if missing).
- **Testing: DXVK, not wined3d.** Under Wine's own D3D11 (wined3d) the road
  (the projected course shader) draws black and the car darker; under DXVK
  (`winetricks dxvk`, 3.2, in the test prefix since 2026-11-28, the user's
  call) the frame matches Vulkan's. Windows players get their driver's
  D3D11, so wined3d's bug isn't ours to chase.
- **`--native_renderer_dump_at_tick=N`** (a debugging aid): the dump at race
  tick N, counted as `--state_digest` counts (`debug::RaceTicks`, counted
  in every run now), so two builds or backends dump the same moment (the
  frame-count trigger lands on different moments when frames carry more than
  one tick). Two Vulkan runs at tick 300: identical.
- **Checked (under Wine, DXVK):** an attract race at tick 300 against Vulkan
  (2,600 draws both; the frame differs in under 0.7% of pixels, edge pixels
  of depth ties and rounding; not chased, the user's call 2026-11-28: a
  second API is judged by eye and a drive, not pixel for pixel), the tick
  replay through the menus into race 0 (all ticks match, 0 error lines, no
  backend warnings), the boot movie with `--xbox_gamma=hdtv`, fullscreen.
  The user saw an attract race in the window. A drive is welcome.

## Step 6: clean-up (done 2026-11-28)

- `itc.toml` has `renderer = "vulkan"` (or `"d3d11"`, Windows only), with a
  comment; `--renderer=d3d11` elsewhere logs a warning and uses Vulkan.
- CLAUDE.md names this plan; `docs/windows.md` has DXVK in the test prefix.
- CI: both workflows build `d3d11` (runs 46143282902, Windows, and
  46143311543, Linux: success); the Windows build links `d3d11` and `dxgi`
  from the xwin SDK, nothing to add to the workflow or the package (Windows
  has `d3d11.dll`, `dxgi.dll` and `d3dcompiler_47.dll`).
- A Windows test zip: `itc_recomp/out/dist/itc-d3d11-win-amd64.zip` (packaged
  as `docs/windows.md` says).
- Drives by the user (2026-11-28, under Wine with DXVK): an attract race and a
  career race seen drawn; the movies were distorted (fixed: an upload's row
  length 0 is tightly packed); a parking area against Vulkan and v0.5.0
  alike. Two stops met on the way are the game's, not the renderer's
  (`docs/known-issues.md`: the new career's car dealer; a null pointer in the
  race-end camera, fixed since by 56e18eaf). Left: one profile of each backend (no profiling until the
  end, as planned) and a test on Windows itself.

## Part 2: Windows 7 and Fermi (on `d3d11-part2`, 2026-11-28)

The target: NVIDIA's Fermi (GeForce 400 and 500, feature level 11_0, no
Vulkan driver) on Windows 7. Its players set `renderer = "d3d11"` in
`itc.toml` themselves; there's no automatic fallback from Vulkan (the
user's call). Step 5's backend needed D3D11.1 and Windows 10, so the
backend now does without what Windows 7 lacks, and keeps using it where
it's there:

- **The device:** feature levels 11_1 and 11_0 asked for, and 11_0 alone
  when that's refused (`E_INVALIDARG` without D3D11.1's runtime, Windows 7
  without its Platform Update). The device and context are D3D11.0's;
  D3D11.1's context is taken where it's there.
- **The constant blocks:** with D3D11.1's constant buffer offsets (a WDDM
  1.2 driver, Windows 8 on) as before: the four blocks' ranges in one
  buffer, each stage given its ranges. Without them, each block's range is
  copied into a dynamic buffer of its own, discarded and refilled every
  draw (`BindBlocksWithoutOffsets`), sized as the offsets' ranges are.
  Since 2026-12-04 (`d3d11-driver-calls`) each stage is given only the
  blocks its shaders declare (vertex b0, b1, b3; pixel b0, b2, b3), so a
  renamed block is bound to one stage (`docs/windows.md`, round fifteen).
- **Frames in flight** (since 2026-12-19, `less-threads`): nothing waits for
  the GPU at a frame's start, as in usual D3D11 code. DXGI limits the frames
  queued (`SetMaximumFrameLatency`: 1 with vsync, 2 without, the frames in
  flight), so `Present` blocks in the driver. The constant buffer (and the
  unused stream buffer) map with `DISCARD` on each frame's first map and
  `NO_OVERWRITE` after, so the driver renames it while the GPU reads the old
  copy; every `BindResources` copies all four blocks, so no binding needs
  the old bytes. Every other dynamic buffer discards on each map, uploads
  are `UpdateSubresource`, released objects live until the GPU is done, and
  the frame dump's `Map(READ)` waits for its copy. Only timestamps
  (`--log_gpu_frame_time`, `--log_frame_costs`) still wait for their frame's
  event query (`WaitFrame`), and `WaitIdle` waits on one. Before, every
  `BeginFrame` polled its slot's query: a yield for 1 ms, then `Sleep(1)`,
  ~15.6 ms on Windows 10 and later (`docs/less-threads.md`, item 6).
- **Per-frame vertices** (since 2026-12-04, `d3d11-driver-calls`): the
  vertex arena's inline slots (`gpu::Backend::SetStreamRegion`) are also
  kept in a dynamic buffer, written by `Map(WRITE_NO_OVERWRITE)` and bound
  in the arena's place, instead of an `UpdateSubresource` per upload; the
  submit thread writes a frame's uploads in a chunk in one map. On every
  D3D11 path, not only Windows 7's (`docs/windows.md`, round fifteen).
- **Presenting:** `EndFrame` draws what's shown into the back buffer and
  clears only the black bars (`ClearBars`, with the `clear_` draw; nothing
  when the fit covers the back buffer).
- **Clears:** a pass's clear covers only its area (as Vulkan's).
  `ClearRenderTargetView` where the area covers the view (drivers' fast
  clear), `ClearView` (D3D11.1) for a part; without it, for a part a draw of the clear color over the area (`ClearPart`; an
  integer target is cleared whole, logged once).
- **The swap chain:** the flip model where it's there (`FLIP_DISCARD`,
  Windows 10; `FLIP_SEQUENTIAL`, Windows 8), else the bitblt model D3D11
  first had (`DISCARD`, one buffer, through `IDXGIFactory`). Tearing only
  with `FLIP_DISCARD`.
- **The start-up line** names the GPU, the feature level, whether D3D11.1
  is there and constant buffer offsets are used, and the swap chain's
  model, so a player's log shows which paths ran.
- **`--d3d11_as_windows_7`** (off) leaves out D3D11.1 and the flip model
  where they're there, to test those paths: DXVK has both.
- **The package:** the C and C++ runtimes linked in (`/MT`,
  `cmake/windows-cross.cmake`; MSVC 14.44's STL still supports Windows 7):
  the zip no longer carries the Visual C++ DLLs, and Windows 7 needs no
  Universal CRT update (KB2999226). The zip carries the Windows SDK's
  `d3dcompiler_47.dll` (10.0.26100, x64; Windows 7 has it only with
  KB4019990; its imports are all Windows 7's), fetched by
  `itc_recomp/tools/fetch_d3dcompiler.py` from the Visual Studio manifest,
  pinned by its SHA-256. Every function `itc.exe` imports exists on Windows 7
  (checked by its import table); the frame cap's high-resolution timer
  (Windows 10 1803 on) falls back to spinning.

Checked under Wine with DXVK (2026-11-28): attract races on the normal
paths (285 fps uncapped) and with `--d3d11_as_windows_7` (255 to 262 fps:
the blocks refilled every draw), no errors, the race's and the loading
screen's frames drawn right; the packaged zip on Vulkan and on D3D11 with
the Windows 7 paths, loading the shipped compiler. Not checked: Windows 7
or Fermi themselves (no such machine; Wine can't stand in for Windows 7's
D3D11, and a virtual machine's software renderer stops at 10.1). Also
unknown: Fermi has no typed UAV loads of RGBA16F, so `--xbox_gamma` logs an
error and skips its pass there (off by default). `itc.exe`'s CPU
baseline is `x86-64-v2` (SSE4.2, POPCNT), which AMD's K10 (Athlon II,
Phenom II) and Intel's Pentium D lack: they use the separate compat zip,
built for x86-64 with SSE3 (`docs/windows.md`, "The two builds").

### Exclusive fullscreen (2026-12-20)

With `--exclusive_fullscreen`, DXGI alone changes the display mode
(`TakeDisplayMode`: SDL keeps the window borderless at the desktop's mode,
and still handles input and focus). `UpdateExclusive`, before
each present (`docs/renderer.md`): while the window is fullscreen and
focused, the buffers at the mode's size, `SetFullscreenState(TRUE)`,
`ResizeTarget` to the mode, the buffers at the mode's size while exclusive;
left when the window loses focus or minimizes, entered again after an
Alt+Tab (DXGI puts the desktop's mode back on focus loss). A refusal is
logged with its code and time and tried again half a second later (an
attempt can block a second or more while the display changes). The first
version let SDL change the mode too: on Vista a return from the taskbar
then had DXGI refusing (`E_FAIL`) every frame.

The calls run on the presenting thread (the submit thread's when it's on);
DXGI's messages to the window are answered by the main thread's event loop,
which never waits for it. Presents drop the tearing flag while exclusive
(DXGI refuses it there). `ResizeBuffers` always gets the flags the swap
chain was made with (`swapchain_flags_`): with vsync it was once called
without the tearing flag the chain had, which DXGI refuses, and a flip swap
chain can't present after a change of state until `ResizeBuffers` succeeds
(found by reading the code; not yet confirmed on Windows). There's no switching between fullscreen and a window
while running (the `toggle_fullscreen` hotkey was removed 2026-12-21).

It matters most on Windows 7 and Vista: their bitblt swap chain
(`Windowed = TRUE`) otherwise goes through DWM when Aero is on, about one
frame more latency, no tearing with vsync off and one more copy a frame. On
Windows 10 the flip swap chain already got independent flip; with
exclusive, Windows may still turn it into that ("fullscreen
optimizations", off on the exe's Compatibility tab). Not a speedup;
latency and pacing only. Checked under Wine on DXVK (both swap chains:
entered, left on focus loss, entered again); not yet on Windows itself.

## Feature level 10 (on `d3d11-fl10`, 2026-12-19)

Direct3D 10-class GPUs (feature levels 10_1 and 10_0, such as NVIDIA's
GeForce 8, 9 and 200 series and AMD's Radeon HD 2000 to 4000) have a
D3D11 runtime but no Vulkan 1.3 driver. The backend now runs on them,
with less:

- **The device:** 11_1, 11_0, 10_1 and 10_0 asked for, in that order (and
  without 11_1 when D3D11.1's runtime refuses it, as before). The start-up
  line names the level it got.
- **The shaders:** compiled for shader model 4.1 at 10_1 (`vs_4_1`,
  `ps_4_1`) and 4.0 at 10_0 (`vs_4_0`, `ps_4_0`), from the same HLSL,
  unedited: every shader compiles at 4.0 but the multisampled resolve
  (shader model 4.0 reads a multisampled texture only with a literal sample
  index and its sample count in the shader), which compiles at 4.1 and
  isn't made at 10_0 (no MSAA there, below). Checked with `hlsl_check`
  under Wine: 117 of 118 vertex and pixel shaders at 4.0, all at 4.1 and
  5.0.
- **MSAA is off at 10_0** (`MaxSamples` gives 1 for every format, so the
  `msaa` setting gives 1 sample, with a warning for each target format):
  the game copies the multisampled depth into a texture that a
  shader reads (`Texture2DMS.Load` in the resolve), and a shader can read
  a multisampled depth image only from 10_1. A target's color and depth
  must have the same sample count, so color is single-sampled too. At
  10_1 MSAA works as at 11_x. For later: write the depth to a color target
  too during the scene's draw and resolve that instead, so 10_0 keeps MSAA.
- **`--xbox_gamma` is skipped** below 11_0 (no compute shaders or storage
  views; logged once), and storage buffers are made without raw views.
- **Sizes:** texture arrays are capped at the device's layer limit (512 at
  10_x, 2048 at 11_x; Vulkan logs its own), and the resolution scale at
  what keeps the game's widest surface (1280) within the largest image
  (8192 texels at 10_x).
- **`--d3d11_feature_level`** (empty: the highest there is) makes the
  device at 11_0, 10_1 or 10_0 alone, to test those paths.
  **`--d3d11_warp`** (off) makes it on WARP, Microsoft's software
  rasterizer, which enforces the feature level's rules.

Checked (2026-12-19): a Linux attract race on Vulkan, and Wine/DXVK races
at 11_1, 10_1 and 10_0 with `--msaa=game` (1 sample at 10_0), at 10_0 with `--xbox_gamma=hdtv`
and with `--d3d11_as_windows_7`, no errors, frame dumps drawn right at each
level. DXVK doesn't enforce the 10_x rules (it runs on a Vulkan driver
with everything), so these runs show the paths are taken, not that a 10_x
driver accepts them. WARP on Windows does enforce them and wasn't run;
nor was a real Direct3D 10-class GPU. Not read: partial copies of depth or
multisampled images (`CopySubresourceRegion` with a box, not allowed at
10_x; nothing failed); cube array views need 10_1 (no shader uses one). If
a texture array fails to grow, its class is capped at the old size for 300
frames (no new texture gets a layer past it), then the grow is tried again;
meanwhile textures already given layers past its size keep their merged
group and sample the wrong layer (a check in `scenery_lists` would fix it).

## Compiling the shaders at start-up (on `game-speedup`, 2026-12-15)

D3D11 compiles its HLSL with `d3dcompiler_47.dll` when a shader is first
used. On the low-end PC (Windows 7) a merged course or car shader takes about a
second, so a race stalled for 7-9 s at a time (about 26 s of stalls a run
in dat10 and dat11, against 17 s before the merged draws), and the disk
cache (`cache/d3d11_shaders/<key>.dxbc`, keyed by the HLSL text) misses for
every new build. No compiled shaders are shipped: each PC compiles its own.

- The list: `cache/d3d11_shaders/list.txt`, one line a shader variant: the
  HLSL's name (stable across builds: `game_vs_<hash>`/`game_ps_<hash>` by
  the port's microcode hash, `merged_<n>`, `car_merged_<n>`,
  `part_vs_<hash>`; `native::HlslSources()` in `shader_ports.cpp`), the
  profile and the defines (the specialization constants, known only when
  the game draws). The backend's listener adds each HLSL a session first
  uses (`Backend::SetShaderListener`, `native::ListD3d11Shaders`). A
  starter list recorded under Wine from an attract race (88 shaders) is
  built in (`src/native/d3d11_shader_list.h`).
- At start-up (`native::PrecompileD3d11Shaders`, from `main` before SDL and
  the window, `--renderer=d3d11` only): the listed shaders whose cache file
  is missing (`Backend::ShaderKey`, the backend's own key) are compiled on
  every core into the cache, with a console window showing the progress.
  Nothing to compile, no console. Names a build no longer has are skipped.
- Under Wine on this PC: 88 compiled on 16 threads in 0.8 s; the race then
  made its shaders from the cache (24 in 5 ms).

## Open questions

1. **Whether D3D11 is worth it over Vulkan on Windows.** Vulkan already runs
   there; D3D11 is for drivers or machines where Vulkan is poor. Not a
   blocker: the interface (step 3) helps either way.
2. **Feature gaps.** Things the Vulkan renderer uses that D3D11 lacks or
   does differently, to find in step 3: mirror-clamp-to-edge (D3D11 has
   `MIRROR_ONCE`), primitive restart (D3D11 always restarts on the strip
   cut index), rectangle lists (drawn as instances already), the depth
   formats, sampling a depth image. Answered in step 5 ("What D3D11 lacks").
3. **DXVK-native for Linux tests** (step 5). Not needed: the Windows build
   under Wine with DXVK tests the D3D11 backend.
4. **View swizzles.** D3D11's shader resource views have no component
   swizzle, which the texture cache's views carry (the fetch constant's
   swizzle, red and blue exchanged for handed images). Decided (the user,
   2026-11-27): the swizzle stays in `gpu::ViewDesc` and the renderer's
   logic and the shaders don't change; the D3D11 backend applies it itself
   (how, at step 5: for example a per-texture swizzle its own HLSL reads,
   or the common cases as format choices). Vulkan keeps its view swizzle.
   Done in step 5 as copies drawn through the swizzle.
