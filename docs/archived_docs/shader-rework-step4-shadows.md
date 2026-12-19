# Shader rework, step 4: the shadows

The shadow passes moved to our renderer (`docs/archived_docs/shader-rework.md`, step 4,
"Step 4's groundwork"), first behind `--scene_shadows_draws`; since step 5
(below, "Step 5: off the command list") our draws are the only path and the
flag is gone. It works with or without `--merge_draws` and
`--scene_course_draws`. Paths are under `itc_recomp/src/`.

## What moved

Every `Model::DrawShapeDepth` draw (`scenery_lists/model_draws.cpp`,
`sub_82596D48`) whose depth key falls in one of record 0's shadow passes:

| Keys | Camera pass | What | State (the game's pass heads) |
|---|---|---|---|
| 5, 7, 9, 11 | 11 | The ground shadows from above. Each set goes to its own channel: set 2 (the car's world) and sets 3-5 (world × light i's planar shadow matrix). | Heads 10-13 (`frame_passes/record_part2.cpp`, `record_part3.cpp`): Z off, color write mask 1, 2, 4 or 8 |
| 17-19 | 10 | The headlight projector's depth: the course's areas (`Scenery::DrawArea`), the cars' shadow shapes (set 1), the tires, the traffic. | Head 7: no color, Z on and written with function 6, depth bias −0.0001 and slope −8.0 (the image's `0x82000F1C`, `0x82000F18`) |
| 22-23 | 20 | The car's self-shadow depth (the mirrors and spoiler, `PartsDrawShadowed`) | Heads 8 and 9: as head 7, with the biases 0 |

In attract races that is about 30-60 draw calls a frame, as ~40-70 of
our draws. The keys seen were 5, 7, 9, 11, 17 and 23. None fell back to the
replay.

Each such call records the game's object constants as before
(`RecordObject`, which the depth sort key comes from). In place of the
shape's depth recording (declaration, stream, pixel constant 43, and per
material render states 100 and 56, indices and draw), it records our list's
marker (`RecordSceneListMarker`). Our list holds one draw for each run of
neighboring materials with the same render states 100 and 56.

- **Program:** `native/glsl/scene/shadows/depth.vert` and `.frag`, written by
  hand. Their contract is in `draws/shadows/contract.h`.
  - Vertex input: the position, a float4 with w = 1.
  - Block 1, the object: world × view-projection (4 vec4 slots), then the
    layer weight.
  - Block 3, the material: the alpha test's reference.
  - The pixel shader outputs the weight and discards unless its alpha is
    greater than or equal to the reference. That is the passes' alpha test:
    function 6, with the reference from each material's render state 100,
    divided by 255 as the replay takes it.
  - The files: `systems/shadows.py` (it reads the contract's constants),
    `generated_scene_shadows*.h` (the HLSL compiles with `--check-hlsl`) and
    `native/scene/shadows.cpp` (`Describe`).
- **Game thread** (`draws/shadows/shadows.cpp`): `RecordDepth`.
  - It classifies the key (`PassOfKey`). The state comes from the game's
    pass heads, read on the game thread: cull and front winding from each
    material's render state 56, Z, the write mask and the depth bias.
  - World × view-projection is computed with `matrix_math::Multiply`, with
    the same steps and bits as `RecordObject`. The weight is read from
    `0x8265ED10` when the draw is recorded.
  - Object blocks come from a pool, taken in order each frame, and are
    reused while a frame's calls give the same contents. In attract races
    about 25-60 are made. Material blocks are made once per reference value.
- **Meshes** (ours, kept on the GPU): one per shape. It holds the positions
  from the shape's depth stream (stream 1, read through the depth
  declaration, `VertexDeclarations::ForDepth`, swapped by the stream's
  endian mode), then the triangles of its group 0 and group 1 records
  (`scenery_batches::ReadTriangles`: strips made lists).
  - **Course areas:** their data is handed to the GPU alone at load (the
    vertex arena drops its pages). Their shapes are read at
    `scenery_batches::HandOver` (`OnModelLoaded`, on the loader thread),
    and the mesh is made at the first draw.
  - **Other models** (cars, traffic): read at the first draw.
  - **Invalidation:** each mesh keeps what it was read from (the stream
    header, stride, type and material block). A different shape at the same
    address is read again; for a held model it falls back to the replay.
    `Model::Release` drops the model's meshes, and they are destroyed two
    hand-overs later.
