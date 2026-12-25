// See scene_programs.h.

#include "native/scene_programs.h"

#include <atomic>
#include <cstddef>

#include "draws/camera_relative.h"
#include "native/generated_camera_relative.h"
#include "native/generated_scene_course.h"
#include "native/texture_layers.h"
#include "native/generated_scene_course_hlsl.h"
#if defined(_WIN32)
#include "native/d3d9_shaders/sm3_scene_course.h"
#endif

namespace native::scene_programs {

namespace {

std::atomic<bool> g_shader_model_3{false};

}  // namespace

void SetShaderModel3(bool on) { g_shader_model_3 = on; }
bool ShaderModel3() { return g_shader_model_3.load(std::memory_order_relaxed); }

namespace {

namespace course = draws::course;
namespace vertex = draws::course::vertex;

constexpr const scene_course::Program* Get(course::Program program) {
  for (const scene_course::Program& p : scene_course::kPrograms) {
    if (p.kind == program.kind && p.variant == program.variant) {
      return &p;
    }
  }
  return nullptr;
}

// Every program the game thread can pick is compiled, and its pixel shader's
// textures are what course.h's TexturesOf binds.
constexpr bool AllCompiled() {
  for (uint32_t pair = 2000; pair <= course::kFogPair; pair++) {
    const course::Program program = course::ProgramOfPair(pair);
    if (program.kind == course::Kind::kNone) {
      continue;
    }
    const scene_course::Program* p = Get(program);
    if (!p) {
      return false;
    }
    const course::TextureStages t = course::TexturesOf(program);
    if (t.count != p->texture_count || t.cube != p->cube_textures) {
      return false;
    }
  }
  return true;
}
static_assert(AllCompiled(), "draws/course.h's programs differ from generated_scene_course.h's "
                             "(run native/glsl/scene/compile_scene.py)");

// draws::course::vertex's attributes by location (course.h's comments): the
// bases' on binding 0, the layer and offset words' on binding 1 (the mesh's
// words region).
struct Attribute {
  uint32_t binding;
  uint32_t offset;
  gpu::Format format;
};
constexpr Attribute kAttributes[] = {
    {0, vertex::kPosition, gpu::Format::kR32G32B32A32Float},   // 0
    {0, vertex::kNormal, gpu::Format::kR16G16B16A16Float},     // 1
    {0, vertex::kTangent, gpu::Format::kR16G16B16A16Float},    // 2
    {0, vertex::kColor, gpu::Format::kR8G8B8A8Unorm},          // 3
    {0, vertex::kUv0, gpu::Format::kR16G16Float},              // 4
    {0, vertex::kUv1, gpu::Format::kR16G16Float},              // 5
    {0, vertex::kUv2, gpu::Format::kR16G16Float},              // 6
    {1, vertex::kLayers, gpu::Format::kR32G32Uint},            // 7
    {1, vertex::kOffsets01, gpu::Format::kR32G32B32A32Float},  // 8
    {1, vertex::kOffsets23, gpu::Format::kR32G32B32A32Float},  // 9
};

}  // namespace

bool Describe(course::Program program, gpu::ShaderDesc& vs, gpu::ShaderDesc& ps) {
  const scene_course::Program* p = Get(program);
  if (!p) {
    return false;
  }
  vs = {};
  vs.stage = gpu::ShaderStage::kVertex;
  vs.spirv = p->vertex_spirv;
  vs.spirv_words = p->vertex_words;
  if (draws::camera_relative::PreciseVertices()) {
    // The same, the vertices measured from the main camera.
    const bool two = (program.variant & course::variant::kTwoTextures) != 0;
    auto use = [&](const auto& words) {
      vs.spirv = words;
      vs.spirv_words = std::size(words);
    };
    namespace c = camera_relative;
    switch (program.kind) {
      case course::Kind::kVertexColor:
        two ? use(c::k_vertex_color_two_vert) : use(c::k_vertex_color_one_vert);
        break;
      case course::Kind::kVertexColorWorld:
        two ? use(c::k_vertex_color_world_two_vert) : use(c::k_vertex_color_world_one_vert);
        break;
      case course::Kind::kLitProjected:
        two ? use(c::k_lit_projected_two_vert) : use(c::k_lit_projected_one_vert);
        break;
      case course::Kind::kLitProjectedBump:
        two ? use(c::k_lit_projected_bump_two_vert) : use(c::k_lit_projected_bump_one_vert);
        break;
      default: use(c::k_fog_vert); break;
    }
  }
  // Both bindings always (SceneDraws binds both regions of a course mesh),
  // whichever attributes the program reads. Without merging (Direct3D 9)
  // the meshes have no words region and the SM3 shaders read none of it.
  const bool merging = native::TextureLayers_Merging();
  vs.bindings = {{0, vertex::kBaseStride, false}};
  if (merging) {
    vs.bindings.push_back({1, vertex::kWordStride, false});
  }
  for (uint32_t location = 0; location < std::size(kAttributes); location++) {
    if (p->attributes & (1u << location)) {
      const Attribute& a = kAttributes[location];
      if (a.binding == 1 && !merging) {
        continue;
      }
      vs.attributes.push_back({location, a.binding, a.format, a.offset});
    }
  }
  ps = {};
  ps.stage = gpu::ShaderStage::kPixel;
  ps.spirv = p->pixel_spirv;
  ps.spirv_words = p->pixel_words;
  for (uint32_t i = 0; i < p->texture_count; i++) {
    ps.textures.push_back((p->cube_textures & (1u << i)) ? gpu::ImageType::kCube
                                                          : gpu::ImageType::k2DArray);
  }
  ps.samplers = p->texture_count;
#if defined(_WIN32)
  const char* const* hlsl = ShaderModel3() ? d3d9::scene_course::kHlsl : scene_course::kHlsl;
  vs.hlsl = hlsl[p->vertex_hlsl];
  ps.hlsl = hlsl[p->pixel_hlsl];
#endif
  return true;
}

std::vector<course::Program> CoursePrograms() {
  std::vector<course::Program> out;
  for (const scene_course::Program& p : scene_course::kPrograms) {
    course::Program program{};
    program.kind = p.kind;
    program.variant = p.variant;
    out.push_back(program);
  }
  return out;
}

const char* Name(course::Program program) {
  const scene_course::Program* p = Get(program);
  return p ? p->name : nullptr;
}

bool DescribeFamily(draws::Program family, uint32_t variant, FamilyProgram& program) {
  for (uint32_t i = 0; i < draws::kMaxTextures; i++) {
    program.stages[i] = uint8_t(i);
  }
  switch (family) {
    case draws::Program::kCars: return cars::Describe(variant, program);
    case draws::Program::kShadows: return shadows::Describe(variant, program);
    case draws::Program::kSprites: return sprites::Describe(variant, program);
    case draws::Program::kUi: return ui::Describe(variant, program);
    case draws::Program::kPost: return post::Describe(variant, program);
    default: return false;
  }
}

}  // namespace native::scene_programs
