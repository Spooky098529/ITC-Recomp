# Audio

All of the game's sound runs in our own code. The game's copies of the
Xbox 360's audio libraries (XACT for sound banks and cues, XAudio for
voices and mixing, X3DAudio for 3D panning) are translated C++: hand ports
in `itc_recomp/src/xact/`, `src/xaudio/` and `src/car_sounds/`, with the rest
of the library code lifted (`src/lifted/`). XMA-compressed sounds (the music
and the menu sounds) are decoded by our own build of upstream FFmpeg's
`xma2` decoder. Our audio output takes the 5.1 frames XAudio's mixer makes
and plays them through SDL3. No SDK or emulated audio hardware is involved:
there are no XMA contexts or registers and no Audio Worker.

## Where it lives

| Path | What |
|---|---|
| `itc_recomp/src/audio/native_audio.cpp` | The output: our "native audio" thread, the SDL3 streams, and the game's render driver object hooked to them (`sub_824657E0` register, `sub_82465870` submit, `sub_824658C8` destructor) |
| `src/audio/output_mix.*` | The 5.1 frame (six channel runs of host-order floats) to interleaved 5.1 or a stereo fold, with a movie's stereo added to the front channels |
| `src/audio/render_driver.*` | `AudioRenderDriver::Destroy` (`sub_824658C8`) as plain C++ |
| `src/audio/xma_stream.*`, `xma_packets.*` | One XMA sound decoded into a flat buffer and read by position; the packet and frame walk (library `itc_xma`) |
| `src/audio/xma_object.*` | XAudio's XMA object (`XmaObject::*`, `sub_8245C650` to `sub_8245D4D0`) over `xma_stream`, as plain C++ |
| `src/audio/xma_voice.*` | The XMA voice's update (`XmaVoice::Update`, `sub_8246C320`) and its input and output sides (`sub_8246B480`, `sub_8246BB98`) |
| `src/hooks/xma.cpp` | The entries: the XMA object's helpers, the frame walk `sub_8246A5F8` and `XmaVoice::Update` |
| `src/hooks/audio_volume.cpp` | The mixer pass that reads the voice category volumes (`sub_8245B808`), without its two kernel imports |
| `src/xaudio/` | XAudio: voices (`voices.*`), engine and mixer (`engine.*`), factory objects (`objects.*`: codecs, packet queue, matrices, meter), the resampler, the reverb (`reverb_*`), native kernels (`kernels_native.*`), the 360's float rules (`ppc_float.h`) |
| `src/xact/` | XACT: the engine, names, pools and settings (`xact.*`), tracks and events (`tracks.*`), its voice class and waves (`waves.*`, `voices.cpp`) |
| `src/sound_cues/` | The game's sound manager (`AudioManager`, at `[0x826C5C80]`), its sounds, bank pairs, emitters and listener |
| `src/car_sounds/` | The car sounds over XAudio voices and wave bank views, and X3DAudio (`x3daudio.*`) |
| `src/menu_sounds/` | The helpers the screens play sounds and set the sound options through |
| `src/race_sounds/` | The race mode's sound machine: car sounds and the race's music steps |
| `src/hooks/voice.cpp` | Voice chat's engine left out (see below) |
| `itc_recomp/cmake/ffmpeg.cmake`, `tools/ffmpeg_config.sh` | Our FFmpeg build (see [movies.md](movies.md) for the movie decoders in it) |
| `src/threads/` | The kernel imports XAudio's threads, locks, events and semaphores use |

Adapters for each subsystem are in `src/hooks/` (`xaudio.cpp`,
`xaudio_engine.cpp`, `xaudio_objects.cpp`, `xact.cpp`, `xact_tracks.cpp`,
`xact_waves.cpp`, `sound_cues.cpp`, `car_sounds.cpp`, `menu_sounds.cpp`,
`race_sounds.cpp`). The function tables are in `docs/functions/`: `audio.md`
(the render driver, the XMA layer, the category volumes), `xaudio.md`,
`xaudio-engine.md`, `xaudio-objects.md`, `xact.md`, `xact-tracks.md`,
`xact-waves.md`, `sound-cues.md`, `car-sounds.md`, `menu-sounds.md`,
`race-sounds.md`.

