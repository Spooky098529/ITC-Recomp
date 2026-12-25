// The traffic cars' body draws as plain C++ (docs/functions/car-draw.md:
// TrafficPoints::DrawBody, DrawWindow and Draw); see car_draw.h. The head and
// tail lights are in lamps.cpp, SceneTraffic::Draw in shadows.cpp. Every
// record goes through CarPart::Draw's plain C++ (its original from this frame
// where it declines). Built with -ffp-model=strict (CMakeLists.txt).

#include "car_draw/car_draw.h"
#include "cameras/precise_places.h"

#include "base/log.h"
#include "guest.h"
#include "material_passes/material_passes.h"
#include "memory/owner_fields.h"
#include "schema/cameras.h"
#include "schema/car_draw.h"
#include "schema/second_set.h"

namespace car_draw {

namespace {

constexpr uint32_t kCameraPasses = schema::CamerasGlobals::passes_address();

void Store(uint32_t address, uint32_t value) {
  guest::StoreU32(address, value);
}

// The frame `bytes` below `stack`, its back chain written (stwu's).
uint32_t Frame(uint32_t stack, uint32_t bytes) {
  const uint32_t frame = stack - bytes;
  Store(frame, stack);
  return frame;
}

}  // namespace

Left TrafficDrawBody(const Calls& calls, uint32_t stack, uint32_t records,
                     uint32_t block, uint32_t pass, uint32_t caller_r24) {
  ITC_NATIVE_RUNNING("sub_820E55A0 TrafficPoints::DrawBody");
  const uint32_t frame = Frame(stack, kTrafficBodyFrame);
  const uint32_t vp = cameras::precise::ActiveViewProjection(pass), world = ActiveMatrix(block);
  Left left;
  for (uint32_t k = 0; k < 4; k++) {
    if (k < 2) {
      left = PartsDrawRecord(calls, frame, records + 240 * k, vp, world, 0, caller_r24,
                             pass, 0x820E5650);
      continue;
    }
    // The plates: their texture (+456) and the override (+432) on around
    // the draw, off after it (the model word read again each time).
    // The records' words through their owner (SceneTraffic's point block)
    // and the part model's through its own, each looked up once rather than
    // out of line per word; found again after the draw, which may run game
    // code.
    const schema::CarPart record(records + 240 * k);
    const OwnedWords words(records);
    if (words.Load(record.model_address()) == 0) {
      continue;
    }
    const schema::TrafficPoints body(records);
    const uint32_t texture = words.Load(k == 2 ? body.front_plate_texture_address()
                                               : body.rear_plate_texture_address());
    {
      const uint32_t model = words.Load(record.model_address());
      const owner_fields::Fields plate(model + 432, 28);  // +432 to +459
      plate.SetU32(model + 456, texture);
      plate.SetU32(words.Load(record.model_address()) + 432, 1);
    }
    left = PartsDrawRecord(calls, frame, record.address, vp, world, 0, caller_r24, pass,
                           0x820E5628);
    {
      const uint32_t model = OwnedWords(records).Load(record.model_address());
      owner_fields::Fields(model + 432, 4).SetU32(model + 432, 0);
    }
  }
  return left;
}

Left TrafficDrawWindow(const Calls& calls, uint32_t stack, uint32_t records,
                       uint32_t block, uint32_t pass, uint32_t caller_r24) {
  ITC_NATIVE_RUNNING("sub_820E5668 TrafficPoints::DrawWindow");
  const uint32_t frame = Frame(stack, kTrafficWindowFrame);
  // window01's alpha (record 5's model and shape, the block's +632).
  const schema::TrafficPoints body(records);
  const OwnedWords words(records);  // the records' owner looked up once
  const uint32_t shape = words.Load(body.record5_shape_address());
  const double alpha = double(BlockFloat(block, 632));
  const uint32_t model = words.Load(body.record5_model_address());
  material_passes::SetPair1002Alpha(model, shape, alpha, frame);
  const uint32_t vp = cameras::precise::ActiveViewProjection(pass), world = ActiveMatrix(block);
  Left left;
  for (uint32_t record : {960u, 1200u}) {
    left = PartsDrawRecord(calls, frame, records + record, vp, world, 0, caller_r24, world,
                           0x820E56B8);
  }
  return left;
}

Left TrafficPointsDraw(const Calls& calls, uint32_t stack, uint32_t points,
                       uint32_t block, uint32_t caller_r24) {
  ITC_NATIVE_RUNNING("sub_820E6820 TrafficPoints::Draw");
  const uint32_t frame = Frame(stack, kTrafficPointsFrame);
  // The records' owner (the SceneTraffic holding this point block, its own
  // handle found through its view's direct()) found once for the draws
  // below (OwnedWords).
  const uint32_t traffic = points - schema::SceneTraffic(0).points_address();
  const OwnerScope scope(traffic, schema::SceneTraffic(traffic).direct(),
                         sizeof(schema::SceneTrafficData), schema::kSceneTrafficLayout);
  // The scene's current camera pass (0 when its address's low word is 0 or
  // it isn't enabled).
  uint32_t pass = kCameraPasses + schema::CarDrawGlobals::scene().pass_camera() * schema::CameraPass::kSize;
  if (pass == 0 || int32_t(schema::CameraPass(pass).enabled()) == 0) {
    pass = 0;
  }
  const uint32_t records = points + 16;  // r28 from here on
  const uint32_t vp = cameras::precise::ActiveViewProjection(pass), world = ActiveMatrix(block);
  TrafficDrawBody(calls, frame, records, block, pass, caller_r24);
  PartsDrawRecord(calls, frame, points + 2432, vp, world, 0, caller_r24, records,
                  0x820E6898);
  PartsDrawRecord(calls, frame, points + 5072, vp, world, 0, caller_r24, records,
                  0x820E68B0);
  TrafficDrawWindow(calls, frame, records, block, pass, caller_r24);
  TrafficDrawHeadlights(calls, frame, points + 1472, block, pass, caller_r24, records);
  return TrafficDrawTailLights(calls, frame, points + 3152, block, pass, caller_r24,
                               records);
}

}  // namespace car_draw
