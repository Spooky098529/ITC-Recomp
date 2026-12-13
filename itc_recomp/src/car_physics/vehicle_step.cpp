// The vehicle's physics step's helpers (docs/functions/car-physics.md): see
// car_physics.h. Wheel w's 368-byte record is at vehicle + 416 + 368 w.

#include "car_physics/car_physics.h"
#include "car_physics/vehicle_host.h"

#include "car_physics/float_ops.h"

#include "base/log.h"
#include "c_runtime/math.h"
#include "schema/car_physics.h"
#include "vehicle_accessors/vectors.h"
#include "vehicle_accessors/vehicle_accessors.h"

#include <climits>
#include <cmath>

#include <simde/x86/sse2.h>

namespace car_physics {

using namespace ops;
namespace vl = vector_library;
namespace va = vehicle_accessors;

namespace {

constexpr uint32_t kWheelBytes = 368;

// The .rdata floats the step reads (RdataFloat: the word's bits, nothing
// writes .rdata), by their image addresses.
constexpr double kHalfValue = RdataFloat(0x3F000000u);         // [0x82001BE4] 0.5
constexpr double kMinusOneValue = RdataFloat(0xBF800000u);     // [0x82001BE0] -1.0
constexpr double kRollingScale = RdataFloat(0x3C75C28Fu);      // [0x82002A18] 0.015
constexpr double kWrapLow = RdataFloat(0xC0490FDBu);           // [0x820029C4] -pi
constexpr double kWrapHigh = RdataFloat(0x40490FDBu);          // [0x82002240] pi
constexpr double kTurn = RdataFloat(0x40C90FDBu);              // [0x82001FA8] 2 pi
constexpr double kPerTurn = RdataFloat(0x3E22F983u);           // [0x82001FA4] 1 / (2 pi)
constexpr double kLowSlope = RdataFloat(0xBD03126Fu);          // [0x820029C0] -0.032
constexpr double kLowLimit = RdataFloat(0xBF051EB8u);          // [0x820029BC] -0.52
constexpr double kHighSlope = RdataFloat(0x3D03126Fu);         // [0x820029B8] 0.032
constexpr double kHighLimit = RdataFloat(0x3F051EB8u);         // [0x820029B4] 0.52
constexpr double kKmhPerMs = RdataFloat(0x40666666u);          // [0x820029E0] 3.6
constexpr double kAntiLockSpeed = RdataFloat(0x41200000u);     // [0x82001FD8] 10.0
constexpr double kCurveSegments = RdataFloat(0x42000000u);     // [0x820029CC] 32.0
constexpr double kTractionScale = RdataFloat(0x3F666666u);     // [0x82002A2C] 0.9

uint32_t Wheel(uint32_t vehicle, uint32_t w) {
  return vehicle + 416 + kWheelBytes * w;
}

uint32_t CarData(uint32_t vehicle) {
  return schema::Vehicle(vehicle).car_data().address;
}

// The surface record of wheel w (its kind the word +176): [vehicle + 4
// (kind + 667)] for the front wheels, + 699 for the rear (32-bit
// arithmetic, as the original); 0 when byte +2664 is clear (none looked up).
uint32_t SurfaceRecord(uint32_t vehicle, uint32_t w, bool* looked_up) {
  *looked_up = schema::Vehicle(vehicle).surfaces_on() != 0;
  if (!*looked_up) {
    return 0;
  }
  const uint32_t kind = HWheel(Wheel(vehicle, w))->surface;
  const uint32_t index = kind + (w == 0 || w == 1 ? 667 : 699);
  return vector_library::LoadWord(vehicle + (index << 2));
}

// The surface getters' shared steps: f1 = the default (an .rdata
// constant's bits), then the record's float at `field` when there is one;
// its word stored at wheel + `out` when `out` (an lfs then stfs: its bits).
// The record's word read once (the original reads it again after the store
// to the wheel, which is the vehicle's, not the record's).
double SurfaceValue(uint32_t vehicle, uint32_t w, uint32_t fallback_bits,
                    uint32_t field, uint32_t out) {
  uint32_t bits = fallback_bits;
  bool looked_up = false;
  const uint32_t record = SurfaceRecord(vehicle, w, &looked_up);
  if (looked_up && record != 0) {
    bits = vl::LoadWord(record + field);
  }
  if (out) {
    StoreBits(Wheel(vehicle, w) + out, bits);
  }
  return double(std::bit_cast<float>(bits));
}

}  // namespace

uint32_t VehicleBeginStep(uint32_t vehicle, double dt) {
  ITC_NATIVE_RUNNING("sub_820AFAE8 Vehicle::BeginStep");
  const double rate = Fdivs(kOneValue, dt);
  schema::Vehicle(vehicle).set_dt(float(dt));
  schema::Vehicle(vehicle).set_inverse_dt(float(rate));
  for (uint32_t i = 0; i < 5; i++) {
    vl::Vec4Copy(schema::Vehicle(vehicle).wheel_accumulators_address() + 16 * i, kZeroVector);
  }
  StoreBits(schema::Vehicle(vehicle).unknown_2448_address(), kZeroBits);
  StoreBits(schema::Vehicle(vehicle).unknown_2452_address(), kZeroBits);
  for (uint32_t w = 0; w < 4; w++) {
    HAxle(vector_library::LoadWord(schema::Vehicle(vehicle).wheel_axles_address() + 4 * w))->locked = uint32_t(0);
  }
  schema::Vehicle(vehicle).set_step_count(uint32_t(schema::Vehicle(vehicle).step_count() + 1));
  return schema::Vehicle(vehicle).wheel_accumulators_address() + 64;
}

void VehicleWheelLoads(uint32_t vehicle) {
  ITC_NATIVE_RUNNING("sub_820AFD30 Vehicle::WheelLoads");
  if (schema::Vehicle(vehicle).wheels_on_ground() == 0) {
    for (uint32_t w = 0; w < 4; w++) {
      StoreBits(schema::VehicleWheel(Wheel(vehicle, w)).load_address(), kZeroBits);
    }
    return;
  }
  const double zero = kZeroValue;
  for (uint32_t w = 0; w < 4; w++) {
    const uint32_t wheel = Wheel(vehicle, w);
    if (HWheel(wheel)->on_ground == 0) {
      HWheel(wheel)->load = float(zero);
      continue;
    }
    // max(+8, 0.0), a NaN kept too (bge: not less than; the original's
    // second check never stores). Through the double, as the translated
    // code (a signaling NaN comes out quiet).
    const double load = double(HWheel(wheel)->suspension_force);
    if (!(load < zero)) {
      HWheel(wheel)->load = float(load);
    } else {
      HWheel(wheel)->load = float(zero);
    }
  }
}

double VehicleSurfaceValue(uint32_t vehicle, uint32_t w) {
  ITC_NATIVE_RUNNING("sub_820B0508 Vehicle::SurfaceValue");
  return SurfaceValue(vehicle, w, kZeroBits, 0, 0);
}

double VehicleSurfaceValue20(uint32_t vehicle, uint32_t w) {
  ITC_NATIVE_RUNNING("sub_820B0560 Vehicle::SurfaceValue20");
  return SurfaceValue(vehicle, w, kZeroBits, 20, 196);
}

double VehicleSurfaceValue12(uint32_t vehicle, uint32_t w) {
  ITC_NATIVE_RUNNING("sub_820B05B8 Vehicle::SurfaceValue12");
  return SurfaceValue(vehicle, w, kOneBits, 12, 184);
}

double VehicleSurfaceValue16(uint32_t vehicle, uint32_t w) {
  ITC_NATIVE_RUNNING("sub_820B0610 Vehicle::SurfaceValue16");
  return SurfaceValue(vehicle, w, kOneBits, 16, 188);
}

// The original's frame (+80 to +140) is host locals: no reader outside the
// function (its 16-byte temporaries are written and read here only).
uint32_t VehicleAccumulateTireForces(uint32_t vehicle, [[maybe_unused]] uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B0908 Vehicle::AccumulateTireForces");
  for (uint32_t w = 0; w < 4; w++) {
    vl::Vector t80, t96, t112, t128;
    const uint32_t wheel = Wheel(vehicle, w);
    const uint32_t accumulator = schema::Vehicle(vehicle).wheel_accumulators_address() + 16 * w;
    {
      const double dt = double(schema::Vehicle(vehicle).dt());
      const double time = double(schema::Vehicle(vehicle).substep_dt());
      const double k = Fdivs(time, dt);
      const double v284 = double(HWheel(wheel)->force_integral);
      const double v308 = double(HWheel(wheel)->longitudinal_force);
      const double v288 = double(HWheel(wheel)->force_integral_2);
      const double v304 = double(HWheel(wheel)->lateral_force);
      HWheel(wheel)->force_integral = float(Fmadds(k, v308, v284));
      const double time2 = double(schema::Vehicle(vehicle).substep_dt());
      const double dt2 = double(schema::Vehicle(vehicle).dt());
      const double k2 = Fdivs(time2, dt2);
      HWheel(wheel)->force_integral_2 = float(Fmadds(k2, v304, v288));
      // (+128 x +304 + +144 x +308) x k into the accumulator.
      vl::Vec4Scaled(t96, vl::LoadVector(schema::VehicleWheel(wheel).side_axis_address()), v304);
    }
    const double longitudinal = double(HWheel(wheel)->longitudinal_force);
    vl::Vec4Scaled(t112, vl::LoadVector(schema::VehicleWheel(wheel).forward_axis_address()), longitudinal);
    vl::Vec3Sum(t128, t112, t96);
    const double k = Fdivs(double(schema::Vehicle(vehicle).substep_dt()), double(schema::Vehicle(vehicle).dt()));
    vl::Vec4Scaled(t80, t128, k);
    // Vec3::AddTo on the vehicle's accumulator: its four words after Add
    // (x, y, z and w 1.0) stored back.
    vl::Vector sum = vl::LoadVector(accumulator);
    vl::Vec3AddTo(sum, t80);
    vl::StoreVector(accumulator, sum);
  }
  return schema::Vehicle(vehicle).wheel_accumulators_address() + 48;
}

void VehicleRollingResistance(uint32_t vehicle) {
  ITC_NATIVE_RUNNING("sub_820B2748 Vehicle::RollingResistance");
  if (schema::Vehicle(vehicle).wheels_on_ground() == 0) {
    return;
  }
  const double zero = kZeroValue;
  const double half = kHalfValue;
  const double scale = kRollingScale;
  for (uint32_t w = 0; w < 4; w++) {
    const uint32_t wheel = Wheel(vehicle, w);
    if (HWheel(wheel)->on_ground == 0) {
      continue;
    }
    const uint32_t spin_at = schema::VehicleWheel(wheel).spin_address();
    const double load = double(HWheel(wheel)->load);
    const uint32_t data = vector_library::LoadWord(schema::Vehicle(vehicle).wheel_axle_data_address() + 4 * w);
    double drag = Fmuls(load, scale);
    const uint32_t record = vector_library::LoadWord(schema::Vehicle(vehicle).wheel_axles_address() + 4 * w);
    double time = double(schema::Vehicle(vehicle).substep_dt());
    const double spin = Lfs(spin_at);
    const double radius = double(HCarDataAxle(data)->radius);
    double inertia = double(HAxle(record)->inertia);
    inertia = Fmuls(inertia, half);
    drag = Fmuls(radius, drag);
    time = Fdivs(time, inertia);
    drag = Fabs(drag);
    drag = Fmuls(time, drag);
    // The spin moves toward 0.0 by `drag`, not past it (the branches as
    // the original's: bge and ble are "not less" and "not greater", NaNs
    // taking them).
    if (!(spin < zero)) {
      if (!(spin > zero)) {
        continue;
      }
      const double moved = Fsubs(spin, drag);
      Stfs(spin_at, moved);
      if (moved < zero) {
        Stfs(spin_at, zero);
      }
    } else {
      const double moved = Fadds(spin, drag);
      Stfs(spin_at, moved);
      if (moved > zero) {
        Stfs(spin_at, zero);
      }
    }
  }
}

void VehicleTurnWheels(uint32_t vehicle, [[maybe_unused]] uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820AFDA8 Vehicle::TurnWheels");
  const double wrap_low = kWrapLow;
  const double wrap_high = kWrapHigh;
  const double turn = kTurn;
  const double per_turn = kPerTurn;
  const double low_slope = kLowSlope;
  const double low_limit = kLowLimit;
  const double high_slope = kHighSlope;
  const double high_limit = kHighLimit;
  for (uint32_t w = 0; w < 4; w++) {
    const uint32_t angle_at = schema::VehicleWheel(Wheel(vehicle, w)).angle_address();
    double d = Fmuls(Lfs(angle_at + 220), double(schema::Vehicle(vehicle).dt()));
    d = Fneg(d);
    // The step reshaped past the limits.
    if (d > high_limit) {
      d = Fnmsubs(d, high_slope, high_limit);
    } else if (d < low_limit) {
      d = Fmsubs(d, low_slope, high_limit);
    }
    double angle = Fadds(Lfs(angle_at), d);
    // Wrapped to a turn: angle - trunc(angle x per_turn) x turn (fctiwz;
    // the original's trip through its red zone, stfiwx at r1 - 32 and the
    // sign-extended doubleword at r1 - 24, held here: nothing reads those
    // words after it).
    const double scaled = Fmuls(angle, per_turn);
    int32_t whole;
    if (std::isnan(scaled)) {
      whole = INT32_MIN;
    } else if (scaled >= double(INT_MAX)) {
      whole = INT_MAX;
    } else {
      whole = simde_mm_cvttsd_si32(simde_mm_set_sd(scaled));
    }
    const double turns = double(float(double(whole)));
    angle = Fnmsubs(turns, turn, angle);
    Stfs(angle_at, angle);
    if (angle > wrap_high) {
      Stfs(angle_at, Fsubs(angle, turn));
    } else if (angle < wrap_low) {
      Stfs(angle_at, Fadds(angle, turn));
    }
  }
}

void VehicleBrakeTorques(uint32_t vehicle) {
  ITC_NATIVE_RUNNING("sub_820B0838 Vehicle::BrakeTorques");
  for (uint32_t w = 0; w < 4; w++) {
    const uint32_t wheel = Wheel(vehicle, w);
    StoreBits(schema::VehicleWheel(wheel).brake_force_address(), kZeroBits);
    StoreBits(schema::VehicleWheel(wheel).brake_share_address(), kZeroBits);
    StoreBits(schema::VehicleWheel(wheel).brake_torque_address(), kZeroBits);
  }
  const double handbrake = double(schema::Vehicle(vehicle).handbrake());
  const double brake = double(schema::Vehicle(vehicle).brake());
  if (Fadds(brake, handbrake) == kZeroValue) {
    return;
  }
  const uint32_t data = CarData(vehicle);
  double front = Fmuls(double(HCarDataAxle(schema::CarData(data).front_axle_address())->unknown_128), double(HCarData(data)->front_brake));
  const double rear_scale = double(HCarDataAxle(schema::CarData(data).rear_axle_address())->unknown_128);
  double rear_handbrake = Fmuls(double(HCarData(data)->unknown_272), rear_scale);
  const double rear = Fmuls(double(HCarData(data)->rear_brake), rear_scale);
  rear_handbrake = Fmuls(rear_handbrake, handbrake);
  for (uint32_t w = 0; w < 4; w++) {
    const uint32_t wheel = Wheel(vehicle, w);
    const double x = double(schema::Vehicle(vehicle).brake_efficiency());
    double torque;
    if (w >= 2) {
      torque = Fmuls(double(HWheel(wheel)->brake), x);
      const double braking = Fmuls(torque, rear);
      torque = Fadds(braking, rear_handbrake);
      HWheel(wheel)->brake_share = float(Fdivs(braking, torque));
    } else {
      torque = Fmuls(double(HWheel(wheel)->brake), x);
      StoreBits(schema::VehicleWheel(wheel).brake_share_address(), kOneBits);
      torque = Fmuls(torque, front);
    }
    HWheel(wheel)->brake_torque = float(torque);
  }
}

void VehicleAntiLock(uint32_t vehicle) {
  ITC_NATIVE_RUNNING("sub_820B0718 Vehicle::AntiLock");
  schema::Vehicle(vehicle).set_abs_active(uint8_t(0));
  for (uint32_t w = 0; w < 4; w++) {
    CopyWord(schema::Vehicle(vehicle).brake_address(), schema::VehicleWheel(Wheel(vehicle, w)).brake_address());
  }
  if (schema::Vehicle(vehicle).abs() == 0) {
    return;
  }
  const double kmh = Fmuls(double(schema::Vehicle(vehicle).speed()), kKmhPerMs);
  if (kmh < kAntiLockSpeed) {
    return;
  }
  const double zero = kZeroValue;
  if (!(double(schema::Vehicle(vehicle).brake()) > zero)) {
    return;
  }
  const double one = kOneValue;
  for (uint32_t w = 0; w < 4; w++) {
    const uint32_t wheel = Wheel(vehicle, w);
    if (HWheel(wheel)->on_ground == 0) {
      continue;
    }
    const double grip = Lfs(vehicle + (w == 0 || w == 1 ? 2000 : 2128));
    const double limit = Fsubs(one, grip);
    const double slip = double(HWheel(wheel)->slip_long);
    bool release = false;
    if (slip < zero) {
      const double slip2 = Fmuls(slip, slip);
      const double other = double(HWheel(wheel)->slip_side);
      const double length = double(vl::Sqrtf(Fmadds(other, other, slip2)));
      release = length > limit;
    }
    if (release) {
      // The brake released on this wheel, counted.
      HWheel(wheel)->brake = float(zero);
      HWheel(wheel)->abs_count = uint32_t(HWheel(wheel)->abs_count + 1);
    } else {
      CopyWord(schema::Vehicle(vehicle).brake_address(), schema::VehicleWheel(wheel).brake_address());
    }
  }
}

// The original's frame temporaries (+80 to +172) are host locals but +112,
// the torque handed to RigidBody::AddTorqueAt by address (its four words as
// the original leaves them there).
uint32_t VehicleSuspensionTorques(uint32_t vehicle, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820AFBD8 Vehicle::SuspensionTorques");
  const uint32_t f = frame;
  const double zero = kZeroValue;
  // +80: (0.0, 1.0, 0.0, 0.0), the .rdata constants' bits.
  const vl::Vector unit_y{std::bit_cast<float>(kZeroBits), std::bit_cast<float>(kOneBits),
                          std::bit_cast<float>(kZeroBits), std::bit_cast<float>(kZeroBits)};
  uint32_t r3 = vehicle;
  for (uint32_t w = 0; w < 4; w++) {
    const uint32_t wheel = Wheel(vehicle, w);
    if (HWheel(wheel)->on_ground == 0) {
      continue;
    }
    double v = double(HWheel(wheel)->force_integral);
    if (w >= 2) {
      const uint32_t data = CarData(vehicle);
      const double k = Lfs(data + (!(v < zero) ? 1828 : 1824));
      v = Fmuls(k, v);
    } else {
      const double along = double(vl::Vec3DotOf(schema::Vehicle(vehicle).ground_forward_address(), schema::VehicleWheel(wheel).forward_axis_address()));
      const double t = Fmuls(along, v);
      const uint32_t data = CarData(vehicle);
      v = Fneg(Fmuls(t, Lfs(schema::CarData(data).load_transfer_address())));
    }
    vl::Vector t96;
    vl::Vec4Scaled(t96, vl::LoadVector(schema::Vehicle(vehicle).ground_up_address()), v);
    // Vec3::AddTo on the vehicle's accumulator: its four words after Add
    // (x, y, z and w 1.0) stored back.
    const uint32_t accumulator = schema::Vehicle(vehicle).wheel_accumulators_address() + 16 * w;
    vl::Vector sum = vl::LoadVector(accumulator);
    vl::Vec3AddTo(sum, t96);
    vl::StoreVector(accumulator, sum);
    const double moved = Fadds(double(HWheel(wheel)->suspension_force), v);
    HWheel(wheel)->suspension_force = float(moved);
    vl::Vector t128, t144, t160, t112;
    vl::Vec4Scaled(t128, unit_y, moved);
    // The wheel's ground normal read once (the original reads it twice;
    // nothing writes it between).
    const vl::Vector normal = vl::LoadVector(schema::VehicleWheel(wheel).ground_normal_address());
    const double up = double(vl::Vec3DotOf(normal, t128));
    vl::Vec4Scaled(t144, normal, up);
    vl::Vec4Scaled(t160, unit_y, double(HWheel(wheel)->suspension_force));
    vl::Vec3Difference(t112, t160, t144);
    vl::StoreVector(f + 112, t112);
    const uint32_t body = schema::Vehicle(vehicle).body().address;
    va::RigidBodyAddTorqueAt(body, f + 112, schema::VehicleWheel(wheel).contact_point_address());
    r3 = schema::RigidBody(body).torque_address();
  }
  return r3;
}

double VehicleEngineTorque(uint32_t vehicle, double x, [[maybe_unused]] uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B00C8 Vehicle::EngineTorque");
  const schema::CarData engine_data(CarData(vehicle));
  const uint32_t engine = engine_data.gear_count_address();
  const double one = kOneValue;
  if (!(x < one)) {
    return kZeroValue;
  }
  const double floor = Lfs(engine_data.idle_rpm_address());
  if (!(x > floor)) {
    x = floor;
  }
  // The curve's segment: fctidz, its low word (the original's stfiwx at
  // r1 - 16 and reload, held here: nothing reads its red zone's words
  // after it), less 1, as the translated code (64-bit registers).
  double t = Fmuls(x, kCurveSegments);
  int64_t whole;
  if (std::isnan(t)) {
    whole = INT64_MIN;
  } else if (t > double(LLONG_MAX)) {
    whole = LLONG_MAX;
  } else {
    whole = simde_mm_cvttsd_si64(simde_mm_set_sd(t));
  }
  const uint64_t i = uint64_t(uint32_t(whole)) - 1;
  double torque;
  if (uint32_t(i) == 32) {
    torque = Lfs(engine_data.torque_address());
  } else {
    t = Fsubs(t, one);
    const double zero = kZeroValue;
    if (t < zero) {
      t = zero;
    }
    const uint64_t low = i & 0xFFFFFFFFu;
    const uint32_t upper_at = uint32_t(i + 7) << 2;
    const uint32_t lower_at = uint32_t(i + 6) << 2;
    const double upper = Lfs(upper_at + engine);
    const double lower = Lfs(lower_at + engine);
    const double segment = double(float(double(int64_t(low))));
    const double fraction = Fsubs(t, segment);
    const double rest = Fsubs(one, fraction);
    torque = Fmadds(lower, rest, Fmuls(upper, fraction));
  }
  const double scale = Fmuls(double(schema::Vehicle(vehicle).turbo_torque_factor()), Lfs(engine_data.torque_copy_address()));
  return Fmuls(scale, torque);
}

double TireMagicFormula(uint32_t coefficients, double x) {
  ITC_NATIVE_RUNNING("sub_820B09C8 Tire::MagicFormula");
  // The four coefficients found once (the image's data), each read where
  // the original reads it.
  const vl::GuestWords c(coefficients, 16);
  double a = c_runtime::Atan(Fmuls(double(c.F(0)), x));
  const double e = double(c.F(12));
  const double b = double(c.F(0));
  const double atan_bx = double(float(a));
  const double one_less_e = Fsubs(kOneValue, e);
  const double e_over_b = Fdivs(e, b);
  const double term = Fmuls(one_less_e, x);
  const double inner = Fmadds(e_over_b, atan_bx, term);
  a = c_runtime::Atan(Fmuls(inner, b));
  const double atan_inner = double(float(a));
  const double s = c_runtime::Sin(Fmuls(double(c.F(4)), atan_inner));
  return Fmuls(double(c.F(8)), double(float(s)));
}

void VehicleSetGearValues(uint32_t vehicle) {
  ITC_NATIVE_RUNNING("sub_820B3C90 Vehicle::SetGearValues");
  uint32_t gear = uint32_t(schema::Vehicle(vehicle).gear());
  if (gear == 0xFFFFFFFFu) {
    gear = 0;
  } else if (gear == 0) {
    gear = 1;
  }
  const uint32_t gearbox = schema::CarData(CarData(vehicle)).gear_count_address();
  const double clutch = double(schema::Vehicle(vehicle).unknown_2328());
  const double sum = Fadds(double(schema::Vehicle(vehicle).axle_radius()), clutch);
  const double final_drive = Lfs(gearbox + 332);
  const double ratio = Fmuls(Lfs((uint32_t(gear + 74) << 2) + gearbox), final_drive);
  CopyWord(schema::Vehicle(vehicle).unknown_2328_address(), schema::Vehicle(vehicle).unknown_2324_address());
  StoreBits(schema::Vehicle(vehicle).unknown_2320_address(), kZeroBits);
  schema::Vehicle(vehicle).set_unknown_2312(float(sum));
  schema::Vehicle(vehicle).set_total_ratio(float(Fabs(ratio)));
  const double value = Lfs((uint32_t(gear + 58) << 2) + gearbox);
  schema::Vehicle(vehicle).set_gear_value(float(Fmuls(value, Lfs(gearbox + 276))));
}

double VehicleAxleReactionTorque(uint32_t vehicle, uint32_t first) {
  ITC_NATIVE_RUNNING("sub_820B3130 Vehicle::AxleReactionTorque");
  const double zero = kZeroValue;
  const uint32_t data = vector_library::LoadWord(vehicle + (uint32_t(first + 540) << 2));
  double sum = zero;
  if (first >= first + 2) {
    return sum;
  }
  const double minus_one = kMinusOneValue;
  const double plus_one = kOneValue;
  for (uint32_t w = first; w < first + 2; w++) {
    const uint32_t spin_at = vehicle + kWheelBytes * w + 664;
    const double spin = Lfs(spin_at);
    const double brake = Fabs(Lfs(spin_at + 52));
    double sign;
    if (spin == zero) {
      sign = zero;
    } else if (spin > zero) {
      sign = minus_one;
    } else {
      sign = plus_one;
    }
    double torque = Fmsubs(sign, brake, Lfs(spin_at + 60));
    torque = Fmuls(torque, double(HCarDataAxle(data)->radius));
    Stfs(spin_at + 104, torque);
    sum = Fadds(torque, sum);
  }
  return sum;
}

void VehicleUpdateFreeAxle(uint32_t vehicle, uint32_t first) {
  ITC_NATIVE_RUNNING("sub_820B3010 Vehicle::UpdateFreeAxle");
  const uint32_t record = vector_library::LoadWord(vehicle + (uint32_t(first + 536) << 2));
  const uint32_t data = vector_library::LoadWord(vehicle + (uint32_t(first + 540) << 2));
  const double radius = double(HCarDataAxle(data)->radius);
  const double inertia = Fmuls(double(HAxle(record)->inertia), kHalfValue);
  if (first >= first + 2) {
    return;
  }
  const double inverse = Fdivs(kOneValue, inertia);
  const double zero = kZeroValue;
  for (uint32_t w = first; w < first + 2; w++) {
    const uint32_t spin_at = vehicle + kWheelBytes * w + 664;
    // The tire's torque (+308 x radius) turns the wheel.
    double drive = Fmuls(Lfs(spin_at + 60), radius);
    const double brake = Fabs(Lfs(spin_at + 52));
    const double time = double(schema::Vehicle(vehicle).substep_dt());
    const double spin0 = Lfs(spin_at);
    drive = Fneg(drive);
    drive = Fmuls(drive, inverse);
    const double spun = Fmadds(drive, time, spin0);
    Stfs(spin_at, spun);
    // The brake slows it toward 0.0, not past it (the branches as the
    // original's: ble and bge are "not greater" and "not less").
    double braking = Fmuls(brake, radius);
    braking = Fmuls(braking, double(schema::Vehicle(vehicle).substep_dt()));
    braking = Fmuls(braking, inverse);
    bool stop = false;
    double moved = spun;
    if (spun > zero) {
      if (spun > braking) {
        moved = Fsubs(spun, braking);
      } else {
        stop = true;
      }
    } else if (!(spun < zero)) {
      stop = true;
    } else if (!(spun < Fneg(braking))) {
      stop = true;
    } else {
      moved = Fadds(spun, braking);
    }
    if (stop) {
      Stfs(spin_at, zero);
    } else {
      Stfs(spin_at, moved);
    }
    const double spin = Lfs(spin_at);
    Stfs(spin_at + 4, Fmuls(spin, inertia));
    if (brake > zero) {
      // +212 = |the brake's change of spin x inertia / radius x +216|.
      double t = Fsubs(spin, spun);
      const double time2 = double(schema::Vehicle(vehicle).substep_dt());
      const double share = Lfs(spin_at - 32);
      t = Fdivs(t, time2);
      t = Fmuls(t, inertia);
      t = Fdivs(t, radius);
      t = Fmuls(t, share);
      Stfs(spin_at - 36, Fabs(t));
    }
  }
}

namespace {

// sub_820B3E08's, sub_820B3E38's and sub_820B3E68's steps: the value
// clamped to [0.0, 1.0] (a NaN kept) into `field`, and returned in f1.
double ClampInto(uint32_t vehicle, double value, uint32_t field) {
  const double zero = kZeroValue;
  if (value < zero) {
    value = zero;
  } else {
    const double one = kOneValue;
    if (value > one) {
      value = one;
    }
  }
  Stfs(vehicle + field, value);
  return value;
}

}  // namespace

double VehicleSetBrake(uint32_t vehicle, double value) {
  ITC_NATIVE_RUNNING("sub_820B3E08 Vehicle::SetBrake");
  return ClampInto(vehicle, value, 292);
}

double VehicleSetHandbrake(uint32_t vehicle, double value) {
  ITC_NATIVE_RUNNING("sub_820B3E38 Vehicle::SetHandbrake");
  return ClampInto(vehicle, value, 296);
}

double VehicleSetThrottle(uint32_t vehicle, double value) {
  ITC_NATIVE_RUNNING("sub_820B3E68 Vehicle::SetThrottle");
  return ClampInto(vehicle, value, 284);
}

namespace {

// sub_820B0478's and sub_820B04C0's steps: `field` ramps up by the car
// data's `rate` x time while `on`, to 1.0; else 0.0.
void Ramp(uint32_t vehicle, uint32_t on, double time, uint32_t field,
          uint32_t rate) {
  if ((on & 0xFF) == 0) {
    StoreBits(vehicle + field, kZeroBits);
    return;
  }
  const uint32_t data = CarData(vehicle);
  const double current = Lfs(vehicle + field);
  const double value = Fmadds(Lfs(data + rate), time, current);
  Stfs(vehicle + field, value);
  if (value > kOneValue) {
    StoreBits(vehicle + field, kOneBits);
  }
}

}  // namespace

void VehicleRampReverseThrottle(uint32_t vehicle, uint32_t on, double time) {
  ITC_NATIVE_RUNNING("sub_820B0478 Vehicle::RampReverseThrottle");
  Ramp(vehicle, on, time, 288, 1264);
}

void VehicleRampHandbrake(uint32_t vehicle, uint32_t on, double time) {
  ITC_NATIVE_RUNNING("sub_820B04C0 Vehicle::RampHandbrake");
  Ramp(vehicle, on, time, 296, 128);
}

void VehicleRampBrake(uint32_t vehicle, uint32_t on, double time) {
  ITC_NATIVE_RUNNING("sub_820B03E0 Vehicle::RampBrake");
  Ramp(vehicle, on, time, 292, 128);
}

void VehicleRampThrottle(uint32_t vehicle, uint32_t on, double time) {
  ITC_NATIVE_RUNNING("sub_820B0428 Vehicle::RampThrottle");
  // Off, or in reverse (+2252 below 0): 0.0.
  if ((on & 0xFF) == 0 || schema::Vehicle(vehicle).gear() < 0) {
    StoreBits(vehicle + 284, kZeroBits);
    return;
  }
  Ramp(vehicle, on, time, 284, 1264);
}

void VehicleRequestShiftUp(uint32_t vehicle) {
  ITC_NATIVE_RUNNING("sub_820B0098 Vehicle::RequestShiftUp");
  schema::Vehicle(vehicle).set_shift_up_request(uint8_t(1));
}

void VehicleRequestShiftDown(uint32_t vehicle) {
  ITC_NATIVE_RUNNING("sub_820B00A8 Vehicle::RequestShiftDown");
  schema::Vehicle(vehicle).set_shift_down_request(uint8_t(1));
}

void VehicleRequest2286(uint32_t vehicle) {
  ITC_NATIVE_RUNNING("sub_820B00B8 Vehicle::Request2286");
  schema::Vehicle(vehicle).set_unknown_2286(uint8_t(1));
}

void VehicleSetValue2388(uint32_t vehicle, double value, uint32_t flag) {
  ITC_NATIVE_RUNNING("sub_820B3C20 Vehicle::SetValue2388");
  const double zero = kZeroValue;
  const double one = kOneValue;
  double clamped;
  if (!(value < zero)) {
    clamped = value > one ? one : value;
  } else {
    clamped = zero;
  }
  schema::Vehicle(vehicle).set_value2388(float(clamped));
  schema::Vehicle(vehicle).set_value2388_set(uint8_t(uint8_t(flag)));
  double rest = Fnmsubs(value, kTractionScale, one);
  if (rest < zero) {
    rest = zero;
  } else if (rest > one) {
    rest = one;
  }
  schema::Vehicle(vehicle).set_traction_limit(float(rest));
}

}  // namespace car_physics
