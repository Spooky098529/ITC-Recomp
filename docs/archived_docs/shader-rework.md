# Shader rework: the game draws through our renderer

The plan (2026-12-17, on `merged-objects`, the user's calls) for drawing the
way a PC renderer does: the game logic hands our renderer what to draw, our
renderer keeps its data on the GPU (meshes and materials uploaded once,
transforms when they change, the camera once a frame), and conventional
shaders we write read it by name. The 360's command queue, and the replay
of it every frame, goes away system by system.

## Why

(As it was when the plan was written, 2026-12-17; the replay described
here is deleted since step 5.)

Today the game's draw code still talks to the 360's device: for each draw it
sets shader constants, textures, samplers and render states, and those calls
are recorded into the 360-style command list (`docs/archived_docs/gpu-functions.md`, "The
path from the game to the GPU": ~2,200 indexed draws and ~50,000 state items
a race frame, ~30,700 constant slots). Our renderer replays the list every
frame and translates it into D3D11 or Vulkan calls.

Much of what was built since works around that replay:

- **Constants:** the game writes one shared array (the 360's 256 vec4
  slots) before each draw and overwrites it for the next, so the renderer
  snapshots each draw's part into a buffer of its own, every frame (550-800
  uniform buffer copies a frame on D3D11.0, ~1.45 MB), though ~94% of it is
  what the same draw had the frame before (measured, "Progress").
- **Interpolation:** the tick's frame is kept (`native/kept_frame.*`) and
  in-between frames are drawn from it, values patched inside the recorded
  constant blocks.
- **State:** each draw's state is looked up again every frame (texture sets,
  pipelines) from the replayed commands.
- **Shaders:** the game's shaders (`src/native/glsl/game/`, 37 vertex and
  114 pixel shaders) are translations of the 360's microcode: one unnamed
  vec4 array a stage read by index, raw vertex words decoded in the shader
  (`xe_vfetch`), the microcode's temporaries and control flow.

## The design

- **The game logic calls our renderer.** Each system's draw code (native C++
  now) is changed to submit to an API of ours instead of recording 360
  commands: a mesh (our GPU buffers), a material (its textures and
  constants, uploaded once), a transform (per object, set when it moves),
  for a pass whose camera is set once a frame.
- **Our renderer keeps the data.** Uniform blocks by update rate: per frame
  (camera, fog, lights), per object, per material. A block is uploaded when
  the code that owns it changes it: nothing is compared or hashed to find
  what changed.
- **Conventional shaders,** written by hand: typed vertex inputs, named
  uniforms in those blocks, no 360 slots or microcode shape. GLSL, with the
  HLSL from it through SPIRV-Cross as now (`compile_game.py`,
  `docs/d3d11-backend.md`). The translated shaders stay in the repo, moved
  aside, until nothing draws with them.
- **Interpolation** (superseded by step 7's delta time,
  `docs/archived_docs/delta-time.md`, 2026-12-18; kept as the idea it was): a new one
  for the new path once the queue is gone: the renderer has the camera and each moving
  object's transform from the game, so it blends those, not recorded
  constant blocks. Possibly in the shaders (the user's idea, 2026-12-17):
  each block holds the previous tick's and this tick's values (camera,
  transforms as position and rotation), and a per-frame amount picks the
  moment; the vertex shader blends (rotations by quaternion, not matrix
  rows), so an in-between frame uploads one number and redraws.
- **System by system,** the queue staying for what isn't moved yet: in a
  frame, our renderer's passes draw the moved systems and the replay the
  rest, into the same targets.

## The course first

The course is the natural first system: merged objects
(`docs/archived_docs/scenery-batches.md`) already gives it our own GPU data (each shape's
vertices copied once, per-material index lists, textures in arrays by
format). What's known of its path, and what's to map:

- `Scenery::Draw` (course_scenery/draw.cpp) walks the visible areas;
  `Scenery::DrawArea` (course_scenery/draw_area.cpp, `sub_820F3B70`) draws
  an area's models for a pass. Its world matrix is the identity and its
  view-projection is the camera pass's (copied to its frame at +144 and noted
  for interpolation): the course's per-object data is nothing, and its
  per-tick constants (slots 0-3 of its vertex shaders) are the camera.
- Each model's shapes are recorded by `RecordShapeCheckedAt` (main pass),
  the +28 passes, `DrawShapeDepth` (depth) and the shadow passes
  (scenery_lists/model_draws.cpp), merged by `scenery_batches`; materials'
  constants by `Model::RecordMaterials` and the material passes
  (`docs/functions/material-passes.md`); textures through the texture
  provider's slots (animated textures).
- To map next: per course shader (`vs_188488ABC9198C5E` and the others the
  measurement lists), what each of its uniform slots holds and which code
  writes it (the per-tick ones: slots 0-3, 8, 11-12, 14-17, 70-77, 87-90,
  100-103, 119-122 of the main one); which passes the course draws into
  (main view, reflections, shadow map, velocity for the motion blur, the
  mirror) and each pass's camera; the render states each draw sets.

## Our draws beside the replay (the bridge while systems move)

Until every system is moved, a frame mixes our draws with the replay's, in
the same passes and order (the course draws into the main view between the
replay's sky and cars, into the reflection map, the shadow map, the
velocity pass...). The way in already exists: merged objects send markers
through the queue as command 7 items of types the 360 never used
(`render/state.cpp`'s `SetConstants`: type 0x40, a merged group's marker,
`render::LayerDrawMarker`; 0x42, a car part's). A moved system:

- submits its draws to our renderer's per-frame list for that pass (meshes,
  materials, transforms; our blocks updated by their owners), and
