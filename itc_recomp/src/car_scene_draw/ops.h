// The car scene draw's float and vector steps as the translated code does
// them (see car_scene_draw.h), shared by its files: the scalar float work
// through doubles rounded to single, the vector unit on SSE vectors with
// word 0 in the top lane. Only for files built with -ffp-model=strict and
// -ffp-contract=off (CMakeLists.txt).

#pragma once

#include "base/fmadds.h"

#include "guest.h"

#include "base/float_mode.h"
#include "memory/handles.h"
#include "schema/car_scene_draw.h"
#include <simde/x86/sse4.1.h>

#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace car_scene_draw::ops {

using Fpscr = ::base::FloatMode;

inline uint32_t Load(uint32_t address) { return guest::LoadU32(address); }
inline void Store(uint32_t address, uint32_t value) {
  guest::StoreU32(address, value);
}

// lfs and stfs (through the double, as the translated code).
inline double Lfs(uint32_t address) {
  return double(guest::LoadFloat(address));
}
inline void Stfs(uint32_t address, double value) {
  guest::StoreFloat(address, float(value));
}
inline double Fmuls(double a, double b) { return double(float(a * b)); }
inline double Fadds(double a, double b) { return double(float(a + b)); }
inline double Fsubs(double a, double b) { return double(float(a - b)); }
inline double Fdivs(double a, double b) { return double(float(a / b)); }
inline double Fmadds(double a, double b, double c) { return ::base::Fmadds(a, b, c); }
inline double Fsqrts(double a) { return double(float(std::sqrt(a))); }
inline double Frsp(double a) { return double(float(a)); }
inline double Fneg(double a) {
  return std::bit_cast<double>(std::bit_cast<uint64_t>(a) ^ 0x8000000000000000ull);
}
inline double Fabs(double a) {
  return std::bit_cast<double>(std::bit_cast<uint64_t>(a) & ~0x8000000000000000ull);
}

// The host bytes of the 16 bytes at `address` when they lie in plain
// memory in the guest's order (the heap, the image, the physical memory,
// a blob: the stack, where most of these vectors are), else nullptr: one
// translation for the four words Load and Store would each have looked up.
// A handle's bytes as guest::LoadU32 finds them (memory::HandleBytes).
inline uint8_t* Plain16(uint32_t address) {
  if (memory::IsHandle(address)) {
    return memory::BlobBytes(address, 16);
  }
  return guest::PlainRange(address, 16);
}
// The point at `address` when it's a whole element of a host array of
// points (the vectors' storage, Vector16Storage, or CarScenePoint): two
// 8-byte members, x and y, z and w, in the host's order. Each word by
// address went through the owner's layout (memory::RawHandleLoad); the
// guest's words are each member's high, then low, half.
inline uint8_t* HostPoint(uint32_t address) {
  if (!memory::IsHandle(address)) {
    return nullptr;
  }
  if (void* d = memory::HandleOwn(address, &schema::kVector16StorageLayout)) {
    return static_cast<uint8_t*>(d);
  }
  return static_cast<uint8_t*>(memory::HandleOwn(address, &schema::kCarScenePointLayout));
}
// A vector's points [first, last) as the host array they lie in
// (Vector16Storage, made by Vector16::Allocate's port), resolved once for a
// whole walk: each element's x and y, z and w as Vector16StorageData's two
// members (x and z their high halves, the guest's words as TryLoad4 and the
// views read them). nullptr for no storage, a guest block (the lifted
// operator new's, under the lifted TextureProjection::Fit) or a range not
// whole elements of one array: the callers then go by address as before.
inline schema::Vector16StorageData* HostPoints(uint32_t first, uint32_t last) {
  memory::HandleInfo info;
  if (first == 0 || !memory::DescribeHandle(first, &info) ||
      info.layout != &schema::kVector16StorageLayout || info.offset % 16 != 0) {
    return nullptr;
  }
  const uint32_t bytes = last - first;
  if (int32_t(bytes) < 0 || bytes % 16 != 0 || bytes > info.size - info.offset) {
    return nullptr;
  }
  return reinterpret_cast<schema::Vector16StorageData*>(static_cast<uint8_t*>(info.object) +
                                                        info.offset);
}
// A host point's four words, as four Loads give them.
inline void PointWords(const schema::Vector16StorageData& p, uint32_t* w) {
  w[0] = uint32_t(p.xy >> 32);
  w[1] = uint32_t(p.xy);
  w[2] = uint32_t(p.zw >> 32);
  w[3] = uint32_t(p.zw);
}
// Four words stored into a host point, as four Stores leave them.
inline void SetPointWords(schema::Vector16StorageData& p, const uint32_t* w) {
  p.xy = uint64_t(w[0]) << 32 | w[1];
  p.zw = uint64_t(w[2]) << 32 | w[3];
}

