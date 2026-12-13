// The vehicle's physics step's updates (docs/functions/car-physics.md): see
// car_physics.h. Wheel w's 368-byte record is at vehicle + 416 + 368 w.

#include "car_physics/car_physics.h"

#include "car_physics/float_ops.h"
#include "car_physics/host_body.h"
#include "car_physics/vehicle_rdata.h"

#include "base/log.h"
#include "c_runtime/math.h"
#include "interpolation/blend_state.h"
#include "matrix_math/matrix_math.h"
#include "strings_and_font/steps.h"
#include "schema/car_physics.h"
#include "schema/vehicle_accessors.h"
#include "vehicle_accessors/vectors.h"
#include "vehicle_accessors/vehicle_accessors.h"

#include <bit>
#include <cstring>

namespace car_physics {

using namespace ops;
namespace vl = vector_library;
namespace mm = matrix_math;
namespace va = vehicle_accessors;
using G = schema::VehicleAccessorsGlobals;

namespace {

constexpr uint32_t kWheelBytes = 368;
// Vehicle::ApplyForces's tip limits (+16 . up below them: tipped), the up
// vector and 0.5.
constexpr uint32_t kTipUpright = 0x82002A34, kTipInAir = 0x82002A30, kTipDown = 0x82002A2C;
constexpr uint32_t kUp = 0x82638280;
constexpr uint32_t kHalfConstant = 0x82001BE4;

// VehicleWheel's fields by offset (schema/car_physics.h), for a wheel's
// record found once (vl::GuestWords).
constexpr uint32_t kWheelPosition = 80, kWheelSideAxis = 128, kWheelForwardAxis = 144;
constexpr uint32_t kWheelSpin = 248, kWheelSlipAngle = 260, kWheelSlipSide = 264,
                   kWheelSlipLong = 268, kWheelLoad = 280, kWheelLateralForce = 304,
                   kWheelLongitudinalForce = 308, kWheelForceLimit = 316,
                   kWheelLongitudinalForce2 = 332, kWheelSlipSpeed = 356;

// A 16-byte vector's four words read through GuestWords or HostWords (their
// bits).
template <typename Words>
vl::Vector TempVector(const Words& words, uint32_t at) {
  return {words.F(at), words.F(at + 4), words.F(at + 8), words.F(at + 12)};
}

uint32_t Wheel(uint32_t vehicle, uint32_t w) {
  return vehicle + 416 + kWheelBytes * w;
}

uint32_t CarData(uint32_t vehicle) {
  return schema::Vehicle(vehicle).car_data().address;
}

// fcfid then frsp of a 64-bit integer (the original's std to its stack and
// lfd back: a host value now, the dead stack words not written): the
// integer's float.
double IntegerFloat(int64_t value) {
  return double(float(double(value)));
}

// Matrix::MultiplyTranslation's steps from the vector's x, y, z words: the
// translation matrix (the identity's three rows, then x, y, z, 1.0: the
// vector unit's shuffles, the words' bits) built at `frame` + 112 and
// multiplied. The matrix stays there, in the 360's layout: interpolation
// notes the product by that operand's address. The original's z, y, x and
// 1.0 at +80 (read only to build the fourth row) are host values.
void MultiplyTranslationWords(uint32_t out, uint32_t m, uint32_t x, uint32_t y, uint32_t z,
                              uint32_t frame) {
  const uint32_t rows[16] = {kOneBits, 0, 0, 0, 0, kOneBits, 0, 0,
                             0, 0, kOneBits, 0, x, y, z, kOneBits};
  guest::StoreWords(frame + 112, 16, rows);
  mm::Multiply(out, m, frame + 112);
  interpolation::BlendState_OnMultiply(out, m, frame + 112, 0x820B0E00);
}

void RunMultiplyTranslation() {
  ITC_NATIVE_RUNNING("sub_820B0D68 Matrix::MultiplyTranslation");
}

}  // namespace

void MatrixCopyRows(uint32_t out, uint32_t in) {
  ITC_NATIVE_RUNNING("sub_820AFB78 Matrix::CopyRows");
  for (uint32_t row = 0; row < 64; row += 16) {
    vl::Vec4Copy(out + row, in + row);
  }
}

void MatrixMultiplyTranslation(uint32_t out, uint32_t m, uint32_t vector,
                               uint32_t frame) {
  RunMultiplyTranslation();
  // The vector's z, y, x (each an lfs then stfs: its bits). A vector in a
  // host object read as one range (it can't overlap this frame).
  uint32_t x, y, z;
  if (memory::IsHandle(vector) && !memory::StackBytes(vector, 12)) {
    uint32_t xyz[3];
    guest::LoadWords(vector, 3, xyz);
    x = xyz[0];
    y = xyz[1];
    z = xyz[2];
  } else {
    z = vl::LoadWord(schema::PhysicsVector(vector).z_address());
    y = vl::LoadWord(schema::PhysicsVector(vector).y_address());
    x = vl::LoadWord(schema::PhysicsVector(vector).x_address());
  }
  MultiplyTranslationWords(out, m, x, y, z, frame);
}

void MatrixMultiplyTranslation(uint32_t out, uint32_t m, const vl::Vector& vector,
                               uint32_t frame) {
  RunMultiplyTranslation();
  MultiplyTranslationWords(out, m, std::bit_cast<uint32_t>(vector.x),
                           std::bit_cast<uint32_t>(vector.y), std::bit_cast<uint32_t>(vector.z),
                           frame);
}

void VehicleTractionControl(uint32_t vehicle, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B1790 Vehicle::TractionControl");
  // The original's integer conversions through its stack (frame - 16) are
  // host values: nothing reads those words.
  (void)frame;
  const double throttle = double(schema::Vehicle(vehicle).throttle());
  schema::Vehicle(vehicle).set_traction_active(uint8_t(0));
  const double half = rdata::Float(0x82001BE4);
  // The driven pair: the rear when the front's share is below 0.5.
  const uint32_t first = double(schema::CarData(CarData(vehicle)).front_torque_share()) < half ? 2 : 0;
  const uint32_t a = Wheel(vehicle, first), b = Wheel(vehicle, first + 1);
  const double limit = double(schema::Vehicle(vehicle).traction_limit());
  const double slip = Fmuls(Fadds(double(schema::VehicleWheel(b).slip_long()), double(schema::VehicleWheel(a).slip_long())), half);
  const double spin = Fabs(Fadds(double(schema::VehicleWheel(b).spin()), double(schema::VehicleWheel(a).spin())));
  bool rising = false;
  if (slip > limit) {
    const double threshold = rdata::Float(0x82000D44);
    if (Fmuls(spin, half) > threshold) {
      rising = true;
      const int32_t count = int32_t(schema::Vehicle(vehicle).traction_counter() + 1);
      schema::Vehicle(vehicle).set_traction_counter(uint32_t(uint32_t(count)));
      // The count against the same threshold (as the original).
      if (IntegerFloat(count) > threshold) {
        schema::Vehicle(vehicle).set_traction_counter(uint32_t(30));
      }
    }
  }
  if (!rising) {
    const int32_t count = int32_t(schema::Vehicle(vehicle).traction_counter() - 1);
    schema::Vehicle(vehicle).set_traction_counter(uint32_t(uint32_t(count)));
    if (count < 0) {
      schema::Vehicle(vehicle).set_traction_counter(uint32_t(0));
    }
  }
  const double per = rdata::Float(0x820029EC);
  const int32_t count = int32_t(schema::Vehicle(vehicle).traction_counter());
  const double counted = IntegerFloat(count);
  const double one = kOneValue;
  const double rest = Fnmsubs(counted, per, one);
  const double zero = kZeroValue;
  double scale;
  if (rest < zero) {
    scale = zero;
  } else if (rest > one) {
    scale = one;
  } else {
    scale = rest;
  }
  const double cut = Fmuls(throttle, scale);
  schema::Vehicle(vehicle).set_throttle(float(cut));
  if (!(throttle == cut)) {
    schema::Vehicle(vehicle).set_traction_active(uint8_t(1));
  }
}

void VehicleUpdateTireGrip(uint32_t vehicle) {
  ITC_NATIVE_RUNNING("sub_820B1FB8 Vehicle::UpdateTireGrip");
  const double low = rdata::Float(0x82002A00);
  const double high = rdata::Float(0x8200296C);
  const double one = kOneValue;
  const double camber_scale = rdata::Float(0x82002808);
  const double zero = kZeroValue;
  for (uint32_t w = 0; w < 4; w++) {
    const uint32_t wheel = Wheel(vehicle, w);
    if (schema::VehicleWheel(wheel).on_ground() == 0) {
      schema::VehicleWheel(wheel).set_grip(float(zero));
      schema::VehicleWheel(wheel).set_force_limit(float(zero));
      continue;
    }
    const uint32_t record = guest::LoadU32(schema::Vehicle(vehicle).wheel_axles_address() + 4 * w);
    const uint32_t data = guest::LoadU32(schema::Vehicle(vehicle).wheel_axle_data_address() + 4 * w);
    const double surface = VehicleSurfaceValue12(vehicle, w);
    const double camber = Fadds(double(schema::Vehicle(vehicle).roll()), double(schema::VehicleWheel(wheel).camber()));
    const double rated = Fmuls(double(schema::CarDataAxle(data).unknown_140()), double(schema::CarDataAxle(data).unknown_144()));
    const double loss = Fabs(Fmuls(camber, camber_scale));
    double ratio = Fmuls(Fdivs(double(schema::VehicleWheel(wheel).load()), rated), high);
    const double kept = Fsubs(one, loss);
    if (ratio > high) {
      ratio = high;
    } else if (ratio < low) {
      ratio = low;
    }
    const double force = TireMagicFormula(0x82600D20, ratio);
    double grip = Fmuls(double(schema::CarDataAxle(data).unknown_148()), force);
    grip = Fmuls(grip, kept);
    grip = Fmuls(grip, surface);
    if (grip < zero) {
      grip = zero;
    }
    grip = Fmuls(double(schema::VehicleAxle(record).grip()), grip);
    schema::VehicleWheel(wheel).set_grip(float(grip));
    double limit = Fmuls(double(schema::CarDataAxle(data).unknown_140()), double(schema::CarDataAxle(data).unknown_144()));
    limit = Fmuls(limit, double(schema::Vehicle(vehicle).grip_scale()));
    schema::VehicleWheel(wheel).set_force_limit(float(Fmuls(limit, grip)));
  }
}

void VehicleUpdateEngineTorque(uint32_t vehicle, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B22D8 Vehicle::UpdateEngineTorque");
  const uint32_t data = CarData(vehicle);
  const int32_t gear = schema::Vehicle(vehicle).gear();
  const double limiter_rpm = double(schema::CarData(data).rev_limit_normalized());
  double throttle = Lfs(vehicle + (gear == -1 ? 288 : 284));
  const double zero = kZeroValue;
  // The rev limiter: its timer +2244 runs down, the throttle cut meanwhile;
  // set again at the limiter's rpm.
  const double timer = double(schema::Vehicle(vehicle).rev_limiter());
  if (timer > zero) {
    const double left = Fsubs(timer, double(schema::Vehicle(vehicle).dt()));
    schema::Vehicle(vehicle).set_rev_limiter(float(left));
    if (left < zero) {
      schema::Vehicle(vehicle).set_unknown_2248(uint8_t(0));
    }
    throttle = zero;
  } else if (!(double(schema::Vehicle(vehicle).rpm()) < limiter_rpm)) {
    StoreBits(schema::Vehicle(vehicle).rev_limiter_address(), rdata::Bits(0x82002204));
    schema::Vehicle(vehicle).set_unknown_2248(uint8_t(1));
  } else {
    schema::Vehicle(vehicle).set_rev_limiter(float(zero));
    schema::Vehicle(vehicle).set_unknown_2248(uint8_t(0));
  }
  // The clutch: no throttle while it's out, without the handbrake, between
  // gears.
  const double clutch = double(schema::Vehicle(vehicle).clutch());
  const double one = kOneValue;
  if (!(clutch == one) && double(schema::Vehicle(vehicle).handbrake()) == zero) {
    const int32_t next = schema::Vehicle(vehicle).gear_previous();
    if (next != 0 && gear != 0 && next < gear) {
      throttle = zero;
    }
  }
  const double rpm = double(schema::Vehicle(vehicle).rpm());
  schema::Vehicle(vehicle).set_throttle_used(float(throttle));
  const double curve = VehicleEngineTorque(vehicle, rpm, frame);
  const double peak = Fmuls(double(schema::CarData(data).engine_braking()), curve);
  double torque = Fmuls(double(schema::Vehicle(vehicle).torque_scale()), peak);
  torque = Fmuls(torque, throttle);
  if (schema::Vehicle(vehicle).nitrous_on() != 0) {
    // Nitrous above an rpm, while it lasts.
    const double from = Fmuls(double(schema::CarData(data).idle_rpm()), rdata::Float(0x820029D4));
    bool stop = false;
    if (!(from < rpm)) {
      stop = true;
    } else {
      const double left = double(schema::Vehicle(vehicle).nitrous_value());
      if (!(left == zero) && throttle > rdata::Float(0x82001BE4)) {
        const double boost = Fmuls(double(schema::Vehicle(vehicle).nitrous_factor()), throttle);
        const double rest = Fsubs(left, throttle);
        schema::Vehicle(vehicle).set_nitrous_value(float(rest));
        torque = Fmuls(boost, torque);
        if (!(rest > zero)) {
          schema::Vehicle(vehicle).set_nitrous_value(float(zero));
          stop = true;
        }
      }
    }
    if (stop) {
      schema::Vehicle(vehicle).set_nitrous_on(uint8_t(0));
    }
  }
  // Engine braking.
  const double off = Fsubs(one, throttle);
  const double idle = double(schema::CarData(data).idle_rpm());
  torque = Fmuls(double(schema::Vehicle(vehicle).oil_factor()), torque);
  const double above = Fsubs(rpm, idle);
  const double braking_scale = double(schema::CarData(data).engine_braking_2());
  const double range = Fsubs(limiter_rpm, idle);
  double braking = Fmuls(above, off);
  braking = Fmuls(braking, braking_scale);
  braking = Fmuls(braking, peak);
  const double net = Fsubs(torque, Fdivs(braking, range));
  schema::Vehicle(vehicle).set_engine_torque(float(net));
  schema::Vehicle(vehicle).set_engine_torque_2236(float(net));
  if (gear != 0 && !(clutch == zero)) {
    schema::Vehicle(vehicle).set_engine_torque_2236(float(net));
    if (gear != -1) {
      return;
    }
    schema::Vehicle(vehicle).set_engine_torque_2236(float(Fmuls(net, rdata::Float(0x82001BE0))));
    return;
  }
  schema::Vehicle(vehicle).set_engine_torque_2236(float(net));
}

void VehicleUpdateBrakeHeat(uint32_t vehicle) {
  ITC_NATIVE_RUNNING("sub_820B35C8 Vehicle::UpdateBrakeHeat");
  const double speed = double(schema::Vehicle(vehicle).speed());
  const double speed2 = Fmuls(speed, speed);
  const double dt = double(schema::Vehicle(vehicle).dt());
  const double by_speed = double(schema::CarPhysicsGlobals::brake_cooling_by_speed());
  const double cooling_base = Lfs(0x82600CD8);
  const double fade_max = rdata::Float(0x82002A0C);
  const double fade_rate = rdata::Float(0x82002208);
  const double zero = kZeroValue;
  const double cooling = Fmuls(Fmadds(speed2, by_speed, cooling_base), dt);
  const double ambient = rdata::Float(0x82002568);
  // The heat added: kept from one braking wheel to the next.
  double added = zero;
  for (uint32_t w = 0; w < 4; w++) {
    const uint32_t wheel = Wheel(vehicle, w);
    if (double(schema::Vehicle(vehicle).brake()) > zero) {
      const uint32_t data = CarData(vehicle);
      if (Lfs(data + (w < 2 ? 264 : 268)) > zero) {
        double heat = Fmuls(double(schema::VehicleWheel(wheel).spin()), double(schema::CarDataAxle(schema::CarData(data).front_axle_address()).radius()));
        heat = Fmuls(heat, double(schema::VehicleWheel(wheel).brake_force()));
        heat = Fmuls(heat, double(schema::Vehicle(vehicle).dt()));
        added = Fmuls(heat, Lfs(0x82600CD4));
      }
    }
    double t = Fadds(added, double(schema::VehicleWheel(wheel).brake_heat()));
    schema::VehicleWheel(wheel).set_brake_heat(float(t));
    const double span = Fsubs(double(schema::CarData(CarData(vehicle)).brake_heat_limit()), ambient);
    const double cool = Fdivs(Fmuls(Fsubs(t, ambient), cooling), span);
    t = Fsubs(t, cool);
    schema::VehicleWheel(wheel).set_brake_heat(float(t));
    const double t_max = double(schema::CarData(CarData(vehicle)).brake_heat_limit());
    if (t < ambient) {
      t = ambient;
    } else if (t_max < t) {
      t = t_max;
    }
    schema::VehicleWheel(wheel).set_brake_heat(float(t));
    if (!(double(schema::Vehicle(vehicle).brake()) > zero) || !(added > cooling)) {
      continue;
    }
    const uint32_t data = CarData(vehicle);
    const double fade_from = double(schema::CarData(data).brake_heat_start());
    if (!(t > fade_from)) {
      continue;
    }
    double fade = Fdivs(Fsubs(t, fade_from), double(schema::CarData(data).brake_heat_limit()));
    fade = Fmadds(fade, fade_rate, double(schema::Vehicle(vehicle).brake_fade()));
    schema::Vehicle(vehicle).set_brake_fade(float(fade));
    if (fade < zero) {
      fade = zero;
    } else if (fade > fade_max) {
      fade = fade_max;
    }
    schema::Vehicle(vehicle).set_brake_fade(float(fade));
  }
  double fade = Fnmsubs(double(schema::Vehicle(vehicle).dt()), rdata::Float(0x82001BE4),
                        double(schema::Vehicle(vehicle).brake_fade()));
  schema::Vehicle(vehicle).set_brake_fade(float(fade));
  if (fade < zero) {
    fade = zero;
  } else if (fade > fade_max) {
    fade = fade_max;
  }
  schema::Vehicle(vehicle).set_brake_fade(float(fade));
  schema::Vehicle(vehicle).set_brake_fade_copy(float(fade));
}

void VehicleUpdateBackfire(uint32_t vehicle, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B3788 Vehicle::UpdateBackfire");
  // The original's integer conversions through its stack (frame - 16 and
  // - 8) are host values: nothing reads those words.
  (void)frame;
  const schema::CarData engine_data(CarData(vehicle));
  const double top = Lfs(engine_data.rev_limit_normalized_address());
  const double from_rpm = Fmuls(top, rdata::Float(0x82002A3C));
  const double half_rpm = Fmuls(top, rdata::Float(0x82001BE4));
  const double zero = kZeroValue;
  if (schema::Vehicle(vehicle).unknown_2512() == 0) {
    schema::Vehicle(vehicle).set_backfire_strength(float(zero));
    schema::Vehicle(vehicle).set_backfire(uint8_t(0));
    schema::Vehicle(vehicle).set_backfire_charge(float(zero));
    return;
  }
  const double throttle = double(schema::Vehicle(vehicle).throttle_used());
  const double dt = double(schema::Vehicle(vehicle).dt());
  double charge;
  // The charge builds on throttle at high rpm in a forward gear.
  if (throttle > rdata::Float(0x82001070) && double(schema::Vehicle(vehicle).rpm()) > half_rpm &&
      schema::Vehicle(vehicle).gear() > 0 &&
      schema::Vehicle(vehicle).backfire_latch() == 0) {
    const int64_t gear = schema::Vehicle(vehicle).gear();
    const int64_t count = int32_t(schema::Vehicle(vehicle).unknown_2524());
    double rate = rdata::Float(0x82002A38);
    if (engine_data.turbo() != 0) {
      rate = Fmuls(Lfs(engine_data.boost_1620_address()), rate);
    }
    const double counted = double(float(double(count)));
    const double geared = double(float(double(gear)));
    const double k = Fdivs(Fmuls(counted, dt), geared);
    charge = Fmadds(k, rate, double(schema::Vehicle(vehicle).backfire_charge()));
  } else {
    charge = Fsubs(double(schema::Vehicle(vehicle).backfire_charge()), dt);
  }
  const int64_t count = int32_t(schema::Vehicle(vehicle).unknown_2524());
  schema::Vehicle(vehicle).set_backfire_charge(float(charge));
  const double counted = IntegerFloat(count);
  const double full =
      Fmadds(Fmuls(dt, counted), rdata::Float(0x820021F8), rdata::Float(0x820021F4));
  const double ready = rdata::Float(0x820021F4);
  if (charge < zero) {
    charge = zero;
  } else if (full < charge) {
    charge = full;
  }
  schema::Vehicle(vehicle).set_backfire_charge(float(charge));
  if (charge < ready) {
    const uint8_t latched = schema::Vehicle(vehicle).backfire_latch();
    schema::Vehicle(vehicle).set_backfire_strength(float(zero));
    schema::Vehicle(vehicle).set_backfire(uint8_t(0));
    if (latched != 0) {
      schema::Vehicle(vehicle).set_backfire_charge(float(zero));
    }
    schema::Vehicle(vehicle).set_backfire_latch(uint8_t(0));
    return;
  }
  // Charged: it fires when the throttle drops, or on a shift.
  const double dropped = Fsubs(double(schema::Vehicle(vehicle).throttle_used_previous()), throttle);
  bool fire = dropped > rdata::Float(0x82002208);
  if (!fire && schema::Vehicle(vehicle).unknown_2281() != 0 &&
      uint32_t(schema::Vehicle(vehicle).gear_previous()) != 0) {
    fire = true;
  }
  if (!fire) {
    if (schema::Vehicle(vehicle).backfire_latch() != 0) {
      fire = true;
    } else {
      schema::Vehicle(vehicle).set_backfire_latch(uint8_t(0));
      schema::Vehicle(vehicle).set_backfire_strength(float(zero));
      schema::Vehicle(vehicle).set_backfire(uint8_t(0));
      return;
    }
  }
  const double rpm = double(schema::Vehicle(vehicle).rpm());
  const int32_t gear = schema::Vehicle(vehicle).gear();
  if (!(rpm > from_rpm) || gear <= 0) {
    schema::Vehicle(vehicle).set_backfire_charge(float(zero));
    schema::Vehicle(vehicle).set_backfire_strength(float(zero));
    schema::Vehicle(vehicle).set_backfire(uint8_t(0));
    return;
  }
  double strength = Fsubs(rpm, from_rpm);
  schema::Vehicle(vehicle).set_backfire(uint8_t(1));
  const double range = Lfs(engine_data.rev_limit_normalized_address());
  schema::Vehicle(vehicle).set_backfire_charge(float(zero));
  schema::Vehicle(vehicle).set_backfire_latch(uint8_t(0));
  strength = Fdivs(strength, range);
  strength = Fmuls(strength, counted);
  strength = Fdivs(strength, IntegerFloat(gear));
  schema::Vehicle(vehicle).set_backfire_strength(float(strength));
}

void VehicleUpdateTireWear(uint32_t vehicle, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B39C8 Vehicle::UpdateTireWear");
  (void)frame;
  const double one = kOneValue;
  const double zero = kZeroValue;
  if (schema::Vehicle(vehicle).tire_wear_mode() == 0) {
    for (uint32_t w = 0; w < 4; w++) {
      schema::VehicleWheel(Wheel(vehicle, w)).set_tire_wear(float(zero));
    }
  } else {
    // The four wheels' shares (the original's frame + 80 to + 92, zeroed):
    // host floats.
    float shares[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    const double cap = rdata::Float(0x82002204);
    const double scale = rdata::Float(0x82001FBC);
    const double mode2 = rdata::Float(0x8200299C);
    const double mode1 = rdata::Float(0x820029A0);
    const double rate = rdata::Float(0x82002A44);
    for (uint32_t w = 0; w < 4; w++) {
      const uint32_t wheel = Wheel(vehicle, w);
      if (!(double(schema::VehicleWheel(wheel).tire_wear()) < one)) {
        continue;
      }
      const uint32_t data = guest::LoadU32(schema::Vehicle(vehicle).wheel_axle_data_address() + 4 * w);
      const double surface = VehicleSurfaceValue16(vehicle, w);
      double wear = Fmuls(double(schema::VehicleWheel(wheel).load()), double(schema::VehicleWheel(wheel).slip_speed()));
      const double k = double(schema::Vehicle(vehicle).unknown_2436());
      const double dt = double(schema::Vehicle(vehicle).dt());
      const double tire = Lfs(schema::CarDataAxle(data).unknown_180_address());
      wear = Fmuls(wear, rate);
      wear = Fmuls(wear, k);
      wear = Fmuls(wear, dt);
      wear = Fmuls(wear, tire);
      wear = Fmuls(wear, surface);
      wear = Fmuls(wear, scale);
      if (wear < zero) {
        wear = zero;
      } else if (wear > cap) {
        wear = cap;
      }
      const uint32_t mode = schema::Vehicle(vehicle).tire_wear_mode();
      if (mode == 2) {
        wear = Fmuls(wear, mode2);
      } else if (mode == 1) {
        wear = Fmuls(wear, mode1);
      }
      shares[w] = float(wear);
    }
    double sum = zero;
    for (uint32_t w = 0; w < 4; w++) {
      sum = Fadds(double(shares[w]), sum);
    }
    const double each = Fmuls(sum, rdata::Float(0x82002968));
    for (uint32_t w = 0; w < 4; w++) {
      const uint32_t at = schema::VehicleWheel(Wheel(vehicle, w)).tire_wear_address();
      const double worn = Fadds(Lfs(at), each);
      Stfs(at, worn);
      if (worn > one) {
        Stfs(at, one);
      }
    }
  }
  // Each axle's grip from its tires' mean wear.
  const double brake_scale = rdata::Float(0x82002A40);
  const double half = rdata::Float(0x82001BE4);
  for (uint32_t axle = 0; axle < 2; axle++) {
    const uint32_t a = schema::VehicleWheel(Wheel(vehicle, 2 * axle)).tire_wear_address();
    const double worn_b = Lfs(a + kWheelBytes);
    const uint32_t data = guest::LoadU32(schema::Vehicle(vehicle).wheel_axle_data_address() + 8 * axle);
    const double worn_a = Lfs(a);
    const double sum = Fadds(worn_b, worn_a);
    const double mix = double(schema::Vehicle(vehicle).unknown_2628());
    const double rest = Fsubs(one, mix);
    const uint32_t record = guest::LoadU32(schema::Vehicle(vehicle).wheel_axles_address() + 8 * axle);
    const double other = Fmuls(Lfs(schema::CarDataAxle(data).unknown_180_address() + 12), mix);
    const double mean = Fmuls(sum, half);
    double loss = Fmuls(mean, mean);
    double grip = Fmadds(rest, Lfs(schema::CarDataAxle(data).unknown_180_address() + 8), other);
    loss = Fmuls(loss, loss);
    if (schema::Vehicle(vehicle).unknown_2625() != 0) {
      loss = zero;
    }
    schema::VehicleAxle(record).set_grip(float(grip));
    if (schema::Vehicle(vehicle).unknown_2383() != 0 && double(schema::Vehicle(vehicle).brake()) > one) {
      grip = Fmuls(grip, brake_scale);
      schema::VehicleAxle(record).set_grip(float(grip));
    }
    const double kept = Fnmsubs(Lfs(schema::CarDataAxle(data).unknown_180_address() + 4), loss, one);
    schema::VehicleAxle(record).set_grip(float(Fmuls(kept, double(schema::VehicleAxle(record).grip()))));
  }
}

bool VehicleUpdateSteering(uint32_t vehicle, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B18B8 Vehicle::UpdateSteering");
  (void)frame;
  const uint32_t data = CarData(vehicle);
  const double zero = kZeroValue;
  const double full = double(schema::CarData(data).max_steering_angle());
  double over = Fsubs(Fabs(double(schema::Vehicle(vehicle).speed())), rdata::Float(0x820029F0));
  if (over < zero) {
    over = zero;
  }
  double limit = full;
  if (schema::Vehicle(vehicle).speed_sensitive_steering() == 1) {
    const double k = double(schema::CarData(data).steering_328());
    limit = Fmuls(Fdivs(k, Fadds(k, over)), full);
  }
  if (limit < zero) {
    limit = zero;
  } else if (full < limit) {
    limit = full;
  }
  double right = limit;
  double left = Fneg(limit);
  // The yaw rate: the body's row 1 (w 0.0) . its angular velocity.
  const uint32_t body = schema::Vehicle(vehicle).body().address;
  // The row (the original's frame + 80) a host vector.
  const BodyWords words(body);
  const vl::Vector row = {std::bit_cast<float>(words.Load(kBodyMatrix + 16)),
                          std::bit_cast<float>(words.Load(kBodyMatrix + 20)),
                          std::bit_cast<float>(words.Load(kBodyMatrix + 24)),
                          std::bit_cast<float>(kZeroBits)};
  const double yaw =
      double(vl::Vec3DotOf(row, vl::LoadVector(va::RigidBodyAngularVelocity(body))));
  const double counter = Fmsubs(double(schema::Vehicle(vehicle).slip_term()), Lfs(0x82600D38),
                                Fmuls(Lfs(0x82600D34), yaw));
  if (!(counter < left)) {
    if (counter > right) {
      right = counter;
      if (counter > full) {
        right = full;
      }
    }
  } else {
    const double floor = Fneg(full);
    left = counter;
    if (counter < floor) {
      left = floor;
    }
  }
  const double input = double(schema::Vehicle(vehicle).steering_input());
  bool positive;
  double steer;
  if (input < zero) {
    steer = Fneg(Fmuls(input, right));
    positive = false;
  } else {
    steer = Fmuls(input, left);
    positive = true;
  }
  // The inner wheel's angle (Ackermann): tan as the C runtime's (the
  // original's _ctrlfp calls around it set and put back nearest rounding,
  // the mode it runs in), or the original where tan would fail.
  double inner = steer;
  if (!(steer == zero)) {
    double t;
    if (!c_runtime::Tan(steer, &t)) {
      return false;
    }
    const double wheelbase = double(schema::CarData(data).wheelbase());
    const double track = double(schema::CarData(data).front_track());
    const double span = Fsubs(Fdivs(wheelbase, Fabs(double(float(t)))), track);
    if (!(span > zero)) {
      inner = rdata::Float(0x82001FB4);
    } else {
      inner = double(float(c_runtime::Atan(Fdivs(wheelbase, span))));
    }
    if (steer < zero) {
      inner = Fneg(inner);
    }
  }
  CopyWord(schema::Vehicle(vehicle).steering_address(), schema::Vehicle(vehicle).steering_previous_address());
  schema::Vehicle(vehicle).set_steering(float(steer));
  if (positive) {
    schema::Vehicle(vehicle).set_front_right_angle(float(steer));
    schema::Vehicle(vehicle).set_front_left_angle(float(inner));
  } else {
    schema::Vehicle(vehicle).set_front_right_angle(float(inner));
    schema::Vehicle(vehicle).set_front_left_angle(float(steer));
  }
  const double stored = double(schema::Vehicle(vehicle).steering());
  schema::Vehicle(vehicle).set_steering_limit_left(float(left));
  schema::Vehicle(vehicle).set_steering_limit_right(float(right));
  double clamped = Fneg(full);
  if (!(stored < clamped)) {
    clamped = full < stored ? full : stored;
  }
  const double smoothed = Fadds(double(schema::Vehicle(vehicle).steering_smoothed()), clamped);
  const double v384 = Lfs(schema::Vehicle(vehicle).ground_velocity_address());
  schema::Vehicle(vehicle).set_steering_smoothed(float(Fmuls(smoothed, rdata::Float(0x82001BE4))));
  const double k = Fdivs(v384, double(schema::CarData(CarData(vehicle)).wheelbase()));
  schema::Vehicle(vehicle).set_unknown_3116(float(Fmuls(k, stored)));
  return true;
}

namespace {

// sub_820B0340 (its lifted body): the forward gear's share from the car
// data's axle table (+184: +0 a divisor, +4 a scale, +8 on 16 floats):
// x = min([+184] / the vehicle's +52 x `f1`, 1.0) x [0x820029D0]; its
// integer part (fctidz, its low word: the original stores it to its stack
// and reads it back, a host value here); 15: the last float (+68), else
// the floats at +8 + 4 x i and +12 + 4 x i blended by x's fraction (fmadds).
// Returns +4 x that (f1).
double AxleTableShare(uint32_t vehicle, double f1) {
  ITC_NATIVE_RUNNING("sub_820B0340 Vehicle::AxleTableShare");
  const uint32_t table = schema::Vehicle(vehicle).car_data().address + 184;
  double x = Fdivs(Lfs(table), Lfs(vehicle + 52));
  const double one = kOneValue;
  x = Fmuls(x, f1);
  if (x > one) {
    x = one;
  }
  x = Fmuls(x, rdata::Float(0x820029D0));
  const uint32_t index = uint32_t(uint64_t(strings_and_font::steps::Fctidz(x)));
  double share;
  if (index == 15) {
    share = Lfs(table + 68);
  } else {
    const double whole = double(float(double(int64_t(index))));
    const double above = Lfs(table + (uint32_t(index + 3) << 2));
    const double below = Lfs(table + (uint32_t(index + 2) << 2));
    const double fraction = Fsubs(x, whole);
    const double rest = Fsubs(one, fraction);
    share = Fmadds(below, rest, Fmuls(above, fraction));
  }
  return Fmuls(Lfs(table + 4), share);
}

}  // namespace

bool VehicleUpdateTorqueSplit(uint32_t vehicle, uint32_t sp) {
  ITC_NATIVE_RUNNING("sub_820B2100 Vehicle::UpdateTorqueSplit");
  (void)sp;
  const uint32_t data = CarData(vehicle);
  const double one = kOneValue;
  const double front = double(schema::CarData(data).front_torque_share());
  const double rear = Fsubs(one, front);
  const double zero = kZeroValue;
  const bool split = !(front == zero) && !(rear == zero);
  const uint32_t mode = schema::Vehicle(vehicle).drive_type();
  CopyWord(schema::CarData(data).front_torque_share_address(), schema::VehicleAxle(schema::Vehicle(vehicle).front_axle_address()).torque_share_address());
  schema::VehicleAxle(schema::Vehicle(vehicle).rear_axle_address()).set_torque_share(float(rear));
  if (!split) {
    return true;
  }
  const double half = rdata::Float(0x82001BE4);
  // The wheels' loads (+280).
  auto load = [&](uint32_t w) { return double(schema::VehicleWheel(Wheel(vehicle, w)).load()); };
  if (mode == 2 && schema::Vehicle(vehicle).gear() > 0) {
    // A forward gear: the front share moved by the axle table's share
    // (sub_820B0340, from the vehicle's +80) of the difference in the
    // wheels' +248 between the axles; the front's at most the constant
    // 0x82001BE4, the rear's at least it. (The words the original writes in
    // its frame, 96 bytes below `sp`, aren't written: nothing reads them.)
    const double share = double(schema::CarData(data).front_torque_share());
    double front_share = share;
    double rear_share = Fsubs(one, share);
    const double rear_sum = Fadds(Lfs(Wheel(vehicle, 3) + 248), Lfs(Wheel(vehicle, 2) + 248));
    const double front_sum = Fadds(Lfs(Wheel(vehicle, 1) + 248), Lfs(Wheel(vehicle, 0) + 248));
    const double difference = Fabs(Fsubs(rear_sum, front_sum));
    const double axle = AxleTableShare(vehicle, Fabs(Lfs(vehicle + 80)));
    const double moved = Fmuls(axle, Fmuls(difference, half));
    front_share = Fadds(moved, front_share);
    rear_share = Fsubs(rear_share, moved);
    if (front_share > half) {
      front_share = half;
    }
    if (rear_share < half) {
      rear_share = half;
    }
    schema::VehicleAxle(schema::Vehicle(vehicle).front_axle_address()).set_torque_share(float(front_share));
    schema::VehicleAxle(schema::Vehicle(vehicle).rear_axle_address()).set_torque_share(float(rear_share));
    return true;
  }
  if (mode == 2) {
    // Not in a forward gear.
    schema::VehicleAxle(schema::Vehicle(vehicle).front_axle_address()).set_torque_share(float(double(schema::CarData(data).front_torque_share())));
    schema::VehicleAxle(schema::Vehicle(vehicle).rear_axle_address()).set_torque_share(float(Fsubs(one, double(schema::CarData(data).front_torque_share()))));
    return true;
  }
  double share;
  if (mode == 3) {
    double f = Fadds(load(1), load(0));
    double r = Fadds(load(3), load(2));
    if ((f == zero && r == zero) || Fadds(r, f) == zero) {
      f = one;
      r = one;
    }
    const double total = Fadds(r, f);
    const double least = double(schema::CarData(data).front_torque_share());
    share = Fsubs(one, Fdivs(f, total));
    if (share < least) {
      share = least;
    } else if (share > half) {
      share = half;
    }
  } else if (mode - 4 <= 1) {
    share = double(schema::CarData(data).front_torque_share());
    if (schema::Vehicle(vehicle).gear() > 0) {
      const double r = Fadds(load(3), load(2));
      const double f = Fadds(load(1), load(0));
      const double rear_half = Fmuls(Fabs(r), half);
      const double front_half = Fmuls(Fabs(f), half);
      const double total = Fadds(Fabs(rear_half), Fabs(front_half));
      if (!(total > zero)) {
        share = half;
      } else {
        share = Fdivs(Fabs(rear_half), total);
        if (share > half) {
          share = half;
        }
      }
    }
  } else {
    return true;
  }
  schema::VehicleAxle(schema::Vehicle(vehicle).front_axle_address()).set_torque_share(float(share));
  schema::VehicleAxle(schema::Vehicle(vehicle).rear_axle_address()).set_torque_share(float(Fsubs(one, share)));
  return true;
}

void VehicleUpdateTurbo(uint32_t vehicle) {
  ITC_NATIVE_RUNNING("sub_820B24A8 Vehicle::UpdateTurbo");
  const schema::CarData engine_data(CarData(vehicle));
  const double one = kOneValue;
  const bool turbo = engine_data.turbo() != 0;
  const double max_boost = turbo ? Lfs(engine_data.boost_1620_address()) : one;
  const int32_t gear = schema::Vehicle(vehicle).gear();
  const double boost = double(schema::Vehicle(vehicle).boost());
  const double zero = kZeroValue;
  double throttle;
  double cap;
  if (gear == -1) {
    throttle = double(schema::Vehicle(vehicle).reverse_throttle());
    cap = one;
  } else {
    throttle = double(schema::Vehicle(vehicle).throttle());
    if (gear == 0) {
      cap = one;
    } else {
      if (gear != 1 && !(double(schema::Vehicle(vehicle).shift_timer()) == zero)) {
        throttle = zero;
      }
      cap = max_boost;
    }
  }
  const double rpm = double(schema::Vehicle(vehicle).rpm());
  const double k = Lfs(engine_data.boost_1616_address());
  double pressure;
  if (boost > one) {
    pressure = Fmuls(Fmuls(k, rpm), rpm);
  } else {
    pressure = Fmuls(rpm, k);
  }
  pressure = Fmuls(pressure, throttle);
  const double floor = rdata::Float(0x82002A14);
  const double target = throttle == zero ? floor : Fadds(boost, pressure);
  const double rate = rdata::Float(0x82002A10);
  double now = Fmadds(Fsubs(target, boost), rdata::Float(0x82001FBC), boost);
  schema::Vehicle(vehicle).set_boost(float(now));
  if (now > cap) {
    now = Fmadds(Fsubs(cap, now), rate, now);
    schema::Vehicle(vehicle).set_boost(float(now));
  }
  if (!turbo) {
    return;
  }
  schema::Vehicle(vehicle).set_blow_off_open(uint8_t(0));
  if (engine_data.blow_off() != 0) {
    // The blow-off valve.
    double held;
    if (throttle == zero) {
      held = Fsubs(double(schema::Vehicle(vehicle).blow_off()), rdata::Float(0x820021E4));
    } else {
      held = Fadds(double(schema::Vehicle(vehicle).blow_off()), throttle);
    }
    schema::Vehicle(vehicle).set_blow_off(float(held));
    double clamped;
    if (held < zero) {
      clamped = zero;
    } else {
      clamped = rdata::Float(0x82002A0C);
      if (!(held > clamped)) {
        clamped = held;
      }
    }
    const double current = double(schema::Vehicle(vehicle).boost());
    schema::Vehicle(vehicle).set_blow_off(float(clamped));
    const double half = rdata::Float(0x82001BE4);
    if (Fmuls(max_boost, rdata::Float(0x82001070)) > current &&
        Fmuls(Fsubs(max_boost, one), half) < current && throttle == zero &&
        boost > current &&
        !(double(schema::Vehicle(vehicle).unknown_2220()) < Fmuls(Lfs(engine_data.rev_limit_address()), half))) {
      const double limit = Fmuls(max_boost, half);
      const double factor = Fmadds(clamped, rdata::Float(0x82002A08), one);
      double grown = current;
      for (int i = 0; i < 2; i++) {
        grown = Fmuls(factor, grown);
        if (grown > limit) {
          schema::Vehicle(vehicle).set_blow_off_open(uint8_t(1));
          break;
        }
      }
      if (schema::Vehicle(vehicle).blow_off_open() != 0) {
        double cut = Fmadds(Fmsubs(factor, current, current), rate, current);
        schema::Vehicle(vehicle).set_boost(float(cut));
        if (cut > cap) {
          cut = Fmadds(Fsubs(cap, cut), rate, cut);
          schema::Vehicle(vehicle).set_boost(float(cut));
        }
      }
    }
  } else {
    // The wastegate.
    uint8_t open = 0;
    bool set = false;
    if (target < one) {
      const double above = Fsubs(boost, one);
      if (above > Fmuls(Fsubs(max_boost, one), rdata::Float(0x82002A04))) {
        double v = Fmuls(above, rdata::Float(0x82001BE4));
        if (v < zero) {
          v = zero;
        } else if (v > one) {
          v = one;
        }
        schema::Vehicle(vehicle).set_wastegate(float(v));
        open = 1;
        set = true;
      }
    }
    if (!set) {
      schema::Vehicle(vehicle).set_wastegate(float(zero));
    }
    schema::Vehicle(vehicle).set_wastegate_open(uint8_t(open));
  }
  // The torque factor.
  double factor = Fdivs(Fsubs(max_boost, double(schema::Vehicle(vehicle).boost())), Fsubs(max_boost, floor));
  factor = Fnmsubs(factor, Lfs(engine_data.boost_1612_address()), one);
  schema::Vehicle(vehicle).set_turbo_torque_factor(float(factor));
  if (factor > one) {
    schema::Vehicle(vehicle).set_turbo_torque_factor(float(one));
  }
}

uint32_t VehicleUpdateTireForces(uint32_t vehicle, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B3F80 Vehicle::UpdateTireForces");
  const uint32_t f = frame;
  const double one = kOneValue;
  // The driven axles: their base value plus the share of the clutch's
  // torque.
  {
    const double open = Fsubs(one, double(schema::Vehicle(vehicle).clutch()));
    const uint32_t mode = schema::Vehicle(vehicle).drive_type();
    const uint32_t data = CarData(vehicle);
    const double drive = Fmuls(Fmuls(open, double(schema::Vehicle(vehicle).unknown_2320())), rdata::Float(0x82001BE4));
    if (mode < 1) {
      schema::VehicleAxle(schema::Vehicle(vehicle).front_axle_address()).set_inertia(float(Fmadds(double(schema::VehicleAxle(schema::Vehicle(vehicle).front_axle_address()).torque_share()), drive, double(schema::CarDataAxle(schema::CarData(data).front_axle_address()).wheel_inertia()))));
      schema::VehicleAxle(schema::Vehicle(vehicle).rear_axle_address()).set_inertia(float(double(schema::CarDataAxle(schema::CarData(data).rear_axle_address()).wheel_inertia())));
    } else if (mode == 1) {
      CopyWord(schema::CarDataAxle(schema::CarData(data).front_axle_address()).wheel_inertia_address(), schema::VehicleAxle(schema::Vehicle(vehicle).front_axle_address()).inertia_address());
      schema::VehicleAxle(schema::Vehicle(vehicle).rear_axle_address()).set_inertia(float(Fmadds(double(schema::VehicleAxle(schema::Vehicle(vehicle).rear_axle_address()).torque_share()), drive, double(schema::CarDataAxle(schema::CarData(data).rear_axle_address()).wheel_inertia()))));
    } else {
      schema::VehicleAxle(schema::Vehicle(vehicle).front_axle_address()).set_inertia(float(Fmadds(double(schema::VehicleAxle(schema::Vehicle(vehicle).front_axle_address()).torque_share()), drive, double(schema::CarDataAxle(schema::CarData(data).front_axle_address()).wheel_inertia()))));
      schema::VehicleAxle(schema::Vehicle(vehicle).rear_axle_address()).set_inertia(float(Fmadds(double(schema::VehicleAxle(schema::Vehicle(vehicle).rear_axle_address()).torque_share()), drive, double(schema::CarDataAxle(schema::CarData(data).rear_axle_address()).wheel_inertia()))));
    }
  }
  const double minus_one = rdata::Float(0x82001BE0);
  const double least = rdata::Float(0x82002A54);
  const double zero = kZeroValue;
  uint32_t r3 = vehicle;
  // The original's frame temporaries (+80 to +159) as host words, at the
  // same offsets: read and written where its lfs and stfs are. Nothing else
  // reads that frame (every slot read is written first in the same wheel's
  // pass).
  alignas(16) uint8_t temps[160] = {};
  const vl::HostWords t(temps);
  // The library's 0.0 and 1.0 (Vec3::Difference's w words): the image's
  // .rdata words.
  const uint32_t zero_bits = kZeroBits;
  const uint32_t one_bits = kOneBits;
  for (uint32_t w = 0; w < 4; w++) {
    const uint32_t wheel = Wheel(vehicle, w);
    // The wheel's record found once (VehicleWheel's fields by offset, the
    // same words): read and written in place in the original's order.
    const vl::GuestWords wr(wheel, kWheelBytes);
    const uint32_t data = guest::LoadU32(schema::Vehicle(vehicle).wheel_axle_data_address() + 4 * w);
    const uint32_t body = schema::Vehicle(vehicle).body().address;
    // The rolling speed (+96: x, 0, 0, 0) and the ground's (+80: along
    // +144, 0, along +128, 0).
    const double rolling = Fmuls(double(wr.F(kWheelSpin)), double(schema::CarDataAxle(data).radius()));
    t.SetF(140, float(zero));
    t.SetF(108, float(zero));
    t.SetF(92, float(zero));
    t.SetF(100, float(zero));
    t.SetF(104, float(zero));
    t.SetF(96, float(rolling));
    {
      vl::Vector velocity;
      va::RigidBodyPointVelocity(velocity, body, wheel + kWheelPosition);
      std::memcpy(temps + 144, &velocity, 16);
    }
    // The original's Vec4::Copy, two Vec3::DotOf, three Vec3::Length,
    // Vec3::Difference and Vec3::Length again done here on the words read
    // once: the frame's words written as those calls write them, in their
    // order, and each dot product as Vec3::Dot does it (the same
    // flush-to-zero window, opened once for the products that follow one
    // another with no other float work between: the two along the axes and
    // the two lengths' after them, vl::DotsThenSquares; the difference's
    // alone, after its subtractions). The third length is the chosen
    // vector's again: the same words, the same result.
    vl::RunningVec4Copy();
    for (uint32_t i = 0; i < 16; i += 4) {
      t.SetU(128 + i, t.U(144 + i));
    }
    vl::RunningVec3DotOf();
    vl::RunningVec3Dot();
    vl::RunningVec3Length();
    vl::RunningVec3Dot();
    float dots[2];
    float squares[2];
    // The rolling vector (+96) and the ground's w (+92), which the stores
    // to +80 to +88 below don't reach: read before them, the same words.
    const vl::Vector rolling_vector = TempVector(t, 96);
    {
      const vl::Vector point = TempVector(t, 128);
      // The ground vector is (dots[0], +84, dots[1], +92): +84 is stored
      // below as float(zero).
      vl::DotsThenSquares(point, TempVector(wr, kWheelForwardAxis), TempVector(wr, kWheelSideAxis),
                          rolling_vector, float(zero), t.F(92), dots, squares);
    }
    t.SetF(80, float(double(dots[0])));
    t.SetF(84, float(zero));
    t.SetF(88, float(double(dots[1])));
    const vl::Vector ground_vector = TempVector(t, 80);
    const double rolling_length = double(vl::Sqrtf(double(squares[0])));
    const double ground_length = double(vl::Sqrtf(double(squares[1])));
    double speed = rolling_length < ground_length ? ground_length : rolling_length;
    // Vec3::Difference(+112, +96, +80): w 0.0, then Vec3::Sub's stores.
    vl::RunningVec3Difference();
    vl::RunningVec3Sub();
    t.SetU(124, zero_bits);
    t.SetF(112, float(Fsubs(double(rolling_vector.x), double(ground_vector.x))));
    t.SetF(116, float(Fsubs(double(rolling_vector.y), double(ground_vector.y))));
    {
      const double z = Fsubs(double(rolling_vector.z), double(ground_vector.z));
      t.SetU(124, one_bits);
      t.SetF(120, float(z));
    }
    vl::RunningVec3Length();
    vl::RunningVec3Dot();
    double slip;
    {
      const vl::Vector difference = TempVector(t, 112);
      float square;
      vl::Dots(&difference, &difference, &square, 1);
      slip = double(vl::Sqrtf(double(square)));
    }
    wr.SetF(kWheelSlipSpeed, float(slip));
    if (slip == zero) {
      wr.SetF(kWheelLateralForce, float(zero));
      wr.SetF(kWheelSlipLong, float(zero));
      wr.SetF(kWheelSlipSide, float(zero));
      wr.SetF(kWheelLongitudinalForce2, float(zero));
      wr.SetF(kWheelLongitudinalForce, float(zero));
      r3 = f + 112;
      wr.SetU(kWheelLongitudinalForce2, wr.U(kWheelLongitudinalForce));
      continue;
    }
    const double low = Fdivs(least, double(schema::Vehicle(vehicle).substep_dt()));
    if (low > slip) {
      slip = low;
    }
    if (low > speed) {
      speed = low;
    }
    const double inverse = Fdivs(one, speed);
    double along = Fmuls(inverse, double(t.F(112)));
    if (along < minus_one) {
      along = minus_one;
    } else if (along > one) {
      along = one;
    }
    double across = Fmuls(inverse, double(t.F(120)));
    if (across < minus_one) {
      across = minus_one;
    } else if (across > one) {
      across = one;
    }
    // The slip angle: the rolling direction's against the ground's.
    const double rolling_angle = c_runtime::Atan2(double(t.F(104)), double(t.F(96)));
    const double ground_angle = c_runtime::Atan2(double(t.F(88)), double(t.F(80)));
    const double ground_along = double(t.F(80));
    wr.SetF(kWheelSlipLong, float(along));
    wr.SetF(kWheelSlipAngle, float(Fsubs(double(float(rolling_angle)), double(float(ground_angle)))));
    if (ground_along < zero) {
      wr.SetF(kWheelSlipLong, float(Fmuls(along, minus_one)));
    }
    wr.SetF(kWheelSlipSide, float(across));
    const double fx = TireMagicFormula(0x82600D00, along);
    const double per = Fdivs(one, slip);
    double longitudinal = Fmuls(Fmuls(per, Fabs(double(t.F(112)))), fx);
    const double fy = TireMagicFormula(0x82600D10, across);
    double lateral = Fmuls(Fmuls(per, Fabs(double(t.F(120)))), fy);
    const double length =
        double(vl::Sqrtf(Fmadds(lateral, lateral, Fmuls(longitudinal, longitudinal))));
    const double scale = Fdivs(one, length);
    if (!(scale > one)) {
      longitudinal = Fmuls(scale, longitudinal);
      lateral = Fmuls(scale, lateral);
    }
    const double load = Fnmsubs(double(wr.F(kWheelLoad)), zero, one);
    const double limit = double(wr.F(kWheelForceLimit));
    double fl = Fmuls(Fmuls(load, limit), longitudinal);
    double fs = Fmuls(Fmuls(load, limit), lateral);
    // Less the surface's drag x the ground speed's square.
    double drag = Fmuls(VehicleSurfaceValue20(vehicle, w), double(wr.F(kWheelForceLimit)));
    double g = double(t.F(80));
    fl = Fnmsubs(Fmuls(drag, g), g, fl);
    drag = Fmuls(VehicleSurfaceValue20(vehicle, w), double(wr.F(kWheelForceLimit)));
    g = double(t.F(88));
    wr.SetF(kWheelLongitudinalForce, float(fl));
    fs = Fnmsubs(Fmuls(drag, g), g, fs);
    wr.SetF(kWheelLateralForce, float(fs));
    r3 = vehicle;
    wr.SetU(kWheelLongitudinalForce2, wr.U(kWheelLongitudinalForce));
  }
  return r3;
}

uint32_t VehicleUpdateAtRest(uint32_t vehicle, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B2808 Vehicle::UpdateAtRest");
  const uint32_t f = frame;
  const double zero = kZeroValue;
  uint32_t r3 = vehicle;
  if (schema::Vehicle(vehicle).forced_rest() != 0) {
    schema::Vehicle(vehicle).set_at_rest(uint8_t(1));
  } else {
    const uint32_t object = schema::Vehicle(vehicle).collision_object();
    r3 = object;
    if (object == 0) {
      return 0;
    }
    if (!(double(schema::Vehicle(vehicle).speed()) < kOneValue) || !(double(schema::Vehicle(vehicle).throttle()) == zero) ||
        !(double(schema::Vehicle(vehicle).reverse_throttle()) == zero)) {
      schema::Vehicle(vehicle).set_at_rest(uint8_t(0));
    } else {
      // Resting on a contact: weak enough, and the car's center of mass
      // above it (along +96).
      const uint32_t contact = va::CollisionObjectFirstContact(object, 0x03000000);
      r3 = contact;
      if (contact != 0 && double(va::ContactStrength(contact)) < rdata::Float(0x82002A20)) {
        // The orientation matrix's fourth row, a host body's read through
        // its host struct (the same words).
        // The row (the original's frame + 80) and the difference (+128)
        // host vectors.
        const BodyWords words(schema::Vehicle(vehicle).body().address);
        const vl::Vector row = {std::bit_cast<float>(words.Load(kBodyOrientationMatrix + 48)),
                                std::bit_cast<float>(words.Load(kBodyOrientationMatrix + 52)),
                                std::bit_cast<float>(words.Load(kBodyOrientationMatrix + 56)),
                                float(zero)};
        vl::Vector difference;
        vl::Vec3Difference(difference, vl::LoadVector(va::ContactPosition(contact)), row);
        difference.y = float(zero);
        const double up = double(
            vl::Vec3DotOf(difference, vl::LoadVector(schema::Vehicle(vehicle).ground_up_address())));
        r3 = f + 128;
        schema::Vehicle(vehicle).set_at_rest(uint8_t(up < zero ? 0 : 1));
      }
    }
  }
  // Still, with no input (or in neutral), wheels down.
  const double speed = Fabs(double(schema::Vehicle(vehicle).speed()));
  const bool no_input =
      double(schema::Vehicle(vehicle).reverse_throttle()) == zero && double(schema::Vehicle(vehicle).throttle()) == zero;
  if ((no_input || uint32_t(schema::Vehicle(vehicle).gear()) == 0) &&
      schema::Vehicle(vehicle).wheels_on_ground() != 0 && Fabs(speed) < rdata::Float(0x82002A1C)) {
    schema::Vehicle(vehicle).set_at_rest(uint8_t(1));
  }
  if (schema::Vehicle(vehicle).at_rest() == 0) {
    return r3;
  }
  const uint32_t gear = uint32_t(schema::Vehicle(vehicle).gear());
  schema::Vehicle(vehicle).set_gear(int32_t(0));
  schema::Vehicle(vehicle).set_gear_previous(int32_t(gear));
  for (uint32_t w = 0; w < 4; w++) {
    const uint32_t wheel = Wheel(vehicle, w);
    schema::VehicleWheel(wheel).set_spin(float(zero));
    schema::VehicleWheel(wheel).set_spin_momentum(float(zero));
    schema::VehicleWheel(wheel).set_longitudinal_force(float(zero));
    schema::VehicleWheel(wheel).set_lateral_force(float(zero));
  }
  const uint32_t body = schema::Vehicle(vehicle).body().address;
  // The velocity's y kept (its 16 bytes copied, x and z zeroed): a host
  // vector, stored at the original's frame + 128 for RigidBody::SetVelocity,
  // which takes its address.
  {
    vl::Vector velocity = vl::LoadVector(va::RigidBodyVelocity(body));
    velocity.x = float(zero);
    velocity.z = float(zero);
    vl::StoreVector(f + 128, velocity);
    RigidBodySetVelocity(body, f + 128, f - 112);
  }
  // The angular momentum +400's x, y and z zeroed (sub_820B6940 and
  // sub_820B6938, never seen in play: +400, and Vec4::Copy into it).
  {
    const uint32_t at = schema::RigidBody(body).angular_momentum_address();
    vl::Vector momentum = vl::LoadVector(at);
    momentum.x = float(zero);
    momentum.y = float(zero);
    momentum.z = float(zero);
    vl::StoreVector(at, momentum);
  }
  // The angular velocity's w kept: stored at the original's frame + 112 for
  // RigidBody::SetAngularVelocity, which takes its address.
  {
    vl::Vector angular = vl::LoadVector(va::RigidBodyAngularVelocity(body));
    angular.x = float(zero);
    angular.y = float(zero);
    angular.z = float(zero);
    vl::StoreVector(f + 112, angular);
    RigidBodySetAngularVelocity(body, f + 112, f - 160);
  }
  return schema::RigidBody(body).angular_velocity_address();
}

uint32_t VehicleUpdateAero(uint32_t vehicle, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B2A48 Vehicle::UpdateAero");
  const uint32_t f = frame;
  const uint32_t data = CarData(vehicle);
  const double zero = kZeroValue;
  // The drag, against the motion along +112 (forward) and +128 (side).
  const double forward = Lfs(schema::Vehicle(vehicle).ground_velocity_address());
  const double forward2 = Fmuls(forward, forward);
  const double k = Fmuls(double(schema::CarData(data).unknown_1808()), double(schema::Vehicle(vehicle).drag_scale()));
  const double scale = rdata::Float(0x82002A14);
  const double minus_one = rdata::Float(0x82001BE0);
  double drag = Fmuls(Fmuls(double(schema::CarData(data).aero_front()), forward2), k);
  drag = Fmuls(drag, scale);
  if (forward > zero) {
    drag = Fmuls(drag, minus_one);
  }
  const double side = Lfs(schema::Vehicle(vehicle).ground_velocity_address() + 8);
  double side_drag = Fmuls(Fmuls(Fmuls(side, side), double(schema::CarData(data).aero_side())), k);
  side_drag = Fmuls(side_drag, scale);
  if (side > zero) {
    side_drag = Fmuls(side_drag, minus_one);
  }
  // The original's frame vectors (+80 to +191) are host vectors; the
  // vehicle's are read once each where the original reads them, and the
  // sums go into its accumulators with Vec3::AddTo's steps (vl::AddValue: the
  // accumulator read again after each store, w 1.0).
  {
    vl::Vector side_force;
    vl::Vector forward_force;
    vl::Vector total;
    vl::Vec4Scaled(side_force, vl::LoadVector(schema::Vehicle(vehicle).ground_side_address()),
                   side_drag);
    vl::Vec4Scaled(forward_force,
                   vl::LoadVector(schema::Vehicle(vehicle).ground_forward_address()), drag);
    vl::Vec3Sum(total, forward_force, side_force);
    const uint32_t accumulator = schema::Vehicle(vehicle).body_accumulator_address();
    vl::AddValue(accumulator, accumulator, total, false);
  }
  uint32_t r3 = schema::Vehicle(vehicle).body_accumulator_address();
  if (Lfs(schema::Vehicle(vehicle).ground_velocity_address()) > zero) {
    // The downforce: -(+96) x v^2 x 0.5, x car data +1812 into the front
    // wheels' accumulators, +1816 into the rear's.
    vl::Vector down;
    down.y = float(Fneg(Lfs(schema::Vehicle(vehicle).ground_up_address() + 4)));
    down.w = float(zero);
    const double half_v2 = Fmuls(forward2, rdata::Float(0x82001BE4));
    down.x = float(Fneg(Lfs(schema::Vehicle(vehicle).ground_up_address())));
    down.z = float(Fneg(Lfs(schema::Vehicle(vehicle).ground_up_address() + 8)));
    vl::Vector scaled;
    vl::Vector front;
    vl::Vector rear;
    vl::Vec4Scaled(scaled, down, half_v2);
    vl::Vec4Scaled(front, scaled, double(schema::CarData(CarData(vehicle)).unknown_1812()));
    vl::Vec4Scaled(rear, scaled, double(schema::CarData(CarData(vehicle)).unknown_1816()));
    const uint32_t accumulators = schema::Vehicle(vehicle).wheel_accumulators_address();
    vl::AddValue(accumulators + 16, accumulators + 16, front, false);
    vl::AddValue(accumulators, accumulators, front, false);
    vl::AddValue(accumulators + 48, accumulators + 48, rear, false);
    vl::AddValue(accumulators + 32, accumulators + 32, rear, false);
    r3 = schema::Vehicle(vehicle).wheel_accumulators_address() + 32;
  }
  // The engine's shake. (The original's zero at frame + 92 before
  // EngineTorque, which writes only below the frame, is overwritten before
  // it's read: the shake vector below holds it.)
  const double rpm = double(schema::Vehicle(vehicle).rpm());
  const uint32_t engine_data = CarData(vehicle);
  const double torque = VehicleEngineTorque(vehicle, rpm, f);
  r3 = vehicle;
  const double peak = double(schema::CarData(engine_data).engine_braking());
  const double per = Fdivs(torque, double(schema::CarData(engine_data).torque_copy()));
  const double c = rdata::Float(0x820021F4);
  const double one = kOneValue;
  double amount = Fmadds(Fsubs(one, peak), c, rdata::Float(0x82001FBC));
  const double phase = Fmadds(rpm, c, double(schema::Vehicle(vehicle).engine_shake()));
  schema::Vehicle(vehicle).set_engine_shake(float(phase));
  amount = Fmuls(amount, per);
  amount = Fmuls(amount, rdata::Float(0x82002A28));
  if (phase < one) {
    return r3;
  }
  const int32_t count = schema::Vehicle(vehicle).engine_shake_count();
  const int32_t step = count % 4;
  if (step == 0 || step == 2) {
    const double push = step == 0 ? Fmuls(amount, rdata::Float(0x82002A24)) : Fmuls(amount, c);
    const vl::Vector shake = {float(zero), float(push), float(zero), float(one)};
    const uint32_t accumulators = schema::Vehicle(vehicle).wheel_accumulators_address();
    vl::AddValue(accumulators, accumulators, shake, false);
    vl::AddValue(accumulators + 16, accumulators + 16, shake, false);
    r3 = schema::Vehicle(vehicle).wheel_accumulators_address() + 16;
  }
  const int32_t next = schema::Vehicle(vehicle).engine_shake_count();
  schema::Vehicle(vehicle).set_engine_shake(float(zero));
  schema::Vehicle(vehicle).set_engine_shake_count(next <= 4 ? next + 1 : 0);
  return r3;
}

namespace {

// UpdateWheelAxes' axes for one wheel: with s, c = SinCos(angle), the
// forward axis = forward c + side (-s) and the side axis = forward s + side
// c (the vehicle's axes, Vec4::Scaled and Vec3::Sum). The original's
// temporaries (its frame's +80 to +143) are host values.
void TurnedAxes(uint32_t vehicle, uint32_t wheel, double angle) {
  float sine, cosine;
  mm::SinCos(angle, sine, cosine);
  const double s = double(sine);
  const double c = double(cosine);
  const uint32_t side_at = schema::Vehicle(vehicle).ground_side_address();
  const uint32_t forward_at = schema::Vehicle(vehicle).ground_forward_address();
  vl::Vector side_part;
  vl::Vector forward_part;
  vl::Vector axis;
  vl::Vec4Scaled(side_part, vl::LoadVector(side_at), Fneg(s));
  vl::Vec4Scaled(forward_part, vl::LoadVector(forward_at), c);
  vl::Vec3Sum(axis, forward_part, side_part);
  vl::StoreVector(schema::VehicleWheel(wheel).forward_axis_address(), axis);
  vl::Vec4Scaled(side_part, vl::LoadVector(side_at), c);
  vl::Vec4Scaled(forward_part, vl::LoadVector(forward_at), s);
  vl::Vec3Sum(axis, forward_part, side_part);
  vl::StoreVector(schema::VehicleWheel(wheel).side_axis_address(), axis);
}

}  // namespace

uint32_t VehicleUpdateWheelAxes(uint32_t vehicle, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B1B00 Vehicle::UpdateWheelAxes");
  // Its frame's temporaries are host values (TurnedAxes, the contact's
  // velocity, the quaternion's sine and cosine).
  (void)frame;
  const uint32_t w0 = Wheel(vehicle, 0), w1 = Wheel(vehicle, 1);
  const uint32_t w2 = Wheel(vehicle, 2), w3 = Wheel(vehicle, 3);
  const double k_f8 = rdata::Float(0x820029F8);
  const double k_fc = rdata::Float(0x820029FC);
  const double cfbc = rdata::Float(0x82001FBC);
  // The front: the toe from the travel's angle (atan2 of +0 against the
  // lateral offset +24), car data +548, the steering +308 and +312.
  {
    const uint32_t data = CarData(vehicle);
    const double steer1 = double(schema::Vehicle(vehicle).front_right_angle());
    const double steer0 = double(schema::Vehicle(vehicle).front_left_angle());
    const double toe = Lfs(schema::CarDataAxle(schema::CarData(data).front_axle_address()).angles_address() + 8);
    const double a0 = double(float(c_runtime::Atan2(double(schema::VehicleWheel(w0).travel()), double(schema::VehicleWheel(w0).lateral_offset()))));
    const double a1 = double(float(c_runtime::Atan2(double(schema::VehicleWheel(w1).travel()), Fneg(double(schema::VehicleWheel(w1).lateral_offset())))));
    double t0 = Fmadds(double(schema::VehicleWheel(w0).force_integral_2()), k_fc, Fmuls(a0, k_f8));
    t0 = Fadds(t0, toe);
    schema::VehicleWheel(w0).set_toe(float(t0));
    const double angle0 = Fadds(t0, steer0);
    double t1 = Fmadds(double(schema::VehicleWheel(w1).force_integral_2()), k_fc, Fmuls(a1, cfbc));
    t1 = Fsubs(t1, toe);
    schema::VehicleWheel(w1).set_toe(float(t1));
    TurnedAxes(vehicle, w0, angle0);
    TurnedAxes(vehicle, w1, Fadds(double(schema::VehicleWheel(w1).toe()), steer1));
  }
  // The rear: no steering (+304 x 0.0), and the vehicle's axes into +2080
  // and +2064.
  {
    const double rear_steer = Fmuls(double(schema::Vehicle(vehicle).steering()), kZeroValue);
    vl::Vec4Copy(schema::VehicleAxle(schema::Vehicle(vehicle).rear_axle_address()).forward_axis_address(), schema::Vehicle(vehicle).ground_forward_address());
    vl::Vec4Copy(schema::VehicleAxle(schema::Vehicle(vehicle).rear_axle_address()).side_axis_address(), schema::Vehicle(vehicle).ground_side_address());
    const uint32_t data = CarData(vehicle);
    const double toe = Lfs(schema::CarDataAxle(schema::CarData(data).rear_axle_address()).angles_address() + 8);
    const double a2 = double(float(c_runtime::Atan2(double(schema::VehicleWheel(w2).travel()), double(schema::VehicleWheel(w2).lateral_offset()))));
    const double a3 = double(float(c_runtime::Atan2(double(schema::VehicleWheel(w3).travel()), Fneg(double(schema::VehicleWheel(w3).lateral_offset())))));
    const double k_f4 = rdata::Float(0x820029F4);
    const double m2 = Fmuls(double(schema::VehicleWheel(w2).force_integral_2()), k_f4);
    const double m3 = Fmuls(double(schema::VehicleWheel(w3).force_integral_2()), k_f4);
    double t2 = Fmsubs(a2, cfbc, m2);
    t2 = Fadds(t2, toe);
    schema::VehicleWheel(w2).set_toe(float(t2));
    const double angle2 = Fadds(t2, rear_steer);
    double t3 = Fmsubs(a3, k_f8, m3);
    t3 = Fsubs(t3, toe);
    schema::VehicleWheel(w3).set_toe(float(t3));
    TurnedAxes(vehicle, w2, angle2);
    TurnedAxes(vehicle, w3, Fadds(rear_steer, double(schema::VehicleWheel(w3).toe())));
  }
  // Per wheel: the contact's velocity and speeds, the camber and the
  // wheel's quaternion (about the x axis at 0x82638270).
  for (uint32_t w = 0; w < 4; w++) {
    const uint32_t wheel = Wheel(vehicle, w);
    CopyWord(schema::VehicleWheel(wheel).forward_speed_address(), schema::VehicleWheel(wheel).forward_speed_previous_address());
    const uint32_t data = guest::LoadU32(schema::Vehicle(vehicle).wheel_axle_data_address() + 4 * w);
    // The contact's velocity (the original's frame + 128) a host vector:
    // copied into the wheel's +192, and the dot products read those words.
    vl::Vector velocity;
    va::RigidBodyPointVelocity(velocity, schema::Vehicle(vehicle).body().address, schema::VehicleWheel(wheel).contact_point_address());
    vl::StoreVector(schema::VehicleWheel(wheel).contact_velocity_address(), velocity);
    schema::VehicleWheel(wheel).set_forward_speed(float(double(vl::Vec3DotOf(velocity, vl::LoadVector(schema::VehicleWheel(wheel).forward_axis_address())))));
    schema::VehicleWheel(wheel).set_side_speed(float(double(vl::Vec3DotOf(velocity, vl::LoadVector(schema::VehicleWheel(wheel).side_axis_address())))));
    double turn;
    if (w == 0 || w == 2) {
      const double a = double(float(c_runtime::Atan2(double(schema::VehicleWheel(wheel).travel()), double(schema::VehicleWheel(wheel).lateral_offset()))));
      schema::VehicleWheel(wheel).set_camber(float(Fnmsubs(a, double(schema::CarDataAxle(data).unknown_48()), Lfs(schema::CarDataAxle(data).angles_address()))));
      const double b = double(float(c_runtime::Atan2(double(schema::VehicleWheel(wheel).travel()), double(schema::VehicleWheel(wheel).lateral_offset()))));
      turn = Fnmsubs(b, double(schema::CarDataAxle(data).unknown_48()), Lfs(schema::CarDataAxle(data).angles_address() + 4));
    } else {
      const double a =
          double(float(c_runtime::Atan2(double(schema::VehicleWheel(wheel).travel()), Fneg(double(schema::VehicleWheel(wheel).lateral_offset())))));
      schema::VehicleWheel(wheel).set_camber(float(Fmsubs(a, double(schema::CarDataAxle(data).unknown_48()), Lfs(schema::CarDataAxle(data).angles_address()))));
      const double b =
          double(float(c_runtime::Atan2(double(schema::VehicleWheel(wheel).travel()), Fneg(double(schema::VehicleWheel(wheel).lateral_offset())))));
      turn = Fmsubs(b, double(schema::CarDataAxle(data).unknown_48()), Lfs(schema::CarDataAxle(data).angles_address() + 4));
    }
    // Into a host quaternion (its sine and cosine host values, not the
    // original's stack words), then the wheel's +48: the axis at 0x82638270
    // is .data, read from the image.
    vl::Vector quaternion;
    mm::QuaternionFromAxisAngle(quaternion, vl::LoadVector(0x82638270), turn);
    vl::StoreVector(schema::VehicleWheel(wheel).quaternion_address(), quaternion);
  }
  return schema::VehicleWheel(w3).quaternion_address();
}

uint32_t VehicleApplyForces(uint32_t vehicle, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B2CC0 Vehicle::ApplyForces");
  const uint32_t v = vehicle, f = frame;
  // The speed squared.
  const double speed = double(schema::Vehicle(v).speed());
  schema::Vehicle(v).set_speed_squared(float(Fmuls(speed, speed)));
  // The center of mass: the car data's +96 with wheels down, +112 in the
  // air, set when byte +3132 changes.
  const bool down = schema::Vehicle(v).wheels_on_ground() != 0;
  const uint8_t airborne = schema::Vehicle(v).upright();
  if (down ? airborne != 0 : airborne == 0) {
    schema::Vehicle(v).set_upright(uint8_t(down ? 0 : 1));
    const uint32_t offset = schema::Vehicle(v).car_data().address + (down ? 96 : 112);
    va::RigidBodySetCenterOfMass(schema::Vehicle(v).body().address, offset);
  }
  const uint32_t sum = schema::Vehicle(v).wheel_forces_ground_address();
  // The sum zeroed (the original's four 0.0 words at frame + 80, copied in).
  vl::StoreVector(sum, {std::bit_cast<float>(kZeroBits), std::bit_cast<float>(kZeroBits),
                        std::bit_cast<float>(kZeroBits), std::bit_cast<float>(kZeroBits)});
  // Two dot products the original drops.
  vl::Vec3DotOf(v, schema::Vehicle(v).ground_forward_address());
  vl::Vec3DotOf(schema::Vehicle(v).body_row2_address(), schema::Vehicle(v).ground_side_address());
  const double tip_limit_in_air = rdata::Float(kTipInAir);
  const double tip_limit_down = rdata::Float(kTipDown);
  const double tip_limit_upright = rdata::Float(kTipUpright);
  const uint32_t up = schema::Vehicle(v).body_row1_address();
  // The ground matrix (+144) read once: nothing below writes it (the body's
  // calls write the body; the stores here are the sum +368 and byte +3241).
  vl::Mat4 ground;
  for (uint32_t row = 0; row < 4; row++) {
    ground.r[row] = vl::LoadVector(schema::Vehicle(v).ground_matrix_address() + 16 * row);
  }
  for (uint32_t w = 0; w < 4; w++) {
    const uint32_t accumulator = schema::Vehicle(v).wheel_accumulators_address() + 16 * w;
    // The wheel's force in the ground frame (the original's frame + 112, a
    // host vector), summed, and given to the body at its contact point (the
    // wheel's +160: the original's copy of it at frame + 128 holds the same
    // words, read only by AddForceAt).
    vl::Vector ground_force;
    mm::InverseRotate(ground_force, ground, vl::LoadVector(accumulator));
    vl::AddValue(sum, sum, ground_force, false);
    const uint32_t point = schema::VehicleWheel(Wheel(v, w)).contact_point_address();
    va::RigidBodyAddForceAt(schema::Vehicle(v).body().address, accumulator, point);
    // Tipped too far: the angular velocity set to up x +96, or zero.
    uint32_t spin = 0;
    if (schema::Vehicle(v).wheels_on_ground() != 0) {
      schema::Vehicle(v).set_tipped(uint8_t(0));
      if (!(double(vl::Vec3DotOf(up, kUp)) < tip_limit_down)) {
        continue;
      }
      vl::Vec3Cross(f + 160, up, schema::Vehicle(v).ground_up_address());
      spin = f + 160;
    } else if (schema::Vehicle(v).tipped() == 0) {
      if (!(double(vl::Vec3DotOf(up, kUp)) < tip_limit_in_air)) {
        schema::Vehicle(v).set_tipped(uint8_t(1));
        continue;
      }
      vl::Vec3Cross(f + 176, up, schema::Vehicle(v).ground_up_address());
      spin = f + 176;
    } else {
      const double tilt = double(vl::Vec3DotOf(up, kUp));
      if (!(tilt < tip_limit_upright)) {
        continue;
      }
      for (uint32_t i = 0; i < 16; i += 4) {
        guest::StoreU32(f + 144 + i, guest::LoadU32(kZeroVector + i));
      }
      const uint32_t angular = va::RigidBodyAngularVelocity(schema::Vehicle(v).body().address);
      vl::Vector turning;  // the original's frame + 192
      vl::Vec3Cross(turning, vl::LoadVector(angular), vl::LoadVector(up));
      if (!(tilt > double(vl::Vec3DotOf(turning, vl::LoadVector(kUp))))) {
        continue;
      }
      spin = f + 144;
    }
    RigidBodySetAngularVelocity(schema::Vehicle(v).body().address, spin, f - 160);
  }
  // +80, +84 from +2976, +2980 by +376 and the summed force's x.
  const double a = Fmuls(double(schema::Vehicle(v).gauge_2()), Lfs(schema::Vehicle(v).wheel_forces_ground_address() + 8));
  const double b = Fmuls(double(schema::Vehicle(v).gauge_3()), Lfs(sum));
  schema::Vehicle(v).set_unknown_80(float(a));
  schema::Vehicle(v).set_unknown_84(float(b));
  // The body's force before (+2464), then +2608 added; at rest the
  // horizontal part cancelled.
  const uint32_t body = schema::Vehicle(v).body().address;
  vl::Vec4Copy(schema::Vehicle(v).body_force_address(), va::RigidBodyForce(body));
  va::RigidBodyAddForce(schema::Vehicle(v).body().address, schema::Vehicle(v).body_accumulator_address());
  // The force's words read in place in a host body.
  const uint32_t body_after = schema::Vehicle(v).body().address;
  const uint32_t force = va::RigidBodyForce(body_after);
  BodyWords(body_after).CopyOut(f + 112, force - body_after);
  if (schema::Vehicle(v).at_rest() != 0) {
    // fneg between an lfs and an stfs: the sign bit flipped.
    guest::StoreU32(f + 96, guest::LoadU32(f + 112) ^ 0x80000000u);
    const uint32_t z = guest::LoadU32(f + 120) ^ 0x80000000u;
    StoreBits(f + 100, kZeroBits);
    guest::StoreU32(f + 104, z);
    StoreBits(f + 108, kZeroBits);
    va::RigidBodyAddForce(schema::Vehicle(v).body().address, f + 96);
    StoreBits(schema::Vehicle(v).body_force_address(), kZeroBits);
    StoreBits(schema::Vehicle(v).body_force_address() + 8, kZeroBits);
  }
  vl::Vec4Copy(schema::Vehicle(v).body_torque_address(), va::RigidBodyTorque(schema::Vehicle(v).body().address));
  const uint32_t r3 = RigidBodyIntegrate(schema::Vehicle(v).body().address,
                                         double(schema::Vehicle(v).dt()), f - 208);
  // The body's word +516: bit 0 accelerating (throttle +284 above 0.5 in a
  // forward gear, +288 in reverse), bit 1 wheels on the ground.
  const int32_t gear = schema::Vehicle(v).gear();
  const double half = rdata::Float(kHalfConstant);
  const bool accelerating = (gear > 0 && double(schema::Vehicle(v).throttle()) > half) ||
                            (gear < 0 && double(schema::Vehicle(v).reverse_throttle()) > half);
  schema::RigidBody flags_body = schema::Vehicle(v).body();
  uint32_t bits = flags_body.flags();
  flags_body.set_flags(accelerating ? bits | 1 : bits & ~1u);
  flags_body = schema::Vehicle(v).body();
  bits = flags_body.flags();
  flags_body.set_flags(schema::Vehicle(v).wheels_on_ground() != 0 ? bits | 2 : bits & ~2u);
  return r3;
}

}  // namespace car_physics
