#include "sprites/billboards.h"

#include "guest.h"
#include "schema/cameras.h"
#include "schema/sprites.h"
#include "sprites/slot_run.h"

#include "command_list/command_list.h"

#include "base/float_mode.h"
#include <simde/x86/sse4.1.h>

#include <bit>
#include <climits>
#include <cmath>
#include <cstring>
#include <initializer_list>

namespace sprites {

using G = schema::SpritesGlobals;
using Material = schema::BillboardMaterial;
using Light = schema::BillboardLight;

void InitBillboardMaterial(uint32_t material) {
  const Material m(material);
  m.set_unknown_8(0);
  m.set_alpha_mode(1);
  m.set_blend_mode(1);
  m.set_texture(0);
  m.set_unknown_16(0);
  m.set_light_count(0);
  m.set_lights(0u);
}

void SetBillboardLights(uint32_t material, uint32_t count, uint32_t lights) {
  if (count == 0) {
    return;
  }
  const Material m(material);
  m.set_light_count(count);
  m.set_lights(lights);
}

namespace {

// The ring's halves hold 4,096 vertices each (SpritesGlobals' ring_*).
constexpr uint32_t kRingRoom = 4096;
constexpr uint32_t kVertexBytes = 28;
constexpr uint32_t kLightBytes = 48;  // a BillboardLight

// The command list slots' return addresses in the original.
constexpr uint32_t kBeginCall = 0x8209C754, kHandleCall = 0x8209C77C;
constexpr uint32_t kDrawCall = 0x8209CBDC, kDrawArgsCall = 0x8209CBFC;

// fctidz then stfiwx: the low word of the 64-bit integer, truncated.
uint32_t ToInteger(float value) {
  double d = value;
  int64_t i;
  if (std::isnan(d)) {
    i = INT64_MIN;
  } else if (d > double(LLONG_MAX)) {
    i = LLONG_MAX;
  } else {
    i = simde_mm_cvttsd_si64(simde_mm_load_sd(&d));
  }
  return uint32_t(i);
}

// A guest vector (words 0-3) as the translated code holds it (word 0 in
// the top lane).
simde__m128 Vector(float w0, float w1, float w2, float w3) {
  return simde_mm_set_ps(w0, w1, w2, w3);
}

float Word0(simde__m128 v) {
  return simde_mm_cvtss_f32(simde_mm_shuffle_ps(v, v, 0xFF));
}

// vrsqrtefp, then one Newton step as the game does (vnmsubfp, vmaddfp):
// v / |v| with the translated code's operations, or v's length squared
// where that's 0.
simde__m128 Normalize(simde__m128 v, simde__m128 length_squared, simde__m128 half) {
  const simde__m128 sign = simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000)));
  simde__m128 zero = simde_mm_cmpeq_ps(length_squared, simde_mm_setzero_ps());
  simde__m128 estimate = simde_mm_div_ps(simde_mm_set1_ps(1), simde_mm_sqrt_ps(length_squared));
  simde__m128 half_length = simde_mm_mul_ps(length_squared, half);
  simde__m128 squared = simde_mm_mul_ps(estimate, estimate);
  simde__m128 step = simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(half_length, squared), half), sign);
  simde__m128 inverse = simde_mm_add_ps(simde_mm_mul_ps(estimate, step), estimate);
  simde__m128 normalized = simde_mm_mul_ps(v, inverse);
  return simde_mm_or_ps(simde_mm_andnot_ps(zero, normalized), simde_mm_and_ps(zero, length_squared));
}

// The look direction's x, y and z (lanes 3, 2 and 1 of a guest vector),
// each in every lane.
struct LookLanes {
  simde__m128 x, y, z;
  explicit LookLanes(simde__m128 v)
      : x(simde_mm_shuffle_ps(v, v, 0xFF)),
        y(simde_mm_shuffle_ps(v, v, 0xAA)),
        z(simde_mm_shuffle_ps(v, v, 0x55)) {}
};

// dpps with mask 0xEF's sum, lane by lane, of products given by component:
// the w product masked to +0.0, then (+0.0 + z) + (y + x), the pairs and
// their operands in the instruction's order (and the compat build's
// stand-in's, base/simd_compat.h).
simde__m128 Dot3(simde__m128 x, simde__m128 y, simde__m128 z) {
  return simde_mm_add_ps(simde_mm_add_ps(simde_mm_setzero_ps(), z), simde_mm_add_ps(y, x));
}

