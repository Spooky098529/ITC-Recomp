// Shadows through our renderer (docs/archived_docs/shader-rework.md, step 4;
// docs/archived_docs/shader-rework-step4-shadows.md): Model::DrawShapeDepth's draws into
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
// The only path (since step 5, docs/archived_docs/shader-rework.md): nothing of these
// draws reaches the command list but the marker the render queue orders.

#pragma once

#include <cstdint>

namespace draws::shadows {

// Whether a depth draw queued at `key` (the render queue's bucket) falls in
// one of record 0's shadow passes, or the motion blur's velocity pass (keys
// 116 and 119, contract.h's velocity::): ours draw it.
bool IsShadowKey(uint32_t key);

// The motion blur's previous view-projection (vertex c100-c103 as its
// upload chunk had them: 16 floats' bits, rows), for the velocity pass's
// draws (MotionBlur::Record, post_effects/record.cpp). Main thread.
void SetOldViewProjection(const uint32_t words[16]);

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
// What a call records: our list (its marker stands where the object's
// constants and the shape's depth recording went) and the depth the render
// queue sorts by (RecordObject's world x view-projection's row 3 z, as
// Model::DrawShapeDepth reads it back: Recorder::RecordObject's +72).
struct Recorded {
  uint32_t list = 0;
  float depth = 0;
};
// A call whose key IsShadowKey. A shape our meshes can't hold (skinned, its
// data unreadable; never seen) gets an empty list, counted and logged once.
// Main thread.
Recorded RecordDepth(const DepthCall& call);

// A model loaded whose vertex and index data is about to be handed to the
// GPU alone (its system memory given back: scenery_batches::HandOver): its
// shapes' meshes read now (made at the next draw). Any thread.
void OnModelLoaded(uint32_t model);
// Model::Release: its shapes' meshes dropped. Any thread.
void OnModelReleased(uint32_t model);

}  // namespace draws::shadows
