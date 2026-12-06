// owner_fields::Fields: one object's fields with its memory found once
// (moved here from action_mappers/action_mappers.h, 2026-12-06, so other
// areas can use it).
#pragma once

#include "guest.h"
#include "memory/handles.h"
#include "memory/host_copy.h"

#include <atomic>
#include <bit>
#include <cstdint>
#include <cstring>
#include <vector>

// --- One object's fields with its memory found once ---
//
// The mappers, the input manager's pads and processors and the car sounds
// are host objects (E5 step 4) whose embedded parts (a processor in the
// manager, a mapper's thresholds, repeats and curves) are reached by
// address: each field read or written that way went out of line through
// memory::OwnerLoad or OwnerStore (the handle's table, the owner's layout,
// LoadOverlay), several hundred times a tick on the main thread. Fields
// translates a range once and classes each access inline the way
// LoadOverlay does, so every access gives the bytes the old one did:
// - a plain block (guest memory, a blob, a stack): the guest's order, as
//   guest::Load* and Store* read and write it;
// - a host owner (an object or an array's element, the range inside it):
//   by the owner's layout, a field alone in the host's order, bytes no field
//   covers in the guest's order, anything else through LoadOverlay or
//   StoreOverlay themselves;
// - an address outside the range, or a range in neither: the views' own
//   path (memory::OwnerLoad for a handle, guest::Load* otherwise).
// Used by input, the mappers, the car sounds, the voices and the car draw.
namespace owner_fields {

// A layout's bytes classed as memory/host_copy.cpp's ExactTable classes them
// (and built the same way): 0, a byte in no field (the guest's order); 1 to
// 8, the first byte of a field of that width no other field overlaps (the
// host's order); kInside, a later byte of one; kMixed, anything else.
constexpr uint8_t kInside = 0x80;
constexpr uint8_t kMixed = 0xFF;
struct Classes {
  const memory::Layout* layout = nullptr;
  std::vector<uint8_t> at;
  uint8_t At(uint32_t offset) const { return offset < at.size() ? at[offset] : 0; }
};
// Built once per layout (memory/owner_fields.cpp), out of line.
[[gnu::noinline]] const Classes& BuildClasses(const memory::Layout& layout);

// A few dozen layouts reach here, remembered without the lock in a table
// shared by the threads (a slot keeps its last layout's classes, which name
// their layout). Inline: called per object by the car draw and the input
// update, the call cost more than the lookup.
inline constexpr uint32_t kClassSlots = 256;
inline std::atomic<const Classes*> g_class_slots[kClassSlots];
inline const Classes& ClassesFor(const memory::Layout& layout) {
  const uintptr_t key = reinterpret_cast<uintptr_t>(&layout);
  std::atomic<const Classes*>& slot = g_class_slots[(key >> 3 ^ key >> 11) & (kClassSlots - 1)];
  const Classes* c = slot.load(std::memory_order_acquire);
  if (!c || c->layout != &layout) [[unlikely]] {
    c = &BuildClasses(layout);
    slot.store(c, std::memory_order_release);
  }
  return *c;
}

inline uint64_t LoadBig(const uint8_t* p, uint32_t width) {
  uint64_t v = 0;
  for (uint32_t i = 0; i < width; i++) {
    v = v << 8 | p[i];
  }
  return v;
}
inline void StoreBig(uint8_t* p, uint32_t width, uint64_t value) {
  for (uint32_t i = 0; i < width; i++) {
    p[width - 1 - i] = uint8_t(value >> (8 * i));
  }
}

class Fields {
 public:
  // [start, start + size): the bytes reached fast. Translated here: keep a
  // Fields only while nothing that may run game code (a guest call) runs.
  Fields(uint32_t start, uint32_t size) : start_(start), size_(size) {
    if (memory::IsHandle(start)) {
      // A blob (a stack among them) inline, as guest.h's loads find it; a
      // typed host object's handle without PlainRange's out-of-line search
      // (it gives none for one).
      if (uint8_t* p = memory::BlobBytes(start, size)) {
        plain_ = p;
        return;
      }
      Resolve();
      return;
    }
    if (uint8_t* p = guest::PlainRange(start, size)) [[likely]] {
      plain_ = p;
      return;
    }
  }

