# Known issues

The issues still open on PC, on this branch. Fixed issues have been removed
and stay in the archive (`docs/archived_docs/known-issues.md`). Each doc
also lists its own subsystem's limits under "Known limits" (renderer,
draws, textures, shaders, audio, movies, input, delta time). This page is
for what a player could notice, plus checks still owed.

Before calling a difference an issue, check the original game at 30 fps:
some oddities are the original's.

## Frame rate and pacing

- **Menus run at 30 fps.** In menus every main-loop pass is a logic pass
  (`TimeStep_WaitForPass`, `src/frame_pacing/time_step.cpp`). The front
  end's screens record their UI and read input in their Update, so
  render-only passes made them flicker and repeat presses. Unlocking them
  would mean skipping Update only for the handlers that run game logic.
  The pause menu in a race runs at the race's frame rate. Its input repeat
  is kept at the tick by `--input_mappers_by_tick` (default true), and its
  UI movie tracks by `--per_tick_ui_movie_tracks` (default true)
  ([input.md](input.md)).
- **Above 30 fps, frames repeat without delta time.** With the defaults
  (`--delta_time` false) the race is stepped at 30 Hz and render-only
  passes draw the tick's frame again. Frame interpolation is gone. Turning on
  `--delta_time` ("Unlock FPS") steps the race simulation every frame
  ([delta-time.md](delta-time.md)). Things still on the 30 Hz tick with
  delta time are listed in [delta-time.md](delta-time.md) and
  [delta-time-timers.md](delta-time-timers.md).
- **The race HUD and UI movies update at 30 fps.** Their animations
  advance once a tick (`--per_tick_ui_movies` and related flags, all on).
  This is accepted for now.
- **More per-frame logic may exist.** Anything that runs too fast or
  flickers only with frames above 30 fps is probably game logic that runs
  on render-only passes. The `--per_tick_*` flags are the existing cases.

## Game behavior

- **The cockpit judders left and right far from the map's origin**
  (x about -8,000 to -10,000 m). This is the original game's float
  precision: the camera's offset from the car wobbles by 1 to 4 mm a tick
  out there (2^-8 m is a float step at that distance). Smoothing the offset
  across ticks would make head movement lag the car, so it's left as is.
  Not looked at again since delta time.
  Fixed in the enhanced, ray tracing and VR renderers (`vulkan-enhanced`, `vulkan-rt`, `vulkan-vr`), which draw from places measured from the
  camera ([camera-relative.md](camera-relative.md)). `vulkan`,
  `d3d11` and `d3d9` keep it.