// Four words at `address` (any alignment) from plain memory or a host
// point, as four Loads give them: false, nothing read, for anything else.
inline bool TryLoad4(uint32_t address, uint32_t* w) {
  if (const uint8_t* p = Plain16(address)) [[likely]] {
    for (int i = 0; i < 4; i++) {
      uint32_t v;
      std::memcpy(&v, p + 4 * i, 4);
      w[i] = __builtin_bswap32(v);
    }
    return true;
  }
  if (const uint8_t* h = HostPoint(address)) {
    uint64_t xy, zw;
    std::memcpy(&xy, h, 8);
    std::memcpy(&zw, h + 8, 8);
    w[0] = uint32_t(xy >> 32);
    w[1] = uint32_t(xy);
    w[2] = uint32_t(zw >> 32);
    w[3] = uint32_t(zw);
    return true;
  }
  return false;
}
// Four words stored at `address` in plain memory or a host point, as four
// Stores leave them: false, nothing stored, for anything else.
inline bool TryStore4(uint32_t address, const uint32_t* w) {
  if (uint8_t* p = Plain16(address)) [[likely]] {
    for (int i = 0; i < 4; i++) {
      guest::StoreU32At(p + 4 * i, w[i]);
    }
    return true;
  }
  if (uint8_t* h = HostPoint(address)) {
    const uint64_t xy = uint64_t(w[0]) << 32 | w[1];
    const uint64_t zw = uint64_t(w[2]) << 32 | w[3];
    std::memcpy(h, &xy, 8);
    std::memcpy(h + 8, &zw, 8);
    return true;
  }
  return false;
}
// Four words at `address`, as four Loads give them (word by word where
// TryLoad4 can't).
inline void Load4(uint32_t address, uint32_t* w) {
  if (TryLoad4(address, w)) [[likely]] {
    return;
  }
  for (int i = 0; i < 4; i++) {
    w[i] = Load(address + 4 * i);
  }
}
// Four words stored at `address`, as four Stores leave them.
inline void Store4(uint32_t address, const uint32_t* w) {
  if (TryStore4(address, w)) [[likely]] {
    return;
  }
  for (int i = 0; i < 4; i++) {
    Store(address + 4 * i, w[i]);
  }
}

// 16 bytes as two ld and two std, both loads first (ld, ld, std, std).
inline void Copy16(uint32_t to, uint32_t from) {
  uint32_t w[4];
  Load4(from, w);
  Store4(to, w);
}
// 16 bytes as ld, std, ld, std.
inline void Copy16Interleaved(uint32_t to, uint32_t from) {
  for (uint32_t half = 0; half < 16; half += 8) {
    const uint32_t a = Load(from + half);
    const uint32_t b = Load(from + half + 4);
    Store(to + half, a);
    Store(to + half + 4, b);
  }
}

// --- The vector unit, as the translation does it ---

