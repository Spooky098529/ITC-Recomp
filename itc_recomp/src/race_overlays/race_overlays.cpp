#include "race_overlays/race_overlays.h"
#include "base/fmadds.h"

#include "guest.h"

#include "base/log.h"
#include "c_runtime/arrays.h"
#include "c_runtime/math.h"
#include "c_runtime/strings.h"
#include "frame_pacing/game_messages.h"
#include "frame_pacing/sim_step.h"
#include "frame_pacing/time_step.h"
#include "car_physics/vehicle_host.h"
#include "debug/frame_state_diff.h"
#include "hooks/lifted_call.h"
#include "hooks/vehicle.h"
#include "lifted/entries.h"
#include "lifted/functions.h"
#include "lifted/lifted.h"
#include "memory/c_runtime_heap.h"
#include "memory/heap.h"
#include "memory/owner_fields.h"
#include "race_overlays/updates.h"
#include "sprites/sprites.h"
#include "sprites/world_sprites.h"
#include "schema/camera_modes.h"
#include "schema/cameras.h"
#include "schema/car_models.h"
#include "schema/car_physics.h"
#include "schema/collision.h"
#include "schema/collision_world.h"
#include "schema/load_poll.h"
#include "schema/race_overlays.h"
#include "schema/race_setup.h"
#include "schema/race_states.h"
#include "schema/scene_models.h"
#include "schema/vehicle.h"
#include "schema/vehicle_accessors.h"
#include "vehicle_accessors/vectors.h"
#include "vehicle_accessors/vehicle_accessors.h"

#include "base/flags.h"
#include "base/float_mode.h"
#include <simde/x86/sse4.1.h>

#include <chrono>
#include <format>

ITC_FLAG_DECLARE(bool, car_light_trails);
ITC_FLAG_BOOL(log_overlay_records, false, "ITC",
              "Once a second: the race overlays' records by kind (trails, smoke, sparks, "
              "particles B and C, light and model sprites, markers), with their live counts");

#include <algorithm>
#include <bit>
#include <climits>
#include <cstddef>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <initializer_list>

namespace race_overlays {

using G = schema::RaceOverlaysGlobals;

schema::ParticlesCData* ParticlesCOf(uint32_t handle) {
  schema::ParticlesCData* c = schema::ParticlesC(handle).direct();
  if (c == nullptr) [[unlikely]] {
    ITC_LOG_ERROR("race overlays: {:08X} is no ParticlesC host object", handle);
    std::abort();
  }
  return c;
}

namespace {

// ParticlesC's entries (the host struct's bytes laid out as its entries).
schema::ParticlesCEntryData* ParticlesCEntries(schema::ParticlesCData* c) {
  static_assert(sizeof(c->entries) == kParticlesCSlots * sizeof(schema::ParticlesCEntryData));
  return reinterpret_cast<schema::ParticlesCEntryData*>(c->entries);
}

constexpr uint32_t kWheelBytes = schema::VehicleWheel::kSize;

// A word of the car overlays' (a host object since E5 step 4) at `at`, one
// of its fields' addresses (an interior handle): through the view, as the
// guest's bytes give it (its pointer arrays and rate accumulators are bytes
// fields in guest order).
// A word wholly inside those bytes fields (views +4, trails to
// particles_b +148 to +376, particles_c and model_sprites +380 to +432,
// unknown_480 and smoke_rates +480 to +720): with the host struct at hand,
// its 4 bytes there swapped, which is what the layout's overlay load gives
// for bytes in the guest's order, without looking the offset up. Anything
// else (a view slot past 24, a named field) through the overlay as before.
bool InGuestOrderBytes(uint32_t offset) {
  return (offset >= 4 && offset <= 100) || (offset >= 148 && offset <= 372) ||
         (offset >= 380 && offset <= 428) || (offset >= 480 && offset <= 716);
}
uint32_t LoadWord(const schema::CarOverlays& o, uint32_t at) {
  const uint32_t offset = at - o.address;
  if (InGuestOrderBytes(offset)) [[likely]] {
    if (const schema::CarOverlaysData* d = o.direct()) [[likely]] {
      uint32_t word;
      std::memcpy(&word, reinterpret_cast<const uint8_t*>(d) + offset, 4);
      return __builtin_bswap32(word);
    }
  }
  return uint32_t(o.load_at(offset, 4));
}
void StoreWord(const schema::CarOverlays& o, uint32_t at, uint32_t v) {
  o.store_at(at - o.address, 4, v);
}

uint32_t Vehicle(uint32_t view) {
  return schema::OverlayView(view).vehicle();
}

// The vehicle's car data (constructed in place at its +3376).
schema::CarData CarData(uint32_t view) {
  return schema::CarData(schema::Vehicle(Vehicle(view)).car_data_block_address());
}

// The vehicle's status (embedded at its +6160).
schema::VehicleStatus Status(uint32_t view) {
  return schema::VehicleStatus(schema::Vehicle(Vehicle(view)).status_address());
}

// The records embedded in the view's vehicle as host structs, found in the
// vehicles' array (car_physics/vehicle_host.h), or nullptr for anything that
// isn't one of the vehicles (then read through the record's view as before).
uint32_t WheelAddress(uint32_t view, uint32_t wheel) {
  return schema::Vehicle(Vehicle(view)).wheels_address() + kWheelBytes * wheel;
}
const schema::VehicleWheelData* HostWheel(uint32_t address) {
  return car_physics::TryInVehicle<schema::VehicleWheelData>(address);
}
const schema::CarDataData* HostCarData(uint32_t view) {
  return car_physics::TryInVehicle<schema::CarDataData>(CarData(view).address);
}
const schema::VehicleStatusData* HostStatus(uint32_t view) {
  return car_physics::TryInVehicle<schema::VehicleStatusData>(Status(view).address);
}

// The view's vehicle's host struct (one of the vehicles' array), or nullptr
// for anything else (then read by address as before).
const schema::VehicleData* HostVehicle(uint32_t view) {
  return car_physics::TryInVehicle<schema::VehicleData>(Vehicle(view));
}
// `width` bytes at `offset` in a vehicle's host struct as a load by address
// gives them (memory::RawHandleLoad: the vehicle's layout's overlay), with
// the layout's bytes classed inline (owner_fields): a lone field of that
// width in the host's order, bytes no field covers in the guest's, anything
// else through the overlay itself. Whatever order the track positions are
// kept in, the same bits.
uint64_t VehicleLoad(const schema::VehicleData* h, uint32_t offset, uint32_t width) {
  const auto* p = reinterpret_cast<const uint8_t*>(h);
  const owner_fields::Classes& c = owner_fields::ClassesFor(schema::kVehicleLayout);
  if (c.At(offset) == width) {
    uint64_t v = 0;
    std::memcpy(&v, p + offset, width);
    return v;
  }
  bool guest_order = true;
  for (uint32_t i = 0; i < width; i++) {
    guest_order = guest_order && c.At(offset + i) == 0;
  }
  if (guest_order) {
    return owner_fields::LoadBig(p + offset, width);
  }
  return memory::LoadOverlay(p, schema::kVehicleLayout, offset, width);
}
// A wheel's track position record's offset in the vehicle (+5328 + 96 x
// wheel: what Vehicle::WheelContact returns).
constexpr uint32_t TrackPositionOffset(uint32_t wheel) {
  return 5328 + schema::TrackPosition::kSize * wheel;
}

// A wheel's contact position (Vehicle::WheelContact's record + 16, what
// OverlayView::WheelContact returns): its address, and its vehicle's host
// struct when it's one of the vehicles (else nullptr: read by address).
struct ContactPoint {
  uint32_t address;
  const schema::VehicleData* h;
  uint32_t offset;  // the contact's offset in the vehicle
  // The word at address + `at` (`at` from -15 to 15: lvx's rounding down
  // stays inside the wheel's track positions).
  uint32_t Word(int32_t at) const {
    return h ? uint32_t(VehicleLoad(h, offset + uint32_t(at), 4))
             : guest::LoadU32(address + uint32_t(at));
  }
  float Float(uint32_t k) const { return std::bit_cast<float>(Word(int32_t(4 * k))); }
};
ContactPoint WheelContactPoint(uint32_t view, uint32_t wheel) {
  const uint32_t address = WheelContact(view, wheel);
  const schema::VehicleData* h = wheel < 4 ? HostVehicle(view) : nullptr;
  return {address, h, TrackPositionOffset(wheel < 4 ? wheel : 0) + 16};
}

// The wheel's surface halfword (the track position's +80) as guest::LoadU16
// gives it.
uint16_t WheelSurfaceBits(uint32_t view, uint32_t wheel) {
  if (wheel < 4) [[likely]] {
    if (const schema::VehicleData* h = HostVehicle(view)) [[likely]] {
      return uint16_t(VehicleLoad(h, TrackPositionOffset(wheel) + 80, 2));
    }
  }
  return guest::LoadU16(vehicle_accessors::VehicleWheelContact(Vehicle(view), wheel) + 80);
}

// `count` words stored at `out` as StoreWords would: the out buffers of the
// body and model point copies are their callers' stack frames (heap pages),
// translated inline here so the hot calls from the overlays' updates skip
// the out-of-line StoreWords; anything else through StoreWords as before.
[[gnu::always_inline]] inline void StoreOut(uint32_t out, uint32_t count,
                                            const uint32_t* words) {
  if (uint8_t* p = guest::PlainRange(out, 4 * count)) [[likely]] {
    for (uint32_t i = 0; i < count; i++) {
      guest::StoreU32At(p + 4 * i, words[i]);
    }
    return;
  }
  guest::StoreWords(out, count, words);
}

// A wheel's counters (the car overlays' +432 + 12 x wheel, embedded, so the
// wheel view's own direct() fails and each access goes through the owner's
// layout out of line): with the car overlays' host struct at hand, read and
// written there, which is what the owner's layout does for these lone
// host-order words; else through the view as before. Each access still reads
// or writes the struct, so the order of the stores is the same.
struct WheelCounters {
  schema::CarOverlaysWheel view;
  uint8_t* w;  // the wheel's 12 bytes in the host struct, or nullptr
  uint32_t Get(uint32_t offset) const {
    uint32_t v;
    std::memcpy(&v, w + offset, 4);
    return v;
  }
  void Set(uint32_t offset, uint32_t v) const { std::memcpy(w + offset, &v, 4); }
  uint32_t trail_counter() const {
    return w ? Get(offsetof(schema::CarOverlaysWheelData, trail_counter))
             : view.trail_counter();
  }
  void set_trail_counter(uint32_t v) const {
    if (w) {
      Set(offsetof(schema::CarOverlaysWheelData, trail_counter), v);
    } else {
      view.set_trail_counter(v);
    }
  }
  uint32_t trail_added() const {
    return w ? Get(offsetof(schema::CarOverlaysWheelData, trail_added)) : view.trail_added();
  }
  void set_trail_added(uint32_t v) const {
    if (w) {
      Set(offsetof(schema::CarOverlaysWheelData, trail_added), v);
    } else {
      view.set_trail_added(v);
    }
  }
  uint32_t smoke_counter() const {
    return w ? Get(offsetof(schema::CarOverlaysWheelData, smoke_counter))
             : view.smoke_counter();
  }
  void set_smoke_counter(uint32_t v) const {
    if (w) {
      Set(offsetof(schema::CarOverlaysWheelData, smoke_counter), v);
    } else {
      view.set_smoke_counter(v);
    }
  }
};
WheelCounters Counters(const schema::CarOverlays& self, schema::CarOverlaysData* own,
                       uint32_t wheel) {
  return {self.wheels(wheel),
          own ? own->wheels + schema::CarOverlaysWheel::kSize * wheel : nullptr};
}

}  // namespace

uint32_t View(uint32_t overlays, uint32_t slot) {
  ITC_NATIVE_RUNNING("sub_82126550 CarOverlays::View");
  if (slot == 25) {
    return 0;
  }
  const schema::CarOverlays self(overlays);
  return LoadWord(self, self.views_address() + 4 * slot);
}

uint32_t ViewportEntry(uint32_t index) {
  ITC_NATIVE_RUNNING("sub_821264A8 CarOverlays::ViewportEntry");
  return G::viewport_entries_address() + 12 * index;
}

float SpeedKmh(uint32_t view) {
  ITC_NATIVE_RUNNING("sub_821268C0 OverlayView::SpeedKmh");
  return Vehicle_GetSpeedKmh(Vehicle(view));
}

float WheelSpin(uint32_t view, uint32_t wheel) {
  ITC_NATIVE_RUNNING("sub_821268F0 OverlayView::WheelSpin");
  const uint32_t at = WheelAddress(view, wheel);
  if (const schema::VehicleWheelData* w = HostWheel(at)) [[likely]] {
    return w->spin;
  }
  return schema::VehicleWheel(at).spin();
}

float WheelValue512(uint32_t view, uint32_t wheel) {
  ITC_NATIVE_RUNNING("sub_82126908 OverlayView::WheelValue512");
  const uint32_t at = WheelAddress(view, wheel);
  if (const schema::VehicleWheelData* w = HostWheel(at)) [[likely]] {
    return w->ground_distance;
  }
  return schema::VehicleWheel(at).ground_distance();
}

float AxleValue3764(uint32_t view, uint32_t wheel) {
  ITC_NATIVE_RUNNING("sub_82126920 OverlayView::AxleValue3764");
  if (wheel < 2) {
    const uint32_t at = CarData(view).front_axle_address();
    if (const auto* a = car_physics::TryInVehicle<schema::CarDataAxleData>(at)) [[likely]] {
      return a->radius;
    }
    return schema::CarDataAxle(at).radius();
  }
  if (wheel < 4) {
    const uint32_t at = CarData(view).rear_axle_address();
    if (const auto* a = car_physics::TryInVehicle<schema::CarDataAxleData>(at)) [[likely]] {
      return a->radius;
    }
    return schema::CarDataAxle(at).radius();
  }
  return G::zero();
}

float AxleValue3384(uint32_t view, uint32_t wheel) {
  ITC_NATIVE_RUNNING("sub_82126958 OverlayView::AxleValue3384");
  float value;
  if (wheel < 2) {
    const schema::CarDataData* d = HostCarData(view);
    value = d ? d->front_track : CarData(view).front_track();
  } else if (wheel < 4) {
    const schema::CarDataData* d = HostCarData(view);
    value = d ? d->rear_track : CarData(view).rear_track();
  } else {
    value = G::zero();
  }
  // fmuls: the product of the two singles (as doubles), rounded to single.
  return float(double(value) * double(G::axle_scale()));
}

uint32_t WheelOnGround(uint32_t view, uint32_t wheel) {
  ITC_NATIVE_RUNNING("sub_82126998 OverlayView::WheelOnGround");
  const uint32_t at = WheelAddress(view, wheel);
  if (const schema::VehicleWheelData* w = HostWheel(at)) [[likely]] {
    return w->on_ground;
  }
  return schema::VehicleWheel(at).on_ground();
}

uint32_t VehicleByte2504(uint32_t view) {
  ITC_NATIVE_RUNNING("sub_82126A80 OverlayView::VehicleByte2504");
  return schema::Vehicle(Vehicle(view)).backfire();
}

uint32_t VehicleWord2252(uint32_t view) {
  ITC_NATIVE_RUNNING("sub_82126AA0 OverlayView::VehicleWord2252");
  return uint32_t(schema::Vehicle(Vehicle(view)).gear());
}

uint32_t VehicleWord340(uint32_t view) {
  ITC_NATIVE_RUNNING("sub_82126AB0 OverlayView::VehicleWord340");
  return schema::Vehicle(Vehicle(view)).collision_object();
}

float VehicleFloat6256(uint32_t view) {
  ITC_NATIVE_RUNNING("sub_82126AC0 OverlayView::VehicleFloat6256");
  if (const schema::VehicleStatusData* st = HostStatus(view)) [[likely]] {
    return st->oil_temperature;
  }
  return Status(view).oil_temperature();
}

float VehicleFloat6252(uint32_t view) {
  ITC_NATIVE_RUNNING("sub_82126AD0 OverlayView::VehicleFloat6252");
  if (const schema::VehicleStatusData* st = HostStatus(view)) [[likely]] {
    return st->water_temperature;
  }
  return Status(view).water_temperature();
}

uint32_t RaceMode() {
  ITC_NATIVE_RUNNING("sub_82126D18 RaceOverlays::RaceMode");
  return schema::RaceData(G::race_data()).race_mode();
}

uint32_t RacerFlags(uint32_t view) {
  ITC_NATIVE_RUNNING("sub_82127178 OverlayView::RacerFlags");
  const uint32_t racer = schema::Vehicle(Vehicle(view)).car();
  return schema::Car(racer).flags();
}

int32_t RacerId(uint32_t view) {
  ITC_NATIVE_RUNNING("sub_82126AE0 OverlayView::RacerId");
  const uint32_t records = schema::RaceData(G::race_data()).racer_records_address();
  const uint32_t racer = schema::Vehicle(Vehicle(view)).car();
  for (uint32_t i = 0; i < 93; i++) {
    const schema::Car record(records + schema::Car::kSize * i);
    if (record.address == racer) {
      return int32_t(record.item_id());
    }
  }
  return -1;
}

}  // namespace race_overlays

namespace race_overlays {

namespace {

// lfs then stfs of one word: the bits as they are (the translated code's
// float to double and back folds away, signaling NaNs included).
void CopyFloat(uint32_t from, uint32_t to) {
  guest::StoreU32(to, guest::LoadU32(from));
}

void CopyVector(uint32_t from, uint32_t to) {
  for (uint32_t i = 0; i < 16; i += 4) {
    CopyFloat(from + i, to + i);
  }
}

// The addresses of `count` consecutive words from `table`, stored from `to`.
void StoreEntries(uint32_t to, uint32_t table, uint32_t count) {
  for (uint32_t i = 0; i < count; i++) {
    guest::StoreU32(to + 4 * i, table + 4 * i);
  }
}

}  // namespace

void SmokeSetVelocity(uint32_t smoke, uint32_t vector) {
  ITC_NATIVE_RUNNING("sub_8212A840 Smoke::SetVelocity");
  CopyVector(vector, schema::Smoke(smoke).velocity_address());
}

void SmokeSetRegion(uint32_t smoke, uint32_t a, uint32_t b, uint32_t mode) {
  ITC_NATIVE_RUNNING("sub_8212A998 Smoke::SetRegion");
  const schema::Smoke s(smoke);
  CopyVector(a, s.region_front_address());
  CopyVector(b, s.region_rear_address());
  s.set_region_on(mode);
}

void ParticlesBSetPosition(uint32_t effect, uint32_t position) {
  ITC_NATIVE_RUNNING("sub_8212BA70 ParticlesB::SetPosition");
  CopyVector(position, schema::ParticlesB(effect).position_address());
}

void ParticlesCSetPosition(schema::ParticlesCData* c, const float position[4], double speed) {
  ITC_NATIVE_RUNNING("sub_8212C6A8 ParticlesC::SetPosition");
  c->position_x = position[0];
  c->position_y = position[1];
  c->position_z = position[2];
  c->position_w = position[3];
  c->speed = float(speed);
}

void SparksSetPosition(uint32_t sparks, uint32_t position) {
  ITC_NATIVE_RUNNING("sub_8212DF90 Sparks::SetPosition");
  CopyVector(position, schema::Sparks(sparks).position_address());
}

void TrailSetLastPosition(uint32_t trail, uint32_t position) {
  ITC_NATIVE_RUNNING("sub_821299D8 Trail::SetLastPosition");
  CopyVector(position, schema::Trail(trail).last_position_address());
}

void MarkerSetCameraPosition(uint32_t marker, uint32_t position) {
  ITC_NATIVE_RUNNING("sub_8212CE18 Marker::SetCameraPosition");
  CopyVector(position, schema::Marker(marker).camera_position_address());
}

void LightSpriteSetPosition(uint32_t sprite, uint32_t position) {
  ITC_NATIVE_RUNNING("sub_8211EBE0 LightSprite::SetPosition");
  const schema::OverlaySpriteEntry entry(schema::LightSprite(sprite).sprite_address());
  if (entry.shown() == 0) {
    return;
  }
  CopyVector(position, entry.position_address());
}

void ModelSpritePlaceHidden(uint32_t sprite, uint32_t position) {
  ITC_NATIVE_RUNNING("sub_82121560 ModelSprite::PlaceHidden");
  const schema::OverlaySpriteEntry entry(schema::ModelSprite(sprite).sprite_address());
  CopyVector(position, entry.position_address());
  entry.set_kind(0);
}

void SetTextures104(uint32_t overlay, uint32_t value) {
  ITC_NATIVE_RUNNING("sub_8212C0E0 Overlay::SetTextures104");
  schema::Overlay(overlay).set_textures(value);
}

void SetTextures108(uint32_t overlay, uint32_t value) {
  ITC_NATIVE_RUNNING("sub_8212D6D8 Overlay::SetTextures108");
  schema::Overlay(overlay).set_textures_108(value);
}

void MarkerSetTextures(uint32_t marker, uint32_t table) {
  ITC_NATIVE_RUNNING("sub_8212CC10 Marker::SetTextures");
  StoreEntries(schema::Marker(marker).textures_address(), table, 4);
}

void LightSpriteSetTextures(uint32_t sprite, uint32_t table) {
  ITC_NATIVE_RUNNING("sub_8211E9C8 LightSprite::SetTextures");
  StoreEntries(schema::LightSprite(sprite).textures_address(), table, 9);
}

void ModelSpriteSetTextures(uint32_t sprite, uint32_t table) {
  ITC_NATIVE_RUNNING("sub_8211F408 ModelSprite::SetTextures");
  StoreEntries(schema::ModelSprite(sprite).textures_address(), table, 25);

}

}  // namespace race_overlays

namespace race_overlays {

namespace {
}  // namespace

uint32_t Rand() {
  ITC_NATIVE_RUNNING("sub_82293568 rand");
  const uint32_t seed =
      uint32_t(int64_t(int32_t(G::rand_seed())) * 1103515245 + 12345);
  G::set_rand_seed(seed);
  return (seed >> 16) & 0x7FFF;
}

float RandomRange(double low, double high, uint32_t* drawn) {
  ITC_NATIVE_RUNNING("sub_8211F118 RandomRange");
  const uint32_t r = Rand();
  if (drawn) {
    *drawn = r;
  }
  const double range = double(float(high - low));
  const double scale = double(G::rand_scale());
  const double value = double(float(double(int64_t(int32_t(r)))));
  const double scaled = double(float(range * value));
  return float(base::Fma(scaled, scale, low));
}

}  // namespace race_overlays

namespace race_overlays {

namespace {

// fctiwz as the translated code does it: NaN gives 0x80000000, values from
// INT_MAX up INT_MAX, the rest truncated (0x80000000 below INT_MIN).
int32_t Fctiwz(double value) {
  if (std::isnan(value)) {
    return INT32_MIN;
  }
  if (value >= double(INT32_MAX)) {
    return INT32_MAX;
  }
  return simde_mm_cvttsd_si32(simde_mm_set_sd(value));
}

}  // namespace

uint32_t MarkerSet(uint32_t marker, uint32_t position, double distance,
                   uint32_t mode, uint32_t kind) {
  ITC_NATIVE_RUNNING("sub_8212CCE0 Marker::Set");
  const schema::Marker m(marker);
  const schema::OverlaySpriteEntry sprite(m.sprite_address());
  const schema::OverlayParams table = m.params();
  CopyVector(position, sprite.position_address());
  const float zero = G::zero();
  m.set_view_mode(mode);
  m.set_facing(distance == double(zero) ? 1 : 0);
  if (m.facing() == 1) {
    CopyFloat(table.size_address(), sprite.size_address());
  } else {
    const double slope = G::marker_slope();
    const double most = G::marker_most_size();
    const double one = G::one();
    const double least = G::marker_least_size();
    // fnmsubs, then fmadds: one - distance x slope, times the most, plus
    // the least, each rounded to single.
    double size = double(float(-base::Fma(distance, slope, -one)));
    size = double(float(base::Fma(size, most, least)));
    sprite.set_size(float(size));
    if (size < least) {
      sprite.set_size(zero);
    }
    if (double(sprite.size()) > most) {
      sprite.set_size(float(most));
    }
  }
  sprite.set_kind(kind <= 3 ? kind : 0);
  if (sprite.shown() != 0) {
    return 1;
  }
  sprite.set_shown(1);
  const float alpha = table.alpha();
  sprite.set_alpha(alpha);
  const int32_t alpha_int = Fctiwz(double(alpha));
  sprite.set_life(table.life());
  sprite.set_red(255);
  sprite.set_green(255);
  sprite.set_blue(255);
  sprite.set_alpha_int(uint32_t(alpha_int));
  return 1;
}

void MarkerUpdate(uint32_t marker) {
  ITC_NATIVE_RUNNING("sub_8212CBE0 Marker::Update");
  const schema::Marker m(marker);
  const schema::OverlaySpriteEntry sprite(m.sprite_address());
  if (sprite.shown() == 0) {
    return;
  }
  const uint32_t age = sprite.life() + 1;
  sprite.set_life(age);
  if (int32_t(age) < 0) {
    sprite.set_life(0);
  }
}

}  // namespace race_overlays

namespace race_overlays {

namespace {

// The point `index` (128 bytes each, from +128).
schema::TrailPoint TrailPointAt(uint32_t trail, uint32_t index) {
  return schema::TrailPoint(schema::Trail(trail).points_address() + (index << 7));
}

// The index after `index`, modulo the capacity (divw then the remainder, as
// the original).
uint32_t TrailNext(int32_t index, int32_t capacity) {
  return uint32_t(index - (index / capacity) * capacity);
}

}  // namespace

bool TrailUpdate(uint32_t trail) {
  ITC_NATIVE_RUNNING("sub_821292E8 Trail::Update");
  const schema::Trail t(trail);
  const int32_t capacity = int32_t(t.capacity());
  if (capacity == 0 || capacity == -1) {
    return false;
  }
  const schema::OverlayParams table = t.params();
  int32_t left = int32_t(t.count());
  if (left == 0) {
    return true;
  }
  uint32_t index = t.oldest();
  schema::TrailPoint point = TrailPointAt(trail, index);
  if (int32_t(point.age()) <= 0) {
    point.set_state(0);
    point.set_shown(0);
    const int32_t start = int32_t(t.oldest() + 1);
    const uint32_t count = t.count() - 1;
    // The capacity again, as the original reloads it (no point's fields
    // reach +104, so it's the one checked above).
    const int32_t size = int32_t(t.capacity());
    t.set_count(count);
    index = TrailNext(start, size);
    t.set_oldest(index);
    left = int32_t(count);
    if (left != 0) {
      point = TrailPointAt(trail, index);
      point.set_state(1);
    }
  }
  if (left <= 0) {
    return true;
  }
  const double zero = G::zero();
  const double one = G::one();
  while (true) {
    int32_t age = int32_t(point.age() - 1);
    point.set_age(uint32_t(age));
    if (age < 0) {
      point.set_age(0);
    }
    const uint32_t now = point.age();
    if (table.life() - now > 1) {
      point.set_shown(1);
    }
    const uint32_t fade = table.fade_ticks();
    const float full = point.full_width();
    if (fade > now) {
      const double ticks = double(float(double(int64_t(fade))));
      const double aged = double(float(double(int64_t(int32_t(now)))));
      double width = double(float(one / ticks));
      width = double(float(width * aged));
      width = double(float(width * double(full)));
      point.set_width(float(width));
    } else {
      point.set_width(full);
    }
    if (double(point.width()) < zero) {
      point.set_width(float(zero));
    }
    if (double(full) < double(point.width())) {
      point.set_width(full);
    }
    point.set_width_int(uint32_t(Fctiwz(double(point.width()))));
    left--;
    const int32_t next = int32_t(index + 1);
    const int32_t size = int32_t(t.capacity());
    index = TrailNext(next, size);
    point = TrailPointAt(trail, index);
    if (left <= 0) {
      return true;
    }
  }
}

}  // namespace race_overlays

namespace race_overlays {

uint32_t ModelSpriteKind(int32_t racer) {
  ITC_NATIVE_RUNNING("sub_82123188 CarOverlays::ModelSpriteKind");
  switch (racer) {
    case 382:
    case 392:
    case 393:
    case 394:
    case 397:
      return 6;
    case 391:
      return 4;
    case 357:
    case 395:
    case 396:
    case 399:
      return 1;
    case 398:
      return 5;
    default:
      return 0;
  }
}

uint32_t ModelSpriteEntry(uint32_t kind, uint32_t index) {
  ITC_NATIVE_RUNNING("sub_8211F300 ModelSprite::Entry");
  uint32_t table;
  switch (kind) {
    case 1:
      table = G::model_sprite_kind1_address();
      break;
    case 2:
      table = G::model_sprite_kind2_address();
      break;
    case 3:
    case 4:
    case 5:
      table = G::model_sprite_kind345_address();
      break;
    case 6:
      table = G::model_sprite_kind6_address();
      break;
    case 7:
      table = G::model_sprite_kind7_address();
      break;
    case 8:
      table = G::model_sprite_kind8_address();
      break;
    default:
      table = G::model_sprite_other_address();
      break;
  }
  if (index > 8) {
    return 0;
  }
  return guest::LoadU32(table + 4 * index);
}

}  // namespace race_overlays

namespace race_overlays {

namespace {

uint64_t LoadU64(uint32_t address) {
  return guest::LoadU64(address);
}

void StoreU64(uint32_t address, uint64_t value) {
  guest::StoreU64(address, value);
}

// fsubs on two singles from guest memory: the difference of the two as
// doubles, rounded to single.
float Difference(double a, double b) {
  return float(a - b);
}

}  // namespace

uint32_t ParticlesCEmit(schema::ParticlesCData* c, const float position[4]) {
  ITC_NATIVE_RUNNING("sub_8212C1C0 ParticlesC::Emit");
  if (!(c->capacity > c->count)) {
    return 0;
  }
  const schema::OverlayParams table(c->params);
  const float one = std::bit_cast<float>(guest::LoadU32(G::one_address()));
  schema::ParticlesCEntryData& entry = ParticlesCEntries(c)[c->newest];
  entry.position_x = position[0];
  entry.position_y = position[1];
  entry.position_z = position[2];
  entry.position_w = position[3];
  entry.origin_x = c->position_x;
  entry.origin_y = c->position_y;
  entry.origin_z = c->position_z;
  entry.origin_w = c->position_w;
  entry.velocity_x = Difference(position[0], c->position_x);
  entry.velocity_y = Difference(position[1], c->position_y);
  entry.velocity_z = Difference(position[2], c->position_z);
  entry.velocity_w = one;
  entry.life = table.life();
  entry.size = std::bit_cast<float>(guest::LoadU32(table.size_address()));
  entry.unknown_112 = 0;
  entry.alpha = std::bit_cast<float>(guest::LoadU32(table.alpha_address()));
  entry.shown = 1;
  entry.green = 0;
  entry.blue = 0;
  entry.red = 255;
  entry.alpha_int = uint32_t(Fctiwz(double(entry.alpha)));
  // The head moves on (modulo the capacity, which is above the count, so
  // not 0) and the count goes up.
  c->count++;
  c->newest = (c->newest + 1) % c->capacity;
  return 1;
}

}  // namespace race_overlays

