# Windows build

The Windows build, cross-compiled on Linux and tested under Wine, and on
the user's Windows 7 test PC through the runner ("The Windows 7 runner"
below). Started 2026-10-14 on the `windows`
branch, merged into `main` 2026-10-16.

## Status

- **Built and running again (2026-11-27, `d3d11`, the D3D11 plan's step 1;
  `docs/d3d11-backend.md`).** It failed from the E steps on (Linux-only
  memory calls, by the user's call then) until the user asked for Windows
  code again. Now one `itc.exe` (SDL, FFmpeg and everything else linked in;
  no SDK DLLs) plus the Visual C++ runtime DLLs (since 2026-11-28 the
  runtimes are linked in and the zip carries `d3dcompiler_47.dll` instead,
  for Windows 7: `docs/d3d11-backend.md`, "Part 2"). Under Wine 11.22
  (staging): boots, races at the 144 cap (~150 fps reported), audio (0
  silence fills after the start), the disk cache and logs next to
  `itc.exe`, fullscreen at 4K (drawn at scale 3, as on Linux) and windowed.
  The tick replay under Wine (`ITC_WINE=1 tick_replay.sh`) matches Linux's
  baseline for all of race 0, tick for tick (112 ticks): the game's logic
  runs the same. Its race 1 isn't reached: the replay lines up only at race
  0 and plays the menus after it by tick, and Wine's slower loads put the
  inputs on other menu states (it drifts into the known `8219BCC0` stop).
  Frame dumps can't be compared with Linux's: an attract race under Wine
  reaches other moments (2,175 and 2,248 draws).
- **What changed for it:** the game's memory blocks go through
  `src/base/os_memory.{h,cpp}` (mmap, madvise and mincore on Linux;
  VirtualAlloc, decommit and recommit, and QueryWorkingSetEx on Windows);
  simde's users get `<cmath>` first on Windows (`cmake/thirdparty.cmake`:
  the MSVC runtime's `math.h` alone made simde take `std::isnan`);
  `main.cpp` finds its folder with `helpers::ExecutableFolder` (it read
  `/proc/self/exe`); the Vulkan backend starts without a swapchain when the
  window can't show one yet (a fullscreen window under Wine at first: this
  was the "couldn't start" below) and the renderer then sizes itself by
  the window's pixels.
- **Saves** are in `saves/` next to the executable: the Windows build
  folder needs a copy of the Linux one for the tick replay (without, a new
  career goes to the car dealer, which stopped at `82182770`, a lifted call
  with no dispatch table entry; fixed 2026-11-28, the dealer's calls given
  entries, not yet driven with no save: `docs/archived_docs/known-issues.md`).

Before the E steps (SDK era):

- **Runs under Wine** (wine-staging 11.19, RX 7900 XT, 2026-10-14): boot,
  title screen, attract races, our renderer (exclusive mode, no GPU
  plugin) and our audio (WASAPI through Wine's PulseAudio output, 0
  silence fills). The log looks as on Linux.
- **Frame rate under Wine**, attract race, 60 s each:

  | Cap | Mean | 10th pct | Median | Min | Max |
  |---|---|---|---|---|---|
  | 144 | 145 | 139 | 147 | 106 | 151 |
  | none | 149 | 123 | 146 | 117 | 197 |

  Uncapped, that's well under native Linux's ~235 (see `CLAUDE.md`). Not
  looked into: Wine's overhead, the MSVC runtime (its mutexes and
  atomics) and ThinLTO being off (~2% on Linux) are all candidates.
  Profile before changing anything. On real Windows it's unmeasured.
- **Against Linux after merging v0.4.0** (2026-10-16, same PC, both
  built from `windows` at `46a85fe`): uncapped attract races at the
  default 1280x720 with the standard flags (`--max_fps=0`), `timeout 25`,
  Linux and Windows alternating, mean fps over the race's seconds 3-18:

  | Run | Linux | Windows (Wine) |
  |---|---|---|
  | 1 | 439.6 | 326.1 |
  | 2 | 439.9 | 324.7 |
  | Mean | 439.8 | 325.4 |

  Windows under Wine is ~26% slower. The per-second rates go up and down
  at the same points in the race on both, so the gap is spread evenly,
  not in a few spots. Where it comes from (Wine, the MSVC runtime,
  ThinLTO being off) is still unmeasured; only real Windows would say
  what players there get. (ThinLTO has since been turned on, below.)
- **ThinLTO** (`ITC_WIN_LTO`, on in the `win-amd64-cross-release` preset;
  2026-10-16): a separate option from Linux's `ITC_LTO`, whose link
  options are for ELF `ld.lld`; this one gives `lld-link`
  `/lldltocache:<dir>`, and only applies when `WIN32`. `rexruntime.dll`'s
  exports (the SDK's `WINDOWS_EXPORT_ALL_SYMBOLS`) are then read from
  bitcode objects: ~6900 instead of ~10600, the difference inline and
  template code (the standard library, CLI11, spdlog). The import library
  comes from the same list and `itc.exe` links and runs, so nothing it
  uses is missing. Same PC and method as above, under Wine, alternating,
  four runs each: 329.9, 324.6, 321.6, 326.1 without (mean 325.6);
  335.5, 332.8, 335.6, 338.3 with (mean 335.6, +3.1%). Every run with it
  was faster than every run without.
- Not tested yet: playing with keyboard and gamepad, the menus, real
  Windows.

## What differs from Linux

- **SDL was a DLL** (`SDL3.dll`, SDK patch `0003`; since E4, 2026-11-16, the
  patch is removed, the SDK isn't in our build and SDL is our own static
  build, linked into `itc.exe`, so this no longer applies): a DLL only exports its
  own code, so the SDK's static SDL ended up in both `rexruntime.dll` and
  `itc.exe`, and our window and audio would have used another SDL than the
  SDK's event loop (no input, `SDL_RunOnMainThread` never running). The
  patch also turns on SDL's Vulkan support on Windows (the SDK's presenters
  make surfaces from the HWND; ours goes through SDL).
- **Vulkan, not D3D12**: the SDK defaults to D3D12 on Windows, which leaves
  out the Vulkan headers our renderer and the shader translator need. The
  preset sets `REXGLUE_USE_VULKAN=ON`, `REXGLUE_USE_D3D12=OFF`.
- **The frame cap's sleep**: Windows rounds sleeps up to the system timer
  (often 15.6 ms), so `time_step.cpp`'s `SleepUntil` sleeps on a high-resolution
  waitable timer until 1 ms before and spins the rest.
- **The disk cache** (`cache/` next to the executable, `disk_cache.cpp`):
  the executable comes from `GetModuleFileNameW` instead of
  `/proc/self/exe`, and the cache files are opened with `native::OpenFile`,
  which uses `_wfopen` on Windows (a `std::filesystem::path` is a wide
  string there, so `std::fopen(path.c_str())` doesn't compile). Checked
  under Wine 2026-10-16: written on the first run, loaded on the second.
- **Stubbed on Windows** (debug tools only): the guest memory scans
  (`--find_per_frame_state` and friends, the state capture), which read
  `/proc/self/maps`, and `--log_frame_times`' thread CPU time (reads 0).
- **Settings come from `itc.toml`** next to `itc.exe`, as on Linux.
- **The MSVC runtime's `<chrono>`** has no `file_clock::to_sys`: a
  save's time (`src/saves/saves.cpp`) goes through
  `clock_cast<system_clock>`, which both have (the Windows build failed
  from B4 until 2026-10-21, on `rexglue-removal-project` only).
- **The log** (A2, `src/base/log.cpp`): thread ids from
  `GetCurrentThreadId`, local time from `localtime_s`; the take-over of
  the SDK's log file finds its sink across the DLL boundary
  (`dynamic_pointer_cast`). Checked under Wine 2026-10-21: one log with
  ours and the SDK's lines, no duplicates.
- **The C and C++ runtimes are linked in** (`/MT`: `CMAKE_MSVC_RUNTIME_LIBRARY`
  in `cmake/windows-cross.cmake`, since 2026-11-28, for Windows 7): `itc.exe`
  imports only Windows' own DLLs, and CI fails the package if it imports a
  runtime DLL. Before, the zip carried `MSVCP140.dll` and the other Visual
  C++ DLLs, which Windows 7 can't use without the Universal CRT update.
  The static C++ runtime names `Advapi32` for the linker, which the SDK has
  as `advapi32.lib`: `xwin_case_links.py` adds links for such library names
  too.
- **The D3D shader compiler ships in the zip** (`d3dcompiler_47.dll`, for the
  D3D11 backend on Windows 7; Windows 10 has its own):
  `itc_recomp/tools/fetch_d3dcompiler.py` takes the Windows SDK's 64-bit copy
  from the Visual Studio manifest xwin reads, pinned by SHA-256 (it needs
  `7z`). Checked under Wine: loaded from the zip's folder with
  `WINEDLLOVERRIDES=d3dcompiler_47=n`.

## Older CPUs (itc-compat.exe, since 2026-11-28)

`itc.exe` is built for x86-64-v2 (SSSE3, SSE4.1, SSE4.2, POPCNT). For CPUs
without SSSE3 and SSE4, such as AMD's K10 (Athlon II, Phenom II: SSE3 and
SSE4a only), there's a build for x86-64 with SSE3, POPCNT, CX16 and
LAHF/SAHF (the `win-amd64-cross-release-compat` preset, `ITC_COMPAT_CPU`;
Windows only, the user's call), built as `itc-compat.exe` (the tools tell
the builds apart by it). Newer CPUs run `itc.exe` as before, unchanged.

Since 2026-12-11 it's a zip of its own, `itc-<version>-win-amd64-compat.zip`:
the compat build's game, shipped as `itc.exe`, and its `itcconfig.exe`.
Before, the one zip carried `itc-compat.exe` beside `itc.exe`, which started
it on such CPUs, but its `itcconfig.exe` was the x86-64-v2 build and stopped
on an illegal instruction on a K10 CPU under Windows 7 (Event Viewer:
0xc000001d in `itcconfig.exe`). Players pick the zip for their CPU; the
wrong one stops on an illegal instruction, with no message (the user's
call).

- **The SIMD code takes SSE2 paths there, still vectorized:** the lifted
  code's vector instructions already go through simde (`simde_mm_*`), which
  is the native instruction where the build allows it and SSE2 sequences
  where not; the few raw SSE4.1 calls in our own code (`dpps` in the cockpit
  dials and the input processor, `blendvps` in the lights) now go through
  simde too; the byte swaps that used `pshufb` (`guest.h`'s `SwapVector`,
  the texture endian swap) have SSE2 versions (16-bit shifts and word
  shuffles). The SDK-era `-msse4.1` is left out of the compat build.