- **Depth bias per draw** (a small addition to the shared files):
  - `draws::Draw::depth_bias` holds the game's render-state values.
  - `SceneDraws::PassInfo` gets the marker's bias and the factors to host
    units, filled in by `Passes::DrawSceneList`.
  - `SceneDraws::DrawList` sets a draw's own bias, or the pass's for draws
    without one.
  - Without it, the bias would be read from the replay's state at the
    marker. Forcing ours to 0 changed 6% of the shown frame, so the path is
    live.
- **Not moved, falling back to the replay call by call:**
  - skinned (morphed) shapes, whose positions are written each draw by the
    morph jobs. None were seen in the shadow passes.
  - index buffers `ReadTriangles` doesn't read. None were seen.
  - records 1 and 2's keys (split screen, passes 13-18). The game's split
    screen can't be reached.

## Check

Attract races were run with `--merge_draws=true
--interpolate_draw_state=false --max_fps=30 --replay_filters=false`, with and
without `--scene_shadows_draws`. A pixel counts as different when it is off
by more than 0.02.

- **Tick 300, full dump:**
  - The shown frame and its depth are identical (0 pixels differ).
  - The ground shadows target (512×512 RGBA8) is identical.
  - The headlight projector's depth map (1024², 29% covered) differs by
    at most 8.6e-7 on 3.46% of pixels: the last bits.
  - The self-shadow map differs by at most 6e-8.
- **Tick 1200:** the shown frame is identical. The projector map differs by
  at most 1.5e-6.
- **With `--scene_course_draws=true` on both sides,** and **with
  `--merge_draws=false`:** the shown frame is identical at tick 300.
- **150 consecutive frames from tick 300** (`--tick_replay_dump_frames=150`):
  1 frame of 150 differs, on 0.0003% of pixels (about 3 pixels, one 8-bit
  step). There is no flicker.
- **Error lines:** 0, except one "merged objects: class 19's texture"
  line about 70 s into a 90 s race. The baseline has it too.

The tools were throwaway scripts outside the repo: PFM compares of the dump
folders and of the sequence frame by frame.
`--scene_shadows_log=true` logs the counts every 300 frames: depth calls,
ours, keys, fallbacks by reason, meshes made.

## Step 5: off the command list (2026-12-18)

Part 1 of step 5 (`docs/archived_docs/shader-rework.md`, "Step 5 in detail"): nothing of
the shadow passes' draws or the projections reaches the command list but the
0x44 marker the render queue orders.

### What moved

- **`--scene_shadows_draws` removed.** `Model::DrawShapeDepth`
  (`scenery_lists/model_draws.cpp`) asks `draws::shadows::IsShadowKey(key)`
  first. In a shadow pass it records neither `RecordObject`'s constants nor
  the shape's depth recording. It takes a 1-slot entry (kind 4, out of line
  last) whose link is our list's marker (`RecordSceneListMarker`) and queues
  it where the 2-slot entry went, at the same key. The queue's sort depth is
  minus our world x view-projection's row 3 z (`Recorded::depth`): the same
  product and bits as `RecordObject`'s +72. The interpolation's
  `RecordObject` hooks aren't called there.
- **No fallback to the replay.** A shape our meshes can't hold (skinned, a
  stream or declaration we can't read, an unreadable material's indices, a
  held model's shape not read at load) gets an empty list and is logged the
  first four times ("shadow draws: the shape at ... isn't drawn"). None was
  seen. `--scene_shadows_log` counts them by reason.
- **The front end** uses the same keys: its descriptions (`0x82002EF8`, mask
  0x119: the ground set at key 5, the parts' self-shadow at 23;
  `0x82002F38`, mask 1, no shadows) are read from the image. Split screen's
  keys (30-36, 42) stay unreachable and aren't drawn.
- **The projections** (`car_scene_draw/scene_draw.cpp`):
  `SceneDraw::ProjectionChunk` records nothing. The headlight projector
  (vertex c87-90, pixel c77, sampler 8), the two fits (c70-73 with c68 on
  sampler 9, c74-77 with c69 on sampler 10), the light's (c14-17, sampler 7)
  and the front end's ortho (c14-17, c77, sampler 7) go straight to
  `draws::course_frame::OnProjectionChunk` and
  `draws::cars::OnProjectionChunk` at the chunk's key. Those now take the
  values (16 and 4 host floats), not command list slots. Pass +144's
  matrices are still written as before.
- **`SceneDraw::SharedTextures`** records nothing. Its chunk bound texture
  provider 145's texture to samplers 11-15 (the same one for all five). Only
  sampler 11 (`plmask00`) is read by ours, and it's handed to
  `course_frame::OnTextureChunk` as before.
