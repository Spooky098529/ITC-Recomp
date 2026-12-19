# Known functions: predicated tiling

The graphics library's (the 360's Direct3D, linked into the game)
**predicated tiling**: the menus' 3D views (the car on the Free Run
screen, the Course In city picture) are drawn into a 1280 × 720, 4× MSAA
surface with depth, larger than EDRAM, so the library recorded the
view's command segments once and had the GPU replay them once per tile
(3 tiles in play), each tile resolved into the destination texture, with
a **tiling worker** thread computing each draw's tile mask.
`Device::BeginTiling` (`sub_825BED08`) and `Device::EndTiling`
(`sub_825BF200`) were commands 32 and 33 of the render command replay.

**Now** (since 2026-12-19) the library's tiling, predication and worker
threads are gone. The menus' tiled view is our own: `SceneTarget::RecordPasses`
(`src/scene_target/scene_target.cpp`, `scene-target.md`) records
`kBeginTiling` and `kEndTiling` pass ops (`draws::frame::Chain::BeginTiling`
and `EndTiling`, `src/draws/frame/`), which the render thread applies as
`render::BeginTiling` and `EndTiling` (`src/native/scene/frame.cpp`).
`Device::BeginTiling` and `EndTiling` stay lifted code reached only from
the replay's handlers, which never run; what only they reached
(`Device::SetPredication`, `BeginTiledSegments`, `EndTiledSegments`) and
the worker's job are named stops (`src/hooks/graphics_unreached.cpp`), and
`Device::CreateWorkers` no longer runs (its caller, `Device::Init`, is a
named stop), so there is no worker thread. How the library
and our earlier ports did it is in git history and `../archived_docs/`.

Status:

- **Native**: plain C++ in `itc_recomp/src/` that doesn't use the
  PowerPC context (`ctx`): normal arguments and host structs (it may
  still read and write guest memory through `src/guest.h` while
  recompiled code shares the data). The game reaches it without `ctx`,
  from native or overridden callers, and the recompiled original is no
  longer called (except behind a fallback flag or to check against it).
  No `REX_FUNC` override of it exists, not even an adapter kept only for
  a harness (that's Overridden until the adapter goes).
  The end state for every function.
- **Overridden**: an `extern "C" REX_FUNC(sub_XXXXXXXX)` override in
  `itc_recomp/src/` (or a macro defining one) does the work instead of
  the original: a thin adapter in front of native code, or a body that
  still uses `ctx` (calling guest code, reading registers). It may call
  the original when its flag is off, or to check itself against it.
- **Wrapped**: an override that does something of its own (skipping
  render-only passes, logging, timing) and still calls the original
  (`__imp__sub_XXXXXXXX`) for the work.
- **Dropped**: its work isn't needed on PC (hardware set-up, kernel calls
  the SDK already stubbed), so it no longer runs: an override in
  `itc_recomp/src/` replaces it with nothing (or a fixed return value), or
  its callers, made native, leave the call out (no override then; the row
  says which caller). Logs, a harness or the renderer's frame dumps have
  shown that nothing reads what it did. The original is no longer called,
  except behind a fallback flag while the drop is being checked. A
  function the game never calls in the first place isn't Dropped: its
  status stays blank and its row says it's never called.
- **Merged**: its work is done inside a native caller's plain C++ (a
  few lines only that caller needs), so it has no function or override of
  its own in `itc_recomp/src/`. The row names the caller(s) and the
  harness that covers the work. The original is no longer called, except
  behind the caller's fallback flag.
- **Patched**: the generated code was edited in place (search for
  `PATCH:`).
- **Lifted**: translated from `generated/` by `itc_recomp/tools/lift.py`
  into plain C++ in `itc_recomp/src/lifted/` (the lift sweep,
  `docs/archived_docs/loops/lift-sweep.md`): typed parameters, registers as locals,
  calls direct or through the dispatch table. While the SDK or code not
  native yet still reaches it, its entry for them is an override in
  `src/lifted/` (deleted when nothing reaches it that way).
