// What rays see (docs/ray-tracing.md, step C), kept from our draws, with a
// backend that traces rays (--renderer=vulkan-rt): the course's shapes, each
// made once from the triangles the main view draws of it and kept while it's
// loaded, and the cars' rigid parts, placed by this frame's matrices. Render
// thread; made by SceneDraws.

#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "gpu/backend.h"
#include "draws/draws.h"

namespace native {

class RtScene {
 public:
  // Null with a backend that traces no rays.
  static std::unique_ptr<RtScene> Make(gpu::Backend& backend);

  // A kept mesh of SceneDraws'.
  struct MeshBuffers {
    gpu::Buffer* vertices = nullptr;
    gpu::Buffer* indices = nullptr;
    uint32_t stride = 0, vertex_count = 0;
    bool index_32bit = true;
  };

  // The packet's parts, in this order, then Build once its uploads are asked
  // for, before the frame's first pass.
  void Block(uint32_t block, const uint8_t* bytes, uint32_t size);
  // A kept mesh made: left out for good if a position isn't finite.
  void MeshMade(uint32_t mesh, const uint8_t* vertices, uint32_t bytes, uint32_t stride);
  // Its indices changed (its merged groups made again), or it's gone.
  void MeshChanged(uint32_t mesh);
  void MeshDropped(uint32_t mesh);
  template <typename Find>  // mesh number -> MeshBuffers (no vertices: none)
  void Build(const draws::Packet& packet, Find find) {
    BeginBuild(packet);
    for (auto& [id, mesh] : meshes_) {
      if (mesh.wanted) {
        Make(id, mesh, find(id));
      }
    }
    EndBuild();
  }
  // A course draw made in the main view.
  void CourseDrawn(const draws::Draw& draw);
  // --rt_debug: the view over the finished frame; whether it's wanted.
  bool DebugWanted() const { return debug_ != 0; }
  void DrawDebug(gpu::Image* target, const gpu::Rect& area);

 private:
  explicit RtScene(gpu::Backend& backend);
  struct Range {
    uint32_t first, count;
    int32_t base;
    auto operator<=>(const Range&) const = default;
  };
  struct Mesh {
    bool course = false;
    std::map<Range, bool> ranges;  // -> opaque
    bool wanted = false;           // its ranges changed since it was made
    uint64_t changed = 0;          // the frame they last did
    gpu::TraceMesh* traced = nullptr;
  };
  struct Instance {
    uint32_t mesh;
    std::array<float, 16> world;
  };
  void BeginBuild(const draws::Packet& packet);
  void Make(uint32_t id, Mesh& mesh, const MeshBuffers& buffers);
  void EndBuild();
  void AddRange(uint32_t mesh, bool course, const draws::Draw& draw);
  // The block 0 most of the frame's course draws in the main view took: the
  // camera's (others are models drawn in a space of their own).
  uint32_t Camera() const;

  gpu::Backend& backend_;
  int debug_ = 0;
  using BlockBytes = std::array<float, 48>;
  std::unordered_map<uint32_t, BlockBytes> blocks_;
  std::unordered_map<uint32_t, Mesh> meshes_;
  std::unordered_set<uint32_t> not_finite_;
  struct CourseDraw {
    uint32_t pass_block;
    draws::Draw draw;
  };
  std::vector<CourseDraw> course_draws_;  // the frame's, taken by the next Build
  std::unordered_map<uint32_t, uint32_t> pass_blocks_;  // block -> its draws
  std::vector<Instance> parts_;
  std::vector<gpu::TraceInstance> instances_;
  uint64_t frame_ = 0;
  uint32_t remade_ = 0;
  std::chrono::steady_clock::time_point last_log_ = std::chrono::steady_clock::now();
};

}  // namespace native
