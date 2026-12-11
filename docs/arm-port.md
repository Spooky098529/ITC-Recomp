# ARM Linux builds

Status: plan, not started (written 2026-12-11 on `arm`). Nothing here has
been built or run on ARM yet.

The goal is a `linux-arm64` build beside `linux-amd64`. It would be released
as experimental, for ARM machines with a capable Vulkan driver: Apple Silicon
under Asahi Linux, and Snapdragon X laptops.

## Summary

ARM Linux builds are feasible. Most of the work is porting the build, plus
one real unknown: testing on real hardware.

- **SIMD.** Most of the vector code, the lifted code included, already
  goes through simde (`itc_recomp/thirdparty/simde`). simde provides x86's
  SSE/AVX intrinsics under their usual names and builds them on NEON, so
  that code compiles for ARM unchanged. About ten files use raw x86
  intrinsics; they get raw NEON beside them under an `#ifdef` (step 1).
- **Memory.** All the game's memory is host memory reached through
  `guest.h`, with no fixed-address mappings (E5, steps 9 and 10). The
  guest's 4 KB pages are bookkeeping only. The host page size is read with
  `sysconf` (`src/base/os_memory.cpp`).
- **Atomics.** The game's atomic read-modify-write sequences
  (`lwarx`/`stwcx`) are lifted as `__sync_bool_compare_and_swap`, which is
  a full barrier on ARM too.
- **Memory ordering.** The 360's CPU was weakly ordered, like ARM, so the
  game's own code already expects reordering. The recompiler dropped its
  few barriers (step 2).
- **Presets.** `CMakePresets.json` already has `linux-arm64-*` presets
  (`-march=armv8-a`), left over from the SDK.
- **Libraries.** SDL, the Vulkan headers, xxHash and simde are portable.
  FFmpeg needs a new config (step 3).

## Step 1: raw x86 intrinsics get NEON beside them