## The game's sounds

`DATA/AUDIO` holds one global settings file (`TXR_XACT.xgs`), 19 sound banks
(`.xsb`) and 102 wave banks (`.xwb`, ~69 MB). The wave banks are XACT2-era
(version 39), big-endian.

- **Car engines and effects**: PCM, 16-bit mono 44.1 kHz. Each car has
  `<car>_on` and `<car>_off` banks; `car_se` holds the other effects. The car
  sounds read these banks through their own wave bank views and play them on
  XAudio voices directly, not through XACT cues. Their samples are swapped
  to the host's byte order once when a bank arrives (see "Byte order"
  below).
- **Music**: XMA stereo, the 17 race tracks `bgm_tmp_01` to `bgm_tmp_17` (one
  wave each, with a loop region) and `BGM_SYSTEM`. These are XACT banks the
  sound manager loads; the race's sound machine steps them.
- **Menu sounds**: XMA mono, `SB_SYSTEM_SE`.

All XMA banks are streaming banks. XMA decoding only ever plays the music
and the menu sounds.

## How it works

### The output

`native_audio::Start()` is called from `src/app/main.cpp` and starts one
thread of ours, "native audio" (`threads::StartThread`, with a guest stack
and per-thread block so it can run game code). On Windows it runs at
`THREAD_PRIORITY_HIGHEST`. Without that, a slow CPU let the main and render
threads hold it past its queue, which you heard as crackle.

At boot, the game's XAudio registers its mixer callback (`XAudio::MixerCallback`,
`sub_8245FBE0`) with its render driver object. Our hook on `sub_824657E0`
gives it a client: an SDL3 audio stream on the default playback device, 48
kHz float. The stream is 6 channels unless the device has 2 or fewer, and
then it's stereo. The handle (`0x4954000n`) goes in the driver object's +16.
On Windows, when the default driver (WASAPI) won't open the device, it
retries on SDL's DirectSound driver. Before Windows 7 (Vista, whose WASAPI
refuses SDL's flags) it picks DirectSound before SDL's audio first starts,
unless `SDL_AUDIO_DRIVER` is set: the retry quits SDL's audio, which the
main thread's event pump may be locking, and that crashed on Vista.

Pacing works on credits. Each client starts with `audio_maxqframes` credits
(8, clamped to 4-64). Our thread runs the mixer callback once per credit.
The mixer submits its frame through `sub_82465870`, and we queue it. SDL's
stream callback plays queued frames and gives back one credit per frame
played. When nothing is queued, it plays silence (a "silence fill"). Between
calls our thread waits on a condition variable, so it never polls. A frame
is 256 samples per channel, six channels one after another, floats in the
host's byte order: about 5.3 ms at 48 kHz.

`output_mix` converts each frame. On a 5.1 device the channels pass through
interleaved. The stereo fold adds center and back channels at -3 dB to both
sides, drops the LFE and scales by 1 / (1 + 0.707). The result is clamped to
[-1, 1]. A playing movie's stereo is added to the front channels before the
fold ([movies.md](movies.md)). `audio_mute` writes silence in place of every
frame, the movie's sound included.

### XAudio

XAudio mixes every playing voice on the CPU: resampling, volume, the output
matrices, the reverb, and submix stages. The mixer callback runs on our
thread, and by default (`xaudio_inline_mix`, since 2026-12-19) the whole mix
runs there: the engine is made with no processor threads, so `Mix`
(`sub_8245BF80`) swaps the stage lists and runs the passes (`sub_8245B808`)
itself, the barriers return at once (count 0), and the worker semaphore is
never released. The game's set-up still asks for processors 4 and 5 (mask
48), and their mix buffers are still made; the native audio thread's CPU
number (the per-thread block's byte at +268, which the voices, stages,
effects and mastering pass read) is set to the master's processor, 4, on its
first mix. This saves two threads and the ~560 handoffs a second between
them, which a 2-core CPU paid for (`docs/less-threads.md`, item 2).

