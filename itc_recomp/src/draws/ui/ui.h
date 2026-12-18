// UI through our renderer (docs/shader-rework.md, step 4; "Step 4's
// groundwork"): the HUD and UI movies (ui_movies::RecordQuad), the font (Font::DrawPass), the mirror quad, the minimap's markers.
//
// This system's slot: its game thread code lives in draws/ui/ (any .cpp
// there is built: CMakeLists.txt's glob), its shaders in
// native/glsl/scene/ui/ (listed by native/glsl/scene/systems/ui.py,
// compiled by compile_scene.py into native/generated_scene_ui*.h), its
// programs described on the render thread by native/scene/ui.cpp. Its
// draws name draws::Program::kUi and their program in Draw::variant.
//
// Behind --scene_ui_draws (off: the replay draws it as before).

#pragma once

#include <cstdint>

namespace draws::ui {

// --scene_ui_draws.
bool Enabled();

// At the frame's hand-over (draws::HandOver, main thread), before the
// packet goes: blocks to update, values known only now.
void HandOver();

}  // namespace draws::ui
