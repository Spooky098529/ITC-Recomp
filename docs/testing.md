# Testing

How to check the game without the user. The main check is an attract race
(AI cars, no input) run under a timeout with the standard flags. You read
its log, compare its state digest with a baseline from the build before
the change, and look at a frame dump. Speed is compared with uncapped runs,
or with render thread profiles for small changes. Menus and anything past
the title screen are checked by the user playing, or by a recorded pad
replayed through a virtual pad. The physics have their own unit tests
([unit-tests.md](unit-tests.md)).

## Where it lives

- `itc_recomp/tools/attract_race.sh`: an attract race with the standard flags.
- `itc_recomp/tools/scripted_run.sh`, `pad_record.py`, `pad_play.py`: the pad
  replay (Linux, evdev and uinput).
- `itc_recomp/tools/tick_replay.sh`, `itc_recomp/pad_recordings/race_test.*`:
  the pad replayed by tick. **It doesn't work currently**; see below.
- `itc_recomp/tools/pfm_to_png.py`, `compare_pfm.py`: frame dump tools.
- `itc_recomp/tools/profile_render_thread.sh`: render or main thread profiles.
- `itc_recomp/tools/unit_tests.sh`: the physics' unit tests.
- `itc_recomp/tools/server_tests.sh`: the multiplayer server's tests.
- `itc_recomp/tools/win7_job.sh`, `wine_race.sh`: Windows runs
  ([windows.md](windows.md)).
- `src/debug/`: the state digest (`state_digest.cpp`), thread CPU
  (`thread_cpu.cpp`), slow frames (`slow_frames.cpp`), sampling profiles
  (`profile_samples.cpp`).

## Build and run

From the repo root (the game fails to start from other directories):

```sh
cmake --build itc_recomp/out/build/linux-amd64-release -j$(nproc)
G="$PWD/itc/Import Tuner Challenge (USA)"; B=itc_recomp/out/build/linux-amd64-release
XDG_DATA_DIRS=/usr/local/share:/usr/share \
  $B/itc --native_audio=true --game_data_root="$G" --max_fps=144 \
  --fullscreen=false --log_fps=true <diagnostic flags>
```

Run the game in the background. Logs go to
`itc_recomp/out/build/linux-amd64-release/logs/itc_<n>.log`, one file a run;
take the newest with `ls -t`. The log level is `info` in code, but the
shipped `itc.toml` sets `off`. Pass `--log_level=info` when the build
folder's own `itc.toml` might hold `off` ([settings.md](settings.md)).

## Attract races

```sh
itc_recomp/tools/attract_race.sh <seconds> [extra flags]
```

This runs the game under `timeout <seconds>` with the standard flags plus
`--log_level=info --renderer=vulkan --attract_race --replay_filters=false`
(without `--renderer` the build folder's own `itc.toml` picks it, which may
be the ray tracing one). `--attract_race` starts the game in the race, with
no logos or title screen (`docs/input.md`).
It prints the log's path, the exit status (124 means the timeout stopped
it, as expected), the seconds that ran at 30 ticks/s, and the count of
lines containing "error". The race starts loading about half a second after launch: look for
the first `fps` line with `ticks/s 30`. Extra flags come last and win over
the standard ones.

- **Always run attract races with `--replay_filters=false`.** The script
  already passes it. Without it the attract mode puts a random sepia or
  grayscale filter over the screen (`--replay_filters`, default true,
  `src/camera_modes/paths.cpp`), and frames from different runs won't
  compare. A gray or brown frame from a run without the flag is the game's
  filter, not a rendering bug.
- `--skip_intro` has sometimes stalled the boot (`--attract_race` ends the
  boot movie the same way). If the log has no
  `boot: first front buffer resolve (sub_8258D998)`
  line, restart the run.
