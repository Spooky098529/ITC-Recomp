# Less CPU (and GPU): an inefficiency survey

A read-only survey of the hot paths and the graphics code (2026-12-19), done
by eight agents, one per area. Nothing was changed, built or measured: every
impact rating is an estimate from reading the code. Items marked **(checked)**
were confirmed in the code after the survey; the rest are the agents' reports
and need checking before work starts. Paths are relative to
`itc_recomp/src/`. Order the work by profiles (`docs/performance.md`, "How to
measure"), not by this list alone.

Rules that bound the fixes: game-state math stays bit for bit (rendering math
may change rounding); shaders are fixed by editing the generated headers and
the GLSL by hand, without running the generators (`docs/shaders.md`).

## Best first steps

Small, local fixes with a likely payoff:

- The lit course shader's light-space reads behind the uniform branch (GPU 1; done).
- D3D11's `WaitQuery` sleeping 15 ms on Windows 10 and 11 (D3D11 1; done).
- D3D11's per-draw vertex-info update nobody reads (D3D11 2; done).
- SDL's 1 ms gamepad polling (Threads 3; done).
- `ITC_NATIVE_RUNNING`'s `thread_local` read (Runtime 2; done).

Larger structural wins:

- A persistent ring for frame meshes and staging (Renderer CPU 1; done).
- Vulkan barriers by layout instead of full drains (Vulkan 1).
- Events woken per object instead of `notify_all` (Threads 1; done).

## GPU: shaders

1. **Done (2026-12-20): the shadow and projector reads at level 0 inside `if (projected)`, the mask moved into the branch (`docs/less-gpu.md`, Shaders 1).**
   **The lit course shader reads 24 textures per pixel when projection is
   off (checked).** High impact, high confidence.
   `native/glsl/scene/course_lit_projected.frag:171-178` runs 16 shadow
   taps, 4 mask reads and 2 projector reads outside any branch "so their
   levels' derivatives are defined". `projected` is a uniform
   (`pass_slots[10]`), so the branch is uniform control flow. The bump
   sibling already does it right: `textureLod` inside `if (projected)`
   (`course_lit_projected_bump.frag:141,201`; `SampleLevel` in its HLSL).
   The HLSL `k_hlsl_scene_lit_projected_ps_*` has the same unconditional
   loops. Fix: copy the bump shader's pattern. Runs per pixel of every lit
   course surface, every course pass.
2. **Done (2026-12-20): the taps behind the uniform branch in `car_ps_25`, `27`, `28` and `29` (`docs/less-gpu.md`, Shaders 2); the comparison sampler idea is still open.**
   **The car shadow taps run whether or not projection is on.** Medium,
   high confidence. `cars/lit.frag:384`: `float taps = shadow_taps(v_shadow);
   if (UseProjTex) shadow = taps;` makes 16 implicit-LOD reads per pixel;
   the same in the HLSL `shadow_taps` (`generated_scene_cars_hlsl.h:5520,
   6253, 6679, 7100`). Fix: `textureLod` plus the uniform branch. Related
   (medium confidence, changes the soft look): a comparison sampler or
   `textureGather` would cut the 16-tap compares about 4x.
3. **Nearly every course and car pixel shader can `discard`, so early depth
   rejection is lost on the biggest passes.** High, high confidence. The
   alpha test (`alpha_test` / `AlphaTestPasses`, e.g.
   `course_lit_projected.frag:246`, `course_vertex_color.frag:99`,
   `cars/lit.frag:419`) takes its function from a material uniform, and
   function 7 ("always") still compiles the discard in. 35 course and 31 of
   33 car pixel shaders contain it. The course has no depth pre-pass, so
   every overdrawn pixel runs in full. Fix: the CPU knows the function per
   draw (`draws/course_draws.cpp:196` writes 7 when the test is off); pick a
   no-discard variant (or a specialization constant) then.
4. **Done (2026-12-20): the test on the CPU, no pixel shader for the depth-only passes (`docs/less-gpu.md`, Shaders 5).**
   **The shadow depth pass discards on a per-draw value.** Medium, high
   confidence. `scene/shadows/depth.frag` compares two uniforms
   (`weight.a >= alphaRef`), so a whole draw passes or fails, but the
   discard still turns off early depth and depth-only fast paths. Fix: decide
   in `draws/shadows/shadows.cpp` `RecordDepth`, skip the draw, and drop the
   discard.
5. **The glow's first bright pass is overwritten (checked).** Medium,
   medium-high confidence. `post_effects/record.cpp:830` (`GlowRecord`)
   draws `kBrightPass` twice into the quarter surface with blending off
   (`StateFrom(false, 0x10001)`); only the threshold (c33.x) differs and
   nothing reads the surface between them. The first is 16 taps of the
   full-resolution frame per quarter pixel, wasted. Fix: record only the
   second, after checking what the original does (`generated/`).
6. **Done (2026-12-20): resolved straight into the frame, the rect copy dropped (`kResolveIntoFrame`; `docs/less-gpu.md`, Targets 3). The resolve is still a shader draw.**
   **The 3D view goes through two full-screen passes.** Medium-low, medium
   confidence. The 2x MSAA view goes through the shader resolve
   (`resolve.frag`) and then a `kRect` post draw copies it one to one. With
   scale 1 and no swap or clamp, a hardware resolve (`vkCmdResolveImage`,
   `ResolveSubresource`) or the rect reading the MSAA target directly would
   drop a full-screen write and read.
7. **`glow_add` re-reads the frame copy.** Low-medium, medium confidence. It
   outputs `scene + glow`; drawing only the glow with additive blending saves
   a full-resolution read per pixel.
8. **Per-pixel `textureSize` and a divide in every post and UI shader.** Low,
   high confidence. `scene/post/*.frag` (`kTexelRounding / size`) and
   `ui.frag`'s `Sample` compute a per-draw constant per pixel. Fold it into
   the UVs in `post.vert` or the reader scales. `motion_blur.frag` takes its
   3 taps even when `moving` is false.
9. **ALU in the lit shaders.** Low-medium on old GPUs. The NaN-safe
   multiplies (`scaled`, `product`, `times`, `scale_color`) run about 4 times
   per light per pixel in the course lit shaders and `cars/lit.frag`; keep
   them only where a light can sit on the surface. Per-draw products are
   computed per pixel (`PntLightColor(i).rgb * MatAmbientDiffuse.w`,
   `DLightSpecularColor * MatSpecularColor`, `cars/lit.frag:308,311,332,336`);
   premultiply them on the CPU.
10. **Interpolants and vertex work.** Low. `course_lit_projected` passes 12
    interpolant locations (7 projection spaces) and its vertex shader always
    does 7 matrix products; a non-projected variant would halve them.
    `cars/part.vert` indexes `car_object` by a per-vertex `in_part` (a
    divergent uniform-buffer index, slow on NVIDIA).
11. **`gamma.comp`.** Low (`--xbox_gamma` is off by default): an in-place
    RGBA16F storage-image read and write plus 6 SSBO loads per pixel, as its
    own pass. Could fold into the final copy, or use a 256-entry 1D texture.
12. **Maybe:** the 9-tap Gaussian blur could take 5 fetches with bilinear
    offsets, if its sampler is linear (not verified).

Clean: `velocity.*`, `depth.vert`, `movie.frag`, `blit.frag`,
`swizzle.frag`, `resolve.vert`, `final_color.frag`. No fragment shader writes
depth. The HLSL matches the GLSL. Constants are small blocks per system
(course pass 12 vec4 slots, lights 89, material 10); nothing uploads the
whole constant array per draw. Half precision isn't worth it (Fermi ignores
`min16float`).

