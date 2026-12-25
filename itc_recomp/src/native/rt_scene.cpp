// See rt_scene.h.

#include "native/rt_scene.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iterator>
#include <string>

#include "base/flags.h"
#include "base/log.h"
#include "cameras/precise_places.h"
#include "draws/cars/car.h"
#include "draws/course.h"
#include "draws/sprites/sprites.h"
#include "native/generated_camera_relative.h"
#include "native/generated_rt_car_lit_frag.h"
#include "native/generated_rt_course_lit.h"

ITC_FLAG_STRING(rt_debug, "", "ITC",
                "With --renderer=vulkan-rt, a debugging aid: what each pixel's camera ray hits in "
                "the rays' scene, drawn over the frame: full, split (the right half) or mix "
                "(every other pixel), a color a part or material; color, color-split or "
                "color-mix: the hits shaded; docs/ray-tracing.md");

ITC_FLAG_STRING(rt_car_reflections, "rt", "ITC",
                "With --renderer=vulkan-rt: what the cars' paint and windows reflect: rt (traced) or original "
                "(the game's picture of the surroundings, as the other renderers have it; faster)");
ITC_FLAG_STRING(rt_wing_mirrors, "rt", "ITC",
                "With --renderer=vulkan-rt: what the wing mirrors show: rt (what's beside and behind each, traced) "
                "or original (the game's rear-view picture, the same in both)");
ITC_FLAG_DECLARE(bool, log_gpu_frame_time);
ITC_FLAG_BOOL(rt_reflect_scenery, false, "ITC",
              "With --rt_car_reflections=rt: the cars reflect the far buildings and the sky that are really "
              "there too, not the game's picture past --rt_distance (the wing mirrors stay)");
ITC_FLAG_INT32(rt_distance, 150, "ITC",
               "With --renderer=vulkan-rt: how far the reflections' rays go, in meters; past it "
               "the game's picture is reflected");

ITC_FLAG_BOOL(rt_lamps, true, "ITC",
              "With --renderer=vulkan-rt: the street lamps light the cars, each with a ray for its "
              "shadow");
ITC_FLAG_BOOL(rt_lamp_shadows, true, "ITC",
              "With --renderer=vulkan-rt: the cars' shadows on the course cast by the street lamps, "
              "traced, in place of the game's ground shadows");
ITC_FLAG_BOOL(rt_bloom, false, "ITC",
              "With --renderer=vulkan-rt: the game's glow around lights (it was made for the baked "
              "light; needs --light_bloom too)");
ITC_FLAG_BOOL(rt_neon, true, "ITC",
              "With --renderer=vulkan-rt: the cars' neons are lights, traced, in place of the "
              "picture of them the game projects on the road");
ITC_FLAG_BOOL(rt_car_lights, true, "ITC",
              "With --renderer=vulkan-rt: every car's headlights, tail and brake lights light the "
              "road and the other cars, traced, in place of the game's headlights");
ITC_FLAG_INT32(rt_headlight_brightness, 100, "ITC",
               "With --renderer=vulkan-rt: how bright the headlights are, in percent");
ITC_FLAG_INT32(rt_headlight_distance, 30, "ITC",
               "With --rt_car_lights: how far the headlights reach, fading, in meters (20 to 200)");
ITC_FLAG_INT32(rt_brake_light_brightness, 40, "ITC",
               "With --renderer=vulkan-rt: how bright the tail and brake lights are, in percent");
ITC_FLAG_INT32(rt_neon_brightness, 100, "ITC",
               "With --renderer=vulkan-rt: how bright the neons are, in percent");
ITC_FLAG_INT32(rt_lamp_brightness, 100, "ITC",
               "With --renderer=vulkan-rt: how bright the street lamps are, in percent");
ITC_FLAG_BOOL(rt_course_lamps, true, "ITC",
              "With --renderer=vulkan-rt: the street lamps light the course in a race, traced, in "
              "place of the light in its vertices' color (needs --rt_car_lights)");
ITC_FLAG_BOOL(rt_cost_test, false, "ITC",
              "Debugging, with --renderer=vulkan-rt: in races, turn one ray traced effect down or off "
              "at a time, 4 seconds each, over and over, and log each change (with "
              "--log_gpu_frame_time: what each costs where the player is)");
ITC_FLAG_BOOL(rt_signs, true, "ITC",
              "With --rt_course_lamps: the course's signs and billboards shown as bright as their "
              "pictures are, and lighting the course and the cars, traced");
ITC_FLAG_BOOL(rt_windows, false, "ITC",
              "With --rt_signs: the buildings' lit windows light the course and the cars too (too "
              "little to see on the highway)");
ITC_FLAG_INT32(rt_sign_brightness, 100, "ITC",
               "With --rt_signs: how bright their light is, in percent");
ITC_FLAG_INT32(rt_ambient, 100, "ITC",
               "With --rt_course_lamps: how bright the light from all around (the sky, the city) is "
               "on the course, in percent");
ITC_FLAG_INT32(rt_tunnel_brightness, 100, "ITC",
               "With --renderer=vulkan-rt: how bright the tunnels' lamps are, in percent");
ITC_FLAG_INT32(rt_road_reflections, 100, "ITC",
               "With --rt_course_lamps: how strong the road's reflections are, in percent");
ITC_FLAG_INT32(rt_bounce, 100, "ITC",
               "With --rt_course_lamps: how strong the light is that the course and the cars throw "
               "on what's near them, in percent (0: none, and no rays for it)");
ITC_FLAG_INT32(rt_glass_reflections, 100, "ITC",
               "How much the buildings' glass reflects, in percent (0: nothing, and no rays for it)");
ITC_FLAG_INT32(rt_ambient_shadows, 100, "ITC",
               "How dark the shadows in the light from all around are (corners, under cars), in "
               "percent (0: none)");
ITC_FLAG_INT32(rt_bounces, 1, "ITC",
               "How many times light bounces (0 to 8; 0: none, the sky's light alone); a flat light "
               "stands for the rest");
ITC_FLAG_BOOL(rt_denoise, true, "ITC",
              "The sky's light, the bounced light and the road's reflections from few random rays a pixel, cleaned up over time and "
              "across the picture; off: the same rays for every pixel, which need more");
ITC_FLAG_INT32(rt_around_rays, 1, "ITC",
               "Rays a pixel for the sky's and the bounced light on the course (0 to 64; 0: a flat light)");
ITC_FLAG_INT32(rt_car_around_rays, 2, "ITC", "The same on the cars");
ITC_FLAG_INT32(rt_car_rays, 100, "ITC",
               "How many of the extra rays a car in view takes are traced, in percent (25 to 100): of "
               "--rt_car_around_rays and --rt_shadow_rays; below 100 only the brightest lamps and some of the signs have "
               "rays for their shadows on the cars, and on what they reflect, too");
ITC_FLAG_INT32(rt_reflection_rays, 1, "ITC", "Rays a pixel for the road's reflections (0 to 64)");
ITC_FLAG_INT32(rt_bounce_resolution, 100, "ITC",
               "With --rt_denoise: the resolution the bounced light and the sky's are traced at, in "
               "percent of each side (25 to 100): so many pixels a frame, by turns");
ITC_FLAG_INT32(rt_lamp_limit, 0, "ITC",
               "How many street and tunnel lamps have rays for their shadows at a place, the brightest "
               "there (1 to 30); the rest are taken to be as shadowed as those. 0: all of them");
ITC_FLAG_INT32(rt_light_distance, 0, "ITC",
               "How far from the camera street and tunnel lamps still light anything, in meters; they "
               "fade out over the last quarter. 0: all of them");
ITC_FLAG_INT32(rt_reflection_resolution, 100, "ITC",
               "With --rt_denoise: the resolution the road's reflections are traced at, in percent of "
               "each side (25 to 100): so many pixels a frame, by turns. 0, with or without it: no "
               "road reflections");
ITC_FLAG_BOOL(rt_cheap_bounce, false, "ITC",
              "Where a bounce lands, one shadow ray for all the lamps and cars' lights instead of one "
              "for each: faster, less exact");
ITC_FLAG_BOOL(rt_vrs, false, "ITC",
              "With --renderer=vulkan-rt: variable rate shading: the course and the cars are lit once "
              "for 2 or 4 pixels where the picture has little detail or moves fast (faster, a little "
              "softer; needs a GPU that can)");
ITC_FLAG_INT32(rt_vrs_strength, 100, "ITC",
               "With --rt_vrs: how much detail may be lost to it, in percent (50 to 1000)");
ITC_FLAG_BOOL(rt_vrs_debug, false, "ITC",
              "Debugging, with --rt_vrs: show in a corner how the 3D view is lit: red each pixel, "
              "yellow 2 at once, green 4");
ITC_FLAG_BOOL(rt_random_lamp, false, "ITC",
              "With --rt_denoise: where a bounce or the road's reflection lands, one shadow ray to a lamp picked at "
              "random by its brightness there, in place of one for each lamp: faster, more noise. The cheap ways, "
              "where on, are used instead");
ITC_FLAG_BOOL(rt_cheap_reflections, false, "ITC",
              "What the road reflects lit with one shadow ray for all the lamps and without the signs' "
              "light, instead of a ray for each: faster, less exact");
ITC_FLAG_INT32(rt_shadow_rays, 4, "ITC",
               "Rays a pixel and lamp for the soft shadows on the course near cars (1 to 64; 1: hard)");
ITC_FLAG_INT32(rt_baked_light, 0, "ITC",
               "With --rt_course_lamps: how much of the light in the course's vertices' color is "
               "kept, in percent");

