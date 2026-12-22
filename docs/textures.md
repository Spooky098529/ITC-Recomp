# Textures

The renderer's texture cache (`native::TextureCache`,
`itc_recomp/src/native/textures.cpp`) turns the game's 360 textures into
GPU images. It reads them from the game's physical (GPU) memory by their
fetch constant, the six words the game's `SetTexture` builds. It untiles
and byte-swaps them on the render thread into a per-frame staging buffer,
and uploads them as Vulkan or D3D11 images. A texture is loaded the first
time a draw asks for it and reloaded only when the game's `memcpy`
(or code standing in for it) writes its memory. XPR files' textures are
uploaded ahead of their draws, and then their data's pages are given back
to the system. Render targets resolved into textures ("resolve
destinations") live in the same cache, as images of their own. When a
race ends, every texture loaded from game memory is freed. The merged
course draws copy cache images into per-class texture arrays, and a
texture copied into a layer is then stored there only (its own image is
freed, and its other draws sample the layer). Samplers
are built from the game's sampler states, with the `texture_filtering`
setting applied to the course's and cars' textures. The `texture_quality`
setting can leave the top mip levels out of those textures for less video
memory.

See [draws.md](draws.md) for how draws name their textures and
[renderer.md](renderer.md) for passes and targets.

## Where it lives

| Path (under `itc_recomp/src/`) | What |
|---|---|
| `native/textures.h`, `textures.cpp` | The cache: formats, layout and untiling, uploads, XPRs, resolve destinations, race-end freeing, samplers, `texture_filtering`, `texture_quality` |
| `native/buffers.*` | The library's `memcpy` and the writes it made into physical memory (`Buffers_TakeNewWrites`, `Buffers_NoteWrite`) |
| `native/texture_layers.*`, `native/layer_arrays.*` | The merged course draws' texture classes and arrays |
| `native/scene_draws.cpp` | Our draws' textures and samplers resolved (`ResolveView`, `ResolveSampler`, `SamplerFrom`) |
| `render/state.h` | `render::TextureFetchWords` (a texture object's fetch words for a stage), `render::SamplerState` |
| `native/xenos_types.h` | The fetch constant's fields and the 360's texture formats |
| `models/xpr.cpp` | `XPR::Load`/`Release`: tells the cache about XPR files (`TextureCache_XprLoaded`, `_XprReleased`) |
| `frame_pacing/game_messages.cpp` | Calls `TextureCache_RaceLeft` when a logic pass sees the race end |
| `native/gpu_memory.h` | GPU memory accounting (textures, resolved images, arrays) |

## How a draw gets a texture

A draw's texture is either a **game texture object** (its guest address)
or a **layer class** ([draws.md](draws.md)). On the render thread,
`SceneDraws::ResolveView` turns a game texture into fetch words
(`render::TextureFetchWords`, which merges the texture's own fields with
the stage's sampler fields the way the game's `SetTexture` does) and asks
`TextureCache::GetView(fetch, view type, stage)`:

1. **Binding table** (`--native_renderer_cache_texture_bindings`, default
   `true`). First it checks this stage's last answer, then a table of
   earlier answers keyed by the six words plus the view type. An answer
   is valid while the cache's `generation()` holds. The generation is
   bumped when a texture is marked written, a resolve changes which image
   an address samples, a freed block retires resolve destinations, a race
   ends, or an XPR is released. Most calls are answered here.
2. **Resolve destination.** If a resolve destination is current at the
   fetch's base page, its image is returned. Guest memory never holds
   what the GPU resolved.
3. **Lookup by key** (`KeyOf`: pitch, tiling, format, endianness,
   stacking, base address, size, levels, dimension, packing, mip address;
   not the swizzle, signs or sampling). A new texture gets an image
   (`CreateTexture`): a 2D array or cube, all its mip levels (less the
   ones `texture_quality` drops), in the host format. It also gets the byte ranges of physical memory its levels
   occupy (`ranges`, indexed by start address in `by_address`).
4. **Load or reload** (`Upload`) when it isn't loaded or has been marked
   changed.
5. A **view** with the fetch constant's swizzle (`GetSwizzledView`, one
   per swizzle).

When a texture can't be obtained (unsupported format or dimension, or
staging full on its first load), the draw gets the white 1x1 placeholder.
When the texture's dimension differs from what the shader declares (for
example a 2D texture where a cube is expected), it gets transparent black.