// Four lights' culling values at once, lane i the i-th light's offset from
// the eye (dx, dy, dz): each lane the same operations, operands and order
// as one light's vector steps (the offset's length squared; the flattened
// direction to the light, Normalize, and its dot with the look direction),
// whose results are the same in all of their lanes; one square root and
// one division for four lights instead of one each. The same bits as the
// light-by-light steps (checked on 16 million random cases, denormals,
// infinities and zeros included, in the SSE4.1 and the SSE2-only builds),
// but a NaN's sign, which may differ as the compiler orders a NaN
// operation's operands (the results are only compared, where a NaN's sign
// doesn't count). Run flushing. In two parts: the distances, then the
// facing (its square root and division), which the caller skips for four
// lights all beyond the draw distance (each step's operations as they were
// in one function before).
simde__m128 DistanceFour(simde__m128 dx, simde__m128 dy, simde__m128 dz) {
  return Dot3(simde_mm_mul_ps(dx, dx), simde_mm_mul_ps(dy, dy), simde_mm_mul_ps(dz, dz));
}

simde__m128 FacingFour(const LookLanes& look, simde__m128 dx, simde__m128 dz, simde__m128 zero,
                       simde__m128 half) {
  const simde__m128 sign = simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000)));
  const simde__m128 tx = simde_mm_xor_ps(dx, sign);  // -dx
  const simde__m128 tz = simde_mm_xor_ps(dz, sign);  // -dz
  const simde__m128 length_squared =
      Dot3(simde_mm_mul_ps(tx, tx), simde_mm_mul_ps(zero, zero), simde_mm_mul_ps(tz, tz));
  // Normalize's steps.
  const simde__m128 is_zero = simde_mm_cmpeq_ps(length_squared, simde_mm_setzero_ps());
  const simde__m128 estimate =
      simde_mm_div_ps(simde_mm_set1_ps(1), simde_mm_sqrt_ps(length_squared));
  const simde__m128 half_length = simde_mm_mul_ps(length_squared, half);
  const simde__m128 squared = simde_mm_mul_ps(estimate, estimate);
  const simde__m128 step =
      simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(half_length, squared), half), sign);
  const simde__m128 inverse = simde_mm_add_ps(simde_mm_mul_ps(estimate, step), estimate);
  auto unit = [&](simde__m128 component) {
    return simde_mm_or_ps(simde_mm_andnot_ps(is_zero, simde_mm_mul_ps(component, inverse)),
                          simde_mm_and_ps(is_zero, length_squared));
  };
  return Dot3(simde_mm_mul_ps(look.x, unit(tx)), simde_mm_mul_ps(look.y, unit(zero)),
              simde_mm_mul_ps(look.z, unit(tz)));
}

// A command list slot's words, in host order (the slots, command_list.h;
// the vertices themselves go to the game's ring in the image, 360 order,
// which command 19's reader tells by command_list::Contains).
void StoreSlotWords(uint32_t slot, std::initializer_list<uint32_t> words) {
  command_list::StoreWords(slot, words.begin(), uint32_t(words.size()));
}

// Words of one object read from its plain bytes (translated once) when it
// lies in one plain block, else through guest::LoadU32 word by word.
struct Words {
  const uint8_t* bytes;
  uint32_t address;
  uint32_t U32(uint32_t offset) const {
    if (bytes) [[likely]] {
      uint32_t v;
      std::memcpy(&v, bytes + offset, 4);
      return __builtin_bswap32(v);
    }
    return guest::LoadU32(address + offset);
  }
  float F(uint32_t offset) const { return std::bit_cast<float>(U32(offset)); }
};

// A vertex's words (the ring's, 360 order) stored in order, through one
// translation when the range is plain.
void StoreRun(uint32_t address, std::initializer_list<uint32_t> words) {
  if (uint8_t* p = guest::PlainRange(address, uint32_t(4 * words.size()))) [[likely]] {
    for (const uint32_t w : words) {
      guest::StoreU32At(p, w);
      p += 4;
    }
    return;
  }
  for (const uint32_t w : words) {
    guest::StoreU32(address, w);
    address += 4;
  }
}