namespace native {

namespace {

constexpr float kLampReach = 150.0f;  // meters; glsl/rt/scene.glsl's kLampReach2
// The tubes' height over their strips (which lie at the road), and their
// brightness at 100% for a strip drawn as the game draws a lit neon (its alpha
// 0.4): by eye.
constexpr float kNeonHeight = 0.07f;  // (at 0.12 the skirts hide the side ones)
constexpr float kNeonStrength = 0.9f;
// A car's tail lights and its brake lights together, at 100%: by eye.
constexpr float kTailStrength = 0.8f, kBrakeStrength = 3.0f;
// A lamp's glows (and the game's own rows of them) nearer each other than this
// are one lamp (Lights::FindNearest's merge distance).
constexpr float kLampMerge = 4.0f;
// At 100%, a lamp straight above from about 12.5 m (they hang 13 m up) lights as
// much as its color.
constexpr float kLampStrength = 172.0f;
// And on the course, whose lamps add up (30 or so reach a place): by eye.
constexpr float kCourseLampStrength = 0.5f * kLampStrength;
// A tunnel's lamps, in rows 6 m apart and lower: each this much of a street lamp (as strong
// as one, they lit the road some 6 times as much as a street's), and no farther than this.
constexpr float kTunnelStrength = 0.2f, kTunnelReach = 40.0f;

// The light from all around at 100%, by the sky's own color: by eye.
constexpr float kAmbientStrength = 0.5f;
// The road's reflections at 100%, of what course_lit.frag works out: by eye.
constexpr float kRoadReflections = 0.2f;
// A sign's light at 100%, over what its picture's brightness on screen would give: by eye.
constexpr float kSignStrength = 4.0f;
// A wall's windows: in sections this wide at most, the ones this near the camera; their
// picture (dim on average) is taken as this bright at most, for how far it's worth a ray.
constexpr float kWallSection = 24.0f, kWallsNear = 600.0f, kWallBrightest = 0.25f;
constexpr float kSignReach = 150.0f;  // at most
constexpr float kSignLeast = 0.5f, kSignMost = 600.0f;  // square meters: smaller and larger aren't signs
// The grid of the lamps on the course (glsl/rt/scene.glsl's): squares a side, meters.
constexpr int kLampSquares = 64;
constexpr float kLampSquare = 32.0f;

// --rt_reflect_scenery: far past the sky's dome, so nothing fades to the game's picture.
constexpr float kSceneryReach = 100000.0f;

constexpr uint8_t kCourseMask = 1;  // the instances' mask: the course, then 7 bits for the cars

// A mesh's structure is made once its triangles have stayed the same for
// this many frames (its groups are made over a few draws).
constexpr uint64_t kSettledFrames = 3;

// glsl/rt/scene.glsl's Geometry.
struct Geometry {
  uint64_t base, words, indices;
  uint32_t flags, variant;
  int32_t base_vertex;
  uint32_t lights;
  uint32_t textures[2];
  float vertex_color[4], base_color[4], ambient_diffuse[4], texture_alpha[4];
  float alpha_test[4];
  float offsets01[4], offsets23[4];
};
static_assert(sizeof(Geometry) == 160);
constexpr uint32_t kCar = 1, kIndex32 = 2, kIndicesOdd = 4, kMasked = 8, kGlowing = 16,
                   kSky = 32;  // flags
constexpr uint32_t kMaskStage = 11;  // the lights' mask, plmask00 (course.h, TexturesOf)
constexpr uint32_t kGlowStage = 10;  // the lighting projector's image (the neon), prjtx1
constexpr uint32_t kPointColors = 47, kPointHighlights = 55;  // PntLightColor, PntLightSpecularColor (PS c)
constexpr uint32_t kPointLit = 1u << 16;  // a course variant's, beside course.h's
// What a car program's surface is made of (variant).
constexpr uint32_t kTx0 = 1, kTx1 = 2, kTx2 = 4, kBaseColor = 8, kBaseOver = 16, kBaseAlpha = 32,
                   kTx1Over = 64, kUnlit = 128, kTexAlpha = 256, kDirectional = 512,
                   kTwoSided = 1024;

// By the pixel shader's number (draws/cars/car.h's variant; the defines
// glsl/materials/variants.txt gives each, in its order).
uint32_t CarFeatures(uint32_t pixel) {
  constexpr uint32_t kLit = kDirectional;
  constexpr uint32_t kLit0 = kLit | kTx0 | kTexAlpha, kLit1 = kLit | kTx1 | kTexAlpha,
                     kLit2 = kLit | kTx2 | kTexAlpha;
  constexpr uint32_t kFeatures[] = {
      kUnlit | kTx0 | kTexAlpha,  // 0
      kUnlit | kTx0 | kTexAlpha,
      kUnlit,
      kLit0,
      kLit0,
      kLit,  // 5
      kLit1,
      kLit,
      kLit0,
      kLit,
      kLit0,  // 10
      kLit,
      kLit0,
      kLit0,
      kLit1,
      kLit2,  // 15
      kLit0 | kTx1,
      kLit0,
      kLit,
      kLit,
      kLit0,  // 20
      kLit,
      kLit0,
      kLit2,
      kLit0 | kTx1,
      kLit0 | kBaseColor,  // 25
      kLit,
      kLit0,
      kLit | kTx0,
      kLit0,
      kLit | kTx0 | kBaseColor | kBaseAlpha,  // 30
      kLit | kTx0 | kBaseColor | kBaseOver | kBaseAlpha,
      kLit | kTx0,
      kTx0 | kTx1 | kTx1Over | kTwoSided,
  };
  return pixel < std::size(kFeatures) ? kFeatures[pixel] : kLit;
}

// `m` (columns) inverted; false if it can't be.
template <typename T>
bool Invert(const float m[16], T out[16]) {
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
      out[c * 4 + r] = T(a[r][4 + c]);
    }
  }
  return true;
}

}  // namespace

std::unique_ptr<RtScene> RtScene::Make(gpu::Backend& backend) {
  if (!backend.TracesRays()) {
    return nullptr;
  }
  draws::SetWantCarLights(ITC_FLAG(rt_car_lights));
  draws::SetWantBloom(ITC_FLAG(rt_bloom));
  return std::unique_ptr<RtScene>(new RtScene(backend));
}

RtScene::RtScene(gpu::Backend& backend) : backend_(backend) {
  const std::string& debug = ITC_FLAG(rt_debug);
  debug_shaded_ = debug.starts_with("color");
  debug_ = debug == "full" || debug == "color"          ? 1
           : debug == "split" || debug == "color-split" ? 2
           : debug == "mix" || debug == "color-mix"     ? 3
                                                        : 0;
  if (!debug.empty() && !debug_) {
    ITC_LOG_WARN("native renderer: --rt_debug={}: not full, split, mix, color, color-split or color-mix", debug);
  }
}

void RtScene::Block(uint32_t block, const uint8_t* bytes, uint32_t size) {
  // (The largest that's read: the course's lights. The UI's and others'
  // larger ones aren't.)
  if (size <= draws::course::lights::kSlots * 16) {
    BlockBytes& to = blocks_[block];
    to.resize(size / 4);
    std::memcpy(to.data(), bytes, to.size() * 4);
  }
}

void RtScene::MeshMade(uint32_t mesh, const uint8_t* vertices, uint32_t bytes, uint32_t stride,
                       const uint8_t* indices, uint32_t index_bytes, bool index_32bit) {
  namespace light = draws::sprites::instance;
  if (stride == draws::cars::vertex::kStride && index_bytes) {
    FindStrips(mesh, vertices, bytes, indices, index_bytes, index_32bit);
  }
  if (stride == draws::course::vertex::kBaseStride && index_bytes) {
    KeepCourse(mesh, vertices, bytes, indices, index_bytes, index_32bit);
  }
  if (!index_bytes && stride == light::kStride) {
    lamps_changed_ = true;
    std::vector<Lamp>& lamps = lamps_[mesh];
    lamps.clear();
    for (uint32_t at = 0; at + stride <= bytes; at += stride) {
      Lamp& lamp = lamps.emplace_back();
      std::memcpy(lamp.position, vertices + at + light::kPosition, sizeof(lamp.position));
      std::memcpy(lamp.color, vertices + at + light::kColor, sizeof(lamp.color));
      for (float& c : lamp.color) {
        c /= 255.0f;
      }
      // (The game draws no glow for a tunnel's: their size is 0.)
      float size;
      std::memcpy(&size, vertices + at + light::kSize, sizeof(size));
      lamp.tunnel = size == 0.0f;
      for (float& c : lamp.color) {
        c *= lamp.tunnel ? kTunnelStrength * float(std::max(ITC_FLAG(rt_tunnel_brightness), 0)) / 100.0f : 1.0f;
      }
    }
    return;
  }
  for (uint32_t at = 0; stride >= 12 && at + 12 <= bytes; at += stride) {
    float p[3];
    std::memcpy(p, vertices + at, sizeof(p));
    if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) {
      not_finite_.insert(mesh);
      ITC_LOG_WARN("rt scene: mesh {} has a position that isn't finite: left out", mesh);
      return;
    }
  }
}

void RtScene::Destroy(Mesh& mesh) {
  for (gpu::TraceMesh*& traced : mesh.traced) {
    backend_.DestroyTraceMesh(traced);
    traced = nullptr;
  }
}

void RtScene::MeshChanged(uint32_t mesh) {
  auto it = meshes_.find(mesh);
  if (it != meshes_.end()) {
    // Its triangles' order is another now; found again as it's drawn.
    Destroy(it->second);
    meshes_.erase(it);
    remade_++;
  }
}

void RtScene::MeshDropped(uint32_t mesh) {
  auto it = meshes_.find(mesh);
  if (it != meshes_.end()) {
    Destroy(it->second);
    meshes_.erase(it);
  }
  not_finite_.erase(mesh);
  lamps_changed_ |= lamps_.erase(mesh) != 0;
  strips_.erase(mesh);
  kept_.erase(mesh);
}

void RtScene::FindStrips(uint32_t mesh, const uint8_t* vertices, uint32_t bytes,
                         const uint8_t* indices, uint32_t index_bytes, bool index_32bit) {
  namespace v = draws::cars::vertex;
  constexpr uint32_t kMostVertices = 256;  // (a neon's have 6 a strip)
  const uint32_t count = bytes / v::kStride;
  const uint32_t index_count = index_bytes / (index_32bit ? 4 : 2);
  if (count < 4 || count > kMostVertices) {
    return;
  }
  auto read = [&](uint32_t vertex, uint32_t offset, float* to, uint32_t n) {
    std::memcpy(to, vertices + size_t(vertex) * v::kStride + offset, n * sizeof(float));
  };
  // All on the road, facing up (the garage's copies have no normals: 0).
  for (uint32_t i = 0; i < count; i++) {
    float p[3], n[3];
    read(i, v::kPosition, p, 3);
    read(i, v::kNormal, n, 3);
    const bool none = n[0] == 0.0f && n[1] == 0.0f && n[2] == 0.0f;
    if (!(std::abs(p[1]) < 0.15f) || !(n[1] > 0.99f || none)) {
      return;
    }
  }
  // The strips: triangles joined by their vertices.
  std::vector<uint32_t> strip(count);
  for (uint32_t i = 0; i < count; i++) {
    strip[i] = i;
  }
  auto root = [&](uint32_t i) {
    while (strip[i] != i) {
      i = strip[i] = strip[strip[i]];
    }
    return i;
  };
  for (uint32_t i = 0; i + 3 <= index_count; i += 3) {
    uint32_t t[3];
    for (uint32_t k = 0; k < 3; k++) {
      uint16_t narrow = 0;
      if (index_32bit) {
        std::memcpy(&t[k], indices + (i + k) * 4, 4);
      } else {
        std::memcpy(&narrow, indices + (i + k) * 2, 2);
        t[k] = narrow;
      }
      if (t[k] >= count) {
        return;
      }
    }
    strip[root(t[1])] = root(t[0]);
    strip[root(t[2])] = root(t[0]);
  }
  std::vector<Strip>& strips = strips_[mesh];
  strips.clear();
  for (uint32_t r = 0; r < count; r++) {
    if (root(r) != r) {
      continue;
    }
    float low[3] = {1e9f, 1e9f, 1e9f}, high[3] = {-1e9f, -1e9f, -1e9f};
    float uv_low[2] = {1e9f, 1e9f}, uv_high[2] = {-1e9f, -1e9f};
    for (uint32_t i = 0; i < count; i++) {
      if (root(i) != r) {
        continue;
      }
      float p[3], uv[2], offset[2];
      read(i, v::kPosition, p, 3);
      read(i, v::kUv0, uv, 2);
      read(i, v::kOffsets01, offset, 2);
      for (int k = 0; k < 3; k++) {
        low[k] = std::min(low[k], p[k]);
        high[k] = std::max(high[k], p[k]);
      }
      for (int k = 0; k < 2; k++) {
        uv_low[k] = std::min(uv_low[k], uv[k] + offset[k]);
        uv_high[k] = std::max(uv_high[k], uv[k] + offset[k]);
      }
    }
    // A tube along its longer side, through the middle. The picture is half a
    // tube's glow: its middle at the least u, its end at the most, the tube
    // halfway up v.
    const int along = high[0] - low[0] > high[2] - low[2] ? 0 : 2;
    if (high[along] - low[along] < 0.01f) {
      continue;
    }
    Strip s{};
    for (int k = 0; k < 3; k++) {
      s.a[k] = s.b[k] = (low[k] + high[k]) * 0.5f;
    }
    // (An LED kit's lights are squares, each the picture of one: a point.)
    const float sides[2] = {high[0] - low[0], high[2] - low[2]};
    const bool led = std::max(sides[0], sides[1]) < 1.3f * std::min(sides[0], sides[1]);
    if (!led) {
      s.a[along] = low[along];
      s.b[along] = high[along];
    }
    s.a[1] = s.b[1] = s.a[1] + kNeonHeight;
    s.middle[0] = led ? (uv_low[0] + uv_high[0]) * 0.5f : uv_low[0];
    s.end[0] = led ? s.middle[0] : uv_high[0];
    s.middle[1] = s.end[1] = (uv_low[1] + uv_high[1]) * 0.5f;
    strips.push_back(s);
  }
}

