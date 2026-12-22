// The shadow passes' programs on the render thread (docs/archived_docs/shader-rework.md,
// step 4; docs/archived_docs/shader-rework-step4-shadows.md): draws::Program::kShadows
// draws' Draw::variant (draws::shadows::Variant) to their shaders, from
// native/generated_scene_shadows.h (compile_scene.py, with
// native/glsl/scene/systems/shadows.py).

#include "draws/shadows/contract.h"
#include "native/generated_scene_shadows.h"
#include "native/generated_scene_shadows_hlsl.h"
#if defined(_WIN32)
#include "native/d3d9_shaders/sm3_scene_shadows.h"
#endif
#include "native/scene_programs.h"

namespace native::scene_programs::shadows {

namespace vertex = draws::shadows::vertex;

bool Describe(uint32_t variant, FamilyProgram& program) {
  for (const scene_shadows::Program& p : scene_shadows::kPrograms) {
    if (p.variant != variant) {
      continue;
    }
#if defined(_WIN32)
    if (FfShaders()) {
      return false;  // no shadows (--light_shadows) and no motion blur there
    }
    FillShaders(p, ShaderModel3() ? d3d9::scene_shadows::kHlsl : scene_shadows::kHlsl, program);
#else
    FillShaders(p, nullptr, program);
#endif
    // The vertex: the position alone (location 0, four floats).
    program.vertex.bindings = {{0, vertex::kStride, false}};
    if (p.attributes & 1u) {
      program.vertex.attributes.push_back(
          {0, 0, gpu::Format::kR32G32B32A32Float, vertex::kPosition});
    }
    return true;
  }
  return false;
}

}  // namespace native::scene_programs::shadows
