// The course and the cars lit by the course's lamps (--lamp_light, docs/vulkan-enhanced.md), in
// place of the light in the course's vertices: the enhanced renderer's alone. The lamps near the
// camera are given to the backend each frame, in a grid that says which reach a place, and the
// main view's draws take the shaders that read them. Render thread.

#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>

#include "draws/draws.h"
#include "gpu/backend.h"
#include "native/headlights.h"
#include "native/lamp_beams.h"
#include "native/lamp_shadows.h"

namespace native {

class LampLight {
 public:
  explicit LampLight(gpu::Backend& backend) : backend_(backend) {}
  // This frame's lamps around `eye`; false with none, or without the shaders' buffer.
  bool Build(LampBeams& lamps, const LampShadows& shadows, const Headlights& heads,
             const float eye[3]);
  // The shaders for a course or a car draw with these textures; `untested`: it has no alpha test.
  // False: it's drawn as it is.
  bool Shaders(const draws::Draw& draw, bool untested, const std::vector<gpu::ImageType>& textures,
               uint32_t samplers, gpu::Shader*& vertex, gpu::Shader*& pixel);

 private:
  gpu::Shader* Pixel(const draws::Draw& draw, uint32_t what,
                     const std::vector<gpu::ImageType>& textures, uint32_t samplers);

  gpu::Backend& backend_;
  // What the shaders read (glsl/enhanced/lamp_light.glsl's Lamps), made again only when the grid
  // moves or the lamps change.
  std::vector<uint32_t> packed_;
  std::vector<size_t> numbers_;  // each packed lamp's in LampBeams::Lamps
  std::vector<std::vector<uint32_t>> squares_;
  float corner_[2] = {};
  uint32_t version_ = 0, count_ = 0;
  std::unordered_map<uint64_t, gpu::Shader*> pixels_;
  gpu::Shader* vertex_ = nullptr;
  bool vertex_made_ = false, full_logged_ = false;
};

}  // namespace native