uint32_t RtScene::AddNeon(const Resolve& resolve) {
  uint32_t count = 0;
  const float brightness = kNeonStrength / 0.4f * float(std::max(ITC_FLAG(rt_neon_brightness), 0)) / 100.0f;
  for (const Neon& neon : neons_) {
    const auto material = blocks_.find(neon.draw.blocks[3]);
    const auto texture = AddTexture(neon.draw.textures[0], 0, resolve);
    if (!texture || material == blocks_.end() ||
        material->second.size() < 4 * (draws::cars::material::kOffsets01 + 1)) {
      continue;
    }
    const float* m = material->second.data();
    const float level = m[4 * draws::cars::material::kMatColorVS + 3];  // (it blinks)
    const float* offset = m + 4 * draws::cars::material::kOffsets01;
    if (!(level > 0.0f)) {
      continue;
    }
    for (const Strip& s : strips_[neon.mesh]) {
      float ends[2][3];
      for (int e = 0; e < 2; e++) {
        const float* p = e ? s.b : s.a;
        for (int k = 0; k < 3; k++) {
          ends[e][k] = neon.world[k] * p[0] + neon.world[4 + k] * p[1] + neon.world[8 + k] * p[2] +
                       neon.world[12 + k];
        }
      }
      lights_.insert(lights_.end(),
                     {ends[0][0], ends[0][1], ends[0][2], level * brightness,
                      ends[1][0], ends[1][1], ends[1][2], float(*texture),
                      s.middle[0] + offset[0], s.middle[1] + offset[1],
                      s.end[0] + offset[0], s.end[1] + offset[1]});
      count++;
    }
  }
  return count;
}

void RtScene::AddRange(uint32_t id, bool course, const draws::Draw& d) {
  if (not_finite_.contains(id)) {
    return;
  }
  const uint32_t test = 4 * (course ? draws::course::material::kAlphaTest
                                    : draws::cars::material::kAlphaTest);
  const auto material = blocks_.find(d.blocks[3]);
  const bool opaque = material == blocks_.end() || material->second.size() <= test ||
                      material->second[test] == 7.0f;
  Mesh& mesh = meshes_[id];
  mesh.course = course;
  auto [range, added] = mesh.ranges.try_emplace(
      Range{d.first_index, d.index_count, d.base_vertex}, Material{opaque, d.state.cull == uint8_t(gpu::CullMode::kNone), d});
  if (added) {
    mesh.wanted = true;
    mesh.changed = frame_;
  } else {
    range->second.draw = d;
  }
}

bool RtScene::IsSky(const draws::Draw& d) const {
  // Drawn behind everything, with a camera that turns but stays at 0.
  const auto pass = blocks_.find(d.blocks[0]);
  if (d.state.z_enable || pass == blocks_.end() ||
      pass->second.size() < 4 * draws::course::pass::kSlots) {
    return false;
  }
  // (Not so what's measured from the main camera: its block has the place taken off.)
  const float* place = pass->second.data() + 4 * draws::course::pass::kFlags;
  if (draws::camera_relative::Supported() && (place[1] != 0.0f || place[3] != 0.0f)) {
    return false;
  }
  const float* last = pass->second.data() + 4 * (draws::course::pass::kViewProjection + 3);
  return std::abs(last[0]) < 0.01f && std::abs(last[1]) < 0.01f && std::abs(last[3]) < 0.01f;
}

void RtScene::CourseDrawn(const draws::Draw& d) {
  // See-through materials and what isn't a list of triangles are left out.
  if (d.program != draws::Program::kCourse || d.course.kind == draws::course::Kind::kFog ||
      d.state.blend || !d.index_count || d.topology != uint8_t(gpu::Topology::kTriangleList)) {
    return;
  }
  course_draws_.push_back({d.blocks[0], d});
  pass_blocks_[d.blocks[0]]++;
}

uint32_t RtScene::Camera() const {
  if (garage_) {
    return kGarageCamera;
  }
  uint32_t block = 0, most = 0;
  for (const auto& [id, count] : pass_blocks_) {
    if (count > most) {
      block = id;
      most = count;
    }
  }
  return block;
}

void RtScene::MeasureFrom(const draws::camera_relative::Camera& from) {
  const cameras::precise::Double3 moved = {from.x - from_.x, from.y - from_.y, from.z - from_.z};
  from_ = from;
  if (moved[0] == 0.0 && moved[1] == 0.0 && moved[2] == 0.0) {
    return;
  }
  auto move = [&moved](float place[3]) {
    for (int i = 0; i < 3; i++) {
      place[i] = float(double(place[i]) - moved[i]);
    }
  };
  for (float* projection : {last_projection_, motion_projection_}) {
    draws::camera_relative::Matrix m;
    std::copy_n(projection, 16, m.begin());
    m = cameras::precise::MovedTo(m, moved);
    std::copy(m.begin(), m.end(), projection);
  }
  for (int c = 0; c < 4; c++) {
    for (int i = 0; i < 3; i++) {
      float& to = last_to_world_[c * 4 + i];
      to = float(double(to) - moved[i] * double(last_to_world_[c * 4 + 3]));
    }
  }
  move(last_eye_);
  move(motion_eye_);
  for (Instance& part : last_parts_) {
    move(&part.world[12]);
  }
}

std::array<float, 3> RtScene::InWorld(const float at[3]) const {
  return {float(double(at[0]) + from_.x), float(double(at[1]) + from_.y),
          float(double(at[2]) + from_.z)};
}

void RtScene::BeginBuild(const draws::Packet& packet) {
  frame_++;
  MeasureFrom(packet.from);
  BeginGarage(packet);
  // The course: what the last frame's main view drew with the camera's own
  // block.
  const uint32_t camera = Camera();
  camera_ = camera;
  for (const CourseDraw& d : course_draws_) {
    if (d.pass_block == camera) {
      AddRange(d.draw.mesh, true, d.draw);
    } else if (IsSky(d.draw)) {
      AddRange(d.draw.mesh, true, d.draw);
      if (const auto sky = meshes_.find(d.draw.mesh); sky != meshes_.end()) {
        sky->second.sky = true;
      }
    }
  }
  course_draws_.clear();
  pass_blocks_.clear();
  // The cars' rigid parts, by this frame's matrices: a part once, whichever
  // passes and materials draw it.
  parts_.clear();
  part_of_block_.clear();
  neons_.clear();
  for (const draws::List& list : packet.lists) {
    for (const draws::Draw& d : list.draws) {
      // A neon's picture, added into the lighting projector's: a tube of ours.
      if (d.program == draws::Program::kCars && d.state.blend &&
          d.state.dst_color == uint8_t(gpu::BlendFactor::kOne) && ITC_FLAG(rt_neon)) {
        const auto object = blocks_.find(d.blocks[1]);
        if (strips_.contains(d.mesh) && object != blocks_.end() &&
            object->second.size() >= 4 * (draws::cars::object::kWorld + 4)) {
          Neon neon{d.mesh, {}, d};
          std::memcpy(neon.world.data(), object->second.data() + 4 * draws::cars::object::kWorld,
                      sizeof(neon.world));
          if (std::none_of(neons_.begin(), neons_.end(), [&](const Neon& n) {
                return n.mesh == neon.mesh && n.world == neon.world;
              })) {
            neons_.push_back(neon);
          }
        }
      }
      if (d.program != draws::Program::kCars || d.index_mesh || !d.index_count ||
          d.state.write_mask == 0 || d.state.blend ||
          d.topology != uint8_t(gpu::Topology::kTriangleList)) {
        continue;
      }
      const auto object = blocks_.find(d.blocks[1]);
      if (object == blocks_.end() || object->second.size() < 4 * (draws::cars::object::kWorld + 4)) {
        continue;
      }
      AddRange(d.mesh, false, d);
      Instance part{d.mesh, d.blocks[0], d.blocks[1], {}, 0};
      std::memcpy(part.world.data(), object->second.data() + 4 * draws::cars::object::kWorld,
                  sizeof(part.world));
      // (A part's draws follow each other.)
      bool there = false;
      for (size_t i = parts_.size(); i-- > 0 && !there;) {
        there = parts_[i].mesh == part.mesh &&
                std::memcmp(parts_[i].world.data(), part.world.data(), sizeof(part.world)) == 0;
        if (there) {
          part_of_block_[d.blocks[1]] = uint32_t(i);
        }
      }
      if (!there && std::all_of(part.world.begin(), part.world.end(),
                                [](float v) { return std::isfinite(v); })) {
        part_of_block_[d.blocks[1]] = uint32_t(parts_.size());
        parts_.push_back(part);
      }
    }
  }
  GroupCars();
}

void RtScene::GroupCars() {
  // A car's body parts all have its own matrix; its wheels and the like have
  // theirs, up to 1.7 m from it. So: the matrices by how many parts share
  // them, each a car's unless a car is already that near, then every part to
  // the nearest car.
  struct Placement {
    const float* world;
    uint32_t parts;
  };
  std::vector<Placement> placements;
  for (const Instance& part : parts_) {
    auto same = std::find_if(placements.begin(), placements.end(), [&](const Placement& p) {
      return std::memcmp(p.world, part.world.data(), sizeof(part.world)) == 0;
    });
    if (same != placements.end()) {
      same->parts++;
    } else {
      placements.push_back({part.world.data(), 1});
    }
  }
  std::stable_sort(placements.begin(), placements.end(),
                   [](const Placement& a, const Placement& b) { return a.parts > b.parts; });
  auto distance2 = [](const float* a, const float* b) {
    const float x = a[12] - b[12], y = a[13] - b[13], z = a[14] - b[14];
    return x * x + y * y + z * z;
  };
  constexpr float kReach = 1.75f;
  std::vector<const float*> cars;
  for (const Placement& p : placements) {
    if (std::none_of(cars.begin(), cars.end(), [&](const float* car) {
          return distance2(car, p.world) < kReach * kReach;
        })) {
      cars.push_back(p.world);
    }
  }
  for (Instance& part : parts_) {
    size_t nearest = 0;
    for (size_t i = 1; i < cars.size(); i++) {
      if (distance2(cars[i], part.world.data()) < distance2(cars[nearest], part.world.data())) {
        nearest = i;
      }
    }
    // (With more than 7 cars two share a bit and don't reflect each other.)
    part.mask = uint8_t(2u << (nearest % 7));
    part.car = uint32_t(nearest);
  }
  car_places_.clear();
  for (const float* car : cars) {
    car_places_.push_back({{car[12], car[13], car[14]}});
  }
}

const float* RtScene::CameraEye() const {
  const auto pass = blocks_.find(camera_);
  return pass == blocks_.end() || pass->second.size() < 4 * draws::course::pass::kSlots
             ? nullptr
             : pass->second.data() + 4 * draws::course::pass::kEye;
}

float RtScene::LampShown(const Lamp& lamp, const float* eye) {
  const float most = float(ITC_FLAG(rt_light_distance));
  if (most <= 0.0f || !eye) {
    return 1.0f;
  }
  const float away = std::hypot(lamp.position[0] - eye[0], lamp.position[2] - eye[2]);
  return std::clamp((most - away) / (0.25f * most), 0.0f, 1.0f);
}

void RtScene::AddLamps() {
  if (!ITC_FLAG(rt_lamps) && !ITC_FLAG(rt_lamp_shadows)) {
    return;
  }
  const float brightness = kLampStrength * float(std::max(ITC_FLAG(rt_lamp_brightness), 0)) / 100.0f *
                           ParkingAreaFileLamps();
  const float* seen_from = CameraEye();
  const std::array<float, 3> world_eye = seen_from ? InWorld(seen_from) : std::array<float, 3>{};
  const float* eye = seen_from ? world_eye.data() : nullptr;
  std::vector<std::pair<float, const Lamp*>> near;
  for (CarPlace& car : car_places_) {
    near.clear();
    const std::array<float, 3> at = InWorld(car.at);
    for (const auto& [mesh, lamps] : lamps_) {
      for (const Lamp& lamp : lamps) {
        const float x = lamp.position[0] - at[0], y = lamp.position[1] - at[1],
                    z = lamp.position[2] - at[2];
        const float distance2 = x * x + y * y + z * z;
        if (y > 0.0f && distance2 < lamp.reach() * lamp.reach() && LampShown(lamp, eye) > 0.0f) {
          near.emplace_back(distance2, &lamp);
        }
      }
    }
    std::sort(near.begin(), near.end());
    std::vector<const Lamp*>& taken = taken_;
    taken.clear();
    car.lamps_first = uint32_t(lights_.size() / 4);
    car.lamp_count = 0;
    for (const auto& [distance2, lamp] : near) {
      const bool same = std::any_of(taken.begin(), taken.end(), [lamp = lamp](const Lamp* other) {
        const float x = lamp->position[0] - other->position[0],
                    y = lamp->position[1] - other->position[1],
                    z = lamp->position[2] - other->position[2];
        return x * x + y * y + z * z < kLampMerge * kLampMerge;
      });
      if (same) {
        continue;
      }
      taken.push_back(lamp);
      car.lamp_count++;
      const float shown = brightness * LampShown(*lamp, eye);
      const std::array<float, 3> place = Measured(lamp->position);
      lights_.insert(lights_.end(), {place[0], place[1], place[2], 0.0f,
                                     lamp->color[0] * shown, lamp->color[1] * shown,
                                     lamp->color[2] * shown, 0.0f});
    }
  }
  cars_first_ = uint32_t(lights_.size() / 4);
  for (const CarPlace& car : car_places_) {
    lights_.insert(lights_.end(), {car.at[0], car.at[1], car.at[2], 0.0f, float(car.lamps_first),
                                   float(car.lamp_count), 0.0f, 0.0f});
  }
}