- **No start-up check** (since 2026-12-11): `src/app/cpu_check_win.cpp`,
  which named missing instructions and had `itc.exe` start `itc-compat.exe`
  on CPUs without SSSE3 and SSE4, was removed with the split into two zips
  (the user's call). The wrong zip stops on an illegal instruction.
- **Not checked on a K10 itself** (a test PC has one, with a
  Fermi card, the target of `docs/d3d11-backend.md`'s part 2).

## Crash logs (since 2026-11-29)

A crash used to end the log with nothing (a Fermi GPU's run on Windows 7).
`src/base/crash_log_win.cpp` now writes one last block: for an unhandled
exception (an access violation, an illegal instruction, a crash in a driver)
its code, module and offset, an access violation's address and the thread's
stack; for `abort()` (our deliberate stops log their reason first) and
`std::terminate` (an uncaught C++ exception, with its `what()`) the stack
that called it. With logging off (the shipped `itc.toml`) it goes to
`logs\crash.log`. Windows still records the crash after it (Event Viewer).

- **Naming the offsets:** the link writes a map beside the executable
  (`itc.map`, `itc-compat.map`; not shipped). `itc_recomp/tools/crash_names.py
  <map> <log>` names each `itc.exe+0x...` of a log's crash lines, or bare
  offsets (Event Viewer's "Fault offset"). The map must be the same build's:
  keep it with a zip handed out for testing.
- **`--crash_test=access|abort|terminate`** crashes at start-up on purpose,
  to check the logger (checked under Wine: all three logged with stacks
  that the map names).
- **The start-up's `system:` line** names Windows' version (by
  `RtlGetVersion`) and the CPU, for logs from other machines.
- **Per thread:** Microsoft's runtime keeps the terminate handler per
  thread, so each of our threads sets it as it starts (`threads::Run`); at
  first only the main thread had it, and an uncaught exception on the game
  thread (below) went unlogged. The C runtime's invalid parameter and pure
  call handlers are set too (their fast fail bypasses every other handler),
  and the unhandled exception filter is put back at each thread start, with
  a warning naming whoever had replaced it. `--crash_test=thread` checks
  the per-thread case.

## The low-end test PC's race (2026-11-29)

A low-end test PC (an older AMD quad core, a Fermi GPU, Windows 7, `itc-compat.exe`): in a
race all four cores ~93% busy, the ticks down to 20-25 a second (the race
slowed), and half the sound frames missing (~880 silence fills in 10 s,
heard as crackle). The render thread ~90% (2,000 draws a frame), the main
thread 60-90%, and XAudio's two mixing threads 54% and 68%. Three changes:

- **XAudio's barrier** (`xaudio::Barrier`, where its master and worker
  threads meet after each stage of a mix, 187.5 mixes a second) spun flat
  out, as on the 360 where each had its own hardware thread. With the
  cores taken, the first to arrive spun its core away while the other
  waited for one. Now 64 spins with `pause`, then a yield between reads.
  Under Wine pinned to 2 cores (`taskset -c 0,1`, `itc-compat.exe`, the
  Windows 7 renderer path, two runs each): before, 726 and 871 silence
  fills in 20 s and 114-117 fps; after, 8 and 7 and 145-146 fps (the 144
  cap). Linux's attract race unchanged (0 silence fills).
- **`itc-compat.exe`'s byte swaps:** a `pshufb` whose mask is one of
  `VectorMaskL`'s rows (2,415 of the lifted code's 3,175 shuffles, and
  XAudio's `lvx`, `lvlx`, `stvx`) is done with SSE2 (`lifted/vector_helpers.h`,
  `ShuffleBytesCompat`) instead of simde's 16-byte scalar loop; checked
  against simde's on 200,000 cases. XAudio's threads 25% -> 21% of a core
  here (Ryzen, 30 fps), the process 91% -> 82%.
- **The Windows 7 renderer path** keeps each constant block's last upload
  and skips the map when the bytes are the same (most draws repeat theirs).

### Round two: itc-compat.exe only (2026-11-29)

From profiles of `itc-compat.exe` under Wine (`perf record -e cycles:u -p`,
its addresses named with `itc-compat.map`, the image base from the anonymous
executable mapping in `perf script --show-mmap-events`; all of it done by
`itc_recomp/tools/profile_compat.sh`, which runs a 30 fps attract race on the
Windows 7 path and lists each busy thread's hottest functions). By the user's call,
these are behind `ITC_COMPAT_CPU`: `itc.exe` and Linux build what they did.
Each was checked with the tick replay on `itc-compat.exe`
(`ITC_WINE=compat itc_recomp/tools/tick_replay.sh`): all ticks match.

- **Single-precision fused multiply-adds** (`base/fmadds.h`): a x b + c in
  doubles when a and b are floats (exactly std::fma's double), instead of
  std::fma, which runs in software on CPUs without FMA. 1,191 lifted calls
  (`lift.py`'s `own_spelling` writes `base::Fmadds`) and the ports' helpers.
- **The reverb core's own regions** (its object, its frame) as plain host
  memory, inlined (34% fewer cycles there); `--check_reverb_core` checks each
  access against `guest::`'s (450 million, none differed).
- **dpps** (`base/simd_compat.h`, force-included): simde's fallback summed
  the products in order; the instruction sums pairs. A pre-existing
  difference: `itc-compat.exe`'s state drifted from the tick replay's first
  tick until this.
- **XAudio's vector loads and stores** (`ppc_float.h`'s `Lvx`, `Lvlx`,
  `Stvx`, `objects.cpp`'s `LoadAligned`, `LoadLeft`, `StoreAligned`):
  `VectorMaskL`'s rows done directly with SSE2, inlined. With the above, the
  busiest XAudio thread's work down ~23%.
- **Host objects read or written a whole field at a time** (`host_copy.cpp`,
  `ExactField`): a host load or store, the field found in a per-layout table,
  instead of the overlay's copy and swaps. `--log_raw_accesses` (all builds,
  off) counts raw accesses by site: ~1.7 million a second in a race, a
  `SceneModel`'s matrix and the rigid bodies' vectors the busiest. In every
  build since 2026-11-29 (Linux's main thread -7.5% cycles a frame).
- **The frame cap's last wait** yields (`SwitchToThread`) instead of spinning.

Also (the Windows 7 renderer path, every build): unchanged constant blocks
known by their buffer and offset in the frame (the ring only appends; cleared
at each frame's start) instead of by a memcmp, which cost more than it saved.

Left: the main thread's host-object traffic is still ~20% of it there (object
copies, `CopyWithHandles`, as well as single fields); the render thread's own
costs; the C runtime's software math (`_dunscale`, `_dxp_addh`).

### Round three: the main thread (2026-11-30, `speedup-3`)

The low-end test PC's main thread was at ~95% of a core in a race, with or without
interpolation (with it, there's no room for in-between frames at all: each
re-runs the game's Draw step and its replay; for that PC interpolation stays
off). Profiled under Wine (`profile_compat.sh`), three costs, cut in every
build:

- **Interpolation's product pairing ran with interpolation off** (~15% of the
  main thread): every matrix noted, matched to the last tick's, the blends
  planned and published, and nothing read them (the blend amount is 1, the
  replay substitutes nothing). Now skipped when `interpolate_draw_state` is
  off. Frame dumps without interpolation are pixel-identical to before.
- **The race overlays' repeated resets** (a trail's ~500 points of 128 bytes
  every tick, the sparks): the stores' bytes written once into a pattern,
  each element's written runs copied from it, instead of a switch per store
  per element (checked against the old stores: 172,000 resets, none
  differed).
- **`base::Fma` read MXCSR on every call** (the C runtime's `sin` and `atan`
  ports are full of fused multiply-adds, emulated on a CPU without FMA): the
  rounding mode now comes from a per-thread flag `FloatMode::setcsr` keeps
  (checked against MXCSR on 100 million calls).

`itc-compat.exe` under Wine (30 fps attract race, D3D11 on the Windows 7
path, no interpolation): the main thread ~16 -> ~11.5 M cycles a tick (-28%,
two alternating runs each); the render and XAudio threads unchanged.

### Rounds four to six: the hot paths as typed C++ (2026-11-30, `speedup-3`)

After round three the main thread's work was a flat tail. Measured first
(branch-stack profiles under Wine, instructions classified from the
disassembly): byte swaps were only ~5% of its busy time (the SSE2 stand-in
for `pshufb` under 1%), the inline address checks a few percent, and reads of
typed host objects by address (the overlay: `LoadOverlay`, `HandleBytes`,
`TableFor`, `OwnerLoad`) ~11-14%, with ~68,000 raw host-object accesses a
tick. Keeping guest data in host byte order wasn't worth its size; making the
callers typed was. Three swarm rounds (commits `35580aa6`, `a5e0505d`,
`a823b1fa`), every build:

- **The memory layer:** `HandleOwn` (every view's `direct()`) and
  `DescribeHandle` inline, without a division for an object's own offset;
  `TableFor`'s cache shared by the threads (a `thread_local` costs several
  dependent loads on Windows).
- **Typed access in the hot subsystems:** an object or range translated once
  (blobs and stacks by `BlobBytes`, the heap by `PlainRange`, host objects'
  lone fields read in place: `vector_library::GuestWords`), word runs swapped
  four at a time, vector math done on local values in the car physics
  (`VehicleUpdateTireForces`), the scenery lists, sprites, track collision,
  zones and route, matrix math, race overlays, input, models and course
  scenery.
- **Hand ports out of the lifted set:** `CarOverlays::Update`,
  `UpdateModelSprites`, `UpdateSparks` and two particle recordings (the
  largest sources of raw accesses left in lifted code).
- **XAudio's locks:** the kernel imports behind its spin lock and API lock
  called straight, not looked up per call, and the critical sections' host
  locks found through a per-thread cache instead of the table's lock (still
  taken as the game takes them).
- **Instruction level (round six):** loads that waited on narrower stores,
  the billboards' culling four lights at a time, the multiply's SSE2 kernel.

`itc-compat.exe` under Wine: the main thread's work ~8.2 -> ~6.2 M cycles a
tick (-25%; -17%, -9%, -2 to -3% by round, two alternating runs each;
counted without the 30 fps cap's wait, which is ~2 M of the ~10 M a tick
`perf stat` sees); the render thread unchanged. Each round: its units
reviewed against the old code, a 150 s Linux attract race, Wine frame dumps
without interpolation pixel-identical to the build before.

Under Wine the attract race starts one of two ways from run to run (a
different filter and camera at the dump: 22% of pixels differ); compare a
dump with a run of the old build that started the same way.

Left: the game's critical sections take a real lock (~1% of the main
thread under Wine), the C runtime's `atan` and `sin` (~2.5%, the tire
model), and a tail of functions under 1% each.

### Round seven: XAudio's threads (2026-12-01, `speedup-3`)

