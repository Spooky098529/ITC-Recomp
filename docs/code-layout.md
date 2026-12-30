# Code layout

The game is a native C++ program (`itc`, plus the settings window
`itcconfig`) built only from our own sources in `itc_recomp/src/` and a few
third-party submodules. No recompiled code and no ReXGlue SDK are built.
Every function of the game that runs is one of two kinds. A **hand port**
is plain C++ written for its subsystem. A **lifted** function is
register-level C++ that `itc_recomp/tools/lift.py` translated from the
recompiled code in `itc_recomp/generated/`. The two kinds call each other
directly where they can, and otherwise by the game's 32-bit address through
one dispatch table. The game's objects still use the 360's layout (32-bit
addresses, big-endian) in most places. All of that memory is host memory
that `src/guest.h` reaches (see [memory.md](memory.md)). Kernel and XAM
imports are answered by our own code (`src/imports/`, `src/threads/`,
`src/memory/`). Some areas have no system behind them on PC (Xbox Live,
voice, achievements), so their imports just get fixed answers.

## The tree

Build files: `itc_recomp/CMakeLists.txt` (C++23; the sources are listed by
hand, except `src/lifted/*.cpp`, `src/draws/*/*.cpp` and
`src/native/scene/*.cpp`, which are globbed), `itc_recomp/CMakePresets.json`
(the release presets turn on ThinLTO, `ITC_LTO`) and `itc_recomp/cmake/`
(`thirdparty.cmake`, `ffmpeg.cmake`, `version.cmake`, and the
`windows-cross.cmake` and `linux-arm64-cross.cmake` toolchains).

Other folders in `itc_recomp/`:

| Folder | What it holds |
|---|---|
| `src/` | The program (below). |
| `generated/` | The recompiled code: the reference and the tools' input. Not built. |
| `schema/` | The game's types as TOML, one file per area (below). |
| `thirdparty/` | Submodules (below), and `ffmpeg-config/`. |
| `tools/` | Scripts (below). |
| `launcher/` | `itcconfig`: Qt 6 on Linux (`main_qt.cpp`), Win32 on Windows (`main_win32.cpp`). See [settings.md](settings.md). |
| `unit_tests/` | The physics' unit tests, built with `-DITC_UNIT_TESTS=ON` ([unit-tests.md](unit-tests.md)). |
| `tests/` | `itc_xma_check` and `itc_movie_check` (`EXCLUDE_FROM_ALL`). |
| `coverage/` | Data the tools write and read: `static_map.tsv`, `type_map*.tsv`, `e5_movable.tsv`, and `seen_in_play.txt` (left over from the old coverage build). |
| `pad_recordings/` | Recorded pad input for replays ([testing.md](testing.md)). |
| `itc.toml` | The settings that ship to players ([settings.md](settings.md)). |
| `itc_functions.toml`, `itc_manifest.toml` | Inputs to the recompiler that produced `generated/`. Not used by the build. |

### `itc_recomp/src/`

Infrastructure:

| Folder or file | What it holds |
|---|---|
| `app/` | `main.cpp` (flags, paths, logging, memory, SDL, the game's main thread, the host event loop), `start_up.cpp`, hotkeys, starting the launcher. |
| `base/` | Our own base library: flags (`flags.h`), logging (`log.h`), hashes (`hash.h`, xxHash), host memory (`os_memory.h`), float modes, FMA helpers, SIMD compatibility (`simd_compat.h`, `neon_sse.h`), the Windows crash logger. |
| `guest.h`, `guest_code.h` | Access to the game's memory by 32-bit address, and what lifted code needs (the image's layout, the global lock, the timebase). See [memory.md](memory.md). |
| `memory/` | The allocation layer, the host blocks, handles and blobs, kernel variables. See [memory.md](memory.md). |
| `image/` | The image's `.rdata` and `.data`, compiled in. |
| `lifted/` | The lifted functions and their runtime (below). |
| `hooks/` | The hand ports' dispatch table entries (`ITC_NATIVE_ENTRY`) and their register steps, one file per area or service; also `direct_calls.cpp` (`lifted::TryDirect`). |
| `imports/` | Our answers to the kernel and XAM imports (`native_imports.h`), looked up by `lifted::Import`. |
| `threads/` | Our threads, events, critical sections, spin locks and TLS for the game. |
| `helpers/` | Small plain-C++ pieces: clocks (the 50 MHz performance counter, `GetTickCount`), strings, time, console settings. |
| `user/` | Hardcoded answers about the signed-in user, the profile and the network. |
| `display/` | The display's answers to the game, and gamma. |
| `schema/` | The views `tools/schema_gen.py` generates from `itc_recomp/schema/` (`view.h`, `types.h`, one header per area). Don't edit them by hand. |
| `mods/` | Logic mods: the table of functions they can replace (`mod_table.h`), the loader, the API's functions (`api_functions.cpp`), their options and the window for them (`options.*`, `overlay.*`; drawn by `native/overlay_draw.*`). What mods are built against is `itc_recomp/mod_sdk/`, with the examples. |
| `debug/` | Diagnostics behind flags: the state digest, frame state diffs, render phases, slow frames, thread CPU use, profile samples, image dumps. |
| `harnesses/` | The old per-function harnesses. Still in the tree but **not built** (`ITC_NO_HARNESSES`). |

Rendering ([renderer.md](renderer.md), [draws.md](draws.md),
[textures.md](textures.md), [shaders.md](shaders.md)):

