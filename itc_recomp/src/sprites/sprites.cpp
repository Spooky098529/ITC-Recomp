#include "sprites/sprites.h"

#include "guest.h"
#include "schema/command_list.h"
#include "schema/race_overlays.h"
#include "schema/sprites.h"

#include "command_list/command_list.h"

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

void ResetSprites(uint32_t sprite, uint32_t corners) {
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

namespace {

// One command slot's words (+0, +4, +8), stored in the original's order
// (the slots are host order, command_list.h).
void Slot3(uint32_t slot, uint32_t w0, uint32_t w1, uint32_t w2) {
  command_list::Store(slot + 0, w0);
  command_list::Store(slot + 4, w1);
  command_list::Store(slot + 8, w2);
}
void Slot2(uint32_t slot, uint32_t w0, uint32_t w1) {
  command_list::Store(slot + 0, w0);
  command_list::Store(slot + 4, w1);
}

// The slots a screen rectangle allocates, in order (the vertices' 6 last but
// three), each checked as AllocateSlots does (32-bit).
constexpr uint32_t kScreenRectAllocations[] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
                                               1, 1, 1, 1, 1, 6, 1, 1, 1};

}  // namespace

std::optional<uint32_t> RecordScreenRect(uint32_t list, uint32_t rect) {
  // What the original's command list calls would print about: another chunk
  // open (OpenChunk), or the list full on any allocation.
  const schema::CommandList cl(list);
  if (cl.chunk_open() == 0 && schema::CommandListGlobals::open_chunks() != 0) {
    return std::nullopt;
  }
  {
    uint32_t used = cl.used();
    const uint32_t limit = cl.capacity();
    for (uint32_t count : kScreenRectAllocations) {
      used += count;
      if (used >= limit) {
        return std::nullopt;
      }
    }
  }
  command_list::OpenChunk(list);
  auto slot = [&] { return command_list::AllocateSlots(list, 1); };

  const uint32_t chunk = slot();
  command_list::StoreU16(chunk + 2, 5);
  command_list::Store(chunk + 4, 0);
  uint32_t s = slot();
  command_list::Store(s + 8, 0);
  command_list::Store(s + 0, 4);
  command_list::Store(s + 4, 1);
  s = slot();
  command_list::Store(s + 0, 0);
  command_list::Store(s + 4, guest::LoadU32(rect + 112));
  Slot3(slot(), 1, 5, 0);
  // The blend states: alpha blending on (+116) or off.
  const bool blend = guest::LoadU32(rect + 116) != 0;
  Slot2(slot(), 56, 6);
  Slot2(slot(), 96, 0);
  Slot2(slot(), 60, blend ? 1 : 0);
  Slot2(slot(), 72, blend ? 6 : 1);
  Slot2(slot(), 76, blend ? 7 : 0);
  Slot3(slot(), 2, 2, 0);
  Slot3(slot(), 0, 20, 1);
  Slot3(slot(), 0, 16, 1);
  Slot3(slot(), 13, 1, 0);
  Slot3(slot(), 6, 1, 2);
  Slot3(slot(), 5, 4, 0);

  // The quad: four 24-byte vertices (x, y, 1.0, white, u, v) at the
  // rectangle's corners, the integers converted to floats.
  const uint32_t v = command_list::AllocateVertices(list, 4, false);
  // The floats go through registers (lfs, stfs) in the original, but the
  // translated code stores their words unchanged (a signaling NaN stays one,
  // seen in the harness), so they're copied as words.
  const uint32_t one = G::one_word();
  const int32_t x = int32_t(guest::LoadU32(rect + 80));
  const int32_t y = int32_t(guest::LoadU32(rect + 84));
  const int32_t width = int32_t(guest::LoadU32(rect + 88));
  const int32_t height = int32_t(guest::LoadU32(rect + 92));
  const uint32_t x0 = std::bit_cast<uint32_t>(float(x));
  const uint32_t y0 = std::bit_cast<uint32_t>(float(y));
  const uint32_t x1 = std::bit_cast<uint32_t>(float(int32_t(uint32_t(x) + uint32_t(width))));
  const uint32_t y1 = std::bit_cast<uint32_t>(float(int32_t(uint32_t(y) + uint32_t(height))));
  const uint32_t u0 = guest::LoadU32(rect + 96);
  const uint32_t v0 = guest::LoadU32(rect + 100);
  const uint32_t u1 = guest::LoadU32(rect + 104);
  const uint32_t v1 = guest::LoadU32(rect + 108);
  const uint32_t corners[4][4] = {{x0, y0, u0, v0}, {x1, y0, u1, v0}, {x0, y1, u0, v1},
                                  {x1, y1, u1, v1}};
  // The vertices are words of the list: host order.
  for (uint32_t i = 0; i < 4; i++) {
    const uint32_t vertex[6] = {corners[i][0], corners[i][1], one,
                                0xFFFFFFFF,    corners[i][2], corners[i][3]};
    command_list::StoreWords(v + 24 * i, vertex, 6);
  }
  Slot3(slot(), 15, 1, 0);
  slot();  // allocated and left as it was, as the original does
  Slot3(slot(), 36, 0, 0);
  command_list::CloseChunk(list);
  return chunk;
}

}  // namespace sprites