## GPU and CPU: Vulkan backend

1. **Every image layout change is a full pipeline drain (checked).** GPU
   medium-high, high confidence on the mechanism. `gpu/vulkan/backend.cpp:1939`
   (`Backend::Use`) uses `ALL_COMMANDS` to `ALL_COMMANDS` with memory
   read|write, one `vkCmdPipelineBarrier` per image. It runs at pass begins
   after sampling (`native/passes.cpp:470,475`), clears, resolves
   (`passes.cpp:763-780`), hand-overs and layer copies
   (`native/textures.cpp:1279`, `native/layer_arrays.cpp:182,498`): tens a
   frame. Fix: stage and access masks from the old and new layouts (a table
   beside `vk_types::Layout`), and batch pairs into one call.
2. **Clears are separate transfer clears, and every pass is LOAD/STORE.** GPU
   medium on desktop, high on tiled GPUs (the ARM build). `passes.cpp:605-624`
   to `backend.cpp:1782-1806`: transition to transfer, `vkCmdClearColorImage`,
   transition back, then a LOAD pass. `PassTarget` defaults to kLoad/kStore
   (`gpu/types.h:291-292`) and nothing sets kClear or kDontCare. Fix: keep a
   pending clear on the target and apply it as loadOp CLEAR at the next
   `BeginRendering`; DONT_CARE stores for depth never read again.
3. **The buffer-upload barrier waits for the whole previous frame.** GPU
   low-medium, medium confidence. `backend.cpp:1240-1245`: `ALL_COMMANDS` to
   transfer at the first `UploadBuffer` of a frame. Only in-place updates to
   buffers in flight need it.
4. **MSAA resolves always take the shader path.** GPU medium, medium
   confidence. Hand-over requires one sample (`passes.cpp:709`), so the 2x
   view and the 4x mirror go through `DrawResolve`: the MSAA image goes to
   shader-read (a decompress on AMD and NVIDIA), a descriptor set is
   allocated and written per call (`backend.cpp:2201-2214`), and it goes back
   next frame. Fix: `vkCmdResolveImage` when there's no bias, swap or clamp,
   or a resolve attachment at the pass end with a DONT_CARE MSAA store.
5. **Redundant binds on every draw.** CPU low-medium, high confidence.
   `native/scene_draws.cpp:956-973` to `backend.cpp:1646,1724-1755`: each
   draw binds the pipeline, all 4 descriptor sets (the empty set 0 and
   unchanged texture sets included), the vertex and index buffers. The Vulkan
   backend tracks no bound state (D3D11 does). Frame meshes share one buffer
   with per-mesh offsets, so binds always differ; using `base_vertex` and
   `first_index` would make them repeat. `--log_bind_repeats` measures it.
6. **Destroying any view or image throws away every frame's texture sets.**
   CPU low-medium, medium confidence. `backend.cpp:1105,1920,1924-1938`
   (`sets_stale`). With streaming and the less-VRAM trims, each retirement
   means the ~375 sets a frame are allocated and written again. Fix: key the
   sets by a never-reused view serial, or batch destroys once a frame.