float RtScene::Lamp::reach() const { return tunnel ? kTunnelReach : kLampReach; }

void RtScene::AddCourseLamps() {
  course_lamps_ = 0;
  if (!ITC_FLAG(rt_course_lamps) || !ITC_FLAG(rt_car_lights) || !traced_) {
    return;
  }
  if (lamps_changed_) {
    lamps_changed_ = false;
    all_lamps_.clear();
    // One a place: the ones already taken, by the kLampMerge square they're in.
    std::unordered_map<uint64_t, std::vector<uint32_t>> squares;
    auto square = [](int32_t x, int32_t z) { return uint64_t(uint32_t(x)) << 32 | uint32_t(z); };
    for (const auto& [mesh, lamps] : lamps_) {
      for (const Lamp& lamp : lamps) {
        const int32_t sx = int32_t(std::floor(lamp.position[0] / kLampMerge)),
                      sz = int32_t(std::floor(lamp.position[2] / kLampMerge));
        bool same = false;
        for (int32_t n = 0; n < 9 && !same; n++) {
          const auto near = squares.find(square(sx + n % 3 - 1, sz + n / 3 - 1));
          same = near != squares.end() &&
                 std::any_of(near->second.begin(), near->second.end(), [&](uint32_t other) {
                   const float* o = all_lamps_[other].position;
                   const float x = lamp.position[0] - o[0], y = lamp.position[1] - o[1],
                               z = lamp.position[2] - o[2];
                   return x * x + y * y + z * z < kLampMerge * kLampMerge;
                 });
        }
        if (!same) {
          squares[square(sx, sz)].push_back(uint32_t(all_lamps_.size()));
          all_lamps_.push_back(lamp);
        }
      }
    }
  }
  // The grid, the camera in its middle; the lamps that reach one of its squares.
  const float* seen_from = CameraEye();
  if (!seen_from) {
    return;
  }
  const std::array<float, 3> world_eye = InWorld(seen_from);
  const float* eye = world_eye.data();
  constexpr float kHalf = kLampSquare * kLampSquares / 2;
  const float corner[2] = {(std::floor(eye[0] / kLampSquare)) * kLampSquare - kHalf,
                           (std::floor(eye[2] / kLampSquare)) * kLampSquare - kHalf};
  const float brightness = kCourseLampStrength * float(std::max(ITC_FLAG(rt_lamp_brightness), 0)) / 100.0f *
                           ParkingAreaFileLamps();
  corner_[0] = corner[0];
  corner_[1] = corner[1];
  const uint32_t first = uint32_t(lights_.size() / 4);
  std::vector<Reach> reaches;
  const Lamp* left_out = nullptr;
  auto add = [&](const Lamp& lamp, float strength) {
    reaches.push_back({lamp.position[0], lamp.position[2], lamp.reach()});
    const std::array<float, 3> place = Measured(lamp.position);
    lights_.insert(lights_.end(), {place[0], place[1], place[2], lamp.tunnel ? 1.0f : 0.0f,
                                   lamp.color[0] * strength, lamp.color[1] * strength,
                                   lamp.color[2] * strength, 0.0f});
  };
  for (const Lamp& lamp : all_lamps_) {
    const float x = lamp.position[0] - corner[0], z = lamp.position[2] - corner[1];
    if (std::min(x, z) < -kLampReach || std::max(x, z) > 2 * kHalf + kLampReach) {
      continue;
    }
    const float shown = LampShown(lamp, eye);
    if (shown > 0.0f) {
      add(lamp, brightness * shown);
    } else {
      left_out = &lamp;
    }
  }
  if (reaches.empty() && left_out) {
    add(*left_out, 0.0f);  // (with no lamps at all the course would get its baked light back)
  }
  if (ITC_FLAG(log_gpu_frame_time)) [[unlikely]] {
    // (Which of the log's seconds are in a tunnel.)
    static uint32_t frames = 0;
    if (frames++ % 30 == 0) {
      const auto near = std::count_if(all_lamps_.begin(), all_lamps_.end(), [eye](const Lamp& lamp) {
        return lamp.tunnel &&
               std::hypot(lamp.position[0] - eye[0], lamp.position[1] - eye[1], lamp.position[2] - eye[2]) < 40.0f;
      });
      ITC_LOG_INFO("rt lamps: {} in the table, {} tunnel lamps within 40 m", reaches.size(), near);
    }
  }
  course_lamps_ = uint32_t(reaches.size());
  const uint32_t grid = AddGrid(reaches);
  lights_[6] = float(first);
  lights_[7] = float(course_lamps_);
  lights_[8] = float(std::max(ITC_FLAG(rt_baked_light), 0)) / 100.0f;
  lights_[9] = float(double(corner[0]) - from_.x);
  lights_[10] = float(double(corner[1]) - from_.z);
  lights_[11] = float(grid);
}

uint32_t RtScene::AddGrid(const std::vector<Reach>& reaches) {
  lamp_squares_.resize(kLampSquares * kLampSquares);
  for (std::vector<uint32_t>& square : lamp_squares_) {
    square.clear();
  }
  for (uint32_t n = 0; n < reaches.size(); n++) {
    const float x = reaches[n].x - corner_[0], z = reaches[n].z - corner_[1], reach = reaches[n].reach;
    auto squares = [](float from, float to) {
      return std::pair(std::max(int(std::floor(from / kLampSquare)), 0),
                       std::min(int(std::floor(to / kLampSquare)), kLampSquares - 1));
    };
    const auto [x0, x1] = squares(x - reach, x + reach);
    const auto [z0, z1] = squares(z - reach, z + reach);
    for (int j = z0; j <= z1; j++) {
      for (int i = x0; i <= x1; i++) {
        const float dx = x - std::clamp(x, i * kLampSquare, (i + 1) * kLampSquare),
                    dz = z - std::clamp(z, j * kLampSquare, (j + 1) * kLampSquare);
        if (dx * dx + dz * dz < reach * reach) {
          lamp_squares_[j * kLampSquares + i].push_back(n);
        }
      }
    }
  }
  const uint32_t grid = uint32_t(lights_.size() / 4);
  uint32_t place = 0;
  for (const std::vector<uint32_t>& square : lamp_squares_) {
    lights_.insert(lights_.end(), {float(place), float(square.size())});
    place += uint32_t(square.size());
  }
  for (const std::vector<uint32_t>& square : lamp_squares_) {
    lights_.insert(lights_.end(), square.begin(), square.end());
  }
  lights_.resize((lights_.size() + 3) / 4 * 4);
  return grid;
}

void RtScene::KeepCourse(uint32_t mesh, const uint8_t* vertices, uint32_t bytes,
                         const uint8_t* indices, uint32_t index_bytes, bool index_32bit) {
  namespace v = draws::course::vertex;
  kept_.erase(mesh);
  Kept kept;
  auto half = [](uint16_t h) {
    const int exponent = h >> 10 & 31, fraction = h & 1023;
    const float value = exponent ? std::ldexp(float(1024 + fraction), exponent - 25)
                                 : std::ldexp(float(fraction), -24);
    return h & 0x8000 ? -value : value;
  };
  kept.vertices.resize(bytes / v::kBaseStride);
  for (size_t n = 0; n < kept.vertices.size(); n++) {
    const uint8_t* at = vertices + n * v::kBaseStride;
    Kept::Vertex& to = kept.vertices[n];
    std::memcpy(to.position, at + v::kPosition, sizeof(to.position));
    uint16_t uv[4];
    std::memcpy(uv, at + v::kUv0, 4);
    std::memcpy(uv + 2, at + v::kUv1, 4);
    for (int k = 0; k < 4; k++) {
      to.uv[k / 2][k % 2] = half(uv[k]);
    }
    to.alpha = float(at[v::kColor + 3]) / 255.0f;
    to.white = std::min({at[v::kColor], at[v::kColor + 1], at[v::kColor + 2]}) >= 250;
  }
  kept.indices.resize(index_bytes / (index_32bit ? 4 : 2));
  if (index_32bit) {
    std::memcpy(kept.indices.data(), indices, kept.indices.size() * 4);
  } else {
    for (size_t n = 0; n < kept.indices.size(); n++) {
      uint16_t index;
      std::memcpy(&index, indices + n * 2, 2);
      kept.indices[n] = index;
    }
  }
  kept_.emplace(mesh, std::move(kept));
}

void RtScene::IndicesChanged(uint32_t mesh, uint32_t offset, const uint8_t* bytes, uint32_t size) {
  const auto kept = kept_.find(mesh);
  if (kept != kept_.end() && size_t(offset) + size <= kept->second.indices.size() * 4) {
    std::memcpy(reinterpret_cast<uint8_t*>(kept->second.indices.data()) + offset, bytes, size);
  }
}

