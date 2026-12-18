// vehicle_step.cpp's functions (the physics step's helpers): each one
// called alone on a settled car, its inputs written by the case, the old
// form (one 1/60 s step, or its 10 substeps of 1/600 s) against delta
// time's (the same 1/60 s cut into 2 x 1/120, 4 x 1/240 and 7 ms +
// 9.67 ms, each step inside a DeltaStepScope with its own dt and
// substep_dt).
//
// Where a function runs once a substep, a step of the comparison runs it
// substep_count times, as Vehicle::PhysicsStep does, after the resets the
// step makes before its substeps (BeginStep's accumulators, the force
// integrals, the ABS counts). Where a function has no dt in it, its inputs
// are what the step's earlier functions rebuild each step, so a step of the
// comparison starts from them again: the outputs must then be the same
// bits (tolerance 0, "no dt").

#include "unit_tests/fixtures_step_body.h"

#include "car_physics/float_ops.h"

#include <bit>
#include <cmath>
#include <limits>

namespace unit_tests {
namespace {

using namespace step_body;

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr float kNaNf = std::numeric_limits<float>::quiet_NaN();

// A settled default car (its wheels on the ground, loads and forces from
// real steps).
Car Settled(const CarSpec& spec = {}) {
  Car car = MakeCar(spec);
  Settle(car, 1.0);
  return car;
}

// --- BeginStep ---

TEST(step_body_begin_step_resets) {
  Car car = Settled();
  for (uint32_t i = 0; i < 5; i++) {
    cp::SetHVec(cp::HAt(car.h->wheel_accumulators_0_x, 16 * i), V(1.0f, 2.0f, 3.0f, 4.0f));
  }
  car.h->unknown_2448 = 5.0f;
  car.h->unknown_2452 = 6.0f;
  car.front_axle()->locked = 1;
  car.rear_axle()->locked = 1;
  const uint32_t count = car.h->step_count;
  // No dt in its resets: the same zeros either way; dt and 1/dt are the
  // step's own (checked below), the step count counts steps.
  const Comparison c = CompareForms(
      car, {.step = [&](double dt) { cp::VehicleBeginStep(car.h, dt); },
            .record =
                [&](Recorder& r) {
                  RecordAccumulators(r, car);
                  r.Add("2448", car.h->unknown_2448);
                  r.Add("2452", car.h->unknown_2452);
                  r.Add("locked.front", double(car.front_axle()->locked));
                  r.Add("locked.rear", double(car.rear_axle()->locked));
                }},
      {{"", 0.0, "no dt: BeginStep's resets are zeros at any step"}});
  CHECK(c.ok, "the resets agree");
  // The step's fields: dt and the float of 1/dt; one count a step.
  {
    const cp::DeltaStepScope scaled;
    cp::VehicleBeginStep(car.h, 1.0 / 144.0);
  }
  CHECK_EQ_BITS(car.h->dt, float(1.0 / 144.0), "dt is the step's");
  CHECK_EQ_BITS(car.h->inverse_dt, float(cp::ops::Fdivs(1.0, 1.0 / 144.0)), "1/dt is the step's");
  CHECK_EQ(car.h->step_count, count + 1, "one count a step (a count of steps, not of time)");
  // The vector's w after the copy: the zero vector's.
  CHECK_EQ_BITS(car.h->wheel_accumulators_0_w, 0.0f, "w copied from the zero vector");
}

// --- WheelLoads ---

TEST(step_body_wheel_loads) {
  Car car = Settled();
  // Wheel 0 positive, 1 negative (clamped to 0), 2 NaN (kept: "not less
  // than"), 3 off the ground (0).
  car.wheel(0)->suspension_force = 3100.0f;
  car.wheel(1)->suspension_force = -50.0f;
  car.wheel(2)->suspension_force = kNaNf;
  car.wheel(3)->on_ground = 0;
  car.wheel(3)->suspension_force = 2000.0f;
  car.h->wheels_on_ground = 3;
  const auto record = [&](Recorder& r) { RecordWheels(r, car, "load", &schema::VehicleWheelData::load); };
  CompareForms(car, {.step = [&](double) { cp::VehicleWheelLoads(car.h); }, .record = record},
               {{"load", 0.0, "no dt: the load is the suspension force clamped at 0"}});
  cp::VehicleWheelLoads(car.h);
  CHECK_EQ_BITS(car.wheel(0)->load, 3100.0f, "positive kept");
  CHECK_EQ_BITS(car.wheel(1)->load, 0.0f, "negative clamped to 0");
  CHECK(std::isnan(car.wheel(2)->load), "NaN kept (bge's not-less)");
  CHECK_EQ_BITS(car.wheel(3)->load, 0.0f, "off the ground: 0");
  // No wheel on the ground: every load 0.
  car.h->wheels_on_ground = 0;
  CompareForms(car, {.step = [&](double) { cp::VehicleWheelLoads(car.h); }, .record = record},
               {{"load", 0.0, "no dt: all zeros"}});
  cp::VehicleWheelLoads(car.h);
  for (uint32_t w = 0; w < 4; w++) {
    CHECK_EQ_BITS(car.wheel(w)->load, 0.0f, "airborne: load 0");
  }
}

// --- The surface getters ---

// A surface record in the vehicle's own grip records (+5716 on): its
// floats at +0, +12, +16 and +20.
uint32_t GripRecord(Car& car, uint32_t at, float v0, float v12, float v16, float v20) {
  cp::HAt(car.h->front_grip_0, at) = v0;
  cp::HAt(car.h->front_grip_0, at + 12) = v12;
  cp::HAt(car.h->front_grip_0, at + 16) = v16;
  cp::HAt(car.h->front_grip_0, at + 20) = v20;
  return cp::VehicleAddressOf(car.h) + 5716 + at;
}

void RecordSurfaces(Recorder& r, Car& car) {
  for (uint32_t w = 0; w < 4; w++) {
    r.Add(std::format("value.{}", w), cp::VehicleSurfaceValue(car.h, w));
    r.Add(std::format("value12.{}", w), cp::VehicleSurfaceValue12(car.h, w));
    r.Add(std::format("value16.{}", w), cp::VehicleSurfaceValue16(car.h, w));
    r.Add(std::format("value20.{}", w), cp::VehicleSurfaceValue20(car.h, w));
    r.Add(std::format("grip.{}", w), car.wheel(w)->surface_grip);
    r.Add(std::format("wear.{}", w), car.wheel(w)->surface_wear);
    r.Add(std::format("drag.{}", w), car.wheel(w)->surface_drag);
  }
}

TEST(step_body_surface_values) {
  Car car = Settled();
  const std::vector<Tolerance> exact = {{"", 0.0, "no dt: a table lookup"}};
  // Off (+2664 clear): the defaults, 0.0 and 1.0.
  CompareForms(car, {.step = [&](double) {}, .record = [&](Recorder& r) { RecordSurfaces(r, car); }},
               exact, {OneStep()});
  CHECK_EQ_BITS(cp::VehicleSurfaceValue(car.h, 0), 0.0, "off: SurfaceValue 0.0");
  CHECK_EQ_BITS(cp::VehicleSurfaceValue12(car.h, 0), 1.0, "off: SurfaceValue12 1.0");
  CHECK_EQ_BITS(car.wheel(0)->surface_grip, 1.0f, "off: +184 the default's bits");
  // On: wheel 0 kind 2 (a record in the vehicle), wheel 1 kind 3 (an empty
  // entry: the defaults), wheel 3 kind 1 (a record outside the vehicle,
  // read by address), wheel 2 kind 32 (index 32 + 699: offset 2924, past
  // the rear table, so the vehicle's word there, +2924, is read by address).
  car.h->surfaces_on = 1;
  const uint32_t front = GripRecord(car, 0, 0.02f, 0.9f, 0.7f, 0.3f);
  cp::HAt(car.h->front_surfaces_0, 4 * 2) = front;
  cp::HAt(car.h->front_surfaces_0, 4 * 3) = 0;
  car.wheel(0)->surface = 2;
  car.wheel(1)->surface = 3;
  const uint32_t outside = memory::Alloc(32, memory::kHeapZeroMemory);
  guest::StoreU32(outside + 0, std::bit_cast<uint32_t>(0.05f));
  guest::StoreU32(outside + 12, std::bit_cast<uint32_t>(0.8f));
  guest::StoreU32(outside + 16, std::bit_cast<uint32_t>(0.6f));
  guest::StoreU32(outside + 20, std::bit_cast<uint32_t>(0.25f));
  cp::HAt(car.h->rear_surfaces_0, 4 * 1) = outside;
  car.wheel(3)->surface = 1;
  car.wheel(2)->surface = 32;
  const uint32_t second = GripRecord(car, 64, 0.01f, 0.95f, 0.85f, 0.15f);
  cp::SetHBits(car.h->unknown_2924, second);
  CompareForms(car, {.step = [&](double) {}, .record = [&](Recorder& r) { RecordSurfaces(r, car); }},
               exact, {OneStep()});
  CHECK_EQ_BITS(cp::VehicleSurfaceValue(car.h, 0), double(0.02f), "the vehicle's record, +0");
  CHECK_EQ_BITS(cp::VehicleSurfaceValue12(car.h, 0), double(0.9f), "the vehicle's record, +12");
  CHECK_EQ_BITS(car.wheel(0)->surface_grip, 0.9f, "+184 stored");
  CHECK_EQ_BITS(cp::VehicleSurfaceValue16(car.h, 0), double(0.7f), "+16");
  CHECK_EQ_BITS(car.wheel(0)->surface_wear, 0.7f, "+188 stored");
  CHECK_EQ_BITS(cp::VehicleSurfaceValue20(car.h, 0), double(0.3f), "+20");
  CHECK_EQ_BITS(car.wheel(0)->surface_drag, 0.3f, "+196 stored");
  CHECK_EQ_BITS(cp::VehicleSurfaceValue(car.h, 1), 0.0, "an empty entry: the default");
  CHECK_EQ_BITS(cp::VehicleSurfaceValue16(car.h, 1), 1.0, "an empty entry: the default");
  CHECK_EQ_BITS(cp::VehicleSurfaceValue(car.h, 3), double(0.05f), "a record outside the vehicle");
  CHECK_EQ_BITS(cp::VehicleSurfaceValue20(car.h, 3), double(0.25f), "outside, +20");
  CHECK_EQ_BITS(cp::VehicleSurfaceValue12(car.h, 2), double(0.95f),
                "an entry past the tables, read by address");
  // The rest of the lookup's edges: wheel 1 kind 0xFFFFFFC9 (the index
  // wraps to 612: offset 2448, before the tables, the vehicle's word
  // there read by address) whose record is inside the vehicle below its
  // grip records (+2400: read by address); wheel 0's entry a record two
  // bytes into the grip records (misaligned: read by address). Neither
  // happens in play (kinds are small, records the vehicle's own).
  car.wheel(1)->surface = 0xFFFFFFC9u;
  cp::SetHBits(car.h->unknown_2448, cp::VehicleAddressOf(car.h) + 2400);
  cp::HAt(car.h->front_surfaces_0, 4 * 2) = front + 2;
  CompareForms(car, {.step = [&](double) {}, .record = [&](Recorder& r) { RecordSurfaces(r, car); }},
               exact, {OneStep()});
  memory::Free(outside);
}

// --- AccumulateTireForces ---

// Each substep adds force x (substep_dt / dt) into the wheel's integrals
// and accumulator: a step's sum is the step's mean force at any step
// (substep_dt / dt is 1/10 either way). Exact in real arithmetic; floats:
// 10 to 40 roundings of the sums (~6e-8 of the value each) and the
// quotient's rounding (~1e-7): rel 2e-6.
TEST(step_body_accumulate_tire_forces) {
  Car car = Settled();
  const float longs[4] = {1200.0f, -800.0f, 2500.5f, 0.0f};
  const float lats[4] = {-300.0f, 450.0f, 0.0f, -1700.25f};
  for (uint32_t w = 0; w < 4; w++) {
    car.wheel(w)->longitudinal_force = longs[w];
    car.wheel(w)->lateral_force = lats[w];
  }
  const Comparison c = CompareForms(
      car,
      {.step =
           [&](double dt) {
             cp::VehicleBeginStep(car.h, dt);
             for (uint32_t w = 0; w < 4; w++) {
               car.wheel(w)->force_integral = 0.0f;
               car.wheel(w)->force_integral_2 = 0.0f;
             }
             Substeps(car, [&] { cp::VehicleAccumulateTireForces(car.h, Frame()); });
           },
       .record =
           [&](Recorder& r) {
             RecordAccumulators(r, car);
             RecordWheels(r, car, "integral", &schema::VehicleWheelData::force_integral);
             RecordWheels(r, car, "integral2", &schema::VehicleWheelData::force_integral_2);
           }},
      {{"", 1e-3, "the step's mean force at any step; float sums' rounding", 2e-6}});
  NoteWorst(c);
  // The mean is the force itself.
  cp::VehicleBeginStep(car.h, FixedDt());
  for (uint32_t w = 0; w < 4; w++) {
    car.wheel(w)->force_integral = 0.0f;
  }
  Substeps(car, [&] { cp::VehicleAccumulateTireForces(car.h, Frame()); });
  CHECK_NEAR(car.wheel(2)->force_integral, 2500.5, 1e-2, "a step's integral: the force (its mean)");
}

// --- RollingResistance ---

void RollingInputs(Car& car) {
  // Wheel 0 spinning forward, 1 backward, 2 forward but slow enough to stop
  // within the span (clamped at 0), 3 backward slow (clamped too).
  car.wheel(0)->spin = 40.0f;
  car.wheel(1)->spin = -35.0f;
  car.wheel(2)->spin = 0.02f;
  car.wheel(3)->spin = -0.02f;
  for (uint32_t w = 0; w < 4; w++) {
    car.wheel(w)->load = 3000.0f;
  }
}

// The spin moves toward 0 by a drag proportional to substep_dt each
// substep, so a span's total is the same however it's cut, and a spin
// that reaches 0 stays there. Floats: each substep's subtraction rounds
// (half an ulp of ~40 rad/s, 2e-6; 40 substeps at most) and the drag's
// own product: abs 1e-4.
TEST(step_body_rolling_resistance) {
  Car car = Settled();
  RollingInputs(car);
  const auto record = [&](Recorder& r) { RecordWheels(r, car, "spin", &schema::VehicleWheelData::spin); };
  const auto step = [&](double) { Substeps(car, [&] { cp::VehicleRollingResistance(car.h); }); };
  const Comparison c = CompareForms(
      car, {.step = step, .record = record},
      {{"spin", 1e-4, "a drag x substep_dt a substep: linear in time; float rounding"}});
  NoteWorst(c);
  // The slow ones stop at 0 exactly in both forms.
  {
    const Snapshot s = Take(car);
    step(FixedDt());
    CHECK_EQ_BITS(car.wheel(2)->spin, 0.0f, "a slow forward spin stops at 0, not past it");
    CHECK_EQ_BITS(car.wheel(3)->spin, 0.0f, "a slow backward spin stops at 0, not past it");
    CHECK(car.wheel(0)->spin < 40.0f && car.wheel(1)->spin > -35.0f, "drag toward 0");
    Restore(car, s);
  }
  // A still wheel (0), a NaN spin (kept: neither branch), a wheel off the
  // ground (left alone).
  car.wheel(0)->spin = 0.0f;
  car.wheel(1)->spin = kNaNf;
  car.wheel(2)->on_ground = 0;
  car.wheel(2)->spin = 12.0f;
  CompareForms(car, {.step = step, .record = record},
               {{"spin", 1e-4, "as above (0, NaN and off-ground spins don't move)"}});
  step(FixedDt());
  CHECK_EQ_BITS(car.wheel(0)->spin, 0.0f, "still stays still");
  CHECK(std::isnan(car.wheel(1)->spin), "NaN kept");
  CHECK_EQ_BITS(car.wheel(2)->spin, 12.0f, "off the ground: untouched");
  // No wheel on the ground: nothing.
  car.h->wheels_on_ground = 0;
  car.wheel(3)->spin = 10.0f;
  CompareForms(car, {.step = step, .record = record}, {{"spin", 0.0, "no wheel on the ground: untouched"}});
  step(FixedDt());
  CHECK_EQ_BITS(car.wheel(3)->spin, 10.0f, "airborne: untouched");
}

// --- TurnWheels ---

void RecordAngles(Recorder& r, const Car& car) {
  RecordWheels(r, car, "angle", &schema::VehicleWheelData::angle);
}

// The wheel's drawn angle turns by -spin x dt a step, reshaped past 0.52
// rad a 1/60 s step; delta time's step is reshaped as the 1/60 s step it's
// a share of. With a constant spin the reshaped 1/60 s step is the same in
// every split, so the sums agree; floats: the old form's fnmsubs and fadds
// round to float, delta time's reshaping is in double (one or two float
// roundings of the angle, ~2.4e-7 at |angle| < 4, a step): abs 1e-6.
TEST(step_body_turn_wheels_within_and_past_limits) {
  Car car = Settled();
  // Wheel 0: within the limits (d = -0.333 rad a 1/60 s step); 1: past
  // the high limit (d = +1.0: reshaped to 0.488); 2: past the low limit
  // (d = -1.0: -0.488); 3: within, the other way.
  const float spins[4] = {20.0f, -60.0f, 60.0f, -15.0f};
  const float angles[4] = {0.1f, -1.0f, 1.0f, 0.0f};
  for (uint32_t w = 0; w < 4; w++) {
    car.wheel(w)->spin = spins[w];
    car.wheel(w)->angle = angles[w];
  }
  const Comparison c = CompareForms(
      car, {.step = [&](double) { cp::VehicleTurnWheels(car.h, Frame()); }, .record = [&](Recorder& r) { RecordAngles(r, car); }},
      {{"angle", 1e-6, "the 1/60 s step's reshaping kept; float vs double rounding"}});
  NoteWorst(c);
  const Snapshot s = Take(car);
  cp::VehicleTurnWheels(car.h, Frame());
  CHECK_NEAR(car.wheel(0)->angle, 0.1 - 20.0 * FixedDt(), 1e-6, "within: -spin x dt");
  CHECK_NEAR(car.wheel(1)->angle, -1.0 + (0.52 - 1.0 * 0.032), 2e-6, "past the high limit: 0.52 - d x 0.032");
  CHECK_NEAR(car.wheel(2)->angle, 1.0 + (-1.0 * -0.032 - 0.52), 2e-6, "past the low limit: d x -0.032 - 0.52");
  Restore(car, s);
  // Over several spans, the angles wrap (cases below) the same way.
  CompareForms(car,
               {.step = [&](double) { cp::VehicleTurnWheels(car.h, Frame()); },
                .record = [&](Recorder& r) { RecordAngles(r, car); },
                .spans = 4},
               {{"angle", 4e-6, "as above, four spans (four times the rounding)"}});
}

TEST(step_body_turn_wheels_wrap) {
  Car car = Settled();
  // 0: crosses +pi in the span (wraps by -2 pi); 1: crosses -pi (+2 pi);
  // 2: past 2 pi to start with (the whole turn taken off: trunc(angle /
  // 2 pi) = 1); 3: past -2 pi.
  const float spins[4] = {-20.0f, 20.0f, -5.0f, 5.0f};
  const float angles[4] = {3.0f, -3.0f, 7.0f, -7.0f};
  for (uint32_t w = 0; w < 4; w++) {
    car.wheel(w)->spin = spins[w];
    car.wheel(w)->angle = angles[w];
  }
  const Comparison c = CompareForms(
      car, {.step = [&](double) { cp::VehicleTurnWheels(car.h, Frame()); }, .record = [&](Recorder& r) { RecordAngles(r, car); }},
      {{"angle", 2e-6, "the wrap lands in (-pi, pi] whichever step crosses; rounding of +-2 pi"}});
  NoteWorst(c);
  cp::VehicleTurnWheels(car.h, Frame());
  CHECK_NEAR(car.wheel(0)->angle, 3.0 + 20.0 * FixedDt() - 2.0 * M_PI, 2e-6, "wrapped below pi");
  CHECK_NEAR(car.wheel(1)->angle, -3.0 - 20.0 * FixedDt() + 2.0 * M_PI, 2e-6, "wrapped above -pi");
  CHECK_NEAR(car.wheel(2)->angle, 7.0 + 5.0 * FixedDt() - 2.0 * M_PI, 2e-6, "a whole turn off");
  CHECK_NEAR(car.wheel(3)->angle, -7.0 - 5.0 * FixedDt() + 2.0 * M_PI, 2e-6, "a whole turn off");
}

// A NaN spin (fctiwz's NaN: INT32_MIN turns) and an angle too large for
// a 32-bit turn count (saturated at INT_MAX). Neither happens in play
// (spins are finite, angles in (-pi, pi]). The NaN case compares over the
// splits (NaN either way). The saturated reduction takes INT_MAX turns off
// once a step, so it isn't a function of time: compared at one delta step
// of 1/60 s (share 1.0), where delta time's reshaping must match the old
// form's bits.
TEST(step_body_turn_wheels_nan_and_saturated) {
  Car car = Settled();
  car.wheel(0)->spin = kNaNf;
  car.wheel(1)->angle = 1.0e11f;
  car.wheel(1)->spin = 0.0f;
  car.wheel(2)->angle = -1.0e11f;
  car.wheel(2)->spin = 0.0f;
  CompareForms(car, {.step = [&](double) { cp::VehicleTurnWheels(car.h, Frame()); }, .record = [&](Recorder& r) { r.Add("angle.0", car.wheel(0)->angle); }},
               {{"angle", 0.0, "NaN either way"}});
  CompareForms(car, {.step = [&](double) { cp::VehicleTurnWheels(car.h, Frame()); }, .record = [&](Recorder& r) { RecordAngles(r, car); }},
               {{"angle", 0.0, "share 1.0: the same reduction (INT_MAX turns, then 2 pi)", 1e-7}},
               {OneStep()});
  cp::VehicleTurnWheels(car.h, Frame());
  CHECK(std::isnan(car.wheel(0)->angle), "NaN spin: NaN angle");
  const double turn = double(std::bit_cast<float>(0x40C90FDBu));
  const double expected =
      double(float(double(float(1.0e11f) - double(float(double(INT32_MAX))) * turn) - turn));
  CHECK_NEAR(car.wheel(1)->angle, expected, 1e4, "INT_MAX turns off, then 2 pi");
  CHECK(car.wheel(2)->angle < -1.0e10f, "the negative one: INT_MIN's turns taken (cvttsd)");
}

// --- BrakeTorques ---

void RecordBrakes(Recorder& r, const Car& car) {
  RecordWheels(r, car, "torque", &schema::VehicleWheelData::brake_torque);
  RecordWheels(r, car, "share", &schema::VehicleWheelData::brake_share);
  RecordWheels(r, car, "force", &schema::VehicleWheelData::brake_force);
}

// No dt: each wheel's torque from the brake and handbrake (set each substep
// by ApplyInput's ramps and AntiLock, so the same inputs each step).
TEST(step_body_brake_torques) {
  Car car = Settled();
  const std::vector<Tolerance> exact = {{"", 0.0, "no dt: the brakes' split"}};
  const auto step = [&](double) { Substeps(car, [&] { cp::VehicleBrakeTorques(car.h); }); };
  const auto record = [&](Recorder& r) { RecordBrakes(r, car); };
  car.h->brake_efficiency = 0.9f;
  struct Case {
    float brake, handbrake;
    const char* what;
  };
  for (const Case& k : {Case{0.0f, 0.0f, "neither: zeros"}, Case{0.7f, 0.0f, "the brake alone"},
                        Case{0.0f, 1.0f, "the handbrake alone (the rear's share 0)"},
                        Case{0.5f, 0.6f, "both"}, Case{0.4f, -0.4f, "summing to 0: zeros"}}) {
    car.h->brake = k.brake;
    car.h->handbrake = k.handbrake;
    for (uint32_t w = 0; w < 4; w++) {
      car.wheel(w)->brake = k.brake;
      car.wheel(w)->brake_force = 99.0f;
    }
    CompareForms(car, {.step = step, .record = record}, exact);
    const Snapshot s = Take(car);
    step(FixedDt());
    Note(std::format("{}: torque front {} rear {} share rear {}", k.what, car.wheel(0)->brake_torque,
                     car.wheel(2)->brake_torque, car.wheel(2)->brake_share));
    CHECK_EQ_BITS(car.wheel(0)->brake_force, 0.0f, std::string(k.what) + ": +212 cleared");
    if (k.brake + k.handbrake == 0.0f) {
      CHECK_EQ_BITS(car.wheel(0)->brake_torque, 0.0f, std::string(k.what) + ": front 0");
      CHECK_EQ_BITS(car.wheel(2)->brake_share, 0.0f, std::string(k.what) + ": share 0");
    } else {
      CHECK_EQ_BITS(car.wheel(0)->brake_share, 1.0f, std::string(k.what) + ": the front's share 1");
      CHECK(car.wheel(2)->brake_torque >= 0.0f, std::string(k.what) + ": rear torque");
    }
    Restore(car, s);
  }
}

// --- AntiLock ---

void RecordAbs(Recorder& r, const Car& car) {
  RecordWheels(r, car, "brake", &schema::VehicleWheelData::brake);
  RecordWheelCounts(r, car, "count", &schema::VehicleWheelData::abs_count);
  r.Add("active", double(car.h->abs_active));
}

// No dt: each substep releases a wheel's brake when its slip is past the
// axle's threshold. The count is reset each step (Vehicle::PhysicsStep,
// before the substeps) and counts that step's substeps: 10 releases of the
// old step's 10, and of delta time's last step's (vehicle::DeltaSubsteps:
// 5 at 1/120, 2 at 1/240, 6 for the uneven split's 9.67 ms). The releases
// a second are the same (the substeps about the original's 1/600 s).
TEST(step_body_anti_lock) {
  Car car = Settled();
  const auto step = [&](double) {
    for (uint32_t w = 0; w < 4; w++) {
      car.wheel(w)->abs_count = 0;
    }
    Substeps(car, [&] { cp::VehicleAntiLock(car.h); });
  };
  const auto record = [&](Recorder& r) { RecordAbs(r, car); };
  const std::vector<Tolerance> exact = {
      {"count", 8.0, "that step's substeps: 10 old, the last delta step's 2 to 6 (one a "
                     "1/600 s substep either way)"},
      {"", 0.0, "no dt: on/off a substep"}};
  car.front_axle()->abs_threshold = 0.15f;
  car.rear_axle()->abs_threshold = 0.15f;
  car.h->abs = 1;
  car.h->speed = 20.0f;
  car.h->brake = 0.8f;
  // 0: locking (slip -0.9, past 1 - 0.15): released and counted; 1:
  // braking slip small (-0.2): kept; 2: positive slip (driving): kept;
  // 3: off the ground: skipped (its brake the vehicle's).
  car.wheel(0)->slip_long = -0.9f;
  car.wheel(0)->slip_side = 0.1f;
  car.wheel(1)->slip_long = -0.2f;
  car.wheel(1)->slip_side = 0.1f;
  car.wheel(2)->slip_long = 0.3f;
  car.wheel(2)->slip_side = 0.9f;
  car.wheel(3)->on_ground = 0;
  car.wheel(3)->slip_long = -0.95f;
  CompareForms(car, {.step = step, .record = record}, exact);
  {
    const Snapshot s = Take(car);
    step(FixedDt());
    CHECK_EQ_BITS(car.wheel(0)->brake, 0.0f, "locking: released");
    CHECK_EQ(car.wheel(0)->abs_count, car.h->substep_count, "released every substep, counted");
    CHECK_EQ_BITS(car.wheel(1)->brake, 0.8f, "small slip: braked");
    CHECK_EQ_BITS(car.wheel(2)->brake, 0.8f, "driving slip: braked");
    CHECK_EQ_BITS(car.wheel(3)->brake, 0.8f, "off the ground: the vehicle's brake");
    CHECK_EQ(car.wheel(3)->abs_count, 0u, "off the ground: not counted");
    Restore(car, s);
  }
  // No ABS: every wheel's brake the vehicle's.
  car.h->abs = 0;
  CompareForms(car, {.step = step, .record = record}, exact);
  step(FixedDt());
  CHECK_EQ_BITS(car.wheel(0)->brake, 0.8f, "no ABS: braked");
  car.h->abs = 1;
  // Below 10 km/h: none released.
  car.h->speed = 2.0f;
  CompareForms(car, {.step = step, .record = record}, exact);
  step(FixedDt());
  CHECK_EQ_BITS(car.wheel(0)->brake, 0.8f, "slow: braked");
  car.h->speed = 20.0f;
  // No brake: nothing to release.
  car.h->brake = 0.0f;
  CompareForms(car, {.step = step, .record = record}, exact);
  step(FixedDt());
  CHECK_EQ(car.wheel(0)->abs_count, 0u, "no brake: no release");
}

// --- SuspensionTorques ---

void RecordSuspension(Recorder& r, const Car& car) {
  RecordAccumulators(r, car);
  RecordWheels(r, car, "force", &schema::VehicleWheelData::suspension_force);
  RecordVec(r, "torque", BodyVec(car.body, cp::kBodyTorque));
}

// No dt: the load transfer from the last step's force integrals, as a
// force along the ground's up into the accumulators and a torque on the
// body. Its inputs (the suspension forces UpdateSuspension sets, the
// integrals, the body's torque cleared by Integrate) are rebuilt each step,
// so each step of the comparison starts from them again.
TEST(step_body_suspension_torques) {
  Car car = Settled();
  // Front wheels: the forward component (the ground's forward . the
  // wheel's); rear 2 a positive integral (load_transfer_2, +1828), rear 3
  // a negative one (load_transfer_1, +1824).
  car.wheel(0)->force_integral = 900.0f;
  car.wheel(1)->force_integral = -400.0f;
  car.wheel(2)->force_integral = 1500.0f;
  car.wheel(3)->force_integral = -1200.0f;
  car.cd->load_transfer_1 = 0.3f;
  car.cd->load_transfer_2 = 0.6f;
  const WheelInputs inputs = TakeWheels(car);
  const auto step = [&](double dt) {
    RestoreWheels(car, inputs);
    cp::VehicleBeginStep(car.h, dt);
    SetBodyVec(car.body, cp::kBodyTorque, V(0.0f, 0.0f, 0.0f));
    cp::VehicleSuspensionTorques(car.h, Frame());
  };
  const auto record = [&](Recorder& r) { RecordSuspension(r, car); };
  CompareForms(car, {.step = step, .record = record}, {{"", 0.0, "no dt: the same inputs each step"}});
  step(FixedDt());
  CHECK_NEAR(car.wheel(2)->suspension_force, inputs.wheels[2].suspension_force + 1500.0 * 0.6, 1e-2,
             "rear, positive integral: + load_transfer_2 x integral");
  CHECK_NEAR(car.wheel(3)->suspension_force, inputs.wheels[3].suspension_force - 1200.0 * 0.3, 1e-2,
             "rear, negative integral: + load_transfer_1 x integral");
  // A wheel off the ground: skipped.
  car.wheel(1)->on_ground = 0;
  const WheelInputs off = TakeWheels(car);
  CompareForms(car,
               {.step =
                    [&](double dt) {
                      RestoreWheels(car, off);
                      cp::VehicleBeginStep(car.h, dt);
                      SetBodyVec(car.body, cp::kBodyTorque, V(0.0f, 0.0f, 0.0f));
                      cp::VehicleSuspensionTorques(car.h, Frame());
                    },
                .record = record},
               {{"", 0.0, "no dt"}});
  RestoreWheels(car, off);
  const float before = car.wheel(1)->suspension_force;
  cp::VehicleSuspensionTorques(car.h, Frame());
  CHECK_EQ_BITS(car.wheel(1)->suspension_force, before, "off the ground: untouched");
  // No wheel on the ground: r3 stays the vehicle.
  for (uint32_t w = 0; w < 4; w++) {
    car.wheel(w)->on_ground = 0;
  }
  CHECK_EQ(cp::VehicleSuspensionTorques(car.h, Frame()), cp::kR3Vehicle, "none on the ground: r3 the vehicle");
}

// --- EngineTorque, the magic formula ---

TEST(step_body_engine_torque) {
  Car car = Settled();
  const std::vector<Tolerance> exact = {{"", 0.0, "no dt: the torque curve's lookup"}};
  car.h->turbo_torque_factor = 1.0f;
  struct Case {
    double x;
    const char* what;
  };
  const auto lookup = [&](const std::vector<Case>& cases) {
    for (const Case& k : cases) {
      CompareForms(car, {.step = [&](double) {}, .record = [&](Recorder& r) { r.Add(k.what, cp::VehicleEngineTorque(car.h, k.x)); }},
                   exact, {OneStep()});
    }
  };
  lookup({{1.0, "at the maximum: 0"}, {1.5, "past it: 0"}, {kNaN, "NaN: 0 (not less than 1)"},
          {0.01, "below idle: idle's"}, {0.5, "mid-curve"}, {0.7099, "near the peak"},
          {0.999, "the last segment"}});
  CHECK_EQ_BITS(cp::VehicleEngineTorque(car.h, 1.0), 0.0, "x >= 1: 0");
  CHECK_EQ_BITS(cp::VehicleEngineTorque(car.h, kNaN), 0.0, "NaN: 0");
  CHECK_EQ_BITS(cp::VehicleEngineTorque(car.h, 0.01), cp::VehicleEngineTorque(car.h, car.cd->idle_rpm),
                "below idle: idle's torque");
  const double mid = cp::VehicleEngineTorque(car.h, 0.5);
  CHECK(mid > 0.5 * car.cd->torque && mid < 1.01 * car.cd->torque, "mid-curve within the curve");
  // An idle of 0 and x < 1/32: the segment's t clamped at 0 (i = -1's
  // words: the curve's lookup as the translated code does it).
  car.cd->idle_rpm = 0.0f;
  lookup({{0.01, "below the first segment"}});
  // A NaN idle: fctidz's NaN (INT64_MIN) segment.
  car.cd->idle_rpm = kNaNf;
  lookup({{0.2, "a NaN idle"}});
  // A turbo's factor scales it.
  car.cd->idle_rpm = 0.1f;
  car.h->turbo_torque_factor = 1.5f;
  lookup({{0.5, "x 1.5"}});
}

TEST(step_body_magic_formula) {
  Car car = Settled();
  for (double x : {0.0, 0.05, 0.12, 0.5, -0.3, 2.0}) {
    for (uint32_t coefficients : {0x82600D00u, 0x82600D10u}) {
      CompareForms(car,
                   {.step = [&](double) {},
                    .record = [&](Recorder& r) { r.Add("force", cp::TireMagicFormula(coefficients, x)); }},
                   {{"force", 0.0, "no dt: the tire's curve"}}, {OneStep()});
    }
  }
  CHECK_EQ_BITS(cp::TireMagicFormula(0x82600D00u, 0.0), 0.0, "no slip, no force");
  CHECK(cp::TireMagicFormula(0x82600D00u, 0.1) > 0.0, "positive slip, positive force");
  CHECK(cp::TireMagicFormula(0x82600D00u, -0.1) < 0.0, "odd");
}

// --- SetGearValues, AxleReactionTorque, UpdateFreeAxle ---

TEST(step_body_set_gear_values) {
  Car car = Settled();
  for (int32_t gear : {-1, 0, 1, 3}) {
    car.h->gear = gear;
    CompareForms(car,
                 {.step = [&](double) { cp::VehicleSetGearValues(car.h); },
                  .record =
                      [&](Recorder& r) {
                        r.Add("ratio", car.h->total_ratio);
                        r.Add("value", car.h->gear_value);
                        r.Add("2312", car.h->unknown_2312);
                        r.Add("2320", car.h->unknown_2320);
                      }},
                 {{"", 0.0, "no dt: the gear's values"}});
  }
  car.h->gear = -1;
  cp::VehicleSetGearValues(car.h);
  const double reverse = car.h->total_ratio;
  car.h->gear = 0;
  cp::VehicleSetGearValues(car.h);
  const double neutral = car.h->total_ratio;
  car.h->gear = 1;
  cp::VehicleSetGearValues(car.h);
  CHECK_NEAR(reverse, 3.3 * 3.9, 1e-4, "reverse (-1): entry 0's ratio x the final drive");
  CHECK_EQ_BITS(float(neutral), car.h->total_ratio, "neutral (0) takes first's values");
  CHECK_NEAR(car.h->total_ratio, 3.6 * 3.9, 1e-4, "first");
}

TEST(step_body_axle_reaction_torque) {
  Car car = Settled();
  // Spins 0, forward, backward, forward: the brake's sign each way.
  const float spins[4] = {0.0f, 10.0f, -10.0f, 5.0f};
  for (uint32_t w = 0; w < 4; w++) {
    car.wheel(w)->spin = spins[w];
    car.wheel(w)->brake_torque = 300.0f + 10.0f * float(w);
    car.wheel(w)->longitudinal_force = 1000.0f - 400.0f * float(w);
  }
  CompareForms(car,
               {.step = [&](double) {},
                .record =
                    [&](Recorder& r) {
                      r.Add("front", cp::VehicleAxleReactionTorque(car.h, 0));
                      r.Add("rear", cp::VehicleAxleReactionTorque(car.h, 2));
                      RecordWheels(r, car, "reaction", &schema::VehicleWheelData::reaction_torque);
                    }},
               {{"", 0.0, "no dt: the tire and brake torques"}});
  cp::VehicleAxleReactionTorque(car.h, 0);
  cp::VehicleAxleReactionTorque(car.h, 2);
  const double r = cp::HCarDataFrontAxleOf(car.cd)->radius;
  CHECK_NEAR(car.wheel(0)->reaction_torque, -1000.0 * r, 1e-3, "still: (0 x brake - the tire's force) x radius");
  CHECK_NEAR(car.wheel(1)->reaction_torque, (-310.0 - 600.0) * r, 1e-3, "forward: (-1 x brake - force) x radius");
  CHECK_NEAR(car.wheel(2)->reaction_torque, (320.0 - 200.0) * cp::HCarDataRearAxleOf(car.cd)->radius, 1e-3, "backward: (+1 x brake - force) x radius");
}

void RecordFreeAxle(Recorder& r, const Car& car) {
  RecordWheels(r, car, "spin", &schema::VehicleWheelData::spin);
  RecordWheels(r, car, "momentum", &schema::VehicleWheelData::spin_momentum);
  RecordWheels(r, car, "brake_force", &schema::VehicleWheelData::brake_force);
}

// A substep's spin change is (the tire's torque / inertia) x substep_dt,
// and the brake slows it by brake x substep_dt / inertia, not past 0: both
// linear in time, so a span's change is the same however it's cut (a wheel
// stopped by the brake stays stopped in both). +212 is the brake's force
// in the last substep: a rate, the same at any substep while the wheel
// keeps moving or stays held. Floats: up to 40 roundings of ~10 rad/s
// (1e-6 each): abs 1e-4; the force's quotient of two small differences
// rel 1e-4.
TEST(step_body_update_free_axle) {
  Car car = Settled();
  const auto set = [&](uint32_t w, float spin, float force, float brake, float share) {
    car.wheel(w)->spin = spin;
    car.wheel(w)->longitudinal_force = force;
    car.wheel(w)->brake_torque = brake;
    car.wheel(w)->brake_share = share;
  };
  const auto step = [&](double) {
    Substeps(car, [&] {
      cp::VehicleUpdateFreeAxle(car.h, 0);
      cp::VehicleUpdateFreeAxle(car.h, 2);
    });
  };
  const auto record = [&](Recorder& r) { RecordFreeAxle(r, car); };
  const std::vector<Tolerance> tolerances = {
      {"spin", 1e-4, "linear in time; float rounding"},
      {"momentum", 1e-4, "spin x inertia", 1e-6},
      {"brake_force", 1e-2, "a rate: the same at any substep; quotient rounding", 1e-4}};
  // 0: spinning forward, driven backward by the tire, braked lightly
  // (keeps moving: spun > braking); 1: backward, beyond the brake (moved);
  // 2: no brake (the brake force left alone); 3: spinning forward a little
  // under a strong brake (stops in the first substep, held at 0).
  set(0, 30.0f, 400.0f, 100.0f, 1.0f);
  set(1, -30.0f, -400.0f, 100.0f, 1.0f);
  set(2, 12.0f, 200.0f, 0.0f, 0.5f);
  set(3, 0.05f, 0.0f, 2000.0f, 0.4f);
  car.wheel(2)->brake_force = 7.0f;
  CompareForms(car, {.step = step, .record = record}, tolerances);
  {
    const Snapshot s = Take(car);
    step(FixedDt());
    CHECK(car.wheel(0)->spin > 0.0f && car.wheel(0)->spin < 30.0f, "forward, slowed");
    CHECK(car.wheel(1)->spin < 0.0f && car.wheel(1)->spin > -30.0f, "backward, slowed");
    CHECK_EQ_BITS(car.wheel(2)->brake_force, 7.0f, "no brake: +212 left alone");
    CHECK_EQ_BITS(car.wheel(3)->spin, 0.0f, "stopped by the brake");
    Restore(car, s);
  }
  // 0: still and undriven (spun 0: held); 1: backward a little under a
  // strong brake (stops: not below -braking); 2: forward, driven forward
  // against a brake that holds it (spun > 0, <= braking: held each
  // substep; the brake's force the drive's, a rate); 3: NaN (neither
  // side: held at 0).
  set(0, 0.0f, 0.0f, 500.0f, 1.0f);
  set(1, -0.05f, 0.0f, 2000.0f, 1.0f);
  set(2, 0.0f, -100.0f, 3000.0f, 0.6f);
  set(3, kNaNf, 0.0f, 100.0f, 1.0f);
  CompareForms(car, {.step = step, .record = record}, tolerances);
  step(FixedDt());
  CHECK_EQ_BITS(car.wheel(0)->spin, 0.0f, "still: held");
  CHECK_EQ_BITS(car.wheel(1)->spin, 0.0f, "backward: stopped");
  CHECK_EQ_BITS(car.wheel(2)->spin, 0.0f, "held against the drive");
  CHECK(car.wheel(2)->brake_force > 0.0f, "the holding brake's force");
  CHECK_EQ_BITS(car.wheel(3)->spin, 0.0f, "NaN: held at 0");
}

// --- The input setters and ramps ---

TEST(step_body_clamped_setters) {
  Car car = Settled();
  struct Case {
    double value;
    const char* what;
  };
  for (const Case& k : {Case{-0.5, "below 0"}, Case{0.4, "within"}, Case{1.7, "above 1"},
                        Case{kNaN, "NaN (kept)"}}) {
    CompareForms(car,
                 {.step =
                      [&](double) {
                        cp::VehicleSetBrake(car.h, k.value);
                        cp::VehicleSetHandbrake(car.h, k.value);
                        cp::VehicleSetThrottle(car.h, k.value);
                        cp::VehicleSetValue2388(car.h, k.value, 1);
                      },
                  .record =
                      [&](Recorder& r) {
                        r.Add("brake", car.h->brake);
                        r.Add("handbrake", car.h->handbrake);
                        r.Add("throttle", car.h->throttle);
                        r.Add("2388", car.h->value2388);
                        r.Add("traction_limit", car.h->traction_limit);
                      }},
                 {{"", 0.0, std::string("no dt: a clamp, ") + k.what}});
  }
  CHECK_EQ_BITS(cp::VehicleSetBrake(car.h, -0.5), 0.0, "clamped to 0");
  CHECK_EQ_BITS(cp::VehicleSetThrottle(car.h, 1.7), 1.0, "clamped to 1");
  CHECK_EQ_BITS(cp::VehicleSetHandbrake(car.h, 0.4), 0.4, "kept");
  CHECK(std::isnan(cp::VehicleSetBrake(car.h, kNaN)), "NaN kept");
  // SetValue2388: the value clamped, and 1 - 0.9 x value clamped.
  cp::VehicleSetValue2388(car.h, 2.0, 1);
  CHECK_EQ_BITS(car.h->value2388, 1.0f, "2388 clamped to 1");
  CHECK_EQ_BITS(car.h->traction_limit, 0.0f, "1 - 1.8 clamped to 0");
  CHECK_EQ(car.h->value2388_set, 1u, "the flag");
  cp::VehicleSetValue2388(car.h, -1.0, 0);
  CHECK_EQ_BITS(car.h->value2388, 0.0f, "2388 clamped to 0");
  CHECK_EQ_BITS(car.h->traction_limit, 1.0f, "1 + 0.9 clamped to 1");
  cp::VehicleSetValue2388(car.h, 0.5, 0);
  CHECK_NEAR(car.h->traction_limit, 0.55, 1e-6, "1 - 0.45");
  cp::VehicleRequestShiftUp(car.h);
  cp::VehicleRequestShiftDown(car.h);
  cp::VehicleRequest2286(car.h);
  CHECK(car.h->shift_up_request == 1 && car.h->shift_down_request == 1 && car.h->unknown_2286 == 1,
        "the requests' bytes");
}

void RecordPedals(Recorder& r, const Car& car) {
  r.Add("throttle", car.h->throttle);
  r.Add("brake", car.h->brake);
  r.Add("handbrake", car.h->handbrake);
  r.Add("reverse", car.h->reverse_throttle);
}

// The ramps add the car data's rate x the step's time (ApplyInput passes
// the step's dt), to 1.0: linear in time, so a span's rise is the same
// however it's cut, and a ramp that reaches 1 stays there. Floats: one
// float rounding of the sum a step (6e-8 each, four spans of up to four
// steps): abs 1e-6.
TEST(step_body_ramps) {
  Car car = Settled();
  car.h->gear = 1;
  const auto ramps = [&](uint32_t on, double dt) {
    cp::VehicleRampThrottle(car.h, on, dt);
    cp::VehicleRampBrake(car.h, on, dt);
    cp::VehicleRampHandbrake(car.h, on, dt);
    cp::VehicleRampReverseThrottle(car.h, on, dt);
  };
  const auto record = [&](Recorder& r) { RecordPedals(r, car); };
  for (uint32_t on : {0x1u, 0x101u}) {
    car.h->throttle = car.h->brake = car.h->handbrake = car.h->reverse_throttle = 0.0f;
    const Comparison c = CompareForms(
        car, {.step = [&](double dt) { ramps(on, dt); }, .record = record, .spans = 4},
        {{"", 1e-6, "rate x time to 1.0: linear; float rounding"}});
    NoteWorst(c);
    // Near the top: reaching 1 within the span (clamped) in both.
    car.h->throttle = car.h->brake = car.h->handbrake = car.h->reverse_throttle = 0.98f;
    CompareForms(car, {.step = [&](double dt) { ramps(on, dt); }, .record = record},
                 {{"", 0.0, "clamped at 1.0 either way"}});
  }
  ramps(1, FixedDt());
  CHECK_EQ_BITS(car.h->throttle, 1.0f, "clamped at 1");
  // Off: zeros (the byte's low bits only: 0x100 is off).
  CompareForms(car, {.step = [&](double dt) { ramps(0x100, dt); }, .record = record},
               {{"", 0.0, "off: 0"}});
  ramps(0x100, FixedDt());
  CHECK_EQ_BITS(car.h->brake, 0.0f, "off: 0");
  // The throttle in reverse: 0.
  car.h->gear = -1;
  car.h->throttle = 0.5f;
  CompareForms(car, {.step = [&](double dt) { ramps(1, dt); }, .record = record},
               {{"throttle", 0.0, "reverse: the throttle 0"}, {"", 1e-6, "linear; rounding"}});
  cp::VehicleRampThrottle(car.h, 1, FixedDt());
  CHECK_EQ_BITS(car.h->throttle, 0.0f, "reverse: throttle 0");
}

}  // namespace
}  // namespace unit_tests