7. **Every mesh and image has its own `vkAllocateMemory`.**
   `backend.cpp:1002,1139`. Slow on Windows, and it counts against
   `maxMemoryAllocationCount` (4096 on some drivers). Fix: suballocate from
   large blocks.
8. **Done (2026-12-20): the frame shown from its own target, the shown image only when needed (`docs/less-gpu.md`, Targets 2).**
   **The frame is copied twice at the end.** GPU low (more at 4K). Front
   target to the shown RGBA16F image (`passes.cpp:1211-1255`), then a blit
   to the swapchain (`backend.cpp:783`). Without gamma or a dump, blit the
   front target straight to the swapchain.
9. **Texture uploads: 2 barriers each and a `std::vector` per call.**
   `backend.cpp:1199-1232`. Low, only while streaming. Batch a frame's
   transitions.
10. **The pipeline disk cache is saved on the render thread.**
    `backend.cpp:699,901-936`: `vkGetPipelineCacheData` and a synchronous
    file write every 10 s while pipelines are being made. Hitches on a first
    play; move it to a thread or to loading screens.
11. **The block arena's memory type is the first host-visible coherent
    match** (`gpu/block_arena.cpp:28`, `backend.cpp:1141`). Usually system
    memory on discrete GPUs; prefer device-local host-visible (ReBAR) when
    there. Low, low-medium confidence.
12. Minor: `DrawResolve` and `DrawMovie` allocate and write a set per call
    (push descriptors would do); `vkResetCommandBuffer` instead of a pool
    reset.

Clean: one `vkQueueSubmit` a frame; 2 frames in flight with the fence wait
only on slot reuse (`backend.cpp:668`); the swapchain image acquired late;
MAILBOX, then IMMEDIATE (FIFO under vsync); persistent mapped texture staging;
timestamps, validation and call timers behind flags; `vkDeviceWaitIdle` only
for dumps, serialize and swapchain recreation; dynamic rendering; pipelines
cached on disk.

## CPU: Direct3D 11 backend

1. **Done (2026-12-19): nothing waits for the GPU at a frame's start; DXGI's frame latency throttles instead (`WaitFrame` only for timestamps; `docs/less-threads.md`).**
   **`WaitQuery` can sleep 15 ms (checked).** High when GPU-bound (old GPUs),
   medium confidence. `gpu/d3d11/backend.cpp:963-968` yields for 1 ms, then
   loops on `Sleep(1)`. Only `frame_pacing/time_step.cpp:102` calls
   `timeBeginPeriod(1)`, and only without a high-resolution timer (before
   Windows 10 1803), so on Windows 10 and 11 each `Sleep(1)` can last about
   15.6 ms. Runs once a frame on the submit thread's `BeginFrame`. Fix: wait
   on a high-resolution waitable timer as `time_step.cpp` does, or yield.
   Check first whether SDL raises the timer resolution.
2. **Done (2026-12-20): b4 written only for shaders that read it (0 writes a frame in a race, ~390 before; `docs/less-gpu.md`, D3D11 5).**
   **The b4 vertex-info buffer is updated per draw and no scene shader reads
   it (checked).** Medium-high, high confidence.
   `backend.cpp:2592-2598`, `2675-2681`, `3059-3064`: `UpdateSubresource`
   whenever the base vertex or first instance changes, and own passes reset
   it. Only `generated_resolve_vert_hlsl.h` declares `register(b4)`. Fix: a
   flag at `CreateShader` when the HLSL declares `SPIRV_Cross_VertexInfo`;
   update and bind b4 only then. The log's "vertex info updates" count shows
   how often.
3. **Partly done (2026-12-20): the depth (RRRR) and RG16F views are plain views now, no copy; the red/blue copies are left, about 2 a frame (`docs/less-gpu.md`, D3D11 1 and 2). Per-layer generations not done.**
   **Swizzled copies are redrawn whole.** Medium-high while streaming, per
   frame for handed targets; medium confidence. `RefreshSwizzle`
   (`backend.cpp:2981-3023`) runs `BeginOwnPass`/`EndOwnPass` for every
   level and layer, and `generation` is per image (`backend.h:352`). One- and
   two-channel formats get non-identity swizzles (`native/textures.cpp:2347`)
   and layer arrays carry a swizzled view of the whole array
   (`native/layer_arrays.cpp:176`), so one layer uploaded redraws every layer
   and mip. Fix: generations per layer, one Begin/End per refresh, and a
   refresh count in `LogCounts`.
4. **Partly done (2026-12-19): the frame latency is always set (1 with vsync, else the frames in flight, 2). The submit thread still holds the frame's chunks until `EndFrame`.**
   **The submit thread holds the whole frame until `EndFrame`.** Low-medium
   (latency, not throughput). `gpu/d3d11/submit_thread.cpp:265-268,560`:
   `holding_` keeps every chunk back (the `kHandBytes` comment at `:56-58` is
   stale). With 2 frames in flight and DXGI's default latency of 3
   (`SetMaximumFrameLatency` only with vsync, `:694-703`), that's several
   frames of input latency. Fix: release chunks once the uploads are flushed;
   set the latency to 1 or 2 always.
5. **Every pipeline makes its own input layout** (`backend.cpp:1786-1794`),
   so pipelines sharing a vertex shader still trigger `IASetInputLayout`.
   Cache it on the shader object. Low-medium, medium confidence.
