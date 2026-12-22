// The post effects' and screen rectangles' programs on the render thread
// (docs/archived_docs/shader-rework.md, step 4; docs/archived_docs/shader-rework-step4-post.md):
// draws::Program::kPost draws' Draw::variant (a draws::post::Kind) to their
// shaders, from native/generated_scene_post.h (compile_scene.py, with
// native/glsl/scene/systems/post.py).

#include <iterator>

#include "draws/post/post.h"
#include "native/scene_programs.h"

#include "native/generated_scene_post.h"
#include "native/generated_scene_post_hlsl.h"
#if defined(_WIN32)
#include "native/d3d9_shaders/sm3_scene_post.h"
#include "native/dx9_ff_shaders/ff_bytecode.h"
#endif

namespace native::scene_programs::post {

namespace {

namespace P = draws::post;
namespace vertex = draws::post::vertex;

constexpr const scene_post::Program* Get(uint32_t variant) {
  for (const scene_post::Program& p : scene_post::kPrograms) {
    if (p.variant == variant) {
      return &p;
    }
  }
  return nullptr;
}

constexpr bool AllCompiled() {
  for (uint32_t kind = 1; kind < P::kKindCount; kind++) {
    if (!Get(kind)) {
      return false;
    }
  }
  return true;
}
static_assert(AllCompiled(), "draws/post/post.h's kinds differ from generated_scene_post.h's "
                             "(run native/glsl/scene/compile_scene.py post)");

struct Attribute {
  uint32_t offset;
  gpu::Format format;
};
constexpr Attribute kAttributes[] = {
    {vertex::kPosition, gpu::Format::kR32G32B32A32Float},  // 0
    {vertex::kColor, gpu::Format::kR32G32B32A32Float},     // 1
    {vertex::kUv, gpu::Format::kR32G32Float},              // 2
};

}  // namespace

bool Describe(uint32_t variant, FamilyProgram& program) {
  const scene_post::Program* p = Get(variant);
  if (!p) {
    return false;
  }
#if defined(_WIN32)
  FillShaders(*p, ShaderModel3() ? d3d9::scene_post::kHlsl : scene_post::kHlsl, program);
  if (FfShaders() &&
      !FillFfShaders(dx9_ff::kPost, variant, program.vertex, program.pixel)) {
    return false;
  }
#else
  FillShaders(*p, nullptr, program);
#endif
  program.vertex.bindings = {{0, vertex::kStride, false}};
  for (uint32_t location = 0; location < std::size(kAttributes); location++) {
    if (p->attributes & (1u << location)) {
      program.vertex.attributes.push_back(
          {location, 0, kAttributes[location].format, kAttributes[location].offset});
    }
  }
  // The glow's add samples the game's stages 0 and 2 (bindings 0 and 1).
  if (variant == P::kGlowAdd) {
    program.stages[1] = 2;
  }
  program.texture_scales_block = int8_t(P::kTextureScalesBlock);
  return true;
}

}  // namespace native::scene_programs::post
