// The mods' options (mods/overlay.h) drawn over the finished frame, with the UI's
// own textured program (draws/ui/ui.h), so every backend draws it alike. Render
// thread.

#pragma once

#include <cstdint>
#include <vector>

#include "gpu/backend.h"
#include "mods/overlay.h"

namespace native {

class OverlayDraw {
 public:
  // Over `frame`, a color target of `format` with one sample, whose top-left `size`
  // is shown: outside a pass. `slot`: the frame's, of `slots`.
  void Draw(gpu::Backend& backend, gpu::Image* frame, gpu::Format format, gpu::Extent2D size,
            uint32_t slot, uint32_t slots, const mods::overlay::Picture& picture);

 private:
  bool Make(gpu::Backend& backend, gpu::Format format);
  // A frame slot's buffers: vertices, then indices.
  struct Slot {
    gpu::Buffer* staging = nullptr;
    gpu::Buffer* mesh = nullptr;
    uint64_t bytes = 0;
  };
  bool made_ = false, failed_ = false;
  gpu::Pipeline* pipeline_ = nullptr;
  gpu::Shader* pixel_ = nullptr;
  gpu::View* view_ = nullptr;
  gpu::Sampler* sampler_ = nullptr;
  gpu::Block* screen_ = nullptr;
  gpu::Extent2D screen_size_{};
  std::vector<Slot> slots_;
};

}  // namespace native