void RtScene::FindSigns(uint32_t id, Mesh& mesh) {
  mesh.signs.clear();
  const auto kept = kept_.find(id);
  if (!mesh.course || mesh.sky || kept == kept_.end()) {
    return;
  }
  using Vec = std::array<float, 3>;
  auto minus = [](const float* a, const float* b) { return Vec{a[0] - b[0], a[1] - b[1], a[2] - b[2]}; };
  auto dot = [](const Vec& a, const Vec& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
  auto cross = [](const Vec& a, const Vec& b) {
    return Vec{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
  };
  struct Triangle {
    uint32_t v[3];
    const Kept::Vertex* at[3];
    Vec normal;
    float area;
  };
  const Kept& from_mesh = kept->second;
  for (const auto& [range, material] : mesh.ranges) {
    // A wall: its first texture unshaded (the windows), the second shaded over it.
    namespace has = draws::course::variant;
    const uint32_t shading = has::kTwoTextures | has::kDetailBlend | has::kShadeBase |
                             has::kShadeDetail | has::kShadeResult;
    const bool wall = ITC_FLAG(rt_windows) && (material.draw.course.variant & shading) ==
                          (has::kTwoTextures | has::kDetailBlend | has::kShadeDetail);
    std::vector<Triangle> triangles;
    for (uint32_t n = range.first; n + 3 <= range.first + range.count && n + 3 <= from_mesh.indices.size(); n += 3) {
      Triangle t;
      bool all = true;
      for (int k = 0; k < 3 && all; k++) {
        t.v[k] = uint32_t(int32_t(from_mesh.indices[n + k]) + range.base);
        all = t.v[k] < from_mesh.vertices.size() && (wall || from_mesh.vertices[t.v[k]].white);
        t.at[k] = all ? &from_mesh.vertices[t.v[k]] : nullptr;
      }
      if (!all) {
        continue;
      }
      t.normal = cross(minus(t.at[1]->position, t.at[0]->position), minus(t.at[2]->position, t.at[0]->position));
      const float length = std::sqrt(dot(t.normal, t.normal));
      if (length < 1e-3f || std::abs(t.normal[1]) > 0.5f * length) {
        continue;  // (nothing, or not upright)
      }
      for (float& c : t.normal) {
        c /= length;
      }
      t.area = length / 2;
      triangles.push_back(t);
    }
    // Together: triangles the same way that share a corner's place (a wall's, its
    // picture's coordinates too).
    std::vector<uint32_t> group(triangles.size());
    for (uint32_t n = 0; n < group.size(); n++) {
      group[n] = n;
    }
    auto root = [&](uint32_t n) {
      while (group[n] != n) {
        n = group[n] = group[group[n]];
      }
      return n;
    };
    std::map<std::array<int64_t, 8>, uint32_t> corners;
    for (uint32_t n = 0; n < triangles.size(); n++) {
      for (const Kept::Vertex* at : triangles[n].at) {
        std::array<int64_t, 8> key{};
        for (int k = 0; k < 3; k++) {
          key[k] = std::llround(at->position[k] * 50.0f);
          key[k + 3] = std::llround(triangles[n].normal[k] * 8.0f);
        }
        for (int k = 0; wall && k < 2; k++) {
          key[k + 6] = std::llround(at->uv[0][k] * 64.0f);
        }
        const auto [known, added] = corners.try_emplace(key, n);
        if (!added) {
          group[root(n)] = root(known->second);
        }
      }
    }
    std::map<uint32_t, std::vector<const Triangle*>> pieces;
    for (uint32_t n = 0; n < triangles.size(); n++) {
      pieces[root(n)].push_back(&triangles[n]);
    }
    for (const auto& [first, piece] : pieces) {
      const Triangle& t = **std::max_element(
          piece.begin(), piece.end(), [](auto* a, auto* b) { return a->area < b->area; });
      const Vec normal = t.normal;
      Vec right = cross({0.0f, 1.0f, 0.0f}, normal);
      const float length = std::sqrt(dot(right, right));
      for (float& c : right) {
        c /= length;
      }
      const Vec up = cross(normal, right);
      float low[2] = {INFINITY, INFINITY}, high[2] = {-INFINITY, -INFINITY}, area = 0.0f;
      for (const Triangle* p : piece) {
        area += p->area;
        for (const Kept::Vertex* at : p->at) {
          const Vec from = minus(at->position, t.at[0]->position);
          const float place[2] = {dot(from, right), dot(from, up)};
          for (int k = 0; k < 2; k++) {
            low[k] = std::min(low[k], place[k]);
            high[k] = std::max(high[k], place[k]);
          }
        }
      }
      // (One that's mostly holes, or a row of small ones, isn't one board.)
      const float whole = (high[0] - low[0]) * (high[1] - low[1]);
      if (area < kSignLeast || (!wall && area > kSignMost) || area < 0.4f * whole) {
        continue;
      }
      // The picture's coordinates along its sides, from the first triangle's.
      const Vec a = minus(t.at[1]->position, t.at[0]->position), b = minus(t.at[2]->position, t.at[0]->position);
      const float ax = dot(a, right), ay = dot(a, up), bx = dot(b, right), by = dot(b, up);
      const float across = ax * by - ay * bx;
      Sign sign{};
      sign.range = range;
      sign.vertex = t.v[0];
      sign.wall = wall;
      sign.covered = (t.at[0]->alpha + t.at[1]->alpha + t.at[2]->alpha) / 3.0f;
      // (A sign whole, a wall in sections.)
      const float size[2] = {high[0] - low[0], high[1] - low[1]};
      const int across_count = wall ? int(std::ceil(size[0] / kWallSection)) : 1,
                up_count = wall ? int(std::ceil(size[1] / kWallSection)) : 1;
      const float half[2] = {size[0] / float(2 * across_count), size[1] / float(2 * up_count)};
      sign.area = area / float(across_count * up_count);
      for (int section = 0; section < across_count * up_count; section++) {
        const float middle[2] = {low[0] + half[0] * float(2 * (section % across_count) + 1),
                                 low[1] + half[1] * float(2 * (section / across_count) + 1)};
        for (int k = 0; k < 3; k++) {
          sign.middle[k] = t.at[0]->position[k] + right[k] * middle[0] + up[k] * middle[1];
          sign.right[k] = right[k] * half[0];
          sign.up[k] = up[k] * half[1];
        }
        for (int set = 0; set < 2; set++) {
          float* const to[3] = {set ? sign.uv1 : sign.uv, set ? sign.uv1_right : sign.uv_right,
                                set ? sign.uv1_up : sign.uv_up};
          for (int k = 0; k < 2; k++) {
            const float da = t.at[1]->uv[set][k] - t.at[0]->uv[set][k],
                        db = t.at[2]->uv[set][k] - t.at[0]->uv[set][k];
            const float along_right = (da * by - db * ay) / across, along_up = (db * ax - da * bx) / across;
            to[0][k] = t.at[0]->uv[set][k] + along_right * middle[0] + along_up * middle[1];
            to[1][k] = along_right * half[0];
            to[2][k] = along_up * half[1];
          }
        }
        mesh.signs.push_back(sign);
      }
    }
  }
}

void RtScene::AddSigns() {
  signs_lit_ = 0;
  if (!ITC_FLAG(rt_signs) || !course_lamps_) {
    return;
  }
  const float strength = kSignStrength * float(std::max(ITC_FLAG(rt_sign_brightness), 0)) / 100.0f;
  const uint32_t first = uint32_t(lights_.size() / 4);
  std::vector<Reach> reaches;
  uint32_t walls = 0;
  constexpr float kMiddle = kLampSquare * kLampSquares / 2;
  for (const auto& [sign, geometry] : signs_) {
    const float x = sign->middle[0] - corner_[0] - kMiddle, z = sign->middle[2] - corner_[1] - kMiddle;
    if (sign->wall && x * x + z * z > kWallsNear * kWallsNear) {
      continue;
    }
    const float light = sign->area * strength * (sign->wall ? kWallBrightest : 1.0f);
    // (As far as it's more than glsl/rt/scene.glsl's kSignLeast, from its edge.)
    const float size = std::sqrt(sign->right[0] * sign->right[0] + sign->right[2] * sign->right[2]);
    reaches.push_back({sign->middle[0], sign->middle[2],
                       std::min(std::sqrt(light / 0.02f), kSignReach) + size});
    const std::array<float, 3> m = Measured(sign->middle);
    const float* r = sign->right;
    const float* u = sign->up;
    lights_.insert(lights_.end(),
                   {m[0], m[1], m[2], float(geometry), r[0], r[1], r[2], float(sign->vertex),
                    u[0], u[1], u[2], light, sign->uv[0], sign->uv[1],
                    sign->uv_right[0], sign->uv_right[1], sign->uv_up[0], sign->uv_up[1],
                    sign->wall ? 1.0f / kWallBrightest : 0.0f, sign->covered,
                    sign->uv1[0], sign->uv1[1], sign->uv1_right[0], sign->uv1_right[1],
                    sign->uv1_up[0], sign->uv1_up[1], 0.0f, 0.0f});
    walls += sign->wall;
  }
  signs_lit_ = uint32_t(reaches.size());
  walls_lit_ = walls;
  const uint32_t grid = AddGrid(reaches);
  lights_[12] = float(first);
  lights_[13] = float(signs_lit_);
  lights_[14] = float(grid);
  lights_[15] = 1.0f;
}

bool RtScene::RayCourse(const draws::Draw& d, const std::vector<gpu::ImageType>& textures,
                        uint32_t samplers, gpu::Shader*& vertex, gpu::Shader*& pixel,
                        bool* no_holes) {
  namespace course = draws::course;
  // Not what's drawn in a space of its own (the sky), nor light added over the course.
  if (d.program != draws::Program::kCourse || !course_lamps_ || d.course.kind == course::Kind::kFog ||
      d.blocks[0] != camera_ ||
      (d.state.blend && d.state.dst_color == uint8_t(gpu::BlendFactor::kOne)) ||
      !backend_.RaysReady()) {
    return false;
  }
  const auto material = blocks_.find(d.blocks[3]);
  constexpr uint32_t kTest = 4 * course::material::kAlphaTest;
  const bool opaque = material != blocks_.end() && material->second.size() > kTest &&
                      material->second[kTest] == 7.0f;
  auto [it, added] = course_shaders_.try_emplace(
      uint32_t(d.course.kind) << 17 | uint32_t(d.course.variant) << 1 | uint32_t(opaque), nullptr);
  if (added) {
    if (!course_vertex_) {
      namespace v = course::vertex;
      using gpu::Format;
      gpu::ShaderDesc desc;
      desc.stage = gpu::ShaderStage::kVertex;
      desc.spirv = rt_course_lit::k_vert;
      desc.spirv_words = std::size(rt_course_lit::k_vert);
      if (draws::camera_relative::Supported()) {
        desc.spirv = camera_relative::k_rt_course_lit_vert;
        desc.spirv_words = std::size(camera_relative::k_rt_course_lit_vert);
      }
      desc.bindings = {{0, v::kBaseStride, false}, {1, v::kWordStride, false}};
      desc.attributes = {{0, 0, Format::kR32G32B32A32Float, v::kPosition},
                         {1, 0, Format::kR16G16B16A16Float, v::kNormal},
                         {2, 0, Format::kR16G16B16A16Float, v::kTangent},
                         {3, 0, Format::kR8G8B8A8Unorm, v::kColor},
                         {4, 0, Format::kR16G16Float, v::kUv0},
                         {5, 0, Format::kR16G16Float, v::kUv1},
                         {7, 1, Format::kR32G32Uint, v::kLayers},
                         {8, 1, Format::kR32G32B32A32Float, v::kOffsets01}};
      course_vertex_ = backend_.CreateShader(desc);
    }
    const bool two = d.course.variant & course::variant::kTwoTextures,
               bump = d.course.kind == course::Kind::kLitProjectedBump,
               env = d.course.variant & course::variant::kEnvCube;
    for (const rt_course_lit::Program& p : rt_course_lit::kPrograms) {
      if (p.views == textures.size() && p.two == two && p.bump == bump && p.env == env &&
          p.opaque == opaque) {
        gpu::ShaderDesc desc;
        desc.stage = gpu::ShaderStage::kPixel;
        desc.spirv = p.spirv;
        desc.spirv_words = p.words;
        desc.textures = textures;
        desc.samplers = samplers;
        desc.traces_rays = true;
        desc.coarse = opaque;
        it->second = backend_.CreateShader(desc);
      }
    }
    if (!it->second || !course_vertex_) {
      ITC_LOG_ERROR("rt scene: the course program {} variant {:03X}'s ray shaders weren't made",
                    course::KindName(d.course.kind), d.course.variant);
    }
  }
  if (!it->second || !course_vertex_) {
    return false;
  }
  vertex = course_vertex_;
  pixel = it->second;
  if (no_holes) {
    *no_holes = opaque;
  }
  return true;
}

bool RtScene::IsMirror(const draws::Draw& d) const {
  return mirror_picture_ && d.program == draws::Program::kCars &&
         (d.variant & draws::cars::variant::kPixelMask) == 12 &&
         d.textures[0].kind == draws::TextureKind::kGameTexture &&
         d.textures[0].value == mirror_picture_;
}

void RtScene::OtherCourseDrawn(const draws::Draw& d, uint32_t width, uint32_t height) {
  // (Its target is 512x128, whatever the scale; the reflections' are square.)
  if (d.program == draws::Program::kCourse && width == 4 * height) {
    mirror_pass_ = d.blocks[0];
  }
}

void RtScene::AddMirror(const draws::Packet& packet, const Resolve& resolve) {
  const auto pass = blocks_.find(mirror_pass_);
  if (pass == blocks_.end() || pass->second.size() < 4 * draws::course::pass::kSlots) {
    return;
  }
  for (const draws::List& list : packet.lists) {
    for (const draws::Draw& d : list.draws) {
      if (IsMirror(d)) {
        if (const auto number = AddTexture(d.textures[0], 0, resolve)) {
          lights_[4] = float(lights_.size() / 4);
          lights_[5] = float(*number);
          const float* m = pass->second.data() + 4 * draws::course::pass::kViewProjection;
          lights_.insert(lights_.end(), m, m + 16);
        }
        return;
      }
    }
  }
}

void RtScene::AddCarLights(const draws::Packet& packet) {
  const uint32_t first = uint32_t(lights_.size() / 4);
  car_lights_ = 0;
  auto percent = [](int32_t value) { return float(std::max(value, 0)) / 100.0f; };
  const float head = percent(ITC_FLAG(rt_headlight_brightness)),
              rear = percent(ITC_FLAG(rt_brake_light_brightness)),
              reach = float(std::clamp(ITC_FLAG(rt_headlight_distance), 20, 200));
  for (const draws::CarLight& l : packet.car_lights) {
    // Its car's number: a car's parts are placed by the same matrix (GroupCars).
    uint32_t owner = 0;
    for (uint32_t i = 0; i < car_places_.size() && !owner; i++) {
      const float x = car_places_[i].at[0] - l.car[0], y = car_places_[i].at[1] - l.car[1],
                  z = car_places_[i].at[2] - l.car[2];
      if (x * x + y * y + z * z < 1.0f) {
        owner = i + 1;
      }
    }
    const float strength = l.share * (l.kind == draws::CarLight::kHead ? head
                                      : l.kind == draws::CarLight::kTail ? rear * kTailStrength
                                                                         : rear * kBrakeStrength);
    const float* d = l.direction;
    lights_.insert(lights_.end(),
                   {l.position[0], l.position[1], l.position[2], float(l.kind),
                    d[0], d[1], d[2], l.falloff[0],
                    l.color[0] * strength, l.color[1] * strength, l.color[2] * strength,
                    float(beam_picture_),
                    l.up[0], l.up[1], l.up[2], std::tan(l.fov * 0.5f),
                    l.falloff[1], l.falloff[2], l.cone[0], l.cone[1],
                    l.cone[2], float(owner), reach, 0.0f});
    car_lights_++;
  }
  lights_[2] = float(first);
  lights_[3] = float(car_lights_);
}

static bool TracesReflections() { return ITC_FLAG(rt_car_reflections) != "original"; }
static bool TracesMirrors() { return ITC_FLAG(rt_wing_mirrors) != "original"; }

gpu::Shader* RtScene::RayShader(const draws::Draw& d, const std::vector<gpu::ImageType>& textures,
                                uint32_t samplers) {
  if ((!TracesReflections() && !TracesMirrors() && !ITC_FLAG(rt_lamps) && !ITC_FLAG(rt_neon) &&
       !ITC_FLAG(rt_car_lights)) ||
      d.program != draws::Program::kCars || !backend_.RaysReady()) {
    return nullptr;
  }
  const uint32_t number = d.variant & draws::cars::variant::kPixelMask;
  // No alpha test: the shader that rejects hidden pixels before their ray.
  const auto material = blocks_.find(d.blocks[3]);
  constexpr uint32_t kTest = 4 * draws::cars::material::kAlphaTest;
  const bool opaque = !d.state.blend && material != blocks_.end() &&
                      material->second.size() > kTest && material->second[kTest] == 7.0f;
  auto [it, added] = ray_shaders_.try_emplace(number << 1 | uint32_t(opaque), nullptr);
  if (added) {
    for (const rt_car_lit::Program& p : rt_car_lit::kPrograms) {
      if (p.number == number && p.opaque == opaque && (p.reflects || ITC_FLAG(rt_lamps) || ITC_FLAG(rt_neon) || ITC_FLAG(rt_car_lights))) {
        gpu::ShaderDesc desc;
        desc.stage = gpu::ShaderStage::kPixel;
        desc.spirv = p.spirv;
        desc.spirv_words = p.words;
        desc.textures = textures;
        desc.samplers = samplers;
        desc.traces_rays = true;
        desc.coarse = opaque;
        it->second = backend_.CreateShader(desc);
        if (!it->second) {
          ITC_LOG_ERROR("rt scene: the car program {}'s ray shader wasn't made", number);
        }
      }
    }
  }
  return it->second;
}

void RtScene::SetRayConstants(const draws::Draw& d) {
  traced_draws_++;
  if (d.program == draws::Program::kCourse) {
    const struct {
      uint32_t variant, cars_first, cars;
      float baked;
    } constants{d.course.variant, cars_first_, uint32_t(car_places_.size()), lights_[8]};
    backend_.SetRayConstants(&constants, sizeof(constants));
    return;
  }
  const bool mirror = IsMirror(d);
  struct {
    uint32_t mask;
    float distance;
    uint32_t lamps_first, lamp_count;
  } constants{0xFF, (mirror ? TracesMirrors() : TracesReflections()) ? float(std::max(ITC_FLAG(rt_distance), 1)) : 0.0f, 0, 0};
  // (A skinned shape's isn't in the scene: nothing of its own to leave out.)
  if (const auto part = part_of_block_.find(d.blocks[1]); part != part_of_block_.end()) {
    const Instance& instance = parts_[part->second];
    constants.mask &= ~uint32_t(instance.mask);
    constants.mask |= (instance.car + 1) << 8;
    if (ITC_FLAG(rt_lamps)) {
      constants.lamps_first = car_places_[instance.car].lamps_first;
      constants.lamp_count = car_places_[instance.car].lamp_count;
    }
  }
  if (constants.distance > 0.0f && mirror) {
    constants.mask |= 1u << 31;
  } else if (constants.distance > 0.0f && ITC_FLAG(rt_reflect_scenery)) {
    constants.distance = kSceneryReach;
  }
  backend_.SetRayConstants(&constants, sizeof(constants));
}

// --rt_cost_test. (Each setting is read again every frame, so changing the flags is enough.)
static void StepCostTest() {
  using Clock = std::chrono::steady_clock;
  static const struct Settings {
    int32_t shadow_rays = ITC_FLAG(rt_shadow_rays), lamp_limit = ITC_FLAG(rt_lamp_limit),
            bounces = ITC_FLAG(rt_bounces), around = ITC_FLAG(rt_around_rays),
            car_around = ITC_FLAG(rt_car_around_rays), road = ITC_FLAG(rt_reflection_resolution);
    bool signs = ITC_FLAG(rt_signs);
  } set;
  static const char* const kSteps[] = {"everything",      "1 shadow ray a lamp", "5 lamps checked",
                                       "no bounced light", "no around rays",     "no road reflections",
                                       "no signs"};
  static const Clock::time_point start = Clock::now();
  static int last = -1;
  const int step = int(std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - start).count() / 4 %
                       int64_t(std::size(kSteps)));
  if (step == last) {
    return;
  }
  last = step;
  ITC_FLAG(rt_shadow_rays) = step == 1 ? 1 : set.shadow_rays;
  ITC_FLAG(rt_lamp_limit) = step == 2 ? 5 : set.lamp_limit;
  ITC_FLAG(rt_bounces) = step == 3 ? 0 : set.bounces;
  ITC_FLAG(rt_around_rays) = step == 4 ? 0 : set.around;
  ITC_FLAG(rt_car_around_rays) = step == 4 ? 0 : set.car_around;
  ITC_FLAG(rt_reflection_resolution) = step == 5 ? 0 : set.road;
  ITC_FLAG(rt_signs) = step == 6 ? false : set.signs;
  ITC_LOG_INFO("rt cost test: {}", kSteps[step]);
}

void RtScene::Build(const draws::Packet& packet, const Find& find, const Resolve& resolve) {
  if (ITC_FLAG(rt_cost_test) && traced_) [[unlikely]] {
    StepCostTest();
  }
  BeginBuild(packet);
  for (auto& [id, mesh] : meshes_) {
    if (mesh.wanted) {
      Make(id, mesh, find(id));
    }
  }
  EndBuild(packet, find, resolve);
}

void RtScene::Make(uint32_t id, Mesh& mesh, const MeshBuffers& b) {
  if (frame_ - mesh.changed < kSettledFrames || !b.vertices || !b.indices) {
    return;
  }
  mesh.wanted = false;
  FindSigns(id, mesh);
  if (parking_area_) {
    AddParkingAreaLamps(id, mesh);
  }
  std::vector<gpu::TraceTriangles> lists[2];
  for (const auto& [range, material] : mesh.ranges) {
    gpu::TraceTriangles t;
    t.vertex_stride = b.stride;
    t.vertices = b.vertex_count;
    t.index_32bit = b.index_32bit;
    t.opaque = material.opaque;
    t.triangles = range.count / 3;
    t.vertex_buffer = b.vertices;
    t.index_buffer = b.indices;
    t.first_index = range.first;
    t.first_vertex = uint32_t(range.base);
    lists[material.both_sides].push_back(t);
  }
  Destroy(mesh);
  for (int both = 0; both < 2; both++) {
    if (!lists[both].empty()) {
      mesh.traced[both] = backend_.CreateTraceMesh(lists[both].data(), uint32_t(lists[both].size()));
    }
  }
}

uint32_t RtScene::AddLights(uint32_t id, bool car) {
  auto [slot, added] = light_slots_.try_emplace(id, uint32_t(lights_.size() / 4));
  if (added) {
    // The same 58 slots (the game's pixel constants 5 to 62) in both blocks.
    constexpr uint32_t kSlots = 58;
    const uint32_t from = car ? draws::cars::scene::kLightsC0 + draws::course::lights::kPixelC0
                              : draws::course::lights::kPixelFirst;
    const auto block = blocks_.find(id);
    if (block != blocks_.end() && block->second.size() >= (from + kSlots) * 4) {
      const float* at = block->second.data() + from * 4;
      lights_.insert(lights_.end(), at, at + kSlots * 4);
    } else {
      lights_.resize(lights_.size() + kSlots * 4);  // dark
    }
    if (!car) {
      // Then the point lights' mask spaces (4 matrices).
      using draws::course::lights::kProjectorMasks;
      if (block != blocks_.end() && block->second.size() >= (kProjectorMasks + 16) * 4) {
        const float* at = block->second.data() + kProjectorMasks * 4;
        lights_.insert(lights_.end(), at, at + 16 * 4);
      } else {
        lights_.resize(lights_.size() + 16 * 4);
      }
      // The lighting projector (the second): its space, and ProjectionPos.
      using draws::course::lights::kProjectionPos, draws::course::lights::kTextureProjection;
      if (block != blocks_.end() && block->second.size() >= (kProjectionPos + 2) * 4) {
        const float* at = block->second.data();
        lights_.insert(lights_.end(), at + (kTextureProjection + 4) * 4, at + (kTextureProjection + 8) * 4);
        lights_.insert(lights_.end(), at + (kProjectionPos + 1) * 4, at + (kProjectionPos + 2) * 4);
      } else {
        lights_.resize(lights_.size() + 5 * 4);
      }
    }
  }
  return slot->second;
}

std::optional<uint32_t> RtScene::AddTexture(const draws::Texture& from, uint32_t stage,
                                            const Resolve& resolve) {
  const gpu::TraceTexture texture = resolve(from, stage);
  if (texture.view && texture.sampler) {
    const auto known = texture_numbers_.find(texture);
    if (known != texture_numbers_.end()) {
      return known->second;
    }
    if (textures_.size() < backend_.MaxTraceTextures()) {
      const uint32_t number = uint32_t(textures_.size());
      texture_numbers_.emplace(texture, number);
      textures_.push_back(texture);
      return number;
    }
  }
  missing_textures_++;
  return std::nullopt;
}

uint32_t RtScene::AddGeometries(const Mesh& mesh, bool both_sides, const MeshBuffers& b,
                                uint32_t scene_block,
                                const Resolve& resolve) {
  const uint32_t first = uint32_t(geometries_.size() / sizeof(Geometry));
  const uint64_t vertices = backend_.BufferAddress(b.vertices);
  const uint64_t indices = backend_.BufferAddress(b.indices);
  for (const auto& [range, material] : mesh.ranges) {
    if (material.both_sides != both_sides) {
      continue;
    }
    const draws::Draw& d = material.draw;
    Geometry g{};
    g.base = vertices;
    g.words = vertices + b.split;
    g.indices = indices + uint64_t(range.first) * (b.index_32bit ? 4 : 2);
    if (g.indices & 2) {
      g.flags |= kIndicesOdd;  // read as 32-bit words
      g.indices -= 2;
    }
    g.flags |= (mesh.course ? 0 : kCar) | (mesh.sky ? kSky : 0) | (b.index_32bit ? kIndex32 : 0);
    g.base_vertex = range.base;
    const auto found = blocks_.find(d.blocks[3]);
    static const BlockBytes kNone;
    const BlockBytes& m = found != blocks_.end() ? found->second : kNone;
    auto slot = [&m](uint32_t n, float to[4]) {
      if (m.size() >= (n + 1) * 4) {
        std::memcpy(to, m.data() + n * 4, 16);
      }
    };
    uint32_t bindings[2] = {0, UINT32_MAX}, stages[2] = {0, 1}, mask_binding = UINT32_MAX,
             glow_binding = UINT32_MAX;
    if (mesh.course) {
      namespace material_slots = draws::course::material;
      slot(material_slots::kMatColorVS, g.vertex_color);
      slot(material_slots::kModTexAlpha, g.texture_alpha);
      slot(material_slots::kTexOffsets, g.offsets01);
      slot(material_slots::kAlphaTest, g.alpha_test);
      float alone[4] = {};
      slot(material_slots::kAlone, alone);
      g.alpha_test[2] = alone[0];
      using Kind = draws::course::Kind;
      g.variant = d.course.variant & 0x7F;
      if (d.course.kind == Kind::kLitProjected || d.course.kind == Kind::kLitProjectedBump ||
          (d.course.variant & draws::course::variant::kPointLights)) {
        g.variant |= kPointLit;
      }
      // The headlights' mask, where the pass has the projections on.
      const auto pass = blocks_.find(d.blocks[0]);
      if (pass != blocks_.end() && pass->second.size() > draws::course::pass::kFlags * 4 &&
          pass->second[draws::course::pass::kFlags * 4] != 0.0f) {
        const draws::course::TextureStages t = draws::course::TexturesOf(d.course);
        for (uint32_t i = 0; i < t.count; i++) {
          if (t.stages[i] == kMaskStage) {
            mask_binding = i;
          } else if (t.stages[i] == kGlowStage) {
            glow_binding = i;
          }
        }
      }
      g.lights = AddLights(d.blocks[2], false);
      if (d.course.variant & draws::course::variant::kTwoTextures) {
        bindings[1] = 1;
      }
    } else {
      namespace material_slots = draws::cars::material;
      slot(material_slots::kMatColorVS, g.vertex_color);
      slot(material_slots::kBaseColor, g.base_color);
      slot(material_slots::kMatAmbientDiffuse, g.ambient_diffuse);
      slot(material_slots::kModTexAlpha, g.texture_alpha);
      slot(material_slots::kAlphaTest, g.alpha_test);
      slot(material_slots::kOffsets01, g.offsets01);
      slot(material_slots::kOffsets23, g.offsets23);
      g.variant = CarFeatures(d.variant & draws::cars::variant::kPixelMask);
      g.lights = AddLights(scene_block, true);
      if (g.variant & kTx2) {
        stages[0] = 2;
      } else if (!(g.variant & kTx0)) {
        bindings[0] = UINT32_MAX;
      }
      if (g.variant & kTx1) {
        bindings[1] = g.variant & kTx0 ? 1 : 0;
      }
    }
    for (uint32_t i = 0; i < 2; i++) {
      if (bindings[i] != UINT32_MAX) {
        g.textures[i] = AddTexture(d.textures[bindings[i]], stages[i], resolve).value_or(0);
      }
    }
    if (mask_binding != UINT32_MAX) {
      if (const auto mask = AddTexture(d.textures[mask_binding], kMaskStage, resolve)) {
        g.flags |= kMasked;
        g.offsets23[0] = float(*mask);
        beam_picture_ = int(*mask);
      }
    }
    if (glow_binding != UINT32_MAX) {
      if (const auto glow = AddTexture(d.textures[glow_binding], kGlowStage, resolve)) {
        g.flags |= kGlowing;
        g.offsets23[1] = float(*glow);
      }
    }
    // (They're in the ranges' order.)
    const auto signs = std::equal_range(mesh.signs.begin(), mesh.signs.end(), Sign{range},
                                        [](const Sign& a, const Sign& b) { return a.range < b.range; });
    for (auto sign = signs.first; sign != signs.second; ++sign) {
      signs_.push_back({&*sign, uint32_t(geometries_.size() / sizeof(Geometry))});
    }
    if (mesh.sky) {
      sky_images_.push_back(g.textures[0]);
    }
    const size_t at = geometries_.size();
    geometries_.resize(at + sizeof(g));
    std::memcpy(geometries_.data() + at, &g, sizeof(g));
  }
  return first;
}

void RtScene::EndBuild(const draws::Packet& packet, const Find& find, const Resolve& resolve) {
  instances_.clear();
  geometries_.clear();
  // The first slots: where the tubes, the cars' lights, the mirror and the course's lamps are, and
  // how much of the course's own light is kept.
  lights_.assign(40, 0.0f);
  sky_images_.clear();
  signs_.clear();
  light_slots_.clear();
  textures_.clear();
  texture_numbers_.clear();
  missing_textures_ = 0;
  beam_picture_ = -1;
  uint32_t course = 0;
  // The course's shapes are in the world: moved to where the rest is measured from.
  const std::array<float, 3> middle = Measured(std::array<float, 3>{}.data());
  const float course_place[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, middle[0], middle[1], middle[2], 1};
  // A mesh placed by `world` (columns).
  auto place = [&](uint32_t id, const Mesh& mesh, const float* world, uint32_t scene_block,
                   uint8_t mask) {
    for (int both = 0; both < 2; both++) {
      if (mesh.wanted || !backend_.TraceMeshReady(mesh.traced[both])) {
        continue;
      }
      gpu::TraceInstance& to = instances_.emplace_back();
      to.mesh = mesh.traced[both];
      to.both_sides = both != 0;
      to.mask = mask;
      for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 4; c++) {
          to.transform[r * 4 + c] = world[c * 4 + r];
        }
      }
      to.custom = AddGeometries(mesh, both != 0, find(id), scene_block, resolve);
      course += mesh.course;
    }
  };
  for (const auto& [id, mesh] : meshes_) {
    if (mesh.sky) {
      const auto pass = blocks_.find(camera_);
      if (pass != blocks_.end() && pass->second.size() >= 4 * draws::course::pass::kSlots) {
        const float* eye = pass->second.data() + 4 * draws::course::pass::kEye;
        const float world[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, eye[0], eye[1], eye[2], 1};
        place(id, mesh, world, 0, kCourseMask);
      }
    } else if (mesh.course) {
      place(id, mesh, course_place, 0, kCourseMask);
    }
  }
  const uint32_t cars_first = uint32_t(instances_.size());
  placed_parts_.clear();
  for (const Instance& part : parts_) {
    if (const auto it = meshes_.find(part.mesh); it != meshes_.end()) {
      place(part.mesh, it->second, part.world.data(), part.scene_block, part.mask);
      placed_parts_.resize(instances_.size() - cars_first, &part);
    }
  }
  AddLamps();
  AddCourseLamps();
  AddSigns();
  lights_[16] = GarageDark() ? 0.0f : kAmbientStrength * float(std::max(ITC_FLAG(rt_ambient), 0)) / 100.0f;
  // (No bounces is no bounced light: the tunnels get their soft light instead, as with 0%.)
  const int bounces = std::clamp(ITC_FLAG(rt_bounces), 0, 8);
  lights_[18] = bounces ? float(std::max(ITC_FLAG(rt_bounce), 0)) / 100.0f : 0.0f;
  lights_[27] = float(bounces);
  const float side = float(std::clamp(ITC_FLAG(rt_reflection_resolution), 25, 100)) / 100.0f;
  lights_[33] = side * side;
  const float bounce_side = float(std::clamp(ITC_FLAG(rt_bounce_resolution), 25, 100)) / 100.0f;
  lights_[35] = bounce_side * bounce_side;
  lights_[34] = float(std::clamp(ITC_FLAG(rt_lamp_limit), 0, 30));
  lights_[32] = float(std::max(ITC_FLAG(rt_ambient_shadows), 0)) / 100.0f;
  // (Each kind keeps one ray, where it had any.)
  const int car_rays = std::clamp(ITC_FLAG(rt_car_rays), 25, 100);
  auto share = [car_rays](int rays) { return float((rays * car_rays + 99) / 100); };
  lights_[37] = car_rays >= 100 ? 0.0f : car_rays >= 75 ? 8.0f : car_rays >= 50 ? 4.0f : 2.0f;
  lights_[19] = share(std::clamp(ITC_FLAG(rt_shadow_rays), 1, 64));
  lights_[24] = float(std::clamp(ITC_FLAG(rt_around_rays), 0, 64));
  lights_[25] = share(std::clamp(ITC_FLAG(rt_car_around_rays), 0, 64));
  lights_[26] = float(std::clamp(ITC_FLAG(rt_reflection_rays), 0, 64));
  lights_[29] = ITC_FLAG(rt_cheap_reflections) ? 1.0f : ITC_FLAG(rt_random_lamp) ? -1.0f : 0.0f;
  lights_[31] = ITC_FLAG(rt_cheap_bounce) ? 1.0f : ITC_FLAG(rt_random_lamp) ? -1.0f : 0.0f;
  lights_[36] = float(std::max(ITC_FLAG(rt_glass_reflections), 0)) / 100.0f;
  lights_[17] = kRoadReflections * float(std::max(ITC_FLAG(rt_road_reflections), 0)) / 100.0f;
  if (ITC_FLAG(rt_reflection_resolution) <= 0) {
    lights_[17] = 0.0f;  // none, the lamps' glints neither
  }
  for (size_t i = 0; i < 4; i++) {
    lights_[20 + i] = i < sky_images_.size() ? float(sky_images_[i]) : -1.0f;
  }
  const uint32_t tubes_first = uint32_t(lights_.size() / 4);
  const uint32_t tubes = AddNeon(resolve);
  lights_[0] = float(tubes_first);
  lights_[1] = float(tubes);
  AddCarLights(packet);
  AddMirror(packet, resolve);
  parts_unknown_ = 0;
  AddMotion(cars_first);
  AddGarageFloor();
  const bool denoise = AddDenoiser(cars_first);
  if (!denoise && motion_first_) {
    last_parts_ = parts_;
  }
  gpu::TraceTables tables;
  tables.geometries = geometries_.data();
  tables.geometry_bytes = geometries_.size();
  tables.lights = lights_.data();
  tables.light_bytes = lights_.size() * sizeof(float);
  tables.textures = textures_.data();
  tables.texture_count = uint32_t(textures_.size());
  backend_.SetTraceTables(tables);
  backend_.SetTraceInstances(instances_.data(), uint32_t(instances_.size()));
  if (denoise && backend_.RaysReady()) {
    gpu::Backend::DenoiseRun run;
    run.light = std::clamp(int(std::lround(lights_[35] * 16.0f)), 1, 16);
    run.reflections = lights_[30] > 0.0f ? std::clamp(int(std::lround(lights_[33] * 16.0f)), 1, 16) : 0;
    run.shadows = lights_[32] != 1.0f;
    backend_.Denoise(run);
    denoised_ = frame_;
  }
  const auto now = std::chrono::steady_clock::now();
  if (now - last_log_ >= std::chrono::seconds(5)) {
    last_log_ = now;
    uint32_t lamps = 0;
    for (const CarPlace& car : car_places_) {
      lamps += car.lamp_count;
    }
    ITC_LOG_INFO("rt scene: {} course shapes and {} car parts; {}; {} geometries, {} textures ({} "
                 "not had), {} sets of lights, {} cars with {} lamps, {} neon tubes, {} lights of cars, {} lamps and {} signs ({} of them walls' windows) on the course; the denoiser {} ({} car parts new); {} draws with rays and {} meshes' "
                 "triangles changed since the last line",
                 course, instances_.size() - course, backend_.DescribeTrace(),
                 geometries_.size() / sizeof(Geometry), textures_.size(), missing_textures_,
                 light_slots_.size(), car_places_.size(), lamps, tubes, car_lights_, course_lamps_, signs_lit_, walls_lit_, denoise ? "on" : "off", parts_unknown_, traced_draws_, remade_);
    remade_ = traced_draws_ = 0;
  }
}

