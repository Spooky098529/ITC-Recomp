#include "sprites/billboards.h"

#include "guest.h"
#include "schema/cameras.h"
#include "schema/sprites.h"
#include "sprites/slot_run.h"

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

void StoreU32(uint32_t address, uint32_t value) {
  guest::StoreU32(address, value);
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

// A slot's (or vertex's) words stored in order, through one translation
// when the range is plain.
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

}  // namespace

uint32_t BuildBillboardVertices(uint32_t set, uint32_t material,
                                const SlotAllocator& slots) {
  using Fpscr = ::base::FloatMode;
  const Material m(material);
  const int32_t alpha_mode = int32_t(m.alpha_mode());
  uint32_t total = m.light_count();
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
  StoreRun(slot, {10, 1, 0});
  slot = run.empty() ? slots(1, kHandleCall) : run.Take(&unused);
  const uint32_t handle = G::ring_declaration();
  const uint32_t ring_index = G::ring_half();
  StoreU32(slot + 0, handle);
  const uint32_t ring_count = G::ring_count();
  const uint32_t first_vertex =
      ((ring_index << 12) + ring_count) * kVertexBytes + G::ring_vertices_address();
  uint32_t vertex = first_vertex;

  // Nothing below writes the material, its lights or the camera pass (the
  // vertices go to the ring in the image), so the light count, the lights'
  // address and the pass are read once, and the lights and the pass
  // translated once rather than field by field.
  const uint32_t light_count = m.light_count();
  if (light_count != 0) {
    const float one = G::one();
    const float zero = G::zero();
    const float forward = G::forward_scale();
    const float size_scale = G::size_scale();
    const float offset_w = G::offset_w();
    const float farthest = G::farthest();
    const simde__m128 half = simde_mm_set1_ps(0.5f);
    const uint32_t csr = Fpscr::getcsr();
    const uint32_t flushing = csr | uint32_t(Fpscr::FlushMask);
    const uint32_t lights = m.lights().address;
    const uint8_t* light_bytes =
        light_count <= UINT32_MAX / kLightBytes
            ? guest::PlainRange(lights, light_count * kLightBytes)
            : nullptr;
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
      const Words light{light_bytes ? light_bytes + i * kLightBytes : nullptr,
                        lights + i * kLightBytes};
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

  if (total != 0) {
    run = SlotRun(slots.list != 0 ? ReserveSlots(slots.list, 2) : 0, 2);
    slot = run.empty() ? slots(1, kDrawCall) : run.Take(&unused);
    StoreRun(slot, {19, 1, 0});
    slot = run.empty() ? slots(1, kDrawArgsCall) : run.Take(&unused);
    StoreU32(slot + 0, type);
    guest::StoreU16(slot + 4, uint16_t(total));
    guest::StoreU16(slot + 6, uint16_t(kVertexBytes));
    StoreU32(slot + 8, first_vertex);
    G::set_ring_count(G::ring_count() + total);
  }
  return total;
}

}  // namespace sprites
