// The game's vector library as plain C++ (docs/functions/vehicle-accessors.md:
// 3D vectors kept in 16 bytes, x, y, z at +0, +4, +8 and a w at +12; 4x4
// matrices of 16-byte rows). The vectors are in guest memory, shared with
// the recompiled physics, so these work on guest memory, with the
// original's loads and stores in its order (an output may be one of the
// inputs) and its arithmetic step for step: fmuls, fadds and fsubs as the
// doubles' result rounded to single, fmadds and fmsubs as std::fma on the
// doubles rounded to single (as the translated code), the w each leaves as
// it was. Flush-to-zero off (the callers' job), except in the dot product,
// which turns it on as the translated vmsum3fp128. Adapters:
// src/hooks/vehicle_accessors.cpp.

#pragma once

#include "guest.h"

#include "base/log.h"

#include <simde/x86/sse2.h>

#include <bit>
#include <cstdint>
#include <cstring>

namespace vector_library {

// --- Memory found once (the main thread's hot paths, 2026-11-30) ---

// The host bytes of [address, address + size) in one piece, or nullptr, with
// `*host_order` saying how they hold the words: guest memory (the heap, the
// image, the physical memory), a blob (the stacks among them) and a typed
// host object's bytes no field of its layout covers (its bytes fields: a
// rigid body's vectors and matrices, a collision object's shape record) in
// the guest's order; a typed host object's run of lone 4-byte fields (a box
// shape's center, axes and faces) in the host's. Reading and writing the
// words there gives what guest::LoadU32 and StoreU32 give word by word at
// those addresses (a host object's raw access reads a lone 4-byte field as
// it is and uncovered bytes big-endian, memory::LoadOverlay), with the
// address translated once instead of per word. nullptr where neither holds
// (a mix, an overlay, a range across two objects): the caller then goes word
// by word as before.
uint8_t* HostObjectBytes(uint32_t address, uint32_t size, bool* host_order);
inline uint8_t* ObjectBytes(uint32_t address, uint32_t size, bool* host_order) {
  *host_order = false;
  if (memory::IsHandle(address)) {
    if (uint8_t* p = memory::BlobBytes(address, size)) [[likely]] {
      return p;
    }
    return HostObjectBytes(address, size, host_order);
  }
  return guest::PlainRange(address, size);
}
// A word read from or written to ObjectBytes' bytes.
inline uint32_t ReadWordAt(const uint8_t* p, bool host_order) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  return host_order ? v : __builtin_bswap32(v);
}
inline void WriteWordAt(uint8_t* p, uint32_t value, bool host_order) {
  const uint32_t v = host_order ? value : __builtin_bswap32(value);
  std::memcpy(p, &v, 4);
}

// One word, as guest::LoadU32 and StoreU32 give and take it, with a typed
// host object's word read in place (a lone 4-byte field in the host's order,
// uncovered bytes in the guest's) instead of through the overlay's raw
// access; anything else (guest memory, a blob, an overlay) goes the way
// guest::LoadU32 and StoreU32 go.
uint32_t LoadHandleWord(uint32_t address);
void StoreHandleWord(uint32_t address, uint32_t value);
inline uint32_t LoadWord(uint32_t address) {
  if (memory::IsHandle(address)) [[unlikely]] {
    if (const uint8_t* p = memory::BlobBytes(address, 4)) {
      uint32_t v;
      std::memcpy(&v, p, 4);
      return __builtin_bswap32(v);
    }
    return LoadHandleWord(address);
  }
  return guest::LoadU32(address);
}
inline void StoreWord(uint32_t address, uint32_t value) {
  if (memory::IsHandle(address)) [[unlikely]] {
    if (uint8_t* p = memory::BlobBytes(address, 4)) {
      guest::StoreU32At(p, value);
      return;
    }
    StoreHandleWord(address, value);
    return;
  }
  guest::StoreU32(address, value);
}

// An object's or a range's words with its memory found once (ObjectBytes):
// read and written in place with one swap a word, in the caller's order (an
// output overlapping an input still sees each store, as through guest.h).
// Where the range isn't in one guest-order piece, word by word through
// LoadWord and StoreWord (guest.h's words), as before. `size` covers every
// word read or written through it.
class GuestWords {
 public:
  [[gnu::always_inline]] GuestWords(uint32_t address, uint32_t size)
      : address_(address), p_(ObjectBytes(address, size, &host_order_)) {}
  uint32_t U(uint32_t at) const {
    if (p_) [[likely]] {
      return ReadWordAt(p_ + at, host_order_);
    }
    return LoadWord(address_ + at);
  }
  void SetU(uint32_t at, uint32_t value) const {
    if (p_) [[likely]] {
      WriteWordAt(p_ + at, value, host_order_);
      return;
    }
    StoreWord(address_ + at, value);
  }
  float F(uint32_t at) const { return std::bit_cast<float>(U(at)); }
  void SetF(uint32_t at, float value) const { SetU(at, std::bit_cast<uint32_t>(value)); }
  bool plain() const { return p_ != nullptr; }
  // The bytes found (nullptr when not plain()).
  const uint8_t* bytes() const { return p_; }
  uint32_t address() const { return address_; }

