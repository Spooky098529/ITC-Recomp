# Performance

What shapes the code for speed now, and how to measure it. Every build is
compiled for a fixed CPU baseline (x86-64-v2, the compat build's SSE3
baseline, or ARMv8-A NEON) with ThinLTO in the release presets. Hot code
has SIMD paths for all three, and the hot paths read the game's objects in
host byte order, swapping only when the game's files are loaded. The
course's draws are always merged into far fewer draws. On fast PCs the game
is bound by the render thread and the main thread's logic. On the low-end
test PC it's CPU-bound, with every core busy. Judge speed on this PC, with
uncapped runs or, for small changes, with profiles.

## Where it lives

- `itc_recomp/CMakePresets.json`, `itc_recomp/CMakeLists.txt`,
  `itc_recomp/cmake/windows-cross.cmake`: CPU baselines and LTO.
- `src/base/simd_compat.h` (force-included in the compat build),
  `src/base/neon_sse.h` (SSE operations NEON lacks).
- `src/guest.h`: `SwapVector`, `SwapWords`, `LoadWords`, `StoreWords`.
- `src/native/textures.cpp`: `SwapEndian`, `SwapEndianCopy`,
  `Expand4444To8888`.
- `src/scenery_lists/model_draws.cpp`: `ShapeVisible`, the per-shape
  visibility test.
- `src/draws/cars/cars.cpp`: the skinned cars' vertex conversion.
- `src/base/int_hash.h`: `base::IntHash`, `base::MixBits`.
- `src/threads/spin_locks.cpp`, `src/xaudio/engine.cpp`: XAudio's waits.
- `itc_recomp/tools/profile_render_thread.sh`, `profile_race.sh`,
  `profile_compat.sh`, `samples_report.py`: profiling.

## Builds and compiler settings

| Build | Preset | CPU flags | Notes |
| --- | --- | --- | --- |
| Linux x86-64 | `linux-amd64-release` | `-march=x86-64-v2` | SSE4.2, `pshufb`; no AVX, no F16C |
| Windows | `win-amd64-cross-release` | `-march=x86-64-v2` | the same baseline |
| Windows compat | `win-amd64-cross-release-compat` (`ITC_COMPAT_CPU`) | `-march=x86-64 -msse3` | no SSSE3, SSE4.1 or POPCNT |
| Linux ARM64 | `linux-arm64-release`, `linux-arm64-cross-release` | `-march=armv8-a` | NEON |

- **No `-march=native`**, ever: the builds ship to other machines.
- **ThinLTO.** The release presets turn on `ITC_LTO` (Linux, needs `lld`)
  or `ITC_WIN_LTO` (Windows, `lld-link`). `-DITC_LTO=OFF` turns it off for
  quicker local links. It was measured once (2026-10-14, long before the
  current code): two alternating uncapped attract races each, 236 and 237
  fps mean without, 246 and 239 with. It was kept.
- **`-ffp-contract=off`** where the CPU has FMA (ARM), so `a * b + c` rounds
  twice as on x86-64-v2 and the game's float results match across builds.
  Some files build with `-ffp-model=strict` (see `CMakeLists.txt`).
- Release zips are stripped (`strip --strip-all`). Stripping doesn't change
  speed (measured 2026-10-16).

## SIMD: one path per build

Every SIMD change must serve all three targets:

- **Main x86 (x86-64-v2):** SSE4.1 and `pshufb`.
- **Compat:** SSE2 and SSE3 only. SSE4.1 operations go through simde with
  `base/simd_compat.h`, where simde's fallback would round differently.
  **Avoid `simde_mm_shuffle_epi8` on compat**: its fallback is a scalar
  loop. Byte swaps use SSE2 shifts and shuffles there.
- **ARM64:** NEON, with `base/neon_sse.h` for SSE operations NEON lacks.

The convention: raw intrinsics behind `#if defined(__SSSE3__)` /
`#elif defined(__SSE2__)` / `#elif defined(__aarch64__)`, with a scalar
loop for the tail. `guest.h`'s `SwapVector` and `SwapWords` and
`native/textures.cpp`'s `SwapEndian` are the models to copy. Code written
with simde keeps an `ITC_COMPAT_CPU && !__SSE4_1__` (or `!__SSE4_1__`)
branch where simde's fallback rounds differently.

**Rounding rule.** Rendering-only math may change rounding. Game-state math
(the physics, the accessories' swing, anything the state digest or a replay
sees) must stay bit for bit. The accessories' swing is deliberately not
vectorized.