After round six, XAudio's two mixing threads together took more of the
process than the main or the render thread (under Wine, 30 fps attract race:
~31% of the samples against ~20% and ~23%). Within them: the reverb core's
`Process` ~27%, the resampler ~16-18% (with its scalar path), the matrix mix
with its ramp ~12%, the `std::function` in `hooks::Caller` ~4%, the C
runtime's rounding in software (`_fdrint`, `_fd_int`, `_get_fpsr`) ~4%, and
~20% outside the executable (the barrier's yields, the locks).

The reverb core's `Process` was ~288 KB of code, its samples spread flat
across it: each of its ~600 loads and stores inlined `guest::`'s whole load
or store, twice with `--check_reverb_core`'s comparison. The slow paths are
out of line now (~108 KB), and its fast region is the whole heap (no handle
or physical address lies in it): the network's state past the core's first
0x30000 bytes had gone through `guest::`. `--reverb_core_fast` is on in every
build. Timed with `rdtsc` around the call in `itc-compat.exe` under Wine: ~762k
-> ~601k cycles a call (-21%, two alternating runs each). Checked:
`--check_reverb_core` in a 150 s Linux attract race (2.53 billion accesses,
none differed; 0 error lines).

Then the reverb core as native code (`xaudio-native`, 2026-12-01, a swarm of
six, one file each: `src/xaudio/reverb_native*.cpp`, the interface in
`reverb_native.h`): the early chains' low-pass, delay lines, all-passes and
crossfading lines, the two chains' mix, the frame-at-a-time network (26
elements from the core's +0x28E78 to +0x49130: all-passes, two-tap
4,096-entry lines and short delays, its state in locals for the 256 frames)
and the tail, as loops over host bytes (still in the guest's byte order),
with the original's float operations in its order. `--reverb_native` (on)
picks it, the translated Process kept as its fallback and reference;
`--check_reverb_native` runs both on the same memory every call and compares
the whole core, the outputs and the caller's words (a 150 s Linux attract
race: 24,000 calls, none differed; one rounding dropped on purpose was
caught at once). In `itc-compat.exe` under Wine: ~644k -> ~188k cycles a
call against the translated code in the same build (-71%; -75% against the
day before), the busiest XAudio thread ~2,000 -> ~1,450 samples in 10 s.

Then the resampler's kernels and the matrix's ramped mix as native code
(`xaudio-native`, 2026-12-02, `src/xaudio/kernels_native.cpp`): SSE loops
over host bytes with the lanes in memory order (each big-endian word swapped
on load and store, with SSE2 in `itc-compat.exe`), the translated kernels'
float operations in their order. The resampler's vector paths take 8 frames
a pass (the samples gathered by the 32.32 position, the fractions and the
volume ramp as vectors), its scalar paths a frame at a time (the weights
`vmsum4fp` sums, as the translated code makes them), `MixRamp` 16 frames a
pass. `--xaudio_kernels_native` (on) picks them, the translated kernels kept
as fallback and reference; `--check_xaudio_kernels` runs both on the same
memory, comparing the words the kernels write. Other threads set the
converter's inputs (its rates, target volume and changed bits) while the
check runs the two (the translated kernel against itself differed the same
way, 52 calls in 3.3 million), so a call whose inputs changed meanwhile
isn't compared. A 150 s Linux attract race: 7.66 million calls, none
differed (130 skipped); a one-rounding change to the mix's ramp was caught
at once. The stereo scalar path didn't run in it. In `itc-compat.exe` under
Wine (samples in 10 s on the two XAudio threads together, two alternating
runs each): the resampler's vector path ~680 -> ~140, its scalar path ~197
-> ~89, the ramped mix ~680 -> ~520 (the translated one already read its
buffers directly there; both spend their time on the byte swaps), the
threads' time in the executable ~3,300 -> ~2,660.

Left: the ramped mix (~15% of an XAudio thread, the buffers' byte swaps),
the `std::function` in `hooks::Caller` with `CallOn` (~7%: XAudio's calls
into other translated functions, through the register view), `MatrixMix`
around the ramp (~7%) and the C runtime's rounding.

### Round eight: XAudio's calls, its mix's setup and the byte swaps (2026-12-02, `xaudio-native-2`)

Measured on the pad replay by tick (`tools/profile_compat_replay.sh`: the
same game tick for tick every run, where the attract race's cars and sounds
varied enough between runs to hide changes of 10%): `itc-compat.exe` under
Wine, samples over 100 s of it, alternating builds.

- **XAudio's calls through the register view:** of ~16 million calls in a
  40 s race through `hooks::Caller`'s `std::function` and `CallOn`, ~8
  million were the voice lists' spin lock (`SpinTake`, `SpinRelease`: the
  IRQL's raise and lower and the kernel's acquire and release), now taken
  directly (`threads::AcquireSpinLock` and `ReleaseSpinLock`: the same
  compare-and-swap on the game's word with r13 as the owner as our
  `KeAcquireSpinLockAtRaisedIrql` answers; the IRQL's answers are 0 and
  nothing), and ~4 million set the registers before work our own C++ does
  (`SetRegs`), dropped at the hot sites (`MatrixMix`, `PcmCodec::Process`,
  the voice's effects and outputs, the stats), each followed by our C++ or
  by calls passing their own arguments.
- **`MatrixMix`'s ramp from its values** (`MatrixMixRampFrom`): the start
  and the steps in registers instead of written into the original's frame
  and read back by `MixRamp`.
- **The XMA output's rounding:** `lrintf` per sample went through the
  Windows C runtime's software `nearbyintf` (`_fdrint`, `_fd_int`,
  `_get_fpsr`, `_statusfp`: ~8% of an XAudio thread); now `cvtss2si`, the
  same rounding.
- **The ramp's byte swap:** with SSE2 the compiler matched its shifts as a
  byte swap and lowered it as nine instructions (unpacked to words,
  reversed, packed again); pinned, five (the replay: XAudio's threads 6,626
  and 5,942 samples pinned against 7,003 and 6,429 not). The same for
  `ReverseBytesSse2`, under every vector load and store of the lifted code
  there, was backed out: the main thread unchanged, XAudio slightly worse
  (the compiler cancels a load's reversal against a store's, which the
  pinning prevents).

Against `main` before the round (the replay, two runs each): XAudio's
threads 13,659 and 13,404 samples -> 8,098 and 8,713 (in the executable
9,790 and 9,437 -> 5,780 and 6,244, -37%), the main thread the same (~40,500).
Checked: `--check_xaudio_kernels` (Linux, 3.34 million calls; Wine, 2.36
million; none differed), `tick_replay.sh` on Linux and with
`ITC_WINE=compat` (both races match the baseline), 0 error lines.

Left in XAudio's threads: the ramped mix (~20%, its loads and stores), the
reverb's network (~10%, scalar float work), the spin lock's own cost (~4%:
contention between the two mixing threads) and the resamplers (~8%).

### Round nine: the reverb's filters, the resampler's compat route and the stage's sums (2026-12-03, `xaudio-native-3`)

The same measure as round eight: `tools/profile_compat_replay.sh`,
`itc-compat.exe` under Wine, samples over 100 s of the pad replay, two
alternating runs each. Before the round (`main`): XAudio's threads 7,638
and 7,976 samples; after the reverb in SIMD (a25aa33e) 7,284 and 7,108.

- **The reverb's filters** (49af1e63): the three-tap delay lines
  (`Delay512`, `Delay2048`) go four frames a vector also when every tap is 1
  to N-4 entries back, each group's inputs written before its taps are read
  (`Delay512`'s third tap is 1 entry back in play, which always took the
  scalar path), and the low-pass runs in single precision. Bit for bit.
  The low-pass and the delay lines: 219 and 149 samples -> 149 and 124.
- **One call's ramps in one pass** (`XAudioMatrix::Mix`, e61c07f4, backed
  out in 3b8226e0): 913 and 784 samples against 794 and 786 one entry at a
  time. In play about half the calls have one entry and half six, and the
  six share no channel, so there's nothing to share.