- `--attract_view=<n>` (default -1, the game's TV cameras) picks the view: 0 the chase
  camera, 1 the cockpit, 2 the view with no car in it, 4 the TV cameras (`src/camera_modes/director.cpp`).
- `--attract_look_back=<n>`, with `--attract_view=0`: holds the look-back button from the n-th logic
  step of the race on (0, the default: never).
  The steps count from the program's start, loading included, so runs only compare picture for picture with 1.
- `--camera_shake_test=<percent>`: the chase camera shakes at this much of its most, at any speed (-1,
  the default: the game's own, by the speed). For smearing in a picture kept from frame to frame.
- `--attract_seed=<n>` (default -1, off) sets the game's random seed before
  the attract race is set up and again at the race's start. Use it to make
  the race the same every run: without it `--attract_race` seeds from the
  clock, so the car and course vary. Compare digests only between runs
  started the same way (`--attract_race`, or through the title screen).

### The state digest

`--state_digest` (default false, `src/debug/state_digest.cpp`) logs one line
each race tick:

```
state digest: tick <t> racers <n> hash <16 hex> pad <16 hex> player <x> <y> <z>
```

The hash covers each racer's body matrix and squared speed (as the 360's
bytes, so old baselines still match). The ticks are counted from the race's
start, after its loads, so two runs line up tick for tick. Attract races
with the same `--attract_seed` repeat exactly, so this is the check for changes that shouldn't change the
game:

```sh
itc_recomp/tools/attract_race.sh 30 --delta_time=false --attract_seed=1 --state_digest=true    # the build before
itc_recomp/tools/attract_race.sh 30 --delta_time=false --attract_seed=1 --state_digest=true    # the build after
diff <(grep -o 'state digest: tick.*' A.log) <(grep -o 'state digest: tick.*' B.log)
```

A 30 s race gives about 860 ticks. The first tick that differs points at
the change. Changes that are meant to change the game (behavior changes are
allowed) won't match. Then the frame dump and the user's drive are the
check.

### Frame dumps

`--native_renderer_dump=<dir>` writes PFM images of a frame into
`<dir>/<n>/` (the first is `0`): `shown.pfm`, each resolve destination, and frames with the
textures hidden. A dump starts 600 race frames in (a frame with at least 20
resolves counts), and again whenever a file named `now` appears in `<dir>`.
To compare builds, dump the same moment with
`--native_renderer_dump_at_tick=<t>` (counted as the state digest counts
ticks).

```sh
itc_recomp/tools/attract_race.sh 30 --attract_seed=1 --native_renderer_dump=/tmp/dumpA --native_renderer_dump_at_tick=300
python3 itc_recomp/tools/pfm_to_png.py /tmp/dumpA/0
python3 itc_recomp/tools/compare_pfm.py /tmp/dumpA/0/shown.pfm /tmp/dumpB/0/shown.pfm
```

Compare with `--delta_time=false`: with it on, a tick lands on another moment each run
and most pixels differ, even from the same binary.

Look at the PNGs with an image viewer or the Read tool. Never screenshot the
user's desktop. Two dumps of the same tick can still differ slightly from
the light trails' timing, even from the same binary. The other dump flags
(`--native_renderer_dump_every`, `--tick_replay_dump_frames`) are in
[renderer.md](renderer.md). Don't launch with
`--native_renderer_verify_textures`: it breaks rendering.

### Checking kept course draws

`--course_kept_draws_check` (default false, `scenery_lists/model_draws.cpp`)
makes each course shape drawn from its kept draws ([draws.md](draws.md),
Kept draws) the old way as well, from the game's records, and compares
every draw's fields and its material block's bytes. A mismatch is an
error line (`course kept draws check: model ... differs`, the first 40);
every 200,000 shapes checked it logs the count. Run attract races with it
after changing what the course's draws read: 0 mismatches means the
patched fields cover what changed. It costs about what the old path did,
so leave it off when measuring.

`--car_kept_draws_check` does the same for the car parts' materials
(`car kept draws check: ... differs`; counts every 200,000 parts).

## Logs to read

Add these to a run (they need `--log_level=info`):

| Flag | Default | What it logs |
| --- | --- | --- |
| `--log_fps` | false | `fps <n> ticks/s <n> ...` once a second (`frame_pacing/time_step.cpp`) |
| `--log_frame_times` | false | every 2 s, where frame time goes: logic and render-only work, waits, the render thread's draw, the present (`frame_pacing/renderer_hooks.cpp`) |
| `--log_thread_cpu` | false | each busy thread's CPU use, by name, every 2 s (`debug/thread_cpu.cpp`) |
| `--log_gpu_frame_time` | false | the GPU's time a frame from timestamp queries, mean and worst, once a second |
| `--log_frame_costs` | false | each frame's time on the render thread, the D3D11 submit thread and the GPU |
| `--log_slow_frames` | false | in races, frames much slower than their neighbors, with what happened since the last frame (textures, shaders, pipelines, file reads, a late tick); also the main thread's passes much longer than usual ("long pass"), by the game function or step that took the time, and every 10 s their means ("usual pass"; `src/debug/tick_parts.h`) |
| `--log_render_phases` | false | CPU cycles a frame in each phase of the render and main threads |
| `--log_present_timing` | false | presents against the screen's refreshes (D3D11) |
| `--log_memory_use` | false | memory use every 5 s ([memory.md](memory.md)) |

The renderer also logs some lines on its own: a stats line every 5 s, and a
"long frame" line for any present 40 ms or more after the last
([renderer.md](renderer.md)).

## Comparing speed

This PC holds the 144 fps cap, which hides differences. Compare frame rates
**uncapped** (`--max_fps=0`, with `--delta_time=true`: without it the game
sets `max_fps` to 30), alternating the builds' runs:

```sh
itc_recomp/tools/attract_race.sh 20 --delta_time=true --max_fps=0
```

Take the mean `fps` over the race's seconds 3 to 18. Runs vary by about
±1.5%. For changes smaller than a few percent, compare profiles instead:

```sh
itc_recomp/tools/profile_render_thread.sh <dir holding itc> <name> ['symbol regex']
```

It runs an uncapped attract race, records the render thread 14 to 26 s
after launch with `perf record -e cycles:u`, and prints the thread's
million cycles a frame and each matching symbol's share. `ITC_THREAD=main`
profiles the main thread (the game logic) instead. `ITC_ARGS` adds flags.
Copy each build into its own folder (with its `cache/`) and do two or
three runs a build, alternating. The profile stays in
`itc_recomp/out/profiles/<name>.data` for `perf report`. More on what's
worth measuring is in [performance.md](performance.md).

Runs pinned to one CPU (`taskset -c 0`) vary by about 15%. Only do them when
the user agrees.

## Measuring GPU memory

The driver's per-process count is the figure to compare: on amdgpu,
`drm-memory-vram` and `drm-memory-gtt` in `/proc/<pid>/fdinfo/*` of the
`itc` process (summed over distinct `drm-client-id`), read during an
attract race at 1280x720 (`--width=1280 --height=720`; the build folder's
`itc.toml` gives another size). Sample it at the same seconds after launch
in each run (12, 22 and 32 s were used): VRAM creeps ~3 MiB every 10 s in
a race, and runs vary by 1-2 MiB. A frame dump reads images back and adds
~50 MiB of GTT around its tick. `--log_memory_use=true` adds the renderer's
own count by kind and the driver's budget line ([renderer.md](renderer.md),
"GPU memory"). The measurements of the `less-vram` work are there too.

