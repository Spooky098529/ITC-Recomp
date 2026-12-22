// The race's update natively: see race_update.h. Built with
// -ffp-model=strict and -ffp-contract=off (CMakeLists.txt), as the vector
// steps must round as the translated code does.

#include "race_update/race_update.h"

#include "base/flags.h"
#include "base/log.h"
#include "car_scene_draw/ops.h"
#include "course_scenery/course_scenery.h"
#include "guest.h"
#include "car_physics/car_physics.h"
#include "car_physics/vehicle_host.h"
#include "hooks/vehicle.h"
#include "matrix_math/matrix_math.h"
#include "native/buffers.h"
#include "post_effects/post_effects.h"
#include "schema/ai_drivers.h"
#include "schema/camera_modes.h"
#include "schema/car_makers.h"
#include "schema/cameras.h"
#include "schema/car_draw.h"
#include "schema/car_physics.h"
#include "schema/minimap.h"
#include "schema/post_effects.h"
#include "schema/race_hud_machine.h"
#include "schema/race_setup.h"
#include "schema/race_states.h"
#include "schema/race_update.h"
#include "schema/race_world.h"
#include "schema/scene_models.h"
#include "schema/screen_objects.h"
#include "screen_objects/screen_objects.h"
#include "track_collision/track_collision.h"
#include "track_zones/track_zones.h"
#include "vehicle_accessors/vectors.h"
#include "vehicle_accessors/vehicle_accessors.h"

#include <bit>
#include <format>
#include <cstddef>
#include <cstring>
#include <string>

ITC_FLAG_BOOL(log_race_cars, false, "ITC",
              "Log each of the race's cars and the decals on it, as a race starts and when the "
              "list of cars changes");