6. **`GetPipeline` hashes the 88-byte `PipelineDesc` per draw**
   (`backend.cpp:1749-1753`, from `native/scene_draws.cpp:919`). Remember the
   last desc and pipeline. Low-medium.
7. **Blocks are DEFAULT buffers updated with `UpdateSubresource`.**
   `CreateBlock` ignores `changes` (`:2134`); `UpdateBlock` zero-fills a
   scratch copy for short updates (`:2156-2169`). Blocks that change every
   frame could be DYNAMIC with `Map(WRITE_DISCARD)`. Low-medium.
8. **Dead hot-path code.** Nothing outside `gpu/` calls `BindResources`
   (with its per-draw `Map(NO_OVERWRITE)`, `:2038-2105`),
   `BindBlocksWithoutOffsets` / `--d3d11_sized_constant_blocks`
   (`:2201-2305`) or the stream buffer (`:1640-1708`), but
   `SubmitThread::WriteStream` still walks every chunk looking for stream
   uploads (`submit_thread.cpp:340-382`). Remove them, or skip the scan when
   there's no stream arena. Low.
9. **Partly done (2026-12-20): unchanged viewports and scissors skipped (~635 of 646 a frame), and `EndFrame` clears only the bars (`docs/less-gpu.md`, D3D11 6 and Targets 2).**
   Small: `SetViewport`/`SetScissor` call `RS*` even when equal
   (`:2405-2419`); `CopyImageLayer` does two `QueryInterface` and two
   `GetDesc` per call in release (`:2749-2773`); the rasterizer lookup uses
   `std::hash` per pipeline change (`:2518`); `EndFrame` clears the whole back
   buffer every frame (`:1091`), needed only when letterboxed.

Clean: shadow state filters every bind; state objects cached; no `Flush()`
on the hot path; no `thread_local`; no resources made per frame;
`ClearView` used; the texture-set table; the chunk handoff's locking; the
swap chains (`FLIP_DISCARD` with tearing on Windows 10, bitblt on Windows 7).

## CPU: renderer core and draw preparation

1. **Done (2026-12-20): frame meshes in a kept ring (`docs/less-gpu.md`, Draws 5). D3D11 still copies from the staging ring with `UpdateSubresource`; a DYNAMIC no-overwrite ring would need backend work.**
   **Frame meshes and mesh updates: two new GPU buffers per packet and four
   copies of every byte (checked).** High, high confidence on the mechanism.
   `native/scene_draws.cpp:315-358,436-455` (`BeginPacket`) creates a
   device-local frame-mesh buffer and a host-visible staging buffer per
   packet (in Vulkan each is `vkCreateBuffer` + `vkAllocateMemory`, plus
   `vkMapMemory`; `gpu/vulkan/backend.cpp:1121-1156`), freed frames later.
   The bytes go game buffer → `Packet::bytes` (`draws/draws.cpp:159-163`,
   `PutBytes` zero-fills on resize, then copies) → a new zero-filled
   `Piece::bytes` vector (`scene_draws.cpp:301,306,338,427`) → mapped staging
   → a GPU copy. The per-packet `made`, `narrowed` and `updates` maps
   (`updates` hashes pointers with `std::hash`) are rebuilt. The interface
   already has `Backend::SetStreamRegion` (`gpu/backend.h:57-62`; a dynamic
   buffer in D3D11), unused since the shader rework. Fix: a persistent
   host-visible ring per frame in flight, filled straight from the packet and
   drawn from directly, registered with `SetStreamRegion`; the same ring for
   mesh updates.
2. **Car part blocks are 2 KB with 128 bytes used (checked).** Medium, high
   confidence on the sizes. `draws/cars/cars.cpp:1231-1232,1272` build a
   `std::array<Vec4, object::kSlots>` (128 slots) and fill 8. Per car list
   (group 0, group 1, depth) that's a `Hash64` and a `memcmp` over 2 KB in
   `Pool::Take` (`:772`), and on a miss (every tick for a moving car) 2 KB
   assigned, updated and uploaded. The scene block (69 slots, 1104 B) is
   copied into each `Pending` (`:766`) and hashed again at `HandOver`
   (`:1336`), though it's the same for every part in a packet. Fix: size the
   part block to its used slots (check that part shaders read only slots
   0-7), and make the scene block once per packet.
3. **Per-shape allocations and ~700-byte `Draw` copies (checked).** Medium,
   high confidence. `scenery_lists/model_draws.cpp:1496,1801`: `std::vector
   <draws::Draw> ours[2]` is a new local per visible shape per pass. Each
   `Draw` (12 `Texture`s of 40 B, `draws/draws.h:123`) is copied out of
   `Make`'s `std::optional`, into `out` (`:1384`, `:1712`) and into the list
   (`draws/draws.cpp:235`, `course_draws.cpp:339`). `Packet::Clear`
   (`draws/draws.h:233-243`) calls `lists.clear()` and `chunks.clear()`,
   freeing every list's `draws` and `ops` vectors, so about 1000 allocations
   and frees a packet; `PassOp` is 84 B. Fix: reused scratch for `ours` (game
   thread only), keep `List` objects across packets (clear without freeing,
   or one flat array with ranges), construct draws in place, textures as a
   count plus a span into a per-packet pool.
