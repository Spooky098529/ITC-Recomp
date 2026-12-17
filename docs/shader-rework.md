# Shader rework: the game draws through our renderer

The plan (2026-12-17, on `merged-objects`, the user's calls) for drawing the
way a PC renderer does: the game logic hands our renderer what to draw, our
renderer keeps its data on the GPU (meshes and materials uploaded once,
transforms when they change, the camera once a frame), and conventional
shaders we write read it by name. The 360's command queue, and the replay
of it every frame, goes away system by system.

## Why

Today the game's draw code still talks to the 360's device: for each draw it
sets shader constants, textures, samplers and render states, and those calls
are recorded into the 360-style command list (`docs/gpu-functions.md`, "The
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
- **Interpolation** blends the camera and the moving objects' transforms
  before they're submitted, not constant blocks after.
- **System by system,** the queue staying for what isn't moved yet: in a
  frame, our renderer's passes draw the moved systems and the replay the
  rest, into the same targets.

## The course first

The course is the natural first system: merged objects
(`docs/scenery-batches.md`) already gives it our own GPU data (each shape's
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

Interpolation with the tick replay (`docs/tick-replay.md`): an in-between
frame is the kept frame's backend calls replayed, so our draws' calls are
kept with it; their buffers are ours and persistent, so before the kept
frame is replayed the per-frame camera block and the moving objects'
blocks are rewritten at the frame's amount, and the kept calls draw with
them. No patches inside recorded blocks.

## Steps

0. **Measure what doesn't need re-sending** (done, "Progress").
1. **Map the course:** its draw code to the queue, every uniform slot of its
   shaders by meaning and writer, its passes.
2. **Our renderer's side:** the submit API, persistent per-frame,
   per-object and per-material blocks, our passes drawing beside the
   replay's.
3. **The course moved:** its shaders written, its draw code submitting to
   us; checked by frame dumps against the replay's.
4. **The other systems** (cars, shadows, sprites and billboards, the HUD,
   UI movies, post effects), each the same way.
5. **The queue and its replay removed** once nothing records into it.

## For whoever continues

- **Where it stands (2026-12-17):** the plan above; step 0 done (numbers
  under "Progress", tool `--log_constant_churn`,
  `src/debug/constant_churn.cpp`, fed from `native/kept_frame.cpp`'s two
  bind paths and `Passes::State::GetShader`); step 1 (mapping the course)
  started: its result goes in "The course's uniform data" below.
- **Next:** finish step 1 (every uniform slot of the course's shaders by
  meaning, writer and update rate; its vertex inputs; its passes and their
  cameras), then step 2 (the submit API, persistent blocks, the marker
  command, our draws in `Passes`), then the course's first shader (its
  main vertex shader `vs_188488ABC9198C5E` and its pixel shaders) written
  by hand and its draw code changed, checked by frame dumps
  (`--native_renderer_dump`) against the replay's.
- **Testing:** on this PC (Linux): `itc_recomp/tools/attract_race.sh <s>
  [flags]` (attract races with `--replay_filters=false`), merged draws on
  (`--merge_draws=true`, the course's GPU copies). The Windows 7 PC
  (D3D11.0, where the constant copies cost most) through the runner
  (`docs/windows.md`, "The Windows 7 runner"); its logs are written locally
  and moved after a run (logging over the share made the game hitch).
- **Related state on this branch:** frame pacing on Windows 7 with vsync
  (`docs/known-issues.md`, "Microstutter while driving" and "Left on the
  Windows 7 PC"); per-frame costs `--log_frame_costs` (a tick frame ~6.5 ms
  on the render thread there, an in-between ~2 ms); D3D11 call timing
  `--log_d3d11_stalls`.
- **Terms:** say uniform blocks and vec4 slots of a shader's constant
  array, not the 360's "registers" (the user's call).

## The course's uniform data

(Step 1, in progress.)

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
