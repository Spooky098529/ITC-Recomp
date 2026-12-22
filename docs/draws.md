# Draws: how the game logic hands its drawing to our renderer

The game's draw code (the course, the cars, shadows, sprites, the UI, post
effects, and the frame's passes) no longer records 360 render commands. Each
system fills a **packet** on the game thread instead. The packet holds
uniform blocks kept on the GPU, meshes uploaded once, per-frame meshes,
and lists of draws, each naming one of our hand-written programs. Where
the game would have handed a chunk of commands to its render queue, it now
hands a chunk of our lists, and `draws::DrawOrder` (what's left of the
queue) records where that chunk goes (bucket, key). Once a frame the packet
goes to the render thread. There, `native::SceneDraws` applies the block
and mesh updates, sorts the chunks the way the game's queue did, and draws
them through
`gpu::Backend` (Vulkan, or D3D11 on Windows). The course is always merged:
materials that differ only in their textures and texture offsets become one
draw, with their textures held as layers of per-class texture arrays. The
cars get one draw per material and are never merged.

See [renderer.md](renderer.md) for the render thread, passes and targets,
[shaders.md](shaders.md) for the programs, and [textures.md](textures.md)
for where the textures come from.

## Where it lives

| Path (under `itc_recomp/src/`) | What |
|---|---|
| `draws/draws.h`, `draws.cpp` | The packet and the game thread's API: blocks, meshes, lists, chunks, places, hand-over |
| `draws/draw_order.*` | `DrawOrder`: the frame's draw order (what's left of the game's render queue): `Add`, `Clear`, the default targets, `Draw`, `Sort` |
| `draws/course.h` | The course's contract: block slots, vertex layout, programs (`Kind`, variants, `ProgramOfPair`), texture stages |
| `draws/course_draws.*` | A course group or lone material made into a `draws::Draw` |
| `draws/course_frame.*` | The course's per-pass blocks (pass, lights and projections) |
| `draws/course_meshes.*` | The course shapes' meshes (made on the loader thread's queue, flushed on the main thread) |
| `scenery_lists/batches.*` | Merged objects: each course shape's copy, segments and groups |
| `scenery_lists/model_draws.cpp` | The model draws (`SceneryModel::DrawShape`, `Model::DrawShape`, `Model::DrawShapeDepth`, accessories) that gather materials and call the systems |
| `course_scenery/draw_area.cpp` | `Scenery::DrawArea`: the area's models per camera pass |
| `native/texture_layers.*` | Texture classes and layers (main thread) |
| `native/layer_arrays.*` | The per-class texture arrays (render thread) |
| `draws/cars/` | Cars (`cars.h`, the contract in `car.h`) |
| `draws/shadows/` | Shadow and velocity depth passes (`contract.h`) |
| `draws/sprites/` | Billboards, race overlays, light trails, minimap markers, power graph lines |
| `draws/ui/` | HUD and UI movie quads, font glyphs, screen fade rectangles |
| `draws/post/` | Post effects and full-screen passes |
| `draws/frame/` | The frame's structure: targets, clears, viewports, resolves, tiling, movie frames as pass ops |
| `draws/test_draw.*` | `--scene_test_draw` debug quad |
| `native/scene_draws.*` | Render thread: applies the packet, resolves textures and samplers, draws a list |
| `native/scene/<system>.cpp` | Render thread: each family's program descriptions; `scene/frame.cpp` applies pass ops |
| `native/scene_programs.*` | The course's program descriptions |
| `hooks/draw_order.cpp` | The game's render queue's entries (its vtable's slots), forwarding to `DrawOrder` |

## The packet (`draws/draws.h`)

A frame's packet holds:

- **Block updates.** A block is a uniform buffer of vec4 slots (std140),
  identified by number (`NewBlock`). The first `UpdateBlock` creates it, and
  after that it's re-sent only when its owner changes it. Each system lays
  out its block slots in its contract header. A draw binds up to four
  blocks (`Draw::blocks[0..3]`). By convention 0 is the pass or scene, 1
  the object, 2 the lights, and 3 the material.
- **Meshes.** `MakeMesh` creates vertex and 32-bit index data that is
  uploaded once and kept. On the GPU, a mesh with fewer than 65,536
  vertices whose indices all stay below 0xFFFF keeps 16-bit indices: the
  render thread narrows them on upload, and narrows that mesh's later index
  updates too (halving their offsets), so callers always deal in 32-bit
  (`native/scene_draws.cpp`, `--scene_16bit_indices`, on by default). The
  draws are unchanged: the same indices in half the bytes. 0xFFFF is left
  out because it's the strips' restart index, which D3D11 always applies.
  `UpdateMesh` rewrites a byte range of one, and
  `DestroyMesh` frees it once the frames in flight are done with it. A mesh
  can hold its vertices in two regions, drawn as bindings 0 and 1
  (`MeshData::vertex_split`; the course uses this).
- **Frame meshes.** `FrameMesh` holds vertices the CPU builds every frame
  (sprites, UI quads, glyphs, full-screen quads). They live only as long as
  the packet. On the render thread, all of a packet's frame meshes are
  packed into this frame's slot of a kept ring (`--scene_frame_mesh_ring`,
  on by default; `EnsureFrameMeshRing` in `native/scene_draws.cpp`): 4
  slots, written through a kept staging ring and copied with one
  `UploadBuffer`, grown when a packet doesn't fit; no buffer is made a
  frame. Off, each packet gets a buffer of its own, as before. A draw can
  take its indices from another made mesh (`Draw::index_mesh`).