4. **`scenery_batches::CopyOf`: a mutex, two hash lookups and a `shared_ptr`
   copy, twice per shape (checked).** Low-medium, high confidence.
   `scenery_lists/batches.cpp:509-527`, called from `GatherShapeDraws`
   (`model_draws.cpp:1215`) for groups 0 and 1; a miss goes to `OwnCopyOf`
   with a second mutex and map. The maps use `std::hash` on addresses. Fix:
   look up once per shape, `base::IntHash`, cache per model (plans change
   only at load and release).
5. **The world × view-projection product up to three times per shape.**
   Medium, high confidence. `ShapeVisible` (`model_draws.cpp:~497`, through
   byte-swapped stack bytes), `LooseViewOf` (`:1172-1174`) and the depth key
   (`:1520`, `:1814`). `IsIdentity(world)` scans 16 words per shape
   (`:1447`), and in course passes the world is nearly always identity. Fix:
   one product per shape, or a per-frame cache keyed by (world,
   view-projection). Keep the product `ShapeVisible` stores if anything reads
   it.
6. **Course draws are rebuilt from guest records every tick, every pass.**
   Medium, medium confidence; probably the largest game-thread draw cost.
   `GatherShapeDraws` (`model_draws.cpp:1241-1386`): guest reads,
   `XprTexture` calls and `course_draws::Make` per material; a linear search
   over `joined->segments` per joined material (`:1407`); `CheckGroups` walks
   every member's `MaterialColor` (`:1048`). Fix: cache each group's finished
   `Draw` by (group, pass blocks) with a cheap revalidation; map segments by
   first record.
7. **Model words read again per shape.** Low-medium. `IsShapeVisible` reads
   the model's +40 through `ObjectWordAt` (`:630`, a `DescribeHandle` lookup
   for part models), `ShapeAt` reads it again (`:641`), and
   `models::MaterialCount` runs twice per group (`:1820`). `ObjectWordsAt`
   uses a `thread_local` table (`t_range_words`, `:321`); a plain static if
   it's game-thread only.
8. **Lights and object values recomputed per part draw.** Low-medium.
   `SceneLightsValues` (252 floats: guest loads and normalizes; defined at
   `model_draws.cpp:2275`) and `ObjectValues` per part
   (`car_draw/car_draw.cpp:204-205`, `model_draws.cpp:1752-1753`). Cache per
   packet.
9. **Partly done (2026-12-20): skinned shapes converted once a frame per distinct result and shared by the passes, their indices in a kept mesh (`docs/less-gpu.md`, Draws 5). The repeated lookups and per-call vectors are left.**
   **Skinned car parts.** Low-medium, medium confidence. Each part is
   converted again into a `FrameMesh` per draw (`cars.cpp:1115-1126`), and a
   part can be drawn by both `RecordPartGroup` and `RecordPartDepth` (cache
   per packet if both see the same morph output). Per part, `PartShapeInfo`
   and `g_part_meshes` are looked up three times and `ShaderHash` twice per
   material (`:1207-1208,1251-1252,1287-1288`); a `std::vector
   <PartMaterialDraw>` is copied per group (`car_draw.cpp:195`,
   `model_draws.cpp:1743`); `RecordPartGroup` allocates a
   `std::vector<OurDraw>` per call (`cars.cpp:1239,1274`).
10. **Hash maps per draw on the render thread.** Low-medium (medium on
    Windows and compat). `native/scene_draws.h:142-152`: `blocks_` (up to 4
    finds per draw, `scene_draws.cpp:924`), `meshes_` then `frame_meshes_`
    in `FindMesh`, the program maps; `GetProgram` runs twice a draw
    (`PrepareList`, `DrawList`). The keys are sequential ids, hashed with
    `std::hash` (FNV-1a on MSVC). `frame_meshes_` is cleared and refilled
    each packet, a node per mesh. Fix: vectors indexed by id, and the
    program and mesh cached per draw in `PrepareList`.
11. **`LayerArrays::View` walks every layer of every array every frame.**
    Medium, high confidence on the loop. `native/layer_arrays.cpp:394-418`
    (second lookup at `native/textures.cpp:2121`): `TextureLayers_Class`
    returns true even when nothing changed, so each used layer does
    `TextureFetchWords` (6 byte-swapped loads), a `GetView` that misses the
    stage's last answer, and a `std::map<TextureKey, Texture>::find`:
    hundreds to over a thousand lookups a frame. Fix: skip the walk when the
    class generation and `memory_generation_` are unchanged and no split
    load is pending.
12. **A byte swap on every texture binding of every draw.** Low.
    `render/state.cpp:283-290` (`TextureFetchWords`: copies a `Stage` and
    calls `guest::LoadWords(texture+28, 6)`), from `scene_draws.cpp:608,618`.
    Keep host-order fetch words per texture object.
13. **The sampler fast path misses often.** Low. `native/textures.cpp:2828-2833`:
    `GetSampler`'s last answer is keyed by slot address, so a different
    texture falls through to `GetLayout`, `QualitySkipOf` and `SamplerFor`.
    Store the sampler with the view answer in the binding table.
14. **Sprites: one list and one chunk per sprite** (`draws/sprites/sprites.cpp:90-96`),
    two allocations each. Low unless many particles; pooled lists (item 3)
    fix it.
