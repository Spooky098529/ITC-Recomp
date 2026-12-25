#include "native/upscale_scene.h"
#include "vr/vr.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "base/flags.h"
#include "draws/cars/car.h"
#include "draws/course.h"
#include "game_state/game_state.h"

ITC_FLAG_BOOL(car_screen_reflections_debug, false, "ITC",
              "With --car_screen_reflections: show what the cars reflect of the picture alone");

namespace native {

namespace {

using Matrix = double[16];  // columns

template <typename A, typename B, typename T>
void Multiply(const A* a, const B* b, T* out) {
  for (int c = 0; c < 4; c++) {
    for (int r = 0; r < 4; r++) {
      double sum = 0.0;
      for (int k = 0; k < 4; k++) {
        sum += double(a[k * 4 + r]) * double(b[c * 4 + k]);
      }
      out[c * 4 + r] = T(sum);
    }
  }
}

bool Invert(const float* m, double* out) {
  double a[4][8] = {};
  for (int r = 0; r < 4; r++) {
    for (int c = 0; c < 4; c++) {
      a[r][c] = m[c * 4 + r];
    }
    a[r][4 + r] = 1.0;
  }
  for (int c = 0; c < 4; c++) {
    int pivot = c;
    for (int r = c + 1; r < 4; r++) {
      if (std::abs(a[r][c]) > std::abs(a[pivot][c])) {
        pivot = r;
      }
    }
    if (!(std::abs(a[pivot][c]) > 1e-30)) {
      return false;
    }
    std::swap(a[c], a[pivot]);
    const double scale = 1.0 / a[c][c];
    for (double& v : a[c]) {
      v *= scale;
    }
    for (int r = 0; r < 4; r++) {
      if (r != c) {
        const double f = a[r][c];
        for (int k = 0; k < 8; k++) {
          a[r][k] -= f * a[c][k];
        }
      }
    }
  }
  for (int r = 0; r < 4; r++) {
    for (int c = 0; c < 4; c++) {
      out[c * 4 + r] = a[r][4 + c];
    }
  }
  return true;
}

float DistanceSquared(const float* a, const float* b) {
  float sum = 0.0f;
  for (int i = 0; i < 3; i++) {
    sum += (a[i] - b[i]) * (a[i] - b[i]);
  }
  return sum;
}

}  // namespace

std::unique_ptr<UpscaleScene> UpscaleScene::Make(gpu::Backend& backend) {
  if (backend.TracesRays() || !backend.KnowsView()) {
    return nullptr;
  }
  return std::make_unique<UpscaleScene>(backend);
}

void UpscaleScene::BeginPacket() {
  // (Once a frame, so that nothing changes halfway through a picture.)
  const game_state::Mode mode = game_state::g_state.mode;
  const bool parking_area =
      mode == game_state::Mode::kParkingArea && game_state::g_state.parking_area;
  // (Time Attack's and Free Run's menus are the garage's stage: GarageStage::Draw.)
  garage_ = mode == game_state::Mode::kGarage || mode == game_state::Mode::kTimeAttack ||
            mode == game_state::Mode::kFreeRun;
  upscaled_ = mode == game_state::Mode::kRace || parking_area || garage_;
  copied_ = parking_area || garage_;
  race_ = mode == game_state::Mode::kRace;
  view_color_ = game_state::g_state.view_color;
  view_depth_ = game_state::g_state.view_depth;
}

void UpscaleScene::Block(uint32_t block, const uint8_t* bytes, uint32_t size) {
  // (The largest that's read; the lights' and the UI's larger ones aren't.)
  constexpr uint32_t kLargest =
      16 * std::max({draws::course::pass::kSlots, draws::cars::scene::kSlots,
                     draws::cars::object::kWorld + 4});
  if (size <= std::max(kLargest, 4096u)) {
    std::vector<float>& to = blocks_[block];
    to.resize(size / 4);
    std::memcpy(to.data(), bytes, to.size() * 4);
  }
}

void UpscaleScene::DrawnInView(const draws::Draw& d) {
  if (d.program == draws::Program::kCourse && d.course.kind != draws::course::Kind::kFog &&
      !d.state.blend && d.index_count) {
    pass_blocks_[d.blocks[0]]++;
  }
}

bool UpscaleScene::FindCamera(const draws::Packet& packet, Camera& camera) {
  if (garage_) {
    pass_blocks_.clear();
    return FindGarageCamera(packet, camera);
  }
  // The block most of the last frame's course draws in the view took: the camera's (others are
  // models drawn in a space of their own). Its number stays.
  namespace pass = draws::course::pass;
  uint32_t block = 0, most = 0;
  for (const auto& [id, count] : pass_blocks_) {
    if (count > most) {
      block = id;
      most = count;
    }
  }
  pass_blocks_.clear();
  camera_block_ = block;
  const auto it = blocks_.find(block);
  if (!most || it == blocks_.end() || it->second.size() < 4 * pass::kSlots) {
    return false;
  }
  std::copy_n(it->second.data() + 4 * pass::kViewProjection, 16, camera.view_projection);
  std::copy_n(it->second.data() + 4 * pass::kEye, 4, camera.eye);
  return true;
}

bool UpscaleScene::FindGarageCamera(const draws::Packet& packet, Camera& camera) {
  // Its view and eye are in the cars' lights' block, its projection is what's left of a part's
  // matrix without them and the part's place.
  namespace object = draws::cars::object;
  namespace scene = draws::cars::scene;
  for (const draws::List& list : packet.lists) {
    for (const draws::Draw& d : list.draws) {
      if (d.program != draws::Program::kCars) {
        continue;
      }
      const auto lights = blocks_.find(d.blocks[0]), part = blocks_.find(d.blocks[1]);
      if (lights == blocks_.end() || lights->second.size() < 4 * scene::kSlots ||
          part == blocks_.end() || part->second.size() < 4 * (object::kWorld + 4)) {
        continue;
      }
      const float* view = lights->second.data() + 4 * scene::kView;
      Matrix all, back, projection;
      if (!Invert(part->second.data() + 4 * object::kWorld, back)) {
        continue;
      }
      Multiply(part->second.data() + 4 * object::kWvp, back, all);
      if (all[5] < 0.0 || !Invert(view, back)) {  // (the car upside down, for the floor)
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
      Multiply(garage_projection_, view, camera.view_projection);
      std::copy_n(lights->second.data() + 4 * scene::kEye, 4, camera.eye);
      return true;
    }
  }
  return false;
}

void UpscaleScene::FindParts(const draws::Packet& packet) {
  // A part once, whichever passes and materials draw it.
  namespace object = draws::cars::object;
  for (const draws::List& list : packet.lists) {
    for (const draws::Draw& d : list.draws) {
      if (d.program != draws::Program::kCars || !d.index_count || !d.state.z_write ||
          d.state.write_mask == 0 || d.topology != uint8_t(gpu::Topology::kTriangleList)) {
        continue;
      }
      const auto block = blocks_.find(d.blocks[1]);
      if (block == blocks_.end() || block->second.size() < 4 * (object::kWorld + 4)) {
        continue;
      }
      Part part{d.index_mesh ? d.index_mesh : d.mesh, d.blocks[1], {}, d};
      std::copy_n(block->second.data() + 4 * object::kWorld, 16, part.world.data());
      const bool there = std::any_of(parts_.rbegin(), parts_.rend(), [&](const Part& p) {
        return p.key == part.key && p.draw.first_index == d.first_index &&
               p.draw.index_count == d.index_count && p.draw.base_vertex == d.base_vertex &&
               p.world == part.world;
      });
      if (!there && std::all_of(part.world.begin(), part.world.end(),
                                [](float v) { return std::isfinite(v); })) {
        parts_.push_back(part);
      }
    }
  }
}

void UpscaleScene::AddMoves(const Camera& camera, const Find& find) {
  constexpr float kFarthest = 10.0f * 10.0f;  // no car goes farther in a frame
  for (const Part& part : parts_) {
    // The same mesh with the same block then, else the nearest of its mesh.
    const Part* then = nullptr;
    float nearest = kFarthest;
    for (const Part& other : last_parts_) {
      if (other.key != part.key) {
        continue;
      }
      const float distance = DistanceSquared(&other.world[12], &part.world[12]);
      if (distance < kFarthest && other.object_block == part.object_block) {
        then = &other;
        break;
      }
      if (distance < nearest) {
        nearest = distance;
        then = &other;
      }
    }
    // (A still one's last place, measured from this frame's camera, is rounded a second time.)
    const bool still = then && std::equal(part.world.begin(), part.world.begin() + 12,
                                          then->world.begin()) &&
                       DistanceSquared(&then->world[12], &part.world[12]) <=
                           (draws::camera_relative::PreciseVertices() ? 1e-8f : 0.0f);
    if (!then || still) {
      continue;  // (the camera's move is all there is)
    }
    gpu::Backend::UpscalePart to = find(part.draw);
    if (!to.vertices || !to.indices) {
      continue;
    }
    to.first_index = part.draw.first_index;
    to.index_count = part.draw.index_count;
    to.base_vertex = part.draw.base_vertex;
    Multiply(camera.view_projection, part.world.data(), to.to_clip);
    for (int r = 0; r < 3; r++) {
      for (int c = 0; c < 4; c++) {
        to.change[r * 4 + c] = then->world[c * 4 + r] - part.world[c * 4 + r];
      }
    }
    moved_.push_back(to);
    if (want_motion_) {
      AddSpin(part, *then);
    }
  }
}

void UpscaleScene::AddSpin(const Part& now, const Part& then) {
  Spin spin{};
  spin.world = now.world;
  Matrix back, turned;
  if (Invert(now.world.data(), back)) {
    Multiply(then.world.data(), back, turned);  // a turn, whatever the part's own scale or mirroring
    const double across[3] = {(turned[6] - turned[9]) * 0.5, (turned[8] - turned[2]) * 0.5,
                              (turned[1] - turned[4]) * 0.5};
    const double sine =
        std::sqrt(across[0] * across[0] + across[1] * across[1] + across[2] * across[2]);
    const double angle = std::atan2(sine, (turned[0] + turned[5] + turned[10] - 1.0) * 0.5);
    for (int i = 0; i < 3 && sine > 1e-9; i++) {
      spin.turn[i] = across[i] / sine * angle;
    }
  }
  for (int i = 0; i < 3; i++) {
    spin.shift[i] = double(then.world[12 + i]) - double(now.world[12 + i]);
  }
  spins_.push_back(spin);
}

bool UpscaleScene::DescribeBlur(gpu::Backend::UpscaleRun& run, float open) {
  if (!has_motion_ || !kept_) {
    return false;
  }
  // Each part along the line it's on at this moment: straight from its last place to this one, a
  // wheel would blur across itself. Its turn while the shutter's open is held to a third of a
  // radian to each side: past that a straight line leaves the wheel.
  constexpr double kMostTurn = 1.0 / 3.0;
  blurred_ = moved_;
  for (size_t i = 0; i < blurred_.size(); i++) {
    const Spin& spin = spins_[i];
    const double* t = spin.turn;
    const double angle = std::sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]) * open;
    const double held = angle > kMostTurn ? kMostTurn / angle : 1.0;
    float* change = blurred_[i].change;
    for (int c = 0; c < 3; c++) {
      const float* w = &spin.world[c * 4];
      change[c] = float(held * (t[1] * w[2] - t[2] * w[1]));
      change[4 + c] = float(held * (t[2] * w[0] - t[0] * w[2]));
      change[8 + c] = float(held * (t[0] * w[1] - t[1] * w[0]));
    }
    for (int r = 0; r < 3; r++) {
      change[r * 4 + 3] = float(spin.shift[r]);
    }
  }
  run.camera = &numbers_;
  run.parts = blurred_.data();
  run.part_count = uint32_t(blurred_.size());
  run.jitter[0] = jitter_[0];
  run.jitter[1] = jitter_[1];
  return true;
}

