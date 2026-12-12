# Known issues

The game's known issues on PC. Moved out of
`docs/functions/functions.md` on 2026-10-20.

- **Menus run at 30 fps** (the front end's; the pause menu in a race runs
  at the race's frame rate since `pause-menu`, its input repeat fixed by
  updating the action mappers once a tick, see `docs/pause-menu-fix.md`):
  they record their UI and read input during Update, so render-only passes
  made them flicker and repeat presses. Unlocking them would mean skipping
  Update only for the handlers that run game logic.
- **The race HUD updates at 30 fps.** Accepted for now; its animations
  advance once per tick (see "Per-frame logic").
- **More per-frame logic may exist.** Anything that runs too fast or
  flickers only with frames uncapped is probably another case; see
  "Per-frame logic" for how they were found.
- **Some uploads still step on purpose**: the shadow lookup matrices (c70 and
  c74, orthographic, kept at the tick to match the shadow map), c14 x4 (a
  texture projection, built by `sub_82598768`; zeroing it changes nothing
  visible). c100 x4 used to be listed here too: it's the motion blur's
  previous view-projection (zeroing it disturbs the blur), now blended on
  every frame (`--motion_blur_by_tick`; see "Motion blur reads the 30 Hz
  tick" in `docs/native-renderer.md`). Nothing visible steps in testing; see
  "Finding what still steps" if something does.
- **The cockpit judders left to right far from the map's origin**
  (x ≈ −8,000 to −10,000 m), with interpolation off too (seen under Wine,
  uncapped, `--interpolate_draw_state=false`, 2026-10-19), so it's the
  game's own: its per-tick camera offset from the car wobbles by 1–4 mm a
  tick out there (`--log_cockpit_judder`), the recurring 3.9 mm maximum
  being 2⁻⁸ m, a float step at that distance. Our blend's own jerk is
  ~0.01 mm with `--double_precision_blending`. Left as is: the eye/target/up
  the game's camera pass stores are float too, and smoothing the camera's
  offset from the car across ticks would make head movement lag the car.
- **Projective matrices from `0x82596D9C`** (the per-object recorder's
  other caller seen moving in races) can't be split into position and
  rotation, so they're drawn at the tick (`--log_moving_products` lists them
  as not blended, moving 1-8 m a tick). What they draw isn't known yet.
- **One tick of latency**: drawing shows between the previous and the
  current tick, as usual for this kind of interpolation.

## Calls by address with no dispatch entry (found 2026-11-26)

**Fixed for hand ports (2026-11-28, `missing-functions`):** every hand port
the fallback originals call by address now has a direct entry, so 0 of
those calls is left (`docs/missing-functions.md`, "Done"). 37 targets that
aren't ports remain, mostly in the HLSL compiler, which no longer runs.
What follows is the history.