15. Small: `image_views` (`native/textures.cpp:1087`) hashes pointers with
    `std::hash`; `TakeGenerationEvents` (`:2005`) has no caller, so
    over-eager invalidation can't be ruled out (`GetResolveDestination`
    bumps `memory_generation_` on scale switches, `:2593`); `MarkWritten`
    and `Holds` scan from `start - longest_range` (`:2036`); tiled uploads
    gather then swap (one extra copy in L1); `shadows.cpp:481` allocates a
    `std::vector<Run>` per depth call and `:536` counts `g_counts.keys` in an
    `unordered_map` even with logging off.

Clean: texture uploads (`SwapEndianCopy`, `Expand4444To8888`, SIMD on all
builds, write-only into persistent staging); the staging budget and split
loads; the binding table; `BlockArena`; pipeline last-key and texture-set
reuse; `GetTarget`'s cache; `buffers.cpp`'s write recording; `refcount.cpp`;
course material and shadow blocks sent only on change; UI swaps (SIMD, on
guest data); packets pooled.

## CPU: main-thread game logic

Mostly tuned already (host-order structs, cached handles, SIMD culling).
Nothing high-impact in the game-state code.

1. **`CollectAreas` and `CollectModels` read file bytes with swaps and take
   four square roots per model, per view, per frame.** Low-medium, medium
   confidence. `course_scenery/collect.cpp:170-196,226-264` (`LfsAt`, `Lfs`
   on 360-order corners), against the swap-once rule. `CornerDistance` takes
   a square root for each of four corners before the `far_plus` rejection;
   one square root of the minimum sum gives the same result (check NaNs:
   `!(d > nearest)` picks a NaN). The values feed scenery list distances;
   keep them bit for bit unless the digest is known not to see them.
2. **Contact bookkeeping allocates per racer per step (`--delta_time`).**
   Low. `track_collision/track_world.cpp:151` builds two new
   `std::vector<ContactWords>` per racer in contact; `g_tick_contacts`
   (`:121`) uses `std::hash` on addresses. Reuse scratch, `IntHash`.
3. **`SwapSolveBoxes` is O(objects × boxes)** (`car_physics/collision_world.cpp:1417-1434`),
   twice per solve with delta time. Walk the two lists together. Low.
4. Small: `DeltaStepStates()` (`car_physics/step_scale.h:100`) is a
   pointer-keyed `unordered_map` hit a few times per car per step;
   `ShaderObjectHash` (`model_draws.cpp:1100`); `CurveSample`
   (`model_animation/model_animation.cpp:294`) searches keys linearly (the
   original's behavior, fine for short curves).

Clean: `race_update`, `race_overlays/updates.cpp`, `matrix_math`,
`interpolation`, `morph_jobs`, `scene_models`, the race HUD, `ai_drivers`,
`track_zones`, `vehicle`. Hot-path logging is gated. Not read in depth:
`cameras`, `track_route`, `collision/impacts.cpp`.

## CPU: core runtime and lifted code

The lifted code's own patterns (dead register saves and restores, stack
accesses through the slow translation path, float-mode switches) were
dropped: a profile of an uncapped attract race (2026-12-19, every thread)
put the lifted functions at 0.09% of the CPU time. The race's hot paths
are hand ports.

1. **Dropped (2026-12-19): not on the hot paths.** In the race profile `memory::Free` was 0.00% and `Alloc`, `Realloc` and `Take` had no samples; the game allocates at loading and in menus.
   **The game heap: first fit under one global mutex.** Medium-high, medium
   confidence. `memory/heap.cpp:101-121` (`Take`), `:234-252` (`Alloc`):
   every guest allocation walks a `std::map` of free ranges from the start
   (small holes pile up at the front), erases and re-adds map nodes, and
   inserts into a `blocks` `unordered_map`, all host mallocs. Fix:
   size-class free lists (16-256 B) in front, the block size in a header or
   flat table. Profile the allocation rate first.
2. **Done (2026-12-19): compiled out of release builds.**
   **`ITC_NATIVE_RUNNING` reads a `thread_local` on every call (checked).**
   Low-medium (Windows). `base/log.h:91-100` reads
   `base::log_detail::in_harness` at 12,479 sites, the top of every lifted
   function and hand port. Fix: one static flag without the harness split,
   or compile it out of release builds.
3. **Redundant `StackBytes` `thread_local` reads.** Low-medium.
   `guest::Pointer` (`guest.h:162`, ~2,034 `lvx`/`stvx` sites) and
   `PlainRangeOther` (`memory/mapping.cpp:158`) call `StackBytes` before
   `BlobBytes`, which already covers stacks (`HandleBytes`, `guest.h:117-125`,
   dropped it for that reason). Remove them.
4. **Skipped for now (2026-12-19): it spins only while a frame waits for the cap, time that's idle anyway (power, not frame rate), and CPU-bound PCs rarely wait.**
   **The Windows frame cap spins 1-2 ms (checked).** Medium on Windows.
   `frame_pacing/time_step.cpp:236-262`: at 144 fps, 1 ms of a 6.9 ms frame
   is ~14% of the main thread's core (2 ms on the Windows 7 path; the compat
   build calls `SwitchToThread` instead of spinning). Linux uses
   `sleep_until`. Fix: spin 0.25-0.5 ms, or measure the timer's overshoot
   and adapt.
5. **`KeDelayExecutionThread` timer granularity on Windows 10+.** Low, low
   confidence. `threads/events.cpp:382-389`: the game's short sleeps may
   round to 15.6 ms (same `timeBeginPeriod` gap as D3D11 1). Depends on who
   calls it (lifted `sub_82296F48`, probably `SleepEx`).