// The light's fields (BillboardLight's offsets) and the camera pass's
// (CameraPass's) the builder reads.
constexpr uint32_t kLightX = 0, kLightY = 4, kLightZ = 8, kLightRed = 16, kLightGreen = 20,
                   kLightBlue = 24, kLightAlpha = 28, kLightWidth = 32, kLightHeight = 36;
constexpr uint32_t kPassView = 16, kPassEyeX = 400, kPassEyeY = 404, kPassEyeZ = 408,
                   kPassTargetX = 416, kPassTargetZ = 424, kPassInitFar = 548;
constexpr uint32_t kPassReadBytes = kPassInitFar + 4;

// The globals the builder reads, read once by the caller.
struct Constants {
  float one, zero, forward, size_scale, offset_w, farthest;
};

float FloatAt(const uint8_t* p, uint32_t offset) {
  uint32_t v;
  std::memcpy(&v, p + offset, 4);
  return std::bit_cast<float>(__builtin_bswap32(v));
}

// A light's float: the light file is host order since its parse
// (course_scenery::LightFileToHostOrder), its only source (LightGroups::Draw
// sets the material's lights).
float LightFloat(const uint8_t* light, uint32_t offset) {
  float v;
  std::memcpy(&v, light + offset, 4);
  return v;
}

// A light's fields read in host order from its bytes.
struct LightWords {
  const uint8_t* bytes;
  float F(uint32_t offset) const { return LightFloat(bytes, offset); }
};

// Four words between the host's order and the guest's (guest::SwapVector:
// pshufb, or with SSE2 alone 5 instructions where simde's stand-in for
// pshufb came out as 7).
// On ARM, vrev32 (one instruction).
simde__m128i Swap32(simde__m128i v) {
#if defined(__aarch64__)
  return vreinterpretq_s64_u8(vrev32q_u8(vreinterpretq_u8_s64(v)));  // simde__m128i: int64x2_t
#else
  return guest::SwapVector(v);
#endif
}

bool Overlap(const uint8_t* a, size_t a_bytes, const uint8_t* b, size_t b_bytes) {
  const uintptr_t x = reinterpret_cast<uintptr_t>(a), y = reinterpret_cast<uintptr_t>(b);
  return x < y + b_bytes && y < x + a_bytes;
}

