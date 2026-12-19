# Less threads: what a race runs, and what to cut for 2 cores

A read-only survey (2026-12-19), done by four agents, of the threads the game
runs and which of them a 2-core CPU can do without, since the game chokes on
one. The survey itself changed, built and measured nothing: its rankings are
estimates from reading the code, and "probably" marks what was inferred.
Items since done (1, 2, 3, 7, 9 and parts of 6) say so at their start, with
what was changed and checked. Paths are relative
to `itc_recomp/src/` unless they start with `itc_recomp/` or `docs/`. Check
each item on a 2-core PC with `--log_thread_cpu=true --log_frame_times=true`
before and after.

## The threads

About 11 threads in a race, not counting the GPU and sound drivers' own
(13 before XAudio's master and worker went, item 2).

Nothing is pinned to a core. A thread's "processor" is only the byte at +268
(`kPcrCurrentCpu`, 0x10C) of its per-thread block, which the game reads
(`threads/threads.cpp:121-129`, `151-154`, `193`); `KeSetAffinityThread` only
changes that byte (`threads.cpp:333-352`). Nothing in `src/` calls
`SetThreadAffinityMask` or `pthread_setaffinity_np`. The game's priorities are
stored and never applied (`KeSetBasePriorityThread`, `threads.cpp:318-329`);
the only host priority change is native audio's `THREAD_PRIORITY_HIGHEST` on
Windows (`audio/native_audio.cpp:248-253`).

The game's threads come from `ExCreateThread` (`threads.cpp:222-267`, a
detached `std::thread` each), called from two places only:

- `CreateThread` `sub_825BA380` (`frame_driver/thread.cpp:39-60`, through
  `Thread::Begin` `sub_8258DF18`);
- `XAudioEngine::Init` `sub_8245C198` (`xaudio/engine.cpp`), only with
  `--xaudio_inline_mix=false` since item 2.

A third, `Device::CreateWorkers` `sub_822B6D70` (the tiling worker, row 16),
went with the graphics library's `Device::Init` on 2026-12-19 (item 7).

