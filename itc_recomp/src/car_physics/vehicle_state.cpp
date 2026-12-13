// The vehicle's state from its rigid body, its copies and its set-up
// (docs/functions/car-physics.md): see car_physics.h. Wheel w's 368-byte
// record is at vehicle + 416 + 368 w.

#include "memory/host_copy.h"
#include "car_physics/car_physics.h"
#include "car_physics/vehicle_host.h"

#include "car_physics/float_ops.h"
#include "car_physics/host_body.h"
#include "car_physics/vehicle_rdata.h"

#include "base/log.h"
#include "c_runtime/math.h"
#include "interpolation/blend_state.h"
#include "matrix_math/matrix_math.h"
#include "schema/car_physics.h"
#include "vehicle_accessors/vectors.h"
#include "vehicle_accessors/vehicle_accessors.h"

#include <bit>
#include <cstdlib>
#include <cstring>

namespace car_physics {

void NotInVehicle(uint32_t address, const char* type) {
  ITC_LOG_ERROR("car physics: a {} at {:08X} isn't inside one of the vehicles", type, address);
  std::abort();
}

using namespace ops;
namespace vl = vector_library;
namespace mm = matrix_math;
namespace va = vehicle_accessors;

namespace {

constexpr uint32_t kWheelBytes = 368;

uint32_t Wheel(uint32_t vehicle, uint32_t w) {
  return vehicle + 416 + kWheelBytes * w;
}

uint32_t CarData(uint32_t vehicle) {
  return schema::Vehicle(vehicle).car_data().address;
}

}  // namespace

double VehicleSyncFromBody(uint32_t vehicle, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B13C8 Vehicle::SyncFromBody");
  const uint32_t v = vehicle, f = frame;
  // The body's vectors and matrices read through its host struct when it
  // has one (the same words).
  schema::VehicleData* h = HVehicle(v);
  const BodyWords words(h->body);
  // A body vector's four words (as Vec4::Copy gives them) into one of the
  // vehicle's host vectors.
  auto copy_out = [&words](float& to_x, uint32_t at) {
    if (!words.host) {
      vl::RunningVec4Copy();
    }
    uint32_t w[4];
    for (uint32_t i = 0; i < 4; i++) {
      w[i] = words.Load(at + 4 * i);
    }
    std::memcpy(&to_x, w, 16);
  };
  // The original's frame temporaries (+80 to +287) are host vectors here;
  // only MultiplyTranslation's own frame (below this one) stays, its matrix
  // noted by interpolation at its address.
  // The body matrix's rows 0-2 (w 0.0) into +0, +16 and +32.
  for (uint32_t row = 0; row < 3; row++) {
    const uint32_t m = kBodyMatrix + 16 * row;
    const vl::Vector t = {std::bit_cast<float>(words.Load(m + 0)),
                          std::bit_cast<float>(words.Load(m + 4)),
                          std::bit_cast<float>(words.Load(m + 8)),
                          std::bit_cast<float>(kZeroBits)};
    SetHVec(HAt(h->body_row0_x, 16 * row), t);
  }
  SetHBits(h->speed, schema::RigidBody(words.body).speed_bits());
  copy_out(h->angular_velocity_x, kBodyAngularVelocity);
  if (words.host) {
    // Matrix::CopyRows: the four rows' words.
    for (uint32_t row = 0; row < 64; row += 16) {
      copy_out(HAt(h->body_matrix_m00, row), kBodyMatrix + row);
    }
  } else {
    MatrixCopyRows(schema::Vehicle(v).body_matrix_address(), va::RigidBodyMatrix(words.body));
  }
  // (The original's 0.0 words at the mount points' w, +172 on, and their
  // transforms', +236 on, are overwritten by the copies below before
  // they're read.)
  // sin(+88), computed and dropped (no state of its own).
  (void)c_runtime::Sin(double(h->roll));
  // The body matrix (+208), read for the transforms: the stores between
  // them go to the wheels.
  auto body_matrix = [h]() { return HMat(h->body_matrix_m00); };
  // The car data's wheel set-up records (+880, 96 bytes each: lone f32
  // fields).
  schema::CarDataData* cd = HCarData(h->car_data);
  // The wheels' mount points from the car data's wheel set-up records, the
  // travel (wheel +0) added to y; their +16 into wheel +24 and the z. Then
  // through +208 into wheel +80.
  vl::Vector mounts[4];
  vl::Vector placed[4];
  for (uint32_t i = 0; i < 4; i++) {
    vl::Vector& t = mounts[i];
    t = HVec(HFloat(cd, 880 + 16 + 96 * i));
    schema::VehicleWheelData* hw = HWheelOf(h, i);
    t.y = float(Fadds(double(hw->travel), double(t.y)));
    SetHBits(hw->lateral_offset, HBits(HFloat(cd, 912 + 96 * i)));
    t.z = HFloat(cd, 912 + 96 * i);
  }
  {
    const vl::Mat4 m = body_matrix();
    for (uint32_t i = 0; i < 4; i++) {
      vl::MatrixTransformPoint(placed[i], m, mounts[i]);
    }
  }
  for (uint32_t i = 0; i < 4; i++) {
    SetHVec(HWheelOf(h, i)->position_x, placed[i]);
  }
  // Again without the travel, into wheel +64.
  for (uint32_t i = 0; i < 4; i++) {
    vl::Vector& t = mounts[i];
    t = HVec(HFloat(cd, 880 + 16 + 96 * i));
    SetHBits(HWheelOf(h, i)->lateral_offset, HBits(HFloat(cd, 912 + 96 * i)));
    t.z = HFloat(cd, 912 + 96 * i);
  }
  {
    const vl::Mat4 m = body_matrix();
    for (uint32_t i = 0; i < 4; i++) {
      vl::MatrixTransformPoint(placed[i], m, mounts[i]);
    }
  }
  for (uint32_t i = 0; i < 4; i++) {
    SetHVec(HWheelOf(h, i)->mount_point_x, placed[i]);
  }
  // +3312 = +3248 about the body's position: translated by -p, +3248, by p.
  // The position's 16 bytes (two ld/std pairs: the words' bits), and each
  // negated (an lfs, fneg and stfs in one block: the translated code's float
  // bits with the sign flipped, a signaling NaN kept).
  uint32_t position_words[4];
  uint32_t negated_words[4];
  for (uint32_t i = 0; i < 4; i++) {
    position_words[i] = words.Load(kBodyOrigin + 4 * i);
    negated_words[i] = position_words[i] ^ 0x80000000u;
  }
  vl::Vector position, negated;
  std::memcpy(&position, position_words, 16);
  std::memcpy(&negated, negated_words, 16);
  MatrixMultiplyTranslation(schema::Vehicle(v).matrix_3312_address(), schema::Vehicle(v).body_matrix_address(), negated, f - 192);
  mm::Multiply(schema::Vehicle(v).matrix_3312_address(), schema::Vehicle(v).matrix_3312_address(), schema::Vehicle(v).matrix_3248_address());
  interpolation::BlendState_OnMultiply(schema::Vehicle(v).matrix_3312_address(), schema::Vehicle(v).matrix_3312_address(), schema::Vehicle(v).matrix_3248_address(), 0x820B16EC);
  MatrixMultiplyTranslation(schema::Vehicle(v).matrix_3312_address(), schema::Vehicle(v).matrix_3312_address(), position, f - 192);
  schema::RigidBody(words.body).set_vehicle_matrix(schema::Vehicle(v).matrix_3312_address());
  // The axle records: the mounts' midpoints (+1888, +2016) and the tracks
  // (+1992, +2120).
  const double half = rdata::Float(0x82001BE4);
  vl::Vector sum, midpoint;
  HFrontAxleOf(h)->track = float(Fsubs(double(HWheelOf(h, 0)->lateral_offset), double(HWheelOf(h, 1)->lateral_offset)));
  vl::Vec3Sum(sum, HVec(HWheelOf(h, 0)->mount_point_x), HVec(HWheelOf(h, 1)->mount_point_x));
  vl::Vec4Scaled(midpoint, sum, half);
  SetHVec(HFrontAxleOf(h)->mounts_midpoint_x, midpoint);
  HRearAxleOf(h)->track = float(Fsubs(double(HWheelOf(h, 2)->lateral_offset), double(HWheelOf(h, 3)->lateral_offset)));
  vl::Vec3Sum(sum, HVec(HWheelOf(h, 2)->mount_point_x), HVec(HWheelOf(h, 3)->mount_point_x));
  vl::Vec4Scaled(midpoint, sum, half);
  SetHVec(HRearAxleOf(h)->mounts_midpoint_x, midpoint);
  return half;
}

void WheelCopy(uint32_t out, uint32_t wheel) {
  ITC_NATIVE_RUNNING("sub_820B0A50 Wheel::Copy");
  for (uint32_t at = 0; at < 16; at += 4) {
    CopyWord(wheel + at, out + at);
  }
  // Not HWheel: a replay snapshot's records are copied too.
  schema::VehicleWheel(out).set_unknown_16(uint8_t(schema::VehicleWheel(wheel).unknown_16()));
  schema::VehicleWheel(out).set_on_ground(uint8_t(schema::VehicleWheel(wheel).on_ground()));
  CopyWord(schema::VehicleWheel(wheel).track_position_address(), schema::VehicleWheel(out).track_position_address());
  for (uint32_t at = 24; at < 40; at += 4) {
    CopyWord(wheel + at, out + at);
  }
  // +48 (the quaternion) by two ld/std pairs: each eight bytes read, then
  // written.
  for (uint32_t at = 48; at < 64; at += 8) {
    const uint32_t hi = vector_library::LoadWord(wheel + at), lo = vector_library::LoadWord(wheel + at + 4);
    vector_library::StoreWord(out + at, hi);
    vector_library::StoreWord(out + at + 4, lo);
  }
  vl::Vec4Copy(schema::VehicleWheel(out).mount_point_address(), schema::VehicleWheel(wheel).mount_point_address());
  vl::Vec4Copy(schema::VehicleWheel(out).position_address(), schema::VehicleWheel(wheel).position_address());
  CopyWord(schema::VehicleWheel(wheel).ground_distance_address(), schema::VehicleWheel(out).ground_distance_address());
  for (uint32_t at = 112; at < 176; at += 16) {
    vl::Vec4Copy(out + at, wheel + at);
  }
  for (uint32_t at = 176; at < 240; at += 4) {
    CopyWord(wheel + at, out + at);
  }
  for (uint32_t at = 240; at < 244; at++) {
    guest::StoreU8(out + at, guest::LoadU8(wheel + at));
  }
  for (uint32_t at = 244; at < 336; at += 4) {
    CopyWord(wheel + at, out + at);
  }
  vl::Vec4Copy(schema::VehicleWheel(out).contact_velocity_address(), schema::VehicleWheel(wheel).contact_velocity_address());
  CopyWord(schema::VehicleWheel(wheel).reaction_torque_address(), schema::VehicleWheel(out).reaction_torque_address());
  CopyWord(schema::VehicleWheel(wheel).slip_speed_address(), schema::VehicleWheel(out).slip_speed_address());
}

void WheelRecord2Copy(uint32_t out, uint32_t record) {
  ITC_NATIVE_RUNNING("sub_820B0CC0 WheelRecord2::Copy");
  for (uint32_t at = 0; at < 96; at += 16) {
    vl::Vec4Copy(out + at, record + at);
  }
  for (uint32_t at = 96; at < 120; at += 4) {
    CopyWord(record + at, out + at);
  }
}

void VehicleReset(uint32_t vehicle, uint32_t frame, double* f1) {
  ITC_NATIVE_RUNNING("sub_820B0EE8 Vehicle::Reset");
  const uint32_t v = vehicle, f = frame;
  constexpr uint32_t kAxis = 0x82638270;
  auto zero = [&](uint32_t at) { StoreBits(at, kZeroBits); };
  auto one = [&](uint32_t at) { StoreBits(at, kOneBits); };
  auto word = [&](uint32_t at, uint32_t value) { vector_library::StoreWord(at, value); };
  auto byte = [&](uint32_t at, uint8_t value) { guest::StoreU8(at, value); };
  auto clear = [&](uint32_t at, uint32_t bytes) {
    // memset (sub_825A71D0), as its adapter does it (a host object's bytes
    // through its handle).
    if (memory::FillWithHandles(at, 0, bytes)) return;
    guest::ForEachHostPart(at, bytes,
                           [](uint8_t* host, uint32_t, uint32_t n) { std::memset(host, 0, n); });
  };
  vl::Vec4Copy(schema::Vehicle(v).body_row0_address(), kZeroVector);
  vl::Vec4Copy(schema::Vehicle(v).body_row1_address(), kZeroVector);
  vl::Vec4Copy(schema::Vehicle(v).body_row2_address(), kZeroVector);
  zero(schema::Vehicle(v).speed_address());
  zero(schema::Vehicle(v).unknown_52_address());
  vl::Vec4Copy(schema::Vehicle(v).angular_velocity_address(), kZeroVector);
  for (uint32_t at = 80; at < 96; at += 4) {
    zero(v + at);
  }
  // +96 = (0, 1, 0) (up), its w kept.
  const uint32_t up_w = vector_library::LoadWord(schema::Vehicle(v).ground_up_address() + 12);
  zero(schema::Vehicle(v).ground_up_address());
  one(schema::Vehicle(v).ground_up_address() + 4);
  zero(schema::Vehicle(v).ground_up_address() + 8);
  word(schema::Vehicle(v).ground_up_address() + 12, up_w);
  vl::Vec4Copy(schema::Vehicle(v).ground_forward_address(), kZeroVector);
  vl::Vec4Copy(schema::Vehicle(v).ground_side_address(), kZeroVector);
  mm::SetIdentity(schema::Vehicle(v).ground_matrix_address());
  mm::SetIdentity(schema::Vehicle(v).body_matrix_address());
  zero(schema::Vehicle(v).steering_input_address());
  zero(schema::Vehicle(v).throttle_address());
  zero(schema::Vehicle(v).brake_address());
  zero(schema::Vehicle(v).handbrake_address());
  zero(schema::Vehicle(v).unknown_300_address());
  word(schema::Vehicle(v).car_data_address(), 0);
  zero(schema::Vehicle(v).steering_address());
  byte(schema::Vehicle(v).speed_sensitive_steering_address(), 0);
  zero(schema::Vehicle(v).front_left_angle_address());
  word(schema::Vehicle(v).wheels_on_ground_address(), 0);
  for (uint32_t at : {312u, 316u, 320u, 288u, 324u, 328u, 332u}) {
    zero(v + at);
  }
  for (uint32_t at = 352; at < 416; at += 16) {
    vl::Vec4Copy(v + at, kZeroVector);
  }
  clear(schema::Vehicle(v).wheels_address(), 1472);
  clear(schema::Vehicle(v).front_axle_address(), 128);
  clear(schema::Vehicle(v).rear_axle_address(), 128);
  double angle_f1 = 0.0;
  for (uint32_t w = 0; w < 4; w++) {
    word(v + (2144 + 4 * w), 0);
    word(v + (2160 + 4 * w), 0);
    word(v + (2176 + 4 * w), 0);
    angle_f1 = mm::QuaternionFromAxisAngle(schema::VehicleWheel(Wheel(v, w)).quaternion_address(), kAxis, kOneValue,
                                           f - 32);
  }
  for (uint32_t at = 2176; at < 2192; at += 4) {
    word(v + at, 0);
  }
  zero(schema::Vehicle(v).driven_axle_spin_address());
  zero(schema::Vehicle(v).engine_spin_address());
  zero(schema::Vehicle(v).engine_spin_previous_address());
  clear(schema::Vehicle(v).unknown_2204_address(), 144);
  for (uint32_t at : {2348u, 2396u, 2404u, 2408u, 2412u}) {
    one(v + at);
  }
  StoreBits(schema::Vehicle(v).dt_address(), rdata::Bits(0x820029E8));
  one(schema::Vehicle(v).nitrous_factor_address());
  byte(schema::Vehicle(v).unknown_2280_address(), 0);
  zero(schema::Vehicle(v).nitrous_value_address());
  byte(schema::Vehicle(v).automatic_address(), 1);
  one(schema::Vehicle(v).oil_factor_address());
  word(schema::Vehicle(v).substep_count_address(), 10);
  StoreBits(schema::Vehicle(v).unknown_2360_address(), rdata::Bits(0x82002978));
  word(schema::Vehicle(v).flags_address(), 2);
  one(schema::Vehicle(v).brake_efficiency_address());
  word(schema::Vehicle(v).drive_type_address(), 0);
  StoreBits(schema::Vehicle(v).inverse_dt_address(), rdata::Bits(0x82002978));
  byte(schema::Vehicle(v).unknown_2380_address(), 1);
  one(schema::Vehicle(v).unknown_2436_address());
  byte(schema::Vehicle(v).unknown_2381_address(), 0);
  byte(schema::Vehicle(v).unknown_2382_address(), 0);
  StoreBits(schema::Vehicle(v).substep_dt_address(), rdata::Bits(0x820029E4));
  byte(schema::Vehicle(v).unknown_2383_address(), 0);
  zero(schema::Vehicle(v).speed_squared_address());
  byte(schema::Vehicle(v).forced_rest_address(), 0);
  zero(schema::Vehicle(v).unknown_2448_address());
  byte(schema::Vehicle(v).value2388_set_address(), 0);
  zero(schema::Vehicle(v).unknown_2452_address());
  byte(schema::Vehicle(v).abs_address(), 0);
  byte(schema::Vehicle(v).unknown_2387_address(), 0);
  word(schema::Vehicle(v).traction_counter_address(), 0);
  for (uint32_t at : {2400u, 2401u, 2424u, 2444u, 2445u, 2456u}) {
    byte(v + at, 0);
  }
  vl::Vec4Copy(schema::Vehicle(v).body_force_address(), kZeroVector);
  vl::Vec4Copy(schema::Vehicle(v).body_torque_address(), kZeroVector);
  zero(schema::Vehicle(v).backfire_charge_address());
  zero(schema::Vehicle(v).backfire_strength_address());
  word(schema::Vehicle(v).tire_wear_mode_address(), 0);
  zero(schema::Vehicle(v).throttle_used_address());
  byte(schema::Vehicle(v).backfire_address(), 0);
  zero(schema::Vehicle(v).throttle_used_previous_address());
  byte(schema::Vehicle(v).unknown_2512_address(), 0);
  word(schema::Vehicle(v).unknown_2524_address(), 0);
  vl::Vec4Copy(schema::Vehicle(v).axis_address(), kAxis);
  clear(schema::Vehicle(v).wheel_accumulators_address(), 80);
  zero(schema::Vehicle(v).unknown_2628_address());
  byte(schema::Vehicle(v).unknown_2624_address(), 1);
  byte(schema::Vehicle(v).unknown_2625_address(), 0);
  for (uint32_t at = 2632; at < 2664; at += 4) {
    word(v + at, 0);
  }
  byte(schema::Vehicle(v).surfaces_on_address(), 0);
  for (uint32_t i = 0; i < 32; i++) {
    word(v + (2668 + 4 * i), 0);
    word(v + (2796 + 4 * i), 0);
  }
  byte(schema::Vehicle(v).at_rest_address(), 0);
  CopyWord(schema::Vehicle(v).inverse_dt_address(), schema::Vehicle(v).unknown_2924_address());
  byte(schema::Vehicle(v).wastegate_open_address(), 0);
  zero(schema::Vehicle(v).unknown_2932_address());
  byte(schema::Vehicle(v).blow_off_open_address(), 0);
  one(schema::Vehicle(v).unknown_2936_address());
  word(schema::Vehicle(v).track_position_address(), 0);
  one(schema::Vehicle(v).unknown_2940_address());
  for (uint32_t at : {2944u, 2952u}) {
    zero(v + at);
  }
  one(schema::Vehicle(v).turbo_torque_factor_address());
  for (uint32_t at : {2964u, 2968u, 2972u}) {
    zero(v + at);
  }
  one(schema::Vehicle(v).gauge_3_address());
  one(schema::Vehicle(v).gauge_2_address());
  for (uint32_t at = 3108; at < 3132; at += 4) {
    zero(v + at);
  }
  byte(schema::Vehicle(v).upright_address(), 1);
  for (uint32_t at = 3136; at < 3160; at += 4) {
    word(v + at, 0);
  }
  for (uint32_t at = 3168; at < 3232; at += 16) {
    vl::Vec4Copy(v + at, kAxis);
  }
  zero(schema::Vehicle(v).brake_fade_address());
  zero(schema::Vehicle(v).brake_fade_copy_address());
  byte(schema::Vehicle(v).backfire_latch_address(), 0);
  byte(schema::Vehicle(v).tipped_address(), 0);
  for (uint32_t w = 0; w < 4; w++) {
    const uint32_t wheel = Wheel(v, w);
    StoreBits(schema::VehicleWheel(wheel).tire_wear_address(), kZeroBits);
    StoreBits(schema::VehicleWheel(wheel).unknown_228_address(), kOneBits);
    const uint32_t up_w = vector_library::LoadWord(schema::VehicleWheel(wheel).ground_normal_address() + 12);
    StoreBits(schema::VehicleWheel(wheel).ground_normal_address(), kZeroBits);
    StoreBits(schema::VehicleWheel(wheel).ground_normal_address() + 4, kOneBits);
    StoreBits(schema::VehicleWheel(wheel).ground_normal_address() + 8, kZeroBits);
    vector_library::StoreWord(schema::VehicleWheel(wheel).ground_normal_address() + 12, up_w);
    for (uint32_t at : {220u, 36u, 284u, 288u, 280u}) {
      StoreBits(wheel + at, kZeroBits);
    }
  }
  zero(schema::Vehicle(v).unknown_2320_address());
  zero(schema::Vehicle(v).unknown_2324_address());
  zero(schema::Vehicle(v).unknown_2224_address());
  zero(schema::Vehicle(v).unknown_2204_address());
  zero(schema::Vehicle(v).engine_momentum_address());
  zero(schema::Vehicle(v).unknown_2216_address());
  zero(schema::Vehicle(v).unknown_2272_address());
  byte(schema::Vehicle(v).shift_down_request_address(), 0);
  byte(schema::Vehicle(v).shift_up_request_address(), 0);
  byte(schema::Vehicle(v).unknown_2286_address(), 0);
  // The identity built at the frame's +80 (the vector unit's words) and
  // copied (memcpy, 64 bytes) into +3248, then again into +3312.
  for (uint32_t to : {3248u, 3312u}) {
    for (uint32_t i = 0; i < 16; i++) {
      vector_library::StoreWord(f + 80 + 4 * i, i % 5 == 0 ? kOneBits : 0);
    }
    for (uint32_t i = 0; i < 64; i += 4) {
      CopyWord(f + 80 + i, v + to + i);
    }
  }
  zero(schema::Vehicle(v).engine_shake_address());
  word(schema::Vehicle(v).engine_shake_count_address(), 0);
  *f1 = angle_f1;
}

void VehicleSetUpGearing(uint32_t vehicle, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B4AA8 Vehicle::SetUpGearing");
  const uint32_t v = vehicle, f = frame;
  const uint32_t data = CarData(v);
  const schema::CarData data_view(data);  // the gearbox
  // The driven wheels' radius (+2332) and the axle's +200 (+2336) by the
  // drive type.
  const uint32_t drive = schema::Vehicle(v).drive_type();
  double axle;
  if (drive < 1) {
    CopyWord(schema::CarDataAxle(schema::CarData(data).front_axle_address()).radius_address(), schema::Vehicle(v).driven_wheel_radius_address());
    axle = double(HCarDataAxle(schema::CarData(data).front_axle_address())->wheel_inertia);
  } else {
    CopyWord(schema::CarDataAxle(schema::CarData(data).rear_axle_address()).radius_address(), schema::Vehicle(v).driven_wheel_radius_address());
    axle = double(HCarDataAxle(schema::CarData(data).rear_axle_address())->wheel_inertia);
    if (drive != 1) {
      axle = Fmuls(Fadds(axle, double(HCarDataAxle(schema::CarData(data).front_axle_address())->wheel_inertia)), rdata::Float(0x82001BE4));
    }
  }
  schema::Vehicle(v).set_axle_radius(float(axle));
  const double final_drive = Lfs(data_view.final_drive_copy_address());
  schema::Vehicle(v).set_unknown_2328(float(Fmuls(Fmuls(Lfs(data_view.unknown_1540_address()), final_drive), final_drive)));
  VehicleSetGearValues(v);
  // The shift-up speeds +2632 + 4 x gear.
  const double redline = Lfs(data_view.rev_limit_normalized_address());
  const double one = kOneValue;
  const double per_radius = Fdivs(one, double(schema::Vehicle(v).driven_wheel_radius()));
  const double zero = kZeroValue;
  StoreBits(schema::Vehicle(v).shift_up_speeds_address(), kZeroBits);
  constexpr uint32_t kTop = 0x8200297C, kScale = 0x820029A4;
  Stfs(v + 4 * (HCarData(data_view.address)->gear_count + 658), Fmuls(per_radius, rdata::Float(kTop)));
  if (HCarData(data_view.address)->gear_count > 1) {
    const double scale = rdata::Float(kScale);
    const double limit = Fmuls(redline, rdata::Float(0x82002A34));
    const double step = rdata::Float(0x82002A68);
    const double margin = rdata::Float(0x82002A2C);
    uint32_t out = schema::Vehicle(v).shift_up_speeds_address() + 4, tables = data_view.gear_table_3_address() + 4;
    for (uint32_t gear = 1;; gear++) {
      const double inverse = Fdivs(one, Lfs(data_view.max_rpm_address()));
      const double drive_ratio = Lfs(data_view.final_drive_copy_address());
      const double other = Lfs(data_view.unknown_1544_address());
      const double ratio = Fmuls(Lfs(tables + 64), drive_ratio);
      const double value = Fmuls(Lfs(tables + 0), other);
      const double next_ratio = Fmuls(Lfs(tables + 68), drive_ratio);
      const double next_value = Fmuls(Lfs(tables + 4), other);
      double speed = zero;
      for (;;) {
        const double at = Fmuls(speed, per_radius);
        const double rpm = Fmuls(Fmuls(inverse, at), scale);
        double x = Fmuls(rpm, ratio);
        if (limit < x) {
          Stfs(out, at);
          break;
        }
        const double torque = VehicleEngineTorque(v, x, f);
        x = Fmuls(rpm, next_ratio);
        const double next_torque = VehicleEngineTorque(v, x, f);
        const double here = Fmuls(Fmuls(torque, value), ratio);
        const double there = Fmuls(Fmuls(Fmuls(next_torque, next_value), next_ratio), margin);
        if (here < there) {
          Stfs(out, at);
          break;
        }
        speed = Fadds(speed, step);
        if (!(speed < rdata::Float(kTop))) {
          break;
        }
      }
      tables += 4;
      out += 4;
      if (!(gear + 1 < HCarData(data_view.address)->gear_count)) {
        break;
      }
    }
  }
  // +2300; the peak of the torque curve (the car data's +1292, 32 points): its index's
  // float (through the frame's +80) into +2296 and +2292.
  schema::Vehicle(v).set_unknown_2300(float(Fadds(Fadds(Lfs(data_view.inertia_2_address()), Lfs(data_view.engine_inertia_address())), Lfs(data_view.gear_table_2_address() + 4))));
  double peak = zero;
  uint32_t index = 0;
  for (uint32_t i = 0; i < 32; i++) {
    const double point = Lfs(data_view.torque_curve_address() + 4 * i);
    if (peak < point) {
      peak = point;
      index = i;
    }
  }
  vector_library::StoreWord(f + 80, 0);
  vector_library::StoreWord(f + 84, index);
  const double rpm = Fmuls(double(float(double(index))), rdata::Float(0x82002A60));
  schema::Vehicle(v).set_unknown_2296(float(rpm));
  const double scaled = Fmuls(rpm, rdata::Float(0x82002A14));
  schema::Vehicle(v).set_unknown_2292(float(Fmadds(Lfs(data_view.idle_rpm_address()), rdata::Float(0x82002A64), scaled)));
}

double VehicleSetSteering(uint32_t vehicle, double steer) {
  ITC_NATIVE_RUNNING("sub_820B3D10 Vehicle::SetSteering");
  const uint32_t v = vehicle;
  double clamped = rdata::Float(0x82001BE0);
  const double one = kOneValue;
  schema::Vehicle(v).set_speed_sensitive_steering(uint8_t(1));
  if (!(steer < clamped)) {
    clamped = steer > one ? one : steer;
  }
  const double spin = Fmadds(Fabs(double(HWheel(Wheel(v, 1))->spin)), rdata::Float(0x82001FBC),
                             Fabs(double(HWheel(Wheel(v, 0))->spin)));
  const uint32_t data = CarData(v);
  const double per_length = Fdivs(one, double(HCarDataAxle(schema::CarData(data).front_axle_address())->unknown_144));
  const double scale = spin > one ? one : spin;
  const double a = Fmuls(double(HWheel(Wheel(v, 0))->lateral_force), per_length);
  const double b = Fmuls(double(HWheel(Wheel(v, 1))->lateral_force), per_length);
  const double turned = c_runtime::Sin(Fmuls(double(HCarData(data)->max_steering_angle), clamped));
  const double full = c_runtime::Sin(double(HCarData(CarData(v))->max_steering_angle));
  schema::Vehicle(v).set_steering_input(float(clamped));
  const double mean = Fmuls(Fadds(b, a), rdata::Float(0x82001BE4));
  const double ratio = Fdivs(double(float(turned)), double(float(full)));
  schema::Vehicle(v).set_steering_result(float(Fmadds(ratio, scale, mean)));
  return full;
}

void SteerRecordFill(uint32_t out, uint32_t record, double f1, double f2,
                     double f3) {
  ITC_NATIVE_RUNNING("sub_820B0668 SteerRecord::Fill");
  const double product = Fmuls(f1, f2);
  HSteer(out)->load_product = float(product);
  HSteer(out)->axle_32 = uint32_t(schema::CarDataAxle(record).tire_32_address());
  HSteer(out)->axle_16 = uint32_t(schema::CarDataAxle(record).tire_16_address());
  const double scaled = Fmuls(product, rdata::Float(0x820029DC));
  HSteer(out)->scaled = float(scaled);
  double x = f1;
  const double knee = double(HCarDataAxle(record)->tire_28);
  if (f1 > knee) {
    x = Fmadds(Fsubs(f1, knee), rdata::Float(0x82002208), knee);
  }
  double g = Fnmsubs(double(HCarDataAxle(record)->tire_20), x, double(HCarDataAxle(record)->tire_16));
  if (!(g > kZeroValue)) {
    g = rdata::Float(0x820029D8);
  }
  const double value = Fmuls(g, x);
  HSteer(out)->value = float(value);
  const double c = rdata::Float(0x820021E4);
  const double a = Fmuls(product, c);
  const double b = Fmuls(scaled, c);
  const double times = Fmuls(value, f3);
  HSteer(out)->times = float(times);
  HSteer(out)->ratio_a = float(Fdivs(value, a));
  HSteer(out)->ratio_b = float(Fdivs(value, b));
  HSteer(out)->ratio_c = float(Fdivs(times, value));
}

namespace {

// sub_820B3E98's angle: f1, negated outside the floats at 0x82001FB4 and
// 0x82002A50.
double CurveAngle(double angle) {
  if (angle > rdata::Float(0x82001FB4) || angle < rdata::Float(0x82002A50)) {
    return Fmuls(angle, rdata::Float(0x82001BE0));
  }
  return angle;
}

}  // namespace

bool SteerRecordCurve(uint32_t record, double angle, double* result) {
  ITC_NATIVE_RUNNING("sub_820B3E98 SteerRecord::Curve");
  const double minus_one = rdata::Float(0x82001BE0);
  double t;
  if (!c_runtime::Tan(CurveAngle(angle), &t)) {
    return false;
  }
  const double tangent = double(float(t));
  const double half_width = Fmuls(double(HSteer(record)->times), rdata::Float(0x82001BE4));
  const double length = double(HSteer(record)->load_product);
  double x = rdata::Float(0x820021E4);
  const double limit = Fmuls(Fdivs(length, half_width), x);
  const double size = Fabs(tangent);
  if (size < limit) {
    x = Fmuls(Fdivs(size, length), half_width);
  }
  const double c = rdata::Float(0x82002958);
  const double x2 = Fmuls(x, x);
  const double cx = Fmuls(x, c);
  const double x3 = Fmuls(x2, x);
  const double first = Fnmsubs(x2, c, cx);
  const double x4 = Fmuls(x3, x);
  const double second = Fmadds(x3, rdata::Float(0x82002A4C), first);
  double value = Fnmsubs(x4, rdata::Float(0x82002A48), second);
  if (tangent < kZeroValue) {
    value = Fmuls(value, minus_one);
  }
  *result = value;
  return true;
}

bool VehicleSteerTowards(uint32_t vehicle, double target, double dt, double f3,
                         uint32_t left, uint32_t right, double* f1) {
  ITC_NATIVE_RUNNING("sub_820B5FD8 Vehicle::SteerTowards");
  const uint32_t v = vehicle;
  const double half = rdata::Float(0x82001BE4);
  // The front wheels' mean slip (+264), the curve's angle: where tan would
  // take its _except1 path, nothing done (the original runs).
  const double slip =
      Fmuls(Fadds(double(HWheel(Wheel(v, 1))->slip_side), double(HWheel(Wheel(v, 0))->slip_side)), half);
  {
    double t;
    if (!c_runtime::Tan(CurveAngle(slip), &t)) {
      return false;
    }
  }
  const uint32_t data = CarData(v);
  schema::Vehicle(v).set_speed_sensitive_steering(uint8_t(1));
  const double rate = Fmuls(double(HCarData(data)->steering_316), dt);
  const double minus_one = rdata::Float(0x82001BE0);
  const double back_rate = Fmuls(double(HCarData(data)->steering_320), dt);
  if ((left & 0xFF) != 0) {
    target = minus_one;
  }
  const double one = kOneValue;
  if ((right & 0xFF) != 0) {
    target = one;
  }
  const double zero = kZeroValue;
  double speed = Fsubs(Fabs(double(schema::Vehicle(v).speed())), rdata::Float(0x820029F0));
  if (speed < zero) {
    speed = zero;
  }
  const double load = Fmuls(Fadds(double(HWheel(Wheel(v, 1))->load), double(HWheel(Wheel(v, 0))->load)),
                            half);
  const double sensitivity = double(HCarData(data)->steering_328);
  const double aligning = double(HCarDataAxle(schema::CarData(data).front_axle_address())->unknown_148);
  const double factor =
      Fdivs(one, Fdivs(Fmuls(sensitivity, f3), Fadds(sensitivity, speed)));
  double toward = Fmuls(factor, rate);
  const double away = Fmuls(factor, back_rate);
  SteerRecordFill(schema::Vehicle(v).steer_record_address(), schema::CarData(data).front_axle_address(), load, one, aligning);
  double curve;
  SteerRecordCurve(schema::Vehicle(v).steer_record_address(), slip, &curve);
  const double turning = Fsubs(double(schema::Vehicle(v).steering()), double(schema::Vehicle(v).slip_term()));
  const double steer = double(schema::Vehicle(v).steering_input());
  double move = Fsubs(target, steer);
  schema::Vehicle(v).set_steering_result(float(curve));
  if (move > zero) {
    if (turning > zero) {
      toward = away;
    }
    if (move > toward) {
      move = toward;
    }
  } else {
    if (turning < zero) {
      toward = away;
    }
    const double most = Fneg(toward);
    if (move < most) {
      move = most;
    }
  }
  double moved = Fadds(steer, move);
  schema::Vehicle(v).set_steering_input(float(moved));
  if (moved < minus_one) {
    moved = minus_one;
  } else if (moved > kOneValue) {
    moved = kOneValue;
  }
  schema::Vehicle(v).set_steering_input(float(moved));
  *f1 = curve;
  return true;
}

double VehicleSuspensionSpring(uint32_t vehicle, uint32_t w, double change,
                               float& velocity) {
  ITC_NATIVE_RUNNING("sub_820B0198 Vehicle::SuspensionSpring");
  schema::VehicleData* h = HVehicle(vehicle);
  schema::VehicleWheelData* hw = HWheelOf(h, w);
  // The suspension: the car data axle's +96 to +135 (lone f32 fields).
  schema::CarDataAxleData* axle = HCarDataAxle(HAt(h->wheel_axle_data_0, 4 * w));
  const auto r = [axle](uint32_t at) { return double(HFloat(axle, 96 + at)); };
  schema::VehicleWheelData* partner = HWheelOf(h, (w & 1) != 0 ? w - 1 : w + 1);
  const double travel = double(hw->travel);
  double moved = Fadds(travel, change);
  const double previous = double(hw->travel_previous);
  const double roll = r(36);
  const double mass = r(0);
  const double dt = double(h->dt);
  const double partner_previous = double(partner->travel_previous);
  const double c = rdata::Float(0x82002980);
  const double half = rdata::Float(0x82001BE4);
  const double zero = kZeroValue;
  const double anti_roll = Fmuls(Fmuls(Fsubs(partner_previous, previous), half), roll);
  const double spring = r(12);
  const double per_spring = Fdivs(mass, spring);
  const double rebound = r(20);
  const double rest = Fmadds(per_spring, c, travel);
  const double leaving =
      Fmuls(Fdivs(Fmsubs(rest, spring, anti_roll), rebound), dt);
  double damping;
  if (change > zero) {
    damping = Fmuls(r(16), change);
  } else {
    if (leaving > zero && change < Fneg(leaving)) {
      // The wheel leaves the ground: the travel less that, -R32.
      hw->travel = float(Fsubs(travel, leaving));
      return Fneg(r(32));
    }
    damping = Fmuls(rebound, change);
  }
  const uint32_t steps = h->substep_count;
  const double start = double(velocity);
  const double step = double(h->substep_dt);
  double momentum = Fmsubs(start, mass, damping);
  if (steps != 0) {
    const double stiffer = rdata::Float(0x82002568);
    const double past = rdata::Float(0x82001070);
    for (uint32_t i = 0;;) {
      const double limit = Fmuls(r(24), past);
      const double k = r(12);
      double force;
      if (moved < limit) {
        force = Fneg(Fmuls(moved, k));
      } else {
        const double over = Fsubs(moved, limit);
        const double plain = Fmuls(k, moved);
        force = Fnmsubs(Fmuls(over, k), stiffer, Fneg(plain));
      }
      const double speed = double(velocity);
      if (speed > zero) {
        force = Fnmsubs(r(16), speed, force);
      } else {
        force = Fnmsubs(speed, r(20), force);
      }
      momentum = Fmadds(force, step, momentum);
      const double new_speed = Fmuls(r(4), momentum);
      velocity = float(new_speed);
      i++;
      moved = Fmadds(new_speed, step, moved);
      if (!(i < h->substep_count)) {
        break;
      }
    }
  }
  hw->travel = float(moved);
  const double change_of_speed = Fsubs(double(velocity), start);
  const double per_dt = Fdivs(rdata::Float(0x82001BE0), double(h->dt));
  return Fmuls(Fmuls(change_of_speed, per_dt), r(0));
}

double VehicleUpdateWheelSuspension(uint32_t vehicle, uint32_t w,
                                    uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B5588 Vehicle::UpdateWheelSuspension");
  (void)frame;
  const uint32_t v = vehicle;
  schema::VehicleData* h = HVehicle(v);
  schema::VehicleWheelData* hw = HWheelOf(h, w);
  const double down = Fneg(double(hw->ground_distance));
  const uint32_t data = HAt(h->wheel_axle_data_0, 4 * w);
  schema::CarDataAxleData* axle = HCarDataAxle(data);
  hw->unknown_16 = uint8_t(0);
  // The mount's velocity (the original's frame + 96) and the vertical
  // speed SuspensionSpring updates (+80): host values.
  vl::Vector velocity;
  va::RigidBodyPointVelocity(velocity, h->body, HVec(hw->mount_point_x));
  const double vertical = double(
      vl::Vec3DotOf(velocity, HVec(HAt(h->ground_matrix_m00, 16))));
  float speed = float(Fneg(vertical));
  const double result = VehicleSuspensionSpring(v, w, down, speed);
  hw->travel_speed = float(Fneg(double(speed)));
  double force = Fadds(double(axle->unknown_128), result);
  const double zero = kZeroValue;
  // The suspension's +28 (the car data axle's +124).
  if (!(double(hw->travel) > double(axle->suspension_7))) {
    SetHBits(hw->travel, HBits(axle->suspension_7));
    force = zero;
    hw->on_ground = uint8_t(0);
  }
  if (!(force > zero)) {
    force = zero;
    hw->on_ground = uint8_t(0);
  } else {
    hw->on_ground = uint8_t(1);
    h->wheels_on_ground = uint32_t(h->wheels_on_ground + 1);
  }
  hw->suspension_force = float(force);
  return result;
}

uint32_t VehicleUpdateSuspension(uint32_t vehicle, uint32_t frame, double* f1) {
  ITC_NATIVE_RUNNING("sub_820B6328 Vehicle::UpdateSuspension");
  const uint32_t v = vehicle, f = frame;
  schema::VehicleData* h = HVehicle(v);
  h->wheels_on_ground = uint32_t(0);
  for (uint32_t w = 0; w < 4; w++) {
    HAt(h->wheels_by_load_0, 4 * w) = w;
    SetHBits(HWheelOf(h, w)->travel_previous, HBits(HWheelOf(h, w)->travel));
  }
  // The order by load (+280), a bubble sort from the back (the wheel
  // indices written above, 0 to 3).
  for (uint32_t pass = 0; pass < 4; pass++) {
    if (pass >= 3) {
      continue;
    }
    uint32_t at = 8;
    for (uint32_t n = 3 - pass; n != 0; n--, at -= 4) {
      const uint32_t a = HAt(h->wheels_by_load_0, at), b = HAt(h->wheels_by_load_0, at + 4);
      if (double(HWheelOf(h, a)->load) > double(HWheelOf(h, b)->load)) {
        HAt(h->wheels_by_load_0, at + 4) = a;
        HAt(h->wheels_by_load_0, at) = b;
      }
    }
  }
  for (uint32_t i = 0; i < 4; i++) {
    VehicleUpdateWheelSuspension(v, HAt(h->wheels_by_load_0, 4 * i), f - 176);
  }
  double last = 0.0;
  for (uint32_t w = 0; w < 4; w++) {
    last = double(HWheelOf(h, w)->suspension_force);
    // The force (the original's frame + 80) a host vector, added with
    // Vec3::AddTo's steps.
    vl::Vector force;
    vl::Vec4Scaled(force, HVec(h->ground_up_x), last);
    float& accumulated = HAt(h->wheel_accumulators_0_x, 16 * w);
    vl::Vector sum = HVec(accumulated);
    vl::Vec3AddTo(sum, force);
    SetHVec(accumulated, sum);
  }
  *f1 = last;
  return schema::Vehicle(v).wheel_accumulators_address() + 48;
}

void VehicleUpdateDrivenAxle(uint32_t vehicle, uint32_t first, double drive,
                             uint32_t sp) {
  ITC_NATIVE_RUNNING("sub_820B31D0 Vehicle::UpdateDrivenAxle");
  const uint32_t v = vehicle;
  // The vehicle, the two wheels, the axle record and the car data's axle
  // found once each (the schema's fields by offset, the same words) and read and written in place, in the original's order. Nothing
  // here calls game code, so nothing moves under them.
  constexpr uint32_t kThrottle = 284, kWheelAxles = 2144, kWheelAxleData = 2160,
                     kDrivenAxleSpin = 2192, kSubstepDt = 2364;  // Vehicle
  constexpr uint32_t kBrakeForce = 212, kBrakeShare = 216, kSpin = 248, kSpinMomentum = 252,
                     kBrakeTorque = 300, kLongitudinalForce2 = 332,
                     kReactionTorque = 352;  // VehicleWheel
  constexpr uint32_t kInertia = 108, kLocked = 116;  // VehicleAxle
  constexpr uint32_t kRadius = 52, kBias260 = 260, kBias264 = 264,
                     kPreload = 268;  // CarDataAxle
  // Since the host-order plan's wave C, every word read here is a lone
  // 4-byte field of a host struct in the host's order (vl::HostWords).
  schema::VehicleData* h = HVehicle(v);
  const vl::HostWords vw(h);
  const uint32_t record = vw.U(kWheelAxles + 4 * first);
  const uint32_t data = vw.U(kWheelAxleData + 4 * first);
  const uint32_t a = Wheel(v, first), b = Wheel(v, first + 1);
  const vl::HostWords wa(HWheelOf(h, first));
  const vl::HostWords wb(HWheelOf(h, first + 1));
  // Wheel i's record (the temporaries' -56 and -52 hold a and b throughout).
  const vl::HostWords* const wheel_words[2] = {&wa, &wb};
  const vl::HostWords rec(HAxle(record));
  const vl::HostWords axle_data(HCarDataAxle(data));
  const double size = Fabs(drive);
  const double half = rdata::Float(0x82001BE4);
  const double inertia = Fmuls(double(rec.F(kInertia)), half);
  // Its temporaries below the caller's r1 (`sp`, the original's -64 to
  // -41): the accelerations at -64 and -60, the wheels at -56 and -52, the
  // locked flags at -48 and -44. Host words at the same offsets: nothing
  // else reads them.
  (void)sp;
  uint32_t temp_words[6] = {};
  const vl::HostWords temps(temp_words);
  constexpr uint32_t accel = 0, wheels = 8, locked = 16;
  temps.SetU(locked + 0, 0);
  temps.SetU(locked + 4, 0);
  temps.SetU(wheels + 0, a);
  temps.SetU(wheels + 4, b);
  const double grip = double(axle_data.F(kRadius));
  if (!(size > rdata::Float(0x8200222C))) {
    // No drive: braked wheels stop and +2192 decays.
    const double zero = kZeroValue;
    const double decay = rdata::Float(0x82002968);
    for (uint32_t i = 0; i < 2; i++) {
      const vl::HostWords& wheel = *wheel_words[i];
      if (double(wheel.F(kBrakeTorque)) == zero) {
        continue;
      }
      wheel.SetF(kSpin, float(zero));
      wheel.SetF(kSpinMomentum, float(zero));
      const double mean = double(vw.F(kDrivenAxleSpin));
      vw.SetF(kDrivenAxleSpin, float(mean == zero ? zero : Fmuls(mean, decay)));
    }
    return;
  }
  const double zero = kZeroValue;
  const double bias =
      double(vw.F(kThrottle)) > zero ? double(axle_data.F(kBias260)) : double(axle_data.F(kBias264));
  const double torque = Fmuls(inertia, drive);
  const double a_slip = Fabs(double(wa.F(kLongitudinalForce2)));
  const double preload = double(axle_data.F(kPreload));
  const double b_slip = Fabs(double(wb.F(kLongitudinalForce2)));
  const double lock = Fmadds(Fabs(torque), bias, preload);
  double a_accel, b_accel;
  if (a_slip == zero && b_slip == zero) {
    a_accel = Fmuls(drive, half);
    b_accel = a_accel;
  } else {
    const double a_reaction = double(wa.F(kReactionTorque));
    const double sum = Fadds(b_slip, a_slip);
    const double b_reaction = double(wb.F(kReactionTorque));
    const double t = Fmadds(a_reaction, a_slip, Fmuls(Fmuls(b_slip, inertia), drive));
    a_accel = Fdivs(Fdivs(Fnmsubs(b_reaction, b_slip, t), inertia), sum);
    b_accel = Fsubs(drive, a_accel);
  }
  const double a_reaction = double(wa.F(kReactionTorque));
  const double b_reaction = double(wb.F(kReactionTorque));
  const double a_torque = Fmsubs(a_accel, inertia, a_reaction);
  const double b_torque = Fmsubs(b_accel, inertia, b_reaction);
  double larger, smaller;
  bool a_larger;
  if (Fabs(a_torque) > Fabs(b_torque)) {
    larger = Fabs(a_torque);
    smaller = Fabs(b_torque);
    a_larger = true;
  } else {
    larger = Fabs(b_torque);
    smaller = Fabs(a_torque);
    a_larger = false;
  }
  if (Fsubs(larger, smaller) < lock) {
    // Locked: one acceleration for the axle.
    const double step = double(vw.F(kSubstepDt));
    const double a_spin = double(wa.F(kSpin));
    const double b_spin = double(wb.F(kSpin));
    rec.SetU(kLocked, 1);
    const double twice = Fmuls(step, rdata::Float(0x820021E8));
    const double b_value = Fdivs(Fsubs(Fmadds(step, drive, a_spin), b_spin), twice);
    temps.SetF(accel + 4, float(b_value));
    temps.SetF(accel + 0, float(Fsubs(drive, b_value)));
  } else {
    const double part = Fmuls(lock, half);
    double a_total, b_total;
    // The larger torque's wheel gives up half the lock, the other takes it
    // (by the larger's sign).
    if (a_larger ? !(a_torque > zero) : a_torque > zero) {
      a_total = Fadds(part, a_torque);
      b_total = Fsubs(b_torque, part);
    } else {
      a_total = Fsubs(a_torque, part);
      b_total = Fadds(part, b_torque);
    }
    a_total = Fadds(a_reaction, a_total);
    b_total = Fadds(b_reaction, b_total);
    const double per_inertia = Fdivs(kOneValue, inertia);
    temps.SetF(accel + 0, float(Fmuls(a_total, per_inertia)));
    temps.SetF(accel + 4, float(Fmuls(b_total, per_inertia)));
  }
  // Twice over: a wheel whose spin would change sign (or a stopped braked
  // wheel held by its brake) locks, and its excess goes to the other.
  for (int pass = 0; pass < 2; pass++) {
    for (uint32_t i = 0; i < 2; i++) {
      if (temps.U(locked + 4 * i) == 1) {
        continue;
      }
      const double step = double(vw.F(kSubstepDt));
      const vl::HostWords& wheel = *wheel_words[i];
      const double acceleration = double(temps.F(accel + 4 * i));
      const double brake = double(wheel.F(kBrakeTorque));
      const double spin = double(wheel.F(kSpin));
      const double held = Fabs(brake);
      double next = Fmadds(step, acceleration, spin);
      const double product = Fmuls(next, spin);
      bool lock_now = product < zero;
      if (!lock_now && spin == zero) {
        lock_now = Fdivs(Fmuls(held, grip), inertia) > Fabs(acceleration);
      }
      if (lock_now) {
        temps.SetU(locked + 4 * i, 1);
        next = zero;
      }
      if (temps.U(locked + 4 * i) == 0) {
        continue;
      }
      const uint32_t j = (i + 1) & 1;
      const double excess = Fsubs(acceleration, Fdivs(Fsubs(next, spin), step));
      const double other = double(temps.F(accel + 4 * j));
      double moved = Fmuls(other, excess) > zero ? Fsubs(other, excess) : Fadds(other, excess);
      if (!(Fmuls(moved, other) > zero)) {
        moved = zero;
      }
      temps.SetF(accel + 4 * j, float(moved));
    }
  }
  for (uint32_t i = 0; i < 2; i++) {
    const vl::HostWords& wheel = *wheel_words[i];
    const uint32_t is_locked = temps.U(locked + 4 * i);
    const double held = Fmuls(Fabs(double(wheel.F(kBrakeTorque))), grip);
    const double old_spin = double(wheel.F(kSpin));
    if (is_locked != 0) {
      wheel.SetF(kSpin, float(zero));
    } else {
      wheel.SetF(kSpin, float(Fmadds(double(temps.F(accel + 4 * i)), double(vw.F(kSubstepDt)),
                                     double(wheel.F(kSpin)))));
    }
    wheel.SetF(kSpinMomentum, float(Fmuls(double(wheel.F(kSpin)), inertia)));
    const double applied = Fabs(Fmuls(double(temps.F(accel + 4 * i)), inertia));
    if (held > zero && !(old_spin == zero)) {
      const double change = Fdivs(Fsubs(double(wheel.F(kSpin)), old_spin), double(vw.F(kSubstepDt)));
      const double share = double(wheel.F(kBrakeShare));
      wheel.SetF(kBrakeForce, float(Fabs(Fmuls(Fdivs(Fmsubs(change, inertia, Fsubs(applied, held)), grip), share))));
    }
  }
  const double mean = double(vw.F(kDrivenAxleSpin));
  const double spins = Fadds(double(wb.F(kSpin)), double(wa.F(kSpin)));
  const double next = mean == zero ? spins : Fmadds(spins, half, mean);
  vw.SetF(kDrivenAxleSpin, float(Fmuls(next, half)));
}

void VehicleUpdateDrivetrain(uint32_t vehicle, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B4778 Vehicle::UpdateDrivetrain");
  const uint32_t v = vehicle, f = frame;
  // The vehicle and its car data (the engine) found once each
  // (the schema's fields by offset, the same words), read and
  // written in place in the original's order; the calls below are native
  // and write through memory, which these read again each time.
  constexpr uint32_t kWheelAxles = 2144, kDrivenAxleSpin = 2192, kEngineSpin = 2196,
                     kEngineSpinPrevious = 2200, kEngineMomentum = 2208, k2212 = 2212,
                     k2220 = 2220, k2224 = 2224, kRpm = 2228, kEngineTorque = 2240,
                     kGear = 2252, kClutch = 2264, kTotalRatio = 2304, kSubstepDt = 2364,
                     kDriveType = 2376;  // Vehicle
  constexpr uint32_t kMaxRpm = 1272, kRevLimitNormalized = 1284, kEngineInertia = 1548,
                     kInertia2 = 1560, kIdleRpm = 1628;  // CarData
  // Since the host-order plan's wave C, lone 4-byte fields of host structs
  // in the host's order (vl::HostWords).
  schema::VehicleData* h = HVehicle(v);
  const vl::HostWords vw(h);
  const vl::HostWords data_view(HCarData(h->car_data));  // the engine
  vw.SetU(kEngineSpinPrevious, vw.U(kEngineSpin));
  const int32_t gear = int32_t(vw.U(kGear));
  double ratio = double(vw.F(kTotalRatio));
  const double zero = kZeroValue;
  // The clutch squared (0.0 in neutral or with the clutch at 0.0); the
  // ratio negated in reverse.
  double clutch = zero;
  if (gear != 0) {
    const double c = double(vw.F(kClutch));
    if (!(c == zero)) {
      if (gear == -1) {
        ratio = Fneg(ratio);
      }
      clutch = Fmuls(c, c);
    }
  }
  const uint32_t drive = vw.U(kDriveType);
  const double half = rdata::Float(0x82001BE4);
  // The driven axles' reaction torques (AxleReactionTorque) and, with one,
  // its half inertia; with both, the halves at the frame's +80 and +84.
  double front = 0.0, rear = 0.0, reaction = 0.0, inertia = 0.0;
  bool both = false;
  // The halves (the original's frame + 80 and + 84): host floats.
  float halves[2] = {0.0f, 0.0f};
  if (drive >= 2) {
    front = VehicleAxleReactionTorque(v, 0);
    rear = VehicleAxleReactionTorque(v, 2);
    both = true;
    const uint32_t front_record = vw.U(kWheelAxles);
    const uint32_t rear_record = vw.U(kWheelAxles + 8);
    const double rear_inertia = double(HAxle(rear_record)->inertia);
    halves[0] = float(Fmuls(double(HAxle(front_record)->inertia), half));
    halves[1] = float(Fmuls(rear_inertia, half));
  } else {
    uint32_t record;
    if (drive == 1) {
      VehicleUpdateFreeAxle(v, 0);
      reaction = VehicleAxleReactionTorque(v, 2);
      record = vw.U(kWheelAxles + 8);
    } else {
      reaction = VehicleAxleReactionTorque(v, 0);
      VehicleUpdateFreeAxle(v, 2);
      record = vw.U(kWheelAxles);
    }
    inertia = Fmuls(double(HAxle(record)->inertia), half);
  }
  const double engine_inertia = Fadds(double(data_view.F(kInertia2)), double(data_view.F(kEngineInertia)));
  const double mean = double(vw.F(kDrivenAxleSpin));
  const double torque = double(vw.F(kEngineTorque));
  const double step = double(vw.F(kSubstepDt));
  const double two = rdata::Float(0x820021E8);
  const double momentum = double(vw.F(k2212));
  const double scaled_mean = Fmuls(mean, two);
  vw.SetF(kDrivenAxleSpin, float(zero));
  const double damping = rdata::Float(0x820021F8);
  const double one = kOneValue;
  const double slip = Fsubs(one, clutch);
  double engine_spin;  // f26
  if (both) {
    const double rear_half = double(halves[1]);
    const uint32_t rear_record = vw.U(kWheelAxles + 8);
    const double twice_mean = Fmuls(scaled_mean, two);
    const double front_half = double(halves[0]);
    const uint32_t front_record = vw.U(kWheelAxles);
    const double damped = Fmuls(momentum, damping);
    const double per_rear = Fdivs(one, rear_half);
    const double rear_share = double(HAxle(rear_record)->torque_share);
    const double rear_drive = Fmuls(rear_share, torque);
    const double front_share = double(HAxle(front_record)->torque_share);
    const double per_front = Fdivs(one, front_half);
    const double front_drive = Fmuls(front_share, torque);
    const double rear_part = Fmuls(per_rear, rear_share);
    const double rear_term = Fmuls(Fmadds(rear_drive, ratio, rear), per_rear);
    const double front_reaction = Fmuls(Fmuls(per_front, front), slip);
    const double front_term = Fmadds(front_drive, ratio, front);
    const double shares = Fmuls(Fmuls(Fmadds(per_front, front_share, rear_part), engine_inertia),
                                ratio);
    const double terms = Fmadds(front_term, per_front, rear_term);
    const double rhs = Fmsubs(Fmadds(terms, step, twice_mean), ratio, damped);
    const double lhs = Fmuls(Fmadds(shares, ratio, damping), step);
    engine_spin = Fdivs(rhs, lhs);
    const double residual = Fmuls(Fnmsubs(engine_spin, engine_inertia, torque), ratio);
    const double front_axle = Fmuls(Fmadds(residual, front_share, front), per_front);
    VehicleUpdateDrivenAxle(v, 0, Fmadds(front_axle, clutch, front_reaction), f);
    const double rear_reaction = Fmuls(Fmuls(per_rear, rear), slip);
    const double rear_axle = Fmuls(Fmadds(residual, rear_share, rear), per_rear);
    VehicleUpdateDrivenAxle(v, 2, Fmadds(rear_axle, clutch, rear_reaction), f);
  } else {
    const double drive_mean = Fmuls(scaled_mean, ratio);
    const double axle_inertia = Fmuls(inertia, two);
    const double geared = Fmuls(engine_inertia, ratio);
    const double t0 = Fdivs(Fmsubs(drive_mean, half, momentum), step);
    const double per_axle = Fdivs(reaction, axle_inertia);
    const double denominator = Fmadds(geared, ratio, axle_inertia);
    double x = Fnmsubs(t0, engine_inertia, torque);
    x = Fmadds(x, ratio, reaction);
    x = Fdivs(x, denominator);
    const double clutched = Fmuls(x, clutch);
    engine_spin = Fmadds(x, ratio, t0);
    VehicleUpdateDrivenAxle(v, drive == 0 ? 0 : 2, Fmadds(per_axle, slip, clutched), f);
  }
  // The engine's momentum +2208 and rpm +2228 (clamped to idle +360 and
  // the limit +16), +2220, +2212, +2224.
  const double free_spin = Fmuls(engine_spin, clutch);
  double spin = Fmadds(Fdivs(torque, engine_inertia), slip, free_spin);
  spin = Fmadds(spin, double(vw.F(kSubstepDt)), double(vw.F(k2212)));
  vw.SetF(kEngineMomentum, float(Fmuls(spin, engine_inertia)));
  const double per_rpm = double(data_view.F(kMaxRpm));
  const double low = Fmuls(per_rpm, double(data_view.F(kIdleRpm)));
  const double scale = rdata::Float(0x820029A8);
  const double high = Fmuls(per_rpm, scale);
  const double low_spin = Fmuls(low, scale);
  if (spin < low_spin) {
    spin = low_spin;
  } else if (high < spin) {
    spin = high;
  }
  double rpm = Fmuls(Fdivs(spin, double(data_view.F(kMaxRpm))), rdata::Float(0x820029A4));
  vw.SetF(kRpm, float(rpm));
  const double idle = double(data_view.F(kIdleRpm)), limit = double(data_view.F(kRevLimitNormalized));
  if (rpm < idle) {
    rpm = idle;
  } else if (limit < rpm) {
    rpm = limit;
  }
  vw.SetF(kRpm, float(rpm));
  const double engine = Fmuls(double(data_view.F(kMaxRpm)), rpm);
  vw.SetF(k2220, float(engine));
  const double old = double(vw.F(k2224));
  const double next_momentum = Fmuls(engine, scale);
  const double smoothed = Fmadds(double(vw.F(k2220)), damping, old);
  vw.SetF(k2212, float(next_momentum));
  vw.SetF(k2224, float(Fmuls(smoothed, rdata::k82002A58)));
}

namespace {

// An integer converted as the original converts it (extsw, std to its
// stack, lfd, fcfid, frsp: the stack words, which nothing else reads, not
// written): the integer's float.
double StackIntegerFloat(int64_t value) {
  return double(float(double(value)));
}

}  // namespace

void VehicleUpdateGearbox(uint32_t vehicle, uint32_t manual, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B4CF0 Vehicle::UpdateGearbox");
  // The original's control flow, label for label (its addresses), with its
  // registers as locals: the branches are many and share values.
  const uint32_t v = vehicle;
  (void)frame;
  const schema::CarData data_view(CarData(v));  // the gearbox (r6)
  const uint32_t e = data_view.gear_count_address();
  // The vehicle and the gearbox's words read and written in place (host
  // structs since the host-order plan's wave C): the car data's at addresses
  // inside it (CarDataWord), the vehicle's +2628 to +2663 (the shift-up
  // speeds, lone f32 fields); anything else by address, as before.
  schema::VehicleData* const h = HVehicle(v);
  schema::CarDataData* const cd = HCarData(data_view.address);
  const auto lfs_data = [cd, &data_view](uint32_t at) {
    return CarDataFloat(cd, data_view.address, at - data_view.address);
  };
  const auto stfs_data = [cd, &data_view](uint32_t at, double value) {
    SetCarDataWord(cd, data_view.address, at - data_view.address,
                   std::bit_cast<uint32_t>(float(value)));
  };
  const auto lfs_vehicle = [h, v](uint32_t at) {
    const uint32_t offset = at - v;
    if (offset >= 2628 && offset < 2664 && (offset & 3) == 0) [[likely]] {
      return double(HAt(h->unknown_2628, offset - 2628));
    }
    return Lfs(at);
  };
  const uint32_t r4 = manual & 0xFF;
  double f0 = 0.0, f5 = 0.0, f6 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0,
         f13 = 0.0;
  int32_t r7 = 0;
  uint32_t r5 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0;
  schema::Vehicle(v).set_unknown_2281(uint8_t(0));
  schema::Vehicle(v).set_unknown_2282(uint8_t(0));
  const double f4 = kOneValue;
  const double f7 = kZeroValue;
  if (int32_t(HCarData(data_view.address)->gear_count) == 1) {
    // One gear (probably a CVT): +2288 between e +300 and e +328.
    if (schema::Vehicle(v).gear() <= 0) {
      f0 = lfs_data(data_view.gear_ratios_copy_address() + 4);
      goto L4EA4;
    }
    f13 = double(schema::Vehicle(v).throttle());
    if (f13 == f7) {
      f12 = double(schema::Vehicle(v).unknown_2220());
      f0 = rdata::Float(0x82002A84);
      if (f12 < f0) {
        f0 = lfs_data(data_view.gear_ratios_copy_address() + 4);
        f12 = f0;
        goto L4D84;
      }
    }
    f0 = lfs_data(data_view.gear_ratios_copy_address() + 4);
    f13 = Fsubs(f4, f13);
    f12 = lfs_data(data_view.gear_ratios_copy_address() + 32);
    f12 = Fsubs(f12, f0);
    f12 = Fmadds(f12, f13, f0);
  L4D84:
    f10 = lfs_data(data_view.gear_ratios_copy_address() + 32);
    if (f12 < f10) {
      f0 = f10;
    } else if (!(f0 < f12)) {
      f0 = f12;
    }
    f11 = double(schema::Vehicle(v).driven_axle_spin());
    f13 = f0;
    if (f11 > f4) {
      f9 = lfs_data(data_view.rev_limit_address());
      f8 = lfs_data(data_view.final_drive_copy_address());
      f0 = Fmuls(f9, rdata::Float(0x82002A80));
      f9 = Fmuls(f8, f11);
      f0 = Fdivs(f0, f9);
      if (!(f0 > f12) && !(f0 < f10)) {
        if (f12 < f0) {
          f0 = f12;
        }
        f13 = f0;
      }
    }
    f0 = Fmuls(lfs_data(data_view.final_drive_copy_address()), f11);
    f12 = lfs_data(data_view.idle_rpm_address());
    f11 = lfs_data(data_view.max_rpm_address());
    f0 = Fabs(f0);
    f0 = Fdivs(f12, f0);
    f12 = Fmuls(f0, f11);
    f0 = Fmuls(f12, rdata::Float(0x82002A7C));
    r11 = f0 > f13 ? 1 : 0;
    f0 = StackIntegerFloat(int32_t(r11));
    if (!(f0 == f7)) {
      f13 = f0;
    }
    f0 = double(schema::Vehicle(v).cvt_ratio());
    if (f0 > f7) {
      f12 = rdata::Float(0x82002A78);
      f11 = rdata::Float(0x82002A74);
    } else {
      f12 = rdata::Float(0x82002A74);
      f11 = rdata::Float(0x82002A78);
    }
    f12 = Fmuls(f0, f12);
    f0 = Fmuls(f0, f11);
    if (f13 < f12) {
      f0 = f12;
    } else if (!(f0 < f13)) {
      f0 = f13;
    }
  L4EA4:
    // The gear values, as Vehicle::SetGearValues sets them.
    f13 = f0;
    schema::Vehicle(v).set_cvt_ratio(float(f0));
    f11 = lfs_data(data_view.final_drive_copy_address());
    f12 = double(schema::Vehicle(v).axle_radius());
    f0 = double(schema::Vehicle(v).unknown_2328());
    SetHBits(h->unknown_2324, HBits(h->unknown_2328));
    schema::Vehicle(v).set_unknown_2312(float(Fadds(f12, f0)));
    schema::Vehicle(v).set_unknown_2320(float(f7));
    schema::Vehicle(v).set_total_ratio(float(Fabs(Fmuls(f11, f13))));
    schema::Vehicle(v).set_gear_value(float(Fmuls(lfs_data(data_view.unknown_1544_address()), lfs_data(data_view.gear_table_3_address() + 4))));
  }
  if (schema::Vehicle(v).forced_rest() != 0) {
    schema::Vehicle(v).set_clutch(float(f7));
    schema::Vehicle(v).set_gear(int32_t(0));
    goto L5560;
  }
  f5 = double(schema::Vehicle(v).reverse_throttle());
  if (!(f5 == f7) && schema::Vehicle(v).gear() == -1 &&
      double(schema::Vehicle(v).clutch()) == f4) {
    goto L5560;
  }
  f6 = double(schema::Vehicle(v).brake());
  if (!(f6 == f7) && !(double(schema::Vehicle(v).throttle()) == f7) &&
      schema::Vehicle(v).gear() == 0) {
    goto L4F44;
  }
  // The shift timer +2268.
  f0 = double(schema::Vehicle(v).shift_timer());
  if (f0 > f7) {
    f0 = Fsubs(f0, double(schema::Vehicle(v).dt()));
    f12 = double(schema::Vehicle(v).unknown_2220());
    schema::Vehicle(v).set_shift_timer(float(f0));
    f13 = rdata::Float(0x82001FD4);
    if (f12 < f13 && double(schema::Vehicle(v).throttle()) == f7 && f5 == f7 &&
        uint32_t(schema::Vehicle(v).gear_previous()) == 0) {
      schema::Vehicle(v).set_shift_timer(float(f7));
      schema::Vehicle(v).set_unknown_2276(uint8_t(0));
      schema::Vehicle(v).set_unknown_2277(uint8_t(0));
      schema::Vehicle(v).set_gear(int32_t(0));
      goto L555C;
    }
    if (f0 > f7) {
      // Still shifting.
      r10 = uint32_t(schema::Vehicle(v).gear_previous());
      if (r10 == 0) {
        schema::Vehicle(v).set_clutch(float(Fnmsubs(lfs_data(data_view.shift_rates_address()), f0, f4)));
        goto L5560;
      }
      r11 = uint32_t(schema::Vehicle(v).gear());
      if (int32_t(r10) > int32_t(r11)) {
        f0 = Fmuls(lfs_data(data_view.rev_limit_address()), rdata::Float(0x82002A6C));
        if (!(double(schema::Vehicle(v).unknown_2212()) > f0)) {
          goto L5560;
        }
        goto L503C;
      }
      if (!(int32_t(r10) < int32_t(r11))) {
        goto L4FC4;
      }
      f0 = lfs_data(data_view.final_drive_copy_address());
      f13 = double(schema::Vehicle(v).driven_axle_spin());
      f12 = double(schema::Vehicle(v).unknown_2212());
      f11 = lfs_data(e + 4 * (r11 + 74));
      f0 = Fmuls(f13, Fabs(Fmuls(f11, f0)));
      if (!(f12 < f0)) {
        goto L5560;
      }
    L503C:
      schema::Vehicle(v).set_shift_timer(float(f7));
      goto L555C;
    }
    schema::Vehicle(v).set_shift_timer(float(f7));
    schema::Vehicle(v).set_unknown_2276(uint8_t(0));
    schema::Vehicle(v).set_clutch(float(f4));
    schema::Vehicle(v).set_unknown_2277(uint8_t(0));
  }
L4FC4:
  // The shift points: up at f9 ([+2632 + 4 gear]), down below f11.
  r7 = schema::Vehicle(v).gear();
  f9 = f7;
  f11 = rdata::Float(0x82002A70);
  if (r7 > 0) {
    f9 = lfs_vehicle(v + 4 * uint32_t(r7 + 658));
    f13 = lfs_vehicle(v + 4 * uint32_t(r7 + 657));
    f11 = Fmuls(f13, rdata::Float(0x82001070));
  }
  // The driven wheels' mean spin (f12) and mean slip (f0, of those whose
  // +268 isn't the float at 0x82001BE0).
  r5 = schema::Vehicle(v).drive_type();
  r8 = 0;
  f8 = rdata::Float(0x82001BE4);
  if (r5 < 1) {
    f13 = Fadds(double(HWheel(Wheel(v, 1))->spin), double(HWheel(Wheel(v, 0))->spin));
    f0 = f7;
    f10 = rdata::Float(0x82001BE0);
    f12 = Fmuls(f13, f8);
    for (uint32_t w = 0; w < 2; w++) {
      f13 = double(HWheel(Wheel(v, w))->slip_long);
      if (!(f13 == f10)) {
        f0 = Fadds(f13, f0);
        r8++;
      }
    }
    if (r8 == 0) {
      goto L51F8;
    }
    f0 = Fdivs(f0, StackIntegerFloat(int32_t(r8)));
  } else if (r5 == 1) {
    f13 = Fadds(double(HWheel(Wheel(v, 3))->spin), double(HWheel(Wheel(v, 2))->spin));
    f0 = f7;
    f10 = rdata::Float(0x82001BE0);
    f12 = Fmuls(f13, f8);
    for (uint32_t w = 2; w < 4; w++) {
      f13 = double(HWheel(Wheel(v, w))->slip_long);
      if (!(f13 == f10)) {
        f0 = Fadds(f13, f0);
        r8++;
      }
    }
    if (r8 == 0) {
      goto L51F8;
    }
    f0 = Fdivs(f0, StackIntegerFloat(int32_t(r8)));
  } else {
    f12 = double(HWheel(Wheel(v, 2))->spin);
    f0 = Fadds(double(HWheel(Wheel(v, 3))->spin), f12);
    f12 = double(HWheel(Wheel(v, 1))->spin);
    f10 = double(HWheel(Wheel(v, 0))->spin);
    f13 = f7;
    f0 = Fadds(f0, f12);
    f12 = Fadds(f0, f10);
    f0 = rdata::Float(0x82002968);
    f10 = rdata::Float(0x82001BE0);
    f12 = Fmuls(f12, f0);
    for (uint32_t w = 0; w < 4; w++) {
      f0 = double(HWheel(Wheel(v, w))->slip_long);
      if (!(f0 == f10)) {
        f13 = Fadds(f0, f13);
        r8++;
      }
    }
    if (r8 == 0) {
      goto L51F8;
    }
    f0 = Fdivs(f13, StackIntegerFloat(int32_t(r8)));
  }
  goto L51FC;
L51F8:
  f0 = f4;
L51FC:
  // The speed's own shifts (with r4 clear): r9 up, r10 down.
  r9 = 0;
  r10 = 0;
  r8 = 0;
  if (r7 > 0 && schema::Vehicle(v).unknown_2286() == 0) {
    r10 = r4;
    r11 = 0;
    if (r10 == 0 && f12 > f9 && double(schema::Vehicle(v).clutch()) == f4 && f0 < rdata::Float(0x82001FBC)) {
      r11 = 1;
    }
    r9 = r11;
    r11 = 0;
    if (r10 == 0 && f12 < f11 && double(schema::Vehicle(v).clutch()) == f4) {
      r11 = 1;
    }
    r10 = r11;
  }
  // The clutch: out while braking near idle on a request, else ramped in.
  f12 = rdata::Float(0x82002204);
  if (!(f6 == f7) && r7 > 1 &&
      !(double(schema::Vehicle(v).rpm()) > Fmuls(lfs_data(data_view.idle_rpm_address()), rdata::Float(0x820021E8))) &&
      (r4 != 0 || schema::Vehicle(v).unknown_2286() != 0)) {
    schema::Vehicle(v).set_clutch(float(f7));
  } else {
    f0 = Fadds(double(schema::Vehicle(v).clutch()), f12);
    schema::Vehicle(v).set_clutch(float(f0));
    if (!(f0 < f4)) {
      schema::Vehicle(v).set_clutch(float(f4));
    }
  }
  if (r9 != 0 || (schema::Vehicle(v).shift_up_request() != 0 && r7 > 0)) {
    goto L5438;
  }
  if (r10 != 0 || (schema::Vehicle(v).shift_down_request() != 0 && r7 > 1)) {
    goto L5430;
  }
  if (!(f6 == f7) && !(double(schema::Vehicle(v).throttle()) == f7)) {
    if (r7 != 0) {
      goto L5390;
    }
    schema::Vehicle(v).set_clutch(float(f7));
    goto L5460;
  }
  if (r7 != 0 || double(schema::Vehicle(v).throttle()) == f7) {
    goto L5390;
  }
  // Pulling away from neutral.
  h->unknown_2260 = std::bit_cast<uint32_t>(float(f7));  // stfs into a u32 field: its bits
  schema::Vehicle(v).set_gear_previous(int32_t(0));
  schema::Vehicle(v).set_gear(int32_t(1));
  f13 = Fmuls(lfs_data(data_view.rev_limit_normalized_address()), f8);
  r8 = 1;
  if (double(schema::Vehicle(v).rpm()) > f13) {
    schema::Vehicle(v).set_unknown_2277(uint8_t(1));
    schema::Vehicle(v).set_unknown_2276(uint8_t(0));
  } else {
    schema::Vehicle(v).set_unknown_2277(uint8_t(0));
    schema::Vehicle(v).set_unknown_2276(uint8_t(1));
  }
  goto L5464;
L5390:
  // Reverse, neutral.
  f13 = double(h->ground_velocity_x);
  if ((f13 < f4 || r7 == 0) && !(f5 == f7)) {
    if (r7 == -1) {
      goto L5464;
    }
    schema::Vehicle(v).set_gear(-1);
    goto L5458;
  }
  if (double(schema::Vehicle(v).clutch()) == f4 && r7 != 0) {
    f0 = Fmuls(lfs_data(data_view.idle_rpm_address()), rdata::Float(0x820027A8));
    if (double(schema::Vehicle(v).rpm()) < f0 &&
        (double(schema::Vehicle(v).throttle()) == f7 || (r7 == -1 && f5 == f7))) {
      schema::Vehicle(v).set_gear(int32_t(0));
      goto L5458;
    }
  }
  if (!(f13 < f10) || r7 != 1) {
    goto L5464;
  }
  schema::Vehicle(v).set_gear_previous(int32_t(1));
  schema::Vehicle(v).set_gear(int32_t(0));
  goto L545C;
L5430:
  r10 = uint32_t(r7 - 1);
  goto L5448;
L5438:
  if (!(r7 < int32_t(HCarData(data_view.address)->gear_count))) {
    goto L5464;
  }
  r10 = uint32_t(r7 + 1);
L5448:
  schema::Vehicle(v).set_gear(int32_t(r10));
  h->unknown_2272 = rdata::Bits(0x82002208);  // a u32 field: the word's bits
L5458:
  schema::Vehicle(v).set_gear_previous(int32_t(uint32_t(r7)));
L545C:
  r8 = 1;
L5460:
  h->unknown_2260 = std::bit_cast<uint32_t>(float(f7));  // stfs into a u32 field: its bits
L5464:
  if (r8 == 1) {
    // A shift: the timer and the car data's rate, then the gear values.
    const uint32_t up = schema::Vehicle(v).unknown_2276();
    if (up != 0 || schema::Vehicle(v).unknown_2277() != 0) {
      if (up != 0 && uint32_t(schema::Vehicle(v).gear_previous()) == 0) {
        f0 = rdata::Float(0x8200296C);
      } else {
        f0 = lfs_data(data_view.shift_times_address());
      }
      schema::Vehicle(v).set_shift_timer(float(f0));
      stfs_data(data_view.shift_rates_address(), Fdivs(f4, f0));
    } else {
      const uint32_t gear = uint32_t(schema::Vehicle(v).gear());
      schema::Vehicle(v).set_clutch(float(f7));
      if (gear == 0) {
        schema::Vehicle(v).set_shift_timer(float(f7));
      } else {
        const uint32_t old = uint32_t(schema::Vehicle(v).gear_previous());
        f0 = lfs_data(e + 4 * (old + 91));
        SetHBits(h->shift_timer, CarDataWord(cd, data_view.address, e + 4 * (old + 91) - data_view.address));
        stfs_data(e + 4 * (old + 100), Fdivs(f4, f0));
      }
    }
    VehicleSetGearValues(v);
    schema::Vehicle(v).set_unknown_2281(uint8_t(1));
    schema::Vehicle(v).set_unknown_2282(uint8_t(1));
    goto L5560;
  }
  if (r5 == 0 || schema::Vehicle(v).gear() <= 0) {
    goto L5560;
  }
  if (double(schema::Vehicle(v).handbrake()) > f7 && double(schema::Vehicle(v).throttle()) == f7) {
    goto L4F44;
  }
  f0 = Fadds(double(schema::Vehicle(v).clutch()), f12);
  schema::Vehicle(v).set_clutch(float(f0));
  if (f0 < f4) {
    goto L5560;
  }
L555C:
  schema::Vehicle(v).set_clutch(float(f4));
  goto L5560;
L4F44:
  schema::Vehicle(v).set_clutch(float(f7));
L5560:
  schema::Vehicle(v).set_shift_down_request(uint8_t(0));
  schema::Vehicle(v).set_shift_up_request(uint8_t(0));
  schema::Vehicle(v).set_unknown_2286(uint8_t(0));
}

void VehicleShiftGears(uint32_t vehicle, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B6430 Vehicle::ShiftGears");
  const uint32_t v = vehicle;
  uint32_t manual = 0;
  if (int32_t(HCarData(CarData(v))->gear_count) != 1 &&
      schema::Vehicle(v).automatic() == 0) {
    manual = 1;
  }
  VehicleUpdateGearbox(v, manual, frame - 112);
  const double sign = schema::Vehicle(v).gear() == -1 ? rdata::Float(0x82001BE0)
                                                                     : kOneValue;
  schema::Vehicle(v).set_direction(float(sign));
}

}  // namespace car_physics
