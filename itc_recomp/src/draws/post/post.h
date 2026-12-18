// Post through our renderer (docs/shader-rework.md, step 4; "Step 4's
// groundwork"): the post effects (the glow, the star, the motion blur, the color filter, the target filter) and the full-screen passes (SceneTarget::RecordPasses' upscale).
//
// This system's slot: its game thread code lives in draws/post/ (any .cpp
// there is built: CMakeLists.txt's glob), its shaders in
// native/glsl/scene/post/ (listed by native/glsl/scene/systems/post.py,
// compiled by compile_scene.py into native/generated_scene_post*.h), its
// programs described on the render thread by native/scene/post.cpp. Its
// draws name draws::Program::kPost and their program in Draw::variant.
//
// Behind --scene_post_draws (off: the replay draws it as before).

#pragma once

#include <cstdint>

namespace draws::post {

// --scene_post_draws.
bool Enabled();

// At the frame's hand-over (draws::HandOver, main thread), before the
// packet goes: blocks to update, values known only now.
void HandOver();

}  // namespace draws::post