What's SIMD now:

- `guest::LoadWords` and `StoreWords` swap through `SwapWords` and
  `SwapStoreU32s`.
- Texture loads: `SwapEndianCopy` swaps while copying, so untiled rows go
  straight from physical memory into staging. `Expand4444To8888` converts
  4_4_4_4 textures 8 texels at a time. Never swap in place in staging: it's
  mapped GPU memory, often write-combined, and slow to read back.
- The skinned cars' conversion: halves by bit arithmetic, attributes a
  column at a time, the skinned layout cached.
- `ShapeVisible`: simde `dp_ps` on x86-64-v2, a transposed path on compat
  and ARM that matches `dpps` bit for bit (a NaN's payload can differ).
- The UI quads' vertex reads.
- XAudio's equal-rate stereo copy (`resampler.cpp`'s `CopyStereo` and
  `CopyStereoScalar`): 8 frames a pass, SSE2 shifts (main and compat) or
  `vld2q_s16` (ARM) to split the host-order samples, plain stores. Audio,
  so not held to bit for bit; not yet checked with a standalone program.
- XAudio's volume meter (`objects.cpp`'s `MeterChannel` and
  `MeterFoldDowns`, for `VolumeMeter::Process`): raw SSE2 or NEON over the
  host-order mix buffers, four scalar lanes elsewhere. Not bit for bit
  (four partial sums); checked against the old loops with a standalone
  program on the main and compat paths (sums of squares within 1e-6
  relative, peaks and counts the same), the ARM path compile-checked.
- `XAudioMatrix::Mix`'s overwrite (`kernels_native::MatrixMixRampOver`) and
  a stage sum's first ramp (`MatrixMixRampSet`), through the simde helpers
  of `kernels_native.cpp`. The overwrite keeps the translated loop's steps
  in the same order.
- The XMA decoder's output (`xma_stream.cpp`'s `ToSamples`): FFmpeg's
  planar floats to host-order 16-bit samples 8 frames at a time through
  simde (clamp, x 32767, `cvtps2dq`, `packssdw`, interleaved for stereo),
  the same values as the scalar loop's `cvtss2si`.