void UpscaleScene::SetCamera(const Camera& camera, const double back[16]) {
  const float* view = camera.view_projection;
  // The camera's near and far distances and its angle, from its rows.
  auto row = [view](int r, int c) { return view[c * 4 + r]; };
  float across = 0.0f, along = 0.0f, at_eye = row(2, 3);
  for (int c = 0; c < 3; c++) {
    across += row(1, c) * row(1, c);
    along += row(2, c) * row(3, c);
    at_eye += row(2, c) * camera.eye[c];
  }
  const bool turned = along < 0.0f;  // (the game's depth has far at 0 and near at 1)
  if (across > 0.0f && along != 0.0f) {
    const float at_zero = -at_eye / along, at_one = at_eye / (1.0f - along);
    fov_ = 2.0f * std::atan(1.0f / std::sqrt(across));
    near_ = std::max(turned ? at_one : at_zero, 0.001f);
    far_ = std::max(turned ? at_zero : at_one, near_ + 1.0f);
  }
  // (A cut: the camera farther than anything drives in a frame, or turned by more than 45
  // degrees, as looking back does.)
  float facing = 0.0f, now = 0.0f, then = 0.0f;
  for (int c = 0; c < 3; c++) {
    const float a = row(3, c), b = last_.view_projection[c * 4 + 3];
    facing += a * b;
    now += a * a;
    then += b * b;
  }
  kept_ = last_frame_ && last_frame_ + 1 == frame_ &&
          DistanceSquared(camera.eye, last_.eye) < 30.0f * 30.0f &&
          facing >= 0.7f * std::sqrt(now * then);
  // This frame's clip space straight to the last one's, in doubles: by way of the world, in
  // floats and kilometers from its middle, each pixel of a still view moves a little.
  Multiply(last_.view_projection, back, numbers_.to_last);
  std::copy_n(last_.view_projection, 16, numbers_.last_from_world);
  std::copy_n(back, 16, numbers_.to_world);
  std::copy_n(camera.eye, 3, numbers_.eye);
  numbers_.eye[3] = garage_ ? 1.0f : 0.0f;
  std::copy_n(last_.eye, 3, numbers_.last_eye);
  numbers_.last_eye[3] = kept_ ? 1.0f : 0.0f;
  numbers_.size_shift[0] = float(size_.width);
  numbers_.size_shift[1] = float(size_.height);
  numbers_.size_shift[2] = jitter_[0];
  numbers_.size_shift[3] = jitter_[1];
  numbers_.turned[0] = turned ? 1.0f : 0.0f;
}

