// The vehicle's physics step's updates (docs/functions/car-physics.md): see
// car_physics.h. Wheel w's 368-byte record is at vehicle + 416 + 368 w.

#include "car_physics/car_physics.h"
#include "car_physics/vehicle_host.h"

#include "car_physics/float_ops.h"
#include "car_physics/host_body.h"
#include "car_physics/step_scale.h"
#include "car_physics/vehicle_rdata.h"

#include "base/log.h"
#include "c_runtime/math.h"
#include "matrix_math/matrix_math.h"
#include "strings_and_font/steps.h"
#include "schema/car_physics.h"
#include "schema/vehicle_accessors.h"
#include "vehicle_accessors/vectors.h"
#include "vehicle_accessors/vehicle_accessors.h"

#include <algorithm>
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
constexpr uint32_t kWheelSideAxis = 128, kWheelForwardAxis = 144;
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
}

void RunMultiplyTranslation() {
  ITC_NATIVE_RUNNING("sub_820B0D68 Matrix::MultiplyTranslation");
}

// The translation matrix MultiplyTranslationWords builds (its rows' words),
// as a host matrix (the host-order plan's wave D).
vl::Mat4 TranslationMatrix(const vl::Vector& vector) {
  const uint32_t rows[16] = {kOneBits, 0, 0, 0, 0, kOneBits, 0, 0,
                             0, 0, kOneBits, 0, std::bit_cast<uint32_t>(vector.x),
                             std::bit_cast<uint32_t>(vector.y),
                             std::bit_cast<uint32_t>(vector.z), kOneBits};
  vl::Mat4 t;
  std::memcpy(&t, rows, sizeof(t));
  return t;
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

void MatrixMultiplyTranslation(vl::Mat4& out, const vl::Mat4& m, const vl::Vector& vector,
                               const TranslationIds& ids, uint32_t frame) {
  RunMultiplyTranslation();
  // The translation's words (the vector's bits read before out is written:
  // it may be one of out's rows), then out = m x it, noted as the original's
  // call with the data under the addresses the operands had (the
  // translation's the original's frame + 112).
  const vl::Mat4 t = TranslationMatrix(vector);
  mm::Multiply(out, m, t, {ids.out, ids.m, frame + 112}, 0x820B0E00);
}

void MatrixMultiplyTranslation(uint32_t out, const vl::Mat4& m, uint32_t m_id,
                               const vl::Vector& vector, uint32_t frame) {
  RunMultiplyTranslation();
  const vl::Mat4 t = TranslationMatrix(vector);
  vl::Mat4 product;
  mm::Multiply(product, m, t);
  // Stored as Matrix::Multiply stores it (at `out` rounded down to 16), then
  // noted.
  uint32_t w[16];
  std::memcpy(w, &product, sizeof(w));
  guest::StoreWords(out & ~0xFu, 16, w);
}

void VehicleTractionControl(schema::VehicleData* h, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B1790 Vehicle::TractionControl");
  // The original's integer conversions through its stack (frame - 16) are
  // host values: nothing reads those words.
  (void)frame;
  const double throttle = double(h->throttle);
  h->traction_active = uint8_t(0);
  const double half = rdata::Float(0x82001BE4);
  // The driven pair: the rear when the front's share is below 0.5.
  const uint32_t first = double(HCarData(h->car_data)->front_torque_share) < half ? 2 : 0;
  schema::VehicleWheelData* a = HWheelOf(h, first);
  schema::VehicleWheelData* b = HWheelOf(h, first + 1);
  const double limit = double(h->traction_limit);
  const double slip = Fmuls(Fadds(double(b->slip_long), double(a->slip_long)), half);
  const double spin = Fabs(Fadds(double(b->spin), double(a->spin)));
  const double threshold = rdata::Float(0x82000D44);
  const bool rising = slip > limit && Fmuls(spin, half) > threshold;
  double counted;
  if (DeltaStep()) {
    // Delta time's step (step_scale.h): the counter a float moved by the
    // step's share of 1 and kept to 0 .. 30; the field holds its whole part.
    DeltaStepState& state = DeltaStepStateOf(h);
    if (h->traction_counter != uint32_t(state.traction)) {
      state.traction = float(h->traction_counter);
    }
    double t = double(state.traction);
    t = rising ? std::min(t + StepScale(h), 30.0) : std::max(t - StepScale(h), 0.0);
    state.traction = float(t);
    h->traction_counter = uint32_t(state.traction);
    counted = double(state.traction);
  } else {
    if (rising) {
      const int32_t count = int32_t(h->traction_counter + 1);
      h->traction_counter = uint32_t(uint32_t(count));
      // The count against the same threshold (as the original).
      if (IntegerFloat(count) > threshold) {
        h->traction_counter = uint32_t(30);
      }
    } else {
      const int32_t count = int32_t(h->traction_counter - 1);
      h->traction_counter = uint32_t(uint32_t(count));
      if (count < 0) {
        h->traction_counter = uint32_t(0);
      }
    }
    counted = IntegerFloat(int32_t(h->traction_counter));
  }
  const double per = rdata::Float(0x820029EC);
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
  h->throttle = float(cut);
  if (!(throttle == cut)) {
    h->traction_active = uint8_t(1);
  }
}

void VehicleUpdateTireGrip_Original(schema::VehicleData* h) {
  ITC_NATIVE_RUNNING("sub_820B1FB8 Vehicle::UpdateTireGrip");
  const double low = rdata::Float(0x82002A00);
  const double high = rdata::Float(0x8200296C);
  const double one = kOneValue;
  const double camber_scale = rdata::Float(0x82002808);
  const double zero = kZeroValue;
  for (uint32_t w = 0; w < 4; w++) {
    schema::VehicleWheelData* hw = HWheelOf(h, w);
    if (hw->on_ground == 0) {
      hw->grip = float(zero);
      hw->force_limit = float(zero);
      continue;
    }
    const uint32_t record = HAt(h->wheel_axles_0, 4 * w);
    const uint32_t data = HAt(h->wheel_axle_data_0, 4 * w);
    const double surface = VehicleSurfaceValue12(h, w);
    const double camber = Fadds(double(h->roll), double(hw->camber));
    const double rated = Fmuls(double(HCarDataAxle(data)->unknown_140), double(HCarDataAxle(data)->unknown_144));
    const double loss = Fabs(Fmuls(camber, camber_scale));
    double ratio = Fmuls(Fdivs(double(hw->load), rated), high);
    const double kept = Fsubs(one, loss);
    if (ratio > high) {
      ratio = high;
    } else if (ratio < low) {
      ratio = low;
    }
    const double force = TireMagicFormula(0x82600D20, ratio);
    double grip = Fmuls(double(HCarDataAxle(data)->unknown_148), force);
    grip = Fmuls(grip, kept);
    grip = Fmuls(grip, surface);
    if (grip < zero) {
      grip = zero;
    }
    grip = Fmuls(double(HAxle(record)->grip), grip);
    hw->grip = float(grip);
    double limit = Fmuls(double(HCarDataAxle(data)->unknown_140), double(HCarDataAxle(data)->unknown_144));
    limit = Fmuls(limit, double(h->grip_scale));
    hw->force_limit = float(Fmuls(limit, grip));
  }
}

void VehicleUpdateEngineTorque(schema::VehicleData* h) {
  ITC_NATIVE_RUNNING("sub_820B22D8 Vehicle::UpdateEngineTorque");
  const uint32_t data = h->car_data;
  const int32_t gear = h->gear;
  const double limiter_rpm = double(HCarData(data)->rev_limit_normalized);
  double throttle = double(gear == -1 ? h->reverse_throttle : h->throttle);
  const double zero = kZeroValue;
  // The rev limiter: its timer +2244 runs down, the throttle cut meanwhile;
  // set again at the limiter's rpm. The step that sets it keeps the
  // throttle: one 1/60 s step on, then ~0.05 s cut. With delta time's
  // shorter steps the free window stays 1/60 s long (the timer is set
  // 1/60 - dt above 0.05 and the throttle is cut only below 0.05), so the
  // limiter's duty cycle doesn't change with the step. A longer step has the
  // window's share of the throttle, and the time it runs past a cycle's end
  // (the timer below 0) comes off the next cycle's cut.
  const double timer = double(h->rev_limiter);
  if (timer > zero) {
    double left = Fsubs(timer, double(h->dt));
    if (DeltaStep() && left < 1e-5) {
      // The timer's float sum of short steps can end a hair above 0.0 at
      // the window's end, which would cut one step more each cycle: ended.
      left = std::min(left, -1e-7);
    }
    h->rev_limiter = float(left);
    if (left < zero) {
      h->unknown_2248 = uint8_t(0);
    }
    if (!DeltaStep() || left < rdata::Float(0x82002204)) {
      throttle = zero;
    }
  } else if (!(double(h->rpm) < limiter_rpm)) {
    if (DeltaStep()) {
      const double window = rdata::Float(0x820029E8), dt = double(h->dt);
      double left = rdata::Float(0x82002204) + Fsubs(window, dt);
      if (dt > window) {
        left += timer;  // (0 or less here)
        throttle *= window / dt;
      }
      h->rev_limiter = float(left);
    } else {
      SetHBits(h->rev_limiter, rdata::Bits(0x82002204));
    }
    h->unknown_2248 = uint8_t(1);
  } else {
    h->rev_limiter = float(zero);
    h->unknown_2248 = uint8_t(0);
  }
  // The clutch: no throttle while it's out, without the handbrake, between
  // gears.
  const double clutch = double(h->clutch);
  const double one = kOneValue;
  if (!(clutch == one) && double(h->handbrake) == zero) {
    const int32_t next = h->gear_previous;
    if (next != 0 && gear != 0 && next < gear) {
      throttle = zero;
    }
  }
  const double rpm = double(h->rpm);
  h->throttle_used = float(throttle);
  const double curve = VehicleEngineTorque(h, rpm);
  const double peak = Fmuls(double(HCarData(data)->engine_braking), curve);
  double torque = Fmuls(double(h->torque_scale), peak);
  torque = Fmuls(torque, throttle);
  if (h->nitrous_on != 0) {
    // Nitrous above an rpm, while it lasts.
    const double from = Fmuls(double(HCarData(data)->idle_rpm), rdata::Float(0x820029D4));
    bool stop = false;
    if (!(from < rpm)) {
      stop = true;
    } else {
      const double left = double(h->nitrous_value);
      if (!(left == zero) && throttle > rdata::Float(0x82001BE4)) {
        const double boost = Fmuls(double(h->nitrous_factor), throttle);
        // The drain: the throttle a 1/60 s step (its share of it with
        // delta time's step).
        const double rest =
            DeltaStep() ? Fsubs(left, throttle * StepScale(h)) : Fsubs(left, throttle);
        h->nitrous_value = float(rest);
        torque = Fmuls(boost, torque);
        if (!(rest > zero)) {
          h->nitrous_value = float(zero);
          stop = true;
        }
      }
    }
    if (stop) {
      h->nitrous_on = uint8_t(0);
    }
  }
  // Engine braking.
  const double off = Fsubs(one, throttle);
  const double idle = double(HCarData(data)->idle_rpm);
  torque = Fmuls(double(h->oil_factor), torque);
  const double above = Fsubs(rpm, idle);
  const double braking_scale = double(HCarData(data)->engine_braking_2);
  const double range = Fsubs(limiter_rpm, idle);
  double braking = Fmuls(above, off);
  braking = Fmuls(braking, braking_scale);
  braking = Fmuls(braking, peak);
  const double net = Fsubs(torque, Fdivs(braking, range));
  h->engine_torque = float(net);
  h->engine_torque_2236 = float(net);
  if (gear != 0 && !(clutch == zero)) {
    h->engine_torque_2236 = float(net);
    if (gear != -1) {
      return;
    }
    h->engine_torque_2236 = float(Fmuls(net, rdata::Float(0x82001BE0)));
    return;
  }
  h->engine_torque_2236 = float(net);
}

void VehicleUpdateBrakeHeat(schema::VehicleData* h) {
  ITC_NATIVE_RUNNING("sub_820B35C8 Vehicle::UpdateBrakeHeat");
  const double speed = double(h->speed);
  const double speed2 = Fmuls(speed, speed);
  const double dt = double(h->dt);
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
    schema::VehicleWheelData* hw = HWheelOf(h, w);
    if (double(h->brake) > zero) {
      const uint32_t data = h->car_data;
      if (double(w < 2 ? HCarData(data)->front_brake : HCarData(data)->rear_brake) > zero) {
        double heat = Fmuls(double(hw->spin), double(HCarDataFrontAxleOf(HCarData(data))->radius));
        heat = Fmuls(heat, double(hw->brake_force));
        heat = Fmuls(heat, double(h->dt));
        added = Fmuls(heat, Lfs(0x82600CD4));
      }
    }
    double t = Fadds(added, double(hw->brake_heat));
    hw->brake_heat = float(t);
    const double span = Fsubs(double(HCarData(h->car_data)->brake_heat_limit), ambient);
    const double cool = Fdivs(Fmuls(Fsubs(t, ambient), cooling), span);
    t = Fsubs(t, cool);
    hw->brake_heat = float(t);
    const double t_max = double(HCarData(h->car_data)->brake_heat_limit);
    if (t < ambient) {
      t = ambient;
    } else if (t_max < t) {
      t = t_max;
    }
    hw->brake_heat = float(t);
    if (!(double(h->brake) > zero) || !(added > cooling)) {
      continue;
    }
    const uint32_t data = h->car_data;
    const double fade_from = double(HCarData(data)->brake_heat_start);
    if (!(t > fade_from)) {
      continue;
    }
    double fade = Fdivs(Fsubs(t, fade_from), double(HCarData(data)->brake_heat_limit));
    // The build-up: 0.2 x the excess a 1/60 s step (no reader of the fade
    // in src/; scaled anyway with delta time's step).
    fade = Fmadds(fade, DeltaStep() ? fade_rate * StepScale(h) : fade_rate,
                  double(h->brake_fade));
    h->brake_fade = float(fade);
    if (fade < zero) {
      fade = zero;
    } else if (fade > fade_max) {
      fade = fade_max;
    }
    h->brake_fade = float(fade);
  }
  double fade = Fnmsubs(double(h->dt), rdata::Float(0x82001BE4),
                        double(h->brake_fade));
  h->brake_fade = float(fade);
  if (fade < zero) {
    fade = zero;
  } else if (fade > fade_max) {
    fade = fade_max;
  }
  h->brake_fade = float(fade);
  h->brake_fade_copy = float(fade);
}

