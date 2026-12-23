// See cars.h.

#include "draws/cars/cars.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>
#include <unordered_map>

#if defined(__SSSE3__)
#include <tmmintrin.h>
#elif defined(__SSE2__)
#include <emmintrin.h>
#elif defined(__aarch64__)
#include <arm_neon.h>
#endif

#include "base/flags.h"
#include "base/flat_map.h"
#include "base/hash.h"
#include "base/int_hash.h"
#include "base/log.h"
#include "debug/tick_parts.h"
#include "draws/cars/cached_meshes.h"
#include "draws/cars/car.h"
#include "draws/draws.h"
#include "guest.h"
#include "native/shaders.h"
#include "native/state.h"
#include "render/state.h"
#include "scenery_lists/batches.h"
#include "schema/scenery_lists.h"
#include "scenery_lists/scenery_lists.h"
#if defined(ITC_ENHANCED_RENDERING)
#include "vr/garage_cabin.h"
#endif

ITC_FLAG_BOOL(scene_cars_draws_black, false, "ITC",
              "A debugging aid for our car draws (docs/archived_docs/shader-rework.md, steps 4 and 5): their "
              "lights and material colors left black (their surfaces show black, to see which "
              "are ours)");

ITC_FLAG_BOOL(scene_cars_check_cached, false, "ITC",
              "Convert each car mesh taken from the asset cache as well, and log any that differ");
ITC_FLAG_BOOL(scene_cars_share_skinned, true, "ITC",
              "Our car draws' skinned shapes (the morphed wheels): a blend's vertices "
              "converted once a frame, shared by the passes drawing the same bytes, and the "
              "shapes' indices kept in a mesh of their own instead of sent again with each "
              "frame mesh. Off: converted and sent for each draw, as before");

