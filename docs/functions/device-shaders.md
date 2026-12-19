# Known functions: the device's shader setters and the render queue

The graphics device's side under the primitive drawer
(`PrimitiveDrawer::Init`, `SetShaders` and `Draw` in
`model-animation.md`, which these block): the graphics library's (the
360's Direct3D, linked into the game) calls that bind a vertex shader, a
pixel shader and a vertex declaration on the device, and the render
queue (scene + 64, vtable `0x8206CB8C`) whose constructor makes the
primitive drawer, with its two pass lists. Mapped by the B7 loop
(`../loops/b7-loop.md`) from its lead in `../loops/leads.md` (found by
the model animation's mapping agent, 2026-10-23), 2026-11-01. The render
queue's methods (its vtable's slots, the pass list's `Add`, the replay's
sort and the chunk walker under it) were added the same day by the B7
loop's mapping agent from their own lead (found by the device shaders'
mapping agent), read in our `generated/` code, with the vtables and
constants read from the image.

**The setters.** Each writes the device's shader state the way the
setters in `device-state.md` do: the bound object (device +12436 the
vertex shader, +12432 the pixel shader, +11552 the vertex declaration;
`../known-data.md`), a bit in the shader state's dirty mask (device +16:
bit 51 the vertex shader and declaration, bits 52 and 49 the pixel
shader; the units by bit in `../gpu-functions.md`, "The register shadow
as a whole"), and for a shader, the register patches its object carries
(at the vertex shader's +592 and the pixel shader's +56, where the file's
header was copied; `shader-objects.md`) applied to the register shadow
at device +1024, with the shader's float constant mask ORed into device
+0 (vertex) or +8 (pixel). Their callers in play: the command replay's
commands 8, 9 and 10 (`sub_8258FF50`, `sub_8258FFA0`, `sub_8258FFF0`,
Wrapped, `functions.md`; `../gpu-functions.md`'s command table, which
already named these three), `VideoOutput::UnbindAll` (`sub_8258D9F8`,
`video-output.md`, both shaders set to 0) and the primitive drawer
(`model-animation.md`). Not seen in play: `sub_8229DA28` (calls all
three), `sub_8258F3E0`, `sub_8258F438`, `sub_8258F490` (one each,
the single commands' versions of 8, 9 and 10, `single-commands.md`), the drawer's
`sub_825A1708` and `sub_825A1810`; the movie library's
(`sub_824829A0`, `sub_82483FB8`, `sub_824840C8`, `sub_824842C8`) no
longer run since the FFmpeg movies (`movies.md`, "Rules that still hold"
in `../loops/b7-loop.md`).

Graphics: native if our Vulkan renderer needs it, else Dropped (the
user's rule, followed as `device-state.md` did). All three setters are
kept-kind: the renderer reads the bound shaders and the declaration
(`kDevicePixelShader`, `kDeviceVertexShader`,
`kDeviceVertexDeclaration` in `src/native/state.h`), the register
shadow by the dirty masks (`ReadRegisters` in `src/native/state.cpp`),
and the library's draw flush reads them too (`sub_822AED18`, the shader
load, `functions.md`). None writes a packet, waits on a fence or flushes
a cache, so nothing here is Dropped. `Device::SetVertexShader`'s
reference counting goes through `Resource::AddRef` and `Release`
(`graphics-resources.md`, Overridden: lock-free, and skipped for a
rebind of the bound shader, `src/native/refcount.cpp`); the pixel shader
and the declaration take no reference.

**The render queue** (scene + 64, `[0x8296B91C]` and `[0x82970BD4]`,
`../known-data.md`; called "the game mode object" in
`../frame-interpolation.md`): 16 bytes made in place by the scene's
constructor `Scene::Scene` `sub_82098A98` (`frame-driver.md`). The game's
own name for it, in `RenderQueue::Add`'s warning, is `OT` (an ordering
table: `warning!!! : call OT::Add( %x, %u, %f )`). +0 the vtable
`0x8206CB8C` (ten slots, below), +4 its 88-byte state (+0 the replay
index, +4 the primitive drawer, +12 the drawer's state, 32 bytes, whose address the replay
publishes at `0x82970BBC` (the primitive type, the shader pair's
indices, the vertices and their count, the indices, their count and
size, written by commands 5, 6, 13 and 14 and read by 15 and 16;
`../known-data.md`, `single-commands.md`), +24 to
+36 four words the replay zeroes, +44 the video output the replay was
given, +48 to +60 render targets 0-3 and +64 the depth surface
(`RenderQueue::Init`), +68 the release list, a `std::vector` of object
pointers (its allocator, first, last and end at +72, +76, +80), +84 a
float sequence), +8 and +12 the two pass lists (36 bytes each: vtable
`0x8206CB88`, one slot, the destructor; +4 a byte, the replay's "bucket
done" flag, +8 4,096 and +12 1,024 (the item and bucket counts asked
for), +16 the items used, +20 4,096 items of 20 bytes (+0 the next item,
+4 the chunk, +8 the key, +12 the sequence; +16 never written here),
+24 1,024 16-byte buckets (+0 the first item, +4 the last, +12 a count
`PassList::Clear` never resets, which nothing here reads; +8 untouched
here), +28 zeroed by `Clear` and the replay, +32 the replay's current
item).

