// Lights::FindNearest (sub_820F4128) done natively: the lights nearest a
// point, nearest first. See docs/functions/functions.md for what it does, and "The main
// thread" in docs/archived_docs/native-renderer.md for why (13% of the main thread).
//
// The translated original spends most of its time per light tested on
// switching the flush-to-zero mode around each vector instruction (an MXCSR
// write each time) and on reading back through its guest stack frame what it
// just stored there. Here the distance and cone tests run on four lights at
// once, with the original's operations in its order (`vmsum3fp128` is `dpps`
// with mask 0xEF, which adds z² to y² + x²; the reciprocal square root is
// 1/sqrt and one Newton step), so the same lights pass. The lights that do are
// then merged and sorted one by one as the original does.
//
// The light file is in host order (wave C of docs/archived_docs/hot-path-host-order.md:
// course_scenery::LightFileToHostOrder swaps it once where it's parsed), so
// the lights and their groups' words are read without swaps; the kept
// lights are written back in the guest's order for the car lighting.

#include "hooks/lights.h"

#include "guest.h"

#include "base/flags.h"
#include "base/log.h"

#if defined(__aarch64__)
#include "base/neon_sse.h"
#else
#include <simde/x86/sse4.1.h>  // blendvps where SSE4.1 is, else SSE2 (itc-compat)
#endif

#include <cmath>
#include <cstring>
#include <iterator>
#include <utility>

ITC_FLAG_BOOL(native_nearest_lights, true, "ITC",
              "With the matrix math and math flags, CarLighting::Gather's callees native (its "
              "condition, hooks/car_draw.cpp); Lights::FindNearest (sub_820F4128) itself is "
              "always native, four lights tested at once (the light file is host order)");

