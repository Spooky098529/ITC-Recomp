// The HUD's and UI movies' programs on the render thread (docs/shader-rework.md, step 4;
// "Step 4's groundwork"): draws::Program::kUi draws' Draw::variant to
// their shaders, from native/generated_scene_ui.h (compile_scene.py, with
// native/glsl/scene/systems/ui.py) once it has programs. None yet.

#include "native/scene_programs.h"

namespace native::scene_programs::ui {

bool Describe(uint32_t variant, FamilyProgram& program) {
  (void)variant;
  (void)program;
  return false;
}

}  // namespace native::scene_programs::ui