namespace draws::cars {

namespace {

namespace V = draws::cars::vertex;
using Vec4 = std::array<float, 4>;

// The game's vertex shaders that normalize the normal (variants.txt's
// NORMALIZE_NORMAL: vs_04, vs_05, vs_09), by their microcode hashes as
// shaders.json has them (its hash and lookup_hash).
constexpr uint64_t kNormalizing[] = {
    0x5C74FD27B62E9881ull, 0x92D1BAEBC654F09Aull, 0xB4B2C218930C8A30ull,
};

// The keyed values (as course_frame's): the scene block's slots from
// kShadowMatrix to kFlags (VS c14-c17, PS c77, UseProjTex), then sampler
// 7's texture (its words in a vec4's bits: texture, filter).
constexpr uint32_t kKeyedShadowMatrix = 0;  // 4
constexpr uint32_t kKeyedShadowMapSize = 4;
constexpr uint32_t kKeyedFlags = 5;
constexpr uint32_t kKeyedTexture = 6;
constexpr uint32_t kKeyedAll = 7;
static_assert(scene::kShadowMapSize == scene::kShadowMatrix + 4 &&
              scene::kFlags == scene::kShadowMatrix + 5);

struct Keyed {
  Vec4 slots[kKeyedAll] = {};
};
struct Event {
  uint32_t key, index;
  Vec4 value;
};
std::vector<Event> g_events;
Keyed g_end;  // after every chunk of the frames handed over
constexpr size_t kMaxEvents = 4096;

void SortEvents() {
  std::stable_sort(g_events.begin(), g_events.end(),
                   [](const Event& a, const Event& b) { return a.key < b.key; });
}
void Fold() {
  SortEvents();
  for (const Event& e : g_events) {
    g_end.slots[e.index] = e.value;
  }
  g_events.clear();
}
void Push(uint32_t key, uint32_t index, const Vec4& value) {
  if (g_events.size() >= kMaxEvents) [[unlikely]] {
    Fold();  // the hand-over isn't being called (our draws off)
  }
  g_events.push_back({key, index, value});
}
Keyed Resolve(uint32_t key) {
  Keyed k = g_end;
  for (const Event& e : g_events) {
    if (e.key >= key) {
      break;
    }
    k.slots[e.index] = e.value;
  }
  return k;
}

// Blocks kept by their bytes (docs/archived_docs/shader-rework.md, step 6): a draw whose
// bytes a block holds already takes that block, so nothing is sent again
// when the frame's order shifts; new bytes go into a block no draw has taken
// for kUnusedFrames hand-overs, else a new one.
struct PooledBlock {
  uint32_t block = 0;
  uint64_t hash = 0;
  uint64_t used = 0;  // the hand-over it was last taken in
  std::vector<float> bytes;
};
struct Pool {
  static constexpr uint64_t kUnusedFrames = 8;
  std::vector<PooledBlock> blocks;
  // Bytes' hash: index in blocks (the first block to hold them; rebuilt
  // when EndFrame frees blocks: the table has no erase).
  base::FlatMap<uint64_t, uint32_t, base::IdentityHash> by_hash;
  std::vector<uint32_t> free;                      // indexes not in by_hash
  uint64_t frame = 0;
  uint32_t last = UINT32_MAX;  // the block the last Take gave (a part's lists repeat it)
  uint32_t Take(const float* data, size_t floats) {
    const size_t size = floats * 4;
    if (last != UINT32_MAX) {
      PooledBlock& b = blocks[last];
      if (b.bytes.size() == floats && std::memcmp(b.bytes.data(), data, size) == 0) {
        b.used = frame;
        return b.block;
      }
    }
    const uint64_t hash = base::Hash64(data, size, size);
    if (auto it = by_hash.find(hash); it != by_hash.end()) {
      PooledBlock& b = blocks[it->second];
      if (b.bytes.size() == floats && std::memcmp(b.bytes.data(), data, size) == 0) {
        b.used = frame;
        last = it->second;
        return b.block;
      }
      // Another's bytes under the same hash: that block keeps them.
    }
    uint32_t index;
    if (!free.empty()) {
      index = free.back();
      free.pop_back();
    } else {
      index = uint32_t(blocks.size());
      blocks.emplace_back().block = draws::NewBlock();
    }
    PooledBlock& b = blocks[index];
    draws::UpdateBlock(b.block, data, uint32_t(size));
    b.bytes.assign(data, data + floats);
    b.hash = hash;
    b.used = frame;
    if (by_hash.find(hash) == by_hash.end()) {
      by_hash.Set(hash, index);
    }
    last = index;
    return b.block;
  }
  // At the hand-over: blocks no draw took for a while given back.
  void EndFrame() {
    frame++;
    last = UINT32_MAX;
    if (frame % kUnusedFrames != 0) {
      return;
    }
    bool freed = false;
    for (uint32_t i = 0; i < blocks.size(); i++) {
      PooledBlock& b = blocks[i];
      if (b.used + kUnusedFrames < frame && !b.bytes.empty()) {
        b.bytes.clear();
        free.push_back(i);
        freed = true;
      }
    }
    if (freed) {
      by_hash.clear();
      for (uint32_t i = 0; i < blocks.size(); i++) {
        if (!blocks[i].bytes.empty() && by_hash.find(blocks[i].hash) == by_hash.end()) {
          by_hash.Set(blocks[i].hash, i);
        }
      }
    }
  }
};
Pool g_scene_blocks, g_object_blocks, g_material_blocks;

// This frame's runs whose scene block and shadow map are filled at the
// hand-over.
struct Pending {
  uint32_t list = 0, key = 0;
  uint32_t draws = 0;   // its list's draws, given the scene block at the hand-over
  uint32_t lights = 0;  // its scene block's slots 0-62: g_lights_sets' index
  // Its draws' sampler 7 bindings: g_shadow_bindings[first, first + count).
  uint32_t shadow_first = 0, shadow_count = 0;
};
std::vector<Pending> g_pending;
// This frame's distinct lights (scene slots 0-62; the lists of a packet
// mostly share one or a few), each list's by index.
struct LightsSet {
  Vec4 slots[63];
};
std::vector<LightsSet> g_lights_sets;
std::vector<std::pair<uint32_t, uint32_t>> g_shadow_bindings;  // (draw, binding)

struct Counts {
  uint64_t runs = 0, parts = 0, no_program = 0, no_mesh = 0;
} g_counts;
std::vector<uint64_t> g_unknown_logged;
std::vector<uint32_t> g_programs_logged;

float Float(uint32_t bits) {
  float f;
  std::memcpy(&f, &bits, 4);
  return f;
}

bool Normalizes(uint64_t vertex_shader) {
  return std::find(std::begin(kNormalizing), std::end(kNormalizing), vertex_shader) !=
         std::end(kNormalizing);
}

// --- The vertices' conversion (car.h's layout from the 360's streams) ---

// A word of a stream as the 360's vertex fetch sees it (course_meshes'):
// read in the host's order, then swapped by its endian mode `E`.
template <uint32_t E>
inline uint32_t SwapWord(uint32_t v) {
  if constexpr (E == 1) {
    return (v & 0xFF00FF00u) >> 8 | (v & 0x00FF00FFu) << 8;
  } else if constexpr (E == 2) {
    return __builtin_bswap32(v);
  } else if constexpr (E == 3) {
    return v >> 16 | v << 16;
  } else {
    return v;
  }
}
template <uint32_t E>
inline uint32_t FetchWordAs(const uint8_t* p) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  return SwapWord<E>(v);
}
uint32_t FetchWord(const uint8_t* p, uint32_t endian) {
  switch (endian & 3) {
    case 1: return FetchWordAs<1>(p);
    case 2: return FetchWordAs<2>(p);
    case 3: return FetchWordAs<3>(p);
    default: return FetchWordAs<0>(p);
  }
}

// The 360's D3DDECLTYPE values the cars' declarations use (bits 0-5 the
// fetch format, from bit 10 the swizzle), and D3DDECLUSAGE.
constexpr uint32_t kFloat2 = 0x002C23A5;    // 32_32_FLOAT, xy01
constexpr uint32_t kFloat3 = 0x002A23B9;    // 32_32_32_FLOAT, xyz1
constexpr uint32_t kFloat4 = 0x001A23A6;    // 32_32_32_32_FLOAT, xyzw
constexpr uint32_t kFloat16x4 = 0x001A2360; // 16_16_16_16_FLOAT, xyzw
constexpr uint32_t kFloat16x2 = 0x002C235F; // 16_16_FLOAT, xy01
constexpr uint32_t kD3dColor = 0x00182886;  // 8_8_8_8 normalized, swizzle zyxw
constexpr uint8_t kUsagePosition = 0, kUsageNormal = 3, kUsageTexcoord = 5, kUsageTangent = 6,
                  kUsageColor = 10;

uint32_t ElementSize(uint32_t type) {
  switch (type) {
    case kFloat2: return 8;
    case kFloat3: return 12;
    case kFloat4: return 16;
    case kFloat16x4: return 8;
    case kFloat16x2:
    case kD3dColor: return 4;
    default: return 0;
  }
}

constexpr uint32_t kOneBits = 0x3F800000u;  // 1.0f

// A half's float bits, exact (halves widen without rounding): normals by
// moving the exponent and mantissa into place, denormals as the mantissa
// times 2^-24 (exact, the product normal), infinities kept, NaNs made the
// quiet NaN 0x7FC00000 (their payload dropped) with the sign kept.
[[maybe_unused]] inline uint32_t HalfBits(uint32_t h) {
  const uint32_t sign = (h & 0x8000u) << 16, em = h & 0x7FFFu;
  if (em >= 0x7C00u) {
    return sign | (em == 0x7C00u ? 0x7F800000u : 0x7FC00000u);
  }
  if (em >= 0x400u) {
    return sign | ((em << 13) + (112u << 23));
  }
  uint32_t bits;
  const float f = float(em) * 0x1p-24f;
  std::memcpy(&bits, &f, 4);
  return sign | bits;
}

// A half-float pair's word with x in its low 16 bits, from a fetched word:
// the 8-in-32 swap leaves the pair's first half (x) high (course_meshes').
template <uint32_t E>
inline uint32_t HalfPair(uint32_t fetched) {
  return E == 2 ? fetched >> 16 | fetched << 16 : fetched;
}

// A D3DCOLOR's fetched word (0xAARRGGBB; the swizzle zyxw gives r, g, b, a)
// with its bytes in that order from the lowest: 0xAABBGGRR.
inline uint32_t ColorRgba(uint32_t w) {
  return (w & 0xFF00FF00u) | (w >> 16 & 0xFFu) | (w & 0xFFu) << 16;
}

// An element's components as four floats in `o` (16 bytes), for one
// vertex: scalar (the paths without SIMD and nothing else).
template <uint32_t E, uint32_t N>
inline void FloatsScalar(const uint8_t* p, uint8_t* o) {
  uint32_t w[4] = {0, 0, 0, kOneBits};
  for (uint32_t c = 0; c < N; c++) {
    w[c] = FetchWordAs<E>(p + 4 * c);
  }
  std::memcpy(o, w, 16);
}
template <uint32_t E, uint32_t Words>
inline void HalvesScalar(const uint8_t* p, uint8_t* o, bool w_one) {
  uint32_t w[4] = {0, 0, 0, kOneBits};
  for (uint32_t i = 0; i < Words; i++) {
    const uint32_t pair = HalfPair<E>(FetchWordAs<E>(p + 4 * i));
    w[2 * i] = HalfBits(pair & 0xFFFF);
    w[2 * i + 1] = HalfBits(pair >> 16);
  }
  if (w_one) {
    w[3] = kOneBits;
  }
  std::memcpy(o, w, 16);
}
template <uint32_t E>
inline void ColorScalar(const uint8_t* p, uint8_t* o, bool w_one) {
  const uint32_t c = ColorRgba(FetchWordAs<E>(p));
  float f[4];
  for (uint32_t i = 0; i < 4; i++) {
    f[i] = float(c >> (8 * i) & 0xFF) / 255.0f;
  }
  if (w_one) {
    f[3] = 1.0f;
  }
  std::memcpy(o, f, 16);
}

// The same with SIMD (docs/archived_docs/simd-improvements.md, 3b): a vertex's element a
// vector, bit for bit the scalar forms' (tested over all 65,536 halves and
// every type and endian mode against the old Decode).
#if defined(__SSE2__)
// Each 32-bit lane swapped by endian mode `E` (FetchWord's).
template <uint32_t E>
inline __m128i SwapLanes(__m128i v) {
  if constexpr (E == 1) {
    return _mm_or_si128(_mm_slli_epi16(v, 8), _mm_srli_epi16(v, 8));
  } else if constexpr (E == 2) {
#if defined(__SSSE3__)
    return _mm_shuffle_epi8(v, _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12));
#else
    // SSE2 alone (itc-compat): each 16-bit half's bytes, then the halves.
    v = _mm_or_si128(_mm_slli_epi16(v, 8), _mm_srli_epi16(v, 8));
    return _mm_shufflehi_epi16(_mm_shufflelo_epi16(v, _MM_SHUFFLE(2, 3, 0, 1)),
                               _MM_SHUFFLE(2, 3, 0, 1));
#endif
  } else if constexpr (E == 3) {
    return _mm_shufflehi_epi16(_mm_shufflelo_epi16(v, _MM_SHUFFLE(2, 3, 0, 1)),
                               _MM_SHUFFLE(2, 3, 0, 1));
  } else {
    return v;
  }
}
inline __m128i Load32(const uint8_t* p) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  return _mm_cvtsi32_si128(int(v));
}
inline __m128i Select(__m128i mask, __m128i a, __m128i b) {
  return _mm_or_si128(_mm_and_si128(mask, a), _mm_andnot_si128(mask, b));
}
inline __m128i OneW() { return _mm_setr_epi32(0, 0, 0, int(kOneBits)); }
inline __m128i WithOneW(__m128i v) {
  return _mm_or_si128(_mm_and_si128(v, _mm_setr_epi32(-1, -1, -1, 0)), OneW());
}
// Four halves (zero-extended 32-bit lanes) as HalfBits gives them: one
// integer path for compat and the main build (neither has F16C).
inline __m128i HalvesToFloats(__m128i h) {
  const __m128i sign = _mm_slli_epi32(_mm_and_si128(h, _mm_set1_epi32(0x8000)), 16);
  const __m128i em = _mm_and_si128(h, _mm_set1_epi32(0x7FFF));
  const __m128i normal = _mm_add_epi32(_mm_slli_epi32(em, 13), _mm_set1_epi32(112 << 23));
  const __m128i small =
      _mm_castps_si128(_mm_mul_ps(_mm_cvtepi32_ps(em), _mm_set1_ps(0x1p-24f)));
  __m128i bits = Select(_mm_cmplt_epi32(em, _mm_set1_epi32(0x400)), small, normal);
  bits = Select(_mm_cmpeq_epi32(em, _mm_set1_epi32(0x7C00)), _mm_set1_epi32(0x7F800000), bits);
  bits = Select(_mm_cmpgt_epi32(em, _mm_set1_epi32(0x7C00)), _mm_set1_epi32(0x7FC00000), bits);
  return _mm_or_si128(bits, sign);
}
template <uint32_t E, uint32_t N>
inline void FloatsVector(const uint8_t* p, uint8_t* o) {
  __m128i v;
  if constexpr (N == 4) {
    v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p));
  } else if constexpr (N == 3) {
    v = _mm_unpacklo_epi64(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(p)), Load32(p + 8));
  } else {
    v = _mm_loadl_epi64(reinterpret_cast<const __m128i*>(p));
  }
  v = SwapLanes<E>(v);  // the lanes past N stay 0 (0.0f)
  if constexpr (N < 4) {
    v = _mm_or_si128(v, OneW());
  }
  _mm_storeu_si128(reinterpret_cast<__m128i*>(o), v);
}
template <uint32_t E, uint32_t Words>
inline void HalvesVector(const uint8_t* p, uint8_t* o, bool w_one) {
  __m128i v = Words == 2 ? _mm_loadl_epi64(reinterpret_cast<const __m128i*>(p)) : Load32(p);
  // The fetch's swap and HalfPair's together: x in each word's low half.
  // Modes 1 and 2: each half's bytes exchanged; mode 3: the halves.
  v = SwapLanes<(E == 2 ? 1 : E)>(v);
  v = HalvesToFloats(_mm_unpacklo_epi16(v, _mm_setzero_si128()));
  if (Words == 1) {
    v = _mm_or_si128(v, OneW());  // z, w from the zero halves: 0, then 1
  } else if (w_one) {
    v = WithOneW(v);
  }
  _mm_storeu_si128(reinterpret_cast<__m128i*>(o), v);
}
template <uint32_t E>
inline void ColorVector(const uint8_t* p, uint8_t* o, bool w_one) {
  __m128i v = _mm_cvtsi32_si128(int(ColorRgba(FetchWordAs<E>(p))));
  v = _mm_unpacklo_epi16(_mm_unpacklo_epi8(v, _mm_setzero_si128()), _mm_setzero_si128());
  // Divided by 255, as the scalar form (not the reciprocal's product).
  v = _mm_castps_si128(_mm_div_ps(_mm_cvtepi32_ps(v), _mm_set1_ps(255.0f)));
  if (w_one) {
    v = WithOneW(v);
  }
  _mm_storeu_si128(reinterpret_cast<__m128i*>(o), v);
}
#define ITC_CARS_VECTOR 1
#elif defined(__aarch64__)
template <uint32_t E>
inline uint8x16_t SwapLanes(uint8x16_t v) {
  if constexpr (E == 1) {
    return vrev16q_u8(v);
  } else if constexpr (E == 2) {
    return vrev32q_u8(v);
  } else if constexpr (E == 3) {
    return vreinterpretq_u8_u16(vrev32q_u16(vreinterpretq_u16_u8(v)));
  } else {
    return v;
  }
}
template <uint32_t E>
inline uint8x8_t SwapLanes8(uint8x8_t v) {
  if constexpr (E == 1) {
    return vrev16_u8(v);
  } else if constexpr (E == 2) {
    return vrev32_u8(v);
  } else if constexpr (E == 3) {
    return vreinterpret_u8_u16(vrev32_u16(vreinterpret_u16_u8(v)));
  } else {
    return v;
  }
}
inline uint8x8_t Load32x8(const uint8_t* p) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  return vreinterpret_u8_u32(vset_lane_u32(v, vdup_n_u32(0), 0));
}
template <uint32_t E, uint32_t N>
inline void FloatsVector(const uint8_t* p, uint8_t* o) {
  uint8x16_t v;
  if constexpr (N == 4) {
    v = vld1q_u8(p);
  } else if constexpr (N == 3) {
    v = vcombine_u8(vld1_u8(p), Load32x8(p + 8));
  } else {
    v = vcombine_u8(vld1_u8(p), vdup_n_u8(0));
  }
  uint32x4_t w = vreinterpretq_u32_u8(SwapLanes<E>(v));  // lanes past N stay 0
  if constexpr (N < 4) {
    w = vsetq_lane_u32(kOneBits, w, 3);
  }
  vst1q_u32(reinterpret_cast<uint32_t*>(o), w);
}
template <uint32_t E, uint32_t Words>
inline void HalvesVector(const uint8_t* p, uint8_t* o, bool w_one) {
  uint8x8_t b = Words == 2 ? vld1_u8(p) : Load32x8(p);
  b = SwapLanes8<(E == 2 ? 1 : E)>(b);  // as the SSE2 path's
  const uint16x4_t h = vreinterpret_u16_u8(b);
  uint32x4_t w = vreinterpretq_u32_f32(vcvt_f32_f16(vreinterpret_f16_u16(h)));
  // NaNs as HalfBits makes them (vcvt keeps their payload, quieted).
  const uint32x4_t wide = vmovl_u16(h);
  const uint32x4_t nan = vcgtq_u32(vandq_u32(wide, vdupq_n_u32(0x7FFF)), vdupq_n_u32(0x7C00));
  const uint32x4_t nan_bits =
      vorrq_u32(vshlq_n_u32(vandq_u32(wide, vdupq_n_u32(0x8000)), 16), vdupq_n_u32(0x7FC00000));
  w = vbslq_u32(nan, nan_bits, w);
  if (Words == 1 || w_one) {
    w = vsetq_lane_u32(kOneBits, w, 3);  // (Words 1: z from a zero half, 0)
  }
  vst1q_u32(reinterpret_cast<uint32_t*>(o), w);
}
template <uint32_t E>
inline void ColorVector(const uint8_t* p, uint8_t* o, bool w_one) {
  const uint8x8_t b = vreinterpret_u8_u32(vdup_n_u32(ColorRgba(FetchWordAs<E>(p))));
  const uint32x4_t c = vmovl_u16(vget_low_u16(vmovl_u8(b)));
  // Divided by 255, as the scalar form (not the reciprocal's product).
  float32x4_t f = vdivq_f32(vcvtq_f32_u32(c), vdupq_n_f32(255.0f));
  if (w_one) {
    f = vsetq_lane_f32(1.0f, f, 3);
  }
  vst1q_f32(reinterpret_cast<float*>(o), f);
}
#define ITC_CARS_VECTOR 1
#endif

