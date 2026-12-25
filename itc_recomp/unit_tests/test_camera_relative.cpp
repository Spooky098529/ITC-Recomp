// draws/camera_relative.h: places measured from the camera.

#include "cameras/precise_places.h"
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

TEST(camera_relative_notes_find_the_unrounded_place) {
  using namespace cameras::precise;
  // A car's matrix 9.3 km out, turned a quarter; the eye half a meter off its middle.
  const std::array<float, 16> car = {0, 0, -1, 0, 0, 1, 0, 0, 1, 0, 0, 0, -9320.125f, 3.0f, 4100.0f, 1};
  const Double3 exact = Through(car, {0.1234567, 1.0, -0.5});
  CHECK_NEAR(exact[0], -9320.625, 1e-9, "x");
  CHECK_NEAR(exact[2], 4099.8765433, 1e-9, "z");
  const auto words = [](const Double3& at) {
    return Words3{std::bit_cast<uint32_t>(float(at[0])), std::bit_cast<uint32_t>(float(at[1])),
                  std::bit_cast<uint32_t>(float(at[2]))};
  };
  Notes notes;
  CHECK(notes.Find(words(exact)) == nullptr, "nothing noted");
  notes.Add(words(exact), exact);
  CHECK(notes.Find(words(exact)) && *notes.Find(words(exact)) == exact, "found");
  // A note that isn't the stored point's is refused.
  notes.Add(words({1.0, 2.0, 3.0}), {1.0, 2.5, 3.0});
  CHECK(notes.Find(words({1.0, 2.0, 3.0})) == nullptr && notes.refused() == 1, "refused");
  // Far out along x and near 0 along z, z is off by x's rounding: not a mistake.
  const Double3 near_axis = {-9796.3809 + 0.0009, 64.3293, 8.4725 - 0.0002};
  notes.Add(words({-9796.3809, 64.3293, 8.4725}), near_axis);
  CHECK(notes.Find(words({-9796.3809, 64.3293, 8.4725})) && notes.refused() == 1, "near an axis");
}

TEST(camera_relative_view_looks_ahead) {
  using namespace cameras::precise;
  // Along z, up y: the axes as they are, the eye taken off.
  const Matrix m = ViewMatrix({1.0, 2.0, 3.0}, {0.0, 0.0, 5.0}, {0.0, 1.0, 0.0});
  const Matrix want = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -1, -2, -3, 1};
  for (int i = 0; i < 16; i++) {
    CHECK_NEAR(double(m[i]), double(want[i]), 1e-7, "view");
  }
}

}  // namespace