Lifted code calls some functions by a constant address through the dispatch
table, and an address with no entry stops the program ("lifted: a call to
X, which has no entry in the dispatch table"). Hand ports whose adapters were
removed (only native callers were left in play) have no entry, so a lifted
original that a native caller falls back to can reach one. Two were hit by
pad replays that took a rarer menu path (slower runs, on `pc-renderer`):
`BuildScreen::RestoreBuildList` (`8219BB80`) and `CarDealer::SetScrollArrows`
(`82182DD0`); both have entries now.

`itc_recomp/tools/call_targets.py > <file>` lists every constant call target
in `src/`, and `itc --check_call_targets=<file>` logs those with no entry and
exits: 441 of 1,720 left. 438 are called only from `src/lifted/originals.cpp`
(the fallback originals); 3 from live lifted code (`825B0BB0`, `825B0BE4`,
`825B8778`: the C runtime's floating-point exception paths, not reached in
play). Giving every hand port an entry (or the originals direct calls) is
left for later.

**A new career stops in the car dealer (found 2026-11-27, Linux and
Windows alike).** With no save (`saves/` next to the executable empty), the
career's first visit to the car dealer goes through lifted `sub_82185518`
and OpenColors `sub_821847A0`, which call hand ports by address. Entries
were added for `CarDealer::SetColorBar` (`82182770`), `ShowSwatches`
(`821826C0`), `SetKindBar` (`82182158`) and `BuildScreen::ValueText`
(`8219BCC0`, the build screen stop seen in drifted pad replays); the run then
stops at `821824A8`, so more are missing on that path. Every new player
would hit it: to fix by giving the hand ports on the list above their
entries, then checking a no-save run (the tick replay's input from an empty
folder) gets through the dealer. Left for later by the user's call
(2026-11-27, during the D3D11 work).

## A stop after a race, in the race-end camera (found 2026-11-28)

**Fixed (2026-11-28, `missing-functions`).** Lifted code (the `lift.py`
batches) called 276 hand ports by address. Those calls ran the ports'
fallback originals, and some originals read data E5 moved to host memory
the 360's way. Here lifted `LocationScreen::Transition10` reached
`CameraAnim::EvalCamera`'s original, which reads an animation's blocks by
guest pointer arithmetic. The 276 have direct entries now
(`docs/missing-functions.md`), and so do 937 of the 944 more called the
same way from the fallback originals (the other 7 have no port of their
own).

**A second stop, also fixed:** "handles: the range is full". The handle
allocator (`src/memory/handles.cpp`, since E5) reused a freed span only for
an allocation of exactly its size. The streamed files' many sizes ran the
range out after minutes of menus and races, while nearly all of it was
free. A new handle now takes the first span big enough, and freed spans
merge. A 40-minute drive afterward had no stops, with the range flat.

**The two sightings below are also fixed** (noted 2026-12-11): both were
written before the fix above (56e18eaf, the same day, 20 minutes after the
note that added the first; 070e79a2 then gave the other 937 hand ports their
entries). Both are the same chain, lifted `LocationScreen::Transition10`
reaching `CameraAnim::EvalCamera`'s stale original. Kept as history.

**Seen again (2026-11-28, `missing-functions`, Linux and Vulkan):** in a new
career (no save) at the parking area, not after a race. Right after
`LocationScreen::ShowOpponentInfo`, `ShowOpponentPictures` and `ShowArrows`,
lifted `sub_82228B80` ran, then the same chain: lifted `sub_8222E1A0`,
`sub_8222CD60`, `sub_8222A150`, `sub_8222BFE8`, `sub_82150960`,
`sub_82150300` and `sub_82150350`, which read a null pointer. So it's game
code, not D3D11's. `sub_8222CD60` (`LocationScreen::ResetMovie`) and
`sub_8222A150` (`HidePictures`) have hand ports, but these calls reached
their lifted copies, since lifted code calls lift.py's own functions
directly. It isn't a missing entry.

In a drive (the Windows build under Wine, `--renderer=d3d11`), ~6 s after
`RaceStates::OnRaceEnd` the main thread read a null pointer ("memory: an
access at 00000000, in no block (a null pointer): stopping") in the camera
animation's evaluation (`CameraAnim::EvalCamera` `sub_82150350`, called
through lifted `sub_82150960` and `sub_82150300`, after lifted
`sub_8222E1A0`, `sub_8222CD60`, `sub_8222A150` and `sub_8222BFE8`). Game code,
not the renderer's; seen once; whether Vulkan or Linux hit it too isn't
known. Not looked into yet (log `itc_092.log` of that run).

## Microstutter while driving (found 2026-12-09)

On the user's Windows 7 machine (Direct3D 11), races are smooth but have
spells of microstutter while driving, possibly from the game streaming in
the course. Not yet explained. `--log_slow_frames` (with
`--log_level=info`; `src/debug/slow_frames.*`, on `stutter`) logs every race
frame over 1.5 times the median of the last 64 (and 4 ms over it) with what
happened since the frame before it: the frame's draw and present times;
textures loaded; shader objects made (Direct3D 11's HLSL compiles apart)
and pipelines made; how late the tick's list came and the logic's work for
it (less its wait for the render thread); and the game's file reads. Every
10 s, a count of the slow frames by kind ("none of these" points away from
streaming: the present, the GPU, other processes). On Linux at the 144
cap, a 40 s attract race had one slow frame (11.5 ms against 7.0, with 53
textures loaded). Run it beside `--log_gpu_frame_time` and
`--log_thread_cpu`.

The user's first log (2026-12-09, `itc_072.log`; Windows 7, Athlon II X4
640, GTX 550 Ti on D3D11, bitblt discard swap chain, the user's
`max_fps = 60`): **not streaming**. Most slow frames (19 to 47 of every
10 s in the bad spells) are "none of these": no textures, shaders,
pipelines or file reads, the list on time, the logic ~9 ms. They come in
a steady alternation, two frames a tick: an in-between frame ~12.7 ms
after the tick frame, then the next tick frame ~22 ms after that,
instead of 16.7 and 16.7. That's the draw times: the tick frame takes ~8
ms to draw (the full replay), an in-between frame ~4 ms (the kept
frame), and the render thread loop (`Renderer_ThreadLoop`,
`src/frame_pacing/renderer_hooks.cpp`) times both from their starts: the
in-between frame starts a frame period after the tick frame started, so
it's presented 16.7 - 8 + 4 ≈ 12.7 ms after the tick frame's present,
and the next tick frame 33.3 - 12.7 ≈ 20.6 ms after it. The blend amounts
are also taken at the frames' starts, so motion follows the starts while
the screen follows the presents: judder. Its spells are where the tick
frame is heaviest (the most draws, the largest gap between the two draw
times); on fast PCs both draws are short and the gap hides. The texture
loads are a few slow frames in 10 s at most, ~30-40 ms. The GPU's
timestamps were never read on this machine (every frame "not read").
With Aero on (the user's PC), the compositor shows a new picture once a
refresh, so the in-between frame's 4 ms early arrival also lets both of
a tick's frames land on the same refresh while the game's tick clock
drifts through that window against the display's: one never shown, the
last held twice, in spells.

Tried (2026-12-09, `force_even_frame_pace`, off by default, players turn
it on in `itc.toml`): in-between frames timed by presents, each started a frame
period (from `max_fps`) after the last present less its own expected draw
time (`in_between.cost`), and blended as far past the tick frame's amount
as its expected present is past the tick frame's present. One that would
end after the next list is due is still skipped, as before. Not yet driven on the Windows 7 PC.
It helped little: the steady alternation went (median 12.7 -> 16.7 ms,
"none of these" 19-47 -> 0-7 a 10 s), but spells of 16-26 ms tick frames
remained (`itc_073.log`). A read-only swarm (2026-12-09) found three
causes: XPR texture batches (40-60 textures, 4-6 MB, an area of the
course) all loaded in one tick frame by `ProcessXprs`; four threads not
the game's (probably NVIDIA's driver workers) bursting every 20-30 s
with the main and render threads slowing together; and rarer long stalls
behind the D3D11 submit thread. Against usual D3D11 practice, the backend
renamed 3-4.5 MB of constant buffers a frame (~1,100 `WRITE_DISCARD` maps
of buffers as big as the largest block ever bound) and its frame wait
flushed on every poll. Three fixes (2026-12-09, each a setting, on by
default): `d3d11_sized_constant_blocks` (each draw's blocks in a buffer
of 256 bytes to 64 KB by what it wrote; out-of-bounds constant reads are
0 in D3D11; under Wine with `--d3d11_as_windows_7` the renamed bytes went
from ~6.5 to ~1.5 MB a frame, the constant buffer binds from 36 to ~350,
the frame dump looked right), `d3d11_wait_without_flush` (one flushing
poll, then `DONOTFLUSH`, a yield for 1 ms, then `Sleep(1)`), and
`xpr_preload_kb_per_frame` (1024: an XPR's textures preloaded at most 1 MB
a frame; on Linux the most texture work in a frame went from 0.6-0.9 to
0.3-0.6 ms). Driven on the Windows 7 PC: no felt change.

The burst threads (`itc_075.log`, `--log_thread_cpu` naming threads by
the module they started in) are `nvwgf2umx.dll`'s, NVIDIA's D3D11
driver: 6-8 workers, 20-45% of a core each in bursts, besides its steady
submission thread (~40%). In that log the race held 56-62 fps every
second (longest run below 60: 2 s), the slow frames single (a texture
batch of 40-65 textures every 2-5 s, or a long tick with a driver
burst). Yet the user sees spells of several seconds that look like
30 fps: our timing stops at the present, so either the compositor shows
only every other frame (presents on the refresh's edge while the 60 Hz
frame cap drifts against the screen), or the in-between frames are
blended for the wrong moment. `--log_present_timing` (D3D11) logs both
once a second: where presents start against the compositor's refreshes
(`DwmGetCompositionTimingInfo`; Wine has no refresh count, counted from
the refresh's time there), frames replaced before shown and refreshes
with no new frame; and `blend steps`, each frame's moment of the game
less the last's (0.5 ticks at 60 fps). `vsync` (`itc.toml`, off by
default): on D3D11 a sync interval of 1 and a frame latency of 1, on
Vulkan FIFO presents with two images (uncapped on this PC's 240 Hz
screen: ~245 fps against ~1,250 without), so no frame is replaced before the screen took it. Driven on the
Windows 7 PC with `vsync` on (`itc_076.log`, 2026-12-09): the user saw the
30 fps spells gone. The screen is 59.940 Hz against the cap's 60.000; the
presents' start within a refresh drifted through it (mean 3.6 -> 12 ms
over ~20 s); in the race most seconds had 60 presents and 0 refreshes
with no new frame, the rest a few around single slow frames; the
compositor never missed or dropped one; blend steps were even in 161 of
237 seconds, 1-2 long in most others.

