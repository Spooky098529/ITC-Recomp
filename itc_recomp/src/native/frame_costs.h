// Diagnostics: what a frame spent on work that comes and goes (texture
// loads, shader objects and pipelines made), timed only when that
// work happens, so a slow frame can say what made it slow. Render thread
// only; the renderer logs and resets it each present.

#pragma once

#include <chrono>
#include <cstdint>

#include "base/log.h"

namespace native {

struct FrameCosts {
  int64_t texture_ns = 0;
  uint32_t textures = 0;
  uint64_t texture_bytes = 0;
  // Where a streamed area's textures were loaded, and what else each costs
  // (--log_slow_frames' "streaming frame" lines).
  int64_t preload_ns = 0;  // TextureCache::ProcessXprs
  uint32_t preload_textures = 0;
  uint32_t converted_textures = 0;  // converted already on the loading thread
  uint64_t preload_bytes = 0;
  int64_t layer_ns = 0;  // LayerArrays::View's walks (loads, copies and grows in them)
  uint32_t layer_textures = 0, layer_copies = 0, layer_grown = 0;
  uint64_t layer_bytes = 0;
  int64_t create_ns = 0;  // textures' images made
  uint32_t creates = 0;
  int64_t destroy_ns = 0;  // retired textures and arrays destroyed
  int64_t hash_ns = 0;  // hashing textures' memory (first loads and rechecks)
  int64_t mark_ns = 0;  // marking textures memcpy wrote
  int64_t shader_ns = 0;  // shader objects made (the backend's CreateShader)
  uint32_t shaders = 0;
  int64_t compile_ns = 0;  // Direct3D 11: HLSL compiled (in neither cache), part of shader_ns
  uint32_t compiles = 0;
  int64_t pipeline_ns = 0;
  uint32_t pipelines = 0;
};

inline FrameCosts g_frame_costs;

// Adds the time from construction to destruction to `ns`, when info
// logging is on (nothing else reads it).
class ScopedCost {
 public:
  explicit ScopedCost(int64_t& ns) : ns_(ns), timed_(base::InfoLogEnabled()) {
    if (timed_) {
      start_ = std::chrono::steady_clock::now();
    }
  }
  ~ScopedCost() {
    if (timed_) {
      ns_ += std::chrono::duration_cast<std::chrono::nanoseconds>(
                 std::chrono::steady_clock::now() - start_)
                 .count();
    }
  }

 private:
  int64_t& ns_;
  bool timed_;
  std::chrono::steady_clock::time_point start_;
};

}  // namespace native
