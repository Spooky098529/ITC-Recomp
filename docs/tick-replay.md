# Working draws out once a tick (a lead, not started)

Written 2026-10-16 on `shader-lookup`, from a question of the user's: the
game only changes its state on 30 Hz ticks, so why does the renderer
work every draw out again on every frame? Brought up to date 2026-11-30
(`speedup-2`), after the PC renderer (`pc-renderer.md`).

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