void UpscaleScene::MeasureFrom(const draws::camera_relative::Camera& from) {
  const double moved[3] = {from.x - from_.x, from.y - from_.y, from.z - from_.z};
  from_ = from;
  if (moved[0] == 0.0 && moved[1] == 0.0 && moved[2] == 0.0) {
    return;
  }
  auto move = [&moved](float place[3]) {
    for (int i = 0; i < 3; i++) {
      place[i] = float(double(place[i]) - moved[i]);
    }
  };
  float* const view = last_.view_projection;
  for (int r = 0; r < 4; r++) {
    view[12 + r] = float(double(view[12 + r]) + moved[0] * view[r] + moved[1] * view[4 + r] +
                         moved[2] * view[8 + r]);
  }
  move(last_.eye);
  for (Part& part : last_parts_) {
    move(&part.world[12]);
  }
  move(kept_mirror_.eye);
  for (Car& car : kept_cars_) {
    move(car.middle);
  }
}

void UpscaleScene::Build(const draws::Packet& packet, const Find& find) {
  frame_++;
  ready_ = has_camera_ = has_motion_ = lit_ = mirrored_ = false;
  std::swap(parts_, last_parts_);
  parts_.clear();
  MeasureFrom(packet.from);
  moved_.clear();
  spins_.clear();
  around_ = false;
  if (vr::Shown().around && !(race_ && want_light_)) {
    light_.Build(beams_, shadows_, heads_, vr::Shown().eye_places[0], from_, false, EyePlaces());
    around_ = light_.Given();
  }
  if ((!upscale_ && !want_camera_ && !want_motion_ && !want_beams_ && !want_light_ && !want_head_beams_ &&
       !want_mirror_) || !upscaled_) {
    pass_blocks_.clear();
    return;
  }
  Camera camera;
  Matrix back;
  if (!FindCamera(packet, camera) || !Invert(camera.view_projection, back)) {
    return;
  }
  std::copy_n(back, 16, back_);
  std::copy_n(camera.view_projection, 16, view_projection_);
  has_camera_ = true;
  const bool shadows = want_shadows_ && (want_light_ || want_beams_ || want_head_beams_) && race_;
  const bool mirror = want_mirror_ && race_;
  if (shadows || mirror) {
    FindParts(packet);
  }
  if (shadows) {
    BuildShadows(packet, camera, find);
  } else {
    shadows_.Skip();
    casters_.clear();
  }
  if (race_ && ((want_light_ && want_heads_) || want_head_beams_)) {
    heads_.Build(packet, camera.eye, shadows_, casters_, find, shadows, want_heads_);
  } else {
    heads_.Skip();
  }
  if (race_ && (want_light_ || mirror)) {
    const LampLight::Mirror with = vr::Shown().around ? EyePlaces()
                                   : mirror           ? BuildMirror()
                                                      : LampLight::Mirror{};
    lit_ = light_.Build(beams_, shadows_, heads_, camera.eye, from_, want_light_, with);
    mirrored_ = with.eye[3] > 0.0f && light_.Given();
    around_ = vr::Shown().around && light_.Given();
  }
  if ((!upscale_ && !want_motion_) || !size_.width) {
    return;
  }
  SetCamera(camera, back);
  if (!shadows && !mirror) {
    FindParts(packet);
  }
  if (kept_) {
    AddMoves(camera, find);
  }
  last_ = camera;
  last_frame_ = frame_;
  ready_ = upscale_;
  has_motion_ = want_motion_;
}

