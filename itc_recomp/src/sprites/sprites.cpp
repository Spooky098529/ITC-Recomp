#include "sprites/sprites.h"

#include "guest.h"
#include "schema/race_overlays.h"
#include "schema/sprites.h"

#include "draws/sprites/sprites.h"
#include "gpu/types.h"
#include "render/state.h"

#include "base/float_mode.h"
#include <simde/x86/sse.h>

#include <bit>

namespace sprites {

namespace {

using G = schema::SpritesGlobals;

// The word an `lfs` then `stfs` of the 1.0 the game stores as w stores
// (through a double, as the original's registers hold floats).
uint32_t OneThroughDouble() {
  float value = std::bit_cast<float>(G::one_word());
  volatile double through = value;
  return std::bit_cast<uint32_t>(float(through));
}

}  // namespace

void ResetSprites(uint32_t sprite, [[maybe_unused]] uint32_t corners) {
  const uint32_t w = OneThroughDouble();
  // The corners' w = 1.0 (the original's 2,000 stores for a list, 4 for a
  // sprite) is left out: nothing reads a corner's w (the recorders' OurVertex
  // reads x, y and z), and most of a list is never used (counted with
  // --log_sprite_counts, 2026-12-19: at most 19 of a list's 500 sprites;
  // ~20,000 list resets a second, 2.5% of the process).
  // In plain memory (as sprites and their lists are): the range from the
  // aligned identity to the fields translated once, the same stores in the
  // same order straight into it.
  const uint32_t start = sprite & ~0xFu;
  const uint32_t end = sprite + 80;
  if (uint8_t* base = guest::PlainRange(start, end - start)) [[likely]] {
    auto at = [&](uint32_t address) { return base + (address - start); };
    for (uint32_t row = 0; row < 4; row++) {
      guest::StoreU32At(at(sprite + 16 * row + 12), w);
    }
    // OverlaySprite's skip, blend mode and address mode (+64, +68, +72),
    // in the range already translated.
    guest::StoreU32At(at(sprite + 64), 0);
    guest::StoreU32At(at(sprite + 68), 0);
    guest::StoreU32At(at(sprite + 72), 0);
    constexpr uint32_t kOneBits = 0x3F800000;
    for (uint32_t row = 0; row < 4; row++) {
      uint8_t* p = at(start + 16 * row);
      for (uint32_t column = 0; column < 4; column++) {
        guest::StoreU32At(p + 4 * column, row == column ? kOneBits : 0);
      }
    }
    return;
  }
  for (uint32_t row = 0; row < 4; row++) {
    guest::StoreU32(sprite + 16 * row + 12, w);
  }
  // A sprite list's head is laid out as a single sprite (race-overlays'
  // OverlaySprite) up to its corners.
  const schema::OverlaySprite s(sprite);
  s.set_skip(0);
  s.set_blend_mode(0);
  s.set_address_mode(0);
  // The identity, by `stvx` (16-byte aligned), over the w's above when the
  // sprite is aligned.
  constexpr uint32_t kOneBits = 0x3F800000;
  for (uint32_t row = 0; row < 4; row++) {
    const uint32_t at = (sprite + 16 * row) & ~0xFu;
    for (uint32_t column = 0; column < 4; column++) {
      guest::StoreU32(at + 4 * column, row == column ? kOneBits : 0);
    }
  }
}

uint32_t LayerFor(uint32_t pass_index) {
  switch (pass_index) {
    case 2:
      return 491;
    case 3:
      return 53;
    default:
      return 270;
  }
}

bool Equal4(const float a[4], const float b[4]) {
  return a[0] == b[0] && a[1] == b[1] && a[2] == b[2] && a[3] == b[3];
}

int32_t TurnSide(const float a[4], const float b[4], float zero) {
  if (Equal4(a, b)) {
    return 0;
  }
  using Fpscr = ::base::FloatMode;
  const uint32_t csr = Fpscr::getcsr();
  Fpscr::setcsr(csr | uint32_t(Fpscr::FlushMask));
  const simde__m128 x_z = simde_mm_mul_ss(simde_mm_set_ss(a[0]), simde_mm_set_ss(b[2]));
  const simde__m128 z_x = simde_mm_mul_ss(simde_mm_set_ss(a[2]), simde_mm_set_ss(b[0]));
  const float y = -simde_mm_cvtss_f32(simde_mm_sub_ss(x_z, z_x));
  Fpscr::setcsr(csr);
  return y > zero ? 1 : -1;
}

uint32_t RecordScreenRect(uint32_t rect) {
  // The quad: four vertices (x, y, 1.0, white, u, v) at the rectangle's
  // corners, the integers converted to floats (the sums wrapping at 32
  // bits, as the original's), drawn as its strip's two triangles (0, 1, 2
  // and 2, 1, 3).
  const float one = std::bit_cast<float>(G::one_word());
  const int32_t x = int32_t(guest::LoadU32(rect + 80));
  const int32_t y = int32_t(guest::LoadU32(rect + 84));
  const int32_t width = int32_t(guest::LoadU32(rect + 88));
  const int32_t height = int32_t(guest::LoadU32(rect + 92));
  const float x0 = float(x), y0 = float(y);
  const float x1 = float(int32_t(uint32_t(x) + uint32_t(width)));
  const float y1 = float(int32_t(uint32_t(y) + uint32_t(height)));
  const float u0 = guest::LoadFloat(rect + 96), v0 = guest::LoadFloat(rect + 100);
  const float u1 = guest::LoadFloat(rect + 104), v1 = guest::LoadFloat(rect + 108);
  using V = draws::sprites::Vertex;
  const V q[4] = {{x0, y0, one, 0xFFFFFFFFu, u0, v0},
                  {x1, y0, one, 0xFFFFFFFFu, u1, v0},
                  {x0, y1, one, 0xFFFFFFFFu, u0, v1},
                  {x1, y1, one, 0xFFFFFFFFu, u1, v1}};
  const V tri[6] = {q[0], q[1], q[2], q[2], q[1], q[3]};
  // The primitive drawer's shaders 1 and 2 (the screen's pixels, the
  // texture times the vertex color).
  float transform[16];
  draws::sprites::ScreenTransform(transform);
  draws::sprites::Sprite sprite;
  sprite.transform = transform;
  sprite.screen = true;
  draws::RenderState& st = sprite.state;
  // Render state 56 = 6: back faces culled, the front clockwise. Depth off,
  // as at every UI draw (the rectangle is drawn with them, layer 604).
  st.cull = 2;
  st.front_clockwise = 1;
  st.z_enable = st.z_write = 0;
  // Alpha blending on (+116): render states 60, 72 and 76.
  const bool blend = guest::LoadU32(rect + 116) != 0;
  st.blend = blend ? 1 : 0;
  st.src_color = st.src_alpha = uint8_t(render::BlendFactor(blend ? 6 : 1));
  st.dst_color = st.dst_alpha = uint8_t(render::BlendFactor(blend ? 7 : 0));
  st.color_op = st.alpha_op = uint8_t(gpu::BlendOp::kAdd);
  // The texture (+112), linear (sampler states 20 and 16); its mip filter
  // and addressing as the UI's draws find them (none, clamped).
  sprite.texture.kind = draws::TextureKind::kGameTexture;
  sprite.texture.value = guest::LoadU32(rect + 112);
  sprite.texture.min_filter = sprite.texture.mag_filter = 1;
  sprite.texture.mip_filter = 2;
  sprite.texture.address_u = sprite.texture.address_v = 2;
  const uint32_t ours = draws::sprites::Add(sprite, tri);
  return draws::sprites::RecordMarker(ours);
}

}  // namespace sprites