- **Lists.** A list (`OpenList`) is a run of `Draw`s. Each draw has a
  program family (`Program`: `kTest`, `kCourse`, `kCars`, `kShadows`,
  `kSprites`, `kUi`, `kPost`) and a program within the family
  (`Draw::course` for the course, `Draw::variant` for the others). It
  also carries its fixed-function state (`RenderState`: cull, Z, blend,
  write mask, depth bias), a mesh range, a scissor, its blocks, and up to
  12 textures (`Texture`: a layer class, or a game texture object with the
  game's D3D sampler states). A list can hold **pass ops**
  (`PassOp`, built by `draws/frame/`) in place of draws. Pass ops set
  targets, clears, viewports, scissors, resolves, predicated tiling and the
  movie frame. `AddDraw` gives a new draw to fill in place (the cars build
  theirs this way; `Add` copies one in). A packet keeps its lists' and
  chunks' vectors when it's cleared (`Packet::spare_lists`,
  `spare_chunks`), and `OpenList` and `NewChunk` take them again, so a
  warmed-up packet allocates nothing a list.
- **Chunks and places.** `NewChunk({lists})`, or `OpenChunk`, `ChunkAdd`
  and `CloseChunk` for chunks the game keeps open while recording (the
  post effects and the scene target), return a chunk number that the
  game hands to its render queue's `Add` in place of its command chunk.
  `DrawOrder::Add` records a `Place` (bucket, key, chunk) for a bucket
  below 1,024. `DrawOrder::Clear` (`Scene::Update`, once a tick) drops the
  places (`ClearPlaces`).

`draws::HandOver()` (main thread, once a frame, beside the frame's
hand-over) first flushes the course's queued meshes. It then calls each
system's `HandOver` (course frame and draws, cars, shadows, sprites, UI,
post) so they can fill in what's known only at the end of the frame (keyed
values, projection textures, frame meshes), and queues the packet. Even an
empty packet is queued: there is always one per frame.

On the render thread, `draws::Take()` returns the next packet, and
`SceneDraws::BeginPacket` creates and updates the blocks, creates the
meshes, and stages the mesh updates. Overlapping updates to one buffer
are merged into one copy, because Vulkan doesn't order copies. When
`Scene::Draw` calls `DrawOrder::Draw`, `render::DrawQueue` calls
`Passes::DrawQueue`. It sorts the places with `DrawOrder::Sort`: by bucket,
then key, then the order they were added in (a stable sort: the game's
queue broke ties with its count of adds), and draws each chunk's lists in
turn: a pass list's ops
are applied by `native/scene/frame.cpp`, and a draw list is drawn by
`SceneDraws::PrepareList`/`DrawList`. Before the pass opens,
`PrepareList` resolves textures, loads them, and makes any layer-array
copies. A draw whose texture can't be obtained is skipped: a missing game
texture gets the white placeholder, a texture of the wrong dimension gets
transparent black, and a layer class with no array means the draw isn't
drawn.

## The course

### Merged objects (always on)

Each course model is a list of shapes (a stretch of road with its
buildings), and each shape is drawn one material at a time. The course's
draws are **always merged**. No player setting controls this (the old
`merge_draws` setting is gone).

