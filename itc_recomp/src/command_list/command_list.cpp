// The graphics library's command list as plain C++: see command_list.h.

#include "command_list/command_list.h"

#include "base/log.h"

#include <cstdlib>

namespace command_list {

void HostOrderStop(const char* what) {
  ITC_LOG_ERROR("command list: {} would read or write the slots in the 360's byte order, but "
                "they're host order (command_list.h): stopping",
                what);
  std::abort();
}

using G = schema::CommandListGlobals;

// AllocateSlots for a list outside the heap: the same, through
// guest::PlainRange or the views (the heap's case gives what the inline
// path does).
uint32_t AllocateSlotsOther(uint32_t list, uint32_t count) {
  if (uint8_t* p = guest::PlainRange(list, 48)) [[likely]] {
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
  const schema::CommandList l(list);
  const uint32_t used = l.used() + count;
  if (used >= l.capacity()) {
    return 0;
  }
  const uint32_t first = l.write();
  l.set_used(used);
  l.set_write(first + (count << 4));
  return first;
}

void Construct(uint32_t list) {
  const schema::CommandList l(list);
  l.set_vtable(schema::CommandList::kVtable);
  l.set_buffer(0);
  l.set_capacity(0);
  l.set_used(0);
  l.set_next_chunk(0);
  l.set_allocation(0);
  l.set_chunk_open(0);
  l.set_buffer0(0);
  l.set_buffer1(0);
}

void Flip(uint32_t list) {
  const schema::CommandList l(list);
  l.set_buffer(l.buffer() ^ 1);
}

void BeginTick(uint32_t list) {
  const schema::CommandList l(list);
  // buffer0 or buffer1, as the buffer selects (+24 + 4 × buffer).
  const uint32_t buffer = l.buffer0_address() + (l.buffer() << 2);
  l.set_next_chunk(guest::LoadU32(buffer));
  const uint32_t used = l.used();
  l.set_used(0);
  l.set_last_used(used);
  NoteRange(list);
}

void NoteRange(uint32_t list) {
  // The allocation, both buffers (capacity slots each; CommandList::Init's).
  const schema::CommandList l(list);
  const uint64_t range =
      uint64_t(l.allocation()) | uint64_t(uint32_t(l.capacity() << 5)) << 32;
  if (g_range.load(std::memory_order_relaxed) != range) {
    g_range.store(range, std::memory_order_relaxed);
  }
}

OpenResult OpenChunk(uint32_t list) {
  // The list's words through one translation (a chunk per recorder, many a
  // frame), each read and stored as the views do, in the same order.
  if (uint8_t* p = guest::PlainRange(list, schema::CommandList::kSize)) [[likely]] {
    if (p[52] != 0) {  // chunk_open
      return OpenResult::kAlreadyOpen;
    }
    const uint32_t open = G::open_chunks();
    if (open != 0) {
      return OpenResult::kNested;
    }
    uint32_t v;
    std::memcpy(&v, p + 32, 4);  // next_chunk
    const uint32_t start = __builtin_bswap32(v);
    guest::StoreU32At(p + 36, start);  // chunk_start
    guest::StoreU32At(p + 44, start);  // write
    guest::StoreU32At(p + 48, start);  // open_start
    guest::StoreU32At(p + 40, start);  // chunk_end
    p[52] = 1;                         // chunk_open
    G::set_open_chunks(open + 1);
    return OpenResult::kOpened;
  }
  const schema::CommandList l(list);
  if (l.chunk_open() != 0) {
    return OpenResult::kAlreadyOpen;
  }
  const uint32_t open = G::open_chunks();
  if (open != 0) {
    return OpenResult::kNested;
  }
  const uint32_t start = l.next_chunk();
  l.set_chunk_start(start);
  l.set_write(start);
  l.set_open_start(start);
  l.set_chunk_end(start);
  l.set_chunk_open(1);
  G::set_open_chunks(open + 1);
  return OpenResult::kOpened;
}

void CloseChunk(uint32_t list) {
  if (uint8_t* p = guest::PlainRange(list, schema::CommandList::kSize)) [[likely]] {
    if (p[52] == 0) {  // chunk_open
      return;
    }
    uint32_t v;
    std::memcpy(&v, p + 44, 4);  // write
    const uint32_t end = __builtin_bswap32(v);
    p[52] = 0;                       // chunk_open
    guest::StoreU32At(p + 32, end);  // next_chunk
    guest::StoreU32At(p + 40, end);  // chunk_end
    G::set_open_chunks(G::open_chunks() - 1);
    return;
  }
  const schema::CommandList l(list);
  if (l.chunk_open() == 0) {
    return;
  }
  const uint32_t end = l.write();
  l.set_chunk_open(0);
  l.set_next_chunk(end);
  l.set_chunk_end(end);
  G::set_open_chunks(G::open_chunks() - 1);
}

int32_t ChunkSlots(uint32_t list) {
  const schema::CommandList l(list);
  const uint32_t bytes = l.chunk_end() - l.chunk_start();
  return int32_t(bytes) >> 4;
}

namespace {

// A header slot (when asked for) and `slots` payload slots, both checked
// before anything is written.
uint32_t AllocateWithHeader(uint32_t list, uint32_t slots, bool header,
                            uint32_t id, uint32_t arg1) {
  const schema::CommandList l(list);
  const uint32_t used = l.used();
  const uint32_t limit = l.capacity();
  const uint32_t header_slots = header ? 1 : 0;
  if ((header && used + 1 >= limit) || used + header_slots + slots >= limit) {
    return 0;
  }
  if (header) {
    // The header's words in host order (the slots are).
    const uint32_t slot = AllocateSlots(list, 1);
    Store(slot + 4, arg1);
    Store(slot + 0, id);
  }
  return AllocateSlots(list, slots);
}

}  // namespace

uint32_t AllocateVertices(uint32_t list, uint32_t count, bool header) {
  return AllocateWithHeader(list, (count * 24 + 15) >> 4, header, 5, count);
}

uint32_t AllocateBytes(uint32_t list, uint32_t bytes, bool header) {
  const uint32_t slots = (bytes + 15) >> 4;
  return AllocateWithHeader(list, slots, header, 21, slots);
}

uint32_t AllocateResolve(uint32_t list, bool header) {
  return AllocateWithHeader(list, 5, header, 25, 5);
}

}  // namespace command_list
