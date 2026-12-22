// The cars' own lights (headlights, tail and brake lights) handed to the ray
// tracing renderer (docs/ray-tracing.md, step 5): where each lamp is, which way
// it shines and what's on, for every car of the race, also those out of view,
// whose draws the game leaves out. Nothing with the other renderers
// (draws::WantCarLights).

#include "car_scene_draw/car_lights.h"

#include <cmath>

#include "cameras/cameras.h"
#include "car_draw/car_draw.h"
#include "draws/draws.h"
#include "guest.h"
#include "schema/car_draw.h"
#include "schema/career.h"
#include "schema/car_scene_draw.h"
#include "schema/load_poll.h"
#include "schema/save_screen.h"
#include "schema/scene_models.h"
#include "schema/second_set.h"
#include "schema/vehicle_accessors.h"

namespace car_scene_draw {

namespace {

using G = schema::CarSceneDrawGlobals;

// The draw block's lights (+4): docs/known-data.md, "scene model block".
constexpr uint32_t kOn = 0x1, kBraking = 0x8, kNoGlows = 0x20, kHighBeams = 0x40;
// The point blocks' groups (car_draw/parts.cpp, traffic.cpp), records of 240
// bytes: the parts' headlights' nodes are records 1 to 4 and, the high beams',
// 5 and 6; the traffic's 0 to 3; the tail lights' 0 to 3 and the brake lights'
// 4 to 7.
constexpr uint32_t kPartsHeadlights = 24480, kPartsTailLights = 27680;
constexpr uint32_t kTrafficHeadlights = 1472, kTrafficTailLights = 3152;
// The headlights' colors, 4 a car block (material_passes::TableVector).
constexpr uint32_t kColors = 0x82601A00;

void Turned(const float m[16], const float v[3], float to[3]) {
  for (int k = 0; k < 3; k++) {
    to[k] = m[k] * v[0] + m[4 + k] * v[1] + m[8 + k] * v[2];
  }
  const float size = std::sqrt(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
  for (int k = 0; k < 3 && size > 0.0f; k++) {
    to[k] /= size;
  }
}

}  // namespace

void HandOverCarLights(uint32_t count, const std::function<uint32_t(uint32_t)>& model_at) {
  if (!draws::WantCarLights()) {
    return;
  }
  // The type 5 mode is the parking area's (docs/functions/type5-mode.md).
  uint32_t parking_area = 0;
  if (schema::SaveScreenGlobals::mode_type() == 5) {
    // The save's location: 14 to 19.
    parking_area = schema::CareerSave(schema::VehicleAccessorsGlobals::save_data()).location() - 13;
  }
  draws::BeginCarLights(cameras::RenderTarget(0), parking_area);
  const schema::CarScene scene = G::scene();
  auto floats = [](uint32_t address, float to[3]) {
    for (uint32_t i = 0; i < 3; i++) {
      to[i] = guest::LoadFloat(address + 4 * i);
    }
  };
  for (uint32_t i = 0; i < count; i++) {
    const uint32_t model = model_at(i);
    const schema::SceneModel m(model);
    if (model == 0 || int32_t(m.state()) != 3 || int32_t(m.ready()) == 0) {
      continue;
    }
    const bool traffic = int32_t(m.kind()) == 3;
    const uint32_t block = m.draw_block_address();
    const uint32_t bits = car_draw::BlockWord(block, 4);
    const bool high = (bits & kHighBeams) != 0;
    const bool on = high || ((bits & kOn) != 0 && (bits & kNoGlows) == 0);
    const bool braking = (bits & kBraking) != 0;
    if (!on && !braking) {
      continue;
    }
    uint32_t points = traffic ? m.traffic_body() : m.parts().address;
    if (points == 0) {
      continue;
    }
    points += traffic ? schema::SceneTraffic(0).points_address()
                      : schema::SceneParts(0).points_address();
    float world[16];
    {
      uint32_t words[16];
      car_draw::BlockMatrices(block).Load(block + 16, words);
      for (int k = 0; k < 16; k++) {
        world[k] = std::bit_cast<float>(words[k]);
      }
    }
    draws::CarLight light{};
    for (int k = 0; k < 3; k++) {
      light.car[k] = world[12 + k];
    }
    // The lamps of a group's records `first` to `last` that the model has.
    auto lamps = [&](uint32_t group, uint32_t first, uint32_t last, draws::CarLight::Kind kind) {
      draws::CarLight found[8];
      uint32_t n = 0;
      for (uint32_t record = first; record <= last; record++) {
        const schema::CarPart part(points + group + 240 * record);
        const car_draw::OwnedWords words(part.address);
        if (words.Load(part.model_address()) == 0) {
          continue;
        }
        float p[3];
        for (uint32_t k = 0; k < 3; k++) {
          p[k] = std::bit_cast<float>(words.Load(part.position_lo_address() + 4 * k));
        }
        draws::CarLight& to = found[n++] = light;
        to.kind = kind;
        for (int k = 0; k < 3; k++) {
          to.position[k] = world[k] * p[0] + world[4 + k] * p[1] + world[8 + k] * p[2] + world[12 + k];
        }
      }
      for (uint32_t k = 0; k < n; k++) {
        found[k].share = 1.0f / float(n);
        draws::AddCarLight(found[k]);
      }
    };
    const float up[3] = {0.0f, 1.0f, 0.0f};
    Turned(world, up, light.up);
    if (on) {
      float beam[3];
      floats(high ? scene.high_beam_direction_lo_address() : scene.low_beam_direction_address(), beam);
      Turned(world, beam, light.direction);
      floats(high ? scene.high_beam_third_lo_address() : scene.low_beam_third_address(), light.falloff);
      floats(scene.light_slot_vector_lo_address(), light.cone);
      light.fov = scene.projector_fov();
      if (traffic) {
        light.color[0] = light.color[1] = light.color[2] = 1.0f;
      } else {
        floats(kColors + 16 * (4 * m.block() + m.parts_aero7()), light.color);
      }
      float factor[3];
      floats(scene.projector_a_x_address(), factor);
      for (int k = 0; k < 3; k++) {
        light.color[k] *= factor[k] * (high ? G::beam_scale() : 1.0f);
      }
      lamps(traffic ? kTrafficHeadlights : kPartsHeadlights, traffic ? 0 : 1,
            traffic ? 3 : high ? 6 : 4, draws::CarLight::kHead);
    }
    const float back[3] = {-1.0f, 0.0f, 0.0f};  // (the cars face +x)
    Turned(world, back, light.direction);
    light.color[0] = 1.0f;
    light.color[1] = light.color[2] = 0.0f;
    const uint32_t tail = traffic ? kTrafficTailLights : kPartsTailLights;
    if (on) {
      lamps(tail, 0, 3, draws::CarLight::kTail);
    }
    if (braking) {
      lamps(tail, 4, 7, draws::CarLight::kBrake);
    }
  }
}

}  // namespace car_scene_draw
