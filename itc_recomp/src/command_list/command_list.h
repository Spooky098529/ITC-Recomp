// The graphics library's command list as plain C++ (B7 in
// docs/rexglue-removal.md; the functions are in
// docs/functions/command-list.md). The list is a guest object (the scene's,
// at scene + 8) that recompiled recorders write into and the render thread
// replays, so these work on guest memory (level 1 of "The boundary rule").
// Adapters: src/hooks/command_list.cpp (and AllocateSlots's in
// src/interpolation/blend_state.cpp).
//
// The list's fields (`list` is its guest address) are schema::CommandList's
// (itc_recomp/schema/command-list.toml).

#pragma once

#include "guest.h"
#include "schema/command_list.h"

#include <atomic>
#include <bit>
#include <cstdint>
#include <cstring>

namespace command_list {

// --- The slots in host byte order (since 2026-12-14) ---
//
// The list's slots (the 16-byte records each tick's draws are written into on
// the main thread and replayed on the render thread: chunk heads, command
// words, singles and every payload) hold HOST-order data. Every word is
// stored and read as a plain host word: no byte swap on either side. The
// list object itself (schema::CommandList: +4 to +52, the allocation's
// header) stays a 360-order game object, as AllocateSlots below reads it.
//
// The rules for writers and readers of slot memory:
//  - Words (integers, addresses, floats, constants, matrices, inline vertex
//    and DrawPrimitiveUP data, which are all 32-bit words): Store, Load,
//    StoreFloat, LoadFloat, StoreWords, LoadWords below. Never guest::Store*,
//    guest::Load*, schema views, SwapVector or guest::SwapWords on a slot.
//  - Sub-word fields (the chunk kind halfword at +2 and +0, Single's u16 +8
//    and +10 and u8 +12 and +13, viewports' and scissors' halfwords,
//    DrawVerticesUP's count and stride, the resolve clear color's bytes
//    +44 to +47): StoreU16, LoadU16, StoreU8, LoadU8 below, which keep the
//    360 layout's meaning inside each host word (a halfword at address ^ 2,
//    a byte at address ^ 3): a halfword written at +2 is the low 16 bits of
//    the word at +0, as on the 360, so a word read of it is unchanged.
//  - Copies INTO the list from 360-order memory (the image's globals, a
//    model file's records, a guest stack frame, a game object's matrix):
//    CopyFromGuest (by guest address) or CopyFrom360 (360-order host
//    bytes): swapped at the copy, the source stays 360 order.
//  - Copies OUT of the list into 360-order memory: CopyToGuest.
//  - Copies between two places in the list (a memo of slot bytes, a
//    payload's copy): Move, plain bytes.
//  - The renderer's uploads from the list (the constants, the inline
//    vertices) copy without a swap. Data a command points at OUTSIDE the
//    list (a post effect's own vertex buffer, the tiling block's rectangles,
//    a resource) stays 360 order: Contains tells which.
//  - Lifted (recompiled) code stores and reads 360 order: it must never
//    write or read slots. A lifted function reaching slots needs a native
//    replacement; the originals behind native adapters that would touch
//    slots stop the program instead (HostOrderStop).
static_assert(std::endian::native == std::endian::little,
              "the slots' sub-word swizzle assumes a little-endian host");

// The host bytes of slot memory at `address` (the list is one block of the
// heap: inline; anything else through guest::Pointer).
inline uint8_t* Bytes(uint32_t address) {
  const uint32_t heap = address - memory::kHeapStart;
  if (heap < memory::kHeapBytes) [[likely]] {
    return memory::g_heap + heap;
  }
  return guest::Pointer(address);
}

// A host word at a host pointer into the list (for writers that translated
// a run once).
inline uint32_t LoadAt(const uint8_t* p) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  return v;
}
inline void StoreAt(uint8_t* p, uint32_t value) { std::memcpy(p, &value, 4); }
inline float LoadFloatAt(const uint8_t* p) {
  float v;
  std::memcpy(&v, p, 4);
  return v;
}
inline void StoreFloatAt(uint8_t* p, float value) { std::memcpy(p, &value, 4); }