## The pad replay

To drive the game past the title screen without the user (menus, a race,
saves), record the user's pad once, then replay it through a virtual pad.
See `docs/archived_docs/pad-replay.md` for the details.

- `itc_recomp/tools/pad_record.py <recording.jsonl>` records a pad's evdev
  events until Ctrl+C.
- `itc_recomp/tools/scripted_run.sh <recording> [extra flags]` boots with
  `--skip_intro`. It waits for the boot's first draw (the `ResolveFrontBuffer`
  line above), starts `pad_play.py` `PAD_DELAY` seconds later (default 3),
  and closes the game 5 s after the last input. SDL is told to ignore the
  real pad (`REAL_PAD`, its USB ids), so the virtual pad is the only one. It
  prints the same summary as `attract_race.sh`.
- The replay goes by wall-clock time, so a slower or faster build can drift
  off the menus it was recorded on. Read the log to see how far it got.

### The tick replay (not working)

`itc_recomp/tools/tick_replay.sh` plays a recording of every pad read
(`--pad_ticks_record`, `--pad_ticks_play`, `src/input/pad_ticks.cpp`) with
`--state_digest` on. It compares the races' digests with a stored baseline
(`itc_recomp/pad_recordings/race_test.ticks` and `.digest`). **It doesn't
work currently: don't use it as a check.** Use the attract race's state
digest and a frame dump instead, and have the user check the menus.

## Multiplayer on one PC

Everything on 127.0.0.1, with a server of your own: never test against someone's public one.

### The server and the fake player

[multiplayer-server.md](multiplayer-server.md), "Building it", builds the server; add `--target
itc-fake-player` for the opponent without a game.

```sh
B=itc_recomp/out/build/server
$B/itc-server --port=21100 --data=<a test folder>
$B/itc-fake-player --server=127.0.0.1:21100 --host --course=2 --wins=1
```

- `--host` makes a match and waits; `--join` (the usual) searches and joins. `--opponent=NAME` joins only
  that host.
- It drives beside the opponent (`--drive=mirror`), or `straight`, `still`, or a drive saved with
  `--record=FILE`. `--winners` says who wins each round, `--round` how long one lasts.
- It goes wrong on purpose: `--leave=POINT`, `--silent=POINT`, `--fake_delay`, `--fake_jitter`,
  `--fake_loss`.
- `--ranked`, `--level=close|higher|lower` and `--board` are for ranked matches. It checks its own record.
- `--pairs=200` plays that many matches in one program, to load the server.
- It ends with 0 when all went as it should. `--help` has the rest.

### Two copies of the game

Each copy needs a folder of its own with `itc`, an `itc.toml` (muted, no mods, in a window) and saves, and
its own key: the server takes a key once.