bool RtScene::AddDenoiser(uint32_t first) {
  const bool road = lights_[17] > 0.0f && lights_[26] > 0.0f;
  // (Only where the course is lit by the lamps: its shaders read the result.)
  if (!ITC_FLAG(rt_denoise) || !traced_ || !course_lamps_ ||
      (lights_[16] <= 0.0f && lights_[18] <= 0.0f && !road)) {
    return false;
  }
  const auto block = blocks_.find(camera_);
  float to_world[16], projection[16];
  if (block == blocks_.end() || block->second.size() < 4 * draws::course::pass::kSlots) {
    return false;
  }
  std::memcpy(projection, block->second.data() + 4 * draws::course::pass::kViewProjection,
              sizeof(projection));
  Shift(projection);
  if (!Invert(projection, to_world)) {
    return false;
  }
  const float* eye = block->second.data() + 4 * draws::course::pass::kEye;
  bool kept = false;
  if (!backend_.PrepareDenoiser(main_size_, &kept)) {
    return false;
  }
  kept = kept && denoised_ && denoised_ + 1 == frame_;
  const size_t moves = placed_parts_.size();
  const uint32_t numbers = uint32_t(lights_.size() / 4), moves_first = numbers + 16;
  lights_[28] = float(numbers);
  lights_[30] = road ? 1.0f : 0.0f;
  auto add = [this](const float* from, size_t count) {
    lights_.insert(lights_.end(), from, from + count);
  };
  add(to_world, 16);
  add(eye, 4);
  add(last_projection_, 16);
  add(last_to_world_, 16);
  add(last_eye_, 4);
  const float last[8] = {float(frame_ & 0xFFFF), kept ? 1.0f : 0.0f, float(first),
                         float(backend_.DenoisedTexture()), float(main_size_.width),
                         float(main_size_.height), float(moves_first), float(moves)};
  add(last, 8);
  AddMoves();
  std::memcpy(last_projection_, projection, sizeof(last_projection_));
  std::memcpy(last_to_world_, to_world, sizeof(last_to_world_));
  std::memcpy(last_eye_, eye, sizeof(last_eye_));
  last_parts_ = parts_;
  return true;
}