// A word of the list.
inline uint32_t Load(uint32_t address) { return LoadAt(Bytes(address)); }
inline void Store(uint32_t address, uint32_t value) { StoreAt(Bytes(address), value); }
// A float of the list (a word: its bits as a host float).
inline float LoadFloat(uint32_t address) { return LoadFloatAt(Bytes(address)); }
inline void StoreFloat(uint32_t address, float value) { StoreFloatAt(Bytes(address), value); }

// A halfword of the list at the 360 layout's `address` (2-aligned): the
// host halfword at address ^ 2 of its word.
inline uint16_t LoadU16(uint32_t address) {
  uint16_t v;
  std::memcpy(&v, Bytes(address ^ 2), 2);
  return v;
}
inline void StoreU16(uint32_t address, uint16_t value) {
  std::memcpy(Bytes(address ^ 2), &value, 2);
}
// A byte of the list at the 360 layout's `address`: the host byte at
// address ^ 3 of its word.
inline uint8_t LoadU8(uint32_t address) { return *Bytes(address ^ 3); }
inline void StoreU8(uint32_t address, uint8_t value) { *Bytes(address ^ 3) = value; }

// `count` host words (integers or floats) stored at `address` as they are,
// and read back.
inline void StoreWords(uint32_t address, const void* words, uint32_t count) {
  std::memcpy(Bytes(address), words, 4 * size_t(count));
}
inline void LoadWords(uint32_t address, void* out, uint32_t count) {
  std::memcpy(out, Bytes(address), 4 * size_t(count));
}
// The same at a host pointer into the list.
inline void StoreWordsAt(uint8_t* p, const void* words, uint32_t count) {
  std::memcpy(p, words, 4 * size_t(count));
}

// `count` words copied into the list at `address` from 360-order host bytes
// (a guest stack frame's, an object's), each byte-swapped.
inline void CopyFrom360(uint32_t address, const uint8_t* from, uint32_t count) {
  uint8_t* to = Bytes(address);
  for (uint32_t i = guest::SwapWords(from, to, count); i < count; i++) {
    uint32_t v;
    std::memcpy(&v, from + 4 * i, 4);
    v = __builtin_bswap32(v);
    std::memcpy(to + 4 * i, &v, 4);
  }
}
// `count` words copied into the list at `address` from 360-order guest
// memory at `from` (the image's globals, a model's records, a guest stack
// frame, a game object), each as guest::LoadU32 reads it.
inline void CopyFromGuest(uint32_t address, uint32_t from, uint32_t count) {
  if (const uint8_t* p = guest::PlainRange(from, 4 * count)) [[likely]] {
    CopyFrom360(address, p, count);
    return;
  }
  uint8_t* to = Bytes(address);
  for (uint32_t i = 0; i < count; i++) {
    StoreAt(to + 4 * i, guest::LoadU32(from + 4 * i));
  }
}
// `count` words copied out of the list at `address` into 360-order guest
// memory at `to`, each as guest::StoreU32 stores it.
inline void CopyToGuest(uint32_t to, uint32_t address, uint32_t count) {
  const uint8_t* from = Bytes(address);
  if (uint8_t* p = guest::PlainRange(to, 4 * count)) [[likely]] {
    guest::SwapStoreU32s(p, from, count);
    return;
  }
  for (uint32_t i = 0; i < count; i++) {
    guest::StoreU32(to + 4 * i, LoadAt(from + 4 * i));
  }
}
// `bytes` copied from one place in the list to another, as they are.
inline void Move(uint32_t to, uint32_t from, uint32_t bytes) {
  std::memmove(Bytes(to), Bytes(from), bytes);
}

// The list's slot memory (both buffers), as BeginTick last saw it: [start,
// start + bytes), 0 bytes before the first tick. Read on any thread.
inline std::atomic<uint64_t> g_range{0};
// Whether `address` is in the list's slot memory (host order) rather than
// in 360-order memory: for readers handed data that may be either (a
// DrawPrimitiveUP's vertices: in the list for the font and the billboards,
// in the post effects' own vertex buffer for theirs).
inline bool Contains(uint32_t address) {
  const uint64_t range = g_range.load(std::memory_order_relaxed);
  return address - uint32_t(range) < uint32_t(range >> 32);
}

