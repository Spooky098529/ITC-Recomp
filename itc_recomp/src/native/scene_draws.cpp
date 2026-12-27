// See scene_draws.h.

#include "native/scene_draws.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <unordered_map>
#include <string>
#include <format>
#include <bit>
#include <chrono>
#include <cmath>

#include "base/flags.h"
#include "base/log.h"
#include "draws/course.h"
#include "draws/shadows/contract.h"
#include "guest.h"
#include "render/sampler_constants.h"
#include "archive/asset_cache.h"
#include "debug/slow_frames.h"
#include "native/frame_costs.h"
#include "native/gpu_memory.h"
#include "native/layer_arrays.h"
#if defined(ITC_ENHANCED_RENDERING)
#include "native/rt_checks.h"
#include "native/rt_scene.h"
#include "native/upscale_scene.h"
#endif
#include "render/state.h"
#include "native/scene_programs.h"
#include "native/texture_layers.h"
#include "native/textures.h"
#include "native/generated_scene_test_frag.h"
#include "native/generated_scene_test_frag_hlsl.h"
#include "native/generated_scene_test_vert.h"
#include "native/generated_scene_test_vert_hlsl.h"
#if defined(ITC_ENHANCED_RENDERING)
#include "vr/vr.h"
#endif
#if defined(_WIN32)
#include "native/d3d9_shaders/sm3_scene_test_frag.h"
#include "native/d3d9_shaders/sm3_scene_test_vert.h"
#endif

#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#define ITC_STEP_TICKS 1
#if defined(_WIN32)
#include <intrin.h>
#else
#include <x86intrin.h>
#endif
#endif

#if defined(ITC_ENHANCED_RENDERING)
ITC_FLAG_BOOL(rt_depth_first, true, "ITC",
              "With --renderer=vulkan-rt: draw the course's depth before the course, so that pixels "
              "covered later by something nearer trace no rays");
#endif