- **`Scenery::RecordHeadlightProjectors`** (`course_scenery/headlights.cpp`)
  records nothing. Each projector's matrix (vertex c119 + 4 x slot) goes to
  `course_frame::OnVertexChunk` at key 150 (371 for the second camera pass).
  Its command list helpers are gone.
- The scene draw's and the headlights' command list helpers (Open,
  Allocate, Command, Close, Submit, the render manager's getters) are
  removed, along with their uses.

### Check

Every run was an attract race under `attract_race.sh 25` with
`--merge_draws=true --interpolate_draw_state=false --max_fps=30`. The frames
were compared with the baseline before the swarm, 150 frames from tick 300.

- **The depth draws alone** (the projections' commit taken out): 12 of 150
  frames differ, by at most 272 scattered pixels. That is the known noise.
  The log has 0 error lines and no dropped shapes.
- **With the projections too:** every frame differs (55k-96k pixels, and
  1.8k-30k after the camera moves). The headlights' light pools and the
  cars' neon glow are missing on the course. That's expected while the
  replay still draws the course's materials without a kind (the
  point-light and projected-texture shaders, the course unit's): they read
  c70-90, c119+ and samplers 7-11 from the chunks no longer recorded. Our
  course and car draws read the same values from their receivers. After
  the merge no replay draw reads them, and part 2 removes the replay.
- **A single dump at tick 300** (`draws.txt`, the replay's 744 remaining
  draws) holds no shader pair 0 (`vs_B2BD800956768112`,
  `ps_4B65AAC8168F306F`), the shadow passes' shaders.

### What's left (recording into the command list, not this unit's files)

- **The passes' set-up:** `CameraPass::RecordBegin` and `RecordEnd`
  (`cameras/cameras.cpp`: targets, clears and resolves of passes 10, 11, 12
  and 20, and UseProjTex, the pixel bool b0, at keys 161 and 603), and
  FramePasses' state heads 7-14 (`frame_passes/`). These belong to the
  frame's structure. b0 already reaches our receivers
  (`course_frame::OnUseProjTex`, `cars::OnUseProjTex`).
- **Depth draws outside the shadow passes** still record through
  `Model::DrawShapeDepth`'s old path: the course's depth into the main
  views at keys 116 and 119 (`Scenery::DrawArea`'s `kDepths`). The step 4
  notes call it the bloom targets' depth. `docs/archived_docs/shader-rework-systems.md`
  calls it the velocity depth, drawn with shader pair 32 (bound by
  `MotionBlur::Record`) while post effect 3, 7 or 11 is on. Pair 32 isn't in
  the tick 300 dump. It goes with the course or the post effects. `Model::Draw`'s and `SceneryDrawShape`'s `depth_too`
  (the main view's pre-pass) go with the cars and the course.
- **The light kit into pass 12** (key 14): the cars' color draws.
- **`SceneLights::RecordProjectors`** (`model_draws.cpp`) writes into
  `RecordSceneLights`' chunk, the color draws' per-shape lights. It goes
  when the course's and the cars' color draws stop calling
  `RecordSceneLights` (their units). Its values are already in
  `course_frame`'s block 2.
- `lifted/originals.cpp` still holds the originals of `CarScene::Draw` and
  `RecordHeadlightProjectors`, with their command list calls. They aren't
  reached: the native ports have no fallback to them.

## Left (from step 4)

- **The passes' set-up stays in the replay:** `CameraPass::RecordBegin` and
  `RecordEnd` (targets, clears, resolves), FramePasses' state heads (now
  read by nothing of ours), and the viewport at the marker.
  - The projections' cameras and the receivers are untouched. They sample
    the same targets: the course through `course_frame`'s stages 8-11, the
    cars through `dlshd00`.
  - (`RecordObject`'s constant chunk is no longer recorded for these
    draws, since step 5.)
- **Not shadows':**
  - the bloom targets' depth (key 116, `DrawArea`'s `kDepths`) is a depth
    draw outside the shadow passes. It stays with the replay and goes with
    the course or post.
  - the light kit into pass 12 is the cars' color draws.
  - `Model::Draw`'s depth_too (the cars' main-view pre-pass) goes with the
    cars' color draws.
- The skinned shapes' depth, if one turns up (dropped and logged since step
  5): it needs the morph job's output (command 22 waits on it).
- Split screen's passes, if it is ever reachable.
- **D3D11:** built only for Linux here. The HLSL compiles, but D3D11 is not
  run.
- Interpolation isn't kept, per the user's call.