- **Host**: E5 (`docs/archived_docs/e5-native.md`, steps 3 to 5): our C++ whose objects
  are host structs (host byte order, host pointers, made with `new` or
  kept in containers), read and written as C++ members instead of by
  offset in guest memory. A Native or Lifted function becomes Host when
  its area's objects move to the host.

A function usually moves from recompiled or Wrapped to Overridden to
Native as the `ctx` edge moves up through its callers, or straight to
Dropped when its work isn't needed.
`itc_recomp/tools/check_function_statuses.py` checks this column, in
every file of the tables, against `src/` (an override marked Native, a
status with no override, an override with no row, a row in two files);
run it after changing either, on any branch.

| Address | Name | Status | Notes |
|---|---|---|---|
| `sub_825BED08` | `Device::BeginTiling` | Lifted | Graphics library; calls `sub_822A3B90`, sets +10811 bit 6. Not read. Read 2026-11-06 (B7 loop): r3 the device, r4 the flags (0 in play), r5 the tile count, r6 the tiles (16 bytes each: left, top, right, bottom), r7 the clear color (16 bytes; 0 for zeros), f1 the clear Z, r9 the stencil; r8 not read. With a debugger's callback (`0x820007B4`'s or the debug monitor data's `0x820007F0` +24, both 0 in play) reports code 43 (86, or 92 with flags bit 1). Stores the count at +12488 and the tiles at +12492 (16 bytes each), their top-left rounded down to 32 at +12732 (8 bytes each), and the widest right and tallest bottom at +12916 and +12920. With flags bit 1 (never in play): the tile size from RB_SURFACE_INFO's sample count (+10240), the surface's pitch rounded up to it at +12912, each tile's offset in tiles at +12852, and +10811 bit 6 set. +12924 the flags. Unless flags bit 0 or +10811 bit 6: the viewport and scissor saved, set to the defaults at `0x82013600` and `0x82013618` (`Device::SetViewport`, `SetScissorRect`), a clear of the rectangle (0, 0, the widest tile, the tallest) through `Device::Clear`'s worker (`sub_8229FC40`, r4 63, r6 the color, f1, r8 the stencil), and the two put back. Then +12928 the clear color (or zeros), +12944 Z, +12948 the stencil for the tiles after the first; the bound surfaces saved (+12468..+12484 from +12184..+12200; +12464 render target 0, or the depth surface without one); +12460 2, +12456 0, +10808 bit 5 set, the tiling bit (+10808 bit 1) worked out again as `SetRenderTarget` does; +12452, +10800, +10804 0 and +12448 -1. Then `sub_822B6AD8`, the marker `0x86000000` appended to the segment chain (+13016, `CommandChain::NewBlock` when full), an EVENT_WRITE (`0xC0004600`, 25) at the write position (the segment ended first when past the soft end), `Device::SetViewport` with `0x82013600` and `Device::DirtyAllState(device, 1)`. No return value of its own. Only from `Command::*` 32 (`sub_82590968`); menus only. Kept-kind: its fields, the clear, the viewport and `DirtyAllState`; Dropped-kind: the report, the marker and the EVENT_WRITE. Blocked by `sub_8229FC40` (a lead). Lifted by `lift.py` (2026-11-15, `src/lifted/batch_030.cpp`, `--native_lifted_030`). No longer called from command 32 (`docs/archived_docs/pc-renderer.md`, step 3, 2026-11-27): our renderer begins the tiling (`render::BeginTiling`, the tiles' extent drawn whole). |
| `sub_822B6AD8` | `Device::BeginTiledSegments` (probably) | Dropped | A named stop (2026-12-19). |
| `sub_825BEB80` | `Device::SetPredication` | Dropped | A named stop (2026-12-19): only the gone tiling called it. |
| `sub_825BF200` | `Device::EndTiling` | Lifted | Not read in detail (from `gpu-functions.md`, "Predicated tiling"): r4 flags (`0x303` seen), then the destination texture. Resolves each tile through `Device::Resolve` (calls at `0x825BF348`, and `0x825BF378` for the last), adding `0x100` and `0x200` on every tile but the last; ends with `sub_822B6BF8`. From `Command::*` 33 (`sub_825909E8`); menus only. Read 2026-11-06 (B7 loop): r3 the device, r4 the resolve flags, r5 the tiles (0: the device's +12492), r6 the destination texture (0: no resolves), r7, f1, r9 and r10 the last tile's clear color, Z, stencil and its last stack argument. For each of the +12488 tiles: the tile's rectangle copied, its right and bottom rounded up to 8 when they're the surface's edge (+12464's +36 size); `Device::SetPredication(3 << 2 × tile)` (`sub_825BEB80`); `Device::Resolve` (`sub_822AFA58`) with the rectangle, the texture and the tile's top-left as the destination point; on all but the last tile the flags with `0x100` (render target 0 bound, +12184) and `0x200` (depth bound, +12200) and the tiling's clear values (+12928, +12944, +12948), on the last its own. Then `SetPredication(0)`, the segment ended (`sub_8229EF48`); the CPUs for the callbacks: +12924's bits 24-29, else `0x01000000 << +11208` (the last worker's CPU). With more than one tile: `Device::InsertCallback` (`sub_8229F228`) of the worker's wake `sub_822B6A78` with the segment chain's first block (`0xC0000000` + its physical address), between `SetPredication(3)` and `(0)`. The segment ended again, the marker `0x86100000` appended to the segment chain (+13024); +12464, +12456 0, +10808 bit 5 and +10811 bit 6 cleared, the tiling bit worked out again, +12452, +10800, +10804 0, +12448 -1; `sub_822B6BF8(device, the tile count, the CPUs)`; `Device::SetViewport` with `0x82013600`. Returns 0, or `0x8007000E` (out of memory) with `Device::DirtyAllState(device, 0)` when `sub_822B6BF8` failed. Blocked by `Device::Resolve` (a lead). Kept-kind: the resolves, the fields, the viewport; Dropped-kind: the predication packets, the callback, the marker. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_021.cpp`, `--native_lifted_021`). No longer called from command 33 (`docs/archived_docs/pc-renderer.md`, step 3, 2026-11-27): our renderer resolves the tiled target whole (`render::EndTiling`). |
| `sub_822B6BF8` | `Device::EndTiledSegments` (probably) | Dropped | A named stop (2026-12-19). |
| `sub_822B6D70` | `Device::CreateWorkers` (probably) | Dropped | No tiling worker threads since 2026-12-19 (it made one, polling every 30 ms for nothing). |
| `sub_822B69A8` | `Device::WorkerThread` (probably) | Dropped | No worker threads since 2026-12-19. |
| `sub_822B6A78` | `Device::WakeWorker` (probably) | Dropped | No tiling worker threads since 2026-12-19; nothing raises it and it has no entry. Before 2026-12-19: The tiling worker's callbacks and job; no longer logged (`--native_renderer_log_gpu` removed with `src/native/gpu_link.cpp`, the PC renderer's step 3, 2026-11-27). Read 2026-11-06 (B7 loop): the callback the GPU raises (r3 its argument, the segment chain's first block): stores it at `VdGlobalDevice`'s +10892 (the shared state's +80) and sets the event of the calling CPU's worker (`KeSetEvent` on +11244 + 56 × the PCR's CPU, +268). No direct callers: inserted by `Device::EndTiling` (`sub_8229F228`) and `sub_822B6BF8` (`sub_8229E9D0`). Not seen in play: nothing raises it (no GPU runs the command buffer). Native 2026-11-15 (`graphics::predicated_tiling::WakeWorker`, `src/graphics/predicated_tiling.h`, `--native_tiling_worker`, an entry in `src/hooks/predicated_tiling.cpp` since 2026-11-27): the store and `KeSetEvent` through its import (the original's tail call), the CPU from the PCR's +268. Read only (never runs: no harness, no frame check). |
| `sub_822B6AA8` | `Device::WakeLastWorker` (probably) | | Not seen in play. Read 2026-11-06 (B7 loop): as `sub_822B6A78`, but sets the event of the worker of the CPU at +11208. Only from `sub_822B7540` (not seen in play, not read). |
| `sub_822B6780` | `Device::WorkerJob` (probably) | Dropped | No worker threads. A named stop (2026-12-19). |
| `sub_822B6288` | `Device::MaskTiledDraws` (probably) | Lifted | Not seen in play. Read 2026-11-06 (B7 loop): r3 the header (in the job's copy): `sub_822B6188` over the draw chain (+0) without a flush, then over each block the third chain (+4) lists, with one. From `sub_822B6780`. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_015.cpp`, `--native_lifted_015`). |
| `sub_822B6188` | `Device::MaskTiledDrawBlock` (probably) | Lifted | Not seen in play. Read 2026-11-06 (B7 loop): r3 the header, r4 a chain block, r5 whether to flush: for each 16-byte entry (the DRAW_INDX's address, then the draw's extent as four halfwords in 8-pixel units) and each tile (the header's +16 rectangles, +12 the count), sets the tile's two bits where they overlap and stores `0x80000000` \ Lifted by `lift.py` (2026-11-15, `src/lifted/batch_015.cpp`, `--native_lifted_015`). | the mask at the draw's +8; with r5 the data cache flush (`sub_822AC470`); follows the blocks until the end marker `0xC0000000`. From `sub_822B6288`. |
| `sub_822B60C8` | `Device::WorkerNextBlock` (probably) | Lifted | Not seen in play. Read 2026-11-06 (B7 loop): r3 the shared state, r4 a chain position. Under the state's spin lock (+60, `KfAcquireSpinLock`): at the end marker `0xC0000000` (the next block not written yet) counts the depth +48 down and, at 0, the interrupts to come +56 (+10868) and `KeSetEvent` on +64, else `KeResetEvent`; keeps the position at +36, releases, waits on +64 and returns 0; otherwise returns the word (the next block). From `sub_822B6780`. Not read in detail. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_015.cpp`, `--native_lifted_015`). |
| `sub_822B6528` | `Device::WorkerMarkers` (probably) | Lifted | Not seen in play. Read 2026-11-06 (B7 loop): r3 a chain position, r4 the shared state: walks the chain's marker words by their top byte: `0x81` kicks the segment (`Device::Kick` `sub_8229E3F0` with its size and address), `0x86000000` (the tiling's start) keeps the position (+388, +392), `0x86100000` (the end) moves to the next tile (+44 against the header's count +124) and back to the start, `0x86200000` locks the L2 area (`sub_822B6070`), `0x86300000` waits for the workers (`sub_822B64A0`) and unlocks it (`KeUnlockL2`), `0x82`-`0x84` probably nest and return (+40, +372..+384); the bin select after each (`sub_822B6370`). Returns the position. From `sub_822B6780`. Not read in detail. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_015.cpp`, `--native_lifted_015`). |
| `sub_822B6370` | `Device::WriteBinSelect` (probably) | Lifted | Calls `sub_8229DD70` (writes into the primary ring). Not read. Not seen in play. Read 2026-11-06 (B7 loop): r3 the shared state: the bin select for the current tile (two bits at 2 × +44, of 1 or 2 by +40's top bits; bit 31 too when +44 is 0 and +40's sign bit clear); when it differs from +368, stores it there and writes `SET_BIN_SELECT_LO` (`0xC0006200`, the select) straight into the primary ring (`sub_8229DD70`, `command-buffer.md`), told to a capture object (+19980's slots 6 and 7) and the debugger's callback (+20124) around it. From `sub_822B6780` and `sub_822B6528`. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_015.cpp`, `--native_lifted_015`). |
| `sub_822B6070` | `Device::LockL2` (probably) | Lifted | Not seen in play. Read 2026-11-06 (B7 loop): `KeLockL2(0, 0x7F100000, 0x20000, 1, 1)` and zeroes those 128 KB with `dcbzl`. From `sub_822B6528`'s `0x86200000` marker. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_000.cpp`, `--native_lifted_000`). |
| `sub_822B64A0` | `Device::WaitForWorkers` (probably) | Lifted | Not seen in play. Read 2026-11-06 (B7 loop): for each of the 6 worker blocks with +16 set, waits (`sub_8229D6F0`, `sub_8229D8A0`, `sub_8229D720`, `command-buffer.md`) until the word at the block's +28 address equals +8 with +12's low two bits. From `sub_822B6528`'s `0x86300000` marker. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_015.cpp`, `--native_lifted_015`). |