1. **At load** (`scenery_batches::Build`, after `Model::Load` on area
   models and on the course set's list models): each shape's streams are
   copied into a **shape copy**, a mesh in `course.h`'s layout
   (`course_meshes::ConvertVertices`: host order, the 360's half floats
   and D3DCOLOR made PC formats). Binding 0 holds the base attributes
   (48 bytes a vertex). Binding 1 holds each vertex's **layer and offset
   words** (40 bytes: the stage 0 and 1 texture layers, then `TexOffsetVS`
   c9-c12 x and y). The index buffer holds every material's triangles
   (strips turned into lists), then a region per segment for its groups.
   The +0 and +28 plans' segments each have their own region, even where
   they hold the same materials: each plan's groups are made and remade on
   their own (at their own first draw, after a texture's class failed or
   moved), so the two can be laid out differently, and a packet's index
   updates all land before its draws, so one shared region can't serve
   both. (Looked at for less GPU memory, 2026-12-19, and left as is.)
   Group 0 (solid) materials drawn with the course's shared shader pairs
   are split into **segments**, one per vertex shader. There is one plan
   per pass pair offset: +0 for the main passes (pass types 0-2), +28 for
   the others, such as the mirror and the car reflections.
   `scenery_batches::HandOver` then gives the model's data pages back to
   the system (`native/model_pages.*`).
2. **At a segment's first draw** (`model_draws.cpp`): its materials are
   put into **groups**. Two materials join when they share the record's
   state words, shared pair, blend, alpha test, cull, sampler states, the
   textures' third floats, and the classes of their stage 0 and 1
   textures (`native::TextureLayers_Acquire`). They may differ only in
   which texture of a class they use and in their texture offsets. These
   materials are left out of groups:
   - materials with no textures or more than 3;
   - materials with an animated texture;
   - materials whose texture gets **no layer** (not 2D, a cube or 3D, or
     its class's array is full);
   - group 1 (see-through) materials;
   - materials of models with a draw hook or no texture provider.
   A group of one is dropped. `FinishGroups` writes each group's indices
   into its segment's region and writes the members' layer and offset
   words into binding 1 (`course_meshes::WriteLayers`, one mesh update).
3. **Later draws** (`CheckGroups`): when a material's texture offsets move
   (scrolling textures), its words are written again
   (`CountScrollRewrite`). If its third float moves off the group's
   value, the groups are made again.
4. **Freeze** (`scenery_batches::AfterDraw`): once every segment's groups
   exist, or after `kFreezeDraws` (1800) passes, the CPU copies are
   dropped and the GPU holds the only copy. After that no words are
   written, so a segment can only lose its groups and draw its materials
   alone.

With Direct3D 9 nothing is merged (no texture arrays): no groups are made,
and the meshes have neither the segments' regions nor the words region
([d3d9-backend.md](d3d9-backend.md), "What Direct3D 9 lacks").

Each group is **one draw**: its program, its material block (block 3,
sent again only when its bytes change), and its stage 0 and 1 textures as
`TextureKind::kLayerClass`, sampled at the vertex's layers. A material
**drawn alone** (`GroupDraw::record`) uses its own triangles in the
shape's mesh and its own game textures (`kGameTexture`). The shaders read
layer 0 and its offsets from the material block (`material::kAlone`,
`kTexOffsets`) instead of the vertex words. Shapes from models that aren't
the course's (front end, accessories, the minimap's map) get a copy at
their first draw (`scenery_batches::OwnCopyOf`) and always draw their
materials alone. Skinned shapes get no copy and aren't drawn through this
path.

### Programs, blocks and passes

The program comes from the shared shader pair the record sets
(`course::ProgramOfPair`), which maps pairs 2000-2055 to five kinds:
`kVertexColor`, `kVertexColorWorld`, `kLitProjected`,
`kLitProjectedBump`, and `kFog` (pseudo pair 3000, the minimap's map, a
model's own pair found by shader hash in `PairOfShaders`). Each kind has
variant bits (two textures, detail blend, shade placement, vertex alpha,
environment cube, point lights). A pair with no kind is refused
(`Refusal::kNoProgram`), and a shape with any refused material isn't drawn
at all (logged as "not drawn"). The texture bindings per kind are listed
in `course::TexturesOf`. Stages 0-1 are the layer arrays, 2 is the normal
map, 6 the environment cube, and 8-11 the projector depth, projection
images and projector mask.

`course_frame` keeps blocks 0 (pass: view-projection, view, eye, range,
`UseProjTex`) and 2 (lights and projections) for each of its 21 camera
passes. Values that the game sets in render queue chunks ordered by key
(projector matrices, masks, `UseProjTex`, the projection textures) are
recorded with their keys and resolved at the hand-over to what the
queue's order would leave at each pass's key. Draws that aren't a course
pass's own (another view-projection, a non-identity world, their own
range) get a loose pass block (`LoosePassBlock`). The fixed state comes
from the frame's state heads: Z test and write with greater-or-equal
(`kZFunc` 6) and alpha function greater (`kAlphaFunc` 4). The course has
no depth pre-pass, because its color draws write depth.

Each group's or shape's list is wrapped in a chunk and handed to the
render queue at the group key where the game's entry would have gone.

### Per shape on the main thread (`model_draws.cpp`)

`SceneryDrawShape` (and the Model paths, `ModelDrawShape`,
`ModelDrawShapeGroups`) take the world and view-projection from
`MatricesFor`, which keeps the last pair by their words with their
product: a course pass's shapes share the identity world and the pass's
view-projection, so the pass makes one product, which gives the
visibility test's columns (`ShapeVisibleWith`), the loose view's product
and the sort depth. The model's +28 and +40 and the shape's material
counts are read once a shape, and the shape's copy is looked up once
(`CopyLookup`) by its first group with materials.
`scenery_batches::Find` and `CopyOf` keep their answers on the main
thread until a model is built or released (`g_generation`), without the
batches' lock. The draws are built in place (`course_draws::Make` fills
a `Draw` it's given) in kept vectors (`ScratchDraws`), and `RecordList`
adds a group's list with one `draws::AddDraws`.

### Kept draws (`model_draws.cpp`, `KeptShape`)

A course pass's own shape (no loose view, no draw hook, its copy a
plan's) has both groups' finished `Draw`s made once, at its first draw
through `GatherShapeDraws` and `Make` as above, and kept by shape, pair
offset and c76 address (`g_kept`). Later passes don't read the records,
the float4 table, the shaders, the blend table or the texture provider
again; they patch only what the game changes once a course is loaded,
which was measured by logging every input of every course draw against
its first draw over attract races on three courses (2026-12-21):

- the pass's blocks (`blocks[0]` and `[2]`, `course_frame::Current`);
- animated textures: the animation set's current frame through the
  provider's host copy (`AnimationCurrentFrame`, `Provider::GetXprTexture`);
- lone materials' float4 entries: textures 0 and 1's scrolled offsets
  (the material block's TexOffsetVS) and the textures' third floats
  (pixel c67);
- merged groups whose members have float4 entries: `CheckGroups` each
  pass, as before (their offsets are in the vertices).

Each draw's material block bytes are kept with it and sent through
`course_draws::SendMaterial` when they differ from what the block was
last sent, as `Make` sends them. Records, c13, c76, the pixel words,
blends, shaders, sampler states and meshes never changed between loads.
A kept draw's textures are the course set's (`CourseSet`'s XPR, provider
slots 0 and 1), shared by its models, or its own area model's (the next
slot), loaded and released with that model. So a kept draw is dropped when
its model is built or released (`Plan::dropped`, looked for when
`scenery_batches::Generation` moves, about every 2 s in a race as the areas
stream), when the set's textures are loaded or released
(`SharedTexturesGeneration`: all of them), when a
segment's groups are made again (`Groups::generation`), or when the
model's words they were made from (vtable, +24, +48, +320, +432, +436)
differ. About 98% of course shapes in a race are drawn from kept draws.
`--course_kept_draws=false` makes every shape the old way;
`--course_kept_draws_check` makes each kept shape the old way too and
compares ([testing.md](testing.md)).

### Kept car draws (`model_draws.cpp`, `KeptPart`)

`car_draw::ModelDrawOurs` gets a part's visibility, matrices and both
groups' materials from one call (`VisiblePartDraws`; the garage floor's
`ModelDrawAsPart` uses `KeptPartDraws`). The materials are kept by model
and shape. What a record holds from its load on is read once: the shader
pair, alpha test, sampler addressing, category, texture count and float4
indices. Read again every draw:

- the colors (c13, c63-c66), cull mode, blend mode and texture ids, which
  `material_passes/` writes while the model is loaded, some between two
  draws of a frame (the alpha, the gauges' digits);
- the float4 table's entries (offsets and thirds), the cull and Z write
  globals, the textures and the environment.

Dropped when any model is loaded or released (`models::LoadSerial`) or
when the model's own words differ. `PartReady` looks the programs up once
per `PartDraws::serial`. A new writer of any other record field must call
`models::NextLoadSerial`. `--car_kept_draws=false` reads everything every
draw; `--car_kept_draws_check` compares with the old way.

`course_meshes::Queue` runs once per shape copy: at load on the loader
thread, or when `OwnCopyOf` makes a copy. `Flush` runs per course draw
(through `GroupMesh` and `MaterialMesh`) and at the hand-over; with
nothing queued it's one atomic load, without the lock.

### Texture arrays (`native/texture_layers.*`, `native/layer_arrays.*`)

A **class** is a 2D texture's fetch words without its addresses: format,
size, levels and swizzle, plus the sampler bits the stage keeps. On the
main thread, `TextureLayers_Acquire` assigns a texture object a class and
a free layer, counted until `TextureLayers_Release` (when a shape's groups
are freed). On the render thread, `LayerArrays::View` checks each class
once a frame. It makes or grows the class's 2D array image (its used
layers and about a quarter more; trimmed or freed when its course leaves,
[textures.md](textures.md)) and copies each layer from the texture cache's own
image (`TextureCache::GetImage`) whenever that image or its serial
changes ([textures.md](textures.md)). Copies happen outside a render
pass, so the pass that's open is ended first. Replaced arrays are
destroyed 8 frames later.

