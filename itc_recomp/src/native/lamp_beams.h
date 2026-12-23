// The street lamps' beams (--lamp_beams, docs/vulkan-enhanced.md), kept by the enhanced renderer
// alone as RtScene keeps its lamps: found in the light files' meshes as they're made, the near ones
// given to the backend each frame, and their glows drawn smaller. Render thread.

#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>

#include "draws/draws.h"
#include "gpu/backend.h"

namespace native {

class LampBeams {
 public:
  explicit LampBeams(gpu::Backend& backend) : backend_(backend) {}
  // A mesh made or gone: a light file's has no indices, a light a vertex.
  void MeshMade(uint32_t mesh, const uint8_t* vertices, uint32_t bytes, uint32_t stride,
                uint32_t index_bytes);
  void MeshDropped(uint32_t mesh);
  // `run`'s lamps, those in reach of `eye`; its camera is the caller's. False with none.
  bool Describe(const double eye[3], gpu::Backend::BeamRun& run);
  // The vertex shader that draws a glow's billboards with the beams on; null for another draw.
  gpu::Shader* GlowShader(const draws::Draw& draw);

 private:
  struct Lamp {
    float position[3], color[3];
  };
  gpu::Backend& backend_;
  std::unordered_map<uint32_t, std::vector<Lamp>> files_;  // by mesh
  std::vector<Lamp> lamps_;                                // every file's, one a place
  bool changed_ = false;
  std::vector<gpu::Backend::BeamLamp> near_;
  gpu::Shader* glow_ = nullptr;
  bool glow_made_ = false;
};

}  // namespace native