void VehicleUpdateBackfire(schema::VehicleData* h, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B3788 Vehicle::UpdateBackfire");
  // The original's integer conversions through its stack (frame - 16 and
  // - 8) are host values: nothing reads those words.
  (void)frame;
  schema::CarDataData* const ecd = HCarData(h->car_data);
  const double top = double(ecd->rev_limit_normalized);
  const double from_rpm = Fmuls(top, rdata::Float(0x82002A3C));
  const double half_rpm = Fmuls(top, rdata::Float(0x82001BE4));
  const double zero = kZeroValue;
  if (h->unknown_2512 == 0) {
    h->backfire_strength = float(zero);
    h->backfire = uint8_t(0);
    h->backfire_charge = float(zero);
    return;
  }
  const double throttle = double(h->throttle_used);
  const double dt = double(h->dt);
  double charge;
  // The charge builds on throttle at high rpm in a forward gear.
  if (throttle > rdata::Float(0x82001070) && double(h->rpm) > half_rpm &&
      h->gear > 0 &&
      h->backfire_latch == 0) {
    const int64_t gear = h->gear;
    const int64_t count = int32_t(h->unknown_2524);
    double rate = rdata::Float(0x82002A38);
    if (ecd->turbo != 0) {
      rate = Fmuls(double(ecd->boost_1620), rate);
    }
    const double counted = double(float(double(count)));
    const double geared = double(float(double(gear)));
    const double k = Fdivs(Fmuls(counted, dt), geared);
    charge = Fmadds(k, rate, double(h->backfire_charge));
  } else {
    charge = Fsubs(double(h->backfire_charge), dt);
  }
  const int64_t count = int32_t(h->unknown_2524);
  h->backfire_charge = float(charge);
  const double counted = IntegerFloat(count);
  // The cap's margin above 5 is a 1/60 s step's (the charge, which runs
  // down by dt a step, holds above 5 for 4 x the count steps): 1/60 s in
  // place of dt with delta time's step.
  const double full = Fmadds(Fmuls(DeltaStep() ? rdata::Float(0x820029E8) : dt, counted),
                             rdata::Float(0x820021F8), rdata::Float(0x820021F4));
  const double ready = rdata::Float(0x820021F4);
  if (charge < zero) {
    charge = zero;
  } else if (full < charge) {
    charge = full;
  }
  h->backfire_charge = float(charge);
  if (charge < ready) {
    const uint8_t latched = h->backfire_latch;
    h->backfire_strength = float(zero);
    h->backfire = uint8_t(0);
    if (latched != 0) {
      h->backfire_charge = float(zero);
    }
    h->backfire_latch = uint8_t(0);
    return;
  }
  // Charged: it fires when the throttle drops, or on a shift.
  const double dropped = Fsubs(double(h->throttle_used_previous), throttle);
  bool fire = dropped > rdata::Float(0x82002208);
  if (!fire && h->unknown_2281 != 0 &&
      uint32_t(h->gear_previous) != 0) {
    fire = true;
  }
  if (!fire) {
    if (h->backfire_latch != 0) {
      fire = true;
    } else {
      h->backfire_latch = uint8_t(0);
      h->backfire_strength = float(zero);
      h->backfire = uint8_t(0);
      return;
    }
  }
  const double rpm = double(h->rpm);
  const int32_t gear = h->gear;
  if (!(rpm > from_rpm) || gear <= 0) {
    h->backfire_charge = float(zero);
    h->backfire_strength = float(zero);
    h->backfire = uint8_t(0);
    return;
  }
  double strength = Fsubs(rpm, from_rpm);
  h->backfire = uint8_t(1);
  const double range = double(ecd->rev_limit_normalized);
  h->backfire_charge = float(zero);
  h->backfire_latch = uint8_t(0);
  strength = Fdivs(strength, range);
  strength = Fmuls(strength, counted);
  strength = Fdivs(strength, IntegerFloat(gear));
  h->backfire_strength = float(strength);
}

