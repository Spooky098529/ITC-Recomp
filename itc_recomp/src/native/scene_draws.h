// Our own draws on the render thread (docs/archived_docs/shader-rework.md, "Step 2's
// design"; the game thread's side is draws/draws.h): the frame's packet
// applied (blocks updated on the GPU, meshes uploaded), and a list drawn at
// its marker in the pass the replay has open. Owned by Passes.

#pragma once

#include <span>

#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "gpu/backend.h"
#include "draws/draws.h"
#include "native/scale.h"
#include "render/state.h"

namespace native {

class LayerArrays;
#if defined(ITC_ENHANCED_RENDERING)
class RtChecks;
class MainView;
class RtScene;
class UpscaleScene;
#endif
class TextureCache;

class SceneDraws {
 public:
#if defined(ITC_ENHANCED_RENDERING)
  explicit SceneDraws(gpu::Backend& backend);
  ~SceneDraws();
  RtScene* rt_scene() const { return rt_scene_.get(); }
  UpscaleScene* upscale_scene() const { return upscale_scene_.get(); }
  MainView* main_view() const;  // whichever there is, null for neither
#else
  explicit SceneDraws(gpu::Backend& backend) : backend_(backend) {}
#endif
  // Where draws' textures come from (Passes' texture cache and the merged
  // objects' arrays), and how to end the pass open before an array's copies.
  // `placeholders`: the replay's white 1x1 views (2D array, 3D, cube), read
  // when a texture can't be had, as the replay binds them; `zeros` its
  // transparent black ones, for a texture of another dimension than the
  // binding's (the replay's choice too).
  void SetTextureSources(TextureCache* textures, LayerArrays* layer_arrays,
                         std::function<void()> end_pass, gpu::View* const* placeholders,
                         gpu::View* const* zeros);
  // At the replay's start, outside a pass: the frame's packet (null: none).
  void BeginPacket(const draws::Packet* packet);
  const draws::Packet* packet() const { return packet_; }
  // The pass a list is drawn in: its target's format and samples, whether
  // it has depth, whether it's the main view.
  struct PassInfo {
    gpu::Format color_format = gpu::Format::kUndefined;
    bool depth = false;
    uint32_t samples = 1;
    bool main_view = false;
    // The target's size in host pixels and its scale from the game's
    // (draws' scissors are in the game's pixels).
    uint32_t width = 0, height = 0;
    Scale scale;
    // The target holds the whole frame in a window's shape other than 16:9 (--fill_screen): draws
    // of the screen's pictures (draws::Draw::centered) keep theirs, in its middle.
    bool filled = false;
    gpu::Viewport whole{};  // the viewport Passes set
    // The depth bias Passes set at the marker (host units), and the factors
    // from the game's units to the host's for a draw's own
    // (draws::Draw::depth_bias): the constant by the depth format's, the
    // slope (D3D's slope scale) by 1/16-pixel units and the draw scale.
    float bias_constant = 0.0f, bias_slope = 0.0f;
    float bias_constant_scale = 0.0f, bias_slope_scale = 0.0f;
#if defined(ITC_ENHANCED_RENDERING)
    // In VR: the viewport Passes set, whose halves are the eyes', and the matrices for what's in
    // the world and what's on the HUD's panel (vr/vr.h); null: drawn once, as it is.
    gpu::Viewport viewport{};
    const float (*world_eyes)[16] = nullptr;
    const float (*panel_eyes)[16] = nullptr;
    bool hud = true;  // false: the race's HUD isn't drawn
    const float (*around)[16] = nullptr;  // the reflections' pass, drawn all around (vr::AroundMatrix)
    bool around_kept = false;             // the reflections' picture is so
#endif
  };
  // A pass list's ops (draws::PassOp; the frame's structure,
  // native/scene/frame.h): empty for a list of draws or one not in the
  // packet.
  std::span<const draws::PassOp> Ops(uint32_t list) const {
    if (!packet_ || list >= packet_->lists.size()) {
      return {};
    }
    return packet_->lists[list].ops;
  }
  // `list`'s draws (none for a pass list).
  std::span<const draws::Draw> Draws(uint32_t list) const {
    if (!packet_ || list >= packet_->lists.size()) {
      return {};
    }
    return packet_->lists[list].draws;
  }
  // Whether `list` draws in this pass (its target), before Passes opens it.
  bool Wants(uint32_t list, const PassInfo& pass) const;
  // Before the pass is begun (Wants true): the list's draws' textures
  // resolved and their sets made, as the replay makes its sets before its
  // pass (loads and array copies are made outside one). A draw whose
  // textures can't be had is skipped by DrawList.
  void PrepareList(uint32_t list);
  // Inside the pass, its viewport and scissor set: the list's draws.
  void DrawList(uint32_t list, const PassInfo& pass);
#if defined(ITC_ENHANCED_RENDERING)
  // --rt_depth_first: a list of the 3D view still to be drawn, and the depth bias its pass will have
  // (the game's units, PassInfo::bias_constant_scale and bias_slope_scale's).
  struct LaterList {
    uint32_t list;
    float bias_constant, bias_slope;
  };
  // Whether the course's depth is to be drawn before `list` (once a frame, the first list whose
  // course draws trace rays), and that, inside the pass.
  bool WantsCourseDepth(uint32_t list, const PassInfo& pass);
  void DrawCourseDepth(const std::vector<LaterList>& lists, const PassInfo& pass);
  uint64_t depth_first_frame_ = ~0ull;
#endif