With `xaudio_inline_mix = false` the engine makes the 360's processor
threads, `XAudio::MasterThread` (`sub_8245BE08`) and `XAudio::WorkerThread`
(`sub_8245BED0`), through `ExCreateThread`. The mix wakes them with the kernel
event at `0x82954EF8`, waits on `0x82954EE8`, and releases workers through
the semaphore at `0x82954ED4`. Those kernel objects are the game's own, used
through the kernel imports exactly as the original does; our answers are in
`src/threads/events.cpp`. The stage barrier sleeps on a condition variable
until another processor arrives, so it doesn't yield-loop.

`XAudio::WaitForVoice` (`sub_8245AE60`), which a stop or a cancelled start
calls to keep game code off a voice the mixer is working on, sleeps between
checks on a condition variable that `RunStage` notifies when its working
voice changes, instead of the original's loop retaking the locks.

The game's locks are taken as the original takes them, by native and lifted
code alike:

- **The voice lists' spin lock** (`0x82954F10`): the word holds its owner's
  r13. It's taken with a host compare-and-swap that spins 128 times with a
  pause before each yield (`src/threads/spin_locks.cpp`). IRQL is plugged in.
- **XAudio's API lock** (`0x8264D518`) and the mixer's lock (`0x8264D4F8`):
  kernel critical sections. Each is a host lock found by its address, with
  the struct's recursion count kept readable
  (`src/threads/critical_sections.cpp`).

The parts that dominate the mix are native loops: the resampler's kernels
and the matrix's ramped mix (`kernels_native.cpp`) and the reverb core
(`reverb_native_*.cpp`). They are the only versions: the translated kernels,
the translated reverb core and their checks (`check_xaudio_kernels`,
`xaudio_kernels_native`, `reverb_native`, `reverb_core_fast`,
`check_reverb_core`) were removed when the mix buffers went to the host's
byte order (2026-12-19). The kernels keep the translated code's float
operations in its order. The reverb core doesn't match the old one bit for
bit (audio isn't game state). Its frame-at-a-time network, about 70% of its
cost, runs its 26 elements four at a time with SSE (they only read each
other's outputs from the frame before), and every multiply-add is a plain
multiply and add. The whole call runs with flush to zero on (MXCSR's FTZ
and DAZ, FPCR's FZ on ARM). Without it, the echo rings decay into denormals
after a sound stops, and each operation on one costs ~100 cycles: the
network took 2.6 times as long in silence. Measured standalone, a call's
network went from 5.3 µs to 2.5 µs on x86-64-v2 and from 5.1 µs to 3.1 µs
on compat, within 4e-7 of the old output over 5,000 frames of noise.
`xaudio_accumulate_mixes`, on by default, sums a stage's voices before
adding them to the target. That changes the order of the additions. A
stage's sums take both of `XAudioMatrix::Mix`'s adding paths: the ramped
entries, and the "ramp from 1" (no entries, another buffer: each channel
added as it is). A channel's first ramp in the stage sets its sum
(`MatrixMixRampSet`), the others add to it (`MatrixMixRampInto`).

`XAudioMatrix::Mix`'s overwrite path (out = in x the ramp, the target cleared
first) is native too (`kernels_native::MatrixMixRampOver`): it steps the
level a vector at a time as the original's loop does.

The volume meter (`VolumeMeter::Process`, `sub_825A6210`, in `objects.cpp`)
reads its buffer four samples at a time (SSE2 or NEON): four partial sums of
squares, the peaks with `maxps`, the samples past the threshold counted.
It's not bit for bit with the translated loops (the sums' order and the
fold-downs' rounding change). Its results (the meter's +28, +32, +36) are
read only by the meter's slot +12 (`sub_825A5E28`), reached through
`XAudioVoice::GetEffectParameters` (`sub_824613A0`), which isn't seen in
play.

The equal-rate stereo copy (`CopyStereo`, `sub_8247F558`, and its fallback
`CopyStereoScalar`, `sub_82478E60`, in `resampler.cpp`) is native SIMD code
with no translated version: 16-bit stereo input to the planar float output
(left, right 1,024 bytes on), each sample x 2^-15 x its frame's volume. It
takes SSE2 on x86 and NEON on ARM, over host bytes, without MXCSR changes.
It's the kernel for 16-bit stereo voices whose rate is the mixer's (flags
bit 0 set; bit 7 picks the scalar one), probably the decoded XMA music.
The samples match the original's except subnormal ones (the original
flushed them). The vector path keeps the original's volume update (the
frames' steps taken twice); the scalar path's ramp is the vector path's,
so during a ramp its volumes can differ from the original's in the last
bits.