6. **`NoteRaw` probes a hash table on every raw handle access, logging
   off.** Low. `memory/host_copy.cpp:452-477`, from `RawObject` and
   `RangeObject`: a 128 KB atomic table until 4,096 sites are seen. Gate it
   on `LogEnabled(kWarn)`.
7. **Compat only: `vperm` falls to simde's scalar `pshufb`.** Low-medium.
   `lifted/vector_helpers.h:136-141`, 134 sites: two
   `simde_mm_shuffle_epi8` calls whose masks aren't `VectorMaskL` rows, plus
   simde's `blendv_epi8` fallback. `simde_mm_dp_ps` (225 sites) also falls
   back. Fix: a dedicated SSE2 `vperm`, if those functions are hot.
8. **`volatile` on heap-path loads and stores** (`guest.h:227-342`) blocks
   merging of ~55k lifted accesses. Low; dropping it risks hoisting loads
   out of polling loops, so only with `lift.py` marking those sites.

Clean: the dispatch table (open addressing, multiply-shift hash;
`TryDirect` is a switch); import calls resolved once; logging checks the
level before formatting; the memcpy and memset stand-ins; spin locks;
critical sections; compat byte swaps; the heap's `std::hash<uint32_t>` maps
(FNV-1a on MSVC, so no bucket pile-up).

## CPU: threads, audio, input, movies, files

Threads: the SDL UI thread, native audio (~188 mixes a second), SDL's audio
device thread, XAudio's master and worker threads (not made by default since 2026-12-19: XAudio mixes on the native audio thread, `docs/less-threads.md` item 2), tiling workers (30 ms
timeout; removed 2026-12-19 with the graphics library's device), the movie
decoder (movies only) and the archive loader.

