# Windows builds

The game ships for 64-bit Windows as two zips built from the same code:
`itc-<version>-win-amd64` (`itc.exe`, for CPUs with x86-64-v2) and
`itc-<version>-win-amd64-compat` (the compat build, for older CPUs without
SSSE3 and SSE4, shipped as `itc.exe` too). Both are cross-compiled on Linux
with clang for the MSVC target and Microsoft's CRT and Windows SDK fetched by
xwin, and tested here under Wine (DXVK in the test prefix). There's no
Windows machine to build or debug on. The Windows 7 test PC runs builds
unattended through a polling script (below). On Windows the game draws with
Vulkan by default, or with Direct3D 11 when `itc.toml` says
`renderer = "d3d11"` (see [d3d11-backend.md](d3d11-backend.md)). Windows 7
and later are supported.

## The two builds

| Zip | Preset | Executable built | CPU baseline |
|---|---|---|---|
| `itc-<v>-win-amd64` | `win-amd64-cross-release` | `itc.exe` | `-march=x86-64-v2` (SSSE3, SSE4.1, SSE4.2, POPCNT) |
| `itc-<v>-win-amd64-compat` | `win-amd64-cross-release-compat` (`ITC_COMPAT_CPU=ON`) | `itc-compat.exe`, renamed to `itc.exe` in the zip | `-march=x86-64 -msse3` |