- **The resampler's scalar frame in `itc-compat.exe`** (0d435dd6, under
  `ITC_COMPAT_CPU`): scalar floats where simde emulated SSE4.1's `dp_ps`,
  `blend_ps`, `insert_ps` and SSSE3's `alignr` with SSE2, of which only lane
  0 was kept. Bit for bit. `ResampleMonoScalar`: 313 and 229 -> 208 and 187.
  A lesson there: simde's SSE2 `dp_ps` is a loop under `clang loop
  vectorize(enable)`, and in the compiled translated kernel it came out as
  the hardware's pairwise sum, (0 + p1) + (p2 + p3). A sum in lane order
  differed by an ulp in a quarter of the calls, and a standalone test
  program misled (it summed in order): check such sums in the executable's
  disassembly.
- **The float modes write MXCSR only when it changes** (`ppc_float::Mode`,
  objects.cpp's `FlushToZero`; 2d04a2c6, backed out in 34b9f5e5, restored
  in bc2939dc): the ramped mix's samples sat ~15% on `stmxcsr` and `ldmxcsr`
  at each call. It can't change results. The first two runs: 7,636 and 6,851
  against 6,522 and 6,295 without it, every function up together, untouched
  ones too. Two more alternating pairs (2026-12-03): 6,766 and 6,507 against
  6,078 and 6,770, and `MatrixMixRampFrom` 747 and 802 against 734 and 813,
  so no measurable change. The ramp is entered in the scalar mode each
  call, so its switch to the vector mode and back always writes; the check
  saves writes only where the mode is already set (held across a call's
  ramps, for instance). Kept for the user's decision.
- **A stage's mixes summed per target** (`--xaudio_accumulate_mixes`, on by
  default since, 78822e1c): while a processor runs a stage's voices
  (`XAudioEngine::RunStage`), `XAudioMatrix::Mix`'s ramps that add into a
  target go into the processor's own host-order floats for that target,
  added into the target once at the stage's end (or before anything else
  touches it): the target's byte swaps and the spin lock once a target
  instead of once a voice. Not bit for bit: target + (v1 + v2 + ...) where
  the original adds each voice in turn. In the replay every such call took
  it (both threads: 50,000 of their first 50,000), and the game's digest
  still matches (Linux and Wine). The mix with it on: `MatrixMixRampInto`
  394 and 374 samples plus `AddSum` ~73, against `MatrixMixRampFrom` 732 and
  769 with it off (the same executable), about -37% of the mix. The thread
  totals were 6,552 and 5,566 against 6,173 and 6,354: the replay's totals
  vary by ~10% between runs of the same build, which hides a change this
  size. `SpinTake` barely moved (256 and 245 against 268 and 298). On by
  default since (the user wants the faster code), with the vector mode held
  across a call's ramps and across the sums' adds, so the MXCSR check above
  skips the ramps' own writes: `MatrixMixRampInto` 321 and 259 against 335
  and 327, `AddSum` 64 and 49 against 62 and 73 (XAudio's threads 5,917 and
  5,388 against 5,662 and 5,582: noise). Both replays still match.

Checked: `--check_xaudio_kernels` and `--check_reverb_native` on Linux (a
150 s attract race: 7.68 million and 24,000 calls) and under Wine (the pad
replay: 1.92 million and 6,000), none differed; `tick_replay.sh` on Linux and
with `ITC_WINE=compat`, the flag off and on, both races match. The replay
logs, now and then on Linux and in two of three Wine runs, one renderer
error ("a texture ... asked for from an XPR whose data was given back"),
not from this branch.

XAudio's threads at the round's end, step 4 off (two runs): 6,173 and 6,354
samples (`main`: 7,638 and 7,976), ~1,700-1,800 of them outside the
executable (Wine's waits, yields and syscalls). In the executable: the ramped
mix ~750, the reverb's network ~300, `SpinTake` ~280, `ResampleMonoVector`
~260, `ResampleMonoScalar` ~205, `Barrier` ~190, `hooks::Caller`'s
`std::function` ~155.

Leads on the main thread, not worked on (the same replay, ~57,000 samples,
~16,000 outside the executable: ntdll, `clock_gettime`, `getrusage`,
`NtYieldExecution`): `scenery_lists::RecordShapeChecked` ~1,340,
`memory::LoadOverlay` ~1,100, `DrawState::Note` ~1,000,
`sprites::BuildBillboardVertices` ~930, `CameraIds::Of` ~890,
`ui_movies::CopyWords` ~880, `DrawState::AfterDraw` ~870,
`sprites::ResetSprites` ~790, `memory::LoadHandleWords` ~780,
`matrix_math::MultiplyBytes` ~740, `ShapeVisible` ~690,
`course_scenery::FindAnimationByTexture` ~640.

### Round ten: the resampler (2026-12-03, `xaudio-native-3`)

The same measure as round nine (the head 9f1e2b15: `ResampleMonoVector` 241
and 243 samples, `ResampleMonoScalar` 226 and 202, `ResampleMono` 49 and 57).

Why the scalar path runs (mono, the Linux pad replay, a temporary count):
141,681 vector calls (~255 frames each) against 258,319 scalar ones (~141
frames each): 175,092 with the output unaligned, 29,178 with the frames left
not a multiple of 8, 54,049 with the step running past the input. Only
167,473 of the 400,000 calls start an output block: the input mostly runs out
partway, and the rest of that block goes scalar. The two paths can't share
the work bit for bit (the scalar path's fraction takes vsr's carried bit,
its volume is a running sum), so the scalar path was made cheaper instead.

- **Both paths** (7d68007b, every build, bit for bit): the scalar path four
  frames at a time while the fourth is still before the last input frame
  (each lane the same float steps as a frame alone, the volume still added a
  frame at a time); samples gathered as one 32-bit word a frame (8 bytes in
  stereo), byte-swapped and sign-extended in vectors, instead of a load, swap
  and insert a sample; the vector path's fractions converted as signed (their
  top bit is clear after the shift); two MXCSR writes a call instead of four
  or five (each path's scalar-mode work first). `ResampleMonoVector` 193 and
  210, `ResampleMonoScalar` 139 and 144 (-17% and -34%); `ResampleMono` 51
  and 46.
- **MXCSR read once a call** (`ppc_float::HeldMode`, in both kernels and the
  dispatcher): `stmxcsr` was read at every mode step (five or six times a
  scalar call), its reads ~a quarter of what was left of the scalar path's
  samples and most of the dispatcher's. Bit for bit. Not profiled (the
  user's call, for time).

Checked for each: `--check_xaudio_kernels` on Linux (150 s attract race,
~7.7 million calls) and under Wine (the pad replay, 1.92 million), none
differed; `tick_replay.sh` on Linux and with `ITC_WINE=compat`, both races
match, 0 error lines.

### Round eleven: the render thread (2026-12-03 to 04, `d3d11-speedup`)

The low-end PC's race after round ten (`--log_thread_cpu`, `--log_frame_times`,
D3D11 on the Fermi GPU, "constant buffer offsets not used"): ticks at 30
most of the race, sound gaps mostly 0-21 in 10 s, the machine 75-87% busy.
The render thread was the limit at 93-100% of a core: 20-38 ms a frame for
2,000-3,500 draws, ticks down to 26-28 where it needed more than 33 ms. A
thread that logs nothing ran ~80% beside it, following its load: probably
NVIDIA's driver thread (DXVK's own thread does the same under Wine). The
main thread was next at 50-80%. The log's repeat counts: pipelines repeat
the previous draw's 73% of the time, texture sets 50%.

Under Wine (`profile_compat.sh`, the Windows 7 path), 35% of the render
thread was outside the executable (DXVK and Wine), `Passes::State::Draw`
12.9%, and the rest a long tail. Made by a swarm of four (one unit each:
the D3D11 backend, `Passes::State::Draw`, the command replay, the draw
state helpers), all builds:

- **The D3D11 backend skips calls that bind what's already bound**
  (`backend.cpp`'s `bound_`): each stage's views and samplers (only the
  slots that changed), the constant buffers (without offsets the four block
  buffers never change, so `BindResources` no longer binds them again each
  time), the vertex info buffer (bound once), the pipeline's pieces one by
  one (input layout, topology, shaders, depth, blend, rasterizer) and the
  input buffers. The backend's own passes and the gamma pass record what
  they set or mark it unknown. Texture sets are kept by a hash of their
  pointers instead of a heap-allocated string per lookup.
- **`Passes::State::Draw`** keeps its last four pipelines and eight texture
  sets a stage (under the texture cache's generations, as the one set it
  kept before), each fetch constant's reader scale, and no longer copies
  the fetch constants each draw; constant blocks are compared with SSE2 on
  Windows (the C runtime's `memcmp` was ~3% of the thread).
- **The replay** runs whole runs of direct commands in one call
  (`hooks::DirectReplayCommands`), writing the replay's registers once a
  run.
- **The draw state helpers**: constants and shader literals byte-swapped
  in vectors, the shader control words read when the shader is bound, the
  host viewport kept while its inputs (and MXCSR's mode) repeat, the fetch
  generation advanced only when a fetch constant changes, the vertex
  arena's and samplers' hash maps with a cheaper hash.

Measured with `profile_compat.sh` (30 fps, 10 s of an attract race, two
runs each, alternating with `main`): the render thread 3,179 and 3,278
samples -> 2,852 and 2,619 (-15%), DXVK's thread 1,756 and 2,107 -> 1,812
and 1,544, the main thread unchanged. Checked: `tick_replay.sh` on Linux,
with `ITC_WINE=1` and `ITC_WINE=compat`, both races match; the same race
tick dumped (`--native_renderer_dump_at_tick=700`) by `main` and this
build on D3D11's Windows 7 path: the draw lists the same draw for draw
(only an animated and a double-buffered texture's addresses differ, as
between two runs of one build), the frame within run-to-run difference; on
Vulkan (Linux) and D3D11 with offsets, the draw lists within run-to-run
difference too.

### Round twelve: the low-end PC's own profile (2026-12-04, `d3d11-speedup`)

The first `--profile_samples` run on the low-end PC (`itc-profile-samples.bat`,
D3D11, Windows 7 path, interpolation on; race seconds 46-140, 30-47 fps,
ticks 30, `samples_report.py`):

- **The render thread (93% of a core) is the limit, on its own code:**
  77.5% of its samples in our executable, `nvwgf2umx.dll` 6.0%, `d3d11.dll`
  4.6%, `ntdll` 10.2% (`NtReleaseSemaphore` 2.9%, `QueryPerformanceCounter`
  1.1%), waiting in only 3.2%: never in `WaitFrame` or `Present`, so the GPU
  isn't what holds it. (`--log_gpu_frame_time` read nothing there: NVIDIA's
  Windows 7 driver hadn't the timestamps ready a frame slot later, and in the
  menus their span was the whole frame interval.)
- **Its top functions:** the C runtime's `memcpy` 14.6% (its SSE2 loop,
  `XmmLoop`, 12.8%: large copies), `Passes::State::Draw` 8.8%,
  `BlendState_ReplayConstants` 6.7%, `DirectReplayCommands` 3.3%, the texture
  sets 4.3% (`GetTextureSet`, `MakeTextureSet`), `HeldBuffer` 1.8%. Under
  Wine on this PC `memcpy` was ~8% of the thread's own work: on the low-end PC
  (no L3) the copies cost about twice as much.
- **NVIDIA's driver thread** (unnamed, 78% of a core) works in
  `nvwgf2umx.dll` half its samples and waits the other half: not the limit.
- **The main thread** (78%) waits for the render thread 21% of its samples
  (`NtWaitForKeyedEvent`); its own top is frame interpolation's `DrawState`
  (`AfterDraw` 6.5%, `TickProductOf` 3.7%, its product map ~5%).

The copies (found under Wine with `perf -j any_call,u`, where `memcpy` is
1.7% of the render thread): `Passes::State::Draw` (the constants into its
last copy and the frame's ring, 42%) and the D3D11 backend's
`BindResources` (30%). Without constant buffer offsets, `BindResources`
mapped each changed constant block (discard) and copied its whole range, 4 KB
for a float block, though a shader is given a few dozen constants (~0.5 KB a
draw written to the ring, ~3.4 KB a draw copied). On a real driver those
mapped buffers are usually write-combined memory, where writes cost far more
than in DXVK's cached memory. Now the backend copies only the bytes written
at each offset (`BindResources` takes the blocks' sizes; both D3D11 paths):
`memcpy` 1.7% -> 1.4% of the render thread under Wine; frames dumped on both
D3D11 paths draw as before.

On the low-end PC (`itc-memcpy-fix-win-amd64.zip`, `itc_064`, race seconds
48-165): `memcpy` 14.6% -> 4.1% of the render thread, and the race's mean
frame rate 39.1 -> 45.4 fps (the seconds above 32 fps of each log; not the
same race, so roughly). The two game threads are now close to even: the
render thread at 88% of a core waits in 9.4% of its samples (7.3% in
`NtWaitForKeyedEvent`, up from 3.2% in all), the main thread at 78% waits in
21.8%, NVIDIA's driver thread half in its driver and half waiting. The render
thread's top: `Passes::State::Draw` 8.2%, `BlendState_ReplayConstants` 7.5%,
`memcpy` 4.1%, `DirectReplayCommands` 3.4%, the texture sets 4.1%; the main
thread's: `DrawState` (`AfterDraw` 6.1%, `TickProductOf` 3.9%, its product
map ~5%), `base::Fma` 2.4%, the scenery's shape checks ~3.5%. No thread is at
a full core, as the player saw (each core at ~75%): the main thread and the
render thread take turns at their hand-off, so the next gains need cuts on
both.

The next cuts, one on each (`itc-two-threads-win-amd64.zip`, for the low-end PC
to measure):

- **Main thread:** the 3.6% in a hash map's code was `MatchTick`'s groups
  (a `std::unordered_map` of vectors made and freed every tick), and the tick's
  product tables (`collecting_`, `current_tick_`, `previous_tick_`) and
  pairing maps allocated a node per product. All are `FlatMap`s now (cleared,
  not freed; the tick tables swapped round), and the groups are lists kept
  between ticks. Pairing unchanged: in two attract races (old and new code,
  `--log_moving_products`) 5,165 unpaired and 161 unlike their neighbors in
  both, not blended and jumps within ~2%.
- **Render thread:** on D3D11 without constant buffer offsets the backend
  copies each block from `Passes::State`'s last copy as it binds
  (`CopiesConstantsAtBind`), so the constants aren't written into the ring
  too; the ring is still written while the draw ID pass records (a dump's
  first frame) or `--watch_draws` reads it. Frames dumped under Wine on the
  Windows 7 path draw as before, on the frames with and without the ring.

On the low-end PC (`itc_065`, race seconds 48-171): the race's mean 45.4 -> 48.0
fps (same reckoning as above). The main thread at 71% of a core (78%), waiting
in 28.4% of its samples (21.8%); frame interpolation's share of it (the
tables, `AfterDraw`, `Note`, `TickProductOf`, the index) ~19.5% -> ~14.3%.
The render thread is the limit again: 92% of a core, waiting in 4.7%; its top
`Passes::State::Draw` 8.9%, `BlendState_ReplayConstants` 7.8%,
`DirectReplayCommands` 3.9%, `memcpy` 2.9% (4.1%), the texture sets 4.3%,
`HeldBuffer` 2.1%; NVIDIA's driver thread 82%, waiting in 40.7%.

### Round thirteen: measuring the render thread (2026-12-04, `d3d11-speedup`)

The goal is 60 fps on the low-end PC with interpolation on (~48 now). This round's
first step only measures: where the render thread's ~19 ms a frame go there,
against this PC's figures for the same phases.

**QueryPerformanceCounter** (1.6% of the low-end PC's render thread, all at one
address in `RtlQueryPerformanceCounter`): **`--log_frame_times` caused it**,
and every low-end PC run so far had that flag on (`itc-profile-samples.bat`).
With it, command 7 (the constants, ~3,000-3,700 a frame in a race) runs a
timed variant (`blend_state.cpp`'s entry for `8258FD48`): four
`steady_clock` reads an upload, ~13,000 QPC calls a frame. Its direct path is
also turned off (`TakesDirect` refuses command 7 then), so every upload goes
through the slower entry. Under Wine with the flag, QPC was ~11% of the render
thread's samples and the constants phase 3.2 M cycles a frame; without it,
QPC ~0% and 1.2 M. At 1.6% of 19 ms for ~13,000 calls, the low-end PC's QPC costs
~25 ns a call: a cheap timer, called too often. Without the flag our render
thread calls QPC ~55-60 times a frame (by `perf -j any_call,u` and the
thread's retired returns): `TextureCache::GetResolveDestination`'s timestamp
per resolve (~25), the frame loop (~18), `ScopedCost` around marking
memcpy's writes (~9, only with info logging), `Renderer_EndFrame`. The main
thread's QPC calls are the frame cap's last 2 ms (`SleepUntil`), which spin
only where there's time to spare. Proposed (not done): leave command 7 on the
direct path when `--log_frame_times` is on, timing the run of commands
instead of each upload; the resolve timestamp from the frame number. The
low-end PC's runs from here on go without `--log_frame_times`.

The tools (all builds):

- **`--log_render_phases`** (`src/debug/render_phases.h`, off by default):
  once a second, each thread's mean cycles a frame (rdtsc; TSC rate logged)
  in each phase. Render thread: wait for tick, replay (the render queue,
  outside what follows), constants (`BlendState_ReplayConstants` with its
  upload, and its frame start), draws (`Passes::DrawIndexed` and `InlineDraw`:
  `ReadState` and `Draw`'s own work), texture sets, backend state (viewport,
  scissor, bias, blend constants, pipeline, vertex and index buffers),
  backend resources (`BindResources`: the textures, samplers and, on the
  Windows 7 path, the constant buffers' maps), backend draws, backend passes
  (target changes), clears and resolves, texture loads, begin frame (the
  backend's frame slot), end passes, present; "other" is the rest. Main
  thread: other (Update and the rest), wait for render (the game's wait for
  the frame in flight), pacing, draw step (the game's Draw step), interpolation
  (`BeforeDraw`, `AfterDraw`, `OnMultiply`, `OnCopy`, the tick's matching).
  Phases nest and count only their own time. With the flag off a scope is a
  load and a branch. On, each change of phase is one rdtsc (~10,000-15,000 a
  frame on the render thread, 34-43 cycles each here, ~70 on a K10): each
  span's read is taken off its phase, and the total logged ("of them the
  timer's own", ~1 M cycles a frame here). On Windows the start-up line gives
  `QueryPerformanceFrequency` (which timer QPC reads).
- **`--profile_samples` with call stacks** (file version 2): while a thread is
  stopped, its context (control and integer registers) and up to 32 KB of its
  stack from `Rsp` are copied, only when `Rsp` is within its TEB's
  `StackLimit`-`StackBase` (a first version read the bounds ahead of time,
  and one thread's `Rsp` was elsewhere: the copy ran off the stack and
  crashed). The stack is unwound after the thread runs again, from the copy,
  with each module's own `.pdata` (read when the module is listed): the
  unwind codes, chained entries, the epilog run when the instruction pointer
  is in one, a frame pointer chain where no entry is found, under an
  exception handler; no `RtlLookupFunctionEntry` or `RtlVirtualUnwind`. At
  most 24 addresses a sample. Each distinct stack is written once (`stack`),
  with counts a second (`k`). Under Wine: 22-24 frames a sample, every sample
  outside our executable reaching a function of ours; the sampler thread at
  5-6% of a core.
- **`samples_report.py`** reads both versions; with stacks it adds, per thread,
  our functions' inclusive costs with the share of that time in each module,
  and each place outside our executable with the nearest two functions of
  ours above it (`--callers N`).

Checked under Wine (`itc-compat.exe`, Windows 7 path, 144 fps cap, attract
race): the sampler's render thread against `perf` (cycles:u) for the same 10
seconds, as shares of the thread's working samples: `Passes::State::Draw`
9.6% and 9.8%, `DirectReplayCommands` 6.1% and 6.5%,
`BlendState_ReplayConstants` 5.8% and 5.7%, `d3d11.dll` (DXVK) 26.6% and
28.1%. DXVK's time by our callers: `Backend::BindResources` and
`ApplyStageResources` 82%, `FlushDraw` and `DrawIndexed` ~12%.

The local figures (Wine, the same run, without `--log_frame_times`; M cycles
a frame, TSC 4.69 GHz, 2,100-2,650 draws a frame): render thread work ~12.4
(frame 31.3 at 150 fps, of it waiting for a tick ~18.5); replay 2.1-2.5,
constants 1.2, draws 2.9-3.4, texture sets 1.0-1.2, backend state 0.4-0.5,
backend resources 2.0-2.4, backend draws 0.5, backend passes 0.05, clears and
resolves 0.09, begin frame 0.13, present 0.02, timer 0.9-1.1. Main thread:
draw step 3.2-3.3, interpolation 1.2-1.3, other 1.5-1.7. (On Linux, Vulkan,
uncapped: render thread 8.2-8.5 in all, replay 2.1, constants 0.85, draws 2.4,
texture sets 0.8, backend state 0.5, resources 0.25, draws 0.7, present 0.2.)

For the low-end PC: `itc-phases-win-amd64.zip` (commit efcc16d3; maps in
`itc_recomp/out/dist/itc-phases-win-amd64-maps/`) with `itc-profile-samples.bat`
now `--renderer=d3d11 --log_level=info --log_fps=true --log_thread_cpu=true
--log_render_phases=true --profile_samples=samples.txt` (no `--log_frame_times`;
`--log_gpu_frame_time` dropped, as it read nothing there).

The low-end PC's run (`itc_066`, 2026-12-04; a player's race, 86 s): 46 fps mean
with the phase timer on (48.0 in `itc_065` without it: the timer costs ~4% of
the render thread, `phases::Enter` and `Leave` 4.2% of its samples). TSC 3.01
GHz. Means over the race, M cycles a frame (entries a frame), against this
PC's (Wine, `w2`, TSC 4.69 GHz), and the time ratio a unit (a draw, an
upload, a frame), the low-end PC over this PC:

| Phase | Low-end PC | ms | Here | Ratio a unit, time |
|---|---|---|---|---|
| render: wait for tick | 5.11 | 1.70 | 20.42 | |
| replay | 12.36 | 4.11 | 1.96 | 8.1x a draw |
| constants | 7.08 (4,154) | 2.35 | 0.89 (2,998) | 8.9x an upload |
| draws | 15.17 (2,637) | 5.04 | 2.79 (2,164) | 7.0x a draw |
| texture sets | 6.51 | 2.16 | 1.04 | 8.0x a draw |
| backend state | 0.41 | 0.14 | 0.43 | 1.2x |
| backend resources | 7.83 (1,654) | 2.60 | 1.99 (1,170) | 4.3x a call |
| backend draws | 3.74 | 1.24 | 0.47 | 10x |
| backend passes, clears | 0.77 | 0.26 | 0.14 | |
| begin frame, texture loads | 1.11 | 0.37 | 0.13 | |
| present | 3.66 | 1.22 | 0.06 | (DXVK here) |
| timer's own | 2.25 | 0.75 | | |
| main: wait for render | 11.23 | 3.73 | 5.43 | |
| draw step | 21.00 | 6.98 | 2.85 | 9.4x a draw |
| interpolation | 17.26 (3,387) | 5.73 | 1.05 (2,177) | 16x a call |
| other (Update) | 16.8 | 5.6 | 1.5-1.7 | |

The render thread's 22 ms: ~20.3 working, of which our own code (replay,
constants, draws, texture sets) 13.8 ms, the backend's D3D11 calls 4.2 ms,
present 1.2 ms, the timer 0.75 ms; 1.7 ms waiting for the main thread. Our
code runs ~7-9x slower a draw than here (in time; ~4.5-5.7x in TSC cycles);
the D3D11 calls 4-10x. The main thread works ~18.3 ms of its 22 (waits 3.7 ms
for the render thread): it is nearly the limit too. Its interpolation is the
outlier, 16x a call (`FlatMap` lookups, `ProductIndex::Probe`, `AfterDraw`:
table lookups that miss the low-end PC's 512 KB L2, with no L3).

The stacks (render thread, race seconds): ours 72%, ntdll 14.6% (waits 10.5%:
the tick wait 8.2%, present's 2.3%; `ZwReleaseSemaphore` 1.2%, from
`Backend::DrawIndexed`, waking NVIDIA's driver thread; the heap 1.5%,
`operator new`), `nvwgf2umx.dll` 6.8% (`EndFrame` 30%, `BindResources` 27%,
`DrawIndexed` 12%), `d3d11.dll` 4.7% (`ApplyStageResources` 45%,
`BindResources` 18%, `FlushDraw` 17%), GDI32 1.4% (present). So the driver and
runtime take ~13% of the render thread, ~2.9 ms. NVIDIA's own submission
thread (`t2012`) uses 79% of a core (40% of its samples waiting): with the
render thread (88%), the main thread (79%) and the game's two worker threads
(18%, 12%), the four cores are ~2.8 busy.

For 60 fps both threads need 16.7 ms: the render thread ~-3.6 ms (-18%), the
main thread ~-1.6 ms. Estimates:

- Constants once a frame (one upload of the frame's constant blocks, bound by
  offset, instead of mapping up to four buffers a draw): the constant phase
  (2.35 ms) mostly stays (it's the blend), the backend's resources (2.6 ms,
  the driver's part ~1.4 ms) drop maybe 1-1.5 ms. Render thread only.
- Splitting the render thread (work out / D3D11 submit): moves ~5.8 ms
  (backend calls and present) off it, render ~14.5 ms, but then the main
  thread (18.3 ms) limits: ~55 fps, and the spare core is NVIDIA's thread's.
- The tick replay (`docs/archived_docs/tick-replay.md`): on in-between frames, skips the
  game's Draw step (7 ms on the main thread) and most of our draws' work out
  (replay, draws, texture sets, ~11 ms on the render thread); the only one
  that frees both threads enough for 60, and the most work.
- Cheaper for the main thread: interpolation's lookups made cache-friendly
  (16x here against ~7x for the rest says it's memory, not instructions);
  ~5.7 ms there, -2-3 ms if brought to the ~8x of the rest.

Next, proposed: interpolation's lookups on the main thread and constants once a
frame on the render thread (both small, both measurable with the phase flag),
then the tick replay for the rest.

**The pairing by place and the submit thread** (`itc-submit-win-amd64.zip`,
commits 7db3c443 and 8555bade; the low-end PC's `itc_068`, 2026-12-04, a player's
race, phase timer and sampler on): 48.8 -> 54.2 fps (`itc_067` -> `itc_068`,
seconds with 40+ frames). Means, M cycles a frame: the main thread's tick plans
8.70 -> 4.23; the render thread's D3D11 calls (backend resources, draws,
passes, present) 16.0 -> 3.2, the render thread's work 58.2 -> 48.8. The
submit thread (`d3d11 submit`) at 30% of a core; NVIDIA's thread 75%; the
machine 88% busy.

Both game threads still wait (main 10.1, render 8.0 a frame), because the
passes alternate: a logic pass's main-thread work (the Update, ~27.5; the Draw
step, ~21; interpolation, ~5.6; the tick plans, ~7.6: ~62) is over twice an
in-between pass's (~27), while the render thread's frames are ~49 each. With
one frame in flight, the render thread draws a logic pass's list while the main
thread runs the in-between pass after it (27 under 49: the main thread waits),
and draws the in-between list during the next logic pass (49 under 62: the
render thread waits). A pair of frames takes the render thread's frame plus
the main thread's logic pass, ~111 (54 fps); 60 needs ~100. Only those two
count: cuts to the main thread's in-between passes, or to the render thread's
frames of in-between lists, are hidden. The tick plans (worked out at the
logic pass's end and needed by its own frame) can't be deferred or moved to
the render thread without lengthening the pair by as much. What would end the
alternation: the threads one more frame apart (a third command list, so the
main thread runs two passes ahead; then each thread's mean counts, ~98 a pair,
~61 fps), or the tick replay with in-between frames made by the render thread
alone (no main-thread pass between ticks: the main thread then has ~100 a
tick for its ~62).

Cuts so far on the critical path: the tick plans (each world matrix decomposed
once, the previous tick's inputs no longer copied, the last camera pair
checked first): under Wine ~0.85 -> ~0.70 M cycles a tick. The rest of the
main thread's logic pass and the render thread's frame have flat profiles on
the low-end PC: `DrawState::Note` ~1,600 cycles a note (~3,500 a frame), its time
in a handful of cache misses each (the index, the entry, the tick's inputs),
as the game's own code between notes evicts the 512 KB L2;
`Passes::State::Draw` with no instruction above 2% of it.
### Round fourteen: the tick replay's constant blocks (2026-12-04, `speedup-misc`)

With `--tick_replay=on` (`itc-tick-replay-c75a13c5`, `itc_069`) the low-end PC's
races averaged 60.9 fps, but some stretches lost ticks (25-28 ticks/s, 15-29
late a second). There the render thread is the limit: 91% of a core, waiting
in 5% of its samples (76% and 25% in the good seconds), and the main thread
waits for it in ~51% of its samples. The other busy threads: NVIDIA's driver
thread (t3644, 82%), our D3D11 submit thread (t624, 36%), XAudio's (~40%).
The tick's own frame took ~30 ms of the 33 ms tick, its largest phase
"backend resources" at ~13 k cycles a bind: `KeepingBackend::BindResources`
itself, 17.5% of the render thread (9.3% in the good seconds).

The cause: the kept frame's maps by constant block (`block_index`,
`pending_patches`, `native/kept_frame.cpp`) hashed the key as
`h ^ (h >> 29)`, which leaves its low bits as they are. MSVC's
`unordered_map` picks a bucket by the hash's low bits (a power-of-two count;
libstdc++ uses primes, so Linux never saw it), and on D3D11 every block is at
a multiple of 256 in the one ring: a tick frame's ~7,000 blocks fell into
1/256 of the buckets, in chains of ~230, the cost growing with the square of
the binds (worst in the busiest scenes). A test under Wine with MSVC's
library: 32 of 8,192 buckets used, 2.07 ms for 7,400 inserts, 0.30 ms mixed.
Now the hash is mixed into the low bits (`base::MixBits`), and the texture
sets' map uses `base::IntHash` rather than MSVC's byte-at-a-time pointer hash.
Under Wine (`itc-compat.exe`, D3D11, `--tick_replay=on`, uncapped attract
races, `--log_render_phases`): backend resources 2,437 -> 731 cycles a bind.
For the low-end PC: `itc-block-hash-e4836870-win-amd64.zip` (with tick replay on
by default).

On the low-end PC (`itc_070`, a different race, so roughly): late ticks 9.1 ->
3.8 a second, seconds under 29 ticks/s 27% -> 10%, the race's mean 58.2 ->
62.2 fps (p10 52 -> 53). `KeepingBackend::BindResources` 17.5% -> 3.4% of the
render thread, and "backend resources" at the same binds a frame (~900)
11.9 -> 6.4 M cycles a frame. But in the slow seconds (64-82) the render
thread's frame stayed ~55 M cycles: "begin frame" went 1.0 -> 4.2, its wait
for the submit thread (`SubmitThread::BeginFrame`). The submit thread waits
in `Present` in 43% of its samples, and NVIDIA's driver thread (82% of a
core) waits in only 15%. So the limit there is now the driver or the GPU (a
Fermi GeForce, which draws the whole scene again on every in-between
frame). Next: `--log_gpu_frame_time` on the low-end PC (`itc-gpu-time.bat`) to
tell which.

### Round fifteen: fewer driver calls on D3D11 without offsets (2026-12-04, `d3d11-driver-calls`)

Round fourteen left the low-end PC's slow stretches with NVIDIA's driver thread
busy (82% of a core). On Windows 7 (no constant buffer offsets) the backend
made more D3D11 calls than best practice wants: every constant block bound
to both stages, and the vertex arena's inline vertices (the HUD, sprites and
other per-frame draws) each sent by `UpdateSubresource` into the
device-local arena, which the runtime and driver copy through memory of
their own and the GPU copies again. Two changes, both only in the D3D11
backend (Vulkan unchanged):

- **Each stage given only its own constant blocks** (c8f76b0d): every vertex
  shader declares b0, b1 and b3 (and the backend's b4), every pixel shader
  b0, b2 and b3, so the vertex stage gets slot 2 null and the pixel stage
  slot 1. The vertex floats' buffer (b1), renamed by a discard on nearly
  every draw, is then bound to one stage instead of two, and so is the pixel
  floats' (b2). Our own count of constant buffer binds doesn't change (36 a
  frame either way: a discard keeps the buffer's pointer, so the bind filter
  sees nothing new); what it saves is inside the driver, which Wine can't
  show. The log now gives the blocks' maps, the bytes they rename and the
  binds every 300 frames (`D3D11: a frame ...`, `--log_level=info`): ~1,900
  maps and ~6.5 MB renamed a frame in an attract race.
- **Inline vertices in a dynamic buffer** (114f410e): measured first, the
  inline uploads are ~99.7% of the arena's per-frame uploads (70-180 a
  frame, ~180-280 bytes each, the same again on each kept frame; ranges
  ~0.2 a frame). The arena tells the backend its inline slots
  (`gpu::Backend::SetStreamRegion`, a no-op on Vulkan), and the D3D11
  backend keeps the first 2 MB of each slot also in a `DYNAMIC` buffer
  (6 MB for three frames), written by `Map(WRITE_NO_OVERWRITE)`
  (`DISCARD` the first time) and bound in the arena's place for those
  offsets (vertices and indices). A slot's bytes there are free once
  `BeginFrame` has waited for its last frame, as the arena's are, so no
  discard is needed on wrap. The submit thread writes all of a frame's
  uploads in a chunk in one map before running the chunk's commands
  (`SubmitThread::WriteStream`; nothing in between reads them): 70-165
  `UpdateSubresource` calls a frame became ~6 maps. An upload past 2 MB, or
  into another frame's slot, goes to the arena as before, and the slot's
  offsets from it on are bound from there that frame (none seen).

Left out: size classes for the discarded block buffers (256 bytes doubling
to 64 KB, mapping the smallest that holds what's written). They cut the
bytes renamed from ~6.5 to ~1.5 MB a frame, but each class is its own
buffer, so a block moving between classes binds again: ~300-550 constant
buffer binds a frame instead of 36. With no way to weigh the two here, they
were dropped. (While testing them the glow smeared at high frame rates;
that turned out to be `main`'s own, the glow's history losing its fade to
16-bit unorm rounding, fixed in f6ecdea3: "The glow's smear at high frame
rates" in `docs/archived_docs/native-renderer.md`.)

Checked under Wine with DXVK (`itc-compat.exe`, `--renderer=d3d11
--d3d11_as_windows_7`): attract races at 144 fps, uncapped, without the
submit thread (each upload its own map: 158 maps a frame) and on the
D3D11.1 path; no errors, every upload in the dynamic buffer, a frame dumped
at race tick 600 the same as `main`'s (mean difference 0.0001, the
in-between amount's timing). A Linux attract race on Vulkan, no errors.
`--log_render_phases`, uncapped, three alternating races each against
`main` (f6ecdea3): 1,112 -> 1,375 fps mean, the render thread 4.43 -> 3.51
M cycles a frame (DXVK pays for each `UpdateSubresource`; how much the
low-end PC's driver gains is for its run to show). For the low-end PC:
`itc-driver-calls-114f410e-win-amd64.zip` with `itc-driver-calls.bat`
(`--log_gpu_frame_time` added to round fourteen's logging).

### Round sixteen: the render thread waits on memory (2026-12-05, `d3d11-driver-calls`)

Round fifteen's low-end PC run (`itc-driver-calls-114f410e`, `itc_071`, a
different race, so roughly): 62.8 fps mean against 62.2, p10 54 against 53,
late ticks 4.0 a second against 3.8. The submit thread's wait at the frame's
start fell (slow seconds 6.0 -> 4.1 M cycles a frame), the driver thread
barely moved (75-81% of a core). `--log_gpu_frame_time` read no timestamps
in races (every frame "not read"), but the GPU isn't the limit: all four
cores are 84-90% busy (driver ~78%, render ~77%, main ~46-63%, XAudio up to
46%, submit ~33%).

In the slow seconds (236-251) the render thread is the limit: it waits in 12%
of its samples (most of that for the submit thread), and the main thread
waits for it in 75%. Its tick frame has ~2,800 draws at ~19,000 cycles each
(draws 7,400, constants ~4,000, binds ~3,800, texture sets 2,700, the rest
~1,350), ~54 M cycles, plus ~15 M of the game's commands between them: ~23
ms of the 33 ms tick, with in-between frames ~15 M and the frame-start wait
~4-8 M; in good seconds the same adds to ~82 M, so a scene ~8% heavier
tips it over. The main thread's work is the same in slow and good seconds
(~55 M cycles a tick: logic 23, the draw step 19, tick plans 6.5,
interpolation 6); it waits ~32 M for the render thread in the slow ones.

The low-end PC takes 4-8 times this PC's cycles for the same phases (here ~1,900
a draw, ~600 a texture set, ~500 a constant upload). On this PC (96 MB of
L3), the render thread at 60 fps has ~63,000 L2 misses a frame (~60 a draw)
and ~270,000 L1 fills; the low-end PC has 512 KB of L2 a core and no L3, so each
such miss there goes to memory. Its share of them, by sampled L2 misses: our
code ~50% (constant blending, `KeepingBackend::DrawKept` and
`BindResources`, `Passes::State::Draw`, texture sets), libc ~23% (`malloc`
and `free`, `memcpy`, `memset`), the Vulkan driver ~24% (on Windows the
submit thread's). By branch sampling of calls, the allocations were the kept
frame's: its `std::unordered_map`s of texture sets and constant blocks
allocated a node for each of a tick frame's thousands, its pending patches a
vector per patched block, and `KeptFrame::Clear` freed them all; every
command recorded also called `memset` to zero its bytes (`vector::resize`).

Done (de77eb9e): the kept frame's maps are `base::FlatMap` (moved from
`blend_state.cpp` to `base/flat_map.h`), its pending patches one pool
with a range per block, its byte buffers grown without zeroing (a command's
bytes zeroed by a constant-size `memset`, inlined). Nothing in it allocates
once grown. Same frames kept (every tick, 0 binds left out, the same
patches), the same frame at race tick 600 under Wine (the difference from
before, 2.7%, is less than two runs of one build, 4.0%). On this PC, two
alternating 60 fps races each (`itc_recomp/tools/render_thread_stat.sh`):
the render thread 7.65 -> 7.2 M cycles a frame (-6%), 20.0 -> 19.3 M
instructions, a bind through the kept frame ~1,120 -> ~710 cycles; L2
misses unchanged (~63,000 a frame), so the rest of them are elsewhere. For
the low-end PC: `itc-kept-frame-de77eb9e-win-amd64.zip` with `itc-kept-frame.bat`.

Then a survey of the render thread's per-draw code for memory misses (six
agents reading one area each with `perf annotate` on L2-miss samples, one
ranking; 26 findings, the report kept outside the repo). Its top five, one
at a time, each checked by frame dumps (`--tick_replay_dump_frames`: an
in-between frame against its tick frame at the same amount, and against the
previous build):

1. **The Windows 7 path's in-between frames** (c47c32ea): each kept block was
   copied into the ring (4 KB strides) and then again by the submit thread;
   now the ring's offsets are still taken (the backend tells blocks apart by
   them) but nothing is written there: an unpatched block's bytes are the
   kept frame's, a patched one's go to one dense buffer. Under Wine: the
   process's L2 misses ~10,000 a frame fewer (~5%), the render thread ~2%.
2. **Kept sources reused** (90fa1c99) once no kept frame holds them, instead
   of a new object (and its vectors grown again) each tick: L2 misses ~3%,
   cycles ~1.5% fewer here.
3. **The kept frame's block lookups**: a last-block-per-slot cache and a
   cached ranges lookup gave nothing here (stashed); the rest of the
   proposal (no hashing at all) wasn't done.
4. **Flat D3D11 texture sets** (de1387a5): views, samplers and each view's
   image and shader view in the set, so a draw reads the set alone.
5. **Kept sources 8 bytes each** (dfac2ecb), a pixel register's values apart
   (40 bytes each before; an in-between frame reads them all).

4 and 5 change nothing measurable here: their data fits this PC's 1 MB of
L2 a core, not the low-end PC's 512 KB, which this PC can't show. For the
low-end PC, all of it: `itc-memory-de1387a5-win-amd64.zip` with
`itc-memory.bat`.

The tools for this, in `itc_recomp/tools/`: `wine_race.sh` (an attract race
under Wine on D3D11's Windows 7 paths), `compare_pfm.py` (two frame dumps'
difference) and `render_thread_stat.sh` (the render thread's cycles,
instructions, L2 misses and L1 fills a frame with the phases' cycles a draw).

### Round seventeen: locked operations and yields (2026-12-06, `d3d11-driver-calls`)

Profiles on this PC only (Linux and Wine, 60 fps attract races), every
thread. Threads are named on Linux too now (`debug::NameCurrentThread`
calls `pthread_setname_np`, but for the process's first thread, whose name
is the process's), the render thread "render thread": the scripts pick the
render and main threads by name (`ITC_THREAD=main` had found none since the
main thread's name changed); `render_thread_stat.sh` takes `ITC_ARGS`.

1. **Constant bookkeeping a word of registers at a time** (44b58c17): the registers written, the sources cleared and a placed
   block's patches by 64-bit masks (most registers have neither a source
   nor are unwritten), into a fixed array (the vector's out-of-line
   `push_back` alone was 1.5% of the render thread). `--tick_replay=check`
   counts the same patches, leftovers and equal blocks as before;
   instructions 19.3 -> 18.6 M a frame (-3.6%), cycles ~-2.5%.
2. **Shader references settled once a replay** (`--defer_shader_refs`, on):
   SetVertexShader's AddRef and Release, a locked compare-and-swap each,
   ~1,400 a tick and 3.5% of the render thread here, all at the `lock
   cmpxchg`. In the render queue's replay the pair is left out where a
   shader with a count above 0 replaces another, and the replay's end
   settles the difference (graphics/device_shaders.h). `--log_shader_ref_threads`
   showed no other thread ever AddRefs or Releases a shader the replay binds
   (90 s, a second race loaded), and the bound shaders' summed counts match
   with the deferral off (less the one bound mid-replay). Three alternating
   pairs: 7.13 -> 6.93 M render thread cycles a frame, the same instructions.
3. **Waits without yield loops.** XAudio's voice lock was taken ~60,000
   times a second, found taken 28% of the time, and the game's spin locks
   yielded at once (~22,000 yields a second); its barrier spun 64 times and
   then yielded ~55 times a wait (~42,000 a second). With a core free a
   yield returns at once; on the low-end PC, with every core busy, each is a
   context switch. Now a spin lock is read until free with a pause (128
   times) before a yield (~20 yields a second), and the barrier sleeps on a
   condition variable each arrival notifies (when someone sleeps; ~440
   sleeps a second). `--log_xaudio_waits` counts them. Here the audio
   threads' CPU is the same (~2% of a core: system time -0.5, user +0.3),
   no silence fills; the gain is for a machine with no core free.
4. **The vertex arena's held-buffer cache** (4f0f443a): 4,096 entries
   instead of 1,024, which ~1,200 objects left colliding into the map:
   `HeldBuffer`'s cycles about halved (under 1% of the render thread).

## Sampling on the player's machine (2026-12-04, `d3d11-speedup`)

To find where the low-end PC's render thread spends its time on the low-end PC itself
(our code, NVIDIA's driver, the D3D runtime, or waits), with nothing to
install there. Wine can't answer that: DXVK stands in for the driver there,
and this PC's caches are far larger.

- **`--profile_samples=<file>`** (Windows only; on Linux it logs that once,
  use `perf` there): a thread of ours (`src/debug/profile_samples.cpp`)
  samples each busy thread about 1,000 times a second
  (`--profile_samples_rate`, at most 1,000: `timeBeginPeriod(1)` and
  `Sleep`): `SuspendThread`, `GetThreadContext`'s `Rip`, `ResumeThread`.
  Nothing between the suspend and the resume allocates, logs or locks (a
  stopped thread may hold the heap's or the loader's lock). Only threads whose
  CPU time grew by 1 ms in the last 250 ms are sampled.
- **The file** (text, appended every 2 s and at quit): the run's start in the
  log's time format, each second's sampling rounds and each thread's CPU
  time, the counts by second, thread and address, every loaded module with
  its exports (to name `ntdll`'s waits and the driver's entries), and thread
  names. Our threads name themselves (`debug::NameCurrentThread`: `the main
  thread`, `native audio`, `host main (window, input)`, `game thread
  <start>`; the render thread is a `game thread 8258DE50`, the one logging
  the renderer's lines). IDs are the log's `t<id>`.
- **The report:** `python3 -I itc_recomp/tools/samples_report.py <samples>
  <map> [--seconds A-B] [--log <log>] [--threads N] [--top N]`, with the same
  build's map (test zips keep theirs in `itc_recomp/out/dist/<name>-maps/`).
  `--log` lists the log's `fps` lines by the samples' second, to pick the
  race. For each thread: samples, CPU time, the share spent waiting, the
  share per module, its top functions in our executable (from the map) and
  the top places in other modules (by nearest export).
- **Reading it:** a sample on the return of `ntdll`'s wait calls
  (`NtWaitForSingleObject`, `NtDelayExecution`, `NtYieldExecution`,
  `NtWaitForAlertByThreadId`...) is the thread waiting; the rest is its own
  work. `nvwgf2umx.dll` is NVIDIA's user-mode driver, `d3d11.dll` and
  `dxgi.dll` the runtime; our `Backend::WaitFrame` or `Present` is the CPU
  waiting for the GPU.
- **`--log_gpu_frame_time`** (`src/gpu/frame_time_log.cpp`): the GPU's time
  a frame, once a second, mean and worst. D3D11: a `TIMESTAMP_DISJOINT`
  query with timestamps at `BeginFrame` and after `Present`, read with
  `DONOTFLUSH` when the slot comes round again, never waited on. Vulkan: two
  timestamps around the frame's command buffer. D3D11's span includes the
  GPU's idle gaps when the render thread feeds it in pieces: well under
  16.7 ms means the GPU isn't the limit; close to the frame time proves
  nothing by itself.
- **Checked under Wine** (2026-12-04, `itc-compat.exe`, Windows 7 path, 30
  fps): the render thread's ranking of our functions matched `perf`'s for the
  same seconds (`Passes::State::Draw`, the replay's direct commands, the
  texture sets, `BindResources`, `VertexArena::HeldBuffer`), its waiting
  share matched its CPU time (9% of a core), and the GPU took 5-7 ms a frame
  under DXVK. The sampler's own cost wasn't measured.
- **The low-end PC's run:** `itc-profile-samples.bat` beside `itc-compat.exe`;
  drive a race for a minute, quit; the log is in `logs\`, `samples.txt` beside
  the executable.

## Windows 7: no C++20 time zones (2026-11-29)

Microsoft's STL loads its time zone database (`get_tzdb()`) from ICU
(`icu.dll`, Windows 10 1903 on), and `utc_clock`'s leap seconds come from
it, so any `clock_cast` through `utc_clock` (`file_clock` to
`system_clock` included) throws on Windows 7. The save screen's
`saves::WrittenAt` did that for the save's date and ended the game as it
listed the saves (the low-end test PC, after choosing the storage device). It now
counts from the file time's 1601 epoch on Windows. Nothing else of ours
uses `clock_cast`, `utc_clock`, `zoned_time` or `get_tzdb`: keep it so.

## Older Windows (since 2026-11-29)

From the low-end test PC on Windows 7 (slow frames, crackling
sound):

- **The frame cap's sleep:** its high-resolution waitable timer needs
  Windows 10 1803; before it, every wait between frames was spun whole, a
  core taken from the game's threads. Now a plain waitable timer with the
  system timer at 1 ms (`timeBeginPeriod`), sleeping until 2 ms before
  (logged once: "frame pacing: no high-resolution timer").
- **The audio thread** (the game's whole mixer) runs at
  `THREAD_PRIORITY_HIGHEST`, so the main and render threads don't hold it
  past its queue (8 frames of 256 samples, ~42 ms, `audio_maxqframes`; a
  silence fill is a crackle).
- **`--log_thread_cpu`** works on Windows (`GetThreadTimes`, threads by
  their log ID `t<n>`, or their description on Windows 10).
- **The swap chain** uses the flip model only on Windows 8 and later (by
  `RtlGetVersion`): Windows 7's Platform Update accepted `FLIP_SEQUENTIAL`,
  but the flip model isn't Windows 7's; it gets the bitblt model.

## Building (on Linux)

Once, the Microsoft CRT and Windows SDK, with
[xwin](https://github.com/Jake-Shadle/xwin) (accepts Microsoft's license;
~1 GB, kept in `itc_recomp/out/`):

```sh
X=itc_recomp/out/tools/xwin-dl/xwin-0.10.0-x86_64-unknown-linux-musl/xwin  # from its GitHub release
$X --accept-license --arch x86_64 --cache-dir itc_recomp/out/tools/xwin-cache \
  splat --use-winsysroot-style --preserve-ms-arch-notation --output itc_recomp/out/xwin-sdk
