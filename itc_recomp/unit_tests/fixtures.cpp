// See fixtures.h.

#include "unit_tests/fixtures.h"

#include "unit_tests/environment.h"

#include "car_physics/car_physics.h"
#include "car_physics/float_ops.h"
#include "car_physics/host_body.h"
#include "car_physics/vehicle_host.h"
#include "guest.h"
#include "memory/handles.h"
#include "schema/vehicle.h"
#include "vehicle/vehicle.h"
#include "vehicle_accessors/vectors.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace unit_tests {

namespace cp = car_physics;
namespace vl = vector_library;

namespace {

constexpr uint32_t kAxleRecords = 0x8260181C;  // the axle table's records (CarData +176's index)
constexpr uint32_t kInputRecords = 0x826C5B30;  // 7 pointers to CarInput
constexpr uint32_t kGroups = 7;                 // Vehicle::SetUp's collision groups

uint32_t g_inputs = 0;  // the seven input records (one array)

void StoreF(uint32_t at, float value) {
  guest::StoreU32(at, std::bit_cast<uint32_t>(value));
}

// A tire's raw values on the stack (CarDataTireSource, 68 bytes), as
// Vehicle::SetupFromCar copies them there for CarData::FillAxle.
void WriteTireSource(uint32_t at, const TireSpec& t) {
  for (uint32_t i = 0; i < 68; i += 4) {
    guest::StoreU32(at + i, 0);
  }
  StoreF(at + 0, t.long_peak);
  StoreF(at + 4, t.long_slip);
  StoreF(at + 8, t.long_shape);
  StoreF(at + 16, t.lat_peak);
  StoreF(at + 20, t.lat_slip);
  StoreF(at + 24, t.lat_shape);
  StoreF(at + 32, t.radius);
  StoreF(at + 36, t.width);
  StoreF(at + 40, t.mass);
  StoreF(at + 44, t.wear_rate);
  StoreF(at + 48, t.wear_loss);
  StoreF(at + 52, t.base_grip);
  StoreF(at + 56, t.base_grip_mixed);
  StoreF(at + 60, t.rated_factor);
  StoreF(at + 64, t.rated_load);
}

// A smooth torque curve over 0 to max rpm (normalized: 1.0 at its peak,
// Vehicle::EngineTorque's x CarData +1420): rising to 1.0 at point 22
// (71%), falling to 75% of it at the top.
float DefaultTorque(uint32_t i) {
  const double x = double(i) / 31.0;
  const double peak = 22.0 / 31.0;
  if (i == 22) {
    return 1.0f;
  }
  const double v = x < peak ? 0.55 + 0.45 * std::sin(x / peak * M_PI / 2.0)
                            : 1.0 - 0.25 * (x - peak) / (1.0 - peak);
  return float(v);
}

// The car data record (vehicle +3376) from the spec: the raw values where
// Vehicle::SetupFromCar copies them, then its copies, the axles' positions,
// CarData::ConvertUnits and CarData::Derive (the game's own).
void BuildCarData(uint32_t d, const CarSpec& s) {
  const uint32_t f = Frame();
  cp::CarDataSetDefaults(d, f);
  schema::CarDataData* cd = cp::HCarData(d);
  cd->mass = s.mass;
  cd->wheelbase = s.wheelbase;
  cd->front_track = s.front_track;
  cd->rear_track = s.rear_track;
  cd->inertia_factors_x = s.inertia_roll;
  cd->inertia_factors_y = s.inertia_yaw;
  cd->inertia_factors_z = s.inertia_pitch;
  cd->inertia_factors_w = 0.0f;
  cd->length = s.length;
  cd->height = s.height;
  cd->width = s.width;
  cd->center_of_mass_offset_x = s.com_x;
  cd->center_of_mass_offset_y = s.com_y;
  cd->center_of_mass_offset_z = s.com_z;
  cd->center_of_mass_offset_w = 0.0f;
  cd->handbrake_ramp = s.handbrake_time;
  cd->reverse_ramp = s.reverse_time;
  cd->front_brake_factor = s.front_brake;
  cd->rear_brake_factor = s.rear_brake;
  cd->abs_front = s.abs_front;
  cd->abs_rear = s.abs_rear;
  cd->brake_heat_limit = s.brake_heat_limit;
  cd->brake_heat_start = s.brake_heat_start;
  cd->drive_type = s.drive_type;
  cd->axle_table_index = s.axle_table_index;
  cd->front_torque_share = s.front_torque_share;
  // The axle table's record (the image's), as SetupFromCar copies it.
  {
    const uint32_t record = guest::LoadU32(kAxleRecords + 4 * s.axle_table_index);
    const uint32_t at = d + 184;
    guest::StoreU32(at, guest::LoadU32(record + 4));
    guest::StoreU32(at + 4, guest::LoadU32(record + 8));
    for (uint32_t i = 0; i < 16; i++) {
      guest::StoreU32(at + 8 + 4 * i, guest::LoadU32(record + 12 + 4 * i));
    }
    guest::StoreU32(at + 72, guest::LoadU32(record + 76));
    guest::StoreU32(at + 76, guest::LoadU32(record + 80));
  }
  cd->unknown_312 = s.brake_split;
  cd->steering_316 = s.steering_316;
  if (s.steering_320 != 0.0f) {
    cd->steering_320 = s.steering_320;
  }
  cd->max_steering_angle = s.max_steering_angle;
  cd->steering_328 = s.steering_328;
  // The axles from the tires (FillAxle), their cambers and roll centers.
  WriteTireSource(f + 128, s.front_tire);
  cp::CarDataFillAxle(d, f + 128, 1);
  WriteTireSource(f + 208, s.rear_tire);
  cp::CarDataFillAxle(d, f + 208, 0);
  schema::CarDataAxleData* front = cp::HCarDataFrontAxleOf(cd);
  schema::CarDataAxleData* rear = cp::HCarDataRearAxleOf(cd);
  front->angles_x = s.camber_front;
  rear->angles_x = s.camber_rear;
  for (schema::CarDataAxleData* axle : {front, rear}) {
    axle->unknown_256 = s.roll_center;
    axle->suspension_6 = s.travel_limit;
    axle->suspension_7 = s.droop;
    axle->unknown_148 = s.grip_factor;
    axle->unknown_48 = s.camber_gain;
    axle->unknown_260 = s.lsd_on;
    axle->unknown_264 = s.lsd_off;
    axle->unknown_268 = s.lsd_preload;
  }
  // The gearbox.
  const uint32_t forward = uint32_t(s.gear_ratios.size()) - 1;
  cd->gear_count = s.gearbox == Gearbox::kCvt ? 1 : forward;
  for (uint32_t i = 0; i < 9; i++) {
    const float ratio = i < s.gear_ratios.size() ? std::fabs(s.gear_ratios[i]) : 0.0f;
    cp::HAt(cd->gear_ratios_0, 4 * i) = ratio;
    cp::HAt(cd->gear_table_2_0, 4 * i) = 1.0f;
    cp::HAt(cd->gear_table_3_0, 4 * i) = 1.0f;
    cp::HAt(cd->shift_times_0, 4 * i) = s.shift_time;
  }
  cd->final_drive = s.final_drive;
  cd->unknown_1540 = s.drivetrain_inertia;
  cd->unknown_1544 = s.gear_efficiency;
  // The engine.
  cd->idle_rpm = s.idle_rpm;
  cd->max_rpm = s.max_rpm;
  cd->rev_limit = s.rev_limit;
  cd->torque = s.torque;
  cd->displacement = s.displacement;
  for (uint32_t i = 0; i < 32; i++) {
    cp::HAt(cd->torque_curve_0, 4 * i) =
        i < s.torque_curve.size() ? s.torque_curve[i] : DefaultTorque(i);
  }
  cd->engine_braking = s.engine_braking;
  cd->engine_braking_2 = s.engine_braking_2;
  cd->inertia_2 = s.engine_inertia_2;
  cd->turbo = s.turbo ? 1 : 0;
  cd->blow_off = s.blow_off ? 1 : 0;
  cd->boost_1612 = s.boost_1612;
  cd->boost_1616 = s.boost_1616;
  cd->boost_1620 = s.boost_1620;
  cd->unknown_1624 = s.boost_1624;
  cd->unknown_1608 = s.turbo_1608;
  // The suspension.
  cd->front_spring = s.front_spring;
  cd->front_damping = s.front_damping;
  cd->front_damping_2 = s.front_damping_2;
  cd->front_anti_roll = s.front_anti_roll;
  cd->front_height = s.front_height;
  cd->rear_spring = s.rear_spring;
  cd->rear_damping = s.rear_damping;
  cd->rear_damping_2 = s.rear_damping_2;
  cd->rear_anti_roll = s.rear_anti_roll;
  cd->rear_height = s.rear_height;
  // The collision box, the aero, the load transfer, the mass shares.
  cd->box_1760_x = s.box_half_x;
  cd->box_1760_y = s.box_half_y;
  cd->box_1760_z = s.box_half_z;
  cd->box_1776_y = s.box_offset_y;
  cd->aero_front = s.aero_front;
  cd->aero_side = s.aero_side;
  cd->unknown_1704 = s.drag;
  cd->unknown_1712 = s.downforce_front;
  cd->unknown_1716 = s.downforce_rear;
  cd->load_transfer_0 = s.load_transfer[0];
  cd->load_transfer_1 = s.load_transfer[1];
  cd->load_transfer_2 = s.load_transfer[2];
  cd->unknown_1832 = s.torque_split_1832;
  cd->front_mass_share = s.front_mass_share;
  cd->rear_mass_share = s.rear_mass_share;
  // SetupFromCar's copies.
  cd->unknown_1808 = cd->unknown_1704;
  cd->unknown_1812 = cd->unknown_1712;
  cd->unknown_1816 = cd->unknown_1716;
  cd->front_brake = cd->front_brake_factor;
  cd->rear_brake = cd->rear_brake_factor;
  cd->unknown_272 = cd->unknown_148;
  for (uint32_t i = 0; i < 9; i++) {
    cp::HAt(cd->gear_ratios_copy_0, 4 * i) = cp::HAt(cd->gear_ratios_0, 4 * i);
  }
  cd->torque_copy = cd->torque;
  cd->final_drive_copy = cd->final_drive;
  // The axles' positions (SetupFromCar's: half the wheelbase ahead and
  // behind, the mount heights, half the track to each side, w 0.0).
  front->position_x = s.wheelbase * 0.5f;
  front->position_y = s.front_height;
  front->position_z = -s.front_track * 0.5f;
  front->position_w = 0.0f;
  rear->position_x = -s.wheelbase * 0.5f;
  rear->position_y = s.rear_height;
  rear->position_z = -s.rear_track * 0.5f;
  rear->position_w = 0.0f;
  cp::CarDataConvertUnits(d);
  cp::CarDataDerive(d, f);
}

bool HasPhysics(uint32_t vehicle) {
  return cp::HVehicle(vehicle)->body != 0;
}

void DestroyPhysics(uint32_t vehicle) {
  if (!HasPhysics(vehicle)) {
    return;
  }
  uint32_t r3 = 0;
  if (!cp::VehicleDestroyPhysics(vehicle, &r3)) {
    Reached("Vehicle::DestroyPhysics' refusal (its lifted original)");
  }
}

uint32_t VehicleAt(uint32_t slot) {
  return schema::VehicleGlobals::vehicles() + vehicle::kVehicleBytes * slot;
}

void InputRecords() {
  if (g_inputs != 0) {
    return;
  }
  g_inputs = schema::CarInput::NewArray(7).address;
  for (uint32_t i = 0; i < 7; i++) {
    guest::StoreU32(kInputRecords + 4 * i, g_inputs + schema::CarInput::kSize * i);
  }
}

vl::Vector V(float x, float y, float z, float w = 0.0f) {
  return {x, y, z, w};
}

}  // namespace

