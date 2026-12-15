#pragma once

// The D3D11 backend's shaders compiled before the game starts (Windows only;
// docs/d3d11-backend.md, "Compiling the shaders at start-up"): D3DCompile
// takes up to a second a shader on slow CPUs, so compiling at first use
// stalls the game for seconds, and each new build's HLSL misses the disk
// cache. A list of the shaders used (names that stay the same across
// builds, with their profile and defines) is kept in the disk cache and
// built in (a starter list); at start-up, those missing from the cache are
// compiled on every core, with a console window showing the progress.

#if defined(_WIN32)

namespace gpu::d3d11 {
class Backend;
}

namespace native {

// From main, before the window: with --renderer=d3d11 and the disk cache,
// the listed shaders the cache lacks are compiled into it.
void PrecompileD3d11Shaders();

// The backend's shaders used are added to the list (renderer.cpp).
void ListD3d11Shaders(gpu::d3d11::Backend& backend);

}  // namespace native

#endif