```sh
<folder>/itc --game_data_root="$G" --renderer=vulkan --audio_mute=true --fullscreen=false \
  --enable_mods=false --log_level=info --skip_intro --first_time_launch=false \
  --multiplayer_server=127.0.0.1:21100 --player_name=<name> \
  --multiplayer_key_file=<folder>/multiplayer.key --log_file=<folder>/game.log \
  --native_renderer_dump=<folder>/dump --width=960 --height=540
```

- Give one `--delta_time=true --max_fps=144` and the other `--delta_time=false`, so that they run at 144
  and 30 fps.
- Launch both from the repo's root.
- `--multiplayer_fake_delay`, `_jitter` and `_loss` make a game's connection bad.
  `--multiplayer_online_at_start` logs in without the menu.

### Driving them with scripts

Each game gets a virtual pad (Linux, uinput) with a product id of its own, and hears only that one:

```sh
SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT=0x045E/<product id>
SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS=1   # the window needn't be in front
```

A game that should hear no pad gets `0x0001/0x0001`. `itc_recomp/tools/multiplayer_drive/drive.py`
does all this: it starts the server, one or two games and their pads, takes frames, and lists
`ranks.db`'s rows. For a ranked match between two games:

```sh
python3 itc_recomp/tools/multiplayer_drive/drive.py ranked rk_h rk_g
```

The results are in `itc_recomp/out/multiplayer_drive/<label>/`: look at the sheets of frames. The
drives are in `steps/` beside it, a text file a game, one step a line:

| Step | What |
|---|---|
| `press <button> [times]` | A button or the D-pad |
| `gas <0-1023>`, `steer <-32768-32767>` | Held until changed |
| `wait <seconds>` | |
| `until <regex> @<seconds>` | Waits for a line in the game's log, from the last one found on |
| `mash <button>\|<regex>\|<seconds>` | Presses until the line comes |
| `mark <name>`, `meet <name> [seconds]` | One game waits for the other |
| `shot <name>` | A frame: makes the file `now` in the dump folder and renames what comes |

- From the start: Start seven times after 9 s, wait 7 s, A, Down three times to Multiplayer, A. The main
  menu is Quest, Time Attack, Free Run, Multiplayer, Replay Theater, System.
- Log lines to wait for: `page 4` (the host's lobby), `opponent is`, `round 0: loaded`,
  `round 0: countdown`, `round 0: the`, `results screen:`.
- After a round, `car sync:` lines say how far the opponent's car was off.
- Look at every frame taken: the log doesn't show a wrong text or a missing number.

## Windows

Windows builds are tested under Wine here (`itc_recomp/tools/wine_race.sh`).
They can also run unattended on the Windows 7 test PC through the Windows 7
runner (`itc_recomp/tools/win7_job.sh`). Both are in
[windows.md](windows.md).

## Test builds for the user

Package them into `itc_recomp/out/dist` with Python's zipfile:

```sh
name=itc-<label>-linux-amd64; D=itc_recomp/out/dist/$name
rm -rf $D $D.zip; mkdir -p $D
cp itc_recomp/out/build/linux-amd64-release/itc $D/
cp itc_recomp/out/build/linux-amd64-release/itcconfig $D/
cp itc_recomp/itc.toml $D/
(cd $D && python3 -I -m zipfile -c ../$name.zip itc itcconfig itc.toml)
```

Ship the repo's `itc_recomp/itc.toml`, not the build folder's own copy (test
launches there may set `audio_mute = true`). Windows test zips are in
[windows.md](windows.md).

## Known limits

- The tick replay doesn't work (above).
- Attract races only cover the race the attract mode picks and the
  attract-only code. Menus, the career and saves need the pad replay or the
  user.
- Drifting pad replays can stop on screens the recording never meant to
  reach.

History: `docs/archived_docs/pad-replay.md`, `docs/archived_docs/tick-replay.md`,
`docs/archived_docs/more-native.md` (where the digest check came from).

## Starting in a parking area

`--parking_area=<n>` starts the game in one of the career's parking areas, with no menus:
1 Shiodome, 2 Kyobashi, 3 Tatsumi, 4 Shibaura, 5 Shibuya, 6 Yoyogi. It's a new game with
every rival stage reached, so each has opponents; the player's save isn't loaded, and
nothing is saved or deleted while the flag is on. All six were seen in frame dumps
(`--native_renderer_dump=<dir>`, then a file named `now` in it: there's no race to dump
from). Not tried: racing from one, or going back to the garage (the new game has no car).
The code is `src/hooks/start_place.cpp`.

`--garage` starts it in the career's garage, on its main menu, with the player's save loaded
(the build's own `saves/`), or without one a new game with a car. Changes last until the game
closes: nothing is saved or deleted, though the save screen says it was. `--car_stand=6` and
`--car_stand=7` do the same with Time Attack's and Free Run's menus.
