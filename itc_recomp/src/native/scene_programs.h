// The course's programs (docs/shader-rework.md, step 3): our hand-written
// course shaders (native/glsl/scene/course_*, compiled by compile_scene.py
// into generated_scene_course.h) by kind and variant (draws/course.h). The
// game thread picks a draw's (course::ProgramOfPair); the render thread
// makes its shaders from Describe.

#pragma once

#include "draws/course.h"
#include "gpu/types.h"

namespace native::scene_programs {

// The program's two shaders for Backend::CreateShader: the vertex input
// (one binding of draws::course::vertex::kStride, the attributes it reads
// at their locations and formats), the pixel textures' types (course.h's
// TexturesOf) and samplers. false: no such program compiled.
bool Describe(draws::course::Program program, gpu::ShaderDesc& vertex, gpu::ShaderDesc& pixel);

// "<vertex shader> + <pixel shader> (pairs ...)", for logs; null when no
// such program.
const char* Name(draws::course::Program program);

}  // namespace native::scene_programs