// A declaration's element as ConvertVertices takes it.
struct Element {
  bool present = false;
  uint32_t stream = 0, offset = 0, type = 0;
  bool operator==(const Element&) const = default;
};
// By our layout's attribute: position, normal, tangent, color, uv0-2.
constexpr uint32_t kTo[7] = {V::kPosition, V::kNormal, V::kTangent, V::kColor,
                             V::kUv0, V::kUv1, V::kUv2};

// Vertices converted a block at a time, an attribute column at a time
// (the type and endian mode known for the column's loop), so a block's
// output stays in the cache between columns.
constexpr uint32_t kBlockVertices = 64;

template <uint32_t E, uint32_t N>
void FloatColumn(const uint8_t* p, uint32_t stride, uint32_t count, uint8_t* o) {
  for (uint32_t v = 0; v < count; v++, p += stride, o += V::kStride) {
#if defined(ITC_CARS_VECTOR)
    FloatsVector<E, N>(p, o);
#else
    FloatsScalar<E, N>(p, o);
#endif
  }
}
template <uint32_t E, uint32_t Words>
void HalfColumn(const uint8_t* p, uint32_t stride, uint32_t count, uint8_t* o, bool w_one) {
  for (uint32_t v = 0; v < count; v++, p += stride, o += V::kStride) {
#if defined(ITC_CARS_VECTOR)
    HalvesVector<E, Words>(p, o, w_one);
#else
    HalvesScalar<E, Words>(p, o, w_one);
#endif
  }
}
template <uint32_t E>
void ColorColumn(const uint8_t* p, uint32_t stride, uint32_t count, uint8_t* o, bool w_one) {
  for (uint32_t v = 0; v < count; v++, p += stride, o += V::kStride) {
#if defined(ITC_CARS_VECTOR)
    ColorVector<E>(p, o, w_one);
#else
    ColorScalar<E>(p, o, w_one);
#endif
  }
}
// `w_one`: the position's w made 1 (all but kFloat4's keep the decode's).
template <uint32_t E>
void Column(uint32_t type, const uint8_t* p, uint32_t stride, uint32_t count, uint8_t* o,
            bool w_one) {
  switch (type) {
    case kFloat2: FloatColumn<E, 2>(p, stride, count, o); break;
    case kFloat3: FloatColumn<E, 3>(p, stride, count, o); break;
    case kFloat4: FloatColumn<E, 4>(p, stride, count, o); break;
    case kFloat16x4: HalfColumn<E, 2>(p, stride, count, o, w_one); break;
    case kFloat16x2: HalfColumn<E, 1>(p, stride, count, o, w_one); break;
    case kD3dColor: ColorColumn<E>(p, stride, count, o, w_one); break;
    default: break;
  }
}

// The segment's vertices (`in.vertex_count` of them) in car.h's layout at
// `out`, every byte written; `elements` by our layout's attribute, each
// present one's stream, offset and type checked against `in` already.
void ConvertVertices(const Element (&elements)[7], const SegmentStreams& in, uint8_t* out) {
  for (uint32_t first = 0; first < in.vertex_count; first += kBlockVertices) {
    const uint32_t count = std::min(kBlockVertices, in.vertex_count - first);
    uint8_t* block = out + size_t(first) * V::kStride;
    for (uint32_t a = 0; a < 7; a++) {
      uint8_t* o = block + kTo[a];
      const Element& el = elements[a];
      if (!el.present) {
        // None: zeros, the color white.
        const float c = a == 3 ? 1.0f : 0.0f;
        const float f[4] = {c, c, c, c};
        for (uint32_t v = 0; v < count; v++) {
          std::memcpy(o + size_t(v) * V::kStride, f, 16);
        }
        continue;
      }
      const uint32_t stride = in.strides[el.stream];
      const uint8_t* p = in.bytes[el.stream] + size_t(first) * stride + el.offset;
      const bool w_one = a == 0 && el.type != kFloat4;
      switch (in.endians[el.stream] & 3) {
        case 1: Column<1>(el.type, p, stride, count, o, w_one); break;
        case 2: Column<2>(el.type, p, stride, count, o, w_one); break;
        case 3: Column<3>(el.type, p, stride, count, o, w_one); break;
        default: Column<0>(el.type, p, stride, count, o, w_one); break;
      }
    }
    for (uint32_t v = 0; v < count; v++) {
      uint8_t* o = block + size_t(v) * V::kStride;
      if (in.words_at == kNoWords) {
        // A part's own mesh: part 0, layers and offsets 0.
        std::memset(o + V::kLayers, 0, V::kStride - V::kLayers);
        continue;
      }
      const uint32_t e = in.endians[0];
      const uint8_t* w = in.bytes[0] + size_t(first + v) * in.strides[0] + in.words_at;
      const uint32_t part = uint32_t(Float(FetchWord(w, e)));
      const uint32_t layers[2] = {uint32_t(Float(FetchWord(w + 4, e))),
                                  uint32_t(Float(FetchWord(w + 8, e)))};
      std::memcpy(o + V::kLayers, layers, 8);
      for (uint32_t i = 0; i < 8; i++) {
        const uint32_t bits = FetchWord(w + 12 + 4 * i, e);
        std::memcpy(o + V::kOffsets01 + 4 * i, &bits, 4);
      }
      std::memcpy(o + V::kPart, &part, 4);
      std::memset(o + V::kPart + 4, 0, V::kStride - V::kPart - 4);  // the padding
    }
  }
}

// --- end of the vertices' conversion ---

}  // namespace