namespace race_overlays {

namespace {

using Fpscr = ::base::FloatMode;

// A guest vector as the translated code holds it (word 0 in the top lane),
// from four words.
simde__m128 VectorOf(uint32_t w0, uint32_t w1, uint32_t w2, uint32_t w3) {
  return simde_mm_castsi128_ps(
      simde_mm_set_epi32(int32_t(w0), int32_t(w1), int32_t(w2), int32_t(w3)));
}

// The vector unit's flush-to-zero around vector work: the control word set
// to `flushing`, `work(in...)` run, `csr` put back. Compiler barriers
// (vector_library::PinInMode, as the vector library's since ee810a9) keep
// the inputs computed before the window and the work inside it: the
// compiler doesn't know the control word writes change how SSE rounds, and
// ThinLTO had moved Smoke::InRegion's second dpps past the restore
// (2026-10-24, found by its "tiny values" harness group).
template <typename Work, typename... In>
simde__m128 Flushing(uint32_t csr, uint32_t flushing, Work work, In... in) {
  vector_library::PinInMode(in...);
  Fpscr::setcsr(flushing);
  vector_library::PinInMode(in...);
  simde__m128 out = work(in...);
  vector_library::PinInMode(out);
  Fpscr::setcsr(csr);
  return out;
}

simde__m128 Mul(simde__m128 a, simde__m128 b) {
  return simde_mm_mul_ps(a, b);
}
simde__m128 Add(simde__m128 a, simde__m128 b) {
  return simde_mm_add_ps(a, b);
}
simde__m128 Sub(simde__m128 a, simde__m128 b) {
  return simde_mm_sub_ps(a, b);
}
simde__m128 Dot3(simde__m128 a, simde__m128 b) {
  return simde_mm_dp_ps(a, b, 0xEF);
}

// lvx: the 16 bytes at `address` rounded down to 16, as the translated code
// loads them.
simde__m128 LoadVector(uint32_t address) {
  const uint32_t at = address & ~0xFu;
  return VectorOf(guest::LoadU32(at), guest::LoadU32(at + 4),
                  guest::LoadU32(at + 8), guest::LoadU32(at + 12));
}

// Word `i` (0-3) of a vector held as above, as its bits.
uint32_t WordOf(simde__m128 v, int i) {
  alignas(16) uint32_t lanes[4];
  simde_mm_store_si128(reinterpret_cast<simde__m128i*>(lanes), simde_mm_castps_si128(v));
  return lanes[3 - i];
}

// vaddfp a, b with the first operand's NaN kept where both are NaNs (as
// the Xenon does): the sum, except that lanes where `a` is a NaN get `a`
// quieted. addps passes on its first operand's NaN, but the compiler may
// swap the operands of an addition: in this build the translated
// Smoke::Emit keeps vA first, while the translated Sparks::UpdateStreak and
// Sparks::Emit have theirs swapped (seen in the disassembly), so
// Sparks::UpdateStreak uses a plain addps, which matches it as built, and
// Sparks::Emit's step names the operands it keeps (MulKeepingFirstNaN, then
// this with the product first), since the flush-to-zero barriers changed
// the order the compiler picked for its plain mulps.
simde__m128 AddKeepingFirstNaN(simde__m128 a, simde__m128 b) {
  const simde__m128 sum = simde_mm_add_ps(a, b);
  const simde__m128 a_nan = simde_mm_cmpunord_ps(a, a);
  const simde__m128 quieted =
      simde_mm_or_ps(a, simde_mm_castsi128_ps(simde_mm_set1_epi32(0x00400000)));
  return simde_mm_blendv_ps(sum, quieted, a_nan);
}

// mulps with `a` as its first operand, whatever order the compiler picks:
// the product, except that lanes where `a` is a NaN get `a` quieted.
simde__m128 MulKeepingFirstNaN(simde__m128 a, simde__m128 b) {
  const simde__m128 product = simde_mm_mul_ps(a, b);
  const simde__m128 a_nan = simde_mm_cmpunord_ps(a, a);
  const simde__m128 quieted =
      simde_mm_or_ps(a, simde_mm_castsi128_ps(simde_mm_set1_epi32(0x00400000)));
  return simde_mm_blendv_ps(product, quieted, a_nan);
}

// The original's vector length, with flush-to-zero on (the caller's job):
// the squared length of x, y and z (vmsum3fp128, dpps with mask 0xEF), its
// reciprocal square root as 1/sqrt and one Newton step (vrsqrtefp,
// vnmsubfp, vmaddfp), times the squared length; the squared length itself
// where it's 0.
simde__m128 Length(simde__m128 v) {
  const simde__m128 half = simde_mm_set1_ps(0.5f);
  const simde__m128 sign = simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000)));
  const simde__m128 squared = simde_mm_dp_ps(v, v, 0xEF);
  const simde__m128 estimate = simde_mm_div_ps(simde_mm_set1_ps(1), simde_mm_sqrt_ps(squared));
  const simde__m128 half_squared = simde_mm_mul_ps(squared, half);
  const simde__m128 zero = simde_mm_cmpeq_ps(squared, simde_mm_setzero_ps());
  const simde__m128 estimate_squared = simde_mm_mul_ps(estimate, estimate);
  const simde__m128 step = simde_mm_xor_ps(
      simde_mm_sub_ps(simde_mm_mul_ps(half_squared, estimate_squared), half), sign);
  const simde__m128 inverse =
      simde_mm_add_ps(simde_mm_mul_ps(estimate, step), estimate);
  const simde__m128 length = simde_mm_mul_ps(squared, inverse);
  return simde_mm_or_ps(simde_mm_andnot_ps(zero, length), simde_mm_and_ps(zero, squared));
}

}  // namespace

bool TrailAddPoint(uint32_t trail, uint32_t position, double speed, double width,
                   const uint32_t direction[4], uint32_t state, uint32_t value,
                   uint32_t* result) {
  ITC_NATIVE_RUNNING("sub_82129598 Trail::AddPoint");
  const schema::Trail t(trail);
  const int32_t capacity = int32_t(t.capacity());
  if (capacity == 0 || capacity == -1) {
    return false;
  }
  *result = 0;
  const schema::OverlayParams table = t.params();
  const int32_t count = int32_t(t.count());
  if (!(capacity > count) || state == 0) {
    return true;
  }
  const uint32_t last = t.last_position_address();
  const uint32_t x = guest::LoadU32(position + 0);
  const uint32_t one = guest::LoadU32(G::one_address());
  const uint32_t zero = guest::LoadU32(G::zero_address());
  const uint32_t csr = Fpscr::getcsr();
  const uint32_t flushing = csr | uint32_t(Fpscr::FlushMask);

  // Away from the last position: the length of the difference isn't 0.0.
  {
    const float dx = Difference(std::bit_cast<float>(x), guest::LoadFloat(last + 0));
    const float dy = Difference(guest::LoadFloat(position + 4),
                                guest::LoadFloat(last + 4));
    const float dz = Difference(guest::LoadFloat(position + 8),
                                guest::LoadFloat(last + 8));
    const simde__m128 moved = VectorOf(std::bit_cast<uint32_t>(dx), std::bit_cast<uint32_t>(dy),
                                       std::bit_cast<uint32_t>(dz), one);
    const simde__m128 length = Flushing(csr, flushing, Length, moved);
    if (double(std::bit_cast<float>(WordOf(length, 0))) == double(std::bit_cast<float>(zero))) {
      return true;
    }
  }
  if (count == 0 && state == 2) {
    state = 1;
  }

  const schema::TrailPoint point = TrailPointAt(trail, t.tail());
  const float speed_scale = G::axle_scale();
  guest::StoreU32(point.position_address(), x);
  CopyFloat(position + 4, point.position_address() + 4);
  CopyFloat(position + 8, point.position_address() + 8);
  CopyFloat(position + 12, point.position_address() + 12);
  CopyVector(last, point.last_position_address());
  for (uint32_t i = 0; i < 12; i += 4) {
    const float d = Difference(guest::LoadFloat(position + i),
                               guest::LoadFloat(last + i));
    guest::StoreFloat(point.difference_address() + i, d);
  }
  point.set_side_width(float(width));
  point.set_state(state);
  // fmadds: speed times the scale plus the table's +8, capped.
  double size = double(float(
      base::Fma(speed, double(speed_scale), double(table.alpha()))));
  const double most = G::trail_most_width();
  if (size > most) {
    size = most;
  }
  point.set_full_width(float(size));
  point.set_width(float(size));
  const uint32_t life = table.life();
  point.set_shown(value);
  const int32_t size_int = Fctiwz(size);
  point.set_age(life);
  point.set_texture_coordinate(0);
  const simde__m128 along = VectorOf(direction[0], direction[1], direction[2], direction[3]);
  point.set_red(255);
  point.set_green(255);
  point.set_blue(255);
  point.set_width_int(uint32_t(size_int));

  // The side: `direction` crossed with the difference (vperm-made shuffles,
  // vmulfp128, vnmsubfp), scaled to the width over its length.
  const simde__m128 difference = LoadVector(point.difference_address());
  const float stored_width = point.side_width();
  const float px = guest::LoadFloat(point.position_address());
  const simde__m128 sign = simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000)));
  // In one window as Flushing's (two results): the barriers keep the
  // inputs before it and the work inside.
  simde__m128 side_in = difference, along_in = along;
  vector_library::PinInMode(side_in, along_in);
  Fpscr::setcsr(flushing);
  vector_library::PinInMode(side_in, along_in);
  simde__m128 side = simde_mm_mul_ps(
      simde_mm_castsi128_ps(simde_mm_shuffle_epi32(simde_mm_castps_si128(side_in), 0x9C)),
      simde_mm_castsi128_ps(simde_mm_shuffle_epi32(simde_mm_castps_si128(along_in), 0x78)));
  side = simde_mm_xor_ps(
      simde_mm_sub_ps(
          simde_mm_mul_ps(
              simde_mm_castsi128_ps(
                  simde_mm_shuffle_epi32(simde_mm_castps_si128(side_in), 0x78)),
              simde_mm_castsi128_ps(simde_mm_shuffle_epi32(simde_mm_castps_si128(along_in), 0x9C))),
          side),
      sign);
  simde__m128 side_length = Length(side);
  vector_library::PinInMode(side, side_length);
  Fpscr::setcsr(csr);
  const float scale = float(double(stored_width) / double(std::bit_cast<float>(WordOf(side_length, 0))));
  const uint32_t s = std::bit_cast<uint32_t>(scale);
  const simde__m128 scaled = Flushing(csr, flushing, Mul, side, VectorOf(s, s, s, zero));
  const double factor = G::half();
  const double sx = float(double(std::bit_cast<float>(WordOf(scaled, 0))) * factor);
  const double sy = float(double(std::bit_cast<float>(WordOf(scaled, 1))) * factor);
  const double sz = float(double(std::bit_cast<float>(WordOf(scaled, 2))) * factor);
  guest::StoreFloat(point.edge_plus_address(), float(double(px) + sx));
  guest::StoreFloat(point.edge_plus_address() + 4, float(sy + double(guest::LoadFloat(point.position_address() + 4))));
  guest::StoreFloat(point.edge_plus_address() + 8, float(sz + double(guest::LoadFloat(point.position_address() + 8))));
  guest::StoreFloat(point.edge_minus_address(), float(double(guest::LoadFloat(point.position_address())) - sx));
  guest::StoreFloat(point.edge_minus_address() + 4, float(double(guest::LoadFloat(point.position_address() + 4)) - sy));
  guest::StoreFloat(point.edge_minus_address() + 8, float(double(guest::LoadFloat(point.position_address() + 8)) - sz));

  // The tail moves on (divw, then the remainder) and the count goes up.
  const int32_t next = int32_t(t.tail() + 1);
  const int32_t size_now = int32_t(t.capacity());
  const uint32_t added = t.count() + 1;
  const int32_t quotient =
      (size_now && !(next == INT32_MIN && size_now == -1)) ? next / size_now : 0;
  t.set_tail(uint32_t(next) - uint32_t(quotient) * uint32_t(size_now));
  t.set_count(added);
  *result = 1;
  return true;
}

}  // namespace race_overlays

namespace race_overlays {

bool ParticlesBEmit(uint32_t effect, uint32_t position, double a,
                    uint32_t* result, double* sine) {
  ITC_NATIVE_RUNNING("sub_8212B4A8 ParticlesB::Emit");
  const schema::ParticlesB b(effect);
  const int32_t capacity = int32_t(b.capacity());
  if (capacity == 0 || capacity == -1) {
    return false;
  }
  const int32_t count = int32_t(b.count());
  const schema::OverlayParams table = b.params();
  if (!(capacity > count)) {
    *result = 0;
    return true;
  }
  const schema::ParticlesBEntry entry(b.entries_address() + b.head() * 176);
  const uint32_t at = entry.position_address();
  const uint32_t moved = b.moved_address();
  const double scaled =
      float(a * double(G::particles_b_size_scale()));
  const uint32_t one = guest::LoadU32(G::one_address());
  entry.set_shown(1);
  entry.set_life(table.life());
  CopyFloat(table.size_address(), entry.size_address());
  CopyVector(position, at);
  CopyVector(b.position_address(), entry.origin_address());
  const float size = float(scaled * double(table.alpha()));
  entry.set_most_alpha(size);
  entry.set_alpha(size);
  entry.set_red(200);
  entry.set_green(200);
  const double distance_high = G::spread_high();
  entry.set_blue(200);
  const double distance_low = G::spread_low();
  entry.set_alpha_int(uint32_t(Fctiwz(double(size))));
  const float dx = Difference(guest::LoadFloat(at + 0), guest::LoadFloat(entry.origin_address()));
  const float dy = Difference(guest::LoadFloat(at + 4), guest::LoadFloat(entry.origin_address() + 4));
  const float dz = Difference(guest::LoadFloat(at + 8), guest::LoadFloat(entry.origin_address() + 8));
  guest::StoreFloat(moved + 0, dx);
  guest::StoreFloat(moved + 4, dy);
  guest::StoreFloat(moved + 8, dz);
  guest::StoreU32(moved + 12, one);
  entry.set_particle_count(1);
  const double angle_low = G::angle_low();
  const double angle_high = G::angle_high();
  const double spread = G::half();
  const uint32_t csr = Fpscr::getcsr();
  const uint32_t flushing = csr | uint32_t(Fpscr::FlushMask);

  schema::OverlayParticle particle(entry.particle_address());
  for (int32_t i = 0; i < int32_t(entry.particle_count()); i++, particle.address += 48) {
    const double angle = RandomRange(angle_low, angle_high);
    const double distance = RandomRange(distance_low, distance_high);
    double x = float(double(float(c_runtime::Cos(angle))) * distance);
    x = float(x * spread);
    *sine = c_runtime::Sin(angle);
    const double sine_single = float(*sine);
    guest::StoreFloat(particle.position_address(), float(x + double(guest::LoadFloat(at + 0))));
    CopyFloat(at + 4, particle.position_address() + 4);
    const double z = guest::LoadFloat(at + 8);
    double offset = float(sine_single * distance);
    offset = float(offset * spread);
    guest::StoreFloat(particle.position_address() + 8, float(z + offset));
    // The particle's vector less the effect's +2,800 (vsubfp, both loaded
    // as lvx does).
    const simde__m128 less = LoadVector(moved);
    const simde__m128 from = LoadVector(particle.address);
    const simde__m128 difference = Flushing(csr, flushing, Sub, from, less);
    const uint32_t to = particle.address & ~0xFu;
    for (int k = 0; k < 4; k++) {
      guest::StoreU32(to + 4 * k, WordOf(difference, k));
    }
    CopyVector(moved, particle.velocity_address());
    const int32_t first = int32_t(Rand());
    particle.set_pick_a(uint32_t(first - (first / 3) * 3));
    const int32_t second = int32_t(Rand());
    particle.set_pick_b(uint32_t(second - (second / 4) * 4));
  }

  // The head moves on (divw, then the remainder) and the count goes up.
  const int32_t next = int32_t(b.head() + 1);
  const int32_t size_now = int32_t(b.capacity());
  const uint32_t added = b.count() + 1;
  const int32_t quotient =
      (size_now && !(next == INT32_MIN && size_now == -1)) ? next / size_now : 0;
  b.set_head(uint32_t(next) - uint32_t(quotient) * uint32_t(size_now));
  b.set_count(added);
  *result = 1;
  return true;
}

}  // namespace race_overlays

namespace race_overlays {

namespace {

// Whether the scene model's car model, parts and their ready words are all
// set (+5048, +5052, +5060 and +5064: the original's checks, in its order).
bool ModelReady(uint32_t model) {
  const schema::SceneModel m(model);
  return m.car_model().address != 0 && m.car_model_ready() != 0 && m.parts().address != 0 &&
         m.parts_ready() != 0;
}

}  // namespace

uint32_t ModelPartsHasPoint(uint32_t parts, int32_t index) {
  ITC_NATIVE_RUNNING("sub_820DF2A0 ModelParts::HasPoint");
  if (index < 4 || index > 21) {
    return parts;
  }
  uint32_t offset;
  if (index <= 7) {
    offset = 34116;
  } else if (index <= 13) {
    offset = 22980;
  } else {
    offset = 24500;
  }
  const uint32_t at = 240 * uint32_t(index) + offset;
  // The parts a host object (SceneParts): the word is in its point block's
  // bytes (+24,900 to +35,800, guest order, clear of light_value at
  // +27,664), read from the struct instead of by address.
  if (const schema::ScenePartsData* d = schema::SceneParts(parts).direct()) [[likely]] {
    uint32_t word;
    std::memcpy(&word, reinterpret_cast<const uint8_t*>(d) + at, 4);
    return word != 0 ? 1 : 0;
  }
  return guest::LoadU32(parts + at) != 0 ? 1 : 0;
}

uint32_t ModelHasPoint(uint32_t model, int32_t index) {
  ITC_NATIVE_RUNNING("sub_820D9DB0 Model::HasPoint");
  if (!ModelReady(model)) {
    return 0;
  }
  if (index < 4) {
    return 1;
  }
  return ModelPartsHasPoint(schema::SceneModel(model).parts().address, index);
}

uint32_t OverlayViewHasPoint(uint32_t view, int32_t index) {
  ITC_NATIVE_RUNNING("sub_82126A78 OverlayView::HasPoint");
  return ModelHasPoint(schema::OverlayView(view).model(), index);
}

}  // namespace race_overlays

namespace race_overlays {

namespace {

// Two doublewords from `from` to `to`, the first stored before the second
// is loaded (the original's ld, std, ld, std).
void CopyDoublewords(uint32_t from, uint32_t to) {
  StoreU64(to + 0, LoadU64(from + 0));
  StoreU64(to + 8, LoadU64(from + 8));
}

}  // namespace

uint32_t ModelPartsPointPosition(uint32_t out, uint32_t parts, int32_t index) {
  ITC_NATIVE_RUNNING("sub_820E0910 ModelParts::PointPosition");
  if (index < 4 || index > 21) {
    return out;
  }
  uint32_t offset;
  if (index <= 7) {
    offset = 34256;
  } else if (index <= 13) {
    offset = 23120;
  } else {
    offset = 24640;
  }
  const uint32_t at = 240 * uint32_t(index) + offset;
  // As HasPoint: the point's 16 bytes (+25,040 to +35,952, guest order) from
  // the host struct; the first doubleword stored before the second is read
  // (the struct read after the store, as the original's ld, std, ld, std).
  if (const schema::ScenePartsData* d = schema::SceneParts(parts).direct()) [[likely]] {
    const uint8_t* from = reinterpret_cast<const uint8_t*>(d) + at;
    uint64_t word;
    std::memcpy(&word, from, 8);
    StoreU64(out + 0, __builtin_bswap64(word));
    std::memcpy(&word, from + 8, 8);
    StoreU64(out + 8, __builtin_bswap64(word));
    return out;
  }
  CopyDoublewords(parts + at, out);
  return out;
}

uint32_t ModelPointPosition(uint32_t out, uint32_t model, int32_t index) {
  ITC_NATIVE_RUNNING("sub_820DA988 Model::PointPosition");
  if (!ModelReady(model)) {
    // lfs then four stfs: the word's bits.
    const uint32_t zero = guest::LoadU32(G::zero_address());
    guest::StoreU32(out + 12, zero);
    guest::StoreU32(out + 8, zero);
    guest::StoreU32(out + 4, zero);
    guest::StoreU32(out + 0, zero);
    return out;
  }
  if (index < 4) {
    const schema::CarModel points =
        schema::SceneModel(model).car_model().car_model();
    CopyDoublewords(points.tire_positions_address() + (uint32_t(index) << 4), out);
    return out;
  }
  return ModelPartsPointPosition(out, schema::SceneModel(model).parts().address, index);
}

uint32_t OverlayViewPointPosition(uint32_t out, uint32_t view, int32_t index) {
  ITC_NATIVE_RUNNING("sub_82127140 OverlayView::PointPosition");
  return ModelPointPosition(out, schema::OverlayView(view).model(), index);
}

}  // namespace race_overlays

namespace race_overlays {

namespace {

constexpr uint32_t kSparksBytes = 144;

// The 16 bytes at `to` (rounded down to 16) plus those at `from` (rounded
// down too), stored back at `to`: lvx, lvx, vaddfp with flush-to-zero on,
// stvx.
void AddVectorTo(uint32_t to, uint32_t from, uint32_t csr, uint32_t flushing) {
  const simde__m128 a = LoadVector(to);
  const simde__m128 b = LoadVector(from);
  const simde__m128 sum = Flushing(csr, flushing, Add, a, b);
  const uint32_t at = to & ~0xFu;
  for (int k = 0; k < 4; k++) {
    guest::StoreU32(at + 4 * k, WordOf(sum, k));
  }
}
// The same with a wheel's contact as `from` (lvx's 16 bytes from its host
// bytes when it has them, the same words LoadVector gives).
void AddVectorTo(uint32_t to, const ContactPoint& from, uint32_t csr, uint32_t flushing) {
  const simde__m128 a = LoadVector(to);
  const int32_t down = -int32_t(from.address & 0xFu);
  const simde__m128 b = VectorOf(from.Word(down), from.Word(down + 4), from.Word(down + 8),
                                 from.Word(down + 12));
  const simde__m128 sum = Flushing(csr, flushing, Add, a, b);
  const uint32_t at = to & ~0xFu;
  for (int k = 0; k < 4; k++) {
    guest::StoreU32(at + 4 * k, WordOf(sum, k));
  }
}

}  // namespace

void SparksUpdateStreak(uint32_t sparks, double speed,
                        const uint32_t position[4], uint32_t streaking, uint32_t mode,
                        uint32_t* drawn, double* value) {
  ITC_NATIVE_RUNNING("sub_8212E660 Sparks::UpdateStreak");
  const schema::Sparks s(sparks);
  const uint64_t position_high = (uint64_t(position[0]) << 32) | position[1];
  const uint64_t position_low = (uint64_t(position[2]) << 32) | position[3];
  const uint32_t head = s.oldest();
  const uint32_t one = guest::LoadU32(G::one_address());
  double factor = std::bit_cast<float>(one);
  // fmuls, then clamped (a NaN stays).
  double spread = float(speed * double(G::speed_scale()));
  const double least = G::axle_scale();
  if (spread < least) {
    spread = least;
  } else {
    const double most = G::sparks_most_spread();
    if (spread > most) {
      spread = most;
    }
  }
  s.set_spread(float(spread));
  for (uint32_t i = 0; i < 4; i++) {
    guest::StoreU32(s.position_address() + 4 * i, position[i]);
  }
  const uint32_t counter = s.streak_counter();
  s.set_streaking(streaking);
  s.set_streak_counter(counter + 1);
  if (streaking != 0) {
    StoreU64(s.previous_position_address(), LoadU64(s.latest_position_address()));
    const uint64_t newer = LoadU64(s.latest_position_address() + 8);
    StoreU64(s.previous_position_address() + 8, newer);
    StoreU64(s.latest_position_address(), position_high);
    StoreU64(s.latest_position_address() + 8, position_low);
  }
  if (int32_t(s.streak_counter()) > 2) {
    CopyDoublewords(s.latest_position_address(), s.previous_position_address());
  }
  if (int32_t(mode) == 1) {
    factor = G::sparks_mode_factor();
  }
  if (s.streaking() != 0) {
    s.set_streak_counter(0);
    for (uint32_t at = s.random_vectors_address() + 4, k = 0; k < 50; k++, at += 16) {
      for (const int32_t offset : {-4, 0, 4}) {
        const double range = s.spread();
        *value = RandomRange(-range, range, drawn);
        guest::StoreFloat(at + uint32_t(offset), float(*value * factor));
      }
    }
  } else {
    const uint32_t zero = guest::LoadU32(G::zero_address());
    // The 50 vectors (800 bytes) translated once when plain; the same words.
    if (uint8_t* p = guest::PlainRange(s.random_vectors_address(), 800)) [[likely]] {
      for (uint32_t k = 0; k < 50; k++, p += 16) {
        guest::StoreU32At(p + 0, zero);
        guest::StoreU32At(p + 4, zero);
        guest::StoreU32At(p + 8, zero);
        guest::StoreU32At(p + 12, one);
      }
    } else {
      for (uint32_t at = s.random_vectors_address() + 8, k = 0; k < 50; k++, at += 16) {
        guest::StoreU32(at - 8, zero);
        guest::StoreU32(at - 4, zero);
        guest::StoreU32(at + 0, zero);
        guest::StoreU32(at + 4, one);
      }
    }
  }

  if (int32_t(s.count()) <= 0) {
    return;
  }
  const uint32_t csr = Fpscr::getcsr();
  const uint32_t flushing = csr | uint32_t(Fpscr::FlushMask);
  // Not streaking, the sparks only move (each live one's origin plus its
  // velocity), and with the head inside the capacity (200 at most, the
  // sparks' room) every spark the loop visits is inside the object, whose
  // stores (+49 to +80 of a spark at most, its rounded-down origin) reach no
  // spark's state, nor the count or streaking: the loop's reads of those
  // give the same each time. The object translated once, and the vector
  // unit's flush-to-zero set at the first add and put back after the last,
  // rather than around each (nothing between the adds reads or depends on
  // the control word, and it ends as each add left it: `csr`). Else spark
  // by spark as before.
  if (s.streaking() == 0) {
    const uint32_t capacity = s.capacity();
    uint8_t* object = guest::PlainRange(sparks, schema::Sparks::kSize);
    if (object != nullptr && capacity <= 200 && head < capacity) [[likely]] {
      const int32_t count = int32_t(s.count());
      bool flushing_set = false;
      auto add_to = [&](uint32_t to, uint32_t from) {
        uint8_t* at = object + ((to & ~0xFu) - sparks);
        const uint8_t* by = object + ((from & ~0xFu) - sparks);
        uint32_t a_words[4], b_words[4];
        std::memcpy(a_words, at, 16);
        std::memcpy(b_words, by, 16);
        simde__m128 a = VectorOf(__builtin_bswap32(a_words[0]), __builtin_bswap32(a_words[1]),
                                 __builtin_bswap32(a_words[2]), __builtin_bswap32(a_words[3]));
        simde__m128 b = VectorOf(__builtin_bswap32(b_words[0]), __builtin_bswap32(b_words[1]),
                                 __builtin_bswap32(b_words[2]), __builtin_bswap32(b_words[3]));
        vector_library::PinInMode(a, b);
        if (!flushing_set) {
          Fpscr::setcsr(flushing);
          flushing_set = true;
        }
        vector_library::PinInMode(a, b);
        simde__m128 sum = Add(a, b);
        vector_library::PinInMode(sum);
        for (int k = 0; k < 4; k++) {
          guest::StoreU32At(at + 4 * k, WordOf(sum, k));
        }
      };
      uint32_t index = head;
      int32_t i = 0;
      do {
        const uint32_t address = sparks + 128 + index * kSparksBytes;
        const schema::Spark spark(address);
        const uint8_t* bytes = object + (address - sparks);
        auto state = [&] {
          uint32_t v;
          std::memcpy(&v, bytes + 128, 4);
          return int32_t(__builtin_bswap32(v));
        };
        if (state() == 2) {
          add_to(spark.origin_address(), spark.velocity_address());
        }
        if (state() == 1) {
          add_to(spark.origin_address(), spark.velocity_address());
        }
        index = index == capacity - 1 ? 0 : index + 1;
        i++;
      } while (i < count);
      if (flushing_set) {
        Fpscr::setcsr(csr);
      }
      return;
    }
  }
  schema::Spark spark(s.sparks_address() + head * kSparksBytes);
  int32_t i = 0;
  do {
    if (int32_t(spark.state()) == 2) {
      AddVectorTo(spark.origin_address(), spark.velocity_address(), csr, flushing);
    }
    if (int32_t(spark.state()) == 1) {
      if (s.streaking() != 0) {
        const float dx = Difference(guest::LoadFloat(spark.position_address()),
                                    guest::LoadFloat(spark.origin_address()));
        const float dy = Difference(guest::LoadFloat(spark.position_address() + 4),
                                    guest::LoadFloat(spark.origin_address() + 4));
        const float dz = Difference(guest::LoadFloat(spark.position_address() + 8),
                                    guest::LoadFloat(spark.origin_address() + 8));
        const float limit = spark.limit();
        const simde__m128 moved =
            VectorOf(std::bit_cast<uint32_t>(dx), std::bit_cast<uint32_t>(dy),
                     std::bit_cast<uint32_t>(dz), one);
        const simde__m128 length = Flushing(csr, flushing, Length, moved);
        if (double(limit) < double(std::bit_cast<float>(WordOf(length, 0)))) {
          spark.set_state(2);
        } else {
          StoreU64(spark.origin_address(), position_high);
          StoreU64(spark.origin_address() + 8, position_low);
        }
        *drawn = Rand();
        const int32_t r = int32_t(*drawn);
        if (r - (r / 10) * 10 == 0) {
          spark.set_state(2);
        }
        for (uint32_t k = 0; k < 12; k += 4) {
          guest::StoreFloat(spark.offset_address() + k,
                            Difference(guest::LoadFloat(spark.origin_address() + k),
                                       guest::LoadFloat(spark.position_address() + k)));
        }
      } else {
        AddVectorTo(spark.origin_address(), spark.velocity_address(), csr, flushing);
      }
    }
    const uint32_t last = s.capacity() * kSparksBytes + sparks - 16;
    spark = schema::Spark(spark.address == last ? s.sparks_address() : spark.address + kSparksBytes);
    i++;
  } while (i < int32_t(s.count()));
}

}  // namespace race_overlays

