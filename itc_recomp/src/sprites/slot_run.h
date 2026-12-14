// Runs of command list slots taken in one step (the main thread's hot
// recorders allocate ~25 slots back to back per draw, each a call to
// command_list::AllocateSlots before). Only where the singles would all
// have succeeded natively, so the list ends as the singles leave it.

#pragma once

#include "guest.h"

#include <cstdint>
#include <cstring>

namespace sprites {

// `count` slots on `list` at once: the first, or 0 with nothing changed when
// any of the `count` single command_list::AllocateSlots calls would have
// failed (the list full on one of them, its header not in plain memory, or
// a slot that would come back as 0); the caller then takes them one by one
// as before. The same used count (+12) and write pointer (+44) as the
// singles leave.
inline uint32_t ReserveSlots(uint32_t list, uint32_t count) {
  uint8_t* const p = guest::PlainRange(list, 48);
  if (p == nullptr) [[unlikely]] {
    return 0;
  }
  auto load = [p](uint32_t offset) {
    uint32_t v;
    std::memcpy(&v, p + offset, 4);
    return __builtin_bswap32(v);
  };
  const uint32_t used = load(12);
  const uint32_t first = load(44);
  // No 32-bit wrap in the used count (then each single's used + 1 is below
  // the total's) nor in the slots' addresses (none of them 0).
  if (used > UINT32_MAX - count || used + count >= load(8) || first == 0 ||
      uint64_t(first) + (uint64_t(count) << 4) > (uint64_t(1) << 32)) [[unlikely]] {
    return 0;
  }
  guest::StoreU32At(p + 12, used + count);
  guest::StoreU32At(p + 44, first + (count << 4));
  return first;
}

// The slots of a reserved run, handed out in order, their bytes translated
// once when the run lies in one plain block. The slots hold host-order words
// (command_list.h): store into the bytes with command_list::StoreAt, never
// guest::StoreU32At. (ReserveSlots above reads the list object's header,
// which stays 360 order.)
class SlotRun {
 public:
  SlotRun() = default;
  SlotRun(uint32_t first, uint32_t count)
      : next_(first),
        left_(first != 0 ? count : 0),
        bytes_(first != 0 ? guest::PlainRange(first, count << 4) : nullptr) {}

  bool empty() const { return left_ == 0; }
  // The next slot's address (its bytes in *bytes, nullptr when not plain).
  uint32_t Take(uint8_t** bytes) {
    const uint32_t slot = next_;
    *bytes = bytes_;
    next_ += 16;
    if (bytes_ != nullptr) {
      bytes_ += 16;
    }
    left_--;
    return slot;
  }

 private:
  uint32_t next_ = 0;
  uint32_t left_ = 0;
  uint8_t* bytes_ = nullptr;
};

}  // namespace sprites