## Shared textures

Direct3D 9 only (`MaxArrayLayers` 1; `--share_textures`, default `true`): XPR
files' textures with the same contents are one image. The course's pieces and
the cars each bring their own copies, and pieces load again as they come back:
in an attract race 1,952 of 2,186 textures loaded while racing (152 of 174 MB)
had been loaded before, and on Direct3D 9 each new one costs a slow PC over
half a millisecond ([d3d9-backend.md](d3d9-backend.md), "Hitches while the
course loads").

- The asset cache holds each texture's hash (XXH3 over every level), made with
  it ([asset-cache.md](asset-cache.md), "Converted XPR files"): nothing is
  hashed while loading. Without the cache the loading thread hashes what it
  converted (`FingerprintsOf`); with neither, textures aren't shared.
- `State::shared` holds the images by hash, size, layers, levels, type and
  format, with their views. `CreateTexture` takes one that's there: nothing is
  made or uploaded.
- One nothing uses any more is kept, up to `--share_textures_unused_mb` (96) of
  them, through race ends too. Past that the longest unused go, two a frame
  (`EvictShared`).
- A texture whose memory is written with something else gets an image of its
  own (`Upload`); the others keep theirs.

## Formats and conversions

`GetFormat` maps the 360 formats the game uses:

| 360 format | Host format |
|---|---|
| `8` | R8 unorm |
| `8_8` | R8G8 unorm |
| `8_8_8_8` (and `_AS_16_16_16_16`) | R8G8B8A8 unorm |
| `2_10_10_10` (and `_AS_16_16_16_16`) | A2B10G10R10 unorm |
| `4_4_4_4` | R8G8B8A8 unorm, expanded on load (`Expand4444To8888`) |
| `DXT1`, `DXT2_3`, `DXT4_5` (and `_AS_16_16_16_16`) | BC1, BC2, BC3 |
| `DXN` | BC5 |
| `16`, `16_16`, `16_16_16_16` | R16, RG16, RGBA16 unorm |
| `16_FLOAT`, `16_16_FLOAT`, `16_16_16_16_FLOAT` | R16, RG16, RGBA16 float |
| `32_FLOAT`, `32_32_FLOAT`, `32_32_32_32_FLOAT` | R32, RG32, RGBA32 float |

Not supported as textures from memory (they get the placeholder, counted
as "unsupported" in the log): depth `24_8`, YUV, `10_11_11`, `5_6_5` and
the rest. Only 2D (and stacked) and cube textures are supported; 1D and
3D aren't. Signed components are logged (`SwizzledSigns`) but not applied.

Layout (`GetLayout`, `Place`, `LevelEnd`):

- The base level uses the fetch constant's pitch. Mips are padded like a
  power-of-two texture's levels, rows and row counts are padded to 32
  blocks, and layers to 4 KB.
- Small levels share the **packed mip tail** (`PackedMipOffset`).
- Tiled levels are gathered a row at a time from the 360's tiled layout
  (`TiledOffset2D`, `GatherTiledRow`, which copies whole 16-byte runs).
- Each row is byte-swapped by the fetch's endian mode (8-in-16, 8-in-32,
  16-in-32) as it's written out (`SwapEndianCopy`; `ConvertRegion` does a level's layer). The swap
  uses SSSE3 shuffles on the main x86 build, SSE2 shifts on the compat
  build, and NEON on ARM.

## Uploads and staging