A kernel that can't run (its memory not plain host memory, or a scalar
resampler call whose input reaches past 256 K frames; none seen) leaves its
output silent and logs an error a few times ("couldn't run", "left out").
A resampler kernel of the game's own (the lifted ones for other formats and
channel counts, none seen in play) has its output swapped to the host's
order after it, with a warning.

### Byte order

XAudio's mix buffers hold floats in the host's byte order, and so do the
samples the resampler reads (since 2026-12-19; before, every kernel swapped
on both sides, five SSE2 instructions a vector on compat). Who reads and
writes them:

- **Written by the resampler** (a source voice's buffer, planar, 1,024
  bytes a channel): `kernels_native.cpp`'s four kernels and
  `resampler.cpp`'s stereo copy, from 16-bit host-order input; the PCM
  codec's `ZeroRest` and `XAudioBuffer::Clear` (memsets, order-neutral); a
  lifted kernel's output, swapped after it (`SwapToHost`).
- **The input samples**: the XMA decoder's buffer (`xma_stream.cpp`'s
  `Drain`, host-order 16-bit), and the car sounds' wave banks, swapped once
  as they arrive (`car_sounds::WaveBankToHostOrder`, called by RaceSounds'
  `SetUpCar` before it sets up the views: each 16-bit PCM wave's samples,
  the bank's signature "DNBW" then "WBND" so it's done once a load). Every
  car bank (82 cars' `_on`/`_off` and `car_se`) is 16-bit mono PCM; the XACT
  banks are all XMA, so no PCM reaches XAudio any other way.
- **Mixed by the matrices** (`XAudioMatrix::Mix`, `objects.cpp`): the ramps
  (`MatrixMixRampFrom`, `MatrixMixRamp`), the overwrite
  (`MatrixMixRampOver`), `xaudio_accumulate_mixes`' sums (`MatrixMixRampSet`,
  `MatrixMixRampInto`, `AddSum`), the copies and clears (`XMemCpy`,
  `XMemSet`, order-neutral).
- **The reverb** (`Reverb::Process`, `reverb_native_core.cpp`): the two
  input channels swapped into big-endian copies (2 KB a call) for the
  early chains and the tail, because the core's state and its stack frame
  stay big-endian; the four outputs written host order by the tail
  (`StoreHost`: the lanes reversed, no swap).
- **The meter** (`MeterProcess`): read four samples at a time.
- **The master's frame**: `AudioRenderDriver::Submit` (`sub_82465870`,
  `native_audio.cpp`) copies it; `output_mix.cpp` reads it.
- **The XMA voice's update** (`XmaVoice::Update`, `xma_voice.cpp`): only
  clears the rest of a stream's output (order-neutral); the resampler fills
  it.
- **Lifted code**: the effects of classes 5 and 6 and the other resampler
  kernels (lifted, not seen in play) would read or write big-endian.

The mixer pass that reads the category volumes (`sub_8245B808`) treats
`XAudioGetVoiceCategoryVolumeChangeMask` as always 0, the answer the SDK gave
too. So `XAudioGetVoiceCategoryVolume` is never asked. The game's own music
and effects volumes are XACT categories set by the menu sounds' helpers.

### XMA