 private:
#if defined(ITC_ENHANCED_RENDERING)
  static const float (*EyesOf(const draws::Draw& d, const PassInfo& pass))[16];
  void DrawAround(const draws::Draw& d, const PassInfo& pass);
  void DrawEyes(const draws::Draw& d, const PassInfo& pass, const float (*eyes)[16]);
#endif
  // --scene_check_mesh_updates (scene_draws.cpp).
  struct MeshCopy {
    uint32_t stride = 0, split = 0;
    std::vector<uint8_t> vertices, indices;
  };
  void CheckMeshUpdates(const draws::Packet& packet);
  std::unordered_map<uint32_t, MeshCopy> mesh_copies_;
  uint64_t mesh_check_frames_ = 0, mesh_check_vertex_updates_ = 0, mesh_check_index_updates_ = 0;
  uint64_t mesh_check_bytes_ = 0, mesh_check_meshes_made_ = 0, mesh_check_logged_ = 0;
  struct Mesh {
    mutable bool drawn = false;  // --log_slow_frames: a draw used it
    gpu::Buffer* vertices = nullptr;
    gpu::Buffer* indices = nullptr;  // null: drawn without indices only
    uint32_t stride = 0;
    uint64_t vertex_offset = 0, index_offset = 0;  // in the buffers (frame meshes)
    // Its index buffer's format: false (16-bit) for a made mesh whose vertex
    // numbers all fit (--scene_16bit_indices; the packet's are 32-bit).
    bool index_32bit = true;
    // The vertices' second region (binding 1) from vertex_offset + this, 0
    // none (draws::MeshData::vertex_split: the course's meshes).
    uint32_t vertex_split = 0;
  };
  // The packet's draws' mesh (MakeMesh's or FrameMesh's), null if none.
  const Mesh* FindMesh(uint32_t mesh) const;
  struct Program {
    gpu::Shader* vertex = nullptr;
    gpu::Shader* pixel = nullptr;
    // The pixel stage's bindings (its ShaderDesc's): the textures' view
    // types, then the samplers' count. The vertex stage has none.
    std::vector<gpu::ImageType> textures;
    uint32_t samplers = 0;
    // Each binding's game sampler stage (its fetch words' and sampler
    // state's; draws::course::TexturesOf), else the binding's own number.
    uint8_t stages[draws::kMaxTextures] = {};
    // FamilyProgram::texture_scales_block: the binding given the textures'
    // reader scales, -1 none.
    int8_t texture_scales_block = -1;
    // Reads its vertices in two regions (bindings 0 and 1: the course's
    // programs), drawn only from meshes made so.
    bool split_vertices = false;
  };
  // The draw's program (made the first time; null if it can't be).
  const Program* GetProgram(const draws::Draw& draw);
  // Every program made ahead, and drawn with once where the backend gains by
  // it (gpu::Backend::WarmShaders): on a slow PC making one took 20-50 ms of
  // the frame that first drew with it. Once, at the first frame, with
  // --asset_cache.
  struct StepTimer;
  void MakeAllPrograms();
  bool all_programs_made_ = false;
  gpu::View* const* placeholders_ = nullptr;
  gpu::View* const* zeros_ = nullptr;
  uint64_t texture_skips_total_ = 0, other_skips_total_ = 0;
  // A draw's pixel texture set (null with no bindings); false if a texture
  // it needs can't be had.
  bool MakeTextureSet(const Program& program, const draws::Draw& draw, gpu::TextureSet*& set);
  gpu::View* ResolveView(const draws::Texture& texture, uint32_t binding, uint32_t stage,
                         gpu::ImageType type);
  // world: a course or car draw (--texture_filtering may apply).
  gpu::Sampler* ResolveSampler(const draws::Texture& texture, uint32_t binding, bool world);
  // --log_samplers: each distinct sampler (by system, program, binding, the
  // game's states and the texture's size and levels) logged once.
  void LogSampler(const draws::Draw& draw, uint32_t binding);
  // A layer class's first texture object (its fetch words give the class's
  // level range to the samplers), 0 if it has none.
  uint32_t ClassObject(uint32_t id);

