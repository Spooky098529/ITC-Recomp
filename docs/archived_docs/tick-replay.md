# Working draws out once a tick (the tick replay; history)

**History (2026-12-19):** the tick replay (`--tick_replay`, the kept
frame, the in-between frames drawn from it) was deleted with the render
command replay in the shader rework's step 5 (2026-12-18,
`docs/archived_docs/shader-rework.md`, "Step 5's state"); the game draws through our own
lists (`src/draws/`), and delta time (`--delta_time`, off by default,
`docs/archived_docs/delta-time.md`) is what moves frames above 30 fps. The flags and
files named below no longer exist unless noted. `--tick_replay_dump_frames`
is still there and now dumps each drawn frame. `tools/tick_replay.sh` is a
different tool (the pad replayed by tick with the state digest,
`docs/archived_docs/pad-replay.md`) and still works.

Written 2026-10-16 on `shader-lookup`, from a question of the user's: the
game only changes its state on 30 Hz ticks, so why does the renderer
work every draw out again on every frame? Brought up to date 2026-11-30
(`speedup-2`), after the PC renderer (`pc-renderer.md`). The design, for
60 fps on a low-end test PC (`windows.md`, "Round thirteen"),
is near the end ("Design", 2026-12-04, on `tick-replay`), and what was
built and measured after it (`--tick_replay=on`, 2026-12-04).

"Working a draw out" here isn't GPU or shader translation. The PC renderer
removed those (no EDRAM, no register file, no shader translator, no GPU
packets; every shader from its GLSL). It means what still happens on
every frame: the game's Draw step records a command list, our replay runs
it, and our renderer turns each draw into Vulkan state and calls. That
work is the same on a tick's first frame and on its in-between frames,
though only interpolation's blended values change between them. Nothing
below is measured yet but the profile figures; the first step is the
diagnostic at the end.

## What happens now on an in-between frame

With interpolation, a race frame that isn't a tick is a **render-only
pass** (`frame-interpolation.md`, "Interpolation", "Passes"): the main loop
runs with Update skipped, so it draws the same game state again. At ~530
fps uncapped (attract race, 2026-11-30) that's ~17 frames a tick, 16 of
them render-only. On each:

1. **The main thread runs the game's Draw step again** and records a
   fresh command list from the same tick's state (`Scene::Update` flips
   the list and starts the recording on every pass). Its code is native
   now (B7, the lift sweep), but it's the game's logic, run in full.
2. **The render thread replays that list from scratch**: the render
   queue's replay (`gpu-functions.md`; `src/graphics/render_queue.cpp`,
   the commands' handlers in `src/graphics/replay_commands.cpp` and
   `src/hooks/replay_commands.cpp`) hands each command to our render
   state (`src/render/`), and `Passes::State::Draw`
   (`src/native/passes.cpp`) works each draw out again: shaders, texture
   sets, pipeline, constant blocks, vertex and index buffers, then the
   Vulkan calls through `gpu::Backend`.
3. **Interpolation substitutes blended values** as the replay uploads
   them (`BlendState_ReplayConstants`: cameras, world matrices, lighting;
   `frame-interpolation.md`, "Interpolation").

Only step 3 makes anything new. Steps 1 and 2 rebuild what the tick's
first frame already built. The per-draw caches so far (repeated state,
constant blocks, texture bindings, shader lookups) and the replay's
direct paths each made part of that rebuilding cheaper without removing
it.

Where the render thread's time went on 2026-11-30 (~9.1 M cycles a frame,
the thread that limits the frame rate; `native-renderer.md`, "The render
queue replay"): the Vulkan driver ~15% (its per-draw work: ~1,670 indexed
draws, ~545 pipeline binds and ~1,020 descriptor set binds a frame);
`Passes::State::Draw` ~10%; libc's `memcmp` ~8% (the caches' "same as
last time?" checks, mostly the latency of first touching what they
compare); interpolation's constant replay ~7%; the replay's layers and
handlers ~10%; Release's compare-and-swap ~4%. No single hot spot is left
there: the cost is the per-draw work as a whole, repeated on every frame.

## The idea

On a tick's frame, keep what each draw came to, in our own terms: the
pass and target, pipeline, descriptor sets, vertex and index buffers,
draw parameters, and where each constant block comes from (a fixed
upload, or one interpolation blends). On the tick's render-only frames:

- don't run the game's Draw step (main thread);
- don't replay the command list through the replay's handlers, and don't
  work the draws out again (render thread);
- emit the Vulkan commands from the kept list, writing only the blended
  constants fresh.

What's left per in-between frame: the blending, the constant uploads,
the Vulkan calls (the driver's per-draw work, ~15% of the render thread
on 2026-11-30) and the resolves. Both threads' work on 16 of 17 frames
could drop by a large factor, not a few percent. Menus have no
render-only passes, so this is for races only (where the load is).