**How it's used.** The queue is double-buffered: the pass list being
recorded is +12 when the replay index is 0 and +8 when it's 1, the one
replayed the other (slots 7 and 8). Every pass, `Scene::Update`
(`sub_820988C8`, `frame-driver.md`) flips the index (slot 6) and empties
the new recording list, the sequence put back to 0.0 (slot 2); the
recorders then hand each closed chunk of the scene's command list
(`command-list.md`) to slot 4 with a bucket (the layer, 0-1,023) and a
float key, which appends it to that bucket and moves the sequence on by
0.1. On the render thread, `Scene::Draw` (`sub_82098940`,
`frame-driver.md`) calls slot 5 with the device and the video output: the
replay walks the list being replayed bucket by bucket, sorts each
bucket's entries by key (ascending) and, among equal keys, by sequence
(submission order), and runs each chunk's item chain
(`ChunkChain::Run`), whose kinds dispatch the render commands through
the tables `0x8265EDE0` (command lists, the `Command::*` handlers,
Wrapped in `functions.md` for the native renderer;
`../gpu-functions.md`'s command table) and `0x8265ED48` (single
commands, "Single commands" in `../gpu-functions.md`). It ends by
destroying what command 22 (`sub_82591798`, `functions.md`) put on the
release list during the replay. `RenderQueue::Init` (slot 0) runs once,
from the scene's constructor under the device lock. The callers of slot
4 seen in play are the recorders in `scenery-lists.md`, `mode-tick.md`,
`minimap.md` and `sprites.md` (the last through `[0x826C5D5C]`, set by
`Overlays::SetRenderTargets` in `race-overlays.md`), among others.

The vtable `0x8206CB8C` (read from the image; the pass list's
`0x8206CB88` holds only `PassList::~PassList` before it): 0
`RenderQueue::Init` `sub_8258ED00`, 1 `sub_8258E5C8` (not seen in play),
2 `RenderQueue::ClearRecording` `sub_8258ED78`, 3 the empty destructor
`sub_82106540` (`c-runtime.md`), 4 `RenderQueue::Add` `sub_8258EDC8`, 5
`RenderQueue::Replay` `sub_82591238`, 6 `RenderQueue::Flip`
`sub_8258E5E0`, 7 `RenderQueue::Recording` `sub_8258E5F8`, 8
`RenderQueue::Replaying` `sub_8258E618`, 9 the deleting destructor
`sub_82590EA0` (not seen in play).

