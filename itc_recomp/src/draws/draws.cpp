// See scene.h.

#include "draws/draws.h"

#include "cameras/precise_places.h"

#include "draws/course_draws.h"
#include "draws/course_frame.h"
#include "draws/course_meshes.h"
#include "draws/test_draw.h"
// Step 4's systems (docs/archived_docs/shader-rework.md, "Step 4's groundwork").
#include "draws/cars/cars.h"
#include "draws/post/post.h"
#include "draws/shadows/shadows.h"
#include "draws/sprites/sprites.h"
#include "draws/ui/ui.h"

#include "base/flags.h"
#include "base/hash.h"
#include "base/log.h"
#include "debug/tick_parts.h"

#ifndef _WIN32
#include <dlfcn.h>
#endif

#include <algorithm>
#include <atomic>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <unordered_map>

#if defined(ITC_ENHANCED_RENDERING)
ITC_FLAG_BOOL(precise_vertices, true, "ITC",
              "With --renderer=vulkan-enhanced, vulkan-rt or vulkan-vr: places measured from the camera, so nothing judders "
              "far from the map's middle. false: from the map's middle, as the original");
#endif
ITC_FLAG_BOOL(log_uploads, false, "ITC",
              "Log what the game thread sends the GPU through draws:: (docs/archived_docs/shader-rework.md, "
              "step 6): every 150 frames, a frame's block updates (and those whose bytes match "
              "the block's last), meshes made and updated, frame meshes, and the callers by "
              "bytes (offsets in the executable, for addr2line)");