- **The saved volumes after a boot (the original's bug).** The music and
  effects volumes are saved with the options, but after a boot the music
  plays at full volume until the options screen opens. The title's load
  doesn't apply them. `--apply_saved_volumes` (`apply_saved_volumes` in
  `itc.toml`, "Fix game volume loading" in `itcconfig`; **default false**,
  to keep the original's behavior) sets both volumes right after a save is
  loaded (`src/save_screen/pages_load.cpp`).
- **Multiplayer isn't finished** ([networking.md](networking.md)). Player matches work between two copies of
  the game. The split screen item is left out, and its mode isn't supported.
  - **Missing**: time attack, private sessions (the item is grayed out), and hits decided by the server:
    each game decides its own car's, so the two can see a hit differently.
  - **Ranked matches** work; what's known and left is at the end of [networking/ranked.md](networking/ranked.md).
  - **Never tried**, as far as the notes say: a drawn match; a loading that never finishes, or leaving
    during one; losing the connection, B, and the search's and join's time limits in the battle menu;
    the keyboard; a refused start; the guest ready while the host changes the rules or car; "Unable to
    connect" and "Failed to create"; more than 7 results; Back from car select; a bad car refused by
    the game; the results screen after the host leaves.
  - **"XBOX LIVE" in pictures** stays: the mode select's and the battle menu's banners are images. The mode
    select's are in asset 22581 (an XMD holding an XPR of 46 textures).
  - A black screen, left as it is for being so rare: a quick match finds nothing, then the player creates a
    lobby, and the server goes away while they're in it.


## Calls by address with no dispatch entry

Lifted code calls some functions by a constant address through the
dispatch table. An address with no entry stops the program with "lifted: a
call to X, which has no entry in the dispatch table". Every hand port that
the fallback originals call by address has an entry now. Some targets that
aren't ports have none, mostly in the HLSL compiler, which no longer runs.

- To list them: `itc_recomp/tools/call_targets.py > <file>`, then
  `itc --check_call_targets=<file>` logs the targets with no entry and
  exits.
- **Still to check:** a new career with no save, driven through the car
  dealer. It stopped on missing entries before they were added
  (`src/lifted/entries.h`) and hasn't been driven since.

## Windows 7 test PC (D3D11, Fermi GPU)

- **The new shaders haven't been seen on the Fermi GPU.** Every shader was
  rewritten in the shader rework ([shaders.md](shaders.md)), and the
  Windows 7 test PC hasn't run them yet.
- **Hitches there.** Before the shader rework, races on that PC had small
  judder from a heavy tick frame (the old replay, since deleted) and longer
  stalls: in the race's first ~3 s while pipelines, shaders and textures are
  made (`--log_d3d11_stalls` showed single draws taking up to ~100 ms), and
  now and then a GPU wait when a frame begins. Neither has been measured
  again on the current renderer. D3D11 compiles each shader on first use
  (about a second each on that PC), cached in `cache/d3d11_shaders/`, so a
  new build compiles them all again ([windows.md](windows.md)).
- Write the runner's logs to the PC's own disk, not over the share: log
  writes over the share stalled the main thread for 100-150 ms.
- **Mid-race hitches on the XP test PC, where they stand (2026-12-22).** Three
  drives, each with that day's build, without each race's first 3 s. Routes and
  traffic weren't controlled, so only the large differences mean something:

  | Build | Added since the one before | Raced | Over 40 ms, a minute | Over 33 ms, a minute | Average fps |
  |---|---|---|---|---|---|
  | 6d98ccc1 | the simulation's fewer steps | 1.6 min | 4.4 (61 ms at most) | 6.9 | 59.4 |
  | a81f6f43 | decal sheets: small when blank, always compressed, with stb_dxt | 2.5 min | 2.8 (48) | 8.0 | 58.0 |
  | 4467ccb5 | only a changed model's kept scenery draws dropped | 3.1 min | 0.6 (50) | 3.2 | 58.4 |

  In the last one the user saw no hitches to speak of. Its two frames over 40 ms
  came in the first 15 s of a short race; the 164 s race had none. A decal load
  that took 1.2 to 1.5 s on the loader thread took under 50 ms from a81f6f43 on.
  What's left has no single large cause: car meshes loading, and the game's logic
  running somewhat long.
- **What still makes races hitch on slow PCs** (as measured before the fixes
  above). From the XP test PC's log of
  2026-12-22 (D3D9, 60 fps, asset cache on, textures and car meshes shared; one
  91 s drive): 12 frames drawn in over 30 ms after the first 5 s, the longest
  49 ms. Usual frames are drawn in 17-19 ms there, so there's no room to spare:
  a few ms more is a late frame.

  On the render thread (the longest frames):
  1. **A piece of the course seen for the first time.** Its textures aren't on
     the GPU yet, so nothing can be shared: 43 made in one frame of 49 ms (8.6 ms
     to make them, then D3D9 calls that block for 17 ms while the driver does its
     put-off work). [d3d9-backend.md](d3d9-backend.md), "The source of the hitch".
     Idea: make them ahead, before the race or while a frame has time left.
  2. **A rival's or traffic car loading.** 32-68 meshes in one frame, 8-13 ms,
     about half of it making buffers (48 ms drawn in the worst).
  3. **Cars' uncompressed textures**, part of 2: about three a car (up to
     4.3 MB), 2-9 ms. The asset cache already has every texture that comes from
     a file converted (but for 56 odd XPRs); these aren't in any file: the game
     makes them on the CPU as the car loads, so they can't be converted ahead.
     By their sizes (4.3 MB together) they're the two 300x150 license plates
     (`CarModel::MakePlate`, `src/car_models/plate.cpp`) and the 1024x1024 decal
     sheet (`src/car_models/vinyl.cpp`), most of the bytes. The game
     compresses the sheet (to 1 MB) only after its last decal is painted, so a
     car without decals sent all 4 MB. Since 2026-12-22 a blank sheet is 16x16
     (`MakeSheet`, `src/car_models/car_model.cpp`), as traffic's, and one with
     only a carbon bonnet is compressed once that's painted
     (`CarModelsFileLoaded`, `src/hooks/car_models.cpp`). Compressing uses
     stb_dxt (`src/car_models/sheet_compress.cpp`): 4 ms a sheet on the
     development PC, not 98; under 50 ms there for loads that took 1.2 to 1.5 s.

  On the main thread (details in the next entry):
  4. **Every kept scenery draw made again** when any model loads or goes: 3 ms or
     more in 28 updates, 11 at most. Fixed since (the next entry).
  5. **The race simulation's own long updates**: 3 ms or more over usual in 26,
     14 ms at most, also with nothing loading. Frames slightly over 1/60 s ran the
     simulation twice; since 2026-12-22 one step to 19.2 ms and two at most past
     it. In the next drive there: 11 updates, 8 ms at most.
  6. **`CarScene::Update`** (`sub_820C9608`): next to nothing usually, 3-9.5 ms in
     9 updates. Probably cars being set up or torn down; not looked into.
  7. **The rest of a new car's first draw**: `CarScene::Draw` 4.5 ms against
     1.5-3, after the wheels were fixed. Not split up on that PC.

  At the race's start only: the HUD's set-up in one update (21 ms:
  `sub_8215E6C0`, `sub_8216D450`), shadow meshes (10.6 ms), and the course's first
  textures and meshes (64 ms drawn).

  Not measured: the loader thread taking CPU time from the other two, long
  sessions, the garage, and Direct3D 11 and Vulkan on slow PCs. Without the
  asset cache the loader thread also unpacks and converts everything.