void RtScene::AddMoves() {
  parts_unknown_ = 0;
  // Each part's move from its place now to the last frame's: the same mesh with the same
  // block then, else the nearest of its mesh.
  for (const Instance* part : placed_parts_) {
    const Instance* then = nullptr;
    float nearest = 10.0f * 10.0f;  // no car goes farther in a frame
    for (const Instance& other : last_parts_) {
      if (other.mesh != part->mesh) {
        continue;
      }
      float distance = 0.0f;
      for (int i = 12; i < 15; i++) {
        distance += (other.world[i] - part->world[i]) * (other.world[i] - part->world[i]);
      }
      if (distance < 10.0f * 10.0f && other.object_block == part->object_block) {
        then = &other;
        break;
      }
      if (distance < nearest) {
        nearest = distance;
        then = &other;
      }
    }
    float back[16];
    float move[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    // (A still one's last place, measured from this frame's camera, is rounded a second time.)
    float gone = 0.0f;
    for (int i = 12; then && i < 15; i++) {
      gone += (then->world[i] - part->world[i]) * (then->world[i] - part->world[i]);
    }
    const float least = from_.x != 0.0 || from_.z != 0.0 ? 1e-8f : 0.0f;
    if (then && gone <= least &&
        std::equal(part->world.begin(), part->world.begin() + 12, then->world.begin())) {
      // (Still: exactly so, for the upscaler.)
    } else if (then && Invert(part->world.data(), back)) {
      for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 4; c++) {
          move[r * 4 + c] = 0.0f;
          for (int k = 0; k < 4; k++) {
            move[r * 4 + c] += then->world[k * 4 + r] * back[c * 4 + k];
          }
        }
      }
    } else {
      parts_unknown_++;
    }
    lights_.insert(lights_.end(), move, move + 12);
  }
}

