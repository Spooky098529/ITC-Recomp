# Shader rework, step 4: the shadows

The shadow passes moved to our renderer (`docs/shader-rework.md`, step 4,
"Step 4's groundwork"), behind `--scene_shadows_draws` (off by default). It
works with or without `--merge_draws` and `--scene_course_draws`. Paths are
under `itc_recomp/src/`.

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

## Left

- **The passes' set-up stays in the replay:** `CameraPass::RecordBegin` and
  `RecordEnd` (targets, clears, resolves), FramePasses' state heads (now
  read by nothing of ours), and the viewport at the marker.
  - The projections' cameras and the receivers are untouched. They sample
    the same targets: the course through `course_frame`'s stages 8-11, the
    cars through `dlshd00`.
  - `RecordObject`'s constant chunk is still recorded for each call. The
    replay uploads it, and our draws don't read it.
- **Not shadows':**
  - the bloom targets' depth (key 116, `DrawArea`'s `kDepths`) is a depth
    draw outside the shadow passes. It stays with the replay and goes with
    the course or post.
  - the light kit into pass 12 is the cars' color draws.
  - `Model::Draw`'s depth_too (the cars' main-view pre-pass) goes with the
    cars' color draws.
- The skinned shapes' depth, if one turns up: it needs the morph job's
  output (command 22 waits on it).
- Split screen's passes, if it is ever reachable.
- **D3D11:** built only for Linux here. The HLSL compiles, but D3D11 is not
  run.
- Interpolation isn't kept, per the user's call.
