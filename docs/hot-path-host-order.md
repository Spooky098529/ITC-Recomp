# Hot paths in host byte order (a plan, not started)

Written 2026-12-04 on `d3d11-speedup`, after the Athlon II's runs
(`docs/windows.md`, round thirteen). For the user's review.

## The goal

The user's rule: **no byte swapping outside loads from the game's files**.
It matters on the hot paths, so this plan is limited to them: the code that
runs every frame in a race reads and writes the game's objects as host-order
C++ structs, and swaps only where data is loaded from the game's files (and,
for the saves, where they're read and written).

This is part of what E5 leaves (`docs/e5-native.md`, "What's left of step 10":
1,590 schema types still in the 360's layout, 112,420 guest loads and stores
in the lifted code, 24,268 in the hand ports). Here only the hot paths'
types are converted, not all of E5.

## Why

On the Athlon II (512 KB L2, no L3) a pair of frames costs the main thread's
logic pass (~62 M cycles: the game's update ~28, its draw step ~21,
interpolation ~13) plus a render thread frame (~49), ~111 against the ~100
60 fps needs (`docs/windows.md`). The same code takes ~5-9x this PC's cycles
there, mostly memory latency. The hot paths still reach the game's objects
by 360 addresses (`guest.h`'s translation) in big-endian layout (`bswap` in
`Passes::State::Draw`, `guest::LoadWords`, `memory::LoadOverlay`,
`LoadHandleWords` in the Athlon's profile).

## The hot paths (the Athlon's `itc_068`, race seconds)

- Render thread: the render queue's replay and its command handlers
  (`graphics/render_queue.cpp`, `graphics/replay_commands.cpp`,
  `hooks/replay_commands.cpp`), `Passes::State::Draw` and the texture sets
  (`native/passes.cpp`), interpolation's constant replay
  (`BlendState_ReplayConstants`).
- Main thread: the draw step (`course_scenery::Draw` and `DrawArea`,
  `scenery_lists`, `car_draw`, `sprites`' billboards, `race_overlays`),
  interpolation's notes (`OnMultiply`, `Note`, reading the multiplies'
  matrices), the update (`race_world::Tick`, `vehicle::VehicleTick`,
  `car_physics`).

## The gap: who else touches a type

A type made host-order has to change in **every** function touching it, or
those functions read the wrong bytes. That includes:

- **Lifted code** (register-level C++ with raw guest loads and stores): it
  doesn't go through the schema's accessors, so a type it touches can't
  move until those functions are rewritten as typed C++ (or the type stays).
- **The command list**: written by ~50 recorders (hand ports and lifted
  functions) in big-endian slots, read by the replay. Its payload (command
  7's constants, inline vertices) can only go host-order once every recorder
  writes host order, and every reader (the replay, interpolation's notes and
  replay, the diagnostics) reads it.
- **Data loaded from files in place** (E5 step 5's blobs, kept in the
  guest's byte order): converted at load, so every reader of that blob type
  changes together.
- **What the GPU reads** (vertex and index data, textures): already swapped
  at upload; it stays as it is.
- **The saves**: their on-disk format is the 360's; swapped where read and
  written.

The E5 tools already find every function touching a type, raw accesses
included: the type measure (`tools/type_map.py`) behind
`tools/e5_movable.py` and `tools/e5_status.py`.

## The steps

1. **The list.** For each hot path above, the schema types (and raw
   addresses) it reads and writes, with every function touching each type,
   split into hand ports through the schema's accessors and lifted
   functions. Out of that, the types that can move now and the lifted
   functions blocking the rest. This sizes the work; nothing changes yet.
2. **The user's call** on the size and the order.
3. **Types that can move now**, area by area: storage host-order, swapped
   at load; each area checked before the next.
4. **The blocked types**: their lifted users rewritten as typed C++, then the
   type moved.
5. **The command list**, if the list says it's worth it: recorders and
   readers together.

Checks for each change: a build, an attract race, `tools/tick_replay.sh`
(the same game tick for tick against a baseline), a frame dump; the render
and main threads' phases (`--log_render_phases`) under Wine against the step
before; an Athlon zip at the end.

## Open questions

- How much of the Athlon's time the swaps and address translation really
  are, against the hot paths' own data volume (interpolation's tables, the
  per-draw lookups): step 1 should measure it before step 3 starts
  (`perf` locally, counting the guest accessors' share of each hot
  function).
- Whether the command list's payload is hot enough to be worth its ~50
  recorders.
