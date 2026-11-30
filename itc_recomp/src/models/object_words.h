// A small guest-shaped object's 4-byte fields read with its memory found
// once: the texture provider and the XPR are embedded in host owners (the
// scene's assets, a car model), so each field read through guest::LoadU32
// went the slow way (memory::RawHandleLoad: the handle's table, then the
// owner's layout) per field, several times a draw.
#pragma once

#include "guest.h"
#include "memory/handles.h"
#include "memory/host_copy.h"

#include <cstdint>
#include <cstring>

namespace models {

class ObjectWords {
 public:
  // `size`: the bytes of the object read through U32.
  ObjectWords(uint32_t address, uint32_t size) : address_(address) {
    if (uint8_t* p = guest::PlainRange(address, size)) {
      plain_ = p;  // guest memory, a blob or a stack: the guest's order
      return;
    }
    memory::HandleInfo info;
    if (!memory::IsHandle(address) || !memory::DescribeHandle(address, &info) || !info.layout ||
        uint64_t(info.offset) + size > info.size) {
      return;  // the old path (and its errors)
    }
    // As RawHandleLoad finds the owner: the array element holding it.
    const uint32_t inside = info.offset % info.element;
    if (uint64_t(inside) + size > info.element) {
      return;
    }
    owner_ = static_cast<const uint8_t*>(info.object) + (info.offset - inside);
    layout_ = info.layout;
    inside_ = inside;
  }

  // The field at `offset`, as guest::LoadU32(address + offset) gives it.
  uint32_t U32(uint32_t offset) const {
    if (plain_) {
      uint32_t v;
      std::memcpy(&v, plain_ + offset, 4);
      return __builtin_bswap32(v);
    }
    if (owner_) {
      return uint32_t(memory::LoadOverlay(owner_, *layout_, inside_ + offset, 4));
    }
    return guest::LoadU32(address_ + offset);
  }

 private:
  uint32_t address_;
  const uint8_t* plain_ = nullptr;
  const uint8_t* owner_ = nullptr;
  const memory::Layout* layout_ = nullptr;
  uint32_t inside_ = 0;
};

}  // namespace models
