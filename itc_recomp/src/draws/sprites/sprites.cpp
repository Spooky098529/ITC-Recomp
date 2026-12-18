// See sprites.h.

#include "draws/sprites/sprites.h"

#include <cstring>
#include <vector>

#include "base/flags.h"
#include "base/log.h"
#include "command_list/command_list.h"

ITC_FLAG_BOOL(scene_sprites_draws, false, "ITC",
              "docs/shader-rework.md, step 4: the world-space sprites (the light glows' "
              "billboards, the race overlays: light trails, smoke, particles, sparks, light "
              "sprites, the marker above opponents) drawn by our own program and blocks "
              "instead of the 360 command list's replay");

ITC_FLAG_BOOL(scene_sprites_draws_hide, false, "ITC",
              "A debugging aid for --scene_sprites_draws: our sprite draws left out (their "
              "markers stay), to see what they cover by comparing frames");

namespace draws::sprites {

namespace {

// Blocks by their contents: a draw takes the one holding what it needs
// (made, or one not used this frame given it), so a block holds one value a
// frame and is updated only when it's given another.
template <uint32_t kFloats>
class BlockCache {
 public:
  uint32_t Get(const float (&values)[kFloats], uint64_t frame) {
    for (Entry& e : entries_) {
      if (std::memcmp(e.values, values, sizeof(values)) == 0) {
        e.frame = frame;
        return e.block;
      }
    }
    Entry* free = nullptr;
    for (Entry& e : entries_) {
      if (e.frame != frame) {
        free = &e;
        break;
      }
    }
    if (!free) {
      free = &entries_.emplace_back();
      free->block = draws::NewBlock();
    }
    std::memcpy(free->values, values, sizeof(values));
    free->frame = frame;
    draws::UpdateBlock(free->block, values, sizeof(values));
    return free->block;
  }

 private:
  struct Entry {
    uint32_t block = 0;
    float values[kFloats] = {};
    uint64_t frame = UINT64_MAX;
  };
  std::vector<Entry> entries_;
};

struct Frame {
  uint64_t number = 0;
  BlockCache<4 * pass::kSlots> transforms;
  BlockCache<4 * material::kSlots> materials;
  // This frame's vertices, and the draws (their lists) reading them.
  std::vector<Vertex> vertices;
  std::vector<uint32_t> lists;
};
Frame g_frame;

}  // namespace

bool Enabled() { return ITC_FLAG(scene_sprites_draws); }

uint32_t Add(const Sprite& sprite, std::span<const Vertex> vertices) {
  Frame& f = g_frame;
  float transform[4 * pass::kSlots];
  std::memcpy(transform, sprite.transform, sizeof(transform));
  float material[4 * material::kSlots] = {float(sprite.alpha_func & 7), sprite.alpha_ref, 0, 0};
  Draw d{};
  d.program = Program::kSprites;
  d.variant = kProgramTextured;
  d.state = sprite.state;
  d.mesh = 0;  // the frame's mesh, given at the hand-over
  d.base_vertex = int32_t(f.vertices.size());
  d.vertex_count = uint32_t(vertices.size());
  d.topology = 3;  // triangle list
  d.blocks[0] = f.transforms.Get(transform, f.number);
  d.blocks[3] = f.materials.Get(material, f.number);
  d.textures[0] = sprite.texture;
  const uint32_t list = OpenList(Target::kAny);
  if (ITC_FLAG(scene_sprites_draws_hide)) {
    return list;
  }
  f.vertices.insert(f.vertices.end(), vertices.begin(), vertices.end());
  draws::Add(list, d);
  f.lists.push_back(list);
  return list;
}

std::optional<uint32_t> RecordMarker(uint32_t command_list, uint32_t list,
                                     std::span<const Slot> before, std::span<const Slot> after) {
  namespace cl = ::command_list;
  // The header, the states before, the marker command and its vec4, the
  // states after, and command 36.
  if (cl::OpenChunk(command_list) == cl::OpenResult::kNested) {
    return std::nullopt;  // never seen in play
  }
  const uint32_t count = uint32_t(4 + before.size() + after.size());
  const uint32_t first = cl::AllocateSlots(command_list, count);
  if (first == 0) {
    cl::CloseChunk(command_list);
    return std::nullopt;
  }
  uint32_t at = first;
  auto put = [&](const Slot& slot) {
    cl::StoreWords(at, slot.data(), 4);
    at += 16;
  };
  put({0, 0, 0, 0});
  cl::StoreU16(first + 2, 5);  // the chunk's kind: inline commands
  for (const Slot& slot : before) {
    put(slot);
  }
  put({7, 1, kMarkerCommand, 0});
  put({list, PacketSerial(), 0, 0});
  for (const Slot& slot : after) {
    put(slot);
  }
  put({36, 0, 0, 0});
  cl::CloseChunk(command_list);
  return first;
}

void HandOver() {
  Frame& f = g_frame;
  if (!f.lists.empty()) {
    const uint32_t mesh = FrameMesh(
        {reinterpret_cast<const uint8_t*>(f.vertices.data()), f.vertices.size() * sizeof(Vertex)},
        vertex::kStride);
    for (const uint32_t list : f.lists) {
      if (Draw* d = AddedDraw(list, 0)) {
        d->mesh = mesh;
      }
    }
  }
  f.vertices.clear();
  f.lists.clear();
  f.number++;
}

}  // namespace draws::sprites