namespace {

// The declaration's elements by our layout's attribute (D3DVERTEXELEMENT9
// as the library keeps them: +24 the count, +52 12-byte elements: +0 the
// stream, +2 the offset, +4 the type, +9 the usage, +10 the usage index),
// each checked against the streams' count and strides; false when it has
// an element the layout doesn't take, or no position.
bool ReadDeclaration(const SegmentStreams& in, Element (&elements)[7]) {
  if (!in.declaration || in.stream_count == 0 || in.stream_count > 3) {
    return false;
  }
  for (Element& el : elements) {
    el = Element{};
  }
  const uint32_t count = guest::LoadU32(in.declaration + 24);
  if (count > 32) {
    return false;
  }
  for (uint32_t i = 0; i < count; i++) {
    const uint32_t e = in.declaration + 52 + 12 * i;
    const Element el{true, guest::LoadU16(e), guest::LoadU16(e + 2), guest::LoadU32(e + 4)};
    const uint8_t usage = guest::LoadU8(e + 9), index = guest::LoadU8(e + 10);
    if (el.stream == 0xFF) {
      break;  // D3DDECL_END
    }
    int to = -1;
    if (usage == kUsagePosition && index == 0) {
      to = 0;
    } else if (usage == kUsageNormal && index == 0) {
      to = 1;
    } else if ((usage == kUsageNormal && index == 1) || (usage == kUsageTangent && index == 0)) {
      to = 2;
    } else if (usage == kUsageColor && index == 0) {
      to = 3;
    } else if (usage == kUsageTexcoord && index < 3) {
      to = 4 + index;
    }
    const uint32_t size = ElementSize(el.type);
    if (to < 0 || size == 0 || el.stream >= in.stream_count || el.offset % 4 != 0 ||
        el.offset + size > in.strides[el.stream]) {
      static int logged = 0;
      if (logged++ < 10) {
        ITC_LOG_WARN("car draws: declaration {:08X}'s element usage {}.{} (stream {} +{}, type "
                     "{:08X}) not taken: the segment has no mesh",
                     in.declaration, usage, index, el.stream, el.offset, el.type);
      }
      return false;
    }
    elements[to] = el;
  }
  return elements[0].present;
}

// The elements of the declaration models::VertexDeclaration gives for a static
// shape's stream types, as ReadDeclaration reads them; false for types no
// shape whose vertices stay as its file has them has. PartMeshFor takes a mesh made with
// them only when they're the declaration's.
bool ElementsByTypes(const uint32_t types[3], Element (&elements)[7]) {
  for (Element& el : elements) {
    el = Element{};
  }
  switch (types[0]) {
    case 16: elements[6] = {true, 0, 12, kFloat16x2}; [[fallthrough]];
    case 15: elements[5] = {true, 0, 8, kFloat16x2}; [[fallthrough]];
    case 14: elements[4] = {true, 0, 4, kFloat16x2}; [[fallthrough]];
    case 0: elements[3] = {true, 0, 0, kD3dColor}; break;
    default: return false;
  }
  // (Positions of type 5, float4: the wheels, which the game fits to each car
  // in place once they're loaded. Theirs aren't the file's.)
  if (types[1] != 11) {
    return false;
  }
  elements[0] = {true, 1, 0, kFloat3};
  switch (types[2]) {
    case 13: elements[2] = {true, 2, 8, kFloat16x4}; [[fallthrough]];
    case 12: elements[1] = {true, 2, 0, kFloat16x4}; break;
    case 6: break;  // no normals
    default: return false;
  }
  return true;
}

// The vertices converted for a mesh, kept between conversions so they're
// neither allocated nor zero-filled again (game thread only).
std::vector<uint8_t> g_converted;

// The segment's vertices in car.h's layout (g_converted, its size the
// vertices'); false when its declaration has an element the layout doesn't
// take.
bool ConvertSegment(const SegmentStreams& in) {
  Element elements[7];
  if (!ReadDeclaration(in, elements)) {
    return false;
  }
  g_converted.resize(size_t(in.vertex_count) * V::kStride);  // every byte written below
  ConvertVertices(elements, in, g_converted.data());
  return true;
}

}  // namespace

uint32_t StreamCount(const uint32_t types[3]) {
  return types[1] == 9 || types[1] == 10 || types[2] == 6 ? 2 : 3;
}

bool ConvertByTypes(const uint32_t types[3], const SegmentStreams& in, uint8_t* out) {
  Element elements[7];
  if (!ElementsByTypes(types, elements)) {
    return false;
  }
  for (const Element& el : elements) {
    if (el.present && (el.stream >= in.stream_count ||
                       el.offset + ElementSize(el.type) > in.strides[el.stream])) {
      return false;
    }
  }
  ConvertVertices(elements, in, out);
  return true;
}

uint32_t MakeSegmentMesh(const SegmentStreams& in, std::span<const uint32_t> indices,
                         uint64_t contents) {
  if (!ConvertSegment(in)) {
    return 0;
  }
  return draws::MakeMesh(g_converted, V::kStride, indices, 0, contents);
}

void DestroySegmentMesh(uint32_t mesh) {
  if (mesh) {
    draws::DestroyMesh(mesh);
  }
}