Where the indirect calls go: `RenderQueue::Init` calls the drawer's
slot 0, `PrimitiveDrawer::Init` (`sub_825A1438`, recompiled,
`model-animation.md`), and slot 1 the drawer's slot 1 (`sub_825A1610`,
never ran); `ClearRecording` and `Add` call the queue's own slot 7; the
replay calls its own slot 8, the sort's key getters (`RigidBody::Mass`
`sub_820B6708`, a float at +4, Overridden in `vehicle-accessors.md`,
for the key; `QueueEntry::Sequence` `sub_8258E5C0` for the sequence),
the release list's objects' slot 0 with r4 = 1 (probably their deleting
destructors; which objects command 22 hands over isn't read), and,
through the chain walker, the two command tables (above).

Shared rows: `VertexShader::Create` (`sub_822AA018`) and
`PixelShader::Create` (`sub_822A9EE8`), which make the drawer's shaders,
in `shader-objects.md`; `CreateVertexDeclaration` (`sub_822A8980`),
which makes its declaration, in `app-start-up.md`;
`PrimitiveDrawer::PrimitiveDrawer` (`sub_825A1378`, Native) and the
drawer's other methods in `model-animation.md`; `Resource::AddRef` and
`Release` (`sub_822A6738`, `sub_822A67B0`) in `graphics-resources.md`;
`memcpy` (`sub_825A7410`), `operator new` (`sub_825A6880`),
`operator new[]` (`sub_825A6940`) and the frees (`sub_825A71C0`,
`sub_825A70E8`) in `c-runtime.md` and `heap.md`. Not mapped here: the
shader compiler (`sub_822B8F10`, replaced by stored shaders since
2026-10-25, `--use_hardcoded_shaders`, `functions.md`; a library
replaced wholesale isn't mapped), and the inline draw the drawer's
`Draw` makes (`BeginVertices` `sub_825BD8F0`, `EndVertices`
`sub_825BDDA0`, native inside their wraps since 2026-11-15, `functions.md`) with the command buffer under
it (`8229DC28`-`8229F228`, already a lead in `../loops/leads.md`).

**Ours** (B7 loop, 2026-11-01): the seven functions seen in play, in
`src/graphics/device_shaders.cpp` behind `src/hooks/device_shaders.cpp`
(`--native_device_shaders`, harness `device_shaders`).
`PassList::Clear`'s adapter went once `RenderQueue::ClearRecording`
was made native (below): it is Native.

**The render queue's methods, ours** (B7 loop, 2026-11-01): in
`src/graphics/render_queue.cpp` behind `src/hooks/render_queue.cpp`
(`--native_render_queue`, its own flag so the queue can be switched apart
from the setters; harness `render_queue`). `Flip` and `ClearRecording`
keep `--find_menu_selection`'s wrapper in their adapters, around both
paths. Calls to the queue's own slots go to their plain C++ when the
vtable holds their address (always in play), else through `ctx`; calls
into code still recompiled (the drawer's `Init`, the release list's
objects, the render command handlers of both tables) are guest calls from
a frame made where the original makes its own, so the handlers' wrappers
(`src/native/replay_hooks.cpp`, the native renderer and the replay stats)
see every command as before; a frame dump with `--native_render_queue`
off and on drew the same frame with the same draws in the same order.
`RenderQueue::Add`'s warning path and `PtrVector::PushBack`'s insert
without `--native_models` and the native heap run the originals from the
start. The replay's harness runs under the game's device lock (the
render thread holds it for its whole frame, `video-output.md`), with the
globals the handlers read saved and put back.

For the migration of the render queue's methods (`b7_groups.py`,
2026-11-01): ready are `RenderQueue::Init`, `ClearRecording`, `Add`
(with `PassList::Add`), `Flip`, `Recording`, `Replaying`, `Replay`
(with the sort and the chunk walker's kinds), `QueueEntry::Sequence`
and `PtrVector::PushBack` (with `Insert`). Their indirect calls reach
code still recompiled: `PrimitiveDrawer::Init` (`Init`'s), the render
command handlers of both tables and the release list's objects
(`Replay`'s); the replay runs on the render thread, where the native
renderer's hooks (`src/native/replay_hooks.cpp`) see each command. The
slots 2 and 6 keep `--find_menu_selection`'s wrappers
(`src/debug/menu_selection_scan.cpp`). Not seen in play: slot 1, slot 9,
the walker's kinds 1 and 2, the debug print and the vector's subscript
error.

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
|---------|------|--------|-------|
| `sub_822A8958` | `D3DDevice_SetVertexShader` | Dropped | No-op entry (2026-12-19): no longer AddRefs the shader or Releases the bound one. |
| `sub_822A8808` | `Device::SetVertexShader` | Dropped | Its port is gone and its caller `sub_822A8958` is a no-op entry (2026-12-19); only a lifted original remains. Before 2026-12-19: Read in full (B7 loop, 2026-11-01): r3 = the device, r4 = a vertex shader or 0; a 128-byte frame (r28-r31 saved). `Resource::AddRef(r4)` when r4 isn't 0, then `Resource::Release` on the bound one (device +12436) when that isn't 0 (also when it's the same object, which the wrapper skips); +12436 = r4; device byte +10810 has its top bit (0x80) cleared (what it means isn't known); +16 ORed with 1 << 51. When r4 isn't 0 and its patch offset (r4 + 592 + 12) isn't 0, the patches at p = r4 + 592 + that offset: device +0 ORed with the doubleword p + 0 (the vertex float constants' dirty mask); when the doubleword p + 8 isn't 0, device +24 ORed with 2; then the records from p + 24 to p + 24 + the word at p + 16: first copy records (halfword +0 a byte offset into the register shadow at device +1024, halfword +2 a word count, then that many words, copied with `memcpy` `sub_825A7410`) until one with a count of 0; then masked records (the same header, then count / 2 pairs of words: shadow word = (shadow word AND first) OR second, one shadow word a pair) until another count of 0 or the end. Only caller `sub_822A8958` (its tail call). Kept-kind (graphics): the renderer reads +12436, the shadow and the dirty masks (`src/native/state.h`, `state.cpp`); a native one keeps the wrapper's skip (the count is unchanged either way). Ours (B7 loop, 2026-11-01): `graphics::device_shaders::SetVertexShader` (`src/graphics/device_shaders.cpp`): `refcount::AddRef`'s plain C++, Release through its override (a guest call, the lock-free count; it may destroy the bound shader through `sub_822A6210`), the patches' copies through `native::Buffers_Memcpy` (memcpy through the guest where it refuses), r3 as the original leaves it; the wrapper's rebind skip kept (AddRef and Release not made for the shader already bound; r3 its count, as the wrapper's Release gave) with its 5-second count log (`refcount::NoteSetVertexShader`). Its only caller, `D3DDevice_SetVertexShader`'s adapter, calls the plain C++, so its override (the wrapper in `src/native/refcount.cpp`) is gone (B7 loop, 2026-11-01); `--native_device_shaders` switches only that caller, whose fallback runs the original with the wrapper's skip around it as before (`--refcount_global_lock` the original alone). Harness `device_shaders`: 200 cases (against `__imp__` without the skip: the count comes out the same), 0 differ. Since 2026-12-06, inside the render queue's replay (`hooks::NativeRenderQueueReplay`), the AddRef and Release pair is left out where a shader with a count above 0 replaces another, and the replay's end settles the difference (AddRef on the shader bound, Release on the one held before; `graphics::device_shaders::BeginDeferredShaderRefs` and `EndDeferredShaderRefs`, `--defer_shader_refs`, on). No other thread AddRefs or Releases a shader the replay binds (`--log_shader_ref_threads`, a 90 s attract race with a second race loaded). Called ~1,400 times a tick on the render thread, about half of them changing the shader. |
| `sub_822A8618` | `Device::SetPixelShader` | Dropped | No-op entry (2026-12-19). |
| `sub_822A8960` | `Device::SetVertexDeclaration` | Dropped | No-op entry (2026-12-19). |
| `sub_825915E0` | `RenderQueue::RenderQueue` | Overridden | Only caller `Scene::Scene` `sub_82098A98` (once at boot), which since 2026-12-19 calls `draws::DrawOrder::Construct` itself. Its entry (`src/hooks/draw_order.cpp`) does the same for any guest caller: +0 = vtable `0x8206CB8C` and nothing else. The 88-byte state, the primitive drawer and the two pass lists are no longer made. |
| `sub_82590B38` | `PassList::PassList` | Dropped | Only `RenderQueue::RenderQueue` called it; the pass lists are gone (2026-12-19). A named stop. |
| `sub_8258EB38` | `PassList::Clear` | Dropped | Only the old queue's constructor and ClearRecording called it; the pass lists are gone (2026-12-19). A named stop. |
| `sub_82590C48` | `PassList::~PassList` (probably the deleting destructor) | Dropped | Not seen in play; only `~RenderQueue` called it. A named stop since 2026-12-19. |
| `sub_82590DE0` | `RenderQueue::~RenderQueue` (probably) | Dropped | Teardown only. The queue is only its vtable word since 2026-12-19: the entry does nothing, r3 as given. |
| `sub_8258ED00` | `RenderQueue::Init` | Overridden | Slot 0 of `0x8206CB8C`. `Scene::Scene` calls `DrawOrder::SaveDefaultTargets(device)` in its place (2026-12-19); the entry does the same and returns the depth surface. The default targets are kept by `DrawOrder` for `kRestoreTargets`. `PrimitiveDrawer::Init` (`sub_825A1438`) is no longer called: its shaders served only the single commands, which are gone. |
| `sub_8258E5C8` | | Lifted | Not seen in play. Slot 1 of `0x8206CB8C` (no direct callers): r3 = the render queue: tail-calls the drawer's (state + 4) vtable slot 1 (`sub_825A1610`, never ran, `model-animation.md`) with r3 = the drawer, the other registers passed on. 6 instructions. Read in full (B7 loop, 2026-11-01). Lifted by `lift.py` (2026-11-15, `src/lifted/batch_020.cpp`, `--native_lifted_020`). |
| `sub_8258ED78` | `RenderQueue::ClearRecording` | Overridden | Slot 2 of `0x8206CB8C`. `Scene::Update` calls `DrawOrder::Clear` directly (2026-12-19, inside `--find_menu_selection`'s wrap). The entry does the same for guest callers: the packet's places dropped. |
| `sub_8258EDC8` | `RenderQueue::Add` (the game's `OT::Add`) | Overridden | Slot 4 of `0x8206CB8C`: r3 the queue, r4 the chunk, r5 the bucket, f1 the key. Entry and `lifted::TryDirect` call `hooks::DrawOrderAdd` → `DrawOrder::Add` (2026-12-19). Placed for a bucket below 1,024. A NaN key is drawn as 0 and logged once (the original looped for good). The out-of-range warning is a log line instead of DebugPrintf. r3 = the queue for chunk 0, else 1 or 0 (placed or not); f1 untouched. |
| `sub_8258EB88` | `PassList::Add` | Dropped | Only the original `RenderQueue::Add` called it. A named stop. |
| `sub_82591238` | `RenderQueue::Replay` | Overridden | Slot 5 of `0x8206CB8C`. `Scene::Draw` calls `DrawOrder::Draw` directly (2026-12-19), which calls `render::DrawQueue`: places sorted by bucket, key, then insertion order. The entry does the same. The replay globals (`0x8296BD8C`–`0x82970BC0`) and the release list are no longer written. |
| `sub_8258EC38` | `RenderQueue::Partition` | Dropped | The draw order's stable sort replaced the queue's quicksort (2026-12-19); no code left in src/. Before 2026-12-19: Quicksort's partition over an array of pointers: r3 = the array, r4 = lo, r5 = hi, r6 = a key getter (r3 = an element, returns f1). The pivot is a[hi]; i from lo - 1 up while key(a[i]) < the pivot's key (no bound: the pivot stops it), j from hi down while j > i and the pivot's key < key(a[j]); when j > i, a[i] and a[j] swapped and both scans go on (the pivot's key asked again each round); at the end a[i] and a[hi] swapped; returns i. A 160-byte frame (r24-r31 and f31 saved). From `RenderQueue::Replay` (twice) and `RenderQueue::QuickSort`. Read in full (B7 loop, 2026-11-01). Ours (B7 loop, 2026-11-01): `graphics::render_queue::Partition`, no adapter (only the replay and `QuickSort`, whose plain C++ call it); the getters `RigidBody::Mass` and `QueueEntry::Sequence` read by their plain C++, any other a guest call from its frame. Harness `render_queue`: 96 cases (the three getters, NaN keys among them), 0 differ. Since wave B (2026-12-13) the sort runs over a host array (the original's `0x8296BD98`, which nothing else reads, is no longer written), and its keys (the Mass and Sequence getters) are read from the items' +8 and +12 directly, no longer through RigidBody::Mass. |
| `sub_82590CB0` | `RenderQueue::QuickSort` | Dropped | As `RenderQueue::Partition`. Before 2026-12-19: r3 = the array, r4 = lo, r5 = hi, r6 = the key getter: while lo < hi, p = `RenderQueue::Partition(array, lo, hi, getter)`, `QuickSort(array, lo, p - 1, getter)` and lo = p + 1 (recursive on the left, a loop on the right). A 128-byte frame. From `RenderQueue::Replay` (four calls: each side of its two partitions) and itself. Read in full (B7 loop, 2026-11-01). Ours (B7 loop, 2026-11-01): `graphics::render_queue::QuickSort`, no adapter (only the replay and itself). Harness `render_queue`: 96 cases, 0 differ. Since wave B (2026-12-13) the sort runs over a host array (the original's `0x8296BD98`, which nothing else reads, is no longer written), and its keys (the Mass and Sequence getters) are read from the items' +8 and +12 directly, no longer through RigidBody::Mass. |
| `sub_8258E5C0` | `QueueEntry::Sequence` | Dropped | The old sort's getter for equal keys; the sort is now a stable sort in `DrawOrder::Sort`. A named stop since 2026-12-19. |
| `sub_8258EE98` | `ChunkChain::Run` | Dropped | The replay of render commands is gone; no code left in src/ (2026-12-19). Before 2026-12-19: r3 = the render queue (passed on, not read by the kinds), r4 = an item (a chunk). While r4 isn't 0: the kind is the first word's low halfword, sign-extended (bytes +2 and +3; `../gpu-functions.md` said the first halfword); kinds 0-5 go to the six walkers below (a jump table at `0x8258EEDC`, recompiled as a switch), each returning the next item (r4); kind 6 ends the walk; any other kind (above 6 unsigned) loops on the same item for ever (never seen). A 96-byte frame (r31 saved). Only caller `RenderQueue::Replay`, once an entry. Read in full (B7 loop, 2026-11-01). Ours (B7 loop, 2026-11-01): `graphics::render_queue::ChunkChainRun`, no adapter (only the replay): kinds 0, 3, 4 and 5 by their plain C++, 1 and 2 (never seen in play) guest calls to the originals; another kind loops on the item as the original. Its r3 isn't returned (the replay doesn't read it). Harness `render_queue`: 128 cases (chains of every kind with the commands 21 and 28 and the single no-ops), 0 differ. |
| `sub_8258E630` | `ChunkChain::RunSingles` (kind 0) | Dropped | As `ChunkChain::Run`. Before 2026-12-19: r4 = the item: +8 the count of single commands; slot i (from 0) at item + 16 × (i + 1), its handler from the table `0x8265ED48` by the slot's +0 (the id; "Single commands" in `../gpu-functions.md`), called with r3 = the slot; i += its answer + 1 while below the count. Returns 0 (the chain ends). A 128-byte frame. From `ChunkChain::Run`. Read in full (B7 loop, 2026-11-01). Ours (B7 loop, 2026-11-01): a plain C++ function in `src/graphics/render_queue.cpp` (`RunSingles`), no adapter (only `ChunkChain::Run`): the handlers from `0x8265ED48` guest calls from its 128-byte frame; since 2026-11-06 the single commands that are ours (`single-commands.md`) run as plain C++ through `hooks::SingleCommands` while `--native_single_commands` is on (passed down by the replay's adapter). Harness `render_queue` (through `ChunkChain::Run` and the replay), 0 differ. |
| `sub_8258E698` | `ChunkChain::RunInline` (kind 1) | Lifted | Not seen in play. r4 = the item: commands inline from item + 16 ("Command format" in `../gpu-functions.md`): each slot's handler from the table `0x8265EDE0` by its +0 (the id), with r3 = the payload (slot + 16), r4 = the slot's +4, r5 = its +8; the next slot (answer + 1) × 16 on; until id 36. Returns the slot after the end one (the next item follows inline). A 112-byte frame. From `ChunkChain::Run`. Read in full (B7 loop, 2026-11-01). Lifted by `lift.py` (2026-11-15, `src/lifted/batch_020.cpp`, `--native_lifted_020`). |
| `sub_8258E718` | `ChunkChain::RunInlineLinked` (kind 2) | Lifted | Not seen in play. As kind 1 (commands inline from item + 16 through `0x8265EDE0`, until id 36), but returns the item's +4 (the next item by pointer). From `ChunkChain::Run`. Read in full (B7 loop, 2026-11-01). Lifted by `lift.py` (2026-11-15, `src/lifted/batch_020.cpp`, `--native_lifted_020`). |
| `sub_8258E780` | `ChunkChain::RunOutOfLine` (kind 3) | Dropped | As `ChunkChain::Run`. Before 2026-12-19: r4 = the item: the commands at the item's +4 (through `0x8265EDE0`, until id 36, as kind 1); returns item + 16 (the next item inline). A 112-byte frame. From `ChunkChain::Run`. Read in full (B7 loop, 2026-11-01). Ours (B7 loop, 2026-11-01): `RunOutOfLine` in `src/graphics/render_queue.cpp`, no adapter (only `ChunkChain::Run`): the handlers from `0x8265EDE0` guest calls from its 112-byte frame. Harness `render_queue` (through `ChunkChain::Run` and the replay), 0 differ. |
| `sub_8258E7E8` | `ChunkChain::RunOutOfLineLast` (kind 4) | Dropped | As `ChunkChain::Run`. Before 2026-12-19: r4 = the item: the commands at the item's +4 (as kind 3); returns 0 (the chain ends). A 112-byte frame. From `ChunkChain::Run`. Read in full (B7 loop, 2026-11-01). Ours (B7 loop, 2026-11-01): `RunOutOfLineLast` in `src/graphics/render_queue.cpp`, no adapter (only `ChunkChain::Run`). Harness `render_queue` (through `ChunkChain::Run` and the replay), 0 differ. |
| `sub_8258E868` | `ChunkChain::RunInlineLast` (kind 5) | Dropped | As `ChunkChain::Run`. Before 2026-12-19: r4 = the item: commands inline from item + 16 (as kind 1); returns 0 (the chain ends). A 112-byte frame. From `ChunkChain::Run`. Read in full (B7 loop, 2026-11-01). Ours (B7 loop, 2026-11-01): `RunInlineLast` in `src/graphics/render_queue.cpp`, no adapter (only `ChunkChain::Run`). Harness `render_queue` (through `ChunkChain::Run` and the replay), 0 differ. |
| `sub_8258E5E0` | `RenderQueue::Flip` | Dropped | Slot 6 of `0x8206CB8C`: toggled state +0, which nothing reads since the pass lists went (2026-12-19). `Scene::Update` leaves the call out; the entry does nothing. |
| `sub_8258E5F8` | `RenderQueue::Recording` | Dropped | Slot 7: returned the pass list being recorded; only the old queue's code called it. A named stop since 2026-12-19 (`src/hooks/draw_order.cpp`). |
| `sub_8258E618` | `RenderQueue::Replaying` | Dropped | Slot 8: only the old Replay called it. A named stop since 2026-12-19. |
| `sub_82590EA0` | `RenderQueue::~RenderQueue` (probably the deleting destructor) | Lifted | Not seen in play. Slot 9 of `0x8206CB8C` (no direct callers): r3 = the render queue, r4 = flags: `RenderQueue::~RenderQueue` (`sub_82590DE0`, above), then the queue freed (`sub_825A70E8`, `c-runtime.md`) when r4 bit 0 is set; returns r3. Read in full (B7 loop, 2026-11-01). Lifted by `lift.py` (2026-11-15, `src/lifted/batch_020.cpp`, `--native_lifted_020`). |
| `sub_82591540` | `PtrVector::PushBack` | Overridden | `std::vector<T*>::push_back`: r3 = the vector (+4 first, +8 last, +12 end), r4 = the value's address: with room (first not 0 and the size below the capacity) the value stored at last and +8 moved on by 4; otherwise `PtrVector::Insert(r1 + 80, vector, last, value address)` (`sub_825911C8`). A 96-byte frame. From the single commands' 22 (`sub_825916F0`, lifted, not seen in play); its release-list caller (command 22, `sub_82591798`) is gone. Read in full (B7 loop, 2026-11-01). Ours (B7 loop, 2026-11-01): `models::PtrVectorPushBack` (`src/models/ptr_vector.cpp`, moved from `graphics/render_queue.cpp` 2026-12-19), entry in `src/hooks/ptr_vector.cpp`, always on (`--native_render_queue` is gone): the path that inserts natively only while `hooks::ModelsNativeLifetime()` (`TextureProvider::InsertN` allocates), else and where InsertN refuses the original from the start. Not run in a 40-second attract race (the coverage list saw it elsewhere). Harness `render_queue`: 64 cases (with room, empty, full), 0 differ. |
| `sub_825911C8` | `PtrVector::Insert` | Native | `std::vector<T*>::insert(where, value)`: r3 = where the answer goes, r4 = the vector, r5 = where, r6 = the value's address: the index (where - first, 0 for an empty vector), `TextureProvider::InsertN(vector, where, 1, value)` (`sub_82590EF0`, `models.md`, shared), then [r3] = first + 4 × index (the new element). A 112-byte frame. Only caller `PtrVector::PushBack`. Read in full (B7 loop, 2026-11-01). Ours (B7 loop, 2026-11-01): `models::PtrVectorInsert` (`src/models/ptr_vector.cpp`), entry in `src/hooks/ptr_vector.cpp` (2026-12-19; `PtrVector::PushBack`'s plain C++ calls it directly); `TextureProvider::InsertN`'s plain C++ (`models.md`). Harness `render_queue`, through `PushBack`'s empty and full cases, 0 differ. |
| `sub_825A1318` | `DebugPrintf` (probably) | Lifted | Not seen in play. r3 = a format, r4-r10 its arguments (stored into its caller's frame at r1 + 24 to + 79 before its own 4,208-byte frame, with a stack probe): formats into a buffer at r1 + 96 (`sub_825A71B0`, probably `vsprintf`, not read) and passes it to `OutputDebugStringA` (`sub_82296270`, `functions.md`, which drops it in the retail game). From `RenderQueue::Add`'s warning and the command list's overflow and nesting checks (`command-list.md`). Read in full (B7 loop, 2026-11-01). Lifted by `lift.py` (2026-11-15, `src/lifted/batch_021.cpp`, `--native_lifted_021`). |
| `sub_825944B0` | `std::_Xran` (probably) | Lifted | Not seen in play. Builds a string from `invalid vector<T> subscript` (`0x8200220C`, 27 characters; `sub_82091808`, `sub_820919B8`, not read), probably a `std::out_of_range`, and throws it. Not read in detail. From `RenderQueue::Replay`'s release list loop (its check can't fail there) and the texture provider (`scenery-lists.md`, which called it the provider's resize). Lifted by `lift.py` (2026-11-15, `src/lifted/batch_021.cpp`, `--native_lifted_021`). |