bool UpscaleScene::DescribeOcclusion(gpu::Backend::OcclusionRun& run) const {
  if (!has_camera_ || back_[11] == 0.0) {
    return false;
  }
  // The eye is where every pixel's line meets, and each line's direction what's left of its end
  // without it. (Worked out in doubles: the places are then small numbers, from the eye.)
  for (int i = 0; i < 3; i++) {
    const double eye = back_[8 + i] / back_[11];
    run.right[i] = float(back_[i] - eye * back_[3]);
    run.up[i] = float(back_[4 + i] - eye * back_[7]);
    run.ahead[i] = float(back_[12 + i] - eye * back_[15]);
  }
  run.right[3] = float(back_[11]);
  run.up[3] = float(back_[15]);
  run.turned = back_[11] > 0.0;  // (1 / distance grows with the depth)
  if (ready_) {
    run.jitter[0] = jitter_[0];
    run.jitter[1] = jitter_[1];
    run.turning = true;
  }
  return true;
}

bool UpscaleScene::Untested(const draws::Draw& d) const {
  const uint32_t test = 4 * (d.program == draws::Program::kCars ? draws::cars::material::kAlphaTest
                                                                : draws::course::material::kAlphaTest);
  const auto material = blocks_.find(d.blocks[3]);
  return material != blocks_.end() && material->second.size() > test &&
         material->second[test] == 7.0f;
}