namespace {

// FramePasses' head 15 (frame_passes/record_part3.cpp) turns Z off at
// buckets 13 and 38 until the next head (7, at buckets 16 and 41): the cars'
// lamps drawn there (the lights' layer, key 14) draw with Z off, as the
// replay drew them (seen: depth control 0x60 at those draws).
bool ZOffKey(uint32_t key) {
  return (key > 13 && key < 16) || (key > 38 && key < 41);
}

// What the frame's heads (frame_passes/record*.cpp, handed to the render
// queue at the buckets in record.cpp's kAdds) leave at a key for what a part
// draw doesn't set itself: the alpha test (render states 96 and 104; group 1
// materials don't set 96) and stages 0-3's filters (sampler states 16, 20,
// 24; no material sets them). A draw at `key` follows the last head at a
// lower bucket; below the first, the frame's last one (bucket 603, head 5)
// is still in force, with head 2's alpha function (bucket 490).
struct KeyState {
  int8_t alpha_test = -1;   // render state 96 (-1: unchanged)
  int8_t alpha_func = -1;   // 104 (gpu::CompareOp)
  int8_t filter = -1;       // stages 0-3's min and mag filter (0 point, 1 linear)
  int8_t mip_filter = -1;   // their mip filter (1 linear, 2 none)
};
struct Head {
  uint16_t bucket;
  KeyState state;
};
// Heads 1 (0, 4; filters 1), 2 (1, 4), 5 and 6 (0; filters 0, mip 2), 7 and
// 10 (1, 6), 16 and 17 (0, 6; filters 1), by bucket.
constexpr KeyState kHead1{0, 4, 1, 1}, kHead2{1, 4, -1, -1}, kHead56{0, -1, 0, 2},
    kHead7_10{1, 6, -1, -1}, kHead16_17{0, 6, 1, 1};
constexpr Head kHeads[] = {
    {4, kHead7_10},    {16, kHead7_10},  {29, kHead7_10},  {41, kHead7_10},  {50, kHead1},
    {52, kHead2},      {56, kHead1},     {58, kHead2},     {62, kHead1},     {64, kHead2},
    {68, kHead1},      {70, kHead2},     {74, kHead1},     {76, kHead2},     {80, kHead1},
    {82, kHead2},      {86, kHead1},     {88, kHead2},     {92, kHead1},     {94, kHead2},
    {98, kHead1},      {100, kHead2},    {103, kHead16_17}, {123, kHead56},  {151, kHead1},
    {153, kHead2},     {155, kHead56},   {157, kHead16_17}, {161, kHead1},   {167, kHead1},
    {269, kHead2},     {372, kHead1},    {374, kHead2},    {376, kHead56},   {378, kHead16_17},
    {382, kHead1},     {388, kHead1},    {490, kHead2},    {597, kHead56},   {603, kHead56},
};
KeyState FindStateAtKey(uint32_t key) {
  KeyState out{0, 4, 0, 2};  // the frame's end: heads 2 (490) and 5 (597, 603)
  for (const Head& h : kHeads) {
    if (h.bucket >= key) {
      break;
    }
    if (h.state.alpha_test >= 0) out.alpha_test = h.state.alpha_test;
    if (h.state.alpha_func >= 0) out.alpha_func = h.state.alpha_func;
    if (h.state.filter >= 0) out.filter = h.state.filter;
    if (h.state.mip_filter >= 0) out.mip_filter = h.state.mip_filter;
  }
  return out;
}

const KeyState& StateAtKey(uint32_t key) {
  constexpr uint32_t kKeys = 605;  // past the last head's bucket all alike
  static const std::array<KeyState, kKeys> states = [] {
    std::array<KeyState, kKeys> a;
    for (uint32_t k = 0; k < kKeys; k++) {
      a[k] = FindStateAtKey(k);
    }
    return a;
  }();
  return states[std::min(key, kKeys - 1)];
}

// One draw of ours: its triangles in a mesh, its program, its material
// (model, record) and what its recording set.
struct OurDraw {
  int32_t group = 0;            // the shape's group (group 1 doesn't set 96)
  uint32_t mesh = 0, first_index = 0, index_count = 0;
  uint32_t index_mesh = 0;      // draws::Draw::index_mesh (0: the mesh's own)
  const ProgramInfo* program = nullptr;
  const scenery_lists::PartMaterialDraw* material = nullptr;
  bool depth = false;           // the depth pre-pass's: depth only, the record's cull
};

// The texture sampler 6 holds: the last a material set (a material that
// doesn't set it draws with it, as the replay's did), in the order the game
// records them; before any, the scene's global.
uint32_t g_environment_left = 0;

// RecordPartGroup's and RecordPartDepth's draws, kept between calls (game
// thread; RecordList only reads them).
std::vector<OurDraw> g_our_draws;

// The index in g_lights_sets of `lights` (SceneLightsValues' first 63
// slots; slots 5-62 black with --scene_cars_draws_black), added unless the
// last set holds the same.
uint32_t LightsIndex(const float* lights, bool black) {
  if (!black && !g_lights_sets.empty() &&
      std::memcmp(g_lights_sets.back().slots, lights, sizeof(LightsSet::slots)) == 0) {
    return uint32_t(g_lights_sets.size() - 1);
  }
  LightsSet set;
  std::memcpy(set.slots, lights, sizeof(set.slots));
  if (black) {
    for (uint32_t c = 5; c < 63; c++) {
      set.slots[c] = {};
    }
  }
  if (!g_lights_sets.empty() &&
      std::memcmp(&g_lights_sets.back(), &set, sizeof(set)) == 0) {
    return uint32_t(g_lights_sets.size() - 1);
  }
  g_lights_sets.push_back(set);
  return uint32_t(g_lights_sets.size() - 1);
}

// A list of `draws` sharing a scene block (the lights, the keyed values at
// `key` filled at the hand-over) and an object block (`object`: the part's
// matrices, ObjectValues' first 32 floats; object::kSentSlots).
uint32_t RecordList(uint32_t key, const float* lights, const float* object,
                    std::span<const OurDraw> draws) {
  const bool black = ITC_FLAG(scene_cars_draws_black);
  const uint32_t lights_index = LightsIndex(lights, black);
  const uint32_t shadow_first = uint32_t(g_shadow_bindings.size());
  const uint32_t object_block = g_object_blocks.Take(object, object::kSentSlots * 4);

  const uint32_t list = draws::OpenList(draws::Target::kAny);
  draws::ReserveDraws(list, draws.size());
  using G = schema::SceneryListsGlobals;
  const KeyState& at_key = StateAtKey(key);
  for (size_t i = 0; i < draws.size(); i++) {
    const OurDraw& g = draws[i];
    const ProgramInfo& program = *g.program;
    const scenery_lists::PartMaterialDraw& from = *g.material;
    const scenery_lists::PartMaterialState& m = from.state;
    // The material block.
    std::array<Vec4, material::kSlots> mat{};
    auto put = [&](uint32_t slot, const uint32_t* words) {
      for (uint32_t c = 0; c < 4; c++) {
        mat[slot][c] = Float(words[c]);
      }
    };
    put(material::kMatColorVS, m.c13);
    put(material::kBaseColor, m.pixel + 0);
    put(material::kMatParam, m.pixel + 4);
    put(material::kMatAmbientDiffuse, m.pixel + 8);
    put(material::kMatSpecularColor, m.pixel + 12);
    put(material::kModTexAlpha, m.pixel + 16);
    // The alpha test: the material's (group 0) or the frame's at the key
    // (group 1), with the function the frame's heads leave.
    const bool alpha_test = g.group == 0 ? m.alpha_test != 0 : at_key.alpha_test == 1;
    mat[material::kAlphaTest][0] = alpha_test ? float(at_key.alpha_func) : 7.0f;
    mat[material::kAlphaTest][1] = float(m.alpha_ref & 0xFF) * (1.0f / 255.0f);
    put(material::kOffsets01, from.offsets);
    put(material::kOffsets23, from.offsets + 4);
    if (black) {
      mat[material::kMatColorVS] = {0, 0, 0, 1};
      mat[material::kMatAmbientDiffuse] = {0, 0, 0, 0};
      mat[material::kMatSpecularColor] = {0, 0, 0, 0};
      mat[material::kMatParam][1] = 0;
    }
    const uint32_t material_block = g_material_blocks.Take(mat[0].data(), mat.size() * 4);

    // Built in place in the list (nothing else adds to it meanwhile).
    draws::Draw& d = draws::AddDraw(list);
    d.program = draws::Program::kCars;
    d.variant = program.variant;
    const uint32_t cull = g.depth ? m.record_cull : m.cull;
    d.state.cull = uint8_t(cull & 3);
    d.state.front_clockwise = uint8_t((cull >> 2) & 1);
    d.state.z_enable = 1;
    d.state.z_write = uint8_t(m.z_write != 0);
    d.state.z_func = kZFunc;
    if (!g.depth) {
      // The blend table's word laid out as a blend control (as the course's).
      const uint32_t b = from.info.blend;
      d.state.src_color = uint8_t(render::BlendFactor(b & 0x1F));
      d.state.color_op = uint8_t(render::BlendOp(b >> 5 & 7));
      d.state.dst_color = uint8_t(render::BlendFactor(b >> 8 & 0x1F));
      d.state.src_alpha = uint8_t(render::BlendFactor(b >> 16 & 0x1F));
      d.state.alpha_op = uint8_t(render::BlendOp(b >> 21 & 7));
      d.state.dst_alpha = uint8_t(render::BlendFactor(b >> 24 & 0x1F));
      using F = gpu::BlendFactor;
      using O = gpu::BlendOp;
      d.state.blend = !(d.state.src_color == uint8_t(F::kOne) &&
                        d.state.dst_color == uint8_t(F::kZero) &&
                        d.state.color_op == uint8_t(O::kAdd) &&
                        d.state.src_alpha == uint8_t(F::kOne) &&
                        d.state.dst_alpha == uint8_t(F::kZero) &&
                        d.state.alpha_op == uint8_t(O::kAdd));
    }
    d.state.write_mask = 0xF;
    if (g.depth) {
      // The pre-pass (RecordShapeDepth): the depth alone, Z write on (the
      // frame's head before it), no blend. Write mask 0 with no blend marks
      // it for native/scene_draws.cpp (DepthOnly), which draws it with no
      // pixel shader: RecordPartDepth takes only materials without the alpha
      // test (function 7 above), so the shader's discard never fires.
      d.state.z_write = 1;
      d.state.blend = 0;
      d.state.src_color = d.state.src_alpha = uint8_t(gpu::BlendFactor::kOne);
      d.state.dst_color = d.state.dst_alpha = uint8_t(gpu::BlendFactor::kZero);
      d.state.color_op = d.state.alpha_op = uint8_t(gpu::BlendOp::kAdd);
      d.state.write_mask = 0;
    }
    if (ZOffKey(key)) {
      d.state.z_enable = 0;  // the pass's head turns Z off
      d.state.z_write = 0;
    }
    d.mesh = g.mesh;
    d.index_mesh = g.index_mesh;
    d.first_index = g.first_index;
    d.index_count = g.index_count;
    d.blocks[0] = 0;  // the scene block, at the hand-over
    d.blocks[1] = object_block;
    d.blocks[3] = material_block;
    // The environment: the material's own, else the one sampler 6 still
    // holds (the materials that don't set it draw with it).
    if (from.environment && !g.depth) {
      g_environment_left = from.environment;
    }
    const uint32_t environment = from.environment     ? from.environment
                                 : g_environment_left ? g_environment_left
                                                      : G::sampler6_texture();
    for (uint32_t b = 0; b < program.texture_count && b < draws::kMaxTextures; b++) {
      const uint32_t stage = program.stages[b];
      draws::Texture& x = d.textures[b];
      if (stage < 4) {
        // The filters the frame's heads leave at the key (linear with linear
        // mips at the main pass's keys); the material sets its textures'
        // addressing (seen at the replay's draws).
        x.min_filter = x.mag_filter = uint32_t(at_key.filter);
        x.mip_filter = uint32_t(at_key.mip_filter);
        x.address_u = m.address_u[stage];
        x.address_v = m.address_v[stage];
        x.kind = draws::TextureKind::kGameTexture;
        x.value = from.textures[stage];
      } else if (stage == 6) {
        // Sampler 6's states as the materials set them: Min/MagFilter 4
        // (anisotropic), MaxAnisotropy 3; MipFilter none and clamped
        // addressing (the pass's).
        x.kind = draws::TextureKind::kGameTexture;
        x.value = environment;
        x.min_filter = x.mag_filter = 4;
        x.max_anisotropy = 3;
        x.mip_filter = 2;
        x.address_u = x.address_v = 2;
      } else if (stage == 7) {
        x.kind = draws::TextureKind::kGameTexture;  // at the hand-over
        g_shadow_bindings.push_back({uint32_t(i), b});
      }
    }
  }
  Pending& pending = g_pending.emplace_back();
  pending.list = list;
  pending.key = key;
  pending.draws = uint32_t(draws.size());
  pending.lights = lights_index;
  pending.shadow_first = shadow_first;
  pending.shadow_count = uint32_t(g_shadow_bindings.size()) - shadow_first;
  return list;
}

// The programs' stages each draw can take (0-3, 6, 7).
bool StagesTaken(const ProgramInfo& p) {
  for (uint32_t b = 0; b < p.texture_count && b < 5; b++) {
    if (p.stages[b] > 7 || p.stages[b] == 4 || p.stages[b] == 5) {
      return false;
    }
  }
  return true;
}

// A shader object's microcode hash (as part_batches.cpp's), kept by the
// object's address and its microcode's address and size.
struct ShaderKey {
  uint32_t object, address, size;
  bool operator==(const ShaderKey&) const = default;
};
struct ShaderKeyHash {
  size_t operator()(const ShaderKey& k) const {
    return size_t(k.object) * 0x9E3779B1u ^ size_t(k.address) * 31u ^ k.size;
  }
};
std::unordered_map<ShaderKey, uint64_t, ShaderKeyHash> g_shader_hashes;
uint64_t ShaderHash(uint32_t object, uint32_t address_at, uint32_t size_at) {
  if (!object) {
    return 0;
  }
  const uint32_t address = guest::LoadU32(object + address_at);
  const uint32_t size = guest::LoadU32(object + size_at);
  const ShaderKey key{object, address, size};
  if (auto it = g_shader_hashes.find(key); it != g_shader_hashes.end()) {
    return it->second;
  }
  const uint32_t physical = native::GpuPhysicalAddress(address);
  uint64_t hash = 0;
  if (size != 0 && size <= native::kPhysicalMemorySize &&
      physical <= native::kPhysicalMemorySize - size) {
    hash = native::MicrocodeHash(native::PhysicalHostAddress(physical), size);
  }
  if (g_shader_hashes.size() > 65536) {
    g_shader_hashes.clear();
  }
  g_shader_hashes.emplace(key, hash);
  return hash;
}

// --- A part's shape as a mesh of ours (step 5) ---

struct PartMaterialMesh {
  uint32_t record = 0, index_buffer = 0, primitive_type = 0, draw_count = 0;
  uint32_t first_index = 0, index_count = 0;
  // What ReadTriangles read the indices by: the index buffer header's +0
  // and +28, the record's +340 (the count) and +348 (the primitive type);
  // a skinned shape's kept indices are checked against them.
  uint32_t index_words[4] = {};
  // Its program (MaterialProgram), kept with what ShaderHash keys its two
  // hashes by: the shader objects and their microcode address and size
  // words (PS +24, +64; VS +48, +600). 0 not looked up, 1 found, 2 none.
  uint8_t program_state = 0;
  uint32_t ps_object = 0, vs_object = 0;
  uint32_t ps_words[2] = {}, vs_words[2] = {};
  uint64_t ps_hash = 0, vs_hash = 0;
  ProgramInfo program;
};
struct PartMesh {
  uint32_t mesh = 0;
  uint32_t buffers[3] = {};
  uint32_t words[3][2] = {};  // the streams' headers' +24 and +28
  uint32_t declaration = 0;
  std::vector<PartMaterialMesh> materials;  // both groups', group 0's first
  uint32_t group0_count = 0;  // group 1's first in `materials`
  uint32_t programs_serial = 0;  // PartReady's `serial` their programs were last found for
  // The packet (draws::PacketSerial) a shape not skinned was last found
  // current in: its other draws in the packet take it unchecked (a shape's
  // streams and records change only as a model loads or is released,
  // never between a frame's passes).
  uint32_t checked_serial = UINT32_MAX;
  uint64_t used = 0;
  bool failed = false;
  bool skinned = false;  // `mesh` a frame mesh, made for each draw
  // A skinned shape's, kept between its draws (the morph or skin moves only
  // its vertices): its declaration's elements, its streams' count and
  // strides they were checked against, its indices and the largest.
  bool layout = false;  // these made
  Element elements[7];
  uint32_t streams = 0;
  uint32_t strides[3] = {};
  std::vector<uint32_t> indices;
  uint32_t max_index = 0;
  // --scene_cars_share_skinned: `indices` in a made mesh of their own (0:
  // none, each frame mesh carries them), drawn with the frame meshes'
  // vertices (draws::Draw::index_mesh); and this packet's frame meshes
  // (draws::PacketSerial `frame_serial`) by their streams' bytes' hash, so
  // the passes drawing the same blend share one conversion.
  uint32_t index_mesh = 0;
  uint32_t frame_serial = UINT32_MAX;
  std::vector<std::pair<uint64_t, uint32_t>> frame_meshes;
};
struct PartKey {
  uint32_t model, shape;
  bool operator==(const PartKey&) const = default;
};
struct PartKeyHash {
  size_t operator()(const PartKey& k) const { return size_t(k.model) * 0x9E3779B1u ^ k.shape; }
};
std::unordered_map<PartKey, PartMesh, PartKeyHash> g_part_meshes;
uint64_t g_part_frame = 0;  // hand-overs so far
constexpr uint64_t kPartMeshUnused = 1800;  // hand-overs a mesh is kept unused

void ReadIndexWords(uint32_t record, uint32_t (&words)[4]) {
  words[0] = guest::LoadU32(record + 352);
  words[1] = guest::LoadU32(record + 352 + 28);
  words[2] = guest::LoadU32(record + 340);
  words[3] = guest::LoadU32(record + 348);
}

// Whether `mesh`'s materials are the shape's as it is now (their records
// and index buffers; with `index_words`, what their indices were read by
// too).
bool MaterialsCurrent(const PartMesh& mesh, const scenery_lists::PartShape& shape,
                      const scenery_lists::PartShape& shape1, bool index_words) {
  const uint32_t count = uint32_t(std::max(shape.count, 0) + std::max(shape1.count, 0));
  if (mesh.materials.size() != count) {
    return false;
  }
  for (uint32_t i = 0; i < count; i++) {
    const bool first = i < uint32_t(std::max(shape.count, 0));
    const uint32_t record = first ? shape.first + 512 * i
                                  : shape1.first + 512 * (i - uint32_t(std::max(shape.count, 0)));
    const PartMaterialMesh& m = mesh.materials[i];
    if (m.record != record || guest::LoadU32(record + 352 + 24) != m.index_buffer) {
      return false;
    }
    if (index_words) {
      uint32_t words[4];
      ReadIndexWords(record, words);
      if (std::memcmp(words, m.index_words, sizeof(words)) != 0) {
        return false;
      }
    }
  }
  return true;
}

// Whether `mesh` was made from the shape as it is now.
bool PartMeshCurrent(const PartMesh& mesh, const scenery_lists::PartShape& shape,
                     const scenery_lists::PartShape& shape1) {
  if (mesh.declaration != shape.declaration) {
    return false;
  }
  for (uint32_t k = 0; k < shape.streams; k++) {
    if (mesh.buffers[k] != shape.buffers[k] ||
        guest::LoadU32(shape.buffers[k] + 24) != mesh.words[k][0] ||
        guest::LoadU32(shape.buffers[k] + 28) != mesh.words[k][1]) {
      return false;
    }
  }
  return MaterialsCurrent(mesh, shape, shape1, false);
}

// Whether a skinned shape's kept layout (its elements and indices) is the
// shape's as it is now: the same declaration, streams and strides, and
// materials whose indices were read by the same words.
bool SkinnedLayoutCurrent(const PartMesh& mesh, const scenery_lists::PartShape& shape,
                          const scenery_lists::PartShape& shape1) {
  if (!mesh.layout || mesh.declaration != shape.declaration || mesh.streams != shape.streams) {
    return false;
  }
  for (uint32_t k = 0; k < shape.streams; k++) {
    if (mesh.strides[k] != shape.strides[k]) {
      return false;
    }
  }
  return MaterialsCurrent(mesh, shape, shape1, true);
}

// The shape's streams as `in` (their headers' words noted in `mesh`): the
// vertices they all hold, 0 when one can't be read.
uint32_t ReadStreams(const scenery_lists::PartShape& shape, PartMesh& mesh, SegmentStreams& in) {
  const uint32_t* buffers = shape.skinned ? shape.skinned_buffers : shape.buffers;
  in.declaration = shape.declaration;
  in.stream_count = shape.streams;
  // No words: every vertex is part 0, so the object block is sent with
  // part 0's slots alone (car.h, object::kSentSlots).
  in.words_at = kNoWords;
  uint32_t vertices = UINT32_MAX;
  for (uint32_t k = 0; k < shape.streams; k++) {
    const uint32_t header = buffers[k];
    mesh.buffers[k] = header;
    if (!header || shape.strides[k] == 0) {
      return 0;
    }
    mesh.words[k][0] = guest::LoadU32(header + 24);
    mesh.words[k][1] = guest::LoadU32(header + 28);
    const uint32_t size = (mesh.words[k][1] >> 2 & 0xFFFFFF) * 4;
    in.endians[k] = mesh.words[k][1] & 3;
    in.strides[k] = shape.strides[k];
    in.bytes[k] = guest::PlainRange(mesh.words[k][0] & ~3u, size);
    if (!in.bytes[k]) {
      return 0;
    }
    vertices = std::min(vertices, size / shape.strides[k]);
  }
  if (vertices == UINT32_MAX) {
    return 0;
  }
  in.vertex_count = vertices;
  return vertices;
}

// --scene_cars_share_skinned's counts (HandOver logs them every 5 s): a
// skinned shape's draws, the frame meshes converted for them and their
// bytes, and the draws that took one converted earlier in the packet.
struct SkinnedCounts {
  uint64_t draws = 0, converted = 0, shared = 0, bytes = 0, frames = 0;
  std::chrono::steady_clock::time_point last_log = std::chrono::steady_clock::now();
} g_skinned;

// A skinned shape's streams' bytes (what ConvertVertices reads) hashed,
// with how they're read.
uint64_t StreamsHash(const SegmentStreams& in, uint32_t vertices) {
  uint64_t h = vertices;
  for (uint32_t k = 0; k < in.stream_count; k++) {
    h = base::Hash64(in.bytes[k], size_t(vertices) * in.strides[k],
                     h ^ (uint64_t(in.endians[k]) << 32 | in.strides[k]));
  }
  return h;
}

// A skinned shape's frame mesh for this draw (its layout made, `in` its
// streams as now): converted, or with --scene_cars_share_skinned the one
// converted earlier in this packet from the same bytes (each pass blends
// the shape again, into new work memory, mostly the same as the last
// pass's); 0 if it couldn't be made.
uint32_t SkinnedFrameMesh(PartMesh& mesh, const SegmentStreams& in, uint32_t vertices) {
  g_skinned.draws++;
  const bool share = ITC_FLAG(scene_cars_share_skinned);
  uint64_t hash = 0;
  if (share) {
    const uint32_t serial = draws::PacketSerial();
    if (mesh.frame_serial != serial) {
      mesh.frame_serial = serial;
      mesh.frame_meshes.clear();
    }
    hash = StreamsHash(in, vertices);
    for (const auto& [h, m] : mesh.frame_meshes) {
      if (h == hash) {
        g_skinned.shared++;
        return m;
      }
    }
  }
  g_converted.resize(size_t(vertices) * V::kStride);  // every byte written
  ConvertVertices(mesh.elements, in, g_converted.data());
  const uint32_t made = mesh.index_mesh ? draws::FrameMesh(g_converted, V::kStride)
                                        : draws::FrameMesh(g_converted, V::kStride, mesh.indices);
  g_skinned.converted++;
  g_skinned.bytes += g_converted.size() + (mesh.index_mesh ? 0 : mesh.indices.size() * 4);
  if (share && made) {
    mesh.frame_meshes.push_back({hash, made});
  }
  return made;
}

// The shape's mesh, made (again) when there's none or the shape changed;
// null where it can't be made (skinned, an element or index buffer it
// doesn't read).
// A skinned shape's streams are the morph's or skin's output (Model::
// MorphShape, Model::SkinShape: blended in place before the draw, written
// anew for each draw), so its vertices are read again for each draw, into a
// frame mesh (shared by the packet's draws of the same bytes,
// SkinnedFrameMesh); its declaration's elements and its indices are kept
// while its layout stays the same (SkinnedLayoutCurrent), the indices in a
// made mesh with --scene_cars_share_skinned.
// A static shape's mesh from the asset cache, with its materials (`mesh` as
// PartMeshFor has it, its streams read as `in`); false when there's none for
// it, or not one made as this shape is drawn.
bool TakeCachedMesh(PartMesh& mesh, const scenery_lists::PartShape* const (&shapes)[2],
                    const SegmentStreams& in) {
  const uint64_t hash = cached::HashOf(shapes[0]->buffers[0], shapes[0]->buffers[1]);
  const std::optional<cached::Mesh> m = hash ? cached::Find(hash) : std::nullopt;
  if (!m || m->vertex_count != in.vertex_count ||
      m->record_indices.size() !=
          size_t(std::max(shapes[0]->count, 0)) + size_t(std::max(shapes[1]->count, 0))) {
    return false;
  }
  Element made[7], elements[7];
  if (!ElementsByTypes(shapes[0]->types, made) || !ReadDeclaration(in, elements) ||
      !std::ranges::equal(made, elements)) {
    static int logged = 0;
    if (logged++ < 10) {
      ITC_LOG_WARN("car draws: stream types {}, {}, {}: a declaration the asset cache's meshes "
                   "aren't made for",
                   shapes[0]->types[0], shapes[0]->types[1], shapes[0]->types[2]);
    }
    return false;
  }
  uint32_t first = 0;
  for (const scenery_lists::PartShape* sh : shapes) {
    for (int32_t j = 0; j < sh->count; j++) {
      const uint32_t record = sh->first + 512 * uint32_t(j);
      PartMaterialMesh& to = mesh.materials.emplace_back();
      to.record = record;
      to.index_buffer = guest::LoadU32(record + 352 + 24);
      ReadIndexWords(record, to.index_words);
      to.first_index = first;
      to.index_count = m->record_indices[mesh.materials.size() - 1];
      first += to.index_count;
    }
  }
  if (ITC_FLAG(scene_cars_check_cached)) [[unlikely]] {
    // Converted now as well, and compared.
    std::vector<uint32_t> triangles;
    for (const PartMaterialMesh& pm : mesh.materials) {
      const uint8_t* r = guest::PlainRange(pm.record, 512);
      if (!r || !scenery_batches::ReadTriangles(r, triangles) ||
          triangles.size() != pm.first_index + pm.index_count) {
        ITC_LOG_ERROR("car draws: a cached mesh's materials aren't the shape's");
      }
    }
    bool same = triangles.size() * (m->index_32bit ? 4 : 2) == m->indices.size();
    for (size_t i = 0; same && i < triangles.size(); i++) {
      uint32_t index = 0;
      std::memcpy(&index, &m->indices[i * (m->index_32bit ? 4 : 2)], m->index_32bit ? 4 : 2);
      same = index == triangles[i];
    }
    same = same && ConvertSegment(in) && std::ranges::equal(g_converted, m->vertices);
    static uint32_t checked = 0, different = 0;
    checked++;
    different += !same;
    ITC_LOG_INFO("car draws: cached meshes checked: {}, different: {}", checked, different);
  }
  mesh.mesh = draws::MakeHeldMesh({m->keep, m->vertices, m->indices, m->index_32bit, m->hash},
                                  V::kStride);
  return true;
}

PartMesh* PartMeshFor(uint32_t model, uint32_t shape_index) {
  PartMesh& mesh = g_part_meshes[{model, shape_index}];
  const uint32_t serial = draws::PacketSerial();
  if (!mesh.skinned && (mesh.mesh || mesh.failed) && mesh.checked_serial == serial) {
    mesh.used = g_part_frame;
    return mesh.mesh ? &mesh : nullptr;
  }
  scenery_lists::PartShape shapes_read[2];
  if (!scenery_lists::PartShapeInfos(model, shape_index, shapes_read)) {
    return nullptr;
  }
  const scenery_lists::PartShape* const shape = &shapes_read[0];
  const scenery_lists::PartShape* const shape1 = &shapes_read[1];
  mesh.used = g_part_frame;
  if (!shape->skinned && !mesh.skinned && (mesh.mesh || mesh.failed) &&
      PartMeshCurrent(mesh, *shape, *shape1)) {
    mesh.checked_serial = serial;
    return mesh.mesh ? &mesh : nullptr;
  }
  if (shape->skinned && mesh.skinned && SkinnedLayoutCurrent(mesh, *shape, *shape1)) {
    // Only the vertices read again.
    mesh.mesh = 0;  // (the last draw's frame mesh went with its packet)
    SegmentStreams in;
    const uint32_t vertices = ReadStreams(*shape, mesh, in);
    if (vertices == 0 || mesh.max_index >= vertices) {
      return nullptr;
    }
    mesh.mesh = SkinnedFrameMesh(mesh, in, vertices);
    return mesh.mesh ? &mesh : nullptr;
  }
  const debug::tick_parts::Scope part("new car meshes");
  if (mesh.mesh && !mesh.skinned) {
    DestroySegmentMesh(mesh.mesh);
  }
  DestroySegmentMesh(mesh.index_mesh);
  mesh = PartMesh{};
  mesh.used = g_part_frame;
  mesh.skinned = shape->skinned;
  mesh.declaration = shape->declaration;
  mesh.group0_count = uint32_t(std::max(shape->count, 0));
  if (!mesh.skinned) {
    mesh.checked_serial = serial;  // made (or failed) for this packet
  }
  // Kept as failed (made again only when the shape changes).
  mesh.failed = true;
  SegmentStreams in;
  const uint32_t vertices = ReadStreams(*shape, mesh, in);
  if (vertices == 0) {
    return nullptr;
  }
  const scenery_lists::PartShape* const shapes[2] = {shape, shape1};
  if (!mesh.skinned && TakeCachedMesh(mesh, shapes, in)) {
    mesh.failed = false;
    return &mesh;
  }
  std::vector<uint32_t> indices;
  uint32_t max_index = 0;
  for (const scenery_lists::PartShape* sh : shapes) {
    for (int32_t j = 0; j < sh->count; j++) {
      const uint32_t record = sh->first + 512 * uint32_t(j);
      PartMaterialMesh& m = mesh.materials.emplace_back();
      m.record = record;
      m.index_buffer = guest::LoadU32(record + 352 + 24);
      ReadIndexWords(record, m.index_words);
      const uint8_t* r = guest::PlainRange(record, 512);
      std::vector<uint32_t> triangles;
      if (!r || !scenery_batches::ReadTriangles(r, triangles)) {
        return nullptr;
      }
      for (const uint32_t t : triangles) {
        if (t >= vertices) {
          return nullptr;
        }
        max_index = std::max(max_index, t);
      }
      m.first_index = uint32_t(indices.size());
      m.index_count = uint32_t(triangles.size());
      indices.insert(indices.end(), triangles.begin(), triangles.end());
    }
  }
  if (indices.empty()) {
    return nullptr;
  }
  if (mesh.skinned) {
    if (!ReadDeclaration(in, mesh.elements)) {
      return nullptr;
    }
    mesh.indices = std::move(indices);
    mesh.max_index = max_index;
    mesh.streams = shape->streams;
    for (uint32_t k = 0; k < shape->streams; k++) {
      mesh.strides[k] = shape->strides[k];
    }
    mesh.layout = true;
    if (ITC_FLAG(scene_cars_share_skinned)) {
      // The indices kept (they change only with the layout): no vertices.
      static const uint8_t kNoVertices[1] = {};
      mesh.index_mesh = draws::MakeMesh(std::span<const uint8_t>(kNoVertices, 0), V::kStride,
                                        mesh.indices);
    }
    mesh.mesh = SkinnedFrameMesh(mesh, in, vertices);
  } else {
    // Its contents by what they're made from: the wheels aren't in the asset
    // cache, but come back the same with their car.
    const uint64_t contents = base::Hash64(indices.data(), indices.size() * 4,
                                           StreamsHash(in, vertices) ^ shape->declaration);
    mesh.mesh = MakeSegmentMesh(in, indices, contents);
  }
  if (!mesh.mesh) {
    return nullptr;
  }
  mesh.failed = false;
  return &mesh;
}

std::vector<uint64_t> g_part_unknown_logged;

// A material's program (its pixel shader's, with its vertex shader's
// normalize), looked up again only when its shader objects or their
// microcode words change (ShaderHash's key); null when it has none.
const ProgramInfo* MaterialProgram(PartMaterialMesh& mm, const scenery_lists::PartMaterial& info) {
  const uint32_t ps_object = info.pixel_shader, vs_object = info.vertex_shader;
  uint32_t ps_words[2] = {}, vs_words[2] = {};
  if (ps_object) {
    ps_words[0] = guest::LoadU32(ps_object + 24);
    ps_words[1] = guest::LoadU32(ps_object + 64);
  }
  if (vs_object) {
    vs_words[0] = guest::LoadU32(vs_object + 48);
    vs_words[1] = guest::LoadU32(vs_object + 600);
  }
  if (mm.program_state == 0 || mm.ps_object != ps_object || mm.vs_object != vs_object ||
      std::memcmp(mm.ps_words, ps_words, sizeof(ps_words)) != 0 ||
      std::memcmp(mm.vs_words, vs_words, sizeof(vs_words)) != 0) {
    const debug::tick_parts::Scope part("new car materials' shaders");
    mm.ps_object = ps_object;
    mm.vs_object = vs_object;
    std::memcpy(mm.ps_words, ps_words, sizeof(ps_words));
    std::memcpy(mm.vs_words, vs_words, sizeof(vs_words));
    mm.ps_hash = ShaderHash(ps_object, 24, 64);
    mm.vs_hash = ShaderHash(vs_object, 48, 600);
    const auto p = ProgramFor(mm.ps_hash, Normalizes(mm.vs_hash));
    mm.program_state = p && StagesTaken(*p) ? 1 : 2;
    if (p) {
      mm.program = *p;
    }
  }
  return mm.program_state == 1 ? &mm.program : nullptr;
}

// The part PartReady last took (its mesh's node stays put until HandOver's
// erase), for RecordPartGroup and RecordPartDepth in the same Model::Draw.
struct Ready {
  uint32_t model = 0, shape = 0;
  PartMesh* mesh = nullptr;
} g_ready;

PartMesh& ReadyMesh(uint32_t model, uint32_t shape) {
  if (g_ready.mesh && g_ready.model == model && g_ready.shape == shape) {
    return *g_ready.mesh;
  }
  return g_part_meshes[{model, shape}];  // PartReady made it
}

}  // namespace