schema::VehicleWheelData* Car::wheel(uint32_t w) const {
  return cp::HWheelOf(h, w);
}
schema::VehicleAxleData* Car::front_axle() const {
  return cp::HFrontAxleOf(h);
}
schema::VehicleAxleData* Car::rear_axle() const {
  return cp::HRearAxleOf(h);
}

Car MakeCar(const CarSpec& spec, uint32_t slot) {
  InputRecords();
  Car car;
  car.slot = slot;
  car.vehicle = VehicleAt(slot);
  DestroyPhysics(car.vehicle);
  car.h = cp::HVehicle(car.vehicle);
  const schema::Vehicle veh(car.vehicle);
  car.data = veh.car_data_block_address();
  BuildCarData(car.data, spec);
  car.cd = cp::HCarData(car.data);
  // Vehicle::SetUp's physics part: SetUpPhysics (the automatic byte as the
  // spec's gearbox; SetUp passes 1 and sets the car's own after).
  double f1 = 0.0;
  uint32_t r3 = 0;
  if (!cp::VehicleSetUpPhysics(car.vehicle, car.data, 1, kGroups, Frame(), &f1, &r3)) {
    Reached("Vehicle::SetUpPhysics' refusal (its lifted original)");
  }
  car.body = car.h->body;
  car.rb = schema::RigidBody(car.body).direct();
  // The rest of Vehicle::SetUp that the step reads (no surface records:
  // +2664 clear, the surface getters' defaults; no LinkTrackPositions: the
  // wheels' track positions stay 0, the flat ground's).
  veh.set_surfaces_on(0);
  cp::VehicleSetValue2388(car.h, 0.0, 0);
  veh.set_abs(spec.abs ? 1 : 0);
  veh.set_unknown_2512(0);
  veh.set_unknown_2524(0);
  veh.set_flags(veh.flags() | 2);
  veh.set_automatic(spec.gearbox == Gearbox::kAutomatic ? 1 : 0);
  veh.set_unknown_2380(1);
  veh.set_forced_rest(0);
  car.h->nitrous_factor = spec.nitrous_factor;
  car.h->nitrous_value = spec.nitrous;
  car.h->nitrous_on = 0;
  // The input record.
  car.input = guest::LoadU32(kInputRecords + 4 * slot);
  car.in = schema::CarInput(car.input).data();
  *car.in = schema::CarInputData{};
  // At rest above the origin, the wheels just touching the ground.
  const schema::CarDataAxleData* front = cp::HCarDataFrontAxleOf(car.cd);
  const float lowest = std::min(front->point_y, cp::HCarDataRearAxleOf(car.cd)->point_y);
  Place(car, 0.0f, car.cd->center_of_mass_ground_y - lowest, 0.0f, 0.0f);
  return car;
}