| Folder | What it holds |
|---|---|
| `gpu/` | `gpu::Backend`, with `vulkan/` and `d3d11/` ([d3d11-backend.md](d3d11-backend.md)). |
| `native/` | The renderer: window, buffers, textures, the render thread, generated shader headers, `scene/` (the render-thread programs for each system). |
| `draws/` | The game-thread side of our draws: course, cars, shadows, sprites, UI, post, frame, and the draw order (`draw_order.*`, in place of the game's render queue; entries in `hooks/draw_order.cpp`). |
| `render/` | The renderer's state between draws. |
| `graphics/` | What's left of the game's graphics library, as hand ports: resources (textures and surfaces), the default render target and depth surface (`default_surfaces.h`), the video output's device lock. The render queue is now `draws::DrawOrder`; its pass lists' pointer vector moved to `models/ptr_vector.*`. The library's device is only a zeroed block with its default surfaces (`hooks/video_mode.cpp`); the setters the game still calls do nothing (`hooks/graphics_dropped.cpp`), and what only dead lifted code names stops the program, named (`hooks/graphics_unreached.cpp`). |
| `interpolation/` | Only the rigid-transform math is left (`transform.h`). |

Everything else is game logic, one folder per subsystem as the function
tables split it. These are the hand ports. Examples: `car_physics/`,
`collision/`, `track_collision/`, `vehicle/`, `race_world/`, `race_states/`,
`ai_drivers/`, `cameras/`, `camera_modes/`, `framework/`, `app_states/`,
`game_modes/`, `title_screen/`, `tuning_screen/`, `type2_mode/`,
`ui_movies/`, `sprites/`, `strings_and_font/`, `c_runtime/`, `std_string/`,
`std_list/`, `archive/`, `file_layer/`, `game_data/`, `saves/`,
`save_screen/`, `xaudio/`, `xact/`, `car_sounds/`, `audio/` (our output and
XMA, [audio.md](audio.md)), `movies/` ([movies.md](movies.md)), `input/` and
`action_mappers/` ([input.md](input.md)), and `frame_pacing/` and `replays/`
(the tick, delta time: [delta-time.md](delta-time.md)). To see the whole
list, run `ls itc_recomp/src`. A folder's name usually matches its table in
`docs/functions/` (`car_physics/` goes with `car-physics.md`) and its schema
file (`schema/car-physics.toml`).

## How a hand port is put together

1. **Plain C++** in the area's folder. It takes parameters and, where the
   area's objects are host structs, C++ pointers. It reads the game's
   objects through the schema's views or `guest::Load*` and `Store*`.
2. **An entry** in `src/hooks/<area>.cpp`:

   ```cpp
   ITC_NATIVE_ENTRY(820B8CE0, ITC_FLAG(native_vehicle_accessors)) {
     ctx.r3.u64 = uint32_t(ContactOtherObject(ctx.r3.u32));
   }
   ```

   This defines `lifted::entry::e820B8CE0(const lifted::Args&)` and
   registers it in the dispatch table under `0x820B8CE0`. `ctx` is
   `lifted::Regs` (`src/lifted/regs.h`): a register view that holds only
   what a call carries (r1, r3 to r10, r13, f1 to f13, lr, ctr). The flag
   argument is **no longer read**, because there's no recompiled code to
   fall back to. The ~200 `--native_<area>` flags still exist, all `true`
   by default, and some bodies still check theirs. Variants:
   `ITC_NATIVE_ENTRY_ALWAYS`, `ITC_KERNEL_ENTRY` (a thread's start
   routine), and `ITC_DIRECT_ENTRY` (an entry that's called directly but
   not registered, for ports that lifted originals call by a constant
   address). All of them are in `src/hooks/native_entry.h`.
3. **Native-to-native calls** use C++ functions and pointers. A 32-bit
   address is translated once, where a lifted caller or a field still in
   the 360 layout hands it over.

Each native function's body starts with `ITC_NATIVE_RUNNING("sub_X Name")`.
The first time it runs, this logs `native running (game): ...`. It's
compiled out of release builds (it ran on every call); debug builds have
it, and `-DITC_NATIVE_RUNNING_LOG=ON` brings it back to a release build for
drive checks.

## The lifted code (`src/lifted/`)

| File | What it is |
|---|---|
| `batch_000.cpp` to `batch_043.cpp` | The lifted functions, written by `lift.py`. Each batch registers its functions and defines a `--native_lifted_NNN` flag that's no longer read. |
| `functions.h` | Their typed declarations (`lifted::f<address>`, ~3,600 of them). |
| `entries.h` | Every hand port's entry (`lifted::entry::e<address>`, ~5,300), written by `tools/entry_list.py` from a build's symbols. |
| `names.h` | `game::Name` aliases for every function whose row in `docs/functions/` names it, written by `tools/function_names.py`. |
| `originals.cpp`, `originals.h` | Lifted copies of original functions that our C++ still calls (`lifted::original::e<address>`, and `c<address>` on a `Regs`), written by `tools/lift_originals.py`. They're also registered as **fallbacks**: the entry an address runs when it has none of its own. |
| `imports.h`, `imports.cpp` | The image's import thunks as records and entries (`tools/import_entries.py`). |
| `lifted.h`, `lifted.cpp` | The runtime: `Args`, `Result`, `Entry`, the dispatch table, `Call`, `Find`, `Import`, float modes, the global lock, traps. |
| `regs.h`, `sdk.h` | `Regs`, `TryDirect`, `CallFromContext`, `Enter`, `ImportAt`. |
| `vector_helpers.h` | Helpers for vector instructions with no single SSE equivalent. |
| `signatures.json` | The lifted functions' signatures, used by the tools. |

Don't edit the generated files by hand. Run their tool again.

A lifted function's parameters are the registers it reads (r1, r13, r3 to
r10, f1 to f13). Its locals are the other registers. It returns r3 and/or
f1. Calls between functions work like this:

- **Lifted to lifted**: a direct, typed call (`f820F9DD0(r1, r13, r3, ...)`),
  by name from `names.h` where there is one.
- **Lifted to a hand port**: a direct call to its entry,
  `lifted::entry::e825A70E8(LIFTED_ARGS(...))`, which passes every argument
  register.