Each frame in flight has a host-visible staging buffer (`StagingSize`):
**32 MB** at every `texture_quality` (`--texture_staging_kb` sets another
size, a diagnostic). `less-vram` first cut it to 16, 8 and 4 MB by quality,
for a "largest texture ~21 MB" never seen loaded (the largest an attract race
loads is 2.7 MB, a 2048x2048 DXT1 with its mips), but at 4 MB the garage's
load deferred 1,044 textures and its car was drawn white for a moment; it's
host-visible memory, not VRAM, so it went back to 32. Each new largest texture of 1 MB or more is
logged ("the largest texture loaded so far"). `Upload` needs room for the
whole texture (every level and layer) in what's left of the frame's
staging or it is **deferred** to a later frame. On a first load the draw
gets the placeholder meanwhile; on a reload it keeps the old contents.

A texture bigger than all of a frame's staging is loaded in parts: a level
and layer at a time, as many as fit each frame, from where the last frame
stopped (`split_level`, `split_layer`), and drawn once every part is in. A
reload in parts keeps drawing the old contents, with the parts written so
far mixed in for those frames; a `memcpy` write during the parts starts
them again from the top. A single level and layer bigger than all of a
frame's staging gets a staging buffer of its own, destroyed once its frame
is done. With `--texture_staging_kb=256` the attract race loads its larger
textures this way, and its frames and state digest match the 16 MB build's (the size then).

Staging is only written, never read back, because it may be
write-combined memory. The copies are recorded with
`Backend::UploadImage`. Uploads run on the render thread; no worker thread
or GPU untiling is involved. Staging is GTT on Vulkan (RADV) and plain
system memory on D3D11, not video memory: going from 32 to 16 MB a frame
took GTT from 82 to 50 MiB in a 720p attract race.

### When a texture is reloaded

The game changes texture memory through the C runtime's `memcpy`
(`sub_825A7410`, run natively under `--native_memcpy`, default `true`).
`memcpy` records each copy into physical memory. Native code that writes
texture memory without `memcpy` records the write with
`Buffers_NoteWrite`: the vinyl compression (`car_models/vinyl.cpp`), the
decal rasterizer (`car_models/raster.cpp`), and graphics resource unlocks
(`graphics/resources.cpp`). At each frame's start (`MarkWritten`), the
writes since the last frame mark the textures whose ranges they overlap,
and those textures are reloaded at their next use. Nothing is hashed.
`--native_renderer_verify_textures` hashes every texture every frame to
catch writes that weren't recorded, but don't use it: it breaks rendering.

### Textures that go stale

- **Overwritten** (`RetireOverwritten`): when a new texture's memory
  overlaps held textures that were written since they loaded, those
  textures are dead and retired.