## The saved volumes after a boot (found 2026-12-11)

The game's own bug: the music and effects volumes from the options are
saved (the save data's options, `+0x1F85C`: byte `+28` the music, `+29` the
effects), but after a boot the music plays at full volume until the
options screen opens. In `generated/`, `SoundGlobals::Init` (`sub_82110258`)
sets the gains to 1.0 at start-up and `sub_82118638` the "Music" category to
1.0; `SoundOptions::SetMusicVolume` and `SetEffectsVolume` are called only
by `Settings::Read` (`sub_821BBF00`, the options screen's Show and its load
page's `Settings::Reload`), the options' sound page and the pause menus'
volume pages; the title's load (`SaveScreen::Page7`, `StoreSettings`)
doesn't. The other options in that block are read from the save where
they're used (the controls and sliders by `PlayerControl::ReadPad` and
`RacerControl::DriveByAiWithPad`, the HUD options by `RaceHud::ApplyOptions`
and the pause menu, the camera view at the race start), so only the volumes
wait.

`--apply_saved_volumes` (`apply_saved_volumes` in `itc.toml`, "Fix game
volume loading" in the launcher's game options, under "Game tweaks"; **off by default**, the
original's behavior kept for preservation, as `smooth_chase_camera`): right
after `Page7` copies a loaded save into player 0's save data, the effects
and then the music volume set from it as `Settings::Read` sets them
(`src/save_screen/pages_load.cpp`). Checked 2026-12-11 with a save holding
the music at 0: silent from the load with the flag, full volume without.

## The parking areas' detailed cars have no shadows (found 2026-12-12)

`--hq_parking_area_cars` (`hq_parking_area_cars` in `itc.toml`, "Detailed
parked cars in parking areas" in the launcher's Game tweaks; **off by
default**; on `high-quality-pa-models`) draws the parking areas' parked
rivals with the front end's detailed models instead of the race's. The game
picks them by the scene set-up record's model set (+0): `LocationScreen::Create`
(`sub_82227A50`) passes 1 (set b, the race's: bodies 11061 + 197 × block),
the front end's stands 0 (set a: bodies 891 + 226 × block). With the flag,
`CarScene::SetUp`'s adapter (`src/hooks/car_models.cpp`) writes 0 into the
record when called from `Create` (return address `0x82227DEC`). It works: the
user saw the detailed cars load and draw in the parking area.

But they cast no shadows. Set a has no shadow model: set b's parts load 17
slots (`CarParts::LoadSetB`, `src/car_models/parts.cpp`), slot 16 the
shadow mesh (asset 11061 + 197 × block + 189, the `shadow_a_00` to `_02`
and `shadow_b_00` shapes, found by `PartsPoints::Find` only in set b);
set a's 216 slots have no kind 16 (`CarParts::Part` returns 0 for it). And
set a's parts draw, `PartsPoints::DrawFrontEnd` (`sub_820E2448`), draws no
shadows: only the race's `PartsPoints::DrawRace` calls
`PartsPoints::DrawShadows` (`sub_820E1D88`), which also gathers the nearby
lights (`CarLighting::Gather`) only when the scene's model set is 1.

To come back to (all behind the flag): load set b's shadow part for each
parked car into one extra slot beside set a's 216, have the parts' loaded
check wait for it, have `PartsPoints::Find` find the shadow shapes in it
(the shadows group at the parts' point block's +36096, with the parts
record set into its +960 as set b does), and have `DrawFrontEnd` call
`DrawShadows` first, with the light gather run for this scene. Set b's mesh
is shaped for the race model, but both are the same car, so it should line
up closely. Not checked yet: whether set a's 216 parts hold a shadow mesh of
their own that the game just never uses.
