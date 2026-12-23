// The cars' headlights, tail and brake lights as lights (--headlights, --tail_lights, docs/vulkan-enhanced.md): the enhanced renderer's
// alone. Every car's own lamps, from the packet (draws::CarLight), the nearest with shadow maps.
// Render thread.

#pragma once

#include <vector>

#include "draws/draws.h"
#include "gpu/backend.h"
#include "native/lamp_shadows.h"

namespace native {

class Headlights {
 public:
  explicit Headlights(gpu::Backend& backend) : backend_(backend) {}
  // This frame's, with their maps drawn when `maps`; `replace`: they light things. `cars` as LampShadows::Build's.
  void Build(const draws::Packet& packet, const float eye[3], const LampShadows& course,
             const std::vector<gpu::Backend::UpscalePart>& cars, const LampShadows::Find& find,
             bool maps, bool replace);
  void Skip() { lights_.clear(), heads_ = 0, on_ = false; }
  bool On() const { return on_; }  // in place of the game's
  const std::vector<gpu::Backend::Headlight>& Lights() const { return lights_; }
  // The nearest, from the eye, for their beams.
  void Describe(const double eye[3], gpu::Backend::BeamRun& run);

 private:
  // The tail and brake lights, after the headlights: one a side of a car.
  void AddRear(const draws::Packet& packet, const float eye[3], std::vector<const float*>& places);
  gpu::Backend& backend_;
  std::vector<gpu::Backend::Headlight> lights_, from_eye_;  // the nearest first
  size_t heads_ = 0;  // how many of them are headlights
  bool on_ = false;
};

}  // namespace native