- **Retired textures** are destroyed once the frames in flight that may
  still use them are done (`DestroyRetired`). A hand-over (`HandOver`)
  queues a record holding only the old views; it frees no memory, so
  `DestroyRetired` reports a free to `gpu_memory` only for records that
  hold an image (it used to count those too, and the resolve
  destinations' count went negative).

## XPR textures

`XPR::Load` (`models/xpr.cpp`) relocates each texture header and, when
every record in the file is a texture, calls `TextureCache_XprLoaded` with
the data block and each texture's fetch words. That untiles and byte swaps
the textures right there, on the thread that loaded the file (`ConvertXpr`,
`--xpr_convert_on_load`, default `true`; the archive's loader thread for an
area of the course), before the game knows the file is loaded, so `Upload`
on the render thread only copies them into staging. The converted textures
are freed as they're uploaded; at most 32 MB are held (`kMaxConvertedBytes`),
the render thread converting the rest itself, as it does every texture that
isn't from an XPR. A write into the data drops them. `--xpr_convert_check`
converts each again at its upload and logs an error if they differ, and logs
a hash of every texture upload, to compare runs.

An area's 1-2 MB frames in an attract race on a fast PC, the time in
`Upload`: 0.2-0.5 ms before, 0.05-0.2 ms after (compat build under Wine);
the loading thread takes 0.2-0.35 ms a MB. Not measured on a slow PC.
`--log_slow_frames` logs both ("streaming frame", "XPR textures converted").

With `--asset_cache` ([asset-cache.md](asset-cache.md)) the files come with
their textures converted already, and neither thread converts them.

At the next frame's start
(`ProcessXprs`, `--give_back_xpr_data`, default `true`):

- The fetch words' addresses were translated to the GPU's view of physical
  memory (`TextureCache_XprLoaded`), so they match the keys draws will ask for.
- Each XPR's textures are uploaded ahead of their draws, at most
  `--xpr_preload_kb_per_frame` KB a frame (default 1024; 0 means all at
  once). An area of the course brings 40-60 textures (4-6 MB) at once, and
  loading them all in one frame caused a hitch on slow CPUs. Draws still
  load what they use immediately.
- Once all of an XPR's textures are loaded, they're marked **kept**, and
  the data's whole pages are given back to the system
  (`base::DropPages`). An XPR that can't finish within 600 frames keeps
  its data.
- `XPR::Release` (`TextureCache_XprReleased`) retires its textures. If
  `memcpy` writes over given-back XPR data without a release being seen,
  the XPR is taken as released and logged ("taken as released").

A draw that asks for a texture inside given-back XPR data that the cache
doesn't hold logs an error ("asked for from an XPR whose data was given
back"). Such a texture would read zeros.

## Freeing at race end

When a logic pass sees the game leave a race,
`frame_pacing/game_messages.cpp` calls `TextureCache_RaceLeft()`. At the
render thread's next frame start, `RetireLoaded` retires every texture
loaded from game memory, except kept XPR textures (their data is gone, so
they couldn't be loaded again; they leave when their XPR is released).
Draws load whatever they still need again. Resolve destinations aren't
affected. With `--log_gpu_memory` the log shows "a race ended: N
textures freed (X MB)".

## Resolve destinations

A resolve copies a render target into a texture. Its destination is an
image the cache makes on first use (`GetResolveDestination`), at the
resolution scale of the target first resolved into it, keyed by base page
and scale.

- Normalized formats are flagged so writes and readers clamp, and RGBA16
  unorm is kept as RGBA16 float. `24_8` depth is kept as R32 float.
- With `--native_renderer_hand_over_resolves` (default `true`), a
  whole-image resolve from a single-sample target hands the pass's image
  to the destination instead of copying it (`HandOver`). Red/blue swaps
  and reader scales are applied by the readers (`ReaderScale`; the post
  draws' block 2).
- Destinations are retired when another format or size appears at the
  same address, when a new destination overlaps one at another address
  that hasn't been resolved into for 2 s (the game reallocates its glow
  chain each race), and when the physical block holding them is freed
  (`memory::AddPhysicalFreeListener`).

## The layer arrays' copies

The merged course draws sample stage 0 and 1 textures from a 2D array per
texture class ([draws.md](draws.md)). `LayerArrays::View` gets each
layer's source with `TextureCache::GetImage`, which loads the texture as
`GetView` does and returns its image, format, size, levels, swizzle and a
**serial**. The serial changes on every load or reload (every load gets a
new one), so it alone says what a layer holds. The array copies the
texture into its layer (`CopyImageLayer`, all levels) when the layer's
serial isn't the texture's. `GetImage` refuses resolve destinations and
cube or 3D textures. Array images count as
`gpu_memory::Kind::kLayerArray`.

An array's layers aren't looked up every frame. Once a walk has found every
texture loaded, the array is settled: skipped until its class's generation
(a texture given a layer or released) or the cache's `memory_generation`
(any texture made, written, moved or dropped) differs from what it was as
that walk began. A texture not loaded yet, or whose reload waits for
staging, leaves the array unsettled for the next frame. Anything new that
changes what a cached texture holds must move `memory_generation_`.
`--layer_arrays_settled=false` walks every frame; `--layer_arrays_check`
walks the settled ones too and logs an error if one had something to do.
`--log_memory_use`'s "merged objects" line counts the walks and those left
out.

### Stored once

A texture copied into a layer (or found already up to date there) is then
stored in the layer only (`TextureCache::MoveIntoLayer`): its own image is
retired, and it **lives in the layer** (`Texture::home`, `home_layer`; the
cache's `homes` map by array image and layer). Its views, for the draws
that still sample it on its own (a material drawn unmerged: a group of
one, a scrolling or animated material, `OwnCopyOf` shapes), are views of
that one layer (`gpu::ViewDesc`'s `base_layer` and `layers`: Vulkan's
`baseArrayLayer`, D3D11's `FirstArraySlice`, which Direct3D 10 views have
too, so feature levels 10_0 and 10_1 take them). The cache's images were
already 2D arrays of one layer, so the shaders and their bindings don't
change. `GetImage` then answers the array's image and the layer
(`in_layer`).

Only a texture from memory with its base level (a reload writes every
level), loaded, unchanged and with one layer moves in, and not one bigger
than a frame's staging (its reload would be drawn from an empty image while
its parts load). A texture already living in one layer that another layer
also needs (two texture objects with the same words, or two classes) is
copied from its layer; from the same array, it's first given its own image
back, so a copy never reads and writes one image.

The arrays keep the cache told where their layers go, outside a render
pass:

- Before a layer is written, the texture living there (another object's,
  released) leaves it (`LeaveLayer`): it gets its own image again, a GPU
  copy of the layer, since an XPR texture's data may be gone from memory.
- When an array is made again (grown or trimmed), the textures in layers
  past the new size leave them first, and those in the layers kept move to
  the new image (`MoveArray`; their views are made again).
- When an array is freed (its class empty), every texture still living in
  it leaves (`LeaveArray`).
- A reload (a `memcpy` write) gives the texture a new image of its own to
  load into; the array copies it in again and it moves back.
- A texture retired (a race end, its XPR released, overwritten) just
  leaves the `homes` map; its layer is the array's.

Views of a layer are retired by the cache (`frames in flight` frames)
before the array's image goes (8 frames). The binding table's answers are
asked again whenever a texture moves (the generations move).

This took the renderer's texture count from 136 to 104 MB at `high` (the
course's merged textures held once), and VRAM from 400-405 to 364-370 MiB
in a 720p attract race. In a race the log shows "N textures stored only in
their layer (M moved in, K copied back out)" in the `--log_memory_use`
line below; at a race end the count drops with the textures freed.

### Sizes and sweeps

An array is made for its class's used layers (one past the highest layer a
texture holds) and about a quarter more, a multiple of 4 (exactly the used
layers up to 4), capped at the backend's `MaxArrayLayers`; it's made again
larger when a texture gets a layer past it. There's no power-of-two
rounding or 8-layer minimum any more.

Arrays don't outlive their course. Every 60 frames, and at the first frame
after `LayerArrays_RaceLeft()` (called beside `TextureCache_RaceLeft()`
when a logic pass sees the game leave a race), `BeginFrame` sweeps the
arrays against their classes:

- A class with no texture left (every model that used it released, which
  frees its groups and their layers) has its array destroyed.
- An array whose used layers would fit in a quarter fewer layers is made
  again at that size, its used layers copied over. Only top layers can go:
  the layers in use are written into the course meshes' vertices.

Either change waits until it has held for 300 frames (`kSettleFrames`), so
a class that empties while the next course loads, or frees and takes
layers, isn't rebuilt each time. Arrays capped after a failed grow are
left until their retry. Replaced and freed images are destroyed 8 frames
later, as before. An empty class is never drawn from (`SceneDraws`
answers no view for a class with no texture), so freeing its array can't
change a frame.

**The sweep runs during races too** (left open, the user's call,
2026-12-19). Classes empty and shrink as the course streams its sections, so
arrays are trimmed and freed mid-race: a user's race at `low` logged 37
trims and frees, each a copy into a new array (at most ~1 MB there) on the
frame the sweep picks. No hitch was seen. The alternative considered
instead: no sweep, arrays only growing, each freed at race end once its
class has no texture left (no copies). Revisit it if the trims cause
hitches.

With `--log_memory_use`, every 5 s the log has "merged objects: arrays N,
L layers (U in use), X MB; S textures stored only in their layer (M moved
in, K copied back out); ... G grown, T trimmed, F freed", and, after
any array was made, grown, trimmed or freed or a race ended, a line per
array: "class N: BC1 512x512, 10 levels, 40 layers, 33 in use (up to
layer 36), 6.7 MB". Each trim and free is logged too. These lines show
whether a course's classes empty after a race.