python3 -I itc_recomp/tools/xwin_case_links.py itc_recomp/out/xwin-sdk rexglue-sdk itc_recomp/src
```

The second step adds links for headers the code includes with another case
than the SDK's files (`ObjBase.h` for `objbase.h`): Windows' filesystem
ignores case. Run it again if a build fails with a Windows header "not
found".

Then:

```sh
cd itc_recomp && cmake --preset win-amd64-cross-release && cd ..
cmake --build itc_recomp/out/build/win-amd64-cross-release -j$(nproc)
```

`cmake/windows-cross.cmake` is the toolchain: `clang`/`clang++` for
`x86_64-pc-windows-msvc` with `-Xmicrosoft-windows-sys-root` (clang-cl's
`/winsysroot`: the SDK's headers after clang's own, and its libraries),
`lld-link`, `llvm-ar` (CMake gives the archiver `ar` arguments) and
`llvm-rc` (resources are preprocessed with `clang++`, so `-I`, not `/I`).
A changed `CMAKE_*_FLAGS_INIT` needs `-U CMAKE_<LANG>_FLAGS` (or a fresh
build directory): the old value stays cached.

The output is `itc.exe` in the build directory (older `rexruntime.dll`,
`SDL3.dll` and `rexgpu-xenos.dll` there are leftovers from the SDK era).

## Testing under Wine

A Wine prefix of our own, so `~/.wine` is left alone; Mono and Gecko
aren't needed:

```sh
export WINEPREFIX=$PWD/itc_recomp/out/wineprefix WINEDLLOVERRIDES="mscoree,mshtml=" \
  XDG_DATA_DIRS=/usr/local/share:/usr/share