The CPU flags are set in `itc_recomp/cmake/windows-cross.cmake`. The compat
build is for 64-bit CPUs with SSE3 but no SSSE3 or SSE4.1, such as AMD's K10
(Athlon II, Phenom II) and Intel's Pentium D. It doesn't use POPCNT,
CMPXCHG16B or LAHF/SAHF: they were left over from x86-64-v2 when K10's
missing extensions were taken out, nothing needed them (two cold
`std::popcount` calls; the rest was SDL3 and FFmpeg compiled with the flag),
and early 64-bit CPUs lack them. Windows 8.1 and newer need CMPXCHG16B and
LAHF/SAHF themselves, so CPUs without them are limited to Windows 7 x64.
Not yet run on a Pentium D. Each zip has its own
`itcconfig.exe` built for the same baseline. Players pick the zip for their
CPU. There's no start-up check: the wrong zip stops on an illegal
instruction with no message (the user's call).

What the compat build changes (all under `ITC_COMPAT_CPU`, in
`itc_recomp/CMakeLists.txt`):

- No `-msse4.1` (every other x86 build gets it). simde's SSE4.1 and SSSE3
  operations fall back to SSE2 sequences.
- `src/base/simd_compat.h` is force-included into every C++ file. It does
  SSE4.1 operations the way the instruction does where simde's fallback
  gives a different result (`dpps` sums pairs, not in order).
- `src/base/roundeven_compat.cpp` is added.
- Byte swaps that used `pshufb` have SSE2 versions (`guest.h`,
  `native/textures.cpp`, `lifted/vector_helpers.h`'s `ShuffleBytesCompat`
  for the lifted code's shuffle masks). Avoid `simde_mm_shuffle_epi8` in
  new code: simde's fallback for it is a scalar loop on compat.
- Single-precision fused multiply-adds go through `base::Fmadds`
  (`src/base/fmadds.h`): computed in doubles, because `std::fma` runs in
  software on CPUs without FMA.
- The frame cap's last wait yields the core (`SwitchToThread`) instead of
  spinning (`src/frame_pacing/time_step.cpp`).

The SIMD conventions for the three targets (compat SSE2, x86-64-v2, ARM
NEON) are in [performance.md](performance.md).

## What's in the zip

- `itc.exe`: SDL, FFmpeg and the rest are linked in statically. The C and
  C++ runtimes are linked in too (`/MT`, `CMAKE_MSVC_RUNTIME_LIBRARY` in
  the toolchain file), so Windows 7 doesn't need the Universal CRT update.
  CI fails the package if either exe imports a runtime DLL or one of our
  own.
- `itcconfig.exe`: the settings window. On Windows it's plain Win32
  (`itc_recomp/launcher/main_win32.cpp`), not Qt (see [settings.md](settings.md)).
- `itc.toml` with CRLF line endings, because older Notepads show LF-only
  files as one line.
- `d3dcompiler_47.dll`: the D3D11 backend compiles its HLSL with
  `D3DCompile` at run time, and Windows 7 doesn't come with this DLL.
  `itc_recomp/tools/fetch_d3dcompiler.py <dir>` takes the Windows SDK's x64
  copy from the Visual Studio manifest xwin reads, checks it against a
  pinned SHA-256, and unpacks it with `7z`.

At run time the game keeps everything next to the executable: `logs/`,
`saves/`, `cache/` (Vulkan's pipeline cache, D3D11's compiled shaders in
`cache/d3d11_shaders/`) and `itc.toml`. Without `--game_data_root` it looks
for the game's files next to the executable.

## Where Windows differs in the code

Platform code lives behind `_WIN32`. The main places:

- `src/base/os_memory.cpp`: the game's memory blocks use `VirtualAlloc`,
  decommit and recommit, and `K32QueryWorkingSetEx` for the resident-memory
  report.
- `src/helpers/executable.cpp`: the executable's folder.
- `src/frame_pacing/time_step.cpp` (`SleepUntil`): Windows rounds sleeps up
  to the system timer, so the frame cap sleeps on a high-resolution waitable
  timer until 1 ms before the deadline and then spins (or yields, on
  compat). That timer needs Windows 10 1803 or later. On older Windows it
  falls back to a plain waitable timer with `timeBeginPeriod(1)`, sleeping
  until 2 ms before, and logs "frame pacing: no high-resolution timer".
- `src/audio/native_audio.cpp`: the audio thread runs at
  `THREAD_PRIORITY_HIGHEST`, so busy game threads can't hold it past its
  queue (a missed queue is a silence fill, which you hear as crackle).
- `src/saves/saves.cpp`: a save's time is converted from the file time's
  1601 epoch directly. Microsoft's STL loads C++20 time zones (and
  `utc_clock`'s leap seconds) from ICU, which Windows 7 doesn't have, so any
  `clock_cast` through `utc_clock` throws there. Don't use `clock_cast`,
  `utc_clock`, `zoned_time` or `get_tzdb` anywhere.
- `src/base/crash_log_win.cpp`: the crash logger (below).
- Windows Vista (x64, SP2 with the Platform Update for D3D11; `renderer =
  "d3d11"`): the executables import nothing Vista lacks. Microsoft's C++
  library imports Windows 7's `TryAcquireSRWLockExclusive` in its
  `std::mutex` code, so `src/base/vista_imports_win.cpp` defines that
  import's pointer itself: the real function when kernel32 has it, else the
  same atomic bit-set Windows does. The resident-memory report looks up
  `K32QueryWorkingSetEx` at run time (psapi's `QueryWorkingSetEx` on Vista),
  and the frame cap uses `SetWaitableTimer`. Vista's WASAPI refuses the
  resampling flags SDL sets when the device's rate isn't 48 kHz ("The
  parameter is incorrect"), so when the device won't open,
  `src/audio/native_audio.cpp` retries on SDL's DirectSound driver; the
  endpoint line names the driver in use. Before Windows 7 it asks for
  DirectSound before SDL's audio first starts (unless the driver hint is
  already set), since the retry's quit and restart of SDL's audio raced the
  main thread's event pump and crashed on Vista. Check with `llvm-objdump -p`
  after adding Windows calls. Plays on a Vista test PC (D3D11, sound through DirectSound).
- `src/debug/thread_cpu.cpp`: `--log_thread_cpu` uses `GetThreadTimes`.
- The D3D11 backend (`src/gpu/d3d11/`) is built only on Windows. It picks
  the flip model and D3D11.1 features by Windows version (`RtlGetVersion`):
  see [d3d11-backend.md](d3d11-backend.md).

## Crash logs

A crash used to end the log with nothing. `src/base/crash_log_win.cpp` now
writes a final block:

- For an unhandled exception (access violation, illegal instruction, a
  crash in a driver): the exception code, the module and offset, the
  address for an access violation, and the thread's stack.
- For `abort()` and `std::terminate`: the stack that called it, plus
  `what()` for an uncaught C++ exception.
- Under either, the version and the build, named as the zips are:
  `crash: itc v0.9.20 win-x86-xp (32-bit)` (or `win-amd64-compat`,
  `win-amd64`). Logs from v0.9.20 and earlier don't have it.
  The version is read when CMake configures (`cmake/version.cmake`), so
  configure again before building a zip to hand out.

Each of our threads installs the handlers when it starts, because
Microsoft's runtime keeps the terminate handler per thread. The C runtime's
invalid-parameter and pure-call handlers are set as well. With logging off
(the shipped `itc.toml`), the block goes to `logs\crash.log`.

- The start-up line `system: Windows <ver> build <n>; <CPU> (<n> logical
  CPUs)` identifies the machine in logs sent in by others.
- The linker writes a map next to the executable (`itc.map` or
  `itc-compat.map`). It isn't shipped. `itc_recomp/tools/crash_names.py
  <map> <log or offsets>` names the `itc.exe+0x...` offsets in a crash log,
  or the "Fault offset" Event Viewer gives. The map must come from the same
  build, so keep it with any zip you hand out for testing.
- `--crash_test=access|abort|terminate|thread` (empty by default) crashes on
  purpose at start-up, to check the logger.

## Building on Linux

Do this once: fetch Microsoft's CRT and Windows SDK with
[xwin](https://github.com/Jake-Shadle/xwin). This accepts Microsoft's
license and takes about 1 GB under `itc_recomp/out/`. CI uses xwin 0.10.0.

```sh
X=<xwin 0.10.0 binary, from its GitHub release>
$X --accept-license --arch x86_64 --cache-dir itc_recomp/out/tools/xwin-cache \
  splat --use-winsysroot-style --preserve-ms-arch-notation --output itc_recomp/out/xwin-sdk
python3 -I itc_recomp/tools/xwin_case_links.py itc_recomp/out/xwin-sdk itc_recomp/src
```

`xwin_case_links.py` adds symlinks for names that our code, or the CRT's
libraries, spell with a different case than the SDK's files (`ObjBase.h`,
`Advapi32`). Windows ignores case; Linux doesn't. Run it again whenever a
build fails because a Windows header or library isn't found.

Then build:

```sh
cd itc_recomp && cmake --preset win-amd64-cross-release && cd ..
cmake --build itc_recomp/out/build/win-amd64-cross-release -j$(nproc)
# the compat build:
cd itc_recomp && cmake --preset win-amd64-cross-release-compat && cd ..
cmake --build itc_recomp/out/build/win-amd64-cross-release-compat -j$(nproc)
```

`itc_recomp/cmake/windows-cross.cmake` is the toolchain file. It uses
`clang`/`clang++` targeting `x86_64-pc-windows-msvc` with
`-Xmicrosoft-windows-sys-root` pointed at the xwin output (`XWIN_DIR`,
default `itc_recomp/out/xwin-sdk`). It links with `lld-link` and uses
`llvm-ar`, `llvm-ranlib`, `llvm-rc` and `llvm-mt`, all called by their plain
names, so LLVM's `bin` directory must be on `PATH`. Both presets turn on
ThinLTO (`ITC_WIN_LTO`, kept separate from Linux's `ITC_LTO` because
`lld-link` takes different cache options). If you change
`CMAKE_*_FLAGS_INIT`, also pass `-U CMAKE_<LANG>_FLAGS` or use a fresh build
directory, because the old value stays cached. Old `rexruntime.dll`,
`SDL3.dll` or `rexgpu-xenos.dll` files in a build directory are leftovers
and can be ignored.

## Testing under Wine

Use a Wine prefix of our own, `itc_recomp/out/wineprefix`, so `~/.wine` is
left alone:

```sh
export WINEPREFIX=$PWD/itc_recomp/out/wineprefix WINEDLLOVERRIDES="mscoree,mshtml=" \
  XDG_DATA_DIRS=/usr/local/share:/usr/share
B=itc_recomp/out/build/win-amd64-cross-release
G="Z:$(pwd | tr / '\\')\\itc\\Import Tuner Challenge (USA)"
timeout 90 wine $B/itc.exe --native_audio=true --game_data_root="$G" --max_fps=144 \
  --log_fps=true --skip_intro --attract_after_s=1 --replay_filters=false
```

What the test prefix contains (it lives outside git; set it up again if it's
lost):

- Microsoft's `d3dcompiler_47.dll` (`winetricks -q d3dcompiler_47`, a native
  override). Wine's own is vkd3d-shader's HLSL compiler, which refuses most
  of our HLSL. `itc_recomp/tools/hlsl_check` compiles HLSL with it.
- DXVK (`winetricks -q dxvk`). Test the D3D11 backend on DXVK: Wine's own
  D3D11 (wined3d) draws parts of the course black. DXVK also replaces
  `dxgi.dll`, which the Vulkan backend doesn't use. DXVK has every D3D11.1
  and Vulkan feature, so use `--d3d11_as_windows_7` and
  `--d3d11_feature_level` to exercise the lower paths. Even then, DXVK
  doesn't enforce the lower levels' rules.

`itc_recomp/tools/wine_race.sh <seconds> [flags]` runs an attract race of
the compat build (`itc-compat.exe`, or `ITC_EXE=...`) under Wine on D3D11's
Windows 7 paths, then prints the log path, the error count and the seconds
spent at 30 ticks a second. Logs go to `logs/` next to the exe. The local
build folders keep an `itc.toml` of their own with `audio_mute = true`, so
test runs launch muted (never set this in the shipped file). Wine's stderr
is mostly harmless `fixme` lines.

Under Wine, an attract race can start in one of two ways from run to run.
When you compare frame dumps between builds, pair runs that started the
same way (`itc_recomp/tools/compare_pfm.py` diffs two dumps).

To test a package the way players get it, unzip it into the game folder and
run `wine itc.exe` there (add `--log_level=info` to get logs).

`.github/workflows/manifest-check.yml` (run by hand) checks the Windows
zip's embedded manifests on a real Windows runner (`windows-latest`). Wine
accepts manifests that Windows rejects.

## No ray tracing or enhanced renderer in the compat and 32-bit builds

They're for old PCs, so the ray tracing renderer, the enhanced one and FSR are left
out of them (CMake's `ITC_ENHANCED_RENDERING`, forced off there): none of their files
are compiled, nor their parts of the shared code, their flags and their launcher
settings. New code for them in a shared file goes under
`#if defined(ITC_ENHANCED_RENDERING)`. CI takes their settings out of those zips'
`itc.toml` too, or each would be logged as unknown: they're all in the block that
starts with "# Ray tracing (renderer", up to its first empty line.

Logic mods are left out of the same builds, the same way (`ITC_MODDING_ENABLED`, `src/mods/`
and the launcher's Mods tab): the functions mods can replace call our own directly there
(`ITC_MODDABLE`, `src/mods/mod_table.h`), and with no F1 panel either, Dear ImGui isn't
built. Their settings are the `itc.toml` block that starts with "# Logic mods:" and
`mod_options`.

## Test zips

```sh
name=itc-<label>-win-amd64; D=itc_recomp/out/dist/$name; B=itc_recomp/out/build/win-amd64-cross-release
rm -rf $D $D.zip; mkdir -p $D
cp $B/itc.exe $B/itcconfig.exe $B/openxr_loader.dll $D/
itc_recomp/tools/package_licenses.sh $D --crlf
sed 's/$/\r/' itc_recomp/itc.toml > $D/itc.toml
python3 -I itc_recomp/tools/fetch_d3dcompiler.py $D
(cd $D && python3 -I -m zipfile -c ../$name.zip *)
```

`openxr_loader.dll` is OpenXR's loader, which the VR renderer opens
([vulkan-vr.md](vulkan-vr.md)): Windows has none of its own. The normal build makes it from the
`OpenXR-SDK` submodule (`cmake/thirdparty.cmake`); the compat and 32-bit builds have no VR and
don't ship it.

For a compat test zip, take `itc-compat.exe` and `itcconfig.exe` from
`itc_recomp/out/build/win-amd64-cross-release-compat` and name the exe
`itc.exe`, as CI does. Keep the matching `.map` file next to the zip in
`itc_recomp/out/dist/` so crash logs can be named.

## The Windows 7 runner

The Windows 7 test PC (the low-end test PC: an older AMD quad core, a Fermi
GPU) runs test builds with nobody at it:

- `itc_recomp/tools/win7_runner.bat` sits in the game's folder there and
  polls a share every 10 s. By default it polls `Z:\ITC\WIN7\RUNNER`;
  another path can be given as its first argument.
- From here, `itc_recomp/tools/win7_job.sh` sends a job:

  ```sh
  ITC_WIN7_RUNNER=<the share's RUNNER folder, as mounted here> \
    itc_recomp/tools/win7_job.sh <build folder> <seconds> <job name> [itc flags]
  ```

  The share's mount path on this PC isn't in the repo. It's in Claude's
  memory; otherwise ask the user.
- The script copies the build's files into `inbox\` along with
  `itc_timed.bat`, `job_name.txt`, `job_seconds.txt` and `job_args.txt`,
  and writes `READY` last. The runner copies the files next to itself and
  runs `itc_timed.bat`, which starts `itc.exe --first_time_launch=false
  --log_file=logs\<label>.log <flags>` for the given seconds and then kills
  it.
- Results land in `results\<job name>\`: `<label>.log`, `<label>-crash.log`
  if there was a crash, `runs.txt` (whether the game was still running at
  the end), and `done.txt` (written last). `status.txt` says idle or
  running. `win7_job.sh` waits for `done.txt` and lists the results.
- A job can carry its own script: `RUNGAME=<a .bat> win7_job.sh ...` sends
  it as `rungame.bat`, and the runner calls that instead. The script makes
  several timed runs with `set "ARGS=..." & call itc_timed.bat <seconds>
  <label>` and can copy other files to `%OUT%`. The seconds given to
  `win7_job.sh` then only set how long it waits.
- Logs are written to the PC's own disk during the run and moved to the
  share afterwards. Writing the log over the share made the game hitch, so
  don't point `--log_file` or `--profile_samples` into `%OUT%`.

## Profiling on Windows

- `--profile_samples=<file>` (empty by default; `--profile_samples_rate`,
  1000) samples every busy thread's instruction pointer and call stack
  about 1,000 times a second, with nothing to install
  (`src/debug/profile_samples.cpp`; it works on Linux too).
  `python3 -I itc_recomp/tools/samples_report.py <samples> <map> [--seconds
  A-B] [--log <log>]` reports each thread's time by module and function. A
  sample sitting on the return of one of `ntdll`'s wait calls means the
  thread was waiting. `nvwgf2umx.dll` is NVIDIA's user-mode driver.
- `--log_render_phases`, `--log_thread_cpu` and `--log_gpu_frame_time`
  (all off) log the render thread's phases, each thread's CPU use, and the
  GPU's frame time. See [performance.md](performance.md).
- `itc_recomp/tools/profile_compat.sh` runs `perf` on `itc-compat.exe`
  under Wine and names the hot functions with the map.
  `itc_recomp/tools/render_thread_stat.sh` gives the render thread's
  cycles, instructions and cache misses per frame.
- Wine can't stand in for the low-end test PC: DXVK takes the driver's
  place, and this PC's caches are much larger. Find slow paths here under
  Wine, and read the test PC's logs only for results.

## Performance notes that still hold

- The low-end test PC is CPU-bound in races, with every core busy (the
  render thread, NVIDIA's driver thread, the main thread, XAudio's two
  mixing threads). On a machine with no free core, each yield is a context
  switch. So XAudio's spin locks spin with `pause` before they yield, and
  its barrier sleeps on a condition variable instead of yield-looping
  (`src/threads/spin_locks.cpp`, `src/xaudio/engine.cpp`;
  `--log_xaudio_waits` counts the waits).
- MSVC's `unordered_map` picks a bucket from the hash's low bits. libstdc++
  uses prime bucket counts, so Linux never shows the problem. Keys aligned
  to 256 bytes all fell into a few buckets. Hash integers and pointers with
  `base::IntHash`/`base::MixBits` (`src/base/int_hash.h`), not `std::hash`
  or `h ^ (h >> n)`.
- `thread_local` costs several dependent loads on Windows. Keep it off hot
  paths.
- D3D11 has three settings for weak CPUs, all on by default:
  `--d3d11_submit_thread` (the context's calls made on a thread of their
  own), `--d3d11_sized_constant_blocks` (on the Windows 7 path, each draw's
  constant blocks in a buffer sized to what was written), and
  `--d3d11_wait_without_flush`. See [d3d11-backend.md](d3d11-backend.md).
- D3D11 compiles each shader the first time it's used. On the low-end test
  PC a merged course or car shader takes about a second. Compiled shaders
  are cached in `cache/d3d11_shaders/`, keyed by the HLSL text, so every
  new build compiles them again.

## The 32-bit build (Windows XP)

`win-x86-cross-release` (`ITC_WIN_X86=ON`, with `ITC_COMPAT_CPU`'s SSE2
paths) builds `itc.exe` and `itcconfig.exe` for 32-bit Windows, for Windows
XP SP3: i686 with SSE3 (`-march=prescott -mfpmath=sse`), linked
`/LARGEADDRESSAWARE` and with subsystem version 5.01 (XP refuses higher).
Everything for it is behind `ITC_WIN_X86` (CMake, `#if defined(ITC_WIN_X86)`
or a 32-bit x86 test), so the other builds are unchanged. It has been
played on the XP test PC.

- **Fetch the x86 CRT and SDK** once, into their own folder (the toolchain
  file's default for this build):
  `$X --accept-license --arch x86 --cache-dir itc_recomp/out/tools/xwin-cache splat --use-winsysroot-style --preserve-ms-arch-notation --output itc_recomp/out/xwin-sdk-x86`,
  then `xwin_case_links.py` on it. FFmpeg's config for it is
  `thirdparty/ffmpeg-config/windows-x86` (`tools/ffmpeg_config.sh windows-x86`).
- **Direct3D 9 only.** The Vulkan backend isn't built (it keeps 64-bit
  Vulkan handles in pointers) and neither is D3D11 (XP has none); any
  `renderer` setting gets D3D9, and itcconfig offers only it. The shaders'
  bytecode is compiled in ([d3d9-shaders.md](d3d9-shaders.md)), so no
  `d3dcompiler` DLL is needed; one missing from it is compiled with
  `d3dcompiler_43` (the DirectX End-User Runtime, June 2010).
- **XP's missing imports.** `src/base/xp_imports_win.cpp` takes the place
  of `vista_imports_win.cpp`: it defines the import pointers of what XP
  lacks (SRW locks, condition variables, InitOnce, the locale-name
  functions, file information by handle, `GetTickCount64`, bcrypt's random
  numbers, DWM), each resolving to the real function where Windows has it
  and to an XP version otherwise. `itc_recomp/tools/check_xp_imports.py
  <exe>...` checks an executable's header, DLLs and a list of Vista-and-later
  functions; CI runs it. Its list can't be complete: XP names a missing
  function when it refuses to start the program; add it to both.
- **Sound.** The device is opened at 16 bits (`native_audio.cpp`): SDL
  would hand DirectSound float samples, which a sound card's XP driver took and
  played blown out. Before Windows 7 the game uses SDL's DirectSound driver.
- **32-bit fixes**: 128-bit math in `base/uint128.h` (`unsigned __int128`
  where there is one), the 64-bit double conversions in `base/convert.h`, the
  crash log's stack (frame pointers, often short), no `--profile_samples`,
  `VectorMaskL`/`R` aligned to 16 (i386 doesn't align large arrays as x86-64
  does; an unaligned SSE load shows as a read of `0xFFFFFFFF`).
- **Testing under Wine**: `itc_recomp/out/wineprefix-xp` reports Windows
  XP (`HKCU\Software\Wine\Version = winxp`), so the version checks take
  their XP paths; Wine still has every newer function, so only
  `check_xp_imports.py` and a real XP machine test the imports.
- itcconfig's manifest is `launcher/itcconfig_x86.manifest` (x86, XP's
  `trustInfo` form): the amd64 one stopped it with "the application
  configuration is incorrect".

## CI and releases

All workflows are in `.github/workflows/`:

| Workflow | Runner | Builds | Zip |
|---|---|---|---|
| `build-linux.yml` | `ubuntu-latest`, `ubuntu:22.04` container | `linux-amd64-release` | `itc-<v>-linux-amd64` (`itc`, `itcconfig`, `itcprogress.so`, `itc.toml`, `mods/`) |
| `build-linux-arm64.yml` | `ubuntu-24.04-arm`, `ubuntu:22.04` container | `linux-arm64-release` | `itc-<v>-linux-arm64` ([arm-port.md](arm-port.md)) |
| `build-windows.yml` | `ubuntu-24.04` | `win-amd64-cross-release` | `itc-<v>-win-amd64` |
| `build-windows-compat.yml` | `ubuntu-24.04` | `win-amd64-cross-release-compat` | `itc-<v>-win-amd64-compat` |
| `build-windows-xp.yml` | `ubuntu-24.04` | `win-x86-cross-release` | `itc-<v>-win-x86-xp` (below, "The 32-bit build") |
| `build-server.yml` | `ubuntu-latest` and `ubuntu-24.04-arm`, `ubuntu:22.04` containers | `itc_recomp/server`, and runs its tests | `itc-server-<v>-linux-amd64` and `-linux-arm64` (`itc_recomp/tools/package_server.sh`; [multiplayer-server.md](multiplayer-server.md)) |
| `manifest-check.yml` | `windows-latest` | (by hand) checks a Windows zip's manifests | none |

- The six build workflows run on pushes to `main`, on `v*` tags, on pull
  requests, and by hand. `<v>` is the tag name, or the short commit hash
  otherwise. Every run uploads its zip as an artifact.
- A newer push to the same branch or pull request cancels the older runs
  still going (`concurrency`), so only the newest commit's builds finish.
  Tags' runs are never canceled.
- The Linux jobs build inside Ubuntu 22.04, so the binary needs glibc 2.35
  at most. They install clang 20 from apt.llvm.org and configure with
  `clang-20`/`clang++-20` by name (jammy's clang 14 package would otherwise
  replace `/usr/bin/clang`). The package step fails if `itc` needs a
  library the zip doesn't carry. `itcconfig` needs the system's Qt 6, on
  purpose.
- The Windows jobs install clang 20 with LLVM's `bin` on `PATH`, cache
  xwin's output (key `xwin-0.10.0-splat-v1`; bump the `-v1` to get a newer
  CRT), run `xwin_case_links.py`, build, check the imports, and fetch
  `d3dcompiler_47.dll`. sccache is set up, but it caches nothing
  for these builds (v0.9.26's logs: 0 of 1,478 compiles, "Can't handle
  UnknownFlag arguments with -Xclang", for flags CMake adds), so each one
  compiles everything. It may also read the `-Xmicrosoft-windows-sys-root`
  directory as a second input file (the finding when CI was set up).
- **Releases:** pushing a `v*` tag (`vX.Y`, `vX.Y.Z`, `vX.Y.Z.W`, or with a
  letter such as `v0.9.2b`) makes all the build workflows attach their zips
  to one GitHub release with generated notes. Replace those notes with
  short ones for players: the title "vX.Y.Z: <summary>" and a couple of
  bullet points naming the changes. Ask the user before pushing a tag.
- Linux zips from `v*` tags are fully stripped (`strip --strip-all`: no
  debug info or symbol table; the dynamic symbols stay because loading
  needs them). Stripping doesn't change speed. Artifacts from other runs,
  local builds and test zips keep their symbols. The Windows zips aren't
  stripped, and their maps aren't shipped.
- The version in the window title comes from `git describe --tags --always
  --dirty` (`itc_recomp/cmake/version.cmake`).

## Left to do / known limits

- Nothing is checked on real Windows 10 or 11 beyond `manifest-check.yml`.
  Windows 7 is checked only through the runner, and the compat build only
  on the low-end test PC.
- The D3D11 paths at feature levels 10_x haven't run on a real Direct3D
  10-class GPU or on WARP ([old-hardware.md](old-hardware.md)).
- Wine's frame rates aren't players' frame rates: under Wine the game runs
  well below native Linux, and how much of that is Wine wasn't measured.

History: [archived_docs/windows.md](archived_docs/windows.md) (the
SDK-era build, the low-end test PC's speedup rounds one to seventeen, and
the measurements behind them).
