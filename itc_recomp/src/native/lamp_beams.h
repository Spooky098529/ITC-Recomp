// The course's lamps, kept by the enhanced renderer alone: found in the light files' meshes as
// they're made. And the street lamps' beams (--lamp_beams, docs/vulkan-enhanced.md): the near
// ones given to the backend each frame, and their glows drawn smaller. Render thread.

#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>

#include "draws/draws.h"
#include "gpu/backend.h"

namespace native {

class LampShadows;

class LampBeams {
 public:
  explicit LampBeams(gpu::Backend& backend) : backend_(backend) {}
  // A mesh made or gone: a light file's has no indices, a light a vertex.
  void MeshMade(uint32_t mesh, const uint8_t* vertices, uint32_t bytes, uint32_t stride,
                uint32_t index_bytes);
  void MeshDropped(uint32_t mesh);
  struct Lamp {
    float position[3], color[3];
    bool tunnel;  // (the game draws no glow for these)
  };
  // Every file's, one a place; another `version` when they aren't what they were.
  const std::vector<Lamp>& Lamps();
  uint32_t version() const { return version_; }
  // `run`'s lamps, those in reach of `eye`; its camera is the caller's. False with none.
  // (`eye`: in the world.)
  bool Describe(const double eye[3], const LampShadows& shadows, gpu::Backend::BeamRun& run);
  // The vertex shader that draws a glow's billboards with the beams on; null for another draw.
  gpu::Shader* GlowShader(const draws::Draw& draw);

 private:
  gpu::Backend& backend_;
  std::unordered_map<uint32_t, std::vector<Lamp>> files_;  // by mesh
  std::vector<Lamp> lamps_;
  uint32_t version_ = 0;
  bool changed_ = false;
  std::vector<gpu::Backend::BeamLamp> near_;
  gpu::Shader* glow_ = nullptr;
  bool glow_made_ = false;
};

}  // namespace native
