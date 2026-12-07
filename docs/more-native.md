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

## Round 2: address translation in the hand ports

The main thread's remaining boundary cost turned out not to be lifted code
(lifted bodies ~0.7% of its samples) but hand ports reaching objects that
live in host memory by their 360 address: each word read or written that way
goes out of line (`memory::HandleBytes`/`BlobBytes` failing, then
`RawHandleLoad`/`Store`, `OwnerLoad`, `LoadOverlay`, `CopyWithHandles`),
~6.2% of the main thread in an attract race. Heap and image addresses
(thread stacks included: heap pages since 2026-11-29) are reached inline and
cheaply.

A survey (call branch stacks attributing the translation calls to their
callers; seven area agents and a merge that read the top items) listed 58
items; group 1 (47, low risk, no blockers) was done by a swarm of nine units:
translate once and read through that (`memory::ObjectWords`, moved to
`memory/object_words.h`; `owner_fields::Fields`, moved to
`memory/owner_fields.h` with `ClassesFor` inline; `vl::GuestWords`, a
type's own `direct()`, `memory::LoadLoneWord`, `guest::PlainRange`): the
game's memcpy and `Buffers_Memcpy` (heap and image copies straight to
`memcpy`, `CopyWithHandles` skipping swaps that change nothing), the state
machines, the delegate calls, `Deliver`, the camera modes and quaternion
math, the car draw's cursors, car physics and collision, the race update,
the AI drivers' route records, input, XAudio's matrices, the car sounds.
Interpolation was left out (the user's call).

Measured against the build before (attract race, main thread, 25 s):
instructions a tick 24.12 -> 23.64 million (-2.0%; runs of one build agree
within ~0.05 million), the translation symbols 6.4% -> 5.0% of the main
thread's samples. Cycles a tick varied ±3% between runs of one build that
day (the PC busy), so instructions were the measure. The attract race's state
digest matched the build before (860 ticks).

Profiled and reverted: `CopyWord` made out of line with inline blob checks
(cost more than it saved: it had been inlined into the tire forces), the
sparks reset skipping elements already reset (its compare cost what the
memset did). `ObjectWords`' constructor must stay inline (its handle path is
out of line).

Then (2026-12-07), the shared path itself. A fresh profile put the
out-of-line translation at 4.7% of the main thread, spread over many
callers, the largest single cost `RawHandleLoad`'s path
(`RawObject`, `LoadOverlay`). Counted in an attract race (temporary
counters): of `LoadOverlay`'s loads about half are exact fields and half
bytes no field covers; ~7% take the overlay's copy and swaps, every one of
them part of a field or across fields no other field overlaps (none of
overlapping fields). Those now read and write the mirrored bytes in place
(`GuestBytes` in `memory/host_copy.cpp`: what the copy, `Swap` and the read
give). `ObjectWords`' window table had 64 slots and a plain xor: windows
evicted each other into `MakeModes`' lock and search (~0.1%); now 1,024
slots and a mixed key. Together -0.3% instructions a tick (23.66 -> 23.60
million, two pairs), the attract digest the same. The scenery's
`ObjectWordsAt` cache was counted too: 94% direct hits, 2% hits needing the
overlay, 4.5% misses, so it was left as it is.

Left (group 2 of the survey; each now ~0.1-0.2% of the main thread): X3DAudio's call tree with one context of
`Fields` (~2% of the translation calls, a wide edit of a strict-FP file); a
schema option for embedded objects' own `direct()`; a cheaper core path in
`OwnerLoad`/`RawHandleLoad`; the AI drivers' avoidance and the track wall
query, whose remaining blob reads need logging to find.