void VehicleUpdateTireWear(schema::VehicleData* h, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B39C8 Vehicle::UpdateTireWear");
  (void)frame;
  const double one = kOneValue;
  const double zero = kZeroValue;
  if (h->tire_wear_mode == 0) {
    for (uint32_t w = 0; w < 4; w++) {
      HWheelOf(h, w)->tire_wear = float(zero);
    }
  } else {
    // The four wheels' shares (the original's frame + 80 to + 92, zeroed):
    // host floats.
    float shares[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    // The cap is a 1/60 s step's (0.05): its share with delta time's step.
    const double cap = DeltaStep() ? rdata::Float(0x82002204) * StepScale(h)
                                   : rdata::Float(0x82002204);
    const double scale = rdata::Float(0x82001FBC);
    const double mode2 = rdata::Float(0x8200299C);
    const double mode1 = rdata::Float(0x820029A0);
    const double rate = rdata::Float(0x82002A44);
    for (uint32_t w = 0; w < 4; w++) {
      schema::VehicleWheelData* hw = HWheelOf(h, w);
      if (!(double(hw->tire_wear) < one)) {
        continue;
      }
      const uint32_t data = HAt(h->wheel_axle_data_0, 4 * w);
      const double surface = VehicleSurfaceValue16(h, w);
      double wear = Fmuls(double(hw->load), double(hw->slip_speed));
      const double k = double(h->unknown_2436);
      const double dt = double(h->dt);
      const double tire = double(HCarDataAxle(data)->unknown_180_x);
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
      const uint32_t mode = h->tire_wear_mode;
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
      float& at = HWheelOf(h, w)->tire_wear;
      const double worn = Fadds(double(at), each);
      at = float(worn);
      if (worn > one) {
        at = float(one);
      }
    }
  }
  // Each axle's grip from its tires' mean wear.
  const double brake_scale = rdata::Float(0x82002A40);
  const double half = rdata::Float(0x82001BE4);
  for (uint32_t axle = 0; axle < 2; axle++) {
    const double worn_b = double(HWheelOf(h, 2 * axle + 1)->tire_wear);
    const uint32_t data = HAt(h->wheel_axle_data_0, 8 * axle);
    schema::CarDataAxleData* cda = HCarDataAxle(data);
    const double worn_a = double(HWheelOf(h, 2 * axle)->tire_wear);
    const double sum = Fadds(worn_b, worn_a);
    const double mix = double(h->unknown_2628);
    const double rest = Fsubs(one, mix);
    const uint32_t record = HAt(h->wheel_axles_0, 8 * axle);
    const double other = Fmuls(double(cda->unknown_180_w), mix);
    const double mean = Fmuls(sum, half);
    double loss = Fmuls(mean, mean);
    double grip = Fmadds(rest, double(cda->unknown_180_z), other);
    loss = Fmuls(loss, loss);
    if (h->unknown_2625 != 0) {
      loss = zero;
    }
    HAxle(record)->grip = float(grip);
    if (h->unknown_2383 != 0 && double(h->brake) > one) {
      grip = Fmuls(grip, brake_scale);
      HAxle(record)->grip = float(grip);
    }
    const double kept = Fnmsubs(double(cda->unknown_180_y), loss, one);
    HAxle(record)->grip = float(Fmuls(kept, double(HAxle(record)->grip)));
  }
}

uint32_t VehicleUpdateSteering_Original(schema::VehicleData* h, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B18B8 Vehicle::UpdateSteering");
  (void)frame;
  const uint32_t data = h->car_data;
  const double zero = kZeroValue;
  const double full = double(HCarData(data)->max_steering_angle);
  double over = Fsubs(Fabs(double(h->speed)), rdata::Float(0x820029F0));
  if (over < zero) {
    over = zero;
  }
  double limit = full;
  if (h->speed_sensitive_steering == 1) {
    const double k = double(HCarData(data)->steering_328);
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
  const uint32_t body = h->body;
  // The row (the original's frame + 80) a host vector.
  const vl::Vector m1 = LoadBodyVector(body, kBodyMatrix + 16);
  const vl::Vector row = {m1.x, m1.y, m1.z, std::bit_cast<float>(kZeroBits)};
  const double yaw =
      double(vl::Vec3DotOf(row, vl::LoadVector(va::RigidBodyAngularVelocity(body))));
  const double counter = Fmsubs(double(h->slip_term), Lfs(0x82600D38),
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
  const double input = double(h->steering_input);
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
    const double wheelbase = double(HCarData(data)->wheelbase);
    const double track = double(HCarData(data)->front_track);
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
  SetHBits(h->steering_previous, HBits(h->steering));
  h->steering = float(steer);
  if (positive) {
    h->front_right_angle = float(steer);
    h->front_left_angle = float(inner);
  } else {
    h->front_right_angle = float(inner);
    h->front_left_angle = float(steer);
  }
  const double stored = double(h->steering);
  h->steering_limit_left = float(left);
  h->steering_limit_right = float(right);
  double clamped = Fneg(full);
  if (!(stored < clamped)) {
    clamped = full < stored ? full : stored;
  }
  const double v384 = double(h->ground_velocity_x);
  if (DeltaStep()) {
    // Half kept a 1/60 s step: pow(0.5, the step's share) kept.
    const double kept = PerStep(rdata::Float(0x82001BE4), StepScale(h));
    h->steering_smoothed =
        float(double(h->steering_smoothed) * kept + clamped * (1.0 - kept));
  } else {
    const double smoothed = Fadds(double(h->steering_smoothed), clamped);
    h->steering_smoothed = float(Fmuls(smoothed, rdata::Float(0x82001BE4)));
  }
  const double k = Fdivs(v384, double(HCarData(h->car_data)->wheelbase));
  h->unknown_3116 = float(Fmuls(k, stored));
  return true;
}

// sub_820B0340 (its lifted body): the forward gear's share from the car
// data's axle table (+184: +0 a divisor, +4 a scale, +8 on 16 floats):
// x = min([+184] / the vehicle's +52 x `f1`, 1.0) x [0x820029D0]; its
// integer part (fctidz, its low word: the original stores it to its stack
// and reads it back, a host value here); 15: the last float (+68), else
// the floats at +8 + 4 x i and +12 + 4 x i blended by x's fraction (fmadds).
// Returns +4 x that (f1).
double VehicleAxleTableShare(schema::VehicleData* h, double f1) {
  ITC_NATIVE_RUNNING("sub_820B0340 Vehicle::AxleTableShare");
  const uint32_t data = h->car_data;
  const schema::CarDataData* cd = HCarData(data);
  // The table's words read in place (CarDataFloat: its offsets in the car
  // data).
  const auto table = [cd, data](uint32_t at) { return CarDataFloat(cd, data, 184 + at); };
  double x = Fdivs(table(0), double(h->unknown_52));
  const double one = kOneValue;
  x = Fmuls(x, f1);
  if (x > one) {
    x = one;
  }
  x = Fmuls(x, rdata::Float(0x820029D0));
  const uint32_t index = uint32_t(uint64_t(strings_and_font::steps::Fctidz(x)));
  double share;
  if (index == 15) {
    share = table(68);
  } else {
    const double whole = double(float(double(int64_t(index))));
    const double above = table(uint32_t(index + 3) << 2);
    const double below = table(uint32_t(index + 2) << 2);
    const double fraction = Fsubs(x, whole);
    const double rest = Fsubs(one, fraction);
    share = Fmadds(below, rest, Fmuls(above, fraction));
  }
  return Fmuls(table(4), share);
}

bool VehicleUpdateTorqueSplit(schema::VehicleData* h, uint32_t sp) {
  ITC_NATIVE_RUNNING("sub_820B2100 Vehicle::UpdateTorqueSplit");
  (void)sp;
  const uint32_t data = h->car_data;
  const double one = kOneValue;
  const double front = double(HCarData(data)->front_torque_share);
  const double rear = Fsubs(one, front);
  const double zero = kZeroValue;
  const bool split = !(front == zero) && !(rear == zero);
  const uint32_t mode = h->drive_type;
  SetHBits(HFrontAxleOf(h)->torque_share, HBits(HCarData(data)->front_torque_share));
  HRearAxleOf(h)->torque_share = float(rear);
  if (!split) {
    return true;
  }
  const double half = rdata::Float(0x82001BE4);
  // The wheels' loads (+280).
  auto load = [&](uint32_t w) { return double(HWheelOf(h, w)->load); };
  if (mode == 2 && h->gear > 0) {
    // A forward gear: the front share moved by the axle table's share
    // (sub_820B0340, from the vehicle's +80) of the difference in the
    // wheels' +248 between the axles; the front's at most the constant
    // 0x82001BE4, the rear's at least it. (The words the original writes in
    // its frame, 96 bytes below `sp`, aren't written: nothing reads them.)
    const double share = double(HCarData(data)->front_torque_share);
    double front_share = share;
    double rear_share = Fsubs(one, share);
    const double rear_sum = Fadds(double(HWheelOf(h, 3)->spin), double(HWheelOf(h, 2)->spin));
    const double front_sum = Fadds(double(HWheelOf(h, 1)->spin), double(HWheelOf(h, 0)->spin));
    const double difference = Fabs(Fsubs(rear_sum, front_sum));
    const double axle = VehicleAxleTableShare(h, Fabs(double(h->unknown_80)));
    const double moved = Fmuls(axle, Fmuls(difference, half));
    front_share = Fadds(moved, front_share);
    rear_share = Fsubs(rear_share, moved);
    if (front_share > half) {
      front_share = half;
    }
    if (rear_share < half) {
      rear_share = half;
    }
    HFrontAxleOf(h)->torque_share = float(front_share);
    HRearAxleOf(h)->torque_share = float(rear_share);
    return true;
  }
  if (mode == 2) {
    // Not in a forward gear.
    HFrontAxleOf(h)->torque_share = float(double(HCarData(data)->front_torque_share));
    HRearAxleOf(h)->torque_share = float(Fsubs(one, double(HCarData(data)->front_torque_share)));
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
    const double least = double(HCarData(data)->front_torque_share);
    share = Fsubs(one, Fdivs(f, total));
    if (share < least) {
      share = least;
    } else if (share > half) {
      share = half;
    }
  } else if (mode - 4 <= 1) {
    share = double(HCarData(data)->front_torque_share);
    if (h->gear > 0) {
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
  HFrontAxleOf(h)->torque_share = float(share);
  HRearAxleOf(h)->torque_share = float(Fsubs(one, share));
  return true;
}

void VehicleUpdateTurbo(schema::VehicleData* h) {
  ITC_NATIVE_RUNNING("sub_820B24A8 Vehicle::UpdateTurbo");
  schema::CarDataData* const ecd = HCarData(h->car_data);
  const double one = kOneValue;
  const bool turbo = ecd->turbo != 0;
  const double max_boost = turbo ? double(ecd->boost_1620) : one;
  const int32_t gear = h->gear;
  const double boost = double(h->boost);
  const double zero = kZeroValue;
  double throttle;
  double cap;
  if (gear == -1) {
    throttle = double(h->reverse_throttle);
    cap = one;
  } else {
    throttle = double(h->throttle);
    if (gear == 0) {
      cap = one;
    } else {
      if (gear != 1 && !(double(h->shift_timer) == zero)) {
        throttle = zero;
      }
      cap = max_boost;
    }
  }
  const double rpm = double(h->rpm);
  const double k = double(ecd->boost_1616);
  double pressure;
  if (boost > one) {
    pressure = Fmuls(Fmuls(k, rpm), rpm);
  } else {
    pressure = Fmuls(rpm, k);
  }
  pressure = Fmuls(pressure, throttle);
  const double floor = rdata::Float(0x82002A14);
  const double target = throttle == zero ? floor : Fadds(boost, pressure);
  // The spool's 0.1 and the cap's 0.4 are a 1/60 s step's lerps: with
  // delta time's step, 1 - pow(1 - k, the step's share) (`rate` too below).
  const bool scaled = DeltaStep();
  const double rate = scaled ? 1.0 - PerStep(1.0 - rdata::Float(0x82002A10), StepScale(h))
                             : rdata::Float(0x82002A10);
  // With the throttle on, the target moves with boost (boost + pressure),
  // so the spool is a plain increment of 0.1 x pressure a 1/60 s step: its
  // share is linear in the step. Only toward the fixed floor (no throttle)
  // is it a lerp.
  const double spool =
      scaled ? (throttle == zero ? 1.0 - PerStep(1.0 - rdata::Float(0x82001FBC), StepScale(h))
                                 : rdata::Float(0x82001FBC) * StepScale(h))
             : rdata::Float(0x82001FBC);
  double now;
  if (scaled && throttle != zero && boost > cap) {
    // Above the cap a 1/60 s step adds 0.1 x pressure and then pulls 0.4
    // toward the cap: the excess e goes to 0.6 e + 0.06 pressure, settling
    // at E = 0.15 x pressure. The step's share of that map (its
    // fractional iterate) keeps the same settling point at any step.
    const double kept = 1.0 - rdata::Float(0x82002A10);
    const double settle = kept * rdata::Float(0x82001FBC) / rdata::Float(0x82002A10) * pressure;
    now = cap + settle + PerStep(kept, StepScale(h)) * (Fsubs(boost, cap) - settle);
    h->boost = float(now);
  } else {
    now = Fmadds(Fsubs(target, boost), spool, boost);
    h->boost = float(now);
    if (now > cap) {
      now = Fmadds(Fsubs(cap, now), rate, now);
      h->boost = float(now);
    }
  }
  if (!turbo) {
    return;
  }
  h->blow_off_open = uint8_t(0);
  if (ecd->blow_off != 0) {
    // The blow-off valve.
    // -3.0 or + the throttle a 1/60 s step (their share with delta time's).
    const double share = scaled ? StepScale(h) : 1.0;
    double held;
    if (throttle == zero) {
      held = scaled ? Fsubs(double(h->blow_off), rdata::Float(0x820021E4) * share)
                    : Fsubs(double(h->blow_off), rdata::Float(0x820021E4));
    } else {
      held = scaled ? Fadds(double(h->blow_off), throttle * share)
                    : Fadds(double(h->blow_off), throttle);
    }
    h->blow_off = float(held);
    double clamped;
    if (held < zero) {
      clamped = zero;
    } else {
      clamped = rdata::Float(0x82002A0C);
      if (!(held > clamped)) {
        clamped = held;
      }
    }
    const double current = double(h->boost);
    h->blow_off = float(clamped);
    const double half = rdata::Float(0x82001BE4);
    if (Fmuls(max_boost, rdata::Float(0x82001070)) > current &&
        Fmuls(Fsubs(max_boost, one), half) < current && throttle == zero &&
        boost > current &&
        !(double(h->unknown_2220) < Fmuls(double(ecd->rev_limit), half))) {
      // The test looks two 1/60 s steps ahead with delta time's step too
      // (a threshold, not a rate); the cap's pull below takes the scaled
      // `rate`.
      const double limit = Fmuls(max_boost, half);
      const double factor = Fmadds(clamped, rdata::Float(0x82002A08), one);
      double grown = current;
      for (int i = 0; i < 2; i++) {
        grown = Fmuls(factor, grown);
        if (grown > limit) {
          h->blow_off_open = uint8_t(1);
          break;
        }
      }
      if (h->blow_off_open != 0) {
        // The cut multiplies boost by 1 + (factor - 1) x 0.4 a 1/60 s step
        // (its target moves with boost): with delta time's step, that
        // factor raised to the step's share.
        double cut = scaled ? current * PerStep(1.0 + (factor - 1.0) * rdata::Float(0x82002A10),
                                                StepScale(h))
                            : Fmadds(Fmsubs(factor, current, current), rate, current);
        h->boost = float(cut);
        if (cut > cap) {
          cut = Fmadds(Fsubs(cap, cut), rate, cut);
          h->boost = float(cut);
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
        h->wastegate = float(v);
        open = 1;
        set = true;
      }
    }
    if (!set) {
      h->wastegate = float(zero);
    }
    h->wastegate_open = uint8_t(open);
  }
  // The torque factor.
  double factor = Fdivs(Fsubs(max_boost, double(h->boost)), Fsubs(max_boost, floor));
  factor = Fnmsubs(factor, double(ecd->boost_1612), one);
  h->turbo_torque_factor = float(factor);
  if (factor > one) {
    h->turbo_torque_factor = float(one);
  }
}

uint32_t VehicleUpdateTireForces_Original(schema::VehicleData* h, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B3F80 Vehicle::UpdateTireForces");
  const uint32_t f = frame;
  const double one = kOneValue;
  // The driven axles: their base value plus the share of the clutch's
  // torque.
  {
    const double open = Fsubs(one, double(h->clutch));
    const uint32_t mode = h->drive_type;
    const uint32_t data = h->car_data;
    schema::VehicleAxleData* front = HFrontAxleOf(h);
    schema::VehicleAxleData* rear = HRearAxleOf(h);
    const schema::CarDataAxleData* front_data = HCarDataFrontAxleOf(HCarData(data));
    const schema::CarDataAxleData* rear_data = HCarDataRearAxleOf(HCarData(data));
    const double drive = Fmuls(Fmuls(open, double(h->unknown_2320)), rdata::Float(0x82001BE4));
    if (mode < 1) {
      front->inertia = float(Fmadds(double(front->torque_share), drive, double(front_data->wheel_inertia)));
      rear->inertia = float(double(rear_data->wheel_inertia));
    } else if (mode == 1) {
      SetHBits(front->inertia, HBits(front_data->wheel_inertia));
      rear->inertia = float(Fmadds(double(rear->torque_share), drive, double(rear_data->wheel_inertia)));
    } else {
      front->inertia = float(Fmadds(double(front->torque_share), drive, double(front_data->wheel_inertia)));
      rear->inertia = float(Fmadds(double(rear->torque_share), drive, double(rear_data->wheel_inertia)));
    }
  }
  const double minus_one = rdata::Float(0x82001BE0);
  const double least = rdata::Float(0x82002A54);
  const double zero = kZeroValue;
  uint32_t r3 = kR3Vehicle;  // the vehicle (VehicleR3)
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
    // The wheel's record found once (VehicleWheel's fields by offset, the
    // same words; lone 4-byte fields in the host's order since the
    // host-order plan's wave C): read and written in place in the original's
    // order.
    schema::VehicleWheelData* hw = HWheelOf(h, w);
    const vl::HostWords wr(hw);
    const uint32_t data = HAt(h->wheel_axle_data_0, 4 * w);
    const uint32_t body = h->body;
    // The rolling speed (+96: x, 0, 0, 0) and the ground's (+80: along
    // +144, 0, along +128, 0).
    const double rolling = Fmuls(double(wr.F(kWheelSpin)), double(HCarDataAxle(data)->radius));
    t.SetF(140, float(zero));
    t.SetF(108, float(zero));
    t.SetF(92, float(zero));
    t.SetF(100, float(zero));
    t.SetF(104, float(zero));
    t.SetF(96, float(rolling));
    {
      vl::Vector velocity;
      va::RigidBodyPointVelocity(velocity, body, HVec(hw->position_x));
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
    // 0.0006 / the substep: 0.36 m/s at the 1/600 s substep, kept at that
    // with delta time's step (shorter substeps would raise it).
    const double low = Fdivs(least, DeltaStep() ? rdata::Float(0x820029E4)
                                                : double(h->substep_dt));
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
    double drag = Fmuls(VehicleSurfaceValue20(h, w), double(wr.F(kWheelForceLimit)));
    double g = double(t.F(80));
    fl = Fnmsubs(Fmuls(drag, g), g, fl);
    drag = Fmuls(VehicleSurfaceValue20(h, w), double(wr.F(kWheelForceLimit)));
    g = double(t.F(88));
    wr.SetF(kWheelLongitudinalForce, float(fl));
    fs = Fnmsubs(Fmuls(drag, g), g, fs);
    wr.SetF(kWheelLateralForce, float(fs));
    r3 = kR3Vehicle;
    wr.SetU(kWheelLongitudinalForce2, wr.U(kWheelLongitudinalForce));
  }
  return r3;
}

uint32_t VehicleUpdateAtRest(schema::VehicleData* h, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B2808 Vehicle::UpdateAtRest");
  const uint32_t f = frame;
  const double zero = kZeroValue;
  uint32_t r3 = kR3Vehicle;  // the vehicle (VehicleR3)
  if (h->forced_rest != 0) {
    h->at_rest = uint8_t(1);
  } else {
    const uint32_t object = h->collision_object;
    r3 = object;
    if (object == 0) {
      return 0;
    }
    if (!(double(h->speed) < kOneValue) || !(double(h->throttle) == zero) ||
        !(double(h->reverse_throttle) == zero)) {
      h->at_rest = uint8_t(0);
    } else {
      // Resting on a contact: weak enough, and the car's center of mass
      // above it (along +96).
      const uint32_t contact = va::CollisionObjectFirstContact(object, 0x03000000);
      r3 = contact;
      // The contact's strength is the last world update's impulse: for a
      // resting or sliding contact, the force x the world's step. The
      // original's world ran once a tick (1/30 s); with delta time's world
      // after every step the strength is read in those units (divided by
      // the step x 30).
      bool weak = false;
      if (contact != 0) {
        const double strength = double(va::ContactStrength(contact));
        weak = DeltaStep() ? Fdivs(strength, double(h->dt) * 30.0) < rdata::Float(0x82002A20)
                           : strength < rdata::Float(0x82002A20);
      }
      if (weak) {
        // The orientation matrix's fourth row, a host body's read through
        // its host struct (the same words).
        // The row (the original's frame + 80) and the difference (+128)
        // host vectors.
        const vl::Vector m3 = LoadBodyVector(h->body, kBodyOrientationMatrix + 48);
        const vl::Vector row = {m3.x, m3.y, m3.z, float(zero)};
        vl::Vector difference;
        vl::Vec3Difference(difference, vl::LoadVector(va::ContactPosition(contact)), row);
        difference.y = float(zero);
        const double up = double(
            vl::Vec3DotOf(difference, HVec(h->ground_up_x)));
        r3 = f + 128;
        h->at_rest = uint8_t(up < zero ? 0 : 1);
      }
    }
  }
  // Still, with no input (or in neutral), wheels down.
  const double speed = Fabs(double(h->speed));
  const bool no_input =
      double(h->reverse_throttle) == zero && double(h->throttle) == zero;
  // The 0.08 m/s is checked once a step against the speed a stopped car
  // regains in that step (gravity along a slope x the step): with delta
  // time's step it's the step's share of it, so the slopes a car rolls
  // away on stay the original's (an acceleration of 0.08 x 60 m/s/s).
  const double still = DeltaStep() ? rdata::Float(0x82002A1C) * StepScale(h)
                                   : rdata::Float(0x82002A1C);
  if ((no_input || uint32_t(h->gear) == 0) &&
      h->wheels_on_ground != 0 && Fabs(speed) < still) {
    h->at_rest = uint8_t(1);
  }
  if (h->at_rest == 0) {
    return r3;
  }
  const uint32_t gear = uint32_t(h->gear);
  h->gear = int32_t(0);
  h->gear_previous = int32_t(gear);
  for (uint32_t w = 0; w < 4; w++) {
    schema::VehicleWheelData* hw = HWheelOf(h, w);
    hw->spin = float(zero);
    hw->spin_momentum = float(zero);
    hw->longitudinal_force = float(zero);
    hw->lateral_force = float(zero);
  }
  const uint32_t body = h->body;
  // The velocity's y kept (its 16 bytes copied, x and z zeroed): a host
  // vector (the original's frame + 128), handed to RigidBody::SetVelocity.
  {
    vl::Vector velocity = vl::LoadVector(va::RigidBodyVelocity(body));
    velocity.x = float(zero);
    velocity.z = float(zero);
    RigidBodySetVelocity(body, velocity, f - 112);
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
  // The angular velocity's w kept: a host vector (the original's frame +
  // 112), handed to RigidBody::SetAngularVelocity.
  {
    vl::Vector angular = vl::LoadVector(va::RigidBodyAngularVelocity(body));
    angular.x = float(zero);
    angular.y = float(zero);
    angular.z = float(zero);
    RigidBodySetAngularVelocity(body, angular, f - 160);
  }
  return schema::RigidBody(body).angular_velocity_address();
}

uint32_t VehicleUpdateAero_Original(schema::VehicleData* h) {
  ITC_NATIVE_RUNNING("sub_820B2A48 Vehicle::UpdateAero");
  const uint32_t data = h->car_data;
  const double zero = kZeroValue;
  // The drag, against the motion along +112 (forward) and +128 (side).
  const double forward = double(h->ground_velocity_x);
  const double forward2 = Fmuls(forward, forward);
  const double k = Fmuls(double(HCarData(data)->unknown_1808), double(h->drag_scale));
  const double scale = rdata::Float(0x82002A14);
  const double minus_one = rdata::Float(0x82001BE0);
  double drag = Fmuls(Fmuls(double(HCarData(data)->aero_front), forward2), k);
  drag = Fmuls(drag, scale);
  if (forward > zero) {
    drag = Fmuls(drag, minus_one);
  }
  const double side = double(h->ground_velocity_z);
  double side_drag = Fmuls(Fmuls(Fmuls(side, side), double(HCarData(data)->aero_side)), k);
  side_drag = Fmuls(side_drag, scale);
  if (side > zero) {
    side_drag = Fmuls(side_drag, minus_one);
  }
  // The original's frame vectors (+80 to +191) are host vectors; the
  // vehicle's are read once each where the original reads them, and the
  // sums go into its accumulators with Vec3::AddTo's steps (AddToHVec: w
  // 1.0).
  {
    vl::Vector side_force;
    vl::Vector forward_force;
    vl::Vector total;
    vl::Vec4Scaled(side_force, HVec(h->ground_side_x), side_drag);
    vl::Vec4Scaled(forward_force, HVec(h->ground_forward_x), drag);
    vl::Vec3Sum(total, forward_force, side_force);
    AddToHVec(h->body_accumulator_x, total);
  }
  uint32_t r3 = kR3Vehicle + 2608;
  if (double(h->ground_velocity_x) > zero) {
    // The downforce: -(+96) x v^2 x 0.5, x car data +1812 into the front
    // wheels' accumulators, +1816 into the rear's.
    vl::Vector down;
    down.y = float(Fneg(double(h->ground_up_y)));
    down.w = float(zero);
    const double half_v2 = Fmuls(forward2, rdata::Float(0x82001BE4));
    down.x = float(Fneg(double(h->ground_up_x)));
    down.z = float(Fneg(double(h->ground_up_z)));
    vl::Vector scaled;
    vl::Vector front;
    vl::Vector rear;
    vl::Vec4Scaled(scaled, down, half_v2);
    vl::Vec4Scaled(front, scaled, double(HCarData(data)->unknown_1812));
    vl::Vec4Scaled(rear, scaled, double(HCarData(data)->unknown_1816));
    AddToHVec(h->wheel_accumulators_1_x, front);
    AddToHVec(h->wheel_accumulators_0_x, front);
    AddToHVec(h->wheel_accumulators_3_x, rear);
    AddToHVec(h->wheel_accumulators_2_x, rear);
    r3 = kR3Vehicle + 2544 + 32;
  }
  // The engine's shake. (The original's zero at frame + 92 before
  // EngineTorque, which writes only below the frame, is overwritten before
  // it's read: the shake vector below holds it.)
  const double rpm = double(h->rpm);
  const uint32_t engine_data = h->car_data;
  const double torque = VehicleEngineTorque(h, rpm);
  r3 = kR3Vehicle;
  const double peak = double(HCarData(engine_data)->engine_braking);
  const double per = Fdivs(torque, double(HCarData(engine_data)->torque_copy));
  const double c = rdata::Float(0x820021F4);
  const double one = kOneValue;
  double amount = Fmadds(Fsubs(one, peak), c, rdata::Float(0x82001FBC));
  // With delta time's step (step_scale.h) the shake below, a 1/60 s step's,
  // runs once each whole 1/60 s step owed (more than once in a step longer
  // than that), its push x 1 / the step's share (the push is a force over
  // this step: the same impulse).
  double push_share = 1.0;
  int runs = 1;
  if (DeltaStep()) {
    DeltaStepState& state = DeltaStepStateOf(h);
    state.shake_extra = 0.0f;
    const double owed = double(state.shake_steps) + StepScale(h);
    if (owed < 1.0) {
      state.shake_steps = float(owed);
      return r3;
    }
    runs = int(owed);
    state.shake_steps = float(owed - double(runs));
    push_share = 1.0 / StepScale(h);
  }
  amount = Fmuls(amount, per);
  amount = Fmuls(amount, rdata::Float(0x82002A28));
  for (int run = 0; run < runs; run++) {
    const double phase = Fmadds(rpm, c, double(h->engine_shake));
    h->engine_shake = float(phase);
    if (phase < one) {
      continue;
    }
    const int32_t count = h->engine_shake_count;
    const int32_t step = count % 4;
    if (step == 0 || step == 2) {
      double push = step == 0 ? Fmuls(amount, rdata::Float(0x82002A24)) : Fmuls(amount, c);
      if (DeltaStep()) {
        // The part above the 1/60 s step's push (their mean, of several),
        // taken back out of the ground-frame sum ApplyForces makes (+80/+84
        // read the force, not the impulse).
        const double unscaled = push / double(runs);
        push *= push_share;
        DeltaStepStateOf(h).shake_extra += float(push - unscaled);
      }
      const vl::Vector shake = {float(zero), float(push), float(zero), float(one)};
      AddToHVec(h->wheel_accumulators_0_x, shake);
      AddToHVec(h->wheel_accumulators_1_x, shake);
      r3 = kR3Vehicle + 2544 + 16;
    }
    const int32_t next = h->engine_shake_count;
    h->engine_shake = float(zero);
    h->engine_shake_count = next <= 4 ? next + 1 : 0;
  }
  return r3;
}

namespace {

// UpdateWheelAxes' axes for one wheel: with s, c = SinCos(angle), the
// forward axis = forward c + side (-s) and the side axis = forward s + side
// c (the vehicle's axes, Vec4::Scaled and Vec3::Sum). The original's
// temporaries (its frame's +80 to +143) are host values.
void TurnedAxes(schema::VehicleData* h, schema::VehicleWheelData* hw, double angle) {
  float sine, cosine;
  mm::SinCos(angle, sine, cosine);
  const double s = double(sine);
  const double c = double(cosine);
  vl::Vector side_part;
  vl::Vector forward_part;
  vl::Vector axis;
  vl::Vec4Scaled(side_part, HVec(h->ground_side_x), Fneg(s));
  vl::Vec4Scaled(forward_part, HVec(h->ground_forward_x), c);
  vl::Vec3Sum(axis, forward_part, side_part);
  SetHVec(hw->forward_axis_x, axis);
  vl::Vec4Scaled(side_part, HVec(h->ground_side_x), c);
  vl::Vec4Scaled(forward_part, HVec(h->ground_forward_x), s);
  vl::Vec3Sum(axis, forward_part, side_part);
  SetHVec(hw->side_axis_x, axis);
}

}  // namespace

uint32_t VehicleUpdateWheelAxes(schema::VehicleData* h, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B1B00 Vehicle::UpdateWheelAxes");
  // Its frame's temporaries are host values (TurnedAxes, the contact's
  // velocity, the quaternion's sine and cosine).
  (void)frame;
  schema::VehicleWheelData* const hw0 = HWheelOf(h, 0);
  schema::VehicleWheelData* const hw1 = HWheelOf(h, 1);
  schema::VehicleWheelData* const hw2 = HWheelOf(h, 2);
  schema::VehicleWheelData* const hw3 = HWheelOf(h, 3);
  const double k_f8 = rdata::Float(0x820029F8);
  const double k_fc = rdata::Float(0x820029FC);
  const double cfbc = rdata::Float(0x82001FBC);
  // The front: the toe from the travel's angle (atan2 of +0 against the
  // lateral offset +24), car data +548, the steering +308 and +312.
  {
    const uint32_t data = h->car_data;
    const double steer1 = double(h->front_right_angle);
    const double steer0 = double(h->front_left_angle);
    const double toe = double(HCarDataFrontAxleOf(HCarData(data))->angles_z);
    const double a0 = double(float(c_runtime::Atan2(double(hw0->travel), double(hw0->lateral_offset))));
    const double a1 = double(float(c_runtime::Atan2(double(hw1->travel), Fneg(double(hw1->lateral_offset)))));
    double t0 = Fmadds(double(hw0->force_integral_2), k_fc, Fmuls(a0, k_f8));
    t0 = Fadds(t0, toe);
    hw0->toe = float(t0);
    const double angle0 = Fadds(t0, steer0);
    double t1 = Fmadds(double(hw1->force_integral_2), k_fc, Fmuls(a1, cfbc));
    t1 = Fsubs(t1, toe);
    hw1->toe = float(t1);
    TurnedAxes(h, hw0, angle0);
    TurnedAxes(h, hw1, Fadds(double(hw1->toe), steer1));
  }
  // The rear: no steering (+304 x 0.0), and the vehicle's axes into +2080
  // and +2064.
  {
    const double rear_steer = Fmuls(double(h->steering), kZeroValue);
    CopyHVec(HRearAxleOf(h)->forward_axis_x, h->ground_forward_x);
    CopyHVec(HRearAxleOf(h)->side_axis_x, h->ground_side_x);
    const uint32_t data = h->car_data;
    const double toe = double(HCarDataRearAxleOf(HCarData(data))->angles_z);
    const double a2 = double(float(c_runtime::Atan2(double(hw2->travel), double(hw2->lateral_offset))));
    const double a3 = double(float(c_runtime::Atan2(double(hw3->travel), Fneg(double(hw3->lateral_offset)))));
    const double k_f4 = rdata::Float(0x820029F4);
    const double m2 = Fmuls(double(hw2->force_integral_2), k_f4);
    const double m3 = Fmuls(double(hw3->force_integral_2), k_f4);
    double t2 = Fmsubs(a2, cfbc, m2);
    t2 = Fadds(t2, toe);
    hw2->toe = float(t2);
    const double angle2 = Fadds(t2, rear_steer);
    double t3 = Fmsubs(a3, k_f8, m3);
    t3 = Fsubs(t3, toe);
    hw3->toe = float(t3);
    TurnedAxes(h, hw2, angle2);
    TurnedAxes(h, hw3, Fadds(rear_steer, double(hw3->toe)));
  }
  // Per wheel: the contact's velocity and speeds, the camber and the
  // wheel's quaternion (about the x axis at 0x82638270).
  for (uint32_t w = 0; w < 4; w++) {
    schema::VehicleWheelData* const hw = HWheelOf(h, w);
    SetHBits(hw->forward_speed_previous, HBits(hw->forward_speed));
    const uint32_t data = HAt(h->wheel_axle_data_0, 4 * w);
    const schema::CarDataAxleData* const axle = HCarDataAxle(data);
    // The contact's velocity (the original's frame + 128) a host vector:
    // copied into the wheel's +192, and the dot products read those words.
    vl::Vector velocity;
    va::RigidBodyPointVelocity(velocity, h->body, HVec(hw->contact_point_x));
    SetHVec(hw->contact_velocity_x, velocity);
    hw->forward_speed = float(double(vl::Vec3DotOf(velocity, HVec(hw->forward_axis_x))));
    hw->side_speed = float(double(vl::Vec3DotOf(velocity, HVec(hw->side_axis_x))));
    double turn;
    if (w == 0 || w == 2) {
      const double a = double(float(c_runtime::Atan2(double(hw->travel), double(hw->lateral_offset))));
      hw->camber = float(Fnmsubs(a, double(axle->unknown_48), double(axle->angles_x)));
      const double b = double(float(c_runtime::Atan2(double(hw->travel), double(hw->lateral_offset))));
      turn = Fnmsubs(b, double(axle->unknown_48), double(axle->angles_y));
    } else {
      const double a =
          double(float(c_runtime::Atan2(double(hw->travel), Fneg(double(hw->lateral_offset)))));
      hw->camber = float(Fmsubs(a, double(axle->unknown_48), double(axle->angles_x)));
      const double b =
          double(float(c_runtime::Atan2(double(hw->travel), Fneg(double(hw->lateral_offset)))));
      turn = Fmsubs(b, double(axle->unknown_48), double(axle->angles_y));
    }
    // Into a host quaternion (its sine and cosine host values, not the
    // original's stack words), then the wheel's +48: the axis at 0x82638270
    // is .data, read from the image.
    vl::Vector quaternion;
    mm::QuaternionFromAxisAngle(quaternion, vl::LoadVector(0x82638270), turn);
    SetHVec(hw->quaternion_x, quaternion);
  }
  // Wheel 3's +48 (+416 + 3 x 368 + 48 in the vehicle).
  return kR3Vehicle + 416 + 3 * kWheelBytes + 48;
}

uint32_t VehicleApplyForces_Original(schema::VehicleData* h, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B2CC0 Vehicle::ApplyForces");
  const uint32_t f = frame;
  // The speed squared.
  const double speed = double(h->speed);
  h->speed_squared = float(Fmuls(speed, speed));
  // The center of mass: the car data's +96 with wheels down, +112 in the
  // air, set when byte +3132 changes.
  const bool down = h->wheels_on_ground != 0;
  const uint8_t airborne = h->upright;
  if (down ? airborne != 0 : airborne == 0) {
    h->upright = uint8_t(down ? 0 : 1);
    const uint32_t offset = h->car_data + (down ? 96 : 112);
    va::RigidBodySetCenterOfMass(h->body, offset);
  }
  // The sum (+368) zeroed (the original's four 0.0 words at frame + 80,
  // copied in).
  SetHVec(h->wheel_forces_ground_x, {std::bit_cast<float>(kZeroBits), std::bit_cast<float>(kZeroBits),
                                     std::bit_cast<float>(kZeroBits), std::bit_cast<float>(kZeroBits)});
  // Two dot products the original drops.
  vl::Vec3DotOf(HVec(h->body_row0_x), HVec(h->ground_forward_x));
  vl::Vec3DotOf(HVec(h->body_row2_x), HVec(h->ground_side_x));
  const double tip_limit_in_air = rdata::Float(kTipInAir);
  const double tip_limit_down = rdata::Float(kTipDown);
  const double tip_limit_upright = rdata::Float(kTipUpright);
  // The body's row 1 (+16, up): nothing below writes it (the stores here
  // are the sum +368, byte +3241 and the body's own).
  const vl::Vector up = HVec(h->body_row1_x);
  // The ground matrix (+144) read once: nothing below writes it (the body's
  // calls write the body; the stores here are the sum +368 and byte +3241).
  const vl::Mat4 ground = HMat(h->ground_matrix_m00);
  const vl::Vector world_up = vl::LoadVector(kUp);  // .data, nothing writes it here
  bool spin_set = false;  // the angular velocity set below this step
  for (uint32_t w = 0; w < 4; w++) {
    const vl::Vector accumulator = HVec(HAt(h->wheel_accumulators_0_x, 16 * w));
    // The wheel's force in the ground frame (the original's frame + 112, a
    // host vector), summed, and given to the body at its contact point (the
    // wheel's +160: the original's copy of it at frame + 128 holds the same
    // words, read only by AddForceAt).
    vl::Vector ground_force;
    mm::InverseRotate(ground_force, ground, accumulator);
    AddToHVec(h->wheel_forces_ground_x, ground_force);
    va::RigidBodyAddForceAt(h->body, accumulator, HVec(HWheelOf(h, w)->contact_point_x));
    // Tipped too far: the angular velocity set to up x +96, or zero.
    vl::Vector spin;  // the original's frame + 160, + 176 or + 144
    if (h->wheels_on_ground != 0) {
      h->tipped = uint8_t(0);
      if (!(double(vl::Vec3DotOf(up, world_up)) < tip_limit_down)) {
        continue;
      }
      // Vec3::Cross (all four words written, w 0.0).
      vl::Vec3Cross(spin, up, HVec(h->ground_up_x));
    } else if (h->tipped == 0) {
      if (!(double(vl::Vec3DotOf(up, world_up)) < tip_limit_in_air)) {
        h->tipped = uint8_t(1);
        continue;
      }
      vl::Vec3Cross(spin, up, HVec(h->ground_up_x));
    } else {
      const double tilt = double(vl::Vec3DotOf(up, world_up));
      if (!(tilt < tip_limit_upright)) {
        continue;
      }
      spin = vl::LoadVector(kZeroVector);
      const uint32_t angular = va::RigidBodyAngularVelocity(h->body);
      vl::Vector turning;  // the original's frame + 192
      vl::Vec3Cross(turning, vl::LoadVector(angular), up);
      if (!(tilt > double(vl::Vec3DotOf(turning, world_up)))) {
        continue;
      }
    }
    RigidBodySetAngularVelocity(h->body, spin, f - 160);
    spin_set = true;
  }
  if (DeltaStep()) {
    // The engine shake's push on wheels 0 and 1 is scaled up by 1 / the
    // step's share (the same impulse over a shorter step); the summed
    // force read for +80/+84 keeps the 1/60 s step's push.
    DeltaStepState& state = DeltaStepStateOf(h);
    if (state.shake_extra != 0.0f) {
      const vl::Vector extra = {float(0.0), state.shake_extra, float(0.0), float(0.0)};
      vl::Vector ground_extra;
      mm::InverseRotate(ground_extra, ground, extra);
      h->wheel_forces_ground_x = float(double(h->wheel_forces_ground_x) - 2.0 * ground_extra.x);
      h->wheel_forces_ground_y = float(double(h->wheel_forces_ground_y) - 2.0 * ground_extra.y);
      h->wheel_forces_ground_z = float(double(h->wheel_forces_ground_z) - 2.0 * ground_extra.z);
      state.shake_extra = 0.0f;
    }
  }
  // +80, +84 from +2976, +2980 by +376 and the summed force's x.
  const double a = Fmuls(double(h->gauge_2), double(h->wheel_forces_ground_z));
  const double b = Fmuls(double(h->gauge_3), double(h->wheel_forces_ground_x));
  h->unknown_80 = float(a);
  h->unknown_84 = float(b);
  // The body's force before (+2464), then +2608 added; at rest the
  // horizontal part cancelled.
  const uint32_t body = h->body;
  // Vec4::Copy of a body vector (its offset `at`) into one of the
  // vehicle's (the four words' bits).
  auto copy_from_body = [](float& to_x, uint32_t from_body, uint32_t at) {
    vl::RunningVec4Copy();
    SetHVec(to_x, LoadBodyVector(from_body, at));
  };
  copy_from_body(h->body_force_x, body, va::RigidBodyForce(body) - body);
  va::RigidBodyAddForce(h->body, HVec(h->body_accumulator_x));
  // The force after (the original's frame + 112) and, at rest, its
  // horizontal part negated (+96): host vectors.
  const uint32_t body_after = h->body;
  const vl::Vector force = LoadBodyVector(body_after, va::RigidBodyForce(body_after) - body_after);
  if (h->at_rest != 0) {
    // fneg between an lfs and an stfs: the sign bit flipped.
    const vl::Vector cancel = {
        std::bit_cast<float>(std::bit_cast<uint32_t>(force.x) ^ 0x80000000u),
        std::bit_cast<float>(kZeroBits),
        std::bit_cast<float>(std::bit_cast<uint32_t>(force.z) ^ 0x80000000u),
        std::bit_cast<float>(kZeroBits)};
    va::RigidBodyAddForce(h->body, cancel);
    SetHBits(h->body_force_x, kZeroBits);
    SetHBits(h->body_force_z, kZeroBits);
  }
  {
    const uint32_t torque_body = h->body;
    copy_from_body(h->body_torque_x, torque_body, va::RigidBodyTorque(torque_body) - torque_body);
  }
  if (DeltaStep()) {
    // Tipped: the angular velocity is set (not added to) every step, so the
    // spin the torques build doesn't carry to the next step. The original's
    // spin over its 1/60 s step was the set one + the torque's / 60; with
    // shorter steps the torque x dt alone would give less (2.4x at 144 fps).
    // The angular momentum the torques build is carried over the 1/60 s
    // window's steps instead (added back as torque / dt), so by the
    // window's end the spin is the set one + the window's torque / 60, and
    // an impulse given as a force over one step (a wheel at its droop)
    // counts once. (Scaling the torque by 1 / the step's share did the same
    // for steady torques but multiplied such impulses.)
    DeltaStepState& state = DeltaStepStateOf(h);
    schema::RigidBodyData* d = spin_set ? schema::RigidBody(h->body).direct() : nullptr;
    if (d != nullptr) {
      const double dt = double(h->dt);
      vl::Vector& torque = BodyVector(d, kBodyTorque);
      const double step = rdata::Float(0x820029E8);
      if (dt > step + 1e-6) {
        // A step longer than the window: the original's spin at its every
        // 1/60 s was the set one + the torque / 60, not more. The time past
        // its last whole window starts the next one, as below.
        const double share = step / dt;
        double over = std::fmod(double(state.tip_window) + dt, step);
        if (over < 1e-6 || over > step - 1e-6) {
          over = 0.0;
        }
        state.tip_window = float(over);
        state.tip_built[0] = float(double(torque.x) * over);
        state.tip_built[1] = float(double(torque.y) * over);
        state.tip_built[2] = float(double(torque.z) * over);
        torque.x = float(double(torque.x) * share);
        torque.y = float(double(torque.y) * share);
        torque.z = float(double(torque.z) * share);
      } else {
        const double built[3] = {double(torque.x) * dt, double(torque.y) * dt,
                                 double(torque.z) * dt};
        torque.x = float(double(torque.x) + double(state.tip_built[0]) / dt);
        torque.y = float(double(torque.y) + double(state.tip_built[1]) / dt);
        torque.z = float(double(torque.z) + double(state.tip_built[2]) / dt);
        // The windows follow game time: a step past the window's end gives
        // the next window the part of its torque over the time past the end.
        const double window = double(state.tip_window) + dt;
        const double over = window - step;
        if (over > -1e-6) {
          const double next = over > 1e-6 ? over / dt : 0.0;
          state.tip_window = float(next > 0.0 ? over : 0.0);
          for (int i = 0; i < 3; i++) {
            state.tip_built[i] = float(built[i] * next);
          }
        } else {
          state.tip_window = float(window);
          for (int i = 0; i < 3; i++) {
            state.tip_built[i] = float(double(state.tip_built[i]) + built[i]);
          }
        }
      }
    } else {
      state.tip_window = 0.0f;
      state.tip_built[0] = state.tip_built[1] = state.tip_built[2] = 0.0f;
    }
  }
  const uint32_t r3 = RigidBodyIntegrate(h->body,
                                         double(h->dt), f - 208);
  // The body's word +516: bit 0 accelerating (throttle +284 above 0.5 in a
  // forward gear, +288 in reverse), bit 1 wheels on the ground.
  const int32_t gear = h->gear;
  const double half = rdata::Float(kHalfConstant);
  const bool accelerating = (gear > 0 && double(h->throttle) > half) ||
                            (gear < 0 && double(h->reverse_throttle) > half);
  schema::RigidBody flags_body(h->body);
  uint32_t bits = flags_body.flags();
  flags_body.set_flags(accelerating ? bits | 1 : bits & ~1u);
  flags_body = schema::RigidBody(h->body);
  bits = flags_body.flags();
  flags_body.set_flags(h->wheels_on_ground != 0 ? bits | 2 : bits & ~2u);
  return r3;
}

}  // namespace car_physics
