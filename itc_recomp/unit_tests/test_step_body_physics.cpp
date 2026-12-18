// vehicle_physics.cpp's step functions: Vehicle::ProbeGround on the flat
// ground (and a slope), Vehicle::Unflip, Vehicle::RefreshFromBody and the
// whole Vehicle::PhysicsStep (with tan's error path's redo of the
// smoothing), the old form (one 1/60 s step) against delta time's (the same
// span cut into 2 x 1/120, 4 x 1/240 and 7 ms + 9.67 ms).
//
// ProbeGround, Unflip and RefreshFromBody have no dt: functions of the
// body's state, the same bits at any step. The whole step's tolerances are
// the semi-implicit Euler integrator's: the body, the suspension and the
// tires are stepped once a step with their forces held over it (the
// position from the step's end velocity), so a span cut into k steps moves
// differently by up to:
// - position: a T^2 (k - 1) / (2 k) under an acceleration a held over the
//   span T (exactly that for gravity alone, the airborne case); with the
//   suspension's and tires' accelerations, a <= 3 g: 4e-3 m;
// - velocity and spin: half the change of the acceleration within the span
//   times T; the suspension (natural frequency ~11 rad/s, ~50 rad/s past
//   80% of its travel) and the load transfer's one-step lag change it by up
//   to ~6 m/s^2 (rad/s^2 for the spin) a span: 0.05 m/s and 0.05 rad/s;
// - the wheels' spins: the tire-wheel loop is the stiffest (that's why
//   there are substeps): 1% of the spin + 0.05 rad/s; the suspension's
//   travel 1e-3 m, the rpm 1% (the drivetrain's spin).

#include "unit_tests/fixtures_step_body.h"

#include "car_physics/float_ops.h"
#include "schema/car_physics.h"

#include <cmath>
#include <limits>