Related, in `native-renderer.md` "Ideas for lightening the render load":
item 1 (redraw shadows and reflections once a tick) would skip whole
passes on in-between frames; this keeps every pass but stops working
them out again. Item 4 (splitting the render thread) would be less
needed if this works.

## Why it might not hold

From what's documented; each needs checking:

- **Do render-only recordings match the tick's?** The render-only
  recording numbers its products separately, and interpolation pairs
  them with the logic recording's by order and position (`frame-interpolation.md`,
  "Interpolation"; wheels are "paired by position"). So the two lists
  may not be the same draws in the same order.
- **Per-frame data.** Inline vertex draws get fresh data every frame
  (uploaded into the vertex arena, `src/native/vertex_arena.*`; the
  mirrors they once used went with `pc-renderer.md`'s step 1); loader
  bursts can land on render-only frames; and the "Per-frame logic"
  exceptions in `frame-interpolation.md` (blink timers, texture animations, the
  minimap's flashing, play time) run per pass, some of them put back
  around render-only passes.
- **Interpolation is tied to the replay.** It blends values as the game
  uploads them, matching uploads to products. It would have to blend
  into the kept list instead: a rewrite of how it feeds the renderer.
- **Skipping the game's Draw on render-only passes** was avoided before:
  re-running or skipping parts of the main loop broke things (skipping
  `Scene::Update` froze race loading; `frame-interpolation.md`, "Passes"). The
  render thread's half (replaying our own list instead of the game's)
  can be tried without touching the main thread's.
- **What our draws read that isn't the game's state:** the frame's
  resources (constant rings, descriptor pools and texture sets made per
  frame, the texture cache's generations, resolve destinations, the vertex
  arena's uploads). The kept list has
  to hold what lasts and rebuild what doesn't.

## First step: measure whether render-only frames repeat the tick

A diagnostic (e.g. `--native_renderer_log_tick_repeats`, every 5 s):
for each draw, hash its non-constant inputs (shader lookup key, the
fetch constants its shaders read, the render state, the vertex and index
buffers' addresses and counts, the target), and keep the
frame's sequence of hashes. Compare every render-only frame's sequence
with its tick's first frame:

- frames matching draw for draw;
- for the rest, where they diverge: how many draws, which ones (pass,
  shader, caller), and whether only constants differ;
- the same with constants included, split by whether interpolation
  blended them (expected to differ) or not (shouldn't).

If most frames match exactly and the differences are a known handful
(inline vertices, the per-frame logic exceptions), the design holds and
the render thread's half can be built behind a flag, with a check that
replays the game's list beside it and compares what each draw comes to.
If the sequences diverge often, this lead stops there.

## Measured (2026-11-30, `speedup-2`): `--log_tick_repeats`

The diagnostic above, as built: `--log_tick_repeats` (`src/native/passes.cpp`,
`TickRepeats`, off by default) hashes each draw in `Passes::State::Draw`,
just before its Vulkan calls, in parts: the draw itself (shaders, pipeline,
targets, primitive type and counts, index buffer, declaration), the render
states, the textures' and streams' fetch words and buffers, and each of the
four constant blocks as placed (system, vertex floats, pixel floats,
bool/loop). Each render-only frame is compared with the last logic frame
(the tick's first; `Renderer_ReplayingLogicList`), draw by draw in order, and
the counts are logged every 5 s. The hashing slows the game (~150 fps: about
4 render-only frames a tick instead of ~16); what it compares doesn't
depend on that.

In attract races (60 s and 40 s, six and four 5 s windows; the ranges are
over the windows):

- **What is drawn repeats.** 92-100% of render-only frames have the tick's
  draw count. 94-97% of draws match the tick's draw at the same place in
  their shaders, pipeline, targets, states, textures and buffers. The draw
  part alone matches in 98.6-100%, the states in 99.7-100%.
- **The differences are the inline draws.** Of the draws that differ only
  in their textures or streams, over 99% are inline draws (their vertices
  uploaded fresh each frame), most of them the textured sprite shader
  (`ps_9567C79307ACC6F5`, `sprite.frag`): the sprites and billboards, whose
  vertices the game makes on each pass from the blended camera. Only 32-40%
  of render-only frames match the tick in every draw (constants aside),
  because of these and the few frames whose draw count differs.
- **The constants don't repeat.** Of the draws that match otherwise, the
  vertex float constants are the tick's in only 1-3% (interpolation blends
  the cameras and world matrices there), the pixel floats in 64-72%, the
  system and bool/loop blocks in 100%. Only 1-2% of draws are the same in
  everything.

What this means for the idea (an estimate, not measured):

- The kept list would hold nearly every draw's structure, but nearly every
  draw still needs fresh vertex constants, a third of them fresh pixel
  constants, and the sprites fresh vertices. Those come today from the
  game's Draw step re-run on the main thread with interpolation blending
  the uploads; without that step, interpolation would have to blend each
  kept draw's constants itself (from the two ticks' values it already
  pairs), and the sprites' vertex generation would have to keep running.
- On the render thread, what would go is the replay (~10%) and most of
  `Passes::State::Draw`'s working out (shader lookups, texture sets,
  pipelines, targets, the caches' compares: together roughly another 20%).
  What would stay: the blending and constant writes (~7%+) and the Vulkan
  calls (~15%), since each draw's constants move and its descriptor sets
  are bound again. So roughly a quarter to a third of the render thread
  on in-between frames, not the "large factor" hoped for above.
- A larger version would also keep the tick's Vulkan command buffer and
  re-submit it on in-between frames, with each draw's constants read by
  its draw index from a per-frame buffer, so only the blended constants
  (and the sprites' vertices) are written. That would remove the driver's
  per-draw work too, but changes how constants reach the shaders.

Either way it's a large change to how interpolation feeds the renderer,
with the sprites and the frames whose draws differ as exceptions to
handle.

## Design (2026-12-04, `tick-replay`)

The goal: 60 fps in races with interpolation on, on a low-end test PC (Windows 7, Fermi GPU, `itc-compat.exe`, D3D11's Windows 7 path),
without adding input lag. A third command list in flight is ruled out for
that reason.

### Where the time goes now

The low-end PC's `itc_068` (`windows.md`, "Round thirteen", after the submit
thread) has the main and render threads alternating, so a pair of frames
(one tick at 54 fps) costs about 111 Mcycles:

- The main thread's logic pass, about 62 Mcycles: the game's Update about
  28, its Draw step about 21, and interpolation with the tick plans about 13.
- One render-thread frame, about 49 Mcycles: the replay about 13, per-draw
  setup and texture sets about 19, constants about 7, and the rest about 10.
  The rest is mostly the D3D11 calls recorded for the submit thread (about
  3.2), begin frame, present and the phase timer.

60 fps needs about 100 Mcycles a pair. `windows.md` explains why only these
two counts matter: cutting the main thread's in-between passes, or the
render thread's frames of in-between lists, is hidden by the alternation.
The tick replay is the change that ends the alternation without a further
frame in flight:

- the main thread runs only logic passes, about 62 of every 100 Mcycles;
- the render thread draws the tick's frame (about 49) plus in-between frames
  of its own, re-emitted from what the tick's frame kept.

**What a kept draw skips.** Phase by phase, from the measurements already
taken (M cycles a frame; low-end PC `itc_066` and `itc_068`, and this PC on
Linux with Vulkan, from `windows.md`):

| Phase | Low-end PC | Linux | On an in-between frame |
|---|---|---|---|
| replay (the render queue, the commands' handlers) | 12.4 | 2.1 | gone |
| draws (`ReadState`, `Passes::State::Draw`'s own work) | 15.2 | 2.4 | gone; a walk over the kept list stays |
| texture sets | 6.5 | 0.8 | gone; kept sets made again per frame slot, once each |
| constants (`BlendState_ReplayConstants` and the upload) | 7.1 | 0.85 | partly: the blend of the patched registers and the block writes stay |
| backend state, resources, draws, passes (the calls) | about 3.2 after the submit thread | 1.45 | stays, unchanged |
| begin frame, present | about 1 after the submit thread | 0.2 | stays |

The main thread's in-between passes (about 27 Mcycles each on the low-end PC)
are gone entirely.

### The flow of a tick

The flag: `--tick_replay=off|check|on`, `on` by default since 2026-12-04 (`off` before; `itc.toml` sets it too). `check` is the
validation mode described below. `on` is the tick replay.

With `on`, in a race (`GameMessages_InRace`), the flow is:

1. **The main thread runs only logic passes.** In `Renderer_WaitForFrame`
   (key 16), the pacer never picks a render-only pass. Instead, the pass
   goes on straight away through key 18 (`Scene::Update`: the flips), key
   20, key 1 and key 2 (`FrameDriver::StartFrame`, which kicks the render
   thread with the list just recorded). The wait for the next tick moves to
   just after that kick, in `StartFrame`'s wrapper:
   - `pacer.WaitForNextTick()`, then the logic-pass bookkeeping now done at
     key 16 (`BlendState_OnLogicPassStart`, `OnReplayTick`,
     `OnTickReleased`).
   - So each list is drawn as soon as it is recorded, as it is today.
     Nothing waits a tick longer: the sleep comes after the kick, where
     today it comes before it.
   - Every handler still runs once a pass, and every pass is a tick, so the
     game's main loop runs as it did on the 360: `Scene::Update`, the work
     memory's flip, the deferred frees and the input.
2. **The render thread draws the tick's frame** from the list, as today,
   and keeps it (below). It signals +392 (frame done) after that frame, as
   today. The kept frame owns copies of everything it needs from the list,
   so the main thread may flip and record over the list.
3. **Between kicks, the render thread draws in-between frames** from the
   kept frame (below). `Renderer_ThreadLoop`'s wait on +388 gets a timeout,
   the next frame slot. When the timeout passes with a kept frame and no new
   list, the thread draws one in-between frame.

The ticks run when they are due, as before, from the main thread's pacer.
In-between frames are paced on the render thread, by the same frame cap
(`--max_fps`, the cap's period counted from the last frame's start). Both
threads read one clock.

### The blend factor and lag

Today a frame's amount is `TickProgress()`, sampled on the main thread at
its pass's `BeforeDraw`; the frame is drawn about one pass later. The tick's
frame keeps exactly that: its amount `a0` is the logic pass's, sampled at a
time `s0` and drawn from a time `w0`. Each in-between frame drawn from time
`w` takes:

    a = min(1, a0 + (w - w0) / tick period)

That is the same delay from sampling to drawing as the tick's frame has, so
in-between frames show the game exactly as old as the tick's frame does.
The first frame showing a tick's input is the tick's frame, at the same
moment as today. Nothing is shown later than now: no input lag is added.

Once `a` reaches 1 (the newer tick in full), no more in-between frames are
drawn, because they would only repeat it. That can happen only when the
next list arrives more than `(1 - a0)` of a tick after the tick's frame.
On the low-end PC at 60 fps there is one in-between frame, at `a0 + 0.5`; with
`a0` about 0.27 (the Update's share), that is 0.77.

One in-between frame being drawn when a list arrives delays that list's
frame by what is left of it: on the low-end PC at most about 5 ms (estimated
below), on this PC under 1 ms. An in-between frame used to be skipped when
the next kick was expected before it would end (the last kick plus a tick,
less the frame's measured cost). Removed 2026-12-14: the measured cost
includes the GPU's, acquire's and present's waits, so on the ARM handheld it
dropped frames while the GPU sat idle (36-49 fps in the heavy area, 55-63
without it). Frames are drawn whatever the next list's time; at worst a
tick frame starts a few ms late.

### What is kept per frame

The tick's frame is kept at the `gpu::Backend` boundary, not in the
game's or our render state's terms. A thin backend wrapper (`KeptFrame`,
`src/native/kept_frame.*`) sits between `Passes` and the backend (Vulkan,
or the D3D11 submit thread). On a kept frame it forwards every call, and
also records it from `BeginFrame` to `EndFrame` as a list of operations
with their arguments: passes, viewports, scissors, depth bias, blend
constants, pipelines, `BindResources`, vertex and index buffers, draws,
clears, copies, blits, resolves (`DrawResolve`), gamma and the present's
shown image.

The objects an operation names fall into two groups:

- **Objects that last** are used again as they are: pipelines, shaders,
  images, views, samplers, the vertex arena's buffer and the targets'
  images. The operations name images, so they replay the same GPU work,
  but only if no image changes roles within the frame. A resolve hand-over
  does that: it gives the target's image to the destination texture, and
  the target draws on into the image the texture held. Kept frames are
  recorded without hand-overs (below, "The red glow").
- **Objects of the frame slot** are replaced per in-between frame:
  - **Texture sets.** A kept set is recorded as its inputs: shader, stage,
    views and samplers, from `MakeTextureSet`'s arguments. Each in-between
    frame makes each kept set once for its own slot. The backends'
    per-slot caches (Vulkan's `FrameSetCache`) make that cheap after the
    first frame in a slot. If that cost shows up, kept sets made once per
    tick come later.
  - **Constant blocks.** Each distinct block the tick's frame placed is
    kept: its bytes, and its patches (below). Placements reused within
    the frame stay shared. Each in-between frame writes each kept block
    once into its own ring (or hands it as `sources` on the Windows 7 path
    and to the submit thread), then binds by the new offsets.
  - **Inline vertices.** The bytes an `UploadBuffer` into the slot's inline
    region carried (from `PlaceInline`) are kept. In-between frames upload
    them again into their own slot's region and rebase the vertex and index
    buffer offsets that pointed there.
  - **Uploads that last** (texture loads, the vertex arena's re-copies of
    models) aren't repeated: their data is already in device memory.

The kept frame is replaced at each tick's frame, and it is released after
the frames in flight. Destroys run only in `Passes`' frames, which are now
tick frames only. A resource the texture cache retires is destroyed two of
its frames later, and the backend's `BeginFrame` has waited for the slot
before then, so no in-between frame still on the GPU uses it. As a
safeguard, a destroy of an object the kept frame names drops the kept
frame.

### How interpolation feeds the kept draws

The interpolation map's finding (read 2026-12-04): a product's blended
value depends only on the following:

- the tick's plans (both ticks' inputs, the decompositions, the camera
  pairs);
- the `TickProduct` it was matched to;
- the amount.

On a render-only frame, the render-only pass contributes nothing but the
address-to-product table, which the logic pass's own addresses already
cover (`tick_published_`), and the live poses. So the vertex constants can
be blended from what the tick's frame had.

**Patches.** While the tick's frame is replayed, `BlendState_ReplayConstants`
notes which constant registers it filled. A small per-register record
(stage, register, and what it was) is kept beside `render::Constants`:

- c0-c3 of a substituted product: the product (`const TickProduct*`), its
  plans and the live world, if any;
- c4-c7 when the world matrix was substituted, and c8.xyz when the eye was;
- a pixel register blended by `PixelConstantBlender`: per component, the
  previous and the tick's value, and whether it blended, took the tick's
  value or kept the recording;
- any other write to a register (`SetConstants` without substitution, a
  shader's literals, the single command 7 path) clears its record.

When `Passes::PlaceConstants` places new bytes for block 1 or 2, it reads
the records for the block's register range. A bitmask per 64 registers
skips ranges with none. The records become the kept block's patches, as
byte offsets plus what to compute.

On an in-between frame, each kept block's bytes are copied and each patch
is written at the frame's amount:

- products by `BlendProduct` with the tick's `ReplayFrame` (held by the
  kept frame), once per product a frame;
- the extras as today;
- pixel components as `previous + (tick's - previous) * a`, where they
  blended.

The rules about which components blend (slot switches, jumps, the camera
on a cut) depend only on the two values, so they are decided once, at the
tick's frame.

**Pixel constants, the one change in what's blended.** Today a render-only
frame's pixel uploads are its own recording, and its light slots (c8-c11,
c24-c27 of the 63-register uploads) hold the tick's own lights. The logic
pass's recording still holds the previous tick's (`frame-interpolation.md`,
"What gets blended", "from the last value"). Without render-only passes,
the in-between frames have only the tick's frame's values. So the light
slots would blend from two ticks back to one tick back: smooth, but a tick
late against the cars they light. This is the headlights' light on other
cars' bodies.

The check mode (below) measures how much that differs from today, before
anything is decided. If it shows, the slots' positions and directions are
extrapolated on in-between frames instead (`tick's + (tick's - previous) *
a`), which follows a light moving steadily; a slot that switched takes the
tick's value, as today.

**Live poses (the cockpit dials' needles).** Today the dials blend the car's
world on the main thread every pass. With `on`, the dial code publishes,
with the tick's frame, each needle's pose relative to the car and the car's
two tick worlds. The live patch computes the needle's world for the frame
with the same blend as `InputsFor` (`ScaledTransformFromWorldMatrix`,
`Blend`, the cut distance), moved to `interpolation/` so both threads share
it.

**Values the main thread bakes per pass today.** These need patches of
their own:

- **The glow** (`glow.cpp`). Its blended fields (c33's) and its history
  weight, raised to the frame's share of a tick, are written into its
  constants while it records. With `on` it records once a tick, with the
  weight for a whole tick. Its upload is patched per in-between frame:
  - the blended fields at `a`;
  - the weight as `w^share`, where share is the frame's time since the
    last frame over the tick period.

  The history resolve is replayed every frame, as today. The glow
  publishes the values it wrote, and the patch finds them in its pixel
  upload by value, as the race overlays' products are found.
- **The world sprites and light trails** (`per_frame_logic.cpp`). Their
  corners are blended by `TickProgress()` while they record, into guest
  vertices that an inline draw copies. With `on`, each publishes its guest
  vertex address, layout and both ticks' corners. When the kept frame
  copies an inline draw whose source range covers them, it notes their
  place in the kept bytes. In-between frames write the corners at `a`.
- **The light billboards** (`BuildBillboardVertices`) face the blended
  camera of the frame they were built for. In-between frames would draw
  the tick frame's quads: they move with the blended camera product, but
  face the camera as it was at `a0`. This is a facing error of a fraction
  of a tick's camera turn. The check mode and frame dumps show whether it
  shows. If it does, the quads are rebuilt on the render thread from each
  quad's center and size, kept the same way as the world sprites.
- **The motion blur's previous view-projection** is an ordinary product
  (`--motion_blur_by_tick`), so the patches cover it.
- **The HUD, UI movies, rival logo, overlays, minimap and play time**
  draw the same thing on every frame of a tick today (that's what their
  render-only exceptions are for). The tick's frame draws them once and
  they're kept.

### What stays per frame, what goes

Unchanged or no longer needed, since every pass is a tick:

- the blink timers, texture animations, minimap flash, play time, the UI
  movies' replay and tracks, the rival logo's redraw, the race overlays'
  redraw, the input skips and the random seed's save. Each only made a
  render-only pass repeat the tick, and with `on` none runs in a race.
  They stay for `off`.

Per frame, on the render thread (with `on`):

- the amount, the product blends, the pixel lerps, the glow's weight and
  fields, the world sprites' corners, the live needles;
- the backend calls, the inline uploads, begin frame and present.

`--log_fps` counts the render thread's frames as well when `on`.

### The fallback

Some frames aren't kept:

- frames with a movie (`CopyBufferToImage` and `DrawMovie` from the slot's
  staging);
- frames with a readback (`CopyImageToBuffer`: dumps, captures);
- frames whose recording overflowed;
- frames during which a kept object was destroyed.

For a tick whose frame isn't kept, the render thread draws no in-between
frames, and that tick shows at 30 fps. The check mode counts these per 5 s.

If races have such ticks often, `on` goes back to render-only passes (the
old way) for the tick after any tick whose frame wasn't kept. The main
thread reads the render thread's verdict when it decides the coming pass.
That verdict is one tick late, since the list being drawn is the one just
kicked. A list's way is pushed with it (`g_lists`), so the render thread
knows whether lists or its own frames fill the tick.

The point-5 case of the task ("frames whose draw count differs from the
tick's") goes away with the render-only passes: only the tick's recording
is drawn. In the check mode it's counted (below).

Outside races (menus) and with `--interpolate_draw_state=false` nothing
changes.

### The check mode (`--tick_replay=check`)

The main loop is today's: render-only passes and their lists are drawn the
old way. On top of that:

- The tick's frame is kept as with `on`.
- On each render-only frame, the render thread also makes what an
  in-between frame would make at that frame's amount: the kept blocks with
  their patches. It compares them, draw by draw, with what the replay just
  placed.

What it logs every 5 s:

- frames kept, and why the others weren't;
- the share of render-only frames whose draws match the kept frame in
  number and structure;
- per block type (system, vertex floats, pixel floats, bool/loop): the
  draws whose kept-and-patched bytes equal the replay's, and the largest
  difference in patched and unpatched registers;
- separately: the light slots, the inline draws (the world sprites, the
  billboards' quads), the glow;
- the kept frame's size (operations, blocks, bytes, sets, patches) and the
  time an in-between frame's constants took.

Nothing it does changes what is drawn. Its numbers decide the open points
above (the light slots, the billboards) before `on` is built.

### Steps

1. **`KeptFrame` and the check mode.** Recording at the backend boundary,
   the register records, patches and the comparison. This measures the
   design's assumptions. Checked by building on Linux and both Windows
   builds, and by attract races with `check` on Linux and under Wine.
2. **In-between frames from the kept frame**, still behind `check`. The
   render thread draws its own in-between frames instead of the render-only
   lists (whose replay still runs, for the commands' guest-side effects,
   but draws nothing). This checks the re-emission, the frame slots and
   the submit thread, with frame dumps of old against new.
3. **`on`: the main loop without render-only passes**, the render thread's
   pacing, the dials', glow's and sprites' published values, and the
   fallback. Checked by attract races, `tools/tick_replay.sh`, frame dumps
   (old against new, Linux and Wine), and `--log_render_phases` under Wine.
4. A zip for the low-end PC.

### The render thread's cost per in-between frame (an estimate)

The in-between frame's own phases are measured in step 2.

- **Low-end PC** (M cycles):
  - the backend calls, recorded for the submit thread as today: about 3.2;
  - the constants: about 2,000 products blended and the pixel lerps, about
    3 to 4. Today's 7.1 includes the substitutions' lookups and the
    payloads' swaps, which go;
  - writing the kept blocks: about 2 to 3 MB a frame estimated, about 1 to
    2;
  - the walk over the kept operations and the texture sets made again:
    about 2 to 4;
  - begin frame and present: about 1;
  - **total about 11 to 15**, against about 49 for a tick's frame and the
    task's 20.
- **This PC** (Linux, Vulkan): about 2.5 to 3 of today's 8.3.

So a tick on the low-end PC would cost the main thread about 62 Mcycles of
100. The render thread would spend about 49 + 13 for one in-between frame
(60 fps), with room for about three more before it reaches 100. The submit
thread, NVIDIA's driver thread and the GPU then set the limit, which these
measurements don't cover.

### Step 1 measured (2026-12-04): `--tick_replay=check`

The check, built (`native/kept_frame.*`): attract races of 30 s, on Linux
with Vulkan (144 fps cap) and under Wine with `itc-compat.exe`, D3D11's
Windows 7 path and DXVK. Each line below is one 5 s window (about 150 ticks
and 600 render-only frames); the two platforms agree.

- **Every tick's frame was kept** (no movies or readbacks in a race). A
  kept frame here: about 5,600 operations, 2,360 draws, 2,120 distinct
  constant blocks (1.2 MB), 430 texture sets, 4,150 interpolation sources
  and 14,000 patches.
- **Its constants at another amount cost about 50 to 75 µs a frame on this
  PC**: the sources about 25, the blocks patched about 30 to 50. That's
  under 0.4 M cycles at 4.7 GHz. On the low-end PC, at the 8 to 9 times a unit
  measured in round thirteen, it's about 2 to 3 M cycles.
- **Draws by place.** Each draw's state is compared as the operations leave
  it, so an op that one frame repeats and the other skips doesn't count:
  - 97 to 98.5% of render-only frames have the tick's draw count;
  - 94% of draws match the tick's structure (pipeline, texture sets,
    buffers, viewport, pass);
  - about 113 draws a frame differ only in their texture sets: resolve
    destinations whose images swap between frames (hand-overs). A kept
    frame names its own images throughout, so drawing it again does the
    same GPU work;
  - about 25 draws a frame are inline draws whose vertex count or offset
    differs: the sprites.
- **The blends.** Of the registers interpolation filled on the tick's
  frame, given again at the render-only frame's amount, 99.9% equal what
  the render-only frame uploaded, bit for bit. That covers products,
  world matrices, eyes, pixel registers and light slots. The rest are
  draws compared by place after a frame whose draw count differs, and
  probably the cockpit needles' live poses (not measured apart).
- **Registers left from an earlier frame** (read by a draw before any
  upload that frame) were all equal.
- **The registers that differ and aren't blended** are mostly the vertex
  blocks' +9 to +12:
  - the tick's frame has values such as `(1 1 1 1)` and `(0 1 0 0)`
    there, the render-only frames zeros;
  - about 1,000 registers a frame;
  - probably registers inside a shader's range that it doesn't read, or
    flags only a logic pass sets. In-between frames would carry the tick's
    values, which the game recorded for that state.
- **Pixel registers that differ:** about 8 a frame, the light slots
  (+8, +10, +24, +26) where the tick's frame recorded nothing to blend.
  This is the light slots' case above. With `on` there are no render-only
  recordings to compare with, so it is judged with `on` itself.
- **Inline uploads:** 18 to 22% equal. The sprites, billboards and screen
  rectangles are re-made on every pass, as expected.

So the design holds:

- the tick's frame can be kept as a whole;
- its blends can be given again at any amount, cheaply and exactly;
- what differs is the expected list: the sprites, the light slots, the
  images swapped by hand-overs, and the unblended registers above.

## `--tick_replay=on` (2026-12-04, steps 2 and 3)

Built on `tick-replay`, off by default at first; on by default since
2026-12-04 (`speedup-misc`, the user's call, after an attract race on Linux
and one under Wine on D3D11 with no flag given: every tick kept, no bind left
out, no error lines). In races, with interpolation on:

- **The main thread** runs only logic passes. Its wait for the tick moved
  from `Renderer_WaitForFrame` (tick handler 16) to just after
  `FrameDriver::StartFrame`'s kick (handler 2, `Renderer_AfterStartFrame`,
  called from the tick handlers' hook in `game_messages.cpp`), so the list
  just recorded is drawn at once, as before. The first pass in a race still
  waits in handler 16, and the first pass after one doesn't wait again.
- **The render thread** (`Renderer_ThreadLoop`) draws each list as it comes
  and keeps it (`KeepingBackend`). Between lists, at each frame slot of
  the cap, it waits for the next list with a timeout. If none comes, it
  draws an in-between frame (`KeepingBackend::DrawKept`) at `a = a0 + (now
  - list start) / tick`, where `a0` is the list's amount. It draws none
  once `a` reaches 1 (none is skipped for its cost since 2026-12-14).
- **An in-between frame** replays the kept frame's calls in a frame slot of
  its own:
  - the constant blocks are copied into the ring with interpolation's
    patches at `a` (`BlendState_EvaluateKeptSources`);
  - the inline vertices are copied into the slot's part of the arena, with
    the vertex and index buffer offsets rebased to it;
  - the texture sets are made again for the slot.

Per frame (with `on`), besides the products, world matrices, eyes and pixel
lerps of step 1:

- **The glow's history weight** is raised on the logic pass to 1/(the last
  tick's frame count), so its frames together fade as a tick did at 30 Hz
  (`glow.cpp`, `Renderer_FramesPerTick`). Its blended fields (c33's) stay
  at the tick frame's amount.
- **The cockpit needles' live poses**: the dial code hands over each
  needle's pose on the dash and the car's two tick worlds
  (`BlendState_SetLiveCar`). The kept frame then poses the needle on the
  car blended to the frame's amount, as `InputsFor` blends it. Not seen in
  play yet: the attract races use the chase camera.
- **The world sprites and light trails** (sprite lists and single sprites,
  `per_frame_logic.cpp`): each blended corner is noted on the logic pass
  with its two ticks (`BlendState_NoteSpriteCorner`). Once the frame is
  done, each is found in the kept inline vertices by its value. In-between
  frames write it at `a`. All of them are found: about 250 to 350 corners
  a tick.

The game's tick-based logic is unchanged: every pass is a logic pass, as
the game at 30 fps runs it.

### Checked

- **Attract races** (Linux, Vulkan, 144 cap): 30 ticks/s, 4 in-between
  frames a tick (`fps 150`, "in-between frames 120"). Every tick in a race
  is kept with its sources, no bind left out, no error lines.
- **Frames** (`--tick_replay_dump_frames=N` with `--native_renderer_dump`
  and `--native_renderer_dump_at_tick`: the shown image of each tick frame,
  each followed by the kept frame drawn at five amounts):
  - the kept frame at the tick frame's own amount equals the tick frame
    (mean difference 0.0000 on Vulkan, 0.0001 on D3D11);
  - its amounts step the scene evenly (the road's dashes move down by
    equal steps, about 0.0135 mean difference each).

  Diagnostics found on the way:
  - patching every register with zero gives a white frame, so the patches
    reach the GPU;
  - drawing at amount 4 moves the scene three ticks ahead.

  The dumps' own waits stall the render thread for a few ticks. A tick
  after such a stall can be replayed with the next tick's published
  `ReplayFrame` (the main thread publishes it while the render thread is
  still behind), and then it has no sources. That is a hazard the old way
  has too, after any long render-thread stall. It wasn't seen without
  dumps.
- **Under Wine** (`itc-compat.exe` with D3D11's Windows 7 path and its
  submit thread; `itc.exe` with Vulkan and with D3D11): the same counts,
  and the same frame sequence results on D3D11.
- **The pad replay** (`tools/tick_replay.sh`):
  - with `on`, race 0 matches the baseline for its 112 ticks. Then the game
    takes a different way through the menus to race 1 (1,482 reads skipped
    to line up);
  - `off` with `--max_fps=30` takes the same different way. `on` and `off`
    at 30 fps match in game state on every tick both have (the pad column
    differs only after the recording runs out). `on` matches itself.

  So `on` plays as the game at 30 fps. The baseline was recorded at 144
  fps, and it depends on the frame rate. The likely reason, found on the
  way: `App::Update` (`sub_82093DC0`) tests Start's pressed bit on every
  pass and toggles the pause with it (messages 0 and 2, flag +112). In
  `off`, `--log_input_reads` shows those tests returning 1 on a race's
  render-only passes, so a press is probably acted on once a pass of its
  tick, not once.
- **Speed, this PC** (Linux, Vulkan, uncapped, attract races, two
  alternating runs each):
  - about 580 fps with `off`, about 1,290 with `on`;
  - with `on`, the main thread is at about 6% of a core and the render
    thread at 58%.

  `--log_render_phases`: an in-between frame's own work ("in-between
  frames") is about 2.8 M cycles, plus the backend's phases. That is about
  5.3 M cycles a frame on average, tick frames included, which is the
  estimate above.
- **Speed under Wine** (D3D11's Windows 7 path, uncapped): about 245 fps
  with `on` against 252 with `off`. Every thread there is under 25% of a
  core, so Wine and DXVK's presentation holds it, not the CPU.
  - Per 60 fps frame (`--log_render_phases`, 60 cap): the main thread does
    about 4.6 M cycles with `on`, against 8.9 with `off`;
  - the render thread does about 6.6 against 8.4.

- **The red glow** (fixed 2026-12-04): with `on`, races had a red,
  washed-out 3D scene. The glow's bright pass came out a flat red (about
  0.32, 0, 0), fed through the glow history into the tick frames too. The
  sprite corner patching was ruled out (`--blend_world_sprites=false`
  notes none, still red). With `--native_renderer_hand_over_resolves=false`
  the frame matches `off`. A hand-over swaps images between a target and
  a texture within the frame, and the kept frame replays the tick frame's
  images without redoing the swaps. So an in-between frame reads images
  (the glow history among them) that the tick frame had since drawn into
  for other roles. Now the frames the keeper records copy their resolves
  (`Renderer::BeginFrame`, `keeper_->keeping()`); other frames still hand
  over. Cost: none measurable (hand-over off on every frame, `off`,
  uncapped, two alternating runs: 585.9 and 584.3 fps against 583.7 and
  559.0). An attract race's frame sequence steps smoothly, with every
  noted sprite corner found. The pad replay with `on` matches an `on` run
  from before the fix on every tick (races 0 to 2: 124, 234 and 48 ticks).
  A drive by the user (`itc_6699`) looked fine: 77 log intervals with
  every tick kept, no bind left out, every sprite corner found, no error
  lines.

### Left open

- **The low-end PC:** `itc-tick-replay-3d50cb4a-win-amd64.zip` (its `itc.toml`
  sets `tick_replay = "on"`; maps in `itc_recomp/out/dist/…-maps/`). Its
  `--log_render_phases` and `samples.txt` will show whether the render and
  submit threads hold 60 fps there.
- **The pixel light slots** (the headlights' light on other cars) blend
  from two ticks back to one tick back. That is the original game's own
  lag: its tick records each object's lighting before it moves the lights
  (`frame-interpolation.md`, "Each upload blends from the last value"), so
  at 30 fps the light is a tick behind the cars. `off` only hid it, its
  render-only passes recording again after the lights move. Left as is,
  the user's call (2026-12-04): no change to the game's lighting.
  Extrapolating them was tried and reverted.
- **The light billboards** face the tick frame's camera. Not yet judged in
  play.
- **The glow's blended fields** stay at the tick frame's amount.
- **Ticks not kept** (a movie, a readback) draw no in-between frames. None
  were seen in races; the 5 s log counts them with the last reason. The
  fallback to render-only passes isn't built.
- **`--tick_replay=check`** still compares render-only frames, but `on`
  has none, so check and `on` are separate modes.