## Texture quality

**`texture_quality`** (`itc.toml`, flag `--texture_quality`, default
`"high"`): `high`, `medium` or `low`. It's read once at start; an unknown
value logs a warning and uses `high`. A restart is needed to change it,
because an XPR's data pages are given back after its textures upload, so
kept textures can't be loaded again at another size.

- **high**: no change; every image holds the fetch constant's whole chain.
- **medium**: the top mip level is dropped (half the width and height,
  about a quarter of the memory).
- **low**: the top two levels are dropped.

`QualitySkip(layout, format)` gives the number of levels dropped. It is a
function of the fetch words alone, so every texture of a layer array's
class (keyed by the words with the addresses masked) gets the same skip,
and the arrays need no code of their own: they are sized from `GetImage`,
which reports the smaller image (a texture stored in its layer is as small). A texture is eligible when it is:

- loaded from memory (resolve destinations never are);
- 2D with one layer, not a cube;
- BC1, BC2, BC3, BC5 or 8888 (4444 is widened on load, and is what the
  UI and sprites use);
- mipped from a base level (min level 0), with enough levels for the skip.

Each level is dropped only while the new top level stays at least 128
pixels on its longer side and, for BC formats, a whole number of 4x4
blocks (D3D11 decodes other BC sizes to RGBA8 on the CPU). That leaves out
the UI, fonts, HUD, post effects, vinyls, plates and the lookup texture
with no list: they are single-level, 4444 or small.

