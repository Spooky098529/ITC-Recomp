// The career's garage for the ray tracing renderer (docs/ray-tracing.md, step 19): all that's
// particular to it is here. The game shows one car before a flat picture, lit by four spots
// without shadows, and draws it again upside down for a floor's reflection. Here the lamps below
// light it, and a floor of ours (glsl/rt/garage_floor.frag) reflects it and takes its shadow.

#include "native/rt_scene.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>

#include "draws/cars/car.h"
#include "draws/course.h"

namespace native {

namespace {

// The car stands at the middle, y up, the wheels at 0. Lamps nearer than 4 m to each other count
// as one (kLampMerge). Brightnesses are shares of a street lamp's, by eye.
struct GarageLamp {
  float position[3], color[3];
};
constexpr GarageLamp kLamps[] = {
    {{0.0f, 6.0f, 0.5f}, {0.26f, 0.28f, 0.32f}},  // over it, where the backdrop's shafts are
    {{6.0f, 5.0f, 6.0f}, {0.18f, 0.18f, 0.18f}},
    {{-6.0f, 5.0f, 6.0f}, {0.18f, 0.18f, 0.18f}},
    {{0.0f, 6.0f, -7.0f}, {0.14f, 0.15f, 0.18f}},
};

constexpr float kFloorHeight = 0.0f, kFloorReach = 9.0f;
constexpr float kFloorReflects = 0.30f;  // straight down; more along it
constexpr float kFloorColor = 0.05f;
constexpr float kFloorRough = 0.02f;

// Numbers the game's meshes and blocks never have.
constexpr uint32_t kLampsMesh = 0xFFFFFFFFu;

using Matrix = double[16];  // columns

// a * b.
void Multiply(const double* a, const double* b, double* out) {
  for (int c = 0; c < 4; c++) {
    for (int r = 0; r < 4; r++) {
      double sum = 0.0;
      for (int k = 0; k < 4; k++) {
        sum += a[k * 4 + r] * b[c * 4 + k];
      }
      out[c * 4 + r] = sum;
    }
  }
}

// A matrix that turns, scales and moves (its last row 0, 0, 0, 1) inverted.
bool InvertPlacement(const float* m, double* out) {
  const double a = m[0], b = m[4], c = m[8], d = m[1], e = m[5], f = m[9], g = m[2], h = m[6], i = m[10];
  const double whole = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
  if (!(std::abs(whole) > 1e-12)) {
    return false;
  }
  const double rows[3][3] = {{(e * i - f * h) / whole, (c * h - b * i) / whole, (b * f - c * e) / whole},
                             {(f * g - d * i) / whole, (a * i - c * g) / whole, (c * d - a * f) / whole},
                             {(d * h - e * g) / whole, (b * g - a * h) / whole, (a * e - b * d) / whole}};
  for (int r = 0; r < 3; r++) {
    double moved = 0.0;
    for (int k = 0; k < 3; k++) {
      out[k * 4 + r] = rows[r][k];
      moved -= rows[r][k] * m[12 + k];
    }
    out[12 + r] = moved;
  }
  out[3] = out[7] = out[11] = 0.0;
  out[15] = 1.0;
  return true;
}

}  // namespace

bool RtScene::GarageProjection(const draws::Draw& d, double out[16]) const {
  namespace object = draws::cars::object;
  const auto block = blocks_.find(d.blocks[1]);
  if (d.program != draws::Program::kCars || block == blocks_.end() ||
      block->second.size() < 4 * (object::kWorld + 4)) {
    return false;
  }
  Matrix back, all;
  if (!InvertPlacement(block->second.data() + 4 * object::kWorld, back)) {
    return false;
  }
  std::copy_n(block->second.data() + 4 * object::kWvp, 16, all);
  Multiply(all, back, out);
  return true;
}

bool RtScene::LeftOut(const draws::Draw& d) const {
  // The car upside down: its place is the car's own, its camera mirrored (up is down in it).
  Matrix projection;
  return garage_ && GarageProjection(d, projection) && projection[5] < 0.0;
}

bool RtScene::GarageLightsOff(const draws::Packet& packet) const {
  // The cars' lights' block: the light from all around and the three directional lights' colors.
  constexpr uint32_t kFirst = 40, kLast = 46;
  for (const draws::List& list : packet.lists) {
    for (const draws::Draw& d : list.draws) {
      const auto lights = blocks_.find(d.blocks[0]);
      if (d.program != draws::Program::kCars || lights == blocks_.end() ||
          lights->second.size() < 4 * draws::cars::scene::kSlots) {
        continue;
      }
      for (uint32_t slot = kFirst; slot <= kLast; slot++) {
        const float* c = lights->second.data() + 4 * slot;
        if (c[0] > 0.0f || c[1] > 0.0f || c[2] > 0.0f) {
          return false;
        }
      }
      return true;
    }
  }
  return garage_dark_;  // no car: as it was
}

void RtScene::BeginGarage(const draws::Packet& packet) {
  const bool dark = garage_ && GarageLightsOff(packet);
  if (dark != garage_dark_) {
    garage_dark_ = dark;
    lamps_.erase(kLampsMesh);  // made again below
  }
  if (garage_ != lamps_.contains(kLampsMesh)) {
    lamps_changed_ = true;
    if (!garage_) {
      lamps_.erase(kLampsMesh);
      blocks_.erase(kGarageCamera);
      return;
    }
    std::vector<Lamp>& lamps = lamps_[kLampsMesh];
    for (const GarageLamp& l : kLamps) {
      Lamp& lamp = lamps.emplace_back();
      std::copy_n(l.position, 3, lamp.position);
      if (!garage_dark_) {
        std::copy_n(l.color, 3, lamp.color);
      }
    }
  }
  if (!garage_) {
    return;
  }
  // The camera, as a course's block: its view and eye are in the cars' lights' block, its
  // projection is what's left of a part's matrix without them and the part's place.
  namespace pass = draws::course::pass;
  namespace scene = draws::cars::scene;
  for (const draws::List& list : packet.lists) {
    for (const draws::Draw& d : list.draws) {
      const auto lights = blocks_.find(d.blocks[0]);
      Matrix all, back, view, projection;
      if (d.program != draws::Program::kCars || lights == blocks_.end() ||
          lights->second.size() < 4 * scene::kSlots || !GarageProjection(d, all) || all[5] < 0.0 ||
          !InvertPlacement(lights->second.data() + 4 * scene::kView, back)) {
        continue;
      }
      Multiply(all, back, projection);
      // The last frame's kept while it's the same but for rounding: a still camera is to be
      // exactly still.
      bool same = true;
      for (int i = 0; i < 16; i++) {
        same &= std::abs(projection[i] - garage_projection_[i]) < 1e-4;
      }
      if (!same) {
        std::copy_n(projection, 16, garage_projection_);
      }
      std::copy_n(lights->second.data() + 4 * scene::kView, 16, view);
      Multiply(garage_projection_, view, all);
      BlockBytes& to = blocks_[kGarageCamera];
      to.assign(4 * pass::kSlots, 0.0f);
      std::copy_n(all, 16, to.data() + 4 * pass::kViewProjection);
      std::copy_n(lights->second.data() + 4 * scene::kView, 16, to.data() + 4 * pass::kView);
      std::copy_n(lights->second.data() + 4 * scene::kEye, 4, to.data() + 4 * pass::kEye);
      return;
    }
  }
}

void RtScene::AddGarageFloor() {
  const auto block = blocks_.find(kGarageCamera);
  garage_floor_ = 0;
  if (!garage_ || block == blocks_.end() || car_places_.empty()) {
    return;
  }
  garage_floor_ = uint32_t(lights_.size() / 4);
  float projection[16];
  std::memcpy(projection, block->second.data() + 4 * draws::course::pass::kViewProjection,
              sizeof(projection));
  Shift(projection);
  lights_.insert(lights_.end(), projection, projection + 16);
  lights_.insert(lights_.end(), {float(kFloorHeight - from_.y), kFloorReach, kFloorReflects, kFloorColor,
                                 car_places_[0].at[0], car_places_[0].at[2], kFloorRough, 0.0f});
}

bool RtScene::DrawGarageFloor(const draws::Draw& next, gpu::Format color, bool depth,
                              uint32_t samples, uint32_t width, uint32_t height) {
  gpu::TraceView view;
  if (next.program != draws::Program::kCars || shadows_drawn_ == frame_ || !garage_floor_ ||
      !depth || !backend_.RaysReady() || !CameraView(view)) {
    return false;
  }
  shadows_drawn_ = frame_;
  view.cars_first = int32_t(garage_floor_);
  view.garage_floor = true;
  return backend_.DrawLampShadows(view, color, depth, samples, {0, 0, width, height});
}

}  // namespace native