namespace race_overlays {

namespace {

// fctiwz of a float word, as the original's lfs, fctiwz, stfiwx.
uint32_t FloatToInt(uint32_t address) {
  return uint32_t(Fctiwz(double(guest::LoadFloat(address))));
}

}  // namespace

bool SparksEmit(uint32_t sparks, uint32_t position, double strength,
                const uint32_t vector[4], uint32_t* result, double* last) {
  ITC_NATIVE_RUNNING("sub_8212D818 Sparks::Emit");
  const schema::Sparks group(sparks);
  const int32_t capacity = int32_t(group.capacity());
  if (capacity == 0 || capacity == -1) {
    return false;
  }
  const int32_t count = int32_t(group.count());
  const schema::OverlayParams table = group.params();
  if (!(capacity > count)) {
    *result = 0;
    return true;
  }
  const schema::Spark spark(group.sparks_address() +
      group.head() * kSparksBytes);
  const double vx = std::bit_cast<float>(vector[0]);
  const double vy = std::bit_cast<float>(vector[1]);
  const double vz = std::bit_cast<float>(vector[2]);

  // Size, life and the limit.
  const double scale = G::half();
  {
    const double high = table.size();
    *last = RandomRange(float(high * scale), high);
    spark.set_size(float(*last));
  }
  CopyFloat(table.alpha_address(), spark.alpha_address());
  const double limit_high = G::sparks_limit_high();
  const double limit_low = G::frame_scale();
  const uint32_t life = table.life();
  spark.set_shown(1);
  spark.set_unknown_132(0);
  spark.set_life(life);
  *last = RandomRange(limit_low, limit_high);
  spark.set_limit(float(*last));

  // The state.
  {
    const int32_t drawn = int32_t(Rand());
    const int32_t state = drawn - (drawn / 5) * 5;
    spark.set_state(uint32_t(state));
    if (state > 1) {
      spark.set_state(1);
    }
  }
  const double zero = G::zero();
  if (strength > zero) {
    spark.set_state(2);
  }

  // The colors.
  {
    const int32_t drawn = int32_t(Rand());
    const uint32_t pick = uint32_t(drawn - (drawn / 5) * 5);
    if (pick == 1 || pick == 3) {
      const uint32_t alpha = FloatToInt(spark.alpha_address());
      spark.set_green(200);
      spark.set_red(255);
      spark.set_blue(200);
      spark.set_alpha_int(alpha);
    } else if (pick < 5) {
      const uint32_t color = pick == 0 ? 200 : 255;
      spark.set_alpha_int(FloatToInt(spark.alpha_address()));
      spark.set_blue(color);
      spark.set_green(color);
      spark.set_red(color);
    }
  }

  // The position.
  const uint32_t at = spark.position_address();
  if (spark.state() != 0) {
    for (uint32_t i = 0; i < 16; i += 4) {
      CopyFloat(position + i, spark.origin_address() + i);
    }
    for (uint32_t i = 0; i < 16; i += 4) {
      CopyFloat(position + i, at + i);
    }
    if (strength > zero) {
      const uint32_t one = guest::LoadU32(G::one_address());
      // Toward the sparks' position less the vector, by a random step.
      const double step_high = limit_low;
      double radius = RandomRange(std::bit_cast<float>(one), step_high);
      *last = radius;
      const float dx = Difference(guest::LoadFloat(group.position_address() + 0), vx);
      const float dy = Difference(guest::LoadFloat(group.position_address() + 4), vy);
      const float dz = Difference(guest::LoadFloat(group.position_address() + 8), vz);
      const simde__m128 toward =
          VectorOf(std::bit_cast<uint32_t>(dx), std::bit_cast<uint32_t>(dy),
                   std::bit_cast<uint32_t>(dz), one);
      const uint32_t csr = Fpscr::getcsr();
      const uint32_t flushing = csr | uint32_t(Fpscr::FlushMask);
      const simde__m128 length = Flushing(csr, flushing, Length, toward);
      const double length_x = std::bit_cast<float>(WordOf(length, 0));
      if (!(length_x == zero)) {
        const simde__m128 from = LoadVector(at);
        const float s = float(double(G::sparks_step()) / length_x);
        const uint32_t sw = std::bit_cast<uint32_t>(s);
        const simde__m128 factor = VectorOf(sw, sw, sw, guest::LoadU32(G::zero_address()));
        const simde__m128 moved = Flushing(
            csr, flushing,
            // The NaNs the translated code keeps where two meet, as built
            // (the harness showed it): the step's (toward) in the product,
            // then the product's in the sum. Made explicit since the
            // barriers changed the compiler's operand order.
            [](simde__m128 f, simde__m128 t, simde__m128 k) {
              return AddKeepingFirstNaN(MulKeepingFirstNaN(t, k), f);
            },
            from, toward, factor);
        const uint32_t to = at & ~0xFu;
        for (int k = 0; k < 4; k++) {
          guest::StoreU32(to + 4 * k, WordOf(moved, k));
        }
      }
      // And by a random angle and radius.
      const double angle = RandomRange(G::angle_low(),
                                       G::angle_high());
      radius = RandomRange(-radius, radius);
      const double x = float(double(float(double(float(c_runtime::Cos(angle))) * radius)) * scale);
      const double y = float(double(float(double(float(c_runtime::Cos(angle))) * radius)) * scale);
      *last = c_runtime::Sin(angle);
      const double sine = float(*last);
      guest::StoreFloat(at + 0, float(x + double(guest::LoadFloat(at + 0))));
      guest::StoreFloat(at + 4, float(double(guest::LoadFloat(at + 4)) + y));
      const double z = float(double(float(sine * radius)) * scale);
      guest::StoreFloat(at + 8, float(double(guest::LoadFloat(at + 8)) + z));
    }
  } else {
    // Spread by random amounts.
    const double low = zero;
    const double high_x = Difference(guest::LoadFloat(group.position_address() + 0), vx);
    const double high_z = Difference(guest::LoadFloat(group.position_address() + 8), vz);
    const double ox = RandomRange(low, high_x);
    const double oy = RandomRange(G::spread_low(),
                                  G::spread_high());
    const double oz = RandomRange(low, high_z);
    *last = oz;
    for (uint32_t i = 0; i < 16; i += 4) {
      CopyFloat(position + i, spark.origin_address() + i);
    }
    guest::StoreFloat(at + 0, float(double(guest::LoadFloat(position + 0)) + ox));
    guest::StoreFloat(at + 4, float(double(guest::LoadFloat(position + 4)) + oy));
    guest::StoreFloat(at + 8, float(double(guest::LoadFloat(position + 8)) + oz));
  }

  // The offset from where it started, and the velocity.
  for (uint32_t i = 0; i < 12; i += 4) {
    guest::StoreFloat(spark.offset_address() + i,
                      Difference(guest::LoadFloat(at + i),
                                 guest::LoadFloat(spark.origin_address() + i)));
  }
  const double side_x = Difference(vx, guest::LoadFloat(position + 0));
  const double side_z = Difference(vz, guest::LoadFloat(position + 8));
  double rise = G::sparks_speed_out();
  const double inward = G::sparks_speed_in();
  const double toward_x = side_x < zero ? inward : rise;
  const double toward_z = side_z < zero ? inward : rise;
  const uint32_t state = spark.state();
  if (state == 1) {
    const double vz_drawn = RandomRange(zero, toward_z);
    const double vy_drawn = RandomRange(inward, rise);
    const double vx_drawn = RandomRange(zero, toward_x);
    *last = vx_drawn;
    guest::StoreFloat(spark.velocity_address(), float(vx_drawn));
    guest::StoreFloat(spark.velocity_address() + 4, float(vy_drawn));
    guest::StoreFloat(spark.velocity_address() + 8, float(vz_drawn));
    guest::StoreU32(spark.velocity_address() + 12, guest::LoadU32(G::zero_address()));
    const int32_t drawn = int32_t(Rand());
    if (drawn - (drawn / 20) * 20 == 0) {
      guest::StoreFloat(spark.velocity_address(), float(toward_x + double(guest::LoadFloat(spark.velocity_address()))));
      const double y = guest::LoadFloat(spark.velocity_address() + 4);
      const double z = guest::LoadFloat(spark.velocity_address() + 8);
      guest::StoreFloat(spark.velocity_address() + 4, float(y + rise));
      guest::StoreFloat(spark.velocity_address() + 8, float(z + toward_z));
    }
  } else if (state < 3) {
    if (double(guest::LoadFloat(spark.position_address() + 4)) < double(guest::LoadFloat(position + 4))) {
      rise = guest::LoadFloat(state == 0 ? G::sparks_rise_state0_address() : G::sparks_rise_state2_address());
    }
    const double vz_drawn = RandomRange(zero, toward_z);
    const double vy_drawn = RandomRange(zero, rise);
    const double vx_drawn = RandomRange(zero, toward_x);
    *last = vx_drawn;
    guest::StoreU32(spark.velocity_address() + 12, guest::LoadU32(G::zero_address()));
    guest::StoreFloat(spark.velocity_address() + 8, float(vz_drawn));
    guest::StoreFloat(spark.velocity_address() + 4, float(vy_drawn));
    guest::StoreFloat(spark.velocity_address(), float(vx_drawn));
  }

  // The head moves on (divw, then the remainder) and the count goes up.
  const int32_t next = int32_t(group.head() + 1);
  const int32_t size_now = int32_t(group.capacity());
  const uint32_t added = group.count() + 1;
  const int32_t quotient =
      (size_now && !(next == INT32_MIN && size_now == -1)) ? next / size_now : 0;
  group.set_head(uint32_t(next) - uint32_t(quotient) * uint32_t(size_now));
  group.set_count(added);
  *result = 1;
  return true;
}

}  // namespace race_overlays

namespace race_overlays {

namespace {

constexpr uint32_t kSmokeBytes = 720;

}  // namespace

bool SmokeEmit(uint32_t smoke, double size, double speed, uint32_t frame,
               uint32_t region, uint32_t value, uint32_t* result, double* last) {
  ITC_NATIVE_RUNNING("sub_8212A350 Smoke::Emit");
  const schema::Smoke self(smoke);
  const int32_t capacity = int32_t(self.capacity());
  if (capacity == 0 || capacity == -1) {
    return false;
  }
  const int32_t count = int32_t(self.count());
  const schema::OverlayParams table = self.params();
  if (!(capacity > count)) {
    *result = 0;
    return true;
  }
  // The puff, and the one before it (the last when this is the first).
  const int32_t head = int32_t(self.head());
  const schema::SmokePuff puff(self.puffs_address() + uint32_t(head) * kSmokeBytes);
  schema::SmokePuff previous;
  if (puff.address == self.puffs_address()) {
    previous = schema::SmokePuff(smoke + uint32_t(capacity) * kSmokeBytes - 592);
  } else {
    const int32_t before = head - 1;
    const int32_t quotient = before == INT32_MIN && capacity == -1 ? 0 : before / capacity;
    previous = schema::SmokePuff(self.puffs_address() +
               (uint32_t(before) - uint32_t(quotient) * uint32_t(capacity)) * kSmokeBytes);
  }

  puff.set_emit_size(float(size));
  puff.set_shown(value);
  {
    const uint32_t alpha = guest::LoadU32(table.alpha_address());
    guest::StoreU32(puff.alpha_address(), alpha);
    guest::StoreU32(puff.most_alpha_address(), alpha);
  }
  const double zero = G::zero();
  const uint32_t zero_word = guest::LoadU32(G::zero_address());
  const double growth_high = G::smoke_growth_high();
  puff.set_life(table.life());
  {
    const double drawn = RandomRange(zero, growth_high);
    const double frame_value = guest::LoadFloat(frame + 84);
    const double scale = G::frame_scale();
    const float growth = float(base::Fma(frame_value, scale, drawn));
    puff.set_size(growth);
    puff.set_start_size(growth);
  }
  const uint32_t one_word = guest::LoadU32(G::one_address());
  const double one = std::bit_cast<float>(one_word);
  {
    const double drawn = RandomRange(one, G::smoke_rise_high());
    const double scale = G::speed_scale();
    puff.set_growth(float(base::Fma(speed, scale, drawn)));
  }
  const uint32_t velocity = puff.velocity_address();
  for (uint32_t i = 0; i < 16; i += 4) {
    CopyFloat(frame + 64 + i, puff.position_address() + i);
  }
  for (uint32_t i = 0; i < 16; i += 4) {
    CopyFloat(self.velocity_address() + i, velocity + i);
  }
  {
    const uint32_t alpha = FloatToInt(puff.alpha_address());
    puff.set_red(255);
    puff.set_green(255);
    puff.set_blue(255);
    puff.set_alpha_int(alpha);
  }

  // The drift.
  double span_x, span_y, span_z;
  if (region != 0) {
    span_x = Difference(guest::LoadFloat(self.region_end_address()), guest::LoadFloat(self.region_start_address()));
    span_y = Difference(guest::LoadFloat(self.region_end_address() + 4), guest::LoadFloat(self.region_start_address() + 4));
    span_z = Difference(guest::LoadFloat(self.region_end_address() + 8), guest::LoadFloat(self.region_start_address() + 8));
  } else {
    span_x = Difference(guest::LoadFloat(puff.position_address()), guest::LoadFloat(velocity + 0));
    span_y = Difference(guest::LoadFloat(puff.position_address() + 4), guest::LoadFloat(velocity + 4));
    span_z = Difference(guest::LoadFloat(puff.position_address() + 8), guest::LoadFloat(velocity + 8));
  }
  const double reach = RandomRange(zero, float(speed * double(G::smoke_drift_scale())));
  const double radius = float(reach + double(G::smoke_radius_base()));
  const double along = RandomRange(zero, G::smoke_drift_high());
  const float ax = float(span_x * along);
  const float ay = float(span_y * along);
  const float az = float(span_z * along);
  const double ox = RandomRange(-radius, radius);
  const double oz = RandomRange(-radius, radius);
  const uint32_t csr = Fpscr::getcsr();
  const uint32_t flushing = csr | uint32_t(Fpscr::FlushMask);
  const simde__m128 drift_a = VectorOf(std::bit_cast<uint32_t>(ax), std::bit_cast<uint32_t>(ay),
                                       std::bit_cast<uint32_t>(az), one_word);
  const simde__m128 drift_b =
      VectorOf(std::bit_cast<uint32_t>(float(oz)), zero_word, std::bit_cast<uint32_t>(float(ox)),
               one_word);
  const simde__m128 drift = Flushing(csr, flushing, AddKeepingFirstNaN, drift_a, drift_b);
  int32_t particles = Fctiwz(double(float(speed * double(G::smoke_count_scale()))));
  if (particles < 2) {
    particles = 2;
  } else if (particles > 10) {
    particles = 10;
  }
  puff.set_particle_count(uint32_t(particles));

  // The particles.
  const double step_limit = float(speed * double(G::smoke_radius_scale()));
  const double angle_high = G::angle_high();
  const double angle_low = G::angle_low();
  schema::OverlayParticle particle(puff.particles_address());
  for (int32_t k = 0; k < int32_t(puff.particle_count()); k++, particle.address += 48) {
    const double limit = step_limit > one ? one : step_limit;
    const double share = float(double(int64_t(int32_t(puff.particle_count()))));
    const double dx = Difference(guest::LoadFloat(velocity + 0), guest::LoadFloat(puff.position_address()));
    const double dz = Difference(guest::LoadFloat(velocity + 8), guest::LoadFloat(puff.position_address() + 8));
    const double dy = Difference(guest::LoadFloat(velocity + 4), guest::LoadFloat(puff.position_address() + 4));
    const double part = float(one / share);
    const double step_x = float(dx * part);
    const double step_y = float(dy * part);
    const double step_z = float(dz * part);
    // The angle and radius only place the particle in the branch whose
    // stores are overwritten (below), but they're drawn all the same.
    const double angle = RandomRange(angle_low, angle_high);
    RandomRange(-limit, limit);
    *last = c_runtime::Sin(angle);
    for (int i = 0; i < 4; i++) {
      guest::StoreU32(particle.velocity_address() + 4 * i, WordOf(drift, i));
    }
    {
      const int32_t drawn = int32_t(Rand());
      particle.set_pick_a(uint32_t(drawn - (drawn / 3) * 3));
    }
    {
      const int32_t drawn = int32_t(Rand());
      particle.set_shown(1);
      particle.set_pick_b(uint32_t(drawn - (drawn / 4) * 4));
    }
    const int32_t apart = int32_t(puff.life() - previous.life());
    if (apart <= 2) {
      const double index = float(double(int64_t(k)));
      guest::StoreFloat(particle.position_address(), float(double(float(step_x * index)) + double(guest::LoadFloat(puff.position_address()))));
      const double y = float(step_y * index);
      guest::StoreFloat(particle.position_address() + 4, float(double(guest::LoadFloat(puff.position_address() + 4)) + y));
      const double z = float(step_z * index);
      guest::StoreFloat(particle.position_address() + 8, float(double(guest::LoadFloat(puff.position_address() + 8)) + z));
    } else {
      // (The original first stores +48 plus the cosine offset and +56 plus
      // the sine offset, then overwrites them with these.)
      for (uint32_t i = 0; i < 16; i += 4) {
        CopyFloat(puff.position_address() + i, particle.address + i);
      }
      if (uint32_t(k) >= 5) {
        puff.set_particle_count(5);
        break;
      }
    }
  }

  // The head moves on (divw, then the remainder) and the count goes up.
  const int32_t next = int32_t(self.head() + 1);
  const int32_t size_now = int32_t(self.capacity());
  const uint32_t added = self.count() + 1;
  const int32_t quotient =
      (size_now && !(next == INT32_MIN && size_now == -1)) ? next / size_now : 0;
  self.set_head(uint32_t(next) - uint32_t(quotient) * uint32_t(size_now));
  self.set_count(added);
  *result = 1;
  return true;
}

bool EmitSmoke(uint32_t overlays, double rate, double speed, uint32_t frame,
               uint32_t wheel, uint32_t value, double* last) {
  ITC_NATIVE_RUNNING("sub_82123240 CarOverlays::EmitSmoke");
  const schema::CarOverlays self(overlays);
  // The wheel's rate accumulator (48 bytes a wheel) and smoke overlay.
  const uint32_t accumulator = self.smoke_rates_address() + wheel * 48;
  const uint32_t smoke = LoadWord(self, self.smokes_address() + (wheel << 2));
  const schema::Smoke s(smoke);
  const uint32_t region = wheel >= 4 ? 1 : 0;
  if (rate == double(G::zero())) {
    return true;
  }
  const int32_t capacity = int32_t(s.capacity());
  if (capacity == 0 || capacity == -1 ||
      (accumulator + 4 > s.capacity_address() && accumulator < s.texture_holder_address())) {
    return false;
  }
  const float sum = float(double(std::bit_cast<float>(LoadWord(self, accumulator))) + rate);
  StoreWord(self, accumulator, std::bit_cast<uint32_t>(sum));
  if (double(sum) < double(G::one())) {
    return true;
  }
  // fctidz, stfiwx, then the low word back as an unsigned number (lwz,
  // std, fcfid).
  int64_t whole_64;
  if (std::isnan(double(sum))) {
    whole_64 = INT64_MIN;
  } else if (double(sum) > double(INT64_MAX)) {
    whole_64 = INT64_MAX;
  } else {
    whole_64 = simde_mm_cvttsd_si64(simde_mm_set_sd(double(sum)));
  }
  const double whole = float(double(int64_t(uint32_t(whole_64))));
  *last = whole;
  uint32_t result = 0;
  SmokeEmit(smoke, whole, speed, frame, region, value, &result, last);
  StoreWord(self, accumulator,
            std::bit_cast<uint32_t>(
                float(double(std::bit_cast<float>(LoadWord(self, accumulator))) - whole)));
  return true;
}

}  // namespace race_overlays

namespace race_overlays {

void OverlayConstruct(uint32_t overlay) {
  ITC_NATIVE_RUNNING("sub_82126498 Overlay::Overlay");
  schema::Overlay(overlay).set_vtable(schema::Overlay::kVtable);
}

void ClearViews(uint32_t overlays) {
  ITC_NATIVE_RUNNING("sub_82126530 CarOverlays::ClearViews");
  const schema::CarOverlays self(overlays);
  for (uint32_t i = 0; i < 25; i++) {
    StoreWord(self, self.views_address() + 4 * i, 0);
  }
}

void ViewDescClear(uint32_t desc) {
  ITC_NATIVE_RUNNING("sub_82126860 ViewDesc::Clear");
  const schema::ViewDesc d(desc);
  d.set_vehicle(0);
  d.set_model(0);
}

void OverlayViewConstruct(uint32_t view) {
  ITC_NATIVE_RUNNING("sub_82126870 OverlayView::OverlayView");
  const schema::OverlayView v(view);
  v.set_vtable(schema::OverlayView::kVtable);
  v.set_vehicle(0);
  v.set_model(0);
}

void OverlayViewSet(uint32_t view, uint32_t desc) {
  ITC_NATIVE_RUNNING("sub_82126890 OverlayView::Set");
  // Word by word, in the original's order (the two may overlap).
  const schema::OverlayView v(view);
  for (uint32_t i = 0; i < 3; i++) {
    v.store_at(v.vehicle_address() - v.address + 4 * i, 4,
               guest::LoadU32(schema::ViewDesc(desc).vehicle_address() + 4 * i));
  }
}

void BindViewport(uint32_t out, uint32_t index, uint32_t second) {
  ITC_NATIVE_RUNNING("sub_821264C0 CarOverlays::BindViewport");
  const schema::OverlayViewportEntry entry(G::viewport_entries_address() + 12 * index);
  const uint32_t pair = G::viewport_pairs_address() + 8 * second;
  const schema::OverlayViewportBinding binding(out);
  const uint32_t owners = G::viewport_owners();
  const uint32_t owner = guest::LoadU32(owners + 4 * entry.viewport());
  binding.set_record(owner + 80 * entry.record());
  binding.set_camera_pass(G::camera_passes_address() + 592 * entry.camera_pass());
  binding.set_pair_0(guest::LoadU32(pair));
  binding.set_pair_1(guest::LoadU32(pair + 4));
}

void SetRenderTargets(uint32_t queue, uint32_t list) {
  ITC_NATIVE_RUNNING("sub_82128190 Overlays::SetRenderTargets");
  G::set_render_queue(queue);
  G::set_command_list(list);
}

void ParticleConstruct(uint32_t particle) {
  ITC_NATIVE_RUNNING("sub_8212B3D0 Particle::Particle");
  const uint32_t one = guest::LoadU32(G::one_address());
  const schema::OverlayParticle p(particle);
  guest::StoreU32(p.position_address() + 12, one);
  guest::StoreU32(p.velocity_address() + 12, one);
}

void RaceOverlaysClear(uint32_t list) {
  ITC_NATIVE_RUNNING("sub_8215DE80 RaceOverlays::Clear");
  for (uint32_t i = 0; i < 25; i++) {
    guest::StoreU32(schema::RaceOverlays(list).overlay_0_address() + 4 * i, 0);
  }
}

uint32_t ShareTextures(uint32_t list) {
  ITC_NATIVE_RUNNING("sub_8215E000 RaceOverlays::ShareTextures");
  uint32_t entry = 0;
  for (uint32_t i = 1; i < 25; i++) {
    entry = guest::LoadU32(schema::RaceOverlays(list).overlay_0_address() + 4 * i);
    if (entry != 0) {
      SetTextures104(entry, schema::RaceOverlays(list).overlay_0().textures());
    }
  }
  return entry;
}

}  // namespace race_overlays

namespace race_overlays {

namespace {

constexpr uint32_t kFloatOne = 0x3F800000;  // the identity rows' 1.0 (vupkd3d128's)

// The stores of a reset, in the original's order: 'z' the game's 0.0 word,
// 'o' its 1.0 word, '0' and '1' the integers, 'v' a unit vector (four
// stores from the offset).
struct ResetStore {
  int32_t offset;
  char kind;
};

// The store lists are constants at every call: StoreSpan, WriteStores,
// StoreEach and ApplyStores are inlined and their loops unrolled, so each
// call site comes out as its stores at fixed offsets (no loop over the list,
// no switch on the kind), the same stores in the same order.
#define ITC_EACH_STORE _Pragma("clang loop unroll(full)")

// The stores' span: the lowest offset and the end of the highest store.
[[gnu::always_inline]] inline void StoreSpan(std::initializer_list<ResetStore> stores,
                                             int32_t* lo, int32_t* hi) {
  *lo = INT32_MAX;
  *hi = INT32_MIN;
  ITC_EACH_STORE
  for (const ResetStore& s : stores) {
    *lo = std::min(*lo, s.offset);
    *hi = std::max(*hi, s.offset + (s.kind == 'v' ? 16 : 4));
  }
}

// The stores at host bytes in the guest's order, `object` the offsets' 0.
[[gnu::always_inline]] inline void WriteStores(uint8_t* object,
                                               std::initializer_list<ResetStore> stores,
                                               uint32_t zero, uint32_t one) {
  // A unit vector's 16 bytes (0.0, 0.0, 0.0, 1.0 in the guest's order) made
  // once and stored as one: the same bytes as its four word stores, which
  // nothing reads between.
  const simde__m128i unit = simde_mm_set_epi32(
      int32_t(__builtin_bswap32(one)), int32_t(__builtin_bswap32(zero)),
      int32_t(__builtin_bswap32(zero)), int32_t(__builtin_bswap32(zero)));
  ITC_EACH_STORE
  for (const ResetStore& s : stores) {
    uint8_t* p = object + s.offset;
    switch (s.kind) {
      case 'z':
        guest::StoreU32At(p, zero);
        break;
      case 'o':
        guest::StoreU32At(p, one);
        break;
      case '0':
        guest::StoreU32At(p, 0);
        break;
      case '1':
        guest::StoreU32At(p, 1);
        break;
      case 'v':
        simde_mm_storeu_si128(reinterpret_cast<simde__m128i*>(p), unit);
        break;
    }
  }
}

// guest::StoreU32 out of line, for the fallback below.
[[gnu::noinline]] void StoreU32Cold(uint32_t to, uint32_t value) {
  guest::StoreU32(to, value);
}

// The same stores word by word through guest::StoreU32 (a host object's
// handle, or a range in no plain block). Inlined and unrolled as well, each
// store a call: handing the list to a function out of line would make the
// compiler copy it to the stack at every call, and the fast path would then
// read the offsets and kinds from there instead of folding them.
[[gnu::always_inline]] inline void StoreEach(uint32_t at,
                                             std::initializer_list<ResetStore> stores,
                                             uint32_t zero, uint32_t one) {
  ITC_EACH_STORE
  for (const ResetStore& s : stores) {
    const uint32_t to = at + uint32_t(s.offset);
    switch (s.kind) {
      case 'z':
        StoreU32Cold(to, zero);
        break;
      case 'o':
        StoreU32Cold(to, one);
        break;
      case '0':
        StoreU32Cold(to, 0);
        break;
      case '1':
        StoreU32Cold(to, 1);
        break;
      case 'v':
        StoreU32Cold(to, zero);
        StoreU32Cold(to + 4, zero);
        StoreU32Cold(to + 8, zero);
        StoreU32Cold(to + 12, one);
        break;
    }
  }
}

[[gnu::always_inline]] inline void ApplyStores(uint32_t at,
                                               std::initializer_list<ResetStore> stores) {
  const uint32_t zero = guest::LoadU32(G::zero_address());
  const uint32_t one = guest::LoadU32(G::one_address());
  // In plain memory: the stores' span translated once, the same stores in
  // the same order straight into it.
  int32_t lo, hi;
  StoreSpan(stores, &lo, &hi);
  if (lo < hi) {
    if (uint8_t* base = guest::PlainRange(at + uint32_t(lo), uint32_t(hi - lo))) [[likely]] {
      WriteStores(base - lo, stores, zero, one);
      return;
    }
  }
  StoreEach(at, stores, zero, one);
}

// Whether the `size` bytes at `a` and `b` are the same: 16 at a time
// (SSE2), stopping at the first that differ.
bool SameBytes(const uint8_t* a, const uint8_t* b, uint32_t size) {
  uint32_t i = 0;
  for (; i + 16 <= size; i += 16) {
    const simde__m128i x = simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(a + i));
    const simde__m128i y = simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(b + i));
    if (simde_mm_movemask_epi8(simde_mm_cmpeq_epi8(x, y)) != 0xFFFF) {
      return false;
    }
  }
  return std::memcmp(a + i, b + i, size - i) == 0;
}

// How many of the `count` elements `stride` bytes apart from `base` hold
// `pattern`'s bytes before the first that doesn't (SameBytes on each in
// turn). A trail's 128-byte points, compared every tick: the pattern held
// in registers and each point's eight compares joined before one test,
// rather than a test and branch every 16 bytes (the answer is the same;
// only a point that differs is read whole).
uint32_t CountSameElements(const uint8_t* base, const uint8_t* pattern, uint32_t stride,
                           uint32_t count) {
  if (stride == 128) {
    simde__m128i p[8];
    for (int k = 0; k < 8; k++) {
      p[k] = simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(pattern + 16 * k));
    }
    for (uint32_t i = 0; i < count; i++) {
      const uint8_t* e = base + size_t(128) * i;
      simde__m128i all = simde_mm_cmpeq_epi8(
          simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(e)), p[0]);
      for (int k = 1; k < 8; k++) {
        all = simde_mm_and_si128(
            all, simde_mm_cmpeq_epi8(
                     simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(e + 16 * k)),
                     p[k]));
      }
      if (simde_mm_movemask_epi8(all) != 0xFFFF) {
        return i;
      }
    }
    return count;
  }
  uint32_t same = 0;
  while (same < count && SameBytes(base + size_t(stride) * same, pattern, stride)) {
    same++;
  }
  return same;
}

