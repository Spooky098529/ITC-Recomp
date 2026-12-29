# Timing bugs

What a read-only audit of the whole source (2026-12-29, at 4953553d2) found
about things that run at the wrong rate, on the wrong passes, or depend on how
long something else takes. Threads getting in each other's way are in
[race-conditions.md](race-conditions.md), which also explains the labels
(**Seen**, **Checked**, **Read**, **Latent**). **T2, T3, T7 and T13
are fixed** (2026-12-29); T2's fix should stop T1 in most cases.

Paths are under `itc_recomp/src/` unless they start with `docs/`.

**Passes.** A *logic pass* runs the game's tick, 30 a second. With
`--delta_time` ("Unlock FPS"), a race also draws *render-only passes* in between.
Without it `max_fps` is forced to 30 and every pass is a logic pass, as on the
console. **Most of what follows needs `--delta_time` and more than 30 fps**, and
the original doesn't have it.

| | Finding | Needs Unlock FPS | Sure |
|---|---|---|---|
| T1 | Music volume left low after a race | Mostly | Checked |
| T2 | Race fades play too fast (**fixed**) | Yes | Checked |
| T3 | Effects blink and lag while paused (**fixed**) | Yes | Seen |
| T4 | Frame caps that aren't multiples of 30 are exceeded | Yes | Seen |
| T5 | Uneven motion below 30 fps | Yes | Read |
| T6 | Countdown beeps repeated | Yes | Checked |
| T7 | Pausing a replay moves the cars without the camera (**fixed**) | Yes | Seen |
| T8 | A paused logic pass reports 1/30 s | Yes | Checked |
| T9 | The standing start can repeat forever | No | Read |
| T10 | Short key presses lost | No | Checked |
| T13 | The cockpit blinks in a paused replay (**fixed**) | Yes | Seen |

## Menu music that doesn't start

**Most likely cause: T1.** The music does start, but its volume was left low or
at 0 by the race before. Not yet confirmed in play.

**Test:** when the music is missing, open the options screen.

| What happens | Cause |
|---|---|
| The music comes back | T1 |
| It stays silent, and menu effects are heard | One of the others below |
| Menu effects are missing too | [R1](race-conditions.md#r1-the-game-starts-with-no-sound-at-all), fixed 2026-12-29 |

`--log_level=info --log_xma=true` also splits it: with no `xma: start: data` line
when the music should start, it never reached the decoder.

### T1. The race ends before its music fade does

**Since T2's fix** the screen's fade takes its 15 ticks at any frame rate, so the
volume has time to come back, as in the original. One play session at a 144 cap
seemed fine; the volume itself wasn't logged. The late audio thread case below is
still there. The rest describes it before the fix.

**Checked**; four auditors found it independently. High. The original lacks the
restore too, but has time to finish.

1. Leaving after a race with "continue", `FadeOut`
   (`race_sounds/race_sounds_ticks.cpp:46`) saves the music's volume and starts
   a fade: a tenth less each **tick**, 10 or 11 ticks. The volume is put back only
   after the cue has stopped.
2. When the race is over (message 48), the screen's fade starts in the same tick.
   It lasts 15 **passes** (T2).
3. When it's done, message 49 ends the race's sounds. `EndTick` and `Unload`
   (`race_sounds/race_sounds.cpp`) don't put the volume back.
4. The menu's music plays at what's left.
5. The next race saves that lower volume as the one to restore, so it gets worse
   each time. Once it's 0 it stays 0.

| Frame rate | The screen's fade | Volume left (worked out, not measured) |
|---|---|---|
| 30 | 15 ticks | All of it, with 2 to 4 ticks to spare |
| 60 | 7.5 ticks | About a quarter |
| 144 | About 3 ticks | About two thirds |

- **It can happen at 30 fps** if the audio thread is late to stop the cue. The
  volume is then 0.
- **"Sometimes"** fits: other ways out of a race start no fade.
- **What brings it back:** the options screen, the volume settings in the pause
  menu, a restart, or loading a save with `apply_saved_volumes`.
- **Other ways in (read):** a second `FadeOut` during a fade saves a half-faded
  volume; pausing during a fade and quitting.

**Check:** log `0x82616BEC` (current), `0x82616C34` (saved) and the sounds' flags
(+9644) in `EndTick`, `Unload` and at each menu music start.
**If it's still seen with T2 fixed:** put the volume back in `EndTick` and `Unload`
when a fade is pending, and don't save it again during one.

### Other ways music can go missing

All in the original too, and none found to happen normally.

- **A cue played before its bank has loaded** never plays, can't be stopped, and
  counts as playing from then on, so "play unless it's playing" skips it until a
  restart (`lifted/batch_006.cpp:1747`, `lifted/batch_021.cpp:1576`). The career
  hub, parking area, title and today's result don't check the bank. **Unlikely:**
  the bank is queued before the hub's movies, and loads finish in order (checked
  for the hub only; the auditors disagreed). **Fix:** wait for `IsBankLoading(1)`
  to be 0, as the other modes do.
