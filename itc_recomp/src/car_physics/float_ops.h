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

namespace car_physics::ops {

constexpr uint32_t kOne = 0x82000A30;         // the game's float 1.0
constexpr uint32_t kZero = 0x82000A34;        // the game's float 0.0
constexpr uint32_t kZeroVector = 0x82953790;  // the game's zero vector

// The image's .rdata floats the per-tick code reads, as host values (the
// host-order plan's wave A2): the same bits as the word at the address (an
// lfs of it gives this double), read without a load from the image. Only
// for .rdata (0x82000600 to 0x82077400), which nothing writes; the zero
// vector above is .data, so it stays an address.
constexpr double RdataFloat(uint32_t bits) {
  return double(std::bit_cast<float>(bits));
}
constexpr uint32_t kOneBits = 0x3F800000u;   // [kOne]
constexpr uint32_t kZeroBits = 0x00000000u;  // [kZero]
constexpr double kOneValue = RdataFloat(kOneBits);
constexpr double kZeroValue = RdataFloat(kZeroBits);
// The same as floats (an lfs of them narrowed back: the same bits).
constexpr float kOneFloat = std::bit_cast<float>(kOneBits);
constexpr float kZeroFloat = std::bit_cast<float>(kZeroBits);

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
// An lfs then stfs of one word: its bits.
inline void CopyWord(uint32_t from, uint32_t to) {
  vector_library::StoreWord(to, vector_library::LoadWord(from));
}
// CopyWord from an .rdata constant (kOneBits, kZeroBits): its bits stored.
inline void StoreBits(uint32_t to, uint32_t bits) {
  vector_library::StoreWord(to, bits);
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