namespace draws {

namespace {

// --log_uploads: totals since the last log, by caller (return address).
enum UploadKind : uint8_t { kBlock, kMesh, kMeshUpdate, kFrameMesh, kKinds };
constexpr const char* kKindNames[kKinds] = {"block", "mesh", "mesh update", "frame mesh"};
struct UploadTotals {
  uint64_t count = 0, bytes = 0, same = 0, same_bytes = 0;
  // Block updates whose bytes another block holds already.
  uint64_t elsewhere = 0, elsewhere_bytes = 0;
};
struct UploadLog {
  bool on = false;
  uint32_t frames = 0;
  UploadTotals kinds[kKinds];
  std::unordered_map<uint64_t, UploadTotals> callers;  // key: address << 2 | kind
  std::unordered_map<uint32_t, uint64_t> block_hashes;  // each block's last bytes
  std::unordered_map<uint64_t, uint32_t> held;          // bytes' hash: blocks holding them
};
UploadLog g_upload_log;

void NoteUpload(UploadKind kind, const void* caller, const void* data, size_t size,
                uint32_t block = 0) {
  UploadLog& u = g_upload_log;
  bool same = false, elsewhere = false;
  if (kind == kBlock) {
    const uint64_t hash = base::Hash64(data, size, size);
    auto [it, made] = u.block_hashes.try_emplace(block, hash);
    same = !made && it->second == hash;
    if (!same) {
      auto held = u.held.find(hash);
      elsewhere = held != u.held.end() && held->second > 0;
      if (!made) {
        u.held[it->second]--;
      }
      u.held[hash]++;
    }
    it->second = hash;
  }
  for (UploadTotals* t : {&u.kinds[kind],
                          &u.callers[(uint64_t(uintptr_t(caller)) << 2) | kind]}) {
    t->count++;
    t->bytes += size;
    t->same += same;
    t->same_bytes += same ? size : 0;
    t->elsewhere += elsewhere;
    t->elsewhere_bytes += elsewhere ? size : 0;
  }
}

void LogUploads() {
  UploadLog& u = g_upload_log;
  if (++u.frames < 150) {
    return;
  }
  const double f = u.frames;
  uint64_t total = 0, same = 0;
  for (const UploadTotals& t : u.kinds) {
    total += t.bytes;
    same += t.same_bytes;
  }
  ITC_LOG_INFO("uploads: a frame {:.1f} KB ({:.1f} KB of it blocks unchanged since their last "
               "update), over {} frames",
               total / f / 1024, same / f / 1024, u.frames);
  for (int k = 0; k < kKinds; k++) {
    const UploadTotals& t = u.kinds[k];
    ITC_LOG_INFO("uploads:   {}: {:.1f} a frame, {:.1f} KB; unchanged {:.1f}, {:.1f} KB; "
                 "held by another block {:.1f}, {:.1f} KB",
                 kKindNames[k], t.count / f, t.bytes / f / 1024, t.same / f,
                 t.same_bytes / f / 1024, t.elsewhere / f, t.elsewhere_bytes / f / 1024);
  }
  std::vector<std::pair<uint64_t, UploadTotals>> callers(u.callers.begin(), u.callers.end());
  std::sort(callers.begin(), callers.end(),
            [](const auto& a, const auto& b) { return a.second.bytes > b.second.bytes; });
  for (size_t i = 0; i < callers.size() && i < 25; i++) {
    const void* address = reinterpret_cast<const void*>(uintptr_t(callers[i].first >> 2));
    uintptr_t offset = uintptr_t(address);
#ifndef _WIN32
    Dl_info info{};
    if (dladdr(address, &info) && info.dli_fbase) {
      offset -= uintptr_t(info.dli_fbase);
    }
#endif
    const UploadTotals& t = callers[i].second;
    ITC_LOG_INFO("uploads:   caller +{:x} ({}): {:.1f} a frame, {:.1f} KB; unchanged {:.1f}, "
                 "{:.1f} KB; held by another block {:.1f}, {:.1f} KB",
                 offset, kKindNames[callers[i].first & 3], t.count / f, t.bytes / f / 1024,
                 t.same / f, t.same_bytes / f / 1024, t.elsewhere / f,
                 t.elsewhere_bytes / f / 1024);
  }
  u.frames = 0;
  for (UploadTotals& t : u.kinds) {
    t = {};
  }
  u.callers.clear();
}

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
  if (g_upload_log.on) [[unlikely]] {
    NoteUpload(kBlock, __builtin_return_address(0), data, size, block);
  }
  Packet& p = Open();
  p.updates.push_back({block, size, PutBytes(p, data, size), changes});
}

uint32_t MakeMesh(std::span<const uint8_t> vertices, uint32_t stride,
                  std::span<const uint32_t> indices, uint32_t split, uint64_t contents) {
  if (g_upload_log.on) [[unlikely]] {
    NoteUpload(kMesh, __builtin_return_address(0), nullptr,
               vertices.size() + indices.size_bytes());
  }
  Packet& p = Open();
  MeshData m{g_next_mesh++, stride, 0, uint32_t(vertices.size()), 0,
             uint32_t(indices.size_bytes())};
  m.vertices_at = PutBytes(p, vertices.data(), vertices.size());
  m.indices_at = PutBytes(p, indices.data(), indices.size_bytes());
  m.vertex_split = split;
  m.contents = contents;
  p.meshes.push_back(m);
  return m.mesh;
}

uint32_t MakeHeldMesh(HeldMesh held, uint32_t stride) {
  if (g_upload_log.on) [[unlikely]] {
    NoteUpload(kMesh, __builtin_return_address(0), nullptr,
               held.vertices.size() + held.indices.size());
  }
  MeshData m{g_next_mesh++, stride, 0, uint32_t(held.vertices.size()), 0,
             uint32_t(held.indices.size())};
  m.is_held = true;
  m.contents = held.contents;
  m.held = std::move(held);
  Open().meshes.push_back(std::move(m));
  return g_next_mesh - 1;
}

void UpdateMesh(uint32_t mesh, bool indices, uint32_t byte_offset,
                std::span<const uint8_t> bytes) {
  if (bytes.empty()) {
    return;
  }
  if (g_upload_log.on) [[unlikely]] {
    NoteUpload(kMeshUpdate, __builtin_return_address(0), nullptr, bytes.size());
  }
  Packet& p = Open();
  p.mesh_updates.push_back(
      {mesh, indices, byte_offset, PutBytes(p, bytes.data(), bytes.size()), uint32_t(bytes.size())});
}

void DestroyMesh(uint32_t mesh) { Open().destroyed_meshes.push_back(mesh); }

uint32_t FrameMesh(std::span<const uint8_t> vertices, uint32_t stride,
                   std::span<const uint32_t> indices) {
  if (g_upload_log.on) [[unlikely]] {
    NoteUpload(kFrameMesh, __builtin_return_address(0), nullptr,
               vertices.size() + indices.size_bytes());
  }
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
  if (!p.spare_lists.empty()) {
    p.lists.push_back(std::move(p.spare_lists.back()));
    p.spare_lists.pop_back();
    p.lists.back().target = target;
  } else {
    p.lists.push_back({target, {}});
  }
  return uint32_t(p.lists.size() - 1);
}

void Add(uint32_t list, const Draw& draw) {
  Packet& p = Open();
  if (list < p.lists.size()) {
    p.lists[list].draws.push_back(draw);
  }
}

void AddDraws(uint32_t list, std::span<const Draw> draws) {
  Packet& p = Open();
  if (list < p.lists.size()) {
    std::vector<Draw>& v = p.lists[list].draws;
    v.insert(v.end(), draws.begin(), draws.end());
  }
}

Draw& AddDraw(uint32_t list) {
  Packet& p = Open();
  if (list < p.lists.size()) {
    return p.lists[list].draws.emplace_back();
  }
  static Draw scratch;
  scratch = Draw{};
  return scratch;
}

void ReserveDraws(uint32_t list, size_t count) {
  Packet& p = Open();
  if (list < p.lists.size()) {
    std::vector<Draw>& draws = p.lists[list].draws;
    draws.reserve(draws.size() + count);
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
  if (!p.spare_chunks.empty()) {
    p.chunks.push_back(std::move(p.spare_chunks.back()));
    p.spare_chunks.pop_back();
    p.chunks.back().assign(lists.begin(), lists.end());
  } else {
    p.chunks.emplace_back(lists);
  }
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

void AddPlace(const Place& place) {
  Packet& p = Open();
  if (place.chunk == 0 || place.chunk > p.chunks.size()) {
    static uint64_t refused = 0;
    if (refused++ < 10) {
      ITC_LOG_ERROR("draws: draw order add of chunk {:08X}, not one of this frame's: not drawn",
                    place.chunk);
    }
    return;
  }
  p.places.push_back(place);
}

void ClearPlaces() {
  Packet& p = Open();
  p.places.clear();
}

void HandOver() {
  // The course's meshes made or freed (queued by the loader thread), then
  // its pass and lights blocks updated, before the packet goes.
  {
    const debug::tick_parts::Scope part("the course's new meshes");
    course_meshes::Flush();
  }
  course_meshes::FrameStats();
  course_frame::HandOver();
  course_draws::HandOver();  // its draws' projection textures, now resolved
  // Step 4's systems, each its own (draws/<system>/).
  cars::HandOver();
  shadows::HandOver();
  sprites::HandOver();
  ui::HandOver();
  post::HandOver();
  TestDrawHandedOver();
  if (g_upload_log.on) [[unlikely]] {
    LogUploads();
  } else if (ITC_FLAG(log_uploads)) [[unlikely]] {
    g_upload_log.on = true;
  }
  Packet& p = Open();  // an empty packet too: one a frame
#if defined(ITC_ENHANCED_RENDERING)
  p.vr = vr::FrameView();
  p.from = cameras::precise::MeasuredFrom();
  camera_relative::SetWanted(ITC_FLAG(precise_vertices));  // (from the next frame on)
#endif
  std::lock_guard lock(g_mutex);
  g_handed.push_back(std::move(g_open));
  (void)p;
}

#if defined(ITC_ENHANCED_RENDERING)
namespace {
std::atomic<bool> g_want_car_lights{false};
std::atomic<bool> g_want_bloom{true};
std::atomic<bool> g_want_object_blur{false};
}
void SetWantBloom(bool want) { g_want_bloom.store(want, std::memory_order_relaxed); }
bool WantBloom() { return g_want_bloom.load(std::memory_order_relaxed); }

void SetWantObjectBlur(bool want) { g_want_object_blur.store(want, std::memory_order_relaxed); }
bool WantObjectBlur() { return g_want_object_blur.load(std::memory_order_relaxed); }
void MarkObjectBlur(float step_seconds) {
  Packet& p = Open();
  p.object_blur = true;
  p.step_seconds = step_seconds;
}

void SetWantCarLights(bool want) { g_want_car_lights = want; }
bool WantCarLights() { return g_want_car_lights; }
void BeginCarLights(uint32_t mirror_picture) {
  Packet& p = Open();
  p.mirror_picture = mirror_picture;
  p.car_lights.clear();
}
void AddCarLight(const CarLight& light) { Open().car_lights.push_back(light); }
#endif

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