void UpscaleScene::BuildShadows(const draws::Packet& packet, const Camera& camera,
                                const Find& find) {
  for (const draws::List& list : packet.lists) {
    for (const draws::Draw& d : list.draws) {
      // (What's seen through, fences and the like, throws none.)
      if (d.program == draws::Program::kCourse && d.course.kind != draws::course::Kind::kFog &&
          d.index_count && d.state.z_write && !d.state.blend && d.blocks[0] == camera_block_ &&
          Untested(d)) {
        shadows_.AddCourse(d);
      }
    }
  }
  casters_.clear();
  for (const Part& part : parts_) {
    if (part.draw.state.blend) {
      continue;
    }
    gpu::Backend::UpscalePart to = find(part.draw);
    if (to.vertices && to.indices) {
      to.first_index = part.draw.first_index;
      to.index_count = part.draw.index_count;
      to.base_vertex = part.draw.base_vertex;
      std::copy_n(part.world.data(), 16, to.to_clip);
      casters_.push_back(to);
    }
  }
  shadows_.Build(beams_, camera.eye, from_, casters_, find);
}

LampLight::Mirror UpscaleScene::EyePlaces() const {
  LampLight::Mirror places;  // (car_lamps.frag's CAR_CUBE: the first two cars' middles)
  for (int eye = 0; eye < 2; eye++) {
    std::copy_n(vr::Shown().eye_places[eye], 3, places.cars[0][eye]);
  }
  places.cars[0][0][3] = float(size_.width) / 2.0f;
  places.cars[0][1][3] = vr::Shown().bare ? 0.0f : vr::ReflectionStrength();
  return places;
}