Limits:

- An array's layers are capped at the backend's `MaxArrayLayers`: Vulkan's
  `maxImageArrayLayers`, and on D3D11 2048 at feature level 11 or 512 at
  feature level 10 ([d3d11-backend.md](d3d11-backend.md)). Past the cap
  a texture gets no layer, so its material draws alone ("class N's array
  is full" is logged once).
- If an array can't grow (out of memory), the old array is kept and the
  class is capped at its old capacity, then the grow is retried 300
  frames later (`kGrowRetryFrames`). Layers already assigned past the cap
  sample another layer until then.
- A texture whose image doesn't match the array's format, size, levels or
  swizzle isn't copied ("isn't the array's" is logged once per class).

## Light trails and other sprites (`draws/sprites/`)

The race overlays (`sprites/world_sprites.cpp`: the marker above
opponents, smoke, particles, sparks, light sprites), the minimap's markers
(`minimap/minimap.cpp`) and the power graph's lines all build their
vertices on the CPU (a 24-byte vertex: position, D3DCOLOR, UV). They call
`draws::sprites::Add` with a transform (the object matrix times the pass's
view-projection, or `ScreenTransform` for screen pixels), a program
(`kProgramTextured` or `kProgramColor`), a texture, state and alpha test.
Each `Add` is its own list, and `RecordMarker` wraps it in a chunk for the
render queue. At the hand-over, a frame's sprite vertices become one
frame mesh. The transform and material blocks are shared between draws
with the same bytes.

**The red trails behind the cars' lights** are particle effect C
(`ParticlesC`, four a car at the model's points 14-17, `--car_light_trails`).
It's a host struct (`schema::ParticlesCData`, room for 300 entries, the
game's capacity of 20 in use), and all its code is plain C++ in
`src/race_overlays/race_overlays.cpp`: `CarOverlays::UpdateParticlesC`
emits an entry a tick at each point, `ParticlesC::Update` ages them and
pulls each toward the next, and `ParticlesC::Record` faces each entry's
quad to the pass's camera into a sprite list on the game's stack, drawn by
`sprites::DrawSpriteList` like the other overlays. With `--delta_time` the
entries step on every race pass and use all 300 slots
([delta-time.md](delta-time.md), "The draw side and the fixes").

**The light glows' billboards are instanced**
(`sprites/billboard_record.cpp`, `draws::sprites::AddBillboards`,
`kProgramBillboard`): each light group is one draw of 6 vertices with an
instance per light. The lights go in as the light file holds them (48
bytes, host order) from a mesh made once per light file: the lights never
change after the file's parse (static level data; the flashing is the
groups' animated textures), so `course_scenery::LightFileToHostOrder`
queues each file's groups' lights (`draws::sprites::QueueLightFile`, any
thread: the parse runs in the archive's load callback) and the game thread
makes them one mesh before its next billboard draw, each group drawn from
it at its first light's instance (keyed by the lights' host pointer, the
count checked). A file parsed over another's bytes (an area's lights
reloaded into its pool object) drops the old file's mesh first, and
`Scenery::UnloadPools` (the course's teardown, which frees the pools' data)
drops them all (`ReleaseLightFiles`), so a reused address never draws stale
lights. Lights not found there (not in plain memory) are copied into the
frame's vertices at a multiple of 48 so `first_instance` points at them, as
before; `--log_memory_use` logs each file's mesh and drop. Block 1 holds the camera's values
(the view's right, up and forward times the forward scale, the eye, the
size scale, the flattened look direction, the draw distance squared). The
transform (the view-projection the camera pass stores at +144, equal bit
for bit to the view times the projection) and the camera values are worked
out, and their blocks found (`draws::sprites::BillboardBlocks`), once a
camera pass and frame (keyed by the pass's address and
`draws::sprites::FrameNumber()`; a pass's values were checked never to
change between its groups in a frame), not once a group. `billboard.vert` builds each quad from the vertex index
and drops a light the way `Billboards::BuildVertices` skipped it (no size,
beyond the draw distance, behind the look direction) by placing it outside
the clip volume. The game's vertex ring isn't used, so its room check
(4,096 vertices a half) no longer drops lights. Its HLSL is written by hand
(vs_4_0, `SV_VertexID`), for feature level 10_0.

**Light trails are always merged**: `SpriteList::Record` draws a whole
list (up to 500 sprites) as one triangle list, 6 vertices a sprite, in
the strip's order and winding. No setting controls this.

## Cars (`draws/cars/`)

Every `Model::Draw` for a car part (`car_draw/car_draw.cpp`, and
`model_draws.cpp` for other models with car shaders) is drawn from our
lists when **every** material in its groups has a program of ours
(`PartReady`). The part's shape becomes a mesh of ours in `car.h`'s layout
(160 bytes a vertex, every element widened to four floats). The mesh is
made once and kept while its streams and materials stay the same; a shape
that isn't skinned is checked once a packet, and its other passes take it
unchecked (`PartMesh::checked_serial`). Each material keeps its program
(`PartMaterialMesh::program`), looked up again only when its shader objects
or their microcode words change, and `PartReady` hands its mesh to the
`RecordPart*` calls of the same draw.
Skinned shapes are rebuilt from their morph output as a frame mesh, once
a frame for each distinct result: a draw whose input bytes match one
already converted this packet (an XXH3 hash of the streams, the morph's
work memory being reused within a frame) shares its frame mesh, and the
indices are kept in a made mesh of their own (`Draw::index_mesh`), so
frame meshes carry only vertices (`--scene_cars_share_skinned`, on by
default; the 5-second log's "skinned shapes" line). Meshes not drawn for a while (their car gone) are freed. Each
**material is its own draw** (`RecordPartGroup`), including the blended
ones. `RecordPartDepth` draws group 0 as a depth pre-pass (depth only, our
vertex shader, so its depths match the color draws exactly). It takes only
materials without the alpha test, so its draws (write mask 0, no blend:
`DepthOnly` in `native/scene_draws.cpp`) have no pixel shader and bind no
textures (2026-12-20; before, the full lit shader ran only to write depth).

The programs are the game's car pixel shaders, rewritten
(`cars/lit.frag`, `cars/unlit.frag` with each shader's features as
defines, `cars/part.vert`). `ProgramFor` picks one by the game pixel
shader's hash. Blocks:

- 0, the scene: lights, plus the shadow matrix, shadow map size and
  `UseProjTex`, resolved at the hand-over from what the queue's chunks
  leave at the key.
- 1, the object: matrices. The shaders declare 16 parts' worth (128
  slots), but every vertex carries part 0, so only part 0's 8 slots (128
  bytes) are sent (`object::kSentSlots`).