- records one marker command into the queue where its draws used to be
  (a new type, e.g. 0x44, carrying the list's number);

the replay, reaching the marker, has our renderer draw that list into the
pass then open (`Passes`, `native/passes.h`), with the pass's targets and
state. Removing the queue later only removes the markers.

Later, not during this work (interpolation is set aside, "For whoever
continues"): with the tick replay (`docs/archived_docs/tick-replay.md`), an in-between
frame is the kept frame's backend calls replayed, so our draws' calls are
kept with it; their buffers are ours and persistent, so before the kept
frame is replayed the per-frame camera block and the moving objects'
blocks are rewritten at the frame's amount, and the kept calls draw with
them. No patches inside recorded blocks.

## Steps

0. **Measure what doesn't need re-sending** (done, "Progress").
1. **Map the course** (done by reading, "The course's uniform data"; its
   open questions left): its uniform data by name, writer and update rate,
   its vertex inputs, its passes.
2. **Our renderer's side:** an API the game calls to draw (meshes,
   materials, transforms, a camera per pass), its data kept in GPU buffers
   re-uploaded only when the game changes it; a marker command in the queue
   where a moved system's draws were, the replay drawing our list into
   that pass when it reaches it (while the rest still replays).
3. **The course moved:** its shaders written by hand (typed vertex inputs:
   position, normal, tangent, color, UVs; named uniform blocks: the camera
   per pass, the lights once a frame, the materials once at load), its
   draw code calling our renderer instead of recording 360 commands;
   checked by frame dumps against the replay's.
4. **The other systems one at a time:** cars, shadows, sprites and
   billboards, the HUD and UI movies, post effects.
5. **The queue and its replay removed** once nothing records into it.
6. **Fewer uploads a frame** (the user's call, 2026-12-18, before step 7): measure what our renderer uploads each frame, by system,
   against step 0's ~1.45 MB (~215 KB of it new), and make every system
   keep its data on the GPU, re-sent only when its owner changes it.
7. **Delta time instead of interpolation** (the user's call, 2026-12-18):
   the race simulation (car physics, collision, vehicles, race cameras)
   stepped every frame by the frame's time, the rest of the game kept at
   its 30 Hz tick by an accumulator that replaces the frame pacer; no
   in-between frames to blend. The plan and the simulation's fixed-step
   timers: `docs/archived_docs/delta-time.md`. (It replaced a new interpolation, blending
   the previous and current tick's values in the shaders: "The design".)

### Step 3 in detail (2026-12-18)

What's there now is a bridge, not step 3: the course's groups are drawn
from our meshes and blocks, but the program, the render state and some
textures are read from the replay at the marker (`scene_programs::Learn`,
`RenderState::from_replay`, `TextureKind::kReplayStage`), and the shaders
are the game's own, ported. Step 3 is:

1. **Hand-written shaders.** One GLSL vertex and pixel shader per kind of
   course material (what each of the course's programs does, read from
   their ports: lit wall, sign, road, emissive, ...), written from scratch:
   the 88-byte vertex (`draws/course.h`) as typed inputs, the pass, lights
   and material blocks by name, the layer arrays. No port of the game's
   shaders.
2. **The program picked on the game thread**, from the group's material
   (which shader pair the record would use), not learned from the replay.
3. **The state on the game thread**: cull, depth, blend and the alpha test
   from the render states the record sets, put in the draw, not read from
   the replay.
4. **The textures from the game**: the layer arrays, the game's textures
   by handle, the projection textures from `course_frame`; no replay stages.
5. **The blocks** as now (`course_frame`): the camera per pass, the lights
   once a frame, the materials once at load.
6. **Checked** by frame dumps against the replay's, interpolation off
   (`--interpolate_draw_state=false --max_fps=30`), one kind at a time.
7. **The bridge removed**: `Learn`, `from_replay`, `kReplayStage` and the
   ported course shaders.

Interpolation isn't kept working: it's built on the queue this removes.

### Step 3's state (2026-12-18)

Done, behind `--scene_course_draws` (off; needs `--merge_draws=true`):
the course's merged groups draw with hand-written shaders, their program,
state and textures from the game thread; nothing of them is read from the
replay at the marker (the marker itself stays until step 5).

- **The kinds** (`draws/course.h`: `Kind`, the `variant` bits,
  `ProgramOfPair`, `TexturesOf`), picked by the record's shared pair
  (`rec.shared_pair()` + the pass's pair offset; the pair index alone names
  the program):
  - `vertex_color` (pairs 2000-2006, 2028-2030, 2055): no normal, no
    lights; tx0 (and tx1 added or blended over it) times the vertex color.
  - `vertex_color_world` (2021-2026 with the environment cube at stage 6;
    2036 with the four point lights' diffuse).
  - `lit_projected` (2007-2013): the four point lights (diffuse,
    specular), light 0's shadow map (stage 8), the lights' mask (11) and
    the two projectors (9, 10) when UseProjTex is set.
  - `lit_projected_bump` (2014-2020): the same with a tangent-space normal
    map (stage 2, a game texture; 2014's at stage 1, a layer class).
  - The other pairs (2027, 2031-2035, 2037-2054) had no kind here; they
    have since step 5 (below: their vertex shaders are `vs_86F28F82` and
    `vs_0AA13C6A`, listed past `found_in`'s first 8 files).
  Variants are switches compiled in (one SPIR-V a variant: two textures,
  detail added or blended, what the shade multiplies, vertex alpha, the
  vertex color, cube or point lights).
- **The shaders:** `native/glsl/scene/course_<kind>.vert` and `.frag`,
  written from scratch (typed vertex inputs at `course.h`'s locations, the
  pass, lights and material blocks by slot, plain `texture()` from the layer
  arrays). `compile_scene.py` (rewritten) reads `ProgramOfPair` from
  `course.h`, compiles each kind and variant with its defines and
  `course.h`'s constants (`COURSE_PASS_COLOR_SCALE` and so on, put after
  `#version`), and writes `native/generated_scene_course.h` (SPIR-V, the
  vertex locations read, the textures) and `_hlsl.h` (`--check-hlsl`: all
  35 compile with D3DCompile). `scene_programs.cpp` static-asserts that
  every program `ProgramOfPair` gives is compiled with `TexturesOf`'s
  textures. Run `compile_scene.py` after changing a shader or `course.h`.
- **The state:** cull and front winding from render state 56, the blend
  from the blend table's word (the 360's factor numbers mapped by
  `render::BlendFactor` and `BlendOp`), Z test and write on with
  greater-or-equal and the alpha function "greater" (`course.h`'s `kZFunc`,
  `kAlphaFunc`: FramePasses' state head 1 before every course key), the
  alpha test's enable and reference from the record into the material
  block; `SceneDraws::DrawList` builds the pipeline from `Draw::state`.
- **The textures:** stages 0 and 1 the group's layer classes, stage 2 the
  record's game texture, stage 6 the record's environment cube
  (`GroupDraw::environment`, sampler fixed as head 1's), stages 8-11 from
  `course_frame` (the car scene's `ProjectionChunk` and `SharedTextures`
  note their texture by key; resolved per camera pass at the hand-over,
  `course_draws::HandOver`). Stages 0-3 take the record's address modes,
  mip filter, anisotropic filters with MaxAnisotropy 3 (the game's table:
  `draws::Texture::max_anisotropy`) and the shape's LOD bias (`lod_bias`).
- **The bridge removed:** `scene_programs::Learn`/`Learned`/`Find` and the
  replay's shader lookup's call, `RenderState::from_replay`,
  `TextureKind::kReplayStage`, `--scene_check_blocks`,
  `--scene_layer_samplers_from_replay`, `--scene_course_no_alpha_test`
  (back since as a debugging aid, `draws/course_draws.cpp`),
  the AlphaSeen log, the 28 ported programs (`draws::Program`'s
  `kCourse<hash>` entries, the old `compile_scene.py`,
  `scene/scene_interface.glsl`, `scene/vertex.glsl`), and the
  replay-compatibility slots `pass::kNdcOffset` and `lights::kReaderScales`
  (the pass block is 12 slots, the lights block 89). Kept for checking:
  `--scene_course_draws_only=<text>` (matches "<kind> pair <n>", e.g.
  `lit_projected`), `--scene_course_draws_black`.
- **Checked** (attract races, `--merge_draws=true
  --interpolate_draw_state=false --max_fps=30`, frame dumped at a tick, with
  and without `--scene_course_draws`; pixels differing by more than 0.02):
  tick 240 0.00% (largest difference 0.0044, on 0.7% of pixels), tick 450
  0.01%; our draws cover ~29% of the frame at tick 240 (signs, buildings,
  lamps, curbs: seen with `--scene_course_draws_black`); no draws skipped,
  0 error lines. The 4.4% left by the bridge was the anisotropic
  filtering (now carried). Pairs seen in those races: 2000, 2002, 2005,
  2007, 2014, 2025, 2028, 2030; the others' programs are compiled but not
  yet seen drawn.
- **Left** (then; the D3D11 backend has drawn our course since, under Wine,
  and the kindless groups were done in step 5): the D3D11 backend not run with our course draws (built for
  Windows; the HLSL compiles, the stages' interpolators link by location as
  spirv-cross writes them, untested); the samplers 8-11's address modes
  (left at 0, repeat; the game's chunks don't set them, the pass's state
  head does); the kinds' pairs not yet seen drawn (a longer race or other
  courses); the course's groups with no kind (their vertex shaders are to
  be read); then step 4.

Interpolation is set aside until step 5. Tested on this PC first (attract
races, frame dumps), then measured on the Windows 7 PC through the runner.

### Step 5, the course (2026-12-18)

Part 1's course unit: every course shape a course pass draws goes through
our lists; nothing of it reaches the command list. `--scene_course_draws`
is gone: our course draws are on whenever the meshes exist (since the
course's last draws, below, always).

- **What moved:**
  - `SceneryModel::DrawShape` (`scenery_lists/model_draws.cpp`): a shape
    whose view-projection is the current course pass's
    (`course_frame::MatchesCurrent`), with the identity world and no pixel
    c76, is gathered by `GatherShapeDraws` (the recorder's data and order,
    no command writes: the frame words, c13, the pixel values, blend, alpha
    test, cull, the provider's textures with their animations, samplers,
    environment textures, offsets) into our draws, both groups. Each group
    with draws is handed to the render queue as one entry holding its
    list's marker (`SceneListEntry`: step 4's marker chunk, one kind-4
    item) at the group's key and sort depth (the product's c3.z, group 0
    negated), where its chunk went. No `RecordObject`, no lights chunk, no
    depth pre-pass (our color draws write the depth).
  - **Lone materials:** the materials not in a merged group (animated
    textures, groups of one, more than 3 textures) are drawn alone from
    the shape's copy (`scenery_batches::MaterialMesh`: their triangles in
    the copy's vertices), with the game's textures at stages 0 and 1
    (layer 0 of their array views), and a material block of their own
    (`material::kTexOffsets`, c9.xy and c10.xy; `kAlone` tells the vertex
    shaders to read the offsets there and layer 0, not the vertex's layer
    words). Materials the copy doesn't hold (group 1's: the recorder draws
    the copy's streams for both groups) or with no triangles draw nothing,
    as the recorder's copy draw.
  - **The pairs without a kind:** 2049-2054 and 2031-2034 share
    `vertex_color`'s 2001-2006 variants; 2039/2046 and 2041/2048 are
    `vertex_color` with two textures; 2027, 2035/2042, 2036/2043,
    2037/2044, 2038/2045 and 2040/2047 are `vertex_color_world` (now with a
    one-texture path: `TWO_TEXTURES`), with the point lights or the
    environment cube (`draws/course.h`'s `ProgramOfPair`). These cover the
    point-light and projected-texture pixel shaders the replay still drew.
  - `DrawSetLists` (`course_scenery/collect.cpp`) now sets up its pass's
    blocks (`course_frame::OnPass`), so its lists' shapes are ours too.
- **Checked:** attract races (`--merge_draws=true
  --interpolate_draw_state=false --max_fps=30`). At tick 300 the dump's
  `draws.txt` has none of the course's lone-material or kindless shaders
  (192 draws left, from 363 before), 0 shapes recorded as before, 0
  draws refused, 0 error lines. 150 frames from tick 300 against the
  baseline before the swarm: 61 frames differ, by at most 272 px, all
  small dots on the barrier: its reflectors, still drawn by the replay
  (below) on surfaces that are now ours, so their depth differs in the
  last bits (the same cause as in "The flicker"; it was 11 frames when only
  the groups were ours). The same in two runs (deterministic).
- **Left after this unit:** see "Step 5, the course's last draws" below:
  every item listed here then has moved.

### Step 5, the course's last draws (2026-12-18)

Part 1's unit for what the course unit left. Nothing of the course's
shapes, the course set's model, the minimap's map or the velocity pass
reaches the command list.

- **Meshes whatever `--merge_draws` is** (the user's call: grouping is the
  default now): `scenery_batches::Build`, `CopyOf` and `Find` no longer
  check `--merge_draws` (and `--scenery_batches` is gone);
  `course_draws::Enabled()` is always true; the vertex arena always has the
  merged range (320 MB). `--merge_draws` now switches only the cars' parts
  and the light trails. With `--merge_draws=false` the dump's `draws.txt`
  holds the same draws as with it on.
- **Shapes that aren't a course pass's own** (`SceneryModel::DrawShape`,
  `Model::DrawShape`): a shape under another view-projection, with a world
  other than the identity, or with a range of its own gets a pass block of
  its own (`course_frame::LoosePassBlock`: the current pass's values, or
  zeros and a color scale of 1 when no pass is set up, with world x
  view-projection as the view-projection and VS c86 from the range, as the
  recorders set it, or as they put it back from `0x8265ED20`), and the
  current pass's lights or an empty lights block. Its Z, alpha blend and
  alpha function are the state head's that comes before its key
  (`course_draws::HeadBefore`: `FramePasses::Record`'s heads 1, 2, 5, 6,
  16 and 17). Kinds that read the vertex's position as a world position
  (lights, reflections) take only an identity world (none met). This
  covers the point lists (`PointListDraw`, pair 2000), the minimap's map
  and the course set's model.
- **Pixel c76:** every draw carries it in `material::kPixelC76`: the
  shape's, else the value the recorders put back (`0x8265ED30`).
- **A model's own shader pair:** its shaders' microcode hashes pick a pair
  of ours (`course::PairOfShaders`). The one met is the minimap's map
  (VS `0F5D4997`, PS `7436AD1E`, the step 4 notes' "fog"): `Kind::kFog`,
  pair 3000, `course_fog.vert` and `.frag` written by hand (the clip
  position, a fade `(far - w) / (far - near)` raised to at least
  `fogColor.w`, the vertex color times c13 mixed toward `fogColor`).
- **Shapes without a plan's copy** (a model not loaded as the course's):
  `scenery_batches::OwnCopyOf` makes a mesh from the shape's own streams
  and its material block's triangles at its first draw, kept while its
  streams and block stay the same, dropped with its model. Skinned shapes
  are still refused: their positions are written per draw.
- **Draw hooks** (vtable slot 1, never anything but the empty function in
  play): called as the recorders call them, with c13 in a scratch block and
  the blend mode at the frame's +80, read back after.
- **`Model::DrawShape`:** `GatherModelShapeDraws` reads what
  `ModelRecordShapeChecked` records (c13, c63-c67, the models' blend table,
  the alpha test, the provider's textures, the environment textures) into
  lone-material draws from the shape's copy; both groups handed to the
  queue as markers at the recorder's keys and depths.
- **The velocity pass** (keys 116 and 119, pair 32, VS `77CF7A54`, PS
  `ECCA4F5E`): `Scenery::DrawArea`'s depth draws there take the shadows
  system's path (`IsShadowKey`) with the `kVelocity` variant
  (`shadows/velocity.vert` and `.frag`: the position now and under the
  last frame's view-projection, written as the screen motion times 0.25
  plus 0.5). The motion blur's chunk (`post_effects/record.cpp`) no longer
  records the VS c100 upload (`shadows::SetOldViewProjection`) nor pair 32;
  its targets, Z states, clear to `0x80808000` and resolve are
  `draws::frame::Chain` passes at the same keys.
- **Checked:** attract races (`--merge_draws=true
  --interpolate_draw_state=false --max_fps=30`, and one with
  `--merge_draws=false`): 0 error lines; at tick 300 `draws.txt` holds 30
  draws (57 before this unit), none with PS `ECCA4F5E`, `7436AD1E` or
  `92355BEB`, nor any course shape; a log of every shape still recorded
  by `SceneryModel::DrawShape` and `Model::DrawShape` showed none. 150
  frames from tick 300 against the baseline: no frame differs by more
  than 7 scattered pixels.
- **Not moved here: the replay draws PS `B0F0ACD4` (`00000141.part`),
  `0E7B2A6B` (`00022805.xpu`) and `F3C0D413` (`00000893.part`)**: they are
  the cars' parts' blended groups (lamps and glass, blend `0x0106`
  additive and `0x0706` alpha), recorded by `car_draw`'s
  `ModelDrawRecorded` and `ModelDrawOurs` ("a group with a blended
  material is still recorded"), with car programs already. They're the
  cars' unit's files (`car_draw/car_draw.cpp`, `draws/cars/cars.cpp`),
  edited by it at the same time, so they were left to it. The other draws
  left in `draws.txt` (PS `76DEE068`, `BDEC67D7`, `ADC9112A`) are blended
  too, outside the course.
- The point lists' own vertex format and the paths a race doesn't take
  (the front end's models, skinned shapes) were judged by reading: a point
  list's object is a scenery shape with a copy, drawn as above.

## Step 2's design

What exists (2026-12-17): `gpu::Backend` binds a draw's uniform data as four
blocks (slots 0-3: the draw constants, the vertex floats, the pixel floats,
the bools and loops) at offsets in one buffer, `BindResources`. The replay
writes every draw's blocks into a per-frame ring (`Passes::State`); D3D11
copies them again at each bind (`Backend::BindResources`: a map and memcpy;
without offsets on D3D11.0, `BindBlocksWithoutOffsets`, into per-slot
buffers). Vulkan describes each buffer once (`DescribeConstants`, a
descriptor set with four dynamic uniform buffers) and binds offsets. Two
wrappers forward every call: the D3D11 submit thread
(`gpu/d3d11/submit_thread.*`) and the tick replay's `KeepingBackend`
(`native/kept_frame.*`).

**Blocks that stay on the GPU** (the backend):

- `Block* CreateBlock(uint32_t size)`, `UpdateBlock(Block*, data, size)`
  (from this frame on, the new contents), `DestroyBlock`, and
  `BindBlocks(pipeline, vertex textures, pixel textures, Block* const
  blocks[4])` in place of `BindResources` for our draws.
- Vulkan: blocks are slots in one persistent host-visible arena described
  once; a block has a slot per frame in flight plus one, and an update
  writes the next slot (the GPU may still read the last), so binding is the
  same one descriptor set with four offsets. Unchanged blocks keep their
  offset: nothing is written.
- D3D11 (11.0 and 11.1 alike): a block is its own `ID3D11Buffer`, updated
  with `UpdateSubresource` (the driver keeps frames in flight apart), bound
  as it is (`VSSetConstantBuffers`); no copy at bind. Binds where the four
  buffers are the same as bound are skipped (most of a pass's draws share
  the camera and lights).
- The submit thread forwards them in order (an update's bytes copied into
  its queue); `KeepingBackend` records binds by block (an in-between frame
  binds the blocks as they are then: interpolation is set aside).

**Our shaders' four blocks:** 0 the camera (per pass), 1 the object
(transform; per object, or none for the course), 2 the lights (per frame),
3 the material (per material, set once at load). Bindings `b0`-`b3` in
HLSL and `set = 1, binding = 0-3` in GLSL as the game shaders', so the
pipelines' layouts are shared; written in `native/glsl/` (a new folder,
`scene/`), compiled to SPIR-V and HLSL by the tools the hand-written
shaders use.

**The hand-off from the game thread:** the game's draw code runs on the main
thread and the render thread draws later; today the command list carries
everything between them. Our own hand-off, the scene packet, goes with the
same frame:

- resources registered once by their owners: meshes (vertex and index data
  uploaded at load into GPU buffers, a vertex layout), materials (their
  block's contents and textures), with handles;
- per tick, written by the game's draw code: the values (each pass's
  camera, the lights) and each pass's draw list (mesh, range, material,
  object block, render state);
- the render thread, at the frame's start, updates the blocks whose values
  changed (compared with what it last sent) and keeps the lists for the
  markers.

**The marker:** a moved system records one command 7 item of type 0x44
(after the merged objects' 0x40 and the car parts' 0x42, `render/state.cpp`)
where its draws were, carrying its list's number; `Passes` draws that list
into the pass then open (its targets, viewport and scissor), with our
pipelines (keyed by our shaders, the render state and the target's format).

## For whoever continues

**A system counts as moved only when nothing of it records into the command
list** (the replay's `draws.txt` at a race tick holds none of its shaders,
and its recorders' front-end paths are read). Step 4's swarm stopped short of
that and listed the rest as "left"; it was merged as done, and the ~510
draws a frame still replayed were found only at step 5 (2026-12-18). Check
this before merging any unit.


- **Where it stands (2026-12-17):** the plan above; step 0 done (numbers
  under "Progress", tool `--log_constant_churn`,
  `src/debug/constant_churn.cpp`, fed from `native/kept_frame.cpp`'s two
  bind paths and `Passes::State::GetShader`); step 1 (mapping the course)
  mapped by reading (in "The course's uniform data" below; its open
  questions listed there).
- **Step 2's first part done:** the backend's blocks (`gpu::Backend::
  CreateBlock`, `UpdateBlock`, `DestroyBlock`, `BindBlocks`;
  `gpu/block_arena.*` for Vulkan, a constant buffer per block on D3D11),
  built, unused so far.
- **Step 2's path works (2026-12-17, Vulkan, this PC):** our draws go
  from the game thread to the render thread and into the replay's pass.
  - `src/draws/draws.h`: the game thread's packet (block updates, meshes,
    draw lists), handed over beside `Renderer_OnListHandedOver` and taken
    at `Renderer_OnReplayStart`.
  - The marker: command 7, stage 1, type 0x44 (`render/state.cpp`,
    `render::SceneMarker`).
  - `native/scene_draws.*`: the render thread's side, owned by `Passes`
    (`Passes::BeginScenePacket` after the backend's `BeginFrame`,
    `Passes::DrawSceneList` at a marker: the bound targets' pass, the
    game's viewport, our pipelines).
  - Our programs: `native/glsl/scene/` (compiled by `compile.sh`).
  - `--scene_test_draw`: a pink quad sliding in the main view (its marker
    recorded with the merged course's group draws); seen in an attract
    race, its list drawn in the main view each frame (logged). Not yet run
    on D3D11.
  - `src/scene/` is the game's own Scene class, not this.
- **Step 3 (the course) wired, not yet right (2026-12-17):**
  `--scene_course_draws` (off; needs `--merge_draws=true`) draws the
  course's merged groups with our programs and blocks. Its pieces:
  - `src/draws/course.h`: the contract (the pass block 0, lights block 2,
    material block 3, their slots; the 88-byte vertex layout).
  - `src/draws/course_meshes.*`: each merged shape copy as a host-order
    mesh in that layout, queued at load (loader thread), made at
    `draws::HandOver` (main thread); layers, offsets and group indices
    written into it as groups are made (`scenery_lists/batches.cpp`).
    `SceneDraws::BeginPacket` uploads a packet's meshes and updates from one
    staging buffer, merging overlapping updates (Vulkan doesn't order
    copies among themselves).
  - `native/glsl/scene/compile_scene.py`: the 28 course shader pairs (the
    hand-written `model.vert` and `materials/course*.frag` with
    `scene_interface.glsl` and `scene/vertex.glsl` standing in for the
    replay's interface) into `native/generated_scene_course*.h`;
    `native/scene_programs.*` finds and describes them. Run it again after
    changing `course.h`.
  - `src/draws/course_frame.*`: blocks 0 and 2 per camera pass from the
    game's values at the pass's set-up (hooks in `course_scenery/`,
    `car_scene_draw/scene_draw.cpp`, `cameras/cameras.cpp`), updated at the
    hand-over only when their bytes change.
  - `src/draws/course_draws.*`: `SceneryModel::RecordShape`'s group draw
    (`scenery_lists/model_draws.cpp`, the `record` lambda) gathers the
    shader objects, material words, textures and sampler states, and puts
    our list's marker where the group's marker and draw were. A material
    block a group (`Group::material_block`, reused through a free list).
  - `native/scene_draws.*`: textures and samplers (layer class arrays, game
    textures by object), resolved before the pass opens.
  - **Bridges still on the replay** (removed 2026-12-18, "Step 3's
    state"): the
    program is learned from the replay's shader lookup by the pair of
    shader objects (`scene_programs::Learn`; a pair's first draws stay
    with the replay); the pipeline state (cull, depth, blend, write mask:
    `RenderState::from_replay`) and the stage 6 (environment) and 8-11
    (projector and shadow) textures are the replay's at the marker
    (`TextureKind::kReplayStage`). The alpha test's function is assumed
    "greater" (4, what the replay has at every course marker logged);
    anisotropic filtering is plain linear (no `max_anisotropy` in
    `draws::Texture` yet).
  - **State:** the first attract race drew nearly every group ours
    (logged), the geometry in place, but some surfaces show another
    texture's or a flat color (signs, a building) and black patches by
    the curb; ~26% of pixels differ from the replay's frame at the same
    tick. `--scene_course_draws_only=<text>` limits ours to programs whose
    name contains it, to find which are wrong.
  - **Narrowed (later on 2026-12-17):** one race per vertex shader with
    `--scene_course_draws_only=vs_<hash>`, against a run without our draws
    (dumped at tick 240): `vs_0AA13C6A`, `vs_4044B298` and `vs_6C30284C`
    match (0.03% of pixels, run-to-run noise; maybe little of theirs on
    screen); `vs_1DA94D62` (signs: 9%), `vs_E76C7F59` (buildings, lamps:
    9.5%), `vs_86F28F82` (4%) and `vs_6B79546E` (3.5%) don't. In
    `vs_E76C7F59`'s frame whole wall panels are missing (the sky shows
    through) and other walls are lit differently. Ruled out:
    - the UV sets (every course vertex shader reads TEXCOORD0 first, as
      ours assume: the shader objects' fetch records, logged by
      `scene_programs::Learn`);
    - the vertex data (`course_meshes` logs a few vertices after their
      layer words: positions, UVs, layers stepping by material, all sane);
    - layer words not written (logged: none skipped);
    - the samplers (`--scene_layer_samplers_from_replay`: the replay's
      stage state and words for stages 0 and 1, no change);
    - the alpha test (`--scene_course_no_alpha_test`: no change);
    - the passes' index regions overlapping (each pass's segments get
      their own region in `Build`).
    Fixed on the way: a texture the replay's stage doesn't have (stage 11,
    the headlight masks) skipped the draw; it takes the replay's white
    placeholder now, as the replay's own draws do.
    Next to check: the depth and blend state at our marker against the
    replay draw's own (a log of both for one group), the group's index
    range against the replay group's index buffer, and the pixel output
    with debugging colors (layer, UV) from our shaders.
  - Found on the way, not ours: in `RecordShape`'s `record` lambda the
    parameter `group` (the merged group's pointer) hides the function's
    `group` (the shape's group number), so `if (group == 0)` there tests
    the pointer: render states 96 and 100 (the alpha test) are set for
    every unmerged material whatever the shape's group, and never for a
    merged group's draw (it keeps the state before it).
  - **Found and fixed (2026-12-18):**
    - The wrong textures (signs turned 90 degrees, the TRD sign showing
      another part of its image, black road lines and curb): half-float
      pairs (UVs, normals, tangents) were copied with x in the high 16
      bits. The course's streams use the 8-in-32 swap, which leaves a
      pair's first half high; the replay's fetch puts it back through the
      declaration's component order. `course_meshes`' `HalfPair` swaps
      the halves (any pair read with the 8-in-32 swap). With it, a frame
      with interpolation off differs from the replay's on 4.4% of pixels
      (edges, ~0.2% on later frames of the same run), from 26%.
    - The `group` shadowing above: fixed (`RecordShape`'s lambda takes
      `merged`; `group == 0` is the shape's group again, as before merged
      objects). The replay's frame is unchanged by it (0.02%).
    - Packets paired with their lists: `Renderer_OnReplayStart` takes a
      packet only for a list handed over (`draws::Take` with the list it
      pops), and every marker carries its packet's serial
      (`draws::PacketSerial`, the marker's second word); a marker meeting
      another packet is logged and not drawn (none seen).
    - The depth bias at our lists, set as the replay sets it (no change in
      frames).
    - Interpolation (the user saw course pieces flicker at 144 fps): our
      pass and lights blocks hold the tick's camera and lights, the
      replay's draws are blended. `SceneDraws::LiveBlock` makes a copy of
      each a frame with the replay's constants at the marker
      (`kReplayParts`: c0-c3 and the others `--scene_check_blocks` found
      equal with interpolation off), and with `--tick_replay` notes their
      sources (`KeepingBackend::NoteOwnBlock`); in-between frames rewrite
      the copies patched at their amount before drawing (`DrawKept`). A
      bridge on the replay like the others: interpolation on our path is
      redone later.
    - Diagnostics added: `--scene_check_blocks` (each course draw's pass,
      lights and material blocks against the replay's constants at its
      marker, and the replay stages' texture words), `--scene_course_draws_black`
      (our draws drawn black, to see which objects are ours).
- **Step 3 done (2026-12-18):** "Step 3's state" above: hand-written
  shaders by kind, the program, state and textures from the game thread,
  the bridges above removed; the frame matches the replay's (0.00-0.01% of
  pixels).
- **Next** (then): what's left in "Step 3's state", then step 4. Steps 3
  to 7 are done since (the Progress log at the end).
- **Testing:** on this PC (Linux): `itc_recomp/tools/attract_race.sh <s>
  [flags]` (attract races with `--replay_filters=false`). (`--merge_draws`,
  named in the checks of this page, no longer exists: the course is always
  merged, and the flag was removed 2026-12-19.) The Windows 7 PC
  (D3D11.0, where the constant copies cost most) through the runner
  (`docs/archived_docs/windows.md`, "The Windows 7 runner"); its logs are written locally
  and moved after a run (logging over the share made the game hitch).
- **Related state on this branch:** frame pacing on Windows 7 with vsync
  (`docs/archived_docs/known-issues.md`, "Microstutter while driving" and "Left on the
  Windows 7 PC"); per-frame costs `--log_frame_costs` (a tick frame ~6.5 ms
  on the render thread there, an in-between ~2 ms, when in-between frames
  were drawn from the kept frame); D3D11 call timing
  `--log_d3d11_stalls`.
- **Interpolation is set aside until this is done** (the user's calls,
  2026-12-17): it's built on the command queue, so it may break as systems
  move, and isn't worked on or kept working meanwhile; it's redone on the
  new path afterwards. Test without it where it gets in the way
  (`--interpolate_draw_state=false`, `--max_fps=30`). Since step 5 it's
  deleted (and the flag with it), and step 7's delta time took its place.
- **Terms:** say uniform blocks and vec4 slots of a shader's constant
  array, not the 360's "registers" (the user's call).

### The flicker (2026-12-18)

With our course draws on, triangles popped in and out (whole parts of
facades, deterministic: the same frames in every run). The game draws the
course's depth in a pre-pass (`SceneryDrawShape`'s depth_too) and its color
after with "greater or equal"; the pre-pass was still the replay's (the
game's shader), the color ours, and the two positions differ in the last
bits, so whole distant triangles failed. Found with 150 consecutive frames
dumped with and without our draws (`--tick_replay_dump_frames=150`, the
same tick) and compared frame by frame (84 of 150 frames differed), then
one kind at a time (`--scene_course_draws_only`) and the depth test forced
(`--scene_course_z_func=7`). Fixed: with our course draws on, the pre-pass
skips every material whose color draw is merged (`RecordShapeDepthCheckedAt`'s
`color_joined`); their color draws (ours, or the replay's merged ones)
write the depth themselves. After: 11 of 150 frames differ, by small dots
at most (the barrier's reflectors, drawn by the replay on our surfaces:
the same last-bits difference; they go when their system moves).

## The other systems

Mapped the same way (cars, shadows and projections, sprites and
billboards, the HUD and UI movies, post effects) in
`docs/archived_docs/shader-rework-systems.md`.

### Step 4's groundwork (2026-12-18)

The shared pieces the five systems use, so each system's work adds its own
files and fills its own slot (paths under `itc_recomp/src/`):

- **Program families:** `draws::Program` has a value a system (`kCars`,
  `kShadows`, `kSprites`, `kUi`, `kPost`); a draw names its family there
  and its program within the family in `Draw::variant` (packed as the
  system likes: its kind and switches). On the render thread
  `SceneDraws::GetProgram` makes a family's programs the first time a draw
  needs one, through `scene_programs::DescribeFamily`, which calls the
  system's `scene_programs::<system>::Describe(variant, FamilyProgram&)`
  (`native/scene/<system>.cpp`). `FamilyProgram` holds the two
  `gpu::ShaderDesc`s, each pixel texture binding's game sampler stage (its
  fetch words' stage; the binding's number by default) and a name;
  `scene_programs::FillShaders(p, kHlsl, program)` fills the shaders,
  textures and samplers from a generated program, the system adding its
  vertex input.
- **Shaders:** `native/glsl/scene/compile_scene.py [system ...]` compiles
  every system that has programs, each from its own module
  (`native/glsl/scene/systems/<system>.py`: its contract's defines and its
  programs, each a vertex and pixel source with defines; `course.py` is the
  model), into `native/generated_scene_<system>.h` and `_hlsl.h`
  (`native::scene_<system>::kPrograms`, with each program's vertex
  locations and pixel textures: count, cubes, plain 2D). A system's
  shaders go in `native/glsl/scene/<system>/`.
- **Draws:** `Draw::topology` (a `gpu::Topology`), non-indexed draws
  (`index_count` 0: `vertex_count` vertices from `base_vertex`), a
  per-draw `Draw::scissor` in the game's pixels (scaled as the viewport;
  width 0 the whole target), and frame meshes (`draws::FrameMesh`: vertices
  the CPU builds every frame, indices optional, gone with the packet;
  uploaded in one buffer a packet).
- **Markers:** `draws::kMarkerCommand` (the 0x44 marker's command word, its
  vec4 the list's number and `PacketSerial()`), and
  `scenery_lists::RecordSceneListMarker(list)`: a chunk holding only the
  marker, to hand to the render queue at a bucket and key where a system's
  chunk went.
- **Flags and hand-over:** each system's `--scene_<system>_draws` (off;
  `draws::<system>::Enabled()`; gone since step 5, our draws being the only
  path), and `draws::<system>::HandOver()` called
  by `draws::HandOver` before the packet goes.
- **Build:** `CMakeLists.txt` takes `src/draws/*/*.cpp` and
  `src/native/scene/*.cpp` by glob: a system adds files without editing
  it.
- **Blocks:** numbers from `draws::NewBlock`, slots fixed in the system's
  contract header. The course's pass blocks (`course_frame::BlocksFor`,
  block 0: view-projection, view, eye, range, flags) exist for the camera
  passes the course draws in; a system can bind them where they fit.

Each system owns (and only it edits):

| System | Game thread | Render thread | Shaders | Flag |
|---|---|---|---|---|
| Cars | `draws/cars/` (`cars.h`: `Enabled`, `HandOver`) | `native/scene/cars.cpp` | `systems/cars.py`, `scene/cars/`, `generated_scene_cars*.h` | `--scene_cars_draws` |
| Shadows | `draws/shadows/` | `native/scene/shadows.cpp` | `systems/shadows.py`, `scene/shadows/`, `generated_scene_shadows*.h` | `--scene_shadows_draws` |
| Sprites | `draws/sprites/` | `native/scene/sprites.cpp` | `systems/sprites.py`, `scene/sprites/`, `generated_scene_sprites*.h` | `--scene_sprites_draws` |
| HUD and UI | `draws/ui/` | `native/scene/ui.cpp` | `systems/ui.py`, `scene/ui/`, `generated_scene_ui*.h` | `--scene_ui_draws` |
| Post effects | `draws/post/` | `native/scene/post.cpp` | `systems/post.py`, `scene/post/`, `generated_scene_post*.h` | `--scene_post_draws` |

The game's draw code each system changes (its recorders, in the
subsystems' own folders) is its own too; shared files (`draws/draws.*`,
`native/scene_draws.*`, `native/scene_programs.*`, `native/passes.cpp`,
`scenery_lists/model_draws.cpp`) take only small additions, each in its
own place.

### Step 5 in detail (2026-12-18)

The goal: the game records nothing into the 360 command list; the command
list, the render queue and the replay (`render/state.cpp`'s command
handling, `native/passes.cpp`'s replay, `graphics/replay_commands.cpp`)
are deleted, and the renderer draws each frame from our packet alone.

At the start, with every step 4 flag on, the replay still draws ~510 draws
a race frame (one dump at tick 300), and these still record into the
command list: the course's materials without a kind (~440: the
point-light and projected-texture shaders), the cars' leftovers (lamps,
glass, interior, other groups, the depth pre-pass), the shadow and
projection passes not moved, sprites and screen objects, the UI movies'
drawer draws, the minimap, the power graph, the post effects not moved,
the fog, and the frame's structure itself: `frame_passes/`,
`frame_driver/`, `mode_tick/`, `scene_target/`, `cameras/` (targets,
clears, resolves, viewports, the passes' order) and the lifted code that
still calls `CommandList::AllocateSlots`.

Two parts:

1. **Everything moved** (a swarm, one unit a system, each in its worktree):
   every recorder in the unit's files draws through `draws::` lists, so
   nothing of the unit reaches the command list, in races and the front
   end alike. Units: the course (the missing kinds), the cars, the shadows
   and projections (with the headlights), the sprites (billboards, screen
   objects, the minimap, the power graph), the UI movies and font, the post
   effects (with the scene target and the fog), and the frame's structure:
   our own passes in the packet (`draws::` passes: target, clear, viewport,
   resolve, in the game's order), replacing the render queue's buckets and
   the markers' placement. Lifted recorders go with the unit whose
   function calls them. The step 4 flags are removed: our draws are the
   only path.
2. **The queue removed** (after the merge): the command list, the render
   queue, the 0x44 marker, the replay and their flags deleted; the render
   thread walks the packet's passes and draws their lists. Interpolation's
   draw-state code goes with the replay (step 7, delta time, replaces it).

The check: an attract race's 150 frames from tick 300 against the
baseline before the swarm (`--merge_draws=true --max_fps=30`), and the
menus by the user.

### Step 5's state (2026-12-18)

Part 2 done: the renderer draws each frame from our packet alone. Nothing
records into the 360 command list any more, and the command list, the
render queue's command handling and the replay are deleted.

- **The frame's order in the packet** (22de2ed2): where a list's marker
  chunk went to the render queue, the game thread opens a chunk of our
  lists (`draws::NewChunk`, `OpenChunk`, `ChunkAdd`, `CloseChunk`), and
  `RenderQueue::Add` records its place (queue, bucket, key, sequence:
  `draws::AddPlace`; refused at buckets of 1024 and up, as the game's pass
  lists have; no cap on places, as the old Add had none, which the first
  try got wrong: a cap of 4,096 dropped the course's reflector dots).
  `RenderQueue::Replay` calls `render::DrawQueue`, and the render thread
  sorts the queue's places by bucket, key and sequence as the queue did
  (`Passes::DrawQueue`) and draws their lists. The release list loop stays
  (game object lifetimes). Measured before: every chunk handed to the queue
  was all 0x44 markers or one link to such a run; 0x40 and 0x42 never.
- **Interpolation's draw-state code** (10913d32), built on the replay:
  `native/kept_frame.*`, `interpolation/blend_state.*`,
  `interpolation/glow.cpp`, the in-between frame log, the constant churn
  log, and the flags `--interpolate_draw_state`, `--tick_replay`,
  `--force_even_frame_pace`, the blend state's and glow's flags (gone from
  `itc.toml`, the launcher and the tools). Races still pace to `--max_fps`
  with render-only passes; frames above 30 fps repeat the tick's frame
  until step 7. `--tick_replay_dump_frames` now dumps each drawn frame.
- **The replay** (f98ad993, f533dc15): the queue's chunk walk and pass list
  sorting, the command handlers and single commands
  (`graphics/replay_commands.*`, `hooks/replay_commands.*`,
  `graphics/single_commands.*`, `hooks/single_commands.*`,
  `graphics/inline_draws.*`), the replay stats, `Renderer_OnCommand`,
  `Buffers_OnCommand`, `render/state`'s shaders, constants, bindings and
  markers, `native/passes.cpp`'s draw path (5,131 lines to ~1,000: pipelines,
  constant rings, texture sets, shader lookups, draws.txt, draw IDs, the
  dump's per-pixel-shader steps), the translated game shaders
  (`shader_ports`, `port_spirv`, `generated_game_shaders*`,
  `generated_layer_shaders`, `game_shader_ports.h`, the D3D11 precompile)
  and the vertex arena (its model page give-back kept as
  `native/model_pages.*`), with ~25 diagnostic and toggle flags. The
  library's inline and indexed draws and `PassList::Add` are named stops;
  the front buffer resolve and `Device::Resolve` moved to
  `hooks/video_output.cpp` (`--native_front_buffer_resolve`).
- **The command list** (3c268329, 7e556aea, 1658995d): `src/command_list/`,
  `hooks/command_list.cpp`'s bodies, `CommandList::AllocateSlots`, the room
  checks (`MarkersFit`, `ChunksFit`, the post effects' and scene target's
  `Room`/`Ready`, `CanRecord`...) and their fallbacks, the `command_list`
  parameter of `draws::frame` and the marker helpers, ~2,600 lines of old
  recorders in `scenery_lists/model_draws.cpp`, `car_draw/part_batches.cpp`,
  and `--native_command_list`, `--native_allocate_slots`,
  `--log_slot_callers`, `--log_recording_by_pass`. `Scene::Scene` no longer
  allocates the list (its +8 object keeps its vtable and zeros);
  `Scene::Update` no longer flips it. Functions never reached in play that
  wrote the list are named stops (`base::Unreached`, logs and aborts): the
  ten CommandList entries and `CommandList::Init`, `RecordObject`,
  `RecordSceneLights`, `Model::RecordShape`, `RecordShapeDepth`,
  `SceneryModel::RecordShape`, `Model::RecordMaterials`, the scene lights'
  projectors and directions, `Accessory::RecordEntry`, `DrawShape` and
  `DrawShapes`, `821356B0`, the lifted kind-1 primitives (`8217C4C0`,
  `8217A758`) and debug text (`8258BFA0`, `8258C0B8`), and
  `FramePasses::RecordConstants`/`RecordSamplers`. A live draw refusing a
  material logs "not drawn" (first 10).
  Since 2026-12-18 (on `accessory-draw`), `Accessory::DrawShapes` is no
  longer a stop. It was reached on a save with a car that has interior
  accessories, through `SceneInterior::Draw` and `Accessory::Draw`. It is
  now ours (`hooks/scenery_lists.cpp`,
  `scenery_lists::AccessoryDrawShapes` in `model_draws.cpp`), and each
  shape goes through `AccessoryDrawShape`: the group keys are raised by the
  shape's +436 (each at most 682), and the groups are drawn through
  `Model::DrawShape`'s path (`ModelDrawShapeGroups`), from the
  view-projection and world matrix `RecordObject` and `RecordSceneLights`
  used to read. There is no depth pre-pass. `Accessory::DrawShape` and
  `RecordEntry` stay stops, but nothing calls them now.

Left: `schema/command_list.h` (the lifted originals and batch_020 use it);
the pass lists the render queue makes and destroys; the shader port tools
(`glsl/compile_game.py`, `tools/shader_port/`) still write the deleted
generated headers; `scene_frame::Apply` ignores the vertex shader, pixel
shader and constants ops whose recorders stay; `Buffers_OnDrawnRange` has
no callers; the D3D11 backend's `SetShaderListener` and `generated_id_frag*`
are unused.

The check, an attract race's 150 frames from tick 300
(`--merge_draws=true --max_fps=30 --native_renderer_dump_at_tick=300
--tick_replay_dump_frames=150`) against the flicker baseline
(`out/flicker/base`), pixels whose largest channel differs by more than 0.1:
the build before part 2 gives 51 frames differing, at most 39 scattered
pixels; after each of the four parts the same 51 frames with the same
counts, 0 error lines, the race at 30 ticks/s. One run of the last build
gave 11 more frames (the off-ramp chevron's flash out of phase, a band
~30 px tall); the next run gave the 51 again, so that one is timing (the
flipbook steps a tick counter), not the change.

### Step 5's merges, checks and what's left (2026-12-18)

What the lead did:

- **Part 1, round 1:** seven units (course, cars, shadows and projections,
  sprites, UI movies, post effects, the frame's structure), each in its
  worktree, merged into `merged-objects` (up to 8168537c). Conflicts:
  `draws/cars/cars.cpp` (kept `PartReady`/`RecordPartGroup` and the
  shadows' `OnProjectionChunk(const float* matrix...)`),
  `mode_tick/mode_tick.cpp` (the UI unit's, `ColorRectRecordFlat` gone for
  `draws::ui::AddColorRect`). After it: 57 draws a frame still replayed;
  13 of 150 frames differing (at most 274 px).
- **Part 1, round 2:** three units for what was left (the course's last
  draws, the commands left in the frame's structure, the post effects'
  uploads), merged up to d21d51f7. Conflict: `post_effects/record.cpp` (the
  previous view-projection to `draws::shadows::SetOldViewProjection`, no
  upload chunk, `ShaderPair(32)` removed). After it,
  `--log_recorded_commands=300`: 0 commands recorded but markers; 2 of 150
  frames differing (39 and 24 px).
- **Part 2** (one agent, above): fast-forwarded to 4bc04c84.
- **Checked on the main build after part 2:** the same 2 of 150 frames
  (ticks 374 and 413: 39 and 24 px), 0 error lines, 30 ticks/s. A game run
  of almost 3 hours through the menus and garage (itc_7561): it closed
  normally, no error lines, no named stop, no "not drawn", no course draw
  refused. The Windows cross build compiled (not run).

Left:

- **The user's look at the menus and garage** on this build (the run above
  ended cleanly; what was seen not yet reported).
- **A named stop reached in play** (`base::Unreached` in the log) is a
  path still to port to `draws::`.
- **Cleanup:** the shader port tools (`glsl/compile_game.py`,
  `tools/shader_port/`) write deleted headers; `scene_frame::Apply`'s
  ignored vertex shader, pixel shader and constants ops and their
  recorders; unused `Buffers_OnDrawnRange`, D3D11's `SetShaderListener`,
  `generated_id_frag*`; `--filter_ui_sprites` reads nothing;
  `schema/command_list.h` stays while lifted code uses it.
- **Docs:** the README's interpolation bullet (fixed 2026-12-19, e7666883); the
  `docs/functions/` rows for the functions moved, ported or made named
  stops are not yet written (for the user's review).
- **Step 6**, fewer uploads a frame (measured first; done), then **step 7**,
  delta time (`docs/archived_docs/delta-time.md`; done and merged into `main` 2026-12-18,
  `--delta_time`, off by default: without it frames above 30 fps still
  repeat the tick's frame).

### Step 6, the measure (2026-12-18)

`--log_uploads` (`draws/draws.cpp`) logs, every 150 frames, what the game
thread sends the GPU through `draws::` a frame, by kind and by caller (the
callers as offsets in the executable: `addr2line -f -C -e itc 0x<offset>`),
with block updates whose bytes match the block's last ("unchanged") or
another block's ("held by another block"). Textures aren't in it
(`--log_frame_times` has their uploads).

An attract race (`--merge_draws=true --max_fps=30`, 30 s), a frame against
step 0's ~1.45 MB of block copies (~215 KB of it new):

- **~330-500 KB a frame** (~470 KB in a busy stretch): blocks ~295 updates,
  ~385 KB; meshes made ~38 KB (the course's streaming); mesh updates ~48 KB;
  frame meshes ~29 KB.
- **The cars are most of it:** their block pools (`draws/cars/cars.cpp`,
  `Pool::Take` and `Fill`) ~245 updates, ~372 KB a frame. A pool hands out
  its blocks by their order in the frame and skips a send only when that
  slot holds the same bytes, so when the order shifts, unchanged blocks go
  again: ~190 of those updates (~265 KB) send bytes another of its blocks
  already holds (the scene blocks at the hand-over 117 of 121, the per-draw
  blocks 72 of 124).
- The rest: the course's layer words (`course_meshes::WriteLayers`, one
  mesh update a frame, ~44 KB), the sprites' frame mesh
  (`sprites::HandOver`, ~25 KB), the shadows' depth meshes (~9 KB), the post
  effects' blocks (~5 KB), the course's frame blocks (~4 KB).
- No block is sent with the bytes it already holds (0.1 a frame).

### Step 6's car blocks (2026-12-18)

The cars' pools (`draws/cars/cars.cpp`, `Pool`) keep their blocks by their
bytes: a draw hashes its block's bytes (`base::Hash64`, then a compare to
confirm), takes the block holding them if there is one, else a block no
draw took for 8 hand-overs, else a new one. The scene blocks, filled at
the hand-over, are given to their list's draws there (`AddedDraw`). Cars'
uploads ~372 -> ~112 KB a frame (~245 -> ~59 updates); the frame ~470 ->
~240-265 KB in the same stretch of the race.

The check: the 150 frames against the baseline, 13 differing (2 before);
the 11 new ones (frames 2 to 62, up to 272 px) are the tunnel wall's
flashing lights at another point of their flash, the same in two runs; the
cars draw the same. That's the timing-dependent set step 4's check met
("Step 4's state"), not a drawing change.

By the user's call (2026-12-18), no more changes to uploads after this one.

### Step 4's state (2026-12-18)

Done by a swarm of five, one per system, each in its own worktree, merged by
the lead (the HUD's agent was stopped unfinished and its work finished by
the lead). Each system was behind its own flag, off by default (all
removed in step 5, which made our draws the only path; only the
`_black`, `_skip` and log debugging flags remain):
`--scene_cars_draws`, `--scene_shadows_draws`, `--scene_sprites_draws`,
`--scene_post_draws`, `--scene_ui_draws`. What moved, the files and what's
left in each: `docs/shader-rework-step4-<system>.md` (`cars`, `shadows`,
`sprites`, `post`, `hud`).

Found at the merge: a texture of another dimension than its binding (the
car trim's cube program given the mirrors' 2D reflection) bound our white
placeholder, where the replay binds transparent black; the mirrors drew
white. Now our draws bind black there too (`SceneDraws::MakeTextureSet`).

Checks, an attract race, 150 frames from tick 300 against a run with no
scene flags (`--merge_draws=true --interpolate_draw_state=false
--max_fps=30`): course alone 0 frames differ; course and cars 0 in one run,
11 in the next (small dots, at most ~270 px), the same 11 with every system
on, so that difference isn't yet pinned to a system. The HUD on against off:
0. The menus with every system on: fine to the user.

## The course's uniform data

Step 1, mapped 2026-12-17 by reading the code (not yet checked in a run).
Paths under `itc_recomp/src/`; slots are vec4 entries of a stage's constant
array ("cN" in the 360's terms).

**The names are known:** each game shader's D3DX constant table is in
`native/glsl/game/shaders.json` (by `lookup_hash`; the `.vert` files have
`#define`s of the same names). The course's vertex shaders
(`vs_188488ABC9198C5E`, `vs_36FEF714C44C5112`, `vs_E3F7CF8B2ABF2599`)
read only: `matWVPVS` 0-3, `matWorldVS` 4-7, `TexOffsetVS` 9 (E3F7 also
10), `MatColorVS` 13, `matTXVPVS` 70-77, `matPLVPVS` 87-90, `matPLMVPVS`
119-134. Slots 8, 11-12, 14-17 and 100-103 change per tick but these
shaders don't read them (other shaders' data left in the array).

### Writers and update rates

Per drawn shape, every pass (`SceneryModel::DrawShape`,
`scenery_lists/model_draws.cpp:2408`, `sub_82147D88`):

| Slots | Name | Source | Writer | Rate |
|---|---|---|---|---|
| VS 0-3 | matWVPVS | world x the pass's view-projection (pass +144, copied to DrawArea's frame +144) | `Recorder::RecordObject` (`:864`, `sub_825953D0`) | per pass, per tick (camera) |
| VS 4-7 | matWorldVS | the identity for areas; the course set's model: identity plus the eye's translation | same | constant / per tick |
| VS 8 | (eye) | `0x8265ECE0` | same | per tick |
| PS 0-3 | (view) | `0x8265ECA0`, from pass +16 (`course_scenery/draw_area.cpp:131`) | `Recorder::RecordSceneLights` (`:898`, `sub_82595490`) | per pass, per tick |
| PS 4 | EyePos | `0x8265ECE0` (`headlights.cpp:355`, from pass +400) | same | per tick |
| PS 5-7 | DLightDir | `0x8296B950` | `SceneLights::RecordDirections` (`:928`, `sub_8258B980`) | per frame, probably static in a race |
| PS 8-15 | PntLightPos | `0x8296B9E0` (headlights) | same | per tick |
| PS 16-23 | PntLightAtten | `0x8296BA60` | same | per tick |
| PS 24-31 | SpotLightDir | `0x8296BBE0` | same | per tick |
| PS 32-39 | SpotLightCone | `0x8296BC60` | same | per tick |
| PS 40 | AmbientColor | `0x8265ED00` | `SceneLights::RecordProjectors` (`:937`, `sub_82589B58`) | probably static |
| PS 41-43 | DLightColor | `0x8296B980` | same | probably static |
| PS 44-46 | (probably directional specular) | `0x8296B9B0` | same | probably static |
| PS 47-54 | PntLightColor | `0x8296BAE0` | same | per tick |
| PS 55-62 | PntLightSpecularColor | `0x8296BB60` | same | per tick |

Today the camera and lights (9 + 63 vec4s, ~1.15 KB) are recorded again for
every shape in every pass; the headlight arrays are rebuilt by
`Scenery::RecordHeadlightProjectors` on every `DrawArea` (each visible area,
each pass).

Per material (`SceneryModel::RecordShape`, `sub_82146BD0`, `:1971-2300`;
`Model::RecordShape`, `sub_82595550`, `:2667-2825`, for the course set's
model):

| Slots | Name | Source | Rate |
|---|---|---|---|
| VS 9-12 | TexOffsetVS | per texture: xy from the model's +320 float4 table at the record's +208, else (0, 0, 0, 1) (`:2101`) | animated, probably per tick (merged objects already put them in the vertices) |
| VS 13 | MatColorVS | material record +0 | from the model file |
| PS 63 | ? | record +64 (`:2134`) | from the model file |
| PS 64 | ? | record +80, x from `pixel_c64_x` | from the model file |
| PS 65 | MatAmbientDiffuse | record +16, w = `pixel_c64_z` | from the model file |
| PS 66 | MatSpecularColor | record +32 | from the model file |
| PS 67 | ModTexAlpha | each texture's third float (the +320 table, else record +240) | animated |
| VS 86 | (probably a fog or depth range) | (near, far, 1/(far - near), 0), only with a range (the course set's model; `:2229`, put back from `0x8265ED20` at `:2276`) | per draw of that model |
| PS 76 | ? | only when its argument is given (course draws give none; `:2240`, `0x8265ED30` at `:2281`) | |

Depth draws (`RecordShapeDepthCheckedAt`, `:1536`, `sub_825960D0`): PS 43
from `0x8265ED10` (four shadow weights, constant); their shaders come from
the pass's own chunk and reuse RecordObject's VS 0-8.

Projections (one chunk each, ordered by key into the passes, not per draw):

| Slots | Name | What | Writer |
|---|---|---|---|
| VS 119+4k, k 0-4 | matPLMVPVS | other lit cars' headlight projectors (sampler 11 `plmask`) | `Scenery::RecordHeadlightProjectors` (`course_scenery/headlights.cpp:312-321`, `sub_820F34C8`), keys 150 (371 in pass 2) |
| VS 87-90, PS 77 | matPLVPVS, shadowMapSize | the headlight projector into pass w1 (sampler 8 `plshd00`); PS 77 its size | `CarScene::Draw`'s `ProjectionChunk` (`car_scene_draw/scene_draw.cpp:356`, `sub_820C5DE8`), `:694` |
| VS 70-73, PS 68 | matTXVPVS[0], ProjectionPos[0] | `TextureProjection::Fit` from above into pass w2 (sampler 9 `prjtx0`); PS 68 = (0, 1, 0, height) | `:793` |
| VS 74-77, PS 69 | matTXVPVS[1], ProjectionPos[1] | the second fit into pass w3 (sampler 10 `prjtx1`) | `:814` |
| VS 14-17 | (not read by the course) | orthographic light projection into pass 20, the cars' shadow map (sampler 7) | `:837` (`:528` in the front end) |
| VS 100-103 | (not read by the course) | the motion blur's previous view-projection | `MotionBlur::Record` (`post_effects/record.cpp:373-381`, `sub_821363F0`) |
| PS b0 | UseProjTex | 1 from the start of passes of types 10-18 and 20 to their end | `cameras/cameras.cpp:1324`, from `:1385` and `:1468` (`sub_820A0CC0`, `sub_820A1C30`) |
| VS 86, PS 76 defaults | | `0x8265ED20`, `0x8265ED30` | `FramePasses::RecordConstants` (`frame_passes/frame_passes.cpp:88`, `sub_82096360`) |

The car scene's records are the three 60-byte records at `0x82002D40` (a
view pass each, 0-2), whose w1-w4 passes are 10/11/12/20, 13/14/15/20 and
16/17/18/20. PS 245-247 and 254 are the shaders' own literals.

### Vertex inputs

Each shape has stream 0 (the full vertex: descriptor +240, buffer header
+288) and stream 1 (+320, positions only, for depth draws:
`VertexDeclarations::ForDepth`, `sub_82589970`), its own vertex declaration
(command 10) and an index buffer a material. Merged objects
(`scenery_lists/batches.h`) copy the joined shapes' streams once, with 40
more bytes a vertex in stream 0 (`kLayerWords` = 10: the layers of stages
0 and 1, then TexOffsetVS 9-12's xy) and 32-bit index lists.

What `vs_188488ABC9198C5E` reads (formats come from the declaration at run
time, so the GLSL doesn't show them):

| Fetch | Components | Probably | Use |
|---|---|---|---|
| 0 | xyzw | position | clip space (0-3), world (4-7) to interpolator 0; through the projectors: 87 to 4, 70 to 5, 74 to 6, the four at 119 to 7-10 |
| 1 | xyz | normal | world 3x3, normalized, interpolator 1 |
| 2 | xyzw | tangent, w its handedness | interpolator 2 |
| 3 | xyzw | vertex color, times MatColorVS | interpolator 11 |
| 4 | xy | UV0, plus TexOffsetVS | interpolator 3 |

The declarations, logged 2026-12-17 (`--log_vertex_declarations`, an
attract race with `--merge_draws=true`; the same for all three course vertex
shaders, the 360's `D3DDECLTYPE` values decoded):

| Stream (stride) | Offset | Type | Usage |
|---|---|---|---|
| 0 (14 words: 4 plus merged objects' 10) | 0 | `D3DCOLOR` (0x00182886), 4 bytes | COLOR 0 |
| 0 | 4, 8, 12 | `FLOAT16_2` (0x002C235F) | TEXCOORD 0, 1, 2 |
| 1 (3 words) | 0 | `FLOAT3` (0x002A23B9) | POSITION |
| 2 (4 words) | 0, 8 | `FLOAT16_4` (0x001A2360) | NORMAL 0, NORMAL 1 (the tangent, probably) |

All plain PC formats (8-bit color, half floats, floats), so typed vertex
inputs fit, with the data byte-swapped once where merged objects copy it at
load (it's in the 360's byte order now, swapped by the shaders' fetches).

`vs_E3F7CF8B2ABF2599` adds fetch 5 (UV1 plus slot 10);
`vs_36FEF714C44C5112` has no tangent (position, normal, color to
interpolator 10, UV).

### Passes

The pass table at `0x82603060` (`course_scenery/draw.cpp`, `sub_820F6068`),
20 entries of {player, viewport entry, camera pass, keys, mask}:

| Entries | Camera passes | What the course draws |
|---|---|---|
| 0-2 | 0 (main view), 1 and 2 (split screen) | the course set's model, with VS 86's range; probably the sky |
| 3-5 | 0, 1, 2 | the set's list at +528, culled by the viewport's far distance |
| 6-12 | 3 (the 512x128 mirror), 4-9 (the 256x256 reflection cube's faces, for the paint) | with the shared shader pairs at +28 (the "+28 passes") |
| 13-15 | 10, 13, 16 | depth only (`DrawShapeDepth`, mask 1): probably the headlight projector's shadow maps (sampled through VS 87, sampler 8) |
| 16-18 | 0, 1, 2 | the areas' main draw; for type 0 also a depth pre-pass (key 163); for types 0-2 depth draws into the motion blur's velocity target (keys 116, 119; VS 100); then the light groups (billboards) |
| 19 | 19 | the minimap |

The course draws nothing into passes 11, 12 or 20; it only samples them.
Each pass's camera: its +144 (view-projection), +16 (view) and +400 (eye),
filled through `cameras::FromViewport` and `CameraPass::Update`
(`headlights.cpp:158-172`); for passes 10-20 `CarScene::Draw` writes its
projector and fit matrices over +144.

### Open

- The +28 pairs' shaders (passes 3-9).
- PS 63 and 64 (record +64, +80): no course shader's table names them.
- What `UseProjTex` (b0) means outside the projection passes.
- Whether passes 10, 13, 16 (viewport entry 8) get `FromViewport` before or
  after `CarScene::Draw`'s projector matrix.
- `0x8296B9B0`'s purpose. The schema's names for `0x8265ED00`,
  `0x8296B980`, `0x8296B9B0` ("projector origin/rows") are probably wrong:
  the shader tables say ambient and directional light colors (not yet
  corrected in `docs/known-data.md` or the schema).

### What it means for the design

- **Per frame, per pass (the camera block):** view-projection, view, eye;
  the course's world is the identity, so its per-object data is nothing.
- **Per frame (the lights block):** the directional light, ambient, the
  headlights' arrays (positions, attenuation, spot directions and cones,
  colors) and the projector matrices: once a frame instead of per shape
  and per area.
- **Per material (load once):** MatColorVS, PS 63-66; animated texture
  offsets and ModTexAlpha (already in the merged vertices for the offsets)
  as a small per-material or per-frame table.
- **Vertex inputs:** position, normal, tangent, color, one or two UVs, as
  typed attributes.

## Progress

- 2026-12-17: plan written; step 0 started: `--log_constant_churn`
  (`src/debug/constant_churn.cpp`, fed by `native/kept_frame.cpp`). First
  attract races here (merged draws on): ~650-700 draws and ~1.4 MB of
  constants bound a frame, 93-94% of it the same as the same draw's the
  frame before (~80-100 KB changed a frame). By block: the renderer's draw
  constants and the bool and loop constants never changed (~470 KB a
  frame); vertex floats 83% unchanged, pixel floats 96-97%.
  Whole buffers (a shader reads its array from one buffer, so a buffer with
  any slot changed is uploaded whole), one 45 s race, ~690 binds a frame,
  ~55% of frames in-between:
  - Vertex floats: on tick frames nearly every draw's buffer differs from
    the frame before (48% over all frames, 5% on in-between frames: only
    the draws interpolation patches, mostly the merged course's). Pixel
    floats: about half on tick frames, 0.6% on in-between frames. The draw
    constants and the bools and loops: none.
  - So no slot changes in every frame: those that change do once a tick
    (25-50% of frames at ~66 fps), the in-between frames reusing the tick's
    values except interpolation's patches. A traced draw's first slots
    were the same in its in-between frames as in its tick's.
  - By content (a buffer per distinct block, shared by the draws binding
    the same bytes): vertex floats 488 distinct blocks a frame, 239 not
    bound the frame before (158 KB); pixel floats 68 and 26 (59 KB); draw
    constants 10 and 0; bools and loops 2 and 0. About 570 buffers alive
    and ~215 KB uploaded a frame against ~2,760 block copies and ~1.45 MB.
  - Bytes on tick frames alone: vertex floats 449 KB bound a frame, 31.8%
    changed; pixel floats 528 KB, 7.5%; draw constants 120 KB, 0.1%; bools
    and loops 371 KB, 0%: ~183 KB of ~1.47 MB (12%) new each tick.
- 2026-12-18: step 3 done ("Step 3's state (2026-12-18)"): the course's
  merged groups drawn by hand-written shaders (four kinds, 28 variants),
  program, state and textures from the game thread, the replay bridges and
  the ported shaders removed; frames match the replay's (0.00% and 0.01% of
  pixels differing by more than 0.02 at ticks 240 and 450).
- 2026-12-18: step 5's part 2 done ("Step 5's state (2026-12-18)"): the
  frame's order in the packet, the command list, the render queue's command
  handling, the replay, the translated game shaders and interpolation's
  draw-state code deleted; the 150 frames from tick 300 as before.
- 2026-12-18: step 5 checked on the main build (2 of 150 frames differing,
  39 and 24 px; a ~3-hour menu run with no errors or named stops); what's
  left in "Step 5's merges, checks and what's left (2026-12-18)".
- 2026-12-18: `merged-objects` merged into `main` (4a6f0149) with step 7,
  delta time (`docs/archived_docs/delta-time.md`), and its fixes (cbd704c7); the
  interior accessories drawn through our draws and the D3D11 cars' unlit
  pixel shaders fixed (`accessory-draw`, bbe69101); less system memory
  (`mem-usage`, 49e36e86: the merged scenery's 360-layout vertex copy no
  longer made, the course meshes keep no CPU copy).
- 2026-12-19: `--merge_draws` removed (0b58ae27): nothing read it since
  step 5. The course's and the light trails' draws are always merged; the
  cars are drawn a draw a material (step 4's merged car parts went with
  the command list in 3c268329 and weren't redone).
