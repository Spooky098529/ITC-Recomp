# Step 4: the world-space sprites through our renderer

Step 4 of `docs/archived_docs/shader-rework.md` for the sprites and billboards system
(2026-12-18): the light glows' billboards and the race overlays (light
trails, smoke, particles, sparks, the light sprites, the marker above
opponents). It was behind `--scene_sprites_draws` (off by default) until
step 5's part 1 (below), which removed the flag: our draws are the only
path. It needs nothing else: it works with `--merge_draws` on or off and
with `--scene_course_draws` on or off. Interpolation isn't kept working. The
game was mapped in `docs/archived_docs/shader-rework-systems.md`, "Sprites, billboards and
particles".

## What moved

All of both recorders' draws, in every pass they draw in:

- **The race overlays:** `Sprite::Record` and `SpriteList::Record`
  (`sprites/world_sprites.cpp`, `SubmitOurs`). With the flag on, each sprite
  or list goes to our renderer:
  - The game builds its camera-facing quads on the CPU as before. They go
    out as host vertices, two triangles a quad, in the strip's order and
    winding (the merged lists' layout).
  - The transform is the object's matrix times the camera pass's
    view-projection, the same product `OpenAndRecordStates` made.
  - The state comes from the object: the cull mode from +72 and the blend
    from +68.
  - The texture is the state word, a game texture object, at stage 0.
  - The render queue gets a marker chunk at the same layer, with the same
    key (minus c3.z).
  - Nothing is recorded for the draw: no shaders, constants, texture,
    vertices or draw command.
- **The billboards:** `Billboards::Record` (`sprites/billboard_record.cpp`,
  `RecordOurBillboards`).
  - `Billboards::BuildVertices` still writes the quads into the game's
    vertex ring, inside the camera blend. Its commands go into a chunk
    that's never handed over, as the original's own chunk with nothing
    counted already was.
  - Our draw copies the quads from the ring as two triangles each (the quad
    list's 0, 1, 2 and 0, 2, 3).
  - The transform is the identity times (the view times the projection),
    as `RecordState`'s two multiplies.
  - The state comes from the material's alpha and blend modes.
  - The marker chunk goes to the queue at layer `set` + 4, key 0.0.
  - `RecordState` isn't run.
  - Alpha mode 1024 (the light groups with flag 0x200; seen in the attract
    race) sets a depth bias: render state 208, the alpha reference global.
    It's carried by the draw (`RenderState::own_depth_bias`, below).
- **Shaders, hand-written:** `native/glsl/scene/sprites/sprite.vert` and
  `.frag`.
  - Vertex inputs: the 24-byte vertex as typed inputs. The position is read
    as `uvec3` bits, since there is no 3-float vertex format.
  - Blocks: block 0 holds the transform (4 slots), block 3 the alpha test
    (function, reference).
  - Pixel stage: `texture()` times the vertex color, then the alpha test.
  - `systems/sprites.py` reads the slots from `draws/sprites/sprites.h`.
  - One program (variant 0). Its HLSL compiles with D3DCompile
    (`compile_scene.py sprites --check-hlsl`).
- **Data:**
  - Vertices: the frame's sprite vertices all go into one
    `draws::FrameMesh`, made at the hand-over. Each draw's mesh number is
    filled in then, through `AddedDraw`.
  - Transform and alpha-test blocks are kept by their contents. A draw takes
    the block that already holds its values, or one not used this frame,
    which is updated. A block is re-sent only when its value changes. There
    are about one transform per camera pass and two materials.
- **States the recorders leave to the pass,** read once from the replay's
  state at the original draws (a temporary survey, removed) and now
  constants in the recorders (`kOverlay*`, `kBillboard*`):
  - z test on, greater or equal;
  - blend operation add;
  - stage 0's mip filter linear, addressing wrap;
  - for billboards, also the min and mag filters (linear).
  - The billboards' blend mode 2 (alpha test, reference 64) wasn't seen.
    Its alpha function (greater) and its blend (source alpha) are guesses.

### The states left to the replay (a bridge, removed in step 5)

The game's chunks also left their render and sampler states set for the
chunks after them in the queue, and in step 4 our marker chunk
(`draws::sprites::RecordMarker`) carried the same render-state (command 1)
and sampler-state (command 2) items around the marker. The check found no
difference with or without them; step 5's part 1 removed them (every system
moves off the replay), so the marker chunk now holds only the marker.

### Shared files touched (small, each in its own place)

- `draws/draws.h`: `RenderState` gets `own_depth_bias`,
  `depth_bias_constant` and `depth_bias_slope`.
- `native/scene_draws.h` and `.cpp`: `PassInfo` gets the pass's depth bias
  and the scales from the game's units. `DrawList` sets a draw's own bias,
  or puts the pass's back.
- `native/passes.cpp`: `DrawSceneList` fills those in.

### Found on the way

`scenery_lists::RecordSceneListMarker` (the groundwork's) returns a bare
command slot as the chunk's header. Handed to `RenderQueue::Add`, the
queue's `ChunkChain::Run` reads that slot's first word's low halfword as
the chunk's kind. That gives 7, an unknown kind, and the run loops on the
same item forever (`graphics/render_queue.cpp`). A chunk for the queue needs
a kind-5 header (commands inline after it, up to command 36), as
`draws::sprites::RecordMarker` writes, or a kind 3/4 item pointing at the
commands, as `car_draw/part_batches.cpp` does.

## The check

Attract races, `--merge_draws=true --interpolate_draw_state=false
--max_fps=30 --replay_filters=false`, Vulkan, this PC:

- **Coverage:** with `--scene_sprites_draws_hide` (our draws left out,
  their markers kept), 4.5% of pixels differ at tick 300: the exhaust
  smoke, the tail lights' sprites, the barrier's reflectors and the lamp
  glows. The replay no longer draws any overlay or billboard (no inline
  draws with their shaders left in the replay).
- **One tick (300), off against on:** 0.0012% of pixels differ, by at most
  0.0042.
  - One baseline run differed from the others at the reflectors and in the
    smoke (0.75%). A second baseline matched the first exactly over 150
    frames, so that run was an outlier, not ours.
- **150 consecutive frames** from tick 300
  (`--native_renderer_dump_at_tick=300 --tick_replay_dump_frames=150`),
  off against on: 0 of 150 frames have a pixel differing by more than
  0.02. At most 0.08% of a frame differs by more than 1/255 (largest 0.004,
  the texture fetch's rounding). No flicker.
- **With `--scene_course_draws` too:** course only against course and
  sprites gives the same: 0 of 150 frames. The course's own known dots (61
  of 150 frames against the all-replay run, building edges) are unchanged.
- No draws skipped, no marker met another packet, 0 error lines.

Scripts used (not committed): the comparisons were made with numpy over
the PFM dumps, the share of pixels differing by more than 0.02 and by more
than 1/255 frame by frame.

## What's left

- **Not seen in the attract race:**
  - split screen (passes 1 and 2);
  - the mirror (pass 3, layer 53, view modes 1 and 2);
  - billboards in the reflection passes, if any;
  - the billboards' blend modes 2, 1, 8 and 16 (only 4 seen; 1, 8 and 16
    are drawn opaque, with a warning);
  - the marker above opponents (no opponents marked in an attract race);
  - the light trails at night.
  Their code paths are the same, but their inherited states weren't
  surveyed.
- **D3D11 not run** (built for Linux only here; the HLSL compiles).
- **Data on the GPU:** the quads are still built on the CPU every frame and
  uploaded as a frame mesh.
  - The billboards' source (the light file) is static per course. Uploading
    it once and expanding the quads in the vertex shader would remove
    `BuildVertices` and the vertex ring. The cull by distance and facing has
    to match.
  - The overlays could upload per-particle records once a tick instead.
- (Done in step 5's part 1, below: the billboards' chunk holding
  `BuildVertices`' commands, the marker chunk's state items, and
  `ScreenRect`, the marker's arrow.)

## Step 5, part 1 (2026-12-18)

The unit "sprites and screen objects" of step 5's part 1
(`docs/archived_docs/shader-rework.md`, "Step 5 in detail"): every recorder of the system
draws through `draws::` lists, so that nothing reaches the command list but
the marker chunk (the step 4 ordering, `draws::sprites::RecordMarker`, kept
for part 2 to replace).

### What moved

- **The flag is gone:** `--scene_sprites_draws` and
  `--scene_sprites_draws_hide` are removed, with the old recording paths
  behind them:
  - the overlays' 360 chunks (`OpenAndRecordStates`, the quads' commands, the
    merged lists' drawer draw; `--merged_light_trails` went with it);
  - `Billboards::RecordState` (`sub_8209C1A0`). Its direct entry for the
    retired originals now stops the program, named.
  - `RecordMarker`'s state items (above).
- **The billboards' vertex chunk:** `Billboards::BuildVertices` is called
  with no slot allocator (`sprites::SlotAllocator{}`). It still builds the
  quads into the game's vertex ring, which our draw copies, but it records
  no command 10 or 19 and opens no chunk. Alpha modes that aren't quad
  lists (points; the light groups never give one) draw nothing, with a
  warning.
- **The marker's screen rectangle** (`ScreenRect::Record`, `sub_82128E70`,
  and `Draw`, `sub_82129280`; `sprites/sprites.cpp`, `hooks/sprites.cpp`):
  the primitive drawer's shaders 1 and 2.
  - The quad is in the 1280x720 screen's pixels, the transform
    `draws::sprites::ScreenTransform` (the pixel's center at the position
    minus half a pixel, as the UI's draws).
  - The states are the chunk's own: render state 56 = 6, blending by +116,
    min and mag filters linear. Depth off, mip filter none and clamped
    addressing are taken from the UI's draws (layer 604 is drawn with
    them). Not logged: the rectangle isn't drawn in an attract race.
- **The minimap's markers** (`Triangle::RecordFlat`, `sub_8217C370`;
  `minimap/minimap.cpp`, `hooks/minimap.cpp`): the drawer's shaders 0 and
  0, a new program (variant 1, `kProgramColor`: `sprite.frag` with
  `VERTEX_COLOR_ONLY`).
  - The transform is `Primitive::RecordTransform`'s product, still made on
    the stack and noted (`minimap::PrimitiveTransform`); its slots are
    gone.
  - The states were logged from the replay at our markers: depth off, no
    culling, opaque.
  - `Primitive::RecordTransform`'s entry (`sub_8217AEA8`) now stops the
    program: only the lifted kind-1 recording (`sub_8217C4C0`, already
    stopped before it, never seen) called it.
