# Shader rework, step 5 part 1: the frame's structure

One unit of step 5's first part (`docs/shader-rework.md`): the frame's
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

## What's left

- The marker chunks themselves are still written into the command list
  and sorted by the render queue (step 4's mechanism, kept until part 2).
- `FramePasses::RecordConstants` and `RecordSamplers` (`sub_82096360`,
  `sub_82096030`) still write commands 7 and 2 into the list when called
  through the vtable; in play only `Record` called them, and it no longer
  does.
- Not this unit's: the scene target's passes (`src/scene_target/`, with
  predicated tiling's commands 32 and 33), the post effects, the UI
  movies' scissor and the other systems' recorders still write commands.
- `graphics/resolve.cpp`, `predicated_tiling.cpp`, `device_state.cpp`,
  `single_commands.cpp` and `render_queue.cpp` record nothing of this
  unit's into the list; the render queue still sorts and replays it.
- The front end's menus weren't checked (only attract races were run for
  this unit); the fades go through `FlatRect` there too.