// The lights' loop where the lights, the camera pass and the ring are each
// one plain block and the ring overlaps neither: nothing the loop writes is
// read by it, so the pass's values are read once (the look direction
// normalized once), the light's position once a quad, and the lights are
// taken in chunks: their culling's vector steps under one switch to
// flushing a chunk (each step in the mode the original runs it in), then
// their quads, each vertex stored as two 16-byte runs (the same bytes).
// Returns false, having changed nothing, where it can't run.
bool BuildFast(const Constants& k, uint32_t set, const uint8_t* light_bytes,
               uint32_t light_count, uint32_t first_vertex, uint32_t ring_count,
               uint32_t& total) {
  using Fpscr = ::base::FloatMode;
  constexpr uint32_t kQuadBytes = 4 * kVertexBytes;
  if (light_bytes == nullptr || light_count > UINT32_MAX / kQuadBytes) {
    return false;
  }
  auto has_size = [&](const uint8_t* light) {
    return LightFloat(light, kLightWidth) > k.zero || LightFloat(light, kLightHeight) > k.zero;
  };
  // The pass is read at the first light with a size, as the original does.
  uint32_t first = 0;
  while (first < light_count && !has_size(light_bytes + first * kLightBytes)) {
    first++;
  }
  if (first == light_count) {
    total -= 4 * light_count;  // each light skipped
    return true;
  }
  const uint32_t pass_address = schema::BillboardPass(set).camera_pass().address;
  const uint8_t* const pass = guest::PlainRange(pass_address, kPassReadBytes);
  uint8_t* const ring = guest::PlainRange(first_vertex, light_count * kQuadBytes);
  if (pass == nullptr || ring == nullptr ||
      Overlap(ring, size_t(light_count) * kQuadBytes, light_bytes,
              size_t(light_count) * kLightBytes) ||
      Overlap(ring, size_t(light_count) * kQuadBytes, pass, kPassReadBytes)) [[unlikely]] {
    return false;
  }

  // What every light reads of the pass, worked out as the original does for
  // each (flushing off).
  const float eye_x = FloatAt(pass, kPassEyeX);
  const float eye_y = FloatAt(pass, kPassEyeY);
  const float eye_z = FloatAt(pass, kPassEyeZ);
  float distance = FloatAt(pass, kPassInitFar);  // the draw distance
  if (!(distance < k.farthest)) {
    distance = k.farthest;
  }
  distance = distance * distance;
  const simde__m128 look = Vector(FloatAt(pass, kPassTargetX) - eye_x, k.zero,
                                  FloatAt(pass, kPassTargetZ) - eye_z, k.one);
  // The view's columns (x, y, z in lanes 0 to 2): right, up, and forward
  // times the forward scale.
  const simde__m128 right = simde_mm_setr_ps(FloatAt(pass, kPassView + 0),
                                             FloatAt(pass, kPassView + 16),
                                             FloatAt(pass, kPassView + 32), 0.0f);
  const simde__m128 up = simde_mm_setr_ps(FloatAt(pass, kPassView + 4),
                                          FloatAt(pass, kPassView + 20),
                                          FloatAt(pass, kPassView + 36), 0.0f);
  const simde__m128 forward = simde_mm_setr_ps(FloatAt(pass, kPassView + 8) * k.forward,
                                               FloatAt(pass, kPassView + 24) * k.forward,
                                               FloatAt(pass, kPassView + 40) * k.forward, 0.0f);
  const simde__m128 half = simde_mm_set1_ps(0.5f);
  const uint32_t one_bits = std::bit_cast<uint32_t>(k.one);
  const uint32_t zero_bits = std::bit_cast<uint32_t>(k.zero);
  const simde__m128 one_lanes = simde_mm_castsi128_ps(simde_mm_set1_epi32(int(one_bits)));
  const simde__m128 one_swapped = simde_mm_castsi128_ps(Swap32(simde_mm_set1_epi32(int(one_bits))));
  const bool room = !(ring_count + 4 > kRingRoom);  // the same for every light
  const uint32_t csr = Fpscr::getcsr();
  const uint32_t flushing = csr | uint32_t(Fpscr::FlushMask);
  bool have_look = false;
  simde__m128 look_unit = simde_mm_setzero_ps();
  uint8_t* vertex = ring;
  // The count kept in a register while the vertices are stored (through
  // the reference, each `total -= 4` was a read and a write of memory, as
  // the vertices' byte stores may alias it), written back at the end: the
  // same arithmetic (modulo 2^32) on the same value.
  uint32_t left = total - 4 * first;

  // Whether the culling's two comparisons (distance < distance_squared,
  // facing < zero, made light by light without flushing) may be made inside
  // the flushing switch instead, four lights at once: flushing treats a
  // denormal operand as 0, and distance_squared and facing, worked out
  // flushing, are never denormal (a denormal result is flushed), so the
  // comparisons agree where distance and zero aren't denormal either. Nor a
  // NaN for zero: ucomiss raises the invalid flag for a signaling NaN, which
  // a comparison inside the switch would drop with the mode put back (the
  // others are worked out by arithmetic, which never gives one). Otherwise
  // the comparisons are made light by light after the switch, as before.
  const uint32_t distance_bits = std::bit_cast<uint32_t>(distance);
  const bool distance_denormal =
      (distance_bits & 0x7F800000u) == 0 && (distance_bits & 0x007FFFFFu) != 0;
  const bool zero_plain = ((zero_bits & 0x7F800000u) != 0 || (zero_bits & 0x007FFFFFu) == 0) &&
                          (zero_bits & 0x7FFFFFFFu) <= 0x7F800000u;
  const bool compare_flushing = !distance_denormal && zero_plain;

  constexpr uint32_t kChunk = 64;
  for (uint32_t base = first; base < light_count; base += kChunk) {
    const uint32_t n = light_count - base < kChunk ? light_count - base : kChunk;
    const uint8_t* const chunk = light_bytes + base * kLightBytes;
    // The sized lights' offsets from the eye packed in order (light
    // sized_index[i] at i), loaded four at a time below; the last group's
    // spare lanes repeat its last light (their results are dropped, and the
    // flags they raise go with the mode put back below).
    float dx[kChunk + 3], dy[kChunk + 3], dz[kChunk + 3];
    uint32_t sized_index[kChunk];
    uint32_t sized_count = 0;
    for (uint32_t j = 0; j < n; j++) {
      const uint8_t* const light = chunk + j * kLightBytes;
      if (has_size(light)) {
        dx[sized_count] = eye_x - LightFloat(light, kLightX);
        dy[sized_count] = eye_y - LightFloat(light, kLightY);
        dz[sized_count] = eye_z - LightFloat(light, kLightZ);
        sized_index[sized_count++] = j;
      }
    }
    // Bit j: light j's quad is built (sized, within the draw distance and
    // facing the camera, with room in the ring); every other light is
    // skipped. Unsized lights, and every light without room, are skipped
    // whatever the culling gives.
    uint64_t keep = 0;
    // The culling's vector steps, flushing denormals as the translated
    // code's do (skipped where the ring has no room: every light is then
    // skipped whatever they give).
    if (sized_count != 0 && room) {
      // Packed as dx (sized index i at i), for the comparisons after the
      // switch where they can't be made inside it.
      float distance_squared[kChunk + 3], facing[kChunk + 3];
      uint32_t stored_groups = 0;  // bit i / 4: group i's values stored
      for (uint32_t q = sized_count; (q & 3) != 0; q++) {
        dx[q] = dx[sized_count - 1];
        dy[q] = dy[sized_count - 1];
        dz[q] = dz[sized_count - 1];
      }
      Fpscr::setcsr(flushing);
      // Which of four lights are beyond the draw distance, compared here
      // (flushing) rather than after: the lights test `distance <
      // distance_squared` without flushing, and only lights that pass it
      // read their facing. Flushing treats a denormal operand as 0:
      // distance_squared, worked out flushing, is never one (a denormal
      // result is flushed); distance (a square: +0, positive or NaN) may be,
      // and then every light's facing is worked out, as before. So a light
      // counted beyond here is beyond after too, and its facing is never
      // read; the others get theirs as before.
      const simde__m128 distance_lanes = simde_mm_set1_ps(distance);
      const simde__m128 zero_lanes = simde_mm_set1_ps(k.zero);
      LookLanes look_lanes(look_unit);
      for (uint32_t i = 0; i < sized_count; i += 4) {
        const simde__m128 x = simde_mm_loadu_ps(dx + i);
        const simde__m128 y = simde_mm_loadu_ps(dy + i);
        const simde__m128 z = simde_mm_loadu_ps(dz + i);
        const simde__m128 ds = DistanceFour(x, y, z);
        // Lane q set where light i + q is beyond the draw distance.
        const int beyond = simde_mm_movemask_ps(simde_mm_cmplt_ps(distance_lanes, ds));
        const bool any_near = distance_denormal || beyond != 0xF;
        if (!any_near) {
          continue;  // every light beyond (compare_flushing or not: no bit kept)
        }
        if (!have_look) {
          const simde__m128 look_squared = simde_mm_dp_ps(look, look, 0xEF);
          look_unit = Normalize(look, look_squared, half);
          look_lanes = LookLanes(look_unit);
          have_look = true;
        }
        const simde__m128 facing_four = FacingFour(look_lanes, x, z, zero_lanes, half);
        if (compare_flushing) {
          // !(distance < distance_squared) && !(facing < zero), lane by lane.
          const int behind = simde_mm_movemask_ps(simde_mm_cmplt_ps(facing_four, zero_lanes));
          uint32_t kept = uint32_t(~(beyond | behind)) & 0xF;
          if (sized_count - i < 4) {
            kept &= (1u << (sized_count - i)) - 1;  // the spare lanes dropped
          }
          while (kept != 0) {
            const uint32_t q = uint32_t(std::countr_zero(kept));
            kept &= kept - 1;
            keep |= uint64_t(1) << sized_index[i + q];
          }
        } else {
          simde_mm_storeu_ps(distance_squared + i, ds);
          simde_mm_storeu_ps(facing + i, facing_four);
          stored_groups |= 1u << (i / 4);
        }
      }
      Fpscr::setcsr(csr);
      if (!compare_flushing) {
        // The comparisons light by light without flushing, as before, for
        // the groups whose values were stored (a group skipped above has
        // every light beyond: distance isn't denormal there, so its
        // comparison agrees without flushing, and the light is skipped).
        for (uint32_t i = 0; i < sized_count; i++) {
          if ((stored_groups >> (i / 4) & 1) != 0 && !(distance < distance_squared[i]) &&
              !(facing[i] < k.zero)) {
            keep |= uint64_t(1) << sized_index[i];
          }
        }
      }
    }

    // Each skipped light counted off at once (the same total, modulo 2^32),
    // then the kept lights' quads in order.
    left -= 4 * (n - uint32_t(std::popcount(keep)));
    for (uint64_t bits = keep; bits != 0; bits &= bits - 1) {
      const uint32_t j = uint32_t(std::countr_zero(bits));
      const uint8_t* const light = chunk + j * kLightBytes;
      // The quad's axes (lane by lane the original's products and sums).
      const float width = LightFloat(light, kLightWidth) * k.size_scale;
      const float height = LightFloat(light, kLightHeight) * k.size_scale;
      const simde__m128 r = simde_mm_mul_ps(right, simde_mm_set1_ps(width));
      const simde__m128 u = simde_mm_mul_ps(up, simde_mm_set1_ps(height));
      const uint32_t red = ToInteger(LightFloat(light, kLightRed));
      const uint32_t green = ToInteger(LightFloat(light, kLightGreen));
      const uint32_t blue = ToInteger(LightFloat(light, kLightBlue));
      const uint32_t alpha = ToInteger(LightFloat(light, kLightAlpha));
      const uint32_t color = (((((alpha << 8) | red) << 8) | green) << 8) | blue;
      // The position (x, y, z; lane 3 zeroed, replaced by 1.0 below).
      simde__m128i words;
      std::memcpy(&words, light + kLightX, 16);
      const simde__m128 p = simde_mm_blend_ps(simde_mm_castsi128_ps(words),
                                              simde_mm_setzero_ps(), 0x8);
      // Subtractions as the original's (not additions of a negated operand:
      // a NaN operand would keep its sign there and flip it here).
      const simde__m128 plus_r = simde_mm_add_ps(p, r);
      const simde__m128 minus_r = simde_mm_sub_ps(p, r);
      // Words 3 to 6 (1.0, the color, u, v) in the guest's order.
      const simde__m128 tail = simde_mm_castsi128_ps(
          Swap32(simde_mm_setr_epi32(int(one_bits), int(color), int(zero_bits), int(zero_bits))));
      auto store = [&](simde__m128 position, simde__m128 tail_words) {
        const simde__m128 head = simde_mm_blend_ps(position, one_lanes, 0x8);
        simde_mm_storeu_si128(reinterpret_cast<simde__m128i*>(vertex),
                              Swap32(simde_mm_castps_si128(head)));
        simde_mm_storeu_si128(reinterpret_cast<simde__m128i*>(vertex + 12),
                              simde_mm_castps_si128(tail_words));
        vertex += kVertexBytes;
      };
      // Corners: +right +up (u, v 1, 1), -right +up (0, 1), -right -up
      // (0, 0), +right -up (1, 0).
      store(simde_mm_add_ps(simde_mm_add_ps(plus_r, u), forward),
            simde_mm_blend_ps(tail, one_swapped, 0xC));
      store(simde_mm_add_ps(simde_mm_add_ps(minus_r, u), forward),
            simde_mm_blend_ps(tail, one_swapped, 0x8));
      store(simde_mm_add_ps(simde_mm_sub_ps(minus_r, u), forward), tail);
      store(simde_mm_add_ps(simde_mm_sub_ps(plus_r, u), forward),
            simde_mm_blend_ps(tail, one_swapped, 0x4));
    }
  }
  total = left;
  return true;
}

}  // namespace

