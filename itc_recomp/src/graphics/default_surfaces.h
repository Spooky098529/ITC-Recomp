// The default render target and depth surface: plain host state in place of
// the device object's slots. VideoOutput::SetUpDisplay
// (src/hooks/video_mode.cpp, MakeDefaultSurfaces) makes both once at boot and hands them here; Device::GetRenderTarget and
// GetDepthStencilSurface (src/graphics/resources.h) give them out. Their
// callers (CameraPass::SetUpSurfaces, DrawOrder::SaveDefaultTargets) run once each at
// boot, after SetUpDisplay and before anything else is bound, when the
// device's slots held these two.

#pragma once

#include <atomic>
#include <cstdint>

namespace graphics {

namespace default_surfaces_detail {
inline std::atomic<uint32_t> g_render_target{0};
inline std::atomic<uint32_t> g_depth_surface{0};
}  // namespace default_surfaces_detail

// The surfaces' addresses (0 when none was made). No reference is taken.
inline void SetDefaultRenderTarget(uint32_t surface) {
  default_surfaces_detail::g_render_target.store(surface, std::memory_order_release);
}
inline void SetDefaultDepthSurface(uint32_t surface) {
  default_surfaces_detail::g_depth_surface.store(surface, std::memory_order_release);
}
inline uint32_t DefaultRenderTarget() {
  return default_surfaces_detail::g_render_target.load(std::memory_order_acquire);
}
inline uint32_t DefaultDepthSurface() {
  return default_surfaces_detail::g_depth_surface.load(std::memory_order_acquire);
}

}  // namespace graphics
