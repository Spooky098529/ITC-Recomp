# Working on this repo

A native PC port of Import Tuner Challenge (Xbox 360). It started as a static
recompilation on ReXGlue; today nothing of the SDK is left: the game's code is
native C++ (hand ports in `itc_recomp/src/` and the lifted code in
`itc_recomp/src/lifted/`), all its memory is host memory, and it draws through our
own renderer (Vulkan, or Direct3D 11 on Windows) with hand-written shaders.
`itc_recomp/generated/` is the old recompiled code, unbuilt, kept as the reference
and the tools' input.

## The docs

`docs/` describes the code as it is now. Read the relevant doc before changing
anything, and keep it up to date as you learn things.

| Doc | What |
|---|---|
| `docs/code-layout.md` | The source tree, lifted code and the dispatch table, `generated/` as reference, flags and logging, submodules, the tools |
| `docs/memory.md` | The memory model: host blocks, guest addresses (`guest.h`), handles, blobs, the heap layer, what's left of E5 |
| `docs/renderer.md` | `gpu::Backend`, the frame and its passes, render targets, MSAA, pacing, resolution, the renderer's debug flags |
| `docs/draws.md` | How the game hands draws over (`src/draws/`), each system: course (always merged), cars, shadows, post, sprites, UI |
| `docs/textures.md` | The texture cache, formats, uploads, XPR textures, layer arrays, filtering |
| `docs/texture-entries.md` | Plan, not started: draws that name their GPU texture instead of the game's address |
| `docs/camera-relative.md` | Built, looks good to the user: the enhanced, VR and ray tracing renderers draw from camera-relative positions, so nothing judders far from the map's origin (`precise_vertices`) |
| `docs/camera-relative-inventory.md` | Its step 1: every world position in a drawn frame, where it's made and what reads it |
| `docs/asset-cache.md` | The archives' assets unpacked and their textures converted ahead of time (`--asset_cache`) |
| `docs/compression.md` | Where stb_dxt compresses textures, and a survey of what else could use it |
| `docs/shaders.md` | The live GLSL, the generated headers that are the working shaders, how to fix one |
| `docs/d3d9-shaders.md` | The shader model 3 HLSL set for a possible Direct3D 9 backend (`d3d9-experimental`), its conventions, `check_sm3_shaders.py` |
| `docs/d3d11-backend.md` | The Direct3D 11 backend (Windows 7, Fermi, feature levels) |
| `docs/d3d9-backend.md` | The experimental Direct3D 9 backend (`--renderer=d3d9`, SM3 GPUs): how it copes without arrays and constant buffers, the position fix, testing under Wine, device reset, MSAA |
| `docs/ray-tracing.md` | Plan, begun (the copy runs, the rays' scene is built and shown by `--rt_debug`, and the cars' reflections and the street lamps' light on them are traced): a ray tracing renderer (`--renderer=vulkan-rt`), a copy of the Vulkan backend with ray-traced reflections and street lamps on the cars |
| `docs/vulkan-enhanced.md` | Built, looks good to the user: the ray tracing renderer without rays (`--renderer=vulkan-enhanced`), the game's own graphics with FSR and ambient occlusion |
| `docs/vulkan-vr.md` | Begun (races from the cockpit for both eyes, through OpenXR or side by side in the window; works in a Rift S): a VR renderer (`--renderer=vulkan-vr`), menus on a floating screen and races from the cockpit |
| `docs/rt-speedup.md` | Ideas for making the ray tracing faster, from a review of its shaders: what's measured, what was tried, what to do first |
| `docs/windows.md` | Windows builds (normal and compat), cross-compiling, Wine, the Windows 7 test PC runner, CI and releases |
| `docs/arm-port.md` | The ARM Linux build |
| `docs/old-hardware.md` | What GPUs are supported, below Vulkan 1.3, why not OpenGL, Direct3D 9 (assessed, not worth it) |
| `docs/delta-time.md`, `docs/delta-time-timers.md` | `--delta_time` (Unlock FPS) and the simulation's fixed-step timers |
| `docs/unit-tests.md` | The physics' unit tests |
| `docs/audio.md`, `docs/movies.md` | Sound (our output, XMA through FFmpeg, XAudio/XACT translated) and the movies |
| `docs/building.md` | Building from source, for others (the README links to it) |
| `docs/config.md` | The list of settings for players (the README links to it): a new, changed or removed setting in `itc.toml` changes here too |
| `docs/logic-mods.md` | Logic mods: using them, making them (`mod_sdk/`), what they can replace, and making another function replaceable |
| `docs/data-mods.md` | Begun (mods that replace the archives' files and single textures are built): how mods made of files load, in SBX PC's package format, and the plan for the rest |
| `docs/file-mods.md` | Making a file mod, for modders (ships in `mods/sdk`) |
| `docs/multiplayer.md` | Multiplayer for players (setting it up) and for hosts (running `itc-server`) |
| `docs/networking.md` | Multiplayer, how it works: the original's networking mapped, our netcode and server, ranked matches (parts in `docs/networking/`) |
| `docs/input.md`, `docs/settings.md` | Input (pads, keyboard, hotkeys, boot and attract) and every setting in `itc.toml` and `itcconfig` |
| `docs/testing.md` | Checking the game without the user: attract races, digests, frame dumps, profiles |
| `docs/performance.md` | SIMD per build, LTO, what shapes the code's speed, how to measure |
| `docs/known-issues.md` | Open issues |
| `docs/functions/` | The game's functions, one table per subsystem (status column; `check_function_statuses.py`) |
| `docs/known-data.md` | Globals and object fields worked out |
| `docs/referencing-sbx-recomp.md` | How to use SBX-Recomp as a reference |

**History.** `docs/archived_docs/` holds every earlier doc unchanged: the plans,
run-by-run logs and superseded measurements (the ReXGlue removal, E5, the B7
loops and lift sweep in `loops/`, the PC renderer, frame interpolation and the
tick replay, the shader rework's steps, and the old CLAUDE.md as
`CLAUDE-history.md`). When the user asks how something used to work, or why
something was done the way it was, look there. Code comments that cite a
section of an old doc point into `docs/archived_docs/`. Don't take what the
archive says as the current state without checking the code.

`itc_recomp/src/native/glsl/game/` is the game's original shaders translated to
GLSL: not built, kept as the reference for the original shading.

## Rules from the user

- Only search inside this repo. Ask for the location of anything outside it.
- SBX-Recomp (the Japanese release's recomp, in a folder named `SBX-Recomp`
  beside this repo's folder) is a reference, but read it only when the user
  says so. How to reference it: `docs/referencing-sbx-recomp.md`.
- Native code replaces the game's use of the Xbox, never the Xbox or the
  SDK behind it (don't port ReXGlue/Xenia into `src/`):
  - Plug in data, don't mimic: when replacing an Xbox system service, find
    what the game's callers use from the answer and hardcode that (fixed
    values, a one-time action), with no 360-style queues, profiles or
    notification machinery. Check the function before sizing the work.
  - Map Xbox features, don't port: voice (XHV), system link, Xbox Live,
    XMP and presence get rows in `docs/functions/`, but no C++ stand-ins
    imitating their interfaces; skip them at the highest safe game-level
    point (Status Dropped, with the reason).
  - Not emulating: play the game's data through host APIs and upstream
    libraries at the level the data needs (FFmpeg's `xma2` for XMA), not
    Xenia's forks or code imitating the hardware (contexts, registers).
  - No System Link mode: the game has none; its code is unreachable, gets
    no rows and no preserved behavior (mention it at most once where it's
    left out).
- The repo is public: never commit absolute local paths (anything under
  `/home/`) in files or commit messages; use paths relative to the repo root.
  `.githooks/` refuses them; enable it once per clone with
  `git config core.hooksPath .githooks`.
- Commit often. Never revert or `git checkout` uncommitted work without
  committing it first.
- Don't create branches (local or pushed) without asking the user first;
  work on the branch you're on unless they say otherwise.
- Push work branches to `origin` (github.com/Spooky098529/ITC-Recomp) after
  each commit. Ask before pushing to `main` or pushing tags.
- No `-march=native`.
- Use American English only (spelling and wording) in replies, code,
  comments, docs and commit messages.
- Don't run the shader generators (`src/native/glsl/scene/compile_scene.py`,
  `compile_game.py` and the like) unless the user asks: the checked-in
  generated headers are the working shaders, and some are hand-edited
  (`generated_scene_cars_hlsl.h`'s `car_ps_0` and `car_ps_1`, whose inputs
  match `car_vs`'s outputs for D3D11's linkage by register order). Fix a
  shader by editing its generated header (`docs/shaders.md`).
- Find problems with logs, not guesses: add logging, have the user run the
  game, read the log, then fix what it shows. Guessing at causes once cost
  many runs on the marker above opponents.
- Keep track of what you learn about the game's functions, without being
  asked: every function you read in `generated/` or learn something about
  (what it does, its arguments, what it calls, who calls it, how often),
  including those only met along the way. When a piece of work is done, or
  before ending a session, show the user the rows you'd add or change in
  `docs/functions/` (the subsystem's file; `functions.md` when none fits
  yet), in the table format (`| Address | Name | Status | Notes |`, four
  cells, one function a row, each row exactly as it would be written; for a
  changed row, say what changed), and ask whether to add them; write them
  only after the user has reviewed and agreed. In the rows, say how much is
  known: "Not read" or "Not read in detail" for what's inferred from calls,
  "probably" for guesses. Set the Status column by the definitions at the top
  of the file and run `itc_recomp/tools/check_function_statuses.py` after
  changing it.

## Build and run

From the repo root:

```sh
cmake --build itc_recomp/out/build/linux-amd64-release -j$(nproc)
G="$PWD/itc/Import Tuner Challenge (USA)"; B=itc_recomp/out/build/linux-amd64-release
XDG_DATA_DIRS=/usr/local/share:/usr/share \
  $B/itc --game_data_root="$G" --max_fps=144 --fullscreen=false \
  --log_fps=true <diagnostic flags>
```

- Launch from the repo root; other directories fail (exit 127). Run the game
  in the background.
- For logs to read (frame rate, where each frame's time goes, each busy
  thread's CPU use), add `--log_level=info --log_fps=true
  --log_frame_times=true --log_thread_cpu=true`.
- Logs go to `itc_recomp/out/build/linux-amd64-release/logs/itc_<n>.log`, one
  a run; take the newest with `ls -t`.
- Checking without the user: `itc_recomp/tools/attract_race.sh <seconds>
  [flags]` runs an attract race (AI cars, no input; always
  `--replay_filters=false`) and prints the log, seconds raced and error lines.
  Frame dumps, the state digest and profiling are in `docs/testing.md`. Never
  screenshot the user's desktop.
- The user plays: they start a race, drive, quit, then say what they saw.
- Compare frame rates uncapped (`--delta_time=true --max_fps=0`: without
  `delta_time` the game sets `max_fps` to 30), alternating runs (this PC
  holds the 144 cap); for changes under a few percent compare
  `itc_recomp/tools/profile_render_thread.sh` profiles instead
  (`docs/testing.md`).
- If the build fails with "file ... has been modified since the precompiled
  header ... was built" (clang was updated), delete the stale headers:
  `find itc_recomp/out/build/linux-amd64-release -name 'cmake_pch*.pch' -delete`.
- The release preset builds with ThinLTO (`ITC_LTO`, needs `ld.lld`;
  `-DITC_LTO=OFF` turns it off).
- Finding a function: the original is in `generated/`
  (`grep -n "DEFINE_REX_FUNC(sub_XXXXXXXX)" itc_recomp/generated/default/*.cpp`,
  a call site with `grep -ln "lr = 0xXXXXXXXX;"`); what runs is ours
  (`grep -rn sub_XXXXXXXX itc_recomp/src`; lifted entries by address in
  `src/lifted/entries.h`). See `docs/code-layout.md`.

## Test builds for the user

Package them into `itc_recomp/out/dist` with Python's zipfile:

```sh
name=itc-<label>-linux-amd64; D=itc_recomp/out/dist/$name
rm -rf $D $D.zip; mkdir -p $D
cp itc_recomp/out/build/linux-amd64-release/itc $D/
cp itc_recomp/out/build/linux-amd64-release/{itcconfig,itcprogress.so} $D/
cp itc_recomp/itc.toml $D/
(cd $D && python3 -I -m zipfile -c ../$name.zip itc itcconfig itcprogress.so itc.toml)
```

Zips ship `itc.toml` (the player settings, with comments; command-line options
win over it). Without `--game_data_root` the game's files are looked for next
to the executable, so a bare `./itc` plays as released.

## Releases

Pushing a `v*` tag (`vX.Y`, `vX.Y.Z`, `vX.Y.Z.W` for a release without
improvements, or a letter like `v0.9.2b` for a fix to a release) runs
`build-linux.yml`, `build-linux-arm64.yml`, `build-windows.yml`,
`build-windows-compat.yml` and `build-server.yml` (the multiplayer server); their zips go on a GitHub release whose generated
notes are replaced with notes for players: title "vX.Y.Z: <summary>" and a
couple of bullet points. Linux release zips are fully stripped. Details in
`docs/windows.md` ("CI").

## Status

The game draws through `src/draws/` over `gpu::Backend` (Vulkan; D3D11 on
Windows with `renderer = "d3d11"`). The course's and light trails' draws are
always merged; cars are drawn a draw per material. Game logic runs at 30 ticks
a second; without `--delta_time` ("Unlock FPS") the game runs at 30 fps
(`max_fps` is set to 30 at start-up), and with it the race simulation steps
every frame up to `max_fps`. Builds:
Linux x86-64, Linux ARM64, Windows and Windows compat (`itc-compat.exe`).
Open issues: `docs/known-issues.md`.