uint32_t BuildBillboardVertices(uint32_t set, uint32_t material,
                                const SlotAllocator& slots) {
  using Fpscr = ::base::FloatMode;
  // The material (on the caller's stack) translated once for the two words
  // read here, and again for the two read after the slots (whose
  // allocation may run the game's).
  const Words head{guest::PlainRange(material, Material::kSize), material};
  const int32_t alpha_mode = int32_t(head.U32(0));  // BillboardMaterial's alpha_mode
  uint32_t total = head.U32(32);                    // light_count
  uint32_t type = 2;
  switch (alpha_mode) {
    case 2: case 4: case 8: case 16: case 32: case 64:
    case 256: case 512: case 1024: case 2048:
      total <<= 2;
      type = 13;
      break;
    default:
      break;
  }

  // The two slots taken at once where the singles would succeed.
  SlotRun run(slots.list != 0 ? ReserveSlots(slots.list, 2) : 0, 2);
  uint8_t* unused;
  uint32_t slot = run.empty() ? slots(1, kBeginCall) : run.Take(&unused);
  StoreSlotWords(slot, {10, 1, 0});
  slot = run.empty() ? slots(1, kHandleCall) : run.Take(&unused);
  const uint32_t handle = G::ring_declaration();
  const uint32_t ring_index = G::ring_half();
  command_list::Store(slot + 0, handle);
  const uint32_t ring_count = G::ring_count();
  const uint32_t first_vertex =
      ((ring_index << 12) + ring_count) * kVertexBytes + G::ring_vertices_address();
  uint32_t vertex = first_vertex;

  // Nothing below writes the material, its lights or the camera pass (the
  // vertices go to the ring in the image), so the light count, the lights'
  // address and the pass are read once, and the lights and the pass
  // translated once rather than field by field.
  const Words m{guest::PlainRange(material, Material::kSize), material};
  const uint32_t light_count = m.U32(32);  // light_count
  if (light_count != 0) {
    const float one = G::one();
    const float zero = G::zero();
    const float forward = G::forward_scale();
    const float size_scale = G::size_scale();
    const float offset_w = G::offset_w();
    const float farthest = G::farthest();
    const uint32_t lights = m.U32(36);  // lights
    const uint8_t* light_bytes =
        light_count <= UINT32_MAX / kLightBytes
            ? guest::PlainRange(lights, light_count * kLightBytes)
            : nullptr;
    if (!BuildFast({one, zero, forward, size_scale, offset_w, farthest}, set, light_bytes,
                   light_count, first_vertex, ring_count, total)) {
      // Light by light (the lights, the pass or the ring not plain, or the ring
      // overlapping what's read). The float mode read here rather than before
      // BuildFast, which changed nothing when it declined.
      const simde__m128 half = simde_mm_set1_ps(0.5f);
      const uint32_t csr = Fpscr::getcsr();
      const uint32_t flushing = csr | uint32_t(Fpscr::FlushMask);
      // The camera pass, read at the first light with a size (as the original
      // reads it there, again for each light).
      bool have_pass = false;
      Words pass{nullptr, 0};
      // The ring's span for every light's quad, translated at the first quad
      // (the ring is in the image: one out-of-line translation, not one a
      // vertex); nullptr where it isn't one plain block (then vertex by
      // vertex, as before).
      bool have_ring = false;
      uint8_t* ring = nullptr;
      for (uint32_t i = 0; i < light_count; i++) {
        const LightWords light{light_bytes ? light_bytes + i * kLightBytes
                                           : guest::Pointer(lights + i * kLightBytes)};
        if (!(light.F(kLightWidth) > zero) && !(light.F(kLightHeight) > zero)) {
          total -= 4;
          continue;
        }
        if (!have_pass) {
          const uint32_t address = schema::BillboardPass(set).camera_pass().address;
          pass = Words{guest::PlainRange(address, kPassReadBytes), address};
          have_pass = true;
        }
        const float dx = pass.F(kPassEyeX) - light.F(kLightX);
        const float dy = pass.F(kPassEyeY) - light.F(kLightY);
        const float dz = pass.F(kPassEyeZ) - light.F(kLightZ);
        float distance = pass.F(kPassInitFar);  // the draw distance
        if (!(distance < farthest)) {
          distance = farthest;
        }
        distance = distance * distance;
        const simde__m128 offset = Vector(dx, dy, dz, one);
        const simde__m128 to_light = Vector(-dx, zero, -dz, offset_w);
        const simde__m128 look = Vector(pass.F(kPassTargetX) - pass.F(kPassEyeX), zero,
                                        pass.F(kPassTargetZ) - pass.F(kPassEyeZ), one);
        Fpscr::setcsr(flushing);
        const float distance_squared = Word0(simde_mm_dp_ps(offset, offset, 0xEF));
        const simde__m128 to_light_squared = simde_mm_dp_ps(to_light, to_light, 0xEF);
        const simde__m128 look_squared = simde_mm_dp_ps(look, look, 0xEF);
        const simde__m128 look_unit = Normalize(look, look_squared, half);
        const simde__m128 to_light_unit = Normalize(to_light, to_light_squared, half);
        const float facing = Word0(simde_mm_dp_ps(look_unit, to_light_unit, 0xEF));
        Fpscr::setcsr(csr);
        if (distance < distance_squared || facing < zero || ring_count + 4 > kRingRoom) {
          total -= 4;
          continue;
        }

        // The quad's axes: the view's columns times the light's width, its
        // height and the forward scale (its columns' x, y and z are the
        // quad's axes).
        const float width = light.F(kLightWidth) * size_scale;
        const float height = light.F(kLightHeight) * size_scale;
        const float rx = pass.F(kPassView + 0) * width;
        const float ry = pass.F(kPassView + 16) * width;
        const float rz = pass.F(kPassView + 32) * width;
        const float ux = pass.F(kPassView + 4) * height;
        const float uy = pass.F(kPassView + 20) * height;
        const float uz = pass.F(kPassView + 36) * height;
        const float fx = pass.F(kPassView + 8) * forward;
        const float fy = pass.F(kPassView + 24) * forward;
        const float fz = pass.F(kPassView + 40) * forward;
        const uint32_t r = ToInteger(light.F(kLightRed));
        const uint32_t g = ToInteger(light.F(kLightGreen));
        const uint32_t b = ToInteger(light.F(kLightBlue));
        const uint32_t a = ToInteger(light.F(kLightAlpha));
        const uint32_t color = (((((a << 8) | r) << 8) | g) << 8) | b;
        const uint32_t one_bits = std::bit_cast<uint32_t>(one);
        const uint32_t zero_bits = std::bit_cast<uint32_t>(zero);

        // Corners: +right +up, -right +up, -right -up, +right -up, each
        // position read again as the original does.
        struct Corner {
          float sx, sy;  // right's and up's signs
          bool u, v;     // texture coordinates 1 (else 0)
        };
        const Corner corners[4] = {
            {1, 1, true, true}, {-1, 1, false, true}, {-1, -1, false, false}, {1, -1, true, false}};
        if (!have_ring) {
          have_ring = true;
          constexpr uint32_t kQuadBytes = 4 * kVertexBytes;
          ring = light_count <= UINT32_MAX / kQuadBytes
                     ? guest::PlainRange(first_vertex, light_count * kQuadBytes)
                     : nullptr;
        }
        for (const Corner& c : corners) {
          const float px = light.F(kLightX), py = light.F(kLightY), pz = light.F(kLightZ);
          const float x = (c.sx > 0 ? px + rx : px - rx);
          const float y = (c.sx > 0 ? py + ry : py - ry);
          const float z = (c.sx > 0 ? pz + rz : pz - rz);
          const uint32_t words[7] = {std::bit_cast<uint32_t>((c.sy > 0 ? x + ux : x - ux) + fx),
                                     std::bit_cast<uint32_t>((c.sy > 0 ? y + uy : y - uy) + fy),
                                     std::bit_cast<uint32_t>((c.sy > 0 ? z + uz : z - uz) + fz),
                                     one_bits, color, c.u ? one_bits : zero_bits,
                                     c.v ? one_bits : zero_bits};
          if (ring != nullptr) [[likely]] {
            uint8_t* p = ring + (vertex - first_vertex);
            for (const uint32_t word : words) {
              guest::StoreU32At(p, word);
              p += 4;
            }
          } else {
            StoreRun(vertex, {words[0], words[1], words[2], words[3], words[4], words[5],
                              words[6]});
          }
          vertex += kVertexBytes;
        }
      }
    }
  }

  if (total != 0) {
    run = SlotRun(slots.list != 0 ? ReserveSlots(slots.list, 2) : 0, 2);
    slot = run.empty() ? slots(1, kDrawCall) : run.Take(&unused);
    StoreSlotWords(slot, {19, 1, 0});
    slot = run.empty() ? slots(1, kDrawArgsCall) : run.Take(&unused);
    command_list::Store(slot + 0, type);
    command_list::StoreU16(slot + 4, uint16_t(total));
    command_list::StoreU16(slot + 6, uint16_t(kVertexBytes));
    command_list::Store(slot + 8, first_vertex);
    G::set_ring_count(G::ring_count() + total);
  }
  return total;
}

}  // namespace sprites
