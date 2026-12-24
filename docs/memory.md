# Memory

All of the game's memory is ordinary host memory. The game still mostly
works with the 360's addresses (32-bit, big-endian layout), so code keeps
passing those addresses around. Every access goes through `src/guest.h`,
which translates the address to the host block that holds it. There are
three big blocks: the **heap** (our allocation layer's range), the
**image** (the executable's data, compiled in) and the **physical memory**
(what the 360's GPU read). Everything else lives behind **handles**,
32-bit values in a reserved range that stand for host objects. Those
objects are either host structs (`storage = "host"` in the schema), which
use host byte order and are read as C++ members, or blobs, which are raw
bytes kept in the guest's byte order. An address in no block stops the
program and names the address. There's no 4 GB guest reservation, no
`base` pointer and no memory file. What's left of the 360's shape is the
addressing and layout in the code itself, mostly the lifted code.

## Where it lives

| Path | What it holds |
|---|---|
| `itc_recomp/src/guest.h` | `guest::Load*`, `Store*`, `Pointer`, `PlainRange`, `LoadWords`, `StoreWords`, `VtableWord`, `StackFrame`; the blocks' constants and the translation. |
| `itc_recomp/src/guest_code.h` | The image's layout constants, the global lock, the timebase. |
| `itc_recomp/src/memory/mapping.{h,cpp}` | Allocates the three blocks (`memory::MapGuest`), `memory::NoBlock`, `DescribeResident` (for `--log_memory_use`). |
| `itc_recomp/src/memory/heap.{h,cpp}` | The allocation layer: heap, pages, physical memory. |
| `itc_recomp/src/memory/handles.{h,cpp}` | Handles, blobs, the handle table. |
| `itc_recomp/src/memory/host_copy.{h,cpp}` | Raw loads and stores, copies and fills that reach host objects (byte swaps per field layout); `--log_raw_accesses`. |
| `itc_recomp/src/memory/object_words.h`, `owner_fields.h` | Read many fields of one embedded or host object after a single lookup. |
| `itc_recomp/src/memory/c_runtime_heap.{h,cpp}` | `malloc`, `free`, `new`, `LocalAlloc`, `XMemAlloc` and the rest over the layer. |
| `itc_recomp/src/memory/memory_imports.cpp` | The kernel's virtual-memory imports, plugged in for the process heap's creation. |
| `itc_recomp/src/memory/kernel_variables.{h,cpp}` | The kernel variables the game reads, pointed at data of ours. |
| `itc_recomp/src/hooks/heap.cpp`, `c_runtime_heap.cpp` | Entries that route the game's allocators to the layer. |
| `itc_recomp/src/image/` | The image's `.rdata` and `.data`. |
| `itc_recomp/src/threads/` | Thread stacks, thread objects, per-thread blocks, TLS. |
| `itc_recomp/src/base/os_memory.{h,cpp}` | Host pages: `mmap` and `madvise` on Linux, `VirtualAlloc` on Windows. |
| `itc_recomp/schema/`, `itc_recomp/src/schema/` | Which types are host structs, dual or blobs; their views. |

## The address map

| Guest addresses | Block | Host memory |
|---|---|---|
| `0x00010000` + 384 MiB | The heap (`memory::g_heap`) | One reservation; pages are backed when first touched. |
| `0x60000000` to `0x7EFFFFFF` | Handles | One host allocation per object or blob (`operator new`). |
| `0x7F000000` + 16 MB | Physical memory, its first 16 MB | `memory::g_physical` |
| `0xA0000000`, `0xC0000000` | Physical memory, by physical address (the 64 KB and 16 MB page views) | `g_physical + (address & 0x1FFFFFFF)` |
| `0xE0000000` | Physical memory + 4 KB (the 4 KB page view) | `g_physical + (address - 0xE0000000) + 0x1000` |
| `0x82000000` + `0x9B0000` | The image (`memory::g_image`) | `.rdata` and `.data` copied in at start-up. |
| Anything else (null, below `0x10000`) | None | `memory::NoBlock` logs `memory: an access at XXXXXXXX, in no block (...)` and aborts. |

The physical memory is 512 MB plus 4 KB. All three blocks come from
`base::ReserveZeroed`, so untouched pages cost nothing. `main` calls
`memory::MapGuest()` before anything allocates (`src/app/main.cpp`).

## How an access is translated

`guest::LoadU32(address)` and its siblings (`U8`, `U16`, `U64`, `Float`,
and the stores) check, in order:

1. **Physical?** (`address >= 0xA0000000` or inside the `0x7F000000`
   window): read through `PhysicalPointer`, byte-swapped.
2. **A handle?** If it's inside a blob, the blob's bytes are found inline
   through `g_blob_spans` (one entry per 4 KB granule) and byte-swapped. If
   it's a typed host object, the access goes out of line to
   `memory::RawHandleLoad` and `Store`, which use the type's layout so a
   field stored in host order reads back as the guest would have seen it.
   These are **raw accesses**, from code still written in the 360's shape.
   `--log_raw_accesses` counts them by type, offset and calling code.
3. Otherwise, **the heap or the image**: `BlockPointer`, a volatile
   big-endian access. The volatile keeps what the generated code
   guaranteed: accesses are never merged or dropped.

`guest::Pointer(address)` returns a raw host pointer for blocks in the
guest's byte order. A typed host object's handle has no such pointer and
stops the program. `guest::PlainRange(address, size)` returns the host
bytes when the whole range lies in one plain block (the heap, the image,
the physical memory, a blob), so hot code translates once and reads bytes
directly. `guest::LoadWords` and `StoreWords` copy runs of words.
`guest::VtableWord` reads an object's +0 from wherever it lives.

## Handles and blobs

A handle (`memory/handles.h`) is a 32-bit value in `0x60000000` to
`0x7EFFFFFF`. It stands for a host object, so the value can sit in fields
and registers that still hold 32-bit addresses. Each object's handles
cover its size rounded up to 4 KB, so `handle + offset` names the byte at
that offset (host structs keep the guest offsets). The table has one
`HandleEntry` per granule and is read without a lock.

A host struct only native code reads can outgrow the game's object. The
red trails behind the cars' lights (`ParticlesC`, `schema/race-overlays.toml`)
have room for 300 entries where the game's object had 20: the fields before
the entries keep the game's offsets, the ones after them moved, and nothing
reaches them by the game's offsets any more (Record, Init and the
destructor are native, and the lifted `CarOverlays::CreateChildren` and
`DeleteChildren` only make, construct and free it).

- `MakeHandle(object, size, type, layout, element)`: register an object.
  The schema's `New()` and `NewArray()` call it for host types
  (`new <Name>Data`).
- `HandleOwn(value, layout)`: the inline check behind each view's
  `direct()`. It returns the object only if the handle is to that very type.
  An object embedded in a host owner of another type is reached by address
  through the owner's layout (`memory::OwnerLoad`).
- `FreeHandle(handle)`: the game's frees (`HeapFree`, `VirtualFree`,
  `XPhysicalFree`, `free`, `operator delete`) all check for a handle first.
  A handle frees the host object, so one deleting destructor serves host
  and guest objects alike.
- `NewBlob(size, type)`: zeroed bytes in the guest's byte order, rounded up
  to whole 4 KB pages (the game reads past what it asked for in places).
  Blobs hold file data the game uses as raw bytes, thread objects and TLS,
  and buffers. `BlobPointer` and `BlobBytes` give their bytes.

Copies, moves and fills (`memcpy`, `memmove`, `memset`) can cross between
host objects and guest-shaped memory. `memory/host_copy.cpp` swaps each
scalar field the range covers. Between two host objects a copy is plain
bytes.

## The allocation layer (`memory/heap.h`)

Every allocation the game makes, by lifted code and hand ports alike,
comes from one layer. Native code calls it directly. The game's own
allocator functions are routed to it by entries in `src/hooks/heap.cpp`.

- **Heap**: `memory::Alloc`, `Free`, `Realloc`, `Size`, `IsHeapBlock`
  (`HeapAlloc`, `HeapFree`, `HeapReAlloc`, `HeapSize`). 16-byte aligned,
  first fit over sorted free ranges. Block sizes are kept on the host side,
  so there are no headers in the heap.
- **Pages**: `AllocPages`, `FreePages`, `IsPages` (`VirtualAlloc`,
  `VirtualFree`). 4 KB pages, or 64 KB for large pages, zeroed, from the
  same 384 MiB range.
- **Physical**: `AllocPhysical`, `FreePhysical`, `PhysicalSize`
  (`XPhysicalAlloc`, `XPhysicalAllocEx`, `XPhysicalFree`, `XPhysicalSize`).
  Allocated top down in whole pages, addressed through the view that
  matches the page size. A freed block's pages go back to the system
  (`base::DropPages`), and the renderer's listeners
  (`AddPhysicalFreeListener`, up to four) release what they cached from it.
  `PhysicalTag` labels allocations by loader for the memory log. Some
  blocks the game asks for as physical memory but the GPU never reads (the
  scenery's, the object pools') are given as heap pages instead, and
  `FreePhysical` frees those too.
- **The C runtime** (`memory/c_runtime_heap.h`): `malloc`, `calloc`,
  `realloc`, `_msize`, `free`, `LocalAlloc`, `XMemAlloc`, `operator new`
  and `delete`, as plain C++ over the layer.
- The kernel's `NtAllocateVirtualMemory` and its relatives are answered
  only for the process heap's creation (`memory_imports.cpp`). Anything
  else is logged and stops the program.

Running out of memory logs and aborts. A free of an address the layer
didn't give is logged once.

Flags (`ITC_FLAG_BOOL` defaults):

| Flag | Default | What it does |
|---|---|---|
| `--native_heap` | `true` | Routes the heap, pages and physical allocators to the layer. **Required**: with it off, `HeapAlloc` and the others have no original to fall back to and stop the program (`lifted::NoOriginal`). |
| `--native_c_runtime_heap` | `true` | The C runtime's heap functions as plain C++ over the layer. |
| `--native_kernel_variables` | `true` | Points the image's kernel-variable imports at our data. |
| `--native_threads` | `true` | Our threads, sync and TLS. `false` is refused at start-up. |
| `--log_memory_use` | `false` | Logs resident memory by block and the physical memory by tag (`memory::DescribeResident`; the driver's VRAM and GTT on amdgpu only). Defined in `src/native/renderer.cpp`. |
| `--log_raw_accesses` | `false` | Counts raw accesses to host objects and logs the busiest every 10 s. |

## Threads: stacks, blocks and TLS

`threads::Make` (`src/threads/threads.cpp`) gives each game thread:

- **A stack**: heap pages (`memory::AllocPages`), at least 256 KB (the main
  thread's is `image::kStackSize`, `0x40000`). Because the stack is in the
  heap block, `guest.h` reaches it on the fast path. `memory::t_stack`
  records each thread's stack span.
- **A thread object, a per-thread block (r13) and TLS slots**: blobs
  (`ThreadObject`, `ThreadPcr`, `ThreadTls`). The TLS slots are words at
  the thread object's +0x68, handed out by our `KeTlsAlloc`
  (`threads/tls.cpp`, 256 slots).

Lifted code builds its stack frames on these stacks (`stwu r1`), and hand
ports that pass pointers to locals use `guest::StackFrame`.

## The image's data (`src/image/`)

`default.xex` is no longer read. Its `.rdata` and `.data` (constants,
strings, tables, initialized globals, vtables) are compiled in as runs of
big-endian words (`image_rdata.cpp`, `image_data.cpp`, written by
`itc_recomp/tools/image_data.py` from the player's `default.xex`).
`image::CopyInto()` stores them at `0x82000000` at start-up. After that,
`memory::BindKernelVariables()` points the import slots the game reads at
our data. The code range (`0x82090000` on) is part of the image block but
stays zero. Function addresses are only keys in the dispatch table
([code-layout.md](code-layout.md)).

## Host-order hot paths

The code that runs every frame in a race reads and writes its objects as
host-order C++ structs, through views' `direct()` or plain pointers, and
byte-swaps only where data is loaded from the game's files (and saves).
Examples include `Vehicle`, `VehicleWheel` and `AppStates`, all
`storage = "host"`. Some, like `RigidBody`, are `dual`, because lifted code
still reaches them by address. The schema's `storage` field says which
form each type takes. Native functions take C++ pointers. A 32-bit address is turned into a
pointer once, at the boundary: an `ITC_NATIVE_ENTRY` called by lifted code,
or a field still in the 360 layout. Types that lifted code still touches
raw stay `dual` or guest-shaped until that code is rewritten.

A host struct's `bytes` fields keep the guest's byte order; its scalar and
`matrix` fields are plain C++ values. `matrix` (a schema type for host
structs) is 16 floats, row by row, a `std::array<float, 16>`: use it for a
matrix kept as `bytes`. Code reaching it by address (`guest::LoadWords`,
`matrix_math`) goes on working, as the layout names its words; code that took
the field's bytes has to change. The cars' world matrix
(`SceneModelData::matrix`) is the first.

Byte swaps cost more on the compat build (`itc-compat.exe`, SSE2 only) than
on the others, which is why hot data is swapped once at load.

## What's left (E5's step 10)

`guest.h`, `guest_code.h`, `lifted::Call`, the dispatch table and the lifted
runtime can go only when nothing uses a guest address. That means
rewriting the lifted code as typed C++ over host structs, type by type and
area by area. `itc_recomp/tools/e5_status.py` measures what's left
(measured 2026-12-19):

| What | Lifted | Hand ports |
|---|---|---|
| Guest loads and stores | 109,402 | 23,491 |
| `guest::Pointer` | 3,019 | 109 |
| Calls by constant address | 242 | |
| Calls through a pointer or slot | 2,419 | |
| Vtable words through `VtableWord` | 2,084 | 45 |
| Functions making a guest stack frame | 4,293 | |
| Image addresses built | 11,574 | |

Schema types by storage: guest 1,575, host 205, dual 132, blob 41.

Known limits:

- Heap addresses are 32-bit, so the heap is capped at 384 MiB and handle
  space at about 496 MB.
- `memory/mapping.h` says "Linux only for now", but `base/os_memory.cpp`
  has a Windows path and the Windows build uses it. The comment is stale.
  `DescribeResident` reads `/proc` and sysfs, so `--log_memory_use`'s
  numbers are Linux-only.
- `guest.h` still checks `t_stack` inside the handle path, and a comment
  there says every thread's stack is a blob. Stacks moved to heap pages, so
  for stacks that check never matches.

## History

How memory got here: `docs/archived_docs/native-memory.md` (the allocation
layer), `docs/archived_docs/e5-native.md` and
`docs/archived_docs/loops/e5-loop.md` (steps 0 to 10: the schema, handles,
host types, blobs, thread blocks, physical memory, the compiled-in image,
the blocks, `base` removed), `docs/archived_docs/hot-path-host-order.md`
(the host-order waves) and `docs/archived_docs/more-native.md`.
