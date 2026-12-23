#include "native/headlights.h"

#include <algorithm>
#include <cmath>

#include "base/flags.h"

ITC_FLAG_INT32(headlight_brightness, 100, "ITC",
               "With --renderer=vulkan-enhanced: how bright the headlights (--headlights) and their "
               "cones (--headlight_beams) are, full beam too, in percent (0 to 300)");
ITC_FLAG_INT32(headlight_width, 100, "ITC",
               "With --headlights: how wide their light and their cones are, in percent (25 to 300)");
ITC_FLAG_INT32(headlight_height, 100, "ITC",
               "With --headlights: how high their light and their cones are, in percent (25 to 300)");
ITC_FLAG_INT32(headlight_distance, 30, "ITC",
               "With --headlights: how far their light, its shadows and their cones reach, fading, in "
               "meters (20 to 200)");

namespace native {

namespace {
constexpr float kFarthest = 250.0f;  // meters from the eye: no farther car's light anything

float Dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
bool Unit(float v[3]) {
  const float size = std::sqrt(Dot(v, v));
  for (int i = 0; i < 3; i++) {
    v[i] /= size;
  }
  return std::isfinite(size) && size > 1e-6f;
}
}  // namespace

void Headlights::Build(const draws::Packet& packet, const float eye[3], const LampShadows& course,
                       const std::vector<gpu::Backend::UpscalePart>& cars,
                       const LampShadows::Find& find, bool maps,
                       bool replace) {
  using Backend = gpu::Backend;
  Skip();
  on_ = replace;
  struct Near {
    float distance2;
    const draws::CarLight* light;
  };
  std::vector<Near> near;
  for (const draws::CarLight& l : packet.car_lights) {
    const float off[3] = {l.car[0] - eye[0], l.car[1] - eye[1], l.car[2] - eye[2]};
    if (l.kind == draws::CarLight::kHead && Dot(off, off) < kFarthest * kFarthest) {
      near.push_back({Dot(off, off), &l});
    }
  }
  std::stable_sort(near.begin(), near.end(),
                   [](const Near& a, const Near& b) { return a.distance2 < b.distance2; });
  near.resize(std::min(near.size(), size_t(Backend::kMostHeads)));
  std::vector<const float*> places;  // each one's car's
  const float brightness = float(std::clamp(ITC_FLAG(headlight_brightness), 0, 300)) / 100.0f;
  const float distance = float(std::clamp(ITC_FLAG(headlight_distance), 20, 200));
  const float width = float(std::clamp(ITC_FLAG(headlight_width), 25, 300)) / 100.0f,
              height = float(std::clamp(ITC_FLAG(headlight_height), 25, 300)) / 100.0f;
  for (const Near& n : near) {
    const draws::CarLight& l = *n.light;
    Backend::Headlight to{};
    float* const ahead = to.ahead;
    std::copy_n(l.direction, 3, ahead);
    if (!Unit(ahead)) {
      continue;
    }
    float* const right = to.right;
    for (int i = 0; i < 3; i++) {
      right[i] = l.up[(i + 1) % 3] * ahead[(i + 2) % 3] - l.up[(i + 2) % 3] * ahead[(i + 1) % 3];
    }
    if (!Unit(right)) {
      continue;
    }
    for (int i = 0; i < 3; i++) {
      to.top[i] = ahead[(i + 1) % 3] * right[(i + 2) % 3] - ahead[(i + 2) % 3] * right[(i + 1) % 3];
      to.place[i] = l.position[i];
      to.color[i] = l.color[i] * brightness;
    }
    ahead[3] = l.falloff[0];
    right[3] = l.falloff[1];
    to.top[3] = l.falloff[2];
    const float half = std::tan(l.fov * 0.5f);
    to.color[3] = half * std::max({1.0f, width, height});  // (the map holds all of it)
    to.wide[0] = 1.0f / (half * width);
    to.wide[1] = 1.0f / (half * height);
    to.wide[2] = half;
    to.wide[3] = distance;
    const float off[3] = {l.position[0] - l.car[0], l.position[1] - l.car[1], l.position[2] - l.car[2]};
    to.shape[0] = l.share;
    to.shape[1] = Dot(off, right) < 0.0f ? -1.0f : 1.0f;
    to.shape[2] = l.cone[1];
    to.shape[3] = l.cone[2];
    lights_.push_back(to);
    places.push_back(l.car);
  }
  if (!maps) {
    return;
  }
  const float shadowed = distance * 0.5f;  // around the middle of its beam
  const uint32_t count = std::min(uint32_t(lights_.size()), Backend::kHeadMaps);
  std::vector<Backend::HeadlightMap> drawn(count);
  std::vector<std::vector<Backend::UpscalePart>> parts(2 * count);
  for (uint32_t i = 0; i < count; i++) {
    float middle[3];
    for (int k = 0; k < 3; k++) {
      middle[k] = lights_[i].place[k] + lights_[i].ahead[k] * shadowed;
    }
    course.CourseNear(middle, shadowed + 5.0f, find, parts[2 * i]);
    for (const Backend::UpscalePart& part : cars) {
      const float own[3] = {part.to_clip[12] - places[i][0], part.to_clip[13] - places[i][1],
                            part.to_clip[14] - places[i][2]};
      const float off[3] = {part.to_clip[12] - lights_[i].place[0], part.to_clip[13] - lights_[i].place[1],
                            part.to_clip[14] - lights_[i].place[2]};
      // (Not its own body, nor what's all behind it.)
      if (Dot(own, own) > 1.0f && Dot(off, lights_[i].ahead) > -3.0f && Dot(off, off) < (distance + 5.0f) * (distance + 5.0f)) {
        parts[2 * i + 1].push_back(part);
      }
    }
    drawn[i] = {parts[2 * i].data(), uint32_t(parts[2 * i].size()), parts[2 * i + 1].data(),
                uint32_t(parts[2 * i + 1].size())};
  }
  if (backend_.DrawHeadlightMaps(lights_.data(), drawn.data(), count)) {
    for (uint32_t i = 0; i < count; i++) {
      lights_[i].place[3] = float(i + 1);
    }
  }
}

void Headlights::Describe(const double eye[3], gpu::Backend::BeamRun& run) {
  from_eye_.assign(lights_.begin(), lights_.begin() + std::min(lights_.size(), size_t(gpu::Backend::kHeadMaps)));
  for (gpu::Backend::Headlight& light : from_eye_) {
    for (int i = 0; i < 3; i++) {
      light.place[i] = float(double(light.place[i]) - eye[i]);
    }
  }
  run.heads = from_eye_.data();
  run.head_count = uint32_t(from_eye_.size());
}

}  // namespace native