namespace {

// The scan's four-lane float operations, per CPU (docs/archived_docs/arm-port.md): the
// same IEEE operations in the same order on both, so the same results.
#if defined(__aarch64__)
using V4 = float32x4_t;
inline V4 Set1(float f) { return vdupq_n_f32(f); }
inline V4 Zero() { return vdupq_n_f32(0.0f); }
inline V4 Add(V4 a, V4 b) { return vaddq_f32(a, b); }
inline V4 Sub(V4 a, V4 b) { return vsubq_f32(a, b); }
inline V4 Mul(V4 a, V4 b) { return vmulq_f32(a, b); }
inline V4 Div(V4 a, V4 b) { return vdivq_f32(a, b); }
inline V4 Sqrt(V4 a) { return vsqrtq_f32(a); }
inline V4 FlipSign(V4 a) {
  return vreinterpretq_f32_u32(veorq_u32(vreinterpretq_u32_f32(a), vdupq_n_u32(0x80000000u)));
}
// cmpngtps and cmpnltps (true for NaN), then movmskps.
inline int NotGreaterMask(V4 a, V4 b) { return base::neon::MoveMaskPs(vmvnq_u32(vcgtq_f32(a, b))); }
inline int NotLessMask(V4 a, V4 b) { return base::neon::MoveMaskPs(vmvnq_u32(vcltq_f32(a, b))); }
// blendvps with cmpeqps's mask: b where a lane of x equals y's, else a.
inline V4 BlendWhereEqual(V4 a, V4 b, V4 x, V4 y) { return vbslq_f32(vceqq_f32(x, y), b, a); }
inline void Store(float* out, V4 v) { vst1q_f32(out, v); }
#else
using V4 = __m128;
inline V4 Set1(float f) { return _mm_set1_ps(f); }
inline V4 Zero() { return _mm_setzero_ps(); }
inline V4 Add(V4 a, V4 b) { return _mm_add_ps(a, b); }
inline V4 Sub(V4 a, V4 b) { return _mm_sub_ps(a, b); }
inline V4 Mul(V4 a, V4 b) { return _mm_mul_ps(a, b); }
inline V4 Div(V4 a, V4 b) { return _mm_div_ps(a, b); }
inline V4 Sqrt(V4 a) { return _mm_sqrt_ps(a); }
inline V4 FlipSign(V4 a) { return _mm_xor_ps(a, _mm_castsi128_ps(_mm_set1_epi32(int(0x80000000)))); }
inline int NotGreaterMask(V4 a, V4 b) { return _mm_movemask_ps(_mm_cmpngt_ps(a, b)); }
inline int NotLessMask(V4 a, V4 b) { return _mm_movemask_ps(_mm_cmpnlt_ps(a, b)); }
inline V4 BlendWhereEqual(V4 a, V4 b, V4 x, V4 y) {
  return simde_mm_blendv_ps(a, b, _mm_cmpeq_ps(x, y));
}
inline void Store(float* out, V4 v) { _mm_store_ps(out, v); }
#endif

constexpr uint32_t kSetListOffset = 216;  // the owner's list of light sets
constexpr uint32_t kSetEntryStride = 272;
constexpr uint32_t kGroupCountOffset = 60;
constexpr uint32_t kGroupLightsOffset = 76;
constexpr uint32_t kLightStride = 48;
constexpr uint32_t kOutputStride = 32;
constexpr uint32_t kOutputW = 0x82000A30;  // the float written as each position's w
constexpr int32_t kMostLights = 32;

// A light kept: its first 32 bytes as in the light file (host order, copied
// out), its position and its squared distance.
struct Kept {
  uint8_t bytes[32];
  float x, y, z;
  float distance;
};

struct Query {
  float px, py, pz;
  V4 dx, dy, dz;        // the direction, each component in every lane
  float merge_squared;  // f1 * f1: a light this near one kept is merged with it
  V4 farthest;          // f2, squared
  V4 least_dot;         // f3
  int32_t most;         // r6
};

struct Search {
  Kept kept[kMostLights + 1];  // the last one is where a light goes when it's full
  int32_t count = 0;
};

// The lights of a group that passed both tests, in order: a group scanned
// again passes the same ones (the tests don't depend on what's kept), so
// only these are taken again.
struct Passed {
  struct Light {
    const uint8_t* bytes;  // the light's first byte
    float x, y, z, distance;
  };
  Light lights[64];
  uint32_t count = 0;
  bool overflowed = false;
};

uint32_t LoadLittleEndianU32(uint32_t address) {
  return __builtin_bswap32(guest::LoadU32(address));
}

// A word of the light file (host order since its parse).
uint32_t FileWord(uint32_t address) {
  uint32_t v;
  std::memcpy(&v, guest::Pointer(address), 4);
  return v;
}

// A light's first 16 bytes (host order): x, y, z and w as floats.
V4 LoadRaw(const uint8_t* bytes) {
#if defined(__aarch64__)
  return vreinterpretq_f32_u8(vld1q_u8(bytes));
#else
  return _mm_castsi128_ps(_mm_loadu_si128(reinterpret_cast<const __m128i*>(bytes)));
#endif
}

// One light that passed both tests, as the original's loop at 0x820F42A8
// takes it: dropped or merged into a kept light within the merge distance
// (the nearest such, searching from the last kept), otherwise sorted in by
// distance; once full, the farthest drops off the end.
void Keep(const Query& query, Search& search, const uint8_t* light, float x, float y,
          float z, float distance) {
  Kept& added = search.kept[search.count];
  std::memcpy(added.bytes, light, sizeof(added.bytes));
  added.x = x;
  added.y = y;
  added.z = z;
  added.distance = distance;
  for (int32_t i = search.count - 1; i >= 0; i--) {
    Kept& other = search.kept[i];
    float ex = x - other.x, ey = y - other.y, ez = z - other.z;
    float apart = ez * ez + (ey * ey + ex * ex);
    if (!(apart > query.merge_squared)) {
      if (distance < other.distance) {
        other = added;
      }
      return;
    }
  }
  for (int32_t i = search.count; i > 0; i--) {
    if (!(search.kept[i - 1].distance > search.kept[i].distance)) {
      break;
    }
    std::swap(search.kept[i - 1], search.kept[i]);
  }
  if (search.count < query.most) {
    search.count++;
  }
}

// Tests count lights from lights, four at a time. kPlain: the group's
// lights lie in one plain block at `group` (no choice made per light).
template <bool kPlain>
void ScanGroupIn(const Query& query, Search& search, uint32_t lights, const uint8_t* group,
                 uint32_t count, Passed* passed_lights) {
  auto light_bytes = [&](uint32_t index) -> const uint8_t* {
    if constexpr (kPlain) {
      return group + kLightStride * index;
    } else {
      return guest::Pointer(lights + kLightStride * index);
    }
  };
  const V4 px = Set1(query.px), py = Set1(query.py), pz = Set1(query.pz);
  const V4 zero = Zero(), one = Set1(1.0f), half = Set1(0.5f);
  // Four lights; in_group of them are the group's (a constant 4 in the
  // loop over whole fours below, so it carries no per-lane choice).
  auto four = [&](uint32_t first, uint32_t in_group) __attribute__((always_inline)) {
    // Lanes past the group's end repeat the first of these four lights, and
    // are ignored.
    V4 l0 = LoadRaw(light_bytes(first));
    V4 l1 = LoadRaw(light_bytes(first + (in_group > 1 ? 1 : 0)));
    V4 l2 = LoadRaw(light_bytes(first + (in_group > 2 ? 2 : 0)));
    V4 l3 = LoadRaw(light_bytes(first + (in_group > 3 ? 3 : 0)));
    // Transposed: now x, y, z, w of each light.
#if defined(__aarch64__)
    {
      const float64x2_t t0 = vreinterpretq_f64_f32(vtrn1q_f32(l0, l1));
      const float64x2_t t1 = vreinterpretq_f64_f32(vtrn2q_f32(l0, l1));
      const float64x2_t t2 = vreinterpretq_f64_f32(vtrn1q_f32(l2, l3));
      const float64x2_t t3 = vreinterpretq_f64_f32(vtrn2q_f32(l2, l3));
      l0 = vreinterpretq_f32_f64(vzip1q_f64(t0, t2));
      l1 = vreinterpretq_f32_f64(vzip1q_f64(t1, t3));
      l2 = vreinterpretq_f32_f64(vzip2q_f64(t0, t2));
    }
#else
    _MM_TRANSPOSE4_PS(l0, l1, l2, l3);
#endif
    V4 dx = Sub(l0, px), dy = Sub(l1, py), dz = Sub(l2, pz);
    V4 distance = Add(Mul(dz, dz), Add(Mul(dy, dy), Mul(dx, dx)));
    int valid = (1 << in_group) - 1;
    int near = NotGreaterMask(distance, query.farthest) & valid;
    if (near == 0) {
      return;
    }
    // The direction to each light (0 for one at the point), as the original:
    // 1/sqrt, then r + r * -((d / 2) * r² - 1/2).
    V4 r = Div(one, Sqrt(distance));
    V4 step = FlipSign(Sub(Mul(Mul(distance, half), Mul(r, r)), half));
    r = Add(Mul(r, step), r);
    V4 nx = BlendWhereEqual(Mul(dx, r), distance, distance, zero);
    V4 ny = BlendWhereEqual(Mul(dy, r), distance, distance, zero);
    V4 nz = BlendWhereEqual(Mul(dz, r), distance, distance, zero);
    V4 dot = Add(Add(zero, Mul(nz, query.dz)), Add(Mul(ny, query.dy), Mul(nx, query.dx)));
    int passed = near & NotLessMask(dot, query.least_dot);
    if (passed == 0) {
      return;
    }
    alignas(16) float xs[4], ys[4], zs[4], distances[4];
    Store(xs, l0);
    Store(ys, l1);
    Store(zs, l2);
    Store(distances, distance);
    for (; passed; passed &= passed - 1) {
      int lane = __builtin_ctz(passed);
      const uint8_t* light = light_bytes(first + lane);
      Keep(query, search, light, xs[lane], ys[lane], zs[lane], distances[lane]);
      if (passed_lights) {
        if (passed_lights->count < std::size(passed_lights->lights)) {
          passed_lights->lights[passed_lights->count++] = {light, xs[lane], ys[lane], zs[lane],
                                                           distances[lane]};
        } else {
          passed_lights->overflowed = true;
        }
      }
    }
  };
  // The same fours in the same order as one loop with a short last four.
  uint32_t first = 0;
  for (; count - first >= 4; first += 4) {
    four(first, 4);
  }
  if (first < count) {
    four(first, count - first);
  }
}

void ScanGroup(const Query& query, Search& search, uint32_t lights,
               uint32_t count, Passed* passed_lights) {
  // The group's lights translated once when they lie in one plain block (a
  // file's blob, the heap), else light by light as before.
  const uint8_t* group =
      count - 1 < (1u << 24) ? guest::PlainRange(lights, kLightStride * (count - 1) + 32) : nullptr;
  if (group) [[likely]] {
    ScanGroupIn<true>(query, search, lights, group, count, passed_lights);
  } else {
    ScanGroupIn<false>(query, search, lights, nullptr, count, passed_lights);
  }
}

// The search as the original's loops at 0x820F41A8 walk it: each light set
// in the owner's list, each entry of a set (through sub_82294730's offset
// table), and the entry's group of lights as many times as its count says
// (the scans after the first take the lights the first passed, unless there
// were too many to keep).
void FindNearest(uint32_t owner, const Query& query, Search& search) {
  uint32_t list = owner + kSetListOffset;
  for (uint32_t i = 0; i < guest::LoadU32(list); i++) {
    uint32_t entry = guest::LoadU32(list + 8) + kSetEntryStride * i;
    uint32_t set = guest::LoadU32(guest::LoadU32(entry + 12) + 80);
    if (set == 0) {
      continue;
    }
    for (uint32_t j = 0; j < LoadLittleEndianU32(set); j++) {
      uint32_t block = set + LoadLittleEndianU32(set + 4 + 4 * j);
      uint32_t scans = FileWord(block);
      uint32_t lights = FileWord(block + kGroupCountOffset);
      if (lights == 0) {
        continue;
      }
      if (scans == 1) {
        ScanGroup(query, search, block + kGroupLightsOffset, lights, nullptr);
        continue;
      }
      Passed passed;
      for (uint32_t scan = 0; scan < scans; scan++) {
        if (scan == 0 || passed.overflowed) {
          ScanGroup(query, search, block + kGroupLightsOffset, lights,
                    scan == 0 ? &passed : nullptr);
          continue;
        }
        for (uint32_t k = 0; k < passed.count; k++) {
          const Passed::Light& light = passed.lights[k];
          Keep(query, search, light.bytes, light.x, light.y, light.z, light.distance);
        }
      }
    }
  }
}

// Writes the kept lights as the original does, in the guest's order:
// position, the w at kOutputW, then the light's bytes 16-31 (its words
// 4 to 7, swapped back from the file's host order).
void Write(const Search& search, uint32_t output) {
  uint8_t w[4];
  std::memcpy(w, guest::Pointer(kOutputW), 4);
  for (int32_t i = 0; i < search.count; i++) {
    uint8_t* out = guest::Pointer(output + kOutputStride * i);
    for (uint32_t k = 0; k < 8; k++) {
      if (k == 3) {
        std::memcpy(out + 12, w, 4);
        continue;
      }
      uint32_t v;
      std::memcpy(&v, search.kept[i].bytes + 4 * k, 4);
      guest::StoreU32At(out + 4 * k, v);
    }
  }
}

// The original compares each light's single-precision distance with f2
// (bgt: skipped above it) and its dot product with f3 (blt: skipped below
// it) in double. A float d is above a double x exactly when it is above the
// largest float not above x (no float lies between them), and below x
// exactly when it is below the smallest float not below x; NaN stays NaN
// (no comparison true either way). So the float lanes give the original's
// answers for any f2 and f3 (its callers pass single-precision values).
float FloatAtMost(double x) {
  float f = float(x);
  if (double(f) > x) {
    f = std::nextafter(f, -INFINITY);
  }
  return f;
}
float FloatAtLeast(double x) {
  float f = float(x);
  if (double(f) < x) {
    f = std::nextafter(f, INFINITY);
  }
  return f;
}

}  // namespace