// Vectors as the translated code holds them: word 0 in the top lane.
inline simde__m128 VectorOf(uint32_t w0, uint32_t w1, uint32_t w2, uint32_t w3) {
  return simde_mm_castsi128_ps(
      simde_mm_set_epi32(int32_t(w0), int32_t(w1), int32_t(w2), int32_t(w3)));
}
// lvx128: the aligned 16 bytes holding `address`.
inline simde__m128 Lvx(uint32_t address) {
  uint32_t w[4];
  Load4(address & ~0xFu, w);
  return VectorOf(w[0], w[1], w[2], w[3]);
}
inline uint32_t WordOf(simde__m128 v, int i) {
  alignas(16) uint32_t lanes[4];
  simde_mm_store_si128(reinterpret_cast<simde__m128i*>(lanes), simde_mm_castps_si128(v));
  return lanes[3 - i];
}
// stvx: to the aligned 16 bytes holding `address`.
inline void Stvx(uint32_t address, simde__m128 v) {
  const uint32_t w[4] = {WordOf(v, 0), WordOf(v, 1), WordOf(v, 2), WordOf(v, 3)};
  Store4(address & ~0xFu, w);
}
// vpermwi128 as the translation's shuffles (the shuffle's immediate).
template <int kImmediate>
simde__m128 Permute(simde__m128 v) {
  return simde_mm_castsi128_ps(simde_mm_shuffle_epi32(simde_mm_castps_si128(v), kImmediate));
}
// vnmsubfp d = -(a b - c), unfused, as translated.
inline simde__m128 Nmsub(simde__m128 a, simde__m128 b, simde__m128 c) {
  return simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(a, b), c),
                         simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000))));
}
// vsel d = mask ? b : a.
inline simde__m128 Select(simde__m128 a, simde__m128 b, simde__m128 mask) {
  return simde_mm_castsi128_ps(
      simde_mm_or_si128(simde_mm_andnot_si128(simde_mm_castps_si128(mask), simde_mm_castps_si128(a)),
                        simde_mm_and_si128(simde_mm_castps_si128(mask), simde_mm_castps_si128(b))));
}
// vcfsx (1, 1) of vspltisw 1: 0.5 in every lane (computed as translated).
inline simde__m128 Half() {
  return simde_mm_mul_ps(simde_mm_cvtepi32_ps(simde_mm_set1_epi32(1)),
                         simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x3F000000))));
}
// The translated vmsum3fp128: x, y, z dotted, in every lane.
inline simde__m128 Dot3(simde__m128 a, simde__m128 b) { return simde_mm_dp_ps(a, b, 0xEF); }
// v scaled to length 1 by its x, y, z (vrsqrtefp as 1 / sqrt, one Newton
// step), or `dot` (0) where its x, y, z dot product `dot` is 0: the games'
// normalize sequence, as translated. Flush-to-zero must be on.
inline simde__m128 Normalized(simde__m128 v, simde__m128 dot) {
  const simde__m128 half = Half();
  const simde__m128 estimate = simde_mm_div_ps(simde_mm_set1_ps(1), simde_mm_sqrt_ps(dot));
  const simde__m128 half_dot = simde_mm_mul_ps(dot, half);
  const simde__m128 zero = simde_mm_cmpeq_ps(dot, simde_mm_castsi128_ps(simde_mm_set1_epi32(0)));
  const simde__m128 square = simde_mm_mul_ps(estimate, estimate);
  const simde__m128 step = Nmsub(half_dot, square, half);
  const simde__m128 refined = simde_mm_add_ps(simde_mm_mul_ps(estimate, step), estimate);
  return Select(simde_mm_mul_ps(v, refined), dot, zero);
}

// Flush-to-zero on while alive (the vector unit's mode), put back after.
class FlushToZero {
 public:
  FlushToZero() : csr_(Fpscr::getcsr()) { Fpscr::setcsr(csr_ | uint32_t(Fpscr::FlushMask)); }
  ~FlushToZero() { Fpscr::setcsr(csr_); }
  FlushToZero(const FlushToZero&) = delete;
  FlushToZero& operator=(const FlushToZero&) = delete;

 private:
  uint32_t csr_;
};

}  // namespace car_scene_draw::ops
