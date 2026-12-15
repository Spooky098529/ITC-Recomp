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
//
// A car's parts the same way (--merged_car_parts, car_draw/part_batches.h):
// their markers of type scenery_batches::kCarMaterialMarkerType, each part
// material's own pixel shader picked by the material table in
// glsl/merged/car_merged.frag (lit.frag's and unlit.frag's defines made its
// bits), its tx0, tx1 and sphere map from the arrays.

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "gpu/types.h"
#include "render/state.h"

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
  // The draw constants' texture scale holding a car run's first primitive
  // (its primitive table's base), or the course's byte of the material word
  // (its shift) (xe_draw[10].w): Run::base.
  static constexpr uint32_t kBaseScale = 31;
  // And the layer of the frame's material table holding its table
  // (xe_draw[10].z).
  static constexpr uint32_t kTableLayerScale = 30;

  struct Run {
    uint32_t first = 0, count = 0;  // its primitives in the draw
    uint32_t base = 0;              // kBaseScale's
    int32_t table_layer = 0;        // its material table's layer; -1: in the registers
    gpu::View* views[kViews] = {};
    gpu::Sampler* samplers[kSamplers] = {};
  };

  MergedDraws();
  ~MergedDraws();
  bool Init(gpu::Backend& backend, TextureCache& textures, uint32_t frames_in_flight);
  // After the frame's fence (the frame slot's staging free again).
  void BeginFrame(uint32_t frame_index);

  // A marker: material `number` of the segment (0 starts one), its last
  // triangle + 1, the shift of the segment's byte in a course vertex's
  // material word (scenery_lists/batches.h); the rest from the render state
  // now. `car`: a car part's.
  void Take(uint32_t number, uint32_t end, uint32_t word_shift = 0, bool car = false);
  // A car part marker: part `number` of the segment, its matrices (vertex
  // c0-c7) from the render state now, for the car part vertex shader's
  // c128 + 8 * number (vertex/model.vert, PART_MATRICES).
  static constexpr uint32_t kCarParts = 16;
  static constexpr uint32_t kCarPartRegisters = 128;
  void TakePart(uint32_t number);
  // Part `number`'s registers and sources; false if no marker took it since
  // the last draw (its registers are then unused).
  bool CarPart(uint32_t number, const float (*&registers)[4], const uint32_t*& sources) const;
  bool pending() const;
  // The pending materials are a car's.
  bool car() const;
  // The last prepared car draw's sphere map (stage 6's descriptor and
  // sampler state), if a material has one.
  bool CarSphere(const uint32_t*& fetch, render::SamplerState& sampler) const;
  // Whether car_merged.frag draws this pixel shader object's shader (the
  // game's side, choosing what to join). Any thread.
  static bool CarPixelShader(uint32_t object);
  // The car part vertex shader for a port's lookup hash, or null.
  static const struct CarPartVertexShader* FindCarPart(uint64_t port_hash);
  // A course vertex shader's version passing on the material word
  // (scenery_lists/batches.h), or null.
  static const struct CarPartVertexShader* FindCourseWord(uint64_t port_hash);
  // A pixel shader object's microcode hash (0 for none).
  static uint64_t ShaderHash(uint32_t object);
  // A vertex shader object's (its microcode at +48, its size at +600).
  static uint64_t VertexShaderHash(uint32_t object);
  // The vertex shader objects a draw found a merged row for (passes.cpp's
  // lookup notes them): the game joins only materials drawn with one, so a
  // joined draw is never one the renderer can't merge. Any thread.
  static void NoteVertexShader(uint32_t object);
  // --merged_driver_probe (a debugging aid): the phase now, -1 when off.
  // 0 as usual; 1 the material table rows not written (layer 0 read); 2 one
  // texture array view in all twelve slots; 3 a merged draw's later runs
  // drawn with its first run's bindings; 4 merged draws bound, not drawn; 5
  // each run drawn as its first triangle only.
  static int ProbePhase();
  // --merged_debug_view: the part of its color the course shader shows (its
  // draw constants' texture scale 29, xe_draw[10].y), 0 for none.
  static int DebugView();
  static constexpr uint32_t kDebugViewScale = 29;
  static bool KnownVertexShader(uint32_t object);
  // The pending materials, one line each part (the frame dump's draws.txt).
  std::string Describe() const;
  void Clear();

  // The course vertex shader's row (generated_merged_shaders.h), or null.
  static const MergedVertexShader* FindVertex(uint64_t port_hash);
  // The merged pixel shader for a layout and the vertex shader's outputs
  // (as placed for `interpolator_mask`), made on first use; `car`:
  // car_merged.frag's.
  // `discard`: false for the version without discards (no material alpha
  // tests, and the pipeline culls: PreparedCull).
  TranslatedShader* Pixel(uint32_t layout, uint32_t interpolator_mask, bool car = false,
                          bool discard = true);
  // The prepared draw's: whether all its materials cull alike (their cull
  // mode and winding, for the pipeline: their cull discards then never
  // reached), and whether any alpha tests.
  bool PreparedCull(gpu::CullMode& cull, bool& front_clockwise) const;
  bool PreparedAlphaTest() const;

  // The runs drawing the pending materials (the draw's `primitives`,
  // `outputs` the vertex shader's, MergedVertexShader's bits): their arrays
  // (each texture copied into its layer on first use, after `end_pass`
  // ends any pass), tables and samplers. The views and samplers of the
  // stages every material shares (kCubeView, kLightViews; kCubeSampler,
  // kLightSamplers) are left to the caller. `dummy` fills the arrays a run
  // doesn't use. False (logged) when the materials can't be drawn so.
  bool Prepare(uint32_t primitives, uint32_t outputs, gpu::View* dummy,
               const std::function<void()>& end_pass, std::vector<Run>& runs);
  // The pixel shader's registers from kRowRegister (c80) on: the prepared
  // draw's material rows when they fit there (its runs' table_layer -1),
  // else empty. The merged pixel shaders read nothing above c77.
  static constexpr uint32_t kRowRegister = 80;
  const std::vector<float>& RegisterRows() const;

 private:
  struct State;
  std::unique_ptr<State> state_;
};

}  // namespace native
