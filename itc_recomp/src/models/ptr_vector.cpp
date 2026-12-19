// See ptr_vector.h.

#include "models/ptr_vector.h"

#include "base/log.h"
#include "guest.h"
#include "models/texture_provider.h"
#include "schema/device_shaders.h"

namespace models {

namespace {

using schema::PtrVector;
using schema::PtrVectorSlot;

// A vector's size or capacity from two of its pointers: the byte difference
// shifted right as a signed word (srawi), as the original.
uint32_t Count(uint32_t from, uint32_t to) { return uint32_t(int32_t(to - from) >> 2); }

}  // namespace

std::optional<uint32_t> PtrVectorInsert(uint32_t answer, uint32_t vector, uint32_t where,
                                        uint32_t value) {
  const PtrVector v(vector);
  const uint32_t first = v.first().address;
  uint32_t index = 0;
  if (first != 0 && Count(first, v.last().address) != 0) {
    index = Count(first, where);
  }
  if (!PointersInsertN(vector, where, 1, PtrVectorSlot(value).value())) {
    return std::nullopt;
  }
  ITC_NATIVE_RUNNING("sub_825911C8 PtrVector::Insert");
  guest::StoreU32(answer, (index << 2) + v.first().address);
  return answer;
}

std::optional<uint32_t> PtrVectorPushBack(uint32_t vector, uint32_t value, uint32_t sp,
                                          bool may_allocate) {
  const PtrVector v(vector);
  const uint32_t first = v.first().address;
  const uint32_t size = first == 0 ? 0 : Count(first, v.last().address);
  if (first != 0 && size < Count(first, v.end().address)) {
    ITC_NATIVE_RUNNING("sub_82591540 PtrVector::PushBack");
    const PtrVectorSlot last = v.last();
    last.set_value(PtrVectorSlot(value).value());
    v.set_last(last.address + 4);
    return vector;
  }
  if (!may_allocate) {
    return std::nullopt;
  }
  // Insert's answer in the original's 96-byte frame below `sp`, at +80.
  const uint32_t frame = sp - 96;
  guest::StoreU32(frame, sp);
  const uint32_t last = v.last().address;
  guest::StoreU32(frame + 80, last);
  const auto r3 = PtrVectorInsert(frame + 80, vector, last, value);
  if (r3) {
    ITC_NATIVE_RUNNING("sub_82591540 PtrVector::PushBack");
  }
  return r3;
}

}  // namespace models
