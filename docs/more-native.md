# More native: the logic thread's register boundary

On `more-native` (2026-12-06). The goal: the main (logic) thread stops
spending time building register data for calls between native code and the
lifted code (`lifted::Args`, `lifted::Regs`, calls by address through
`lifted::Call` and the dispatch table, `std::function` callbacks over
`Regs`), and on per-access address translation where a hot path pays it.
The game's behavior stays exactly the same (the user's rule: behavior
changes are hard to debug).

## The survey

A main-thread profile of an uncapped attract race (25 kHz sampling, and
call edges from branch stacks, `perf record -j any_call,u`) put ~13% of the
main thread's cycles in the boundary: lifted bodies ~4.6%, `std::function`
callbacks ~3.7%, `Regs` adapters ~2.5%, `memory::`/`guest::` translation
~6.3% (the render thread has almost no lifted code). A swarm of seven
survey agents (four profile lenses, three code sweeps), a merge and two
verifiers listed 57 candidates (C01 to C57), each with its share, change
and blockers; all were confirmed on the race's per-tick path.

## What was done

- `lifted::TryDirect` (`src/hooks/direct_calls.cpp`), checked by
  `lifted::CallFromContext` and the car scene draw's call lambda before
  `Args` are built: hand ports answered from the caller's registers, with
  their entries' flags, results and fallbacks (the scene's folded getters
  `sub_820988B8`/`sub_820988C0`, `RenderQueue::Add`, `SceneFrom52`, the
  app's input source, `InputManager::GetPhysicalPad`, the action mapper's
  analog value, `RaceStates::DemoTick`).
- The render manager's scene memoized while the four host words it comes
  from are unchanged (`src/app_start_up/app.cpp`).
- `lifted::Args` keeps one vector register (no caller sets one).
- A swarm of nine agents, each owning its own files: the car overlays'
  children called by slot word, `updates.cpp`'s entry calls made direct,
  `UpdateMarker` and `FindModel` ported; the world sprites' and per-frame
  logic's direct calls; XAudio's calls from car sounds straight to their
  register steps; `LoadOverlay`/`StoreOverlay` without a runtime-width
  memcpy and other memory fast paths; track data and scenery read in
  place; diagnostics free when off; delegates called directly; camera and
  draw callbacks without `std::function` copies; AI driver updates,
  `Vehicle::UpdateTorqueSplit`'s mode 2 and `DemoTick` ported.
- AppCamera's per-tick thunks (`sub_820A8860`, `sub_820A8840`,
  `sub_820A8850`) taken out of `batch_003` (`lift.py reemit`), so their
  port runs.

Measured (two alternating main-thread profiles each, uncapped attract
race, cycles per logic tick): 9.64 -> 9.21 million (-4.4%); the boundary's
categories 2.0 -> 1.5 million. The render thread is unchanged.

## How it was checked

- The tick replay (`tools/tick_replay.sh`) against a baseline made from the
  build before the work (the stored `race_test.digest` no longer matches:
  see `docs/pad-replay.md`).
- An attract race's state digest: attract races repeat exactly (two runs
  of one build gave the same 860 ticks), so `attract_race.sh 30
  --state_digest=true --log_level=info` against a baseline from the build
  before covers the attract-only code the replay doesn't (`DemoTick`).

## Left

- Not worth porting now: Sparks::Record, Trail::Record and XACT's DoWork
  walk (C25, C35, C37; ~1,000 lines of lifted vector code each, ~0.04% each
  after the direct calls into them).
- Skipped as behavior changes: `ResetSprites` writing only the corners
  that get filled (C01's ~1%), Sparks::Record's empty chunk (C25).
- Skipped as changes to writes the remaining lifted code relies on: C27,
  C51. C47 needs a helper in `memory/` that keeps the raw-access
  diagnostics.
- Calls from lifted bodies to hand ports' entries measured ~0.05% of the
  call edges: a `lift.py` change emitting plain calls for them wasn't made.
- The largest remaining callbacks, `CarSceneDrawRootCalls`' and XAudio's
  `Caller` (~0.5% each), now reach their targets directly; what's left is
  their register bookkeeping.
