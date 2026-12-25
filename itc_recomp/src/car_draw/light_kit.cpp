// The light kit's draw as plain C++ (docs/functions/car-draw.md:
// SceneLights::Draw, LightPoints::DrawFront, DrawSides, DrawRear and their
// neons, LEDs and spots); see car_draw.h. The LEDs and spots, never seen in
// play, ported by reading their lifted code. Built with -ffp-model=strict
// (CMakeLists.txt): the floats are stored as the translated code's single
// to double to single.

#include "car_draw/car_draw.h"
#include "cameras/precise_places.h"

#include "base/fmadds.h"
#include "base/log.h"
#include "guest.h"
#include "material_passes/material_passes.h"
#include "matrix_math/matrix_math.h"
#include "native/buffers.h"
#include "schema/cameras.h"
#include "schema/car_draw.h"
#include "schema/scene_models.h"
#include "second_set/objects.h"

namespace car_draw {

namespace {

using G = schema::CarDrawGlobals;
using Record = schema::LightKitRecord;

constexpr uint32_t kCameraPasses = schema::CamerasGlobals::passes_address();
constexpr uint32_t kOne = 0x82000A30;           // 1.0
constexpr uint32_t kFrontEndY = 0x820029D8;     // the copy's world y in the front end
constexpr uint32_t kCarPartDraw = 0x820D06F0;

uint32_t Load(uint32_t address) {
  return guest::LoadU32(address);
}
void Store(uint32_t address, uint32_t value) {
  guest::StoreU32(address, value);
}
double Lfs(uint32_t address) {
  return double(guest::LoadFloat(address));
}
void Stfs(uint32_t address, double value) {
  guest::StoreFloat(address, float(value));
}

// The frame `bytes` below `stack`, its back chain written (stwu's).
uint32_t Frame(uint32_t stack, uint32_t bytes) {
  const uint32_t frame = stack - bytes;
  Store(frame, stack);
  return frame;
}

// memcpy (sub_825A7410) from the frame at `sp` returning to `lr`: natively,
// else its original. r3 the destination either way.
void Memcpy(const Calls& calls, uint32_t to, uint32_t from, uint32_t bytes,
            uint32_t sp, uint32_t lr) {
  if (!native::Buffers_Memcpy(to, from, bytes, lr)) {
    calls.memcpy(to, from, bytes, sp, lr);
  }
}

// Each group's offsets and its calls' return addresses.
struct GroupSites {
  uint32_t (Record::*mode)() const;  // the record's mode
  float (Record::*on)() const;       // its on fraction, fade and rate
  float (Record::*fade)() const;
  float (Record::*rate)() const;
  uint32_t last;  // the spots' last mode + 1
  uint32_t spots_copy, leds_copy, neon_copy;
  uint32_t neon_draw;  // the neon's CarPart::Draw call's return address
  uint32_t leds_draw, spots_draw;  // the LEDs' and spots' CarPart::Draw calls' (one each)
};
constexpr GroupSites kSites[3] = {
    {&Record::front_mode, &Record::front_on, &Record::front_fade, &Record::front_rate, 10,
     0x820DDB34, 0x820DDB58, 0x820DDB7C, 0x820DCC64, 0x820DCD80, 0x820DD028},
    {&Record::sides_mode, &Record::sides_on, &Record::sides_fade, &Record::sides_rate, 12,
     0x820DDBE4, 0x820DDC08, 0x820DDC2C, 0x820DD104, 0x820DD220, 0x820DD4CC},
    {&Record::rear_mode, &Record::rear_on, &Record::rear_fade, &Record::rear_rate, 10,
     0x820DDC94, 0x820DDCB8, 0x820DDCDC, 0x820DD614, 0x820DD730, 0x820DD9D8},
};

const GroupSites& Sites(LightGroup which) {
  return kSites[int(which)];
}

}  // namespace

// --- The neons ---

Left LightPointsDrawNeon(const Calls& calls, LightGroup which, uint32_t stack,
                         uint32_t group, uint64_t counter, uint32_t block,
                         uint32_t view_projection, uint32_t caller_r24, uint32_t caller_r28) {
  switch (which) {
    case LightGroup::kFront: {
      ITC_NATIVE_RUNNING("sub_820DCC10 LightPoints::DrawFrontNeon");
      break;
    }
    case LightGroup::kSides: {
      ITC_NATIVE_RUNNING("sub_820DD0B0 LightPoints::DrawSidesNeon");
      break;
    }
    case LightGroup::kRear: {
      ITC_NATIVE_RUNNING("sub_820DD5C0 LightPoints::DrawRearNeon");
      break;
    }
  }
  const GroupSites& sites = Sites(which);
  const uint32_t frame = Frame(stack, kNeonDrawFrame);
  const schema::LightPoints points(group);
  const Record record = points.record();
  const double rate = double((record.*sites.rate)());
  const double fade = double((record.*sites.fade)());
  const double on = double((record.*sites.on)());
  const double level = LightKitBlinkLevel(counter, on, fade, rate, frame);
  const uint32_t model = points.neon_model();
  material_passes::SetAlpha(model, points.neon_shape(), level, frame);
  const auto draw = CarPartDraw(calls, frame, group + 16, view_projection, block + 16, 0, 0,
                                caller_r24, caller_r28);
  Left left;
  if (!draw) {
    const uint64_t regs[5] = {group + 16, view_projection, block + 16, 0, 0};
    calls.call(kCarPartDraw, regs, 5, frame, sites.neon_draw);
    left.in_ctx = true;
  } else if (draw->queued) {
    left.in_ctx = true;
  } else {
    left.r3 = draw->r3;
  }
  return left;
}

// --- The LEDs and spots ---

namespace {

constexpr uint32_t kLedsFrame = 160;
constexpr uint32_t kSpotsFrame = 144;
constexpr uint32_t kLedCount = 11;
constexpr uint32_t kSpotCount = 6;
constexpr uint32_t kRecordSize = 240;
constexpr uint32_t kLedRecords = 256;    // records 1 to 11: +4 the model, +228 the shape
constexpr uint32_t kSpotRecords = 2896;  // records 12 to 17

// CarPart::Draw(record, view_projection, block + 16, 0, 0) ours, else its
// original from `frame`; what it leaves into `left`.
void DrawPoint(const Calls& calls, uint32_t frame, uint32_t record, uint32_t view_projection,
               uint32_t block, uint32_t lr, Left& left) {
  const auto draw = CarPartDraw(calls, frame, record, view_projection, block + 16, 0, 0, 0, 0);
  if (!draw) {
    const uint64_t regs[5] = {record, view_projection, block + 16, 0, 0};
    calls.call(kCarPartDraw, regs, 5, frame, lr);
    left = Left{true, 0};
  } else if (draw->queued) {
    left = Left{true, 0};
  } else {
    left = Left{false, draw->r3};
  }
}

// PartModel::SetAlpha on a point record's model and shape, then its draw.
void DrawPointAt(const Calls& calls, uint32_t frame, uint32_t record, double level,
                 uint32_t view_projection, uint32_t block, uint32_t lr, Left& left) {
  material_passes::SetAlpha(Load(record + 4), Load(record + 228), level, frame);
  DrawPoint(calls, frame, record, view_projection, block, lr, left);
}

}  // namespace

Left LightPointsDrawLeds(const Calls& calls, LightGroup which, uint32_t stack, uint32_t group,
                         uint64_t counter, uint32_t block, uint32_t view_projection) {
  switch (which) {
    case LightGroup::kFront: {
      ITC_NATIVE_RUNNING("sub_820DCC70 LightPoints::DrawFrontLeds");
      break;
    }
    case LightGroup::kSides: {
      ITC_NATIVE_RUNNING("sub_820DD110 LightPoints::DrawSidesLeds");
      break;
    }
    case LightGroup::kRear: {
      ITC_NATIVE_RUNNING("sub_820DD620 LightPoints::DrawRearLeds");
      break;
    }
  }
  const GroupSites& sites = Sites(which);
  const uint32_t frame = Frame(stack, kLedsFrame);
  const Record record = schema::LightPoints(group).record();
  const uint32_t mode = (record.*sites.mode)();
  const double t = LightKitPhase(counter, double((record.*sites.rate)()));
  const uint32_t first = group + kLedRecords;
  Left left;
  left.r3 = group;
  // Modes 4 to 6: a chase, LED k at ChaseLevel's index k + 1 (up) or 10 - k
  // (down), the record's rate read again for each.
  const auto chase = [&](bool up) {
    for (uint32_t k = 0; k < kLedCount; k++) {
      const double rate = double((record.*sites.rate)());
      const int32_t index = up ? int32_t(k + 1) : int32_t(kLedCount - 1 - k);
      const double level = LightKitChaseLevel(counter, rate, int32_t(kLedCount), index);
      DrawPointAt(calls, frame, first + k * kRecordSize, level, view_projection, block,
                  sites.leds_draw, left);
    }
  };
  // Modes 2 and 3: every LED at one level.
  const auto all = [&](double level) {
    for (uint32_t k = 0; k < kLedCount; k++) {
      DrawPointAt(calls, frame, first + k * kRecordSize, level, view_projection, block,
                  sites.leds_draw, left);
    }
  };
  const double half = Lfs(0x82001BE4);
  switch (mode) {
    case 2:
      all(Lfs(kOne));
      break;
    case 3: {
      const double scale = Lfs(0x820021E8);
      all(t < half ? double(float(t * scale))
                   : base::FmaddsNegated(double(float(t - half)), scale, -Lfs(kOne)));
      break;
    }
    case 4:
      chase(t < half);
      break;
    case 5:
      chase(true);
      break;
    case 6:
      chase(false);
      break;
    default:
      break;
  }
  return left;
}

Left LightPointsDrawSpots(const Calls& calls, LightGroup which, uint32_t stack, uint32_t group,
                          uint32_t block, uint32_t view_projection) {
  switch (which) {
    case LightGroup::kFront: {
      ITC_NATIVE_RUNNING("sub_820DCF98 LightPoints::DrawFrontSpots");
      break;
    }
    case LightGroup::kSides: {
      ITC_NATIVE_RUNNING("sub_820DD438 LightPoints::DrawSidesSpots");
      break;
    }
    case LightGroup::kRear: {
      ITC_NATIVE_RUNNING("sub_820DD948 LightPoints::DrawRearSpots");
      break;
    }
  }
  const GroupSites& sites = Sites(which);
  const uint32_t frame = Frame(stack, kSpotsFrame);
  const uint32_t first = group + kSpotRecords;
  const double one = Lfs(kOne);
  Left left;
  for (uint32_t k = 0; k < kSpotCount; k++) {
    const uint32_t record = first + k * kRecordSize;
    left.r3 = material_passes::SetAlpha(Load(record + 4), Load(record + 228), one, frame);
  }
  const uint32_t mode = (schema::LightPoints(group).record().*sites.mode)();
  // The spots each mode draws, in the original's order.
  static constexpr uint8_t kAll[] = {0, 1, 2, 3, 4, 5};
  static constexpr uint8_t kFour[] = {0, 1, 4, 5};
  static constexpr uint8_t kOuter[] = {0, 5};
  static constexpr uint8_t kFirstTwo[] = {0, 1};
  static constexpr uint8_t kFirstThree[] = {0, 1, 2};
  const uint8_t* spots = nullptr;
  uint32_t count = 0;
  const bool sides = which == LightGroup::kSides;
  switch (mode) {
    case 7: spots = kAll; count = 6; break;
    case 8: spots = kFour; count = 4; break;
    case 9: spots = kOuter; count = 2; break;
    case 10: if (sides) { spots = kFirstTwo; count = 2; } break;
    case 11: if (sides) { spots = kFirstThree; count = 3; } break;
    default: break;
  }
  for (uint32_t i = 0; i < count; i++) {
    DrawPoint(calls, frame, first + spots[i] * kRecordSize, view_projection, block,
              sites.spots_draw, left);
  }
  return left;
}

// --- LightPoints::DrawFront, DrawSides, DrawRear ---

Left LightPointsDraw(const Calls& calls, LightGroup which, uint32_t stack,
                     uint32_t group, uint64_t counter, uint32_t block, uint32_t view_projection,
                     uint32_t caller_r24, uint32_t caller_r28) {
  switch (which) {
    case LightGroup::kFront: {
      ITC_NATIVE_RUNNING("sub_820DDAE8 LightPoints::DrawFront");
      break;
    }
    case LightGroup::kSides: {
      ITC_NATIVE_RUNNING("sub_820DDB98 LightPoints::DrawSides");
      break;
    }
    case LightGroup::kRear: {
      ITC_NATIVE_RUNNING("sub_820DDC48 LightPoints::DrawRear");
      break;
    }
  }
  const GroupSites& sites = Sites(which);
  const uint32_t frame = Frame(stack, kLightPointsDrawFrame);
  const uint32_t mode = (schema::LightPoints(group).record().*sites.mode)();
  Left left;
  left.r3 = group;
  if (mode < 1 || mode >= sites.last) {
    return left;
  }
  if (mode == 1) {
    Memcpy(calls, frame + 208, view_projection, 64, frame, sites.neon_copy);
    return LightPointsDrawNeon(calls, which, frame, group, counter, block, frame + 208,
                               caller_r24, caller_r28);
  }
  // The LEDs (modes 2 to 6) and spots (7 up), never seen in play.
  const bool leds = mode < 7;
  const uint32_t copy = frame + (leds ? 80 : 144);
  Memcpy(calls, copy, view_projection, 64, frame, leds ? sites.leds_copy : sites.spots_copy);
  return leds ? LightPointsDrawLeds(calls, which, frame, group, counter, block, copy)
              : LightPointsDrawSpots(calls, which, frame, group, block, copy);
}

// --- SceneLights::Draw ---

Left SceneLightsDraw(const Calls& calls, uint32_t stack, uint32_t kit,
                     uint32_t block, bool advance_blink, uint32_t caller_r24,
                     uint32_t caller_r28) {
  ITC_NATIVE_RUNNING("sub_820DDE58 SceneLights::Draw");
  const uint32_t frame = Frame(stack, kSceneLightsDrawFrame);
  const schema::CarScene scene = G::scene();
  const uint32_t local = frame + 208;
  second_set::SceneModelBlockConstruct(local);
  const uint32_t mask = scene.pass_mask();
  const double one = Lfs(kOne);
  Stfs(frame + 156, one);
  Stfs(frame + 172, one);
  Stfs(frame + 188, one);
  Stfs(frame + 204, one);
  Left left;
  if ((mask & 0x8) == 0) {
    left.r3 = local;  // the block's constructor's
    return left;
  }
  Memcpy(calls, local, block, 736, frame, 0x820DDEB0);
  const uint32_t view_projection = frame + 144;
  if (int32_t(schema::SceneLightKit(kit).scene().model_set()) == 0) {
    // The front end: camera pass 0's view-projection, the copy's world y
    // (+68) the float at 0x820029D8, its world the identity first with the
    // block's +724 set.
    matrix_math::Copy(view_projection, cameras::precise::ActiveViewProjection(kCameraPasses));
    const double y = Lfs(kFrontEndY);
    Stfs(frame + 276, y);
    if (int32_t(Load(frame + 932)) != 0) {
      for (uint32_t i = 0; i < 16; i++) {
        Store(frame + 80 + 4 * i, i % 5 == 0 ? 0x3F800000u : 0);
      }
      for (uint32_t i = 0; i < 64; i += 4) {
        Store(frame + 224 + i, Load(frame + 80 + i));
      }
      Stfs(frame + 276, y);
    }
  } else {
    uint32_t pass = kCameraPasses + scene.pass_light_kit_camera() * schema::CameraPass::kSize;
    if (pass == 0 || int32_t(schema::CameraPass(pass).enabled()) == 0) {
      pass = 0;
    }
    matrix_math::Copy(view_projection, cameras::precise::ActiveViewProjection(pass));
  }
  if (draws::camera_relative::PreciseVertices()) {
    // The copy isn't in a scene model: its own matrix is the one drawn with.
    draws::camera_relative::Matrix world;
    guest::LoadWords(local + 16, 16, reinterpret_cast<uint32_t*>(world.data()));
    world = draws::camera_relative::Relative(world, cameras::precise::Main());
    guest::StoreWords(local + 16, 16, reinterpret_cast<const uint32_t*>(world.data()));
  }
  if (int32_t(schema::SceneLightKit(kit).scene().blink_timers_held()) == 0 &&
      advance_blink) {
    BlinkTimersAdvance(schema::SceneLightKit(kit).points_address(), frame);
  }
  G::set_lights_flip(G::lights_flip() == 0 ? 1 : 0);
  // The groups at the point block's (kit + 96) +48, +4384, +8720, their
  // counters the block's.
  const schema::LightPoints timers(schema::SceneLightKit(kit).points_address());
  struct Group {
    LightGroup which;
    uint32_t offset;
    uint64_t (schema::LightPoints::*counter)() const;
    uint32_t copy_lr;
  };
  constexpr Group kGroups[3] = {
      {LightGroup::kFront, 144, &schema::LightPoints::front_counter, 0x820DDFB8},
      {LightGroup::kSides, 4480, &schema::LightPoints::sides_counter, 0x820DDFDC},
      {LightGroup::kRear, 8816, &schema::LightPoints::rear_counter, 0x820DE000}};
  const uint32_t copy = frame + 80;
  for (const Group& g : kGroups) {
    Memcpy(calls, copy, view_projection, 64, frame, g.copy_lr);
    left = LightPointsDraw(calls, g.which, frame, kit + g.offset, (timers.*g.counter)(),
                           local, copy, caller_r24, caller_r28);
  }
  G::set_lights_flip(G::lights_flip() == 0 ? 1 : 0);
  return left;
}

}  // namespace car_draw
