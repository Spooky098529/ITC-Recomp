// See sprites.h.

#include "draws/sprites/sprites.h"

#include "base/flags.h"
#include "base/log.h"

#include <atomic>
#include <cstring>
#include <initializer_list>
#include <mutex>
#include <unordered_map>
#include <vector>


ITC_FLAG_DECLARE(bool, log_memory_use);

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

// The light files' meshes (QueueLightFile). Queued from any thread (the
// parse runs in the archive's load callback), made and dropped on the game
// thread (MakeMesh writes its packet) at FlushLightFiles, in queue order.
struct LightFile {
  std::vector<std::pair<const uint8_t*, const uint8_t*>> spans;
  std::vector<LightFileGroup> groups;
  std::vector<uint8_t> bytes;  // the groups' lights, packed in order
  uint32_t mesh = 0;
};
struct LightFileEvent {
  bool release_all = false;
  LightFile file;
};
std::mutex g_light_mutex;
std::vector<LightFileEvent> g_light_events;  // under g_light_mutex
std::atomic<bool> g_light_events_pending{false};
// Game thread: the files made, and each group's place in its file's mesh.
struct LightPlace {
  uint32_t mesh = 0;
  uint32_t first = 0;  // its first light's instance
  uint32_t count = 0;
};
std::vector<LightFile> g_light_files;
std::unordered_map<const uint8_t*, LightPlace> g_light_places;

bool Overlaps(const LightFile& a, const LightFile& b) {
  for (const auto& [a_begin, a_end] : a.spans) {
    for (const auto& [b_begin, b_end] : b.spans) {
      if (a_begin < b_end && b_begin < a_end) {
        return true;
      }
    }
  }
  return false;
}

// Game thread: the queued files made and the dropped ones destroyed (an
// atomic load when nothing is queued). Called before each billboard draw,
// so a file queued before its groups' first draw (its object marked loaded
// after the parse) is made before it.
void FlushLightFiles() {
  if (!g_light_events_pending.load(std::memory_order_acquire)) [[likely]] {
    return;
  }
  std::vector<LightFileEvent> events;
  {
    std::lock_guard lock(g_light_mutex);
    events.swap(g_light_events);
    g_light_events_pending.store(false, std::memory_order_relaxed);
  }
  for (LightFileEvent& e : events) {
    uint32_t dropped = 0;
    for (size_t i = 0; i < g_light_files.size();) {
      if (e.release_all || Overlaps(g_light_files[i], e.file)) {
        if (g_light_files[i].mesh != 0) {
          DestroyMesh(g_light_files[i].mesh);
        }
        g_light_files.erase(g_light_files.begin() + ptrdiff_t(i));
        dropped++;
      } else {
        i++;
      }
    }
    const size_t bytes = e.file.bytes.size();
    if (!e.release_all && bytes != 0) {
      e.file.mesh = MakeMesh(e.file.bytes, instance::kStride, {});
      e.file.bytes = {};  // the packet holds its copy
      g_light_files.push_back(std::move(e.file));
    }
    if (ITC_FLAG(log_memory_use)) {
      if (e.release_all) {
        ITC_LOG_INFO("billboard lights: all {} light files' meshes dropped", dropped);
      } else {
        ITC_LOG_INFO("billboard lights: a light file's mesh ({} groups, {} lights, mesh {}), "
                     "{} overlapping dropped, {} files kept",
                     g_light_files.empty() || bytes == 0 ? 0 : g_light_files.back().groups.size(),
                     bytes / instance::kStride, bytes == 0 ? 0 : g_light_files.back().mesh,
                     dropped, g_light_files.size());
      }
    }
  }
  g_light_places.clear();
  for (const LightFile& file : g_light_files) {
    uint32_t first = 0;
    for (const LightFileGroup& g : file.groups) {
      g_light_places[g.lights] = {file.mesh, first, g.count};
      first += g.count;
    }
  }
}

}  // namespace

void QueueLightFile(std::span<const std::pair<const uint8_t*, const uint8_t*>> spans,
                    std::span<const LightFileGroup> groups) {
  LightFileEvent e;
  e.file.spans.assign(spans.begin(), spans.end());
  for (const LightFileGroup& g : groups) {
    if (g.lights == nullptr || g.count == 0) {
      continue;
    }
    e.file.groups.push_back(g);
    e.file.bytes.insert(e.file.bytes.end(), g.lights, g.lights + size_t(g.count) * instance::kStride);
  }
  std::lock_guard lock(g_light_mutex);
  g_light_events.push_back(std::move(e));
  g_light_events_pending.store(true, std::memory_order_release);
}

void ReleaseLightFiles() {
  std::lock_guard lock(g_light_mutex);
  g_light_events.push_back({true, {}});
  g_light_events_pending.store(true, std::memory_order_release);
}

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
  if (sprite.program == kProgramTextured || sprite.program == kProgramTrail) {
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
  // The lights from their light file's mesh (QueueLightFile), else copied
  // into the frame's vertices at a multiple of their stride (a vertex's
  // padding when needed), so the first instance points at them.
  FlushLightFiles();
  const auto placed = g_light_places.find(lights);
  const bool in_file = placed != g_light_places.end() && placed->second.count == count;
  uint32_t first_instance = 0;
  if (in_file) [[likely]] {
    first_instance = placed->second.first;
  } else {
    constexpr uint32_t kVerticesALight = instance::kStride / vertex::kStride;
    if (f.vertices.size() % kVerticesALight != 0) {
      f.vertices.emplace_back();
    }
    const size_t at = f.vertices.size();
    f.vertices.resize(at + size_t(count) * kVerticesALight);
    std::memcpy(f.vertices.data() + at, lights, size_t(count) * instance::kStride);
    first_instance = uint32_t(at / kVerticesALight);
  }
  Draw d{};
  d.program = Program::kSprites;
  d.variant = kProgramBillboard;
  d.state = sprite.state;
  d.mesh = in_file ? placed->second.mesh : 0;  // 0: the frame's, given at the hand-over
  d.base_vertex = 0;
  d.vertex_count = 6;  // two triangles: the corners from the vertex index
  d.instance_count = count;
  d.first_instance = first_instance;
  d.topology = 3;
  d.blocks[0] = blocks.transform;
  d.blocks[1] = blocks.camera;
  d.blocks[3] = f.materials.Get(material, f.number);
  d.textures[0] = sprite.texture;
  const uint32_t list = OpenList(Target::kAny);
  draws::Add(list, d);
  if (!in_file) {
    f.lists.push_back(list);  // given the frame's mesh at the hand-over
  }
  return list;
}

uint32_t RecordMarker(uint32_t list) { return NewChunk({list}); }

void HandOver() {
  Frame& f = g_frame;
  FlushLightFiles();  // dropped files freed with no billboards drawn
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