void DestroyAllCars() {
  for (uint32_t slot = 0; slot < 7; slot++) {
    DestroyPhysics(VehicleAt(slot));
  }
}

void Settle(Car& car, double seconds) {
  const int steps = int(std::lround(seconds * 60.0));
  for (int i = 0; i < steps; i++) {
    FixedStep(car);
  }
}

// --- Setters ---

void Place(Car& car, float x, float y, float z, float heading) {
  const uint32_t f = Frame();
  const vl::Vector q = V(0.0f, std::sin(heading * 0.5f), 0.0f, std::cos(heading * 0.5f));
  cp::RigidBodySetOrientation(car.body, q, f);
  cp::RigidBodySetCenterOfMassPosition(car.body, V(x, y, z, 1.0f), f);
  SetVelocity(car, 0.0f, 0.0f, 0.0f);
  SetAngularVelocity(car, 0.0f, 0.0f, 0.0f);
  // The vehicle's copies of the body (its rows, wheels' points) and the
  // ground under the wheels, as Vehicle::RefreshFromBody makes them.
  cp::VehicleRefreshFromBody(car.h, f);
}

void SetVelocity(Car& car, float vx, float vy, float vz) {
  cp::RigidBodySetVelocity(car.body, V(vx, vy, vz), Frame());
}

