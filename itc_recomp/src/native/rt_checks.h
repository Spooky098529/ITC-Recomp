// --log_rt_scene (docs/ray-tracing.md, "To check first"): what rays would see
// in the frames being drawn, counted from our draws, with a backend that
// traces rays (--renderer=vulkan-rt). Only counts and asks the driver sizes:
// it makes nothing and draws nothing. Render thread.

#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>

#include "gpu/backend.h"
#include "draws/draws.h"

namespace native {

class RtChecks {
 public:
  // Null without the flag or with a backend that traces no rays.
  static std::unique_ptr<RtChecks> Make(gpu::Backend& backend);

  struct DrawInfo {
    const draws::Draw* draw;
    uint32_t mesh;
    bool made;  // a mesh kept on the GPU, not a frame's
    uint32_t stride, vertices;
    bool index_32bit;
    gpu::Format color_format;
    uint32_t width, height, samples;
    bool main_view, depth_only;
  };
  // A block's new bytes (the materials' are kept).
  void Block(uint32_t block, const uint8_t* bytes, uint32_t size);
  void Draw(const DrawInfo& info);
  void DropMesh(uint32_t mesh);
  // Once a frame; logs every 5 s.
  void EndFrame();

 private:
  explicit RtChecks(gpu::Backend& backend) : backend_(backend) {}
  // The triangles drawn of a kept mesh in one frame's pass, as index ranges
  // (first, count): a shape's merged groups and lone materials, each once.
  using Ranges = std::map<std::pair<uint32_t, uint32_t>, bool>;  // -> opaque
  struct Mesh {
    bool course = false;
    uint32_t stride = 0, vertices = 0;
    bool index_32bit = true;
    Ranges ranges;           // the main view's, else another pass's
    bool from_main = false;
    bool sized = false;
    uint64_t triangles = 0;
    gpu::TraceSizes sizes;
  };
  struct Total {
    uint32_t meshes = 0, geometries = 0, cut_out = 0;
    uint64_t triangles = 0, bytes = 0, scratch_max = 0;
    uint32_t triangles_max = 0;
  };
  void Add(Total& total, Mesh& mesh);

  gpu::Backend& backend_;
  std::unordered_map<uint32_t, Mesh> meshes_;  // every kept mesh drawn so far
  std::set<uint32_t> main_, other_;            // this frame's, by pass
  uint32_t part_draws_ = 0, skinned_draws_ = 0;
  uint64_t skinned_triangles_ = 0;
  // The environment textures of car (and course) draws: pass, program and
  // texture -> draws since the last log.
  struct Environment {
    uint32_t draws = 0;
    float weakest = 0.0f, strongest = 0.0f;
  };
  std::map<std::string, Environment> environments_;
  using BlockBytes = std::array<float, 40>;
  std::unordered_map<uint32_t, BlockBytes> blocks_;
  std::map<std::string, uint32_t> car_passes_;  // every car draw's, by pass
  uint32_t frames_ = 0;
  std::chrono::steady_clock::time_point last_log_ = std::chrono::steady_clock::now();
};

}  // namespace native