Where it applies, all in `textures.cpp`, above `gpu::Backend` (so both
backends, D3D11 feature levels 10_0 and 10_1 included, get it unchanged):

- `CreateTexture` makes the image at `width >> skip` by `height >> skip`
  with `max_level + 1 - skip` levels, and stores `skip` with the texture.
  `layout` stays the guest's.
- `Upload` starts at level `skip` and writes each level to the image's
  level `level - skip`. Each level left is still read from its own place
  in guest memory (`Place`, the packed mip tail included), so the dropped
  levels are never read or untiled. Reloads after `memcpy` writes go
  through the same `Upload`, so they skip the same levels. The texture's
  `ranges` still cover the dropped levels, so a write there reloads it as
  before.
- `GetImage` reports the smaller size.
- Samplers (`DescFromState`): the level range is moved down by the skip
  (`min_lod` for a skipped texture is always 0; `max_lod` loses the skip).
  The hardware picks levels from the image's own smaller size, so no LOD
  bias is needed. `texture_filtering`'s choice is still made on the
  guest's levels, as at `high`.

No course or car shader uses `textureSize` or `texelFetch`, so a smaller
image samples the same way. CPU untiling, staging use and the XPR preload
shrink with the textures. The disk cache holds only shaders, so it doesn't
interact.

Measured 2026-12-19 (attract races, fdinfo VRAM, the final `less-vram`
build, with the textures stored once and the smaller staging, since put
back to 32 MB, which changes GTT, not VRAM; `main`
before the branch measured 461-467 MiB at 1280x720 and 618-625 MiB at
1920x1080):

