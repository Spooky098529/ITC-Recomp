# SIMD improvements (plan 2026-12-18; steps 1, 2, 5 and 9 done 2026-12-19, merged into `main` 5437e39e)

A survey of the merged objects' code, the draw path since the shader
rework's step 5, the renderer's uploads and the cars' draws, for places SIMD
(or plainer fixes found on the way) would speed things up. Four read-only
agents surveyed it. The plan's order is at the end; what was done and
measured is under "Progress".

## The three targets

Every SIMD change must serve all three builds:

| Build | Flags | What it has |
| --- | --- | --- |
| compat (`itc-compat`, `ITC_COMPAT_CPU`) | x86-64 baseline | SSE2/SSE3 only: no SSSE3 (`pshufb`), no SSE4.1. SSE4.1 operations through simde with `base/simd_compat.h` (force-included) where simde's fallback differs. Byte swaps are costly here. |
| main x86 | `-march=x86-64-v2` (`-msse4.1`) | SSE4.2, `pshufb`; no AVX, no F16C. |
| ARM64 | `-march=armv8-a` | NEON; `base/neon_sse.h` for SSE operations NEON lacks. |

The convention: raw intrinsics behind `#if defined(__SSSE3__)` /
`#elif defined(__SSE2__)` / `#elif defined(__aarch64__)`, a scalar loop
finishing the tail, as `guest.h`'s `SwapVector` and `SwapWords` and
`native/textures.cpp`'s `SwapEndian` do. Code written with simde keeps an
`ITC_COMPAT_CPU && !__SSE4_1__` branch where simde's fallback rounds
differently (`model_draws.cpp`'s `ShapeVisible`). On compat, avoid
`simde_mm_shuffle_epi8`: simde's fallback is scalar there.

Rendering-only math may change rounding; game-state math (the accessories'
swing, the physics, anything a replay or the state digest sees) must stay
bit for bit.

## What's already SIMD

- `ShapeVisible` (`scenery_lists/model_draws.cpp:483-617`), the per-shape
  per-pass visibility test: simde `dp_ps`, with compat's transposed path
  matching dpps bit for bit.
- `NormalizeVectors`, `car_scene_draw/`'s `Lvx` and friends, the shadows'
  matrix product (`matrix_math::MultiplyWords`).
- `SwapEndian` (`native/textures.cpp:358`): all three paths.
- `guest::SwapVector` and `SwapWords` (`guest.h:355-388`): all three paths.
- xxHash (`base::Hash64`) picks SSE2 or NEON itself; `memcpy`/`memcmp` are
  libc's, already vectorized.

## The changes, by area

### 1. `guest::LoadWords` swaps one word at a time (SIMD, all builds)

`guest.h:521-529`: for plain memory, a scalar `__builtin_bswap32` loop.
`guest.h`'s own comment notes clang leaves such loops scalar once inlined.
Callers: `SceneLightsValues` (~130 words a car part drawn), `ObjectValues`,
`PartMaterialStateOf`, the shadows' `RecordDepth` (36 words a call),
`render::ApplyTexture` (6 words a binding), and many more across the game.

Change: `uint32_t i = SwapWords(p, reinterpret_cast<uint8_t*>(out), count);`
then the scalar loop from `i`. Pure byte moves: bit-identical everywhere.
Helps compat most. The cheapest change here, and the widest.

### 2. Texture loads (SIMD, all builds)

`TextureCache::State::Upload` (`native/textures.cpp:989-1072`) copies each
row up to three times: gathered from physical memory into a `row` buffer
(`GatherTiledRow` for tiled levels, `memcpy` for untiled), swapped in place
(`SwapEndian`), then copied into staging (`memcpy`) or expanded 4444 to 8888
by a scalar nibble loop (`:1041-1047`). Runs at race loads and while the
XPR preload streams (1 MB a frame): it shows as hitches, not frame rate.
Size it with `g_frame_costs.texture_ns` before and after.

**2a. Swap while copying.** A new `SwapEndianCopy(const uint8_t* src,
uint8_t* dst, size_t size, xenos::Endian endian)` beside `SwapEndian`, the
same three paths (`pshufb` on main; shifts plus `shufflelo`/`shufflehi` on
compat; `vrev16q`/`vrev32q` on ARM), loading 16 bytes, swapping in
registers and storing to `dst`.
- Untiled levels: from physical memory straight to staging, no `row`.
- Tiled levels: gathered into `row` (stays in cache), then swap-copied to
  staging.
- Never swap in place in staging: it's mapped GPU memory, often
  write-combined, and reading it back is very slow.

**2b. 4444 to 8888 in SIMD**, 8 texels a 16-byte load, after the swap in the
same registers:
- compat and main (one SSE2 path): `lo = v & 0x0F` per byte,
  `hi = (v >> 4) & 0x0F` per byte (`_mm_srli_epi16` then mask),
  `_mm_unpacklo_epi8(lo, hi)` / `_mm_unpackhi_epi8(lo, hi)` give each
  texel's four nibbles in channel order, then `x | (x << 4)`
  (`_mm_slli_epi16(x, 4)`: no carry across bytes, as each byte is at most
  15). `n | n << 4` equals `n * 17`, so bit-identical to today's loop.
- ARM: `vandq_u8`, `vshrq_n_u8`, `vzipq_u8`, `vsliq_n_u8(x, x, 4)`.
- Check: a 65,536-value test of the 16-bit texel against the scalar
  formula, and a frame dump pixel-identical with the build before.

**2c. Smaller.** `std::vector<gpu::ImageUpload> copies` and `row` allocated
per upload: keep them in `State`.

### 3. Skinned car shapes converted every draw (not SIMD first, then SIMD)

`draws/cars/cars.cpp:727-829` (`PartMeshFor`) and `ConvertSegment`
(`:289-383`): for a skinned shape, every draw in every pass re-reads the
guest streams and converts every vertex (7 attributes, each through a
`switch` on the type and `FetchWord`'s `switch` on the endian mode) into a
160-byte layout, zero-filled first by `assign`, then copied again into the
packet's frame mesh; the indices are rebuilt by `ReadTriangles` each time.
`Half()` (`:221-232`) calls `std::ldexp` for every half (up to 10 a vertex).
How many skinned shapes a frame draws isn't known: measure first
(`--log_uploads`, the `kFrameMesh` totals).

**3a. Not SIMD:**
- `Half` by bit arithmetic instead of `ldexp`.
- The type and endian switches hoisted out of the vertex loop (one attribute
  column at a time, or templates on the endian mode).
- Converted once a frame per (model, shape), not once per pass.
- The index lists and material ranges cached (skinning moves only vertices).
- Written straight into the packet's frame mesh, not a temporary vector.

**3b. SIMD,** 4 vertices an attribute column:
- Floats: one 16-byte `loadu` a vertex, swapped by `SwapVector`/`vrev32q`
  (endian mode 3: `shufflelo`/`shufflehi` alone), z/w filled by masks
  (compat `and`/`andnot`/`or`, main `blendps`, ARM `vbslq`).
- Half pairs (bswap32 then `HalfPair`'s rotate is an 8-in-16 swap: SSE2
  shifts or `vrev16q`, no `pshufb` needed): ARM `vcvt_f32_f16` (exact);
  x86 (no F16C on either build) the SSE2 integer method (shift into place,
  multiply by 2^112, Inf/NaN fixed by compare and blend); one path for
  compat and main. A test walking all 65,536 halves against today's `Half`.
- D3DCOLOR: bytes widened to 32 bits, `cvtepi32_ps`, divided by 255 (a
  division, not the reciprocal's multiply, to keep today's rounding).

A bigger alternative (not planned): upload halves as `R16G16B16A16_SFLOAT`
and let vertex fetch convert. It changes the car vertex layout and the
hand-edited shaders.

### 4. Guest-side copies nothing reads (not SIMD; delete)

Since step 5 the only readers of `copy0`, `ShapeCopy::stream[]`,
`copy_buffers`, `MaterialCopy::index_buffer` and `Group::index_buffer` are in
`scenery_lists/batches.cpp` itself; `model_draws.cpp` draws from
`GroupMesh`/`MaterialMesh`. Looks dead:
- `Build`: the `vertex_copies` allocation, copying the streams into it
  (`:568-583`), the byte-swapped indices and headers in `put` (`:541-557`).
- `FinishGroups`: the `AllocPhysicalEx` data block and `PutWord` per index
  (`:1011-1016`).
- `WriteLayerWords` (`:943-977`): a strided guest write and
  `Buffers_NoteWrite` (a mutex-guarded pending list in `native/buffers.cpp`)
  **every frame** for scrolling-texture materials, from `CheckGroups`
  (`model_draws.cpp:1065`).

First confirm nothing in `native/buffers.cpp` consumes those pending writes,
then delete. `NormalizeVectors` (`model_draws.cpp`) has a caller again since
3c268329 (step 5's model draws): keep it.

### 5. The draw packet's memory traffic (not SIMD)

- `Draw::textures[12]` (`draws/draws.h:73-84`, `:131`): 12 × 40 bytes of
  ~580 a draw, zero-filled, copied into the vector at `draws::Add`
  (`draws.cpp:259`), again through `ui::Pending` (`ui.cpp:183,323`), read on
  the render thread: ~0.6 MB a frame at ~1,000 draws. Make `Texture`'s fields
  `uint8_t` (40 -> ~12 bytes), or a count plus an index into a per-packet
  texture table (most draws use 0-1). Touches every reader in
  `native/scene_draws.cpp`.
- `Packet::Clear()` (`draws.h:250`) destroys every `List` and frees its
  vectors: ~1-3k allocations a frame (one list a sprite, one a shadow depth
  call). Keep the lists; clear their vectors and track a live count.
- `std::vector<Run> runs` per `RecordDepth` (`shadows.cpp:476`): a fixed
  buffer. `g_counts.keys[c.key]++` (`shadows.cpp:540`), an `unordered_map`
  update every call: only under `--scene_shadows_log`.

### 6. Upload copies (not SIMD)

Bytes uploaded are copied up to four times: the producer's own vector (the
cars' frame mesh), into `packet.bytes` (`draws.cpp:160` `PutBytes`, after a
zero-fill at `:194`), into a `Piece` vector (`native/scene_draws.cpp:246,
276, 299, 332`), into freshly mapped staging (`:350`); and every packet
creates a staging buffer (`:345`) destroyed frames later. Plan: the pieces'
layout worked out first, then one copy from the packet straight into a
persistent ring staging buffer; `FrameMesh` handing out a span so cars and UI
write once.

### 7. The cars' per-list hashing and lookups (not SIMD)

- The object block (`cars.cpp:110-136`, `RecordList` `:477-484`,
  `HandOver` `:960-967`): each list hashes, compares and copies
  `parts.size() * 4` floats (2 KB) though only part slot 0 (128 bytes) is
  filled. Key the pool on the filled bytes; upload the zeroed rest only on a
  miss.
- The scene block: 1,104 bytes hashed at each list's hand-over, mostly the
  same as the last: `memcmp` against the previous first. The 1,008-byte copy
  of the lights per list (`:483`) goes if lists share one lights array.
- `ShaderHash` (an `unordered_map` lookup) and `ProgramFor` run 4× per
  material a frame (twice in `PartReady`, twice in `Record*`,
  `cars.cpp:836-857, 876-878, 910-911`): once in `PartReady`, carried in
  `PartGroup`.

### 8. `SceneLightsValues` per car part (mostly not SIMD)

`model_draws.cpp:2270-2310`: ~1 KB of guest data gathered for every part
drawn, though it's the frame's; its 88 floats in `runs` each make their own
`PlainRange` lookup. Read them with `LoadWords`/`CopyFloats`
(`float(double(float))` round-trips unchanged: bit-identical). Better, once
a pass or car scene, if nothing it reads changes between parts (check
first).

### 9. Small ones

- `ShapeVisible` on ARM: use compat's transposed path instead of simde's
  `dp_ps` (`#if !defined(__SSE4_1__)` in place of
  `ITC_COMPAT_CPU && !__SSE4_1__`): same sums, ~8 instructions fewer a
  corner. `WordOf`, called 4× a point, stores the whole vector each call:
  one lane-reversed store, then read the lanes (all builds).
- `course_meshes::WriteLayers` (`draws/course_meshes.cpp:281-292`): its 10
  words a vertex at stride 88 are contiguous (bytes 48-87): one 40-byte
  pattern built once and `memcpy`'d a vertex. Only when groups are made or
  a scrolling offset moves; `UpdateMesh` then re-uploads all 88 bytes a
  vertex. Drop its debug dump (`dumped < 12`).
- The UI quads' vertex reads (`draws/ui/ui.cpp:208-226`): ~8 checked
  `guest::LoadU32` a vertex; one `PlainRange` and a 16-byte swap for
  positions. Only if the UI shows in a profile.
- The shadows' material records (`shadows.cpp:477-505`): 4 checked guest
  loads per record per call; cache them in `MaterialRange` at build if the
  game never rewrites them (check). `MaterialBlock` (`:518`): a one-entry
  last-value check before its hash lookup.

## Not worth it

- `ConvertVertices` (`draws/course_meshes.cpp:188-233`): load time (and a
  non-course model's first draw). Hoisting the endian `switch` is enough;
  SIMD only if a profile shows a hitch.
- The index swaps and strip conversion (`batches.cpp` `ReadTriangles`):
  load time; strips are serial. Gone anyway if 4 deletes them.
- `course_draws::Make`, `HeadBefore`, `course_frame`'s `LoadNormalized`,
  `Resolve`, `HandOver`: a handful of vectors a pass.
- `render/state.cpp`'s `TextureFetchWords`: dependent bit work, no lanes.
  A cache keyed by stage, texture and a generation, only if profiled.
- `layer_arrays.cpp`, `model_pages.cpp`: GPU copies only. `gpu/`'s D3D11
  block decode and readbacks: rare or debug.
- `post::Add`, the UI strip expansion, `FlatRect`, the sprites' block cache
  `memcmp`, the material block packing: tiny.
- The accessories' swing (`accessories/swing.cpp`): simulation state stepped
  by delta time, bit for bit with the unit tests. Don't vectorize.
- `morph_jobs/` (the skinned vertices' source) wasn't surveyed.

## The plan

Each step: build all three targets (`linux-amd64-release`,
`win-amd64-cross-release-compat`, `linux-arm64-cross-release`), an attract
race's state digest and a frame dump against the build before (pixel-
identical for the exact changes), and for speed, `profile_render_thread.sh`
(`ITC_THREAD=main` for the game thread), two or three alternating runs.

1. `LoadWords` through `SwapWords` (1). Exact.
2. Texture loads: `SwapEndianCopy` (2a), the 4444 expansion (2b) with its
   test, the per-upload vectors kept (2c). Exact; `texture_ns` before and
   after.
3. Profile the main thread with
   `'cars::|SceneLightsValues|PartMaterialStateOf|XXH3|ConvertSegment|WriteLayerWords'`
   and `--log_uploads` to order steps 4-6.
4. The dead guest copies (4), after confirming nothing reads them.
5. Skinned cars: 3a, then 3b with the half test.
6. The packet and uploads: 5, 6, 7, 8.
7. The small ones (9), each only if a profile shows it.

## Progress

**2026-12-19, one swarm on `simd-update`:** the SIMD changes done.
- Step 1: `LoadWords` through `SwapWords`, and `StoreWords` through `SwapStoreU32s`.
- Step 2: `SwapEndianCopy` and `Expand4444To8888` in `native/textures.cpp`, with
  untiled rows going straight from physical memory to staging. `Upload`'s
  vectors are kept in `State`. Untiled rows past physical memory are now
  zero-filled (before, they got the row buffer's stale bytes).
- Step 5 (3a, 3b): the skinned cars' conversion.
  - `Half` uses bit arithmetic.
  - Attributes are converted a column at a time with SIMD.
  - The skinned layout (indices, ranges) is cached.
  - Converting once a frame was skipped: skin output is written anew for each
    draw, and nothing proves it's the same between passes.
  - Writing straight into the packet's frame mesh was skipped: it needs
    `draws.h` and `draws.cpp`.
- Section 9: `ShapeVisible`'s transposed path also on ARM, and `WordsOf` (one
  store per vector); the UI quads' reads.

Each change was tested against the old code with standalone programs, on the
compat (SSE2) and x86-64-v2 paths, and on the scalar `#else` path where there
is one. All results are bit-identical; `ShapeVisible` alone can differ in a
NaN's payload. The ARM paths were only compile-checked: there's no ARM
emulator here.

All three targets built with no warnings in the changed files. An attract race
(`attract_race.sh 30 --state_digest=true`, the dump at tick 300) matched the
baseline's digest over 860 ticks in three runs. The frame dumps were
byte-identical to the baseline's. Runs vary between two frames whatever the
build, from the light trails' timing: the baseline binary gives both too.
Texture loading at race load was 32.7-34.1 ms against 33.6-36.8 ms, within
noise.

Left: steps 3, 4 and 6-7 (profile, dead guest copies, which `mem-usage` has
partly done, the packet and uploads). The ARM paths still need running on ARM
hardware.
