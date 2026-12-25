// Places measured from the main camera (docs/camera-relative.md), for a
// renderer that supports precise vertices
// (gpu::Backend::SupportsPreciseVertices): a float far from the map's middle
// is a millimeter coarse, the same place measured from the camera isn't.
//
// The world's value is never changed: these return a second one beside it,
// used only for drawing. Without PreciseVertices neither made nor used.

#pragma once

#include <array>
#include <atomic>

namespace draws::camera_relative {

// The main camera's place in the world, unrounded.
struct Camera {
  double x = 0.0, y = 0.0, z = 0.0;
};

using Point = std::array<float, 3>;
using Matrix = std::array<float, 16>;  // row vectors: the place in 12 to 14

// `world` (x, y, z) from the camera. Subtracted in doubles, rounded once.
inline Point Relative(const float world[3], const Camera& camera) {
  return {float(double(world[0]) - camera.x), float(double(world[1]) - camera.y),
          float(double(world[2]) - camera.z)};
}

// The camera's place as two floats a coordinate, for a shader: the nearest
// float, then what it leaves.
struct TwoFloats {
  Point coarse, rest;
};
inline TwoFloats Split(const Camera& c) {
  const Point coarse = {float(c.x), float(c.y), float(c.z)};
  return {coarse,
          {float(c.x - double(coarse[0])), float(c.y - double(coarse[1])),
           float(c.z - double(coarse[2]))}};
}

// An object's world matrix, placed from the camera; its turn and scale as they are.
inline Matrix Relative(const Matrix& world, const Camera& camera) {
  Matrix out = world;
  const Point place = Relative(&world[12], camera);
  out[12] = place[0], out[13] = place[1], out[14] = place[2];
  return out;
}

#if defined(ITC_ENHANCED_RENDERING)
namespace internal {
inline std::atomic<bool> supported{false};
}
// The renderer's answer, given once when it starts.
inline void SetPreciseVertices(bool supports) {
  internal::supported.store(supports, std::memory_order_relaxed);
}
// Whether what's handed over is measured from the camera; false: from the map's middle, as ever.
inline bool PreciseVertices() { return internal::supported.load(std::memory_order_relaxed); }
#else
constexpr bool PreciseVertices() { return false; }
#endif

}  // namespace draws::camera_relative
