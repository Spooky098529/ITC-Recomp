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

#include <cstdint>
#include <cstring>

namespace command_list {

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

// CommandList::OpenChunk (sub_8258C9D0).
OpenResult OpenChunk(uint32_t list);

// CommandList::CloseChunk (sub_8258CA50): when a chunk is open, closes it at
// the write pointer (+32 = +40 = +44) and the open count goes down by 1.
void CloseChunk(uint32_t list);

// CommandList::ChunkSlots (sub_8258CA88): (+40 - +36) >> 4, signed.
int32_t ChunkSlots(uint32_t list);

// The allocations with an optional header slot ([id, arg1] written, +8 and
// +12 left as they were), then `slots` slots for the payload; return the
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