- **To look at: simpler car reflections, for fewer draws.** From reading the code
  and the same log (2026-12-22), nothing changed or measured apart yet. With
  `reflection_rate = "reduced"` that PC's logged slow frames come in two kinds:
  about 1,070 draws in 15.8 ms without the reflection pass (pass 4) and 1,660 in
  20.4 ms with it (medians), so the pass is probably about 600 draws, for a
  128x128 image. No log counts draws by pass, so that's inferred.
  - Idea: in pass 4, skip course shapes that would cover only a pixel or two
    (by the visibility check in `SceneryDrawShape`,
    `src/scenery_lists/model_draws.cpp`) and the light glows
    (`src/course_scenery/draw_area.cpp`). Estimate: 200-400 draws, 1.5-3 ms in
    those frames. Small lights and distant objects would be missing from the
    paint. Shared by every renderer, so behind a setting.
  - First: the same stretch with `car_reflections = false` shows the most it
    could save, and a count of draws by pass confirms the share. Compare with
    `log_level = "off"`: info logging reads the clock around every list, and
    `--log_slow_frames` around every draw, perhaps 1-4 ms a frame there.
  - Smaller ideas from the same reading: keep a draw's texture set between
    frames (`SceneDraws::MakeTextureSet` looks everything up each frame; maybe
    1.5-2.5 ms, all renderers), cheaper constants and program lookups per draw
    (1-2 ms), and culling light glows off screen (`DrawLightGroups`; 0.5-2 ms).
    Instancing the scenery won't help: its meshes barely repeat.
