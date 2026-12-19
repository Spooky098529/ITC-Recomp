// See sprites.h.

#include "draws/sprites/sprites.h"

#include <cstring>
#include <initializer_list>
#include <vector>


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
  BlockCache<4 * billboard::kSlots> cameras;
  // This frame's vertices, and the draws (their lists) reading them.
  std::vector<Vertex> vertices;
  std::vector<uint32_t> lists;
};
Frame g_frame;

}  // namespace

void ScreenTransform(float out[16]) {
  constexpr float kWidth = 1280.0f, kHeight = 720.0f;
  const float m[16] = {2.0f / kWidth,        0.0f, 0.0f, 0.0f,
                       0.0f, -2.0f / kHeight,       0.0f, 0.0f,
                       0.0f, 0.0f,                  1.0f, 0.0f,
                       -1.0f - 1.0f / kWidth, 1.0f + 1.0f / kHeight, 0.0f, 1.0f};
  std::memcpy(out, m, sizeof(m));
}

uint32_t Add(const Sprite& sprite, std::span<const Vertex> vertices) {
  Frame& f = g_frame;
  float transform[4 * pass::kSlots];
  std::memcpy(transform, sprite.transform, sizeof(transform));
  float material[4 * material::kSlots] = {float(sprite.alpha_func & 7), sprite.alpha_ref, 0, 0};
  Draw d{};
  d.program = Program::kSprites;
  d.variant = sprite.program;
  d.state = sprite.state;
  d.mesh = 0;  // the frame's mesh, given at the hand-over
  d.base_vertex = int32_t(f.vertices.size());
  d.vertex_count = uint32_t(vertices.size());
  d.topology = sprite.topology;
  d.blocks[0] = f.transforms.Get(transform, f.number);
  d.blocks[3] = f.materials.Get(material, f.number);
  if (sprite.program == kProgramTextured) {
    d.textures[0] = sprite.texture;
  }
  const uint32_t list = OpenList(Target::kAny);
  f.vertices.insert(f.vertices.end(), vertices.begin(), vertices.end());
  draws::Add(list, d);
  f.lists.push_back(list);
  return list;
}

uint64_t FrameNumber() { return g_frame.number; }

BillboardPassBlocks BillboardBlocks(const float transform[16], const float camera[20]) {
  static_assert(4 * pass::kSlots == 16 && 4 * billboard::kSlots == 20);
  Frame& f = g_frame;
  float transform_values[4 * pass::kSlots];
  std::memcpy(transform_values, transform, sizeof(transform_values));
  float camera_values[4 * billboard::kSlots];
  std::memcpy(camera_values, camera, sizeof(camera_values));
  return {f.transforms.Get(transform_values, f.number), f.cameras.Get(camera_values, f.number)};
}

uint32_t AddBillboards(const Sprite& sprite, const BillboardPassBlocks& blocks,
                       const uint8_t* lights, uint32_t count) {
  Frame& f = g_frame;
  float material[4 * material::kSlots] = {float(sprite.alpha_func & 7), sprite.alpha_ref, 0, 0};
  // The lights at a multiple of their stride in the frame's vertices (a
  // vertex's padding when needed), so the first instance points at them.
  constexpr uint32_t kVerticesALight = instance::kStride / vertex::kStride;
  if (f.vertices.size() % kVerticesALight != 0) {
    f.vertices.emplace_back();
  }
  const size_t at = f.vertices.size();
  f.vertices.resize(at + size_t(count) * kVerticesALight);
  std::memcpy(f.vertices.data() + at, lights, size_t(count) * instance::kStride);
  Draw d{};
  d.program = Program::kSprites;
  d.variant = kProgramBillboard;
  d.state = sprite.state;
  d.mesh = 0;  // the frame's mesh, given at the hand-over
  d.base_vertex = 0;
  d.vertex_count = 6;  // two triangles: the corners from the vertex index
  d.instance_count = count;
  d.first_instance = uint32_t(at / kVerticesALight);
  d.topology = 3;
  d.blocks[0] = blocks.transform;
  d.blocks[1] = blocks.camera;
  d.blocks[3] = f.materials.Get(material, f.number);
  d.textures[0] = sprite.texture;
  const uint32_t list = OpenList(Target::kAny);
  draws::Add(list, d);
  f.lists.push_back(list);
  return list;
}

uint32_t RecordMarker(uint32_t list) { return NewChunk({list}); }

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