 private:
  uint32_t address_;
  bool host_order_;
  uint8_t* p_;
};

// A host-order object's words (a host Vector's or Mat4's floats, below)
// with GuestWords' interface: read and written in place, the bits as they
// are, no swap. The library's shared steps take either, so the address
// versions and the host ones do the same loads and stores in the same order.
class HostWords {
 public:
  explicit HostWords(const void* p) : p_(static_cast<uint8_t*>(const_cast<void*>(p))) {}
  uint32_t U(uint32_t at) const {
    uint32_t v;
    std::memcpy(&v, p_ + at, 4);
    return v;
  }
  void SetU(uint32_t at, uint32_t value) const { std::memcpy(p_ + at, &value, 4); }
  float F(uint32_t at) const { return std::bit_cast<float>(U(at)); }
  void SetF(uint32_t at, float value) const { SetU(at, std::bit_cast<uint32_t>(value)); }
  bool plain() const { return true; }
  const uint8_t* bytes() const { return p_; }

 private:
  uint8_t* p_;
};

// Words at a guest address as the schema's views read and write them
// (guest::LoadU32 and StoreU32 each, as their float accessors), with
// GuestWords' interface: for the address versions that went through those
// views, so their shared steps make the same calls as before.
class AddressWords {
 public:
  explicit AddressWords(uint32_t address) : address_(address) {}
  uint32_t U(uint32_t at) const { return guest::LoadU32(address_ + at); }
  void SetU(uint32_t at, uint32_t value) const { guest::StoreU32(address_ + at, value); }
  float F(uint32_t at) const { return std::bit_cast<float>(U(at)); }
  void SetF(uint32_t at, float value) const { SetU(at, std::bit_cast<uint32_t>(value)); }
  uint32_t address() const { return address_; }

 private:
  uint32_t address_;
};

// The "native running" lines (ITC_NATIVE_RUNNING) of the functions below
// that callers also do in place on values they hold (the tire forces): one
// site each, shared by the function and those callers (inline functions'
// statics are one per program), so each line is still logged once, when the
// first of them runs.
inline void RunningVec4Copy() { ITC_NATIVE_RUNNING("sub_822940E0 Vec4::Copy"); }
inline void RunningVec3Sub() { ITC_NATIVE_RUNNING("sub_82294068 Vec3::Sub"); }
inline void RunningVec3Dot() { ITC_NATIVE_RUNNING("sub_82294170 Vec3::Dot"); }
inline void RunningVec3Length() { ITC_NATIVE_RUNNING("sub_82294270 Vec3::Length"); }
inline void RunningVec3Difference() { ITC_NATIVE_RUNNING("sub_822942E0 Vec3::Difference"); }
inline void RunningVec3DotOf() { ITC_NATIVE_RUNNING("sub_82294608 Vec3::DotOf"); }

// The double's square root as sqrtsd gives it, in the current rounding mode.
// std::sqrt calls the C runtime's sqrt in the Windows builds (errno is on
// for math there): a call, a store, a reload and its checks for each, with
// the same result (its NaN input comes back quieted, its negatives as the
// default NaN, as sqrtsd's), only setting the host's errno besides, which
// nothing reads (the game's errno is its own, c_runtime_core).
inline double SqrtExact(double x) {
  return simde_mm_cvtsd_f64(simde_mm_sqrt_sd(simde_mm_setzero_pd(), simde_mm_set_sd(x)));
}

// sqrtf (sub_82293590): fsqrts, the double's square root rounded to single.
float Sqrtf(double x);

// Matrix::SetTranslation (sub_82293818): the fourth row (+48) = the
// vector's x, y, z (their bits) and 1.0.
void MatrixSetTranslation(uint32_t matrix, uint32_t vector);
// Matrix::Rotate (sub_82293880): out = x row 0 + y row 1 + z row 2, w 0.0.
void MatrixRotate(uint32_t out, uint32_t matrix, uint32_t vector);
// Matrix::TransformPoint (sub_822938F0): Rotate plus the fourth row, w 0.0.
void MatrixTransformPoint(uint32_t out, uint32_t matrix, uint32_t vector);

