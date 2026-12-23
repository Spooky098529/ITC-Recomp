// A vertex shader's SPIR-V made to multiply the position it gives by a matrix (a push constant, 64
// bytes at 0, columns): how the VR backend draws a shader's draws for each eye without another
// version of its source.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace gpu::vulkan_vr {

// Empty if it isn't one this knows (gl_Position in a block, floats of 32 bits).
std::vector<uint32_t> AddEyeMatrix(const uint32_t* words, size_t count);

}  // namespace gpu::vulkan_vr
