// Running totals of what the native renderer holds on the GPU: memory by
// what it's for, and the counts of other objects that take driver memory.
// Counted always (these are made rarely), logged every 5 s with
// --log_gpu_memory or --log_memory_use (Renderer::LogStats, Describe in
// renderer.cpp), to find what grows from race to race.
//
// The kinds before kStaging are the GPU's own memory (device-local on
// Vulkan, D3D11_USAGE_DEFAULT on D3D11); kStaging and kBlockArena are
// memory the CPU writes (host-visible: GTT on Vulkan, system memory on
// D3D11), totaled apart. Sizes are the backend's MemorySize: Vulkan's
// allocation sizes, D3D11's computed from the format, levels and layers.

#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <string>

namespace native::gpu_memory {

enum class Kind {
  kTexture,       // textures loaded from guest memory
  kResolved,      // resolve destinations (textures drawn into)
  kImage,         // Passes::State::CreateImage: targets, dummies, the shown frame
  kLayerArray,    // the course's texture layer arrays (native/layer_arrays.cpp)
  kMeshVertices,  // scene meshes' vertex buffers (native/scene_draws.cpp)
  kMeshIndices,   // scene meshes' index buffers
  kFrameMeshes,   // a packet's frame meshes (vertices and indices in one buffer)
  kSwapchain,     // the swapchain's images (made by the window system)
  kOther,         // the gamma table, the movies' staging
  // Host-visible from here (not counted in the GPU total).
  kStaging,       // texture upload staging buffers
  kBlockArena,    // the uniform blocks' arena (Vulkan, gpu/block_arena.h)
  kCount
};

// Whether a kind is memory the CPU writes (GTT or system memory), totaled
// apart from the GPU's own.
constexpr bool HostVisible(Kind kind) {
  return kind == Kind::kStaging || kind == Kind::kBlockArena;
}

enum class Object {
  kImageView,       // textures' swizzled views and attachment views
  kSampler,
  kDescriptorPool,
  kPipeline,
  kCount
};

struct Totals {
  std::array<std::atomic<int64_t>, size_t(Kind::kCount)> bytes{};
  std::array<std::atomic<int64_t>, size_t(Kind::kCount)> allocations{};
  std::array<std::atomic<int64_t>, size_t(Object::kCount)> objects{};
  // The block arena's use (BlockArenaUse): its blocks' slots now, and the
  // most of it ever handed out (its high-water mark).
  std::atomic<int64_t> block_arena_live{0}, block_arena_most{0};
};

inline Totals& Get() {
  static Totals totals;
  return totals;
}

inline void Allocated(Kind kind, uint64_t bytes) {
  Get().bytes[size_t(kind)].fetch_add(int64_t(bytes), std::memory_order_relaxed);
  Get().allocations[size_t(kind)].fetch_add(1, std::memory_order_relaxed);
}

inline void Freed(Kind kind, uint64_t bytes) {
  Get().bytes[size_t(kind)].fetch_sub(int64_t(bytes), std::memory_order_relaxed);
  Get().allocations[size_t(kind)].fetch_sub(1, std::memory_order_relaxed);
}

inline void Created(Object object, int64_t count = 1) {
  Get().objects[size_t(object)].fetch_add(count, std::memory_order_relaxed);
}

// The block arena's bytes in use by blocks now and the most handed out so
// far (the arena itself is Allocated as kBlockArena).
inline void BlockArenaUse(uint64_t live, uint64_t most) {
  Get().block_arena_live.store(int64_t(live), std::memory_order_relaxed);
  Get().block_arena_most.store(int64_t(most), std::memory_order_relaxed);
}

// "GPU 312.4 MB: textures 136.0 MB (1203); ...; host-visible 80.0 MB: ..."
// for the log.
std::string Describe();

}  // namespace native::gpu_memory