// Vec3::Add (sub_82294028) and Vec3::Sub (sub_82294068): out = a + b, a -
// b, w 1.0.
void Vec3Add(uint32_t out, uint32_t a, uint32_t b);
void Vec3Sub(uint32_t out, uint32_t a, uint32_t b);
// Vec4::ScaleTo (sub_822940A8): out = v x s, all four.
void Vec4ScaleTo(uint32_t out, uint32_t v, double s);
// Vec4::Copy (sub_822940E0): the four words' bits.
void Vec4Copy(uint32_t out, uint32_t v);
// Vec3::CrossW1 (sub_82294108): a x b, w 1.0.
void Vec3CrossW1(uint32_t out, uint32_t a, uint32_t b);
// Vec3::Dot (sub_82294170): a.x b.x + a.y b.y + a.z b.z as vmsum3fp128
// (dpps, flush-to-zero on).
float Vec3Dot(uint32_t a, uint32_t b);
// Vec3::Normalize (sub_822941B0): out = v / its length, w 1.0; the length.
float Vec3Normalize(uint32_t out, uint32_t v);
// Vec3::Direction (sub_82294200): out = (a - b) normalized, w 1.0; the
// length.
float Vec3Direction(uint32_t out, uint32_t a, uint32_t b);
// Vec3::Length (sub_82294270): sqrtf(Dot(v, v)).
float Vec3Length(uint32_t v);
// Vec3::NormalizeSelf (sub_82294298): Normalize(v, v).
float Vec3NormalizeSelf(uint32_t v);
// Vec3::Sum (sub_822942A0) and Vec3::Difference (sub_822942E0): out's w =
// 0.0, then Add or Sub (w 1.0).
void Vec3Sum(uint32_t out, uint32_t a, uint32_t b);
void Vec3Difference(uint32_t out, uint32_t a, uint32_t b);
// Vec3::AddTo (sub_82294320): Add(v, v, b).
void Vec3AddTo(uint32_t v, uint32_t b);
// Vec4::ScaleBy (sub_82294340): ScaleTo(v, v, s).
void Vec4ScaleBy(uint32_t v, double s);
// Vec4::DivideBy (sub_82294348): ScaleTo(v, v, 1.0 / s), the reciprocal
// (fdivs) returned (the original leaves it in f1).
float Vec4DivideBy(uint32_t v, double s);
// sub_82294360 and sub_822943C8: a - b and a + b through a temporary (all
// loads before out is written), w 1.0.
void Vec3SubCopy(uint32_t out, uint32_t a, uint32_t b);
void Vec3AddCopy(uint32_t out, uint32_t a, uint32_t b);
// Vec4::Scaled (sub_82294430): out's w = 0.0, then ScaleTo(out, v, s).
void Vec4Scaled(uint32_t out, uint32_t v, double s);
// sub_82294470: as Vec4::Scaled, with the vector in r5 (r4 isn't read).
void Vec4ScaledFrom(uint32_t out, uint32_t v, double s);
// sub_822944B0: v x s through a temporary, w 1.0.
void Vec3ScaledCopy(uint32_t out, uint32_t v, double s);
// Vec3::Cross (sub_82294518): a x b, w 0.0.
void Vec3Cross(uint32_t out, uint32_t a, uint32_t b);
// Vec3::Lerp (sub_82294568): out = a - (a - b) x t, w 1.0.
void Vec3Lerp(uint32_t out, uint32_t a, uint32_t b, double t);
// Vec3::DotOf (sub_82294608): Dot(a, b).
float Vec3DotOf(uint32_t a, uint32_t b);

// Compiler barriers for the vector unit's work done with flush-to-zero on:
// the values pass through an empty asm, so an operation on them can't be
// moved across the control word writes around it (the compiler doesn't see
// that those change how it rounds).
// On ARM64 "w" (any of v0-v31): its "x" allows only v0-v15, too few for the
// eight corners and sums CornersVisible pins at once (the link failed).
template <typename V>
inline void PinInMode(V& value) {
#if defined(__aarch64__)
  asm volatile("" : "+w"(value));
#else
  asm volatile("" : "+x"(value));
#endif
}
template <typename V, typename... Rest>
inline void PinInMode(V& value, Rest&... rest) {
  PinInMode(value);
  PinInMode(rest...);
}