void SetAngularVelocity(Car& car, float wx, float wy, float wz) {
  cp::RigidBodySetAngularVelocity(car.body, V(wx, wy, wz), Frame());
}

void SetForwardSpeed(Car& car, float speed) {
  const vl::Mat4& m = cp::BodyMatrix(car.rb, cp::kBodyMatrix);
  SetVelocity(car, m.r[0].x * speed, m.r[0].y * speed, m.r[0].z * speed);
  cp::VehicleRefreshFromBody(car.h, Frame());
}

void MatchWheelSpins(Car& car) {
  const vl::Mat4& m = cp::BodyMatrix(car.rb, cp::kBodyMatrix);
  const vl::Vector& v = cp::BodyVector(car.rb, cp::kBodyVelocity);
  const float forward = m.r[0].x * v.x + m.r[0].y * v.y + m.r[0].z * v.z;
  for (uint32_t w = 0; w < 4; w++) {
    const schema::CarDataAxleData* axle =
        w < 2 ? cp::HCarDataFrontAxleOf(car.cd) : cp::HCarDataRearAxleOf(car.cd);
    car.wheel(w)->spin = forward / axle->radius;
  }
}

void SetRpm(Car& car, float rpm) {
  // As Vehicle::UpdateDrivetrain leaves them: +2228 the rpm over the
  // maximum, +2220 and +2224 the rpm, +2212 the rad/s (x 0.10471976).
  const float max_rpm = car.cd->max_rpm;
  car.h->rpm = rpm / max_rpm;
  car.h->unknown_2220 = rpm;
  car.h->unknown_2224 = rpm;
  car.h->unknown_2212 = rpm * 0.10471976f;
  car.h->engine_spin = rpm * 0.10471976f;
  car.h->engine_spin_previous = car.h->engine_spin;
}

