#include "sprites/sprites.h"

#include "guest.h"
#include "schema/race_overlays.h"
#include "schema/sprites.h"

#include "draws/sprites/sprites.h"
#include "gpu/types.h"
#include "render/state.h"

#include "base/float_mode.h"
#include <simde/x86/sse.h>

#include <algorithm>
#include <bit>
#include <chrono>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>

#include "base/log.h"
#include "frame_pacing/game_messages.h"

ITC_FLAG_BOOL(log_sprite_counts, false, "ITC",
              "Log once a second the sprite resets (SpriteList::Reset, Sprite::Reset) by "
              "caller and corners, and the sprite lists recorded: their counts "
              "(src/sprites/sprites.cpp)");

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

// --log_sprite_counts' tallies.
struct CallerCounts {
  uint64_t resets = 0, resets_render_only = 0, drawn = 0, count_sum = 0, count_max = 0,
           empty = 0, w_not_one = 0;
};
struct CountLog {
  std::mutex mutex;
  std::map<std::pair<std::string, uint32_t>, CallerCounts> by_caller;  // (caller, corners)
  std::unordered_map<uint32_t, std::pair<std::string, uint32_t>> last_reset;  // list -> key
  uint64_t unmatched_draws = 0;
  std::chrono::steady_clock::time_point last = std::chrono::steady_clock::now();
};
CountLog& Log() {
  static CountLog log;
  return log;
}
// Logs and clears the tallies once a second (`log.mutex` held).
void MaybeFlush(CountLog& log) {
  const auto now = std::chrono::steady_clock::now();
  if (now - log.last < std::chrono::seconds(1)) {
    return;
  }
  const double s = std::chrono::duration<double>(now - log.last).count();
  log.last = now;
  for (const auto& [key, c] : log.by_caller) {
    ITC_LOG_INFO("sprite counts: {} corners={}: {:.0f} resets/s ({} in {:.2f} s, {} on "
                 "render-only passes), {} lists recorded, {} empty, count avg {:.1f} max {}, "
                 "corners read with w != 1.0: {}",
                 key.first, key.second, c.resets / s, c.resets, s, c.resets_render_only,
                 c.drawn, c.empty, c.drawn ? double(c.count_sum) / double(c.drawn) : 0.0,
                 c.count_max, c.w_not_one);
  }
  if (log.unmatched_draws != 0) {
    ITC_LOG_INFO("sprite counts: {} lists recorded without a reset seen", log.unmatched_draws);
  }
  log.by_caller.clear();
  log.unmatched_draws = 0;
}

void NoteReset(uint32_t sprite, uint32_t corners, const char* caller) {
  CountLog& log = Log();
  std::lock_guard lock(log.mutex);
  std::pair<std::string, uint32_t> key{caller ? caller : "?", corners};
  CallerCounts& c = log.by_caller[key];
  c.resets++;
  if (frame_pacing::GameMessages_IsRenderOnlyPass()) {
    c.resets_render_only++;
  }
  log.last_reset[sprite] = std::move(key);
  MaybeFlush(log);
}

}  // namespace

void NoteSpriteListDrawn(uint32_t list, uint32_t count) {
  CountLog& log = Log();
  std::lock_guard lock(log.mutex);
  const auto it = log.last_reset.find(list);
  if (it == log.last_reset.end()) {
    log.unmatched_draws++;
    return;
  }
  CallerCounts& c = log.by_caller[it->second];
  c.drawn++;
  c.count_sum += count;
  c.count_max = std::max<uint64_t>(c.count_max, count);
  if (count == 0) {
    c.empty++;
  }
  const uint32_t read = std::min<uint32_t>(count, 500) * 4;
  for (uint32_t i = 0; i < read; i++) {
    if (guest::LoadU32(list + 80 + 16 * i + 12) != 0x3F800000u) {
      c.w_not_one++;
    }
  }
}

void ResetSprites(uint32_t sprite, uint32_t corners, const char* caller) {
  if (ITC_FLAG(log_sprite_counts)) [[unlikely]] {
    NoteReset(sprite, corners, caller);
  }
  const uint32_t w = OneThroughDouble();
  // In plain memory (as sprites and their lists are): the range from the
  // aligned identity to the last corner translated once, the same stores in
  // the same order straight into it (a list has 2,000 corners).
  const uint32_t start = sprite & ~0xFu;
  const uint32_t end = sprite + 80 + 16 * corners;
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
    uint8_t* corner = at(sprite + 80) + 12;  // OverlaySprite's corners
    for (uint32_t i = 0; i < corners; i++, corner += 16) {
      guest::StoreU32At(corner, w);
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
  for (uint32_t i = 0; i < corners; i++) {
    guest::StoreU32(s.corners_address() + 16 * i + 12, w);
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
