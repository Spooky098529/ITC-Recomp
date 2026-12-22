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
  // Textures whose contents the backend had already (gpu::ImageDesc::contents).
  uint32_t shared_textures = 0;
  uint32_t shared_buffers = 0;  // D3D9's, held already (BufferDesc::contents)
  int64_t destroy_ns = 0;  // retired textures and arrays destroyed
  int64_t hash_ns = 0;  // hashing textures' memory (first loads and rechecks)
  int64_t mark_ns = 0;  // marking textures memcpy wrote
  int64_t shader_ns = 0;  // shader objects made (the backend's CreateShader)
  uint32_t shaders = 0;
  int64_t compile_ns = 0;  // Direct3D 11: HLSL compiled (in neither cache), part of shader_ns
  uint32_t compiles = 0;
  int64_t pipeline_ns = 0;
  uint32_t pipelines = 0;
  // The scene's meshes made and updated, copied to their buffers
  // (SceneDraws::BeginPacket), D3D9's buffers made at their first draw apart.
  int64_t mesh_ns = 0;
  uint32_t mesh_pieces = 0;
  uint64_t mesh_bytes = 0;
  // Direct3D 9 only: of shader_ns, reading the constants' places from the HLSL.
  int64_t shader_parse_ns = 0;
  int64_t buffer_ns = 0;  // vertex and index buffers made and filled at their first draw
  uint32_t buffers = 0;
  uint64_t buffer_bytes = 0;
  // Direct3D 9 with --log_slow_frames: the draw calls (Draw(Indexed)Primitive),
  // where the driver does the work it put off (shaders translated, managed
  // textures and buffers sent), in time stamp counter ticks: the clock is too
  // slow on Windows XP to read around every draw.
  uint64_t draw_ticks = 0;
  uint32_t draws = 0;
  uint64_t new_shader_ticks = 0;  // of them, the first with a vertex or pixel shader
  uint32_t new_shader_draws = 0;
  uint64_t worst_draw_ticks = 0;  // of the others
  uint64_t bind_ticks = 0;        // the pipelines' shaders, layouts and states set
  uint64_t worst_bind_ticks = 0;
  uint64_t texture_set_ticks = 0;  // textures and samplers set
  int64_t swizzle_ns = 0;  // swizzled views' copies drawn
  uint32_t swizzles = 0;
  // The scene's lists: their draws' programs and textures found or loaded,
  // and their draws made (SceneDraws), all backends.
  // The lists' draws step by step (--log_slow_frames, x86), in the same
  // ticks; a step over half a millisecond is a stall (the thread may have
  // been switched out).
  enum Step { kFind, kPipeline, kState, kConstants, kBuffers, kDraw, kSteps };
  uint64_t step_ticks[kSteps] = {};
  uint64_t step_stall_ticks[kSteps] = {};
  uint32_t step_stalls[kSteps] = {};
  uint64_t stream_ticks = 0;  // of kDraw, D3D9's vertex streams set
  // The draws binding a texture or a mesh nothing drew with before, and the
  // rest, whole.
  uint32_t images_first_drawn = 0;  // counted by the backend (D3D9)
  uint32_t new_texture_draws = 0, new_mesh_draws = 0, old_draws = 0;
  uint64_t new_texture_ticks = 0, new_mesh_ticks = 0, old_ticks = 0;
  int64_t resolve_ns = 0;
  int64_t send_ns = 0;  // textures sent ahead of their draws (gpu::Backend::SendImage)
  int64_t lists_ns = 0;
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
