// The course's model data given back to the system once nothing reads it
// on the CPU (docs/archived_docs/pc-renderer.md, step 2b; done by the vertex arena before
// the replay of 360 commands went): a model's data block (its vertex and
// index data, after the block's header page) has its whole pages dropped at
// the render thread's next frame start, unless the block was freed first
// (memory::FreePhysical). ~100 MB in a race.

#pragma once

#include <cstdint>

namespace native {

// Any thread, after Model::Load and after our meshes have read the model
// (scenery_batches::HandOver): the model's data block given back.
void ModelPages_GiveBackModel(uint32_t model);
// The same for a block of AllocPhysicalEx's, `data` its data (after the
// header page).
void ModelPages_GiveBack(uint32_t data);
// Render thread, at a frame's start: the blocks given since, their pages
// dropped.
void ModelPages_BeginFrame();

}  // namespace native