bool PartReady(uint32_t model, uint32_t shape, const PartGroup* groups, uint32_t count,
               uint32_t serial) {
  g_ready.mesh = nullptr;
  PartMesh* mesh = PartMeshFor(model, shape);
  if (!mesh) {
    g_counts.no_mesh++;
    return false;
  }
  if (mesh->programs_serial == serial) [[likely]] {
    g_ready = {model, shape, mesh};
    return true;
  }
  for (uint32_t gi = 0; gi < count; gi++) {
    const size_t first = groups[gi].group == 1 ? mesh->group0_count : 0;
    if (first + groups[gi].materials.size() > mesh->materials.size()) {
      g_counts.no_mesh++;
      return false;
    }
    for (size_t i = 0; i < groups[gi].materials.size(); i++) {
      const scenery_lists::PartMaterialDraw& m = groups[gi].materials[i];
      PartMaterialMesh& mm = mesh->materials[first + i];
      const ProgramInfo* p = MaterialProgram(mm, m.info);
      if (!p || (m.info.primitive_type != 4 && m.info.primitive_type != 6)) {
        const uint64_t ps = mm.ps_hash, vs = mm.vs_hash;
        g_counts.no_program++;
        if (std::find(g_part_unknown_logged.begin(), g_part_unknown_logged.end(), ps) ==
            g_part_unknown_logged.end()) {
          g_part_unknown_logged.push_back(ps);
          ITC_LOG_INFO("car draws: a part's pixel shader {:016X} (vertex shader {:016X}, "
                       "primitive {}, blend {:08X}, {} textures) has no program of ours: the "
                       "part stays with the replay",
                       ps, vs, m.info.primitive_type, m.info.blend, m.texture_count);
        }
        return false;
      }
    }
  }
  mesh->programs_serial = serial;
  g_ready = {model, shape, mesh};
  return true;
}

