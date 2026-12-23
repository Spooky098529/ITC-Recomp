// The 3D view an upscaler works on, as Passes sees it: the ray tracing renderer's scene
// (rt_scene.h) or the enhanced one's (upscale_scene.h). Render thread.

#pragma once

#include <cstdint>

#include "gpu/backend.h"

namespace native {

class MainView {
 public:
  virtual ~MainView() = default;
  // Whether the 3D view is copied to a texture that's then drawn into the frame (the menus').
  virtual bool ViewIsCopied() const = 0;
  // Whether a surface the game draws to (its address) is this frame's 3D view's.
  virtual bool IsMainView(uint32_t surface) const = 0;
  // Before the frame's packet: how far this frame's view is moved, in its pixels (y down).
  // Upscaling() after it: the view is moved so, and `run` has what the upscaler asks.
  virtual void Jitter(float x, float y) = 0;
  // The upscaler turned off: the view stays where it is again.
  virtual void StopUpscaling() = 0;
  virtual bool Upscaling() const = 0;
  virtual void DescribeCamera(gpu::Backend::UpscaleRun& run) const = 0;
};

}  // namespace native