// Stops the program, named: an original (lifted, 360-order) function was
// about to write or read the host-order slots (`what` names it), which
// would silently break the frame. Off-default paths only (a --native_* flag
// turned off, the slot diagnostics).
[[noreturn]] void HostOrderStop(const char* what);

// The count of chunks open (all lists), a guest global (other areas' ports
// still read it through this name).
constexpr uint32_t kOpenChunks = schema::CommandListGlobals::open_chunks_address();

// AllocateSlots for a list outside the heap (command_list.cpp).
uint32_t AllocateSlotsOther(uint32_t list, uint32_t count);

// CommandList::AllocateSlots (sub_8258CAA0): `count` 16-byte slots at the
// write pointer; the first, or 0 with nothing changed when the list would be
// full (used + count not below the capacity, 32-bit), where the original
// prints a message (sub_825A1318) and returns 0.
inline uint32_t AllocateSlots(uint32_t list, uint32_t count) {
  // The list's capacity (+8), used count (+12) and write pointer (+44) through
  // one translation: ~50,000 calls a frame in a race, each of whose five
  // guest accesses had checked the address's block again. A list in the
  // heap (guest::PlainRange's first case) inline; anything else in
  // AllocateSlotsOther, out of line: with its paths in here, every call
  // saved and restored eight registers for them.
  const uint32_t heap = list - memory::kHeapStart;
  if (heap < memory::kHeapBytes && memory::kHeapBytes - heap >= 48) [[likely]] {
    uint8_t* p = memory::g_heap + heap;
    auto load = [p](uint32_t offset) {
      uint32_t v;
      std::memcpy(&v, p + offset, 4);
      return __builtin_bswap32(v);
    };
    const uint32_t used = load(12) + count;
    if (used >= load(8)) {
      return 0;
    }
    const uint32_t first = load(44);
    guest::StoreU32At(p + 12, used);
    guest::StoreU32At(p + 44, first + (count << 4));
    return first;
  }
  return AllocateSlotsOther(list, count);
}

// CommandList::CommandList (sub_8258C960): the vtable, everything else 0.
void Construct(uint32_t list);

// CommandList::Flip (sub_8258C9C0): +4 ^= 1.
void Flip(uint32_t list);

// CommandList::BeginTick (sub_8258C998): +32 = the buffer +4 selects, +16 =
// +12, +12 = 0.
void BeginTick(uint32_t list);

enum class OpenResult {
  kOpened,       // a chunk opened at +32
  kAlreadyOpen,  // nothing done (the list's chunk was open)
  kNested,       // nothing done: another chunk is open (the open count isn't
                 // 0), where the original prints a message before opening;
                 // never seen in play, left to the original
};

// The list's slot memory noted for Contains (BeginTick's last step; its
// adapter calls it after the original too).
void NoteRange(uint32_t list);

// CommandList::OpenChunk (sub_8258C9D0).
OpenResult OpenChunk(uint32_t list);

// CommandList::CloseChunk (sub_8258CA50): when a chunk is open, closes it at
// the write pointer (+32 = +40 = +44) and the open count goes down by 1.
void CloseChunk(uint32_t list);

// CommandList::ChunkSlots (sub_8258CA88): (+40 - +36) >> 4, signed.
int32_t ChunkSlots(uint32_t list);

// The allocations with an optional header slot ([id, arg1] written in host
// order, +8 and +12 left as they were), then `slots` slots for the payload; return the
// payload's first slot, or 0 with nothing changed when either allocation
// would find the list full, where the original prints a message (and, for
// a full header, writes the header at guest address 0): left to it.
//
// CommandList::AllocateVertices (sub_8258CB08): (count × 24 + 15) >> 4
// slots, header command 5 with arg1 = count.
uint32_t AllocateVertices(uint32_t list, uint32_t count, bool header);
// CommandList::AllocateBytes (sub_8258CB98): (bytes + 15) >> 4 slots, header
// command 21 with arg1 = that slot count (the game's own: command 21's
// handler reads it as bytes).
uint32_t AllocateBytes(uint32_t list, uint32_t bytes, bool header);
// CommandList::AllocateResolve (sub_8258CC30): 5 slots, header command 25
// with arg1 = 5.
uint32_t AllocateResolve(uint32_t list, bool header);

}  // namespace command_list