void RtScene::Shift(float projection[16]) const {
  if (!motion_first_) {
    return;
  }
  // (Columns; the game's clip space has y up.)
  const float x = 2.0f * jitter_[0] / float(main_size_.width);
  const float y = -2.0f * jitter_[1] / float(main_size_.height);
  for (int c = 0; c < 4; c++) {
    projection[c * 4] += x * projection[c * 4 + 3];
    projection[c * 4 + 1] += y * projection[c * 4 + 3];
  }
}

void RtScene::AddMotion(uint32_t cars_first) {
  motion_first_ = 0;
  const auto block = blocks_.find(camera_);
  float to_world[16];
  double back[16];
  if (!upscale_ || !traced_ || !main_size_.width || block == blocks_.end() ||
      block->second.size() < 4 * draws::course::pass::kSlots) {
    return;
  }
  const float* view = block->second.data() + 4 * draws::course::pass::kViewProjection;
  const float* eye = block->second.data() + 4 * draws::course::pass::kEye;
  if (!Invert(view, back)) {
    return;
  }
  motion_first_ = uint32_t(lights_.size() / 4);
  // This frame's clip space straight to the last one's, in doubles: by way of the world, in
  // floats and kilometers from its middle, each pixel of a still view moves a little, by its
  // rounding, which the upscaler smears.
  float to_last[16];
  for (int c = 0; c < 4; c++) {
    for (int r = 0; r < 4; r++) {
      double sum = 0.0;
      for (int k = 0; k < 4; k++) {
        sum += double(motion_projection_[k * 4 + r]) * back[c * 4 + k];
      }
      to_last[c * 4 + r] = float(sum);
      to_world[c * 4 + r] = float(back[c * 4 + r]);
    }
  }
  // The camera's near and far distances and its angle, from its rows.
  auto row = [view](int r, int c) { return view[c * 4 + r]; };
  float across = 0.0f, along = 0.0f, at_eye = row(2, 3);
  for (int c = 0; c < 3; c++) {
    across += row(1, c) * row(1, c);
    along += row(2, c) * row(3, c);
    at_eye += row(2, c) * eye[c];
  }
  // (The game's depth has far at 0 and near at 1.)
  const bool turned = along < 0.0f;
  if (across > 0.0f && along != 0.0f) {
    const float at_zero = -at_eye / along, at_one = at_eye / (1.0f - along);
    camera_fov_ = 2.0f * std::atan(1.0f / std::sqrt(across));
    camera_near_ = std::max(turned ? at_one : at_zero, 0.001f);
    camera_far_ = std::max(turned ? at_zero : at_one, camera_near_ + 1.0f);
  }
  // (A cut: the camera farther than anything drives in a frame, or turned by more than 45
  // degrees, as looking back does.)
  float moved = 0.0f, facing = 0.0f, now = 0.0f, then = 0.0f;
  for (int c = 0; c < 3; c++) {
    const float a = row(3, c), b = motion_projection_[c * 4 + 3];
    facing += a * b;
    now += a * a;
    then += b * b;
  }
  const bool turned_away = facing < 0.7f * std::sqrt(now * then);
  for (int i = 0; i < 3; i++) {
    moved += (eye[i] - motion_eye_[i]) * (eye[i] - motion_eye_[i]);
  }
  motion_kept_ = motion_frame_ && motion_frame_ + 1 == frame_ && moved < 30.0f * 30.0f &&
                 !turned_away;
  auto add = [this](const float* from, size_t count) {
    lights_.insert(lights_.end(), from, from + count);
  };
  add(to_last, 16);
  add(eye, 4);
  add(motion_projection_, 16);
  add(motion_eye_, 4);
  const float last[12] = {float(main_size_.width), float(main_size_.height), jitter_[0], jitter_[1],
                          garage_ ? 1.0f : 0.0f, 0.0f, motion_kept_ ? 1.0f : 0.0f,
                          float(cars_first), float(motion_first_ + 17), float(placed_parts_.size()),
                          turned ? 1.0f : 0.0f, 0.0f};
  add(last, 12);
  add(to_world, 16);
  AddMoves();
  std::memcpy(motion_projection_, view, sizeof(motion_projection_));
  std::memcpy(motion_eye_, eye, sizeof(motion_eye_));
  motion_frame_ = frame_;
}

void RtScene::DescribeCamera(gpu::Backend::UpscaleRun& run) const {
  run.numbers = motion_first_;
  run.jitter[0] = jitter_[0];
  run.jitter[1] = jitter_[1];
  run.reset = !motion_kept_;
  run.camera_near = camera_near_;
  run.camera_far = camera_far_;
  run.camera_fov = camera_fov_;
}

bool RtScene::CameraView(gpu::TraceView& view) const {
  const auto block = blocks_.find(Camera());
  if (block == blocks_.end() || block->second.size() < 4 * draws::course::pass::kSlots ||
      !Invert(block->second.data() + 4 * draws::course::pass::kViewProjection, view.to_world)) {
    return false;
  }
  if (motion_first_) {
    float projection[16];
    std::memcpy(projection, block->second.data() + 4 * draws::course::pass::kViewProjection,
                sizeof(projection));
    Shift(projection);
    Invert(projection, view.to_world);
  }
  std::memcpy(view.eye, block->second.data() + 4 * draws::course::pass::kEye, sizeof(view.eye));
  return true;
}

void RtScene::DrawDebug(gpu::Image* target, const gpu::Rect& area) {
  gpu::TraceView view;
  view.mode = debug_;
  view.shaded = debug_shaded_;
  if (!CameraView(view)) {
    return;
  }
  backend_.Use(target, gpu::Usage::kColorTarget);
  backend_.DrawTraceView(target, area, view);
}

const uint8_t* RtScene::WithoutProjections(const uint8_t* bytes, uint32_t size) {
  namespace lights = draws::course::lights;
  const bool beams = traced_ && ITC_FLAG(rt_car_lights);
  if (size == draws::cars::scene::kSlots * 16 && traced_) {
    // A car's lights: slots 0 and 1 the game's nearest lamps (CarLighting::
    // Gather), 2 to 7 the other cars' headlights.
    const uint32_t from = ITC_FLAG(rt_lamps) ? 0 : 2, to = beams ? 8 : 2;
    if (from >= to) {
      return nullptr;
    }
    patched_.assign(bytes, bytes + size);
    for (uint32_t c : {kPointColors, kPointHighlights}) {
      std::memset(patched_.data() + (draws::cars::scene::kLightsC0 + c + from) * 16, 0, (to - from) * 16);
    }
    return patched_.data();
  }
  if ((!ITC_FLAG(rt_lamp_shadows) && !ITC_FLAG(rt_neon) && !beams) || size != lights::kSlots * 16) {
    return nullptr;
  }
  // The projectors' directions, the darkening one's and the lighting one's:
  // nothing faces one when it's 0.
  patched_.assign(bytes, bytes + size);
  if (ITC_FLAG(rt_lamp_shadows)) {
    std::memset(patched_.data() + lights::kProjectionPos * 16, 0, 12);
  }
  if (ITC_FLAG(rt_neon)) {
    std::memset(patched_.data() + (lights::kProjectionPos + 1) * 16, 0, 12);
  }
  if (beams) {
    // (All eight are headlights: Scenery::RecordHeadlightProjectors.)
    for (uint32_t c : {kPointColors, kPointHighlights}) {
      std::memset(patched_.data() + (lights::kPixelFirst + c - lights::kPixelC0) * 16, 0, 8 * 16);
    }
  }
  return patched_.data();
}

bool RtScene::DrawLampShadows(const draws::Draw& next, gpu::Format color, bool depth,
                              uint32_t samples, uint32_t width, uint32_t height) {
  if (garage_) {
    return DrawGarageFloor(next, color, depth, samples, width, height);
  }
  // (With the course lit by the lamps its shaders add the cars' lights and the neon
  // themselves: in the cockpit view the car is drawn before the course.)
  if (course_lamps_ || next.program != draws::Program::kCars || shadows_drawn_ == frame_ ||
      (!ITC_FLAG(rt_lamp_shadows) && neons_.empty() && !car_lights_) ||
      (car_places_.empty() && !car_lights_) || !backend_.RaysReady()) {
    return false;
  }
  gpu::TraceView view;
  if (!CameraView(view)) {
    return false;
  }
  shadows_drawn_ = frame_;
  view.cars_first = int32_t(cars_first_);
  view.cars = int32_t(car_places_.size());
  view.shadows = ITC_FLAG(rt_lamp_shadows);
  return backend_.DrawLampShadows(view, color, depth, samples, {0, 0, width, height});
}

}  // namespace native