| `texture_quality` | 1280x720 | 1920x1080 | textures (renderer's count) | GTT |
|---|---|---|---|---|
| `high` | 363-370 MiB | 507-513 MiB | 104 MB, layer arrays 41 MB | 50 MiB |
| `medium` | 271-276 MiB | 415-420 MiB | 39 MB, layer arrays 12 MB | 34 MiB |
| `low` | 254-258 MiB | 397-402 MiB | 27 MB, layer arrays 5 MB | 26 MiB |

The state digest is the same at every setting (the game logic doesn't see
it); `high`'s frames are identical to before, and each setting's frames
are identical with and without the textures stored once.

## Samplers and texture filtering

`TextureCache::GetSampler(state, fetch)` returns a sampler for a
`render::SamplerState` and the texture's level range (min and max level
from the fetch; a cube clamps to the edge). Samplers are shared by their
description (`SamplerFor`). For our draws, `SamplerFrom`
(`native/scene_draws.cpp`) builds the state from the game's D3D sampler
states:

- A filter is linear when the game asks for linear or anisotropic.
- Anisotropy comes from the game's table by `MaxAnisotropy`.
- Mip filter "none" samples the base level only.
- The LOD bias and the address modes (wrap, mirror, clamp, border, mirror
  clamp) are passed through.

**`texture_filtering`** (`itc.toml`, flag `--texture_filtering`, default
`"16x"`): `game`, `bilinear`, `trilinear`, `2x`, `4x`, `8x` or `16x`
(anisotropic, up to what the GPU supports). It applies only to **world
textures**: the course's and cars' draws whose game sampler is linear with
linear mips, on a texture that has mips (`SamplerState::world`).
Everything else keeps the game's sampling. The game's own filtering is 2x
anisotropic on the course and trilinear on the cars. The value is read
once at start; an unknown value logs a warning and uses `game`.

The UI's 2D quads have their own settings (`filter_ui_sprites`,
`ui_sprite_filter`; [draws.md](draws.md)).

## Debugging

| Flag | Default | What |
|---|---|---|
| `--log_level=info` | | Every 5 s: textures held, samplers, loaded/reloaded, MB, load time, deferred, unsupported, wrong dimension, resolve hits; memcpy writes and textures marked |
| `--log_gpu_memory` | false | GPU memory by kind every 5 s; textures by time since drawn; the race-end free |
| (info level) | | "long frame" lines: a frame of 40 ms or more, with the textures it loaded, their MB and time |
| `--native_renderer_log_texture_writes` | false | Which code wrote a texture's memory, on first load and when it changes |
| `--native_renderer_base_level_only` | false | Samplers use only each texture's first level |
| `--native_renderer_cache_texture_bindings` | true | The binding table (off: every binding looked up) |
| `--log_samplers` | false | Each distinct sampler our draws use, logged once |
| `--native_renderer_verify_textures` | false | Don't use: it breaks rendering |

Uncompressed textures are logged at info level when first made (format,
size, levels, endian, tiling, pitch, signs, swizzle), because they're the
likeliest to be decoded wrong. Look at frames with
`--native_renderer_dump=<dir>` ([testing.md](testing.md)).

## Known limits

- Texture loads (untiling, swapping, converting) run on the render thread,
  so a frame that meets many new textures takes longer. The XPR preload
  budget spreads course areas over frames, but first uses of non-XPR
  textures still load in the frame that draws them.
- Formats outside the table and 1D or 3D textures aren't loaded.
- Signed texture components aren't applied.

History: the cache's earlier design (hashing, the 64 MB staging, the
emulated GPU's mirrors) and its measurements are in
`docs/archived_docs/native-renderer.md` ("Textures", "Texture binding")
and `docs/archived_docs/texture-handling-optimization.md`; the XPR
give-back and the hand-over of resolves are in
`docs/archived_docs/pc-renderer.md`.