- **Long game updates: three causes.** On the XP test PC
  (2026-12-22, one 104 s drive) 104 of the main thread's updates ran long, up to
  30 ms after the race's start against a usual 13-16. What's inside them was
  timed here under Wine, and measured there in a second drive
  (`--log_slow_frames` names the parts).
  1. **Reshaping a new car's wheels** ("reshaping the wheels"; fixed). A new car's
     first draw takes `CarScene::Draw` 10 ms, usually 1.5. The largest part
     found is `Blend6` and `Blend7` (`src/second_set/morph.cpp`), about 20
     blends a car: PPC-shaped code that loaded each word through guest addresses
     and switched flush-to-zero per vertex. Since 2026-12-22 they run on host
     pointers (`BlendPlain`; the old code where a range isn't plain memory or
     the outputs overlap what's read): a car's blends went from about 0.65 ms
     to 0.03 in the 32-bit build here, 180 blends compared in a race with the
     same bytes. On the XP PC (one drive before, one after): at most 0.5 ms a
     pass, and `CarScene::Draw`'s own time in updates with a new car went from
     10.2 to 4.5 ms (5.5 with the parts timed apart since). The updates with a
     new car weren't shorter as a whole (24.5 and 23.9 ms): other parts were
     longer in the second drive.
  2. **Every kept scenery draw dropped at once** ("scenery draws made again";
     fixed 2026-12-22). Any model built or released,
     about every 2 s in a race, dropped them all, so about 48 shapes were made
     again in one update: 3-5 ms, in 47 of the 94 long updates of a 150 s drive.
     An area's model there has one shape. Now only the changed model's draws go
     ([draws.md](draws.md), "Kept draws"): its textures are its own or the course
     set's, which stay as long as the course. Six attract races with
     `--course_kept_draws_check` had no mismatch. In the next drive there no
     rebuild took 2 ms (2 shapes in 1.1 ms at most), against 13 and 18 a minute
     in the two drives before.
     The cars' kept draws are dropped the same way (`models::LoadSerial`), but
     making them again is cheap (0.1 ms here).
  3. **The race simulation itself** (found in the second drive; changed
     2026-12-22): its handler (`sub_82174BC0`) took up
     to 14 ms in some updates, usually 3.6, and the simulation's step in
     render-only passes 5-9 ms, usually 3. A pass over 1/60 s was split into
     steps of at most that, so a frame of 16.72 ms ran the simulation twice and
     a late one up to four times. Now a pass takes one step to 19.2 ms and two
     past it, however late ([delta-time.md](delta-time.md)). Counted here in attract races capped at
     60 fps: 30 steps in 30 render-only passes, 54-57 before. On the XP test PC,
     one drive before and one after (88 and 98 s of racing, traffic and route not
     controlled, reflections at half size only in the first): updates where the
     simulation took 3 ms or more over usual 46, then 11 (this count includes the
     race's start); its worst 14, then 8 ms; slow frames 80, then 21 a minute;
     57.5, then 59.4 fps on average. The second drive took 5,968 steps in 5,702
     passes. The biggest hitches didn't get fewer: past the race's first seconds,
     4, then 6 frames over 40 ms (60, then 61 ms at most). Most of those load
     meshes (5-11 ms in the frame) and textures (up to 10 ms). Scenery draws made
     again are as before (23 updates in both).
     Replays recorded
     before can drift from their race where frames were over 1/60 s: their
     steps are worked out from each entry's delta.
- **To look at: painting a car's decals is slow code.** Each car's decals are
  painted into a 1024x1024 sheet on the CPU (`src/car_models/decals.cpp`,
  `raster.cpp`), written step for step as the original's PPC code: every pixel
  reads four big-endian texels through guest addresses and rounds as the PPC
  did. Plain C++ on host pointers, checked to give the same image, should be
  much faster. Left for now: a sticker took 0.1 ms on the development PC
  (2026-12-22). What was slow was compressing the sheet after the last decal:
  those loads took 1.2 to 1.5 s on the XP test PC's loader thread, before
  stb_dxt replaced the game's encoder. Not measured: painting in the garage and
  on cars covered in decals.

## Rendering

- **The cars aren't merged.** They're drawn one draw per material. The
  course's and the light trails' draws are always merged
  ([draws.md](draws.md)).
- **The Vulkan backend doesn't check for BC texture support.** It uses BC
  formats without checking the `textureCompressionBC` feature, so a GPU
  without it would fail with no clear message ([old-hardware.md](old-hardware.md)).
- **Animated signs show purple and black vertical stripes on the Vista
  test PC** (compat build, D3D11 at feature level 11_0, a Radeon HD 5700,
  2026-12-21). The same signs draw right here under Wine. Not the kept
  course draws: the same with `--course_kept_draws=false`. The logs have no
  errors and no unsupported textures. Next: check an older build there
  (before 2026-12-20's less-cpu-2 work) to see whether it's new, then log
  those signs' textures (format, size, upload) on that PC.
- **To fix: Direct3D 9 on DXVK with MSAA draws only the sky and lights** (no
  course, no cars; DXVK 3.2 under Wine, 2026-12-22, with the default
  `--msaa=game`). The log fills with "a 1280x720 target for a depth-only pass
  couldn't be made". `--msaa=off` draws right; so do wined3d and the XP test PC's
  driver. Since MSAA came to Direct3D 9 (`30e737fd`); not the asset cache or the
  shared textures and meshes (the same with each off). `DummyTarget`
  (`src/gpu/d3d9/backend.cpp`) makes that target in the NULL format when
  `CheckDeviceMultiSampleType` allows it multisampled, so DXVK probably says yes
  and then refuses to make it (its answers weren't logged). Fix: when making it
  fails, make it in X8R8G8B8 instead, then check a frame on DXVK and wined3d.
- **To fix: D3D9's list of unused textures grows (a tiny leak).** `unused_`
  (`src/gpu/d3d9/backend.cpp`) gets an entry (about 32 bytes) each time the last
  image using a shared texture goes, and `DropUnusedTextures` only takes entries
  out while over `--d3d9_unused_textures_mb`. Below it, the entries of textures
  used again since stay: kilobytes over a long session. Taking a texture's entry
  out when it's used again (`MakeSharedImage`) would do. The textures themselves
  are bounded: over two attract races they went from 112 to 141 MB (109 without
  sharing), and stayed at 110-119 with a limit of 16 MB. Long sessions and many
  visits to the garage haven't been measured.
- Other renderer limits: [renderer.md](renderer.md), [textures.md](textures.md).

## Ray tracing (`--renderer=vulkan-rt`)

How it works: [ray-tracing.md](ray-tracing.md). Speed: [rt-speedup.md](rt-speedup.md). Shader
paths are under `itc_recomp/src/native/glsl/rt/`. The four shader bugs were found by reading, not seen in
play; fixing them doesn't change the picture at the default settings.

- **On the first launch after a new version parts of the picture are missing for some seconds**: the ray
  traced shaders are compiled in the background when first needed, and what they draw isn't drawn until
  then ("Compiling shaders: n left"; [ray-tracing.md](ray-tracing.md), step 21). In a race from cold: 5 s for the
  first ones, and another 10 s or so for later ones. Then they're in `cache/pipelines_rt.bin`.
- **"Sky and city light" at 0% (`--rt_ambient=0`) also halves the bounced light** on the road and walls,
  with the denoiser on. `ambient_here` (`scene.glsl`) scales the light by a ratio that's then 0 and held to
  0.5 at least. Fix: leave the light as it is when `lights[4].x` is 0.
- **"Sky and bounced light, road" at 0 rays (`--rt_around_rays=0`) leaves tunnel ceilings nearly black.**
  Their soft light only replaces the bounced light when bounces or their strength are 0
  (`lamps_on`, `scene.glsl`). Fix: also when `lights[6].x` is 0.
- **"Bounced light resolution" at 25% can leave dark specks at the picture's right edge** as the camera turns.
  A new pixel with no traced one near it is kept as black (`denoise.comp`, where `n` is 0). Fix: keep
  it as having no history (and guard the division by `kept` after it).
- **A rare black pixel may flicker in the lamps' glints on the road**, at any setting: `pow` of a number that
  rounds to just below 0 (`road_lobe` in `scene.glsl`, and `road_reflection`'s in `course_lit.frag`).
  Fix: clamp it to 0 to 1.
- **At 25% and 50% resolution, bounced light and road reflections lag** behind blinking neon and passing
  headlights: the denoiser finds changes by pixels traced in two frames running, and there are hardly any.
- **Never run with Vulkan's validation layer** (`--native_renderer_validation`), which reports misuse that one
  driver forgives and another crashes on. One short run is owed.
- **Not tried on a Windows PC yet**: the normal Windows build with it compiles and ran under Wine.

## Tools

- `itc_recomp/tools/tick_replay.sh` doesn't work currently
  ([testing.md](testing.md)).

History: `docs/archived_docs/known-issues.md` (the microstutter fixed by
delta time, the stops after a race, the handle range, the missing entries
found and fixed).