- **By address** (a vtable slot, a function pointer, a target only known at
  run time): `lifted::Call(address, args)` looks up the dispatch table, an
  open-addressing table that holds up to 16,384 entries, filled once at
  static initialization. It finds a hand port's entry, a lifted function, an
  import thunk, or else a fallback original. An address with nothing there
  logs `lifted: a call to XXXXXXXX, which has no entry in the dispatch table`
  and stops the program. Virtual calls read the object's word through
  `lifted::VtableWord`.
- **Hand port to lifted or by address**: `lifted::CallFromContext(regs,
  address)` first tries `lifted::TryDirect`, which calls the hottest hand
  ports straight from the caller's registers (`src/hooks/direct_calls.cpp`).
  Otherwise it goes through `lifted::Call`. Ports can also call `game::Name`
  or `lifted::Enter(regs, entry)`.
- **Imports**: `lifted::ImportAt<&import_records::X>(args)` caches our answer
  at its first call. `lifted::Import` handles the rest. An import with no
  answer logs its name and caller and stops the program. With
  `--log_imports` (off by default), every import call goes through `Import`
  and gets logged.

To check that every constant call target has an entry, run
`python3 itc_recomp/tools/call_targets.py > list.txt`, then
`itc --check_call_targets=list.txt`. The program logs the addresses with no
entry and exits.

## `generated/`: the reference

`itc_recomp/generated/default/*.cpp` is the recompiled code, kept unedited.
It's the reference for what the original did ("what does the original do"
means reading this), and the input for `lift.py`, `lift_originals.py`,
`static_map.py`, `type_map.py`, `import_entries.py` and others. It isn't
built. Never edit it.

- Find a function: `grep -n "DEFINE_REX_FUNC(sub_XXXXXXXX)" itc_recomp/generated/default/*.cpp`.
  The original PowerPC instructions are the comments.
