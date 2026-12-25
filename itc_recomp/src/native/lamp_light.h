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
  // The last frame's picture as the cars reflect it (glsl/enhanced/lamp_light.glsl's mirror_).
  struct Mirror {
    float eye[4] = {}, to_clip[16] = {}, cars[16][3][4] = {};
  };
  // This frame's lamps around `eye`, a place measured from `from` as the draws' are (`lamps_lit`), and the picture its cars reflect. False with no
  // lamps, or without the shaders' buffer.
  bool Build(LampBeams& lamps, const LampShadows& shadows, const Headlights& heads,
             const float eye[3], const draws::camera_relative::Camera& from, bool lamps_lit, const Mirror& mirror);
  // Whether the shaders can be drawn with this frame.
  bool Given() const { return given_; }
  static bool Mirrors(const draws::Draw& draw);  // a car's paint or glass, with reflections
  // The shaders for a course or a car draw with these textures; `untested`: it has no alpha test.
  // False: it's drawn as it is. `own_light`: with the game's light, for the reflections alone.
  bool Shaders(const draws::Draw& draw, bool untested, bool own_light, const std::vector<gpu::ImageType>& textures,
               uint32_t samplers, gpu::Shader*& vertex, gpu::Shader*& pixel);

  // In VR: the shader of a draw Mirrors is true for, reflecting what's all around (vr::View::around);
  // `both_eyes`: in the 3D view, whose halves are the eyes'. Null: it's drawn as it is.
  gpu::Shader* Around(const draws::Draw& draw, bool untested, bool own_light, bool both_eyes,
                      const std::vector<gpu::ImageType>& textures, uint32_t samplers);

 private:
  gpu::Shader* Pixel(const draws::Draw& draw, uint32_t what,
                     const std::vector<gpu::ImageType>& textures, uint32_t samplers);

  gpu::Backend& backend_;
  // What the shaders read (glsl/enhanced/lamp_light.glsl's Lamps), its lists made again only when the grid
  // moves or the lamps change.
  std::vector<uint32_t> packed_;
  std::vector<size_t> numbers_;  // each packed lamp's in LampBeams::Lamps
  std::vector<std::vector<uint32_t>> squares_;
  float corner_[2] = {};
  uint32_t version_ = 0, count_ = 0;
  bool gridded_ = false, given_ = false;
  std::unordered_map<uint64_t, gpu::Shader*> pixels_;
  gpu::Shader* vertex_ = nullptr;
  bool vertex_made_ = false, full_logged_ = false;
};

}  // namespace native