- **The power graph's lines** (`Line::RecordFlat`, `sub_8217B508`;
  `power_graph/power_graph.cpp`): the drawer's shaders 1 and 0, a line list
  in the screen's pixels (`minimap::AddColored`). The states aren't the
  replay's: the graph is in the front end only, so they weren't logged.
  Depth off, no culling, alpha blending, as the UI's draws in the front end.
  The user checks the tuning and car list screens.

### The check

Attract races, `--merge_draws=true --interpolate_draw_state=false
--max_fps=30`, Vulkan:

- **150 frames from tick 300** against the baseline before the swarm: 0 of
  149 frames differ (the 150th was cut short by the timeout).
- **The replay's remaining draws** (`draws.txt`, one dump at tick 300):
  none of the system's shaders. The drawer's draws left (vertex shader 1,
  pixel shader 2, strips) are the UI's and the scene target's. The
  minimap's (`vs 5710A26B`, `ps 46E16128`), in the step 4 list of what was
  left, is gone.
- The attract race's camera doesn't show the minimap, so its markers aren't
  in the compared frames. Their lists were reached (the survey above).
- No error lines.

### What's left

- **The screen objects** (`ScreenObject::Record`, `sub_82130978`,
  `screen_objects/record.cpp`: the nitrous's radial blur) still record into
  the command list. This is lift.py's translation of 1,038 lines with 87
  indirect calls. It does three things:
  - resolves the frame into the object's texture (command 25);
  - binds one of the shared model shader pairs (`sub_825896D8`,
    `sub_82589700`);
  - draws the fan or rings.

  Moving it needs a resolve in our own passes (the frame structure unit's
  `draws::` resolve, which doesn't exist yet) and a hand-written port of
  that shader pair. It's never reached in an attract race (only the
  player's nitrous starts it), so it couldn't be checked here.
- **The minimap's map:** its course shapes go through
  `SceneryModel::DrawShape`, the course's (and `scenery_lists`') recording,
  not this system's.
- **Paths no longer reached, left in place:**
  - The vertex builder's entry for lifted callers (`sub_8209C6E0`, in
    `interpolation/blend_state.cpp`) still passes an allocator and so would
    record. Only the retired original `Billboards::Record` called it.
  - `BuildBillboardVertices`' allocator path is kept for that caller.
- **Not seen in a run:**
  - the screen rectangle;
  - the power graph (front end: the user checks it);
  - split screen;
  - the mirror pass;
  - the billboards' blend modes other than 4.
- **D3D11 not run.**
- **Elsewhere:** `scenery_lists/batches.cpp`'s help text still names
  `--merged_light_trails`, which no longer exists.
- **Data on the GPU** is as in step 4's list: the quads are still built on
  the CPU.
