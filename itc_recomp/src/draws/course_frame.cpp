// See course_frame.h.

#include "draws/course_frame.h"

#include "draws/course_draws.h"

#include <algorithm>

#include "base/flags.h"
#include <array>
#include <cmath>
#include <cstring>
#include <vector>

#include "base/log.h"
#include "cameras/precise_places.h"
#include "draws/camera_relative.h"
#include "draws/course.h"
#include "draws/draws.h"
#include "guest.h"
#include "schema/cameras.h"
#include "schema/course_scenery.h"
#include "schema/frame_passes.h"
#include "schema/scenery_lists.h"

ITC_FLAG_BOOL(scene_course_draws_black, false, "ITC",
              "A debugging aid: our course draws drawn black, to "
              "see where their geometry lands");

namespace draws::course_frame {

namespace {

namespace pass_slots = draws::course::pass;
namespace light_slots = draws::course::lights;
using G = schema::SceneryListsGlobals;

using Vec4 = std::array<float, 4>;

// The keyed values: the lights block's slots from kTextureProjection to
// kShadowMapSize (VS c70-c77, c87-c90, c119-c134, PS c68, c69, c77, in that
// order, as course.h lays them out), then UseProjTex, then the textures at
// samplers 8-11 (the words of a ProjectionTexture in a vec4's bits).
constexpr uint32_t kKeyedFirst = light_slots::kTextureProjection;
constexpr uint32_t kKeyedSlots = light_slots::kShadowMapSize + 1 - kKeyedFirst;  // 31
constexpr uint32_t kUseProjTex = kKeyedSlots;  // the flag's index
constexpr uint32_t kTextureFirst = kUseProjTex + 1;
constexpr uint32_t kKeyedAll = kTextureFirst + kProjectionSamplers;
static_assert(light_slots::kProjector == kKeyedFirst + 8);
static_assert(light_slots::kProjectorMasks == kKeyedFirst + 12);
static_assert(light_slots::kProjectionPos == kKeyedFirst + 28);
static_assert(light_slots::kShadowMapSize == kKeyedFirst + 30);

int32_t VertexIndex(uint32_t c) {
  if (c >= 70 && c <= 77) {
    return int32_t(c - 70);
  }
  if (c >= 87 && c <= 90) {
    return int32_t(8 + c - 87);
  }
  if (c >= 119 && c <= 134) {
    return int32_t(12 + c - 119);
  }
  return -1;  // not read by the course (c14-c17, the cars' shadow map)
}
int32_t PixelIndex(uint32_t c) {
  switch (c) {
    case 68: return 28;
    case 69: return 29;
    case 77: return 30;
    default: return -1;
  }
}

// The keyed values as the constant array holds them at some point of the
// queue.
struct Keyed {
  Vec4 slots[kKeyedAll] = {};
};

// A chunk's value at its key, in the order the chunks were made (the queue
// keeps equal keys in that order).
struct Event {
  uint32_t key;
  uint32_t index;
  Vec4 value;
};

// The first of each projection's matrix among the keyed values, and of the two heights.
constexpr uint32_t kKeyedMatrices[] = {0, 4, 8, 12, 16, 20, 24};
constexpr uint32_t kKeyedHeights = light_slots::kProjectionPos - kKeyedFirst;

// The main camera's place where the vertex shaders look for it (draws/course.h, kFlags).
void SetCameraPlace(Vec4* pass, const camera_relative::Camera& camera) {
  const camera_relative::TwoFloats place = camera_relative::Split(camera);
  for (uint32_t i = 0; i < 3; i++) {
    pass[pass_slots::kFlags][1 + i] = place.coarse[i];
    pass[pass_slots::kColorScale][1 + i] = place.rest[i];
  }
}

struct PassData {
  uint32_t pass_block = 0, lights_block = 0;
  bool seen = false;  // set up this frame
  uint32_t key_a = 0, key_b = 0;
  Vec4 view_projection[4] = {};  // the world's, as the game has it
  Vec4 pass[pass_slots::kSlots] = {};
  Vec4 lights[light_slots::kSlots] = {};
  bool sent = false;  // the blocks' first updates made
  Vec4 sent_pass[pass_slots::kSlots] = {};
  Vec4 sent_lights[light_slots::kSlots] = {};
  ProjectionTexture textures[kProjectionSamplers] = {};  // resolved at the hand-over
};

PassData g_passes[kCameraPasses];
uint32_t g_current = UINT32_MAX;
std::vector<Event> g_events;
int32_t g_last_event[kKeyedAll];  // each index's last event this frame
bool g_last_event_set = false;
Keyed g_end;  // after every chunk of the frames handed over
bool g_logged_differed = false, g_logged_keys = false;
bool g_handed_over = false;  // HandOver has run (frames are known)
camera_relative::Camera g_end_from;  // where g_end's places are measured from
camera_relative::Camera g_from;      // and this frame's, at its first pass
bool g_from_set = false;

void ResetLastEvents() {
  std::fill(std::begin(g_last_event), std::end(g_last_event), -1);
  g_last_event_set = true;
}

// A frame's chunks are a few dozen once repeats are dropped; past this many
// the hand-over isn't being called (our draws off), so they're folded into
// the end state rather than kept.
constexpr size_t kMaxEvents = 4096;

void SortEvents() {
  // The queue's order: by key, equal keys in the order they were made.
  std::stable_sort(g_events.begin(), g_events.end(),
                   [](const Event& a, const Event& b) { return a.key < b.key; });
}

// Every chunk so far applied to the end state, and the list emptied.
void Fold() {
  SortEvents();
  for (const Event& e : g_events) {
    g_end.slots[e.index] = e.value;
  }
  g_events.clear();
  ResetLastEvents();
}

void Push(uint32_t key, uint32_t index, const Vec4& value) {
  if (!g_last_event_set) {
    ResetLastEvents();
  }
  // The same value at the same key as this index's last chunk changes
  // nothing (RecordHeadlightProjectors makes the same masks for every area).
  const int32_t last = g_last_event[index];
  if (last >= 0 && g_events[size_t(last)].key == key && g_events[size_t(last)].value == value) {
    return;
  }
  if (g_events.size() >= kMaxEvents) [[unlikely]] {
    Fold();
  }
  g_last_event[index] = int32_t(g_events.size());
  g_events.push_back({key, index, value});
}

// `count` vec4s of 360-order memory as host floats.
void LoadVec4s(uint32_t address, uint32_t count, Vec4* out) {
  for (uint32_t i = 0; i < count; i++) {
    uint32_t w[4];
    guest::LoadWords(address + 16 * i, 4, w);
    std::memcpy(out[i].data(), w, 16);
  }
}

// SceneLights::RecordDirections' normalize: each vector (w too) times the
// reciprocal of its x, y, z length; a zero length gives zeros (the original
// gives the dot product there). The original refines an estimate once; this
// is the plain division (the same to within a rounding).
void LoadNormalized(uint32_t address, uint32_t count, Vec4* out) {
  LoadVec4s(address, count, out);
  for (uint32_t i = 0; i < count; i++) {
    Vec4& v = out[i];
    const float dot = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
    if (dot == 0.0f) {
      v = {0, 0, 0, 0};
      continue;
    }
    const float scale = 1.0f / std::sqrt(dot);
    for (float& c : v) {
      c *= scale;
    }
  }
}

// The keyed values at `key`: the last frame's end, then this frame's chunks
// with lower keys (sorted) in order.
Keyed Resolve(uint32_t key) {
  Keyed k = g_end;
  for (const Event& e : g_events) {
    if (e.key >= key) {
      break;
    }
    k.slots[e.index] = e.value;
  }
  return k;
}

}  // namespace

Blocks BlocksFor(uint32_t camera_pass) {
  if (camera_pass >= kCameraPasses) {
    return {};
  }
  return {g_passes[camera_pass].pass_block, g_passes[camera_pass].lights_block};
}

Blocks Current() { return BlocksFor(g_current); }

namespace {
// The loose pass blocks (LoosePassBlock): taken in order each frame.
struct LooseBlock {
  uint32_t block = 0;
  bool sent = false;
  Vec4 slots[pass_slots::kSlots] = {};
};
std::vector<LooseBlock> g_loose;
uint32_t g_loose_used = 0;
uint32_t g_empty_lights = 0;
}  // namespace

uint32_t LoosePassBlock(const float world_view_projection[16], const float range[4],
                        bool in_world) {
  Vec4 slots[pass_slots::kSlots] = {};
  if (g_current < kCameraPasses) {
    std::copy(std::begin(g_passes[g_current].pass), std::end(g_passes[g_current].pass), slots);
  } else {
    slots[pass_slots::kColorScale] = ITC_FLAG(scene_course_draws_black)
                                         ? Vec4{0.0f, 0.0f, 0.0f, 0.0f}
                                         : Vec4{1.0f, 1.0f, 1.0f, 1.0f};
  }
  for (uint32_t row = 0; row < 4; row++) {
    std::copy(world_view_projection + 4 * row, world_view_projection + 4 * row + 4,
              slots[pass_slots::kViewProjection + row].begin());
  }
  std::copy(range, range + 4, slots[pass_slots::kRange].begin());
  if (camera_relative::Supported()) {
    SetCameraPlace(slots, in_world ? cameras::precise::MeasuredFrom() : camera_relative::Camera{});
  }
  if (g_loose_used == g_loose.size()) {
    g_loose.emplace_back();
    g_loose.back().block = draws::NewBlock();
  }
  LooseBlock& b = g_loose[g_loose_used++];
  if (!b.sent || std::memcmp(b.slots, slots, sizeof(slots)) != 0) {
    draws::UpdateBlock(b.block, slots, sizeof(slots));
    std::memcpy(b.slots, slots, sizeof(slots));
    b.sent = true;
  }
  return b.block;
}

uint32_t LightsBlockOrEmpty() {
  if (g_current < kCameraPasses && g_passes[g_current].lights_block) {
    return g_passes[g_current].lights_block;
  }
  if (!g_empty_lights) {
    g_empty_lights = draws::NewBlock();
    const Vec4 lights[light_slots::kSlots] = {};
    draws::UpdateBlock(g_empty_lights, lights, sizeof(lights), false);
  }
  return g_empty_lights;
}

uint32_t CurrentPass() { return g_current < kCameraPasses ? g_current : kCameraPasses; }

bool MatchesCurrent(uint32_t view_projection) {
  if (g_current >= kCameraPasses) {
    return false;
  }
  Vec4 m[4];
  LoadVec4s(view_projection, 4, m);
  return std::memcmp(m, g_passes[g_current].view_projection, sizeof(m)) == 0;
}

bool MatchesCurrentWords(const uint32_t view_projection[16]) {
  if (g_current >= kCameraPasses) {
    return false;
  }
  static_assert(sizeof(Vec4) * 4 == 64);
  return std::memcmp(view_projection, g_passes[g_current].view_projection, 64) == 0;
}

const ProjectionTexture* ProjectionTextures(uint32_t camera_pass) {
  static const ProjectionTexture kNone[kProjectionSamplers] = {};
  return camera_pass < kCameraPasses ? g_passes[camera_pass].textures : kNone;
}

void OnPass(uint32_t description, uint32_t view_projection) {
  if (!course_draws::Enabled()) {
    return;  // only for our course draws
  }
  const schema::SceneryPassDesc desc(description);
  const uint32_t n = desc.camera_pass();
  if (n >= kCameraPasses) {
    g_current = UINT32_MAX;
    return;
  }
  PassData& p = g_passes[n];
  if (p.pass_block == 0) {
    p.pass_block = draws::NewBlock();
    p.lights_block = draws::NewBlock();
  }
  g_current = n;

  // Block 0: what Recorder::RecordObject and RecordSceneLights read for
  // every shape (the course's world the identity), and VS c86 as the merged
  // draws find it (the value FramePasses::RecordConstants sets and the range
  // draws put back). kFlags is resolved at the hand-over.
  Vec4 pass[pass_slots::kSlots] = {};
  LoadVec4s(view_projection, 4, &pass[pass_slots::kViewProjection]);
  LoadVec4s(G::view_address(), 4, &pass[pass_slots::kView]);
  LoadVec4s(G::camera_position_address(), 1, &pass[pass_slots::kEye]);
  LoadVec4s(schema::FramePassesGlobals::vertex_c86_address(), 1, &pass[pass_slots::kRange]);
  // The course's passes draw into targets without an exponent bias: the
  // color as it is.
  pass[pass_slots::kColorScale] = ITC_FLAG(scene_course_draws_black)
                                      ? Vec4{0.0f, 0.0f, 0.0f, 0.0f}
                                      : Vec4{1.0f, 1.0f, 1.0f, 1.0f};

  // Block 2's pixel part, as SceneLights::RecordDirections and
  // RecordProjectors copy it for every shape (PS c5-c62). The keyed part
  // (from kTextureProjection on) is resolved at the hand-over.
  Vec4 lights[light_slots::kSlots] = {};
  auto at = [&](uint32_t c) { return &lights[light_slots::kPixelFirst + c - light_slots::kPixelC0]; };
  LoadNormalized(G::light_directions_address(), 3, at(5));
  LoadVec4s(G::headlight_eyes_address(), 8, at(8));
  LoadVec4s(G::headlight_shapes_address(), 8, at(16));
  LoadNormalized(G::headlight_directions_address(), 8, at(24));
  LoadVec4s(G::headlight_extras_address(), 8, at(32));
  LoadVec4s(G::projector_origin_address(), 1, at(40));
  (*at(40))[3] = G::one();
  LoadVec4s(G::projector_rows_a_address(), 3, at(41));
  LoadVec4s(G::projector_rows_b_address(), 3, at(44));
  LoadVec4s(G::headlight_colors_a_address(), 8, at(47));
  LoadVec4s(G::headlight_colors_b_address(), 8, at(55));

  LoadVec4s(view_projection, 4, p.view_projection);
  if (camera_relative::PreciseVertices()) {
    // The second values: measured from the main camera, as the shaders place the vertices.
    namespace precise = cameras::precise;
    const camera_relative::Camera& main = precise::Main();
    const uint32_t camera =
        schema::CamerasGlobals::passes_address() + n * schema::CameraPass::kSize;
    LoadVec4s(precise::ActiveViewProjection(camera), 4, &pass[pass_slots::kViewProjection]);
    LoadVec4s(precise::ActiveView(camera), 4, &pass[pass_slots::kView]);
    const precise::Double3 eye = precise::ActiveEye(camera);
    for (uint32_t i = 0; i < 3; i++) {
      pass[pass_slots::kEye][i] = float(eye[i]);
    }
    for (Vec4* light = at(8); light != at(16); light++) {
      const camera_relative::Point place = camera_relative::Relative(light->data(), main);
      std::copy(place.begin(), place.end(), light->begin());
    }
    SetCameraPlace(pass, main);
    // Everything in a frame has to be measured from one place.
    static bool logged = false;
    if (g_from_set && !logged && (g_from.x != main.x || g_from.y != main.y || g_from.z != main.z)) {
      logged = true;
      ITC_LOG_WARN("course_frame: the main camera moved between a frame's passes");
    }
    g_from = main;
    g_from_set = true;
  } else if (camera_relative::Supported()) {
    SetCameraPlace(pass, {});  // (the shaders take it off all the same)
  }

  // A pass is set up once for each visible area (Scenery::DrawArea), and
  // RecordHeadlightProjectors depends only on the pass, so its values should
  // be the same each time in a frame; the last is kept, and a difference is
  // logged once.
  if (g_handed_over && p.seen && !g_logged_differed &&
      (std::memcmp(p.pass, pass, sizeof(pass)) != 0 ||
       std::memcmp(p.lights, lights, sizeof(Vec4) * kKeyedFirst) != 0)) {
    g_logged_differed = true;
    ITC_LOG_WARN("course_frame: camera pass {}'s uniform data differed between its set-ups "
                 "in one frame (the last kept)",
                 n);
  }
  std::memcpy(p.pass, pass, sizeof(pass));
  std::memcpy(p.lights, lights, sizeof(Vec4) * kKeyedFirst);
  p.key_a = desc.key_a();
  p.key_b = desc.key_b();
  p.seen = true;
}

void OnVertexChunk(uint32_t key, uint32_t first_c, const float* values, uint32_t count) {
  if (!course_draws::Enabled()) {
    return;  // only for our course draws
  }
  for (uint32_t i = 0; i < count; i++) {
    const int32_t index = VertexIndex(first_c + i);
    if (index >= 0) {
      Vec4 v;
      std::memcpy(v.data(), values + 4 * i, 16);
      Push(key, uint32_t(index), v);
    }
  }
}

void OnPixelChunk(uint32_t key, uint32_t c, const float values[4]) {
  if (!course_draws::Enabled()) {
    return;  // only for our course draws
  }
  const int32_t index = PixelIndex(c);
  if (index >= 0) {
    Vec4 v;
    std::memcpy(v.data(), values, 16);
    Push(key, uint32_t(index), v);
  }
}

void OnProjectionChunk(uint32_t key, uint32_t reg, const float* matrix, uint32_t pixel_reg,
                       const float* pixel, uint32_t sampler, uint32_t filter,
                       uint32_t texture) {
  if (!course_draws::Enabled()) {
    return;  // only for our course draws
  }
  OnVertexChunk(key, reg, matrix, 4);
  if (pixel) {
    OnPixelChunk(key, pixel_reg, pixel);
  }
  OnTextureChunk(key, sampler, texture, filter, 2);
}

void OnTextureChunk(uint32_t key, uint32_t sampler, uint32_t texture, uint32_t filter,
                    uint32_t mip_filter) {
  if (!course_draws::Enabled()) {
    return;  // only for our course draws
  }
  if (sampler < kProjectionSamplerFirst ||
      sampler >= kProjectionSamplerFirst + kProjectionSamplers) {
    return;  // not read by the course (7: the cars' shadow map)
  }
  const uint32_t words[4] = {texture, filter, mip_filter, 0};
  Vec4 v;
  std::memcpy(v.data(), words, 16);
  Push(key, kTextureFirst + sampler - kProjectionSamplerFirst, v);
}

void OnUseProjTex(uint32_t key, bool on) {
  if (!course_draws::Enabled()) {
    return;  // only for our course draws
  }
  Push(key, kUseProjTex, Vec4{on ? 1.0f : 0.0f, 0, 0, 0});
}

void HandOver() {
  if (!course_draws::Enabled()) {
    return;  // only for our course draws
  }
  SortEvents();
  g_from_set = false;
  if (camera_relative::Supported()) {
    // What no chunk sets anew this frame was measured from an earlier frame's camera (or, with
    // the setting just changed, from the map's middle).
    const camera_relative::Camera main = cameras::precise::MeasuredFrom();
    const cameras::precise::Double3 moved = {main.x - g_end_from.x, main.y - g_end_from.y,
                                             main.z - g_end_from.z};
    for (const uint32_t first : kKeyedMatrices) {
      camera_relative::Matrix m;
      std::memcpy(m.data(), &g_end.slots[first], sizeof(m));
      m = cameras::precise::MovedTo(m, moved);
      std::memcpy(&g_end.slots[first], m.data(), sizeof(m));
    }
    for (uint32_t i = 0; i < 2; i++) {
      g_end.slots[kKeyedHeights + i][3] -= float(moved[1]);
    }
    g_end_from = main;
  }
  for (uint32_t n = 0; n < kCameraPasses; n++) {
    PassData& p = g_passes[n];
    if (!p.seen) {
      continue;
    }
    p.seen = false;
    // The merged draws go in at the pass's key_a or key_b (the groups): the
    // chunks the course sets never fall between them, which is checked.
    const Keyed k = Resolve(p.key_a);
    if (p.key_b != p.key_a && !g_logged_keys) {
      const Keyed kb = Resolve(p.key_b);
      if (std::memcmp(&k, &kb, sizeof(k)) != 0) {
        g_logged_keys = true;
        ITC_LOG_WARN("course_frame: camera pass {}'s keys {} and {} see different projections "
                     "(key {} used)",
                     n, p.key_a, p.key_b, p.key_a);
      }
    }
    std::copy(k.slots, k.slots + kKeyedSlots, p.lights + kKeyedFirst);
    p.pass[pass_slots::kFlags][0] = k.slots[kUseProjTex][0];
    for (uint32_t i = 0; i < kProjectionSamplers; i++) {
      uint32_t words[4];
      std::memcpy(words, k.slots[kTextureFirst + i].data(), 16);
      p.textures[i] = {words[0], words[1], words[2]};
    }

    const bool pass_changed = !p.sent || std::memcmp(p.pass, p.sent_pass, sizeof(p.pass)) != 0;
    const bool lights_changed =
        !p.sent || std::memcmp(p.lights, p.sent_lights, sizeof(p.lights)) != 0;
    if (pass_changed) {
      draws::UpdateBlock(p.pass_block, p.pass, sizeof(p.pass));
      std::memcpy(p.sent_pass, p.pass, sizeof(p.pass));
    }
    if (lights_changed) {
      draws::UpdateBlock(p.lights_block, p.lights, sizeof(p.lights));
      std::memcpy(p.sent_lights, p.lights, sizeof(p.lights));
    }
    p.sent = true;
  }
  Fold();
  g_handed_over = true;
  g_current = UINT32_MAX;
  g_loose_used = 0;
}

}  // namespace draws::course_frame