namespace {

// The part's matrices (ObjectValues' first 32 floats), a garage's cabin's in VR deeper
// (vr/garage_cabin.h): its world-view-projection's z scaled.
const float* Deeper([[maybe_unused]] uint32_t model, const float* object) {
#if defined(ITC_ENHANCED_RENDERING)
  if (vr::IsGarageCabin(model)) {
    static float moved[32];  // (the game's thread; read before the next part's)
    std::memcpy(moved, object, sizeof(moved));
    for (uint32_t row = 0; row < 4; row++) {
      moved[4 * (object::kWvp + row) + 2] *= vr::kDeeper;
    }
    return moved;
  }
#endif
  return object;
}

}  // namespace

uint32_t RecordPartGroup(uint32_t model, uint32_t shape, const PartGroup& group,
                         const float* object, const float* lights) {
  const PartMesh& mesh = ReadyMesh(model, shape);
  // The group's materials' place in the mesh: group 1's after group 0's.
  const size_t first = group.group == 1 ? mesh.group0_count : 0;
  std::vector<OurDraw>& draws = g_our_draws;
  draws.clear();
  for (size_t i = 0; i < group.materials.size(); i++) {
    const scenery_lists::PartMaterialDraw& m = group.materials[i];
    const PartMaterialMesh& range = mesh.materials[first + i];
    if (range.index_count == 0) {
      continue;
    }
    OurDraw& d = draws.emplace_back();
    d.mesh = mesh.mesh;
    d.index_mesh = mesh.index_mesh;
    d.first_index = range.first_index;
    d.index_count = range.index_count;
    d.program = &range.program;  // PartReady found it (MaterialProgram)
    d.material = &m;
    d.group = group.group;
  }
  const uint32_t list = RecordList(group.key, lights, Deeper(model, object), draws);
  if (++g_counts.parts % 50000 == 1) {
    ITC_LOG_INFO("car draws: {} part groups ours; refused: {} no program, {} no mesh",
                 g_counts.parts, g_counts.no_program, g_counts.no_mesh);
  }
  return list;
}