// ApplyStores on `count` elements `stride` bytes apart from `first`, in
// order: a pool's elements reset (a trail's ~500 points and the sparks every
// tick), the whole pool translated once.
[[gnu::always_inline]] inline void ApplyStoresRepeated(
    uint32_t first, uint32_t stride, uint32_t count, std::initializer_list<ResetStore> stores) {
  if (count == 0) {
    return;
  }
  const uint32_t zero = guest::LoadU32(G::zero_address());
  const uint32_t one = guest::LoadU32(G::one_address());
  int32_t lo, hi;
  StoreSpan(stores, &lo, &hi);
  const uint64_t span = uint64_t(stride) * (count - 1) + uint64_t(hi - lo);
  if (lo < hi && span <= UINT32_MAX) {
    if (uint8_t* base = guest::PlainRange(first + uint32_t(lo), uint32_t(span))) [[likely]] {
      // The same bytes in every element: written once into a pattern (in
      // the stores' order, so a later store over an earlier one wins as
      // before), then each element's written runs copied from it.
      const uint32_t width = uint32_t(hi - lo);
      if (width <= 512) {
        uint8_t pattern[512];
        bool written[512] = {};
        WriteStores(pattern - lo, stores, zero, one);
        for (const ResetStore& st : stores) {
          const int32_t end = st.offset + (st.kind == 'v' ? 16 : 4);
          for (int32_t b = st.offset; b < end; b++) {
            written[b - lo] = true;
          }
        }
        struct Run {
          uint32_t at, size;
        };
        Run runs[64];
        uint32_t run_count = 0;
        bool fits = true;
        for (uint32_t b = 0; b < width && fits;) {
          if (!written[b]) {
            b++;
            continue;
          }
          uint32_t e = b;
          while (e < width && written[e]) {
            e++;
          }
          if (run_count == std::size(runs)) {
            fits = false;
            break;
          }
          runs[run_count++] = {b, e - b};
          b = e;
        }
        if (fits && run_count == 1 && runs[0].at == 0 && runs[0].size == stride) {
          // Every byte of every element written (a trail's points): the
          // pool is the pattern over and over. The elements already holding
          // it (a pool reset again with nothing written to it since)
          // are left as they are: writing their bytes again
          // changes nothing, and comparing them reads the pool once where
          // copying would read and dirty it. The first element that differs
          // and every one after it filled by doubling what's done (each
          // copy from bytes already written, never overlapping).
          const size_t total = size_t(stride) * count;
          const uint32_t same = CountSameElements(base, pattern, stride, count);
          if (same == count) {
            return;
          }
          uint8_t* rest = base + size_t(stride) * same;
          const size_t rest_total = total - size_t(stride) * same;
          std::memcpy(rest, pattern, stride);
          size_t filled = stride;
          while (filled < rest_total) {
            const size_t n = std::min(filled, rest_total - filled);
            std::memcpy(rest + filled, rest, n);
            filled += n;
          }
          return;
        }
        if (fits) {
          for (uint32_t i = 0; i < count; i++) {
            uint8_t* element = base + size_t(stride) * i;
            for (uint32_t r = 0; r < run_count; r++) {
              std::memcpy(element + runs[r].at, pattern + runs[r].at, runs[r].size);
            }
          }
          return;
        }
      }
      for (uint32_t i = 0; i < count; i++) {
        WriteStores(base - lo + size_t(stride) * i, stores, zero, one);
      }
      return;
    }
  }
  for (uint32_t i = 0; i < count; i++) {
    StoreEach(first + stride * i, stores, zero, one);
  }
}

// One identity row as stvx stores it: at `to` rounded down to 16 bytes,
// 1.0 in word `column`, 0.0 elsewhere.
void StoreIdentityRow(uint32_t to, uint32_t column) {
  const uint32_t at = to & ~0xFu;
  for (uint32_t i = 0; i < 4; i++) {
    guest::StoreU32(at + 4 * i, i == column ? kFloatOne : 0);
  }
}

// A sprite's state as LightSprite::Reset, ModelSprite::Reset and
// Marker::Reset clear it (the first part, the same in the three).
void ClearSpriteVectors(uint32_t sprite) {
  ApplyStores(sprite, {{48, 'v'}, {64, 'v'}, {32, 'v'}, {80, '0'}, {84, '0'}, {88, '0'},
                             {92, '1'}, {0, 'v'}, {16, 'v'}});
}

}  // namespace

void LightSpriteReset(uint32_t sprite) {
  ITC_NATIVE_RUNNING("sub_8211E9F0 LightSprite::Reset");
  const schema::LightSprite self(sprite);
  ApplyStores(sprite, {{272, 'v'}});
  const uint32_t inner = self.sprite_address();
  ClearSpriteVectors(inner);
  ApplyStores(inner, {{96, '0'}, {100, 'z'}, {108, '0'}, {104, 'z'}});
  schema::OverlaySpriteEntry(inner).set_unknown_116(4);
  schema::OverlaySpriteEntry(inner).set_kind(0);
}

void ModelSpriteReset(uint32_t sprite) {
  ITC_NATIVE_RUNNING("sub_8211F430 ModelSprite::Reset");
  const schema::ModelSprite self(sprite);
  const uint32_t inner = self.sprite_address();
  ClearSpriteVectors(inner);
  ApplyStores(inner, {{96, '0'}, {108, '0'}, {100, 'z'}, {128, '0'}, {104, 'z'}});
  schema::OverlaySpriteEntry(inner).set_kind(9);
  schema::OverlaySpriteEntry(inner).set_unknown_120(9);
  schema::OverlaySpriteEntry(inner).set_unknown_116(4);
  schema::OverlaySpriteEntry(inner).set_unknown_124(12);
  ApplyStores(sprite, {{368, 'v'}, {384, 'v'}});
  self.set_unknown_404(-1);
  self.set_unknown_408(-1);
  for (uint32_t i = 0; i < 10; i++) {
    ApplyStores(self.unknown_416_address() + 16 * i, {{0, 'v'}});
  }
}

void SpriteResetStyle2(uint32_t sprite) {
  ITC_NATIVE_RUNNING("sub_82123A00 Sprite::ResetStyle2");
  ApplyStores(sprite, {{12, 'o'}, {28, 'o'}, {44, 'o'}, {60, 'o'}, {64, '0'}, {68, '0'}});
  schema::OverlaySprite(sprite).set_address_mode(2);
  for (uint32_t row = 0; row < 4; row++) {
    StoreIdentityRow(schema::OverlaySprite(sprite).matrix_address() + 16 * row, row);
  }
  ApplyStores(sprite, {{92, 'o'}, {108, 'o'}});
}

void TrailReset(uint32_t trail) {
  ITC_NATIVE_RUNNING("sub_82129498 Trail::Reset");
  const schema::Trail self(trail);
  ApplyStores(trail, {{64128, '0'}, {64132, '0'}, {64136, '0'}, {64144, 'v'}});
  // The points' stores don't reach the capacity (+104, before the points),
  // read once.
  ApplyStoresRepeated(self.points_address(), 128, self.capacity(),
                      {{0, 'v'}, {16, 'v'}, {64, 'v'}, {96, 'v'}, {80, 'v'}, {32, '0'}, {36, '0'},
                       {40, '0'}, {44, '1'}, {52, 'z'}, {56, 'z'}, {112, '0'}, {124, 'z'},
                       {60, '0'}, {116, '0'}, {48, '0'}, {120, '0'}});
}

namespace {

// `size` bytes at `address` when all are in the heap block: their host bytes
// (the guest's order), which can't hold the image's constants (the game's
// 0.0 and 1.0, the puff size), so those can be read once for all the stores.
uint8_t* HeapRange(uint32_t address, uint32_t size) {
  const uint32_t heap = address - memory::kHeapStart;
  if (heap < memory::kHeapBytes && memory::kHeapBytes - heap >= size) [[likely]] {
    return memory::g_heap + heap;
  }
  return nullptr;
}

// StoreIdentityRow at host bytes: `p` the emitter's, `emitter` its address
// (the row's place rounded down to 16 as an address).
void WriteIdentityRow(uint8_t* p, uint32_t emitter, uint32_t to, uint32_t column) {
  uint8_t* at = p + ((to & ~0xFu) - emitter);
  for (uint32_t i = 0; i < 4; i++) {
    guest::StoreU32At(at + 4 * i, i == column ? kFloatOne : 0);
  }
}

}  // namespace

void SmokeEmitterReset(uint32_t emitter) {
  ITC_NATIVE_RUNNING("sub_8212A218 SmokeEmitter::Reset");
  const schema::SmokePuff self(emitter);
  // The emitter in the heap (each smoke's 45, reset together every tick):
  // translated once, the constants read once, then the same stores in the
  // same order straight into it. The identity rows (rounded down to 16
  // from +144 and on) stay inside the 720 bytes.
  if (uint8_t* p = HeapRange(emitter, schema::SmokePuff::kSize)) [[likely]] {
    const uint32_t zero = guest::LoadU32(G::zero_address());
    const uint32_t one = guest::LoadU32(G::one_address());
    const uint32_t size = guest::LoadU32(G::smoke_puff_size_address());
    WriteStores(p, {{48, 'v'}, {64, 'v'}, {32, 'v'}, {208, 'v'}}, zero, one);
    WriteIdentityRow(p, emitter, self.frame_address() + 16, 1);
    WriteIdentityRow(p, emitter, self.frame_address(), 0);
    WriteIdentityRow(p, emitter, self.frame_address() + 48, 3);
    WriteIdentityRow(p, emitter, self.frame_address() + 32, 2);
    WriteStores(p,
                {{0, 'v'}, {16, 'v'}, {80, '0'}, {84, '0'}, {88, '0'}, {92, '1'}, {104, 'z'},
                 {120, 'z'}, {108, '0'}, {124, 'z'}, {96, '0'}, {100, 'z'}},
                zero, one);
    guest::StoreU32At(p + 128, 10);  // particle_count
    WriteStores(p, {{116, 'z'}}, zero, one);
    guest::StoreU32At(p + 112, size);  // emit_size
    guest::StoreU32At(p + 224, size);  // frame_value
    WriteStores(p, {{228, 'z'}}, zero, one);
    for (uint32_t i = 0; i < 10; i++) {
      WriteStores(p + 240 + 48 * i, {{0, 'v'}, {16, 'v'}, {32, '0'}, {36, '0'}, {40, '0'}}, zero,
                  one);
    }
    return;
  }
  ApplyStores(emitter, {{48, 'v'}, {64, 'v'}, {32, 'v'}, {208, 'v'}});
  // The original's order: rows 1, 0, 3, 2.
  StoreIdentityRow(self.frame_address() + 16, 1);
  StoreIdentityRow(self.frame_address(), 0);
  StoreIdentityRow(self.frame_address() + 48, 3);
  StoreIdentityRow(self.frame_address() + 32, 2);
  ApplyStores(emitter,
              {{0, 'v'}, {16, 'v'}, {80, '0'}, {84, '0'}, {88, '0'}, {92, '1'}, {104, 'z'},
               {120, 'z'}, {108, '0'}, {124, 'z'}, {96, '0'}, {100, 'z'}});
  self.set_particle_count(10);
  ApplyStores(emitter, {{116, 'z'}});
  const uint32_t size = guest::LoadU32(G::smoke_puff_size_address());
  guest::StoreU32(self.emit_size_address(), size);
  self.set_frame_value(size);
  ApplyStores(emitter, {{228, 'z'}});
  for (uint32_t i = 0; i < 10; i++) {
    ApplyStores(self.particles_address() + 48 * i, {{0, 'v'}, {16, 'v'}, {32, '0'}, {36, '0'}, {40, '0'}});
  }
}

void SmokeEmitterConstruct(uint32_t emitter) {
  ITC_NATIVE_RUNNING("sub_8212B230 SmokeEmitter::SmokeEmitter");
  const schema::SmokePuff self(emitter);
  ApplyStores(emitter, {{12, 'o'}, {28, 'o'}, {44, 'o'}, {60, 'o'}, {76, 'o'}, {156, 'o'},
                              {172, 'o'}, {188, 'o'}, {204, 'o'}, {220, 'o'}});
  for (uint32_t i = 0; i < 10; i++) {
    ApplyStores(self.particles_address() + 48 * i, {{12, 'o'}, {28, 'o'}});
  }
}

void ParticlesBResetEntry(uint32_t entry) {
  ITC_NATIVE_RUNNING("sub_8212B3E8 ParticlesB::ResetEntry");
  ApplyStores(entry,
              {{48, 'v'}, {64, 'v'}, {32, 'v'}, {0, 'v'}, {16, 'v'}, {80, '0'}, {84, '0'},
               {88, '0'}, {92, '1'}, {104, 'z'}, {100, 'z'}, {108, '0'}, {112, 'z'}, {96, '0'},
               {116, '1'}, {128, 'v'}, {144, 'v'}, {160, '0'}, {164, '0'}});
}

void ParticlesCReset(schema::ParticlesCData* c) {
  ITC_NATIVE_RUNNING("sub_8212C0E8 ParticlesC::Reset");
  // The game's 0.0 and 1.0 words (as the original stores them).
  const float zero = std::bit_cast<float>(guest::LoadU32(G::zero_address()));
  const float one = std::bit_cast<float>(guest::LoadU32(G::one_address()));
  c->speed = zero;
  c->oldest = 0;
  c->newest = 0;
  c->count = 0;
  c->position_x = zero;
  c->position_y = zero;
  c->position_z = zero;
  c->position_w = one;
  const float unit[4] = {zero, zero, zero, one};
  schema::ParticlesCEntryData* entries = ParticlesCEntries(c);
  for (uint32_t i = 0; i < c->capacity; i++) {
    schema::ParticlesCEntryData& e = entries[i];
    uint8_t* bytes = reinterpret_cast<uint8_t*>(&e);
    for (size_t at : {offsetof(schema::ParticlesCEntryData, position_x),
                      offsetof(schema::ParticlesCEntryData, origin_x),
                      offsetof(schema::ParticlesCEntryData, velocity_x),
                      offsetof(schema::ParticlesCEntryData, right_x),
                      offsetof(schema::ParticlesCEntryData, up_x)}) {
      std::memcpy(bytes + at, unit, sizeof(unit));
    }
    e.red = 0;
    e.green = 0;
    e.blue = 0;
    e.alpha_int = 1;
    e.size = zero;
    e.alpha = zero;
    e.life = 0;
    e.shown = 0;
    e.unknown_112 = 0;
    e.age = 0.0f;
    e.share = 0.0f;
    e.tick = 0;
  }
  // Delta time's once-a-tick ring (ours).
  c->tick_emits = 0;
  c->tick_serial = 0;
  std::memset(c->tick_jitter, 0, sizeof(c->tick_jitter));
}

void ParticlesCReset(uint32_t handle) {
  ParticlesCReset(ParticlesCOf(handle));
}

void MarkerReset(uint32_t marker) {
  ITC_NATIVE_RUNNING("sub_8212CC38 Marker::Reset");
  const schema::Marker self(marker);
  ApplyStores(marker, {{272, 'v'}, {288, '1'}});
  const uint32_t inner = self.sprite_address();
  ClearSpriteVectors(inner);
  ApplyStores(inner, {{96, '0'}, {100, 'z'}, {108, '0'}, {104, 'z'}, {112, '0'}});
}

void SparksReset(uint32_t sparks) {
  ITC_NATIVE_RUNNING("sub_8212D6E0 Sparks::Reset");
  const schema::Sparks self(sparks);
  ApplyStores(sparks,
              {{28932, '0'}, {28936, '0'}, {28940, '0'}, {28928, '0'}, {28960, 'v'},
               {28992, 'v'}, {29008, 'v'}, {28976, '0'}});
  ApplyStoresRepeated(self.random_vectors_address(), 16, 50, {{0, 'v'}});
  // The sparks' stores don't reach the capacity (+104, before the sparks),
  // read once.
  ApplyStoresRepeated(self.sparks_address(), 144, self.capacity(),
                      {{48, 'v'}, {64, 'v'}, {32, 'v'}, {0, 'v'}, {16, 'v'}, {112, 'v'},
                       {80, '0'}, {84, '0'}, {88, '0'}, {92, '1'}, {100, 'z'}, {104, 'z'},
                       {108, '0'}, {136, 'z'}, {128, '0'}, {96, '0'}, {132, '0'}});
}

}  // namespace race_overlays

namespace race_overlays {

uint32_t SmokeInRegion(uint32_t smoke, uint32_t point) {
  ITC_NATIVE_RUNNING("sub_8212A868 Smoke::InRegion");
  const schema::Smoke self(smoke);
  const double ax = guest::LoadFloat(self.region_rear_address());
  const double ay = guest::LoadFloat(self.region_rear_address() + 4);
  const double az = guest::LoadFloat(self.region_rear_address() + 8);
  const double bx = guest::LoadFloat(self.region_front_address());
  const double by = guest::LoadFloat(self.region_front_address() + 4);
  const double bz = guest::LoadFloat(self.region_front_address() + 8);
  const double px = guest::LoadFloat(point + 0);
  const double py = guest::LoadFloat(point + 4);
  const double pz = guest::LoadFloat(point + 8);
  const uint32_t one = guest::LoadU32(G::one_address());
  auto bits = [](float f) { return std::bit_cast<uint32_t>(f); };
  const simde__m128 a_b = VectorOf(bits(Difference(ax, bx)), bits(Difference(ay, by)),
                                   bits(Difference(az, bz)), one);
  const simde__m128 p_a = VectorOf(bits(Difference(px, ax)), bits(Difference(py, ay)),
                                   bits(Difference(pz, az)), one);
  const simde__m128 b_a = VectorOf(bits(Difference(bx, ax)), bits(Difference(by, ay)),
                                   bits(Difference(bz, az)), one);
  const simde__m128 p_b = VectorOf(bits(Difference(px, bx)), bits(Difference(py, by)),
                                   bits(Difference(pz, bz)), one);
  const uint32_t csr = Fpscr::getcsr();
  const uint32_t flushing = csr | uint32_t(Fpscr::FlushMask);
  // Each in its own window (the same results: the control word is the same
  // for both); the second had been moved past the restore before the
  // barriers.
  const simde__m128 past_a = Flushing(csr, flushing, Dot3, p_a, a_b);
  const simde__m128 past_b = Flushing(csr, flushing, Dot3, p_b, b_a);
  const double zero = G::zero();
  if (!(double(std::bit_cast<float>(WordOf(past_a, 0))) < zero)) {
    return 0;
  }
  return double(std::bit_cast<float>(WordOf(past_b, 0))) < zero ? 1 : 0;
}

namespace {

// fadds or fsubs of two singles (`add` or not), rounded to single, with the
// first operand's NaN (quieted) where both are NaNs.
uint32_t KeepFirstNaN(uint32_t a, uint32_t b, bool add) {
  const float x = std::bit_cast<float>(a);
  const float y = std::bit_cast<float>(b);
  if (std::isnan(x)) {
    return a | 0x00400000;
  }
  if (std::isnan(y)) {
    return b | 0x00400000;
  }
  return std::bit_cast<uint32_t>(add ? float(double(x) + double(y)) : float(double(x) - double(y)));
}

}  // namespace

bool SparksUpdate(uint32_t sparks) {
  ITC_NATIVE_RUNNING("sub_8212DDC8 Sparks::Update");
  const schema::Sparks self(sparks);
  const int32_t count = int32_t(self.count());
  if (count <= 0) {
    return true;
  }
  const int32_t capacity = int32_t(self.capacity());
  const int32_t head = int32_t(self.oldest());
  if (capacity == 0 || capacity == -1 || head < 0 || head == INT32_MAX) {
    return false;
  }
  // The entries the loop reaches stay below 4 GB (no address wraps onto
  // the capacity, which the loop reads again).
  const uint64_t last_index =
      std::max<uint64_t>(uint64_t(head), uint64_t(std::abs(int64_t(capacity))));
  if (uint64_t(sparks) + 128 + 144 * (last_index + 1) > (uint64_t(1) << 32)) {
    return false;
  }
  const schema::OverlayParams table = self.params();
  const double zero = G::zero();
  const double one = G::one();
  const uint32_t zero_word = guest::LoadU32(G::zero_address());
  int32_t index = head;
  for (int32_t left = count; left > 0; left--) {
    const schema::Spark entry(self.sparks_address() + 144 * uint32_t(index));
    const int32_t life = int32_t(entry.life() - 1);
    entry.set_life(uint32_t(life));
    if (life < 0) {
      entry.set_life(0);
    }
    if (!(int32_t(entry.life()) > 0)) {
      entry.set_shown(0);
      const int32_t next = int32_t(self.oldest() + 1);
      const int32_t modulo = int32_t(self.capacity());
      const uint32_t remaining = self.count() - 1;
      self.set_oldest(uint32_t(next % modulo));
      self.set_count(remaining);
    }
    const uint32_t fade_ticks = table.fade_ticks();
    uint32_t brightness_word = guest::LoadU32(table.alpha_address());
    const uint32_t now = entry.life();
    if (fade_ticks > now) {
      const float ticks = float(double(fade_ticks));
      const float life_now = float(double(int32_t(now)));
      const float step = float(one / double(ticks));
      const float scaled = float(double(step) * double(life_now));
      brightness_word = std::bit_cast<uint32_t>(
          float(double(scaled) * double(table.alpha())));
    }
    // The original keeps this one as a double (it may be the product), so
    // a signaling NaN from the table comes back quieted.
    if (std::isnan(std::bit_cast<float>(brightness_word))) {
      brightness_word |= 0x00400000;
    }
    guest::StoreU32(entry.alpha_address(), brightness_word);
    if (double(std::bit_cast<float>(brightness_word)) < zero) {
      guest::StoreU32(entry.alpha_address(), zero_word);
    }
    const uint32_t most = guest::LoadU32(table.alpha_address());
    if (double(std::bit_cast<float>(most)) < double(entry.alpha())) {
      guest::StoreU32(entry.alpha_address(), most);
    }
    entry.set_alpha_int(uint32_t(Fctiwz(double(entry.alpha()))));
    // Where both operands are NaNs, the translated code (subss and addss
    // with the position as the destination, seen in the disassembly) keeps
    // the position's, quieted.
    for (uint32_t i = 0; i < 3; i++) {
      guest::StoreU32(entry.offset_address() + 4 * i,
                      KeepFirstNaN(guest::LoadU32(entry.position_address() + 4 * i),
                                   guest::LoadU32(entry.origin_address() + 4 * i), false));
    }
    for (uint32_t i = 0; i < 3; i++) {
      guest::StoreU32(entry.position_address() + 4 * i,
                      KeepFirstNaN(guest::LoadU32(entry.position_address() + 4 * i),
                                   guest::LoadU32(entry.velocity_address() + 4 * i), true));
    }
    index = (index + 1) % int32_t(self.capacity());
  }
  return true;
}

}  // namespace race_overlays

namespace race_overlays {

namespace {

// Overlay::Overlay, then the class's vtable.
void ConstructOverlay(uint32_t overlay, uint32_t vtable) {
  OverlayConstruct(overlay);
  schema::Overlay(overlay).set_vtable(vtable);
}

}  // namespace

void LightSpriteConstruct(uint32_t sprite) {
  ITC_NATIVE_RUNNING("sub_8211F060 LightSprite::LightSprite");
  ConstructOverlay(sprite, schema::LightSprite::kVtable);
  ApplyStores(sprite, {{156, 'o'}, {172, 'o'}, {188, 'o'}, {204, 'o'}, {220, 'o'}, {284, 'o'}});
}

void ModelSpriteConstruct(uint32_t sprite) {
  ITC_NATIVE_RUNNING("sub_82122880 ModelSprite::ModelSprite");
  const schema::ModelSprite self(sprite);
  ConstructOverlay(sprite, schema::ModelSprite::kVtable);
  ApplyStores(sprite,
              {{236, 'o'}, {252, 'o'}, {268, 'o'}, {284, 'o'}, {300, 'o'}, {380, 'o'}, {396, 'o'}});
  for (uint32_t i = 0; i < 10; i++) {
    ApplyStores(self.unknown_416_address() + 12 + 16 * i, {{0, 'o'}});
  }
}

void TrailConstruct(uint32_t trail) {
  ITC_NATIVE_RUNNING("sub_8212A140 Trail::Trail");
  const schema::Trail self(trail);
  ConstructOverlay(trail, schema::Trail::kVtable);
  for (uint32_t i = 0; i < 500; i++) {
    ApplyStores(self.points_address() + 128 * i, {{12, 'o'}, {28, 'o'}, {76, 'o'}, {92, 'o'}, {108, 'o'}});
  }
  ApplyStores(trail, {{64156, 'o'}});
}

void SmokeConstruct(uint32_t smoke) {
  ITC_NATIVE_RUNNING("sub_8212B2E8 Smoke::Smoke");
  const schema::Smoke self(smoke);
  OverlayConstruct(smoke);
  self.set_unknown_116(0);
  self.set_vtable(schema::Smoke::kVtable);
  for (uint32_t i = 0; i < 45; i++) {
    SmokeEmitterConstruct(self.puffs_address() + 720 * i);
  }
  ApplyStores(smoke, {{32556, 'o'}, {32572, 'o'}, {32588, 'o'}, {32604, 'o'}, {32620, 'o'}});
}

void ParticlesCConstruct(schema::ParticlesCData* c) {
  ITC_NATIVE_RUNNING("sub_8212CAF8 ParticlesC::ParticlesC");
  const float one = std::bit_cast<float>(guest::LoadU32(G::one_address()));
  c->vtable = schema::Overlay::kVtable;
  c->vtable = schema::ParticlesC::kVtable;
  // The game's object had 20 entries; every slot is set the same.
  schema::ParticlesCEntryData* entries = ParticlesCEntries(c);
  for (uint32_t i = 0; i < kParticlesCSlots; i++) {
    schema::ParticlesCEntryData& e = entries[i];
    e.right_w = one;
    e.up_w = one;
    e.velocity_w = one;
    e.position_w = one;
    e.origin_w = one;
  }
  c->position_w = one;
}

void ParticlesCInit(schema::ParticlesCData* c, uint32_t setup, uint32_t capacity) {
  ITC_NATIVE_RUNNING("sub_8212C0C0 ParticlesC::Init");
  if (capacity > kParticlesCSlots) [[unlikely]] {
    ITC_LOG_ERROR("race overlays: ParticlesC::Init asked for {} entries, room for {}",
                  capacity, kParticlesCSlots);
    capacity = kParticlesCSlots;
  }
  c->capacity = capacity;
  // Delta time (ParticlesCStep): the game's capacity runs the once-a-tick
  // ring that keeps rand()'s draws to the ticks; the entries use every slot.
  c->tick_capacity = capacity;
  if (frame_pacing::DeltaTimeOn()) {
    c->capacity = kParticlesCSlots;
  }
  c->params = guest::LoadU32(setup + 8);
  // The original's tail call through the vtable's slot 3 (ParticlesC::Reset).
  ParticlesCReset(c);
}

void ParticlesCDestruct(schema::ParticlesCData* c) {
  ITC_NATIVE_RUNNING("sub_8212CB70 ParticlesC::~ParticlesC");
  c->vtable = schema::ParticlesC::kVtable;
  c->vtable = schema::Overlay::kVtable;
}

void MarkerConstruct(uint32_t marker) {
  ITC_NATIVE_RUNNING("sub_8212D620 Marker::Marker");
  ConstructOverlay(marker, schema::Marker::kVtable);
  ApplyStores(marker, {{140, 'o'}, {156, 'o'}, {172, 'o'}, {188, 'o'}, {204, 'o'}, {284, 'o'}});
}

void SparksConstruct(uint32_t sparks) {
  ITC_NATIVE_RUNNING("sub_8212E9A0 Sparks::Sparks");
  const schema::Sparks self(sparks);
  ConstructOverlay(sparks, schema::Sparks::kVtable);
  for (uint32_t i = 0; i < 200; i++) {
    ApplyStores(self.sparks_address() + 144 * i,
                {{12, 'o'}, {28, 'o'}, {44, 'o'}, {60, 'o'}, {76, 'o'}, {124, 'o'}});
  }
  ApplyStores(sparks, {{28972, 'o'}, {29004, 'o'}, {29020, 'o'}});
  for (uint32_t i = 0; i < 50; i++) {
    ApplyStores(self.random_vectors_address() + 12 + 16 * i, {{0, 'o'}});
  }
}

namespace {

constexpr uint32_t kParticleConstructor = 0x8212B3D0;  // Particle::Particle
constexpr uint32_t kEmptyDestructor = 0x82106540;      // blr

// The deleting destructors' frees: 0 or a block the layer gave.
bool Deletable(uint32_t block) {
  return block == 0 || memory::IsHeapBlock(block);
}

}  // namespace

void ParticlesBConstruct(uint32_t particles) {
  ITC_NATIVE_RUNNING("sub_8212BFE8 ParticlesB::ParticlesB");
  const schema::ParticlesB self(particles);
  ConstructOverlay(particles, schema::ParticlesB::kVtable);
  for (uint32_t i = 0; i < 15; i++) {
    const uint32_t entry = self.entries_address() + 176 * i;
    ApplyStores(entry, {{12, 'o'}, {28, 'o'}, {44, 'o'}, {60, 'o'}, {76, 'o'}});
    // Particle::Particle is native, so the helper calls no guest code.
    c_runtime::VectorConstruct(schema::ParticlesBEntry(entry).particle_address(), 48, 1, kParticleConstructor, nullptr, nullptr);
  }
  ApplyStores(particles, {{2796, 'o'}, {2812, 'o'}});
}

void SmokeDestruct(uint32_t smoke) {
  ITC_NATIVE_RUNNING("sub_8212B288 Smoke::~Smoke");
  const schema::Smoke self(smoke);
  self.set_vtable(schema::Smoke::kVtable);
  for (int32_t i = 44; i >= 0; i--) {
    c_runtime::VectorDestruct(schema::SmokePuff(self.puffs_address() + 720 * uint32_t(i))
                                  .particles_address(),
                              48, 10,

                              kEmptyDestructor, nullptr, nullptr);
  }
  OverlayConstruct(smoke);
}

bool SmokeDeletingDestructor(uint32_t smoke, uint32_t flags) {
  ITC_NATIVE_RUNNING("sub_8212B358 Smoke::~Smoke (deleting)");
  if ((flags & 1) != 0 && !Deletable(smoke)) {
    return false;
  }
  SmokeDestruct(smoke);
  if ((flags & 1) != 0) {
    memory::crt::OperatorDelete(smoke);
  }
  return true;
}

void ParticlesBDestruct(uint32_t particles) {
  ITC_NATIVE_RUNNING("sub_8212BF88 ParticlesB::~ParticlesB");
  schema::ParticlesB(particles).set_vtable(schema::ParticlesB::kVtable);
  for (int32_t i = 14; i >= 0; i--) {
    c_runtime::VectorDestruct(schema::ParticlesBEntry(schema::ParticlesB(particles)
                                                                    .entries_address() +
                                                                176 * uint32_t(i))
                                  .particle_address(),
                              48, 1,

                              kEmptyDestructor, nullptr, nullptr);
  }
  OverlayConstruct(particles);
}

bool ParticlesBDeletingDestructor(uint32_t particles, uint32_t flags) {
  ITC_NATIVE_RUNNING("sub_8212C070 ParticlesB::~ParticlesB (deleting)");
  if ((flags & 1) != 0 && !Deletable(particles)) {
    return false;
  }
  ParticlesBDestruct(particles);
  if ((flags & 1) != 0) {
    memory::crt::OperatorDelete(particles);
  }
  return true;
}

void SmokeReset(uint32_t smoke) {
  ITC_NATIVE_RUNNING("sub_8212A9E0 Smoke::Reset");
  const schema::Smoke self(smoke);
  ApplyStores(smoke, {{32528, '0'}, {32532, '0'}, {32536, '0'}, {32544, 'v'}, {32576, 'v'},
                            {32560, 'v'}});
  for (uint32_t i = 0; i < self.capacity(); i++) {
    SmokeEmitterReset(self.puffs_address() + 720 * i);
  }
}

void ParticlesBReset(uint32_t particles) {
  ITC_NATIVE_RUNNING("sub_8212BA98 ParticlesB::Reset");
  const schema::ParticlesB self(particles);
  ApplyStores(particles, {{2768, '0'}, {2772, '0'}, {2776, '0'}, {2784, 'v'}, {2800, 'v'}});
  for (uint32_t i = 0; i < self.capacity(); i++) {
    ParticlesBResetEntry(self.entries_address() + 176 * i);
  }
}

}  // namespace race_overlays

