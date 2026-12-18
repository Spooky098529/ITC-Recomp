# Delta time: the race simulation stepped every frame

The plan (2026-12-18, on `merged-objects`, not started) for the shader
rework's step 7 (`docs/shader-rework.md`), which replaced a new
interpolation by the user's call: instead of drawing in-between frames by blending two ticks, the race's
simulation runs every frame, stepped by the frame's time, and the rest of
the game keeps its fixed 30 Hz tick. The user's call (2026-12-18): the "no
behavior change" rule is dropped, so the game may change.

## Why

The game never measures time: each pass of `App::Run` is assumed to be
1/30 s (`docs/frame-interpolation.md`, "Fixed time step"). Above 30 fps the
frames between ticks repeat the tick's frame since the shader rework's
step 5 deleted the old interpolation. Stepping the simulation by the
frame's time gives a new pose every frame without keeping and blending two
ticks.

## What steps by delta and what keeps the tick

Only the race's simulation needs delta time (the user's call): the car
physics, the collision world and track collision, the vehicles, and
whatever moves the cars and the camera (the race cameras follow the cars,
so they step with them or they judder against them). The rest keeps the
fixed step and its frame counters: the UI and UI movies, the HUD, the
menus, the race's state machines (laps, positions, the countdown), the AI
drivers' decisions, the player's input (the action mappers, already once a
tick, `docs/pause-menu-fix.md`), the sounds' logic and the scenery's
streaming. Those read whatever state the simulation has reached.

The game runs all of a tick as one update, so in races the logic pass is
split: the simulation's calls every frame, the rest on ticks. Where the
split goes is the call tree under "The timers" below.

The controls are set once a tick (the AI's and the player's) and the
physics integrates them every frame, so input latency stays a tick (reading
the pad every frame could come later).

## The time functions

- `GetTimeDelta()`: the seconds the current frame's simulation step covers,
  set once at the start of the frame; every read in the frame gets the same
  value. Clamped (a hitch or a load mustn't give one huge step; a range
  such as 1/240 to 1/15 s, to be decided).
- `GetTimeScale()`: `GetTimeDelta() × 30`, for what the game counts in
  ticks (a counter's `+= 1` becomes `+= GetTimeScale()`, a per-tick factor
  `k` becomes `pow(k, GetTimeScale())`).
- Main thread only (the game logic); the audio and render threads keep
  their own clocks.
- Behind a flag (`--delta_time`, off by default) while callers are
  converted: off, `GetTimeDelta()` returns exactly 1/30 and the game runs as
  now, so each converted caller can be checked against the state digest's
  baseline (the arithmetic is the same with 1/30 in place of the constant).

## The fixed 30 Hz side: an accumulator

For what keeps the fixed step, an accumulator rather than a modulo test:

- Each frame adds its delta to a counter.
- While the counter is at least 1/30 s, one fixed tick of the 30 Hz side
  runs (UI, HUD, race state machines, AI decisions, input mappers) and 1/30
  is subtracted.
- On frames where the counter hasn't reached 1/30, that side is skipped.
- The simulation runs every frame with the full delta either way.

A modulo test doesn't work: frame deltas rarely divide 1/30 evenly (1/144
doesn't) and frame times jitter, so it would skip or double ticks.

Open: a cap on ticks a frame (after a hitch or a load), and whether the
simulation steps before or after a frame's tick (before: the logic sees the
newest state; after: the tick's controls apply to the step that follows).

## The frame pacer goes

The accumulator decides when the 30 Hz side runs, which is the job of the
frame pacer's tick grid (`src/frame_pacing/frame_pacer.*`:
`WaitForNextFrame`, `WaitForNextTick`, `OnTickReleased`,
`RestartTickGrid`; the logic and render-only passes decided in
`renderer_hooks.cpp`), so the pacer is removed. What stays of its work:

- **The frame cap** (`--max_fps`): a plain frame limiter (a sleep before
  each frame), or presenting with vsync.
- **The menus** run on the same loop: drawn every frame, their tick run when
  the accumulator says, with no simulation step. Today they wait for each
  tick and draw at 30 fps (`WaitForNextTick`); this ends that. The menus'
  passes without a tick need checking (UI movie tracks already skip
  render-only passes, `--per_tick_ui_movie_tracks`).

## Left for later

- **Recorded inputs** (the user's call, 2026-12-18: fix later): attract
  races, the replays and the replay theater feed inputs tick by tick into a
  simulation that now steps by varying amounts, so they won't play back the
  same race. Until fixed they need the fixed step (the flag off).
- The state digest and frame dumps against a baseline only check "the same
  as before": with the flag on, the game changes by design.

## The timers

Every place in the race simulation's per-tick code that assumes the fixed
step, found by a swarm (2026-12-18, `find-sim-timers`: car physics, vehicle
and collision, cameras, the race tick and the AI; each area read by one
agent and checked by another). Being written.
