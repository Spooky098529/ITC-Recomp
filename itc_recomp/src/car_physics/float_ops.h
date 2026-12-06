// The PowerPC float steps the car physics' plain C++ is written in
// (src/car_physics/), as the translated code does them: lfs widens a single
// to a double; fmuls, fadds, fsubs and fdivs round the double's result to
// single; fmadds, fmsubs and fnmsubs are std::fma on the doubles rounded to
// single; an lfs then stfs of one word keeps its bits. Only for files built
// with -ffp-model=strict and -ffp-contract=off (CMakeLists.txt), with
// flush-to-zero off (the adapters' job).

#pragma once

#include "base/fmadds.h"

#include "guest.h"
#include "vehicle_accessors/vectors.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace car_physics::ops {

constexpr uint32_t kOne = 0x82000A30;         // the game's float 1.0
constexpr uint32_t kZero = 0x82000A34;        // the game's float 0.0
constexpr uint32_t kZeroVector = 0x82953790;  // the game's zero vector

// Through vector_library::LoadWord and StoreWord: guest::LoadU32's and
// StoreU32's words, with a typed host object's word (a rigid body's, a
// collision object's) read in place instead of through its overlay's raw
// access.
inline double Lfs(uint32_t address) {
  return double(std::bit_cast<float>(vector_library::LoadWord(address)));
}
inline void Stfs(uint32_t address, double value) {
  vector_library::StoreWord(address, std::bit_cast<uint32_t>(float(value)));
}
// The host bytes of the word at a blob's address (a file's records), through
// the blob table read inline, or nullptr: memory::BlobBytes' check, which the
// compiler keeps out of line when vector_library::LoadWord and StoreWord are
// inlined (2026-12-06: CopyWord's two calls to it were among the main
// thread's busiest address translations, nearly all hits).
[[gnu::always_inline]] inline uint8_t* BlobWordAt(uint32_t address) {
  if (memory::IsHandle(address) && memory::g_blob_spans) {
    const memory::BlobSpan& b =
        memory::g_blob_spans[(address - memory::kHandlesStart) / memory::kHandleGranule];
    const uint32_t offset = address - b.start;
    if (b.bytes && offset < b.size && b.size - offset >= 4) [[likely]] {
      return b.bytes + offset;
    }
  }
  return nullptr;
}
// An lfs then stfs of one word: its bits. Out of line, so the blob checks
// inlined here don't grow its many callers; anything not a blob goes through
// LoadWord and StoreWord as before.
[[gnu::noinline]] inline void CopyWord(uint32_t from, uint32_t to) {
  uint32_t v;
  if (const uint8_t* s = BlobWordAt(from)) {
    std::memcpy(&v, s, 4);
    v = __builtin_bswap32(v);
  } else {
    v = vector_library::LoadWord(from);
  }
  if (uint8_t* d = BlobWordAt(to)) {
    guest::StoreU32At(d, v);
  } else {
    vector_library::StoreWord(to, v);
  }
}
inline double Fmuls(double a, double b) {
  return double(float(a * b));
}
inline double Fadds(double a, double b) {
  return double(float(a + b));
}
inline double Fsubs(double a, double b) {
  return double(float(a - b));
}
inline double Fdivs(double a, double b) {
  return double(float(a / b));
}
inline double Fmadds(double a, double b, double c) {
  return ::base::Fmadds(a, b, c);
}
inline double Fmsubs(double a, double b, double c) {
  return ::base::Fmadds(a, b, -c);
}
inline double Fnmsubs(double a, double b, double c) {
  return ::base::FmaddsNegated(a, b, -c);
}
inline double Fnmadds(double a, double b, double c) {
  return ::base::FmaddsNegated(a, b, c);
}
// fneg and fabs: the sign bit only.
inline double Fneg(double a) {
  return std::bit_cast<double>(std::bit_cast<uint64_t>(a) ^ 0x8000000000000000ull);
}
inline double Fabs(double a) {
  return std::bit_cast<double>(std::bit_cast<uint64_t>(a) & ~0x8000000000000000ull);
}

}  // namespace car_physics::ops