namespace race_overlays {

namespace {

// The index after `index` modulo `capacity` (divw, then the remainder, as
// the originals do it).
int32_t NextIndex(int32_t index, int32_t capacity) {
  const int32_t next = int32_t(uint32_t(index) + 1);
  return int32_t(uint32_t(next) - uint32_t(next / capacity) * uint32_t(capacity));
}

// Whether an update loop over 'capacity' entries of `bytes` from `first`,
// starting at `head`, stays below 4 GB, and the original can't trap (a
// capacity of 0 or -1, a head below 0 or INT_MAX).
bool EntriesInRange(uint32_t first, uint32_t bytes, int32_t capacity, int32_t head) {
  if (capacity == 0 || capacity == -1 || head < 0 || head == INT32_MAX) {
    return false;
  }
  const uint64_t last_index =
      std::max<uint64_t>(uint64_t(head), uint64_t(std::abs(int64_t(capacity))));
  return uint64_t(first) + uint64_t(bytes) * (last_index + 1) <= (uint64_t(1) << 32);
}

// int to float as the originals do it (stored as a doubleword, fcfid, frsp).
float FloatOf(int64_t value) {
  return float(double(value));
}

}  // namespace

bool SmokeUpdate(uint32_t smoke, uint32_t* r3) {
  ITC_NATIVE_RUNNING("sub_8212AA78 Smoke::Update");
  const schema::Smoke self(smoke);
  const schema::OverlayParams table = self.params();
  int32_t count = int32_t(self.count());
  if (count == 0) {
    return true;
  }
  int32_t index = int32_t(self.oldest());
  if (!EntriesInRange(self.puffs_address(), kSmokeBytes,
                      int32_t(self.capacity()), index)) {
    return false;
  }
  auto emitter_at = [&](int32_t i) { return self.puffs_address() + kSmokeBytes * uint32_t(i); };
  schema::SmokePuff emitter(emitter_at(index));
  // The oldest emitter, when its life is out, is reset and dropped (the
  // head and count read again after the reset).
  if (!(int32_t(emitter.life()) > 0)) {
    SmokeEmitterReset(emitter.address);
    const int32_t head = int32_t(self.oldest());
    const int32_t capacity = int32_t(self.capacity());
    count = int32_t(self.count() - 1);
    self.set_count(uint32_t(count));
    index = NextIndex(head, capacity);
    self.set_oldest(uint32_t(index));
    if (count != 0) {
      emitter = schema::SmokePuff(emitter_at(index));
    }
  }
  if (!(count > 0)) {
    return true;
  }
  const double zero = G::zero();
  const double one = G::one();
  const uint32_t zero_word = guest::LoadU32(G::zero_address());
  for (; count > 0; count--) {
    const int32_t life_left = int32_t(emitter.life() - 1);
    emitter.set_life(uint32_t(life_left));
    if (life_left < 0) {
      emitter.set_life(0);
    }
    const uint32_t life = emitter.life();
    if (table.life() - life > 1) {
      emitter.set_shown(1);
    }
    // The size: +124 plus +116 x +124 x (the table's life - life) / the
    // table's life.
    const uint32_t most = table.life();
    const double size_from = emitter.start_size();
    const double growth = emitter.growth();
    double size = float(growth * size_from);
    size = float(size * double(FloatOf(int64_t(uint32_t(most - life)))));
    size = float(size / double(FloatOf(int64_t(most))));
    emitter.set_size(float(size + size_from));
    // The fade: +120 times life / the table's +12 while life is below it.
    const uint32_t fade_ticks = table.fade_ticks();
    const uint32_t most_fade_word = guest::LoadU32(emitter.most_alpha_address());
    const double most_fade = std::bit_cast<float>(most_fade_word);
    if (fade_ticks > life) {
      double fade = float(one / double(FloatOf(int64_t(fade_ticks))));
      fade = float(fade * double(FloatOf(int64_t(int32_t(life)))));
      emitter.set_alpha(float(fade * most_fade));
    } else {
      guest::StoreU32(emitter.alpha_address(), most_fade_word);
    }
    if (double(emitter.alpha()) < zero) {
      guest::StoreU32(emitter.alpha_address(), zero_word);
    }
    if (most_fade < double(emitter.alpha())) {
      guest::StoreU32(emitter.alpha_address(), most_fade_word);
    }
    emitter.set_alpha_int(uint32_t(Fctiwz(double(emitter.alpha()))));
    // The particles drift by their velocity (+16) and show (+36 = 1),
    // unless the region is on and they're inside it.
    for (int32_t i = 0; i < int32_t(emitter.particle_count()); i++) {
      const uint32_t particle = emitter.particles_address() + 48 * uint32_t(i);
      // Where both are NaNs, the translated code (addss, seen in the
      // disassembly) keeps the position's for x and the velocity's for y
      // and z.
      for (uint32_t k = 0; k < 3; k++) {
        const uint32_t velocity = guest::LoadU32(schema::OverlayParticle(particle).velocity_address() + 4 * k);
        const uint32_t position = guest::LoadU32(schema::OverlayParticle(particle).position_address() + 4 * k);
        guest::StoreU32(schema::OverlayParticle(particle).position_address() + 4 * k,
                        k == 0 ? KeepFirstNaN(position, velocity, true)
                               : KeepFirstNaN(velocity, position, true));
      }
      schema::OverlayParticle(particle).set_shown(1);
      if (self.region_on() == 1) {
        *r3 = SmokeInRegion(smoke, particle);
        if (*r3 != 0) {
          schema::OverlayParticle(particle).set_shown(0);
        }
      }
    }
    index = NextIndex(index, int32_t(self.capacity()));
    emitter = schema::SmokePuff(emitter_at(index));
  }
  return true;
}

}  // namespace race_overlays

namespace race_overlays {

namespace {

constexpr uint32_t kParticlesBBytes = 176;

// A single from guest memory times `factor` (fmuls), the single's NaN kept,
// quieted, where both are NaNs (the translated code's operand order, seen in
// the disassembly).
uint32_t ScaledWord(uint32_t address, double factor) {
  const uint32_t word = guest::LoadU32(address);
  const double value = std::bit_cast<float>(word);
  if (std::isnan(value)) {
    return word | 0x00400000;
  }
  return std::bit_cast<uint32_t>(float(value * factor));
}

}  // namespace

bool ParticlesBUpdate(uint32_t effect) {
  ITC_NATIVE_RUNNING("sub_8212B748 ParticlesB::Update");
  const schema::ParticlesB self(effect);
  const schema::OverlayParams table = self.params();
  int32_t count = int32_t(self.count());
  if (count == 0) {
    return true;
  }
  int32_t index = int32_t(self.oldest());
  if (!EntriesInRange(self.entries_address(), kParticlesBBytes,
                      int32_t(self.capacity()), index)) {
    return false;
  }
  auto entry_at = [&](int32_t i) { return self.entries_address() + kParticlesBBytes * uint32_t(i); };
  schema::ParticlesBEntry entry(entry_at(index));
  // The oldest entry, when its life is out, is reset and dropped (the count
  // and head read again after the reset).
  if (!(int32_t(entry.life()) > 0)) {
    ParticlesBResetEntry(entry.address);
    count = int32_t(self.count() - 1);
    const int32_t head = int32_t(self.oldest());
    const int32_t capacity = int32_t(self.capacity());
    self.set_count(uint32_t(count));
    index = NextIndex(head, capacity);
    self.set_oldest(uint32_t(index));
    if (count != 0) {
      entry = schema::ParticlesBEntry(entry_at(index));
    }
  }
  if (!(count > 0)) {
    return true;
  }
  const double most_speed = G::particles_b_most_speed();
  const double least_speed = G::particles_b_least_speed();
  const double zero = G::zero();
  const double one = G::one();
  const uint32_t zero_word = guest::LoadU32(G::zero_address());
  const uint32_t one_word = std::bit_cast<uint32_t>(float(one));
  const uint32_t csr = Fpscr::getcsr();
  const uint32_t flushing = csr | uint32_t(Fpscr::FlushMask);
  for (; count > 0; count--) {
    const int32_t life_left = int32_t(entry.life() - 1);
    entry.set_life(uint32_t(life_left));
    if (life_left < 0) {
      entry.set_life(0);
    }
    // The size: the table's +4 plus (the table's life - life) / (twice the
    // table's life).
    const uint32_t most = table.life();
    const double size_from = table.size();
    const uint32_t life = entry.life();
    double size = float(double(FloatOf(int64_t(uint32_t(most - life)))) /
                        double(FloatOf(int64_t(uint32_t(most << 1)))));
    entry.set_size(float(size + size_from));
    // The fade: +112 times life / the table's +12 while life is below it.
    const uint32_t fade_ticks = table.fade_ticks();
    const uint32_t most_fade_word = guest::LoadU32(entry.most_alpha_address());
    const double most_fade = std::bit_cast<float>(most_fade_word);
    if (fade_ticks > life) {
      double fade = float(one / double(FloatOf(int64_t(fade_ticks))));
      fade = float(fade * double(FloatOf(int64_t(int32_t(life)))));
      entry.set_alpha(float(fade * most_fade));
    } else {
      guest::StoreU32(entry.alpha_address(), most_fade_word);
    }
    if (double(entry.alpha()) < zero) {
      guest::StoreU32(entry.alpha_address(), zero_word);
    }
    if (most_fade < double(entry.alpha())) {
      guest::StoreU32(entry.alpha_address(), most_fade_word);
    }
    entry.set_alpha_int(uint32_t(Fctiwz(double(entry.alpha()))));
    // Each particle's velocity (+16) is the effect's +2,800 scaled by the
    // table's +4 times its length plus a least, at most a most; then it
    // moves by it.
    for (int32_t i = 0; i < int32_t(entry.particle_count()); i++) {
      const schema::OverlayParticle particle(entry.particle_address() + 48 * uint32_t(i));
      const simde__m128 moved = LoadVector(self.moved_address());
      const simde__m128 length = Flushing(csr, flushing, Length, moved);
      const double scale = table.size();
      double speed = float(base::Fma(scale, double(std::bit_cast<float>(WordOf(length, 0))),
                                    least_speed));
      if (speed > most_speed) {
        speed = most_speed;
      }
      const uint32_t vx = ScaledWord(self.moved_address() + 0, speed);
      const uint32_t vy = ScaledWord(self.moved_address() + 4, speed);
      const uint32_t vz = ScaledWord(self.moved_address() + 8, speed);
      guest::StoreU32(particle.velocity_address(), vx);
      guest::StoreU32(particle.velocity_address() + 4, vy);
      guest::StoreU32(particle.velocity_address() + 8, vz);
      guest::StoreU32(particle.velocity_address() + 12, one_word);
      // Where both are NaNs, the translated code (addss, seen in the
      // disassembly) keeps the velocity's.
      for (uint32_t k = 0; k < 3; k++) {
        guest::StoreU32(particle.position_address() + 4 * k,
                        KeepFirstNaN(guest::LoadU32(particle.velocity_address() + 4 * k),
                                     guest::LoadU32(particle.position_address() + 4 * k), true));
      }
    }
    index = NextIndex(index, int32_t(self.capacity()));
    entry = schema::ParticlesBEntry(entry_at(index));
  }
  return true;
}

}  // namespace race_overlays

namespace race_overlays {

void ParticlesCUpdate(schema::ParticlesCData* self, uint32_t* r3) {
  ITC_NATIVE_RUNNING("sub_8212C2F0 ParticlesC::Update");
  // --car_light_trails off: nothing emitted, nothing to age.
  if (!ITC_FLAG(car_light_trails)) {
    return;
  }
  // Delta time: the entries step on every race pass (ParticlesCStep); here
  // only the once-a-tick ring's aging and rand() draws.
  if (frame_pacing::DeltaTimeOn()) {
    ParticlesCTickUpdate(self, r3);
    return;
  }
  const int32_t count = int32_t(self->count);
  // The capacity is above 0 whenever there's an entry (Emit needs it above
  // the count), so the original's divisions by it can't trap here.
  if (count == 0 || self->capacity == 0) {
    return;
  }
  const schema::OverlayParams table(self->params);
  schema::ParticlesCEntryData* entries = ParticlesCEntries(self);
  const double zero = G::zero();
  const double one = G::one();
  const float zero_float = std::bit_cast<float>(guest::LoadU32(G::zero_address()));
  const uint32_t one_word = std::bit_cast<uint32_t>(float(one));
  // The parameter table (in the image, unchanging).
  const uint32_t fade_ticks = table.fade_ticks();
  const float brightest = std::bit_cast<float>(guest::LoadU32(table.alpha_address()));
  const float size = table.size();

  // Each entry from the oldest ages and fades, and its brightness gets a
  // random 0 to 2 added.
  uint32_t index = self->oldest;
  if (count > 0) {
    const double speed_scale = G::particles_c_speed_scale();
    for (int32_t left = count; left > 0; left--) {
      schema::ParticlesCEntryData& entry = entries[index];
      const int32_t life_left = int32_t(entry.life - 1);
      entry.life = life_left < 0 ? 0 : uint32_t(life_left);
      if (!(int32_t(entry.life) > 0)) {
        entry.shown = 0;
        self->count = self->count - 1;
        self->oldest = (self->oldest + 1) % self->capacity;
      }
      double brightness = brightest;
      const uint32_t life = entry.life;
      float alpha = brightest;
      if (fade_ticks > life) {
        double fade = float(one / double(FloatOf(int64_t(fade_ticks))));
        fade = float(fade * double(FloatOf(int64_t(int32_t(life)))));
        brightness = float(fade * brightness);
        alpha = float(brightness);
      }
      if (brightness < zero) {
        alpha = zero_float;
      }
      if (double(brightest) < double(alpha)) {
        alpha = brightest;
      }
      double speed = float(double(self->speed) * speed_scale);
      if (speed > one) {
        speed = one;
      }
      alpha = float(double(alpha) * speed);
      const int32_t drawn = int32_t(Rand());
      *r3 = uint32_t(drawn);
      const double added = FloatOf(int64_t(drawn % 3));
      alpha = float(added + double(alpha));
      entry.alpha = alpha;
      entry.alpha_int = uint32_t(Fctiwz(double(alpha)));
      index = (index + 1) % self->capacity;
    }
  }

  // The newest entry takes the effect's position, and each entry before it,
  // from the newest back, is pulled to within the effect's speed times the
  // table's size times a scale of the one after it.
  const int32_t pulls = int32_t(self->count - 1);
  const uint32_t capacity = self->capacity;
  uint32_t after = (self->newest + capacity - 1) % capacity;
  uint32_t before = (capacity + after - 1) % capacity;
  {
    schema::ParticlesCEntryData& to = entries[after];
    to.position_x = self->position_x;
    to.position_y = self->position_y;
    to.position_z = self->position_z;
    to.position_w = self->position_w;
  }
  if (!(pulls > 0)) {
    return;
  }
  const double pull_scale = G::particles_c_pull_scale();
  const uint32_t csr = Fpscr::getcsr();
  const uint32_t flushing = csr | uint32_t(Fpscr::FlushMask);
  auto bits = [](float f) { return std::bit_cast<uint32_t>(f); };
  for (int32_t left = pulls; left > 0; left--) {
    const schema::ParticlesCEntryData& a = entries[after];
    schema::ParticlesCEntryData& b = entries[before];
    const double ax = a.position_x;
    const double ay = a.position_y;
    const double az = a.position_z;
    const float dx = Difference(ax, b.position_x);
    const float dy = Difference(ay, b.position_y);
    const float dz = Difference(az, b.position_z);
    const simde__m128 apart = VectorOf(bits(dx), bits(dy), bits(dz), one_word);
    const simde__m128 length = Flushing(csr, flushing, Length, apart);
    const double distance = std::bit_cast<float>(WordOf(length, 0));
    if (!(distance == zero)) {
      double most = float(double(self->speed) * pull_scale);
      most = float(most * double(size));
      const uint32_t ratio = bits(float(most / distance));
      const simde__m128 ratios = VectorOf(ratio, ratio, ratio, bits(zero_float));
      // vmulfp with the difference's NaN kept where both are NaNs (the
      // translated code's mulps keeps its first operand's, seen in the
      // disassembly; the compiler may swap a plain mulps's operands).
      const simde__m128 product = Flushing(csr, flushing, Mul, apart, ratios);
      const simde__m128 apart_nan = simde_mm_cmpunord_ps(apart, apart);
      const simde__m128 quieted =
          simde_mm_or_ps(apart, simde_mm_castsi128_ps(simde_mm_set1_epi32(0x00400000)));
      const simde__m128 back = simde_mm_blendv_ps(product, quieted, apart_nan);
      b.position_x = Difference(ax, double(std::bit_cast<float>(WordOf(back, 0))));
      b.position_y = Difference(ay, double(std::bit_cast<float>(WordOf(back, 1))));
      b.position_z = Difference(az, double(std::bit_cast<float>(WordOf(back, 2))));
      b.position_w = std::bit_cast<float>(one_word);
    }
    after = (capacity + after - 1) % capacity;
    before = (capacity + after - 1) % capacity;
  }
}

}  // namespace race_overlays

namespace race_overlays {

uint32_t SlotOf(uint32_t index) {
  ITC_NATIVE_RUNNING("sub_8215E048 RaceOverlays::SlotOf");
  return index <= 24 ? index : 0;
}

}  // namespace race_overlays

