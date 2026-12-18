// Shadows through our renderer (docs/shader-rework.md, step 4; "Step 4's
// groundwork"): the depth, shadow and projection passes (camera passes 10-18 and 20, the velocity pass): Model::DrawShapeDepth's draws, the cars' planar shadows, the course's projector depth.
//
// This system's slot: its game thread code lives in draws/shadows/ (any .cpp
// there is built: CMakeLists.txt's glob), its shaders in
// native/glsl/scene/shadows/ (listed by native/glsl/scene/systems/shadows.py,
// compiled by compile_scene.py into native/generated_scene_shadows*.h), its
// programs described on the render thread by native/scene/shadows.cpp. Its
// draws name draws::Program::kShadows and their program in Draw::variant.
//
// Behind --scene_shadows_draws (off: the replay draws it as before).

#pragma once

#include <cstdint>

namespace draws::shadows {

// --scene_shadows_draws.
bool Enabled();

// At the frame's hand-over (draws::HandOver, main thread), before the
// packet goes: blocks to update, values known only now.
void HandOver();

}  // namespace draws::shadows
