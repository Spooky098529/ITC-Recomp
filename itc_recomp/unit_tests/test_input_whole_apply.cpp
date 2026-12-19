// Vehicle::ApplyInput (vehicle.cpp's VehicleApplyInput, both overloads)
// and delta time's VehicleSimStep with the edge latch, each case comparing
// the old form (one ApplyInput of the float 1/60, no scope) with delta
// time's (the same 1/60 s cut into shorter ApplyInputs inside a
// DeltaStepScope), docs/archived_docs/unit-tests.md.
//
// What ApplyInput does with the step: the pedals' curves, the AI's steering
// and the analog handbrake are set from the record (no state, no dt: the
// same bits whatever the split); the pad's and the wheel's steering slew by
// SteerTowards' rate x dt, and the digital brake, throttle, handbrake and
// the reverse throttle ramp by a rate x dt, both linear in dt until they
// clamp, so any split sums to the same move up to float rounding (each step's
// sum rounded to a float: half an ulp of a value below 1 is 6e-8, at most 8
// steps here, so 1e-6 covers it with room); the shift requests and the
// nitrous toggle are flags (exact).

#include "unit_tests/fixtures_input_whole.h"

#include "car_physics/vehicle_host.h"
#include "schema/car_physics.h"
#include "schema/collision_world.h"
#include "track_collision/track_collision.h"

#include <bit>
#include <cmath>
#include <limits>

