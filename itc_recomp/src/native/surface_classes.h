#pragma once

#include <cstdint>

// Which player setting sets a surface's target's resolution scale
// (docs/settings.md: shadow_resolution and reflection_resolution). The
// camera code marks the surfaces it makes for the shadow and reflection
// passes (cameras/cameras.cpp SetUpSurfaces, and the ground shadows'
// TargetFilter in post_effects/post_effects.cpp); everything else draws at
// the frame's scale. Read by the renderer when it makes a surface's target
// (native/passes.cpp), so a surface is marked before it's drawn into.
namespace native {

enum class SurfaceClass : uint8_t {
  kFrame,       // the frame's scale
  kShadow,      // shadow_resolution
  kReflection,  // reflection_resolution
};

// `surface` is the surface object's address, as graphics::CreateSurface
// returns it. Called from the game thread.
void SetSurfaceClass(uint32_t surface, SurfaceClass surface_class);

}  // namespace native