namespace native {

namespace {
constexpr uint64_t kStagingFrames = 4;  // more than the frames in flight

// Draws with no pixel shader and no textures bound:
// - the car depth pre-pass's (draws/cars/cars.cpp RecordList, d.depth): the
//   only car draws with no color channels written. They take only materials
//   without the alpha test (no discard).
// - the shadow depth program's in the depth-only passes (the headlight
//   projector's depth and the car's self-shadow: no color channels written).
//   Its discard is a per-draw test the game thread already made
//   (draws/shadows/shadows.cpp RecordDepth drops the draws failing it); the
//   ground shadows' passes write a channel and keep the shader, as does the
//   velocity program (every channel written).
bool DepthOnly(const draws::Draw& d) {
  if (d.state.write_mask != 0 || d.state.blend) {
    return false;
  }
  return d.program == draws::Program::kCars ||
         (d.program == draws::Program::kShadows && d.variant == draws::shadows::kDepth);
}

// The game's address modes (D3D's on the 360) as the renderer's, as
// render/state.cpp maps a stage's.
gpu::AddressMode AddressMode(uint32_t mode) {
  using A = gpu::AddressMode;
  switch (mode & 7) {
    case 0: return A::kRepeat;
    case 1: return A::kMirroredRepeat;
    case 6: return A::kClampToBorder;
    case 3: case 5: case 7: return A::kMirrorClampToEdge;
    default: return A::kClampToEdge;  // 2, 4: to the edge, halfway
  }
}

// A draw texture's sampler states as a stage's sampler (render/state.cpp's
// ApplySamplerState and MapSampler): a filter is linear when it's linear or
// anisotropic (4); anisotropic filters take their anisotropy from the
// game's table by MaxAnisotropy.
render::SamplerState SamplerFrom(const draws::Texture& t, bool world) {
  render::SamplerState m;
  m.address[0] = AddressMode(t.address_u);
  m.address[1] = AddressMode(t.address_v);
  m.address[2] = AddressMode(t.address_w);
  auto linear = [](uint32_t filter) {
    return ((filter | filter >> 2) & 3) == 1 || (filter >> 2) != 0;
  };
  m.mag_filter = linear(t.mag_filter) ? gpu::Filter::kLinear : gpu::Filter::kNearest;
  m.min_filter = linear(t.min_filter) ? gpu::Filter::kLinear : gpu::Filter::kNearest;
  m.mip_mode = (t.mip_filter & 3) == 1 ? gpu::MipMode::kLinear : gpu::MipMode::kNearest;
  m.base_level_only = (t.mip_filter & 3) == 2;
  if ((t.min_filter >> 2) != 0 || (t.mag_filter >> 2) != 0) {
    const uint32_t aniso =
        render::sampler_constants::AnisotropyFilter(t.max_anisotropy & 0xFF) & 7;
    m.max_anisotropy = aniso >= 1 ? float(1u << (aniso - 1)) : 0.0f;
  }
  m.mip_lod_bias = std::bit_cast<float>(t.lod_bias);
  m.world = world && m.min_filter == gpu::Filter::kLinear &&
            m.mag_filter == gpu::Filter::kLinear && m.mip_mode == gpu::MipMode::kLinear &&
            !m.base_level_only;
  return m;
}
}  // namespace

#if defined(ITC_ENHANCED_RENDERING)
SceneDraws::SceneDraws(gpu::Backend& backend)
    : backend_(backend), rt_checks_(RtChecks::Make(backend)), rt_scene_(RtScene::Make(backend)),
      upscale_scene_(UpscaleScene::Make(backend)) {}
MainView* SceneDraws::main_view() const {
  return rt_scene_ ? static_cast<MainView*>(rt_scene_.get()) : upscale_scene_.get();
}
SceneDraws::~SceneDraws() = default;
#endif

void SceneDraws::SetTextureSources(TextureCache* textures, LayerArrays* layer_arrays,
                                   std::function<void()> end_pass,
                                   gpu::View* const* placeholders,
                                   gpu::View* const* zeros) {
  placeholders_ = placeholders;
  zeros_ = zeros;
  textures_ = textures;
  layer_arrays_ = layer_arrays;
  end_pass_ = std::move(end_pass);
}

ITC_FLAG_BOOL(scene_check_mesh_updates, false, "ITC",
              "A debugging aid for our course draws: a CPU copy of our meshes, each "
              "update checked against it (vertex updates may change only the layer words and "
              "offsets, whole entries of the words region; indices must be below the vertex "
              "count), and the updates counted");

ITC_FLAG_BOOL(scene_16bit_indices, true, "ITC",
              "Made meshes (MakeMesh: the course's, the cars', the shadows') whose vertex "
              "numbers all fit in 16 bits are kept with 16-bit indices on the GPU, half the "
              "index bytes; the packet's are 32-bit, narrowed on upload. Off: 32-bit as given");

ITC_FLAG_BOOL(scene_frame_mesh_ring, true, "ITC",
              "Our draws' frame meshes (the vertices the CPU builds each frame: sprites, UI, "
              "skinned car shapes) in a kept ring, a slot a frame, written through a kept "
              "staging ring. Off: each packet's in a buffer made for it and destroyed a few "
              "frames later, as before");

namespace {

// Whether a made mesh's indices can be kept 16-bit: fewer than 65,536
// vertices and every index below 0xFFFF (that value is the strips' restart
// index, D3D11 always restarting on it), so its later index updates, which
// number the same vertices, fit too.
bool FitsSixteenBits(const draws::MeshData& m, const uint8_t* indices) {
  if (!ITC_FLAG(scene_16bit_indices) || m.vertex_stride == 0 || m.index_bytes == 0 ||
      m.index_bytes % 4 != 0) {
    return false;
  }
  const uint64_t vertices = (m.vertex_split ? m.vertex_split : m.vertex_bytes) / m.vertex_stride;
  if (vertices > 0xFFFF) {
    return false;
  }
  for (uint32_t i = 0; i < m.index_bytes / 4; i++) {
    uint32_t index;
    std::memcpy(&index, indices + 4 * i, 4);
    if (index >= 0xFFFF) {
      return false;
    }
  }
  return true;
}

// `bytes` of 32-bit indices (host order) written as 16-bit ones (bytes / 2
// at `to`); false if one didn't fit (written cut to its low 16 bits).
bool NarrowIndices(const uint8_t* from, uint32_t bytes, uint8_t* to) {
  bool fits = true;
  for (uint32_t i = 0; i < bytes / 4; i++) {
    uint32_t index;
    std::memcpy(&index, from + 4 * i, 4);
    fits = fits && index < 0xFFFF;
    const uint16_t narrow = uint16_t(index);
    std::memcpy(to + 2 * i, &narrow, 2);
  }
  return fits;
}

}  // namespace

void SceneDraws::CheckMeshUpdates(const draws::Packet& packet) {
  namespace V = draws::course::vertex;
  const uint8_t* bytes = packet.bytes.data();
  for (const draws::MeshData& m : packet.meshes) {
    if (m.is_held) {
      continue;  // never updated
    }
    MeshCopy& c = mesh_copies_[m.mesh];
    c.stride = m.vertex_stride;
    c.split = m.vertex_split;
    c.vertices.assign(bytes + m.vertices_at, bytes + m.vertices_at + m.vertex_bytes);
    c.indices.assign(bytes + m.indices_at, bytes + m.indices_at + m.index_bytes);
  }
  uint64_t vertex_updates = 0, index_updates = 0, update_bytes = 0;
  for (const draws::MeshUpdate& u : packet.mesh_updates) {
    update_bytes += u.size;
    auto it = mesh_copies_.find(u.mesh);
    if (it == mesh_copies_.end()) {
      if (mesh_check_logged_++ < 20) {
        ITC_LOG_WARN("scene mesh check: an update to mesh {} with no copy", u.mesh);
      }
      continue;
    }
    MeshCopy& c = it->second;
    const uint8_t* from = bytes + u.bytes_at;
    if (u.indices) {
      index_updates++;
      const uint32_t vertex_count =
          !c.stride ? 0 : uint32_t((c.split ? c.split : c.vertices.size()) / c.stride);
      if (u.offset % 4 || u.size % 4 || u.offset + uint64_t(u.size) > c.indices.size()) {
        if (mesh_check_logged_++ < 20) {
          ITC_LOG_WARN("scene mesh check: mesh {}'s index update {}+{} outside its {} bytes",
                       u.mesh, u.offset, u.size, c.indices.size());
        }
        continue;
      }
      for (uint32_t i = 0; i < u.size / 4; i++) {
        uint32_t index;
        std::memcpy(&index, from + 4 * i, 4);
        if (index >= vertex_count && mesh_check_logged_++ < 20) {
          ITC_LOG_WARN("scene mesh check: mesh {}'s index {} (at byte {}) is {}, of {} vertices",
                       u.mesh, u.offset / 4 + i, u.offset + 4 * i, index, vertex_count);
        }
      }
      std::memcpy(c.indices.data() + u.offset, from, u.size);
      continue;
    }
    vertex_updates++;
    // Only the words region (course.h) changes after the making, by whole
    // entries; the bases before it stay as made.
    const uint32_t vertex_count = c.stride ? c.split / c.stride : 0;
    if (c.stride != V::kBaseStride || !c.split || c.split != V::WordsAt(vertex_count) ||
        c.vertices.size() != size_t(vertex_count) * V::kBytes || u.offset < c.split ||
        (u.offset - c.split) % V::kWordStride || u.size % V::kWordStride ||
        u.offset + uint64_t(u.size) > c.vertices.size()) {
      if (mesh_check_logged_++ < 20) {
        ITC_LOG_WARN("scene mesh check: mesh {}'s vertex update {}+{} not whole entries of its "
                     "words region ({} bytes, stride {}, words from {})",
                     u.mesh, u.offset, u.size, c.vertices.size(), c.stride, c.split);
      }
      continue;
    }
    std::memcpy(c.vertices.data() + u.offset, from, u.size);
  }
  for (uint32_t mesh : packet.destroyed_meshes) {
    mesh_copies_.erase(mesh);
  }
  mesh_check_frames_++;
  mesh_check_vertex_updates_ += vertex_updates;
  mesh_check_index_updates_ += index_updates;
  mesh_check_bytes_ += update_bytes;
  mesh_check_meshes_made_ += packet.meshes.size();
  if (mesh_check_frames_ % 300 == 0) {
    ITC_LOG_INFO("scene mesh check: last 300 packets: {} meshes made, {} vertex and {} index "
                 "updates ({} KB), {} problems logged so far",
                 mesh_check_meshes_made_, mesh_check_vertex_updates_, mesh_check_index_updates_,
                 mesh_check_bytes_ / 1024, mesh_check_logged_);
    mesh_check_meshes_made_ = mesh_check_vertex_updates_ = mesh_check_index_updates_ = 0;
    mesh_check_bytes_ = 0;
  }
}

bool SceneDraws::EnsureFrameMeshRing(uint64_t bytes) {
  if (frame_mesh_ring_ && bytes <= frame_mesh_slot_bytes_) {
    return true;
  }
  // Made (again) larger: room to grow, in whole 64 KB.
  uint64_t slot = std::max<uint64_t>({bytes + bytes / 2, 2 * frame_mesh_slot_bytes_, 256 << 10});
  slot = (slot + 0xFFFF) & ~uint64_t(0xFFFF);
  if (slot * kStagingFrames > UINT32_MAX) {
    return false;  // (D3D11's sizes are 32-bit) the packet's own buffer then
  }
  // The old pair destroyed with the staging buffers, after the frames that
  // may still read them.
  for (gpu::Buffer* old : {frame_mesh_ring_, frame_mesh_ring_staging_}) {
    if (old) {
      staging_.push_back({old, frame_});
    }
  }
  if (frame_mesh_ring_) {
    gpu_memory::Freed(gpu_memory::Kind::kFrameMeshes, backend_.MemorySize(frame_mesh_ring_));
  }
  if (frame_mesh_ring_staging_) {
    gpu_memory::Freed(gpu_memory::Kind::kStaging, backend_.MemorySize(frame_mesh_ring_staging_));
  }
  frame_mesh_ring_ = backend_.CreateBuffer(
      {slot * kStagingFrames,
       gpu::kBufferVertex | gpu::kBufferIndex | gpu::kBufferCopyDest, false});
  frame_mesh_ring_staging_ =
      backend_.CreateBuffer({slot * kStagingFrames, gpu::kBufferCopySource, true});
  frame_mesh_counts_.buffers_made += 2;
  frame_mesh_counts_.ring_grows++;
  if (!frame_mesh_ring_ || !frame_mesh_ring_staging_ || !backend_.Mapped(frame_mesh_ring_staging_)) {
    ITC_LOG_ERROR("native renderer: the frame meshes' ring ({} KB a slot) wasn't made: each "
                  "packet's in a buffer of its own",
                  slot >> 10);
    for (gpu::Buffer* b : {frame_mesh_ring_, frame_mesh_ring_staging_}) {
      if (b) {
        backend_.DestroyBuffer(b);  // never used
      }
    }
    frame_mesh_ring_ = frame_mesh_ring_staging_ = nullptr;
    frame_mesh_slot_bytes_ = 0;
    return false;
  }
  gpu_memory::Allocated(gpu_memory::Kind::kFrameMeshes, backend_.MemorySize(frame_mesh_ring_));
  gpu_memory::Allocated(gpu_memory::Kind::kStaging, backend_.MemorySize(frame_mesh_ring_staging_));
  frame_mesh_slot_bytes_ = slot;
  ITC_LOG_INFO("native renderer: frame meshes' ring: {} slots of {} KB (a packet's {} KB)",
               kStagingFrames, slot >> 10, bytes >> 10);
  return true;
}

void SceneDraws::LogFrameMeshes() {
  FrameMeshCounts& c = frame_mesh_counts_;
  c.frames++;
  const auto now = std::chrono::steady_clock::now();
  if (now - c.last_log < std::chrono::seconds(5)) {
    return;
  }
  const double f = double(c.frames);
  ITC_LOG_INFO("native renderer: frame meshes: a frame {:.1f} ({:.1f} KB); buffers made a frame "
               "{:.2f} (meshes, staging and ring), ring grown {} times, {} KB a slot "
               "(--scene_frame_mesh_ring {})",
               c.meshes / f, c.bytes / f / 1024, c.buffers_made / f, c.ring_grows,
               frame_mesh_slot_bytes_ >> 10, ITC_FLAG(scene_frame_mesh_ring));
  c = {};
  c.last_log = now;
}

void SceneDraws::MakeAllPrograms() {
  const auto start = std::chrono::steady_clock::now();
  size_t count = 0;
  auto make = [&](const draws::Draw& draw) {
    if (const Program* p = GetProgram(draw)) {
      backend_.WarmShaders(p->vertex, p->pixel);
      count++;
    }
  };
  draws::Draw draw{};
  draw.program = draws::Program::kCourse;
  for (const draws::course::Program& program : scene_programs::CoursePrograms()) {
    draw.course = program;
    make(draw);
  }
  scene_programs::FamilyProgram f;
  for (const draws::Program family :
       {draws::Program::kCars, draws::Program::kShadows, draws::Program::kSprites,
        draws::Program::kUi, draws::Program::kPost}) {
    draw.program = family;
    for (uint32_t v = 0; v < scene_programs::kVariantLimit; v++) {
      if (scene_programs::DescribeFamily(family, v, f)) {
        draw.variant = v;
        make(draw);
      }
    }
  }
  ITC_LOG_INFO("native renderer: {} programs made ahead in {:.0f} ms", count,
               std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                   .count());
}

// --log_slow_frames: a list's draws timed step by step (frame_costs.h).
struct SceneDraws::StepTimer {
#ifdef ITC_STEP_TICKS
  const bool on = debug::SlowFrames_On();
  uint64_t start = 0, last = 0;
  uint32_t images = 0;
  // Half a millisecond at 2 GHz or more.
  static constexpr uint64_t kStall = 1'000'000;
  void Begin() {
    if (on) {
      start = last = __rdtsc();
      images = g_frame_costs.images_first_drawn;
    }
  }
  void Step(FrameCosts::Step step) {
    if (!on) {
      return;
    }
    const uint64_t now = __rdtsc(), ticks = now - last;
    last = now;
    g_frame_costs.step_ticks[step] += ticks;
    if (ticks > kStall) {
      g_frame_costs.step_stall_ticks[step] += ticks;
      g_frame_costs.step_stalls[step]++;
    }
  }
  void End(const Mesh& mesh) {
    if (!on) {
      return;
    }
    FrameCosts& c = g_frame_costs;
    const uint64_t ticks = last - start;
    if (c.images_first_drawn != images) {
      c.new_texture_draws++;
      c.new_texture_ticks += ticks;
    } else if (!mesh.drawn) {
      c.new_mesh_draws++;
      c.new_mesh_ticks += ticks;
    } else {
      c.old_draws++;
      c.old_ticks += ticks;
    }
    mesh.drawn = true;
  }
#else
  void Begin() {}
  void Step(FrameCosts::Step) {}
  void End(const Mesh&) {}
#endif
};

void SceneDraws::BeginPacket(const draws::Packet* packet) {
  if (!all_programs_made_) {
    all_programs_made_ = true;
    if (archive::AssetCache_On()) {
      MakeAllPrograms();
    }
  }
  if (packet_ && !drawn_.empty() && (frame_ % 300) == 0) {
    // How the last packet's lists went (a debugging aid for step 3).
    size_t drawn = 0;
    for (bool d : drawn_) {
      drawn += d;
    }
    ITC_LOG_INFO("native renderer: our draws: frame {}: {} of {} lists drawn at their marker; "
                 "draws skipped so far: {} for textures, {} for program or mesh",
                 frame_, drawn, drawn_.size(), texture_skips_total_, other_skips_total_);
  }
  frame_++;
  LogFrameMeshes();
#if defined(ITC_ENHANCED_RENDERING)
  if (rt_checks_) {
    rt_checks_->EndFrame();
  }
#endif
  for (size_t i = 0; i < staging_.size();) {
    if (staging_[i].frame + kStagingFrames < frame_) {
      backend_.DestroyBuffer(staging_[i].buffer);
      staging_[i] = staging_.back();
      staging_.pop_back();
    } else {
      i++;
    }
  }
  packet_ = packet;
  drawn_.assign(packet ? packet->lists.size() : 0, false);
  if (!packet) {
    return;
  }
#if defined(ITC_ENHANCED_RENDERING)
  if (rt_scene_) {
    rt_scene_->BeginPacket(*packet);
  }
  if (upscale_scene_) {
    upscale_scene_->BeginPacket();
  }
#endif
  for (const draws::BlockUpdate& u : packet->updates) {
    const uint8_t* bytes = packet->bytes.data() + u.bytes_at;
#if defined(ITC_ENHANCED_RENDERING)
    if (rt_checks_) [[unlikely]] {
      rt_checks_->Block(u.block, bytes, u.size);
    }
    if (rt_scene_) {
      if (const uint8_t* patched = rt_scene_->WithoutProjections(bytes, u.size)) {
        bytes = patched;
      }
      rt_scene_->Block(u.block, bytes, u.size);
    }
    if (upscale_scene_) {
      upscale_scene_->Block(u.block, bytes, u.size);
    }
#endif
    auto it = blocks_.find(u.block);
    if (it == blocks_.end()) {
      gpu::Block* block = backend_.CreateBlock(u.size, bytes, u.changes);
      if (!block) {
        ITC_LOG_ERROR("native renderer: scene block {} ({} bytes) wasn't made", u.block, u.size);
      }
      blocks_[u.block] = block;
    } else {
      backend_.UpdateBlock(it->second, bytes, u.size);
    }
  }
  // Meshes made, and parts of meshes given new bytes (the course's layer
  // words and group indices, draws/course_meshes.h), uploaded from one
  // staging buffer in copies that never overlap within a buffer: Vulkan
  // doesn't order copies among themselves. A mesh made in this packet takes
  // the packet's updates before its upload; updates to one buffer that
  // overlap are merged into one copy, applied in order (later bytes win).
  ScopedCost mesh_cost(g_frame_costs.mesh_ns);
  struct Piece {
    gpu::Buffer* buffer;
    uint64_t offset;
    uint64_t size;
    // Copied to the staging buffer from the packet (or `own`), so a mesh's
    // bytes are copied once: 32-bit indices narrowed there with `narrow`.
    const uint8_t* source;
    bool narrow = false;
    std::vector<uint8_t> own;
    // The packet's updates to a mesh made in it, over it in the staging buffer.
    struct Patch {
      uint64_t offset, size;
      const uint8_t* bytes;
    };
    std::vector<Patch> patches;
  };
  std::vector<Piece> pieces;
  std::unordered_map<uint64_t, size_t> made;  // mesh << 1 | indices -> its piece
  auto make_buffer = [&](uint32_t size, uint32_t usage,
                         uint64_t contents = 0) -> gpu::Buffer* {
    if (!size) {
      return nullptr;
    }
    gpu::Buffer* buffer = backend_.CreateBuffer({size, usage | gpu::kBufferCopyDest, false, contents});
    frame_mesh_counts_.buffers_made++;
    if (!buffer) {
      ITC_LOG_ERROR("native renderer: a scene mesh's buffer ({} bytes) wasn't made", size);
    }
    return buffer;
  };
  for (const draws::MeshData& m : packet->meshes) {
#if defined(ITC_ENHANCED_RENDERING)
    if (rt_scene_) {
      rt_scene_->MeshMade(m.mesh, m.is_held ? m.held.vertices.data()
                                            : packet->bytes.data() + m.vertices_at,
                          m.vertex_split ? m.vertex_split : m.vertex_bytes, m.vertex_stride,
                          m.is_held ? m.held.indices.data() : packet->bytes.data() + m.indices_at,
                          m.is_held ? uint32_t(m.held.indices.size()) : m.index_bytes,
                          !m.is_held || m.held.index_32bit);
    }
    if (upscale_scene_) {
      upscale_scene_->beams().MeshMade(m.mesh, m.is_held ? m.held.vertices.data()
                                                         : packet->bytes.data() + m.vertices_at,
                                       m.vertex_bytes, m.vertex_stride, m.index_bytes);
      upscale_scene_->MeshMade(m.mesh, m.is_held ? m.held.vertices.data()
                                                 : packet->bytes.data() + m.vertices_at,
                               m.vertex_split ? m.vertex_split : m.vertex_bytes, m.vertex_stride);
      upscale_scene_->shadows().MeshMade(
          m.mesh, m.is_held ? m.held.vertices.data() : packet->bytes.data() + m.vertices_at,
          m.vertex_split ? m.vertex_split : m.vertex_bytes, m.vertex_stride,
          m.is_held ? m.held.indices.data() : packet->bytes.data() + m.indices_at,
          m.is_held && !m.held.index_32bit ? m.index_bytes * 2 : m.index_bytes,
          !m.is_held || m.held.index_32bit);
    }
#endif
    Mesh mesh;
    mesh.stride = m.vertex_stride;
    mesh.vertex_split = m.vertex_split;
    mesh.vertices = make_buffer(m.vertex_bytes, gpu::kBufferVertex, m.contents);
    // 16-bit where its vertex numbers fit (FitsSixteenBits): half the bytes.
    mesh.index_32bit = m.is_held ? m.held.index_32bit
                                 : !FitsSixteenBits(m, packet->bytes.data() + m.indices_at);
    const uint32_t index_bytes = m.is_held || mesh.index_32bit ? m.index_bytes : m.index_bytes / 2;
    // (A 16-bit buffer rounded up to whole words, as 32-bit ones are.)
    mesh.indices = make_buffer((index_bytes + 3) & ~3u, gpu::kBufferIndex, m.contents);
    // --log_memory_use: freed where the mesh is dropped (below).
    if (mesh.vertices) {
      gpu_memory::Allocated(gpu_memory::Kind::kMeshVertices, backend_.MemorySize(mesh.vertices));
    }
    if (mesh.indices) {
      gpu_memory::Allocated(gpu_memory::Kind::kMeshIndices, backend_.MemorySize(mesh.indices));
    }
    if (m.contents) {
      // Never updated; nothing to send for what the backend has already.
      const uint8_t* const bytes = packet->bytes.data();
      if (mesh.vertices && !backend_.HasContents(mesh.vertices)) {
        pieces.push_back({mesh.vertices, 0, m.vertex_bytes,
                          m.is_held ? m.held.vertices.data() : bytes + m.vertices_at});
      }
      if (mesh.indices && !backend_.HasContents(mesh.indices)) {
        pieces.push_back({mesh.indices, 0, index_bytes,
                          m.is_held ? m.held.indices.data() : bytes + m.indices_at,
                          !m.is_held && !mesh.index_32bit});
      }
      meshes_[m.mesh] = mesh;
      continue;
    }
    const uint8_t* bytes = packet->bytes.data();
    if (mesh.vertices) {
      made[uint64_t(m.mesh) << 1] = pieces.size();
      pieces.push_back({mesh.vertices, 0, m.vertex_bytes, bytes + m.vertices_at});
    }
    if (mesh.indices) {
      made[uint64_t(m.mesh) << 1 | 1] = pieces.size();
      pieces.push_back(
          {mesh.indices, 0, index_bytes, bytes + m.indices_at, !mesh.index_32bit});
    }
    meshes_[m.mesh] = mesh;
  }
  // Frame meshes (draws::FrameMesh): this packet's only, packed together:
  // into this frame's slot of the kept ring (--scene_frame_mesh_ring,
  // EnsureFrameMeshRing), else into a buffer of the packet's own, destroyed
  // with the staging buffers after the frames that draw them.
  if (frame_mesh_buffer_) {
    // The last packet's own buffer, destroyed with the staging buffers:
    // counted until now.
    gpu_memory::Freed(gpu_memory::Kind::kFrameMeshes, backend_.MemorySize(frame_mesh_buffer_));
    frame_mesh_buffer_ = nullptr;
  }
  frame_meshes_.clear();
  if (!packet->frame_meshes.empty()) {
    uint64_t total = 0;
    for (const draws::MeshData& m : packet->frame_meshes) {
      total += ((uint64_t(m.vertex_bytes) + 15) & ~uint64_t(15)) +
               ((uint64_t(m.index_bytes) + 15) & ~uint64_t(15));
    }
    frame_mesh_counts_.meshes += packet->frame_meshes.size();
    frame_mesh_counts_.bytes += total;
    gpu::Buffer* buffer = nullptr;
    uint8_t* to = nullptr;  // where the bytes from `base` on are written
    uint64_t base = 0;
    std::vector<uint8_t> own;  // the packet's own buffer's bytes (a piece)
    const bool ring = ITC_FLAG(scene_frame_mesh_ring) && EnsureFrameMeshRing(total);
    if (ring) {
      buffer = frame_mesh_ring_;
      base = (frame_ % kStagingFrames) * frame_mesh_slot_bytes_;
      to = backend_.Mapped(frame_mesh_ring_staging_) + base;
    } else if (total <= UINT32_MAX) {
      buffer = make_buffer(uint32_t(total), gpu::kBufferVertex | gpu::kBufferIndex);
      if (buffer) {
        own.resize(total);
        to = own.data();
      }
    }
    if (buffer) {
      const uint8_t* bytes = packet->bytes.data();
      uint64_t at = 0;
      for (const draws::MeshData& m : packet->frame_meshes) {
        Mesh mesh;
        mesh.stride = m.vertex_stride;
        mesh.vertices = buffer;
        mesh.vertex_offset = base + at;
        std::memcpy(to + at, bytes + m.vertices_at, m.vertex_bytes);
        at += (uint64_t(m.vertex_bytes) + 15) & ~uint64_t(15);
        if (m.index_bytes) {
          mesh.indices = buffer;
          mesh.index_offset = base + at;
          std::memcpy(to + at, bytes + m.indices_at, m.index_bytes);
          at += (uint64_t(m.index_bytes) + 15) & ~uint64_t(15);
        }
        frame_meshes_[m.mesh] = mesh;
      }
      if (ring) {
        // From the staging ring's same slot, before the frame's commands.
        backend_.UploadBuffer(frame_mesh_ring_staging_, frame_mesh_ring_, {base, base, total});
      } else {
        gpu_memory::Allocated(gpu_memory::Kind::kFrameMeshes, backend_.MemorySize(buffer));
        frame_mesh_buffer_ = buffer;
        Piece piece{buffer, 0, own.size(), own.data()};
        piece.own = std::move(own);  // (its bytes stay where they are)
        pieces.push_back(std::move(piece));
        staging_.push_back({buffer, frame_});
      }
    }
  }
  if (ITC_FLAG(scene_check_mesh_updates)) [[unlikely]] {
    CheckMeshUpdates(*packet);
  }
  // An update as it goes to the GPU buffer: a 16-bit mesh's index updates
  // narrowed (their offsets and sizes halved, their bytes in `narrowed`).
  struct Update {
    uint64_t offset;
    uint64_t size;
    const uint8_t* bytes;
  };
  std::vector<std::vector<uint8_t>> narrowed;  // moving keeps each one's bytes in place
  std::unordered_map<gpu::Buffer*, std::vector<Update>> updates;
  for (const draws::MeshUpdate& u : packet->mesh_updates) {
#if defined(ITC_ENHANCED_RENDERING)
    if (rt_scene_ && u.indices) {
      rt_scene_->MeshChanged(u.mesh);
      rt_scene_->IndicesChanged(u.mesh, u.offset, packet->bytes.data() + u.bytes_at, u.size);
    }
    if (upscale_scene_ && u.indices) {
      upscale_scene_->shadows().IndicesChanged(u.mesh, u.offset, packet->bytes.data() + u.bytes_at,
                                               u.size);
    }
#endif
    Update up{u.offset, u.size, packet->bytes.data() + u.bytes_at};
    auto it = meshes_.find(u.mesh);
    if (u.indices && it != meshes_.end() && !it->second.index_32bit) {
      if (u.offset % 4 != 0 || u.size % 4 != 0) {
        ITC_LOG_ERROR("native renderer: scene mesh {}'s index update ({} bytes at {}) isn't "
                      "whole indices",
                      u.mesh, u.size, u.offset);
        continue;
      }
      std::vector<uint8_t>& to = narrowed.emplace_back(u.size / 2);
      if (!NarrowIndices(up.bytes, u.size, to.data())) {
        static int logged = 0;
        if (logged++ < 10) {
          ITC_LOG_ERROR("native renderer: scene mesh {}'s index update ({} bytes at {}) has an "
                        "index past 16 bits",
                        u.mesh, u.size, u.offset);
        }
      }
      up = {u.offset / 2, u.size / 2, to.data()};
    }
    if (auto m = made.find(uint64_t(u.mesh) << 1 | uint64_t(u.indices)); m != made.end()) {
      Piece& to = pieces[m->second];
      if (up.offset + up.size <= to.size) {
        to.patches.push_back({up.offset, up.size, up.bytes});
      }
      continue;
    }
    gpu::Buffer* buffer = it == meshes_.end()
                              ? nullptr
                              : (u.indices ? it->second.indices : it->second.vertices);
    if (!buffer || up.offset + up.size > backend_.MemorySize(buffer)) {
      ITC_LOG_ERROR("native renderer: scene mesh {}'s update ({} bytes at {}) has no buffer",
                    u.mesh, u.size, u.offset);
      continue;
    }
    updates[buffer].push_back(up);
  }
  for (auto& [buffer, list] : updates) {
    // Runs of overlapping or touching updates, by where they start; each run
    // one piece, its updates applied in the packet's order.
    std::vector<const Update*> by_start;
    by_start.reserve(list.size());
    for (const Update& u : list) {
      by_start.push_back(&u);
    }
    std::stable_sort(by_start.begin(), by_start.end(),
                     [](const Update* a, const Update* b) { return a->offset < b->offset; });
    for (size_t i = 0; i < by_start.size();) {
      uint64_t start = by_start[i]->offset, end = start + by_start[i]->size;
      size_t j = i + 1;
      while (j < by_start.size() && by_start[j]->offset <= end) {
        end = std::max<uint64_t>(end, by_start[j]->offset + by_start[j]->size);
        j++;
      }
      Piece piece{buffer, start, end - start, nullptr};
      piece.own.resize(end - start);
      piece.source = piece.own.data();
      for (const Update& u : list) {  // the packet's order
        if (u.offset >= start && u.offset + u.size <= end) {
          std::memcpy(piece.own.data() + (u.offset - start), u.bytes, u.size);
        }
      }
      pieces.push_back(std::move(piece));
      i = j;
    }
  }
  if (!pieces.empty()) {
    uint64_t total = 0;
    for (const Piece& p : pieces) {
      total += (p.size + 15) & ~uint64_t(15);
    }
    gpu::Buffer* staging = backend_.CreateBuffer({total, gpu::kBufferCopySource, true});
    frame_mesh_counts_.buffers_made++;
    if (staging) {
      uint8_t* to = backend_.Mapped(staging);
      uint64_t at = 0;
      for (const Piece& p : pieces) {
        if (p.narrow) {
          NarrowIndices(p.source, uint32_t(p.size * 2), to + at);
        } else {
          std::memcpy(to + at, p.source, p.size);
        }
        for (const Piece::Patch& patch : p.patches) {
          std::memcpy(to + at + patch.offset, patch.bytes, patch.size);
        }
        backend_.UploadBuffer(staging, p.buffer, {at, p.offset, p.size});
        g_frame_costs.mesh_pieces++;
        g_frame_costs.mesh_bytes += p.size;
        at += (p.size + 15) & ~uint64_t(15);
      }
      staging_.push_back({staging, frame_});
    } else {
      ITC_LOG_ERROR("native renderer: the scene's staging buffer ({} bytes) wasn't made", total);
    }
  }
  // Meshes dropped: their buffers destroyed with the staging buffers, after
  // the frames that may still draw them.
  for (uint32_t mesh : packet->destroyed_meshes) {
    auto it = meshes_.find(mesh);
    if (it == meshes_.end()) {
      continue;
    }
    if (it->second.vertices) {
      gpu_memory::Freed(gpu_memory::Kind::kMeshVertices,
                        backend_.MemorySize(it->second.vertices));
    }
    if (it->second.indices) {
      gpu_memory::Freed(gpu_memory::Kind::kMeshIndices, backend_.MemorySize(it->second.indices));
    }
    for (gpu::Buffer* buffer : {it->second.vertices, it->second.indices}) {
      if (buffer) {
        staging_.push_back({buffer, frame_});
      }
    }
    meshes_.erase(it);
#if defined(ITC_ENHANCED_RENDERING)
    if (rt_checks_) {
      rt_checks_->DropMesh(mesh);
    }
    if (rt_scene_) {
      rt_scene_->MeshDropped(mesh);
    }
    if (upscale_scene_) {
      upscale_scene_->beams().MeshDropped(mesh);
      upscale_scene_->shadows().MeshDropped(mesh);
      upscale_scene_->MeshDropped(mesh);
    }
#endif
  }
#if defined(ITC_ENHANCED_RENDERING)
  if (rt_scene_) {
    rt_scene_->Build(*packet, [this](uint32_t id) {
      RtScene::MeshBuffers b;
      if (auto it = meshes_.find(id); it != meshes_.end() && it->second.stride) {
        const Mesh& m = it->second;
        b = {m.vertices, m.indices, m.stride,
             uint32_t((m.vertex_split ? m.vertex_split : backend_.MemorySize(m.vertices)) /
                      m.stride),
             m.vertex_split, m.index_32bit};
      }
      return b;
    },
    [this](const draws::Texture& texture, uint32_t stage) {
      gpu::TraceTexture to;
      if (!textures_ || !layer_arrays_) {
        return to;
      }
      // As MakeTextureSet has a course's or car's own.
      to.view = ResolveView(texture, stage, stage, gpu::ImageType::k2DArray);
      if (to.view) {
        to.sampler = ResolveSampler(texture, stage, true);
      }
      return to;
    });
  }
  if (upscale_scene_) {
    upscale_scene_->Build(*packet, [this](const draws::Draw& d) {
      gpu::Backend::UpscalePart part;
      const Mesh* mesh = FindMesh(d.mesh);
      const Mesh* index_mesh = d.index_mesh ? FindMesh(d.index_mesh) : mesh;
      if (mesh && index_mesh && mesh->stride) {
        part.vertices = mesh->vertices;
        part.vertex_offset = mesh->vertex_offset;
        part.stride = mesh->stride;
        part.indices = index_mesh->indices;
        part.index_offset = index_mesh->index_offset;
        part.index_32bit = index_mesh->index_32bit;
      }
      return part;
    });
  }
#endif
}

const SceneDraws::Program* SceneDraws::GetProgram(const draws::Draw& draw) {
  Program* p = nullptr;
  if (draw.program == draws::Program::kTest) {
    p = &test_program_;
    if (!test_program_made_) {
      test_program_made_ = true;
      gpu::ShaderDesc vs;
      vs.stage = gpu::ShaderStage::kVertex;
      vs.spirv = k_scene_test_vert;
      vs.spirv_words = std::size(k_scene_test_vert);
#if defined(_WIN32)
      vs.hlsl = scene_programs::ShaderModel3() ? d3d9::k_sm3_scene_test_vert : k_hlsl_scene_test_vert;
#else
      vs.hlsl = k_hlsl_scene_test_vert;
#endif
      vs.bindings = {{0, 16, false}};
      vs.attributes = {{0, 0, gpu::Format::kR32G32B32A32Float, 0}};
      gpu::ShaderDesc ps;
      ps.stage = gpu::ShaderStage::kPixel;
      ps.spirv = k_scene_test_frag;
      ps.spirv_words = std::size(k_scene_test_frag);
#if defined(_WIN32)
      ps.hlsl = scene_programs::ShaderModel3() ? d3d9::k_sm3_scene_test_frag : k_hlsl_scene_test_frag;
#else
      ps.hlsl = k_hlsl_scene_test_frag;
#endif
      p->vertex = backend_.CreateShader(vs);
      p->pixel = backend_.CreateShader(ps);
      p->textures = ps.textures;
      p->samplers = ps.samplers;
      for (uint32_t i = 0; i < draws::kMaxTextures; i++) {
        p->stages[i] = uint8_t(i);
      }
      if (!p->vertex || !p->pixel) {
        ITC_LOG_ERROR("native renderer: the scene test program wasn't made");
      }
    }
  } else if (draw.program == draws::Program::kCourse) {
    // The course's programs by kind and variant (draws/course.h), made the
    // first time a draw needs one.
    const uint32_t key = uint32_t(draw.course.kind) << 16 | draw.course.variant;
    auto [it, made] = course_programs_.try_emplace(key);
    p = &it->second;
    if (made) {
      gpu::ShaderDesc vs, ps;
      if (scene_programs::Describe(draw.course, vs, ps)) {
        p->vertex = backend_.CreateShader(vs);
        p->pixel = backend_.CreateShader(ps);
        p->textures = ps.textures;
        p->samplers = ps.samplers;
        // scene_programs::Describe's two bindings (one without merging).
        p->split_vertices = vs.bindings.size() > 1;
        const draws::course::TextureStages t = draws::course::TexturesOf(draw.course);
        for (uint32_t i = 0; i < draws::kMaxTextures; i++) {
          p->stages[i] = i < t.count ? t.stages[i] : uint8_t(i);
        }
      }
      if (!p->vertex || !p->pixel) {
        ITC_LOG_ERROR("native renderer: the course program {} variant {:03X} wasn't made",
                      draws::course::KindName(draw.course.kind), draw.course.variant);
      } else {
        ITC_LOG_INFO("native renderer: course program made: {} variant {:03X}: {}",
                     draws::course::KindName(draw.course.kind), draw.course.variant,
                     scene_programs::Name(draw.course));
      }
    }
  } else if (draw.program != draws::Program::kCount) {
    // Step 4's families (native/scene/<system>.cpp), made the first time a
    // draw needs one.
    const uint64_t key = uint64_t(draw.program) << 32 | draw.variant;
    auto [it, made] = family_programs_.try_emplace(key);
    p = &it->second;
    if (made) {
      scene_programs::FamilyProgram f;
      if (scene_programs::DescribeFamily(draw.program, draw.variant, f)) {
        p->vertex = backend_.CreateShader(f.vertex);
        p->pixel = backend_.CreateShader(f.pixel);
        p->textures = f.pixel.textures;
        p->samplers = f.pixel.samplers;
        std::copy(std::begin(f.stages), std::end(f.stages), std::begin(p->stages));
        p->texture_scales_block = f.texture_scales_block;
      }
      if (!p->vertex || !p->pixel) {
        ITC_LOG_ERROR("native renderer: our program {} of family {} wasn't made", draw.variant,
                      uint32_t(draw.program));
      } else {
        ITC_LOG_INFO("native renderer: our program made: family {} program {}: {}",
                     uint32_t(draw.program), draw.variant, f.name ? f.name : "");
      }
    }
  }
  return p && p->vertex && p->pixel ? p : nullptr;
}

const SceneDraws::Mesh* SceneDraws::FindMesh(uint32_t mesh) const {
  if (auto it = meshes_.find(mesh); it != meshes_.end()) {
    return &it->second;
  }
  if (auto it = frame_meshes_.find(mesh); it != frame_meshes_.end()) {
    return &it->second;
  }
  return nullptr;
}

uint32_t SceneDraws::ClassObject(uint32_t id) {
  if (id == 0) {
    return 0;
  }
  if (classes_.size() < id) {
    classes_.resize(id);
  }
  ClassObjects& c = classes_[id - 1];
  if (c.checked != frame_) {
    c.checked = frame_;
    if (TextureLayers_Class(id, c.generation, c.objects)) {
      c.first = 0;
      for (uint32_t object : c.objects) {
        if (object) {
          c.first = object;
          break;
        }
      }
    }
  }
  return c.first;
}

gpu::View* SceneDraws::ResolveView(const draws::Texture& texture, uint32_t binding,
                                   uint32_t stage, gpu::ImageType type) {
  switch (texture.kind) {
    case draws::TextureKind::kLayerClass: {
      // The class's array, its layers made up to date (outside a pass: the
      // open one is ended before the first copy). Its samplers read the
      // level range of the class's first object.
      const uint32_t object = ClassObject(texture.value);
      if (!object) {
        return nullptr;
      }
      render::TextureFetchWords(stage, object, fetch_[binding]);
      return layer_arrays_->View(texture.value, stage, end_pass_);
    }
    case draws::TextureKind::kGameTexture:
      // The object's fetch words as SetTexture would give a stage, looked up
      // as the replay's binds are (a resolve destination's address gives
      // its image).
      if (!texture.value) {
        return nullptr;
      }
      render::TextureFetchWords(stage, texture.value, fetch_[binding]);
      return textures_->GetView(fetch_[binding], type, stage);
    default:
      return nullptr;
  }
}

gpu::Sampler* SceneDraws::ResolveSampler(const draws::Texture& texture, uint32_t binding,
                                         bool world) {
  // fetch_[binding] was set by ResolveView for the binding's texture (its
  // level range; a cube clamps to the edge).
  render::SamplerState& state = sampler_states_[binding];
  state = SamplerFrom(texture, world);
  return textures_->GetSampler(state, fetch_[binding]);
}

ITC_FLAG_BOOL(log_samplers, false, "ITC",
              "A diagnostic: log each distinct texture sampler our draws use once (the system "
              "and its program, the game's filter states and what they resolve to, the "
              "texture's size and mip levels)");

void SceneDraws::LogSampler(const draws::Draw& draw, uint32_t binding) {
  static constexpr const char* kSystems[] = {"test", "course", "cars", "shadows",
                                             "sprites", "ui", "post"};
  static constexpr const char* kCourseKinds[] = {"vertex_color", "vertex_color_world",
                                                 "lit_projected", "lit_projected_bump",
                                                 "fog", "none"};
  static constexpr const char* kAddress[] = {"wrap", "mirror", "clamp", "border",
                                             "mirror_once"};
  const draws::Texture& t = draw.textures[binding];
  const uint32_t system = uint32_t(draw.program);
  std::string program;
  if (draw.program == draws::Program::kCourse) {
    const uint32_t kind = uint32_t(draw.course.kind);
    program = std::format("{} variant {:X}", kind < 6 ? kCourseKinds[kind] : "?",
                          draw.course.variant);
  } else {
    program = std::format("variant {:X}", draw.variant);
  }
  gpu::SamplerDesc desc;
  uint32_t width = 0, height = 0, min_level = 0, max_level = 0;
  bool cube = false;
  const bool had = textures_->DescribeSampler(sampler_states_[binding], fetch_[binding], desc,
                                              width, height, min_level, max_level, cube);
  std::string key = std::format("{} {} {} {} {} {} {} {} {} {} {:08X} {}x{} {}-{} {}", system,
                                program, binding, uint32_t(t.kind), t.min_filter, t.mag_filter,
                                t.mip_filter, t.address_u, t.address_v, t.max_anisotropy,
                                t.lod_bias, width, height, min_level, max_level, cube);
  if (samplers_logged_.empty()) {
    // The game's anisotropy table (MaxAnisotropy's index to the filter's
    // level, 1 << (value - 1) times; 0 off), once.
    std::string table;
    for (uint32_t i = 0; i < 8; i++) {
      table += std::format(" {}", render::sampler_constants::AnisotropyFilter(i));
    }
    ITC_LOG_INFO("sampler: the game's anisotropy table:{}", table);
  }
  if (!samplers_logged_.insert(std::move(key)).second) {
    return;
  }
  const render::SamplerState& m = sampler_states_[binding];
  const char* mips = m.base_level_only || desc.max_lod <= desc.min_lod
                         ? "base level only"
                         : (desc.mip_mode == gpu::MipMode::kLinear ? "linear mips"
                                                                   : "nearest mips");
  auto filter = [](gpu::Filter f) { return f == gpu::Filter::kLinear ? "linear" : "point"; };
  auto address = [](gpu::AddressMode a) {
    return uint32_t(a) < 5 ? kAddress[uint32_t(a)] : "?";
  };
  ITC_LOG_INFO(
      "sampler: {} {} binding {} ({} {:08X}): game min {} mag {} mip {} aniso index {} bias "
      "{:.3f} -> min {} mag {} {}, anisotropy {}, address {}/{}; texture {}x{}{} levels {}-{} "
      "({} level{}){}",
      system < std::size(kSystems) ? kSystems[system] : "?", program, binding,
      t.kind == draws::TextureKind::kLayerClass   ? "class"
      : t.kind == draws::TextureKind::kGameTexture ? "texture"
                                                   : "none",
      t.value, t.min_filter, t.mag_filter, t.mip_filter, t.max_anisotropy, desc.mip_lod_bias,
      filter(desc.min_filter), filter(desc.mag_filter), mips,
      desc.max_anisotropy >= 1.0f ? std::format("{:g}x", desc.max_anisotropy) : "off",
      address(desc.address[0]), address(desc.address[1]), width, height, cube ? " cube" : "",
      min_level, max_level, max_level - min_level + 1, max_level > min_level ? "s" : "",
      had ? "" : " (no layout)");
}

bool SceneDraws::MakeTextureSet(const Program& program, const draws::Draw& draw,
                                gpu::TextureSet*& set) {
  set = nullptr;
  const size_t texture_count = program.textures.size();
  const size_t sampler_count = program.samplers;
  if (!texture_count && !sampler_count) {
    return true;
  }
  if (!textures_ || !layer_arrays_ || texture_count > draws::kMaxTextures ||
      sampler_count > draws::kMaxTextures) {
    return false;
  }
  // The bindings in the program's order: texture i is draw.textures[i], and
  // sampler i samples it with its states.
  views_.resize(texture_count);
  samplers_.resize(sampler_count);
  for (uint32_t i = 0; i < texture_count; i++) {
    const uint64_t mismatched_before = textures_ ? textures_->mismatched_total() : 0;
    views_[i] = ResolveView(draw.textures[i], i, program.stages[i], program.textures[i]);
    if (!views_[i] && zeros_ && textures_ && textures_->mismatched_total() != mismatched_before) {
      // Another dimension than the binding's (the car trim's cube given the
      // mirrors' 2D reflection): transparent black, as the replay binds.
      const gpu::ImageType type = program.textures[i];
      views_[i] = zeros_[type == gpu::ImageType::k3D     ? 1
                         : type == gpu::ImageType::kCube ? 2
                                                         : 0];
    }
    if (!views_[i] && placeholders_ && draw.textures[i].kind != draws::TextureKind::kNone &&
        draw.textures[i].kind != draws::TextureKind::kLayerClass) {
      // A game texture that can't be had: the replay's placeholder
      // (white), as its own draws bind.
      const gpu::ImageType type = program.textures[i];
      static uint32_t placeholders_logged[32] = {};  // by program family
      if (placeholders_logged[uint32_t(draw.program) & 31]++ < 20) {
        ITC_LOG_INFO("native renderer: our draw's texture {} (program {:03X} variant {:X}, stage "
                     "{}, kind {}, value {:08X}) not had: the placeholder (binding type {}, fetch "
                     "words {:08X} {:08X} {:08X} {:08X} {:08X} {:08X})",
                     i, uint32_t(draw.program), uint32_t(draw.variant), program.stages[i],
                     uint32_t(draw.textures[i].kind), draw.textures[i].value, uint32_t(type),
                     fetch_[i][0], fetch_[i][1], fetch_[i][2], fetch_[i][3], fetch_[i][4],
                     fetch_[i][5]);
      }
      views_[i] = placeholders_[type == gpu::ImageType::k3D     ? 1
                                : type == gpu::ImageType::kCube ? 2
                                                                : 0];
    }
    if (!views_[i]) {
      if (texture_skips_logged_++ < 5) {
        ITC_LOG_WARN("native renderer: our draw's texture {} (kind {}, {:08X}) wasn't had",
                     i, uint32_t(draw.textures[i].kind), draw.textures[i].value);
      }
      return false;
    }
  }
  for (uint32_t i = 0; i < sampler_count; i++) {
    if (i >= texture_count) {
      // A sampler with no texture of its own: its fetch words unset.
      std::fill(std::begin(fetch_[i]), std::end(fetch_[i]), 0u);
    }
    samplers_[i] = ResolveSampler(
        draw.textures[i], i,
        draw.program == draws::Program::kCourse || draw.program == draws::Program::kCars);
    if (!samplers_[i]) {
      return false;
    }
    if (ITC_FLAG(log_samplers)) [[unlikely]] {
      LogSampler(draw, i);
    }
  }
  // The previous draw's set again when it binds the same (sets last their
  // frame).
  LastSet& last = last_set_;
  if (last.set && last.frame == frame_ && last.shader == program.pixel && last.views == views_ &&
      last.samplers == samplers_) {
    set = last.set;
    return true;
  }
  set = backend_.MakeTextureSet(program.pixel, gpu::ShaderStage::kPixel, views_.data(),
                                uint32_t(texture_count), samplers_.data(),
                                uint32_t(sampler_count));
  if (!set) {
    return false;
  }
  last.shader = program.pixel;
  last.frame = frame_;
  last.views = views_;
  last.samplers = samplers_;
  last.set = set;
  return true;
}

gpu::Block* SceneDraws::ScaleBlock(const Program& program) {
  // Each pixel texture's reader scale (fetch_ holds the bindings' words from
  // MakeTextureSet), a block a set of scales, made once.
  std::array<uint32_t, 12> bits = {};
  for (size_t i = 0; i < program.textures.size() && i < bits.size(); i++) {
    bits[i] = std::bit_cast<uint32_t>(textures_->ReaderScale(fetch_[i]));
  }
  auto [it, made] = scale_block_cache_.try_emplace(bits, nullptr);
  if (made) {
    it->second = backend_.CreateBlock(sizeof(bits), bits.data(), false);
  }
  return it->second;
}

void SceneDraws::PrepareList(uint32_t list) {
  if (!packet_ || list >= packet_->lists.size()) {
    return;
  }
  ScopedCost resolve_cost(g_frame_costs.resolve_ns);
  const std::vector<draws::Draw>& list_draws = packet_->lists[list].draws;
  prepared_list_ = list;
  prepared_frame_ = frame_;
  sets_.assign(list_draws.size(), nullptr);
  resolved_.assign(list_draws.size(), false);
  scale_blocks_.assign(list_draws.size(), nullptr);
  for (size_t i = 0; i < list_draws.size(); i++) {
    const Program* program = GetProgram(list_draws[i]);
    if (program && DepthOnly(list_draws[i])) {
      resolved_[i] = true;  // no pixel shader: no textures
    } else if (program) {
      resolved_[i] = MakeTextureSet(*program, list_draws[i], sets_[i]);
      if (resolved_[i] && program->texture_scales_block >= 0) {
        scale_blocks_[i] = ScaleBlock(*program);
      }
    }
  }
}

bool SceneDraws::Wants(uint32_t list, const PassInfo& pass) const {
  if (!packet_ || list >= packet_->lists.size() || drawn_[list]) {
    return false;
  }
  switch (packet_->lists[list].target) {
    case draws::Target::kMainView: return pass.main_view;
    default: return true;
  }
}

#if defined(ITC_ENHANCED_RENDERING)
// --rt_depth_first: the depth of the course's draws that light it with rays and have no holes, so
// that what's nearer is known before any pixel traces. The same vertex shader, state and
// depth bias as the draws after it, whose pixels then pass at the same depth.
bool SceneDraws::WantsCourseDepth(uint32_t list, const PassInfo& pass) {
  if (!ITC_FLAG(rt_depth_first) || !rt_scene_ || !pass.main_view || !pass.depth ||
      depth_first_frame_ == frame_) {
    return false;
  }
  for (const draws::Draw& d : Draws(list)) {
    const Program* program = d.program == draws::Program::kCourse ? GetProgram(d) : nullptr;
    gpu::Shader *vertex = nullptr, *pixel = nullptr;
    if (program && rt_scene_->RayCourse(d, program->textures, program->samplers, vertex, pixel)) {
      depth_first_frame_ = frame_;
      return true;
    }
  }
  return false;
}

void SceneDraws::DrawCourseDepth(const std::vector<LaterList>& lists, const PassInfo& pass) {
  constexpr uint8_t kLessOrEqual = 3, kGreaterOrEqual = 6;
  uint32_t drawn = 0, holes = 0, blended = 0, other = 0;
  for (const LaterList& later : lists) for (const draws::Draw& d : Draws(later.list)) {
    const Program* program = d.program == draws::Program::kCourse ? GetProgram(d) : nullptr;
    const Mesh* mesh = program ? FindMesh(d.mesh) : nullptr;
    const Mesh* index_mesh = d.index_mesh ? FindMesh(d.index_mesh) : mesh;
    if (!mesh || !mesh->vertices || !d.index_count || !index_mesh || !index_mesh->indices ||
        program->split_vertices != (mesh->vertex_split != 0) || rt_scene_->LeftOut(d)) {
      continue;
    }
    gpu::PipelineDesc desc{};
    std::memset(&desc, 0, sizeof(desc));  // compared and hashed as bytes
    gpu::Shader* pixel = nullptr;
    bool opaque = false;
    if (!rt_scene_->RayCourse(d, program->textures, program->samplers, desc.vertex, pixel, &opaque)) {
      continue;
    }
    if (!opaque || d.state.blend || !d.state.z_enable || !d.state.z_write || d.scissor.width ||
        (d.state.z_func != kLessOrEqual && d.state.z_func != kGreaterOrEqual)) {
      (d.state.blend ? blended : !opaque ? holes : other)++;
      continue;
    }
    desc.topology = d.topology;
    desc.cull_mode = d.state.cull;
    desc.front_clockwise = d.state.front_clockwise;
    desc.z_enable = desc.z_write = true;
    desc.z_func = d.state.z_func;
    desc.src_color = desc.src_alpha = uint32_t(gpu::BlendFactor::kOne);
    desc.dst_color = desc.dst_alpha = uint32_t(gpu::BlendFactor::kZero);
    desc.color_op = desc.alpha_op = uint32_t(gpu::BlendOp::kAdd);
    desc.color_format = uint32_t(pass.color_format);
    desc.depth = true;
    desc.samples = pass.samples;
    gpu::Pipeline* pipeline = backend_.GetPipeline(desc);
    if (!pipeline) {
      continue;
    }
    gpu::Block* blocks[4] = {};
    for (int b = 0; b < 4; b++) {
      const auto it = d.blocks[b] ? blocks_.find(d.blocks[b]) : blocks_.end();
      blocks[b] = it != blocks_.end() ? it->second : nullptr;
    }
    float constant = later.bias_constant * pass.bias_constant_scale,
          slope = later.bias_slope * pass.bias_slope_scale;
    if (d.depth_bias.set) {
      constant = d.depth_bias.constant * pass.bias_constant_scale;
      slope = d.depth_bias.slope * pass.bias_slope_scale;
    } else if (d.state.own_depth_bias) {
      constant = d.state.depth_bias_constant * pass.bias_constant_scale;
      slope = d.state.depth_bias_slope * (pass.bias_slope_scale / 16.0f);
    }
    backend_.SetDepthBias(constant, slope);
    backend_.BindPipeline(pipeline);
    backend_.BindBlocks(pipeline, nullptr, nullptr, blocks);
    const uint64_t offsets[2] = {mesh->vertex_offset, mesh->vertex_offset + mesh->vertex_split};
    backend_.BindVertexBuffers(mesh->vertices, mesh->vertex_split ? 2 : 1, offsets);
    backend_.BindIndexBuffer(index_mesh->indices, index_mesh->index_offset, index_mesh->index_32bit);
    backend_.DrawIndexed(d.index_count, d.instance_count, d.first_index, d.base_vertex, d.first_instance);
    drawn++;
  }
  static uint32_t frames = 0;
  if (frames++ % 60 == 0) {
    ITC_LOG_INFO("rt depth first: {} course draws' depth; not {} with holes, {} blended and {} others",
                 drawn, holes, blended, other);
  }
}
#endif

#if defined(ITC_ENHANCED_RENDERING)
const float (*SceneDraws::EyesOf(const draws::Draw& d, const PassInfo& pass))[16] {
  switch (d.program) {
    case draws::Program::kPost: return nullptr;  // over the whole picture, both eyes' halves
    case draws::Program::kUi: return d.whole_screen ? nullptr : pass.panel_eyes;
    default: return pass.world_eyes ? pass.world_eyes : pass.panel_eyes;
  }
}

// The bound draw in each face's tile of the target.
void SceneDraws::DrawAround(const draws::Draw& d, const PassInfo& pass) {
  gpu::Viewport tile = pass.viewport;
  tile.width = pass.viewport.width / vr::kFacesAcross;
  tile.height = pass.viewport.height / vr::kFacesDown;
  for (int face = 0; face < vr::kFaces; face++) {
    tile.x = pass.viewport.x + tile.width * float(face % vr::kFacesAcross);
    tile.y = pass.viewport.y + tile.height * float(face / vr::kFacesAcross);
    backend_.SetViewport(tile);
    backend_.SetEye(pass.around[face]);
    if (d.index_count) {
      backend_.DrawIndexed(d.index_count, d.instance_count, d.first_index, d.base_vertex,
                           d.first_instance);
    } else {
      backend_.Draw(d.vertex_count, d.instance_count, uint32_t(d.base_vertex), d.first_instance);
    }
  }
  backend_.SetEye(nullptr);
  backend_.SetViewport(pass.viewport);
}

// The bound draw in each eye's half of the target.
void SceneDraws::DrawEyes(const draws::Draw& d, const PassInfo& pass, const float (*eyes)[16]) {
  if (d.hud && !pass.hud) {
    return;
  }
  const float half = pass.viewport.width / 2.0f;
  for (int eye = 0; eye < 2; eye++) {
    gpu::Viewport viewport = pass.viewport;
    viewport.x += half * float(eye);
    viewport.width = half;
    backend_.SetViewport(viewport);
    backend_.SetEye(eyes[eye]);
    if (d.scissor.width) {
      // The screen's rectangle where the panel has it: what holds its corners.
      float low[2] = {1.0f, 1.0f}, high[2] = {-1.0f, -1.0f};
      for (int corner = 0; corner < 4; corner++) {
        const float at[2] = {
            float(d.scissor.x + (corner & 1 ? d.scissor.width : 0)) / 640.0f - 1.0f,
            float(d.scissor.y + (corner & 2 ? d.scissor.height : 0)) / 360.0f - 1.0f};
        float clip[4];
        for (int r = 0; r < 4; r++) {
          clip[r] = eyes[eye][r] * at[0] + eyes[eye][4 + r] * at[1] + eyes[eye][12 + r];
        }
        for (int i = 0; i < 2; i++) {
          // (Behind the eye: as far as the picture goes.)
          low[i] = clip[3] > 0.01f ? std::min(low[i], std::max(clip[i] / clip[3], -1.0f)) : -1.0f;
          high[i] = clip[3] > 0.01f ? std::max(high[i], std::min(clip[i] / clip[3], 1.0f)) : 1.0f;
        }
      }
      const float x = viewport.x + (low[0] + 1.0f) / 2.0f * half,
                  y = viewport.y + (low[1] + 1.0f) / 2.0f * viewport.height;
      const int32_t left = std::clamp(int32_t(x), 0, int32_t(pass.width)),
                    top = std::clamp(int32_t(y), 0, int32_t(pass.height));
      const float across = std::max(high[0] - low[0], 0.0f) / 2.0f * half,
                  along = std::max(high[1] - low[1], 0.0f) / 2.0f * viewport.height;
      backend_.SetScissor({left, top, std::min(uint32_t(std::ceil(across)), pass.width - left),
                           std::min(uint32_t(std::ceil(along)), pass.height - top)});
    }
    if (d.index_count) {
      backend_.DrawIndexed(d.index_count, d.instance_count, d.first_index, d.base_vertex,
                           d.first_instance);
    } else {
      backend_.Draw(d.vertex_count, d.instance_count, uint32_t(d.base_vertex), d.first_instance);
    }
  }
  backend_.SetEye(nullptr);
  backend_.SetViewport(pass.viewport);
  if (d.scissor.width) {
    backend_.SetScissor({0, 0, pass.width, pass.height});
    scissor_ = {};
  }
}
#endif

namespace {

// Where the 16:9 screen a draw is in starts in a target of another shape (PassInfo::filled), in
// pixels: in its middle, or at the edges the draw goes to.
gpu::Rect PlacedCorner(const SceneDraws::PassInfo& pass, const draws::Draw& d) {
  const float even = pass.scale.Even();
  return {int32_t(std::lround((float(pass.width) - 1280.0f * even) * float(d.side_x + 1) / 2.0f)),
          int32_t(std::lround((float(pass.height) - 720.0f * even) * float(d.side_y + 1) / 2.0f))};
}

// The pass's viewport moved there, in its own shape.
gpu::Viewport PlacedViewport(const SceneDraws::PassInfo& pass, const draws::Draw& d) {
  const float even = pass.scale.Even();
  const gpu::Rect corner = PlacedCorner(pass, d);
  gpu::Viewport v = pass.whole;
  v.x = float(corner.x) + v.x / pass.scale.x * even;
  v.y = float(corner.y) + v.y / pass.scale.y * even;
  v.width = v.width / pass.scale.x * even;
  v.height = v.height / pass.scale.y * even;
  return v;
}

}  // namespace

void SceneDraws::DrawList(uint32_t list, const PassInfo& pass) {
  if (!Wants(list, pass)) {
    return;
  }
  drawn_[list] = true;
  if (prepared_list_ != list || prepared_frame_ != frame_) {
    // Not prepared before the pass: textures can't be had inside it (an
    // array's copies end it), so only draws binding none are drawn.
    resolved_.assign(packet_->lists[list].draws.size(), false);
    sets_.assign(resolved_.size(), nullptr);
    scale_blocks_.assign(resolved_.size(), nullptr);
    for (size_t i = 0; i < resolved_.size(); i++) {
      const draws::Draw& d = packet_->lists[list].draws[i];
      const Program* program = GetProgram(d);
      resolved_[i] =
          program && ((program->textures.empty() && !program->samplers) || DepthOnly(d));
    }
    prepared_list_ = list;
    prepared_frame_ = frame_;
  }
  scissor_ = {};  // Passes set the whole target's
  place_ = {};
  // Counted for the log: draws drawn, skipped for their textures, and the
  // textures bound.
  uint32_t drawn = 0, texture_skipped = 0, textures_bound = 0;
  // The depth bias set (Passes set the pass's before the list).
  float bias_constant = pass.bias_constant, bias_slope = pass.bias_slope;
  ScopedCost lists_cost(g_frame_costs.lists_ns);
  StepTimer timer;
  const std::vector<draws::Draw>& list_draws = packet_->lists[list].draws;
#if defined(ITC_ENHANCED_RENDERING)
  if (pass.main_view && depth_first_frame_ == frame_) {
    bias_constant = bias_slope = std::numeric_limits<float>::quiet_NaN();  // (set again)
  }
#endif
  for (size_t n = 0; n < list_draws.size(); n++) {
    const draws::Draw& d = list_draws[n];
    if (!resolved_[n]) {
      texture_skipped++;
      texture_skips_total_++;
      continue;
    }
    timer.Begin();
    const Program* program = GetProgram(d);
    const Mesh* mesh = FindMesh(d.mesh);
    const bool indexed = d.index_count != 0;
    // The indices' mesh: the draw's own, or one made for them alone
    // (draws::Draw::index_mesh).
    const Mesh* index_mesh = d.index_mesh ? FindMesh(d.index_mesh) : mesh;
    if (!program || !mesh || !mesh->vertices ||
        (indexed && (!index_mesh || !index_mesh->indices)) ||
        program->split_vertices != (mesh->vertex_split != 0)) {
      other_skips_total_++;
      if (skipped_logged_++ < 3) {
        ITC_LOG_WARN("native renderer: our draw skipped (program {}, mesh {} {}, vertex "
                     "regions {} and {})",
                     program != nullptr, d.mesh, mesh != nullptr,
                     program && program->split_vertices ? 2 : 1,
                     mesh && mesh->vertex_split ? 2 : 1);
      }
      continue;
    }
#if defined(ITC_ENHANCED_RENDERING)
    if (rt_scene_ && pass.main_view) {
      rt_scene_->MainView(pass.width, pass.height);
      rt_scene_->DrawLampShadows(d, pass.color_format, pass.depth, pass.samples, pass.width,
                                 pass.height);
      if (rt_scene_->LeftOut(d)) {
        continue;
      }
    }
#endif
    gpu::PipelineDesc desc{};
    std::memset(&desc, 0, sizeof(desc));  // compared and hashed as bytes
    const bool depth_only = DepthOnly(d);
    desc.vertex = program->vertex;
    desc.pixel = depth_only ? nullptr : program->pixel;  // a pipeline of its own
#if defined(ITC_ENHANCED_RENDERING)
    // Its reflection and the lamps traced, with a backend that traces rays.
    gpu::Shader* ray_pixel =
        rt_scene_ && pass.main_view && !depth_only
            ? rt_scene_->RayShader(d, program->textures, program->samplers)
            : nullptr;
    if (rt_scene_ && pass.main_view) {
      backend_.CountPixels(!depth_only && rt_scene_->RayCourse(d, program->textures, program->samplers,
                                                               desc.vertex, ray_pixel));
    }
    if (ray_pixel) {
      desc.pixel = ray_pixel;
    }
    gpu::Shader* around = upscale_scene_ && pass.around_kept && !depth_only
                              ? upscale_scene_->AroundShader(d, program->textures, program->samplers,
                                                             pass.main_view)
                              : nullptr;
    if (around) {
      desc.pixel = around;
    }
    if (upscale_scene_ && pass.main_view) {
      if (!depth_only && !around) {
        upscale_scene_->LightShaders(d, program->textures, program->samplers, desc.vertex, desc.pixel);
      }
      if (gpu::Shader* glow = upscale_scene_->GlowShader(d)) {
        desc.vertex = glow;
      }
    }
#endif
    desc.topology = d.topology;
    // The draw's state, as the game thread gives it (depth only in passes
    // with a depth target).
    desc.cull_mode = d.state.cull;
    desc.front_clockwise = d.state.front_clockwise;
    desc.z_enable = pass.depth && d.state.z_enable;
    desc.z_write = pass.depth && d.state.z_write;
    desc.z_func = pass.depth ? d.state.z_func : 0;
    desc.blend_enable = d.state.blend;
    if (d.state.blend) {
      desc.src_color = d.state.src_color;
      desc.dst_color = d.state.dst_color;
      desc.color_op = d.state.color_op;
      desc.src_alpha = d.state.src_alpha;
      desc.dst_alpha = d.state.dst_alpha;
      desc.alpha_op = d.state.alpha_op;
    } else {
      desc.src_color = uint32_t(gpu::BlendFactor::kOne);
      desc.dst_color = uint32_t(gpu::BlendFactor::kZero);
      desc.color_op = uint32_t(gpu::BlendOp::kAdd);
      desc.src_alpha = uint32_t(gpu::BlendFactor::kOne);
      desc.dst_alpha = uint32_t(gpu::BlendFactor::kZero);
      desc.alpha_op = uint32_t(gpu::BlendOp::kAdd);
    }
    desc.write_mask = d.state.write_mask & 0xF;
    desc.color_format = uint32_t(pass.color_format);
    desc.depth = pass.depth;
    desc.samples = pass.samples;
    timer.Step(FrameCosts::kFind);
    gpu::Pipeline* pipeline = backend_.GetPipeline(desc);
    if (!pipeline) {
      continue;
    }
    timer.Step(FrameCosts::kPipeline);
    gpu::Block* blocks[4] = {};
    for (int b = 0; b < 4; b++) {
      if (d.blocks[b]) {
        auto it = blocks_.find(d.blocks[b]);
        blocks[b] = it != blocks_.end() ? it->second : nullptr;
      }
    }
    if (program->texture_scales_block >= 0 && program->texture_scales_block < 4) {
      blocks[program->texture_scales_block] = scale_blocks_[n];
    }
    // The draw's scissor (the game's pixels, scaled as the viewport), else
    // the whole target as Passes set it.
    const bool centered = pass.filled && d.centered;
    const std::array<int8_t, 3> place{centered, centered ? d.side_x : int8_t(0),
                                      centered ? d.side_y : int8_t(0)};
    const bool moved = place != place_;
    if (moved) {
      place_ = place;
      backend_.SetViewport(centered ? PlacedViewport(pass, d) : pass.whole);
    }
    if (d.scissor != scissor_ || (moved && d.scissor.width)) {
      scissor_ = d.scissor;
      gpu::Rect r{0, 0, pass.width, pass.height};
      if (d.scissor.width) {
        const Scale scale = centered ? Scale{pass.scale.Even(), pass.scale.Even()} : pass.scale;
        const gpu::Rect from = centered ? PlacedCorner(pass, d) : gpu::Rect{};
        const uint32_t x = std::min(uint32_t(from.x + float(d.scissor.x) * scale.x), pass.width);
        const uint32_t y = std::min(uint32_t(from.y + float(d.scissor.y) * scale.y), pass.height);
        r = {int32_t(x), int32_t(y),
             std::min(uint32_t(std::ceil(float(d.scissor.width) * scale.x)), pass.width - x),
             std::min(uint32_t(std::ceil(float(d.scissor.height) * scale.y)), pass.height - y)};
      }
      backend_.SetScissor(r);
    }
    // The draw's own depth bias (draws::Draw::depth_bias: the game's units,
    // the slope a render state's; or RenderState::own_depth_bias: the slope
    // already in D3D's slope-scale units), else the pass's.
    if (pass.depth) {
      float constant = pass.bias_constant, slope = pass.bias_slope;
      if (d.depth_bias.set) {
        constant = d.depth_bias.constant * pass.bias_constant_scale;
        slope = d.depth_bias.slope * pass.bias_slope_scale;
      } else if (d.state.own_depth_bias) {
        constant = d.state.depth_bias_constant * pass.bias_constant_scale;
        slope = d.state.depth_bias_slope * (pass.bias_slope_scale / 16.0f);
      }
      if (constant != bias_constant || slope != bias_slope) {
        backend_.SetDepthBias(constant, slope);
        bias_constant = constant;
        bias_slope = slope;
      }
    }
    timer.Step(FrameCosts::kState);
    backend_.BindPipeline(pipeline);
#if defined(ITC_ENHANCED_RENDERING)
    if (ray_pixel) {
      rt_scene_->SetRayConstants(d);
    }
#endif
    backend_.BindBlocks(pipeline, nullptr, sets_[n], blocks);
    timer.Step(FrameCosts::kConstants);
    // Two regions (the course's meshes): bindings 0 and 1 from the same
    // buffer; the base vertex applies to both.
    const uint64_t offsets[2] = {mesh->vertex_offset, mesh->vertex_offset + mesh->vertex_split};
    backend_.BindVertexBuffers(mesh->vertices, mesh->vertex_split ? 2 : 1, offsets);
    if (indexed) {
      backend_.BindIndexBuffer(index_mesh->indices, index_mesh->index_offset,
                               index_mesh->index_32bit);
    }
    timer.Step(FrameCosts::kBuffers);
#if defined(ITC_ENHANCED_RENDERING)
    if (pass.around) {
      DrawAround(d, pass);
    } else if (const float(*eyes)[16] = EyesOf(d, pass)) {
      DrawEyes(d, pass, eyes);
    } else
#endif
    if (indexed) {
      backend_.DrawIndexed(d.index_count, d.instance_count, d.first_index, d.base_vertex,
                           d.first_instance);
    } else {
      backend_.Draw(d.vertex_count, d.instance_count, uint32_t(d.base_vertex), d.first_instance);
    }
    timer.Step(FrameCosts::kDraw);
    timer.End(*mesh);
#if defined(ITC_ENHANCED_RENDERING)
    if (upscale_scene_ && pass.main_view) {
      upscale_scene_->DrawnInView(d);
    }
    if (rt_scene_) {
      if (pass.main_view) {
        rt_scene_->CourseDrawn(d);
      } else {
        rt_scene_->OtherCourseDrawn(d, pass.width, pass.height);
      }
    }
    if (rt_checks_ && indexed) [[unlikely]] {
      rt_checks_->Draw({&d, d.mesh, meshes_.contains(d.mesh), mesh->stride,
                        mesh->vertex_split ? mesh->vertex_split / mesh->stride
                                           : uint32_t(backend_.MemorySize(mesh->vertices) /
                                                      std::max(mesh->stride, 1u)),
                        index_mesh->index_32bit, pass.color_format, pass.width, pass.height,
                        pass.samples, pass.main_view, depth_only});
    }
#endif
    drawn++;
    textures_bound += depth_only ? 0 : uint32_t(program->textures.size());
  }
#if defined(ITC_ENHANCED_RENDERING)
  if (rt_scene_) {
    backend_.CountPixels(false);
  }
#endif
  if (lists_logged_ < 3) {
    lists_logged_++;
    ITC_LOG_INFO("native renderer: our draws: list {} ({} draws: {} drawn, {} skipped for their "
                 "textures, {} textures bound) in a pass (color format {}, depth {}, main view {})",
                 list, list_draws.size(), drawn, texture_skipped, textures_bound,
                 uint32_t(pass.color_format), pass.depth, pass.main_view);
  }
}

}  // namespace native