| # | Thread | Where | In a race | Verdict |
|---|---|---|---|---|
| 1 | Host main: SDL window and events | `app/main.cpp:183-197`, `291` (`SDL_WaitEvent`; pads updated from `Gamepads_Read`) | Light | Keep |
| 2 | Waiter (joins the game's main thread) | `app/main.cpp:285-290` | Asleep | No cost |
| 3 | Game main thread: tick, Draw, pacing | `app/main.cpp:284` | Busy | Keep |
| 4 | Native audio: 187.5 mixes a second, each run on this thread (item 2; before, handed to XAudio's master and waited for) | `audio/native_audio.cpp:128`, loop `247-275` | Busy | Keep |
| 5 | SDL's audio device thread (`StreamCallback`) | `audio/native_audio.cpp:316-382` | Light | Keep (SDL's) |
| 6 | WASAPI management thread (Windows, SDL's) | — | Idle | — |
| 7 | D3D11 submit thread (`--d3d11_submit_thread`, default on; Vulkan has none) | `gpu/d3d11/submit_thread.cpp:205`; flag `native/renderer.cpp:80`, `416` | Busy every frame | Off on 2 cores (item 6; the launcher's "D3D11 Threaded Rendering") |
| 8 | Movie decoder | `movies/player.cpp:194` | Movies only | Keep |
| 9 | Debug threads | — | Off by default | — |
| 10 | Render thread (the game's FrameDriver thread, `FrameDriver::Init` `sub_82092358`; loop overridden) | `frame_pacing/renderer_hooks.cpp:228-241` | Busy | Keep |
| 11 | Worker pool 1, one thread | `framework/framework.cpp:482-520` | Probably taken for good by the archive loader's loop `sub_8209E118` (`hooks/archive_streaming.cpp:289-356`), streaming scenery | Keep |
| 12-13 | Worker pool 2, two threads | `framework/framework.cpp:482-520` | Idle (morph blends now run inline, `car_draw/morph.cpp:211-216`) | Could be one; no CPU cost |
| 14 | XAudio master `sub_8245BE08` | `xaudio/engine.cpp:1028-1053` | Not made by default | Cut (item 2, done) |
| 15 | XAudio worker `sub_8245BED0` | `xaudio/engine.cpp:1055-1066` | Not made by default | Cut (item 2, done) |
| 16 | Predicated tiling worker `sub_822B69A8` | Removed 2026-12-19 (was `graphics/predicated_tiling.cpp`) | None: no longer made | Cut (item 7, done) |

A race needs three busy threads (game main, render, native audio, which
now does all the mixing) plus light ones (SDL's window and audio, the archive loader). Cuttable: the D3D11
submit thread on 2 cores or fewer (XAudio's master and worker and the
tiling worker are gone, items 2 and 7).

## What to cut, by expected win on 2 cores

1. **Done (2026-12-19): without `delta_time`, `max_fps` is set to 30 at
   start-up (`app/main.cpp`).** The survey's finding:
   **Races redraw the same tick up to `max_fps`.** High. With `delta_time`
   off (the default) a race still releases render-only passes at the frame
   cap (`frame_pacing/time_step.cpp:152-165`, `FramePeriod` `65-71`). The
   shipped `itc_recomp/itc.toml` sets `max_fps = 144` with
   `delta_time = false` (its comment says the cap is for `delta_time`); the
   launcher greys the field out but still saves 144
   (`itc_recomp/launcher/main_qt.cpp:291-300`,
   `itc_recomp/launcher/main_win32.cpp:590-600`). The simulation step runs
   only with `DeltaTimeOn()` (`frame_pacing/game_messages.cpp:586-601`), so
   about 114 of 144 frames repeat the tick's state, each costing the main
   thread (the game's Draw), the render thread, the submit thread and the
   GPU. This is the cost behind CLAUDE.md's "frames above 30 fps repeat the
   tick's frame". Fix: without `delta_time`, release only ticks in races, as
   the menus do. First check that nothing visible updates on render-only
   passes (the motion blur's history, `post_effects/record.cpp:361`, is
   gated on delta time).

2. **Done (2026-12-19), fix (a): XAudio mixes on the native audio thread
   (`xaudio_inline_mix`, default on; `docs/audio.md`, "XAudio").**
   `EngineInit` makes the processors' buffers but no thread, so the count
   at +304 stays 0 and `Mix` runs the passes itself; the native audio
   thread's CPU byte is set to the master's processor (4) on its first mix
   (`threads::SetCurrentCpu`), which also fixes the mastering pass's
   mismatch below. `WaitForVoice` returns for the mixing thread itself, as
   `Mix` stores it as the engine's mixer thread. An attract race: 21
   threads instead of 23, no silence fills; in play the sound is unchanged.
   Not yet measured on 2 cores.
   The survey's finding:
   **Audio mixes on two game threads it doesn't need.** High.
   `StartXAudio` `sub_8259CD50` passes processor mask 48
   (`app_start_up/audio_manager.cpp:63`) to `SetUpProcessors` `sub_8245A828`
   (`xaudio/engine.cpp:432-476`): master on hardware thread 4, worker on 5,
   the engine's count (+304) 2. Each mix:
   - native audio sets mix-now (`Mix` `sub_8245BF80`, `engine.cpp:977-1018`)
     and waits;
   - the master swaps the lists and runs the passes `sub_8245B808`
     (`hooks/audio_volume.cpp`; XACT's callback `sub_825C2BA8` runs there,
     serially), releasing the worker's semaphore;
   - both take voices under the spin lock (`RunStage` `sub_8245B480`,
     `engine.cpp:771-802`) and meet at `Barrier` `sub_8245A940` twice
     (`engine.cpp:220-283`: 64 pauses, then a condition variable with a 2 ms
     timeout, `192-217`);
   - mix-done, and native audio runs the mastering pass.

   About 560 thread handoffs a second, and a barrier can't finish until both
   threads have a core. The mixing threads run at normal priority while the
   `HIGHEST` native audio thread waits on them. The SDK's default for mask 0
   is 16, one processor (`engine.cpp:454-456`); a "not a title" branch
   (`engine.cpp:449-453`) makes no thread at all, and `Mix` then runs the
   passes inline (`engine.cpp:999-1004`). Every reader of +304 handles 0, 1
   or 2: `Barrier` returns at once for 0 (`engine.cpp:223-225`), the
   semaphore is released only for a count above 1
   (`hooks/audio_volume.cpp:36-44`), and the buffers are sized by
   `SetUpProcessors`' count (`EngineSize`, `engine.cpp:519-523`). Fixes:
   - (a) mix inline on the native audio thread, no processor threads. Its
     CPU byte (probably 1 today, from `CpuFor`'s round robin) must then name
     a processor whose mix buffers exist (probably 4). The mastering pass
     already passes the current thread's CPU byte to `ProcessEffects`
     (`hooks/xaudio_engine.cpp:232-238`, `xaudio/voices.cpp:930-944`): a
     probable latent mismatch, harmless only while the master voice has no
     effects. `KeGetCurrentProcessType` must keep returning 1 everywhere
     (`RtlCreateHeap` reads it), so (a) needs its own switch rather than the
     "not a title" branch.
   - (b) the fallback mask 16: drops the worker, the semaphore, the barrier
     waits and most spin-lock contention, and keeps the hop to the master.

   If the threads stay, apply the priority they ask for (15).

3. **Done (2026-12-19): `WaitForVoice` sleeps until a processor's working
   voice changes.** Between checks it sleeps on a condition variable
   (`xaudio/voices.cpp`) that `RunStage` notifies each time its working voice
   changes (`WorkingVoiceChanged`; only when a thread sleeps, a 2 ms timeout
   as a safety net), the change count read before the slots so no wake is
   missed. `--log_xaudio_waits` now counts its calls, waits, sleeps and time:
   in a 60-second attract race (with item 2's inline mix) 6-69 calls every
   5 s, none waited, so the wait is rare; the sleep is for when the mixer is
   preempted. The survey's finding:
   **`WaitForVoice` spins with no pause, yield or sleep.** Medium-high when
   it happens. `sub_8245AE60` (`xaudio/voices.cpp:1462-1490`): a `for (;;)`
   that releases and retakes the spin lock and leaves and re-enters the API
   critical section until the voice leaves the mixer's six working slots
   (engine +144..+164). Its callers `StopOrTail` `sub_824619B0` and
   `CancelPendingStart` `sub_8245E428` run on game threads. With the mixer
   preempted it burns a core, and since critical sections aren't fair it can
   come close to a livelock. Fix: block on a counter and condition variable
   notified when the processors clear their slots (like `g_barrier`,
   `engine.cpp:192-217`), or at least pause, then yield, then sleep. Still
   matters after item 2 (done this way, above).

4. **Kernel spin locks never block.** Medium, mostly moot after item 2:
   with the inline mix, an attract race's `--log_xaudio_waits` shows the
   voice lock taken ~60,000 times a second and never found taken.
   `threads/spin_locks.cpp:53-66`: 128 `_mm_pause`s (`kSpinsBeforeYield`,
   `31`), then `std::this_thread::yield()` forever. It backs
   `KeAcquireSpinLockAtRaisedIrql`/`KfAcquireSpinLock` and XAudio's
   `SpinTake` (`xaudio/voices.cpp:1269-1297`); the comment there measured
   ~60,000 takes a second, 28% found taken. `sched_yield` and
   `SwitchToThread` don't hand the core to a holder waiting for one. Fix:
   spin briefly, then `std::atomic_ref::wait` (a futex, `WaitOnAddress`),
   notifying only when a host waiter count is nonzero.

5. **The Windows frame cap spins.** Medium on Windows.
   `frame_pacing/time_step.cpp:236-259`: a waitable timer to 1-2 ms before
   the deadline, then `YieldProcessor()` (a pause, not a yield); only the
   compat build calls `SwitchToThread`. It runs on every paced pass, on the
   main thread, while the render, submit and audio threads want the core.
   `docs/less-cpu.md` (Runtime 4) skipped it as idle time, which it isn't on
   2 cores. Fix: `SwitchToThread` in every build, or spin 0.25 ms at most,
   or the timer alone. Linux uses `sleep_until`, fine.

6. **The D3D11 submit thread.** Medium, needs measuring. A third busy thread
   in the frame; turn it off on 2 cores or fewer and compare
   `--log_frame_times`/`--log_thread_cpu`. Its `WaitQuery`
   (`gpu/d3d11/backend.cpp:948-969`) yield-polls for 1 ms, then
   `Sleep(1)`s, which is ~15.6 ms on Windows 10 and later without
   `timeBeginPeriod` (`time_step.cpp:98-106` asks for 1 ms only before 1803);
   with `--d3d11_wait_without_flush` off it's an endless yield loop
   (`backend.cpp:949-954`). Fix: a high-resolution waitable timer, or a
   D3D11.3 fence's event.

   **The GPU wait: done (2026-12-19), differently.** Nothing needed it but
   the constant buffer's `NO_OVERWRITE` maps, so it went: that buffer now
   discards on each frame's first map, and DXGI's frame latency (2, or 1
   with vsync) throttles at `Present` (`docs/d3d11-backend.md`, "Frames in
   flight"). Only timestamps and `WaitIdle` still poll a query. Whether the
   submit thread pays off on 2 cores is now only its CPU cost: still to
   measure.

   **A setting (2026-12-19):** players can turn it off themselves:
   "D3D11 Threaded Rendering" in the launcher (greyed out unless the
   renderer is D3D11), `d3d11_submit_thread` in `itc.toml`. Still on by
   default everywhere; an off default on 2 cores waits for the measurement.

7. **Done (2026-12-19): the tiling worker is gone, with the rest of the
   graphics library.** The survey found that `Device::Init` called
   `CreateWorkers` `sub_822B6D70`, which made one thread whose loop woke
   every 30 ms for nothing (~33 wakes a second; its wake `sub_822B6A78` and
   job `sub_822B6780` never ran), and that the predicated tiling code was
   unreachable apart from `CreateWorkers`: the menus' tiled view is our own
   pass ops from `scene_target/scene_target.cpp`
   (`draws::frame::Chain::BeginTiling`/`EndTiling`, using only the tile
   sizes from the game's display tiling data), and the game's own
   `Device::BeginTiling` `sub_825BED08` and `EndTiling` `sub_825BF200` are
   reached only through the lifted `Command::BeginTiling` `sub_82590968` and
   `Command::EndTiling` `sub_825909E8`. Now the display set-up
   (`hooks/video_mode.cpp`) makes the device as a zeroed block without
   `Device::Init`, so no worker is made; `graphics/predicated_tiling.*` and
   `hooks/predicated_tiling.*` were deleted, and the library's dead entries
   (the worker's job among them) are named stops in
   `hooks/graphics_unreached.cpp`.

8. **Small or no change.**
   - Worker pool 2 could be one thread (idle, no CPU).
   - The waiter thread costs nothing.
   - Merging the tick and render threads: not recommended. The handoff
     blocks properly and the overlap is useful; it's idle once item 1 is
     done.
   - The game-to-render handoff blocks properly (events, each waiter on its
     own condition variable, `threads/events.cpp:150-258`). Critical
     sections block with no spin count (`threads/critical_sections.cpp:173-208`)
     but aren't fair. Events share one process-wide mutex and notify while
     holding it (an extra switch, low).

9. **Done (2026-12-19): the archive loader unpacks on host pointers.**
   Not from the survey. The loader (row 11) blocks when idle, but its
   decompressor `UclBlock` (`sub_822947F8`, `archive/archive.cpp`) read and
   wrote every byte through `guest::LoadU8`/`StoreU8`: cheap with the old
   flat guest memory, a physical/handle check and a blob-table lookup a byte
   since E5. `Ucl::Unpack` now passes the block's unpacked size, and
   `UclBlock` translates the source and destination once and decodes on
   pointers, checked against both ends; a range that isn't one plain block,
   or a stream that would pass an end, goes the old way. A 60-second attract
   race unpacked 483 blocks (233 MB), every one identical to the old
   decoder's, none falling back: 459 ms against 1137 ms.

## Latent issues found on the way

- **`Sleep(INFINITE)` returns at once.** `SleepEx` `sub_82296F48` builds
  0x8000000000000000 for -1 (`lifted/batch_014.cpp:2677-2685`); `Deadline`
  negates it, which overflows (`threads/events.cpp:136-137`), so
  `KeDelayExecutionThread` (`events.cpp:474-482`) returns. No such caller
  found. `WaitForSingleObject(INFINITE)` is safe (`sub_82297D38` passes null
  for -1).
- **The worker pool's wait `sub_820956F0`** (`lifted/batch_002.cpp:1924-2079`)
  waits on the event only while the done list is empty; if the list holds
  other jobs but not this one it loops without blocking. Not seen in play.
- **`sub_82094C80`** (`lifted/batch_002.cpp:307-357`): `while ([this+248] != 1)
  Sleep(1);`. Not seen in play.
- **Dead spins with no yield:** `Device::WaitForWorkers` `sub_822B64A0`
  (`lifted/batch_015.cpp:1944`), `Device::WorkerJob` `sub_822B6780`, and
  `sub_8229D8A0` (`lifted/batch_014.cpp:4243`, a GPU wait step with
  `db16cyc`). Never run.

## Suggested order

Items 5 and 6 (1, 2, 3 and 7 are done, and 6's GPU wait and setting).
Check each on a 2-core PC with `--log_thread_cpu=true --log_frame_times=true`.
