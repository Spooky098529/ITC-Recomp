# Course sections in one draw (scenery batches)

On `game-speedup`, started 2026-12-14. The goal is the game running well on lower-end PCs. The target is a low-end PC (an older AMD quad core without SSSE3, Windows 7, a Fermi GPU, D3D11, `itc-compat.exe`). There, one NVIDIA driver
thread is the limit at ~7 µs a draw, so the work is fewer draws, made by
changing the game's own draw code.

## The plan: merged objects (`merged-objects`, since 2026-12-16)

The user's approach, replacing the table approach below: **merge a
section's (or a car's) pieces and draw each group with one small shader.**

- Pieces join when they'd draw with the same shader and state; only their
  textures (of one class: the same format, size and mip count) and their
  texture offset may differ. No uber-shaders, no material table.
- Textures go into one array per class, each texture copied in once (again
  only if it changes).
- Each vertex carries its pieces' texture layers and texture offset (a
  wider stride, in a copy of the section's streams).
- The shaders are the game's own, compiled again to read the layer and the
  offset from the vertex (their layer versions); nothing else changes.
- Checked on this PC only (the user's call): attract races on Vulkan and
  D3D11 under Wine, frame dumps against merging off, draw counts,
  profiles.

Status: milestone 1 (the course's main passes) done 2026-12-16
("Milestone 1 as built"): ~2,100 -> ~950 draw calls a frame, render thread
~-18% cycles a frame, main thread ~-10% (0.205 and 0.175 Mcycles a frame
off, 0.170 and 0.160 on; `MaterialColor`, the groups' checks, ~0.3%).
The +28 passes done 2026-12-17: ~720-830 draw calls a frame. The cars
built 2026-12-17 ("The cars as built"): ~685-780. Next: the user's
drive looked normal (2026-12-17); next the vertex copies held by the GPU
only. All behind `--merge_draws` (off by default) then.

**Now (2026-12-19):** the shader rework (`docs/archived_docs/shader-rework.md`) draws the
course from these groups with its own hand-written shaders, always: the
course's and the light trails' draws are merged whatever any setting
says, and `--merge_draws`, read by nothing since the rework's step 5, was
removed (0b58ae27). The cars aren't merged: their merged parts
(`car_draw/part_batches.cpp`) were deleted with the command list in step 5
(3c268329) and not redone; they had saved ~45-60 draws a frame with one
car in view. The layer versions of the game's shaders, the markers and
the table approach's code named below are gone too.

### Next steps (for whoever continues)

(Written before the shader rework. Today a check is an attract race,
`attract_race.sh 25`, no error lines, and frame dumps at tick 300 against a
baseline from the build before; `--merge_draws` and `--tick_replay` below
no longer exist.)

Build and check as in `CLAUDE.md`; every check is on this PC (the user's
call). The standard check for a step: `attract_race.sh 25 --merge_draws=true`
and `=false` (no error lines; `merged objects:` log lines every 5 s give
group draws a frame, arrays, layers, copies, missing and mismatched
textures); frame dumps at the same tick both ways
(`--native_renderer_dump=<dir> --native_renderer_dump_at_tick=300`;
`shown.pfm` compared, small differences only; the attract filter is
random, so compare runs that got the same one); draw calls a frame with
`--tick_replay=off` (the renderer's `per frame N commands, M draws` line;
with the tick replay on it's averaged over the in-between frames, which
draw nothing new); D3D11 with `tools/wine_race.sh 70 --merge_draws=true
--d3d11_as_windows_7=false` after building `win-amd64-cross-release-compat`.
Frame dumps are large: delete them once compared (`/tmp` filled once).

1. Done 2026-12-17: the main thread's profile (in Status above).
2. Done 2026-12-17: **the +28 shader pairs' passes**, which are the
   reflection passes (`Scenery::DrawArea` pass types 3 and up, not the
   shadows'): with `--car_reflections=false --hud_mirror=false` the group
   draws a frame fall from ~170 to ~100, the main passes' alone. Each pair
   offset has its own vertex copy and groups (`Build`'s `passes` =
   `kPairOffsets.size()`, `Copy::pass`); all their shaders have layer
   versions. Frame at tick 300 against merging off: 0.08% of pixels differ
   a little.
3. **The cars (milestone 3).** (Deleted in the shader rework's step 5,
   3c268329, and not redone.) Built 2026-12-17 ("The cars as built",
   after the plan below), checked on Linux and D3D11 under Wine. The user's
   drive under Wine (2026-12-17) looked normal.
4. **Since 2026-12-18 (`mem-usage`):** the 360-layout copy
   (`Plan::vertex_copies`, `ShapeCopy::copy0`) is no longer made: since the
   shader rework's step 5 nothing read it (the course meshes are converted
   from `Build`'s own vectors, the layer words written only to the meshes),
   and `OwnCopyOf`'s meshes keep no CPU copy of their vertices (nothing
   writes layer words into them). Attract race: process ~620 -> ~580 MB, the
   scenery lists' resident physical memory 35.9 -> 2.4 MB, frames
   byte-identical. Then the course meshes' own CPU copies
   (`ShapeMesh::vertices`, ~40-48 MB, kept until a freeze the scenery
   lists' path never reached) went too: `WriteLayers` sends only the layer
   and offset words. First as a strided update (each vertex's last 40
   bytes; D3D11 took it as one `UpdateSubresource` a vertex, ~323k at the
   race start, ruled out by the user), then (2026-12-18) with the mesh's
   vertex buffer in two regions (`draws/course.h`): every vertex's 48-byte
   base (binding 0), then every vertex's 40 bytes of words (binding 1,
   from `WordsAt(count)`), bound from the same buffer at two offsets
   (`MeshData::vertex_split`), so a range's rewrite is one contiguous
   `UpdateMesh`, and the scene's updates to one buffer that touch merge
   into one upload. Rewrites are rare (`--log_memory_use`'s
   `course_meshes` line: a load burst of ~850 calls, then a few frames in
   every 750, no scrolling ones). Anon ~437 -> ~330 MB (attract race); the
   two-region build's dump at tick 450 pixel-exact against the builds
   before; D3D11 and Vulkan under Wine ran clean, their tick-450 dumps
   within 0.02% of each other. The course shaders' comments still give the
   old 88-byte offsets of `in_layers` and `in_offsets` (now binding 1 at 0,
   8 and 24). What
   follows is the history.
   Done 2026-12-17 (the first part): **the vertex copies' memory.** A
   course plan's copies go to the GPU alone (`AfterDraw`,
   `VertexArena_GpuOnlyBlock`) once every segment's groups are made or
   after `kFreezeDraws` passes; after that a segment whose offsets move,
   or whose groups weren't made yet, draws its materials alone. The
   vertex arena is 320 MB with `--merge_draws` (192 without; it filled at
   191 MB). System memory for the copies ~115 MB -> ~55 MB (the models
   not yet frozen). VRAM: the arena used 37 MB with merging off, 184 MB on
   (90 s attract race): the copies duplicate the originals (still held
   for depth, shadows and materials drawn alone) and the +28 pass has a
   copy of its own. Then (2026-12-17, the user's ask): only the merged
   vertices on the GPU. Each shape has one copy (`ShapeCopy`) holding
   every material's vertices (a range each) and a 32-bit list per
   material; every draw of the shape reads it (the passes' colors with
   both pair offsets, the groups, materials drawn alone, the depth and
   shadow passes, and the generic `Model::RecordShape`, which draws the
   scenery lists' models), looked up by shape address (`CopyOf`). The
   copied shapes' own buffers aren't handed to the GPU (`HandOver`); their
   system memory is given back with the rest. Shapes it can't copy
   (skinned, unreadable indices) keep their own buffers. The passes share
   each material's layer words (the layers agree; only scrolling offsets
   are rewritten, remaking both passes' groups). Arena use with merging on:
   184 -> ~113-127 MB (37 with it off); 90 s attract race, no errors; the
   frame looked right (the user too).
   Was: **the vertex copies' memory.** `Plan::vertex_copies` stays in physical
   memory and is placed by address (`VertexArena::Place`), as the layer
   words are written after the load (`WriteLayerWords`,
   `Buffers_NoteWrite`). Hand it to the arena once the groups are made
   (`VertexArena_GpuOnlyBlock`) if the offsets never move afterwards, or
   keep only the moving ones writable.
5. **Smaller things.** Animated textures aren't joined, and textures
   aren't looked up again after a segment's first draw (`MakeGroups`); a
   texture a class gives a layer is released only when the model's plan
   goes (`Groups::~Groups`). The wire fence's mesh differs slightly in
   frame dumps (probably mip choice in the arrays). `LayerArrays` counted
   "missing" textures for a few seconds under Wine (textures not loaded
   yet); not seen in frames. In the user's drive under Wine with the cars
   merged (2026-12-17, it looked normal), ~2,300 "missing" every 5 s from
   when the cars' plans were finished to the end (the cars' plans are gone
   since step 5): probably a car's class
   texture whose image the cache no longer has (a car's plan, and the
   textures it acquired, outlive the car until 3,600 unused batches).
   Not seen in frames; log the first few missing objects to find out.

### The cars' plan (milestone 3, written 2026-12-17)

The goal: a car's opaque group 0 materials drawn a group at a time, as
the course's are, with each part's matrices picked by a part number in
its vertices. Behind `--merge_draws` with `--merged_car_parts`; the car's
plans are made only when `scenery_batches::kRendererMerges` is true
(`batches.h`; it gates nothing else now, so turn it on when this works).
(History: the flags, `kRendererMerges` and `part_batches.cpp` are gone
since the shader rework's step 5.)

**What's there (the table approach's, kept).** `car_draw/part_batches.cpp`
and `car_draw/car_draw.h` (`PartBatch`). `Car::DrawUpdate`'s parts, wheels
and interior run inside one `PartBatch`; `ModelDraw` (`car_draw.cpp`) asks
`PartBatch::Prepare` for each part's group 0 and gets `Join`: the part's
own materials (`own` picks: the joined skipped) and, a segment (vertex
shader microcode) at a time, the joined ones recorded in a chunk of their
own with markers (`ModelRecordMaterialsChecked` in
`scenery_lists/model_draws.cpp`: `picks[i].marker >= 0` records the
material's state then a 0x41 marker in place of its draw).
`PartBatch::Committed` puts the part into a run (consecutive parts of a
segment with the same view-projection bytes and key, up to 16 parts,
`kCarParts`). `Flush` hands the queue a combined entry a key: the parts'
own items first, then each run's lights, each part's constants, a 0x42
part marker (`RecordPartMarker`) and its chunk, then one joined draw
(`RecordJoinedDraw`). The plan (`Build`) copies a segment's parts'
streams one after another, stream 1 (fetch constant 94, the positions)
4 bytes wider with the part word (`PartWord`), and an index buffer over
them. The plan is made again when a part's data or materials change
(`PartUnchanged`, `SameMaterial`) or the car's worlds change.

**What changes.**

1. *Shaders* (`compile_game.py`, `layer_shaders()`): the car's vertex
   shaders (the `model.vert` variants the car draws with; their fetches
   are on 95, 94 and 93) get a car layer version: eleven words after
   stream 1's vertex (fetch constant 94): the part number, the layers of
   stages 0 and 1, `TexOffsetVS`'s x and y for c9-c12; `matWVPVS` and
   `matWorldVS` read from c128 + 8 * part (`PART_MATRICES`, restore from
   `git show b4aa646f^:itc_recomp/src/native/glsl/vertex/model.vert`, lines
   25-48), all 256 float registers declared so the renderer uploads
   c128-c255. The car's pixel shaders (its `lit.frag` and `unlit.frag`
   variants) get the same pixel layer version as the course's. The
   generated table (`LayerShader`) needs a kind (course: 10 words on 95;
   car: 11 words on 94), and `MakeFromPort` specializes the extra fetches
   by it.
2. *The vertices* (`part_batches.cpp`, `Build`): stream 1's copy 44 bytes
   wider; a vertex for each (part, material) using it, as the course's
   `Build` does a material at a time; the part word is the part's number
   in its segment (< 16).
3. *The groups*, made at the plan's first batch (main thread), as the
   course's `MakeGroups`, keyed on what `ModelRecordMaterialsChecked` sets:
   the shader pair (with its `force_pair_1005` and 1004 -> 1000 rules),
   blend, the record's words 0-3 (c13, `MatColorVS`), 16, 32, 64, 80
   (pixel c63-c66, `MatParam`/`MatAmbientDiffuse`), +88, the textures'
   third floats, render states 96, 100 and cull, the sampler states, the
   textures (`RecordMaterialTextures`: stages 0 and 1 by class, others by
   object) and `SetsSampler6` with its environment args. Each group's
   index buffer holds its members' triangles part by part in the
   segment's part order, with each part's start kept, so a run of parts
   a..b draws one contiguous range of each group. The offsets and third
   floats checked each batch (as `CheckGroups`), the words written again
   where offsets move.
4. *Recording* (`Flush`): a run's items become the lights, then each
   part's constants and its 0x42 marker, then for each group with members
   in the run: its first member's state chunk ending in a group marker
   (the classes and "car") and the group's draw over the run's range, the
   joined streams set before and the parts' put back after (as the
   course's group draw). The 0x41 picks then mean "state only, no draw".
   The runs still go after the parts' own items (sampler 6, the sphere
   map, is left by an earlier material: `SetsSampler6`).
5. *Renderer* (`passes.cpp`, `render/state.cpp`): the 0x42 marker takes
   vertex c0-c7 and their interpolation sources (`render::ConstantSource`)
   into part slot k; a car group's draw uses the car layer versions and
   the arrays, and its vertex constants get part k's c0-c7 at c128 + 8k
   (unused slots zeroed), with the kept frame's patches for c128 on taken
   from the parts' sources so in-between frames blend each part. All of
   this existed for stage 2: `git show
   b4aa646f^:itc_recomp/src/native/merged_draws.cpp` (`TakePart`,
   `CarPart`) and `b4aa646f^`'s `passes.cpp` (search "A car's: each
   part's c0-c7"; the kept frame's part sources next to it).

**Where the old code is** (all in `b4aa646f^`, the commit before the
table approach's renderer was removed; read with `git show
b4aa646f^:<path>`):

- Which car vertex shaders get a part version: `compile_game.py`'s
  `merged_tables()` (lines ~389-440): `vertex/model.vert` variants with
  `POSITION`, without `CLIP_POSITION_REG`, `OLD_CLIP_POSITION_REG` or
  `COURSE_LIGHTS_REG`, with `matWVPVS` at c0-c3, `matWorldVS` (if any)
  at c4-c7, and every constant below c128 (16 shaders then).
- Their header: `header(..., part=True)` (lines ~145-147) adds a fetch
  of constant 94 (`PART=<n>`, `PART_MATRICES`) and declares all 256
  float registers (`packed = range(256)`) so c128-c255 reach the shader.
- The renderer: `native/merged_draws.cpp` `TakePart` and `CarPart`
  (lines ~585-610) and `native/passes.cpp` "A car's: each part's c0-c7"
  (~3269), which copies part k's c0-c7 to c128 + 8k in the vertex
  constants' upload.

Where the car's draw meets the batch now: `car_draw/car_draw.cpp`
`ModelDraw` (`PartBatch::Prepare` ~172, `PartBatch::Committed` ~277) and
`scenery_lists/model_draws.cpp` `ModelRecordMaterialsChecked` (its
`picks[i].marker >= 0` branch writes the 0x41 marker in place of the
draw).

**Checks** (this PC): attract races both ways (no errors, the
`merged objects:` and `merged car parts:` log lines); draws a frame
(`--tick_replay=off`), stage 2 had 414 -> 353 at tick 300; frame dumps at
tick 300 against merging off; the car's motion at 144 fps (in-between
frames, the parts' matrices blended): `--tick_replay=check` compared as
merging off; D3D11 under Wine.

### The cars as built (2026-12-17)

As the plan, with these differences and findings:

- The words after stream 0's vertex are eleven: the part number, the
  layers of stages 0 and 1, c9-c12's x and y (`kCarLayerWords`; the
  part versions fetch the part at stride - 11, the rest where the
  course's are). Every car vertex shader that gets a part version
  (16, `car_part_shader()` in `compile_game.py`) reads fetch constant 95,
  so the words go on stream 0 as the course's (not stream 1 as stage 2's
  part word). The car's `lit.frag` and `unlit.frag` variants got pixel
  layer versions (107 layer versions in all).
- The plan is made at one batch, its parts' textures noted as they're
  recorded at the next (`MaterialPick::textures`, `Captured`), and
  finished at that batch's end (`Finish`: groups, copies, indices).
  Materials get a vertex copy each (their vertices from the lowest to
  the highest they use), ~3.7 MB for the attract race's car.
- The groups' key (`PartMaterialGroupKey`, `model_draws.cpp`) holds the
  pixel shader by its microcode hash: each part has its own shader
  objects over the same few (keyed by object, 66 materials made 32
  groups; by microcode, 17). A stage 0 or 1 texture without a class is
  in the key itself (its members share it).
- Sampler 6 (the car's sphere map): a material that doesn't set it draws
  with the one an earlier material set. With all of the car's materials
  in groups no part's own items set it before the runs, and three group
  draws read the course's cube there (the body without reflections). So
  the groups that set it go first in a run, and the runs with such a
  group first in the car's entry.
- The 0x40 marker's third word is 1 for a car's group (the part
  versions); the 0x42 marker (`TakeCarPart`) keeps vertex c0-c7 and their
  sources, and a part version's draw uploads c0-c127 as set and part k's
  at c128 + 8k, with the kept frame's patches from the parts' sources.

Checked (attract race, this PC): no errors; the car's 66 materials in 17
groups of 8 segments; draws a frame (`--tick_replay=off`) ~730-830 with
the car's merging off, ~685-780 on; frame at tick 300 with the tick
replay on against merging off: 0.65% of pixels differ a little, the car
the same (reflections included). D3D11 under Wine (`wine_race.sh 70
--d3d11_as_windows_7=false`): no errors, the car's 70 materials in 19
groups, frame at tick 300 against merging off 0.85% of pixels differ a
little, the car the same. The user's drive under Wine (2026-12-17): looked normal, no errors. The groups left differ in real state (colors,
pixel constants, textures without a class): fewer draws would need those
per vertex too.

The code, in short (as of 2026-12-17; since the shader rework's step 5,
`native/passes.cpp`'s layer draws, `native/shader_ports.cpp`,
`render/state.cpp`'s marker, `generated_layer_shaders.h` and
`car_draw/part_batches.cpp` are gone, and the course's groups are drawn
by `draws/course_draws.cpp` and `native/scene_draws.cpp`):
`scenery_lists/batches.*` (plans, vertex copies,
`Groups`, `FinishGroups`, `WriteLayerWords`), `scenery_lists/model_draws.cpp`
(`MakeGroups`, `CheckGroups`, the group's draw in
`RecordShapeCheckedAt`'s `record`), `native/texture_layers.*` (classes and
layers, shared by both threads), `native/layer_arrays.*` (the arrays),
`native/passes.cpp` (`TakeLayerDraw`, `LayerTextureSet`, the layer versions
in the shader lookup), `native/shader_ports.cpp` (`FindLayerShader`, the
layer fetches in `MakeFromPort`), `render/state.cpp` (the 0x40 marker,
`TextureFetchWords`), and `native/glsl/compile_game.py` (`write_layers`,
`generated_layer_shaders.h`; run it after changing any shared GLSL); the
cars: `car_draw/part_batches.cpp` (`Build`, `Finish`, `DoPrepare`,
`Flush`), `car_draw/car_draw.cpp` (`ModelDraw`'s pieces), and in
`model_draws.cpp` `PartMaterialGroupKey`, `RecordJoinedGroupDraw`.

The sections below record how it got here: the start, the tallies, the
design as first proposed (milestone 1 as built differs: the layers are
floats in ten words with the offsets, and the game's shaders aren't
folded), and what was built.

## Starting again on `merged-objects` (2026-12-16)

The table approach below (one combined pixel shader that picks each
pixel's material from a table, textures copied into arrays every frame,
`SV_PrimitiveID`) is set aside by the user's call: on the Fermi GPU's
D3D11 driver it drew course textures wrong, and the cause was never found.
The new approach (the user's): **merge objects, then draw them all with
the same small shader.** The game's 105 pixel shaders come from four
source files (`lit.frag`, `unlit.frag`, `course.frag`,
`course_projected.frag`, `docs/archived_docs/shaders.md`), so they are close; a few small
shaders replace them where pieces are merged, accepting small differences.
Textures go into arrays built at load, each piece's layer given by an
extra number in its vertices (a wider stride), with no table.

On `merged-objects` (from `game-speedup`) the renderer side of the table
approach is removed: `native/merged_draws.*`, `glsl/merged/`,
`generated_merged_shaders.h`, the merged draw path in `passes.cpp`, the
car part vertex shaders (`model.vert`'s `PART_MATRICES`,
`compile_game.py`'s merged output), the markers' plumbing
(`render::MergedMaterialMarker`, `MergedPartMarker`), the backends'
`PixelPrimitiveId` (Vulkan no longer asks for `geometryShader`) and the
debugging flags added for the Fermi GPU (`--merged_debug_view`,
`--merged_checkpoint`, `--merged_anisotropy`, `--log_merged_samplers`,
`--merged_driver_probe`). `CopyImageLayer` stays in the backends for the
arrays.

The game side stays (it did then; since the shader rework's step 5 only
the course's segments are left, always made, with no flag): the course's segments (`scenery_lists/batches.*`),
the car's plans (`car_draw/part_batches.cpp`) and their markers in the
recorder. They were switched off by `scenery_batches::kRendererMerges`
(false) until a renderer drew them again (since milestone 1 it covers only
the car's plans; the course's main passes are merged again). What doesn't depend on it still works under `merge_draws`: the
depth passes' groups (shadows, bloom targets; the main pass's pre-pass
needs the main pass joined, so it's off too) and the light trails. An
attract race with `merge_draws` on had ~25-30% fewer draws a frame than
with it off (e.g. 315 against 436), no errors. The grouping rules
(what decides which pieces share a draw) will change with the shaders:
the same small shader, vertex layout and pipeline state, and textures of
one array class.

Next (then; both done 2026-12-16, below): tally the textures by size and
format and what the shader variants differ in, and design the small
shaders for the user's review.

### What the textures and shaders are (2026-12-16, an attract race)

Measured with `--log_texture_classes` (a debugging aid in `passes.cpp`:
every 900 frames the passes draw, each shader pair's draws a frame and each
pixel shader's textures by format, size and levels, and per frame the
distinct texture sets and class sets each pixel shader draws with),
merging off, one attract race; the frames counted include the boot's, so
the draw numbers are lower than a race's alone (the ratios hold). Formats:
19 BC1, 21 BC3, 3 RGBA8.

Draws a frame in the main view, by pixel shader file:

| File | Draws | Distinct texture sets | Distinct class sets | Variants seen |
|---|---|---|---|---|
| `course.frag` | 175 | 57 | 17 | 4 |
| `course_projected.frag` | 66 | 40 | 9 | 3 |
| `lit.frag` (cars) | 40 | 10 | 7 | 10 |
| `unlit.frag` | 8 | 3 | 2 | 2 |

(Off the main view: 147 more `course.frag` draws, the +28 passes and the
pre-pass, and 185 untextured `screen_motion.frag` draws, the depth passes,
which the depth groups already join.)

- Merging only pieces with identical textures: the course's main view
  draws 241 -> ~97 at most (2.5x).
- Arrays by (format, size, levels): -> ~26 at most (9x), counted over the
  whole frame (merging is within a section, so fewer in practice).
- The course's textures fall in 48 classes (`course_projected.frag`'s 25),
  nearly all BC1 or BC3 with full mip chains; most are 512x256, 128x128,
  512x128 and 256x256. 770 distinct textures in 75 classes overall.
- The course's seven variants seen: `course.frag` tx0 times the vertex
  color (96 draws); tx0 with a detail texture blended (47, two differ only
  in what the shade multiplies); the same with a cube map reflection (33,
  needs the normal and position). `course_projected.frag`: tx0 with the
  projected light and shadow (33), with a normal map (26), and with a
  detail texture too (8).
- The cars' ten `lit.frag` variants: diffuse only (3), with specular (2),
  with specular and a sphere map (2), the paint (3: Fresnel, backlit
  highlights, reflection mask, fixed lights).

### The design (for the user's review, 2026-12-16)

The user's calls: textures merged only with textures of the same format,
size and mip count (one texture array per such class, no format
conversion); each piece's layer given in its vertices (a wider stride);
a few small shaders, small differences accepted.

**Textures.** A texture array per class (format, width, height, levels),
filled once, when a merged piece's texture is first drawn: its image
copied into a free layer on the GPU (`CopyImageLayer`), not every frame. A
registry shared by the game and the renderer gives a texture (by its
fetch constant's address and format words) its class and layer, so the
game can write the layer into the vertices when it builds a plan. A
texture whose memory is loaded again (the texture streaming) is copied
again into its layer.

**What joins.** Pieces of one section, or one car, drawn with the same
small shader, the same vertex layout and pipeline state (blend, depth,
cull), and whose textures are in the same classes (tx0's, and tx1's where
there is one). One draw a group: per section, about as many as its class
sets.

**No uber-shaders (the user's call).** A merged draw's shader always does
the same thing: no feature bits, no switches by the vertex. The only
per-vertex data is the texture layers.

**The vertices.** A word added to each vertex (stream 1's stride + 4, as
the car's part word was): tx0's layer (bits 0-15) and tx1's (16-31). What
multiplies the color (the material color c13, `ModTexAlpha`) is baked into
the vertex color when the copy is made. The course's streams are then
copied a section at a time (they're shared by the materials now); the
car's already are.

**The shaders** are the variants in use (the course's 7, the cars' 12),
each compiled again with its textures read from arrays at the vertex's
layers; only pieces of the same variant join. Variants that differ only
slightly are folded into one at compile time (e.g. `course.frag`'s two
detail variants that differ in what the shade multiplies), never at run
time. The car's per-part matrices come back as stage 2 had them (the part
number in a word of its own).

**Milestones.**

1. The course's most drawn variant only (`course.frag`, tx0 times the
   vertex color): the arrays, the registry, the vertex word and its array
   version, on Vulkan and D3D11.
2. The course's other variants.
3. The cars, with the part matrices.

Each checked on this PC (the user's call): attract races (draws, the
state digest, frame dumps against merging off: small differences expected
where variants were folded together).

### What joins within a section (2026-12-16, `--log_texture_classes`)

Main view draws a frame, and the groups they'd make within one shape (a
section's), counted by shaders and pipeline key plus: the same textures
and constants; the same textures; the same classes and constants; the
same classes:

| | Draws | Textures + constants | Textures | Classes + constants | Classes |
|---|---|---|---|---|---|
| `course.frag` | 181 | 181 | 181 | 170 | 90 |
| `course_projected.frag` | 68 | 68 | 68 | 64 | 37 |
| `lit.frag` | 43 | 43 | 29 | 43 | 29 |

No two materials of a section share textures. What keeps the course's
materials apart besides the textures is their constants, and of those
nearly only the texture coordinate offset (`TexOffsetVS`, vertex c9-c12,
added to the coordinates in `model.vert`): it differs in ~90% of the
draws. `ModTexAlpha` (pixel c67) differs in ~5%, and `course_projected`'s
pixel c64 in 9-33%. The offset can be added to the coordinates when the
streams are copied (the animated materials aren't joined), so the game's
shaders stay as they are. The cars' parts differ by their matrices (stage
2's per-part matrices) and in a third of the draws by their material
colors (`MatColorVS`, `MatParam`, `MatAmbientDiffuse`).

### Milestone 1 as built (2026-12-16, behind `--merge_draws`)

The course's main passes (the +0 shader pairs) drawn with the game's own
shaders' layer versions; no new shader logic.

- **The shaders.** `compile_game.py` writes `generated_layer_shaders.h`:
  every `course*.frag` variant and every `model.vert` variant reading only
  stream 0 (57 shaders), compiled again with `XE_LAYERS_REG` / `LAYERS`.
  The vertex version fetches ten more words of each vertex (fetch constant
  95, after the shader's own): the layers of stages 0 and 1, then
  `TexOffsetVS` (c9-c12's x and y), used in place of the constants; the
  layers go to the pixel shader in interpolator 15, where `xe_tfetch2d`
  reads stages 0 and 1 at them (`xe_layer` in `xe_interface.glsl`, 0
  elsewhere). The renderer picks them up by port hash
  (`FindLayerShader`, `ShaderCache::Get(..., layers)`).
- **The vertices.** `scenery_batches::Build` copies each joined shape's
  streams, a vertex for each material using it (stream 0's stride + 40),
  into a physical block the arena places by address (not held: the layer
  words are written later). `kLayerWords` in `batches.h`.
- **The groups.** At a segment's first draw (`MakeGroups` in
  `model_draws.cpp`), its materials are keyed by what the recorder would
  set (the record's words it reads, the textures' third floats, samplers,
  blend, render states, cull, the stage 2 texture) plus the classes of
  their stage 0 and 1 textures (`native/texture_layers.h`: the texture
  object's fetch words but the addresses). Equal keys make a group: its
  members' indices in a block of their own, their layer and offset words
  written into the copy (`Buffers_NoteWrite`, so the arena copies them
  again). Each draw after, `CheckGroups` reads the offsets and third
  floats again: moved offsets are written again (scrolling textures), a
  third float moved off the group's remakes the groups. Textures aren't
  looked up again (animated ones aren't joined).
- **The draw.** The group's first material's state, a marker (command 7,
  type 0x40, the two classes), the streams pointed at the copy, the
  group's draw, the shape's streams put back. The renderer's
  `LayerArrays` keeps an array a class, its layers copied from the
  textures' images (`CopyImageLayer`) when the class or a texture's serial
  changes, checked once a frame; the draw's stage 0 and 1 views are the
  arrays.

Checked on this PC: attract races on Vulkan and on D3D11 under Wine, no
errors; the frame at tick 300 against merging off: 0.1% of pixels differ
a little on Vulkan (the wire fence's mesh, the car's edges), 0.03-0.16%
on D3D11; ~100 group draws a frame, the renderer's draws a frame ~380 ->
~190 (the depth groups and light trails included). 21 arrays, ~460 layers.

Draw calls a frame with every frame drawn in full (`--tick_replay=off`):
~1,750-2,300 off, ~900-990 on. Render thread profile (two alternating
uncapped attract races each way): 2.39 and 2.18 Mcycles a frame off, 1.94
and 1.79 on (~-18%), with ~11% more frames drawn in the same time. The
main thread's profile wasn't taken.

Left: the main thread's profile (the groups' checks a draw), the +28
pairs' passes, the cars (milestone 3), the vertex copies' memory (not held
by the arena yet).

The sections below are the table approach's history.


## History: the table approach (`game-speedup`, 2026-12-14 to 16; superseded)

Superseded 2026-12-16 by merged objects (above), the user's call. Kept for
its findings (why so many draws, the course's and car's draw code, the
depth groups and light trails, which then ran under `--merge_draws`, and
the Fermi GPU's wrong textures). Its renderer side (the combined pixel
shaders, the material table, `SV_PrimitiveID`) is removed; its plans, next
steps and "Left" lists no longer apply.

### Why so many draws

A course area model has one shape whose material block (shape +396) holds
group-0 (solid) materials, then group-1 materials. Each material is a draw
with its own textures, constants and shader pair. Visible areas add up to
~800 scenery draws a frame. They aren't joined because each has its own
textures and pixel shader.

### The design (the user's calls)

- Textures go into **texture arrays**, not an atlas.
- **One pixel shader** with a branch per material kind, picked from a
  per-material table ("can we not merge the shaders? ... jump to the
  appropriate shader section based on a value in an array"; "ok do it").
- The result: each course section's solid materials are drawn in one draw
  per vertex shader.

### How it works

Game side (`src/scenery_lists/batches.*`, `model_draws.cpp`,
`course_scenery/draw_area.cpp`):

- When an area model loads, `scenery_batches::Build` takes each
  non-skinned shape's group-0 materials (the block's +8 count). It sorts
  them by vertex shader (`models::SharedVertexShader`), then by pair. It
  splits them into segments of one vertex shader each (at most 255
  materials; a segment of one material is dropped). Each segment gets a
  32-bit index buffer of its own and a 32-byte header.
- The recorder records each joined material as before, but puts a marker
  in place of its draw: constants of type 0x40, one slot
  `{end_triangle, 0, 0, 0}`. After a segment's markers it records one
  draw of the segment's index buffer.
- (Since removed: nothing read `merge_draws` after the shader rework's
  step 5, and the setting went 2026-12-19. The course's and the light
  trails' draws are always merged; the cars' merged parts went with step
  5 and weren't redone, as they saved only ~45-60 draws a frame.)
- `--merge_draws` (`merge_draws` in `itc.toml`, off by default, the
  user's call 2026-12-15) turns on all draw merging: the course's
  sections, the cars' parts and the light trails. Players opt in; it was
  checked on Vulkan (this PC, the ARM handheld), while D3D11 on the Fermi GPU
  draws some course textures wrong ("Set aside" below). Under it,
  `--scenery_batches`, `--merged_car_parts` and `--merged_light_trails`
  (all on by default) switch each part off. Course merging only takes
  effect when the backend has `PixelPrimitiveId()` (Vulkan needs
  `geometryShader`).

Renderer side (`src/native/merged_draws.*`, `passes.cpp`):

- At each marker, `MergedDraws::Take` snapshots the material:
  - its textures and samplers (tx0, tx1, btx0);
  - VS c9, c10 and c13, and PS c64, c66 and c67;
  - its alpha test and cull mode;
  - its pixel shader's hash.
- The segment's draw then uses:
  - the course vertex shader with all its outputs;
  - the merged pixel shader `glsl/merged/course_merged.frag`, one per
    output layout;
  - a material table (6 RGBA32F texels a material);
  - a primitive table (triangle to material), read at `gl_PrimitiveID`.
- Textures are copied into arrays by format, size, levels and swizzle on
  the GPU (`Backend::CopyImageLayer`). The arrays grow by doubling, and
  layers unused for 16 frames are reused.
- A draw splits into runs where it needs more than 12 arrays or 3 sampler
  states.
- After every draw, the markers are cleared, so a segment draw skipped
  early can't leave them for the next draw.

### Status

- Step 1 (1d10478f) is the merged pixel shader.
- Step 2 (f7150072) is the batching and the renderer's merge. On Linux, in
  attract races, main-view draws a frame went 229/348/191 to 143/207/113.
  Frame dumps at the same tick, on against off, differ by a mean of
  0.00017 (noise, plus ~140 pixels on material edges); they look the same.
- After that:
  - D3D11's submit thread got `CopyImageLayer`.
  - Markers are now cleared after each draw. A Wine run had dropped
    unrelated draws over stale markers.

### Next: the scenery's other passes (the user's call, 2026-12-15)

Draws a frame after step 2 are ~1,400-2,000, down from ~1,750-2,550
(full frames; the per-frame counter averages in the in-between frames).
Only the main pass (`Scenery::DrawArea` pass types 0-2, pair offset 0)
is joined. The other passes still draw a material at a time:

1. **Depth passes** (shadow types 10, 13 and 16; the bloom targets'
   depth): `Model::DrawShapeDepth` records each material as its states
   +100 and cull mode, then its index buffer and draw, all with one
   shader. These are joined with no new shaders: at load, each shape's
   group-0 materials are grouped by (state +100, cull mode), separately
   for mask 0 and the shadows' mask 1 (record +404). Each group gets one
   32-bit index buffer, and the recorder records one draw per group.
   The game side only; frames should be identical.
2. **+28 passes** (types 3 and up: the shader pair + 28): the main pass's
   merging, with the markers and the merged pixel shader. First check
   their pixel shaders: if the merged shader covers them, nothing new is
   needed; if not, add their branches.

#### Done 2026-12-15

- The +28 passes (41273a60) use their own segments, because their vertex
  shaders differ. All their pixel shaders were already in the merged
  shader, and the gain holds with the motion blur off.
- The depth passes are joined by (state +100, cull) per mask (record
  +404), on the game side only. The states are read from the group's
  records at record time, and a group whose records disagree is drawn a
  material at a time.
- Draws a full frame, at the same three moments of an attract race:
  2551/2176/1758 before batching, 1986/1709/1441 with the main pass,
  1628/1378/1082 with the +28 passes, and 971/825/686 with the depth
  passes.
- Frame dumps at ticks 240 and 420 compare with the old ones as in
  step 2.
- The main pass's depth pre-pass (`SceneryDrawShape`'s depth_too; only
  records with +388 at 0) has its own depth groups. They hold only the
  materials whose color draw is merged too, so both sides draw the same
  lists: a strip's depth can differ from a list's in the last bits and
  fail the color draw's depth test. Draws a full frame: 971/686 ->
  ~578/472. At tick 240 the frame matches as before; at tick 420, 1.2% of
  pixels differ by over 1/255 (scattered pixels). The user saw no
  difference on screen.

#### Fixed 2026-12-15: the black road and the flickering sign

Seen only in a drive (Kandabashi JCT, a sign at Takaramachi), never in an
attract race: whole merged pieces of road (with their markings) showed the
sky through them, and a sign fought a merged panel behind it. Both had the
same cause, the culling:

- The merged draw culls in its pixel shader (per material, by
  `gl_FrontFacing`), with the pipeline's front face taken from the render
  state current at the segment's draw. Each material kept its cull mode
  but not its winding (CullMode's bit 2, front clockwise), so a mirrored
  piece (front counter-clockwise) in a segment drawn under a clockwise
  state had every triangle taken for a back face and discarded. Now each
  material keeps its winding, the merged pipeline's front is always
  clockwise, and a counter-clockwise material's cull bits are swapped.
  Draws unchanged.
- On the way: the merged pixel shader's hash ORed the layout into the
  "D" byte (0x44) of its "MERGED" tag, so layouts 0 and 4, 1 and 5, 2
  and 6, 3 and 7, 8 and 12, 9 and 13 shared a hash with the same mask,
  and so a pipeline. The layout now has a byte of its own.

How it was found: the debug colors (written after the discards) never
showed on the road, and skipping either run of the draw showed the black
came from the run that held the road.

### Next: the light trails in one draw (the user's call, 2026-12-15)

A frame dump at tick 300 of an attract race (616 draws) had 114 one-quad
draws back to back: the light trails. `SpriteList::Record`
(`sub_82128750`, `src/sprites/world_sprites.cpp`) records each sprite of
a list (up to 500) as its own primitive drawer draw: command 13 with the
item [type 6 (strip), vertex shader 0, pixel shader 2], command 5 with 4
inline 24-byte vertices, command 15. The list's sprites share the
shaders, texture, states and constants (recorded once per list), so in
the frame they were 3 runs (28, 76 and 10 quads) differing only in the
vertex address. The light glows' billboards were already one draw per
light group (a quad list, `sprites::BuildBillboardVertices`).

The change, in the game as the scenery batches are (not the renderer,
the user's call): a list recorded as one drawer draw, a triangle list
(type 4) of 6 vertices a sprite, the two triangles its strip made in the
strip's order and winding (0, 1, 2 and 2, 1, 3). Not indexed: the
drawer's indexed form (command 16, the drawer's slot 4 `sub_825A1810`)
never ran in play and its hand-off to the renderer is untested, and the
two repeated corners cost 48 bytes a sprite. Where the one allocation
fails (the list full), the sprites as before, one draw each. Frame
interpolation's in-between frames find the corners by value in the kept
inline vertices (`FindSpriteCorners`), each place they're written, so
the repeated corners are patched too.

Done 2026-12-15 (`--merged_light_trails`, on by default; false records
the sprites one draw each). Checked by attract races dumped at tick 300:
616 draws -> 515 (the 114 trail quads were 13 lists, one draw each
now); the state digest the same over 600 ticks; the shown image within
run-to-run noise (12,406 of 2,764,800 values differ by over 1/255
against the merge off; two runs with it off differ by 20,857).

### Done 2026-12-15: the course set's list models merged too

The 158 course draws left in the main view (attract race, tick 300) were
counted by why each material was drawn alone (a temporary counter, a 25 s
attract race, per logic tick): ~120 were models of the course set's list
at +528, which `Scenery::Draw` (`sub_820F6068`) draws for its pass table
entries 3 to 5, shape 0 of each model within the viewport's far distance.
They had no plan: only the area models (`Scenery::DrawArea`) got one. The
course set loads them once with the course (`ModelList::Load`,
`sub_82148428`), not streamed as the areas are. Seven or so one-shape
models of 12 to 25 materials (the sound walls and buildings among them),
and ~20 to 35 one-material ones (nothing to join). The rest: ~4
see-through (group 1) and ~1 to 2 alone in their segment; none for the
material rules (shader pair, textures, animation).

Now `ModelList::Load` builds each model's plan (`scenery_batches::Build`,
before its vertex data goes to the GPU alone; `BeforeLoad` first, as for
the areas), and `Scenery::Draw`'s list loop hands shape 0's segments to
`SceneryDrawShape` (under `--scenery_batches_main`). The other lists the
same loader fills get plans too; only this draw uses them.

Checked (attract race, tick 300): 515 draws -> 414; the state digest the
same over 600 ticks; the image as before but for faint differences on the
sound wall and the buildings (57,196 values over 1/255, 12,765 over
2/255, 28 over 32/255): the merged draws' filtering, as item 1 of "Left".

### Next: the car, a draw a shader pair (feasibility, 2026-12-15)

Not started. The user's scope: a car's draws merged within that car only,
one merged draw a car (a car's draws don't depend on the other cars'); no
merging across cars.

What's left after the course merges (attract race, tick 300, 414 draws):
106 main-view draws that aren't the course's, mapped to the screen by the
dump's draw IDs (`draw_ids.pfm`, a draw number a pixel). About 93 are the
player's car (draws 279 to 399, ~14 shader pairs: the body 25,199 px, the
glass 6,302, the other parts 1 to 2,200 px each, several hidden); 36 are
course materials with no pixel shown (probably the course set list's
one-material models, behind nearer scenery); the rest a few buildings.
No AI car was in view: each one in view adds about as many.

The depth draws: of the 63 in the 1040-wide depth target, 9 read this
car's visible parts' vertex buffers, and 8 of the main view's 18 depth
pre-pass draws do. The other 54 and 10 are not identified yet (probably
the cars' shadow shapes, separate models not drawn in the main view, and
the AI cars out of view).

How the car is drawn (`docs/functions/car-draw.md`): `Car::DrawUpdate`
draws the scene model's second-set objects, each part a model of its own
(`CarPart::Draw`, `Model::Draw`), each material group handed to the
render queue (`RenderQueue::Add`) under the pass's sort keys.

What the dump says about merging a car's draws by shader pair:

| Shader pair | Draws | Transforms (VS c0-c7) | Textures | States |
|---|---|---|---|---|
| 25ADB6 / A3888C (the body) | 8 | 1 | 3 | 1 |
| 25ADB6 / 0B0CB8 | 11 | 1 | 4 | 1 |
| 6D1F59 / BDEC67 | 10 | 1 | 4 | 2 |
| 76FD15 / 76DEE0 | 16 | 8 (probably the wheels) | 4 | 2 |

- The parts of a pair mostly share one transform and one set of states,
  as a course section's materials do; their textures differ (the course
  merge's texture arrays and material table handle that).
- Each pixel shader is the same across its pair: a merged draw needs no
  branch between shaders, only the pair's shader with its textures read
  from arrays by the material table (a variant a car pixel shader, ~14,
  where the course has one merged shader with a branch a kind).
- Each part is its own model, with its own vertex buffers: three streams
  (vertex fetch 93 to 95) at different addresses, where a course section
  is one shape over one set of streams. They're all in the one vertex
  arena buffer (`native/vertex_arena.h`), but at offsets that needn't be
  multiples of their strides, so one draw can't reach them all by index
  alone. Either the car's parts' streams copied into one buffer a pair at
  the car's set-up (game side, as the course's index buffers are built),
  or the merged vertex shader reading its streams by byte offset.
- 65 of the car's main-view draws are opaque, 33 blended (glass, lights:
  blend controls 00010706 and 00010106). The blended ones are drawn in
  the render queue's order, so they'd stay as they are, or be merged only
  where their order in the merged draw is the queue's.
- A part can be culled on its own (`Model::IsShapeVisible`), so a pair's
  merged draw has to draw only the parts recorded that frame (runs of the
  recorded ones, or the part's triangles left out).
- The wheels (their own transforms, morphed at draws) stay apart.
- Frame interpolation blends each part's matrices as its draw notes them;
  a merged draw would join only parts whose transforms are the same that
  frame.

Feasible, as a larger job than the course: the per-car vertex streams,
the ~14 arrayed pixel shader variants, and the recorder's side across the
part models and the render queue (the course's was one shape in one
recorder). Expected: ~90 draws a car in view to ~15 to 25 (the pairs,
the blended parts and the wheels apart), plus the car's depth draws once
identified.

#### The plan (the user's call, 2026-12-15)

A car's main-view draws merged within that car, its depth draws left as they are, no merging across cars:

1. Stage 1, as the course: the car's parts' three vertex streams joined
   a vertex shader at a time (each part's stream 1 after the others', the
   same for 2 and 3) when the car is set up; an index buffer over them a
   vertex shader with a part table (triangle to part); one draw a vertex
   shader with a merged pixel shader picking each part's pixel shader
   code and textures (texture arrays, the material table): ~11 draws a
   car.
2. Stage 2: one vertex layout for the whole car (each part's vertices
   converted to it at set-up) and a merged vertex shader running each
   part's vertex shader code by the part table: ~1 to 3 draws a car.

Stage 1 is built in three milestones:

1. One render queue entry a car: Car::DrawUpdate's parts, wheels and
   interior hand their group 0 entries to a `car_draw::PartBatch`, which
   hands them to the queue as one entry (each part's constants, lights
   and materials items in order; each as before where the command list
   has no room). No fewer draws: the groundwork the merged draws go into.
   `--merged_car_parts`, off by default. Done 2026-12-15, not yet on by
   default: the same 414 draws, the digest the same over 600 ticks, the
   image within run-to-run noise on a second pair of runs (30,855 values
   over 1/255; a first pair differed by 584,063, mostly in the motion
   blur, and didn't come back; without the blur one pair differed by
   80,501, to look at again).
2. The car's streams and indices joined a vertex shader at a time (the
   parts' vertex data stays in the game's memory, unlike the course's,
   so they can be read when the car is set up or first drawn), and a
   marker in place of each joined part's draw, then one draw a vertex
   shader at the end of the car's entry.
   Built 2026-12-15 (`src/car_draw/part_batches.cpp`) with milestone 3:
   "Milestones 2 and 3 as built" below.
3. The car's merged pixel shader: `lit.frag` (10 of the car's 13 pixel
   shaders, ~25 feature defines) and `unlit.frag` (2) with their defines
   made the material table's bits, as `course_merged.frag` did for
   `course.frag`; the renderer taking each car material's state at its
   marker. The draws drop here: ~99 a car to ~11.

Either stage: the blended parts (glass, lights) joined only where their
order in the merged draw is the render queue's; the wheels (their own
transforms, morphed at draws) apart; a part culled on its own left out
of its draw; frame interpolation's per-part matrices joined only where
the same. Checked as the course merge: attract races (draw counts, the
digest, frame dumps against the merge off) and a drive.

#### Milestones 2 and 3 as built (2026-12-15, still off by default)

- A car's plan (`part_batches.cpp`, `Build`) is made from what one batch
  (Car::DrawUpdate's parts, wheels and interior) drew: every part with its
  world matrix pointer, a world's parts together. Its opaque group 0
  materials whose pixel shader is in the car table
  (`MergedDraws::CarPixelShader`) and whose vertex shader the renderer has
  drawn are joined into segments, one for each vertex shader microcode
  (`MergedDraws::ShaderHash`: the parts each have their own shader object
  over the same microcode) with the same streams: 4 segments for the
  attract race's car (35 parts, 57 of 58 materials). Every group 0
  material of the car was opaque: its blended ones aren't in the batch's
  group 0.
- At each draw, a part's joined materials are markers (command 7, type
  0x41) and the part's segment chunks join a run: consecutive parts of a
  segment with the same world and view-projection matrices (compared by
  their bytes: a pointer can be a scratch matrix written again for the
  next part, as the mirrors' is) and the same key. A part drawn twice in
  a batch takes its plan part again.
- A key's combined entry is the parts' own items first, then the runs.
  The runs must go last: a material that doesn't set sampler 6 uses the
  sphere map an earlier material left (`SetsSampler6`); with the runs
  first, they read the course's cube there and the body came out white.
- The renderer (`MergedDraws` with `car`, `car_merged.frag`: `lit.frag`
  and `unlit.frag` with their defines as material table bits, 9 texels a
  material; 23 car pixel shaders compiled by `compile_game.py`) binds the
  run's sphere map directly (binding 12, stage 6), not through the
  texture arrays, as it can be a render target.

Checked (attract race, tick 300): 414 draws -> 374 (the car's 65 joined
materials in 25 draws: 10 world matrices times up to 4 segments); the
state digest the same over 600 ticks; the image within run-to-run noise
against the merge off (30,585 values over 1/255, 8 over 32/255).
Left: ~50 draws a car remain, as a run can't span world matrices (stage
2's per-part transforms would) and the blended parts stay apart; a drive;
on by default.

#### Stage 2 as built: per-part world matrices (2026-12-15, still off by default)

The user's design: the merged draw gets the parts' matrices as an array,
and each vertex an index into it, in the slot a wider stride gives.

- The part word: the joined position stream (stream 1, fetch constant 94)
  is copied 4 bytes wider (stride 12 -> 16), each vertex's part number in
  the new word as a float, in the stream's endian (`PartWord`). The draw's
  stream stride counts it, so the renderer's fetches take the wider stride
  from the draw as they are.
- The part shaders: `model.vert` with `PART_MATRICES` and `PART=<fetch>`
  (an extra fetch of the word after the shader's own), all 256 float
  registers; `matWVPVS(i)` and `matWorldVS(i)` read `c128 + 8 * part + i`
  and `c132 + 8 * part + i`. `compile_game.py` writes 16 of them
  (`kCarPartVertexShaders`, by the port's hash; `MergedDraws::FindCarPart`,
  `MakeFromPort`'s `part`).
- The part markers (command 7, type 0x42, `kCarPartMarkerType`, number the
  part's place in its run): the renderer takes the vertex registers c0-c7
  and their interpolation sources there (`MergedDraws::TakePart`); the
  merged draw puts part k's at c128 + 8k, zeroes the slots no marker took,
  and its kept-frame patches for c128 on are the parts' own sources, so
  in-between frames blend each part's matrices.
- A run is now consecutive parts of a segment with the same view-projection
  and key; the world matrix no longer matters. Up to 16 parts a segment
  (`kCarParts`). Its items: the lights, then for each part its constants,
  its marker and its segment chunk, then the joined draw. The plan is made
  in draw order (a part drawn twice, the mirrors, gets a plan part each
  time), so runs are consecutive.

Checked (attract race, tick 300): 414 draws -> 353 (4 joined draws a car,
37 parts, 65 of 66 materials); the state digest the same over 600 ticks;
the image within run-to-run noise against the merge off (21,833 values
over 1/255, 4 over 32/255); `--tick_replay=check` as with the merge off
(world matrix patches ~530,000 equal, a few hundred differ, as off).
Left: a drive; on by default.

### Set aside: the Fermi GPU's wrong course textures (2026-12-15)

Obsolete: the table approach's renderer side this was about was removed
2026-12-16 (b4aa646f); the course is drawn by the shader rework's own
shaders since. Those haven't been looked at on the Fermi GPU yet.

On the low-end test PC (Windows 7, the Fermi GPU, `--renderer=d3d11`), the
merged course draws come out wrong. Under Wine with DXVK they look right,
and so does Vulkan on Linux. Wine's own wined3d can't be the reference: it
draws the whole frame broken. Set aside by the user's call; the merged
draws stay on.

What the user saw:

- The glow (bloom) was purple.
- Signs and wall boards had the wrong texture: solid magenta at first,
  then a blue gradient.
- At first, wall panels and lane markings were missing too.

What was found and fixed (all still in the build):

- b7470d9b: the material table held its integer words (features, texture
  arrays and layers) as float bit patterns. Small ones are denormals,
  which NVIDIA's D3D11 driver flushes to 0. They are now whole-number
  floats. This fixed the wall panels, the lane markings and the lost alpha
  tests. The signs stayed wrong.
- 5e172bb4: native D3D11 drivers match a pixel shader's inputs to the
  vertex shader's outputs by register; DXVK matches by name. The merged
  pixel shaders now declare `SV_Position` where the vertex shaders write
  it (after TEXCOORD15), so `SV_PrimitiveID` isn't read from the
  position's register. Checked in the compiled DXBC's input signature.
  No change on the signs (still blue).

Debugging aids added for it: `--merged_debug_view` 1-7 (7e296f4b,
abf3dd2c). The course shader then shows one part of its work: 1 the base
texture, 2 the vertex color, 3 and 4 the light's diffuse and specular, 5
the projected light and shade, 6 the base texture's array, layer and
sampler, 7 its level 0. On the low-end PC, `itc-dump-views.bat` (views 1-5)
and `itc-dump-views67.bat` dump a frame with each view (on the drive,
`dump1` to `dump6`).

What the dumps showed:

- `--scenery_batches=false --merged_car_parts=false` (`dump3`): the signs
  are right. The fault is in the merged path.
- View 6 (`dump5`, and `dump6` after 5e172bb4): the signs' pixels read
  array 0, layer 0 and a sampler of about 1.3 to 2.1 (glow bleeding into
  it). On Linux the same pixels read arrays 4 to 6 and layers 9 to 36,
  with sampler 1. Road pixels agree on both. So the signs get the wrong
  material, most likely material 0. Their textures and the material rows
  themselves look fine.
- Ruled out: arrays copied from swizzled textures (the signs are DXT,
  formats 18 to 20); the constant block's size (the full 4,096 bytes);
  an upload racing a draw (`UpdateSubresource` copies at the call, with 2
  frames in flight); the input register order (fixed by 5e172bb4 and
  checked).
- Not checked: whether the material rows in the pixel shader's registers
  from c80 (8e5caa0f, 99% of draws) read right on that driver. The table
  texture path (`--merged_debug_view` doesn't switch it) is the other
  way to test it.

Tried and reverted: the material number per vertex (1c5d7e1c, reverted
by e1fb5d44; the user's call to put the index in the shader strides instead). Each course shape's streams were copied with a word after
stream 0's vertex holding its material's number (pass 0's in bits 0-7,
pass 1's in 8-15, vertices two materials share duplicated). A version of
each course vertex shader passed it on in interpolator 15, and the pixel
shader read it in place of `SV_PrimitiveID` and the primitive table.
It was clean on Linux (the same state digest, no errors, the frame right).
The first version copied only stream 0 and broke the course's shapes,
because the positions are in stream 1 after the declaration remap. On
the 550 Ti (Windows 7) the fixed version was "even more broken": the
fences weren't drawn again, as before b7470d9b. That wasn't looked into.

Starting points if it's picked up again:

- Dump view 6 with the rows forced into the table texture. If the signs
  come right, the register rows are the fault.
- Dump the material index itself as a color (a new debug view) to see
  which material each sign pixel gets.

### Left

1. The marker fix was checked 2026-12-15 with paired dumps. At tick 420,
   0.3% of pixels differ by over 1/255. At tick 240, 6.9% do, all of it
   faint filtering detail on a close-up perforated wall and on letter
   edges; nothing is missing. Possibly mip choice in the arrays, to look
   at if it shows in play.
2. Done 2026-12-15: `itc-compat.exe` is on the low-end PC's drive, with
   `itc-profile-noblur-old.bat` (`--scenery_batches=false`) to compare.
3. Wine showed ~770 "textures missing" early on, probably textures not yet
   loaded. To look at if the low-end PC shows gaps.
4. Write docs/functions rows (`Scenery::DrawArea`,
   `SceneryModel::DrawShape`, `Accessory::DrawShapes` `sub_820EF9B8`,
   `Accessory::Draw` `sub_820EFA78`, `Model::Release`, the area models'
   load) after the user reviews them.
