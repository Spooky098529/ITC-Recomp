// Diagnostics (--log_constant_churn, docs/shader-rework.md, step 0): how much
// of the constants sent to the GPU each frame differ from the frame before.
// Each draw's four constant blocks (the renderer's draw constants, the
// vertex and pixel shaders' float registers, the bool and loop constants)
// are compared with the same draw's on the frame before (the same pipeline,
// its nth bind in the frame), register by register (16 bytes), and added up
// every 10 s: bytes bound a frame and their share unchanged, changed and new;
// per shader, its registers that never changed, changed in nearly every
// frame, or sometimes. Fed by the keeping backend (native/kept_frame.cpp),
// which sees every bind of the tick's frames and the in-between frames.

#pragma once

#include <cstdint>

namespace gpu {
struct Pipeline;
struct Shader;
}  // namespace gpu

namespace debug {

bool ConstantChurn_On();

// A game shader made: its stage (true: vertex), its GLSL's hash (the file's
// name) and the first float register its block holds.
void ConstantChurn_Shader(const gpu::Shader* shader, bool vertex, uint64_t port_hash,
                          uint32_t float_first);
// A pipeline made from these shaders.
void ConstantChurn_Pipeline(const gpu::Pipeline* pipeline, const gpu::Shader* vertex,
                            const gpu::Shader* pixel);

// A frame begun (kept: an in-between frame drawn from the kept frame).
void ConstantChurn_BeginFrame(bool kept);
// A draw's binds: its four blocks' bytes (null: none) and sizes.
void ConstantChurn_Bind(const gpu::Pipeline* pipeline, const uint8_t* const bytes[4],
                        const uint32_t sizes[4]);

}  // namespace debug
