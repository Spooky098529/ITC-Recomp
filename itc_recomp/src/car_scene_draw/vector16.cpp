// std::vector of 16-byte elements under TextureProjection::Fit
// (docs/functions/car-scene-draw.md): push_back, insert, _Insert_n and the
// allocator, store for store as the recompiled functions (see
// car_scene_draw.h).

#include "car_scene_draw/car_scene_draw.h"

#include "guest.h"

// Only its word copies (TryLoad4, TryStore4: no float work) are used here,
// in a file not built with strict floats.
#include "car_scene_draw/ops.h"

#include "base/log.h"
#include "hooks/heap.h"
#include "memory/c_runtime_heap.h"
#include "memory/heap.h"
#include "schema/car_scene_draw.h"

#include <cstdlib>

namespace car_scene_draw {

namespace {

using Vector = schema::Vector16;

constexpr uint32_t kMaxSize = 0x0FFFFFFF;  // _Xlen past it
// malloc's largest size (memory/c_runtime_heap.cpp's kMaxSize).
constexpr uint32_t kMaxAllocation = 0xFFFFF000;

constexpr uint32_t kPushBackFrame = 96;
constexpr uint32_t kInsertFrame = 112;
constexpr uint32_t kInsertNFrame = 144;
constexpr uint32_t kAllocateFrame = 112;

uint32_t Load(uint32_t address) { return guest::LoadU32(address); }
void Store(uint32_t address, uint32_t value) {
  guest::StoreU32(address, value);
}

// One element as ld, std, ld, std (the copy loops'): its four words read,
// then stored, each range looked up once (the elements are 16-byte aligned,
// so `to` and `from` are the same element or apart, and the order of the
// halves doesn't change what's stored). The storage is a host array of
// points (Vector16Storage): ops::TryLoad4 and TryStore4 reach its
// elements' two members inline, where guest::LoadWords and StoreWords went
// out of line through the handle's table and layout
// (memory::LoadHandleWords); anything else through those as before.
void LoadElement(uint32_t from, uint32_t* w) {
  if (!ops::TryLoad4(from, w)) {
    guest::LoadWords(from, 4, w);
  }
}
void StoreElement(uint32_t to, const uint32_t* w) {
  if (!ops::TryStore4(to, w)) {
    guest::StoreWords(to, 4, w);
  }
}
void CopyElement(uint32_t to, uint32_t from) {
  uint32_t w[4];
  LoadElement(from, w);
  StoreElement(to, w);
}

// (last - first) / 16 as srawi, 0 with no storage: the size, and with
// `capacity` (end - first) the capacity.
uint32_t Count(uint32_t vector, bool capacity) {
  const Vector v(vector);
  const uint32_t first = v.first().address;
  if (first == 0) {
    return 0;
  }
  const uint32_t at = capacity ? v.end().address : v.last().address;
  return uint32_t(int32_t(at - first) >> 4);
}
constexpr bool kCount = false;
constexpr bool kCapacity = true;

// Whether Allocate(count) gives its block natively: not the bad_alloc path
// (0xFFFFFFFF / count below 16) and malloc's checks.
bool Allocatable(uint32_t count) {
  if (count != 0 && 0xFFFFFFFFu / count < 16) {
    return false;
  }
  return (count << 4) <= kMaxAllocation && memory::crt::GetProcessHeap() != 0;
}

}  // namespace

std::optional<uint32_t> Vector16Allocate(uint32_t count, uint32_t stack) {
  ITC_NATIVE_RUNNING("sub_82598158 Vector16::Allocate");
  if (!hooks::NativeHeapActive() || !Allocatable(count)) {
    return std::nullopt;
  }
  Store(stack - kAllocateFrame, stack);  // the back chain, as stwu
  // operator new(16 x count) in host memory (E5 step 4): one array of
  // points behind one handle, freed by operator delete as before.
  return schema::Vector16Storage::NewArray(count).address;
}

std::optional<uint32_t> Vector16InsertN(uint32_t vector, uint32_t where,
                                        uint32_t n, uint32_t value, uint32_t stack) {
  ITC_NATIVE_RUNNING("sub_82598288 Vector16::InsertN");
  const Vector v(vector);
  const uint32_t f = stack - kInsertNFrame;
  const uint32_t first = v.first().address;
  const uint32_t capacity = Count(vector, kCapacity);
  if (n != 0) {
    const uint32_t size = Count(vector, kCount);
    if (kMaxSize - size < n) {
      return std::nullopt;  // _Xlen (sub_825981C8)
    }
    if (capacity < size + n) {
      // The new capacity: half again, or the size needed when that's more.
      const uint32_t half = capacity >> 1;
      uint32_t grown = 0;
      if (kMaxSize - half >= capacity) {
        grown = half + capacity;
      }
      if (grown < size + n) {
        grown = size + n;
      }
      if (!hooks::NativeHeapActive() || !Allocatable(grown) ||
          (first != 0 && !memory::IsHeapBlock(first))) {
        return std::nullopt;
      }
    }
  }
  Store(f, stack);  // the back chain, as stwu
  // The value copied to the frame first (ld, ld, std, std).
  {
    uint32_t w[4];
    LoadElement(value, w);
    StoreElement(f + 80, w);
  }
  const uint32_t copy = f + 80;
  if (n == 0) {
    return vector;
  }
  const uint32_t size = Count(vector, kCount);
  const uint32_t bytes = n << 4;
  if (capacity < size + n) {
    const uint32_t half = capacity >> 1;
    uint32_t grown = 0;
    if (kMaxSize - half >= capacity) {
      grown = half + capacity;
    }
    if (grown < size + n) {
      grown = size + n;
    }
    const auto made = Vector16Allocate(grown, f);
    if (!made) {
      ITC_LOG_ERROR("Vector16::InsertN: operator new refused {} elements after its checks",
                    grown);
      std::abort();
    }
    const uint32_t storage = *made;
    // [first, where), the n copies, then [where, last), each skipped at a
    // null address (placement new's check).
    uint32_t to = storage;
    for (uint32_t from = v.first().address; from != where; from += 16, to += 16) {
      if (to != 0) {
        CopyElement(to, from);
      }
    }
    uint32_t fill = to;
    for (uint32_t k = n; k != 0; k--, fill += 16) {
      if (fill != 0) {
        CopyElement(fill, copy);
      }
    }
    const uint32_t last = v.last().address;
    if (where != last) {
      uint32_t at = bytes + to;
      for (uint32_t from = where; from != last; from += 16, at += 16) {
        if (at != 0) {
          CopyElement(at, from);
        }
      }
    }
    const uint32_t old = v.first().address;
    const uint32_t count = Count(vector, kCount) + n;
    if (old != 0 && !memory::crt::OperatorDelete(old)) {
      ITC_LOG_ERROR("Vector16::InsertN: operator delete refused {:08X} after its checks", old);
      std::abort();
    }
    v.set_first(storage);
    v.set_end(storage + (grown << 4));
    v.set_last(storage + (count << 4));
    return old;  // operator delete leaves its block in r3
  }
  const uint32_t last = v.last().address;
  const uint32_t after = uint32_t(int32_t(last - where) >> 4);
  if (after < n) {
    // Fewer elements after where than n: those moved past the n copies, the
    // copies past last first, then over the moved ones.
    if (where != last) {
      uint32_t to = bytes + where;
      for (uint32_t from = where; from != last; from += 16, to += 16) {
        if (to != 0) {
          CopyElement(to, from);
        }
      }
    }
    uint32_t at = v.last().address;
    const uint32_t moved = uint32_t(int32_t(at - where) >> 4);
    for (uint32_t k = n - moved; k != 0; k--, at += 16) {
      if (at != 0) {
        CopyElement(at, copy);
      }
    }
    const uint32_t grown_last = v.last().address + bytes;
    const uint32_t old_last = grown_last - bytes;
    v.set_last(grown_last);
    for (uint32_t to = where; to != old_last; to += 16) {
      CopyElement(to, copy);
    }
    return vector;
  }
  // The last n moved past last, the rest moved back by n (copy_backward),
  // then the n copies at where.
  const uint32_t tail = last - bytes;
  uint32_t to = last;
  for (uint32_t from = tail; from != last; from += 16, to += 16) {
    if (to != 0) {
      CopyElement(to, from);
    }
  }
  v.set_last(to);
  if (where != tail) {
    uint32_t from = tail;
    uint32_t back = bytes + tail;
    do {
      from -= 16;
      back -= 16;
      CopyElement(back, from);
    } while (from != where);
  }
  for (uint32_t at = where; at != bytes + where; at += 16) {
    CopyElement(at, copy);
  }
  return vector;
}

std::optional<uint32_t> Vector16Insert(uint32_t out, uint32_t vector,
                                       uint32_t where, uint32_t value, uint32_t stack) {
  ITC_NATIVE_RUNNING("sub_82598648 Vector16::Insert");
  const Vector v(vector);
  const uint32_t f = stack - kInsertFrame;
  const uint32_t first = v.first().address;
  uint32_t index = 0;
  if (first != 0 && Count(vector, kCount) != 0) {
    index = uint32_t(int32_t(where - first) >> 4);
  }
  if (!Vector16InsertN(vector, where, 1, value, f)) {
    return std::nullopt;
  }
  Store(f, stack);  // the back chain, as stwu (after: InsertN may decline)
  Store(out, v.first().address + (index << 4));
  return out;
}

std::optional<uint32_t> Vector16PushBack(uint32_t vector, uint32_t value,
                                         uint32_t stack) {
  ITC_NATIVE_RUNNING("sub_825986B8 Vector16::PushBack");
  const Vector v(vector);
  const uint32_t f = stack - kPushBackFrame;
  const uint32_t first = v.first().address;
  const uint32_t size = Count(vector, kCount);
  if (first != 0 && size < Count(vector, kCapacity)) {
    Store(f, stack);  // the back chain, as stwu
    const uint32_t last = v.last().address;
    if (last != 0) {
      CopyElement(last, value);
    }
    v.set_last(last + 16);
    return vector;
  }
  const uint32_t where = v.last().address;
  Store(f + 80, where);
  if (!Vector16Insert(f + 80, vector, where, value, f)) {
    return std::nullopt;
  }
  Store(f, stack);
  return f + 80;
}

}  // namespace car_scene_draw