Files that use raw x86 intrinsics (not simde) keep their x86 code and get an
`#if defined(__aarch64__)` branch with raw NEON. That's the user's call:
hand-written NEON can do just what each use needs. simde instead builds
x86's exact results, which costs several instructions for some operations
(`movemask`, `pshufb`'s zeroing rule, `dpps`, `blendv`, min/max NaN rules).

| File | x86 intrinsics | NEON |
|---|---|---|
| `src/guest.h` | byte swaps (`_mm_shuffle_epi8`, the SSE2 shift path), an all-equal check (`cmpeq` + `movemask == 0xFFFF`) | `vrev16q_u8`/`vrev32q_u8`; `vceqq_u8` + `vminvq_u8` |
| `src/native/textures.cpp` | the same byte swaps; a key compare (`movemask == 0xFFFF`) | the same |
| `src/native/passes.cpp` | 64-byte all-equal scans | `vceqq_u8`, `vandq_u8`, `vminvq_u8` |
| `src/interpolation/blend_state.cpp` | `SameMatrix` (`cmpeq_ps`, `movemask_ps == 0xF`), the bit compare (`movemask_epi8 == 0xFFFF`), and at ~line 3386 a per-lane mask (`movemask_ps(cmpneq_ps)`) | `vceqq_f32` + `vminvq_u32`; for the per-lane mask, a small helper building the 4-bit mask (the bit positions are used, not only "all equal") |
| `src/hooks/render_queue.cpp` | 16-byte moves (`loadu_pd`, `loadh_pd`, `storeu_pd`, `set_epi64x`) | `vld1q`/`vst1q` or `memcpy` |
| `src/c_runtime/math.cpp`, `src/c_runtime/core.cpp`, `src/graphics/device_state.cpp`, `src/action_mappers/action_mappers.cpp` | `_mm_cvtsd_si64`, `_mm_cvttsd_si32/64`, `_mm_sqrt_sd` | `vrndxd_f64` then `vcvtd_s64_f64` (rounds by the current mode, as `cvtsd` does), `vcvtd_s64_f64` (truncating), `vsqrtq_f64` or `std::sqrt` |
| `src/base/float_mode.h`, `src/native/draw_registers.cpp` | MXCSR (`_mm_getcsr`/`_mm_setcsr`) | FPCR (`__builtin_aarch64_get_fpcr`/`_set_fpcr`), see below |
| `src/base/fma.cpp` | `cpuid` for FMA, `_mm_fmadd_sd` | none needed: ARMv8 always has fused multiply-add (`vfmad_f64`/`std::fma`) |
| `src/threads/spin_locks.cpp`, `src/xaudio/engine.cpp` | `_mm_pause` (already under `__x86_64__`, nothing on other CPUs) | `__yield()` |
| `src/debug/render_phases.h` | `__rdtsc` | `cntvct_el0` (a fixed-rate counter, not cycles; the diagnostic reads it as ticks) |
| `src/xaudio/ppc_float.h`, `src/xaudio/objects.cpp` | `asm volatile("" : "+x"(v))` (the `x` constraint is an SSE register) | `"+w"` |

The conversions keep their current results: every call site already checks
for NaN and out-of-range values before converting. Inside that range ARM's
conversions give the same values as x86's. `cvtsd_si64` rounds by the
current mode (MXCSR). ARM's `fcvtns` always rounds to nearest, so the ARM
path rounds first by FPCR's mode (`frintx`, `vrndxd_f64`) and then converts.

### The float mode

`base::FloatMode` keeps the 360's float mode in MXCSR. On ARM it's FPCR,
with other bits:

| | MXCSR | FPCR |
|---|---|---|
| Flush-to-zero | bits 15 (FTZ) and 6 (DAZ) | bit 24 (FZ; flushes inputs and outputs, as FTZ + DAZ) |
| Rounding | bits 13-14: 0 nearest, 1 down, 2 up, 3 toward zero | bits 22-23: 0 nearest, 1 up, 2 down, 3 toward zero |
| Thread start | 0x1F80 | 0 |

`RoundMaskVal`, `FlushMask` and the tables in `Rounding()`/`SetRounding()`
need ARM values. `t_rounds_to_nearest` and the callers stay as they are.
NEON honors FPCR.FZ, so the lifted vector code flushes as it does on x86.

## Step 2: the dropped barriers

The recompiler left the original's `sync` and `eieio` as comments with no
code. That's harmless on x86, which keeps stores in order, but not
necessarily on ARM. There are 20 sites in 16 functions:

| Function | Barriers | Area |
|---|---|---|
| `sub_8229DA10` | eieio | video output (`src/graphics/video_output.h`) |
| `sub_8229DFF8` | eieio ×2 | graphics library |
| `sub_8229E3F0` | eieio, sync ×2 | command buffer (`src/hooks/command_buffer.cpp`) |
| `sub_822A08A0` | eieio | predicated tiling (`src/graphics/predicated_tiling.h`) |
| `sub_822A6630` | sync | graphics resources (`src/graphics/resources.cpp`) |
| `sub_822AC470` | sync | command buffer (`src/graphics/command_buffer.cpp`) |
| `sub_822AC5A0` | eieio | graphics library |
| `sub_822ACB48` | eieio ×2 | graphics library |
| `sub_822AEBF0` | sync | command buffer (`src/lifted/batch_014.cpp`) |
| `sub_822B6070` | sync | graphics library (`src/lifted/batch_000.cpp`) |
| `sub_822B7540` | sync | graphics library |
| `sub_8245D138`, `sub_8245D208`, `sub_8245D288`, `sub_8245D4D0` | eieio ×1-2 | audio and the clock (`src/schema/audio.h`, `src/hooks/clock.cpp`) |

Most of these are in the graphics library, probably around writes the GPU
read (registers, packets), which are Dropped now. Read each one: where the
code still orders data another thread reads, put in a real fence
(`std::atomic_thread_fence`). Elsewhere, note why none is needed.

Our own threads (main, render, audio) share data through `std::atomic`,
which is correct on ARM as long as the memory orders are right. Code that
only works because x86 keeps stores in order would show up as rare bugs on
ARM: look for plain or `volatile` flags handed between threads.

## Step 3: FFmpeg, CMake, CI

- **FFmpeg.** `cmake/ffmpeg.cmake` only knows `linux-x86_64` and
  `windows-x86_64`. Generate `thirdparty/ffmpeg-config/linux-aarch64/`
  with `tools/ffmpeg_config.sh` (configure run for aarch64, the same
  decoders) and pick it by `CMAKE_SYSTEM_PROCESSOR`.
- **CMake.** Check that nothing else assumes x86 (the PCH, the `itc_simde`
  options, the launcher's Qt and SDL).
- **CI.** Add an arm64 job to `build-linux.yml` on GitHub's arm64 runners
  (`ubuntu-24.04-arm`, free for public repos), building `linux-arm64-release`
  with ThinLTO. Name the zip `itc-<version>-linux-arm64` and add it to the
  release like the other two.
- **Cross-compiling here.** clang with an aarch64 sysroot works as for
  Windows, but the native runner is simpler and avoids sysroots for Qt
  and Vulkan.

## Step 4: running it

The user has an AYN Thor (Snapdragon 8 Gen 2, Adreno 740), an Android
handheld. In order:

1. **CI smoke test.** On the arm64 runner, run an attract race on
   lavapipe (Mesa's software Vulkan driver) under `timeout`, and check the
   log for the race start and no errors. This shows the game runs, not
   how fast.
2. **The tick replay.** It runs headless, so it can run on the runner too.
   Its digests come from x86 baselines and may differ in the last bit
   (host libm, NaN bit patterns), so compare an ARM run with another ARM
   run, and with the x86 baseline only to see how far apart they are.
3. **The Thor, under DroidDeck** (the user's choice). DroidDeck is an
   Android app with a Linux runtime, and it uses Mesa's Turnip driver, the
   same one ROCKNIX and Snapdragon X laptops use. The `linux-arm64` zip runs
   there unchanged. It needs Android's "child-process limit" turned off in
   Developer Options, or wireless ADB if the setting isn't there (the game
   starts several threads). Passing there should carry over to ROCKNIX and
   the like. What can still differ is the distro's userspace: Qt 6 for
   `itcconfig` (the game itself needs only SDL and Vulkan; `itc.toml` can
   be edited by hand) and the glibc version (built on Ubuntu 22.04, as the
   x86 zip is).
4. **Players.** An experimental zip for players on ROCKNIX, Asahi or
   Snapdragon X laptops.

## Hardware

The renderer needs Vulkan 1.3 with dynamic rendering
(`src/gpu/vulkan/backend.cpp`) and BC1/2/3/5 textures, with no fallback
(`src/gpu/vulkan/types.h`).

| Hardware | Driver | Expected |
|---|---|---|
| Apple Silicon (Asahi Linux) | Honeykrisp | should work; 16 KB pages (see below) |
| Snapdragon X | Turnip | should work (Adreno has BC) |
| NVIDIA Jetson, DGX Spark | NVIDIA | should work |
| Mali boards and handhelds | PanVK | fails: no BC textures (a software BC decoder would be its own step) |
| Raspberry Pi 5 | V3DV | probably fails (BC), and too slow anyway |

**16 KB pages (Asahi).** `memory/heap.cpp`'s resident-memory report only
runs at 4 KB pages (it already checks). Check that every `madvise` and
allocation size is rounded to the host's page size, and that the bundled
libraries run at 16 KB.

## Speed

Unknown until it runs on real hardware. simde's exact emulation is the
likely cost in the lifted code. Its `SIMDE_FAST_*` options would skip that
emulation, but the results could then differ from x86's, which breaks the
no-behavior-change rule: leave them off. Profile on ARM, then hand-port the
hot spots to NEON, as in step 1.

## Later: Android

An Android build is the user's goal after this one. This port is about half
of it: steps 1 and 2 carry over unchanged (Android on the Thor is arm64,
with the same CPU, NEON, FPCR and memory ordering), and the aarch64 FFmpeg
config only needs a rebuild with the NDK. What Android adds:

- **Toolchain and C library.** The NDK's clang, and bionic in place of
  glibc. Our POSIX calls (`mmap`, `madvise`, `sysconf`, threads) are there;
  a few may need small changes.
- **Packaging.** An APK built with Gradle around SDL3's Android activity.
  SDL gives the window, input and audio (AAudio).
- **Vulkan.** Android's own loader, over Turnip or Qualcomm's driver. The
  Thor's Adreno 740 has Vulkan 1.3 and BC textures.
- **Game data.** Android's storage rules: the player picks the game's
  folder (the storage access framework), or the data is copied into the
  app's own folder.
- **Settings.** The Qt launcher (`itcconfig`) doesn't fit: an Android
  settings screen, or `itc.toml` and an in-game menu, in its place.
