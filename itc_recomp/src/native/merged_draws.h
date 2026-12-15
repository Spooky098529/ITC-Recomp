// The course's sections drawn a vertex shader at a time (--scenery_batches;
// the game side in scenery_lists/batches.h): the recorder puts a marker
// where each joined material's draw was (a command 7 of stage 1 and type
// scenery_batches::kMaterialMarkerType), then one draw of the segment's own
// index buffer, its materials' triangles one after another. At each marker
// the renderer takes the material's state (its textures, sampler states,
// the constants the course shaders read per material, its alpha test and
// cull mode); at the draw, it draws the segment with the combined course
// pixel shader (glsl/merged/course_merged.frag), which finds each pixel's
// material from its primitive's number in a table, and the material's
// features, constants and textures in another. The textures are copied
// into texture arrays, one per format, size and levels, a layer each.
//
// A segment is drawn in runs, each with at most 12 arrays and 3 sampler
// states (the shader's bindings): one draw a run.

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "gpu/types.h"

namespace gpu {
class Backend;
}

namespace native {

// Whether the renderer draws joined segments (its backend gives pixel
// shaders their primitive's number): set when it starts; the course's
// models are joined only then (scenery_batches::Build).
bool MergedDrawsSupported();
void SetMergedDrawsSupported(bool supported);

class TextureCache;
struct TranslatedShader;
struct MergedVertexShader;

class MergedDraws {
 public:
  static constexpr uint32_t kArrays = 12;
  static constexpr uint32_t kArraySamplers = 3;
  // The merged pixel shader's bindings (course_merged.frag).
  static constexpr uint32_t kViews = 19, kSamplers = 9;
  static constexpr uint32_t kCubeView = 12, kLightViews = 13;  // stages 6, then 8-11
  static constexpr uint32_t kMaterialTableView = 17, kPrimitiveTableView = 18;
  static constexpr uint32_t kCubeSampler = 3, kLightSamplers = 4, kPointSampler = 8;
  // The draw constants' texture scale holding the run's first primitive
  // (xe_draw[10].w).
  static constexpr uint32_t kBaseScale = 31;

  struct Run {
    uint32_t first = 0, count = 0;  // its primitives in the draw
    gpu::View* views[kViews] = {};
    gpu::Sampler* samplers[kSamplers] = {};
  };

  MergedDraws();
  ~MergedDraws();
  bool Init(gpu::Backend& backend, TextureCache& textures, uint32_t frames_in_flight);
  // After the frame's fence (the frame slot's staging free again).
  void BeginFrame(uint32_t frame_index);

  // A marker: material `number` of the segment (0 starts one), its last
  // triangle + 1; the rest from the render state now.
  void Take(uint32_t number, uint32_t end);
  bool pending() const;
  // The pending materials, one line each part (the frame dump's draws.txt).
  std::string Describe() const;
  void Clear();

  // The course vertex shader's row (generated_merged_shaders.h), or null.
  static const MergedVertexShader* FindVertex(uint64_t port_hash);
  // The merged pixel shader for a layout and the vertex shader's outputs
  // (as placed for `interpolator_mask`), made on first use.
  TranslatedShader* Pixel(uint32_t layout, uint32_t interpolator_mask);

  // The runs drawing the pending materials (the draw's `primitives`,
  // `outputs` the vertex shader's, MergedVertexShader's bits): their arrays
  // (each texture copied into its layer on first use, after `end_pass`
  // ends any pass), tables and samplers. The views and samplers of the
  // stages every material shares (kCubeView, kLightViews; kCubeSampler,
  // kLightSamplers) are left to the caller. `dummy` fills the arrays a run
  // doesn't use. False (logged) when the materials can't be drawn so.
  bool Prepare(uint32_t primitives, uint32_t outputs, gpu::View* dummy,
               const std::function<void()>& end_pass, std::vector<Run>& runs);

 private:
  struct State;
  std::unique_ptr<State> state_;
};

}  // namespace native
