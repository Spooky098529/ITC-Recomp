// The world-space sprites' programs on the render thread (docs/archived_docs/shader-rework.md,
// step 4; docs/archived_docs/shader-rework-step4-sprites.md): draws::Program::kSprites
// draws' Draw::variant to their shaders, from native/generated_scene_sprites.h
// (compile_scene.py sprites), with the vertex input of draws/sprites/sprites.h.

#include "draws/camera_relative.h"
#include "draws/sprites/sprites.h"
#include "native/generated_camera_relative.h"
#include "native/generated_scene_sprites.h"
#include "native/generated_scene_sprites_hlsl.h"
#if defined(_WIN32)
#include "native/d3d9_shaders/sm3_scene_sprites.h"
#endif
#include "native/scene_programs.h"

namespace native::scene_programs::sprites {

namespace vertex = draws::sprites::vertex;
namespace instance = draws::sprites::instance;

bool Describe(uint32_t variant, FamilyProgram& program) {
  for (const scene_sprites::Program& p : scene_sprites::kPrograms) {
    if (p.variant != variant) {
      continue;
    }
#if defined(_WIN32)
    FillShaders(p, ShaderModel3() ? d3d9::scene_sprites::kHlsl : scene_sprites::kHlsl, program);
#else
    FillShaders(p, nullptr, program);
#endif
    struct Attribute {
      uint32_t offset;
      gpu::Format format;
    };
    static constexpr Attribute kAttributes[] = {
        {vertex::kPosition, gpu::Format::kR32G32B32Uint},  // 0
        {vertex::kColor, gpu::Format::kR8G8B8A8Unorm},     // 1
        {vertex::kUv, gpu::Format::kR32G32Float},          // 2
    };
    // The billboards: a light an instance (no per-vertex input; the corners
    // come from the vertex index).
    static constexpr Attribute kInstanceAttributes[] = {
        {instance::kPosition, gpu::Format::kR32G32B32A32Float},  // 0
        {instance::kColor, gpu::Format::kR32G32B32A32Float},     // 1
        {instance::kSize, gpu::Format::kR32G32Float},            // 2
    };
    const bool billboard = variant == draws::sprites::kProgramBillboard;
    if (billboard && draws::camera_relative::PreciseVertices()) {
      program.vertex.spirv = camera_relative::k_billboard_vert;
      program.vertex.spirv_words = std::size(camera_relative::k_billboard_vert);
    }
    program.vertex.bindings = {
        {0, billboard ? instance::kStride : vertex::kStride, billboard}};
    const Attribute* attributes = billboard ? kInstanceAttributes : kAttributes;
    for (uint32_t location = 0; location < std::size(kAttributes); location++) {
      if (p.attributes & (1u << location)) {
        program.vertex.attributes.push_back(
            {location, 0, attributes[location].format, attributes[location].offset});
      }
    }
    return true;
  }
  return false;
}

}  // namespace native::scene_programs::sprites