gpu::Shader* UpscaleScene::AroundShader(const draws::Draw& d,
                                        const std::vector<gpu::ImageType>& textures,
                                        uint32_t samplers, bool main_view) {
  if (!around_ || !LampLight::Mirrors(d)) {
    return nullptr;
  }
  return light_.Around(d, Untested(d), !(lit_ && main_view), main_view, textures, samplers);
}

bool UpscaleScene::LightShaders(const draws::Draw& d, const std::vector<gpu::ImageType>& textures,
                                uint32_t samplers, gpu::Shader*& vertex, gpu::Shader*& pixel) {
  namespace course = draws::course;
  if (!lit_) {
    return mirrored_ && LampLight::Mirrors(d) &&
           light_.Shaders(d, Untested(d), true, textures, samplers, vertex, pixel);
  }
  if (d.program == draws::Program::kCourse) {
    // Not what's drawn in a space of its own (the sky), nor light added over the course.
    if (d.course.kind == course::Kind::kFog || d.blocks[0] != camera_block_ ||
        (d.state.blend && d.state.dst_color == uint8_t(gpu::BlendFactor::kOne))) {
      return false;
    }
  } else if (d.program != draws::Program::kCars) {
    return false;
  }
  return light_.Shaders(d, Untested(d), false, textures, samplers, vertex, pixel);
}

void UpscaleScene::WantHeadlights(bool wanted, bool beams) {
  want_heads_ = wanted;
  want_head_beams_ = beams;
  draws::SetWantCarLights((want_light_ && wanted) || beams);
}

void UpscaleScene::ClipFromEye(double eye[3], float to_clip[16]) const {
  for (int i = 0; i < 3; i++) {
    eye[i] = back_[8 + i] / back_[11];
  }
  for (int r = 0; r < 4; r++) {
    double at_eye = view_projection_[12 + r];
    for (int c = 0; c < 3; c++) {
      to_clip[c * 4 + r] = view_projection_[c * 4 + r];
      at_eye += double(view_projection_[c * 4 + r]) * eye[c];
    }
    to_clip[12 + r] = float(at_eye);
  }
}