  // `width` (1, 2, 4 or 8) bytes at `address` as the guest's bytes give them.
  [[gnu::always_inline]] uint64_t Load(uint32_t address, uint32_t width) const {
    const uint32_t offset = address - start_;
    if (offset < size_ && width <= size_ - offset) [[likely]] {
      if (plain_) {
        return LoadBig(plain_ + offset, width);
      }
      if (element_) {
        const uint32_t o = inside_ + offset;
        if (classes_->At(o) == width) {
          uint64_t v = 0;
          std::memcpy(&v, element_ + o, width);  // the host's order
          return v;
        }
        if (GuestBytes(o, width)) {
          return LoadBig(element_ + o, width);
        }
        return memory::LoadOverlay(element_, *classes_->layout, o, width);
      }
    }
    return Slow(address, width);
  }

  [[gnu::always_inline]] void Store(uint32_t address, uint32_t width, uint64_t value) const {
    const uint32_t offset = address - start_;
    if (offset < size_ && width <= size_ - offset) [[likely]] {
      if (plain_) {
        StoreBig(plain_ + offset, width, value);
        return;
      }
      if (element_) {
        const uint32_t o = inside_ + offset;
        if (classes_->At(o) == width) {
          std::memcpy(element_ + o, &value, width);
          return;
        }
        if (GuestBytes(o, width)) {
          StoreBig(element_ + o, width, value);
          return;
        }
        memory::StoreOverlay(element_, *classes_->layout, o, width, value);
        return;
      }
    }
    SlowStore(address, width, value);
  }

  // Inlined into their callers (Input::Update reads and writes ~600 words
  // a tick through them; out of line, the calls cost more than the reads).
  [[gnu::always_inline]] uint8_t U8(uint32_t a) const { return uint8_t(Load(a, 1)); }
  [[gnu::always_inline]] uint16_t U16(uint32_t a) const { return uint16_t(Load(a, 2)); }
  [[gnu::always_inline]] uint32_t U32(uint32_t a) const { return uint32_t(Load(a, 4)); }
  [[gnu::always_inline]] float F32(uint32_t a) const { return std::bit_cast<float>(U32(a)); }
  [[gnu::always_inline]] void SetU8(uint32_t a, uint8_t v) const { Store(a, 1, v); }
  [[gnu::always_inline]] void SetU16(uint32_t a, uint16_t v) const { Store(a, 2, v); }
  [[gnu::always_inline]] void SetU32(uint32_t a, uint32_t v) const { Store(a, 4, v); }
  [[gnu::always_inline]] void SetF32(uint32_t a, float v) const {
    Store(a, 4, std::bit_cast<uint32_t>(v));
  }

 private:
  bool GuestBytes(uint32_t o, uint32_t width) const {
    for (uint32_t i = 0; i < width; i++) {
      if (classes_->At(o + i) != 0) {
        return false;
      }
    }
    return true;
  }

  [[gnu::noinline]] void Resolve() {
    memory::HandleInfo info;
    if (!memory::DescribeHandle(start_, &info) || !info.layout ||
        uint64_t(info.offset) + size_ > info.size) {
      return;  // every access the views' own way
    }
    // As memory::OwnerLoad finds the owner: the array element holding it.
    const uint32_t inside = info.offset < info.element ? info.offset : info.offset % info.element;
    if (uint64_t(inside) + size_ > info.element) {
      return;
    }
    element_ = static_cast<uint8_t*>(info.object) + (info.offset - inside);
    inside_ = inside;
    classes_ = &ClassesFor(*info.layout);
  }

  // The views' path for an address not in a host type's own object.
  [[gnu::noinline]] static uint64_t Slow(uint32_t address, uint32_t width) {
    if (memory::IsHandle(address)) {
      return memory::OwnerLoad(address, width);
    }
    switch (width) {
      case 1: return guest::LoadU8(address);
      case 2: return guest::LoadU16(address);
      case 4: return guest::LoadU32(address);
      default: return guest::LoadU64(address);
    }
  }
  [[gnu::noinline]] static void SlowStore(uint32_t address, uint32_t width, uint64_t value) {
    if (memory::IsHandle(address)) {
      memory::OwnerStore(address, width, value);
      return;
    }
    switch (width) {
      case 1: guest::StoreU8(address, uint8_t(value)); return;
      case 2: guest::StoreU16(address, uint16_t(value)); return;
      case 4: guest::StoreU32(address, uint32_t(value)); return;
      default: guest::StoreU64(address, value); return;
    }
  }

  uint32_t start_;
  uint32_t size_;
  uint8_t* plain_ = nullptr;
  uint8_t* element_ = nullptr;
  uint32_t inside_ = 0;
  const Classes* classes_ = nullptr;
};

}  // namespace owner_fields