- **A bank asked for while the old one is being freed** isn't loaded, but
  `music_started` is set anyway (`mode_tick/modes_tick.cpp:77`). Needs a very
  short visit outside the menus. **Fix:** set it only once the load is queued.
- **A cue that is still stopping counts as playing**, so starting it again is
  skipped with no second try (`sound_cues/sound_cues.cpp:325`).

Ruled out: XACT's instance limits, lost starts or notifications, a pause left on
the music category, and volumes at boot (those are too loud, not silent).

## The flicker in a paused replay

**Fixed 2026-12-29.** It was three bugs, each seen in play before and after its
fix. All needed `--delta_time`: on the console every frame is a tick.

| What was seen | Cause |
|---|---|
| The camera jumped back on pausing | T7 |
| Light trails and glows blinked, and lagged behind the car | T3 |
| The cockpit blinked | T13 |

### T3. Race effects were drawn on logic passes only while paused

**Fixed 2026-12-29.** Light trails, car light glows, smoke, sparks and the marker
above opponents.

While racing, the overlays' Update handler is `8215E150`, which runs on
render-only passes too. While paused it's `8215E158`
(`game_modes/race_overlays_machine.cpp`), which didn't, and which only recorded
the overlays without moving them to where the cars are drawn. So they blinked,
and in a replay paused partway through a tick they were left behind the car.

- `8215E158` is on the list of handlers for render-only passes
  (`frame_pacing/game_messages.cpp`, `--redraw_race_overlays`).
- It calls `RaceOverlays::Run`, as `8215E150` does (`lifted/batch_007.cpp`).
- `Run` (`frame_pacing/per_frame_logic.cpp`) skips the overlays' updates while
  paused, and moves them with the cars on every paused pass.

### T13. The cockpit was drawn on logic passes only in a paused replay

**Fixed 2026-12-29.** The audit had missed it. Logged in a paused replay: the
cockpit was drawn on all 78 logic passes and none of 288 render-only ones; after
the fix, on all 105 render-only ones.

`CarScene::Draw` hides the player's car for the rear-view mirror's camera pass
(type 3, in the two in-car views only) and doesn't show it again. In a race the
next frame's main pass does, but the original skips that in a replay (race flag
0x80; why isn't known). `Car::TickUpdate` shows it too, but on a paused
render-only pass it doesn't run.

The main pass now shows the car in a replay as well (`PassLoop`,
`car_scene_draw/scene_draw.cpp`).

## Frame rate and pacing

### T2. Race fades count passes, not ticks

**Fixed 2026-12-29:** `ScreenFadesUpdate` (`mode_tick/mode_tick.cpp`) steps the
fades on logic passes only, and draws them on every pass. In play it also fixed
the parking area's entrance animation, which had the same cause and which the
audit had missed. Before that:

**Checked.** Medium; it's also what makes T1 common.

`Modes::Tick` runs on render-only passes, and only its play time is corrected
(`frame_pacing/per_frame_logic.cpp:174`). It calls `ScreenFades::Update`
(`mode_tick/modes_tick.cpp:98`), which steps the fade each time
(`mode_tick/mode_tick.cpp`, `StepFade`). A half-second fade takes 0.25 s at 60 fps
and about 0.1 s at 144. Anything that waits for the fade goes on early too. No
wait was found that can miss a fade's end.

`docs/delta-time-timers.md` lists these fades as "tick", which is now true.

### T4. Frame caps that aren't multiples of 30 are exceeded

**Seen:** a cap of 144 reports 150 fps. **Checked** in
`frame_pacing/time_step.cpp`. The game's speed isn't affected.

A logic tick always draws a frame, and the next frame is timed from it. A cap that
doesn't divide the tick evenly gets an extra, early frame each tick, so the rate is
the cap rounded up to a multiple of 30, with uneven gaps.

| Cap | Real rate |
|---|---|
| 40, 45, 50 | 60, gaps of 25 and 8.3 ms at 40 |
| 60, 90, 120 | As set |
| 75 | 90 |
| 144 (shipped) | 150 |
| 165 | 180 |

Past comparisons made at the 144 cap were held at 150; uncapped ones are fine.
**Fix:** keep the frames' schedule separate, so a tick doesn't restart it.

### T5. Below 30 fps the car nearly stops at regular intervals

**Read** (worked through by hand). Medium, on slow PCs.

When the game falls over a tick behind, the backlog is dropped
(`frame_pacing/time_step.cpp`, `TimeStep_StartPass`), but the simulation had
already used part of it. At 49 ms a frame the steps go 49, 49, then 2 ms. The
original slows down evenly. In that short step, a contact can also be charged
twice against the SP gauge (`race_states/race_checks.cpp:100`).
**Check:** `--log_fps=true --log_sim_steps=true` on a PC under 30 fps. A cap of 25
doesn't show it.
**Fix:** when dropping the backlog, take back the lead the simulation took from it.

## Races

### T6. The countdown's beeps are played on every pass

**Checked** that nothing stops a repeat; how it sounds isn't known. Medium.

