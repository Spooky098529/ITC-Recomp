# Movies

The game's full-motion movies (the logos, the opening, the stage openings,
the endings and the staff rolls) play through our own build of upstream
FFmpeg and are drawn by our renderer. The game's movie class (`Movie`,
vtable `0x82002910`) still drives them, and its handlers and state are
unchanged. Its methods, slots 0-7, are ours (`--play_movies_with_ffmpeg`,
on by default), so the movie library linked into the game (its player, its
WMV and WMA decoders and its own YUV draw) doesn't run. The picture goes
through a small YUV-to-RGB shader in our renderer, and the sound is mixed
into our audio output ([audio.md](audio.md)).

These are the `.wmv` movies only. The HUD and menu animations the game
calls "UI movies" are a different thing (`docs/functions/ui-movies.md`,
`ui-movies-game.md`; drawn by [draws.md](draws.md)).

## The files

There are 12 files in `DATA/TXR/MOVIE`: `UBI_LOGO`, `UBI_LOGO_SD`, `OPENING`,
`STAGE1_OPENING` to `STAGE3_OPENING`, `SHIBUYA_OPEN`, `SHINJUKU_OPEN`,
`ENDING`, `PERFECT_ENDING`, `STAFFROLL1` and `STAFFROLL2`. All use the same
format: an ASF container with WMV3 video (1280x720, 29.97 fps) and WMA v2
audio (stereo, 48 kHz). They run from a few seconds (the logos) to about
107 s (the staff rolls).

## Where it lives

| Path | What |
|---|---|
| `itc_recomp/src/movies/player.*` | `movies::Player`: opens a file, decodes on its own thread ahead of a clock, hands out the frame due and mixes the sound (library `itc_movies`, on `itc_avformat` alone) |
| `src/movies/movie.*` | The movie class's slots 0-7 as plain C++ over the object (`schema::Movie`, `src/schema/movies.h`) |
| `src/hooks/movies.cpp` | The adapters at the slots' addresses, behind the flag |
| `src/hooks/command_list_lifted.cpp` | `Movie::OnTick` (`sub_820AE688`): queues the frame's draw each tick |
| `src/draws/frame/frame.*` | `Chain::MovieFrame`: the draw as an op (`PassOpKind::kMovieFrame`) of our pass lists |
| `src/native/scene/frame.cpp` | Runs the op on the render thread: `movies::movie::RenderFrame` |
| `src/native/renderer.cpp`, `src/native/passes.cpp` | `Renderer_DrawMovie` and `Passes::DrawMovie`: upload the planes and draw |
| `src/native/glsl/movie.frag` | The YUV-to-RGB shader; working copies in `src/native/generated_movie_frag.h` and `generated_movie_frag_hlsl.h` |
| `src/gpu/vulkan/backend.cpp`, `src/gpu/d3d11/backend.cpp` | Each backend's `DrawMovie` |
| `src/audio/output_mix.*`, `src/audio/native_audio.cpp` | Where the movie's sound joins the game's mix |
| `src/hooks/movie_files.cpp` | The movie library's file data source on our game data (only used with the flag off) |
| `itc_recomp/tests/movie_check.cpp` | `itc_movie_check` |

The function table is `docs/functions/movies.md`. The boot sequence's
handlers that use the class are in `docs/functions/boot-mode.md`.

## How it works

### The class

The game reaches movies only through `Movies::*`, one-line calls on the
movie object the app's start-up keeps at `0x826C1CDC`. The object keeps its
state at +308 (0 none, 1 loaded or ended, 2 playing, 3 paused), its path at
+48 and the open command's status at +24. A movie goes like this:

1. `Boot::StartMovie` calls **`Movie::Play`** (slot 1, `sub_820AEC10`). Ours
   copies the path (`DATA\TXR\MOVIE\...`, as `strncpy` would) to +48, finds
   the file through the game data module (`game_data::RelativePath`,
   `game_data::Find`), and opens a `Player`. It sets +24 to 3 (done), as the
   other slots test it, and the state to 1. A missing or unreadable file is
   logged as an error, and the movie ends at once.
2. `Boot::WaitForMovie`, every tick, calls **`Start`** (slot 2): state 2, the
   player's clock started, and the player made the "sounding" movie whose
   audio our output mixes.
3. While the state is 2 or 3, **`Movie::OnTick`** (slot 9, still a lifted body
   in `command_list_lifted.cpp`) queues a `kMovieFrame` op in a pass list
   each tick. The original queued command 28 in the 360 command list. On
   the render thread the op calls **`Movie::RenderFrame`** (slot 0): the
   frame due at the clock's time is drawn, and once the clock passes the
   last frame, the state goes to 1.
4. `Boot::WaitForMovie` sees state 1 (or a pad press when the movie can be
   skipped) and moves on to `Boot::EndMovie`, which calls **`Stop`** (slot 3)
   and **`Release`** (slot 7). Release drops the player unless it's playing.

`Pause` and `Resume` (slots 4 and 5) hold and restart the clock, and
`GetState` (slot 6) reads +308. Each slot checks the open's status first, as
the originals do. Slot 8 (`Movie::Open`, the library's player made on a
worker) is no longer called. The class's constructor and the wrapper at +8
stay, unused. The players are kept in a map by movie object, under a
mutex. The render thread holds its own reference while it draws.

