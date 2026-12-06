// The camera modes' words read and written by address with the address
// translated once (src/camera_modes/): the directors, trackers and TV
// cameras live inside the host RaceMode, in the guest's byte order, where
// guest.h's loads and stores look each word up out of line (HandleBytes,
// then the owner's raw access). vector_library's LoadWord, StoreWord,
// GuestWords and ObjectBytes give and take the same words (a blob's and a
// host object's uncovered bytes in the guest's order, a lone 4-byte field in
// the host's, anything else through guest.h), in the same order.

#pragma once

#include "camera_modes/steps.h"

#include "guest.h"
#include "vehicle_accessors/vectors.h"

#include <cstdint>

namespace camera_modes::words {

namespace vl = vector_library;

inline uint32_t Load(uint32_t a) { return vl::LoadWord(a); }
inline void Store(uint32_t a, uint32_t v) { vl::StoreWord(a, v); }
// ld and std: the high word first, as two words.
inline uint64_t Load64(uint32_t a) {
  const vl::GuestWords w(a, 8);
  const uint64_t high = w.U(0);
  return (high << 32) | w.U(4);
}
inline void Store64(uint32_t a, uint64_t v) {
  const vl::GuestWords w(a, 8);
  w.SetU(0, uint32_t(v >> 32));
  w.SetU(4, uint32_t(v));
}
// Word i of `words` from `from` to `to`, in order: each store before the
// next load, as word by word through guest.h (an overlapping copy sees it).
inline void CopyWords(uint32_t to, uint32_t from, uint32_t words) {
  if (words == 0) {
    return;
  }
  const vl::GuestWords t(to, 4 * words);
  const vl::GuestWords f(from, 4 * words);
  for (uint32_t i = 0; i < words; i++) {
    t.SetU(4 * i, f.U(4 * i));
  }
}
// ld/std copies of `doublewords`: each doubleword's two loads, then its two
// stores, high word first.
inline void CopyDoublewords(uint32_t to, uint32_t from, uint32_t doublewords) {
  if (doublewords == 0) {
    return;
  }
  const vl::GuestWords t(to, 8 * doublewords);
  const vl::GuestWords f(from, 8 * doublewords);
  for (uint32_t i = 0; i < doublewords; i++) {
    const uint32_t high = f.U(8 * i);
    const uint32_t low = f.U(8 * i + 4);
    t.SetU(8 * i, high);
    t.SetU(8 * i + 4, low);
  }
}

// lvx and stvx: the aligned 16 bytes holding `address`, word 0 in the top
// lane.
inline simde__m128 Lvx(uint32_t address) {
  const vl::GuestWords w(address & ~0xFu, 16);
  const uint32_t w0 = w.U(0);
  const uint32_t w1 = w.U(4);
  const uint32_t w2 = w.U(8);
  const uint32_t w3 = w.U(12);
  return steps::VectorOf(w0, w1, w2, w3);
}
inline void Stvx(uint32_t address, simde__m128 v) {
  const vl::GuestWords w(address & ~0xFu, 16);
  for (int i = 0; i < 4; i++) {
    w.SetU(4 * uint32_t(i), steps::WordOf(v, i));
  }
}

}  // namespace camera_modes::words
