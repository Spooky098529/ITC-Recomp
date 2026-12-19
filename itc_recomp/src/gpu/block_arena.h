// Uniform blocks kept on the GPU (docs/archived_docs/shader-rework.md, "Step 2's design")
// for a backend that binds the four blocks as offsets into one buffer
// described once (Vulkan's dynamic uniform buffers): every block is a slot
// in one host-visible arena. A block that changes has a slot for each frame
// in flight and one more; an update writes the next one (the GPU may still
// read the last), so a block that doesn't change is never written again.
// The backend's thread.

#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>

#include "gpu/backend.h"

namespace gpu {

class BlockArena {
 public:
  // `backend` binds with BindResources (offsets into the arena; sizes and
  // sources unused); `alignment` its offsets' alignment.
  bool Init(Backend& backend, uint32_t alignment, uint32_t frames_in_flight);
  void Shutdown();
  // After the backend's wait for the frame slot, before the frame's updates.
  void BeginFrame() { frame_++; }
  Block* Create(uint32_t size, const void* initial, bool changes);
  void Update(Block* block, const void* data, uint32_t size);
  void Destroy(Block* block);
  void Bind(Pipeline* pipeline, TextureSet* vertex, TextureSet* pixel, Block* const blocks[4]);

 private:
  struct Object {
    uint32_t size = 0, stride = 0, slots = 1, slot = 0;
    uint64_t first = 0;    // the arena offset of slot 0
    uint64_t updated = 0;  // the frame of the last update
  };
  bool Allocate(uint64_t bytes, uint64_t& offset);

  Backend* backend_ = nullptr;
  Buffer* arena_ = nullptr;
  uint8_t* mapped_ = nullptr;
  // used_: the end of what was ever handed out (the high-water mark, as
  // freed ranges are reused, never given back); live_: the blocks' slots
  // now. Both reported to native::gpu_memory for the log.
  uint64_t size_ = 0, used_ = 0, live_ = 0;
  uint32_t alignment_ = 256, frames_in_flight_ = 2;
  uint64_t frame_ = 1;
  // Freed ranges by size, each with the frame it was freed in (reused once
  // the frames in flight are past it).
  struct Freed {
    uint64_t offset, frame;
  };
  std::unordered_map<uint64_t, std::vector<Freed>> freed_;
  bool logged_twice_ = false;
};

}  // namespace gpu
