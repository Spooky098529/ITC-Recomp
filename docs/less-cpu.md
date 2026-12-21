# Less CPU: an inefficiency survey

A read-only survey of the hot paths and the graphics code (2026-12-19), done
by eight agents, one per area. Nothing was changed, built or measured: every
impact rating is an estimate from reading the code. Items marked **(checked)**
were confirmed in the code after the survey; the rest are the agents' reports
and need checking before work starts. Paths are relative to
`itc_recomp/src/`. Order the work by profiles (`docs/performance.md`, "How to
measure"), not by this list alone.

Rules that bound the fixes: game-state math stays bit for bit (rendering math
may change rounding). The GPU items (shaders, the Vulkan backend's GPU side)
are in `docs/less-gpu.md`.

## Best first steps

Small, local fixes with a likely payoff:

- D3D11's `WaitQuery` sleeping 15 ms on Windows 10 and 11 (D3D11 1; done).
- D3D11's per-draw vertex-info update nobody reads (D3D11 2; done).
- SDL's 1 ms gamepad polling (Threads 3; done).
- `ITC_NATIVE_RUNNING`'s `thread_local` read (Runtime 2; done).

Larger structural wins:

- A persistent ring for frame meshes and staging (Renderer CPU 1; done).
- Events woken per object instead of `notify_all` (Threads 1; done).

## GPU

This survey's GPU items moved to `docs/less-gpu.md` (2026-12-20). Where each
went, for references to the old numbers: GPU 1, 2, 3 and 4 are its Shaders 1,
2, 3 and 5; GPU 5, 7, 8, 9, 10, 11 and 12 are Shaders 9 to 15 (GPU 10's
per-vertex part index is Shaders 8); GPU 6 is Targets 3; Vulkan 1, 2, 3, 4, 8
and 11 are its Vulkan 1 to 6.

## CPU: Vulkan backend

The Vulkan backend's GPU-side items (barriers, clears, the upload barrier,
resolves, the end-of-frame copies, the block arena's memory) are in
`docs/less-gpu.md`, "Vulkan backend", since 2026-12-20; their old numbers here
were 1-4, 8 and 11. The items left, 5, 6, 7, 9, 10 and 12, are numbered 1 to 6
below.

1. **Redundant binds on every draw.** CPU low-medium, high confidence.
   `native/scene_draws.cpp:956-973` to `backend.cpp:1646,1724-1755`: each
   draw binds the pipeline, all 4 descriptor sets (the empty set 0 and
   unchanged texture sets included), the vertex and index buffers. The Vulkan
   backend tracks no bound state (D3D11 does). Frame meshes share one buffer
   with per-mesh offsets, so binds always differ; using `base_vertex` and
   `first_index` would make them repeat. `--log_bind_repeats` measures it.

2. **Destroying any view or image throws away every frame's texture sets.**
   CPU low-medium, medium confidence. `backend.cpp:1105,1920,1924-1938`
   (`sets_stale`). With streaming and the less-VRAM trims, each retirement
   means the ~375 sets a frame are allocated and written again. Fix: key the
   sets by a never-reused view serial, or batch destroys once a frame.

3. **Every mesh and image has its own `vkAllocateMemory`.**
   `backend.cpp:1002,1139`. Slow on Windows, and it counts against
   `maxMemoryAllocationCount` (4096 on some drivers). Fix: suballocate from
   large blocks.

4. **Texture uploads: 2 barriers each and a `std::vector` per call.**
   `backend.cpp:1199-1232`. Low, only while streaming. Batch a frame's
   transitions.

5. **The pipeline disk cache is saved on the render thread.**
   `backend.cpp:699,901-936`: `vkGetPipelineCacheData` and a synchronous
   file write every 10 s while pipelines are being made. Hitches on a first
   play; move it to a thread or to loading screens.

6. Minor: `DrawResolve` and `DrawMovie` allocate and write a set per call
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
2. **Done (2026-12-20): the object block is sent as part 0's 8 slots (128 B; every vertex carries part 0), the pool checks its last take before hashing and keeps a flat table, and the scene block is made once per distinct lights and key at the hand-over (`docs/draws.md`, Cars).**
   **Car part blocks are 2 KB with 128 bytes used (checked).** Medium, high
   confidence on the sizes. `draws/cars/cars.cpp:1231-1232,1272` build a
   `std::array<Vec4, object::kSlots>` (128 slots) and fill 8. Per car list
   (group 0, group 1, depth) that's a `Hash64` and a `memcmp` over 2 KB in
   `Pool::Take` (`:772`), and on a miss (every tick for a moving car) 2 KB
   assigned, updated and uploaded. The scene block (69 slots, 1104 B) is
   copied into each `Pending` (`:766`) and hashed again at `HandOver`
   (`:1336`), though it's the same for every part in a packet. Fix: size the
   part block to its used slots (check that part shaders read only slots
   0-7), and make the scene block once per packet.
3. **Partly done (2026-12-20): a packet keeps its lists' and chunks' vectors across frames (`Packet::spare_lists`, `spare_chunks`), the cars build their draws in place (`draws::AddDraw`), and so does the course: `course_draws::Make` fills a `Draw` it's given, `SceneryDrawShape` and `ModelDrawShapeGroups` gather into kept vectors (`ScratchDraws`; a nested call gets its own) and `RecordList` adds a list with one `draws::AddDraws`. Textures as a span into a pool are left.**
   **Per-shape allocations and ~700-byte `Draw` copies (checked).** Medium,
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
4. **Done (2026-12-20): one lookup a shape (`CopyLookup`, by its first group with materials), and `Find` and `CopyOf` keep their answers on the main thread without the lock, dropped when a model is built or released (`g_generation`); `Find` still checks the model's words every call.**
   **`scenery_batches::CopyOf`: a mutex, two hash lookups and a `shared_ptr`
   copy, twice per shape (checked).** Low-medium, high confidence.
   `scenery_lists/batches.cpp:509-527`, called from `GatherShapeDraws`
   (`model_draws.cpp:1215`) for groups 0 and 1; a miss goes to `OwnCopyOf`
   with a second mutex and map. The maps use `std::hash` on addresses. Fix:
   look up once per shape, `base::IntHash`, cache per model (plans change
   only at load and release).
5. **Done (2026-12-20): `MatricesFor` keeps the last world and view-projection by their words with their product, its visibility columns and identity test, so a course pass makes one product (`SceneryDrawShape`, `ModelDrawShape`, `ModelDrawShapeGroups`; checked against the old `IsShapeVisible` for a race: the same answers and product words). Nothing read the product `ShapeVisible` stored in the caller's frame (dead stack below `RecordShape`'s frame), so `ShapeVisibleWith` doesn't store it. `DrawShapeDepth` (shadows) and `IsShapeVisible`'s other callers keep `ShapeVisible`.**
   **Done (2026-12-20): `CornersVisible` (the corners' divide and counts) four corners at a time: each batch transposed, the dot products as lane-by-lane products and sums in dpps' order, the divide, scales and comparisons as float `divps`, `mulps` and compare masks (the same bits as the double steps rounded to float), and the answer whether any of the six masks covers all eight corners (no counts); the constants read once. The flush-to-zero window's inputs and outputs are pinned (`PinInMode`): unpinned, clang moved the products out of it. Checked against the old code on 200 million random inputs (denormals, zeros, infinities, NaNs, each rounding mode) and on every call of attract races on Linux and compat: 0 mismatches; digest and frame unchanged. Compat main thread: 3.3% to 1.9%.**
   **The world × view-projection product up to three times per shape.**
   Medium, high confidence. `ShapeVisible` (`model_draws.cpp:~497`, through
   byte-swapped stack bytes), `LooseViewOf` (`:1172-1174`) and the depth key
   (`:1520`, `:1814`). `IsIdentity(world)` scans 16 words per shape
   (`:1447`), and in course passes the world is nearly always identity. Fix:
   one product per shape, or a per-frame cache keyed by (world,
   view-projection). Keep the product `ShapeVisible` stores if anything reads
   it.
6. **Done (2026-12-21): each course shape's draws made once and kept (`KeptShape`, `docs/draws.md`, Kept draws); per pass only the pass's blocks, the animated textures (current frame through the provider's host copy), lone materials' float4 entries (scrolled offsets, third floats) and `CheckGroups` for segments whose members scroll are patched, the material blocks sent when their bytes differ. That list was measured: every input of every course draw logged against its first draw over attract races on three courses; nothing else changed between model loads. Kept draws are dropped whenever a model is built or released (about every 2 s as areas stream; a provider's answers change then), so about 98% of course shapes are drawn from kept draws. `--course_kept_draws_check` compares each with the old way (0 mismatches over five races); digest and frame match. Course on compat (cycles:u, main thread, same exe with `--course_kept_draws=false` before): 15.9% to 8.6% (the gather lambda, `Make`, `SceneryDrawShape`, `CheckGroups`, `MaterialColor` and the lone blocks' lookup, 9.2%, became `PatchKept` and `SendMaterial`, 1.1%). `ObjectWordsAt`, `RangeWordsDirect` (car parts' words) and `FindAnimationByTexture` (course_scenery) weren't part of the rebuild and are unchanged.**
   Tried and dropped first (2026-12-20): a cache of each shape group's finished draws, checked by walking everything they were made from (every record's 396 bytes, the float4 entries, shaders, blend words, textures through the provider, the material blocks' versions; 0 mismatches in 10 million checks), took the course from 21.5% to 18.2% of the main thread on compat: the check cost nearly what the rebuild did. Reverted (984d7c9a, reverted by e3ea30d0). A cache would need the game's changes to be signaled, not found by comparing.
   **Course draws are rebuilt from guest records every tick, every pass.**
   Medium, medium confidence; probably the largest game-thread draw cost.
   `GatherShapeDraws` (`model_draws.cpp:1241-1386`): guest reads,
   `XprTexture` calls and `course_draws::Make` per material; a linear search
   over `joined->segments` per joined material (`:1407`); `CheckGroups` walks
   every member's `MaterialColor` (`:1048`). Fix: cache each group's finished
   `Draw` by (group, pass blocks) with a cheap revalidation; map segments by
   first record.
7. **Done for the course (2026-12-20): `SceneryDrawShape` reads the model's +28 and +40 once (`SceneryModelWords`), the Model paths once through `ModelWords`, and the material counts once a shape (`CountIn`). `t_range_words` is still `thread_local` (only the car parts reach it now; not checked to be game-thread only).**
   **Model words read again per shape.** Low-medium. `IsShapeVisible` reads
   the model's +40 through `ObjectWordAt` (`:630`, a `DescribeHandle` lookup
   for part models), `ShapeAt` reads it again (`:641`), and
   `models::MaterialCount` runs twice per group (`:1820`). `ObjectWordsAt`
   uses a `thread_local` table (`t_range_words`, `:321`); a plain static if
   it's game-thread only.
8. **Done for the lights (2026-12-20): `SceneLightsValuesCached` computes them again only when the guest bytes they're read from change, and the cars share one scene block per distinct lights and key. `ObjectValues` is per part by nature (world times view-projection) and left.**
   **Lights and object values recomputed per part draw.** Low-medium.
   `SceneLightsValues` (252 floats: guest loads and normalizes; defined at
   `model_draws.cpp:2275`) and `ObjectValues` per part
   (`car_draw/car_draw.cpp:204-205`, `model_draws.cpp:1752-1753`). Cache per
   packet.
9. **Done (2026-12-20): skinned shapes converted once a frame per distinct result and shared by the passes, their indices in a kept mesh (`docs/less-gpu.md`, Draws 5). Each material keeps its program (no `ShaderHash` on the Record calls), `PartReady`'s mesh goes to the Record calls, a shape not skinned is checked once a packet, both groups' shape info is read at once, the material counts once, and the materials and our draws go in kept vectors (`PartGroup` holds a span). The depth pre-pass still reads group 0's material state again.**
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
11. **Done (2026-12-21): an array is walked only when its class's generation or the texture cache's memory generation has moved, or a texture of it wasn't loaded yet (`docs/textures.md`, The layer arrays' copies).** About 95% of walks left out in a race that streams areas; the same copies, moves and growths as before, the same frame. Render thread, Linux: `GetImage`, `GetView`, `TextureFetchWords`, `LoadWords` and `View` 13.1-13.3% to 10.2% (two profiles before, one after); the cycles a frame didn't show it (2.95 and 2.87 before, 2.89 after: runs vary by more). `GetView`'s remaining 7.8% is the draws' own calls (items 12 and 13).
    **`LayerArrays::View` walks every layer of every array every frame.**
    Medium, high confidence on the loop. `native/layer_arrays.cpp:394-418`
    (second lookup at `native/textures.cpp:2121`): `TextureLayers_Class`
    returns true even when nothing changed, so each used layer does
    `TextureFetchWords` (6 byte-swapped loads), a `GetView` that misses the
    stage's last answer, and a `std::map<TextureKey, Texture>::find`:
    hundreds to over a thousand lookups a frame. Fix: skip the walk when the
    class generation and `memory_generation_` are unchanged and no split
    load is pending.
12. **Partly done (2026-12-21): `TextureFetchWords` stores its last two words as one 8-byte store.** `GetView` was 7.9% of the render thread (Linux, attract race), 73% of it on one instruction: the 8-byte load of words 4 and 5 for its key, just stored as two 4-byte words, which can't be forwarded to one load. After: `GetView` 2.6%; with the functions around it (`DrawList`, `PrepareList`, `GetSampler`, `MakeTextureSet`, `LoadWords`, `TextureFetchWords`) 19.8% to 16.0%. The cycles a frame didn't show it (2.86 before, 2.88 after, one run each). Prefetching the texture objects a few draws ahead was dropped untried (2026-12-21): too little left to win. `perf annotate` shows the wrong code for functions in `.ltext`: take `perf script -F ip,sym,symoff`'s offsets and `objdump`.
    **A byte swap on every texture binding of every draw.** Low.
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
16. **Done (2026-12-20): `course_meshes::Flush` took its mutex once per course draw (about 400 lock pairs a frame; 2.6% of the compat main thread in Wine's SRW lock).** It's now an atomic test inline in the header, the lock only when something is queued. `Queue` runs once per shape copy as a course loads (the loader thread) or when `OwnCopyOf` makes a copy, never per frame: scroll rewrites already update the mesh in place (`WriteLayers`). An earlier profile blamed 2.3% on `vector<Pending>::push_back` and 2.6% on `av_des_crypt_mac`; both were names from another build's map (`av_des_crypt_mac`'s address was `operator new`). Name a profile with the same build's map.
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

### Draw state rebuilt every frame (todo)

Follows the course's item 6: places other than the course that rebuild a
material's draw (program, render state, material block, texture bindings)
from the game's big-endian records every pass, where an engine builds it
once at load and updates only what changes at run time. Surveyed 2026-12-20
(read, no profiling of its own; the shares are the compat main thread's from
the less-cpu-2 profiles). Item 6's lesson applies to every item here: finding
changes by comparing everything costs as much as rebuilding, so build the
static part once (at load, or when the existing mesh or program check
already sees a change) and patch the dynamic fields every pass
unconditionally, without comparing.

17. **Done (2026-12-21): a part's materials kept and patched per draw (`KeptPartDraws`, `docs/draws.md`, Kept car draws).** Less to win than the course: the paint, alpha, cull mode, blend mode and texture ids are written to the records between draws (`material_passes/`), so they're read every draw. Main thread, Linux, one attract profile each: the car draws' functions with the shared ones they call 19.6% to 16.6%, 2.24 to 2.20 Mcycles a frame; not profiled on compat. `--car_kept_draws_check`: 0 mismatches in 800,000 groups; digest and frame unchanged. Played with the check on: the paint, vinyls, stickers and the rival list look right, 0 mismatches in 400,000 groups. The `draws::Draw`s themselves are still built per draw.
    **Car materials: every material's state read again per draw, every pass
    (read in detail).** Medium; the cars are 8.9%, of it `MaterialStateOf`
    0.45%, car `RecordList` 0.74%. One path serves every car-shader model:
    `car_draw::ModelDrawOurs` (`car_draw/car_draw.cpp`, reached through
    `ModelDraw` and `CarPartDraw` from parts, wheels, lamps, light kits,
    interior, cockpit and traffic) and `ModelDrawAsPart` in
    `scenery_lists/model_draws.cpp` (the garage floor). Per part, per pass,
    per group:
    - `scenery_lists::PartMaterialDraws` rebuilds a `PartMaterialDraw` per
      material: `PartMaterialInfo` (the shader pair from the model's pairs or
      the shared table, the blend word from `car_blend_states`, render states
      96 and 100, primitive, index buffer, draw count), `SourceOf` (about 10
      model words), each texture through the provider
      (`ProviderSlots::XprTexture`: the provider's host copy, else a guest
      call), `SetsSampler6` and the environment texture.
    - `PartReady` → `MaterialProgram`: 4 guest loads and two `memcmp`s per
      material (the program itself is kept).
    - `RecordList` (`draws/cars/cars.cpp`) per draw:
      `PartMaterialStateAndOffsets` → `MaterialStateOf` (about 30 byte-swapped
      words: c13, pixel c63-c66, the +240 floats, the color indices into the
      float4 table, render states, cull, sampler addressing) and
      `MaterialOffsets` (the float4 table again); a 9-slot material block
      built and hashed into the pool (`g_material_blocks.Take`); the blend
      word decoded into factors; the texture bindings built.
    - `RecordPartDepth` (the depth pre-pass) reads group 0's state a second
      time.
    Static per material (build once, beside the program already kept in
    `PartMaterialMesh`): the shader pair and program, the blend state, the
    record's cull and z-write, the alpha reference, the sampler addressing,
    the texture source kind and count, the index range. Dynamic (patch every
    pass): the float4 table's entries (`Model::Animate` samples it per draw:
    the textures' offsets, vertex c9-c12, and the thirds, pixel c67); c13
    (probably the paint; its writers not checked); the globals
    `cull_swap`, `render_state_48_off`, `sampler6_texture`; the frame's
    state at the key (`StateAtKey`: alpha test and function, filters); the
    order-dependent leftovers (`g_part_textures_left` for a shared pair
    with no textures, `g_environment_left` for sampler 6), which depend on
    the material drawn before; category 5's render target
    (`CameraPasses::RenderTarget`, a guest call); and textures when the
    provider's set or the replacement and override textures (+456, +460)
    change (the garage's decals and vinyls; probably never during a race).
    The textures could be kept per material and asked again only when the
    provider's copy changes (`models::Provider`'s own generation, if it has
    one; not checked).
18. **Mostly done (2026-12-21), with item 17: the material counts and the model's words read once a part, one matrix product for the visibility test and the object values. The part records' model and shape are still read through `OwnedWords` every pass.**
    **Car parts: per-part words read again per pass (read in detail).**
    Low-medium; `models::BlockOf` 0.44% and `OwnedWords::Load` 0.48%.
    `ModelDrawOurs` calls `models::MaterialCount` twice a part
    (`models/model.cpp`: `BlockOf` → `ShapesOf`, a handle lookup for the
    model's shapes each time), `ModelDrawAsPart` per group; `CarPartDraw`
    and the parts, lamps, wheels, traffic and light-kit loops read each part
    record's model and shape through `OwnedWords` (an owner lookup unless an
    `OwnerScope` holds it) every pass; `IsShapeVisible` makes its own world ×
    view-projection and `ObjectValues` makes it again (item 5's
    `MatricesFor` isn't used here). The counts and the shapes' addresses
    change only when the model is built or released: keep them in
    `PartMesh` (found already by `PartMeshFor`), and a part record's model
    and shape per record with the scene object's lifetime (they change when
    parts are swapped). Static.
19. **`Model::DrawShape` and the accessories: the course's builder, outside
    the course path (read in detail).** Medium-low, not profiled apart.
    `GatherModelShapeDraws` (`scenery_lists/model_draws.cpp`, from
    `ModelDrawShapeGroups`: `ModelDrawShape` for the course set's models in
    `course_scenery/draw.cpp`, the garage stage, and `AccessoryDrawShape`)
    does per material per pass what `GatherShapeDraws` does for the course:
    the shader pair (`OwnPair` or the shared table), the float4 table's
    offsets and thirds, c13, pixel c63-c67, the blend word, alpha test and
    reference, cull, each texture through the provider with its addressing,
    the LOD bias, the environment textures, c76, then `course_draws::Make`.
    Dynamic as in the course: the float4 table, the model's per-draw hook
    (`CallDrawHook`, the model's vtable slot 1, which may change c13 and the
    blend index), group 1's alpha test from the state head, c76.
    `course_scenery/draw.cpp` also stores the texture provider into the
    model every frame (`set_texture_provider`) before drawing. Whatever
    replaces the course's rebuild (the course item 6 work under way) should
    cover this path too, since it shares `course_draws::Make` and
    `GroupDraw`; check when that lands.
20. **Point lists: one model's materials rebuilt for each point (read in
    detail).** Low-medium, not profiled apart. `PointListDraw`
    (`scenery_lists/model_draws.cpp`, from `course_scenery/collect.cpp` per
    entry that's on) draws shape 0 of the list's two models at up to 16
    points through `SceneryDrawShape`, so the same materials go through the
    course's whole rebuild up to 16 times an entry, only the world matrix
    differing. It also writes the models' texture provider and animations
    (`set_texture_provider`, `set_animations`) every call. It rides on the
    course's path, so the course's change helps it; beyond that, the draws
    could be built once per list and model and only the world patched
    (or drawn instanced, one draw per material with the points' worlds).
21. **Shadow depth draws: each call reads the group's records again (read in
    detail).** Low; shadows 1.7%. `shadows::RecordDepth`
    (`draws/shadows/shadows.cpp`), per depth call (a shape per shadow pass,
    the velocity pass too): takes `g_mutex`, finds the shape in an
    `unordered_map` and checks its `IdentityOf` (7 guest loads), then per
    record reads +404 (the mask), +388 (flagged), +112 (render state 100)
    and +344 (cull) to build the runs in a new `std::vector<Run>`, and
    builds each `Draw` on the stack and copies it in (`draws::Add`). Static
    per shape, group, mask and `with_flagged`: the runs (records' masks,
    flags, render state 100 and cull don't change after load; not checked
    for writers). Keep them in `ShapeMesh`. Dynamic: the object block
    (world × view-projection and the layer weight) and the alpha test's
    pass or fail by the weight (per call).
22. **Light billboards: each group's draw built every frame (read in
    detail).** Low; the billboards were about 1.6% of the process
    (sprites item 2). `RecordOurBillboards` (`sprites/billboard_record.cpp`)
    per light group per camera pass (about 420 a frame) reads the material
    (alpha mode, blend mode, light count, the lights, the texture), checks
    the lights' range (`guest::PlainRange`), builds a `Sprite` and its
    render state, and `AddBillboards` finds the light file's place
    (`g_light_places`, an `unordered_map` by pointer), makes the material
    block (a linear `memcmp` scan of the frame's `BlockCache`) and copies a
    `Draw` into a new list. Static per group (from the light file's parse):
    alpha and blend modes, the render state, the material block, the light
    range and mesh. Dynamic: the texture (animated: the flashing) and the
    pass's transform and camera blocks. Sprites item 2's "smaller step"
    is this fix: a draw template per group made at the parse, the texture
    and pass blocks filled per frame.

Checked, not this pattern: the overlay sprites (`sprites/world_sprites.cpp`
`SubmitOurs`: a few switches on the object's +68 and +72 per call; their
vertices are per-frame data); the race overlays (game logic and CPU-built
vertices, drawn through the sprite lists; no material records); the UI
(per-quad immediate data, consecutive quads share a list); the post effects
(each site's constants block updated only on change); the minimap;
`car_scene_draw` (camera and projector math). The frame passes record
vertex shader, pixel shader and constant ops (`frame::Chain`, from
`frame_passes/`, `cameras/`, `post_effects/`, `screen_objects/`) that
`scene_frame::Apply` (`native/scene/frame.cpp`) ignores: dead, but a few
ops a frame.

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
9. **Lead (2026-12-20, not measured): the 360's floating point kept where
   only drawing uses the result.** An opinion from the profiles so far,
   maybe 2-4% of the main thread in all:
   - `base::Fma`: the 360's fused multiply-add, in software, since no build
     targets FMA3 (1.0-1.8% of the main thread in the compat profiles).
   - Float-mode (MXCSR) switches made per item instead of once per call, as
     `ParticlesCRecord` did (`CPU: sprites` item 3). Probably a few more
     such spots.
   - The game's math library ports (`c_runtime::Pow`, `AtanReduced`):
     about 0.5%.

   Doing single-precision math in double, then rounding, is almost free on
   x86. Keep all of it for game state: physics, AI, anything the attract
   digest sees, so races play as the original and attract races repeat
   (decided 2026-12-20). In rendering-only code, where rounding may change,
   it's pure cost: find `Fma` and the math-library calls whose results only
   feed drawing, and use plain host math there. Measure first.

Clean: the dispatch table (open addressing, multiply-shift hash;
`TryDirect` is a switch); import calls resolved once; logging checks the
level before formatting; the memcpy and memset stand-ins; spin locks;
critical sections; compat byte swaps; the heap's `std::hash<uint32_t>` maps
(FNV-1a on MSVC, so no bucket pile-up).

## CPU: threads, audio, input, movies, files

Threads: the SDL UI thread, native audio (~188 mixes a second), SDL's audio
device thread, XAudio's master and worker threads (not made by default since
2026-12-19: XAudio mixes on the native audio thread, `docs/less-threads.md`
item 2), tiling workers (30 ms timeout; removed 2026-12-19 with the graphics
library's device), the movie decoder (movies only) and the archive loader.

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
3. **Done (2026-12-20): `ParticlesC::Record`'s float mode switched twice a call, not a dozen times per particle.**
   **`race_overlays::ParticlesCRecord` (`sub_8212C6D0`), about 6% of the main
   thread on compat** (uncapped attract race under Wine), the top symbol;
   about 42% of its samples on `stmxcsr`/`ldmxcsr`. Ported in the lifted
   style, its per-particle loop called `lifted::VectorFloatMode()` and
   `ScalarFloatMode()` about 13 times per shown entry, each an MXCSR read
   and, as the mode flipped every time, a write. Now two passes: the axes
   (all vector work) in the vector mode, then the quads (all scalar work) in
   the scalar mode. The camera's direction, its length and the right axis
   before its sizing are worked out once a call. The two divisions per
   entry (size by an axis' length) run in the vector mode and give the
   scalar mode's float except where the size is denormal or the quotient
   flushes to zero; those few are redone in the scalar mode. The results
   are the same bits (a temporary hash of every call's corners and entries
   matched over an attract race, with the scalar redo forced too); the axes
   it stores in the entries are read only by this function. 6.2% and 6.0%
   of the main thread to 0.9% and 0.7% (two profiles each, compat under
   Wine). `Dot3`'s `simde_mm_dp_ps` already compiles to SSE shuffles and
   three `addss` on compat (no scalar loop), so it stayed. Making the mode
   functions skip `stmxcsr` would need a `thread_local` copy of the mode,
   costly on Windows, and wouldn't remove the writes, so they stayed too.
