// The UI movie library's recorders (sub_8259DAD0, sub_8259E098 and
// sub_8259D7B0's two chunks) as plain C++: see ui_movies.h.

#include "ui_movies/ui_movies.h"
#include "debug/movie_blink_log.h"

#include "command_list/command_list.h"
#include "schema/command_list.h"
#include "schema/device_shaders.h"
#include "schema/device_state.h"
#include "schema/ui_movies.h"
#include "schema/ui_movies_game.h"

#include <initializer_list>
#include <vector>

namespace ui_movies {

namespace {

// One command slot's words (device-shaders.toml's ChunkCommand: the id at
// +0, the handler's r4 and r5 at +4 and +8), as the original stores them
// (+8 only where it does). The slots are host order (command_list.h).
void Slot3(uint32_t slot, uint32_t w0, uint32_t w1, uint32_t w2) {
  command_list::Store(slot + 0, w0);
  command_list::Store(slot + 4, w1);
  command_list::Store(slot + 8, w2);
}
void Slot2(uint32_t slot, uint32_t w0, uint32_t w1) {
  command_list::Store(slot + 0, w0);
  command_list::Store(slot + 4, w1);
}

// The chunk's first slot (device-shaders.toml's ChunkItem): the kind's low
// halfword (+2) = 5, inline last, and the link (+4) = 0 (its first halfword
// left as it was).
uint32_t OpenWithHeader(uint32_t list) {
  command_list::OpenChunk(list);
  const uint32_t chunk = command_list::AllocateSlots(list, 1);
  command_list::StoreU16(chunk + 2, 5);
  command_list::Store(chunk + 4, 0);
  return chunk;
}

// A SetScissorRects payload slot (device-state.toml's ReplayCommand's
// halfwords: left +0, top +2, right +4, bottom +6), host order.
void ScissorRect(uint32_t slot, uint16_t left, uint16_t top, uint16_t right,
                 uint16_t bottom) {
  command_list::StoreU16(slot + 0, left);
  command_list::StoreU16(slot + 2, top);
  command_list::StoreU16(slot + 4, right);
  command_list::StoreU16(slot + 6, bottom);
}

// The blend states by a quad's +68 (0 to 4; 5 and up records none), the
// same in both quad recorders. Each list is the slots' (+0, +4) words; the
// first slot also gets +8 = 0.
struct BlendSlots {
  uint32_t mode;
  std::initializer_list<std::pair<uint32_t, uint32_t>> slots;
};
const BlendSlots kBlendModes[] = {
    {0, {{1, 4}, {56, 0}, {60, 1}, {76, 7}, {72, 6}}},
    {1, {{1, 4}, {56, 0}, {60, 1}, {76, 4}, {72, 0}}},
    {2, {{1, 4}, {56, 0}, {60, 1}, {76, 1}, {72, 6}}},
    {3, {{1, 5}, {56, 0}, {60, 1}, {80, 4}, {76, 1}, {72, 6}}},
    {4, {{1, 3}, {56, 0}, {60, 0}, {40, 0}}},
};

uint32_t BlendSlotCount(uint32_t mode) {
  return mode < 5 ? uint32_t(kBlendModes[mode].slots.size()) : 0;
}

}  // namespace

bool ChunksFit(uint32_t list, std::initializer_list<std::vector<uint32_t>> chunks) {
  const schema::CommandList l(list);
  bool open = l.chunk_open() != 0;
  uint32_t open_chunks = schema::CommandListGlobals::open_chunks();
  uint32_t used = l.used();
  const uint32_t limit = l.capacity();
  for (const std::vector<uint32_t>& allocations : chunks) {
    if (!open) {
      if (open_chunks != 0) {
        return false;
      }
      open = true;
      open_chunks++;
    }
    for (uint32_t count : allocations) {
      used += count;
      if (used >= limit) {
        return false;
      }
    }
    open = false;
    open_chunks--;
  }
  return true;
}

std::optional<uint32_t> RecordQuad(uint32_t list, uint32_t quad, bool textured) {
  const schema::UiMovieQuad q(quad);
  const uint32_t clipped = q.clipped();
  const uint32_t mode = q.blend_mode();
  const uint32_t vertices = q.vertex_count();
  {
    // The allocations, in order: the header, the clip (2), the texture
    // (2, textured only), the blend states, the texture stage (3), 13, 6,
    // the vertices' header, the vertices, 15, an empty slot and 36.
    std::vector<uint32_t> allocations(textured ? 5 : 3, 1);
    allocations.insert(allocations.end(), BlendSlotCount(mode), 1);
    allocations.insert(allocations.end(), {1, 1, 1, 1, 1, 1, (vertices * 24 + 15) >> 4, 1, 1, 1});
    if (!ChunksFit(list, {allocations})) {
      return std::nullopt;
    }
  }
  auto slot = [&] { return command_list::AllocateSlots(list, 1); };
  const uint32_t chunk = OpenWithHeader(list);
  if (clipped != 0) {
    // Command 31 (the clip rectangle on) and the rectangle's four
    // halfwords (+104..+110).
    Slot2(slot(), 31, 1);
    // The payload: SetScissorRects' left, top, right, bottom.
    ScissorRect(slot(), q.clip_0(), q.clip_1(), q.clip_2(), q.clip_3());
  } else {
    Slot3(slot(), 1, 1, 0);
    Slot2(slot(), 200, 0);
  }
  if (textured) {
    Slot3(slot(), 4, 1, 0);
    Slot2(slot(), 0, q.texture());
  }
  if (mode < 5) {
    bool first = true;
    for (auto [w0, w1] : kBlendModes[mode].slots) {
      if (first) {
        Slot3(slot(), w0, w1, 0);
        first = false;
      } else {
        Slot2(slot(), w0, w1);
      }
    }
  }
  const uint32_t stage = q.texture_stage() != 0 ? 1 : 0;
  Slot3(slot(), 2, 2, 0);
  Slot3(slot(), 0, 20, stage);
  Slot3(slot(), 0, 16, stage);
  Slot3(slot(), 13, 1, 0);
  Slot3(slot(), 6, 1, textured ? 2 : 0);
  Slot3(slot(), 5, q.vertex_count(), 0);

  // The vertices (24 bytes): position from +88's (16 bytes each), the color
  // from +92's (the word +12's low byte, then bytes +3, +7, +11), texture
  // coordinates from +96's (textured only; +16 and +20 left as they were
  // otherwise). The floats go through registers in the original (lfs,
  // stfs), which the translated code stores unchanged: copied as floats, bit
  // for bit (no arithmetic). The quad's arrays are 360 order (a game
  // object); the vertices in the list host order (schema::CommandListVertices'
  // offsets: x +0, y +4, z +8, color +12, u +16, v +20).
  const uint32_t v = command_list::AllocateVertices(list, q.vertex_count(), false);
  for (uint32_t i = 0; i < q.vertex_count(); i++) {
    // Vertex i as the block's first (24 bytes each).
    const uint32_t at = v + 24 * i;
    const schema::UiMovieQuadPosition position(q.positions() + 16 * i);
    const schema::UiMovieQuadColor color(q.colors() + 16 * i);
    if (textured) {
      const schema::UiMovieQuadCoord uv(q.coords() + 16 * i);
      command_list::StoreFloat(at + 16, uv.u());
      command_list::StoreFloat(at + 20, uv.v());
    }
    command_list::StoreFloat(at + 0, position.x());
    command_list::StoreFloat(at + 4, position.y());
    command_list::StoreFloat(at + 8, position.z());
    command_list::Store(at + 12, (color.alpha() << 24) | (uint32_t(color.red_low()) << 16) |
                                     (uint32_t(color.green_low()) << 8) | color.blue_low());
  }
  debug::MovieBlinkLog_Quad(quad, v, textured);
  Slot3(slot(), 15, 1, 0);
  slot();  // allocated and left as it was, as the original does
  Slot3(slot(), 36, 0, 0);
  command_list::CloseChunk(list);
  return chunk;
}

const std::vector<uint32_t> kResetChunkSlots = {1, 1, 1, 1};

uint32_t RecordClipReset(uint32_t list) {
  const uint32_t chunk = OpenWithHeader(list);
  auto slot = [&] { return command_list::AllocateSlots(list, 1); };
  Slot3(slot(), 31, 1, 0);
  // The payload: SetScissorRects' rectangle, the whole screen.
  ScissorRect(slot(), 0, 0, 1280, 720);
  Slot3(slot(), 36, 0, 0);
  command_list::CloseChunk(list);
  return chunk;
}

uint32_t RecordStateReset(uint32_t list) {
  const uint32_t chunk = OpenWithHeader(list);
  auto slot = [&] { return command_list::AllocateSlots(list, 1); };
  Slot3(slot(), 1, 1, 0);
  Slot2(slot(), 200, 0);
  Slot3(slot(), 36, 0, 0);
  command_list::CloseChunk(list);
  return chunk;
}

}  // namespace ui_movies