`RunCountdown` (`race_hud_object/movies.cpp:593`) runs from Draw and plays a beep
when the movie is at frame 60, 120, 180 or 240. Render-only passes see the same
frame again: 2 plays at 60 fps, about 5 at 144.
**Fix:** play it on logic passes only.

### T7. Pausing a replay moves the cars without the camera

**Fixed 2026-12-29, seen in play:** the camera jumped back when a replay was paused.

A replay paused partway through a tick still has to play that tick's remaining
render-only entries, or it would go out of sync. `SimStep_BeforeDraw`
(`frame_pacing/sim_step.cpp`) steps them all on the first paused pass, but it moved
only the cars. They got up to a tick ahead of the camera (about 1.5 m at 200 km/h),
which caught up on resume. A race has no entries to play, so it never did this.

The camera, the camera passes and the drawn cars are now updated after those steps
too, as on a pass that ticks. The cars' steps are the same as before.

### T8. A paused logic pass reports 1/30 s, a render-only one 0

**Checked** in `SimStep_PassDelta` (`frame_pacing/sim_step.cpp:233`). Low. The
docs say a paused pass gives 0. The cockpit's hanging accessory keeps swinging,
and `motion_blur_style = "per_object"` is on for every logic pass and off between
them, which shouldn't show with a still camera.
**Fix:** return 0 in a race whose world didn't tick.

### T9. The standing start can repeat forever

**Read.** The original has it. `race_states/racers.cpp:211`.

The countdown needs 30 ticks in a row with no car touching anything, and the AI
settled. After 30 s the game fades, places the cars again and starts over, with no
limit. With `--delta_time` a contact in any of a tick's steps counts, which may make
it likelier. A weak candidate for
[a race that never starts](race-conditions.md#a-race-that-never-starts): the picture
keeps moving.
**Check:** log the state, `still_ticks`, `settled` and which car touches, once a
second.

### Smaller ones in races

All **read** and low.

- **Lap and finish times** can be off by up to a tick (33 ms): the cars are already
  ahead of the tick when it's counted (`race_states/race_progress.cpp:132`).
- **Three tests compare one step's change with another's length:** `UpdateAtRest`
  and `SuspensionSpring` (`car_physics/`), and the AI's closing speed
  (`ai_drivers/ai_drivers.cpp`, about 1611), so the AI's avoidance depends a
  little on the frame rate.
- **A replay's TV camera shows the chase view** while the next shot's path loads,
  and its color filter can change every frame then
  (`camera_modes/paths.cpp:1514`).
- **Backfires and blow-off sounds** are missed more often at higher rates. Already
  in [delta-time.md](delta-time.md).
- **Pausing on the tick a race or replay ends** drops the end message. It should be
  posted again after resuming. The original's too.
- **One pause menu transition** counts 10 frames, not ticks
  (`race_screens/transitions.cpp:70`).
- **VR:** head look stops while paused in the cockpit.
- **The camera's exact place** can be pushed out of its 256 notes in a long pause:
  one tiny shift (`cameras/precise_places.h:107`).
- **Latent:** `Deliver` (`frame_pacing/game_messages.cpp`) changes a machine's state
  before it decides to skip the handler. A race's first Update on a render-only
  pass would skip its set-up. Nothing leads there today.

## Input, movies and loading

### T10. A short key press can be lost

**Checked.** Low to medium. The keyboard keeps only what's held now
(`input/keyboard.cpp:187`), and it's read once a tick. A press and release between
two reads is never seen, most likely in a hitch. Pads have the same limit.
**Fix:** also keep what went down since the last read.

### T11. Movies and the title

**Read.**
- **A movie's sound isn't tied to its clock** (`movies/player.cpp`): after the
  decoder falls behind, the sound stays late and its end is cut.
- **Start on the exact tick the demo race begins** plays the sound and shows the
  demo (`title_screen/press_start.cpp:57`).

### T12. Shaders and pipelines compile while playing

**Read.** The render thread compiles on first use, and main waits. It ends by itself.
- **D3D11:** seconds at the first race of a new build. `docs/d3d11-backend.md`
  describes compiling them at start-up, but **that code is gone**; only
  `--asset_cache` makes them ahead.
- **Vulkan:** ray traced shaders compile in the background; the rest don't. The
  longest seen elsewhere was about 0.4 s, with a warm cache.

## Checked and fine

- Physics, collision and AI: input edges, rev limiter, nitrous, steering, clutch,
  damping and wall contacts are each scaled once. No step of 0, no catch-up burst
  after a stall, and no random numbers in the physics.
- HUD values, SP drain, race rules, results and car sounds run once a tick.
- Blinks, texture animations, the minimap and play time are held on render-only
  passes.
- Retry, quitting from a pause, and pausing in the countdown (it can't be) leave
  every state machine in step.
- Uniform blocks and queued frames: nothing alternates between two old cameras in
  Vulkan.

## Docs that are out of date

- `docs/d3d11-backend.md`: compiling shaders at start-up (T12).
- `docs/delta-time.md`: a paused pass's delta (T8).
- `docs/known-issues.md`: frames repeating above 30 fps without `--delta_time`;
  `max_fps` is forced to 30 then.
