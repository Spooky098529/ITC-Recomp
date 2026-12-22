// The course's programs (docs/archived_docs/shader-rework.md, step 3): our hand-written
// course shaders (native/glsl/scene/course_*, compiled by compile_scene.py
// into generated_scene_course.h) by kind and variant (draws/course.h). The
// game thread picks a draw's (course::ProgramOfPair); the render thread
// makes its shaders from Describe.

#pragma once

#include "draws/course.h"
#include "draws/draws.h"
#include "gpu/types.h"

namespace native::scene_programs {

// The shaders handed to Backend::CreateShader as HLSL (ShaderDesc::hlsl) are
// the shader model 3 set (src/native/d3d9_shaders/, docs/d3d9-shaders.md)
// rather than the D3D11 one: on when the D3D9 backend runs (Renderer::Init,
// before any shader is made). Only one backend runs at a time.
void SetShaderModel3(bool on);
bool ShaderModel3();
// The same for the dx9_ff backend's (src/native/dx9_ff_shaders/,
// docs/dx9-ff-backend.md): then ShaderDesc::hlsl is a shader's name.
void SetFfShaders(bool on);
bool FfShaders();

// The program's two shaders for Backend::CreateShader: the vertex input
// (two bindings, draws::course::vertex's regions: kBaseStride and
// kWordStride; the attributes it reads at their locations and formats), the pixel textures' types (course.h's
// TexturesOf) and samplers. false: no such program compiled.
bool Describe(draws::course::Program program, gpu::ShaderDesc& vertex, gpu::ShaderDesc& pixel);

// Every course program compiled.
std::vector<draws::course::Program> CoursePrograms();

// "<vertex shader> + <pixel shader> (pairs ...)", for logs; null when no
// such program.
const char* Name(draws::course::Program program);

// --- Step 4's families (docs/archived_docs/shader-rework.md, "Step 4's groundwork") ---
// A program of a family other than the test's and the course's: its two
// shaders for Backend::CreateShader (the vertex input's bindings and
// attributes, the pixel textures' types and samplers), each pixel texture
// binding's game sampler stage (its fetch words' stage for
// render::TextureFetchWords; set to the binding's number before Describe)
// and a name for logs.
struct FamilyProgram {
  gpu::ShaderDesc vertex, pixel;
  uint8_t stages[draws::kMaxTextures] = {};
  const char* name = nullptr;
  // A block binding (0-3) SceneDraws fills with each pixel texture's reader
  // scale (TextureCache::ReaderScale: how a resolved image is kept; a float
  // a binding, in vec4 slots 0-2), in place of the draw's own; -1 none.
  int8_t texture_scales_block = -1;
};
// The families' variants are all below this (the largest, the cars', is 0x121).
constexpr uint32_t kVariantLimit = 0x200;
// Each system's, in native/scene/<system>.cpp: the program `variant`
// (draws::Draw::variant) of its family; false: none such.
namespace cars {
bool Describe(uint32_t variant, FamilyProgram& program);
}
namespace shadows {
bool Describe(uint32_t variant, FamilyProgram& program);
}
namespace sprites {
bool Describe(uint32_t variant, FamilyProgram& program);
}
namespace ui {
bool Describe(uint32_t variant, FamilyProgram& program);
}
namespace post {
bool Describe(uint32_t variant, FamilyProgram& program);
}
// A generated program's (native/generated_scene_<system>.h's kPrograms
// entry, `hlsl` its kHlsl; compile_scene.py) shaders, pixel textures and
// samplers (a sampler a texture) and name into `program`. The vertex input
// (bindings, and attributes at the locations p.attributes reads) is the
// system's to add.
template <class GeneratedProgram>
void FillShaders(const GeneratedProgram& p, const char* const* hlsl, FamilyProgram& program) {
  gpu::ShaderDesc& vs = program.vertex;
  gpu::ShaderDesc& ps = program.pixel;
  vs = {};
  vs.stage = gpu::ShaderStage::kVertex;
  vs.spirv = p.vertex_spirv;
  vs.spirv_words = p.vertex_words;
  ps = {};
  ps.stage = gpu::ShaderStage::kPixel;
  ps.spirv = p.pixel_spirv;
  ps.spirv_words = p.pixel_words;
  for (uint32_t i = 0; i < p.texture_count; i++) {
    ps.textures.push_back((p.cube_textures & (1u << i))       ? gpu::ImageType::kCube
                          : (p.plain_2d_textures & (1u << i)) ? gpu::ImageType::k2D
                                                              : gpu::ImageType::k2DArray);
  }
  ps.samplers = p.texture_count;
  if (hlsl) {
    vs.hlsl = hlsl[p.vertex_hlsl];
    ps.hlsl = hlsl[p.pixel_hlsl];
  }
  program.name = p.name;
}

#if defined(_WIN32)
// The dx9_ff shaders' names by a program's variant (ff_bytecode.h's `table`)
// into its descriptions; false: that renderer doesn't draw it.
template <class Table>
bool FillFfShaders(const Table& table, uint32_t key, gpu::ShaderDesc& vs, gpu::ShaderDesc& ps) {
  for (const auto& p : table) {
    if (p.key == key) {
      vs.hlsl = p.vertex;
      ps.hlsl = p.pixel;
      return true;
    }
  }
  return false;
}
#endif

// The family's Describe (false for kTest, kCourse and unknown families).
bool DescribeFamily(draws::Program family, uint32_t variant, FamilyProgram& program);

}  // namespace native::scene_programs