XAudio's XMA codec reaches its XMA object only through the `XmaObject::*`
helpers, and `src/audio/xma_object.cpp` replaces all of them (their entries
in `src/hooks/xma.cpp`). The object is an opaque handle. Each stream decodes its sound with FFmpeg's `xma2` decoder
(fed whole 2 KB packets) into one flat buffer of 16-bit samples in the
host's byte order in game memory, which the voice's resampler kernels read.
FFmpeg's planar floats are converted 8 frames at a time (`ToSamples`:
clamped, x 32767, rounded to nearest, packed and interleaved). A sound's start (`SetInputBuffer`,
on the audio thread through the voice's input side) decodes only about 80 ms
(at least the voice's ring), so starting the music doesn't hold up the mixer
on a slow CPU; each `Unlock` (once a voice update) then decodes at most 20 ms
more, building up to about one second ahead of the read position
(`DecodeAhead` with a budget). The reads (`sub_8245CB38`, `sub_8245CD68`,
`sub_8245CBB0`) first decode at once whatever of the ring isn't decoded yet,
so "ready" never comes up short while decoding catches up. A start that
takes 2 ms or more is logged at info ("xma: start decoded ..."). "Ready" is
capped at the size of the output ring the voice asked for, so the voice
never sees more than it would on the 360. Loops are jumps of the read
position. Loop points come from the game's loop data, which gives bit
offsets and subframe counts, and are turned into sample positions by the
same frame walk the game uses (`xma_packets.h`, `sub_8246A5F8`). The
decoder drops the first 64 samples of the timeline. Lock and the hardware
wait have nothing to wait for and answer at once. The reads of the XMA
registers at boot answer "no hardware".

The voice's update (`XmaVoice::Update`, `sub_8246C320`, `xma_voice.cpp`),
once a mix frame for each playing XMA voice, is plain C++ translated from the
original, with its two sides (`sub_8246B480` hands new packets to the XMA
object and completes played ones, `sub_8246BB98` sets the end loop of sample
regions). It calls the XMA object's functions directly, without their
entries, and leaves out the calls that do nothing on PC (Lock and the
hardware wait). It takes the codec's own spin lock (+268) and the voice
lists' lock inline as the original does (`xaudio::SpinTakeAt`), releases
both around each packet-done call, and runs the codec's vtable slots
(SetFlags, CompletePacket) as XAudio's plain C++ when they hold the game's
own functions. It reads the decoded samples through the resampler
(`ResamplerProcess`) into the mix buffer, and clears what's left of a
stream's output. Unlock (the decoding ahead) runs only when a stream's
samples left are at or under the codec's mark for it (+254), as in the
original.

FFmpeg is the submodule `itc_recomp/thirdparty/FFmpeg`, built by
`cmake/ffmpeg.cmake` from the configure output that `tools/ffmpeg_config.sh`
keeps in `thirdparty/ffmpeg-config/<platform>/` (configure never runs in the
build). The libraries are `itc_avutil`, `itc_avcodec` and `itc_avformat`.
Only the `xma2`, `wmv3` and `wmav2` decoders and the `asf` demuxer are built.
Run `ffmpeg_config.sh` again after moving the submodule to another release.

### XACT, the sound manager and the game's sounds

XACT is translated as the game's own code, not replaced by a host library:
no host library reads these XACT2-era big-endian banks. The engine, the cues,
the global settings and variables, tracks and events, waves and XACT's voice
class are hand ports where they were made native (`src/xact/`), and lifted
code elsewhere. XACT's waves call XAudio's entry points through their plain
C++ (`xaudio::FrameBelow`). XACT's engine work runs from
`AudioManager::Update` (`AudioEngine::DoWork`, `sub_8259D1A8`).

Above XACT sits the game's sound manager (`AudioManager`, `[0x826C5C80]`, in
`src/sound_cues/`). It loads bank pairs, plays cues, keeps the listener and
emitters, frees released banks and removes stopped sounds each update.
Three users sit on top of it:

- **Menu sounds** (`src/menu_sounds/`): `PlayCue2D` and the category volume
  setters, reached through the manager's slots.
- **Race sounds** (`src/race_sounds/`): a state machine of the race mode (race
  mode + 138284) that runs the car sounds and steps the race's music.
