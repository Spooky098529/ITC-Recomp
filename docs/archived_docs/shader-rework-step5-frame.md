# Shader rework, step 5 part 1: the frame's structure

One unit of step 5's first part (`docs/archived_docs/shader-rework.md`): the frame's
clears, render-target binds, viewports, scissors, resolves and the state
around them, as the frame passes, the cameras and the mode tick recorded
them into the 360's command list. They are now our own pass lists in the
draws packet, recorded by the game thread where the commands were, and
applied by the render thread in order alongside the replay (until part 2
removes the replay).

## The mechanism

- `draws::PassOp` and `draws::AddOp` (`src/draws/draws.h`): a list in the
  packet can hold ops instead of draws: render state, sampler state,
  shaders, constants (the replay's state, set as the commands did: the
  draws still replayed read it), render target, depth target, the
  restored target set, viewport, scissor, clear, resolve, and the bound
  surfaces' save and restore.
- `draws::frame::Chain` (`src/draws/frame/frame.*`): opens a list, adds its
  ops in the game's order, and records the list's 0x44 marker chunk
  (step 4's mechanism: the chunk goes where the first replaced command
  went, and the render queue sorts it by the same key). `MarkersFit`
  checks the room the original checked for its chunks.
- `draws::frame::FlatRect`: the mode tick's flat color rectangle (fades)
  as one of our draws (`kColored`, a frame mesh of four vertices), followed
  by a pass list setting the render states the original chunk set, so the
  replay's state after it is unchanged.
- The render thread: `Passes::DrawSceneList` applies a list's ops
  (`native::scene_frame::Apply`, `src/native/scene/frame.*`) through the
  same `render::` calls the replay's handlers made
  (`render::SetConstantsFromHost` added for host-order constants;
  `replay_commands::RestoreSurfaceSet` and `SaveBoundSurfaces` split out
  of their handlers).
- `render::SceneMarker` begins the frame before checking the marker's
  packet: a pass list's marker can be a replayed list's first command, and
  the frame's packet serial is only set when the frame begins (before,
  such a marker was checked against the last frame's serial and skipped).

## What moved

- `FramePasses::Record` (`src/frame_passes/record*.cpp`): the 17 heads its
  three parts recorded (targets, clears, viewports, resolves, the shared
  shader pair, render and sampler states, the frame's vertex and pixel
  constants) are pass lists; the 58 render queue adds take their markers.
  The head never added to the queue (restore set 0x8F and a clear) is no
  longer recorded. Its constants and samplers come from
  `RecordConstantsInto` and `RecordSamplersInto`.
- `FramePasses::RecordPrimitiveReset`: a pass list (render states 328 and
  332).
- The cameras (`src/cameras/cameras.cpp`): `RecordViewport`, `RecordClear`,
  `RecordBegin` and `RecordEnd` (viewport, clear, the projected texture's
  target, constants and resolve).
- The mode tick (`src/mode_tick/mode_tick.cpp`): the scissor chunk and its
  end, and the flat color rectangle (`FlatRect`).

Checked with an attract race (`--merge_draws=true
--interpolate_draw_state=false --max_fps=30`), its 150-frame sequence
against the baseline: 12 frames with 2 to 272 scattered pixels, the rest
identical; no marker met another frame's packet.

## Every non-draw command (2026-12-18, the second round)

The unit "every non-draw command": nothing but markers and the draws'
own state is recorded into the command list now.

### The check

`--log_recorded_commands=N` (`src/debug/replay_stats.cpp`, kept): every N
frames, the commands the replay met in the command list that frame, by
command id (`s<id>` for single commands), the 0x44 markers aside, then one
line per chunk with its render queue bucket and key. The summary line also
counts the commands in chunks holding no draw (no command 15 to 19 or 27):
the frame's structure's, which this unit moved. In an attract race
(`--merge_draws=true --interpolate_draw_state=false --max_fps=30`) it logs
0 in chunks with no draw every time; the commands left (~700 to ~1,500 a
frame: 1, 2, 3, 4, 7, 8 to 12 with 18) are all in chunks with draws, the
cars' and the course's own state, which their units move with their
draws. In the menus and loading (before the race) it logs 0 in all.

### What moved