### The player

`Player::Open` reads the file with stdio through our own `AVIOContext` (64
KB buffer; FFmpeg is built with no protocols). It takes FFmpeg's `asf`
demuxer, the `wmv3` decoder for the picture and `wmav2` for the sound. If
the sound isn't 48 kHz stereo, the movie plays silent. A decoding thread
keeps six frames and two seconds of sound ahead of the clock. The clock is
steady time from `Start`, held while paused. `CurrentFrame` gives the frame
whose time is due (the first one before `Start`). Frames are three 8-bit
planes (Y at full size, U and V at half size, no row padding).

FFmpeg's build is shared with the XMA decoder: the submodule
`itc_recomp/thirdparty/FFmpeg`, built by `itc_recomp/cmake/ffmpeg.cmake`
from the configure output in `thirdparty/ffmpeg-config/<platform>/`, made by
`itc_recomp/tools/ffmpeg_config.sh` (see [audio.md](audio.md)).

### The draw

`Passes::DrawMovie` copies the three planes into this frame-in-flight's
staging buffer, then into three images. It then draws over render target 0's
top-left 1280x720 game pixels, scaled by the resolution scale and clipped to
the target. The movie's images are made at the first movie's size. If they
can't be made, movies aren't drawn for the rest of the run (an error is
logged). `movie.frag` samples the planes bilinearly and converts with the
library's own numbers for frames over 576 lines: BT.709, limited range.
Both backends have the draw (`gpu::Backend::DrawMovie`). Shader sources and
generated headers: [shaders.md](shaders.md). The rest of the frame:
[renderer.md](renderer.md).

A movie's frame is drawn once per game tick (30 a second), from the op
`OnTick` queues. Above 30 fps, frames repeat the tick's frame like the rest
of the front end.

### The sound

The audio output's SDL callback asks the sounding player for 256 stereo
samples for every frame it plays (`movies::MixSoundingAudio`), also where
the game's mixer had no frame ready. Those samples are added to the front
left and right channels before the stereo fold and the clamp, at 1.0, as
the library's XAudio voice played them. The game's volume options don't
apply, and `audio_mute` silences them too.

### `--skip_intro`

`--skip_intro` (testing) makes the boot's movie step report "finished" once
the render thread has run `Movie::RenderFrame` once
(`hooks::TitleScreen_MovieRendered`, `src/hooks/title_screen.cpp`). Ending
the movie before then could stall the old library's player.

## Flags

| Flag | Default | What |
|---|---|---|
| `play_movies_with_ffmpeg` | true | Slots 0-7 as ours. Set at launch. With false, the slots go to the lifted library, but the frame op still calls our `RenderFrame`, which finds no player and ends the movie at once, so movies are effectively skipped (read from the code, not tested) |
| `skip_intro` | false | Testing: skip the logo movie and the title intro's waits (see above) |
| `log_file_opens` | false | Logs every file the game opens, the library's file source's opens included (those only with the flag off) |
| `audio_mute` | false | Mutes the movie's sound with the rest |

## Testing and debugging

- The log has `movies: <path> opened` (with "(no sound)" when the sound
  isn't usable) or an error for a file it couldn't open, and `native
  renderer: movies drawn from WxH planes` on the first movie.
  `ITC_NATIVE_RUNNING` lines show each slot's first run (debug builds, or
  `-DITC_NATIVE_RUNNING_LOG=ON`).
- A boot without `--skip_intro` plays `UBI_LOGO`, the easy check. The stage
  openings play when a career stage starts. Whether picture, timing and
  sound look and sound right is for the user's eyes and ears.
- `itc_movie_check` (not built by default) plays a movie in real time, one
  frame per 30 Hz tick, as the game does. It prints the frames shown,
  repeated or skipped, the sound's level and the run time. It can also
  write the frame at a given second as a PPM (RGB by the same BT.709
  numbers):

  ```sh
  cmake --build itc_recomp/out/build/linux-amd64-release --target itc_movie_check
  itc_recomp/out/build/linux-amd64-release/itc_movie_check \
    "itc/Import Tuner Challenge (USA)/DATA/TXR/MOVIE/UBI_LOGO.wmv" [seconds out.ppm]
  ```

## What's left and known limits

- Frames are drawn once a tick. Above 30 fps the picture doesn't get
  smoother (the video is 29.97 fps anyway).
- The movie is drawn into render target 0's 1280x720 game area, scaled.
  At aspect ratios other than 16:9 it follows whatever the frame does with
  that area ([renderer.md](renderer.md)).
- Movies with sound other than 48 kHz stereo would play silent. The game's
  movies are all 48 kHz stereo.
- `--play_movies_with_ffmpeg=false` no longer gives working movies (see
  Flags). The library's code is still in the lifted code, unused.
- `src/hooks/movie_files.cpp` (the library's data source) is reached only
  with the flag off.

History: the plan, the library's internals (its BT.601 and BT.709 shaders,
its XAudio voice) and the first checks are in
`docs/archived_docs/native-movies.md`. How the library drew outside the
command list is in `docs/archived_docs/gpu-functions.md`, "Movies".