void UpscaleScene::MeshMade(uint32_t mesh, const uint8_t* vertices, uint32_t bytes,
                            uint32_t stride) {
  bounds_.erase(mesh);
  if (stride != draws::cars::vertex::kStride || bytes < stride) {
    return;
  }
  Bounds box{{1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}};
  for (uint32_t at = 0; at + stride <= bytes; at += stride) {
    float place[3];
    std::memcpy(place, vertices + at + draws::cars::vertex::kPosition, sizeof(place));
    for (int k = 0; k < 3; k++) {
      box.low[k] = std::min(box.low[k], place[k]);
      box.high[k] = std::max(box.high[k], place[k]);
    }
  }
  bounds_[mesh] = box;
}

void UpscaleScene::FindCars() {
  // A car's body parts share a matrix, in its middle; the wheels' are within 1.75 m of it (as
  // RtScene::GroupCars).
  cars_.clear();
  std::vector<std::pair<const Part*, uint32_t>> places;
  for (const Part& part : parts_) {
    const auto same = std::find_if(places.begin(), places.end(),
                                   [&](const auto& p) { return p.first->world == part.world; });
    if (same != places.end()) {
      same->second++;
    } else {
      places.emplace_back(&part, 1);
    }
  }
  std::stable_sort(places.begin(), places.end(),
                   [](const auto& a, const auto& b) { return a.second > b.second; });
  std::vector<const float*> origins;
  for (const auto& [part, count] : places) {
    const float* w = part->world.data();
    if (cars_.size() == std::size(kept_mirror_.cars) ||
        std::any_of(origins.begin(), origins.end(), [&](const float* origin) {
          return DistanceSquared(origin, w + 12) < 1.75f * 1.75f;
        })) {
      continue;
    }
    // The box around all that has the body's matrix, which has x along the car and z across.
    Bounds box{{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};
    for (const Part& other : parts_) {
      const auto bounds = bounds_.find(other.draw.mesh);
      if (bounds == bounds_.end() || other.world != part->world) {
        continue;
      }
      for (int k = 0; k < 3; k++) {
        box.low[k] = std::min(box.low[k], bounds->second.low[k]);
        box.high[k] = std::max(box.high[k], bounds->second.high[k]);
      }
    }
    float scale[3];
    for (int k = 0; k < 3; k++) {
      const float* axis = w + 4 * k;
      scale[k] = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
    }
    Car car{};
    car.block = part->object_block;
    for (int k = 0; k < 3; k++) {
      car.middle[k] = w[12 + k] + 0.5f * (box.low[0] + box.high[0]) * w[k] +
                      0.5f * (box.low[2] + box.high[2]) * w[8 + k];
      car.ahead[k] = scale[0] > 0.0f ? w[k] / scale[0] : 0.0f;
    }
    // (What isn't a car's size, were its meshes not found: a large car's.)
    car.half_length = 0.5f * (box.high[0] - box.low[0]) * scale[0];
    car.half_width = 0.5f * (box.high[2] - box.low[2]) * scale[2];
    car.top = box.high[1] * scale[1];
    if (!(car.half_length > 1.2f && car.half_length < 6.0f)) {
      car.half_length = 2.6f;
    }
    if (!(car.half_width > 0.5f && car.half_width < 2.0f)) {
      car.half_width = 1.05f;
    }
    if (!(car.top > 0.5f && car.top < 4.0f)) {
      car.top = 1.8f;
    }
    cars_.push_back(car);
    origins.push_back(w + 12);
  }
}

LampLight::Mirror UpscaleScene::BuildMirror() {
  FindCars();
  LampLight::Mirror mirror;
  if (!mirror_frame_ || mirror_frame_ + 1 != frame_ || back_[11] == 0.0) {
    return mirror;
  }
  // (Not across a cut, as SetCamera's.)
  double eye[3];
  float to_clip[16], now[3], facing = 0.0f, a = 0.0f, b = 0.0f;
  ClipFromEye(eye, to_clip);
  for (int i = 0; i < 3; i++) {
    const float x = to_clip[i * 4 + 3], y = kept_facing_[i];
    now[i] = float(eye[i]);
    facing += x * y, a += x * x, b += y * y;
  }
  if (DistanceSquared(now, kept_mirror_.eye) > 30.0f * 30.0f || facing < 0.7f * std::sqrt(a * b)) {
    return mirror;
  }
  mirror = kept_mirror_;
  mirror.eye[3] = ITC_FLAG(car_screen_reflections_debug) ? 2.0f : 1.0f;
  for (size_t i = 0; i < cars_.size(); i++) {
    // Where it was: the same body then, else the nearest.
    const Car* then = &cars_[i];
    float nearest = 10.0f * 10.0f;
    for (const Car& other : kept_cars_) {
      const float distance = DistanceSquared(other.middle, cars_[i].middle);
      if (distance < nearest) {
        nearest = distance;
        then = &other;
      }
      if (other.block == cars_[i].block && distance < 10.0f * 10.0f) {
        then = &other;
        break;
      }
    }
    std::copy_n(cars_[i].middle, 3, mirror.cars[i][0]);
    mirror.cars[i][0][3] = cars_[i].top;
    mirror.cars[i][1][3] = cars_[i].half_length;
    mirror.cars[i][2][3] = cars_[i].half_width;
    std::copy_n(then->middle, 3, mirror.cars[i][1]);
    std::copy_n(then->ahead, 3, mirror.cars[i][2]);
  }
  return mirror;
}

bool UpscaleScene::DescribeMirror(gpu::Backend::CarMirrorRun& run) const {
  if (!want_mirror_ || !race_ || !has_camera_ || back_[11] == 0.0) {
    return false;
  }
  run.slope = float(back_[11]);
  run.add = float(back_[15]);
  run.turned = back_[11] > 0.0;
  return true;
}

void UpscaleScene::MirrorKept() {
  mirror_frame_ = frame_;
  double eye[3];
  kept_mirror_ = {};
  ClipFromEye(eye, kept_mirror_.to_clip);
  for (int i = 0; i < 3; i++) {
    kept_mirror_.eye[i] = float(eye[i]);
    kept_facing_[i] = kept_mirror_.to_clip[i * 4 + 3];
  }
  kept_cars_ = cars_;
}

void UpscaleScene::SeeFrom(const float eye[16]) {
  if (!has_camera_) {
    return;
  }
  if (!eye) {
    std::copy_n(middle_, 16, view_projection_);
    std::copy_n(middle_back_, 16, back_);
    return;
  }
  std::copy_n(view_projection_, 16, middle_);
  std::copy_n(back_, 16, middle_back_);
  float up[16];
  std::copy_n(eye, 16, up);
  up[13] = -up[13];  // (y up here)
  Multiply(up, middle_, view_projection_);
  // (The way back from the one before it: the inverse of a product in floats would move the eye.)
  Matrix from_eye;
  if (Invert(up, from_eye)) {
    Multiply(middle_back_, from_eye, back_);
  }
}

bool UpscaleScene::DescribeBeams(gpu::Backend::BeamRun& run) {
  if ((!want_beams_ && !want_head_beams_) || !race_ || !DescribeOcclusion(run.view)) {
    return false;
  }
  double eye[3];
  ClipFromEye(eye, run.to_clip);
  const double in_world[3] = {eye[0] + from_.x, eye[1] + from_.y, eye[2] + from_.z};
  const bool lamps = want_beams_ && beams_.Describe(in_world, shadows_, run);
  if (want_head_beams_) {
    heads_.Describe(eye, run);
  }
  return lamps || run.head_count;
}

void UpscaleScene::DescribeCamera(gpu::Backend::UpscaleRun& run) const {
  run.camera = &numbers_;
  run.parts = moved_.data();
  run.part_count = uint32_t(moved_.size());
  run.jitter[0] = jitter_[0];
  run.jitter[1] = jitter_[1];
  run.reset = !kept_;
  run.camera_near = near_;
  run.camera_far = far_;
  run.camera_fov = fov_;
}

}  // namespace native