- **The post effects' chunks** (`post_effects/post_effects.cpp`,
  `post_effects/record.cpp`, `sub_821356B0` in
  `hooks/command_list_lifted.cpp`): targets (23, 24), the saved targets
  back (29), resolves (25), clears (26), the begin and end states (34, 35
  with their render states and blend control), sampler states (2), pixel
  constants and bools (7), the velocity pass's shader pair 32 and the
  motion blur's VS 100 upload (its own pass list's marker chunk where the
  upload chunk went). Ops recorded inside a chunk the game keeps open go
  into a pending chain (`draws::frame::Pending`), whose marker is put into
  the chunk before its next draw's marker (`draws::post::RecordMarker`)
  and at its end (`FlushPending`), so state and draws keep their order.
- **The scene target's passes** (`scene_target/scene_target.cpp`): every
  chunk a pass list of ours (targets, clears, the saved targets back, Z
  off, resolves), predicated tiling's commands 32 and 33 as ops
  (`kBeginTiling`, `kEndTiling`: the tiles' extent worked out from the
  tiling block's rectangles, as the replay's handler did), and the textured
  rectangle's render states (304 around the rectangle's draw) as pass
  lists around its marker.
- **`FramePasses::RecordConstants` and `RecordSamplers`** (slots 5 and 6):
  their ops a pass list, its marker in the caller's open chunk.
- **The movie frame** (`Movie::OnTick`, `hooks/command_list_lifted.cpp`):
  the single command 28 is an op (`kMovieFrame`, `Movie::RenderFrame`
  through our player) of a pass list handed to the queue at key 168.
- **The screen objects** (`ScreenObject::Record`, `sub_82130978`,
  `screen_objects/record.cpp`; the nitrous's radial blur): written by hand
  from its lifted translation. The viewport, the resolve into the object's
  texture, the render and sampler states, blend control 0x10706, vertex c0
  and the shared pair 8 are pass lists; the rings (a triangle strip) and
  the fan (a triangle list) are `draws::post` draws with the textured color
  program (pair 8's pixel shader is the post's pair 7's; its vertex shader
  only adds c0, the view's corner, to the position, done on the CPU;
  `draws::post::AddVertices` takes vertex lists). The fan and rings are
  read in host order. The game logic between (the fade's counter, the
  coordinates' updates, the settings handed to +88 and +92) is the
  original's. Its `--native_screen_objects` fallback to the lifted original
  in `debug/frame_state_diff.cpp` is gone. Checked once with the followed
  car's nitrous byte forced on (temporary, not committed): `Record` ran
  with its callees, its draws reached the render thread and were drawn
  (1,440 ring and 2,160 fan vertices, sane positions and coordinates, into
  the 1024x576 scene target), nothing recorded into the list, and the
  shown frame matched the run without the effect: as with the replay
  before (`screen-objects.md`), the draws land in a target the frame
  doesn't show afterward.
- Already moved in the first round, checked again: the cameras' targets,
  clears, resolves and `UseProjTex` (`cameras/cameras.cpp`), FramePasses'
  heads, `ScreenFades::RecordScissor` (`mode_tick/`).

Checked with attract races: the 150 frames from tick 300 against the
baseline (all within the known noise, at most 274 scattered pixels); the
counts above; no error lines.

### Not this unit's, found by reading

- Draw recorders still writing into the list: the cars' and the course's
  (`car_draw/`, `scenery_lists/model_draws.cpp`, `matrix_math`'s list
  product), the billboards' allocator path (`sprites/`,
  `interpolation/blend_state.cpp`'s `sub_8209C6E0` entry, unreached), the
  kind-1 primitives (`sub_8217A758`, `sub_8217C4C0`, never ran) and the
  debug text (`sub_8258C3A8`, stops the program).
- `docs/functions/screen-objects.md`'s `sub_82130978` row still describes
  the lift.py translation; it should say: written by hand through our
  renderer (pass lists and `draws::post` draws, the marker chunk at +84's
  key), the original's logic call for call.

## What's left

- The marker chunks themselves are still written into the command list
  and sorted by the render queue (step 4's mechanism, kept until part 2).
- (Second round, above: `RecordConstants`, `RecordSamplers`, the scene
  target's passes and the post effects' non-draw commands moved.)
- `graphics/resolve.cpp`, `predicated_tiling.cpp`, `device_state.cpp`,
  `single_commands.cpp` and `render_queue.cpp` record nothing of this
  unit's into the list; the render queue still sorts and replays it.
- The front end's menus weren't checked (only attract races were run for
  this unit); the fades go through `FlatRect` there too.
