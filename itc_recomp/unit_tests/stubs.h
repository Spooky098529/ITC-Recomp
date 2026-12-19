// The unit tests' stubs and the wrapped ground (stubs.cpp; docs/archived_docs/unit-tests.md).

#pragma once

#include <cstdint>

namespace unit_tests {

// Stops the program, naming what a test reached outside the closure.
[[noreturn]] void Reached(const char* what);

// The ground under the cars (the wrapped ground callback): unset, the game's
// own answer for a track position of 0 (flat at y = 0, normal up, surface
// 0); set, the plane through (0, height, 0) with the normal (nx, ny, nz)
// (unit length, ny > 0) and the surface bits given (masked as the game's
// callback masks them, & 0x80FFFFFF).
struct GroundPlane {
  bool set = false;
  float nx = 0.0f, ny = 1.0f, nz = 0.0f;
  float height = 0.0f;
  uint32_t surface = 0;
};
void SetGroundPlane(const GroundPlane& plane);
const GroundPlane& CurrentGroundPlane();
// Back to the game's flat ground (every test starts with it).
void ResetGround();

}  // namespace unit_tests