namespace race_overlays {

namespace va = vehicle_accessors;

namespace {

uint32_t Body(uint32_t view) {
  return schema::Vehicle(schema::OverlayView(view).vehicle()).body().address;
}

}  // namespace

uint32_t BodyMatrix(uint32_t view) {
  ITC_NATIVE_RUNNING("sub_821268B0 OverlayView::BodyMatrix");
  return va::RigidBodyMatrix(Body(view));
}

uint32_t WheelContact(uint32_t view, uint32_t wheel) {
  ITC_NATIVE_RUNNING("sub_821268C8 OverlayView::WheelContact");
  return va::VehicleWheelContact(schema::OverlayView(view).vehicle(), wheel) + 16;
}

uint32_t WheelSurfaceMarks(uint32_t view, uint32_t wheel) {
  ITC_NATIVE_RUNNING("sub_821269B0 OverlayView::WheelSurfaceMarks");
  // lha, then cmplwi: a negative surface compares as a large one.
  const uint32_t surface = uint32_t(int32_t(int16_t(WheelSurfaceBits(view, wheel))));
  if (surface == 0) {
    return 1;
  }
  return (surface <= 2 || surface == 8) ? 0 : 1;
}

float WheelSlip(uint32_t view, uint32_t wheel, double threshold) {
  ITC_NATIVE_RUNNING("sub_82126A70 OverlayView::WheelSlip");
  return va::VehicleWheelSlip(schema::OverlayView(view).vehicle(), wheel, threshold);
}

uint32_t BodyPosition(uint32_t out, uint32_t view) {
  ITC_NATIVE_RUNNING("sub_82126F80 OverlayView::BodyPosition");
  // The body (dual: a host RigidBody, or guest memory) keeps its origin as
  // four host-order floats (wave A2): on its own handle, read them from the
  // host struct at once (each word as LoadU32 would give it); else the range
  // as before, batched.
  const uint32_t body = Body(view);
  const uint32_t from = va::RigidBodyPosition(body);
  uint32_t words[4];
  if (schema::RigidBodyData* d = schema::RigidBody(body).direct()) {
    std::memcpy(words, reinterpret_cast<const uint8_t*>(d) + offsetof(schema::RigidBodyData, origin_x),
                sizeof(words));
  } else {
    guest::LoadWords(from, 4, words);
  }
  StoreOut(out, 4, words);
  return out;
}

uint32_t ModelPoint(uint32_t sp, uint64_t r13, uint32_t out, uint32_t view, uint64_t index,
                    double* f1) {
  ITC_NATIVE_RUNNING("sub_82126ED0 OverlayView::ModelPoint");
  const uint32_t box = schema::Vehicle(schema::OverlayView(view).vehicle()).box();
  uint32_t words[4];
  if (box == 0) {
    // lfs of the game's 0.0, then four stfs: the word's bits.
    const uint32_t zero = guest::LoadU32(G::zero_address());
    words[0] = words[1] = words[2] = words[3] = zero;
    StoreOut(out, 4, words);
    return out;
  }
  // The corner's 16 bytes (the original copies them to its stack with two
  // ld/std pairs and stores x, y and z from there).
  uint32_t corner[4];
  const schema::BoxShapeData* d = schema::BoxShape(box).direct();
  if (d && d->vtable == schema::BoxShape::kVtable && index < 8) {
    // A host box (the vehicle's +344 box is one): slot 12 is
    // BoxShape::Corner, box + 176 + 16 x index. The corners are named
    // (host floats, contiguous in the host struct).
    static_assert(offsetof(schema::BoxShapeData, corner_x) == 176 &&
                  offsetof(schema::BoxShapeData, corner_7_w) == 176 + 16 * 7 + 12);
    std::memcpy(corner, reinterpret_cast<const uint8_t*>(d) + 176 + 16 * uint32_t(index),
                sizeof(corner));
  } else {
    // Anything else as the original: the object's slot 12 called with the
    // index (r4, and r5 as the original leaves it), from the original's
    // frame, then the 16 bytes at the address it returns.
    const uint32_t frame = lifted_call::PushFrame(sp, 112);
    const uint32_t slot = guest::LoadU32(guest::VtableWord(box) + 48);
    const lifted::Result o = lifted_call::Call(slot, frame, r13, {box, index, index}, *f1);
    *f1 = o.f1;
    guest::LoadWords(uint32_t(o.r3), 4, corner);
  }
  // x, y, z as they are (lfs then stfs), w = the game's 1.0.
  words[0] = corner[0];
  words[1] = corner[1];
  words[2] = corner[2];
  words[3] = guest::LoadU32(G::one_address());
  StoreOut(out, 4, words);
  return out;
}

uint64_t CarOverlaysReset(uint32_t sp, uint64_t r13, uint32_t overlays, double* f1) {
  ITC_NATIVE_RUNNING("sub_82123880 CarOverlays::Reset");
  const uint32_t frame = lifted_call::PushFrame(sp, 112);
  const schema::CarOverlays self(overlays);
  // The car overlays are a host object: taken once; its child pointers are
  // read at each call, as the original loads them (the arrays are bytes in
  // the guest's order, the marker a named word: the layout's overlay).
  schema::CarOverlaysData* d = self.direct();
  // (What memory::LoadOverlay gives at these offsets, without its layout
  // table: the marker's named word, else the array's guest-order bytes.)
  auto child = [&](uint32_t offset) -> uint32_t {
    if (d) {
      if (offset == 376) {
        return d->marker;
      }
      uint32_t word;
      std::memcpy(&word, reinterpret_cast<const uint8_t*>(d) + offset, 4);
      return __builtin_bswap32(word);
    }
    return uint32_t(self.load_at(offset, 4));
  };
  // Each child's slot 3 (+12, its reset), r3 the child; f1 passed on from
  // call to call as the original's register (0.0 before the first). The
  // slots with a hand port's entry (src/hooks/race_overlays.cpp, each an
  // ITC_OVERLAY_SET: the scalar float mode, the plain reset, r3 and f1 left
  // as they came) run its plain C++ directly, without the dispatch table;
  // any other slot as before, through lifted::Call.
  uint64_t r3 = 0;
  double f = 0.0;
  auto reset = [&](uint32_t offset) {
    const uint32_t object = child(offset);
    const uint32_t slot = guest::LoadU32(guest::VtableWord(object) + 12);
    void (*plain)(uint32_t) = nullptr;
    switch (slot) {
      case 0x8211E9F0: plain = &LightSpriteReset; break;
      case 0x8211F430: plain = &ModelSpriteReset; break;
      case 0x82123A00: plain = &SpriteResetStyle2; break;
      case 0x82129498: plain = &TrailReset; break;
      case 0x8212A9E0: plain = &SmokeReset; break;
      case 0x8212BA98: plain = &ParticlesBReset; break;
      case 0x8212C0E8: plain = &ParticlesCReset; break;
      case 0x8212CC38: plain = &MarkerReset; break;
      case 0x8212D6E0: plain = &SparksReset; break;
    }
    if (plain != nullptr) [[likely]] {
      lifted::ScalarFloatMode();
      plain(object);
      r3 = object;
      return;
    }
    const lifted::Result o = lifted_call::Call(slot, frame, r13, {object}, f);
    r3 = o.r3;
    f = o.f1;
  };
  for (uint32_t i = 0; i < 4; i++) {
    reset(148 + 4 * i);  // the trails
    reset(164 + 4 * i);  // the smokes
  }
  for (uint32_t i = 0; i < 4; i++) {
    reset(200 + 4 * i);  // the light sprites
    reset(360 + 4 * i);  // particle effects B
  }
  for (uint32_t i = 0; i < 8; i++) {
    reset(328 + 4 * i);  // the sparks
  }
  for (uint32_t i = 0; i < 9; i++) {
    reset(396 + 4 * i);  // the car-model sprites
  }
  reset(376);  // the marker
  for (uint32_t i = 0; i < 4; i++) {
    reset(380 + 4 * i);  // particle effects C
  }
  // The four 12-byte wheel counters (+432) and the 60 words at +480 cleared,
  // +788 = 6, the color (+768) the game's 0.0, 0.0, 0.0 and 1.0 (lfs then
  // stfs: the words' bits).
  const uint32_t zero = guest::LoadU32(G::zero_address());
  const uint32_t one = guest::LoadU32(G::one_address());
  if (d) {
    std::memset(d->wheels, 0, sizeof(d->wheels));
    std::memset(reinterpret_cast<uint8_t*>(d) + 480, 0, 240);
    d->unknown_788 = 6;
    d->color_r = std::bit_cast<float>(zero);
    d->color_g = std::bit_cast<float>(zero);
    d->color_b = std::bit_cast<float>(zero);
    d->color_a = std::bit_cast<float>(one);
  } else {
    for (uint32_t offset = 432; offset < 480; offset += 4) {
      self.store_at(offset, 4, 0);
    }
    for (uint32_t offset = 480; offset < 720; offset += 4) {
      self.store_at(offset, 4, 0);
    }
    self.store_at(788, 4, 6);
    self.store_at(768, 4, zero);
    self.store_at(772, 4, zero);
    self.store_at(776, 4, zero);
    self.store_at(780, 4, one);
  }
  *f1 = f;
  return r3;
}

namespace {

// --log_overlay_records: each kind's records and live entries over a second.
struct OverlayRecordStats {
  const char* name;
  uint32_t vtable;
  uint64_t records = 0, live_records = 0, live_sum = 0;
  uint32_t live_max = 0;
};
OverlayRecordStats g_overlay_stats[] = {
    {"Trail", schema::Trail::kVtable},           {"Smoke", schema::Smoke::kVtable},
    {"Sparks", schema::Sparks::kVtable},         {"ParticlesB", schema::ParticlesB::kVtable},
    {"ParticlesC", schema::ParticlesC::kVtable}, {"LightSprite", schema::LightSprite::kVtable},
    {"Marker", schema::Marker::kVtable},         {"ModelSprite", schema::ModelSprite::kVtable},
    {"other", 0},
};
std::chrono::steady_clock::time_point g_overlay_stats_since{};

void NoteOverlayRecord(uint32_t object) {
  const uint32_t vtable = guest::VtableWord(object);
  OverlayRecordStats* st = &g_overlay_stats[std::size(g_overlay_stats) - 1];
  for (auto& k : g_overlay_stats) {
    if (k.vtable == vtable) {
      st = &k;
      break;
    }
  }
  uint32_t live = 0;
  bool counted = true;
  if (vtable == schema::Trail::kVtable) {
    live = schema::Trail(object).count();
  } else if (vtable == schema::Smoke::kVtable) {
    live = schema::Smoke(object).count();
  } else if (vtable == schema::Sparks::kVtable) {
    live = schema::Sparks(object).count();
  } else if (vtable == schema::ParticlesB::kVtable) {
    live = schema::ParticlesB(object).count();
  } else if (vtable == schema::ParticlesC::kVtable) {
    live = schema::ParticlesC(object).count();
  } else {
    counted = false;
  }
  st->records++;
  if (counted && live != 0 && live < 100000) {
    st->live_records++;
    st->live_sum += live;
    st->live_max = std::max(st->live_max, live);
  }
  if (st == &g_overlay_stats[std::size(g_overlay_stats) - 1] && st->records == 1) {
    ITC_LOG_INFO("overlay records: other kind, vtable {:08X}", vtable);
  }
  const auto now = std::chrono::steady_clock::now();
  if (g_overlay_stats_since == std::chrono::steady_clock::time_point{}) {
    g_overlay_stats_since = now;
  }
  if (now - g_overlay_stats_since < std::chrono::seconds(1)) {
    return;
  }
  std::string line;
  for (auto& k : g_overlay_stats) {
    if (k.records == 0) {
      continue;
    }
    line += std::format(" {} {} (with live {}, live max {}, mean {:.1f});", k.name, k.records,
                        k.live_records, k.live_max,
                        k.live_records ? double(k.live_sum) / double(k.live_records) : 0.0);
    k.records = k.live_records = k.live_sum = 0;
    k.live_max = 0;
  }
  ITC_LOG_INFO("overlay records:{}", line);
  g_overlay_stats_since = now;
}

}  // namespace

uint64_t CarOverlaysRecord(uint32_t sp, uint64_t r13, uint32_t overlays,
                           const uint64_t (&r5_to_r10)[6], double* f1) {
  ITC_NATIVE_RUNNING("sub_82122958 CarOverlays::Record");
  const uint32_t frame = lifted_call::PushFrame(sp, 128);
  const schema::CarOverlays self(overlays);
  // The car overlays are a host object: taken once, its fields read from the
  // host struct at each load the original makes (the children may change
  // them); the child arrays are bytes in the guest's order.
  schema::CarOverlaysData* d = self.direct();
  auto field = [&](uint32_t offset) -> uint32_t {
    if (d) {
      switch (offset) {
        case 128: return d->view_slot;
        case 784: return d->view_mode;
        case 788: return d->unknown_788;
        case 812: return d->sparks_updating;
        case 816: return d->marker_shown;
        case 376: return d->marker;
      }
    }
    return uint32_t(self.load_at(offset, 4));
  };
  auto child = [&](uint32_t offset) -> uint32_t {
    if (d) {
      uint32_t word;
      std::memcpy(&word, reinterpret_cast<const uint8_t*>(d) + offset, 4);
      return __builtin_bswap32(word);
    }
    return uint32_t(self.load_at(offset, 4));
  };
  // [[0x826C2CE8] + 8] (the viewports' split flag), read where the original
  // reads it; the host Viewports found once per address.
  uint32_t viewports_at = 0;
  schema::ViewportsData* viewports = nullptr;
  auto split = [&]() -> uint32_t {
    const uint32_t at = guest::LoadU32(0x826C2CE8u);
    if (at != viewports_at || !viewports) {
      viewports_at = at;
      viewports = static_cast<schema::ViewportsData*>(
          memory::HandleOwn(at, &schema::kViewportsLayout));
    }
    return viewports ? viewports->split : guest::LoadU32(at + 8);
  };

  // The view (CarOverlays::View of +128; slot 25 none).
  const uint32_t slot = field(128);
  uint32_t view;
  if (d && slot < 25) {
    std::memcpy(&view, d->views + 4 * slot, 4);
    view = __builtin_bswap32(view);
  } else {
    view = View(overlays, slot);
  }
  uint64_t r3 = view;
  double f = *f1;
  uint32_t vehicle;
  uint32_t model;
  if (const schema::OverlayViewData* v = schema::OverlayView(view).direct()) {
    vehicle = v->vehicle;
    model = v->model;
  } else {
    vehicle = guest::LoadU32(view + 4);
    model = vehicle != 0 ? guest::LoadU32(view + 8) : 0;
  }
  if (vehicle == 0 || model == 0) {
    *f1 = f;
    return r3;
  }

  // A child's recording (slot 7, +28) as the original calls it: r3 the
  // child, r4 the pass, r5 to r10 as the original leaves them, f1 passed on
  // from call to call (f2 to f13 0), the call's return address and r31 (the
  // per-object recorder's pairing key reads them).
  uint64_t r10 = r5_to_r10[5];
  // The slots called directly, without Args, the dispatch table and an
  // entry's registers: the hand ports' plain C++ (their entries in
  // src/hooks/race_overlays.cpp and race_overlay_updates.cpp pass on r1,
  // r13, r3, r4, r6 to r8 and f1 and nothing else; none reads lr or r31).
  // Any other slot goes through lifted::Call with every register, as before.
  const uint64_t r6 = r5_to_r10[1];
  const uint64_t r7 = r5_to_r10[2];
  const uint64_t r8 = r5_to_r10[3];
  auto record_direct = [&](uint32_t slot7, uint32_t object, uint64_t pass) -> bool {
    lifted::Result o;
    switch (slot7) {
      case 0x821225D8: {  // ModelSprite::Record
        double f1_out = f;
        o.r3 = ModelSpriteRecord(frame, r13, object, pass, r6, r7, r8, &f1_out);
        o.f1 = f1_out;
        break;
      }
      case 0x8212BB20: {  // ParticlesB::Record
        double f1_out = f;
        o.r3 = ParticlesBRecord(frame, r13, object, pass, r6, r7, r8, &f1_out);
        o.f1 = f1_out;
        break;
      }
      case 0x8212ACF0:  // Smoke::Record
        o = updates::SmokeRecord(frame, r13, object, pass, r7, r8, f);
        break;
      case 0x8212C6D0:  // ParticlesC::Record
        // --car_light_trails off: not drawn (r3 and f1 as they came, as a
        // hidden light sprite's record).
        if (!ITC_FLAG(car_light_trails)) {
          o = {object, f};
          break;
        }
        o = ParticlesCRecord(frame, r13, ParticlesCOf(object), uint32_t(pass), r7, r8, f);
        break;
      case 0x82129A08:  // Trail::Record
        o = updates::TrailRecord(frame, r13, object, pass, r6, r7, f);
        break;
      case 0x8212DFB8:  // Sparks::Record
        o = updates::SparksRecord(frame, r13, object, pass, r6, r8, f);
        break;
      case 0x8211EC18:  // LightSprite::Record
        // Its sprite (+144) not visible (+96 0): the original makes its
        // 432-byte frame (the back chain) and returns at once, r3 and f1 as
        // they came, the float mode untouched.
        if (guest::LoadU32(uint32_t(object + 144) + 96) == 0) {
          guest::StoreU32(frame - 432, frame);
          o = {object, f};
          break;
        }
        o = updates::LightSpriteRecord(frame, r13, object, pass, r6, r7, r8, f);
        break;
      case 0x8212CE40:  // Marker::Record (the marker's slot 7)
        o = updates::MarkerRecord(frame, r13, object, pass, r6, r7, r8, f);
        break;
      default:
        return false;
    }
    r3 = o.r3;
    f = o.f1;
    return true;
  };
  auto record = [&](uint32_t object, uint64_t pass, uint32_t lr, uint32_t r31) {
    const uint32_t slot7 = guest::LoadU32(guest::VtableWord(object) + 28);
    if (ITC_FLAG(log_overlay_records)) [[unlikely]] {
      NoteOverlayRecord(object);
    }
    if (record_direct(slot7, object, pass)) [[likely]] {
      return;
    }
    lifted::Args args;
    args.r1 = frame;
    args.r13 = r13;
    args.r[0] = object;
    args.r[1] = pass;
    for (int i = 0; i < 5; i++) {
      args.r[2 + i] = r5_to_r10[i];
    }
    args.r[7] = r10;
    args.f[0] = f;
    args.lr = lr;
    args.r31 = r31;
    const lifted::Result o = lifted::Call(slot7, args);
    r3 = o.r3;
    f = o.f1;
  };
  auto mode_1_or_2 = [&]() {
    const int32_t mode = int32_t(field(784));
    return mode == 1 || mode == 2;
  };
  // The trails, smokes, light sprites and particle effects B: passes 1 and
  // 2 in split screen, else 0 and 3 in view modes 1 and 2. `lr_first`,
  // `lr_split` and `lr_second` the calls' return addresses.
  auto record_pair = [&](uint32_t offset, uint32_t r31, uint32_t lr_split_first,
                         uint32_t lr_first, uint32_t lr_second) {
    if (split() != 0) {
      record(child(offset), 1, lr_split_first, r31);
      record(child(offset), 2, lr_second, r31);
    } else {
      record(child(offset), 0, lr_first, r31);
      if (mode_1_or_2()) {
        record(child(offset), 3, lr_second, r31);
      }
    }
  };
  const uint32_t o = overlays;
  for (uint32_t i = 0; i < 4; i++) {
    const uint32_t r31 = o + 164 + 4 * i;
    record_pair(148 + 4 * i, r31, 0x821229BC, 0x821229D0, 0x821229FC);  // a trail
    record_pair(164 + 4 * i, r31, 0x82122A24, 0x82122A38, 0x82122A64);  // a smoke
  }
  for (uint32_t i = 0; i < 4; i++) {
    const uint32_t r31 = o + 360 + 4 * i;
    record_pair(200 + 4 * i, r31, 0x82122AA0, 0x82122AB4, 0x82122AE0);  // a light sprite
    record_pair(360 + 4 * i, r31, 0x82122B08, 0x82122B1C, 0x82122B48);  // particle effects B
  }
  // The sparks: in split screen 1 when +128 isn't 0 and 2 when it isn't 1;
  // else 0 when +812 is set and +788 equals +784 (r10 left as +784), then 3
  // in view modes 1 and 2.
  for (uint32_t i = 0; i < 8; i++) {
    const uint32_t r31 = o + 328 + 4 * i;
    const uint32_t offset = 328 + 4 * i;
    if (split() != 0) {
      if (int32_t(field(128)) != 0) {
        record(child(offset), 1, 0x82122B90, r31);
      }
      if (int32_t(field(128)) != 1) {
        record(child(offset), 2, 0x82122C04, r31);
      }
    } else {
      if (int32_t(field(812)) != 0) {
        const uint32_t last = field(788);
        r10 = field(784);
        if (int32_t(last) == int32_t(uint32_t(r10))) {
          record(child(offset), 0, 0x82122BD8, r31);
        }
      }
      if (mode_1_or_2()) {
        record(child(offset), 3, 0x82122C04, r31);
      }
    }
  }
  // The car-model sprites: in split screen as the sparks; else with +128
  // set, 0 then 3 in view modes 1 and 2; with +128 0, 0 outside them.
  for (uint32_t i = 0; i < 9; i++) {
    const uint32_t r31 = o + 396 + 4 * i;
    const uint32_t offset = 396 + 4 * i;
    if (split() != 0) {
      if (int32_t(field(128)) != 0) {
        record(child(offset), 1, 0x82122C4C, r31);
      }
      if (int32_t(field(128)) != 1) {
        record(child(offset), 2, 0x82122CC8, r31);
      }
    } else if (int32_t(field(128)) != 0) {
      record(child(offset), 0, 0x82122C80, r31);
      if (mode_1_or_2()) {
        record(child(offset), 3, 0x82122CC8, r31);
      }
    } else if (!mode_1_or_2()) {
      record(child(offset), 0, 0x82122CC8, r31);
    }
  }
  // The marker (+376) when shown (+816), r31 as the last loop leaves it.
  {
    const uint32_t r31 = o + 432;
    if (int32_t(field(816)) != 0) {
      if (split() != 0) {
        if (int32_t(field(128)) != 0) {
          record(field(376), 1, 0x82122D14, r31);
        }
        if (int32_t(field(128)) != 1) {
          record(field(376), 2, 0x82122D6C, r31);
        }
      } else {
        record(field(376), 0, 0x82122D40, r31);
        if (mode_1_or_2()) {
          record(field(376), 3, 0x82122D6C, r31);
        }
      }
    }
  }
  // Particle effects C: pass 0 outside split screen.
  for (uint32_t i = 0; i < 4; i++) {
    if (split() == 0) {
      record(child(380 + 4 * i), 0, 0x82122D9C, o + 380 + 4 * i);
    }
  }
  // +788 = +784.
  const uint32_t mode = field(784);
  if (d) {
    d->unknown_788 = mode;
  } else {
    self.store_at(788, 4, mode);
  }
  *f1 = f;
  return r3;
}

namespace {

// guest::LoadU32 and StoreU32 out of line, for PlainWindow's accesses
// outside its range: inlined there, they made U32 and SetU32 too big to
// inline themselves, so every access inside the window was a call.
[[gnu::noinline]] uint32_t WindowLoadU32Cold(uint32_t address) {
  return guest::LoadU32(address);
}
[[gnu::noinline]] void WindowStoreU32Cold(uint32_t address, uint32_t v) {
  guest::StoreU32(address, v);
}

// A range of guest memory found once (guest::PlainRange) for code that
// touches it word by word: each access inside reaches the host bytes
// directly, in the guest's order; one outside (or a range that isn't one
// plain block) goes through guest::Load* and Store* as before.
struct PlainWindow {
  uint8_t* bytes;
  uint32_t base;
  uint32_t size;
  PlainWindow(uint32_t at, uint32_t bytes_size)
      : bytes(guest::PlainRange(at, bytes_size)), base(at), size(bytes_size) {}
  uint8_t* At(uint32_t address, uint32_t width) const {
    const uint32_t offset = address - base;
    if (bytes != nullptr && offset < size && size - offset >= width) [[likely]] {
      return bytes + offset;
    }
    return nullptr;
  }
  [[gnu::always_inline]] uint32_t U32(uint32_t address) const {
    if (const uint8_t* p = At(address, 4)) [[likely]] {
      uint32_t v;
      std::memcpy(&v, p, 4);
      return __builtin_bswap32(v);
    }
    return WindowLoadU32Cold(address);
  }
  [[gnu::always_inline]] void SetU32(uint32_t address, uint32_t v) const {
    if (uint8_t* p = At(address, 4)) [[likely]] {
      guest::StoreU32At(p, v);
      return;
    }
    WindowStoreU32Cold(address, v);
  }
  // lfs and stfs: a float's bits, widened or narrowed as the lifted code does.
  double F(uint32_t address) const { return double(std::bit_cast<float>(U32(address))); }
  void SetF(uint32_t address, double f) const { SetU32(address, std::bit_cast<uint32_t>(float(f))); }
  // lvx and stvx: the 16 bytes at `address` rounded down to 16, in the
  // lifted code's lane order (the bytes reversed).
  simde__m128i LoadV(uint32_t address) const {
    const uint32_t ea = address & ~0xFu;
    const uint8_t* p = At(ea, 16);
    if (p == nullptr) [[unlikely]] {
      p = guest::Pointer(ea);
    }
    return ReverseBytes(simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(p)));
  }
  void StoreV(uint32_t address, simde__m128i v) const {
    const uint32_t ea = address & ~0xFu;
    uint8_t* p = At(ea, 16);
    if (p == nullptr) [[unlikely]] {
      p = guest::Pointer(ea);
    }
    simde_mm_storeu_si128(reinterpret_cast<simde__m128i*>(p), ReverseBytes(v));
  }
  // The 16 bytes reversed: pshufb where there's SSSE3; without it (the
  // Windows build for older CPUs) simde's pshufb is a loop over the bytes,
  // so the same permutation from SSE2's shuffles (the words reversed, then
  // each word's halves and each half's bytes exchanged).
  static simde__m128i ReverseBytes(simde__m128i v) {
#if defined(__SSSE3__)
    return simde_mm_shuffle_epi8(
        v, simde_mm_set_epi8(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15));
#else
    v = simde_mm_shuffle_epi32(v, SIMDE_MM_SHUFFLE(0, 1, 2, 3));
    v = simde_mm_shufflelo_epi16(v, SIMDE_MM_SHUFFLE(2, 3, 0, 1));
    v = simde_mm_shufflehi_epi16(v, SIMDE_MM_SHUFFLE(2, 3, 0, 1));
    return simde_mm_or_si128(simde_mm_slli_epi16(v, 8), simde_mm_srli_epi16(v, 8));
#endif
  }
};

// A quad's color: the 16 bytes at `from` (in `in`) stored four times from
// `to` (in `out`), as 16 word loads and stores (`from`'s four words in turn
// into each 16 bytes); returns the last word loaded. When both are inside
// their windows and the host bytes are apart, the stores can't change what's
// loaded: `from` read once and copied as it is (a word loaded swapped and
// stored swapped back is the same bytes). Else word by word as before.
uint32_t CopyColorFour(const PlainWindow& in, uint32_t from, const PlainWindow& out_window,
                       uint32_t to) {
  const uint8_t* src = in.At(from, 16);
  uint8_t* out = out_window.At(to, 64);
  if (src != nullptr && out != nullptr && (src + 16 <= out || out + 64 <= src)) [[likely]] {
    uint8_t color[16];
    std::memcpy(color, src, 16);
    for (uint32_t corner = 0; corner < 4; corner++) {
      std::memcpy(out + 16 * corner, color, 16);
    }
    uint32_t last;
    std::memcpy(&last, color + 12, 4);
    return __builtin_bswap32(last);
  }
  uint32_t word = 0;
  for (uint32_t corner = 0; corner < 4; corner++) {
    for (uint32_t k = 0; k < 4; k++) {
      word = in.U32(from + 4 * k);
      out_window.SetU32(to + 16 * corner + 4 * k, word);
    }
  }
  return word;
}

// The lifted code's vector steps, each the same operation it does.
inline simde__m128 AsPs(simde__m128i v) { return simde_mm_castsi128_ps(v); }
inline simde__m128i AsSi(simde__m128 v) { return simde_mm_castps_si128(v); }
// vcfsx v,(1,1,1,1),1: 0.5 in each lane.
inline simde__m128 Half() {
  return simde_mm_mul_ps(simde_mm_cvtepi32_ps(simde_mm_set1_epi32(1)),
                         simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x3F000000))));
}
// vnmsubfp a,b,c: -(a * b - c).
inline simde__m128 NegMulSub(simde__m128 a, simde__m128 b, simde__m128 c) {
  return simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(a, b), c),
                         simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000))));
}
// The original's square root of a dot product `d` (vrsqrtefp, one Newton
// step from `half`, times d; d itself where it is 0), as its instructions do.
inline simde__m128 RootOf(simde__m128 d, simde__m128 half) {
  simde__m128 r = simde_mm_div_ps(simde_mm_set1_ps(1), simde_mm_sqrt_ps(d));
  const simde__m128 a = simde_mm_mul_ps(d, half);
  const simde__m128 zero = simde_mm_cmpeq_ps(d, AsPs(simde_mm_set1_epi32(0)));
  const simde__m128 b = simde_mm_mul_ps(r, r);
  const simde__m128 h = NegMulSub(a, b, half);
  r = simde_mm_add_ps(simde_mm_mul_ps(r, h), r);
  r = simde_mm_mul_ps(d, r);
  return AsPs(simde_mm_or_si128(simde_mm_andnot_si128(AsSi(zero), AsSi(r)),
                                simde_mm_and_si128(AsSi(zero), AsSi(d))));
}
// vpermwi128 v,135 and v,99.
inline simde__m128 Perm135(simde__m128 v) { return AsPs(simde_mm_shuffle_epi32(AsSi(v), 0x78)); }
inline simde__m128 Perm99(simde__m128 v) { return AsPs(simde_mm_shuffle_epi32(AsSi(v), 0x9C)); }

// A call's registers as the lifted code passes them (every argument
// register, f1 to f13, its return address and r31).
lifted::Args CallArgs(uint64_t r1, uint64_t r13, const uint64_t (&r)[8], const double (&f)[13],
                      uint32_t lr, uint64_t r31) {
  lifted::Args args;
  args.r1 = r1;
  args.r13 = r13;
  for (int i = 0; i < 8; i++) {
    args.r[i] = r[i];
  }
  for (int i = 0; i < 13; i++) {
    args.f[i] = f[i];
  }
  args.lr = lr;
  args.r31 = uint32_t(r31);
  return args;
}

}  // namespace

uint64_t ModelSpriteRecord(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r6,
                           uint64_t r7, uint64_t r8, double* f1_inout) {
  ITC_NATIVE_RUNNING("sub_821225D8 ModelSprite::Record");
  double f1 = *f1_inout;
  // The 128-byte frame: the lifted code's saved lr and r31 are 0 (mflr and
  // r31 aren't kept in C++), then the back chain.
  const uint32_t caller_sp = uint32_t(r1);
  const uint32_t sp = caller_sp - 128;
  const PlainWindow stack(sp, 128);
  stack.SetU32(caller_sp - 8, 0);
  stack.SetU32(caller_sp - 16, 0);
  stack.SetU32(caller_sp - 12, 0);
  stack.SetU32(sp, caller_sp);
  r1 = (r1 & 0xFFFFFFFF00000000ull) | sp;
  const uint64_t r31 = r3;
  const uint32_t self_at = uint32_t(r31);
  const PlainWindow self(self_at, schema::ModelSprite::kSize);
  const PlainWindow constants(0x82000A30u, 8);
  // The pass's camera: 592-byte records from 0x826BAC00.
  uint64_t r10 = uint64_t(int64_t(-2106851328) + -21504);
  uint64_t r9 = uint64_t(int64_t(static_cast<int64_t>(r4 * static_cast<uint64_t>(592))));
  self.SetU32(self_at + 400, uint32_t(r4));
  lifted::ScalarFloatMode();
  double f13 = constants.F(0x82000A30u);
  stack.SetF(sp + 92, f13);
  r10 = r9 + r10;
  // The sprite (+224).
  const uint64_t r11 = uint64_t(int64_t(int64_t(r31) + 224));
  const uint32_t sprite = uint32_t(r11);
  r9 = uint64_t(int64_t(int64_t(r10) + 464));
  const uint32_t camera_at = uint32_t(r10);
  const PlainWindow camera(camera_at, 592);
  double f0 = camera.F(camera_at + 400);
  double f12 = self.F(sprite + 48);
  f0 = double(float(f12 - f0));
  stack.SetF(sp + 80, f0);
  f0 = camera.F(camera_at + 404);
  double f11 = self.F(sprite + 52);
  f0 = double(float(f11 - f0));
  stack.SetF(sp + 84, f0);
  f0 = camera.F(camera_at + 408);
  f12 = self.F(sprite + 56);
  f0 = double(float(f12 - f0));
  stack.SetF(sp + 88, f0);
  r10 = uint64_t(int64_t(int64_t(r1) + 80));
  simde__m128 v0 = AsPs(camera.LoadV(uint32_t(r9)));
  simde__m128 v13 = AsPs(stack.LoadV(sp + 80));
  lifted::VectorFloatMode();
  v13 = Dot3(v13, v0);
  stack.StoreV(sp + 80, AsSi(v13));
  lifted::ScalarFloatMode();
  f12 = stack.F(sp + 80);
  f0 = constants.F(0x82000A34u);
  // Behind the pass's camera: nothing drawn.
  if (lifted::CompareFloat(f12, f0).lt) {
    *f1_inout = f1;
    return r3;
  }
  lifted::VectorFloatMode();
  v13 = Dot3(v0, v0);
  r10 = uint64_t(int64_t(int64_t(r1) + 80));
  simde__m128 v11 = RootOf(v13, Half());
  stack.StoreV(sp + 80, AsSi(v11));
  lifted::ScalarFloatMode();
  f12 = stack.F(sp + 80);
  if (!lifted::CompareFloat(f12, f0).eq) {
    // The sprite's axes (+0 and +16) from the camera's direction, scaled
    // by its size (+100).
    stack.SetF(sp + 84, f13);
    lifted::VectorFloatMode();
    simde__m128 v10 = Half();
    lifted::ScalarFloatMode();
    stack.SetF(sp + 80, f0);
    stack.SetF(sp + 88, f0);
    stack.SetF(sp + 92, f0);
    r10 = uint64_t(int64_t(int64_t(r1) + 80));
    f13 = self.F(sprite + 100);
    v13 = AsPs(stack.LoadV(sp + 80));
    r10 = uint64_t(int64_t(int64_t(r1) + 96));
    simde__m128 v12 = Perm135(v13);
    stack.SetF(sp + 92, f0);
    v11 = Perm99(v13);
    v13 = Perm99(v0);
    v0 = Perm135(v0);
    lifted::VectorFloatMode();
    v13 = simde_mm_mul_ps(v13, v12);
    v13 = NegMulSub(v0, v11, v13);
    v0 = Dot3(v13, v13);
    self.StoreV(sprite, AsSi(v13));
    v11 = RootOf(v0, v10);
    v10 = Half();
    stack.StoreV(sp + 96, AsSi(v11));
    lifted::ScalarFloatMode();
    f12 = stack.F(sp + 96);
    f13 = double(float(f13 / f12));
    stack.SetF(sp + 80, f13);
    stack.SetF(sp + 84, f13);
    stack.SetF(sp + 88, f13);
    v0 = AsPs(stack.LoadV(sp + 80));
    r10 = uint64_t(int64_t(int64_t(r11) + 16));
    lifted::VectorFloatMode();
    v0 = simde_mm_mul_ps(v13, v0);
    lifted::ScalarFloatMode();
    stack.SetF(sp + 92, f0);
    self.StoreV(sprite, AsSi(v0));
    v12 = Perm99(v0);
    v13 = AsPs(camera.LoadV(uint32_t(r9)));
    v11 = Perm135(v0);
    v0 = Perm135(v13);
    r9 = uint64_t(int64_t(int64_t(r1) + 96));
    v13 = Perm99(v13);
    lifted::VectorFloatMode();
    v0 = simde_mm_mul_ps(v12, v0);
    v0 = NegMulSub(v11, v13, v0);
    self.StoreV(sprite + 16, AsSi(v0));
    v12 = AsPs(self.LoadV(sprite + 16));
    v0 = Dot3(v12, v12);
    lifted::ScalarFloatMode();
    f13 = self.F(sprite + 100);
    lifted::VectorFloatMode();
    v11 = RootOf(v0, v10);
    stack.StoreV(sp + 96, AsSi(v11));
    lifted::ScalarFloatMode();
    f12 = stack.F(sp + 96);
    f13 = double(float(f13 / f12));
    stack.SetF(sp + 80, f13);
    stack.SetF(sp + 84, f13);
    stack.SetF(sp + 88, f13);
    r9 = uint64_t(int64_t(int64_t(r1) + 80));
    v0 = AsPs(stack.LoadV(sp + 80));
    lifted::VectorFloatMode();
    v0 = simde_mm_mul_ps(v12, v0);
    self.StoreV(sprite + 16, AsSi(v0));
  }
  // The draw by the sprite's kind (+112, 1 to 8); none seen in play.
  const uint64_t kind = uint64_t(int64_t(int64_t(uint64_t(self.U32(sprite + 112))) + -1));
  if (uint32_t(kind) > 7) {
    *f1_inout = f1;
    return r3;
  }
  // The lifted callees as the original calls them: r3 the sprite, the
  // registers as it leaves them.
  auto draw = [&](uint32_t address, uint32_t lr) {
    r3 = r31;
    const uint64_t r[8] = {r3, r4, 0, r6, r7, r8, r9, r10};
    const double f[13] = {f1, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, f11, f12, f13};
    const lifted::Result o = lifted::Call(address, CallArgs(r1, r13, r, f, lr, r31));
    r3 = o.r3;
    f1 = o.f1;
  };
  switch (uint32_t(kind)) {
    case 0:
      draw(0x82121D78, 0x82122818);
      break;
    case 1:
      draw(0x82120008, 0x82122824);
      break;
    case 2:
      draw(0x82120868, 0x82122838);
      break;
    case 3:
      draw(0x82121D78, 0x82122830);
      draw(0x82120868, 0x82122838);
      break;
    case 4:
      draw(0x82120BB8, 0x82122844);
      draw(0x82120868, 0x82122838);
      break;
    case 5:
      draw(0x82120BB8, 0x82122850);
      break;
    case 6:
      draw(0x82121280, 0x8212285C);
      break;
    default:
      draw(0x82121280, 0x82122868);
      break;
  }
  *f1_inout = f1;
  return r3;
}