B=itc_recomp/out/build/win-amd64-cross-release
G="Z:$(pwd | tr / '\\')\\itc\\Import Tuner Challenge (USA)"
timeout 90 wine $B/itc.exe \
  --native_audio=true --game_data_root="$G" --max_fps=144 \
  --log_fps=true --skip_intro --attract_after_s=1 --replay_filters=false
```

The prefix has Microsoft's `d3dcompiler_47.dll` (`winetricks -q
d3dcompiler_47`, 2026-11-27, a native override): Wine's own is
vkd3d-shader's HLSL compiler, which refuses most of our HLSL
(`docs/d3d11-backend.md`, step 4); `itc_recomp/tools/hlsl_check` compiles
HLSL with it.

The prefix also has DXVK (`winetricks -q dxvk`, 3.2, 2026-11-28): the
D3D11 backend (`--renderer=d3d11`) is tested on it, as Wine's own D3D11
(wined3d) draws some of the course black (`docs/d3d11-backend.md`, step 5).
It replaces Wine's `dxgi.dll` too, which the Vulkan backend doesn't use.

Logs go to `logs/` next to `itc.exe`. The local build folders have an
`itc.toml` of their own with `audio_mute = true` (the user's call,
2026-11-27: test runs launch muted; not the shipped one). The tick
replay runs under Wine with `ITC_WINE=1 itc_recomp/tools/tick_replay.sh`
(the Linux build folder's `saves/` copied next to `itc.exe` first). Wine's own messages (stderr) are
mostly harmless `fixme` lines. To test a package as players get it,
package as below, put it in the game folder and run `wine itc.exe` there
(add `--log_level=info` for logs; without `--game_data_root`, the game's
files are looked for next to `itc.exe`).

A start that logs "native renderer: couldn't start" right after naming
the GPU (2026-10-25, once, with a KDE window rule the user had added; the
next start was fine) is probably the desktop's, not ours.

Test zips, as for Linux:

```sh
name=itc-<label>-win-amd64; D=itc_recomp/out/dist/$name; B=itc_recomp/out/build/win-amd64-cross-release
rm -rf $D $D.zip; mkdir -p $D
cp $B/itc.exe itc_recomp/out/build/win-amd64-cross-release-compat/itc-compat.exe $D/
sed 's/$/\r/' itc_recomp/itc.toml > $D/itc.toml  # CRLF: Windows 7's Notepad needs it
python3 -I itc_recomp/tools/fetch_d3dcompiler.py $D
(cd $D && python3 -I -m zipfile -c ../$name.zip *)
```

## CI

`.github/workflows/build-windows.yml` (2026-10-16) builds as above on
`ubuntu-24.04`: clang 20 from apt.llvm.org (its `bin` directory on `PATH`,
for the plain tool names the toolchain file uses), xwin's splat cached
between runs (~630 MB; the key names xwin's version, bump its `-v1` for a
newer CRT), then the zip with `d3dcompiler_47.dll`. Packaging fails if
`itc.exe` imports one of our DLLs or a runtime DLL (the runtimes are linked
in). It runs on
pushes to `main`, pull requests, by hand, and on `v*` tags, like
`build-linux.yml`; on a tag every build's zip goes on the same release
(`build-linux.yml`, `build-linux-arm64.yml`, `build-windows.yml`,
`build-windows-compat.yml`). A build
takes ~15 minutes: sccache is set up but caches nothing, as it takes
`-Xmicrosoft-windows-sys-root`'s directory for a second input file
("multiple input files" for every compile; clang has no joined form of
the option). Passing the CRT and SDK through `INCLUDE`/`LIB` instead might
fix it; the user was fine with the longer builds (2026-10-16).
`.github/workflows/build-windows-compat.yml` (2026-12-11) is the same for
the zip for older CPUs (the compat preset, `itc-compat.exe` renamed to
`itc.exe` in the zip): a workflow of its own, run in parallel with
`build-windows.yml` on the same triggers, its zip on the same release. First run
checked 2026-10-16: its zip boots and races under Wine from an empty
folder, the runtime DLLs loaded from it (`WINEDEBUG=+loaddll`).
`.github/workflows/manifest-check.yml` (run by hand) checks the Windows
zip's embedded manifests on a real Windows (`windows-latest`): Wine accepts
manifests Windows rejects.

## To do

- The user plays under Wine (keyboard, gamepad, menus, a driven race).
- The frame rate under Wine (above).

## The Windows 7 runner

Test builds run on the Windows 7 test PC without anyone at it (2026-12-17,
the user's setup). `itc_recomp/tools/win7_runner.bat` sits in the game's
folder there and polls a share (mapped as `Z:`, its `ITC\WIN7\RUNNER`
folder; another path as its first argument). `itc_recomp/tools/win7_job.sh`
sends a job from here: `ITC_WIN7_RUNNER=<that folder as mounted here>
win7_job.sh <build folder> <seconds> <job name> [itc flags]`. It copies the
build's files into `inbox\`, with `job_name.txt`, `job_seconds.txt` and
`job_args.txt`, then `READY` last. The runner copies the files next to
itself, runs `itc.exe --first_time_launch=false --log_file=logs\run.log`
with the flags for the seconds given, stops it, and puts the log (and a
crash log) in `results\<job name>\` (`itc.log`), with `runs.txt` saying
whether the game was still running at the end and `done.txt` written last.
`status.txt` says idle or running.

To compare builds or flags, or gather profiling output, a job can carry its
own script: `RUNGAME=<a .bat> win7_job.sh ...` sends it as `rungame.bat`,
which the runner calls instead (the seconds are then only how long
`win7_job.sh` waits). Every job carries `itc_timed.bat`, one timed run:

```bat
set "ARGS=--skip_intro --attract_after_s=1 --replay_filters=false --log_level=info --log_fps=true"
call itc_timed.bat 60 blur
set "ARGS=--skip_intro --attract_after_s=1 --replay_filters=false --log_level=info --log_fps=true --motion_blur=false"
call itc_timed.bat 60 noblur
```

Each run's log goes to `<label>.log` in the results; the script can copy
anything else there through `%OUT%`. Logs and other output are written on
the PC's own disk during the run and moved to the share after it: writing
the log over the share made the game hitch (100-150 ms frames, ~30 in a
minute against 4 with the log local, 2026-12-17), so `--log_file` or
`--profile_samples` pointing into `%OUT%` gives false stalls.