uint32_t RecordPartDepth(uint32_t model, uint32_t shape, const PartGroup& group,
                         const float* object, const float* lights) {
  const PartMesh& mesh = ReadyMesh(model, shape);
  std::vector<OurDraw>& draws = g_our_draws;
  draws.clear();
  for (size_t i = 0; i < group.materials.size(); i++) {
    const scenery_lists::PartMaterialDraw& m = group.materials[i];
    const PartMaterialMesh& range = mesh.materials[i];  // group 0's come first
    // RecordShapeDepth's materials (mask 0, none flagged): those without
    // the alpha test.
    if (range.index_count == 0 || m.info.render_state_96 != 0) {
      continue;
    }
    OurDraw& d = draws.emplace_back();
    d.mesh = mesh.mesh;
    d.index_mesh = mesh.index_mesh;
    d.first_index = range.first_index;
    d.index_count = range.index_count;
    d.program = &range.program;  // PartReady found it (MaterialProgram)
    d.material = &m;
    d.depth = true;
  }
  return RecordList(group.key, lights, Deeper(model, object), draws);
}

void OnProjectionChunk(uint32_t key, uint32_t reg, const float* matrix, uint32_t pixel_reg,
                       const float* pixel, uint32_t sampler, uint32_t filter, uint32_t texture) {
  if (matrix && reg <= 17 && reg + 4 > 14) {
    const float* m = matrix;
    for (uint32_t i = 0; i < 4; i++) {
      const uint32_t c = reg + i;
      if (c >= 14 && c <= 17) {
        Vec4 v;
        std::memcpy(v.data(), m + 4 * i, 16);
        Push(key, kKeyedShadowMatrix + c - 14, v);
      }
    }
  }
  if (pixel && pixel_reg == 77) {
    Vec4 v;
    std::memcpy(v.data(), pixel, 16);
    Push(key, kKeyedShadowMapSize, v);
  }
  if (sampler == 7) {
    const uint32_t words[4] = {texture, filter, 0, 0};
    Vec4 v;
    std::memcpy(v.data(), words, 16);
    Push(key, kKeyedTexture, v);
  }
}

void OnUseProjTex(uint32_t key, bool on) {
  Push(key, kKeyedFlags, Vec4{on ? 1.0f : 0.0f, 0, 0, 0});
}

void HandOver() {
  g_ready.mesh = nullptr;  // (the erase below may take its node)
  SortEvents();
  // A scene block made once for each distinct (lights, key): the events are
  // fixed during the hand-over, so a key resolves the same every time.
  struct Made {
    uint32_t lights, key;
    uint32_t block;
    uint32_t texture_words[2];
  };
  static std::vector<Made> made;
  made.clear();
  for (const Pending& p : g_pending) {
    const Made* m = nullptr;
    for (auto it = made.rbegin(); it != made.rend(); ++it) {
      if (it->lights == p.lights && it->key == p.key) {
        m = &*it;
        break;
      }
    }
    if (!m) {
      const Keyed k = Resolve(p.key);
      std::array<Vec4, scene::kSlots> values;
      std::memcpy(values.data(), g_lights_sets[p.lights].slots, sizeof(LightsSet));
      for (uint32_t i = 0; i < 6; i++) {
        values[scene::kShadowMatrix + i] = k.slots[i];
      }
      Made& n = made.emplace_back();
      n.lights = p.lights;
      n.key = p.key;
      n.block = g_scene_blocks.Take(values[0].data(), values.size() * 4);
      std::memcpy(n.texture_words, k.slots[kKeyedTexture].data(), 8);
      m = &n;
    }
    for (uint32_t i = 0; i < p.draws; i++) {
      if (draws::Draw* d = draws::AddedDraw(p.list, i)) {
        d->blocks[0] = m->block;
      }
    }
    const uint32_t words[2] = {m->texture_words[0], m->texture_words[1]};
    for (uint32_t s = p.shadow_first; s < p.shadow_first + p.shadow_count; s++) {
      const auto [draw, binding] = g_shadow_bindings[s];
      if (draws::Draw* d = draws::AddedDraw(p.list, draw)) {
        draws::Texture& x = d->textures[binding];
        x.kind = draws::TextureKind::kGameTexture;
        x.value = words[0];
        x.min_filter = x.mag_filter = words[1];
        x.mip_filter = 2;
      }
    }
  }
  g_pending.clear();
  g_lights_sets.clear();
  g_shadow_bindings.clear();
  // --scene_cars_share_skinned's counts, every 5 s.
  g_skinned.frames++;
  if (const auto now = std::chrono::steady_clock::now();
      now - g_skinned.last_log >= std::chrono::seconds(5)) {
    if (g_skinned.draws) {
      const double f = double(g_skinned.frames);
      ITC_LOG_INFO("car draws: skinned shapes: a frame {:.1f} draws, {:.1f} frame meshes "
                   "converted ({:.1f} KB), {:.1f} shared (--scene_cars_share_skinned {})",
                   g_skinned.draws / f, g_skinned.converted / f, g_skinned.bytes / f / 1024,
                   g_skinned.shared / f, ITC_FLAG(scene_cars_share_skinned));
    }
    g_skinned = {};
    g_skinned.last_log = now;
  }
  Fold();
  g_scene_blocks.EndFrame();
  g_object_blocks.EndFrame();
  g_material_blocks.EndFrame();
  // The parts' meshes not drawn for a while (their car gone) freed.
  if (++g_part_frame % 600 == 0) {
    for (auto it = g_part_meshes.begin(); it != g_part_meshes.end();) {
      if (it->second.used + kPartMeshUnused < g_part_frame) {
        if (!it->second.skinned) {
          DestroySegmentMesh(it->second.mesh);  // (a frame mesh went with its packet)
        }
        DestroySegmentMesh(it->second.index_mesh);
        it = g_part_meshes.erase(it);
      } else {
        ++it;
      }
    }
  }
}

}  // namespace draws::cars