uint64_t ParticlesBRecord(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r6,
                          uint64_t r7, uint64_t r8, double* f1_inout) {
  ITC_NATIVE_RUNNING("sub_8212BB20 ParticlesB::Record");
  double f1 = *f1_inout;
  uint64_t r5 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0,
         f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0, f21 = 0.0, f22 = 0.0,
         f23 = 0.0, f24 = 0.0, f25 = 0.0, f26 = 0.0, f27 = 0.0, f28 = 0.0, f29 = 0.0,
         f30 = 0.0, f31 = 0.0;
  // The 68,416-byte frame (the stack probe and the register saves are left
  // out in C++), its back chain; the sprite list at +176.
  r12 = uint64_t(int64_t(-131072)) | 62656;
  const uint32_t sp = uint32_t(r1) + uint32_t(r12);
  const PlainWindow stack(sp, 68416);
  stack.SetU32(sp, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | sp;
  r30 = r3;
  r28 = r4;
  const uint32_t self_at = uint32_t(r30);
  const PlainWindow self(self_at, schema::ParticlesB::kSize);
  r11 = uint64_t(int64_t(-2106851328));
  r9 = uint64_t(int64_t(static_cast<int64_t>(r28 * static_cast<uint64_t>(592))));
  r10 = self.U32(self_at + 2768);
  r10 = uint64_t(int64_t(static_cast<int64_t>(r10 * static_cast<uint64_t>(176))));
  r11 = uint64_t(int64_t(int64_t(r11) + -21504));
  r10 = r10 + r30;
  r3 = uint64_t(int64_t(int64_t(r1) + 176));
  r31 = uint64_t(int64_t(int64_t(r10) + 128));
  r27 = r9 + r11;
  r29 = 0;
  // SpriteList::Reset (sub_821298C0) as its entry (src/hooks/sprites.cpp)
  // runs it: the scalar float mode, the list reset, r3 and f1 as they were.
  lifted::ScalarFloatMode();
  sprites::ResetSprites(uint32_t(r3), sprites::kListCorners);
  // The texture (the holder's first), the list's +68 = 1 and its count 0.
  r11 = self.U32(self_at + 108);
  r4 = 0;
  r11 = guest::LoadU32(uint32_t(r11) + 0);
  r12 = uint64_t(int64_t(65536)) | 2724;
  stack.SetU32(uint32_t(r1) + uint32_t(r12), uint32_t(r11));
  r11 = 1;
  stack.SetU32(uint32_t(r1) + 244, uint32_t(r11));
  r11 = 0;
  r12 = uint64_t(int64_t(65536)) | 2720;
  stack.SetU32(uint32_t(r1) + uint32_t(r12), uint32_t(r11));
  r11 = self.U32(self_at + 2776);
  if (int32_t(r11) > 0) {
    r9 = uint64_t(int64_t(-2113929216));
    r10 = uint64_t(int64_t(-2113929216));
    r11 = uint64_t(int64_t(-2113929216));
    r3 = uint64_t(int64_t(int64_t(r27) + 464));
    const uint32_t camera_at = uint32_t(r3);
    const PlainWindow camera(camera_at & ~0xFu, 16);
    lifted::ScalarFloatMode();
    f0 = double(std::bit_cast<float>(guest::LoadU32(uint32_t(r9) + 7140)));
    f13 = double(std::bit_cast<float>(guest::LoadU32(uint32_t(r10) + 2608)));
    f30 = double(std::bit_cast<float>(guest::LoadU32(uint32_t(r11) + 2612)));
    for (;;) {
      // Each entry: its axes (+0, +16) facing the pass's camera, sized by
      // +100, unless its first is already 0 long.
      simde__m128 v0 = AsPs(camera.LoadV(camera_at));
      lifted::VectorFloatMode();
      simde__m128 v10 = Half();
      simde__m128 v13 = Dot3(v0, v0);
      r11 = uint64_t(int64_t(int64_t(r1) + 128));
      simde__m128 v11 = RootOf(v13, v10);
      stack.StoreV(sp + 128, AsSi(v11));
      lifted::ScalarFloatMode();
      f12 = stack.F(sp + 128);
      const uint32_t entry = uint32_t(r31);
      if (!lifted::CompareFloat(f12, f30).eq) {
        stack.SetF(sp + 96, f30);
        lifted::VectorFloatMode();
        v10 = Half();
        lifted::ScalarFloatMode();
        stack.SetF(sp + 100, f13);
        r10 = uint64_t(int64_t(int64_t(r1) + 144));
        stack.SetF(sp + 104, f30);
        stack.SetF(sp + 108, f30);
        r11 = uint64_t(int64_t(int64_t(r1) + 96));
        f12 = self.F(entry + 100);
        stack.SetF(sp + 92, f30);
        stack.SetF(sp + 124, f30);
        v13 = AsPs(stack.LoadV(sp + 96));
        r11 = uint64_t(int64_t(int64_t(r1) + 160));
        simde__m128 v12 = Perm135(v13);
        v11 = Perm99(v13);
        v13 = Perm99(v0);
        v0 = Perm135(v0);
        lifted::VectorFloatMode();
        v13 = simde_mm_mul_ps(v13, v12);
        v13 = NegMulSub(v0, v11, v13);
        v0 = Dot3(v13, v13);
        self.StoreV(entry, AsSi(v13));
        v11 = RootOf(v0, v10);
        v10 = Half();
        stack.StoreV(sp + 160, AsSi(v11));
        lifted::ScalarFloatMode();
        f11 = stack.F(sp + 160);
        f12 = double(float(f12 / f11));
        stack.SetF(sp + 80, f12);
        stack.SetF(sp + 84, f12);
        stack.SetF(sp + 88, f12);
        r11 = uint64_t(int64_t(int64_t(r1) + 80));
        v0 = AsPs(stack.LoadV(sp + 80));
        r11 = uint64_t(int64_t(int64_t(r31) + 16));
        lifted::VectorFloatMode();
        v0 = simde_mm_mul_ps(v13, v0);
        self.StoreV(entry, AsSi(v0));
        v12 = Perm99(v0);
        v13 = AsPs(camera.LoadV(camera_at));
        v11 = Perm135(v0);
        v0 = Perm135(v13);
        v13 = Perm99(v13);
        v0 = simde_mm_mul_ps(v12, v0);
        v0 = NegMulSub(v11, v13, v0);
        self.StoreV(entry + 16, AsSi(v0));
        v12 = AsPs(self.LoadV(entry + 16));
        v0 = Dot3(v12, v12);
        lifted::ScalarFloatMode();
        f12 = self.F(entry + 100);
        lifted::VectorFloatMode();
        v11 = RootOf(v0, v10);
        stack.StoreV(sp + 144, AsSi(v11));
        lifted::ScalarFloatMode();
        f11 = stack.F(sp + 144);
        f12 = double(float(f12 / f11));
        stack.SetF(sp + 112, f12);
        stack.SetF(sp + 116, f12);
        stack.SetF(sp + 120, f12);
        r10 = uint64_t(int64_t(int64_t(r1) + 112));
        v0 = AsPs(stack.LoadV(sp + 112));
        lifted::VectorFloatMode();
        v0 = simde_mm_mul_ps(v12, v0);
        self.StoreV(entry + 16, AsSi(v0));
      }
      // The entry's particles (+116), each a quad in the list (from +80 a
      // corner's 16 bytes, its color from +80 at list +32080, its two
      // picks at list +64080 and +66080), at most 500.
      r11 = self.U32(entry + 116);
      r5 = 0;
      if (int32_t(r11) > 0) {
        r8 = uint64_t(int64_t(int64_t(r1) + 264));
        r11 = __builtin_rotateleft64(uint32_t(r29) | (r29 << 32), 6) & 0xFFFFFFC0;
        r7 = __builtin_rotateleft64(uint32_t(r29) | (r29 << 32), 2) & 0xFFFFFFFC;
        r12 = uint64_t(int64_t(65536)) | 720;
        r6 = r1 + r12;
        r11 = r11 + r8;
        r9 = uint64_t(int64_t(int64_t(r31) + 16));
        r10 = uint64_t(int64_t(int64_t(r31) + 80));
        r7 = r7 + r6;
        r8 = uint64_t(int64_t(int64_t(r31) + 136));
        bool full = false;
        // The original sets the scalar mode at each particle; nothing in the
        // loop changes it (no vector step, no call), so after the first the
        // others find it set and do nothing: set once here.
        lifted::ScalarFloatMode();
        for (;;) {
          const uint32_t a9 = uint32_t(r9);
          const uint32_t a8 = uint32_t(r8);
          const uint32_t a11 = uint32_t(r11);
          f29 = self.F(a9 + 0);
          r29 = uint64_t(int64_t(int64_t(r29) + 1));
          f12 = self.F(entry + 0);
          f6 = f29;
          f12 = double(float(f12 * f0));
          f28 = self.F(a9 + 4);
          f11 = self.F(entry + 4);
          f2 = f28;
          f9 = self.F(entry + 8);
          f11 = double(float(f11 * f0));
          f27 = self.F(a9 + 8);
          f9 = double(float(f9 * f0));
          f10 = self.F(a8 + -8);
          f1 = f27;
          f26 = f29;
          f8 = self.F(a8 + -4);
          f25 = f28;
          f7 = self.F(a8 + 0);
          f24 = f27;
          stack.SetF(a11 + 4, f13);
          f23 = f29;
          const bool past = uint32_t(r29) > 499u;
          f6 = double(float(f6 * f0));
          f5 = double(float(f10 - f12));
          f31 = double(float(f12 + f10));
          f4 = double(float(f8 - f11));
          f3 = double(float(f7 - f9));
          f2 = double(float(f2 * f0));
          f7 = double(float(f9 + f7));
          f1 = double(float(f1 * f0));
          f8 = double(float(f11 + f8));
          f9 = double(float(f26 * f0));
          f22 = f28;
          f12 = double(float(f5 - f6));
          stack.SetF(a11 + -8, f12);
          f6 = double(float(f25 * f0));
          f5 = double(float(f24 * f0));
          f21 = f27;
          f11 = double(float(f4 - f2));
          stack.SetF(a11 + -4, f11);
          f10 = double(float(f3 - f1));
          stack.SetF(a11 + 0, f10);
          stack.SetF(a11 + 20, f13);
          f9 = double(float(f31 - f9));
          stack.SetF(a11 + 8, f9);
          f12 = double(float(f23 + f12));
          f8 = double(float(f8 - f6));
          stack.SetF(a11 + 12, f8);
          f7 = double(float(f7 - f5));
          stack.SetF(a11 + 16, f7);
          stack.SetF(a11 + 24, f12);
          f11 = double(float(f22 + f11));
          stack.SetF(a11 + 28, f11);
          stack.SetF(a11 + 36, f13);
          f10 = double(float(f21 + f10));
          stack.SetF(a11 + 32, f10);
          stack.SetF(a11 + 52, f13);
          f9 = double(float(f29 + f9));
          stack.SetF(a11 + 40, f9);
          f12 = double(float(f28 + f8));
          stack.SetF(a11 + 44, f12);
          f11 = double(float(f27 + f7));
          stack.SetF(a11 + 48, f11);
          // The entry's color (+80, 16 bytes) for the quad's four corners.
          const uint32_t a10 = uint32_t(r10);
          r6 = CopyColorFour(self, a10, stack, a11 + 31992);
          r11 = uint64_t(int64_t(int64_t(r11) + 64));
          r6 = self.U32(a8 + 28);
          stack.SetU32(uint32_t(r7) + -2000, uint32_t(r6));
          r6 = self.U32(a8 + 24);
          stack.SetU32(uint32_t(r7) + 0, uint32_t(r6));
          r7 = uint64_t(int64_t(int64_t(r7) + 4));
          if (past) {
            full = true;
            break;
          }
          r6 = self.U32(entry + 116);
          r5 = uint64_t(int64_t(int64_t(r5) + 1));
          r8 = uint64_t(int64_t(int64_t(r8) + 48));
          if (!(int32_t(r5) < int32_t(r6))) {
            break;
          }
        }
        if (full) {
          break;
        }
      }
      if (uint32_t(r29) > 499u) {
        break;
      }
      // The next entry, wrapping after the last (+104 the capacity).
      r11 = self.U32(self_at + 104);
      r11 = uint64_t(int64_t(static_cast<int64_t>(r11 * static_cast<uint64_t>(176))));
      r11 = r11 + r30;
      r11 = uint64_t(int64_t(int64_t(r11) + -48));
      if (uint32_t(r31) == uint32_t(r11)) {
        r31 = uint64_t(int64_t(int64_t(r30) + 128));
      } else {
        r31 = uint64_t(int64_t(int64_t(r31) + 176));
      }
      r11 = self.U32(self_at + 2776);
      r4 = uint64_t(int64_t(int64_t(r4) + 1));
      if (!(int32_t(r4) < int32_t(r11))) {
        break;
      }
    }
  }
  // The list's count, then the layer and the list's draw.
  r4 = r28;
  r12 = uint64_t(int64_t(65536)) | 2720;
  stack.SetU32(uint32_t(r1) + uint32_t(r12), uint32_t(r29));
  r3 = r30;
  // Overlay::LayerFor (sub_82126630) as its entry runs it: r3 the layer
  // for the pass in r4, f1 as it was.
  r3 = sprites::LayerFor(uint32_t(r4));
  r5 = r3;
  r4 = r27;
  r3 = uint64_t(int64_t(int64_t(r1) + 176));
  {
    // SpriteList::Draw (sub_821292B0): its native form, the recorder's
    // entry's work where the list isn't hidden (+64 = 0), called directly.
    const lifted::Result o = sprites::DrawSpriteList(r1, r13, r3, r4, r5, r6, r7, r8, r9, f1);
    r3 = o.r3;
    f1 = o.f1;
  }
  *f1_inout = f1;
  return r3;
}

namespace {

// A host vector (x, y, z, w as floats) in the lifted code's lane order (x
// in the top lane, as VectorOf and PlainWindow::LoadV hold a guest vector),
// and back.
simde__m128 LoadHostVector(const void* p) {
  const simde__m128 v = simde_mm_loadu_ps(static_cast<const float*>(p));
  return simde_mm_shuffle_ps(v, v, SIMDE_MM_SHUFFLE(0, 1, 2, 3));
}
void StoreHostVector(void* p, simde__m128 v) {
  simde_mm_storeu_ps(static_cast<float*>(p), simde_mm_shuffle_ps(v, v, SIMDE_MM_SHUFFLE(0, 1, 2, 3)));
}

}  // namespace

lifted::Result ParticlesCRecord(uint64_t r1, uint64_t r13, schema::ParticlesCData* c,
                                uint32_t pass, uint64_t r7, uint64_t r8, double f1) {
  ITC_NATIVE_RUNNING("sub_8212C6D0 ParticlesC::Record");
  // The original's 68,368-byte frame on the game's stack (its back chain at
  // +0): the sprite list at +176 (500 sprites: corners from list +80, 64
  // bytes a sprite; colors from +32,080; the two texture coordinate choices
  // from +64,080 and +66,080; the count at +0x109F0, the texture at
  // +0x109F4, the blend kind at +68). Its other words are scratch nothing
  // reads afterwards.
  constexpr uint32_t kFrame = 68368;
  const uint32_t sp = uint32_t(r1) - kFrame;
  const uint64_t frame = (r1 & 0xFFFFFFFF00000000ull) | sp;
  const PlainWindow stack(sp, kFrame);
  stack.SetU32(sp, uint32_t(r1));
  const uint32_t list = sp + 176;
  // The pass's camera (592-byte records from 0x826BAC00), its direction at
  // +464.
  const uint64_t camera = uint64_t(int64_t(int32_t(0x826BAC00u))) + uint64_t(pass) * 592;
  const uint32_t direction_at = uint32_t(camera) + 464;

  // SpriteList::Reset (sub_821298C0) as its entry runs it: the scalar float
  // mode, the list reset.
  lifted::ScalarFloatMode();
  sprites::ResetSprites(list, sprites::kListCorners);
  stack.SetU32(list + 0x109F0, 0);
  stack.SetU32(list + 0x109F4, guest::LoadU32(c->texture));
  stack.SetU32(list + 68, 2);

  // The registers the original leaves for SpriteList::Draw (r6 to r9, f1),
  // passed on as they are.
  uint64_t r6 = 0;
  uint64_t r9 = uint64_t(pass) * 592;
  uint32_t drawn = 0;
  const int32_t count = int32_t(c->count);
  if (count > 0) {
    r8 = uint64_t(int64_t(int32_t(0x82000000u)));
    r9 = r8;
    r7 = frame + 66256;
    const PlainWindow camera_window(direction_at, 16);
    const double scale = G::half();
    const double one = G::one();
    const double zero = G::zero();
    const uint32_t zero_word = std::bit_cast<uint32_t>(float(zero));
    const uint32_t one_word = std::bit_cast<uint32_t>(float(one));
    schema::ParticlesCEntryData* entries = ParticlesCEntries(c);
    // The original switches between the vector mode (flush to zero) and the
    // scalar mode (denormals kept) several times per entry, each switch an
    // MXCSR read and write (about 40% of this function on the compat build).
    // Two passes instead: the axes, all vector work but two divisions, in
    // the vector mode; then the quads, all scalar work, in the scalar mode.
    // The results are the same bits: the camera's direction is the same for
    // every entry, so its length and the right axis' unscaled form are
    // worked out once; a division done in the vector mode (Quotient) gives
    // the scalar mode's float but where the size is denormal or the quotient
    // flushed to zero, and redoes those in the scalar mode.
    const uint32_t csr = Fpscr::getcsr();
    const uint32_t scalar_csr = csr & ~uint32_t(Fpscr::FlushMask);
    const uint32_t vector_csr = csr | uint32_t(Fpscr::FlushMask);
    // The shown entries, in the original's order, the first 500.
    uint16_t shown[500];
    {
      simde__m128 dir = AsPs(camera_window.LoadV(direction_at));
      vector_library::PinInMode(dir);
      Fpscr::setcsr(vector_csr);
      asm volatile("" ::: "memory");
      vector_library::PinInMode(dir);
      // size / root as the scalar mode's float (its bits), from the vector
      // mode. root is a vector result (never denormal there); the vector
      // mode reads a denormal size as 0 and flushes a denormal quotient, so
      // those take the scalar mode (rare: a quotient that isn't 0 is the
      // same in both modes).
      auto quotient = [&](float size, float root) -> uint32_t {
        float q = float(double(size) / double(root));
        const uint32_t size_bits = std::bit_cast<uint32_t>(size) & 0x7FFFFFFFu;
        const uint32_t q_bits = std::bit_cast<uint32_t>(q) & 0x7FFFFFFFu;
        const bool denormal_size = size_bits != 0 && size_bits < 0x00800000u;
        if (denormal_size || (q_bits == 0 && size_bits != 0)) [[unlikely]] {
          vector_library::PinInMode(size, root);
          Fpscr::setcsr(scalar_csr);
          vector_library::PinInMode(size, root);
          q = float(double(size) / double(root));
          vector_library::PinInMode(q);
          Fpscr::setcsr(vector_csr);
        }
        return std::bit_cast<uint32_t>(q);
      };
      // The direction's length (0: the axes are kept as they were), and the
      // right axis before its sizing: the direction crossed with (0, 1, 0)
      // and that one's length.
      const simde__m128 half = Half();
      const simde__m128 length_v = RootOf(Dot3(dir, dir), half);
      const double length = std::bit_cast<float>(WordOf(length_v, 0));
      const bool facing = !lifted::CompareFloat(length, zero).eq;
      const simde__m128 y_axis = VectorOf(zero_word, one_word, zero_word, zero_word);
      const simde__m128 right_unit =
          NegMulSub(Perm135(dir), Perm99(y_axis), simde_mm_mul_ps(Perm99(dir), Perm135(y_axis)));
      const float right_length = std::bit_cast<float>(WordOf(RootOf(Dot3(right_unit, right_unit), half), 0));
      const simde__m128 dir_135 = Perm135(dir);
      const simde__m128 dir_99 = Perm99(dir);
      uint32_t index = c->oldest;
      for (;;) {
        schema::ParticlesCEntryData& e = entries[index];
        if (e.shown != 0) {
          // The entry's axes facing the pass's camera: right = the camera's
          // direction crossed with (0, 1, 0), up = right crossed with the
          // direction, each sized by the entry's size.
          if (facing) {
            const uint32_t right_scale = quotient(e.size, right_length);
            const simde__m128 right =
                simde_mm_mul_ps(right_unit, VectorOf(right_scale, right_scale, right_scale, zero_word));
            StoreHostVector(&e.right_x, right);
            const simde__m128 up_unit =
                NegMulSub(Perm135(right), dir_99, simde_mm_mul_ps(Perm99(right), dir_135));
            const float up_length = std::bit_cast<float>(WordOf(RootOf(Dot3(up_unit, up_unit), half), 0));
            const uint32_t up_scale = quotient(e.size, up_length);
            StoreHostVector(&e.up_x,
                            simde_mm_mul_ps(up_unit, VectorOf(up_scale, up_scale, up_scale, zero_word)));
          }
          shown[drawn++] = uint16_t(index);
          r7 += 4;
          r9 = e.alpha_int;
          if (drawn > 499) {
            break;
          }
        }
        // The next entry, wrapping after the capacity's last.
        index = index == c->capacity - 1 ? 0 : index + 1;
        r6++;
        if (!(int32_t(r6) < int32_t(c->count))) {
          break;
        }
      }
      // The axes' stores before the mode changes back.
      asm volatile("" ::: "memory");
      Fpscr::setcsr(scalar_csr);
      asm volatile("" ::: "memory");
    }
    for (uint32_t i = 0; i < drawn; i++) {
      const schema::ParticlesCEntryData& e = entries[shown[i]];
      // The quad: corners position - right - up, position + right - up,
      // then those two plus up (right and up times the game's 0.5 where
      // the original scales them, up whole in the last two), w 1.0, in the list.
      const double rx = float(double(e.right_x) * scale);
      const double ry = float(double(e.right_y) * scale);
      const double rz = float(double(e.right_z) * scale);
      const double ux = e.up_x, uy = e.up_y, uz = e.up_z;
      const double usx = float(ux * scale);
      const double usy = float(uy * scale);
      const double usz = float(uz * scale);
      const double px = e.position_x, py = e.position_y, pz = e.position_z;
      const double c0x = float(double(float(px - rx)) - usx);
      const double c0y = float(double(float(py - ry)) - usy);
      const double c0z = float(double(float(pz - rz)) - usz);
      const double plus_z = float(pz + rz);
      const double c1x = float(double(float(px + rx)) - usx);
      const double c1y = float(double(float(py + ry)) - usy);
      const double c1z = float(plus_z - usz);
      f1 = plus_z;
      const uint32_t corners = list + 80 + 64 * i;
      const double quad[4][3] = {{c0x, c0y, c0z},
                                 {c1x, c1y, c1z},
                                 {float(c0x + ux), float(c0y + uy), float(c0z + uz)},
                                 {float(ux + c1x), float(uy + c1y), float(uz + c1z)}};
      for (uint32_t k = 0; k < 4; k++) {
        stack.SetF(corners + 16 * k + 0, quad[k][0]);
        stack.SetF(corners + 16 * k + 4, quad[k][1]);
        stack.SetF(corners + 16 * k + 8, quad[k][2]);
        stack.SetF(corners + 16 * k + 12, one);
      }
      // The color (red, green, blue, alpha_int) at each corner.
      const uint32_t colors = list + 32080 + 64 * i;
      for (uint32_t k = 0; k < 4; k++) {
        stack.SetU32(colors + 16 * k + 0, e.red);
        stack.SetU32(colors + 16 * k + 4, e.green);
        stack.SetU32(colors + 16 * k + 8, e.blue);
        stack.SetU32(colors + 16 * k + 12, e.alpha_int);
      }
      stack.SetU32(list + 64080 + 4 * i, 4);
      stack.SetU32(list + 66080 + 4 * i, 0);
    }
  }
  // The list's count, then the layer (Overlay::LayerFor, sub_82126630) and
  // the list's draw (SpriteList::Draw, sub_821292B0, its native form).
  stack.SetU32(list + 0x109F0, drawn);
  const uint64_t layer = sprites::LayerFor(pass);
  return sprites::DrawSpriteList(frame, r13, frame + 176, camera, layer, r6, r7, r8, r9, f1);
}

uint32_t BodyMatrixCopy(uint32_t out, uint32_t view) {
  ITC_NATIVE_RUNNING("sub_82126FF0 OverlayView::BodyMatrixCopy");
  const uint32_t one = guest::LoadU32(G::one_address());
  // The out matrix is the caller's stack frame (heap pages): translated once
  // for the w column's stores and the matrix's, else word by word as before.
  uint8_t* const p = guest::PlainRange(out, 64);
  for (uint32_t row = 0; row < 4; row++) {
    if (p) [[likely]] {
      guest::StoreU32At(p + 16 * row + 12, one);
    } else {
      guest::StoreU32(out + 16 * row + 12, one);
    }
  }
  // The original reads the matrix after those stores, into its stack, then
  // writes it out.
  // The body (dual: a host RigidBody, or guest memory) keeps its matrix as
  // 16 host-order floats (wave A2): on its own handle, read them from the
  // host struct at once (each word as LoadU32 would give it); else the range
  // as before, batched.
  const uint32_t body = Body(view);
  const uint32_t from = va::RigidBodyMatrix(body);
  uint32_t words[16];
  if (schema::RigidBodyData* d = schema::RigidBody(body).direct()) {
    std::memcpy(words, reinterpret_cast<const uint8_t*>(d) + offsetof(schema::RigidBodyData, matrix_m00),
                sizeof(words));
  } else {
    guest::LoadWords(from, 16, words);
  }
  if (p) [[likely]] {
    for (uint32_t i = 0; i < 16; i++) {
      guest::StoreU32At(p + 4 * i, words[i]);
    }
  } else {
    guest::StoreWords(out, 16, words);
  }
  return out;
}

uint32_t IsBehindCamera(uint32_t overlays, uint32_t point) {
  ITC_NATIVE_RUNNING("sub_82124630 CarOverlays::IsBehindCamera");
  const schema::CarOverlays self(overlays);
  const uint32_t pass = self.camera_pass();
  const uint32_t view = View(overlays, self.view_slot());
  const uint32_t matrix = BodyMatrix(view);
  const uint32_t one = guest::LoadU32(G::one_address());
  auto bits = [](float f) { return std::bit_cast<uint32_t>(f); };
  const double px = guest::LoadFloat(point + 0);
  const double py = guest::LoadFloat(point + 4);
  const double pz = guest::LoadFloat(point + 8);
  const simde__m128 from_eye =
      VectorOf(bits(Difference(px, schema::CameraPass(pass).eye_x())),
               bits(Difference(py, schema::CameraPass(pass).eye_y())),
               bits(Difference(pz, schema::CameraPass(pass).eye_z())), one);
  // The car's position (the body matrix's row 3): on the body's own handle,
  // its host-order words read from the host struct (what each LoadFloat
  // gives there, as BodyMatrixCopy reads them); else through the view.
  float car[3];
  if (const schema::RigidBodyData* d = schema::RigidBody(Body(view)).direct()) [[likely]] {
    std::memcpy(car, reinterpret_cast<const uint8_t*>(d) + offsetof(schema::RigidBodyData, matrix_m30),
                sizeof(car));
  } else {
    car[0] = schema::VectorLibMatrix(matrix).m30();
    car[1] = schema::VectorLibMatrix(matrix).m31();
    car[2] = schema::VectorLibMatrix(matrix).m32();
  }
  const simde__m128 from_car = VectorOf(bits(Difference(px, car[0])),
                                        bits(Difference(py, car[1])),
                                        bits(Difference(pz, car[2])), one);
  const uint32_t csr = Fpscr::getcsr();
  const simde__m128 dot =
      Flushing(csr, csr | uint32_t(Fpscr::FlushMask), Dot3, from_car, from_eye);
  return double(std::bit_cast<float>(WordOf(dot, 0))) < double(G::zero()) ? 0
                                                                                              : 1;
}

namespace {

// A save flag: the halfword at player 0's save data + `offset` + 12 x id
// (lhax, then cntlzw: any nonzero halfword, negative ones too, is 1).
uint32_t SaveFlag(uint32_t id, uint32_t offset) {
  if (id > 399) {
    return 0;
  }
  const uint32_t save = va::SaveDataOf(0);
  return guest::LoadU16(save + offset + 12 * id) != 0 ? 1 : 0;
}

}  // namespace

uint32_t SaveFlag199FA(uint32_t id) {
  ITC_NATIVE_RUNNING("sub_82126BB0 SaveFlag199FA");
  return SaveFlag(id, 0x199FA);
}

uint32_t SaveFlag199F8(uint32_t id) {
  ITC_NATIVE_RUNNING("sub_82126C08 SaveFlag199F8");
  return SaveFlag(id, 0x199F8);
}

uint32_t SaveFlag199FC(uint32_t id) {
  ITC_NATIVE_RUNNING("sub_82126C58 SaveFlag199FC");
  return SaveFlag(id, 0x199FC);
}

uint32_t SaveFlag199F8Or199FC(uint32_t id) {
  ITC_NATIVE_RUNNING("sub_82126CB0 SaveFlag199F8Or199FC");
  if (id > 399) {
    return 0;
  }
  return (SaveFlag199F8(id) != 0 || SaveFlag199FC(id) != 0) ? 1 : 0;
}

uint32_t RacerInCurrentStage(uint32_t id) {
  ITC_NATIVE_RUNNING("sub_82126B50 RacerInCurrentStage");
  if (id > 399) {
    return 0;
  }
  const uint32_t race = G::race_data();
  const int32_t index = va::RacersIndexOf(race + 48, id);
  return va::StagesHasRacer(race + 0x59620, uint32_t(index), 0xFFFFFFFFu);
}

bool UpdateTrails(uint32_t overlays, uint32_t scratch) {
  ITC_NATIVE_RUNNING("sub_82124EE0 CarOverlays::UpdateTrails");
  const schema::CarOverlays self(overlays);
  for (uint32_t wheel = 0; wheel < 4; wheel++) {
    const int32_t capacity =
        int32_t(schema::Trail(LoadWord(self, self.trails_address() + 4 * wheel)).capacity());
    if (capacity == 0 || capacity == -1) {
      return false;
    }
  }
  const schema::CarOverlaysParams table = self.params();
  const uint32_t view = View(overlays, self.view_slot());
  if (va::DebugSwitchOff() != 0) {
    return true;
  }
  const uint32_t zero = guest::LoadU32(G::zero_address());
  const uint32_t one = guest::LoadU32(G::one_address());
  const double zero_value = std::bit_cast<float>(zero);
  // The direction passed to Trail::AddPoint, (0, 1, 0, 0). The original
  // puts it back to the same when its length is 0.0, which it never is.
  const uint32_t direction[4] = {zero, one, zero, zero};
  const int32_t mode = int32_t(self.view_mode());
  uint32_t value = (mode == 1 || mode == 2) ? 0 : 1;
  const double width_scale = G::frame_scale();
  // The car overlays' host struct, for the wheels' counters (it stays put).
  schema::CarOverlaysData* const own = self.direct();
  for (uint32_t wheel = 0; wheel < 4; wheel++) {
    const uint32_t trail = LoadWord(self, self.trails_address() + 4 * wheel);
    const WheelCounters counter = Counters(self, own, wheel);
    uint32_t due = 0;
    const float axle = AxleValue3384(view, wheel);
    if (WheelOnGround(view, wheel) != 0 && WheelSurfaceMarks(view, wheel) != 0 &&
        double(WheelSlip(view, wheel, table.trail_slip_threshold())) != zero_value) {
      uint32_t count = counter.trail_counter();
      if (!(table.trail_least_count() > count) &&
          !(count > table.trail_most_count())) {
        due = 1;
      }
      const uint32_t most = table.trail_most_count() << 1;
      count = count + 1;
      counter.set_trail_counter(count > most ? most : count);
    } else {
      counter.set_trail_counter(0);
    }

    // The point: the contact position plus the offset, then the lift.
    const ContactPoint contact = WheelContactPoint(view, wheel);
    auto sum = [&](uint32_t k) {
      return std::bit_cast<uint32_t>(float(double(contact.Float(k)) +
                                           double(guest::LoadFloat(G::contact_offset_address() + 4 * k))));
    };
    const simde__m128 at = VectorOf(sum(0), sum(1), sum(2), one);
    const uint32_t csr = Fpscr::getcsr();
    const simde__m128 point = Flushing(csr, csr | uint32_t(Fpscr::FlushMask), Add, at,
                                       LoadVector(G::trail_lift_address()));
    for (int k = 0; k < 4; k++) {
      guest::StoreU32(scratch + 4 * k, WordOf(point, k));
    }

    if (due != 0) {
      const uint32_t state = counter.trail_added() != 0 ? 2 : 1;
      if (wheel >= 2) {
        value = 1;
      }
      const double speed = SpeedKmh(view);
      const double width = float(double(axle) * width_scale);
      uint32_t added = 0;
      TrailAddPoint(trail, scratch, speed, width, direction, state, value, &added);
      if (added == 0) {
        due = 0;
      }
    }
    counter.set_trail_added(due);
    TrailSetLastPosition(trail, scratch);
  }
  return true;
}

uint32_t NoSaveFlags(uint32_t id) {
  ITC_NATIVE_RUNNING("sub_82127198 OverlayView::NoSaveFlags");
  if (id > 399 || SaveFlag199FA(id) != 0) {
    return 0;
  }
  return SaveFlag199F8Or199FC(id) == 0 ? 1 : 0;
}

uint32_t FlagsKind(uint32_t overlays, uint32_t id, int32_t a, int32_t b,
                   int32_t c, int32_t d) {
  ITC_NATIVE_RUNNING("sub_82122DB8 CarOverlays::FlagsKind");
  const schema::CarOverlays self(overlays);
  View(overlays, self.view_slot());
  if (NoSaveFlags(id) != 0) {
    return 0;
  }
  int32_t ids[4] = {a, b, c, d};
  const int count = c == -1 ? 2 : d == -1 ? 3 : 4;
  for (int i = 0; i < count; i++) {
    if (SaveFlag199FA(uint32_t(ids[i])) == 0) {
      return 1;
    }
  }
  return 2;
}

uint32_t MarkerKind(uint32_t overlays, int32_t id, uint32_t fallback) {
  ITC_NATIVE_RUNNING("sub_82122EA8 CarOverlays::MarkerKind");
  const schema::CarOverlays self(overlays);
  int32_t first = 0, last = 0;
  if (id == 67 || id == 68 || id == 374 || id == 375) {
    first = id <= 68 ? 67 : 374;
    return FlagsKind(overlays, uint32_t(id), first, first + 1, -1, -1);
  }
  if (id >= 107 && id <= 109) {
    first = 107, last = 109;
  } else if (id >= 111 && id <= 114) {
    first = 111, last = 114;
  } else if (id >= 248 && id <= 250) {
    first = 248, last = 250;
  } else if (id >= 304 && id <= 306) {
    first = 304, last = 306;
  } else if (id >= 383 && id <= 385) {
    first = 383, last = 385;
  } else if (id >= 393 && id <= 395) {
    first = 393, last = 395;
  } else {
    return fallback;
  }
  View(overlays, self.view_slot());
  if (NoSaveFlags(uint32_t(id)) != 0) {
    return 0;
  }
  for (int32_t flag = first; flag <= last; flag++) {
    if (SaveFlag199FA(uint32_t(flag)) == 0) {
      return 1;
    }
  }
  return 2;
}

}  // namespace race_overlays