- The car sounds' wave banks (`car_sounds.cpp`'s `WaveBankToHostOrder`):
  each 16-bit PCM sample swapped once when a bank arrives (SSE2 shifts or
  NEON's `vrev16`).
- `NormalizeVectors`, the car scene draw's vector loads, the shadows'
  matrix product, and xxHash (`base::Hash64`, which picks SSE2 or NEON
  itself).
- The reverb's network (`reverb_native_network.cpp`): its 26 elements four
  at a time in groups of the same shape, with the rings' taps and writes as
  scalar gathers and scatters swapped four at a time (`simd::SwapWords`),
  and the whole reverb call under flush to zero ([audio.md](audio.md)). Not
  bit for bit, unlike the rest of this list (audio isn't game state): it
  was checked against the old network within float rounding, and timed
  there.

Except where a bullet says otherwise (the audio ones), these changes were
checked bit for bit against the old code with standalone programs, on the
compat and x86-64-v2 paths. **The ARM paths
were only compile-checked** and still need a run on ARM hardware.

## Byte order: swap once, at load

Byte swaps are cheap on the main build (`pshufb`), but not on compat. The
rule is **no byte swapping outside loads from the game's files** (and the
saves' reads and writes) on hot paths. The code that runs every frame in a
race reads and writes the game's objects as host-order C++ structs. Swaps
happen once, where data is loaded from the game's files. Some 360-order
data is still read with swaps on warm paths, such as the light files and
the camera path files. The schema's storage kinds and what's left of E5
are in [memory.md](memory.md).

XAudio's mix buffers follow it since 2026-12-19: every voice, submix and
master buffer, the 5.1 frame handed to the output, and the reverb's input
and output channels hold floats in the host's byte order, and the samples
the resampler reads are host order too (the XMA decoder writes them so,
and the car sounds' 16-bit PCM wave banks are swapped once as they arrive).
Before, each kernel swapped on both sides (five SSE2 instructions a vector
on compat). What still swaps: the reverb core's own state and its stack
frame stay big-endian (its inputs are swapped once into big-endian copies,
2 KB a call), and a lifted resampler kernel's output (none run in play).
Details in [audio.md](audio.md), "Byte order".

When adding code on a hot path, don't read the game's file data with
per-access swaps. Convert it at load, or keep a host copy.

## Draws

The course's main passes are drawn as merged objects: a section's pieces
grouped and drawn together with the game's textures in arrays by class.
The light trails are drawn as one draw per list of sprites. There's no
setting for it ([draws.md](draws.md)). The cars are still one draw per
material, and merging them saved only ~45-60 draws a frame when it was
tried. Draw counts from before the shader rework aren't valid now.

## Windows and weak CPUs

The low-end test PC (a small cache, a Fermi GPU on D3D11) is
CPU-bound in races. Notes that still hold
([windows.md](windows.md) has more):

- With no free core, each yield is a context switch. XAudio's spin locks
  spin with `pause` before they yield, and its barrier sleeps on a
  condition variable (`--log_xaudio_waits` counts the waits).
- MSVC's `unordered_map` picks buckets from the hash's low bits, so keys
  aligned to 256 bytes pile into a few buckets. Hash integers and pointers
  with `base::IntHash` / `base::MixBits`, not `std::hash` or
  `h ^ (h >> n)`. libstdc++'s prime bucket counts hide this on Linux.
- `thread_local` costs several dependent loads on Windows. Keep it off hot
  paths.
- D3D11's settings for weak CPUs, all on by default: `--d3d11_submit_thread`,
  `--d3d11_sized_constant_blocks`, `--d3d11_wait_without_flush`
  ([d3d11-backend.md](d3d11-backend.md)).
- XPR textures are preloaded at most `--xpr_preload_kb_per_frame` (default
  1024) a frame, to spread texture streaming ([textures.md](textures.md)).
- Single-digit-percent wins that help every build go in ungated. Gate only
  what costs modern CPUs (with `ITC_COMPAT_CPU`).

## How to measure

- **Frame rates uncapped and alternating.** This PC holds the 144 cap, so
  compare with `--delta_time=true --max_fps=0` (without `delta_time` the game
  sets `max_fps` to 30): `itc_recomp/tools/attract_race.sh 20
  --delta_time=true --max_fps=0`, the mean `fps` over the race's seconds 3 to 18, alternating
  builds. Runs vary by about ±1.5%.
- **Profiles for small changes.** For anything under a few percent, use
  `itc_recomp/tools/profile_render_thread.sh <dir holding itc> <name>
  ['symbol regex']`: the render thread's million cycles a frame and each
  matching symbol's share, two or three runs per build, alternating.
  `ITC_THREAD=main` profiles the game logic. On a busy PC instructions are
  steadier than cycles.
- `perf` call graphs aren't available here. `perf record -j any_call,u`
  works for finding callers. Samples skid, so confirm hot spots with
  `rdtsc` timing.
- **In-game logs:** `--log_frame_times` (where frame time goes),
  `--log_thread_cpu` (each thread's CPU), `--log_render_phases` (cycles a
  frame by phase), `--log_gpu_frame_time`, `--log_frame_costs`,
  `--log_slow_frames` ([testing.md](testing.md)).
- **Windows:** `--profile_samples=<file>` (with `--profile_samples_rate`,
  default 1000) writes samples that `itc_recomp/tools/samples_report.py`
  reads. `itc_recomp/tools/profile_compat.sh` runs `perf` on
  `itc-compat.exe` under Wine ([windows.md](windows.md)).
- **ARM:** `itc_recomp/tools/profile_race.sh` profiles without `perf`
  ([arm-port.md](arm-port.md)).
- A run pinned to one CPU (`taskset -c 0`) varies by ~15% between runs. Use
  it only when the user agrees.
- Check that a speed change didn't change the game: the attract race's
  state digest and a frame dump against the build before
  ([testing.md](testing.md)).

## What's left

- The SIMD survey's other steps: what's left of the guest-side copies
  nothing reads in `scenery_lists/batches.cpp` (such as `WriteLayerWords`),
  the draw packet's memory traffic (each draw's fixed `textures` array,
  `Packet::Clear()` freeing every list), the upload
  copies (up to four copies of each upload's bytes), and the cars' per-list
  hashing. Profile first to order them.
- The ARM SIMD paths need running on ARM hardware.
- Menus run at 30 fps ([known-issues.md](known-issues.md)).

History: `docs/archived_docs/simd-improvements.md`,
`docs/archived_docs/hot-path-host-order.md`,
`docs/archived_docs/more-native.md`, `docs/archived_docs/native-renderer.md`
(the render thread investigation).
