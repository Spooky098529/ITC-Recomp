# ARM Linux builds

Status (2026-12-12, on `arm`, now in `main`): it runs on ARM. The ARM build compiles and
links on this PC (`linux-arm64-cross-release`, "Building here" below) and
plays on an ARM Android handheld under DroidDeck: menus, the garage and races,
then interpolated at the screen's 60 Hz (~55-60 fps in races, down to ~50 in the
busiest stretches; speed not looked at yet, by the user's call). A load
race that left the game on a black screen there is fixed for every build
("The load race" below; no hang since). The x86 build is unchanged (the tick
replay's game state matches the build before, by state digest). CI: its own
workflow (`.github/workflows/build-linux-arm64.yml`, 2026-12-12, step 3's
"CI" below). Since then frame interpolation was removed (the shader
rework's step 5, 2026-12-18): races run at 30 ticks a second, smoother only
with `--delta_time`; and NEON SIMD landed (`docs/archived_docs/simd-improvements.md`,
2026-12-19). Left: step 2's audit (the barriers) and the speed.

## Building here

```sh
itc_recomp/tools/aarch64_sysroot.sh   # once: Docker, ~480 MB in itc_recomp/out/aarch64-sysroot
cd itc_recomp
cmake --preset linux-arm64-cross-release
cmake --build out/build/linux-arm64-cross-release -j$(nproc)
```

The sysroot is Ubuntu 22.04's arm64 packages (glibc 2.35, libstdc++ 13 from
the toolchain PPA, the CI's libraries, Qt 6.2 with its x86 tools), the same
as the x86 zip needs. `cmake/linux-arm64-cross.cmake` builds with clang and
lld against it.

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

Done (2026-12-11). As planned, with these findings:

- **Shared helpers.** `base/convert.h` (the conversions and `sqrtsd`, x86's
  answers for NaN and out-of-range values on both CPUs, since a guard like
  `x > double(INT64_MAX)` lets 2^63 through, where x86 gives the smallest
  integer and AArch64 the largest), and `base/neon_sse.h` (`movmskps`, and
  `dpps` summed as (t0 + t1) + (t2 + t3), as Intel defines it).
- **simde files with x86 names.** `hooks/lights.cpp`,
  `hooks/cockpit_dials.cpp` and `input/input_processor.cpp` used `__m128`
  and `_mm_` names beside simde's: hand-written NEON too (lights' scan
  through small per-CPU wrappers, the x86 ones the same instructions).
- **Also:** `sprites/billboards.cpp`'s and `interpolation/blend_state.cpp`'s
  matrix loads used `guest::SwapVector` (x86 only): `vrev32q_u8`.
  `passes.cpp`'s SSE path is Windows only (its include guarded).
- **`-ffp-contract=off` on AArch64** (`CMakeLists.txt`). ARMv8 always has
  FMA, and clang fuses `a * b + c` by default, rounding once where the x86
  builds (x86-64-v2, no FMA) round twice. Without it, plain C++ float math
  all over the native code would give other results than x86.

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

What's known so far (2026-12-12): of the 20 sites, only two run in play.
`Device::ReleaseThreadOwnership` (`sub_8229DA10`) is native and already
has a release fence for its `eieio`. `Resource::Unlock` (`sub_822A6630`) is
native; its `sync` followed a data cache flush for the GPU, which the port
dropped (the renderer doesn't read textures that way). The rest are in
code that's replaced, dropped or never called. No fence has been added:
nothing seen on the ARM handheld pointed at them.

Our own threads (main, render, audio) share data through `std::atomic`,
which is correct on ARM as long as the memory orders are right. Code that
only works because x86 keeps stores in order would show up as rare bugs on
ARM: look for plain or `volatile` flags handed between threads.

## The load race (found on the ARM handheld, fixed 2026-12-12)

Some loads into a race stopped on a black screen (the game kept ticking).
The stall logging in `CarScene::LoadsDone` (`src/scene/scene.cpp`: after 5 s
of "not done" it logs which check fails and the loader's state) showed the
stand's car model never ready while the archive loader sat idle with an
empty queue.

The cause was the game's own order of steps, not ARM's memory ordering, so
every build had it: the load sites queued a file (`Archive::Load`, then
`Archive::Queue`), and only then wrote their slot's state (2, loading) and
the request number the loader's callback matches by. When the loader
finished the file before those writes, the callback found no request (or its
"done" was written over by the late 2), and the slot said "loading" forever.
The 360's DVD was never that fast; on a PC it's rare; on the ARM handheld, whose main
thread can be descheduled or sit on a slower core, it happened often enough
to see.

The fix: `archive::LoadCall` takes `LoadMarks`, the words its caller used to
write after the call, and `Queue` writes them under the queue lock before the
request goes on the queue, so the loader can't pick it first. Every load
site was gone through by a swarm of 8 agents (marks where a callback or
poller reads the words, `kNoMarks` elsewhere). Two more races of the same
kind were fixed with it: `CarModel::LoadDecals` holds the loader's picks
(`archive::HoldPicks`) until its decals state is written after its 54 loads,
and the course scenery's `SetVisible` and `SetExpiring` skip storing a flags
word that didn't change (the loader's `MarkLoaded` writes the same word).
Not covered: the lifted fallbacks used with `--native_archive=false` (not
the default).

## Step 3: FFmpeg, CMake, CI

- **FFmpeg.** Done: `thirdparty/ffmpeg-config/linux-aarch64/`, from
  `tools/ffmpeg_config.sh` (cross-compiled against the sysroot, plain C:
  `--disable-asm`, so FFmpeg's generic C, no `ARCH_` set), picked by
  `CMAKE_SYSTEM_PROCESSOR`.
- **CMake.** Done: nothing else assumed x86.
- **CI.** Done (2026-12-12, 8371652c, 15d9daac), as a workflow of its own,
  `build-linux-arm64.yml`, on GitHub's arm64 runners (`ubuntu-24.04-arm`),
  building `linux-arm64-release`: on pushes to `main`, `v*` tags, pull
  requests and by hand; the zip `itc-<version>-linux-arm64` goes on the
  release on tags.
- **Cross-compiling here.** Done ("Building here"). The CI job can build
  natively on the arm64 runner instead.

## Step 4: running it

The test device is an ARM Android
handheld. In order:

1. **CI smoke test.** On the arm64 runner, run an attract race on
   lavapipe (Mesa's software Vulkan driver) under `timeout`, and check the
   log for the race start and no errors. This shows the game runs, not
   how fast.
2. **The tick replay.** It runs headless, so it can run on the runner too.
   Its digests come from x86 baselines and may differ in the last bit
   (host libm, NaN bit patterns), so compare an ARM run with another ARM
   run, and with the x86 baseline only to see how far apart they are.
3. **An ARM Android handheld, under DroidDeck** (the choice; done 2026-12-12: it
   runs and plays, see the status at the top). DroidDeck is an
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

It runs at ~55-60 fps in races on the ARM handheld (Status above); not
profiled there yet. NEON paths for the hot spots the SIMD survey found
landed 2026-12-19 (`docs/archived_docs/simd-improvements.md`). simde's exact emulation is the
likely cost in the lifted code. Its `SIMDE_FAST_*` options would skip that
emulation, but the results could then differ from x86's, which breaks the
no-behavior-change rule: leave them off. Profile on ARM, then hand-port the
hot spots to NEON, as in step 1.

## Later: Android

An Android build is the user's goal after this one. This port is about half
of it: steps 1 and 2 carry over unchanged (Android on the handheld is arm64,
with the same CPU, NEON, FPCR and memory ordering), and the aarch64 FFmpeg
config only needs a rebuild with the NDK. What Android adds:

- **Toolchain and C library.** The NDK's clang, and bionic in place of
  glibc. Our POSIX calls (`mmap`, `madvise`, `sysconf`, threads) are there;
  a few may need small changes.
- **Packaging.** An APK built with Gradle around SDL3's Android activity.
  SDL gives the window, input and audio (AAudio).
- **Vulkan.** Android's own loader, over Turnip or Qualcomm's driver. The
  test device's GPU has Vulkan 1.3 and BC textures.
- **Game data.** Android's storage rules: the player picks the game's
  folder (the storage access framework), or the data is copied into the
  app's own folder.
- **Settings.** The Qt launcher (`itcconfig`) doesn't fit: an Android
  settings screen, or `itc.toml` and an in-game menu, in its place.