- Find a call site: `grep -ln "lr = 0xXXXXXXXX;" itc_recomp/generated/default/*.cpp`.
- Find what runs instead: `grep -rn sub_XXXXXXXX itc_recomp/src`. That's a
  hand port (its entry in `src/hooks/`, its body in the area's folder), a
  lifted function (`lifted::fXXXXXXXX` in a batch), or a fallback original
  (`originals.cpp`).

## The schema (`itc_recomp/schema/`)

There are 135 TOML files, one per area. Each file holds the area's types:
their size, fields (name, offset, type), vtable, origin, and **storage**:

- `guest` (the default, ~1,575 types): in the 360 layout at an address in the
  heap, the image or the physical memory.
- `host` (205): a host struct (`<Name>Data`) in host byte order, laid out at
  the guest offsets, made with `New()` and reached through a handle.
- `dual` (132): either form, decided on each access.
- `blob` (41): raw bytes in PC memory, in the guest's byte order.

`tools/schema_gen.py` writes `src/schema/<area>.h`. For each field it
generates `name()`, `set_name()` and `name_address()`. Host types also get
`direct()`, `New`, `NewArray` and `Delete`. `tools/schema_check.py` checks
the fields against the game's loads and stores. Edit the TOML, then run the
generator (`--area <a>` for one area). Counts measured 2026-12-19 with
`tools/e5_status.py`.

## Flags and logging (`src/base/`)

- **Flags**: define one at file scope with `ITC_FLAG_BOOL(name, default,
  "category", "description")` (also `_INT32` and `_STRING`). In other files,
  declare it with `ITC_FLAG_DECLARE(type, name)` and read it with
  `ITC_FLAG(name)`. Values come first from the command line (`--name=value`,
  `--name value`, `--name`, `--no-name`; if a flag is repeated, the last
  one wins). Flags the command line didn't set are then read from
  `itc.toml` next to the executable (`base::flags::LoadConfig`, called right
  after `ParseCommandLine` in `src/app/main.cpp`, so `itc.toml` can set
  `game_data_root`). Otherwise the default applies. Unknown names get a
  warning once the log is open. `--log_flags` lists every value. Find a
  flag's definition with `grep -rn "ITC_FLAG_[A-Z0-9]*(name," itc_recomp/src`.
- **Logging**: `ITC_LOG_DEBUG`, `ITC_LOG_INFO`, `ITC_LOG_WARN`,
  `ITC_LOG_ERROR` (`std::format` arguments, evaluated only when the level is
  on). The file is `logs/itc_<n>.log` next to the executable (the next
  number; no rotation), or `--log_file`. `--log_level` defaults to `info` in
  the code, but the shipped `itc.toml` sets `log_level = "off"`, and with
  `off` no file is opened. `--log_verbose` turns on debug lines.
  `base::InfoLogEnabled()` lets diagnostics skip work when nothing would be
  logged.

## Third-party submodules (`itc_recomp/thirdparty/`)

Defined in `.gitmodules` and built by `cmake/thirdparty.cmake` and
`cmake/ffmpeg.cmake`:

| Submodule | Use |
|---|---|
| `SDL` | SDL3, static: window, events, gamepads, audio output, the Vulkan surface. |
| `Vulkan-Headers` | Vulkan API headers. |
| `OpenXR-SDK` | OpenXR (1.1.63), for the VR renderer: its headers, and on Windows its loader, built as `openxr_loader.dll` ([vulkan-vr.md](vulkan-vr.md)). |
| `simde` | SIMD intrinsics on every target (SSE on ARM, SSE2 fallbacks). |
| `FFmpeg` | Built with only what we need: the `xma2` decoder for sounds, and the movies' decoding. |
| `xxHash` | `base::Hash64`. |
| `Monocypher` | 4.0.2 (BSD or public domain): multiplayer's keys and encryption (`src/multiplayer/net/crypto.cpp`, [networking.md](networking.md)). |
| `imgui` | Dear ImGui v1.93.1 (MIT), for the mods' options (`src/mods/overlay.cpp`) and the ray tracing settings over the game ([ray-tracing.md](ray-tracing.md), step 20): its core and its Vulkan backend, built as `itc_imgui` in `CMakeLists.txt`. |
| `FidelityFX-SDK` | AMD's, v1.1.4 (MIT), for FSR 3.1's upscaler alone: six of its files, unchanged, built as `itc_fsr` in `CMakeLists.txt` ([ray-tracing.md](ray-tracing.md), step 17). Its shaders are compiled ahead by `tools/compile_fsr.py` into `src/native/generated_rt_fsr.h`. |

SQLite (3.55.0, public domain) isn't a submodule: the multiplayer server's build downloads it from sqlite.org
and checks its hash (`itc_recomp/server/CMakeLists.txt`). The game doesn't use it.

`thirdparty/stb/stb_dxt.h` (v1.13, public domain or MIT) is a plain file, not a
submodule: it compresses the cars' vinyl sheets (`src/car_models/sheet_compress.cpp`).

After cloning, run `git submodule update --init`. SPIRV-Cross isn't a
submodule: `tools/build_spirv_cross.sh` builds it when the HLSL shaders are
regenerated ([shaders.md](shaders.md)).

## The function tables (`docs/functions/`)

There's one Markdown table per subsystem (`| Address | Name | Status | Notes |`).
`functions.md` holds the rows not yet moved elsewhere, and `lifted.md` the
lifted functions with no other home. The status definitions are at the top
of each file. The statuses in use:

- **Native**: plain C++ reached without registers (no entry of its own).
- **Overridden**: has a dispatch table entry in `src/` (still called
  "an override" by the tables and the checker).
- **Lifted**: translated by `lift.py`.
- **Merged**: done inside a native caller.
- **Dropped**: not needed on PC.
- **Wrapped**: a few rows.

The definitions still describe the old SDK's `REX_FUNC` overrides, but
`itc_recomp/tools/check_function_statuses.py` counts the dispatch table
entries (`ITC_NATIVE_ENTRY` and the macros built on it) as overrides. Run
it after changing any status. `docs/known-data.md` lists the globals and
object fields worked out.

When a row's name changes, run `tools/function_names.py`, then
`tools/lift.py reemit`, and read the lifted diff. The new name changes the
`game::` aliases and can change the type names the measure uses.

## Tools worth knowing (`itc_recomp/tools/`)

Code generators (each writes files that shouldn't be edited by hand):

| Tool | What it does |
|---|---|
| `lift.py` | `check`, `survey`, `emit <batch> sub_X ...`, `reemit`: translates functions from `generated/` into `src/lifted/batch_*.cpp` and `functions.h`. |
| `lift_originals.py` | Writes `src/lifted/originals.{cpp,h}`. |
| `entry_list.py` | Writes `src/lifted/entries.h` from a build's symbols (`nm`). Run it after a build that adds or removes an entry. |
| `function_names.py` | Writes `src/lifted/names.h` from the rows' names. |
| `import_entries.py` | Writes `src/lifted/imports.{h,cpp}`. |
| `schema_gen.py` | Writes `src/schema/`. |
| `image_data.py` | Writes `src/image/image_rdata.cpp` and `image_data.cpp` from the player's `default.xex` (checked by SHA-1; needs the `cryptography` package). |
| `init_step_tables.py` | Prints state-machine step tables decoded from generated Init functions. |
| `native_entries.py` | The codemod that turned adapters into entries. History. |

Checks and measures (these change no code):

| Tool | What it does |
|---|---|
| `check_function_statuses.py` | Checks the Status column against `src/`. |
| `call_targets.py` | Lists constant call targets, for `--check_call_targets`. |
| `e5_status.py` | Counts what's still shaped like the 360 (guest loads and stores, calls by address, guest frames, schema storage). See [memory.md](memory.md). |
| `schema_check.py` | Checks the schema against the game's loads and stores. |
| `type_map.py`, `e5_movable.py`, `schema_seed.py` | The type measure, the pick list of types that could move to host memory, and seeding an area's schema file. |
| `static_map.py`, `src_edges.py`, `static_reachability.py` | The call graph from `main`. `static_map.py` writes `itc_recomp/coverage/static_map.tsv` and `docs/archived_docs/loops/static-map.md`. |
| `status_changes.py` | Statuses changed since a commit. |
| `crash_names.py` | Names the offsets in a Windows crash log using the build's map ([windows.md](windows.md)). |
| `syntax_check.sh` | Syntax-checks one source of the `itc` target using the release build folder's compile command, without building (run from `itc_recomp/`). |

Running and profiling ([testing.md](testing.md),
[performance.md](performance.md)): `attract_race.sh`, `scripted_run.sh`,
`pad_record.py`, `pad_play.py`, `tick_replay.sh` (doesn't work at the
moment; use the attract race's state digest and a frame dump),
`profile_render_thread.sh`, `profile_race.sh`, `profile_drive.sh`,
`render_thread_stat.sh`, `wine_race.sh`, `win7_job.sh`, `unit_tests.sh`.
Builds: `aarch64_sysroot.sh`, `ffmpeg_config.sh`, `fetch_d3dcompiler.py`,
`build_spirv_cross.sh`. The shader generators live under `src/native/glsl/`
and `tools/shader_port/`. Don't run them unless asked ([shaders.md](shaders.md)).

Tools from finished plans that are kept but rarely used: `boundary_status.py`
(the SDK boundary, which is gone), `b7_status.py`, `b7_groups.py` and
`coverage_seen.py` (the coverage build is gone), `prune.py`, and the swarm
scripts in `tools/workflows/`.

## History

The port started as a ReXGlue static recompilation. The functions were
replaced subsystem by subsystem (the B7 loop), then all at once by the lift
sweep and the rewiring, and finally the SDK was removed. For how that went,
see `docs/archived_docs/rexglue-removal.md`,
`docs/archived_docs/loops/lift-sweep.md`,
`docs/archived_docs/more-native.md` (`TryDirect`),
`docs/archived_docs/missing-functions.md` (`ITC_DIRECT_ENTRY`) and
`docs/archived_docs/coverage.md`.
