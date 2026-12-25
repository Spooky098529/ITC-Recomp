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
ITC_FLAG_BOOL(tail_lights, true, "ITC",
              "With --lamp_light and --headlights: every car's tail and brake lights light the "
              "course and the other cars, with shadows");
ITC_FLAG_INT32(tail_light_brightness, 40, "ITC",
               "With --tail_lights: how bright the tail and brake lights are, in percent (0 to 300)");

namespace native {

namespace {
constexpr float kFarthest = 250.0f;  // meters from the eye: no farther car's light anything
constexpr size_t kMostFront = 48;    // headlights
// (The ray tracing renderer's, rt_scene.cpp and glsl/rt/scene.glsl.)
constexpr float kTailStrength = 0.8f, kBrakeStrength = 3.0f, kRearReach = 20.0f;
constexpr float kRearHalf = 1.5f;  // a tail light's shadow map's half-width a meter behind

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
  near.resize(std::min(near.size(), kMostFront));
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
  heads_ = lights_.size();
  if (replace && ITC_FLAG(tail_lights)) {
    AddRear(packet, eye, places);
  }
  if (!maps) {
    return;
  }
  // The nearest of each: half of the maps are the headlights'.
  std::vector<uint32_t> mapped;
  for (uint32_t i = 0; i < lights_.size(); i++) {
    if ((i < heads_ ? i : i - heads_) < Backend::kHeadMaps / 2) {
      mapped.push_back(i);
    }
  }
  const uint32_t count = uint32_t(mapped.size());
  std::vector<Backend::Headlight> mapped_lights;
  std::vector<Backend::HeadlightMap> drawn(count);
  std::vector<std::vector<Backend::UpscalePart>> parts(2 * count);
  for (uint32_t i = 0; i < count; i++) {
    const Backend::Headlight& light = mapped_lights.emplace_back(lights_[mapped[i]]);
    const float* const place = places[mapped[i]];
    const float reach = light.wide[3], shadowed = reach * 0.5f;  // around the middle of its beam
    float middle[3];
    for (int k = 0; k < 3; k++) {
      middle[k] = light.place[k] + light.ahead[k] * shadowed;
    }
    course.CourseNear(middle, packet.from, shadowed + 5.0f, find, parts[2 * i]);
    for (const Backend::UpscalePart& part : cars) {
      const float own[3] = {part.to_clip[12] - place[0], part.to_clip[13] - place[1],
                            part.to_clip[14] - place[2]};
      const float off[3] = {part.to_clip[12] - light.place[0], part.to_clip[13] - light.place[1],
                            part.to_clip[14] - light.place[2]};
      // (Not its own body, nor what's all behind it.)
      if (Dot(own, own) > 1.0f && Dot(off, light.ahead) > -3.0f &&
          Dot(off, off) < (reach + 5.0f) * (reach + 5.0f)) {
        parts[2 * i + 1].push_back(part);
      }
    }
    drawn[i] = {parts[2 * i].data(), uint32_t(parts[2 * i].size()), parts[2 * i + 1].data(),
                uint32_t(parts[2 * i + 1].size())};
  }
  if (backend_.DrawHeadlightMaps(mapped_lights.data(), drawn.data(), count)) {
    for (uint32_t i = 0; i < count; i++) {
      lights_[mapped[i]].place[3] = float(i + 1);
    }
  }
}

void Headlights::AddRear(const draws::Packet& packet, const float eye[3],
                         std::vector<const float*>& places) {
  using Backend = gpu::Backend;
  struct Rear {
    float distance2, strength, position[3];
    const draws::CarLight* light;
  };
  std::vector<Rear> rears;
  size_t car = 0;  // its first in `rears`; a car's lamps come one after another
  const float* last = nullptr;
  for (const draws::CarLight& l : packet.car_lights) {
    if (l.kind == draws::CarLight::kHead) {
      continue;
    }
    if (!last || !std::equal(last, last + 3, l.car)) {
      last = l.car;
      const float off[3] = {l.car[0] - eye[0], l.car[1] - eye[1], l.car[2] - eye[2]};
      car = rears.size();
      rears.resize(car + 2, {Dot(off, off), 0.0f, {}, &l});
    }
    const float side[3] = {l.up[1] * l.direction[2] - l.up[2] * l.direction[1],
                           l.up[2] * l.direction[0] - l.up[0] * l.direction[2],
                           l.up[0] * l.direction[1] - l.up[1] * l.direction[0]};
    const float off[3] = {l.position[0] - l.car[0], l.position[1] - l.car[1], l.position[2] - l.car[2]};
    Rear& to = rears[car + (Dot(off, side) < 0.0f ? 0 : 1)];
    const float strength = l.share * (l.kind == draws::CarLight::kTail ? kTailStrength : kBrakeStrength);
    to.strength += strength;
    for (int i = 0; i < 3; i++) {
      to.position[i] += l.position[i] * strength;
    }
  }
  std::erase_if(rears, [](const Rear& r) {
    return r.strength <= 0.0f || r.distance2 > kFarthest * kFarthest;
  });
  std::stable_sort(rears.begin(), rears.end(),
                   [](const Rear& a, const Rear& b) { return a.distance2 < b.distance2; });
  rears.resize(std::min(rears.size(), Backend::kMostHeads - kMostFront));
  const float brightness = float(std::clamp(ITC_FLAG(tail_light_brightness), 0, 300)) / 100.0f;
  for (const Rear& r : rears) {
    const draws::CarLight& l = *r.light;
    Backend::Headlight to{};
    for (int i = 0; i < 3; i++) {
      to.place[i] = r.position[i] / r.strength;
      to.ahead[i] = l.direction[i];
      to.right[i] = l.up[(i + 1) % 3] * l.direction[(i + 2) % 3] - l.up[(i + 2) % 3] * l.direction[(i + 1) % 3];
      to.top[i] = l.up[i];
      to.color[i] = l.color[i] * r.strength * brightness;
    }
    to.color[3] = kRearHalf;
    to.wide[3] = kRearReach;  // (the rest 0: a tail light)
    lights_.push_back(to);
    places.push_back(l.car);
  }
}

void Headlights::Describe(const double eye[3], gpu::Backend::BeamRun& run) {
  from_eye_.assign(lights_.begin(), lights_.begin() + std::min(heads_, size_t(gpu::Backend::kHeadBeams)));
  for (gpu::Backend::Headlight& light : from_eye_) {
    for (int i = 0; i < 3; i++) {
      light.place[i] = float(double(light.place[i]) - eye[i]);
    }
  }
  run.heads = from_eye_.data();
  run.head_count = uint32_t(from_eye_.size());
}

}  // namespace native