void SetGear(Car& car, int32_t gear) {
  car.h->gear = gear;
  car.h->gear_previous = gear;
  car.h->clutch = 1.0f;
  car.h->shift_timer = 0.0f;
  cp::VehicleSetGearValues(car.h);
}

// --- Input ---

void SetInput(Car& car, const InputSpec& input) {
  schema::CarInputData& in = *car.in;
  auto half = [](float v) {
    return uint16_t(int16_t(std::lround(std::clamp(v, -1.0f, 1.0f) * 32767.0f)));
  };
  in.kind = uint8_t(input.kind);
  in.steering = half(input.steering);
  in.throttle = half(input.throttle);
  in.brake = half(input.brake);
  in.handbrake = half(input.handbrake);
  in.flags = input.flags;
  in.steering_rate = input.steering_rate;
  in.throttle_rate = input.throttle_rate;
  in.brake_rate = input.brake_rate;
}

// --- Steps ---

double FixedDt() {
  return double(schema::VehicleGlobals::step_seconds());
}

double FixedSubstepDt() {
  return double(float(FixedDt() / 10.0));
}

namespace {

// A guest call the physics makes where a native callee refuses (the lifted
// originals): none in the unit tests.
void NoGuestCall(uint32_t address, uint32_t, const vehicle::GuestRegisters&) {
  char what[96];
  std::snprintf(what, sizeof(what), "lifted %08X (a refusal's original, from the step)", address);
  Reached(what);
}

}  // namespace

void FixedStep(Car& car) {
  const uint32_t f = Frame();
  auto steer = [&](double, double, double, uint32_t, uint32_t) {
    Reached("lifted 820B5FD8 (Vehicle::SteerTowards' original: tan's error path)");
  };
  vehicle::VehicleApplyInput(car.vehicle, car.input, f - 176, steer);
  car.in->flags &= 0xFFFFFFFCu & ~0x10000u;
  cp::VehiclePhysicsStep(car.h, FixedDt(), f - 112, [](uint32_t address) {
    NoGuestCall(address, 0, {});
  });
  vehicle::VehicleUpdateTrackPositions(car.vehicle, f - 112);
}

void DeltaSimStep(Car& car, double dt) {
  vehicle::VehicleSimStep(car.vehicle, car.slot, dt, Frame(), NoGuestCall);
}

void PhysicsStep(Car& car, double dt) {
  const float substep_dt = car.h->substep_dt;
  car.h->substep_dt = float(dt / double(car.h->substep_count));
  cp::VehiclePhysicsStep(car.h, dt, Frame() - 112, [](uint32_t address) {
    NoGuestCall(address, 0, {});
  });
  car.h->substep_dt = substep_dt;
}

// --- Snapshots ---

namespace {

constexpr uint32_t kObjectBytes = 320;

std::vector<uint8_t> Bytes(const void* p, size_t n) {
  const auto* b = static_cast<const uint8_t*>(p);
  return std::vector<uint8_t>(b, b + n);
}

}  // namespace

Snapshot Take(const Car& car) {
  Snapshot s;
  s.vehicle = Bytes(car.h, sizeof(schema::VehicleData));
  s.body = Bytes(car.rb, sizeof(schema::RigidBodyData));
  s.object.resize(kObjectBytes);
  const uint32_t object = car.h->collision_object;
  for (uint32_t i = 0; i < kObjectBytes; i += 4) {
    const uint32_t w = vl::LoadWord(object + i);
    std::memcpy(s.object.data() + i, &w, 4);
  }
  s.input = Bytes(car.in, sizeof(schema::CarInputData));
  const auto& states = cp::DeltaStepStates();
  if (auto it = states.find(car.h); it != states.end()) {
    s.delta = it->second;
  }
  return s;
}

void Restore(Car& car, const Snapshot& s) {
  std::memcpy(car.h, s.vehicle.data(), s.vehicle.size());
  std::memcpy(car.rb, s.body.data(), s.body.size());
  const uint32_t object = car.h->collision_object;
  for (uint32_t i = 0; i < kObjectBytes; i += 4) {
    uint32_t w;
    std::memcpy(&w, s.object.data() + i, 4);
    vl::StoreWord(object + i, w);
  }
  std::memcpy(car.in, s.input.data(), s.input.size());
  if (s.delta) {
    cp::DeltaStepStateOf(car.h) = *s.delta;
  } else {
    cp::EraseDeltaStepState(car.h);
  }
}

}  // namespace unit_tests
