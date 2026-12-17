# Shader rework: our own shaders, PC-shaped

The plan (2026-12-17, on `merged-objects`, the user's call) for replacing the
game's translated shaders with our own, written the way a PC renderer's are:
data uploaded once and reused, re-sent only when it changes.

## Why

The game's shaders (`src/native/glsl/game/`, 37 vertex and 114 pixel
shaders, `docs/shaders.md`) are translations of the 360's shader microcode,
and keep its shape:

- **Constants:** one flat bank of float4 registers (`xe_fc[...]`, the 360's
  c0-c255), plus its bool and loop constants, in one uniform block a draw
  (`xe_interface.glsl`), read by register number, with no names.
- **Vertex input:** raw words fetched through the 360's vertex fetch
  constants, their format, stride, offset and byte order baked in as
  specialization constants and decoded in the shader (`xe_vfetch`).
- **Shader code:** the microcode's temp registers (`r0`, `r1`, ...), its
  predicate, 16 generic interpolators, its control flow.

The game writes its constants into the 360's one shared bank before each
draw and overwrites them for the next, so the renderer snapshots each draw's
block into a buffer of its own, every frame: 550-800 constant buffer
rewrites a frame, in-between frames included (on D3D11.0, Windows 7, with no
constant buffer offsets, each one a buffer of its own). Most of those bytes
are the same as the frame before (materials, fog, light settings), and many
that change only change because the game bakes the camera into each object's
matrix (world x view x projection, the "products" in
`docs/frame-interpolation.md`).

A PC renderer uploads per-frame data (camera, fog) once a frame, per-object
data (a model matrix) when the object moves, per-material data once, and
each draw only binds buffers already on the GPU.

## What changes

- **Our shaders take over.** New hand-written GLSL in its own folder; the
  HLSL comes from it through SPIRV-Cross as now (`compile_game.py`,
  `docs/d3d11-backend.md`, "Shaders for D3D11"). The translated shaders are
  kept in the repo (moved aside, e.g. `glsl/game/` to `glsl/xenos/`) but
  builds use ours.
- **Shader by shader, with a fallback during the move.** A draw uses ours
  where one exists and the translated one otherwise. The busiest first: the
  course, the cars, the shadows. The hand-written shaders already there
  (`materials/`, `post/`, `boot/`) are the starting point for their kinds.
- **What "ours" means:**
  - Typed vertex inputs (the input layout from the game's vertex
    declaration) instead of decoding raw words in the shader.
  - Named constants in blocks by how often they change: per frame (camera,
    fog, lights), per object (model matrix), per material (load once).
  - The combined matrices split where the data allows: the model matrix
    per object and the view-projection per frame (interpolation already
    knows each product's factors, as it blends them).
- **The renderer:** constant buffers that persist across frames and are
  rewritten only when their contents change; the game's constant writes
  routed to the right block by a per-shader map (which register is which
  named value, at which rate). Interpolation's patches target the new
  blocks (camera blends once a frame, not per draw).

## The direction (2026-12-17, the user's call)

We own both the shaders and the game code that feeds them, so both are
rewritten rather than translated or remapped: no hashing of constant
blocks, no generated remapping of the 360's array. The game code (native
C++ now) that sets each shader's constants is changed to write named values
into our own structs by how often they change: per frame (camera, fog,
lights), per object (model matrix, set when it moves), per material (set at
load). Each shader is rewritten by hand to read those blocks by name, with
typed vertex inputs. A block is uploaded only when the code that owns it
changes it, so nothing is compared or hashed to find what changed.

Measured (step 0, below): even on tick frames ~88% of the bytes bound are
the same as the frame before, and in-between frames change almost nothing
beyond interpolation's patches; the data each shader reads splits cleanly
into slots that change per tick and slots that don't.

## Steps

0. **Measure what doesn't need re-sending.** Each draw's constant block
   compared with the same draw's on the frame before, register by register
   (the same draw: the same pipeline, its nth bind in the frame), added up
   per shader and register: registers that never change, change every frame
   for every draw (camera-like), or change per object; bytes of each class.
   That gives the size of the saving and, per shader, the map for its
   blocks. Runs on this PC (the game sends the same constants here).
1. **The renderer's side for one shader:** persistent blocks, the routing,
   interpolation's patches; the first shader rewritten end to end (the
   course's main one), checked by frame dumps against the translated one.
2. **The rest by usage**, busiest first, each checked the same way.
3. **The fallback removed** once every shader drawn in play is ours.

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
