// The world-space sprites' programs on the render thread (docs/archived_docs/shader-rework.md,
// step 4; docs/archived_docs/shader-rework-step4-sprites.md): draws::Program::kSprites
// draws' Draw::variant to their shaders, from native/generated_scene_sprites.h
// (compile_scene.py sprites), with the vertex input of draws/sprites/sprites.h.

#include "draws/sprites/sprites.h"
#include "native/generated_scene_sprites.h"
#include "native/generated_scene_sprites_hlsl.h"
#include "native/scene_programs.h"

namespace native::scene_programs::sprites {

namespace vertex = draws::sprites::vertex;

bool Describe(uint32_t variant, FamilyProgram& program) {
  for (const scene_sprites::Program& p : scene_sprites::kPrograms) {
    if (p.variant != variant) {
      continue;
    }
#if defined(_WIN32)
    FillShaders(p, scene_sprites::kHlsl, program);
#else
    FillShaders(p, nullptr, program);
#endif
    program.vertex.bindings = {{0, vertex::kStride, false}};
    struct Attribute {
      uint32_t offset;
      gpu::Format format;
    };
    static constexpr Attribute kAttributes[] = {
        {vertex::kPosition, gpu::Format::kR32G32B32Uint},  // 0
        {vertex::kColor, gpu::Format::kR8G8B8A8Unorm},     // 1
        {vertex::kUv, gpu::Format::kR32G32Float},          // 2
    };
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

}  // namespace native::scene_programs::sprites