namespace race_overlays {

namespace {

// The model point `index` in world space at frame + 80, as the effects'
// updates place it: the body matrix copied to frame + 112, the point's
// position to frame + 96, then copied to frame + 80 (ld and std), its x less
// `shift` (fsubs) when given, and transformed by the matrix in place
// (Vec4::Transform, with its override's checks around it).
void WorldPoint(uint32_t view, int32_t index, uint32_t frame,
                const double* shift) {
  BodyMatrixCopy(frame + 112, view);
  const uint32_t position = OverlayViewPointPosition(frame + 96, view, index);
  CopyDoublewords(position, frame + 80);
  if (shift) {
    guest::StoreFloat(frame + 80,
                      Difference(guest::LoadFloat(frame + 80), *shift));
  }
  debug::Vec4Transform(frame + 80, frame + 112, frame + 80);
}

}  // namespace

float VehicleFloat2508(uint32_t view) {
  ITC_NATIVE_RUNNING("sub_82126A90 OverlayView::VehicleFloat2508");
  return schema::Vehicle(schema::OverlayView(view).vehicle()).backfire_strength();
}

void LightSpriteShow(uint32_t sprite, uint32_t position) {
  ITC_NATIVE_RUNNING("sub_8211EAA0 LightSprite::Show");
  const schema::OverlaySpriteEntry at(schema::LightSprite(sprite).sprite_address());
  const schema::OverlayParams table = schema::LightSprite(sprite).params();
  CopyVector(position, at.position_address());
  at.set_shown(1);
  CopyFloat(table.size_address(), at.size_address());
  CopyFloat(table.alpha_address(), at.alpha_address());
  const uint32_t life = table.life();
  at.set_kind(0);
  at.set_life(life);
  const int32_t r = int32_t(Rand());
  const int32_t alpha = Fctiwz(at.alpha());
  at.set_unknown_116(uint32_t(r - (r / 4) * 4));
  at.set_red(255);
  at.set_green(255);
  at.set_blue(255);
  at.set_alpha_int(uint32_t(alpha));
}

void UpdateLightSprites(uint32_t overlays, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_821251C0 CarOverlays::UpdateLightSprites");
  const schema::CarOverlays self(overlays);
  const uint32_t view = View(overlays, self.view_slot());
  const uint32_t word = VehicleWord2252(view);
  CopyFloat(G::one_address(), frame + 92);
  if (va::DebugSwitchOff() != 0) {
    return;
  }
  const double shift = G::axle_scale();
  for (int32_t i = 0; i < 4; i++) {
    const uint32_t sprite = LoadWord(self, self.light_sprites_address() + 4 * uint32_t(i));
    if (OverlayViewHasPoint(view, 4 + i) == 0) {
      continue;
    }
    WorldPoint(view, 4 + i, frame, &shift);
    if (VehicleByte2504(view) != 0) {
      VehicleFloat2508(view);  // left in f1, which LightSprite::Show doesn't read
      LightSpriteShow(sprite, frame + 80);
    }
    LightSpriteSetPosition(sprite, frame + 80);
  }
  self.set_vehicle_word_2252(word);
}

bool UpdateParticlesB(uint32_t overlays, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_821252D0 CarOverlays::UpdateParticlesB");
  const schema::CarOverlays self(overlays);
  for (uint32_t i = 0; i < 4; i++) {
    const int32_t capacity =
        int32_t(schema::ParticlesB(LoadWord(self, self.particles_b_address() + 4 * i)).capacity());
    if (capacity == 0 || capacity == -1) {
      return false;
    }
  }
  const uint32_t view = View(overlays, self.view_slot());
  CopyFloat(G::one_address(), frame + 92);
  if (va::DebugSwitchOff() != 0) {
    return true;
  }
  const double shift = G::axle_scale();
  for (int32_t i = 0; i < 4; i++) {
    const uint32_t effect = LoadWord(self, self.particles_b_address() + 4 * uint32_t(i));
    if (OverlayViewHasPoint(view, 4 + i) == 0) {
      continue;
    }
    WorldPoint(view, 4 + i, frame, &shift);
    // The speed and +6252 go in f3 and f2, which ParticlesB::Emit doesn't
    // read; +6256, the last read, is its f1.
    SpeedKmh(view);
    VehicleFloat6252(view);
    const double factor = VehicleFloat6256(view);
    uint32_t result = 0;
    double sine = factor;
    ParticlesBEmit(effect, frame + 80, factor, &result, &sine);
    ParticlesBSetPosition(effect, frame + 80);
  }
  return true;
}

bool LampPointNow(uint32_t overlays, int32_t index, uint32_t frame, float out[3]) {
  const schema::CarOverlays self(overlays);
  const uint32_t view = View(overlays, self.view_slot());
  if (view == 0 || schema::OverlayView(view).model() == 0 ||
      OverlayViewHasPoint(view, index) == 0) {
    return false;
  }
  const double shift = G::axle_scale();
  WorldPoint(view, index, frame, &shift);
  for (uint32_t k = 0; k < 3; k++) {
    out[k] = guest::LoadFloat(frame + 80 + 4 * k);
  }
  return true;
}

void UpdateParticlesC(uint32_t overlays, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_82125798 CarOverlays::UpdateParticlesC");
  const schema::CarOverlays self(overlays);
  const uint32_t view = View(overlays, self.view_slot());
  CopyFloat(G::one_address(), frame + 92);
  // --car_light_trails off: nothing emitted.
  if (!ITC_FLAG(car_light_trails)) {
    return;
  }
  for (int32_t i = 0; i < 4; i++) {
    schema::ParticlesCData* effect =
        ParticlesCOf(LoadWord(self, self.particles_c_address() + 4 * uint32_t(i)));
    if (OverlayViewHasPoint(view, 14 + i) == 0) {
      continue;
    }
    WorldPoint(view, 14 + i, frame, nullptr);
    // The point (on the game's stack, w the 1.0 above), read once.
    const float point[4] = {guest::LoadFloat(frame + 80), guest::LoadFloat(frame + 84),
                            guest::LoadFloat(frame + 88), guest::LoadFloat(frame + 92)};
    if (frame_pacing::DeltaTimeOn()) {
      // Delta time: ParticlesCStep emits and positions on every race pass;
      // the tick only notes its emit in the once-a-tick ring.
      if (IsBehindCamera(overlays, frame + 80) == 0) {
        ParticlesCTickEmit(effect);
      }
      continue;
    }
    if (IsBehindCamera(overlays, frame + 80) == 0) {
      ParticlesCEmit(effect, point);
    }
    const double speed = SpeedKmh(view);
    ParticlesCSetPosition(effect, point, speed);
  }
}

// Delta time's red trails (docs/delta-time.md, "The draw side and the
// fixes"). The game emits an entry a tick at each light and ages the entries
// a tick at a time; with --delta_time they step on every race pass that
// simulated time instead, so the trail's front stays on the light. The
// once-a-tick ring (tick_emits, a bit a tick) keeps what the game's own ring
// would hold, for rand()'s draws: as many a tick, from the ticks only.
namespace {

constexpr uint32_t kTickJitterSlots = 64;

// The trails emptied when a replay reset or a mode change came since they
// were last stepped (SimStep_ResetEpoch).
void ParticlesCSyncReset(schema::ParticlesCData* c) {
  const uint32_t epoch = frame_pacing::SimStep_ResetEpoch();
  if (c->reset_epoch == epoch) {
    return;
  }
  c->reset_epoch = epoch;
  schema::ParticlesCEntryData* entries = ParticlesCEntries(c);
  for (uint32_t i = 0; i < kParticlesCSlots; i++) {
    entries[i].shown = 0;
  }
  c->count = 0;
  c->oldest = 0;
  c->newest = 0;
  c->tick_emits = 0;
}

uint32_t ParticlesCLife(const schema::ParticlesCData* c) {
  return schema::OverlayParams(c->params).life();
}

float Distance3(const float a[3], float bx, float by, float bz) {
  const float dx = a[0] - bx, dy = a[1] - by, dz = a[2] - bz;
  return std::sqrt(dx * dx + dy * dy + dz * dz);
}

// --log_light_trails: the first car's first trail, counted once a second.
struct TrailLog {
  std::chrono::steady_clock::time_point last{};
  uint64_t passes[2] = {}, unstepped[2] = {};
  double gap_sum[2] = {}, gap_most[2] = {}, scale_sum[2] = {};
};
TrailLog g_trail_log;
bool g_trail_full_logged = false;

}  // namespace

void ParticlesCTickEmit(schema::ParticlesCData* c) {
  ParticlesCSyncReset(c);
  if (uint32_t(std::popcount(c->tick_emits)) < c->tick_capacity) {
    c->tick_emits |= 1;
  }
}

void ParticlesCTickUpdate(schema::ParticlesCData* c, uint32_t* r3) {
  ParticlesCSyncReset(c);
  const int32_t life = int32_t(ParticlesCLife(c));
  // From the oldest, as ParticlesC::Update walks its ring: a draw each, and
  // the entries whose life runs out this tick gone (bit k: emitted k ticks
  // ago, life - 1 - k left after this tick).
  for (int32_t k = int32_t(kTickJitterSlots) - 1; k >= 0; k--) {
    if (((c->tick_emits >> k) & 1) == 0) {
      continue;
    }
    const int32_t drawn = int32_t(Rand());
    *r3 = uint32_t(drawn);
    c->tick_jitter[(c->tick_serial - uint32_t(k)) % kTickJitterSlots] = uint8_t(drawn % 3);
    if (life - 1 - k <= 0 || k == int32_t(kTickJitterSlots) - 1) {
      c->tick_emits &= ~(uint64_t(1) << k);
    }
  }
  c->tick_serial++;
  c->tick_emits <<= 1;
}

void ParticlesCStep(uint32_t overlays, uint32_t frame, double scale, bool log) {
  const schema::CarOverlays self(overlays);
  const uint32_t view = View(overlays, self.view_slot());
  if (view == 0 || schema::OverlayView(view).model() == 0) {
    return;
  }
  // CarOverlays::Update runs the effects' updates (UpdateParticlesC among
  // them) only with +136 0 or 3; the entries age either way.
  const uint32_t word_136 = self.race_word_28();
  const bool emits = word_136 == 0 || word_136 == 3;
  for (int32_t i = 0; i < 4; i++) {
    const bool logged = log && i == 0;
    const uint32_t handle = LoadWord(self, self.particles_c_address() + 4 * uint32_t(i));
    schema::ParticlesCData* c = handle != 0 ? schema::ParticlesC(handle).direct() : nullptr;
    if (c == nullptr || c->capacity == 0) {
      continue;
    }
    ParticlesCSyncReset(c);
    const bool render_only = frame_pacing::GameMessages_IsRenderOnlyPass();
    if (!(scale > 0.0) || OverlayViewHasPoint(view, 14 + i) == 0) {
      if (logged) {
        g_trail_log.unstepped[render_only ? 1 : 0]++;
      }
      continue;
    }
    const float s = float(scale);
    const schema::OverlayParams table(c->params);
    const float life = float(table.life());
    schema::ParticlesCEntryData* entries = ParticlesCEntries(c);
    const uint32_t capacity = c->capacity;

    // The light's point now, as CarOverlays::UpdateParticlesC places it.
    CopyFloat(G::one_address(), frame + 92);
    WorldPoint(view, 14 + i, frame, nullptr);
    const float point[4] = {guest::LoadFloat(frame + 80), guest::LoadFloat(frame + 84),
                            guest::LoadFloat(frame + 88), guest::LoadFloat(frame + 92)};
    // An entry there, its origin the emitter's previous position (Emit),
    // standing for this pass's share of a tick. Entries are at least the
    // slots' share of the life apart (life / (capacity - 2) ticks, 0.07 for
    // 300 slots: every pass below ~450 fps): on a shorter pass the newest
    // stands for this pass too (it takes the light's place below), so the
    // slots never run out. Should they, the newest stands for the pass.
    const float least_share = capacity > 2 ? life / float(capacity - 2) : life;
    const bool merge = c->count != 0 &&
        entries[(c->newest + capacity - 1) % capacity].share < least_share;
    if (emits && merge && IsBehindCamera(overlays, frame + 80) == 0) {
      entries[(c->newest + capacity - 1) % capacity].share += s;
    } else if (emits && IsBehindCamera(overlays, frame + 80) == 0) {
      if (ParticlesCEmit(c, point) != 0) {
        schema::ParticlesCEntryData& e = entries[(c->newest + capacity - 1) % capacity];
        e.age = 0.0f;
        e.share = s;
        e.tick = c->tick_serial - 1;
      } else {
        if (!g_trail_full_logged) {
          g_trail_full_logged = true;
          ITC_LOG_WARN("race overlays: a red trail's {} slots are full (scale {:.3f}): "
                          "the newest entry stands for the passes after",
                          capacity, scale);
        }
        if (c->count != 0) {
          entries[(c->newest + capacity - 1) % capacity].share += s;
        }
      }
    }
    if (emits) {
      ParticlesCSetPosition(c, point, SpeedKmh(view));
    }

    // Every entry ages by the share; those past the table's life go, from
    // the oldest (the ring is in emit order).
    uint32_t index = c->oldest;
    for (uint32_t n = 0; n < c->count; n++) {
      entries[index].age += s;
      index = (index + 1) % capacity;
    }
    while (c->count != 0 && !(entries[c->oldest].age < life)) {
      entries[c->oldest].shown = 0;
      entries[c->oldest].life = 0;
      c->oldest = (c->oldest + 1) % capacity;
      c->count--;
    }

    if (c->count != 0) {
      // The alpha from the continuous age (ParticlesC::Update's: the table's
      // fading over its last ticks of life, times the speed's share, plus
      // the tick's rand() % 3, truncated), times the entry's share of a tick:
      // the draw adds the quads (source alpha, one), so the trail's whole
      // brightness is as at 30 fps.
      const uint32_t fade_ticks = table.fade_ticks();
      const float brightest = table.alpha();
      double speed = float(double(c->speed) * G::particles_c_speed_scale());
      speed = std::min(speed, 1.0);
      double rounding = 0.0;
      index = c->oldest;
      for (uint32_t n = 0; n < c->count; n++) {
        schema::ParticlesCEntryData& e = entries[index];
        const double left = double(life) - double(e.age);
        e.life = uint32_t(std::max(0.0, std::ceil(left)));
        double brightness = brightest;
        if (double(fade_ticks) > left) {
          brightness = double(brightest) * left / double(fade_ticks);
        }
        brightness = std::clamp(brightness, 0.0, double(std::max(brightest, 0.0f)));
        const double jitter = c->tick_jitter[e.tick % kTickJitterSlots];
        const double alpha = std::trunc(brightness * speed + jitter) * double(e.share);
        e.alpha = float(alpha);
        // The draw takes whole numbers: each entry's rounding error is
        // carried to the next, so the trail's sum stays the 30 fps one when
        // the shares make each entry's alpha a few units.
        const double carried = std::max(0.0, alpha) + rounding;
        const double whole = std::max(0.0, std::floor(carried + 0.5));
        rounding = carried - whole;
        e.alpha_int = uint32_t(whole);
        index = (index + 1) % capacity;
      }

      // The newest takes the light's place and each before it is put the
      // effect's speed x the table's size x the game's scale from the one
      // after it, as ParticlesC::Update does, here that link times the
      // newer entry's share (the time between the two emits).
      uint32_t after = (c->newest + capacity - 1) % capacity;
      entries[after].position_x = c->position_x;
      entries[after].position_y = c->position_y;
      entries[after].position_z = c->position_z;
      entries[after].position_w = c->position_w;
      const double link =
          double(c->speed) * G::particles_c_pull_scale() * double(table.size());
      for (uint32_t n = 1; n < c->count; n++) {
        const uint32_t before = (after + capacity - 1) % capacity;
        const schema::ParticlesCEntryData& a = entries[after];
        schema::ParticlesCEntryData& b = entries[before];
        const double dx = double(a.position_x) - b.position_x;
        const double dy = double(a.position_y) - b.position_y;
        const double dz = double(a.position_z) - b.position_z;
        const double distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (distance != 0.0 && std::isfinite(distance)) {
          const double ratio = link * double(a.share) / distance;
          b.position_x = float(a.position_x - dx * ratio);
          b.position_y = float(a.position_y - dy * ratio);
          b.position_z = float(a.position_z - dz * ratio);
          b.position_w = 1.0f;
        }
        after = before;
      }
    }

    if (logged) {
      const int t = render_only ? 1 : 0;
      float gap = 0.0f;
      if (c->count != 0) {
        const schema::ParticlesCEntryData& e = entries[(c->newest + capacity - 1) % capacity];
        gap = Distance3(point, e.position_x, e.position_y, e.position_z);
      }
      g_trail_log.passes[t]++;
      g_trail_log.gap_sum[t] += gap;
      g_trail_log.gap_most[t] = std::max(g_trail_log.gap_most[t], double(gap));
      g_trail_log.scale_sum[t] += scale;
      const auto now = std::chrono::steady_clock::now();
      if (now - g_trail_log.last >= std::chrono::seconds(1)) {
        g_trail_log.last = now;
        auto side = [](int k) {
          const TrailLog& l = g_trail_log;
          const double n = double(std::max<uint64_t>(l.passes[k], 1));
          return std::format("{} passes (unstepped {}) gap mean {:.4f} m most {:.4f} m scale "
                             "mean {:.3f}",
                             l.passes[k], l.unstepped[k], l.gap_sum[k] / n, l.gap_most[k],
                             l.scale_sum[k] / n);
        };
        const schema::ParticlesCEntryData& head =
            entries[(c->newest + capacity - 1) % capacity];
        ITC_LOG_INFO("red trail: live {}/{} (tick ring {} of {}, life {} fade {} alpha {:.1f} "
                     "size {:.3f}), speed {:.1f} km/h, newest alpha {} share {:.3f}; logic {}; "
                     "render-only {}",
                     c->count, capacity, std::popcount(c->tick_emits), c->tick_capacity,
                     table.life(), table.fade_ticks(), table.alpha(), table.size(), c->speed,
                     c->count != 0 ? head.alpha_int : 0, c->count != 0 ? head.share : 0.0f,
                     side(0), side(1));
        g_trail_log = {};
        g_trail_log.last = now;
      }
    }
  }
}


}  // namespace race_overlays

namespace race_overlays {

namespace {

constexpr uint32_t kSmokeEmitterBytes = 720;
constexpr uint32_t kSmokeFrameCopies = 0x10000;  // more emitters than this: the original runs

// Whether Smoke::SetFrame's memcpy of each of the smoke's emitters (+144,
// 64 bytes from `frame`) is the library's plain copy (CopyLikeMemcpy's
// cases: below the physical views, not sharing memory with the frame).
bool SmokeFrameCopiesPlain(uint32_t smoke, uint32_t frame) {
  const uint32_t count = schema::Smoke(smoke).capacity();
  if (count > kSmokeFrameCopies) {
    return false;
  }
  // First all the emitters' frames as one range, from the first's to the
  // last's end: below the physical views and sharing nothing with the frame
  // (MayShare false: the range in one view, so is each frame in it, and none
  // of them overlaps the frame), each emitter's check passes as well. Else
  // emitter by emitter, as before.
  if (count != 0) {
    const uint32_t first =
        schema::SmokePuff(schema::Smoke(smoke).puffs_address()).frame_address();
    const uint64_t end = uint64_t(first) + uint64_t(kSmokeEmitterBytes) * (count - 1) + 64;
    if (end <= 0xA0000000u && !c_runtime::MayShare(first, uint32_t(end - first), frame, 64)) {
      return true;
    }
  }
  for (uint32_t i = 0; i < count; i++) {
    const uint32_t to =
        schema::SmokePuff(schema::Smoke(smoke).puffs_address() + kSmokeEmitterBytes * i)
            .frame_address();
    if (to >= 0xA0000000u || c_runtime::MayShare(to, 64, frame, 64)) {
      return false;
    }
  }
  return true;
}

// Whether CarOverlays::EmitSmoke would decline for the wheel (its smoke's
// capacity 0 or -1, or its accumulator the capacity word).
bool EmitSmokeDeclines(uint32_t overlays, uint32_t wheel) {
  const schema::CarOverlays self(overlays);
  const uint32_t accumulator = self.smoke_rates_address() + wheel * 48;
  const uint32_t smoke = LoadWord(self, self.smokes_address() + (wheel << 2));
  const schema::Smoke s(smoke);
  const int32_t capacity = int32_t(s.capacity());
  return capacity == 0 || capacity == -1 ||
         (accumulator + 4 > s.capacity_address() && accumulator < s.texture_holder_address());
}

// The wheel's contact record's surface (the halfword +80, sign-extended).
int32_t WheelSurface(uint32_t view, uint32_t wheel) {
  return int16_t(WheelSurfaceBits(view, wheel));
}

// The rate draw UpdateSmoke makes three times: RandomRange(a x v, v), and
// `a` itself unless it's below that draw, where a second draw from a x v
// to v replaces it (the first draw is only compared). `a` is reloaded from
// the table after the draw, as the original does.
double SmokeDraw(uint32_t at, double v, bool value_first) {
  const double a = guest::LoadFloat(at);
  const double low = value_first ? double(float(v * a)) : double(float(a * v));
  const double drawn = RandomRange(low, v, nullptr);
  const double again = guest::LoadFloat(at);
  if (again < drawn) {
    return RandomRange(double(float(again * v)), v, nullptr);
  }
  return again;
}

// The size UpdateSmoke stores at the frame's +192: the translated code keeps
// it as a double across branches, so a signaling NaN from the table comes
// back quieted.
void StoreSmokeSize(uint32_t at, double size) {
  uint32_t word = std::bit_cast<uint32_t>(float(size));
  if (std::isnan(float(size))) {
    word |= 0x00400000;
  }
  guest::StoreU32(at, word);
}

// x clamped to `most` (NaNs as they are), times `scale`, and 0.0 (the
// game's) below 0.0.
double ClampedScaled(double x, double most, double scale, double zero) {
  const double a = std::fabs(x);
  const double scaled = float((a > most ? most : a) * scale);
  if (scaled < zero) {
    return zero;
  }
  return float((a > most ? most : a) * scale);
}

}  // namespace

bool SmokeSetFrame(uint32_t smoke, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_8212B1B0 Smoke::SetFrame");
  if (!SmokeFrameCopiesPlain(smoke, frame)) {
    return false;
  }
  // The emitters (in the heap) and the frame's 84 bytes each translated
  // once, apart in host memory: the frame doesn't change during the loop
  // (nothing written reaches it), and the capacity (+104, before the
  // emitters) neither, so each emitter gets the same bytes: the vector at
  // +64 to its +208, the 64-byte matrix to its +144 (Memcpy's plain copy,
  // as the check above found) and the word at +80 to its +224.
  const uint32_t count = schema::Smoke(smoke).capacity();
  if (count != 0) {
    const uint32_t first = schema::Smoke(smoke).puffs_address();
    const size_t bytes = size_t(kSmokeEmitterBytes) * count;
    uint8_t* puffs = HeapRange(first, uint32_t(bytes));
    const uint8_t* from = guest::PlainRange(frame, 84);
    const uintptr_t p = reinterpret_cast<uintptr_t>(puffs);
    const uintptr_t f = reinterpret_cast<uintptr_t>(from);
    if (puffs != nullptr && from != nullptr && (f + 84 <= p || p + bytes <= f)) [[likely]] {
      uint8_t source[84];
      std::memcpy(source, from, 84);
      for (uint32_t i = 0; i < count; i++) {
        uint8_t* e = puffs + size_t(kSmokeEmitterBytes) * i;
        std::memcpy(e + 208, source + 64, 16);
        std::memcpy(e + 144, source, 64);
        std::memcpy(e + 224, source + 80, 4);
      }
      return true;
    }
  }
  for (uint32_t i = 0; i < schema::Smoke(smoke).capacity(); i++) {
    const schema::SmokePuff emitter(schema::Smoke(smoke).puffs_address() + kSmokeEmitterBytes * i);
    for (uint32_t k = 0; k < 4; k++) {
      CopyFloat(frame + 64 + 4 * k, emitter.frame_position_address() + 4 * k);
    }
    c_runtime::Memcpy(emitter.frame_address(), frame, 64);
    CopyFloat(frame + 80, emitter.frame_value_address());
  }
  return true;
}

uint32_t WheelOnSurface8(uint32_t view, uint32_t wheel) {
  ITC_NATIVE_RUNNING("sub_82126A00 OverlayView::WheelOnSurface8");
  return WheelSurface(view, wheel) == 8 ? 1 : 0;
}

uint32_t WheelOnSurface1Or2(uint32_t view, uint32_t wheel) {
  ITC_NATIVE_RUNNING("sub_82126A38 OverlayView::WheelOnSurface1Or2");
  return uint32_t(WheelSurface(view, wheel) - 1) <= 1 ? 1 : 0;
}

bool UpdateSmoke(uint32_t overlays, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_82125B60 CarOverlays::UpdateSmoke");
  const schema::CarOverlays self(overlays);
  for (uint32_t wheel = 0; wheel < 4; wheel++) {
    const uint32_t smoke = LoadWord(self, self.smokes_address() + 4 * wheel);
    if (EmitSmokeDeclines(overlays, wheel) ||
        !SmokeFrameCopiesPlain(smoke, frame + 112)) {
      return false;
    }
  }
  const schema::CarOverlaysParams table = self.params();
  const uint32_t view = View(overlays, self.view_slot());
  const uint32_t one = guest::LoadU32(G::one_address());
  const double scale_off =
      va::DebugSwitchOff() != 0 ? double(table.debug_rate_scale())
                                : double(G::one());
  for (uint32_t at : {124u, 140u, 156u, 172u, 188u}) {
    guest::StoreU32(frame + at, one);
  }
  const uint32_t zero_word = guest::LoadU32(G::zero_address());
  const double zero = std::bit_cast<float>(zero_word);

  // The car's two axes: half the front contacts' difference (wheels 2 and
  // 3) at +80 and the rear's (0 and 1) at +96, w 1.0; then each plus a
  // contact (3 and 1), vaddfp with flush-to-zero on.
  const double half = G::half();
  auto axis = [&](uint32_t to, uint32_t a_wheel, uint32_t b_wheel) {
    const ContactPoint b = WheelContactPoint(view, b_wheel);
    const ContactPoint a = WheelContactPoint(view, a_wheel);
    float d[3];
    for (uint32_t k = 0; k < 3; k++) {
      d[k] = Difference(a.Float(k), b.Float(k));
    }
    guest::StoreU32(to + 12, one);
    for (uint32_t k = 0; k < 3; k++) {
      guest::StoreFloat(to + 4 * k, float(double(d[k]) * half));
    }
  };
  axis(frame + 80, 2, 3);
  axis(frame + 96, 0, 1);
  const uint32_t csr = Fpscr::getcsr();
  const uint32_t flushing = csr | uint32_t(Fpscr::FlushMask);
  AddVectorTo(frame + 80, WheelContactPoint(view, 3), csr, flushing);
  AddVectorTo(frame + 96, WheelContactPoint(view, 1), csr, flushing);
  if (va::DebugSwitchOff() != 0) {
    return true;
  }

  const int32_t mode = int32_t(self.view_mode());
  const uint32_t value = (mode == 1 || mode == 2) ? 0 : 1;
  for (uint32_t at : {176u, 180u, 184u}) {
    guest::StoreU32(frame + at, zero_word);
  }
  guest::StoreU32(frame + 188, one);
  guest::StoreU32(frame + 192, one);
  const double spin_scale = G::smoke_spin_scale();
  const double spin_most = G::smoke_spin_most();
  const double slip_scale = G::smoke_slip_scale();
  const double slip_most = G::smoke_slip_most();
  guest::StoreU32(frame + 220, one);
  for (uint32_t row = 0; row < 4; row++) {
    StoreIdentityRow(frame + 112 + 16 * row, row);
  }

  // The car overlays' host struct, for the wheels' counters (it stays put).
  schema::CarOverlaysData* const own = self.direct();
  for (uint32_t wheel = 0; wheel < 4; wheel++) {
    const WheelCounters counter = Counters(self, own, wheel);
    const double slip = ClampedScaled(
        WheelSlip(view, wheel, table.smoke_slip_threshold()), slip_most, slip_scale,
        zero);
    double rate = ClampedScaled(WheelSpin(view, wheel), spin_most, spin_scale, zero);
    if (!(slip < rate)) {
      rate = slip;
    }
    const uint32_t smoke = LoadWord(self, self.smokes_address() + 4 * wheel);
    const float axle = AxleValue3764(view, wheel);
    const ContactPoint contact = WheelContactPoint(view, wheel);
    for (uint32_t k = 0; k < 3; k++) {
      guest::StoreFloat(frame + 208 + 4 * k,
                        float(double(contact.Float(k)) +
                              double(guest::LoadFloat(G::contact_offset_address() + 4 * k))));
    }
    const uint64_t first = LoadU64(frame + 208);
    const uint64_t second = LoadU64(frame + 216);
    StoreU64(frame + 176, first);
    StoreU64(frame + 184, second);
    const double lift = WheelValue512(view, wheel);
    const double y = guest::LoadFloat(frame + 180);
    guest::StoreFloat(frame + 196, axle);
    guest::StoreFloat(frame + 180, float(lift + y));
    SmokeSetFrame(smoke, frame + 112);
    SmokeSetRegion(smoke, frame + 80, frame + 96, self.view_mode());

    double last = 0.0;
    if (WheelOnGround(view, wheel) != 0) {
      double size = zero;
      if (WheelSurfaceMarks(view, wheel) != 0) {
        const double base_rate = float(double(table.marks_rate_slip()) * slip);
        size = SmokeDraw(table.marks_size_address(), slip, false);
        if (slip != zero) {
          const double speed = SpeedKmh(view);
          const double emit = float(double(table.marks_rate()) + base_rate);
          EmitSmoke(overlays, emit, speed, frame + 112, wheel, value, &last);
        }
      } else if (WheelOnSurface8(view, wheel) != 0) {
        const double emit =
            float(double(float(double(table.surface8_rate()) * rate)) * scale_off);
        size = SmokeDraw(table.surface8_size_address(), rate, false);
        const double speed = SpeedKmh(view);
        EmitSmoke(overlays, emit, speed, frame + 112, wheel, value, &last);
        const int32_t count = int32_t(counter.smoke_counter());
        if (count < 25) {
          counter.set_smoke_counter(uint32_t(count + 1));
        }
      } else if (WheelOnSurface1Or2(view, wheel) != 0) {
        const double emit =
            float(double(float(double(table.surface12_rate()) * rate)) * scale_off);
        size = SmokeDraw(table.surface12_size_address(), rate, true);
        const double speed = SpeedKmh(view);
        EmitSmoke(overlays, emit, speed, frame + 112, wheel, value, &last);
      }
      StoreSmokeSize(frame + 192, size);
    }

    if (int32_t(counter.smoke_counter()) > 0 &&
        (WheelSurfaceMarks(view, wheel) != 0 || WheelOnGround(view, wheel) == 0)) {
      const double size = SmokeDraw(table.surface8_size_address(), rate, false);
      const double emit =
          float(double(float(double(table.counter_rate()) * rate)) * scale_off);
      const double speed = SpeedKmh(view);
      EmitSmoke(overlays, emit, speed, frame + 112, wheel, value, &last);
      const uint32_t count = counter.smoke_counter();
      StoreSmokeSize(frame + 192, size);
      // The count less EmitSmoke's r3 (0) and 1, 0 when that's negative.
      const uint32_t next = count - 1;
      counter.set_smoke_counter(int32_t(next) < 0 ? 0 : next);
    }
    SmokeSetVelocity(smoke, frame + 176);
  }
  return true;
}

}  // namespace race_overlays

namespace race_overlays {

bool ModelMatrix(uint32_t out, uint32_t view) {
  ITC_NATIVE_RUNNING("sub_821270E8 OverlayView::ModelMatrix");
  const uint32_t from = schema::OverlayView(view).model() + 4288 + 16;
  if (out >= 0xA0000000u || c_runtime::MayShare(out, 64, from, 64)) {
    return false;
  }
  const uint32_t one = guest::LoadU32(G::one_address());
  for (uint32_t row = 0; row < 4; row++) {
    guest::StoreU32(out + 16 * row + 12, one);
  }
  c_runtime::Memcpy(out, from, 64);
  return true;
}

}  // namespace race_overlays
