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
// 3D one, or its class's array is full) and its layer in that class's array,
// the object counted as used until TextureLayers_Release. Main thread. A
// material whose texture gets no class isn't merged: it draws alone with its
// own texture (scenery_lists/model_draws.cpp).
uint32_t TextureLayers_Acquire(uint32_t texture, uint32_t& layer);

// Whether the course's materials are merged at all: not with the Direct3D 9
// renderer (the renderer setting), which has no texture arrays. Then every
// material draws alone, no groups are made, and the course's meshes have no
// group index regions and no layer words (draws/course_meshes.h). Any thread.
bool TextureLayers_Merging();
void TextureLayers_Release(uint32_t texture);

// The layers an array may have (the backend's MaxArrayLayers: 2048 at
// D3D11's feature level 11, 512 at 10; 0: no cap): no texture gets a layer
// at or past it. Any thread (LayerArrays::Init sets it).
void TextureLayers_SetMaxLayers(uint32_t layers);
// Class `id` capped at `layers` (its array couldn't grow past them): no new
// texture gets a layer at or past them; UINT32_MAX lifts the cap (the Grow
// tried again). Any thread.
void TextureLayers_LimitClass(uint32_t id, uint32_t layers);

// Render thread: the class's texture objects by layer (0: a free layer) and
// a number that changes whenever they do (start it at 0: the first call
// fills `textures`); false for a class that isn't there.
bool TextureLayers_Class(uint32_t id, uint64_t& generation, std::vector<uint32_t>& textures);

}  // namespace native
