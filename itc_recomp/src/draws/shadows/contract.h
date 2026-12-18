// The shadow passes' contract between the game thread (draws/shadows/) and
// our shaders (native/glsl/scene/shadows/, compiled by compile_scene.py with
// systems/shadows.py, which reads this file's constants): the depth draws'
// block, vertex layout and programs (docs/shader-rework-step4-shadows.md).
//
// What draws in these passes: Model::DrawShapeDepth's draws whose key falls
// in a shadow pass (the headlight projector's depth, camera passes 10, 13 and
// 16; the ground shadows seen from above, 11, 14 and 17, a channel a set;
// the car's self-shadow depth, 20): the course's areas, the cars' shadow
// shapes, the tires, the traffic, the mirrors and spoiler. The game binds
// no shaders for them (the pass's state head binds its shared pair 0:
// position times matWVPVS; out the pixel constant 43, the layer weight).

#pragma once

#include <cstdint>

namespace draws::shadows {

// The object block (block 1): one a DrawShapeDepth call, vec4 slots, std140.
namespace object {
constexpr uint32_t kWorldViewProjection = 0;  // 4 slots: world x the pass's view-projection, rows
constexpr uint32_t kWeight = 4;               // the layer weight (the game's 0x8265ED10)
constexpr uint32_t kSlots = 5;
}  // namespace object

// The material block (block 3): one a reference value, made once.
namespace material {
constexpr uint32_t kAlphaRef = 0;  // x: render state 100 / 255 (the alpha test's reference)
constexpr uint32_t kSlots = 1;
}  // namespace material

// The vertex: the shape's position (its depth stream's), host order, w 1
// (the backends take no three-float format).
namespace vertex {
constexpr uint32_t kPosition = 0;  // location 0: float4
constexpr uint32_t kStride = 16;
}  // namespace vertex

// The programs (Draw::variant).
enum Variant : uint32_t {
  kDepth = 0,  // the position placed; out the weight, the alpha test "greater or equal"
};

}  // namespace draws::shadows
