// The course's programs (docs/shader-rework.md, step 3): our scene versions
// of the course's shader pairs, the game's hand-written course shaders
// reading draws/course.h's uniform blocks and typed vertex inputs
// (native/glsl/scene/compile_scene.py, generated_scene_course.h). A merged
// course group picks its program from the pair the replay would draw it
// with (Find), fills draws::Draw::textures in the program's binding order
// (TexturesOf), and the render thread makes its shaders from Describe.

#pragma once

#include <cstdint>

#include "draws/draws.h"
#include "gpu/types.h"

namespace native::scene_programs {

// The program standing in for the replay's pair: its vertex and pixel
// shaders' port hashes (as FindLayerShader takes them). kCount: none (the
// group stays with the replay).
draws::Program Find(uint64_t vertex_port_hash, uint64_t pixel_port_hash);

// The bridge while the program is picked from the shader objects the game
// sets (docs/shader-rework.md, step 3): the render thread's shader lookup
// tells which pair of shader objects is which pair of ports (Learn); the
// game thread asks by the objects (Learned: kCount until the replay has
// drawn with them once, so the first draws stay with the replay). Any
// thread.
void Learn(uint32_t vertex_object, uint32_t pixel_object, uint64_t vertex_port_hash,
           uint64_t pixel_port_hash);
draws::Program Learned(uint32_t vertex_object, uint32_t pixel_object);

// Whether the program is one of the course's.
bool IsCourse(draws::Program program);

// A program's pixel textures in binding order: draws::Draw::textures[i] is
// the texture the game binds at sampler stage stages[i] (stages 0 and 1 a
// layer class's array, sampled at the vertex's layers; the others a game
// texture's layer 0, or a cube map where cube's bit i is set).
struct Textures {
  uint32_t count = 0;
  uint8_t stages[draws::kMaxTextures] = {};
  uint16_t cube = 0;
};
Textures TexturesOf(draws::Program program);

// The program's two shaders for Backend::CreateShader: the vertex input
// (one binding of draws::course::vertex::kStride, the attributes it reads
// at their locations and formats), the pixel textures' types and samplers.
// false: not a course program.
bool Describe(draws::Program program, gpu::ShaderDesc& vertex, gpu::ShaderDesc& pixel);

// "vs_<hash> + ps_<hash>", for logs; null when not a course program.
const char* Name(draws::Program program);

}  // namespace native::scene_programs
