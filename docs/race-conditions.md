# Race conditions and hangs

What a read-only audit of the whole source (2026-12-29, at 4953553d2) found
about threads getting in each other's way, and about waits with no way out.
Things that run at the wrong rate or on the wrong passes are in
[timing-bugs.md](timing-bugs.md). **R1 and R5 are
fixed** (2026-12-29); nothing else here is yet.

Paths are under `itc_recomp/src/` unless they start with `docs/` or
`thirdparty/`. Line numbers are from that commit.

How sure each entry is:

| Label | Meaning |
|---|---|
| **Seen** | It happened in a logged run, and the code explains it |
| **Checked** | Both sides of the code were read, then read again. The flaw is real; that a player has met it isn't shown |
| **Read** | One audit pass read it. Check it again before fixing |
| **Latent** | The flaw is there, but nothing in play was found to reach it |

## Where the known bugs stand

| Bug | State |
|---|---|
| A race sometimes never starts: stuck on the rival intro, the game still running | **Fixed**, most likely: [R5](#r5-the-rival-logos-loaded-mark-can-be-lost). Too rare to show by playing. The other candidates: [below](#a-race-that-never-starts) |
| The camera flickers in a paused replay | **Fixed.** Not a race: [timing-bugs.md](timing-bugs.md#the-flicker-in-a-paused-replay) |
| Menu music sometimes doesn't start | Most likely timing: [timing-bugs.md](timing-bugs.md#menu-music-that-doesnt-start). When every sound was missing, it was [R1](#r1-the-game-starts-with-no-sound-at-all), now fixed |

## A race that never starts

What was seen: the game stuck on the rival intro and still running, not frozen.
That is what [R5](#r5-the-rival-logos-loaded-mark-can-be-lost) does, fixed
2026-12-29. No log shows it: the shipped `itc.toml` has `log_level = "off"`, and
the waits on the way into a race log nothing when they stick.

The rest of this section is for a race start that still sticks, or a full
freeze. **The first step is then logging, not a fix.**

### Waits with no time limit and no log

| Wait | Where | Waits for |
|---|---|---|
| `CourseSetup::WaitCourse` | `race_loading/race_loading.cpp:84` | Scenery, collision, route, text, data tables |
| `CourseSetup::WaitDraw` | `race_loading/race_loading.cpp` | Archive queue empty, then the fade |
| `RaceStates::StageLoadTick` | `lifted/batch_008.cpp:2509` | `CarsLoaded` (`lifted/batch_007.cpp:8045`): every car's `SceneModelPollLoad`; then an empty queue, over 30 ticks, fades |
| `RaceStates::RollingLoadTick` | `lifted/batch_008.cpp:2938` | Step 1: race flag 0x1, set when the intro cutscene ends |
| `RaceStates::StandingLoadTick` | `lifted/batch_008.cpp:3396` | Queue empty, over 30 ticks, fades |
| `RaceStates::StandingStartTick` | `race_states/racers.cpp:211` | Cars near, still for 30 ticks, AI settled |
| Main waiting for the render thread | `frame_pacing/renderer_hooks.cpp:250` | The frame's end |

`CarScene::LoadsDone` (`scene/scene.cpp`) already warns after 5 s
(`CarScene::LoadsDone: scene ... not done for`). It covers leaving a race, not
starting one. None of the logs has that line.

### What to add

1. The same 5 s warning in each wait above: the state, the step, which
   condition is false, and `archive::DescribeForStall()`. For cars, also the
   racer, the slot, `decals_state` and each part's state. For the intro, the
   script and the logo's flags.
2. A watchdog on its own thread: main hasn't made a pass for N seconds, and
   what each thread is waiting on.
3. A warning when `WaitForVoice`, a critical section or an event waits over 1 s.

If it locks up before that exists, leave it frozen and dump every thread's
stack (`thread apply all bt`):

| Main thread is in | Points to |
|---|---|
| `f820920D8`, and the render thread in `vkWaitForFences` | [R3](#r3-a-failed-vulkan-submit-is-waited-on-forever) |
| `f820920D8`, and the render thread in `vkQueuePresentKHR` | [R12](#r12-a-hidden-window-with-vsync) |
| `WaitForVoice` | [R4](#r4-main-waits-forever-on-a-stuck-mixer) |
| The normal loop, still ticking | One of the waits above |

What the player notices also narrows it: whether the picture is fully frozen or
still fading, whether the sound dies, loops or plays on, and whether the race
was started from the parking area or from the career menus.

### Candidates

| Candidate | Fits? |
|---|---|
| [R3](#r3-a-failed-vulkan-submit-is-waited-on-forever) failed submit | A true freeze. No log shows a submit failing that way |
| [R4](#r4-main-waits-forever-on-a-stuck-mixer) stuck mixer | A true freeze seconds into a race, seen in four runs of a mod test |
| [R5](#r5-the-rival-logos-loaded-mark-can-be-lost) rival logo | **Fixed.** The intro never ends. Window of a few instructions; only some rolling starts |
| [R7](#r7-a-full-load-queue-drops-a-load-silently) full queue | Never loads. Unlikely: 960 slots |
| Standing start repeating | [timing-bugs.md, T9](timing-bugs.md#t9-the-standing-start-can-repeat-forever). The picture keeps moving |
| Cold shader cache | [timing-bugs.md, T12](timing-bugs.md#t12-shaders-and-pipelines-compile-while-playing). A stall that ends |

### Ruled out by reading

- **The main and render threads deadlocking on each other.** The queue between
  them never blocks, and no lost wakeup was found.
- **The graphics device lock.** No holder waits for the loader or the other
  thread, and none takes it twice.
- **The loader's work semaphore and queue.** Every order of queue, wake, pick
  and cancel leaves it awake or with a signal waiting, on the plain and the
  asset cache path.
- **Loads finishing before their owner writes "loading".** Fixed on 2026-12-12
  with `LoadMarks` and `HoldPicks` (929bc5875), still in place.
- **The car decal gap** ([R6](#r6-the-holdpicks-gap)), with the retail files.
- **Parking area loads cancelled while still marked "loading".**
  `CancelQueued` does leave its owners at "loading", but the screen can only
  leave after its cars, pictures, movies and scenery have loaded.
- **Saving.** There is no save thread, and nothing at a race's start waits on it.
- **The race's teardown freeing scenery under the loader.** It waits for an
  empty queue first.

## Findings

### R1. The game starts with no sound at all

**Fixed 2026-12-29:** `ItcAudioSystem::Register` stores the handle in the driver
object itself, under the lock the audio thread takes before it looks for work, so
no mixer call can come first. It was too rare to show the fix by playing. Before
that:

**Seen**, in 2 of about 1,730 logs from builds that mix on the native audio
thread (2026-12-25 and 2026-12-26). High. Ours, not the original's.

**Threads:** main and "native audio". `audio/native_audio.cpp`.

1. Main, in `AudioRenderDriver::Register` (`824657E0`), calls
   `ItcAudioSystem::Register`. It gives the client 8 credits, starts the device
   and wakes the audio thread.
2. The audio thread runs the mixer before main has stored the handle in the
   driver object.
3. `Submit` reads handle 0, logs `frame for unknown driver handle 00000000` and
   drops the frame. The credit is gone.
4. After 8 of those there are no credits. Credits only come back when a queued
   frame is played, and none is queued, so the mixer never runs again.

**The player gets** no sound until a restart, menu effects included.
**Check:** that error line, then `0 frames played`. `log_level = "error"` is
enough.
**Not done:** giving the credit back when a submit is refused. Nothing should need
it now.

### R2. `Archive::WaitIdle` can return while the loader is busy

**Checked**; six auditors found it independently. Medium to high. The original
has it too. Not tied to a known bug.

**Threads:** main (`archive/archive.cpp:321`) and the loader (end of its loop in
`hooks/archive_streaming.cpp`).

*A leftover signal:*
1. Main sets `idle_wanted` under the queue lock and releases the lock.
2. The loader finishes the last request, clears `idle_wanted` and signals `idle`.
3. Main reads `idle_wanted` as 0, outside the lock, and doesn't wait. That is
   right this time, but the semaphore keeps its count of 1.
4. The next `WaitIdle` with work queued takes that old signal and returns at
   once. The loader signals again later, so every later one does the same.

*An early signal:* the loader finds the queue empty; before it tests
`idle_wanted`, main queues a file and sets it; the loader then signals with that
file still queued.

**Who relies on it:** `LocationScreen::Unload` (`lifted/batch_012.cpp:14672`)
frees the scenery right after it, so the loader could write into freed memory.
The type 2, 5 and 12 modes wait for their text with it, and so does start-up.
**The player could get** a crash or damaged scenery when leaving the parking
area, or missing text.
**Check:** log `idle`'s count on entry; it should always be 0.
**Fix:** decide whether to wait from what was seen under the lock, and have the
loader test, clear and signal under the lock, only when the queue is empty.

### R3. A failed Vulkan submit is waited on forever

**Checked** for `vulkan`; the other three backends **read** as the same. High if
it happens. Ours.

`gpu/vulkan/backend.cpp`:
1. `EndFrame` resets the frame's fence, then `vkQueueSubmit` fails (out of
   memory, say). It's only logged.
2. Two frames later `BeginFrame` waits on that fence with no limit (`:746`).
3. Main waits for the render thread, so everything stops.

`RunNow` ignores its submit's result in the same way (`:1110`). Copies: enhanced
(wait `:800`, submit `:1059`), rt (`:924`, `:1221`), vr (`:807`, `:1077`).

**Check:** `native renderer: vkQueueSubmit: -1` or `-2` near a log's end.
**Fix:** never wait on a fence that wasn't submitted; check the wait's result.

**A lost device (-4) is related.** The waits return, but nothing recreates the
device: the picture stays frozen while the game runs on slowly. **Seen** in two
logs of 2026-12-23, after switching FSR on; that cause was fixed the same day
(83f8f93cd). D3D11 has no handling either (`gpu/d3d11/backend.cpp:1286` only
logs `D3D11: Present:`). Surface loss isn't recovered from in Vulkan. **Fix:**
log it once, then recreate the device or stop with a message.

### R4. Main waits forever on a stuck mixer

The freeze is **seen** in four runs of one mod test (2026-12-26); the reason is
a guess. High.

About 1.3 s after start-up the mixer stopped (`0 frames played`). Main stopped
about 5.5 s later, a few seconds into a race. The window still closed normally.
The mod replaced sound files, race effects' wave bank included, and the next run
without those files was fine.

The likely wait is `WaitForVoice` (`xaudio/voices.cpp:1497`): it only ends when
the voice leaves the mixer's working slots, and its 2 ms limit just checks again.
**Fix:** find why the mixer stops on a bad bank (`WaveBankToHostOrder`,
`car_sounds/car_sounds.cpp:137`, returns silently on a wrong header), and log a
long wait.

**A deadlock of the same family (latent, checked):** `Commit`
(`xaudio/engine.cpp`) holds the voice lists' spin lock and calls `SourceStart`,
which can reach `WaitForVoice` with the lock taken twice. `WaitForVoice` gives
back one level only, and the mixer needs the lock to free the voice. It needs a
voice that is both waiting to start and being mixed, and two auditors couldn't
build that case. The original has it. **Fix:** release every level.

### R5. The rival logo's "loaded" mark can be lost

**Fixed 2026-12-29:** `LoadXpr` no longer touches the flags once the load is
queued. Bit 0x4 (loading) stays set, which nothing reads. A unit test
(`unit_tests/test_rival_logo_load.cpp`) runs the callback at every point of
`LoadXpr`: the old code loses the mark at one of them, the new code at none.
Before that:

**Checked.** A permanent hang if hit, but the window is a few instructions. The
original has it. `lifted/batch_012.cpp`, the logo's flag word (+28).

1. Main, in `RivalLogo::LoadXpr` (`82211878`), queues the load, then reads the
   flags to clear bit 0x4.
2. The loader's callback (`822117B8`) finishes and sets 0x10 (loaded).
3. Main stores its old value, without 0x10.
4. `RivalLogoPlay` (`camera_modes/anims.cpp:638`) waits for 0x10, so the cutscene
   never ends, race flag 0x1 is never set and `RollingLoadTick` never moves on.

**Only** cutscene script 1 uses that logo: rolling starts against some opponents.
The docs say it hasn't been seen in play.

The same cutscene also waits with no limit for the logo's UI movie
(`camera_modes/views.cpp`, about 985-1002). No way to lose that load was found.

### R6. The `HoldPicks` gap

**Checked**, but **can't happen with the retail files**. High if a mod reaches it.

1. `PickNext` (`archive/archive.cpp`) takes and releases the hold, then waits
   for the queue lock.
2. In between, main takes `HoldPicks` (`car_models/car_model.cpp:212`) and
   queues a car's first decal.
3. The loader picks it although the hold is on. An *uncompressed* decal's
   callback runs before the next hold check and writes `decals_state` 3.
4. Main writes 2 over it. With one decal, nothing writes 3 again, and the race
   waits forever for that car.

A compressed decal has to pass the hold once more before its callback, and all
537 entries the decals can come from are compressed. A mod with an uncompressed
decal could reach it (how mods flag their files wasn't checked).
**Fix:** test the hold while owning the queue lock, or write 2 before queuing.

### R7. A full load queue drops a load silently

**Read.** `Archive::Queue` (`archive/archive.cpp:290`) has 960 slots. When they
are all taken it still marks the owner "loading", with no request and no log, so
the owner waits forever. `ListLoadAll` and `ListStream`
(`course_scenery/course_scenery.cpp:1376`, `:1457`) read the queue's length once
and then queue a whole list. Estimates of a race start's load: about 395 to 700.
**Fix:** log it, and wait for a slot.

### R8. Things marked loaded before their data is written

**Read.** Low to medium. The original has the first two.

| What | Where | Result |
|---|---|---|
| A car body is marked loaded before its plate and texture indexes | `car_models/file_loaded.cpp` | A car with a missing body texture or plate; only cars with no decals |
| A camera path before its last record | `camera_modes/anims.cpp:597` | One TV camera step finds no shot |
| A camera animation's count before its entry | `camera_modes/anims.cpp`, about 316 | A wrong camera frame, or freed memory used |
| A tuning picture is "loaded" before its texture is made | `tuning_pages/loads.cpp:177` | A wrong or blank sticker picture |

**Fix:** write the mark last.

**On ARM64 every such flag is weaker still:** `guest::Load*` and `Store*` give no
ordering, so main can see "loaded" before the data even when it's written last.
This covers load slots, UI movies, sound banks, camera paths, scenery and
`decals_state`. x86 isn't affected. **Fix:** release stores and acquire loads for
those flags.

### R9. Freed while something still uses it

**Read**, except where noted.

| What | Where | Result |
|---|---|---|
| A UI movie deleted while its file loads is written after it's freed. No screen found that does it | `ui_movies/objects.cpp:923`, `:939` | Corruption |
| A car's sound buffers are cleared and reloaded while its voices may play | `car_models/parts.cpp:666`, `race_sounds/race_sounds_cars.cpp:109` | A burst of static; new files are byte-swapped only later, so ours is louder than the original's |
| Two overlapping reloads of a car's sounds are counted as one | `scene_models/scene_models.cpp:96` | Wrong sound data |
| An XPR's textures are dropped at the frame's start, before the packet that draws them | `models/xpr.cpp:122`, `native/textures.cpp:1888` | A blank texture for a frame |
| Texture headers freed at once, with a frame still queued | `car_models/vinyl.cpp:89`, `post_effects/post_effects.cpp:450`, `graphics/resources.cpp:1341`, `tuning_pages/loads.cpp:259` | A wrong texture for a frame. On Windows, a read while the pages are given back could crash |
| An old decal sheet is held for two `CarScene::Update` calls, not two frames, and menus with several cars make both in one pass | `car_models/load_slots.cpp:108` | A wrong livery for a frame |
| A texture's source pages are dropped while its new upload is put off | `native/textures.cpp`, about 2115 | A texture that stays black until its file is released |
| Asset cache textures can be read as the wrong layout between a write and its event | `models/xpr.cpp` | A garbled texture |
| Scenery meshes destroyed in the packet that still draws them | `draws/course_meshes.cpp:286` | Scenery missing for a frame |
| The garage's teardown starts with loads running when no stand model was made | `type67_modes/garage.cpp:233` | Corruption |
| Leaving a race doesn't check for car loads in flight | `lifted/batch_007.cpp`, about 6190 | Corruption, if it can be reached |
| Tuning pictures still loading aren't unloaded or cancelled | `tuning_pages/decals.cpp:344` | A write into freed memory |
| The save screen cancelled with a load pending frees its buffer | `save_screen/update.cpp:114` | Corruption; nothing found that cancels it |

### R10. Our events and locks differ from the Xbox's

**Latent.** `threads/`. No caller in play was found to break.

- **Two quick sets wake one waiter, not two** (`events.cpp`, `SetEvent`; the code
  **checked**). The waiter takes the signal only once it runs, so a second set
  finds it already set. A set followed by a reset can lose the wake. **Fix:** hand
  the signal to a waiter when it's set.
- **Critical sections aren't fair** (`critical_sections.cpp:174`): a thread that
  leaves can enter again before the ones waiting. The Xbox gives it to a waiter.
- **Waiting on a thread's handle returns at once** (`events.cpp:439`). Only
  shutdown code that doesn't run uses it.
- **Closing an event someone waits on** is a use after free (`events.cpp:446`).
- **Initializing a critical section again while it's used** frees the host lock
  (`critical_sections.cpp:152`).
- **The worker pool's `WaitJob`** (`lifted/batch_002.cpp:1926`) spins while the
  done list holds only other jobs. At boot only.
- **The first audio ticks may run while the XACT engine is being made**
  (`app_start_up/audio_manager.cpp:133`). At boot only.

### R11. Audio, smaller ones

- **A long hold at every music start** (read): the mixer thread allocates and
  clears the whole decoded track while holding the voice locks and the heap's
  (`audio/xma_object.cpp`, `memory/heap.cpp:234`). A possible hitch or crackle;
  not measured. The existing time in the log leaves the allocation out.
- **A start as a sound ends is undone by the mixer** (read; the original's too):
  a missing engine or tire layer after a quick pause and resume
  (`xaudio/voices.cpp`, `SourcePass`).
- **One failed start holds back the ones behind it** until the next commit
  (`xaudio/engine.cpp`, `Commit`, checked; the original's too). No start was
  found to fail.
- **Stopping a cue needs the audio device to keep asking for data.** If it
  stalls, stops never finish.
- **The device gets one chance, at boot:** if it can't open, the game most likely
  crashes in `StartXAudio` (`app_start_up/audio_manager.cpp:64`).
- **Resume wakes only the first car's sounds** (`race_sounds/race_sounds.cpp`,
  the original's too), and a full voice holder's -1 is used as an index.

### R12. A hidden window with vsync

**Read.** On some Wayland drivers a present blocks while the window is hidden, and
main waits with it. Without vsync, the 100 ms acquire limit can still slow the
game to about 10 passes a second. The shipped setting is off.

### R13. Direct3D and Windows

| What | Sure | Where |
|---|---|---|
| **D3D9 can freeze after alt-tab or a resize until the mouse moves.** SDL loses a wakeup sent between its last look at the queue and its sleep, and the reset waits for it with no limit. The same wakeup serves the quit hotkey and opening pads on every platform | Checked | `thirdparty/SDL/src/events/SDL_events.c:1594`, `gpu/d3d9/backend.cpp:1117` |
| D3D9 freezes while the window's border is dragged | Known, in [d3d9-backend.md](d3d9-backend.md) | `gpu/d3d9/backend.cpp:1162` |
| D3D9: a reset that keeps failing is tried forever | Read | `gpu/d3d9/backend.cpp:1183` |
| A render target that couldn't be made once is never tried again | Read | `native/passes.cpp:882-948` |
| A half-written shader cache file breaks that shader until the cache is deleted: it's written in place and any non-empty file is accepted | Checked | `gpu/d3d11/backend.cpp:838-871` |
| The crash log can miss the real crash after a harmless one | Read | `base/crash_log_win.cpp` |
| XP: try-lock succeeds while readers hold the lock | Latent | `base/xp_imports_win.cpp` |
| `--log_d3d11_stalls` counts are wrong with the submit thread on | Read | `gpu/d3d11/backend.cpp:429` |

**Fix for the first:** bound the main loop's wait (`SDL_WaitEventTimeout`), or
have SDL set `wakeup_window` before its last look.

### R14. The rest

- **Quitting waits for no thread** (`app/main.cpp:296`): a save in progress is
  dropped (the old file survives), and a pad may keep rumbling. Quitting in the
  3 s after choosing to overwrite a replay loses both, since the old one is
  deleted first (`race_screens/race_dialog_pages.cpp:191`).
- **A pad that fails to open keeps its slot** and isn't tried again until another
  pad event (`input/gamepads.cpp:106`, checked).
- **A window that takes over 10 s to make** leaves the game with no picture
  (`native/renderer.cpp:453`).
- **VR:** the headset waits have no limit (`vr/openxr.cpp:182`, about `:421`).
- **vulkan-rt:** compile workers read `rate_tile_` while the render thread may
  clear it, only when making the shading rate images fails.
- **Settings** changed in the F1 panel are written on the render thread and read
  on main. At most one mixed frame.
- **`g_spare_blocks`** (`draws/course_draws.cpp:41`) has no lock. The loader would
  reach it only if a model were loaded twice without a release; the log line
  `loaded again with its plan still kept` marks that.
- **`g_handovers`** (`draws/shadows/shadows.cpp:434`) is counted outside its lock,
  and **`draws::AddPlace`** accepts a chunk number from an old frame. Harmless
  as far as found.
- **Vulkan's `Use()`** puts no barrier between two writes in the same layout. Not
  known to matter.
- **`--skip_intro` sometimes hangs at start-up.** Already in the docs, cause not
  known; no clear example in the logs.

## Not races, found on the way

- **A short or empty save loads as a blank career** (`saves/saves.cpp`, checked:
  no size check, and no flush to disk before the rename). A power cut could leave
  one. **Fix:** flush, and refuse any other size.
- **A failed replay overwrite can say "saved"**
  (`race_screens/race_dialog_pages.cpp:216`).

## Not covered

- Inside the drivers, SDL's device loss, and the game under a debugger.
- FSR's and the denoiser's history, and most of the ray tracing scene code.
- The split screen and System Link paths.
- How mods flag the files they replace ([R6](#r6-the-holdpicks-gap)).
- The dead lifted code: only what's reachable in play was judged.