1. **Done (2026-12-19): each wait sleeps on its own condition variable.**
   A waiter record on the waiting thread's stack (its condition variable,
   its objects) sits in a list while it sleeps; a set or release wakes only
   the waiters whose objects include that object, and the objects are an
   inline array of 64 (the 360's limit). As surveyed:
   **One condition variable for every kernel event, woken with
   `notify_all` (checked).** Medium on the CPU-bound low-end PC, low here.
   `threads/events.cpp:55-60,158,182-184` (KeSetEvent), `232`
   (KeReleaseSemaphore), `310` (NtSetEvent): each set wakes every thread
   blocked in `Wait` (XAudio's threads, the tiling workers, the main or
   render thread on the frame driver's tick events through
   `renderer_hooks.cpp:146-160` and `events.cpp:347`). About 3 sets per mix
   × 188 a second plus 2 a frame, each waking 5-8 threads: thousands of
   needless wakes a second on one mutex. Each wait also allocates a
   `std::vector<Object>` (`events.cpp:250,258,363`). Fix: a waiter record
   per wait listing its objects; wake only an object's waiters, only when
   its state changed; a small inline array.
2. **Partly done (2026-12-19): a sound's start decodes 80 ms, then 20 ms a voice update builds up the second ahead (`audio/xma_object.cpp`). The decoder is still made per sound, not kept and flushed.**
   **Starting an XMA sound builds an FFmpeg decoder and decodes a full
   second at once.** Medium (hitches when music starts), medium confidence.
   `hooks/xma.cpp:36` (`kDecodeAheadSeconds = 1`), `97-104`;
   `audio/xma_stream.cpp:59-93`. A queued second sound starts from `Advance`
   inside Unlock (`xma.cpp:392-400`) on the audio threads, against a 42 ms
   queue. Fix: decode 100-200 ms up front and let `DecodeAhead` fill the
   rest; keep the decoder and reset it with `avcodec_flush_buffers`.
3. **Done (2026-12-19): the pads are updated in `Gamepads_Read`.**
   **SDL polls every 1 ms while a gamepad is open.** Low-medium, worst on
   weak CPUs. `SDL_WaitEvent` (`app/main.cpp:185`) wakes ~1000 times a
   second to update joysticks (`thirdparty/SDL/src/events/SDL_events.c:60,1563`);
   `SDL_HINT_AUTO_UPDATE_JOYSTICKS` isn't set. Fix: set it to `"0"` and call
   `SDL_UpdateGamepads()` in the pump `Gamepads_Read` already queues
   (`input/gamepads.cpp:189-195`).
4. **Movie audio in a `std::deque<float>`.** Low-medium, movies only.
   `movies/player.cpp:122,241-244,384-388`: pushed one sample at a time and
   erased from the front; MSVC's deque holds 4 floats a block, so ~24,000
   block allocations a second on Windows. Fix: a preallocated ring, copied
   in bulk.
5. **Done (2026-12-19): the mix buffers in the host's byte order (`docs/audio.md`).**
   **XAudio's mix buffers are big-endian.** Low-medium on compat.
   `xaudio/kernels_native.cpp:62-78`, `audio/output_mix.cpp:16-20`,
   `AddSums` in `objects.cpp` swap in and out every pass. A structural job
   (host-order mix buffers).
6. **`thread_local`s on XAudio's paths.** Low. `xaudio/voices.cpp:292,297`
   (`StackFloor`, `LastCallR3`, every adapter entry and spin-lock take),
   `threads/critical_sections.cpp:71,111`. Pass them through `Thread` or the
   adapter's context.
7. **`game_data::Read` seeks before every read** (`game_data/game_data.cpp:212`),
   throwing away stdio's buffer. Low, mostly the loader thread. Skip the
   seek when the position hasn't changed, or read at an offset.
8. **Still open; the code moved to `audio/xma_object.cpp` (`Find`) when XmaVoice went native.**
   **Every `XmaObject` call takes a global mutex, a hash lookup and a
   `shared_ptr` copy** (`hooks/xma.cpp:66-70`), several times per voice per
   mix. Low. Store the object pointer behind the handle.
9. The output conversion (`audio/output_mix.cpp:28-55`) is scalar with a
   branch per sample: ~290,000 samples a second, negligible.

Clean: input (state copied under a mutex, devices enumerated only on
hot-plug); `native_audio`'s pacing and frame pool; the XAudio barrier and
spin lock; `file_layer/`, `data_load/`, `load_poll/` (load time only);
`sound_cues/`, `car_sounds/`, `race_sounds/`, `xact/`; the archive loader.

## CPU: sprites

Found in a profile of an uncapped attract race (2026-12-19, every thread,
12 s), not by the survey.

1. **Done (2026-12-19): the corners' w stores left out** (nothing reads a corner's w; counted with a `--log_sprite_counts` counter, since removed: ~20,000 list resets a second, at most 19 of a list's 500 sprites used).
   **`sprites::ResetSprites` resets all 2,000 corners of a sprite list on
   every reset.** 2.5% of the process's CPU time, the third symbol in the
   profile. It's the game's `SpriteList::Reset` (`sub_821298C0`,
   `sprites/sprites.cpp:32`): the identity matrix, three fields, then w =
   1.0 stored into every one of the list's `kListCorners` (2,000) corners,
   2,000 scattered stores over 32 KB. `ParticlesB::Record`
   (`race_overlays/race_overlays.cpp`, around line 4074) builds a list on
   its stack and resets it whole on every call, probably per particle
   system per pass per frame; the child overlays' resets
   (`race_overlays/updates.cpp:647,652`) do the same. A list probably uses
   few of its corners. The original does the same (cheap on the 360).
   Next: count the calls per frame by caller and the corners each list
   fills (a counter, an attract race), and read the corners' writers in
   `generated/`. If every writer stores all four words, the w stores are
   dead and can go (the reset becomes the matrix and three fields); if some
   rely on w = 1.0, reset only the corners that get used.
2. **Done (2026-12-19): the billboards are instanced** (an instance per light, the quads and culling in `billboard.vert`; `docs/draws.md`). Before that the agents found the work repeated per light group (about 420 a frame) and each vertex copied four times. A profile after instancing found the per-group overhead left (about 2% for the billboards), so the camera values, the stored view-projection and their blocks are now worked out once a camera pass, and each light file's lights are a GPU mesh made at its parse (no per-frame copy).
   **`sprites::BuildBillboardVertices`, 1.3%.** The course lights' billboard
   quads, built per light per frame (`sprites/billboards.cpp:467`, from
   `sprites/billboard_record.cpp:137`). It has a SIMD fast path and its work
   is per light, so it looks like real work, not waste. Low priority.

   **Where it stands (profile of 2026-12-19, after the changes above).**
   Sprites and billboards together went from 5.0% of the process to 2.0%
   (`ResetSprites` 2.5% to 0.03%). The billboards are about 1.6%, spread
   over `AddBillboards` 0.54%, `RecordBillboards` 0.50%, `DrawLightGroups`
   0.31%, `DrawBillboards` 0.15% and the guest-call wrappers about 0.1%;
   the block lookups (0.04%) and the light meshes' lookup
   (`FlushLightFiles`, 0.02%) are no longer a cost. What's left is the
   cost of about 420 draws a frame: each group builds a draw record, opens
   a list, makes its marker chunk and calls the render queue twice
   (`scene_of` and the queue's `vtable_call`, which lands in
   `draws::DrawOrder::Add` since the draw order work). Stopped here; the larger
   symbols at the top of the profile come first.

   **Later, maybe: merging the groups.** Shared by every group in a camera
   pass: the transform and camera blocks, the program and its 6 vertices,
   most of the render state (cull off, depth test greater or equal, no
   depth writes, the ops, the sampler's filters and address mode), the
   render queue's layer (`Pass(set).layer()`, every chunk at depth 0.0, so
   their order in the queue is the order they're handed in), and the light
   mesh (the groups of one light file share it). Per group: the lights'
   range (`first_instance`, count), the material's texture (it can be
   animated: the flashing), and the alpha and blend modes (the blend
   state, the alpha test's material block, and alpha mode 1024's depth
   bias). So groups with the same texture and modes, in the same set and
   light file, are next to each other in the queue at the same layer and
   could be one draw with a longer instance range.
   - Merging per frame would cost the CPU what it saves (comparing about
     420 groups a frame). Do it once, at the light file's parse: an area's
     groups are always drawn together (`Scenery::DrawArea` per visible
     area), so work out per area which groups merge, and lay their lights
     out next to each other in the file's mesh (or keep a small table of
     ranges).
   - Catches: two groups merge only if their textures always show the same
     frame (the same animation, or none); a merge changes the order the
     lights are drawn in, which matters for the alpha-blended ones; and it
     adds a structure beside the game's groups.
   - A smaller step without merging: build the parts of the draw record
     the pass shares once a pass and fill only the texture, lights' range
     and blend fields per group. That trims `AddBillboards`, not the list,
     the chunk and the two queue calls a group.
