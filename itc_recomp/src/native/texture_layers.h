// The texture arrays merged course draws read (docs/scenery-batches.md,
// "Merged objects"): textures of one class (format, size, levels and
// swizzle: their fetch words but the address) are layers of one array, and
// each joined material's vertices carry its textures' layers
// (scenery_lists/batches.h). The game side gives each texture object a
// class and a layer when a shape's groups are made (main thread); the
// renderer fills each class's array from the textures by layer (render
// thread, LayerArrays).

#pragma once

#include <cstdint>
#include <vector>

namespace native {

// A texture object's class (1 on, 0 if it has none: no texture, a cube or
// 3D one) and its layer in that class's array, the object counted as used
// until TextureLayers_Release. Main thread.
uint32_t TextureLayers_Acquire(uint32_t texture, uint32_t& layer);
void TextureLayers_Release(uint32_t texture);

// Render thread: the class's texture objects by layer (0: a free layer) and
// a number that changes whenever they do (start it at 0: the first call
// fills `textures`); false for a class that isn't there.
bool TextureLayers_Class(uint32_t id, uint64_t& generation, std::vector<uint32_t>& textures);

}  // namespace native