  gpu::Backend& backend_;
#if defined(ITC_ENHANCED_RENDERING)
  // --log_rt_scene: what rays would see (rt_checks.h); null without it, or
  // with a backend that traces none.
  std::unique_ptr<RtChecks> rt_checks_;
  // What rays see (rt_scene.h); null with a backend that traces none.
  std::unique_ptr<RtScene> rt_scene_;
  // What an upscaler without rays needs (upscale_scene.h); null with other backends.
  std::unique_ptr<UpscaleScene> upscale_scene_;
#endif
  const draws::Packet* packet_ = nullptr;
  std::unordered_map<uint32_t, gpu::Block*> blocks_;
  std::unordered_map<uint32_t, Mesh> meshes_;
  Program test_program_;
  bool test_program_made_ = false;
  // The course's, by kind << 16 | variant.
  std::unordered_map<uint32_t, Program> course_programs_;
  // Step 4's families' (scene_programs::DescribeFamily), by family << 32 |
  // variant.
  std::unordered_map<uint64_t, Program> family_programs_;
  // This packet's frame meshes (draws::FrameMesh), in one buffer.
  std::unordered_map<uint32_t, Mesh> frame_meshes_;
  // --scene_frame_mesh_ring: the frame meshes' ring (vertex and index
  // buffer) and its host-visible staging twin, kStagingFrames slots of
  // frame_mesh_slot_bytes_ each (scene_draws.cpp; more than the frames in
  // flight, so a slot is written again only once the GPU, and D3D11's submit
  // thread, are done with it): a packet's frame meshes go into slot frame_ %
  // kStagingFrames of the staging, copied to the same place in the ring.
  // Made again larger (the old pair destroyed with the staging buffers) when
  // a packet's don't fit; false if it can't be.
  bool EnsureFrameMeshRing(uint64_t bytes);
  gpu::Buffer* frame_mesh_ring_ = nullptr;
  gpu::Buffer* frame_mesh_ring_staging_ = nullptr;
  uint64_t frame_mesh_slot_bytes_ = 0;
  // The ring off (or not made): the last packet's own buffer.
  gpu::Buffer* frame_mesh_buffer_ = nullptr;
  // Logged every 5 s (LogFrameMeshes): the frame meshes and their bytes,
  // the buffers BeginPacket made (meshes', frame meshes', staging, the
  // ring's), the ring's growths.
  struct FrameMeshCounts {
    uint64_t frames = 0, meshes = 0, bytes = 0, buffers_made = 0, ring_grows = 0;
    std::chrono::steady_clock::time_point last_log = std::chrono::steady_clock::now();
  } frame_mesh_counts_;
  void LogFrameMeshes();
  // Staging buffers, destroyed a few frames after their uploads.
  struct Staging {
    gpu::Buffer* buffer;
    uint64_t frame;
  };
  std::vector<Staging> staging_;
  uint64_t frame_ = 0;
  // Lists drawn this frame (a marker recorded more than once draws its
  // list once).
  std::vector<bool> drawn_;
  uint32_t lists_logged_ = 0, skipped_logged_ = 0;
  draws::Scissor scissor_;  // the last set in DrawList
  std::array<int8_t, 3> place_{};  // the viewport set: Draw::centered, side_x and side_y

  // Textures (SetTextureSources).
  TextureCache* textures_ = nullptr;
  LayerArrays* layer_arrays_ = nullptr;
  std::function<void()> end_pass_;
  // Each binding's fetch words and sampler state, kept at fixed addresses:
  // the texture cache's GetSampler remembers its last answer by them.
  uint32_t fetch_[draws::kMaxTextures][6] = {};
  render::SamplerState sampler_states_[draws::kMaxTextures];
  // Each layer class's objects as last read, by class number - 1.
  struct ClassObjects {
    uint64_t generation = 0;
    std::vector<uint32_t> objects;
    uint64_t checked = 0;  // frame_
    uint32_t first = 0;
  };
  std::vector<ClassObjects> classes_;
  // The list PrepareList made sets for: a set a draw (null: none, or the
  // draw skipped), and whether each draw's textures were had.
  uint32_t prepared_list_ = UINT32_MAX;
  uint64_t prepared_frame_ = 0;
  std::vector<gpu::TextureSet*> sets_;
  std::vector<bool> resolved_;
  // Each draw's reader scales block (Program::texture_scales_block), and the
  // blocks made for them by their 12 floats' bits (set once, kept).
  std::vector<gpu::Block*> scale_blocks_;
  std::map<std::array<uint32_t, 12>, gpu::Block*> scale_block_cache_;
  gpu::Block* ScaleBlock(const Program& program);
  // The last set made this frame, reused by draws binding the same.
  struct LastSet {
    gpu::Shader* shader = nullptr;
    uint64_t frame = 0;
    std::vector<gpu::View*> views;
    std::vector<gpu::Sampler*> samplers;
    gpu::TextureSet* set = nullptr;
  } last_set_;
  std::vector<gpu::View*> views_;
  std::vector<gpu::Sampler*> samplers_;
  uint32_t texture_skips_logged_ = 0;
  std::unordered_set<std::string> samplers_logged_;  // --log_samplers' keys
};

}  // namespace native