// --- Vectors held on the host (the originals' temporaries on their stack) ---

// The four words as floats (copies keep their bits, signaling NaNs too).
struct Vector {
  float x, y, z, w;
};

// A 4x4 matrix in host order: four rows of a Vector each (16 floats, row
// i's word j at r[i]'s +4j, as the 360's 16-byte rows).
struct Mat4 {
  Vector r[4];
};
static_assert(sizeof(Vector) == 16 && sizeof(Mat4) == 64);

Vector LoadVector(uint32_t address);
void StoreVector(uint32_t address, const Vector& v);

// Vec3::Sub's and Vec3::Add's arithmetic, w 1.0.
Vector Sub(const Vector& a, const Vector& b);
Vector Add(const Vector& a, const Vector& b);
// Vec3::Cross's, w 0.0.
Vector Cross(const Vector& a, const Vector& b);
// Vec4::ScaleTo's, all four.
Vector Scale(const Vector& v, double s);
// Vec3::Dot's (dpps with flush-to-zero on).
float Dot(const Vector& a, const Vector& b);
// Vec3::Dot's of n pairs (a[i], b[i]), n at most 9, with the control word
// switched once for all of them instead of once each: the window holds only
// the dot products (no other float work), so each result is what Vec3::Dot
// gives for those words.
void Dots(const Vector* a, const Vector* b, float* out, uint32_t n);
// Vec3::Dot's of `point` with `a0` and `a1` (dots[0], dots[1]), then of
// `square` and of (dots[0], y, dots[1], w) with themselves (squares[0],
// squares[1]), in one flush-to-zero window instead of two (the control word
// written twice, not four times): between the two pairs there's no float
// arithmetic (the second vector is put together from the first pair's
// results, which are never denormal there), so each result is what
// Vec3::Dot gives for those words.
void DotsThenSquares(const Vector& point, const Vector& a0, const Vector& a1,
                     const Vector& square, float y, float w, float dots[2],
                     float squares[2]);
// Vec3::Add's (or Sub's) steps on guest memory with b held on the host:
// out = a + b (a - b), a read again after each store, w 1.0.
void AddValue(uint32_t out, uint32_t a, const Vector& b, bool subtract);

// --- Host-order overloads (the host-order plan's wave A2) ---
//
// The functions above on host-order operands in host memory: vectors as
// Vector, matrices as Mat4, passed by reference. An output may be the same
// object as an input (as the address versions allow): each does the
// original's loads and stores in its order through the same shared steps as
// its address version (HostWords instead of GuestWords), so the two give
// the same bits. Each logs the address version's "native running" line (one
// line for both). The constants they read (the library's 1.0 and 0.0) are
// still the image's words, as the address versions read them.
void MatrixSetTranslation(Mat4& matrix, const Vector& vector);
void MatrixRotate(Vector& out, const Mat4& matrix, const Vector& vector);
void MatrixTransformPoint(Vector& out, const Mat4& matrix, const Vector& vector);
void Vec3Add(Vector& out, const Vector& a, const Vector& b);
void Vec3Sub(Vector& out, const Vector& a, const Vector& b);
void Vec4ScaleTo(Vector& out, const Vector& v, double s);
void Vec4Copy(Vector& out, const Vector& v);
void Vec3CrossW1(Vector& out, const Vector& a, const Vector& b);
float Vec3Dot(const Vector& a, const Vector& b);
float Vec3Normalize(Vector& out, const Vector& v);
float Vec3Direction(Vector& out, const Vector& a, const Vector& b);
float Vec3Length(const Vector& v);
float Vec3NormalizeSelf(Vector& v);
void Vec3Sum(Vector& out, const Vector& a, const Vector& b);
void Vec3Difference(Vector& out, const Vector& a, const Vector& b);
void Vec3AddTo(Vector& v, const Vector& b);
void Vec4ScaleBy(Vector& v, double s);
float Vec4DivideBy(Vector& v, double s);
void Vec3SubCopy(Vector& out, const Vector& a, const Vector& b);
void Vec3AddCopy(Vector& out, const Vector& a, const Vector& b);
void Vec4Scaled(Vector& out, const Vector& v, double s);
void Vec4ScaledFrom(Vector& out, const Vector& v, double s);
void Vec3ScaledCopy(Vector& out, const Vector& v, double s);
void Vec3Cross(Vector& out, const Vector& a, const Vector& b);
void Vec3Lerp(Vector& out, const Vector& a, const Vector& b, double t);
float Vec3DotOf(const Vector& a, const Vector& b);

}  // namespace vector_library