namespace unit_tests {
namespace {

using namespace step_body;

constexpr float kNaNf = std::numeric_limits<float>::quiet_NaN();

const std::vector<Tolerance> kWholeStep = {
    {"body.position", 4e-3, "Euler: a T^2 (k-1)/(2k), a <= 3 g"},
    {"body.origin", 4e-3, "Euler: the position's"},
    {"body.velocity", 0.05, "Euler: T x half the acceleration's change in the span"},
    {"body.speed", 0.05, "Euler: the velocity's"},
    {"body.spin", 0.05, "Euler: T x half the angular acceleration's change"},
    {"body.orientation", 1e-3, "the spin's difference over the span"},
    {"wheel.spin", 0.05, "the tire-wheel loop: 1% + 0.05 rad/s", 0.01},
    {"wheel.travel", 1e-3, "the suspension's position: Euler"},
    {"rpm", 0.0, "the drivetrain's spin", 0.01},
    {"steering_smoothed", 1e-4,
     "pow(0.5, share) composes to 0.5, but its target (the clamped steering: the counter-steer "
     "from the yaw rate, the speed's limit) moves within the span: half its change"},
    {"on_ground", 0.0, "the same wheels on the ground"},
    {"upright", 0.0, "the same upright byte"},
};

// kWholeStep with one prefix's tolerance replaced.
std::vector<Tolerance> Override(std::vector<Tolerance> t, const Tolerance& with) {
  for (Tolerance& x : t) {
    if (x.prefix == with.prefix) {
      x = with;
      return t;
    }
  }
  t.push_back(with);
  return t;
}

void RecordWholeStep(Recorder& r, Car& car) {
  RecordVec(r, "body.position", BodyVec(car.body, cp::kBodyCenterOfMass));
  RecordVec(r, "body.origin", BodyVec(car.body, cp::kBodyOrigin));
  RecordVec(r, "body.velocity", BodyVec(car.body, cp::kBodyVelocity));
  r.Add("body.speed", schema::RigidBody(car.body).speed());
  RecordVec(r, "body.spin", BodyVec(car.body, cp::kBodyAngularVelocity));
  RecordVec(r, "body.orientation", BodyVec(car.body, cp::kBodyOrientation), true);
  RecordWheels(r, car, "wheel.spin", &schema::VehicleWheelData::spin);
  RecordWheels(r, car, "wheel.travel", &schema::VehicleWheelData::travel);
  r.Add("rpm", car.h->rpm);
  r.Add("steering_smoothed", car.h->steering_smoothed);
  r.Add("on_ground", double(car.h->wheels_on_ground));
  r.Add("upright", double(car.h->upright));
}

Comparison CompareWholeStep(Car& car, int spans = 1,
                            const std::vector<Tolerance>& tolerances = kWholeStep,
                            const char* file = __builtin_FILE(), int line = __builtin_LINE()) {
  const Comparison c = CompareForms(car,
                                    {.step = [&](double dt) { PhysicsStep(car, dt); },
                                     .record = [&](Recorder& r) { RecordWholeStep(r, car); },
                                     .spans = spans},
                                    tolerances, StandardSplits(), file, line);
  NoteWorst(c);
  return c;
}

uint32_t WorldAddress() {
  return schema::CarPhysicsGlobals::collision_world().address;
}

// The car upside down (turned pi about x), its center `height` above the
// ground, at rest, the vehicle's copies refreshed.
void Flip(Car& car, float height) {
  cp::RigidBodySetOrientation(car.body, V(1.0f, 0.0f, 0.0f, 0.0f), Frame());
  cp::RigidBodySetCenterOfMassPosition(car.body, V(0.0f, height, 0.0f, 1.0f), Frame());
  SetVelocity(car, 0.0f, 0.0f, 0.0f);
  SetAngularVelocity(car, 0.0f, 0.0f, 0.0f);
  cp::VehicleRefreshFromBody(car.h, Frame());
}

// --- ProbeGround ---

void RecordProbe(Recorder& r, Car& car) {
  RecordVec(r, "up", cp::HVec(car.h->ground_up_x));
  RecordVec(r, "forward", cp::HVec(car.h->ground_forward_x));
  RecordVec(r, "side", cp::HVec(car.h->ground_side_x));
  RecordVec(r, "ground_velocity", cp::HVec(car.h->ground_velocity_x));
  r.Add("slip_term", car.h->slip_term);
  r.Add("yaw_rate", car.h->yaw_rate);
  r.Add("roll", car.h->roll);
  RecordWheels(r, car, "distance", &schema::VehicleWheelData::ground_distance);
  RecordWheels(r, car, "contact_y", &schema::VehicleWheelData::contact_point_y);
  RecordVec(r, "front_mid", cp::HVec(car.front_axle()->contacts_midpoint_x));
  RecordVec(r, "rear_velocity", cp::HVec(car.rear_axle()->velocity_x));
}

const std::vector<Tolerance> kNoDt = {{"", 0.0, "no dt: a function of the body's state"}};

Comparison CompareProbe(Car& car, const char* file = __builtin_FILE(), int line = __builtin_LINE()) {
  return CompareForms(car,
                      {.step =
                           [&](double) {
                             double f1 = 0.0;
                             cp::VehicleProbeGround(car.h, Frame(), &f1);
                           },
                       .record = [&](Recorder& r) { RecordProbe(r, car); }},
                      kNoDt, StandardSplits(), file, line);
}

TEST(step_body_probe_ground_slow) {
  // At rest: speed^2 under 10 (kept), the side velocity not under 0.3 x
  // the forward (0 against 0: atan2's path).
  Car car = MakeCar();
  Settle(car, 1.0);
  CompareProbe(car);
  double f1 = 0.0;
  cp::VehicleProbeGround(car.h, Frame(), &f1);
  CHECK_NEAR(car.h->ground_up_y, 1.0, 1e-6, "flat: up is +y");
  CHECK_NEAR(car.h->ground_forward_x, 1.0, 1e-6, "facing +x: forward +x");
  CHECK_EQ_BITS(double(car.h->roll), f1, "f1 is the roll");
  // Slow, sliding sideways: 1 m/s along x, 0.5 m/s across (atan2), under
  // speed^2 10.
  SetVelocity(car, 1.0f, 0.0f, 0.5f);
  CompareProbe(car);
  cp::VehicleProbeGround(car.h, Frame(), &f1);
  CHECK_NEAR(car.h->slip_term, std::atan2(0.5, 1.0) * 1.25 * -0.1, 1e-4,
             "slip term: atan2(side, |forward|) x speed^2 x -0.1");
}

TEST(step_body_probe_ground_fast) {
  // 20 m/s straight with a small drift: speed^2 clamped to 10; the side
  // under 0.3 x the forward (divided).
  Car car = MakeCar();
  Settle(car, 1.0);
  SetVelocity(car, 20.0f, 0.0f, 1.0f);
  SetAngularVelocity(car, 0.0f, 0.3f, 0.0f);
  cp::VehicleSyncFromBody(car.h, Frame() - 368);  // the vehicle's copy of the spin
  CompareProbe(car);
  double f1 = 0.0;
  cp::VehicleProbeGround(car.h, Frame(), &f1);
  CHECK_NEAR(car.h->slip_term, (1.0 / 20.0) * 10.0 * -0.1, 1e-5, "slip term: side / |forward| x 10 x -0.1");
  CHECK_NEAR(car.h->yaw_rate, 0.3, 1e-6, "the yaw rate: the spin . up");
}

TEST(step_body_probe_ground_slope_and_surface) {
  // A 10-degree slope across x (the stub's plane) and a surface value of 3.
  Car car = MakeCar();
  const float a = float(10.0 * M_PI / 180.0);
  SetGroundPlane({.set = true, .nx = -std::sin(a), .ny = std::cos(a), .nz = 0.0f, .height = 0.0f, .surface = 3});
  Settle(car, 0.5);
  CompareProbe(car);
  double f1 = 0.0;
  cp::VehicleProbeGround(car.h, Frame(), &f1);
  CHECK_NEAR(car.h->ground_up_y, std::cos(a), 1e-4, "up follows the plane's normal");
  CHECK_EQ(car.wheel(0)->surface, 3u, "the surface's bits stored");
}

// --- Unflip ---

void RecordUnflip(Recorder& r, Car& car) {
  RecordVec(r, "position", BodyVec(car.body, cp::kBodyCenterOfMass));
  RecordVec(r, "orientation", BodyVec(car.body, cp::kBodyOrientation), true);
  r.Add("upright", double(car.h->upright));
}

Comparison CompareUnflip(Car& car, uint32_t* r3, const char* file = __builtin_FILE(),
                         int line = __builtin_LINE()) {
  return CompareForms(car,
                      {.step = [&](double) { cp::VehicleUnflip(car.h, Frame(), r3); },
                       .record = [&](Recorder& r) { RecordUnflip(r, car); }},
                      kNoDt, StandardSplits(), file, line);
}

TEST(step_body_unflip) {
  Car car = MakeCar();
  Settle(car, 1.0);
  uint32_t r3 = 0;
  // Upright and slow: nothing (the tilt not below -0.8).
  car.h->upright = 1;
  CompareUnflip(car, &r3);
  CHECK(cp::VehicleUnflip(car.h, Frame(), &r3), "upright: native");
  CHECK_EQ(r3, cp::kR3Vehicle + 16, "upright: r3 the vehicle's +16 (Vec3::Dot's)");
  CHECK_EQ(car.h->upright, 1u, "upright: untouched");
  // Fast (2 m/s or more): nothing, whatever the tilt.
  Flip(car, 1.0f);
  SetVelocity(car, 3.0f, 0.0f, 0.0f);
  cp::VehicleRefreshFromBody(car.h, Frame());
  car.h->speed = 3.0f;
  CompareUnflip(car, &r3);
  CHECK(cp::VehicleUnflip(car.h, Frame(), &r3), "fast: native");
  CHECK_EQ(r3, cp::kR3Vehicle, "fast: r3 the vehicle");
  CHECK_NEAR(BodyVec(car.body, cp::kBodyOrientation).x, 1.0, 1e-6, "fast: still upside down");
  // Upside down and slow: turned onto the ground's normal, lowered by the
  // ground's distance, the upright byte cleared.
  Flip(car, 1.0f);
  car.h->speed = 0.0f;
  car.h->upright = 1;
  CompareUnflip(car, &r3);
  CHECK(cp::VehicleUnflip(car.h, Frame(), &r3), "upside down: native");
  CHECK_EQ(r3, car.body + cp::kBodyMatrix + 48, "r3: the body's matrix + 48 (UpdateOrigin's)");
  // Row 0 of the matrix it turns the body to is normalize(row 2 x row 2):
  // the zero vector normalized, NaN (the original's code: sub_820AFE90
  // crosses the copies at +112 and +128 of the same +224), so the body's
  // orientation comes out NaN. Not a step dependence (no dt); the
  // original's own result, reported.
  const vl::Vector q = BodyVec(car.body, cp::kBodyOrientation);
  CHECK(std::isnan(q.w), "the original's quirk: the unflipped orientation is NaN");
  CHECK_NEAR(BodyVec(car.body, cp::kBodyCenterOfMass).y, 1.0 - 0.0, 1.0, "lowered toward the ground");
  CHECK_EQ(car.h->upright, 0u, "the upright byte cleared");
}

// Where the world's ground callback isn't TrackCollision::GroundCallback
// (never in play: CollisionWorld::Setup sets it), Unflip refuses (its
// lifted original), and ProbeGround's callback answers nothing (the host
// result's zeros).
TEST(step_body_unknown_ground_callback) {
  Car car = MakeCar();
  Settle(car, 0.5);
  Flip(car, 1.0f);
  car.h->speed = 0.0f;
  const schema::CollisionWorld world(WorldAddress());
  const uint32_t callback = world.ground_callback();
  world.set_ground_callback(0x82000000u);
  CHECK(!cp::CollisionWorldCallbackKnown(), "the callback isn't the ground's");
  uint32_t r3 = 0;
  const bool unflip = cp::VehicleUnflip(car.h, Frame(), &r3);
  // ProbeGround's normals stay the result's zeros (an unnormalizable up).
  const Snapshot s = Take(car);
  CompareForms(car,
               {.step =
                    [&](double) {
                      double f1 = 0.0;
                      cp::VehicleProbeGround(car.h, Frame(), &f1);
                    },
                .record = [&](Recorder& r) { RecordWheels(r, car, "normal_y", &schema::VehicleWheelData::ground_normal_y); }},
               kNoDt);
  double f1 = 0.0;
  cp::VehicleProbeGround(car.h, Frame(), &f1);
  const float normal = car.wheel(0)->ground_normal_y;
  Restore(car, s);
  world.set_ground_callback(callback);
  CHECK(!unflip, "Unflip refuses where the callback isn't known");
  CHECK_EQ_BITS(normal, 0.0f, "ProbeGround: no answer, the normal's zeros");
  CHECK(cp::CollisionWorldCallbackKnown(), "put back");
}

// --- RefreshFromBody ---

TEST(step_body_refresh_from_body) {
  Car car = MakeCar();
  Settle(car, 1.0);
  SetVelocity(car, 5.0f, 0.2f, -1.0f);
  SetAngularVelocity(car, 0.1f, 0.4f, -0.2f);
  CompareForms(car,
               {.step = [&](double) { cp::VehicleRefreshFromBody(car.h, Frame()); },
                .record =
                    [&](Recorder& r) {
                      RecordProbe(r, car);
                      RecordVec(r, "row0", cp::HVec(car.h->body_row0_x));
                      RecordWheels(r, car, "side_x", &schema::VehicleWheelData::side_axis_x);
                      RecordWheels(r, car, "position_y", &schema::VehicleWheelData::position_y);
                    }},
               kNoDt);
}

// --- The whole step ---

TEST(step_body_physics_step_at_rest) {
  Car car = MakeCar();
  Settle(car, 2.0);
  const Comparison c = CompareWholeStep(car);
  CHECK(c.ok, "at rest: within the integrator's bounds");
}

TEST(step_body_physics_step_driving) {
  // 20 m/s in third, 70% throttle, a little steering, the wheels rolling.
  Car car = MakeCar();
  Settle(car, 1.0);
  SetForwardSpeed(car, 20.0f);
  MatchWheelSpins(car);
  SetGear(car, 3);
  SetRpm(car, 4000.0f);
  car.h->throttle = 0.7f;
  car.h->steering_input = 0.1f;
  // Settled into it first (the load transfer and the tires' forces from
  // real steps), then compared.
  for (int i = 0; i < 30; i++) {
    PhysicsStep(car, FixedDt());
  }
  CompareWholeStep(car);
}

// ABS: 25 m/s, full brake with ABS: the wheels lock and AntiLock releases
// them, on or off a substep. First found as a step dependence (ABS at 1.2
// to 2.4 kHz with 10 substeps a delta step instead of 600 Hz); delta time's
// substeps are now about the original's 1/600 s (vehicle::DeltaSubsteps),
// so ABS acts at the original's rate. The wheels' spins at the step's end
// are still one phase of the release cycle, a bang-bang loop that any
// difference in the body's state (integrated once a step) shifts: front
// 11.67 against 11.28 rad/s at 7 ms + 9.67 ms, rear 37.1 against 29.6 at
// 2 x 1/120 (rolling would be ~80). Not a constant to convert (the audit's
// "not a constant to scale"): the body's braking, what the release cycle
// does, agrees within the bounds; the spins within the cycle's swing (10
// rad/s) and the rpm (it follows the driven wheels) within that share.
TEST(step_body_physics_step_braking_abs) {
  // Brakes five times the default's, so they lock the wheels.
  Car car = MakeCar({.front_brake = 5.0f, .rear_brake = 5.0f});
  Settle(car, 1.0);
  SetForwardSpeed(car, 25.0f);
  MatchWheelSpins(car);
  SetGear(car, 4);
  SetRpm(car, 4500.0f);
  for (int i = 0; i < 10; i++) {
    PhysicsStep(car, FixedDt());
  }
  car.h->brake = 1.0f;
  for (int i = 0; i < 3; i++) {
    PhysicsStep(car, FixedDt());
  }
  uint32_t released = 0;
  {
    const Snapshot s = Take(car);
    PhysicsStep(car, FixedDt());
    for (uint32_t w = 0; w < 4; w++) {
      released += car.wheel(w)->abs_count;
    }
    Restore(car, s);
  }
  Note(std::format("ABS releases in one old-form step: {}", released));
  CHECK(released > 0, "the ABS releases some wheel");
  std::vector<Tolerance> t = {
      {"wheel.spin", 10.0, "one phase of ABS's release cycle at the step's end: its swing"},
      {"rpm", 0.04, "the driven wheels' phase through the clutch (0.04 of the maximum)"}};
  t.insert(t.end(), kWholeStep.begin(), kWholeStep.end());
  CompareWholeStep(car, 1, t);
}

TEST(step_body_physics_step_airborne) {
  // 3 m up at 10 m/s: no wheel on the ground (WheelLoads' and
  // RollingResistance's early returns), gravity alone on the body. Six
  // spans: the drop differs by exactly g T^2 (k - 1) / (2 k) a span (the
  // velocity agrees at each span's end), at most 6 x g T^2 / 2 = 8.2e-3 m.
  Car car = MakeCar();
  Settle(car, 0.5);
  Place(car, 0.0f, 3.0f, 0.0f);
  SetForwardSpeed(car, 10.0f);
  const double g = 9.8, T = FixedDt();
  std::vector<Tolerance> t = kWholeStep;
  t = Override(t, {"body.position.y", 6.0 * g * T * T / 2.0 + 1e-5, "free fall, 6 spans: 6 x g T^2 (k-1)/(2k)"});
  t = Override(t, {"body.origin.y", 6.0 * g * T * T / 2.0 + 1e-5, "free fall: the position's"});
  t = Override(t, {"body.velocity", 1e-4, "free fall: the velocity is linear in time (float rounding)"});
  // The hanging wheels' travel relaxes toward the droop through their
  // spring and damper (stiff: ~50 rad/s past 80% of the travel), stepped
  // by Euler: 0.01 m.
  t = Override(t, {"wheel.travel", 1e-2, "the hanging wheels' spring and damper: Euler, stiff"});
  const Comparison c = CompareWholeStep(car, 6, t);
  // The drop's difference is the integrator's, by the formula, with the
  // span's mean acceleration the old form's own: at 4 x 1/240, 6 a T^2
  // 3/8. Within 1e-4 m: the engine shake (UpdateAero: the original's push
  // once a 1/60 s step owed; -0.3 m/s^2 for one of the old form's six
  // steps) lands at another point of the span in delta time's steps, up to
  // its impulse x T = 8e-5 m.
  const double vy0 = BodyVec(car.body, cp::kBodyVelocity).y;
  const StepForms forms{.step = [&](double dt) { PhysicsStep(car, dt); },
                        .record =
                            [&](Recorder& r) {
                              r.Add("y", BodyVec(car.body, cp::kBodyCenterOfMass).y);
                              r.Add("vy", BodyVec(car.body, cp::kBodyVelocity).y);
                              r.Add("on_ground", double(car.h->wheels_on_ground));
                            },
                        .spans = 6};
  const Recorder old = RunOld(car, forms);
  const Recorder four = RunDelta(car, forms, EvenSplit(4));
  const double a = (old.values()[1].value - vy0) / (6.0 * T);
  CHECK_NEAR(four.values()[0].value - old.values()[0].value, -6.0 * a * T * T * 3.0 / 8.0, 1e-4,
             "the drop's difference at 4 x 1/240: 6 a T^2 3/8 (semi-implicit Euler)");
  CHECK_EQ(uint32_t(old.values()[2].value), 0u, "airborne all the way");
  NoteWorst(c);
}

TEST(step_body_physics_step_upside_down_unflip) {
  // Upside down at rest: Unflip at the end of the first step. Its result
  // is NaN (step_body_unflip: the original's row 0), and from then on the
  // body is NaN in both forms, UpdateSteering refusing on the NaN (its
  // original a no-op stand-in here). The comparison sees NaN against NaN.
  // (Were Unflip's result finite, the old form would unflip after its one
  // step and delta time's after its first short step, the rest of the span
  // run upright: an event's timing quantized to the step.)
  Car car = MakeCar();
  Settle(car, 0.5);
  Flip(car, 1.0f);
  const auto step = [&](double dt) {
    const float substep_dt = car.h->substep_dt;
    car.h->substep_dt = float(dt / double(car.h->substep_count));
    cp::VehiclePhysicsStep(car.h, dt, Frame() - 112, [&](uint32_t address) {
      if (address != 0x820B18B8u) {
        Reached("a refusal's original other than UpdateSteering's");
      }
    });
    car.h->substep_dt = substep_dt;
  };
  // Only the orientation: after the NaN, the old form runs no further
  // step while delta time's runs the rest of the span on a NaN body (its
  // position NaN, its upright byte set again), so the rest isn't compared.
  const auto record = [&](Recorder& r) {
    RecordVec(r, "body.orientation", BodyVec(car.body, cp::kBodyOrientation), true);
  };
  CompareForms(car, {.step = step, .record = record}, kWholeStep);
  step(FixedDt());
  CHECK(std::isnan(BodyVec(car.body, cp::kBodyOrientation).w), "unflipped to NaN (the original's quirk)");
}

// Tan's error path (UpdateSteering refuses where tan would fail: a NaN
// steering input here; never seen in play): the lifted original runs (a
// stand-in here: the original's halving toward a clamped steering of 0.2),
// and delta time's step redoes the halving from the value before as
// pow(0.5, the share). Over a span the shares compose to 0.5: the old
// form's halving, up to float rounding of the field (one a step).
TEST(step_body_physics_step_tan_error_path) {
  Car car = MakeCar();
  Settle(car, 1.0);
  car.h->steering_smoothed = 0.6f;
  car.h->steering_input = kNaNf;
  uint32_t originals = 0;
  const auto step = [&](double dt) {
    const float substep_dt = car.h->substep_dt;
    car.h->substep_dt = float(dt / double(car.h->substep_count));
    cp::VehiclePhysicsStep(car.h, dt, Frame() - 112, [&](uint32_t address) {
      if (address != 0x820B18B8u) {
        Reached("a refusal's original other than UpdateSteering's");
      }
      originals++;
      car.h->steering_smoothed = float((double(car.h->steering_smoothed) + 0.2) * 0.5);
    });
    car.h->substep_dt = substep_dt;
  };
  const Comparison c = CompareForms(
      car, {.step = step, .record = [&](Recorder& r) { RecordWholeStep(r, car); }}, kWholeStep);
  NoteWorst(c);
  CHECK(originals > 0, "the original ran (the native refused)");
  // The old form: the original's halving, kept as it is.
  const Recorder old = RunOld(car, {.step = step, .record = [&](Recorder& r) {
                                      r.Add("s", car.h->steering_smoothed);
                                    }});
  CHECK_NEAR(old.values()[0].value, (0.6 + 0.2) * 0.5, 1e-7, "old: the original's halving alone");
  const Recorder two = RunDelta(car, {.step = step, .record = [&](Recorder& r) {
                                        r.Add("s", car.h->steering_smoothed);
                                      }},
                                EvenSplit(2));
  CHECK_NEAR(two.values()[0].value, 0.4, 1e-6, "delta: the redo's two sqrt(0.5) halvings");
  // Several spans.
  CompareForms(car,
               {.step = step,
                .record = [&](Recorder& r) { r.Add("steering_smoothed", car.h->steering_smoothed); },
                .spans = 5},
               {{"steering_smoothed", 2e-6, "as above, five spans of rounding"}});
}

// FOUND STEP DEPENDENCE (the undriven front wheels at ~4 m/s): the
// old form's 1/600 s substeps leave the front wheels' tire-wheel loop in a
// two-substep limit cycle (the spin swinging ~1.2 rad/s and the
// longitudinal force ~+-4,000 N between substeps, on a ~3,000 N load), so
// the spin and force read at the step's end are one phase of it (12.20
// rad/s, +3,969 N); delta time's 1/1200 s and shorter substeps are stable
// and read the free-rolling spin (13.38 rad/s, -45 N). The front wheels'
// step mean force (+284, the force integral the body gets) agrees (-61
// against -59 N) and the body's motion is within the bounds; the driven
// rear wheel 3's mean differs by ~7% (572 against 614 N at 2 x 1/120, 618
// at 7 ms + 9.67 ms: its own slip loop at the substep's length). What
// reads the spin or the last substep's force (the drawn wheel's turn, the
// slip's sounds and marks) sees the difference. The old form with 20
// substeps of 1/1200 behaves as delta time's (checked below), so it's the
// substep length, not the conversions: the original's own numerics at
// 1/600 s, which delta time's shorter substeps don't reproduce (first kept
// as a step dependence; a test mistake: the case's bounds didn't allow the
// cycle). LimitCycle() allows one phase of it on the front spins (a ~1.2
// rad/s swing, plus the old form's lag behind rolling) and the rear's slip
// loop on its mean force (10%). Since delta time's substeps are about the
// original's 1/600 s (vehicle::DeltaSubsteps), VehicleSimStep's steps have
// the cycle too (step_body_physics_step_sim_step_low_speed), at a phase of
// their own.
Car LowSpeedTurn() {
  Car car = MakeCar();
  Settle(car, 1.0);
  SetGear(car, 2);
  SetInput(car, {.steering = 0.2f, .throttle = 0.8f});
  Settle(car, 1.0);
  return car;
}

std::vector<Tolerance> WithIntegrals() {
  std::vector<Tolerance> t = kWholeStep;
  t.push_back({"wheel.integral", 10.0, "the step's mean longitudinal force: the body's (Euler)", 0.05});
  return t;
}

// WithIntegrals() and the front wheels' limit cycle at the old form's
// 1/600 s substeps (taken before the general bounds: the first of equal
// prefixes wins).
std::vector<Tolerance> LimitCycle() {
  std::vector<Tolerance> t = {
      {"wheel.spin.0", 1.4, "the old 1/600 s substeps' two-substep limit cycle: one phase of "
                            "a ~1.2 rad/s swing, read at the step's end"},
      {"wheel.spin.1", 1.4, "as wheel.spin.0"},
      {"wheel.integral.3", 10.0, "the driven rear wheel's own slip loop at the substep's length",
       0.1}};
  const std::vector<Tolerance> rest = WithIntegrals();
  t.insert(t.end(), rest.begin(), rest.end());
  return t;
}

// LimitCycle() for delta time's steps with VehicleSimStep's substeps (see
// step_body_physics_step_sim_step_low_speed).
std::vector<Tolerance> SimStepLimitCycle() {
  std::vector<Tolerance> t = {
      {"wheel.integral.0", 900.0, "an unpaired phase of the front's limit cycle: +-4,000 N / 5"},
      {"wheel.integral.1", 900.0, "as wheel.integral.0"},
      {"wheel.integral.3", 10.0, "the driven rear wheel's own slip loop over 5 substeps a step "
                                 "against 10", 0.15}};
  const std::vector<Tolerance> rest = LimitCycle();
  t.insert(t.end(), rest.begin(), rest.end());
  return t;
}


void RecordWithIntegrals(Recorder& r, Car& car) {
  RecordWholeStep(r, car);
  RecordWheels(r, car, "wheel.integral", &schema::VehicleWheelData::force_integral);
}

TEST(step_body_physics_step_front_wheel_limit_cycle) {
  Car car = LowSpeedTurn();
  const Comparison c = CompareForms(car,
                                    {.step = [&](double dt) { PhysicsStep(car, dt); },
                                     .record = [&](Recorder& r) { RecordWithIntegrals(r, car); }},
                                    SimStepLimitCycle());
  NoteWorst(c);
  // The substep length, not the conversions: with substeps of 1/1200 s the
  // cycle is gone in both forms, and the old form (no scope, 20 substeps)
  // reads what 2 x 1/120 (10 substeps a step, set by hand) reads.
  const auto record_spin = [&](Recorder& r) {
    r.Add("spin", car.wheel(0)->spin);
    r.Add("force", car.wheel(0)->longitudinal_force);
  };
  const Recorder old = RunOld(car, {.step = [&](double dt) { PhysicsStep(car, dt); },
                                    .record = record_spin});
  const StepForms fine{.step =
                           [&](double dt) {
                             car.h->substep_count = uint32_t(std::lround(dt * 1200.0));
                             PhysicsStep(car, dt);
                             car.h->substep_count = 10;
                           },
                       .record = record_spin,
                       .set_step_fields = false};
  const Recorder twenty = RunOld(car, fine);
  const Recorder half = RunDelta(car, fine, EvenSplit(2));
  Note(std::format("front spin: old {:.4f} (force {:.0f}); at 1/1200 s substeps: 2x1/120 {:.4f} "
                   "({:.0f}), old {:.4f} ({:.0f})",
                   old.values()[0].value, old.values()[1].value, half.values()[0].value,
                   half.values()[1].value, twenty.values()[0].value, twenty.values()[1].value));
  CHECK_NEAR(twenty.values()[0].value, half.values()[0].value, 0.1,
             "at 1/1200 s substeps the old form reads delta time's spin");
}

// The flag off's whole tick step (FixedStep: ApplyInput included) against
// delta time's VehicleSimStep, in the same low-speed turn. VehicleSimStep's
// substeps are about the original's 1/600 s (vehicle::DeltaSubsteps: 5 a
// 1/120 step), so delta time's steps have the front wheels' two-substep
// limit cycle too: with an odd count a step, a step's mean force (+284)
// takes one unpaired phase of the cycle's +-4,000 N, +-800 N over 5
// substeps (the old form's 10 pair up), the next step the other phase. The
// body's motion is within the bounds; the rear's slip loop on its mean
// force within 15%.
TEST(step_body_physics_step_sim_step_low_speed) {
  Car car = LowSpeedTurn();
  const Comparison c = CompareForms(
      car,
      {.step =
           [&](double dt) {
             if (cp::DeltaStep()) {
               DeltaSimStep(car, dt);
             } else {
               FixedStep(car);
             }
           },
       .record = [&](Recorder& r) { RecordWithIntegrals(r, car); },
       .set_step_fields = false},
      SimStepLimitCycle());
  NoteWorst(c);
}

// The same whole steps at 20 m/s (the front wheels' loop stable at 1/600
// s there): within the bounds.
TEST(step_body_physics_step_sim_step_fast) {
  Car car = MakeCar();
  Settle(car, 1.0);
  SetForwardSpeed(car, 20.0f);
  MatchWheelSpins(car);
  SetGear(car, 4);
  SetRpm(car, 5000.0f);
  SetInput(car, {.steering = 0.1f, .throttle = 0.6f});
  Settle(car, 0.5);
  const Comparison c = CompareForms(
      car,
      {.step =
           [&](double dt) {
             if (cp::DeltaStep()) {
               DeltaSimStep(car, dt);
             } else {
               FixedStep(car);
             }
           },
       .record = [&](Recorder& r) { RecordWithIntegrals(r, car); },
       .set_step_fields = false},
      WithIntegrals());
  NoteWorst(c);
}

}  // namespace
}  // namespace unit_tests