namespace lights {

uint32_t FindNearest(uint32_t owner, uint32_t output, uint32_t point, int32_t most,
                     uint32_t direction, double f1, double f2, double f3) {
  ITC_NATIVE_RUNNING("sub_820F4128 Lights::FindNearest");
  if (guest::LoadU32(owner + kSetListOffset) == 0 || most > kMostLights) {
    return 0;
  }
  Query query;
  query.px = guest::LoadFloat(point);
  query.py = guest::LoadFloat(point + 4);
  query.pz = guest::LoadFloat(point + 8);
  direction &= ~0xFu;
  query.dx = Set1(guest::LoadFloat(direction));
  query.dy = Set1(guest::LoadFloat(direction + 4));
  query.dz = Set1(guest::LoadFloat(direction + 8));
  query.merge_squared = float(f1 * f1);
  query.farthest = Set1(FloatAtMost(f2));
  query.least_dot = Set1(FloatAtLeast(f3));
  query.most = most;
  Search search;
  FindNearest(owner, query, search);
  Write(search, output);
  return uint32_t(search.count);
}

}  // namespace lights

// Lights::FindNearest (sub_820F4128) has no adapter (removed 2026-11-13, B7
// loop): its only caller in play, the car draw's lighting (sub_820C9170,
// src/car_draw/lighting.cpp), calls lights::FindNearest above; the car
// lighting's original reaches it through its direct entry
// (hooks/direct/unit_47.cpp).