- **Car sounds** (`src/car_sounds/`): per car, engine, tire and other parts
  on XAudio voices, positioned by X3DAudio (`x3daudio.cpp`, translated with
  the 360's float roundings).

### Voice chat

The voice engine (XHV) is never made. The network manager's voice set-up
(`sub_8214F6E8`, `src/hooks/voice.cpp`) stores what the original stores
around it and leaves the engine pointer at 0. Nothing in play reads it,
and no voice thread exists. Voice chat is an Xbox feature, mapped and not
ported.

## Flags and settings

Defaults verified against the `ITC_FLAG_*` definitions. Any flag can be
set as a top-level key in `itc.toml`.

| Flag | Default | What |
|---|---|---|
| `audio_mute` | false | Silence on output (game and movies). Test build folders set it in their own `itc.toml`; the shipped one doesn't have it |
| `audio_maxqframes` | 8 | Frames queued ahead per client (4-64): lower is less latency, more risk of silence fills |
| `apply_saved_volumes` | false | Sets the saved music and effects volumes as soon as a save loads (`src/save_screen/pages_load.cpp`). Off keeps the game's own behavior: full volume until the options screen opens. In the shipped `itc.toml` |
| `native_audio` | true | Kept for old command lines; false is ignored with a warning |
| `native_render_driver` | true | The render driver's destructor as plain C++ (false: the lifted original) |
| `xaudio_inline_mix` | true | XAudio mixes on the native audio thread, with no master or worker thread (false: the 360's two processor threads) |
| `xaudio_accumulate_mixes` | true | Per-stage sums in the mixing threads (faster on the compat build; not bit for bit) |
| `native_xact`, `native_xact_tracks`, `native_xact_waves`, `native_sound_cues`, `native_car_sounds`, `native_menu_sounds`, `native_race_sounds` | true | The hand ports of each subsystem. Not read since the rewiring (the dispatch table stores the flag but never checks it), so false changes nothing |

Diagnostics (all off by default):

| Flag | What |
|---|---|
| `log_xma` | Each XMA sound's start (data, size, channels, rate, samples, buffer, and the start's decode time), loop data and jumps, end and reset |
| `log_xaudio_waits` | The voice lock's takes and yields and the barrier's waits, every 5 s |

## Testing and debugging

- With `--log_level=info`, the output logs its endpoint (device name,
  channels, rate, channels submitted), each client registered, and every 10
  s each client's frames played, silence fills and frames queued. A healthy
  run plays 1,875 frames in 10 s (48,000 / 256 a second) with 0 silence
  fills in a race. Silence fills are heard as gaps or crackle. The game
  registers one client at boot and keeps it.
- An attract race (`itc_recomp/tools/attract_race.sh`) exercises the
  music, car sounds and XACT. Whether it sounds right has to be heard: the
  user listens.
- `itc_xma_check` (`itc_recomp/tests/xma_check.cpp`, not built by default)
  decodes one wave of a bank with our FFmpeg and writes a 16-bit WAV:

  ```sh
  cmake --build itc_recomp/out/build/linux-amd64-release --target itc_xma_check
  itc_recomp/out/build/linux-amd64-release/itc_xma_check \
    "itc/Import Tuner Challenge (USA)/DATA/AUDIO/bgm_tmp_01.xwb" 0 out.wav
  ```

- Changes to the mix kernels or the reverb: there's no translated
  reference to check against any more. Compare a changed kernel or stage
  with the old one in a standalone program, within float rounding, check
  a run's output levels (a temporary log of each channel's RMS and peak in
  `Submit` showed 0.002 to 0.2 RMS and peaks under 0.5 in an attract race
  on 2026-12-19: not silent, not full-scale noise), and have the user
  listen.
- Performance work on XAudio's threads is profiled per function. They show
  up most on the compat build under Wine ([performance.md](performance.md),
  [windows.md](windows.md)).

## What's left and known limits

- The output always opens SDL's default playback device. It's 5.1 or a
  stereo fold, nothing else (no 7.1, no device pick in the settings).
- XAudio's and XACT's kernel objects and critical sections are still the
  game's own structs, served by our kernel import answers. They aren't
  host objects held directly by the code that uses them.
- Much of XACT and XAudio is lifted code, not hand ports (the engine's
  set-up, for one). It works, but reads as translated PowerPC.
- The game's own bug with saved volumes after a boot is kept by default
  (`apply_saved_volumes`, [known-issues.md](known-issues.md)).
- Settings that matter to players: [settings.md](settings.md).

History: how the output replaced the SDK's driver, the measurements of its
Audio Worker, and the XMA plan are in `docs/archived_docs/native-audio.md`
(and B2 in `docs/archived_docs/rexglue-removal.md`).
