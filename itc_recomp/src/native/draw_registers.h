// The host viewport our lists' passes draw with (docs/archived_docs/pc-renderer.md, step
// 3), from the renderer's own state (render/state.h).

#pragma once

#include <cstdint>

namespace render {
struct Viewport;
}

namespace native {

struct HostViewportInfo {
  uint32_t offset[2], extent[2];
  float z_min, z_max;
  float ndc_scale[3], ndc_offset[3];
};

// The host viewport (integer pixels, unscaled) and how the shaders rescale
// positions into it (ndc_scale, ndc_offset), from D3D's viewport (clamped to
// the target) and the ViewportEnable and HalfPixelOffset render states:
// origin top left, 8192 pixels at most, D3D's clip space, Z neither
// converted nor written by pixel shaders.
HostViewportInfo HostViewport(const render::Viewport& viewport, bool viewport_enable,
                                     bool half_pixel_offset);

}  // namespace native