- 3, the material.

The scene block is made at the hand-over once for each distinct pair of
lights and key (the frame's lists share a few lights sets,
`g_lights_sets`). The lights come from `SceneLightsValuesCached`, computed
again only when the guest bytes they're read from change.

Blocks are pooled by their bytes, so a draw whose bytes a block already
holds takes that block and nothing is re-sent when the frame's order
shifts. The pool checks the block its last take gave before hashing (a
part's group and depth lists share an object block), and its hash table is
flat (`base::FlatMap`, rebuilt when blocks are freed). Textures are always the game's own (`kGameTexture`): stages 0-3
from the material, 6 the environment, 7 the shadow map (filled at the
hand-over). Cars don't use the layer arrays.

**Cars are never merged.** The earlier merged car parts were removed and
haven't been redone; they saved only ~45-60 draws a frame.

## Shadows and the velocity pass (`draws/shadows/`)

The depth program's alpha test compares two per-draw values (the layer
weight's alpha and render state 100), so `RecordDepth` makes it on the CPU
and leaves out the draws that fail (`--scene_shadows_log`'s "draws failing
the alpha test not drawn"). The projector and self-shadow depth draws
(write mask 0, `DepthOnly` in `native/scene_draws.cpp`) run with no pixel
shader; the ground-shadow channel passes keep theirs for their color.

`Model::DrawShapeDepth` (`model_draws.cpp`) sends every depth draw whose
key is a shadow pass's, or the motion blur's velocity pass (keys 116 and
119), to `shadows::RecordDepth` (`IsShadowKey`). The shadow passes are:

- the headlight projector's depth (camera passes 10, 13, 16);
- the ground shadows from above (11, 14, 17, one channel per set);
- the car's self-shadow (20).

Each shape's depth positions and its materials' triangles are read into
meshes of the shadows system when the model loads
(`shadows::OnModelLoaded`, before the model's pages are given back) and
dropped at `Model::Release`. These meshes don't come from the course's
shape copies. Programs: `shadows/depth.*` and `shadows/velocity.*`. The
object block holds world times view-projection and the layer weight, and
the material block holds the alpha reference. The velocity pass also
takes the previous frame's view-projection (`SetOldViewProjection`). A
depth draw at any other key isn't drawn (logged; none in play).

## UI (`draws/ui/`)

The HUD's and UI movies' quads (`hooks/ui_movies.cpp`'s quad recorder:
pictures, primitives, the mirror quad, the rival logo), the font's
glyphs (`hooks/strings_and_font.cpp`, `Font::DrawPass`) and the screen
fades' color rectangles (`ColorRect::RecordFlat`) call `AddQuad`,
`AddText` or `AddColorRect`. Consecutive UI draws in one render queue
bucket share **one list**, whose marker goes to the queue where the first
of them would have gone (`MarkerFor`, `NoteAdded`), while nothing else
was added to the draw order since (`DrawOrder::Adds`). Vertices are the
game's 1280x720 screen pixels (24 bytes), and each packet gets one frame
mesh. Block 0 is the screen scale and half-pixel offset. Programs:
`kColored`, `kTextured`, `kFont` plus the channel (the font's four pages
packed in channels), `kTexturedSharp`, and `kTexturedBicubic`.

Settings (`itc.toml`, flags of the same name):

- `filter_ui_sprites` (default `true`): HUD and menu quads the game samples
  with point filtering are sampled linearly. The game made them for 1:1
  pixels at 720p.
- `ui_sprite_filter` (default `"bilinear"`): `bilinear`, `sharp_bilinear`
  or `bicubic` for the filtered quads.

## Post effects and screen passes (`draws/post/`)

The post effects' full-screen draws (`post_effects/record.cpp`: the
glow's bright pass, history, star, combine, blurs and add; the motion
blur's composite; the color filter, which is the attract replay's sepia
or grayscale; the target filter), the scene target's rectangles
(`scene_target/scene_target.cpp`: the race view's upscale, the menus'
tiled frame), and the screen objects' fans and rings
(`screen_objects/record.cpp`) call `post::Add` or `AddVertices` with a
`Kind` (`post.h`) and their textures and constants. Each recording site
keeps its own constants block (block 1), updated only when the constants
change. The render thread fills block 2 with each texture's reader scale.
The recorders keep what isn't a draw (targets, resolves, clears) as pass
ops in the chunk they hold open (`frame::Pending`, `FlushPending`), so ops
and draws stay in the order the game recorded them. `--motion_blur`
(default `true`, `motion_blur` in `itc.toml`) turns the motion blur off,
its velocity pass's draws with it.

## The frame's structure (`draws/frame/`)

The game's frame passes (`frame_passes/`), camera passes (`cameras/`) and
screen fades (`mode_tick/`) record a `frame::Chain` of pass ops per chain
they hand to the render queue: render targets, depth target,
save/restore of the bound targets, viewport, scissor, clear, resolve,
blend control, predicated tiling (the menus) and the movie frame
(`kMovieFrame`, [movies.md](movies.md)). Render state, sampler state,
shader and constant ops are still recorded, but `scene_frame::Apply`
ignores the shader and constant ops because our draws carry their own.
How passes, targets and resolves are drawn is in
[renderer.md](renderer.md).

## The minimap

The map is drawn by the course path (`kFog`, from the course set's +1064
list, seen from above with a loose pass block). Its point and car markers
are drawn by the sprites system (`kProgramColor`). See
`minimap/draw.cpp`.

## Settings that change how much is drawn

- `car_reflections` (default `true`): camera pass 4 and its cube faces
  5-9, the scene drawn again for the cars' reflections and the wing
  mirrors (~400 draws a frame, per the flag's help text).
- `hud_mirror` (default `true`): camera pass 3, the in-car rear-view
  mirror.
- `reflection_rate` (default `"full"`): with `--delta_time`, `"reduced"`
  enables passes 4-9 only on passes that run a logic tick
  (`CameraPasses::EnableForView`, `ReflectionsThisPass` in
  `cameras/cameras.cpp`), so on render-only passes none of their draws are
  recorded and the cars read the last reflection image (it's kept in its
  resolve destination). A race pass collects those passes' scene draws
  before its draw step records their clear and resolve, reading the
  enabled word the last pass left, so `StartPassReflections` (called at
  each pass's start from `frame_pacing/game_messages.cpp`) sets passes 4-9
  to this pass's decision first; without it a logic pass cleared and
  resolved pass 4 with nothing drawn, and the reflections came out empty. The 5-second log: "reflection pass 4 drawn on N
  passes, skipped on M render-only passes".

All three are in `itc.toml` (see [settings.md](settings.md)).

## Debugging

| Flag | Default | What |
|---|---|---|
| `--log_uploads` | false | Every 150 frames: block updates (and unchanged ones), meshes made and updated, frame meshes, top callers by bytes (`addr2line -f -C -e itc 0x<offset>`) |
| `--log_samplers` | false | Each distinct sampler our draws use, logged once |
| `--log_memory_use` | false | Includes the course meshes' counts every 5 s |
| `--scene_check_mesh_updates` | false | A CPU copy of our meshes; each update checked against it |
| `--scene_course_draws_black` | false | Course draws drawn black |
| `--scene_course_draws_only=<text>` | "" | Only course programs whose name (`"<kind> pair <n>"`) contains the text |
| `--scene_course_no_alpha_test` | false | Course alpha test off |
| `--scene_course_z_func=<n>` | -1 | Course depth function (`gpu::CompareOp`; -1 the pass's) |
| `--scene_cars_draws_black` | false | Car lights and material colors black |
| `--scene_ui_draws_black` | false | UI vertex colors black |
| `--scene_post_draws_skip=<kinds>` | "" | Post kinds (numbers, comma-separated, or `all`) left out |
| `--scene_shadows_log` | false | Shadow passes' draws logged every 300 frames |
| `--scene_test_draw` | false | A moving colored quad in the main view through our path |
| `--course_kept_draws` | true | Course shapes drawn from their kept draws, patched per pass (off: made from the game's records every pass) |
| `--car_kept_draws` | true | Car parts' materials kept, the fields the game changes patched per draw |
| `--car_kept_draws_check` | false | Each car part's materials also read the old way and compared; mismatches logged as errors |
| `--course_kept_draws_check` | false | Each kept course shape also made the old way and compared; mismatches logged as errors |
| `--scenery_batches_main` | true | Merging for the main passes (off: every material alone) |
| `--scenery_batches_offset_pairs` | true | Merging for the +28 passes |

With `--native_renderer_dump=<dir>`, creating a file `<dir>/nomerge`
switches off the course's main merge (checked about once a second), so the
same view can be dumped both ways (`course_scenery/draw_area.cpp`).

Log lines to watch:

- `course_draws: ... refused`: counts of course draws not made.
- `scenery_lists: course shapes ...`: shapes not drawn, by reason.
- "not drawn": a material none of our programs takes. The whole shape is
  missing from the frame.
- `merged objects: ...`: array caps, grow failures, mismatched classes.
- `draws: list N put in no open chunk` and `draws: draw order add of
  chunk ... not one of this frame's`: a list that never reached the queue.
- `draw order: chunk ... given a NaN key` (once): drawn with key 0 (the
  game's queue looped for good on a NaN key).
- `base::Unreached` (a named stop): a path that still wrote the old
  command list, reached in play. It needs porting to `draws::`.

Check changes with an attract race and frame dumps
([testing.md](testing.md)).

## Known limits and leftovers

- The cars aren't merged (a draw per material).
- Some comments in the code still describe the replay of 360 commands
  (for example, `Kind::kNone`, "the group stays with the replay"). The
  replay is gone: such a group isn't drawn.

History: how the course was merged before the shader rework, the table
approach, and the old merged car parts are in
`docs/archived_docs/scenery-batches.md`; the move from the 360 command list
to our packet is in `docs/archived_docs/shader-rework.md`,
`shader-rework-systems.md`, `shader-rework-step4-*.md` and
`shader-rework-step5-frame.md`.
