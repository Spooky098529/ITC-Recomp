// See block_arena.h.

#include "gpu/block_arena.h"

#include <algorithm>
#include <cstring>

#include "base/log.h"
#include "native/gpu_memory.h"

namespace gpu {

namespace {

// The arena: blocks' slots, then one block's range of slack (each binding
// describes kMaxBlockSize bytes from its offset).
constexpr uint64_t kArenaBytes = 16ull << 20;

}  // namespace

bool BlockArena::Init(Backend& backend, uint32_t alignment, uint32_t frames_in_flight) {
  backend_ = &backend;
  alignment_ = std::max<uint32_t>(alignment, 16);
  frames_in_flight_ = frames_in_flight;
  size_ = kArenaBytes;
  BufferDesc desc;
  desc.size = size_ + Backend::kMaxBlockSize;
  desc.usage = kBufferUniform;
  desc.host_visible = true;
  arena_ = backend.CreateBuffer(desc);
  if (!arena_) {
    ITC_LOG_ERROR("native renderer: the blocks' arena ({} bytes) wasn't made", desc.size);
    return false;
  }
  native::gpu_memory::Allocated(native::gpu_memory::Kind::kBlockArena,
                                backend.MemorySize(arena_));
  mapped_ = backend.Mapped(arena_);
  std::memset(mapped_, 0, desc.size);
  const uint32_t ranges[4] = {Backend::kMaxBlockSize, Backend::kMaxBlockSize,
                              Backend::kMaxBlockSize, Backend::kMaxBlockSize};
  if (!backend.DescribeConstants(arena_, ranges)) {
    ITC_LOG_ERROR("native renderer: the blocks' arena wasn't described");
    return false;
  }
  used_ = alignment_;  // offset 0: what a missing block binds (zeros)
  live_ = 0;
  native::gpu_memory::BlockArenaUse(live_, used_);
  return true;
}

void BlockArena::Shutdown() {
  if (arena_) {
    native::gpu_memory::Freed(native::gpu_memory::Kind::kBlockArena,
                              backend_->MemorySize(arena_));
    native::gpu_memory::BlockArenaUse(0, 0);
    backend_->DestroyBuffer(arena_);
    arena_ = nullptr;
  }
}

bool BlockArena::Allocate(uint64_t bytes, uint64_t& offset) {
  if (auto it = freed_.find(bytes); it != freed_.end()) {
    std::vector<Freed>& list = it->second;
    for (size_t i = 0; i < list.size(); i++) {
      if (list[i].frame + frames_in_flight_ < frame_) {
        offset = list[i].offset;
        list[i] = list.back();
        list.pop_back();
        return true;
      }
    }
  }
  if (used_ + bytes > size_) {
    return false;
  }
  offset = used_;
  used_ += bytes;
  return true;
}

Block* BlockArena::Create(uint32_t size, const void* initial, bool changes) {
  if (!arena_ || !size || size > Backend::kMaxBlockSize) {
    return nullptr;
  }
  auto* o = new Object;
  o->size = size;
  o->stride = (size + alignment_ - 1) / alignment_ * alignment_;
  o->slots = changes ? frames_in_flight_ + 1 : 1;
  if (!Allocate(uint64_t(o->stride) * o->slots, o->first)) {
    ITC_LOG_ERROR("native renderer: the blocks' arena is full ({} bytes)", size_);
    delete o;
    return nullptr;
  }
  uint8_t* at = mapped_ + o->first;
  if (initial) {
    std::memcpy(at, initial, size);
    std::memset(at + size, 0, o->stride - size);
  } else {
    std::memset(at, 0, o->stride);
  }
  o->updated = frame_;
  live_ += uint64_t(o->stride) * o->slots;
  native::gpu_memory::BlockArenaUse(live_, used_);
  return reinterpret_cast<Block*>(o);
}

void BlockArena::Update(Block* block, const void* data, uint32_t size) {
  if (!block) {
    return;
  }
  Object& o = *reinterpret_cast<Object*>(block);
  size = std::min(size, o.size);
  if (o.slots > 1 && o.updated != frame_) {
    o.slot = (o.slot + 1) % o.slots;
  } else if (!logged_twice_) {
    // A second update in one frame (or one to a block made unchanging) is
    // written in place: draws of this frame recorded before it read it too.
    logged_twice_ = true;
    ITC_LOG_WARN("native renderer: a block was updated twice in a frame, or made unchanging");
  }
  o.updated = frame_;
  std::memcpy(mapped_ + o.first + uint64_t(o.slot) * o.stride, data, size);
}

void BlockArena::Destroy(Block* block) {
  if (!block) {
    return;
  }
  Object* o = reinterpret_cast<Object*>(block);
  freed_[uint64_t(o->stride) * o->slots].push_back({o->first, frame_});
  live_ -= uint64_t(o->stride) * o->slots;
  native::gpu_memory::BlockArenaUse(live_, used_);
  delete o;
}

void BlockArena::Bind(Pipeline* pipeline, TextureSet* vertex, TextureSet* pixel,
                      Block* const blocks[4]) {
  uint32_t offsets[4];
  for (int i = 0; i < 4; i++) {
    const Object* o = reinterpret_cast<const Object*>(blocks[i]);
    offsets[i] = o ? uint32_t(o->first + uint64_t(o->slot) * o->stride) : 0;
  }
  backend_->BindResources(pipeline, vertex, pixel, arena_, offsets, nullptr, nullptr);
}

}  // namespace gpu
