// draws/camera_relative.h: places measured from the camera.

#include "draws/camera_relative.h"
#include "framework.h"

namespace {
using namespace draws::camera_relative;

TEST(camera_relative_point_far_out) {
  // 9.3 km out, where a float steps by about a millimeter: the camera's part
  // of a millimeter isn't lost.
  const float world[3] = {-9320.5f, 12.25f, 4100.0f};
  const Camera camera{-9320.4997, 11.0, 4099.9999};
  const Point p = Relative(world, camera);
  CHECK_NEAR(double(p[0]), -0.0003, 1e-9, "x");
  CHECK_NEAR(double(p[1]), 1.25, 1e-9, "y");
  CHECK_NEAR(double(p[2]), 0.0001, 1e-9, "z");
}

TEST(camera_relative_matrix_keeps_turn_and_world) {
  const Matrix world = {0, 0, -1, 0, 0, 1, 0, 0, 1, 0, 0, 0, -9000.0f, 3.0f, 500.0f, 1};
  const Matrix before = world;
  const Matrix m = Relative(world, Camera{-9001.0, 1.0, 502.0});
  CHECK(world == before, "the world's matrix unchanged");
  for (int i = 0; i < 12; i++) {
    CHECK_EQ_BITS(m[i], world[i], "turn");
  }
  CHECK_EQ_BITS(m[12], 1.0f, "x");
  CHECK_EQ_BITS(m[13], 2.0f, "y");
  CHECK_EQ_BITS(m[14], -2.0f, "z");
  CHECK_EQ_BITS(m[15], 1.0f, "w");
}

TEST(camera_relative_camera_at_zero_changes_nothing) {
  const float world[3] = {-9320.123f, 0.1f, 77.7f};
  const Point p = Relative(world, Camera{});
  for (int i = 0; i < 3; i++) {
    CHECK_EQ_BITS(p[i], world[i], "place");
  }
}

}  // namespace
