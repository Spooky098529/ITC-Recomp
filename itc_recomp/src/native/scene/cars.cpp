// The cars' programs (docs/archived_docs/shader-rework.md, step 4; "Step 4's groundwork";
// docs/archived_docs/shader-rework-step4-cars.md): draws::Program::kCars draws'
// Draw::variant to their shaders, from native/generated_scene_cars.h
// (compile_scene.py, with native/glsl/scene/systems/cars.py), and the
// lookups the game thread picks a program with (draws/cars/cars.h).

#include <cstddef>

#include "draws/cars/car.h"
#include "draws/cars/cars.h"
#include "native/generated_scene_cars.h"
#include "native/generated_scene_cars_hlsl.h"
#if defined(_WIN32)
#include "native/d3d9_shaders/sm3_scene_cars.h"
#include "native/dx9_ff_shaders/ff_bytecode.h"
#endif
#include "native/scene_programs.h"

namespace native::scene_programs::cars {

namespace {

namespace vertex = draws::cars::vertex;

const scene_cars::Program* Get(uint32_t variant) {
  for (const scene_cars::Program& p : scene_cars::kPrograms) {
    if (p.variant == variant) {
      return &p;
    }
  }
  return nullptr;
}

// draws::cars::vertex's attributes by location (car.h's comments).
struct Attribute {
  uint32_t offset;
  gpu::Format format;
};
constexpr Attribute kAttributes[] = {
    {vertex::kPosition, gpu::Format::kR32G32B32A32Float},   // 0
    {vertex::kNormal, gpu::Format::kR32G32B32A32Float},     // 1
    {vertex::kTangent, gpu::Format::kR32G32B32A32Float},    // 2
    {vertex::kColor, gpu::Format::kR32G32B32A32Float},      // 3
    {vertex::kUv0, gpu::Format::kR32G32B32A32Float},        // 4
    {vertex::kUv1, gpu::Format::kR32G32B32A32Float},        // 5
    {vertex::kUv2, gpu::Format::kR32G32B32A32Float},        // 6
    {vertex::kLayers, gpu::Format::kR32G32Uint},            // 7
    {vertex::kOffsets01, gpu::Format::kR32G32B32A32Float},  // 8
    {vertex::kOffsets23, gpu::Format::kR32G32B32A32Float},  // 9
    {vertex::kPart, gpu::Format::kR32Uint},                 // 10
};

}  // namespace

bool Describe(uint32_t variant, FamilyProgram& program) {
  const scene_cars::Program* p = Get(variant);
  if (!p) {
    return false;
  }
#if defined(_WIN32)
  FillShaders(*p, ShaderModel3() ? d3d9::scene_cars::kHlsl : scene_cars::kHlsl, program);
  if (FfShaders() &&
      !FillFfShaders(dx9_ff::kCars, variant, program.vertex, program.pixel)) {
    return false;
  }
#else
  FillShaders(*p, nullptr, program);
#endif
  gpu::ShaderDesc& vs = program.vertex;
  vs.bindings = {{0, vertex::kStride, false}};
  for (uint32_t location = 0; location < std::size(kAttributes); location++) {
    if (p->attributes & (1u << location)) {
      vs.attributes.push_back(
          {location, 0, kAttributes[location].format, kAttributes[location].offset});
    }
  }
  for (uint32_t i = 0; i < p->texture_count && i < std::size(p->stages); i++) {
    program.stages[i] = p->stages[i];
  }
  return true;
}

}  // namespace native::scene_programs::cars

namespace draws::cars {

std::optional<ProgramInfo> ProgramFor(uint64_t pixel_shader, bool normalize_normal) {
  const uint32_t want = normalize_normal ? variant::kNormalizeNormal : 0;
  for (const native::scene_cars::Program& p : native::scene_cars::kPrograms) {
    if (p.game_pixel_shader == pixel_shader &&
        (p.variant & variant::kNormalizeNormal) == want) {
      ProgramInfo info;
      info.variant = p.variant;
      info.texture_count = p.texture_count;
      info.cube = p.cube_textures;
      for (uint32_t i = 0; i < p.texture_count && i < std::size(p.stages); i++) {
        info.stages[i] = p.stages[i];
      }
      return info;
    }
  }
  return std::nullopt;
}

}  // namespace draws::cars
