// The HUD's and UI movies' programs on the render thread (docs/archived_docs/shader-rework.md,
// step 4; docs/archived_docs/shader-rework-step4-hud.md): draws::Program::kUi draws'
// Draw::variant (draws::ui::Variant) to their shaders, from
// native/generated_scene_ui.h (compile_scene.py, with
// native/glsl/scene/systems/ui.py), with draws/ui/ui.h's 24-byte vertex.

#include "draws/ui/ui.h"
#include "native/generated_scene_ui.h"
#include "native/generated_scene_ui_hlsl.h"
#if defined(_WIN32)
#include "native/d3d9_shaders/sm3_scene_ui.h"
#include "native/dx9_ff_shaders/ff_bytecode.h"
#endif
#include "native/scene_programs.h"

#include <iterator>

namespace native::scene_programs::ui {

namespace {

// draws::ui::vertex's attributes by location. The position is read as four
// floats (the fourth the color's bits, not used): there's no three-float
// format.
struct Attribute {
  uint32_t offset;
  gpu::Format format;
};
constexpr Attribute kAttributes[] = {
    {draws::ui::vertex::kPosition, gpu::Format::kR32G32B32A32Float},  // 0
    {draws::ui::vertex::kColor, gpu::Format::kR8G8B8A8Unorm},         // 1
    {draws::ui::vertex::kUv, gpu::Format::kR32G32Float},              // 2
};

constexpr bool AllCompiled() {
  for (uint32_t v = 0; v < draws::ui::kVariantCount; v++) {
    bool found = false;
    for (const scene_ui::Program& p : scene_ui::kPrograms) {
      found = found || p.variant == v;
    }
    if (!found) {
      return false;
    }
  }
  return true;
}
static_assert(AllCompiled(), "draws/ui/ui.h's variants aren't all in generated_scene_ui.h "
                             "(run native/glsl/scene/compile_scene.py ui)");

}  // namespace

bool Describe(uint32_t variant, FamilyProgram& program) {
  for (const scene_ui::Program& p : scene_ui::kPrograms) {
    if (p.variant != variant) {
      continue;
    }
#if defined(_WIN32)
    FillShaders(p, ShaderModel3() ? d3d9::scene_ui::kHlsl : scene_ui::kHlsl, program);
    if (FfShaders() &&
        !FillFfShaders(dx9_ff::kUi, variant, program.vertex, program.pixel)) {
      return false;
    }
#else
    FillShaders(p, static_cast<const char* const*>(nullptr), program);
#endif
    program.vertex.bindings = {{0, draws::ui::vertex::kStride, false}};
    for (uint32_t location = 0; location < std::size(kAttributes); location++) {
      if (p.attributes & (1u << location)) {
        program.vertex.attributes.push_back(
            {location, 0, kAttributes[location].format, kAttributes[location].offset});
      }
    }
    return true;
  }
  return false;
}

}  // namespace native::scene_programs::ui