namespace unit_tests {
namespace {

using namespace input_whole;

// Every output exact: the case's path has no dt in it.
const std::vector<Tolerance> kExact = {
    {"", 0.0, "set from the record each call: no state, no dt"},
};

// The slews and ramps: linear in dt until the clamp.
const std::vector<Tolerance> kRamped = {
    {"", 0.0, "set from the record each call or a flag: no state, no dt"},
    {"steering_input", 1e-6,
     "SteerTowards' slew is factor x rate x dt a call, linear in dt: the split sums to the same "
     "move; each call's sum rounded to a float (<= 8 x 6e-8)"},
    {"throttle", 1e-6, "the digital ramp's rate x dt a call, linear; float rounding a call"},
    {"brake", 1e-6, "the digital ramp's rate x dt a call, linear; float rounding a call"},
    {"handbrake", 1e-6, "the digital ramp's 4 x dt a call, linear; float rounding a call"},
    {"reverse_throttle", 1e-6, "the reverse ramp's rate x dt a call, linear; float rounding"},
};

// A car rolling at `speed` m/s in a forward gear, settled, input cleared.
Car RollingCar(float speed, int32_t gear = 3, const CarSpec& spec = {}) {
  Car car = MakeCar(spec);
  Settle(car, 1.0);
  SetForwardSpeed(car, speed);
  MatchWheelSpins(car);
  SetGear(car, gear);
  SetRpm(car, 3000.0f);
  SetInput(car, {});
  return car;
}

void CompareInput(Car& car, const std::vector<Tolerance>& tolerances,
                  SteerFallbacks* fallbacks = nullptr, const char* file = __builtin_FILE(),
                  int line = __builtin_LINE()) {
  CompareForms(car,
               {
                   .step = [&](double dt) { ApplyInputStep(car, dt, fallbacks); },
                   .record = [&](Recorder& r) { RecordInputs(car, r); },
                   .set_step_fields = false,
               },
               tolerances, InputSplits(), file, line);
}

// --- The pad (kind 0): SteerTowards ---

TEST(input_whole_pad_analog_left_slews) {
  // Full left from the center: the move clamped by -toward (move < most).
  Car car = RollingCar(20.0f);
  SetInput(car, {.kind = InputKind::kPad, .steering = -1.0f, .throttle = 0.6f, .brake = 0.2f});
  CompareInput(car, kRamped);
  ApplyInputStep(car, FixedDt());
  CHECK(car.h->steering_input < 0.0f && car.h->steering_input > -1.0f,
        "a 1/60 s step moves part of the way (the slew's clamp)");
}

TEST(input_whole_pad_analog_right_slews) {
  // Full right from the center: move > 0, clamped by toward.
  Car car = RollingCar(20.0f);
  SetInput(car, {.kind = InputKind::kPad, .steering = 1.0f});
  CompareInput(car, kRamped);
}

TEST(input_whole_pad_analog_reaches_target) {
  // Close to the target both ways: the move not clamped.
  Car car = RollingCar(20.0f);
  car.h->steering_input = -0.9995f;
  SetInput(car, {.kind = InputKind::kPad, .steering = -1.0f});
  CompareInput(car, kRamped);
  car.h->steering_input = 0.4995f;
  SetInput(car, {.kind = InputKind::kPad, .steering = 0.5f});
  CompareInput(car, kRamped);
  ApplyInputStep(car, FixedDt());
  CHECK_NEAR(car.h->steering_input, 0.5, 1e-4, "reached the target in one step");
}

TEST(input_whole_pad_analog_back_rate_while_turning) {
  // turning = steering - slip_term: above 0 with a move right, below 0 with
  // a move left, the back rate (steering_320) replaces the rate.
  Car car = RollingCar(15.0f);
  car.h->steering = 0.3f;
  car.h->slip_term = 0.0f;
  SetInput(car, {.kind = InputKind::kPad, .steering = 1.0f});
  CompareInput(car, kRamped);
  car.h->steering = -0.3f;
  SetInput(car, {.kind = InputKind::kPad, .steering = -1.0f});
  CompareInput(car, kRamped);
}

TEST(input_whole_pad_analog_clamps_outside_lock) {
  // A steering input past full lock (as a snapshot could leave it): the
  // result clamped to -1 or 1 after the move.
  Car car = RollingCar(10.0f);
  car.h->steering_input = -1.3f;
  SetInput(car, {.kind = InputKind::kPad, .steering = -1.0f});
  CompareInput(car, kRamped);
  car.h->steering_input = 1.3f;
  SetInput(car, {.kind = InputKind::kPad, .steering = 1.0f});
  CompareInput(car, kRamped);
}

TEST(input_whole_pad_digital_left_right_none) {
  // 0x02000000: -32767 sets left, 32767 right, anything else neither (the
  // target 0, the analog value ignored).
  Car car = RollingCar(20.0f);
  SetInput(car, {.kind = InputKind::kPad, .steering = -1.0f, .flags = kInputDigitalSteer});
  CompareInput(car, kRamped);
  SetInput(car, {.kind = InputKind::kPad, .steering = 1.0f, .flags = kInputDigitalSteer});
  CompareInput(car, kRamped);
  car.h->steering_input = 0.6f;
  SetInput(car, {.kind = InputKind::kPad, .steering = 0.5f, .flags = kInputDigitalSteer});
  CompareInput(car, kRamped);
  ApplyInputStep(car, FixedDt());
  CHECK(car.h->steering_input < 0.6f, "digital with neither: back toward the center");
}

TEST(input_whole_pad_rate_bytes) {
  // The rate bytes are signed (+10): -10 gives a rate of 0 (f3 = 2.0),
  // 30 a rate of 40.
  Car car = RollingCar(20.0f);
  SetInput(car, {.kind = InputKind::kPad, .steering = -1.0f, .throttle = 0.5f, .brake = 0.5f,
                 .steering_rate = uint8_t(0xF6), .throttle_rate = 30, .brake_rate = uint8_t(0xF6)});
  CompareInput(car, kRamped);
}

TEST(input_whole_pad_tan_error_path) {
  // The front wheels' slip a NaN: SteerTowards' tan refuses and its original
  // runs (here counted): the target and f3 the same, the dt handed to it
  // summing to the old form's.
  Car car = RollingCar(20.0f);
  car.wheel(0)->slip_side = std::numeric_limits<float>::quiet_NaN();
  car.wheel(1)->slip_side = std::numeric_limits<float>::quiet_NaN();
  SetInput(car, {.kind = InputKind::kPad, .steering = -0.5f});
  SteerFallbacks old_calls, delta_calls;
  SteerFallbacks* current = &old_calls;
  const StepForms forms = {
      .step = [&](double dt) { ApplyInputStep(car, dt, current); },
      .record = [&](Recorder& r) { RecordInputs(car, r); },
      .set_step_fields = false,
  };
  RunOld(car, forms);
  for (const Split& split : InputSplits()) {
    delta_calls = {};
    current = &delta_calls;
    RunDelta(car, forms, split);
    CHECK_EQ(delta_calls.calls, split.steps.size(), "the original once a step [" + split.label + "]");
    CHECK_NEAR(delta_calls.dt_sum, old_calls.dt_sum, 1e-9,
               "the original's dt sums to 1/60 [" + split.label + "]");
    CHECK_EQ_BITS(delta_calls.target, old_calls.target, "target [" + split.label + "]");
    CHECK_EQ_BITS(delta_calls.f3, old_calls.f3, "f3 [" + split.label + "]");
  }
  CHECK_EQ(old_calls.calls, 1u, "the old form's original once");
  CHECK_NEAR(old_calls.target, -0.5, 1e-4, "the analog target");
  // Digital left: r4 set, the target 0 (SteerTowards' original sets -1).
  SetInput(car, {.kind = InputKind::kPad, .steering = -1.0f, .flags = kInputDigitalSteer});
  old_calls = {};
  current = &old_calls;
  RunOld(car, forms);
  CHECK(old_calls.left == 1 && old_calls.right == 0 && old_calls.target == 0.0, "digital left");
  SetInput(car, {.kind = InputKind::kPad, .steering = 1.0f, .flags = kInputDigitalSteer});
  old_calls = {};
  RunOld(car, forms);
  CHECK(old_calls.left == 0 && old_calls.right == 1, "digital right");
}

// --- A steering wheel (kind 1) ---

TEST(input_whole_wheel_slews) {
  Car car = RollingCar(20.0f);
  SetInput(car, {.kind = InputKind::kWheel, .steering = 0.5f, .throttle = 0.3f});
  CompareInput(car, kRamped);
  car.h->steering_input = 0.4999f;
  CompareInput(car, kRamped);
}

TEST(input_whole_wheel_tan_error_path) {
  Car car = RollingCar(20.0f);
  car.wheel(0)->slip_side = std::numeric_limits<float>::infinity();
  car.wheel(1)->slip_side = 0.0f;
  SetInput(car, {.kind = InputKind::kWheel, .steering = 0.25f});
  SteerFallbacks old_calls, delta_calls;
  SteerFallbacks* current = &old_calls;
  const StepForms forms = {
      .step = [&](double dt) { ApplyInputStep(car, dt, current); },
      .record = [&](Recorder& r) { RecordInputs(car, r); },
      .set_step_fields = false,
  };
  RunOld(car, forms);
  current = &delta_calls;
  RunDelta(car, forms, EvenSplit(4));
  CHECK_EQ(old_calls.calls, 1u, "the old form's original once");
  CHECK_EQ(delta_calls.calls, 4u, "the delta form's once a step");
  CHECK_NEAR(delta_calls.dt_sum, old_calls.dt_sum, 1e-9, "dt summed");
  CHECK(old_calls.left == 0 && old_calls.right == 0, "the wheel passes neither byte");
  CHECK_NEAR(old_calls.target, 0.25, 1e-4, "the wheel's target");
}

// --- An AI driver (kind 2), and no steering (kind 3) ---

TEST(input_whole_ai_sets_steering) {
  Car car = RollingCar(20.0f);
  SetInput(car, {.kind = InputKind::kAi, .steering = -0.7f, .throttle = 1.0f});
  CompareInput(car, kExact);
  // -32768: below -1 after the scale, clamped by SetSteering.
  car.in->steering = 0x8000;
  CompareInput(car, kExact);
  ApplyInputStep(car, FixedDt());
  CHECK_EQ_BITS(car.h->steering_input, -1.0f, "clamped to -1");
}

TEST(input_whole_kind_none_leaves_steering) {
  Car car = RollingCar(20.0f);
  car.h->steering_input = 0.25f;
  SetInput(car, {.kind = InputKind::kNone, .steering = -1.0f, .brake = 0.4f});
  CompareInput(car, kExact);
  ApplyInputStep(car, FixedDt());
  CHECK_EQ_BITS(car.h->steering_input, 0.25f, "kind 3 writes no steering");
}

// --- The pedals ---

TEST(input_whole_analog_pedals_and_handbrake) {
  // The curves (no state); the analog handbrake is the raw value clamped
  // (any positive value full, a negative 0).
  Car car = RollingCar(20.0f);
  SetInput(car, {.kind = InputKind::kAi, .throttle = 0.35f, .brake = 0.8f, .handbrake = 0.2f});
  CompareInput(car, kExact);
  ApplyInputStep(car, FixedDt());
  CHECK_EQ_BITS(car.h->handbrake, 1.0f, "the analog handbrake: the raw value, clamped to 1");
  SetInput(car, {.kind = InputKind::kAi, .handbrake = -0.5f});
  CompareInput(car, kExact);
  ApplyInputStep(car, FixedDt());
  CHECK_EQ_BITS(car.h->handbrake, 0.0f, "negative: 0");
}

TEST(input_whole_digital_brake_ramps) {
  Car car = RollingCar(20.0f);
  // On (32767): ramps up; the rate byte's (rate x 0.05 x 0.5 + 1) x dt.
  SetInput(car, {.kind = InputKind::kAi, .brake = 1.0f, .flags = kInputDigitalBrake,
                 .brake_rate = 20});
  CompareInput(car, kRamped);
  // Close to 1: clamped to 1 within the span.
  car.h->brake = 0.99f;
  CompareInput(car, kRamped);
  ApplyInputStep(car, FixedDt());
  CHECK_EQ_BITS(car.h->brake, 1.0f, "clamped at 1");
  // Off (anything but 32767): 0 at once.
  SetInput(car, {.kind = InputKind::kAi, .brake = 0.5f, .flags = kInputDigitalBrake});
  CompareInput(car, kRamped);
  ApplyInputStep(car, FixedDt());
  CHECK_EQ_BITS(car.h->brake, 0.0f, "off: 0");
}

TEST(input_whole_digital_throttle_ramps) {
  Car car = RollingCar(20.0f);
  SetInput(car, {.kind = InputKind::kAi, .throttle = 1.0f, .flags = kInputDigitalThrottle,
                 .throttle_rate = 0});
  CompareInput(car, kRamped);
  car.h->throttle = 0.995f;
  CompareInput(car, kRamped);
  SetInput(car, {.kind = InputKind::kAi, .throttle = 0.3f, .flags = kInputDigitalThrottle});
  CompareInput(car, kRamped);
  // In reverse (gear < 0): 0 even when on.
  SetGear(car, -1);
  car.h->throttle = 0.5f;
  SetInput(car, {.kind = InputKind::kAi, .throttle = 1.0f, .flags = kInputDigitalThrottle});
  CompareInput(car, kRamped);
  ApplyInputStep(car, FixedDt());
  CHECK_EQ_BITS(car.h->throttle, 0.0f, "reverse: the digital throttle 0");
}

TEST(input_whole_digital_handbrake_ramps) {
  Car car = RollingCar(20.0f);
  SetInput(car, {.kind = InputKind::kAi, .handbrake = 1.0f, .flags = kInputDigitalHandbrake});
  CompareInput(car, kRamped);
  car.h->handbrake = 0.999f;
  CompareInput(car, kRamped);
  SetInput(car, {.kind = InputKind::kAi, .handbrake = 0.2f, .flags = kInputDigitalHandbrake});
  CompareInput(car, kRamped);
}

TEST(input_whole_reverse_ramps) {
  Car car = RollingCar(0.0f, -1);
  SetInput(car, {.kind = InputKind::kAi, .flags = kInputReverse});
  CompareInput(car, kRamped);
  car.h->reverse_throttle = 0.995f;
  CompareInput(car, kRamped);
  SetInput(car, {.kind = InputKind::kAi});
  CompareInput(car, kRamped);
  ApplyInputStep(car, FixedDt());
  CHECK_EQ_BITS(car.h->reverse_throttle, 0.0f, "no reverse flag: 0");
}

TEST(input_whole_all_digital_together) {
  // Every digital flag at once, the pad's digital left too.
  Car car = RollingCar(20.0f);
  SetInput(car, {.kind = InputKind::kPad, .steering = -1.0f, .throttle = 1.0f, .brake = 1.0f,
                 .handbrake = 1.0f,
                 .flags = kInputDigitalSteer | kInputDigitalThrottle | kInputDigitalBrake |
                          kInputDigitalHandbrake | kInputReverse});
  CompareInput(car, kRamped);
}

// --- Shift requests and nitrous ---

TEST(input_whole_manual_shift_requests) {
  Car car = RollingCar(20.0f);
  // Up; down; both (up wins: else-if); neither.
  for (uint32_t flags : {kInputShiftUp, kInputShiftDown, kInputShiftUp | kInputShiftDown, 0u}) {
    car.h->shift_up_request = 0;
    car.h->shift_down_request = 0;
    SetInput(car, {.kind = InputKind::kAi, .flags = flags | kInputGearRequest});
    CompareInput(car, kExact);
    ApplyInputStep(car, FixedDt());
    CHECK_EQ(car.h->shift_up_request, (flags & kInputShiftUp) != 0 ? 1u : 0u, "manual: up");
    CHECK_EQ(car.h->shift_down_request, flags == kInputShiftDown ? 1u : 0u, "manual: down");
    CHECK_EQ(car.h->unknown_2286, 0u, "manual: 0x2000 ignored");
  }
}

TEST(input_whole_automatic_gear_request) {
  Car car = RollingCar(20.0f, 3, CarSpec{.gearbox = Gearbox::kAutomatic});
  // 0x2000 sets +2286 (every call); the manual's requests ignored.
  SetInput(car, {.kind = InputKind::kAi, .flags = kInputGearRequest | kInputShiftUp});
  CompareInput(car, kExact);
  ApplyInputStep(car, FixedDt());
  CHECK_EQ(car.h->unknown_2286, 1u, "automatic: 0x2000 sets +2286");
  CHECK_EQ(car.h->shift_up_request, 0u, "automatic: no shift up request");
  CHECK(car.in->flags & kInputGearRequest, "0x2000 stays in the record (not an edge)");
  car.h->unknown_2286 = 0;
  SetInput(car, {.kind = InputKind::kAi, .flags = kInputShiftDown});
  CompareInput(car, kExact);
  ApplyInputStep(car, FixedDt());
  CHECK_EQ(car.h->unknown_2286, 0u, "automatic without 0x2000: nothing");
  CHECK_EQ(car.h->shift_down_request, 0u, "automatic: no shift down request");
}

TEST(input_whole_nitrous_toggle) {
  // The edge cleared after the first call, so the split toggles once.
  Car car = RollingCar(20.0f, 3, CarSpec{.nitrous = 390.0f});
  SetInput(car, {.kind = InputKind::kAi, .flags = kInputNitrous});
  CompareInput(car, kExact);
  ApplyInputStep(car, FixedDt());
  CHECK_EQ(car.h->nitrous_on, 1u, "off with nitrous left: on");
  SetInput(car, {.kind = InputKind::kAi, .flags = kInputNitrous});
  CompareInput(car, kExact);
  ApplyInputStep(car, FixedDt());
  CHECK_EQ(car.h->nitrous_on, 0u, "on: off");
  car.h->nitrous_value = 0.0f;
  SetInput(car, {.kind = InputKind::kAi, .flags = kInputNitrous});
  CompareInput(car, kExact);
  ApplyInputStep(car, FixedDt());
  CHECK_EQ(car.h->nitrous_on, 0u, "none left: stays off");
  car.h->nitrous_on = 1;
  SetInput(car, {.kind = InputKind::kAi});
  ApplyInputStep(car, FixedDt());
  CHECK_EQ(car.h->nitrous_on, 1u, "no flag: unchanged");
}

// --- VehicleSimStep ---

// The body's position as RigidBody::Position gives it (its origin).
const vector_library::Vector& Pos(const Car& car) {
  return cp::BodyVector(car.rb, cp::kBodyOrigin);
}

TEST(input_whole_sim_step_edges_once_a_tick) {
  // Shift up and nitrous in the record: the old form's two steps act on
  // them once (cleared after the first), as do delta time's 1/120 x 4, 1/240
  // x 8 and 1/1000 x 33.3 steps over the same tick.
  Car car = RollingCar(20.0f, 3, CarSpec{.nitrous = 390.0f});
  SetRpm(car, 6000.0f);
  SetInput(car, {.kind = InputKind::kAi, .throttle = 1.0f, .flags = kInputShiftUp | kInputNitrous});
  const WholeRun run = {
      .ticks = 1,
      .record =
          [](Car& c, Recorder& r) {
            r.Add("x_gear_previous", c.h->gear_previous);
            r.Add("x_nitrous_on", c.h->nitrous_on);
            r.Add("x_flags", double(c.in->flags));
          },
  };
  std::vector<Schedule> schedules = WholeSchedules(1);
  schedules.insert(schedules.begin(), FixedSchedule(1));
  for (const Schedule& s : schedules) {
    const WholeState state = RunWhole(car, run, s);
    for (const auto& v : state.values) {
      if (v.name == "gear") CHECK_EQ(v.value, 4.0, "one shift up [" + s.label + "]");
      if (v.name == "x_nitrous_on") CHECK_EQ(v.value, 1.0, "nitrous toggled once [" + s.label + "]");
      if (v.name == "x_flags") CHECK_EQ(v.value, 0.0, "the edges cleared [" + s.label + "]");
    }
  }
}

TEST(input_whole_sim_step_latched_edges) {
  // An edge latched on a tick no step took (the record rebuilt without it):
  // VehicleSimStep ORs it back before ApplyInput, once.
  Car car = RollingCar(20.0f, 3, CarSpec{.nitrous = 390.0f});
  SetRpm(car, 6000.0f);
  SetInput(car, {.kind = InputKind::kAi, .throttle = 1.0f, .flags = kInputShiftUp | kInputNitrous});
  vehicle::VehicleLatchInputEdges(car.slot);
  car.in->flags = 0;  // the controllers' rebuild
  DeltaSimStep(car, 1.0 / 240.0);
  CHECK_EQ(car.h->nitrous_on, 1u, "the latched nitrous toggle applied");
  CHECK_EQ(car.h->gear, 4u, "the latched shift up applied");
  CHECK_EQ(car.in->flags, 0u, "the edges cleared");
  DeltaSimStep(car, 1.0 / 240.0);
  CHECK_EQ(car.h->nitrous_on, 1u, "applied once (not again on the next step)");
  // No edges: nothing latched.
  SetInput(car, {.kind = InputKind::kAi, .throttle = 1.0f, .flags = kInputGearRequest});
  vehicle::VehicleLatchInputEdges(car.slot);
  car.in->flags = 0;
  DeltaSimStep(car, 1.0 / 240.0);
  CHECK_EQ(car.in->flags, 0u, "no edges: nothing ORed back");
  CHECK_EQ(car.h->nitrous_on, 1u, "nitrous untouched");
  // Latched, then dropped (a mode change).
  SetInput(car, {.kind = InputKind::kAi, .flags = kInputNitrous});
  vehicle::VehicleLatchInputEdges(car.slot);
  vehicle::VehicleClearInputEdges();
  car.in->flags = 0;
  DeltaSimStep(car, 1.0 / 240.0);
  CHECK_EQ(car.h->nitrous_on, 1u, "dropped: not applied");
  // The 0x2000 request stays in the record for the tick's every step.
  SetInput(car, {.kind = InputKind::kAi, .flags = kInputGearRequest | kInputShiftDown});
  DeltaSimStep(car, 1.0 / 240.0);
  CHECK_EQ(car.in->flags, kInputGearRequest, "0x2000 kept, the edge cleared");
}

TEST(input_whole_sim_step_fields_put_back) {
  // substep_dt is dt / the count during the step and put back after; dt and
  // 1/dt pinned to the fixed step's; the track positions follow the body.
  Car car = RollingCar(20.0f);
  const float substep = car.h->substep_dt;
  DeltaSimStep(car, 0.007);
  CHECK_EQ_BITS(car.h->substep_dt, substep, "substep_dt put back");
  CHECK_EQ_BITS(car.h->dt, float(FixedDt()), "dt pinned to the fixed step's");
  CHECK_EQ_BITS(car.h->inverse_dt, float(1.0 / double(float(FixedDt()))), "1/dt pinned");
  const schema::TrackPositionData* own = track_collision::OwnTrackPosition(car.h);
  CHECK_EQ_BITS(own->point_x, Pos(car).x, "the car's track position at the body (x)");
  CHECK_EQ_BITS(own->point_z, Pos(car).z, "the car's track position at the body (z)");
  for (uint32_t w = 0; w < 4; w++) {
    const schema::TrackPositionData* wheel = track_collision::WheelTrackPosition(car.h, w);
    CHECK_EQ_BITS(wheel->point_y, car.wheel(w)->mount_point_y, "the wheel's track position");
  }
}

TEST(input_whole_sim_step_callback_unknown_and_steer_original) {
  // The collision world's callback not the ground's: the physics step's
  // original (0x820B6498) through `call` with r3 the vehicle and f1 dt; with
  // a NaN front slip, SteerTowards' original (0x820B5FD8) first, with the
  // step's dt and the input frame.
  Car car = RollingCar(20.0f);
  car.wheel(0)->slip_side = std::numeric_limits<float>::quiet_NaN();
  SetInput(car, {.kind = InputKind::kPad, .steering = 1.0f, .flags = kInputDigitalSteer});
  const schema::CollisionWorld world(schema::CarPhysicsGlobals::collision_world().address);
  const uint32_t callback = world.ground_callback();
  world.set_ground_callback(0x12345678u);
  std::vector<uint32_t> addresses;
  vehicle::GuestRegisters steer, physics;
  uint32_t steer_r1 = 0, physics_r1 = 0;
  const float substep = car.h->substep_dt;
  vehicle::VehicleSimStep(car.vehicle, car.slot, 0.005, Frame(),
                          [&](uint32_t address, uint32_t r1, const vehicle::GuestRegisters& r) {
                            addresses.push_back(address);
                            if (address == 0x820B5FD8u) {
                              steer = r;
                              steer_r1 = r1;
                            } else {
                              physics = r;
                              physics_r1 = r1;
                            }
                          });
  world.set_ground_callback(callback);
  CHECK(cp::CollisionWorldCallbackKnown(), "the callback put back");
  CHECK(addresses.size() == 2 && addresses[0] == 0x820B5FD8u && addresses[1] == 0x820B6498u,
        "SteerTowards' original, then the physics step's");
  CHECK_EQ(steer.r3, car.vehicle, "steer: r3 the vehicle");
  CHECK(steer.r4 == 0 && steer.r5 == 1, "steer: right");
  CHECK_EQ_BITS(steer.f2, 0.005, "steer: the step's dt");
  CHECK_EQ(steer_r1, Frame() - 176, "steer: the input frame");
  CHECK_EQ(physics.r3, car.vehicle, "physics: r3 the vehicle");
  CHECK_EQ_BITS(physics.f1, 0.005, "physics: f1 dt");
  CHECK_EQ(physics_r1, Frame(), "physics: the caller's frame");
  CHECK_EQ_BITS(car.h->substep_dt, substep, "substep_dt put back");
}

TEST(input_whole_sim_step_physics_refusal_call) {
  // A callee of the physics step refusing (UpdateSteering's tan on a NaN
  // steering input; kind 3 leaves the input as it is): its original through
  // `call` with r3 the vehicle and the physics frame (frame - 112). The
  // car's state is NaN after; nothing else is checked.
  Car car = RollingCar(20.0f);
  car.h->steering_input = std::numeric_limits<float>::quiet_NaN();
  SetInput(car, {.kind = InputKind::kNone});
  std::vector<uint32_t> addresses;
  std::vector<uint64_t> r3s;
  std::vector<uint32_t> r1s;
  vehicle::VehicleSimStep(car.vehicle, car.slot, 1.0 / 120.0, Frame(),
                          [&](uint32_t address, uint32_t r1, const vehicle::GuestRegisters& r) {
                            addresses.push_back(address);
                            r1s.push_back(r1);
                            r3s.push_back(r.r3);
                          });
  CHECK(!addresses.empty() && addresses[0] == 0x820B18B8u,
        "UpdateSteering's original through the call");
  CHECK(!r3s.empty() && r3s[0] == car.vehicle, "r3 the vehicle");
  CHECK(!r1s.empty() && r1s[0] == Frame() - 112, "the physics frame");
}

TEST(input_whole_sim_step_tick_snapshot) {
  // VehicleTickSnapshot: the status' speed in km/h and route position, as
  // VehicleTick's start.
  Car car = RollingCar(20.0f);
  schema::TrackPositionData* own = track_collision::OwnTrackPosition(car.h);
  own->route_section = 3;
  own->route_slice = 17;
  vehicle::VehicleTickSnapshot(car.vehicle);
  const schema::VehicleStatusData* status =
      cp::HStatus(schema::Vehicle(car.vehicle).status_address());
  CHECK_NEAR(status->speed_kmh, double(car.h->speed) * 3.6, 1e-4, "speed in km/h");
  CHECK_EQ(status->route_section, 3u, "route section");
  CHECK_EQ(status->route_slice, 17u, "route slice");
}

}  // namespace
}  // namespace unit_tests