namespace race_update {

namespace {

namespace ops = car_scene_draw::ops;
using G = schema::RaceUpdateGlobals;

// The image's read-only words (.rdata, read-only on the 360 too, written by
// nothing) the per-frame code reads, as constants with the same bits (the
// host-order plan's wave A2): G::one() and zero() (0x82000A30, 0x82000A34),
// wheel_load_scale() (0x820021E8, 2.0), slip_high() and slip_low()
// (0x8200979C, 0x820097A0: about 10 pi and 5 pi) and speed_scale()
// (0x820086EC, 1/300).
constexpr uint32_t kOneWord = 0x3F800000u;
constexpr uint32_t kZeroWord = 0x00000000u;
constexpr float kOne = std::bit_cast<float>(kOneWord);
constexpr float kZero = std::bit_cast<float>(kZeroWord);
constexpr float kWheelLoadScale = std::bit_cast<float>(0x40000000u);
constexpr float kSlipHigh = std::bit_cast<float>(0x41FB53D2u);
constexpr float kSlipLow = std::bit_cast<float>(0x417B53D2u);
constexpr float kSpeedScale = std::bit_cast<float>(0x3B5A740Eu);

// Signed remainder over 32 bits (divw, mulli, subf).
int32_t Rem(int32_t a, int32_t b) { return int32_t(uint32_t(a) - uint32_t(a / b) * uint32_t(b)); }
// 32-bit wrapping a * 10 + b.
int32_t Tens(int32_t a, int32_t b) { return int32_t(uint32_t(a) * 10u + uint32_t(b)); }

// A light entry's 16-byte vector at its `offset` (a bytes field, guest
// order; 16-aligned), as lvx128 reads it, through the view (the entry is in
// host memory, E5 step 4).
simde__m128 EntryVector(const schema::RaceLightEntry& entry, uint32_t offset) {
  const uint32_t at = offset & ~0xFu;
  const uint32_t w0 = uint32_t(entry.load_at(at, 4));
  const uint32_t w1 = uint32_t(entry.load_at(at + 4, 4));
  const uint32_t w2 = uint32_t(entry.load_at(at + 8, 4));
  const uint32_t w3 = uint32_t(entry.load_at(at + 12, 4));
  return ops::VectorOf(w0, w1, w2, w3);
}

// A light entry's 16-byte vector at its `offset` copied to `to` (guest
// memory) as ld, std, ld, std (ops::Copy16Interleaved), read through the view.
void EntryCopy16Interleaved(uint32_t to, const schema::RaceLightEntry& entry,
                            uint32_t offset) {
  for (uint32_t half = 0; half < 16; half += 8) {
    const uint32_t a = uint32_t(entry.load_at(offset + half, 4));
    const uint32_t b = uint32_t(entry.load_at(offset + half + 4, 4));
    ops::Store(to + half, a);
    ops::Store(to + half + 4, b);
  }
}

// A lone 4-byte field of a view embedded in the host RaceScene (a light
// entry's kind, a car slot's model) read through the scene's own handle:
// the scene's layout lists each alone (+30080 + 96i, +32 + 4288i), so the
// scene's bytes hold it in the host's order, what the embedded view's
// OwnerLoad gives, without that out-of-line lookup. `scene` is the
// RaceScene's own handle; anything else reads through the view.
const uint8_t* SceneBytes(uint32_t scene) {
  return reinterpret_cast<const uint8_t*>(schema::RaceScene(scene).direct());
}
uint32_t SceneLoneWord(const uint8_t* bytes, uint32_t offset) {
  uint32_t v;
  std::memcpy(&v, bytes + offset, 4);
  return v;
}
// A car slot's model (slot `v` of the scene `scene`).
uint32_t SlotModel(uint32_t scene, uint32_t v) {
  constexpr uint32_t kSlots = sizeof(schema::RaceSceneData::car_slots) / schema::RaceCarSlot::kSize;
  if (v < kSlots) {
    if (const uint8_t* bytes = SceneBytes(scene)) [[likely]] {
      const schema::RaceCarSlot slot = schema::RaceScene(0).car_slots(v);
      return SceneLoneWord(bytes, slot.model_address());
    }
  }
  return schema::RaceScene(scene).car_slots(v).model().address;
}

}  // namespace

void VaryCar(uint32_t car, int32_t racer, int32_t vehicle, int32_t pick) {
  ITC_NATIVE_RUNNING("sub_8215B330 RaceScene::VaryCar");
  const schema::Car the_car(car);
  int32_t s = 0;
  switch (Rem(pick, 6)) {  // a negative remainder: the seed stays 0
    case 0: s = Tens(Tens(racer, vehicle), Rem(pick, 10)); break;
    case 1: s = Tens(Tens(racer, pick), Rem(vehicle, 10)); break;
    case 2: s = Tens(Tens(vehicle, racer), Rem(pick, 10)); break;
    case 3: s = Tens(Tens(vehicle, pick), Rem(racer, 10)); break;
    case 4: s = Tens(Tens(pick, vehicle), Rem(racer, 10)); break;
    case 5: s = Tens(Tens(pick, racer), Rem(vehicle, 10)); break;
    default: break;
  }
  // Each byte stored, then added to the seed as a signed byte.
  auto take = [&](uint32_t at, int32_t value) {
    const int8_t b = int8_t(value);
    guest::StoreU8(at, uint8_t(b));
    s = int32_t(uint32_t(s) + uint32_t(int32_t(b)));
    return int32_t(b);
  };
  if (int32_t(the_car.car_id()) == 64) {
    take(the_car.model_flag_address(), Rem(s, 2));
  }
  take(the_car.unknown_1569_address(), Rem(s, 14));
  int32_t value = Rem(s, 10);
  int32_t last = take(the_car.unknown_1573_address(), value == 0 ? 10 : value);
  for (uint32_t at : {the_car.unknown_1574_address(), the_car.unknown_1575_address()}) {
    value = last == 10 ? Rem(s, 10) : Rem(s, 9) + 1;
    last = take(at, value == 0 ? 10 : value);
  }
  the_car.set_unknown_1576(uint8_t(Rem(s, 9) + 1));
}

void UploadDirectional(uint32_t entry, uint32_t n, uint32_t stack) {
  ITC_NATIVE_RUNNING("sub_8215C698 RaceLights::UploadDirectional");
  (void)stack;
  const uint32_t slot = n << 4;
  const schema::RaceLightEntry light(entry);
  // The normalized vector stored straight into its slot: the original
  // leaves it at stack - 16 (over a 1.0 at stack - 4) and copies it, read
  // by nothing else (E5 step 6).
  simde__m128 normalized;
  {
    ops::FlushToZero flush;
    const simde__m128 v = EntryVector(light, light.direction_address() - light.address);
    normalized = ops::Normalized(v, ops::Dot3(v, v));
  }
  for (int i = 0; i < 4; i++) {
    ops::Store(G::light_directions_address() + slot + 4 * uint32_t(i),
               ops::WordOf(normalized, i));
  }
  EntryCopy16Interleaved(G::light_second_address() + slot, light,
                         light.second_address() - light.address);
  EntryCopy16Interleaved(G::light_third_address() + slot, light,
                         light.third_address() - light.address);
}

uint32_t LightsUpdate(uint32_t set, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_8215D008 RaceLights::Update");
  // (0, 0, 0, 1) stored straight: the original builds it at its frame's +80
  // and copies it, read by nothing else (E5 step 6).
  const uint32_t zero = kZeroWord;  // G::zero()'s and one()'s bits
  const uint32_t one = kOneWord;
  ops::Store(G::light_origin_address() + 0, zero);
  ops::Store(G::light_origin_address() + 4, zero);
  ops::Store(G::light_origin_address() + 8, zero);
  ops::Store(G::light_origin_address() + 12, one);
  const schema::RaceLights lights(set);
  // The light set is the race scene's (its +30064) when its kinds can be
  // read through the scene's bytes.
  const uint32_t lights_at = schema::RaceScene(0).lights().address;
  const uint8_t* scene_bytes = set >= lights_at ? SceneBytes(set - lights_at) : nullptr;
  uint32_t n = 0;
  for (uint32_t i = 0; i < 11; i++) {
    const schema::RaceLightEntry entry = lights.entries(i);
    // (UploadDirectional writes only the shader constants, never a kind.)
    const uint32_t kind =
        scene_bytes ? SceneLoneWord(scene_bytes, lights_at + schema::RaceLights(0).entries(i).kind_address())
                    : entry.kind();
    if (kind == 1) {
      UploadDirectional(entry.address, n, frame);
      n++;
    }
  }
  return n;
}

uint32_t LoadScenery(const course_scenery::Calls& calls, uint32_t stack,
                     uint32_t scene) {
  ITC_NATIVE_RUNNING("sub_8215B790 RaceScene::LoadScenery");
  namespace cs = course_scenery;
  const uint32_t frame = stack - 160;
  guest::StoreU32(frame, stack);
  cs::Create();
  schema::RaceScene(scene).set_scenery(guest::LoadU32(cs::kCreated));
  const schema::RaceData data = G::race_data();
  const int32_t course = int32_t(data.route_course());
  const uint32_t index = course == 8 || course == 9 || course == 10
                             ? track_collision::TimesThreePlus(1, 0)
                             : track_collision::TimesThreePlus(0, data.mode());
  const uint32_t entry = G::scenery_configs_address() + (index << 3);
  const uint32_t config = frame + 80;
  const uint32_t split = G::race_data().kind();
  guest::StoreU32(config + 0, 1);
  guest::StoreU32(config + 8, 0);
  guest::StoreU32(config + 12, 0);
  guest::StoreU32(config + 16, 0);
  guest::StoreU32(config + 20, 0);
  guest::StoreU32(config + 24, guest::LoadU32(entry));
  guest::StoreU32(config + 36, 0);
  guest::StoreU32(config + 40, 0);
  guest::StoreU32(config + 4, split == 4 ? 1 : 0);
  guest::StoreU32(config + 28, guest::LoadU32(entry + 4));
  cs::Setup(calls, frame, guest::LoadU32(cs::kCreated), config);
  return cs::StartLoad(calls, frame, guest::LoadU32(cs::kCreated));
}

namespace {

// --log_race_cars: every racer record's set-up (SceneModelRecord::FromCar into
// `scratch`, a scene model record its caller fills next) and the decals its
// loader asks for from it (CarModelLoadDecals).
void LogRaceCars(const GuestCall& call, uint32_t frame, uint32_t scratch) {
  constexpr uint32_t kFromCar = 0x8215B878, kRecordBytes = 3936, kCarCount = 0x59610;
  const uint32_t race = G::race_data().address;
  const uint32_t records = G::race_data().racer_records_address();
  const uint32_t count = guest::LoadU32(race + kCarCount);
  if (count > 93) {
    return;
  }
  static uint64_t logged = 0;
  uint64_t key = count + 1;
  for (uint32_t i = 0; i < count; i++) {
    const uint32_t car = records + kRecordBytes * i;
    key = key * 1099511628211ull ^ guest::LoadU32(car + 3912) ^ uint64_t(guest::LoadU32(car + 12)) << 32;
  }
  if (key == logged) {
    return;
  }
  logged = key;
  ITC_LOG_INFO("race cars: {} records", count);
  for (uint32_t i = 0; i < count; i++) {
    const uint32_t car = records + kRecordBytes * i;
    call(kFromCar, {scratch, car, uint64_t(int64_t(-1))}, frame, 0x8215C15C);
    const schema::SceneModelRecord rec(scratch);
    const uint32_t block = rec.block();
    std::string decals;
    if (rec.kind() != 3) {
      // Vinyl layers, then the stickers' eight groups (CarModelLoadDecals).
      for (uint32_t k = 0; k < 6; k++) {
        const int32_t index = int32_t(guest::LoadU32(scratch + 192 + 64 * k));
        if (index >= 0) {
          decals += std::format(" {}", index + (k < 3 ? 163 : 189));
        }
      }
      for (uint32_t k = 0; k < 48; k++) {
        const uint32_t sticker = scratch + 576 + 64 * k;
        const int32_t index = int32_t(guest::LoadU32(sticker));
        if (index >= 0) {
          decals += std::format(" {}", guest::LoadU32(sticker + 8) == 9 ? index : index + 383);
        }
      }
    }
    ITC_LOG_INFO("race car {}: item {} flags {:X} kind {} block {} | decals{}", i,
                 guest::LoadU32(car + 3912), guest::LoadU32(car + 3888), rec.kind(), block, decals);
  }
}

}  // namespace

uint32_t RemakeCarModel(const GuestCall& call, uint32_t stack, uint32_t scene,
                        uint32_t slot, uint32_t car, uint64_t pick) {
  ITC_NATIVE_RUNNING("sub_8215C0D8 RaceScene::RemakeCarModel");
  constexpr uint32_t kPollLoad = 0x820DA318, kReleaseB = 0x820C5C88, kFromCar = 0x8215B878;
  constexpr uint32_t kSetUpB = 0x820C5B28, kMemcpy = 0x825A7410;
  const uint32_t frame = stack - 208;
  guest::StoreU32(frame, stack);
  const schema::RaceCarSlot car_slot(slot);
  const uint32_t model_now = car_slot.model().address;
  if (model_now != 0 &&
      int32_t(call(kPollLoad, {model_now}, frame, 0x8215C10C)) == 0) {
    return 0;
  }
  const uint32_t held = uint32_t(car_slot.pool_index());
  if (int32_t(held) != -1) {
    call(kReleaseB, {scene, 7, held}, frame, 0x8215C12C);
    car_slot.set_pool_index(-1);
  }
  car_slot.set_pool_index(int32_t(uint32_t(vehicle_accessors::ScenePoolsClaimB(scene, 7))));
  const uint32_t record = car_slot.record_address();
  if (ITC_FLAG(log_race_cars)) [[unlikely]] {
    LogRaceCars(call, frame, record);
  }
  call(kFromCar, {record, car, pick}, frame, 0x8215C15C);
  const uint32_t model = uint32_t(
      call(kSetUpB, {scene, 7, uint32_t(car_slot.pool_index()), record}, frame, 0x8215C170));
  const schema::CarDrawBlock block(schema::SceneModel(model).draw_block_address());
  // The identity as the original builds it in its frame (+80), copied to
  // the block's +16 and +336.
  const auto identity = [&] {
    for (uint32_t i = 0; i < 16; i++) {
      guest::StoreFloat(frame + 80 + 4 * i, i % 5 == 0 ? 1.0f : 0.0f);
    }
  };
  car_slot.set_model(model);
  block.set_drawn(1);
  identity();
  if (!native::Buffers_Memcpy(block.world_address(), frame + 80, 64, 0x8215C1CC)) {
    call(kMemcpy, {block.world_address(), frame + 80, 64}, frame, 0x8215C1CC);
  }
  identity();
  if (!native::Buffers_Memcpy(block.wheel_s0_address(), frame + 80, 64, 0x8215C210)) {
    call(kMemcpy, {block.wheel_s0_address(), frame + 80, 64}, frame, 0x8215C210);
  }
  if (int32_t(car_slot.record_kind()) == 3) {
    const int32_t kind = int32_t(car_slot.record_block());
    if (kind == 0 || kind == 7) {
      block.set_rear_second_matrix(1);
    }
  }
  return 1;
}

namespace {

// The identity as TickUpdate builds it (vupkd3d128 and four vspltw-like
// shuffles: rows of 1.0 and 0.0), a host matrix (the host-order plan's wave
// D: the original's frame +464, +528 and +624, each noted by interpolation
// under that address, are host matrices; nothing is written there).
vector_library::Mat4 Identity() {
  vector_library::Mat4 m;
  float* w = reinterpret_cast<float*>(&m);
  for (uint32_t i = 0; i < 16; i++) {
    w[i] = i % 5 == 0 ? 1.0f : 0.0f;
  }
  return m;
}

// memcpy(to, from, 64) natively, else the guest's from `frame`.
void Memcpy64(const GuestCall& call, uint32_t frame, uint32_t to, uint32_t from,
              uint32_t lr) {
  constexpr uint32_t kMemcpy = 0x825A7410;
  if (!native::Buffers_Memcpy(to, from, 64, lr)) {
    call(kMemcpy, {to, from, 64}, frame, lr);
  }
}

// Matrix::Multiply into another area's matrix at `out` (the car draw
// block's) from two host matrices: the product stored as Multiply stores it
// (at `out` rounded down to 16), then noted for interpolation as its
// adapter notes the original's call (`lr` its return address), with the
// data under the addresses the operands were noted under.
void MultiplyInto(uint32_t out, const vector_library::Mat4& a, uint32_t a_id,
                  const vector_library::Mat4& b, uint32_t b_id, uint32_t lr) {
  vector_library::Mat4 product;
  matrix_math::Multiply(product, a, b);
  uint32_t w[16];
  std::memcpy(w, &product, sizeof(w));
  guest::StoreWords(out & ~0xFu, 16, w);
}

}  // namespace

uint64_t TickUpdate(const GuestCall& call, uint32_t stack, uint32_t slots, bool with_logic) {
  ITC_NATIVE_RUNNING("sub_8215C780 Car::TickUpdate");
  namespace va = vehicle_accessors;
  using ops::Lfs;
  using ops::Stfs;
  constexpr uint32_t kInputs = G::input_records_address();
  const schema::CameraPass pass0(G::camera_pass0_address());
  constexpr uint32_t kPollLoad = 0x820DA318, kReleaseB = 0x820C5C88;
  const uint32_t f = stack - 976;
  guest::StoreU32(f, stack);
  // `slots` is the race scene's +16 (its car slots' count).
  const schema::RaceScene race_scene(slots - 16);
  const auto slot_at = [&](uint32_t v) { return race_scene.car_slots(v); };
  const uint32_t scene = G::car_scene().address;
  // The slots' seen flags, a word each from the original's frame +592:
  // host values for the first 8 (+592 to +623, read by nothing but this
  // function: E5 step 6). A vehicle index from 8 up (never: the scene has 7
  // slots) stays in the frame, where the stages copy at +688 overlaps it as
  // in the original (the wheel matrix the original kept at +624 is a host
  // matrix since the host-order plan's wave D, so the frame's words there
  // keep any such flag).
  constexpr uint32_t kSeenWords = 8;
  uint32_t seen[kSeenWords] = {};
  const auto set_seen = [&](uint32_t v, uint32_t value) {
    if (v < kSeenWords) {
      seen[v] = value;
    } else {
      guest::StoreU32(f + 592 + 4 * v, value);
    }
  };
  const auto was_seen = [&](uint32_t v) {
    return v < kSeenWords ? seen[v] : guest::LoadU32(f + 592 + 4 * v);
  };
  // Pass 0's two points and their direction, the original's frame +112
  // (the eye, w 1.0) and +96 (the target, w 1.0, then the direction): host
  // locals, read by nothing after (the host-order plan's wave A2).
  const double one = kOne;  // Lfs of G::one()
  {
    const vector_library::Vector eye{pass0.eye_x(), pass0.eye_y(), pass0.eye_z(), kOne};
    vector_library::Vector direction{pass0.target_x(), pass0.target_y(), pass0.target_z(), kOne};
    vector_library::Vec3Direction(direction, direction, eye);
  }
  // The slots' seen flags and their blocks' +8 and +12.
  for (int32_t v = 0; v < int32_t(race_scene.car_slot_count()); v++) {
    const schema::SceneModel model(SlotModel(race_scene.address, uint32_t(v)));
    set_seen(uint32_t(v), 0);
    if (model.address != 0) {
      model.set_draw_enabled(0);
      model.set_cockpit_only(0);
    }
  }
  uint64_t r3 = track_collision::RaceRacerCount();
  if (int32_t(r3) > 0) {
    const double zero = kZero;  // G::zero(), wheel_load_scale(), slip_low(), slip_high()
    const double scale = kWheelLoadScale;
    const double low = kSlipLow;
    const double high = kSlipHigh;
    for (uint32_t j = 0; int32_t(j) < int32_t(r3);) {
      const schema::MinimapRacerEntry racer(guest::LoadU32(G::racers().racers_address() + 4 * j));
      const uint32_t v = racer.vehicle_index();
      const schema::Vehicle vehicle(va::VehicleGet(v));
      const uint32_t flags = racer.flags();
      const uint32_t slot = slot_at(v).address;
      set_seen(v, 1);
      if (with_logic && (flags & 0x200) != 0 && v != 0) {
        const uint32_t index = racer.record();
        const uint32_t car = index * 3936 + G::race_data().racer_records_address();
        uint64_t pick;
        if ((flags & 0x2) != 0) {
          const uint32_t plus16 = racer.traffic_number();
          const int32_t sum = int32_t(plus16 + v + j);
          pick = uint64_t(int64_t(sum / 2));  // srawi, addze: toward zero
          VaryCar(car, int32_t(j), int32_t(v), int32_t(plus16));
        } else {
          pick = uint64_t(int64_t(int16_t(schema::Car(car).paint_pick())));
        }
        if (RemakeCarModel(call, f, scene, slot, car, pick) != 0) {
          racer.set_flags(racer.flags() & ~0x200u);
        }
      }
      const uint32_t model = SlotModel(race_scene.address, v);
      if (model != 0) {
        const schema::SceneModel scene_model(model);
        const schema::CarDrawBlock block(scene_model.draw_block_address());
        // The block's guest-order words (its head, the rims' looks and the
        // brakes' alphas, +696 to +723) found once a stretch and written in
        // place, in the same order (vector_library::GuestWords); its +8 and
        // +12 are the scene model's own fields, written through its view.
        // Each is found again after a Memcpy64, which may run the guest's.
        const auto head_words = [&] { return vector_library::GuestWords(block.head_address(), 8); };
        // The head as one doubleword (big-endian: its high word at +0).
        const auto set_head = [](const vector_library::GuestWords& head, uint64_t v) {
          head.SetU(0, uint32_t(v >> 32));
          head.SetU(4, uint32_t(v));
        };
        const auto get_head = [](const vector_library::GuestWords& head) {
          return (uint64_t(head.U(0)) << 32) | head.U(4);
        };
        // The view: hidden (mode 2), the cockpit (mode 1) or drawn.
        bool hidden = false, cockpit = false;
        if (G::viewports().split() == 0) {
          const uint32_t vflags = vehicle.car_flags();
          if ((vflags & 0x1) != 0 || (vflags & 0x80) != 0) {
            // The original copies the current stage's 80 bytes into its
            // frame (+688, Stages::Copy) and reads only their first word
            // (the stage's type), nothing else reading them: the type read
            // where the copy was.
            const uint32_t stages = G::race_data().stages_address();
            const uint32_t stage_type = va::StagesType(stages, 0xFFFFFFFFu);
            const schema::RaceData data = G::race_data();
            const int32_t mode = int32_t(data.kind());
            if (mode == 6 && int32_t(stage_type) != 1) {
              const uint32_t mask = G::followed() == 0 ? 0x80 : 0x1;
              const uint32_t now = vehicle.car_flags();
              const int32_t view = int32_t(G::viewports().first().view_mode());
              if (int32_t(mask & now) == int32_t(mask)) {
                hidden = view == 2;
                cockpit = view == 1;
              }
            } else {
              const schema::Viewports viewports = G::viewports();
              const schema::Viewport viewport =
                  (vehicle.car_flags() & 0x1) != 0 ? viewports.first() : viewports.second();
              const int32_t view = int32_t(viewport.view_mode());
              hidden = view == 2;
              cockpit = view == 1;
              if (mode == 4) {
                const schema::RacerResultsRecord record(va::RacerRecordsAt(data.results_address(), 0xFFFFFFFFu));
                const int32_t who = int32_t(record.finish());
                if ((who == 1 && (vehicle.car_flags() & 0x1) == 0) ||
                    (who == 2 && (vehicle.car_flags() & 0x80) == 0)) {
                  hidden = false;
                  cockpit = false;
                }
              }
            }
          }
        }
        if (hidden) {
          scene_model.set_draw_enabled(0);  // the block's drawn
          Memcpy64(call, f, block.world_address(),
                   va::RigidBodyMatrix(vehicle.body<schema::View>().address), 0x8215CABC);
          const vector_library::GuestWords head = head_words();
          set_head(head, 1);
          const schema::CarInput input(guest::LoadU32(kInputs + ((v << 2) & 0x3FC)));
          if ((input.flags() & 0x100) != 0) {
            set_head(head, 65);
          }
        } else {
          if (cockpit) {
            scene_model.set_cockpit_only(1);  // the block's cockpit_only
          }
          scene_model.set_draw_enabled(1);  // the block's drawn
          const schema::CarInput input(guest::LoadU32(kInputs + ((v << 2) & 0x3FC)));
          const vector_library::GuestWords head = head_words();
          set_head(head, 1);
          if ((input.flags() & 0x8) != 0) {
            set_head(head, 9);
          }
          if (vehicle.gear() == -1) {
            set_head(head, get_head(head) | 16);
          }
          if ((input.flags() & 0x100) != 0) {
            set_head(head, get_head(head) | 64);
          }
          // +696 the speed, +700, +704 the boost; +712 to +720 and the
          // vehicle's +6252 to +6260: in neither type yet.
          const vector_library::GuestWords tail(block.speed_address(), 28);
          tail.SetF(0, float(Vehicle_GetSpeedKmh(vehicle.address)));
          tail.SetF(4, float(va::VehicleFloat2224(vehicle.address)));
          tail.SetF(8, vehicle.boost());
          // The vehicle's status (+6160): +100, +96 and +92 (Stfs).
          const schema::VehicleStatusData* status =
              car_physics::HStatus(vehicle.status_address());
          tail.SetF(16, status->engine_output);  // +6260
          tail.SetF(20, status->oil_temperature);  // +6256
          tail.SetF(24, status->water_temperature);  // +6252
          Memcpy64(call, f, block.world_address(),
                   va::RigidBodyMatrix(vehicle.body<schema::View>().address), 0x8215CB90);
          // (The original's 1.0 at its frame +140, the w of the axle's
          // position at +128, is read by nothing: MultiplyTranslation builds
          // its own 1.0. Not written.)
          // The rims' looks (+596) and the brakes' alphas (+612); nothing in
          // the loop runs the guest's.
          const vector_library::GuestWords wheel_words(block.rim_looks_address(), 32);
          // The original's frame matrices and scratch, host values noted by
          // interpolation under their frame addresses: +464 and +528 (the
          // spin's and the turn's), +624 (the quaternion's), -80 (the
          // rotations' turn).
          const uint32_t id_464 = f + 464, id_528 = f + 528, id_624 = f + 624,
                         id_turn = f - 80;
          vector_library::Mat4 m464, m528, m624, turn;
          for (uint32_t k = 0; k < 4; k++) {
            // The wheel and the car data: host structs in the vehicles' array.
            const uint32_t wheel_address = vehicle.wheels_address() + schema::VehicleWheel::kSize * k;
            const schema::VehicleWheelData& wheel = *car_physics::HWheel(wheel_address);
            m528 = Identity();
            // (The original stores 1.0 at +476, +492, +508 and +524 here,
            // overwritten by the identity at +464 below: not written.)
            // The wheel's slip level and its load's square.
            const double slip = ops::Fabs(double(wheel.spin));
            const uint32_t level = slip > high ? 2 : slip > low ? 1 : 0;
            wheel_words.SetU(4 * k, level);  // the rim's look
            const schema::CarDataData& data = *car_physics::HCarData(vehicle.car_data_bits());
            double t = ops::Fdivs(double(wheel.brake_heat), double(data.brake_heat_limit));
            t = ops::Fmadds(t, scale, -one);
            t = t < zero ? zero : ops::Fmuls(t, t);
            m464 = Identity();
            wheel_words.SetF(16 + 4 * k, float(t));  // Stfs to the brake's alpha
            // The wheel's spin: identity x RotateZ by its +0.
            matrix_math::RotateZ(m464, m464, wheel.angle, turn, {id_464, id_464, id_turn});
            MultiplyInto(block.wheel_spins_address() + 64 * k, m528, id_528, m464, id_464,
                         0x8215CD18);
            // Its turn: RotateY (by +8, plus the steering for the front pair)
            // x its quaternion's matrix, then moved to its position.
            m528 = Identity();
            m624 = Identity();
            // The quaternion's words read from the wheel's host struct.
            va::QuaternionToMatrix(m624, schema::VehicleWheel(wheel_address).quaternion_address(),
                                   car_physics::HVec(wheel.quaternion_x));
            matrix_math::Multiply(m528, m624, m528, {id_528, id_624, id_528}, 0x8215CDE4);
            m464 = Identity();
            const double steer = k == 0 || k == 1 ? double(vehicle.steering_smoothed()) : zero;
            // The angle (the original's Stfs to its frame +80, read back).
            matrix_math::RotateY(m464, m464, float(ops::Fadds(double(wheel.toe), steer)), turn,
                                 {id_464, id_464, id_turn});
            matrix_math::Multiply(m528, m464, m528, {id_528, id_464, id_528}, 0x8215CE84);
            // The wheel's set-up record (96 bytes; +0 the axle's position).
            float point[3];  // its +0, +4 and +8 (host-order floats in the car data)
            std::memcpy(point,
                        reinterpret_cast<const uint8_t*>(car_physics::HCarData(vehicle.car_data_bits())) +
                            offsetof(schema::CarDataData, wheel_setups_0_0) + 96 * k,
                        sizeof(point));
            const double y = ops::Fadds(double(wheel.travel), double(point[1]));
            const double x = double(point[0]);
            const double z = double(point[2]);
            block.set_no_side_offset(1);
            // The position (the original's Stfs to its frame +128 to +136,
            // their floats; its w, +140, isn't read).
            const vector_library::Vector position{float(x), float(y), float(z), kOne};
            car_physics::MatrixMultiplyTranslation(block.wheel_turns_address() + 64 * k, m528,
                                                   id_528, position, f - 192);
          }
        }
      }
      j++;
      r3 = track_collision::RaceRacerCount();
      if (int32_t(j) >= int32_t(r3)) {
        break;
      }
    }
  }
  // The slots no racer has: their pool index released once their model is
  // done loading (or there's none).
  for (int32_t v = 0; with_logic && v < int32_t(race_scene.car_slot_count()); v++) {
    const schema::RaceCarSlot slot = slot_at(uint32_t(v));
    if (was_seen(uint32_t(v)) != 0) {
      continue;
    }
    r3 = SlotModel(race_scene.address, uint32_t(v));
    if (uint32_t(r3) != 0) {
      r3 = call(kPollLoad, {r3}, f, 0x8215CF1C);
      if (int32_t(r3) == 0) {
        continue;
      }
    }
    const uint32_t index = uint32_t(slot.pool_index());
    if (int32_t(index) == -1) {
      continue;
    }
    r3 = call(kReleaseB, {scene, 7, index}, f, 0x8215CF3C);
    slot.set_pool_index(-1);
  }
  return r3;
}

uint64_t Update(const UpdateCalls& calls, uint32_t stack, uint32_t scene) {
  ITC_NATIVE_RUNNING("sub_8215D2B0 RaceScene::Update");
  constexpr uint32_t kStart = 0x8212EDF8, kStop = 0x8212EED0, kSetSpeed = 0x8212FCC8;
  const uint32_t f = stack - 144;
  guest::StoreU32(f, stack);
  const schema::RaceScene race_scene(scene);
  LightsUpdate(race_scene.lights().address, f - kLightsFrame);
  calls.scenery_update(race_scene.scenery<schema::View>().address, scene, f);
  TickUpdate(calls.call, f, race_scene.car_slot_count_address());
  post_effects::MarkUpdated();
  uint32_t first = 0;
  {
    const schema::RaceData data = G::race_data();
    if (int32_t(data.kind()) == 6 && int32_t(data.added_count()) == 2) {
      first = G::followed() == 0 ? 1 : 0;
    }
  }
  const uint32_t a = track_zones::RacersVehicle(first);
  const uint32_t b = track_zones::RacersVehicle(1);
  uint64_t r3 = b;
  const double per = kSpeedScale;  // G::speed_scale(), 1/300
  // One followed car: its glow, its screen object started or stopped, and
  // the object's speed. `lrs`: the original's return addresses (the slot,
  // Start, Stop, SetSpeed). `object_of`: the scene's screen object it drives
  // (loaded again at each use, as the original).
  auto follow = [&](uint32_t vehicle_address, auto object_of, uint32_t effect,
                    const uint32_t (&lrs)[4]) {
    const schema::Vehicle vehicle(vehicle_address);
    const double speed = double(Vehicle_GetSpeedKmh(vehicle.address));
    const schema::PostEffect glow(post_effects::Get(effect));
    const uint32_t slot = glow.vtable().from_speed_setter();
    calls.call_f1(slot, glow.address, speed, f, lrs[0]);
    const uint8_t nitrous = vehicle.nitrous_on();
    const schema::ScreenObject object = object_of();
    if (nitrous != 0 && object.running() == 0) {
      calls.call(kStart, {object.address}, f, lrs[1]);
    } else if (nitrous == 0) {
      const schema::ScreenObject now = object_of();
      if (now.running() != 0) {
        calls.call(kStop, {now.address}, f, lrs[2]);
      }
    }
    const double strength = ops::Fmuls(double(Vehicle_GetSpeedKmh(vehicle.address)), per);
    const uint32_t target = object_of().address;
    if (screen_objects::SetSpeed(target, strength)) {
      r3 = target;
    } else {
      r3 = calls.call_f1(kSetSpeed, target, strength, f, lrs[3]);
    }
  };
  const auto first_object = [&] { return race_scene.screen_object_first(); };
  const auto second_object = [&] { return race_scene.screen_object_second(); };
  const auto race_object = [&] { return race_scene.screen_object(); };
  if (int32_t(G::race_data().kind()) == 4) {
    if (a != 0 && race_scene.screen_object_first().address != 0) {
      follow(a, first_object, 5, {0x8215D398, 0x8215D3B8, 0x8215D3D8, 0x8215D3EC});
    }
    if (b != 0 && race_scene.screen_object_second().address != 0) {
      follow(b, second_object, 9, {0x8215D428, 0x8215D448, 0x8215D468, 0x8215D514});
    }
  } else if (a != 0 && race_scene.screen_object().address != 0) {
    follow(a, race_object, 1, {0x8215D4B8, 0x8215D4D8, 0x8215D4F8, 0x8215D514});
  }
  return r3;
}

}  // namespace race_update
