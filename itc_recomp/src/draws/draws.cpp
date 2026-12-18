// See scene.h.

#include "draws/draws.h"

#include "draws/course_draws.h"
#include "draws/course_frame.h"
#include "draws/course_meshes.h"
#include "draws/test_draw.h"
// Step 4's systems (docs/shader-rework.md, "Step 4's groundwork").
#include "draws/cars/cars.h"
#include "draws/post/post.h"
#include "draws/shadows/shadows.h"
#include "draws/sprites/sprites.h"
#include "draws/ui/ui.h"

#include "base/log.h"

#include <algorithm>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>

namespace draws {

namespace {

uint32_t g_next_block = 1;
uint32_t g_next_mesh = 1;
uint32_t g_next_serial = 1;
std::unique_ptr<Packet> g_open;  // the game thread's

std::mutex g_mutex;
std::deque<std::unique_ptr<Packet>> g_handed;  // to the render thread, in order
std::vector<std::unique_ptr<Packet>> g_free;
std::unique_ptr<Packet> g_taken;               // the render thread's

Packet& Open() {
  if (!g_open) {
    std::lock_guard lock(g_mutex);
    if (!g_free.empty()) {
      g_open = std::move(g_free.back());
      g_free.pop_back();
    } else {
      g_open = std::make_unique<Packet>();
    }
    g_open->serial = g_next_serial++;
  }
  return *g_open;
}

uint32_t PutBytes(Packet& p, const void* data, size_t size) {
  const uint32_t at = uint32_t(p.bytes.size());
  p.bytes.resize(at + ((size + 15) & ~size_t(15)));
  std::memcpy(p.bytes.data() + at, data, size);
  return at;
}

}  // namespace

uint32_t NewBlock() { return g_next_block++; }

void UpdateBlock(uint32_t block, const void* data, uint32_t size, bool changes) {
  Packet& p = Open();
  p.updates.push_back({block, size, PutBytes(p, data, size), changes});
}

uint32_t MakeMesh(std::span<const uint8_t> vertices, uint32_t stride,
                  std::span<const uint32_t> indices) {
  Packet& p = Open();
  MeshData m{g_next_mesh++, stride, 0, uint32_t(vertices.size()), 0,
             uint32_t(indices.size_bytes())};
  m.vertices_at = PutBytes(p, vertices.data(), vertices.size());
  m.indices_at = PutBytes(p, indices.data(), indices.size_bytes());
  p.meshes.push_back(m);
  return m.mesh;
}

void UpdateMesh(uint32_t mesh, bool indices, uint32_t byte_offset,
                std::span<const uint8_t> bytes) {
  if (bytes.empty()) {
    return;
  }
  Packet& p = Open();
  p.mesh_updates.push_back(
      {mesh, indices, byte_offset, PutBytes(p, bytes.data(), bytes.size()), uint32_t(bytes.size())});
}

void DestroyMesh(uint32_t mesh) { Open().destroyed_meshes.push_back(mesh); }

uint32_t FrameMesh(std::span<const uint8_t> vertices, uint32_t stride,
                   std::span<const uint32_t> indices) {
  Packet& p = Open();
  MeshData m{g_next_mesh++, stride, 0, uint32_t(vertices.size()), 0,
             uint32_t(indices.size_bytes())};
  m.vertices_at = PutBytes(p, vertices.data(), vertices.size());
  if (!indices.empty()) {
    m.indices_at = PutBytes(p, indices.data(), indices.size_bytes());
  }
  p.frame_meshes.push_back(m);
  return m.mesh;
}

uint32_t OpenList(Target target) {
  Packet& p = Open();
  p.lists.push_back({target, {}});
  return uint32_t(p.lists.size() - 1);
}

void Add(uint32_t list, const Draw& draw) {
  Packet& p = Open();
  if (list < p.lists.size()) {
    p.lists[list].draws.push_back(draw);
  }
}

void AddOp(uint32_t list, const PassOp& op) {
  Packet& p = Open();
  if (list < p.lists.size()) {
    p.lists[list].ops.push_back(op);
  }
}

Draw* AddedDraw(uint32_t list, uint32_t index) {
  Packet& p = Open();
  if (list >= p.lists.size() || index >= p.lists[list].draws.size()) {
    return nullptr;
  }
  return &p.lists[list].draws[index];
}

namespace {
uint32_t g_open_chunk = 0;  // OpenChunk's, in the open packet
uint32_t g_open_chunk_serial = 0;
}  // namespace

uint32_t NewChunk(std::initializer_list<uint32_t> lists) {
  Packet& p = Open();
  p.chunks.emplace_back(lists);
  return uint32_t(p.chunks.size());
}

uint32_t OpenChunk() {
  g_open_chunk = NewChunk({});
  g_open_chunk_serial = PacketSerial();
  return g_open_chunk;
}

void ChunkAdd(uint32_t list) {
  Packet& p = Open();
  if (g_open_chunk == 0 || g_open_chunk_serial != p.serial || g_open_chunk > p.chunks.size()) {
    static uint64_t dropped = 0;
    if (dropped++ < 10) {
      ITC_LOG_ERROR("draws: list {} put in no open chunk: not drawn", list);
    }
    return;
  }
  p.chunks[g_open_chunk - 1].push_back(list);
}

void CloseChunk() { g_open_chunk = 0; }

namespace {

// Each queue's places in the open packet (game thread): AddPlace's count,
// kept beside the packet (its serial) so it needn't count them.
struct PlaceCount {
  uint32_t queue, count;
};
std::vector<PlaceCount> g_place_counts;
uint32_t g_place_counts_serial = 0;

PlaceCount& PlacesOf(const Packet& p, uint32_t queue) {
  if (g_place_counts_serial != p.serial) {
    g_place_counts.clear();
    g_place_counts_serial = p.serial;
  }
  for (PlaceCount& c : g_place_counts) {
    if (c.queue == queue) {
      return c;
    }
  }
  return g_place_counts.emplace_back(PlaceCount{queue, 0});
}

}  // namespace

bool AddPlace(const Place& place, uint32_t max_places) {
  Packet& p = Open();
  if (place.chunk == 0 || place.chunk > p.chunks.size()) {
    static uint64_t refused = 0;
    if (refused++ < 10) {
      ITC_LOG_ERROR("draws: render queue add of chunk {:08X}, not one of this frame's: not drawn",
                    place.chunk);
    }
    return false;
  }
  PlaceCount& count = PlacesOf(p, place.queue);
  if (count.count >= max_places) {
    return false;
  }
  count.count++;
  p.places.push_back(place);
  return true;
}

void ClearPlaces(uint32_t queue) {
  Packet& p = Open();
  std::erase_if(p.places, [&](const Place& place) { return place.queue == queue; });
  PlacesOf(p, queue).count = 0;
}

void HandOver() {
  // The course's meshes made or freed (queued by the loader thread), then
  // its pass and lights blocks updated, before the packet goes.
  course_meshes::Flush();
  course_frame::HandOver();
  course_draws::HandOver();  // its draws' projection textures, now resolved
  // Step 4's systems, each its own (draws/<system>/).
  cars::HandOver();
  shadows::HandOver();
  sprites::HandOver();
  ui::HandOver();
  post::HandOver();
  TestDrawHandedOver();
  Packet& p = Open();  // an empty packet too: one a frame
  std::lock_guard lock(g_mutex);
  g_handed.push_back(std::move(g_open));
  (void)p;
}

uint32_t PacketSerial() { return Open().serial; }

const Packet* Take() {
  std::lock_guard lock(g_mutex);
  if (g_taken) {
    g_taken->Clear();
    g_free.push_back(std::move(g_taken));
  }
  if (g_handed.empty()) {
    return nullptr;
  }
  g_taken = std::move(g_handed.front());
  g_handed.pop_front();
  return g_taken.get();
}

}  // namespace draws
