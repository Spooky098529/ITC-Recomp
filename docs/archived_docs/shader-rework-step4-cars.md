# Steps 4 and 5: the cars (notes)

Steps 4 and 5 of `docs/archived_docs/shader-rework.md` for the cars. Step 4's flag,
`--scene_cars_draws`, is gone since step 5: our draws are the only path.
This file holds what moved, the files, the checks and what's left. The
plan's own text stays in `docs/archived_docs/shader-rework.md`.

## Step 5 (part 1, 2026-12-18): what moved

Every `Model::Draw` (`car_draw/car_draw.cpp`, `ModelDrawOurs`) now draws
its groups through our lists, in races and the front end alike (the car
parts, wheels, interior, lamps' models, neons, the garage and stand cars
all go through it). Nothing of an opaque group is recorded:

- **Per part, not per plan.** The part's shape is made a mesh of ours once
  (`draws/cars/cars.cpp`, `PartMeshFor`: its streams in `car.h`'s layout,
  every material's triangles of both groups one after another), kept while
  its streams' headers and its materials' index buffers stay the same, and
  freed after 1,800 hand-overs unused. Skinned shapes aren't taken.
- **A draw a material**, in the part's group's list (`RecordPartGroup`),
  its marker's chunk handed to the render queue in a 1-slot entry at the
  group's key and the depth the entry had. Its program, state, textures
  and blocks are chosen as the merged runs' were, plus: the material's
  blend (render state 3's word, decoded as the course does), its stage 3
  texture, its c9-c12 offsets in the material block (new slots
  `kOffsets01`, `kOffsets23`, added to the vertex's in `part.vert`), and Z
  off at the keys after FramePasses' head 15 (buckets 13 and 38, where
  the lamps draw into the lights' layer).
- **Values, not slots.** The part's matrices and the scene's lights are
  computed into host memory (`scenery_lists::ObjectValues`,
  `SceneLightsValues`: RecordObject's and RecordSceneLights' values), the
  textures the recording would set fetched without recording
  (`scenery_lists::PartMaterialDraws`: the provider's slots,
  `CameraPasses::RenderTarget`, sampler 6's).
- The materials step 4 left: more than 3 textures (the untextured ones'
  four), every group (0 and 1), the plate, rims, decals and stickers when
  opaque. No material was refused for its shader in an attract race: all
  of them are among the 34 car pixel shaders already written.

Checked: an attract race, 150 frames from tick 300 against the baseline
(`--merge_draws=true --interpolate_draw_state=false --max_fps=30`): 63
frames differ, by at most 6 pixels (scattered dots). Not checked: the
menus (the user's).

## Step 5 (part 1, the cars' last draws, 2026-12-18): what moved

Nothing of a car's `Model::Draw` is recorded into the command list any
more; each list's marker chunk is still handed to the render queue.

- **Blended groups** (the lamps' lenses and glows, the glass, the plate's
  additive layer; group 1 at key 270, and key 14) drawn ours. The ~0.6
  brightness was a naming bug in `compile_scene.py`: shaders were named
  `<stem>_<stage>_<n>` with `n` counted per source file, so `unlit.frag`'s
  and `lit.frag`'s first two pixel shaders were both `car_ps_0` and
  `car_ps_1`, and the lit one (compiled last) stood in for the unlit
  programs (B0F0, F3C0, 806B): the additive lamp and plate layers were
  multiplied by the lighting. A name already taken now takes the next
  free number (the other systems' names unchanged); the cars' programs
  regenerated (`generated_scene_cars*.h`, 33 shaders). Group 1 takes the
  frame's alpha test at its key (the frame heads' state, `StateAtKey`),
  group 0 the material's; sampler 6 as the last material left it.
- **The depth pre-pass** (`RecordShapeDepth` at `key_depth`, bucket 163)
  drawn ours (`RecordPartDepth`): group 0's materials without render state
  96, our `part.vert` (the same vertex shader as the color draws, the
  course's lesson against depth fighting), no color written, Z written,
  the record's cull.
- **Skinned shapes**: `Model::MorphShape` and `SkinShape` always blend in
  place (no job queued), and the shape's blended streams are drawn as a
  frame mesh rebuilt each draw (`PartMesh::skinned`). `Model::QueueJobRelease`
  records no command 22: it does the command's work itself (unless the job
  says released: wait, mark, then delete it at a release a packet later,
  `draws::PacketSerial`).
- **No fallback**: `Model::Draw` no longer records anything itself. A part
  ours can't take (no program or mesh) isn't drawn, with a warning (none
  in an attract race); a material that sets no textures (`kNone`) takes
  the textures the last car material set. `ModelDrawRecorded` and the
  merged plans' use from it are gone: `part_batches.cpp` builds no runs
  any more (dead code, to remove with step 4's leftovers).
- **`CarScene::Draw`'s chunks**: already recorded nothing (its projection
  chunk and shared textures are values the lists read).
- **The light kit's LEDs, spots and `LightKit::ChaseLevel`** (never seen
  in play) ported by reading their lifted code (`car_draw/light_kit.cpp`,
  `LightPointsDrawLeds`, `LightPointsDrawSpots`; `blink.cpp`,
  `LightKitChaseLevel`, `LightKitPhase`): `SetAlpha`, then `CarPart::Draw`
  ours, so they record nothing either.

Checked: an attract race, 150 frames from tick 300 against the baseline:
61 frames differ, the largest by 272 pixels (scattered dots on the
course, none around the cars' lamps or plate); no part not drawn; the
replay's draws at tick 300 (`draws.txt`) hold none of the cars' (27 left,
none a car's). Not
checked: the menus (the user's), the LEDs and spots (never in a race).

## Step 5: what's left

- The cars' depth draws for shadows (`DrawShapeDepth`: the shadows unit).
- `part_batches.cpp`, dead since the fallback went; joining our part
  draws again (a draw a material now) is for later.
- **D3D11:** the HLSL is generated, not built or run on Windows.

## What moved: the merged car parts

The part that moved is the **merged car parts**: `car_draw/part_batches.cpp`'s
plans. These are each car's opaque group 0 materials joined into segments,
one segment per vertex shader, each holding up to 16 parts, drawn a run of
parts at a time. Every one of their runs is now drawn by our own code. No
run is refused in attract races, and every frame's lists are drawn at
their markers. That covers the car's body, its panels, the interior and the
tires: everything the merged plans hold. With `--scene_cars_draws_black`,
these surfaces show black. The other car draws stay with the replay (see
"What's left").

For each run, the run's items are replaced by one 0x44 marker:

- **The run's own items:** the lights chunk, each part's constants chunk
  and 0x42 part marker, and each group's state chunk and joined draw.
- **The list:** each group in the run gets one draw in the list, chosen on
  the game thread:
  - **Program:** `draws::Program::kCars`, with the program number in
    `Draw::variant`. The number is the game pixel shader's index, plus
    `0x100` when the segment's vertex shader normalizes the normal.
  - **State:** cull and the front face come from the material's cull mode
    (swapped as the recorder swaps it). Z is on, with greater-or-equal as
    the 360's draws had it. Z write follows render state 48. The draw is
    opaque with all four channels written. The alpha test comes from render
    states 96 and 100 and is applied in the shader.
  - **Textures:**
    - Stages 0 and 1 are the layer classes, or the game textures when the
      group has no class.
    - Stage 2 is the game texture.
    - Stage 6, the environment, is the texture the material's recording
      set. When the material doesn't set one, it falls back to sampler 6's
      global (`[0x8296B8F0]`). It uses the material's states: anisotropic,
      MaxAnisotropy 3, no mips, clamped.
    - Stage 7, the shadow map dlshd00, is filled at the hand-over.
  - **Blocks:**
    - 0, the scene: the run's lights chunk (pixel c0-c62), plus the values
      the queue's chunks leave at the run's key, resolved at the hand-over.
      These are matDLVPVS (c14-c17), shadowMapSize (c77) and UseProjTex.
    - 1, the object: each part's WVP and world, taken from its constants
      chunk, 8 vec4 slots per part.
    - 3, the material: MatColorVS (c13), BaseColor, MatParam,
      MatAmbientDiffuse, MatSpecularColor and ModTexAlpha (c63-c67), and the
      alpha test. These come from `scenery_lists::PartMaterialStateOf`,
      which computes them the same way the recorder does.
- **Meshes:** each segment's mesh is made once, when its plan is finished,
  from the joined streams and the part words `part_batches` writes after
  each vertex. Our converter (`MakeSegmentMesh`) turns every element into
  four floats, since the cars use FLOAT3 positions and the course's
  converter doesn't take them. The mesh is destroyed when the plan is freed.
- **Re-sending:** blocks are pooled by their place in the frame. Each is
  re-sent only when its bytes change.
- **Fallback:** if any group in a run has no program or no mesh, the whole
  run is left to the replay, logged once for each shader.

## The files

The system's own files:

| File | What it holds |
|------|---------------|
| `draws/cars/car.h` | The contract: block slots, the vertex layout, variant bits |
| `draws/cars/cars.h`, `cars.cpp` | The game thread side: meshes, `RecordRun`, the keyed values, `HandOver` |
| `native/scene/cars.cpp` | The program family's `Describe`, and `ProgramFor` (game pixel shader to program) |
| `native/glsl/scene/cars/part.vert` | One vertex shader for every car part |
| `native/glsl/scene/cars/lit.frag` | The lit car pixel shaders, `materials/lit.frag` written again over our blocks, with the 16-tap shadow |
| `native/glsl/scene/cars/unlit.frag` | The unlit car pixel shaders |
| `native/glsl/scene/systems/cars.py` | The program list: 34 game pixel shaders, 68 programs |
| `native/generated_scene_cars.h`, `_hlsl.h` | Generated by `compile_scene.py cars`. It needs `spirv-cross` on PATH (`tools/build_spirv_cross.sh`) |

Shared files, touched in small ways:

| File | Change |
|------|--------|
| `car_draw/part_batches.cpp` | Builds the meshes in `Finish`, frees them in `FreePlan`. In `Flush`, `RecordRun` per run puts the marker in place of the run's items. Groups keep their pixel shader hash and their first index in the mesh |
| `car_draw/car_draw.h`, `car_draw.cpp` | `Join::Piece` and `Run::Piece` keep each material's record and what its recording set, captured through the picks |
| `scenery_lists/scenery_lists.h`, `model_draws.cpp` | Add `MaterialPick::environment` (sampler 6's texture as recorded) and `PartMaterialStateOf` |
| `car_scene_draw/scene_draw.cpp` | One line beside course_frame's: the projection chunks go to `draws::cars::OnProjectionChunk` |
| `cameras/cameras.cpp` | Two lines beside course_frame's: UseProjTex goes to `draws::cars::OnUseProjTex` |

## The checks

All runs were attract races with `--merge_draws=true
--interpolate_draw_state=false --max_fps=30 --replay_filters=false`.

**One frame at tick 300**, `shown.pfm`, compared with
`tools/compare_pfm.py`:

| Comparison | Mean abs diff | Pixels differing > 1/255 |
|------------|---------------|--------------------------|
| Off against off (two runs, the noise) | 0.000043 | 0.48% |
| On against off | 0.000095 | 0.05% |

The car looks the same. `shown_depth.pfm` differs over the car, but that
is the draw ID pass's depth, and that pass redraws only the replay's draws.
Ours aren't in it, so the depth under the car is the road's. This is a gap
in the diagnostic, not in the frame.

**150 frames from tick 300** (`--tick_replay_dump_frames=150`), compared
frame by frame, on against off:

- Mean abs diff: 0.000047 on average, 0.000155 at most.
- Pixels differing > 1/255: 0.03% on average, 0.07% at most.
- Frame-to-frame change: 0.033593 on against 0.033587 off. The largest
  per-frame excess of on over off is 0.000036. No flicker.

The replay's depth pre-pass for these parts (`RecordShapeDepth`) is
still drawn, and ours pass over it: equal depths pass greater-or-equal.

## What's left

- **The car materials outside the plans**, still drawn by the replay:
  - the lamps, rims, plate, decals and stickers;
  - the alpha-blended materials: glass and lights;
  - the materials with more than 3 textures, or with the render-target
    source;
  - every group other than group 0.
  Moving them means describing them as runs of their own, outside the
  plans.
- **The cars' depth pre-pass** (`RecordShapeDepth`, under `key_depth`).
- **The cars' shadow casting** into dlshd00 (the shadows system), and the
  reflection passes.
- **The cockpit:** the wheels' morph and the cockpit dials.
- **The front end's cars:** garage and stand. These go through the same
  plans only when `--merge_draws` makes them, which wasn't checked.
- **The draw ID pass** doesn't redraw our draws, as noted under the checks.
- **D3D11:** the HLSL is generated and wired, but not built or run on
  Windows.
