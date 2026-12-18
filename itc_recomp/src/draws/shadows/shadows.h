// Shadows through our renderer (docs/shader-rework.md, step 4;
// docs/shader-rework-step4-shadows.md): Model::DrawShapeDepth's draws into
// the shadow passes (the headlight projector's depth, camera passes 10, 13
// and 16; the ground shadows from above, 11, 14 and 17, a channel a set; the
// car's self-shadow depth, 20) drawn from our meshes (each shape's depth
// positions and its materials' triangles, kept on the GPU), our program
// (draws/shadows/contract.h, native/glsl/scene/shadows/) and blocks (the
// object's world x view-projection and layer weight, the alpha test's
// reference), the pass's state set here from the game's pass heads
// (frame_passes/record_part2.cpp, record_part3.cpp). The marker of the list
// stands where the shape's depth recording went.
//
// This system's slot: its game thread code lives in draws/shadows/, its
// shaders in native/glsl/scene/shadows/ (listed by
// native/glsl/scene/systems/shadows.py, compiled by compile_scene.py into
// native/generated_scene_shadows*.h), its programs described on the render
// thread by native/scene/shadows.cpp. Its draws name draws::Program::kShadows
// and their program in Draw::variant.
//
// Behind --scene_shadows_draws (off: the replay draws it as before).

#pragma once

#include <cstdint>
#include <optional>

namespace draws::shadows {

// --scene_shadows_draws.
bool Enabled();

// At the frame's hand-over (draws::HandOver, main thread), before the
// packet goes: meshes made or freed, the frame's blocks taken again.
void HandOver();

// A Model::DrawShapeDepth call (scenery_lists/model_draws.cpp), its shape
// visible and its object recorded: the shape at `shape_at`, its materials
// of group `group` (0 or 1) picked by `mask` and `with_flagged` (the
// recorder's DepthRecords), the matrices' addresses, the key (the depth key
// it's queued at).
struct DepthCall {
  uint32_t model = 0, shape_at = 0;
  int32_t group = 0;
  uint32_t mask = 0, with_flagged = 0;
  uint32_t view_projection = 0, world = 0;
  uint32_t key = 0;
};
// The list whose marker stands for the shape's depth recording, or none
// (the replay draws it: the key isn't a shadow pass's, the shape is skinned,
// its data couldn't be read). Main thread.
std::optional<uint32_t> RecordDepth(const DepthCall& call);

// A model loaded whose vertex and index data is about to be handed to the
// GPU alone (its system memory given back: scenery_batches::HandOver): its
// shapes' meshes read now (made at the next draw). Any thread.
void OnModelLoaded(uint32_t model);
// Model::Release: its shapes' meshes dropped. Any thread.
void OnModelReleased(uint32_t model);

}  // namespace draws::shadows
