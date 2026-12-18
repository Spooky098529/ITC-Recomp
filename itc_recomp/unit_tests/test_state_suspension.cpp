// The vehicle's suspension and body sync (vehicle_state.cpp's SyncFromBody,
// SuspensionSpring, UpdateWheelSuspension, UpdateSuspension): each case
// compares the old form (one 1/60 s step) with delta time's (the same game
// time cut into shorter steps, each with its own dt and substep_dt).
//
// None of these has a DeltaStep() branch: the spring's substep loop takes
// substep_dt, its leaving test and its returned force take dt. In the step
// the body moves under the returned forces and the ground is probed again
// each step; the cases model both with a body corner that moves vertically
// (see "The body model" below).

#include "unit_tests/fixtures_state.h"

#include <cmath>
#include <functional>

namespace unit_tests {
namespace {

using namespace state;

// --- SyncFromBody: the body's matrix, speed and spin copied, the mounts and
// wheel positions through the matrix, +3312, the axles' midpoints and
// tracks. No dt and nothing it reads is its own output: any number of calls
// give the same bits. ---

TEST(state_sync_from_body_any_cut) {
  Car car = MakeCar();
  Settle(car, 0.5);
  Place(car, 12.0f, 0.4f, -3.0f, 0.7f);
  SetVelocity(car, 8.0f, 0.3f, -2.0f);
  SetAngularVelocity(car, 0.1f, 0.4f, -0.2f);
  car.wheel(0)->travel = 0.03f;
  car.wheel(3)->travel = -0.02f;
  double half = 0.0;
  CompareForms(car,
               {.step = [&](double) { half = cp::VehicleSyncFromBody(car.h, Frame() - 368); },
                .record =
                    [&](Recorder& r) {
                      r.Add("half", half);
                      r.Add("speed", car.h->speed);
                      r.Add("angular_velocity_y", car.h->angular_velocity_y);
                      for (uint32_t i = 0; i < 12; i++) {
                        r.Add(std::format("body_row{}", i), cp::HAt(car.h->body_row0_x, 4 * i));
                      }
                      for (uint32_t i = 0; i < 16; i++) {
                        r.Add(std::format("matrix_3312_{}", i), cp::HAt(car.h->matrix_3312_m00, 4 * i));
                      }
                      for (uint32_t w = 0; w < 4; w++) {
                        const schema::VehicleWheelData* hw = car.wheel(w);
                        r.Add(std::format("w{}_position_y", w), hw->position_y);
                        r.Add(std::format("w{}_position_x", w), hw->position_x);
                        r.Add(std::format("w{}_mount_z", w), hw->mount_point_z);
                        r.Add(std::format("w{}_lateral_offset", w), hw->lateral_offset);
                      }
                      r.Add("front_track", car.front_axle()->track);
                      r.Add("rear_track", car.rear_axle()->track);
                      r.Add("front_mid_x", car.front_axle()->mounts_midpoint_x);
                      r.Add("rear_mid_z", car.rear_axle()->mounts_midpoint_z);
                    }},
               {{"", 0.0, "a copy of the body's state: no dt, idempotent, the same bits"}});
  CHECK_NEAR(half, 0.5, 0.0, "returns the float at 0x82001BE4");
  CHECK(std::fabs(car.wheel(0)->position_y - car.wheel(0)->mount_point_y) > 0.0f,
        "the travel offsets the wheel's position from its mount");
}

// --- The body model the cases below share. In the step, the body is
// integrated under the suspension's forces (ApplyForces, Integrate) and
// the ground probed again from the moved body (ProbeGround). Here a body
// corner of the spring's own mass (+96 + 0) moves only vertically: the
// spring's returned force F = -m (s_end - s_start) / dt changes its speed
// by F / m x dt, so its speed after the step is the spring's s_end (the
// spring's speed is the corner's, negated: UpdateWheelSuspension passes
// -vertical); semi-implicit, it then moves by that speed x dt, and the
// contact travel T (where the wheel touches the ground) moves with it: T +=
// s_end x dt. (The preload +128 and gravity add a constant acceleration,
// the same in both forms; left out.) Each step's `change` is T - the travel
// the step starts from, as ProbeGround would measure it.
//
// The outputs: the travel, the speed, the contact T and the impulse (the
// sum of F x dt: what the body integrates; a step's F alone is the mean
// over that step, which isn't comparable across cuts).

// --- SuspensionSpring, called directly. ---

struct SpringSetup {
  uint32_t w = 0;
  double contact_offset = 0.0;   // T - the travel at the start
  float speed = 0.0f;            // the corner's speed (the spring's) at the start
  float travel = NAN;            // the travel at the start (NaN: the settled one)
  float partner_previous = NAN;  // the partner's +12 (NaN: as settled)
  float droop = NAN;             // the car data axle's +124 (NaN: as set up)
  uint32_t substeps = 10;
};

double Value(const Recorder& r, const std::string& name) {
  for (const auto& v : r.values()) {
    if (v.name == name) {
      return v.value;
    }
  }
  Fail("no recorded value " + name, __FILE__, __LINE__);
  return 0.0;
}

// The tolerances of a case on the ground, from the old form's run: `dv` the
// span's change of the corner's speed, `v_end` its speed after it, `m` the
// corner's mass, `omega_t` the spring's sqrt(k / m) x 1/60. The spring
// itself is integrated in substeps of the step / 10 in both forms; what
// differs is the outer step: the old form probes the contact once, moving it
// by the speed at the step's end x 1/60, the delta form at each of its
// steps. That's semi-implicit Euler over the corner's oscillation, first
// order in the step: the position off by at most |dv| x 1/60 / 2 (the end
// speed against the mean), plus the travel's last internal drift (|v_end| x
// 1/60 / 2); the speed by about omega_t / 2 of its change; the impulse is m
// x the speed's change, so m x that.
std::vector<Tolerance> OnGround(double dv, double v_end, double m, double omega_t) {
  constexpr double T = 1.0 / 60.0;
  const double position = std::fabs(dv) * T / 2.0 + std::fabs(v_end) * T / 2.0 + 2e-5;
  const double speed = std::fabs(dv) * omega_t / 2.0 + 1e-4;
  return {{"travel", position, "semi-implicit Euler: |dv| T / 2 + the last drift |v| T / 2"},
          {"contact", position, "moved by each step's end speed: |dv| T / 2 apart at most"},
          {"speed", speed, "the outer step's first-order error: omega T / 2 of the change"},
          {"impulse", m * speed + 1e-3, "m x the speed's error"}};
}

// sqrt(k / m) x 1/60 for wheel w (x `stiffer` past the travel limit).
double OmegaT(const Car& car, uint32_t w, double stiffer = 1.0) {
  return std::sqrt(stiffer * Suspension(car, w, 12) / Suspension(car, w, 0)) / 60.0;
}

struct SpringRun {
  Recorder old;
  Comparison comparison;
};

// `tolerances` from the old form's outputs (travel, speed, contact,
// impulse) and the car.
SpringRun SpringCase(const SpringSetup& s,
                     const std::function<std::vector<Tolerance>(const Recorder&, const Car&)>&
                         tolerances) {
  Car car = MakeCar();
  Settle(car, 1.0);
  schema::VehicleWheelData* hw = car.wheel(s.w);
  if (!std::isnan(s.travel)) {
    hw->travel = s.travel;
  }
  if (!std::isnan(s.partner_previous)) {
    car.wheel(s.w ^ 1)->travel_previous = s.partner_previous;
  }
  if (!std::isnan(s.droop)) {
    AxleData(car, s.w)->suspension_7 = s.droop;
  }
  car.h->substep_count = s.substeps;
  const double contact0 = double(hw->travel) + s.contact_offset;
  double contact = contact0;
  float speed = s.speed;
  double impulse = 0.0;
  const StepForms forms = {
      .step =
          [&](double dt) {
            hw->travel_previous = hw->travel;  // as UpdateSuspension sets it
            const double force =
                cp::VehicleSuspensionSpring(car.h, s.w, contact - double(hw->travel), speed);
            impulse += force * dt;
            contact += double(speed) * dt;
          },
      .record =
          [&](Recorder& r) {
            r.Add("travel", hw->travel);
            r.Add("speed", speed);
            r.Add("contact", contact);
            r.Add("impulse", impulse);
            speed = s.speed;
            contact = contact0;
            impulse = 0.0;
          }};
  SpringRun run;
  run.old = RunOld(car, forms);
  Note(std::format("old: travel {:.6g}, speed {:.6g}, contact {:.6g}, impulse {:.6g}; start "
                   "travel {:.6g}, contact {:.6g}",
                   Value(run.old, "travel"), Value(run.old, "speed"), Value(run.old, "contact"),
                   Value(run.old, "impulse"), hw->travel, contact0));
  run.comparison = CompareForms(car, forms, tolerances(run.old, car));
  for (const auto& v : run.comparison.worst) {
    Note(std::format("worst |old - delta| of {}: {:.6g}", v.name, v.value));
  }
  return run;
}

// OnGround's tolerances for a spring case starting at `v0`.
auto SpringOnGround(uint32_t w, float v0, double stiffer = 1.0) {
  return [=](const Recorder& old, const Car& car) {
    const double v_end = Value(old, "speed");
    return OnGround(v_end - v0, v_end, Suspension(car, w, 0), OmegaT(car, w, stiffer));
  };
}

TEST(state_suspension_spring_compressed) {
  // The ground 2 cm above the travel (change > 0: the bump damping +16 x
  // change: a snap impulse taken whole in the first step of either form).
  const SpringRun r = SpringCase({.w = 0, .contact_offset = 0.02}, SpringOnGround(0, 0.0f));
  CHECK(Value(r.old, "impulse") > 0.0, "pushed up");
}
TEST(state_suspension_spring_rebound_odd_wheel) {
  // The ground 3 mm below the travel, less than any split's step lets the
  // wheel drop (leaving(1/240) ~3.7 mm), so it stays on the ground in every
  // form (change <= 0: the rebound +20 x change); wheel 1 (its partner wheel
  // 0), the partner's previous travel apart (the anti-roll term).
  SpringCase({.w = 1, .contact_offset = -0.003, .partner_previous = 0.02f},
             SpringOnGround(1, 0.0f));
}
TEST(state_suspension_spring_drop_at_once) {
  // The ground 1 cm below the
  // travel at once (a curb's edge): the old form's 1/60 s step lets the
  // wheel drop up to leaving(1/60) ~15 mm, so it stays on the ground and the
  // whole 1 cm gap is closed by the snap, whose rebound impulse is +20 x
  // the gap. A shorter step lets it drop less (leaving is linear in dt:
  // ~7.4 mm at 1/120, ~3.7 at 1/240), so the first step "leaves the ground"
  // and drops freely, and only the rest of the gap is snapped: a smaller
  // rebound impulse, the corner slower. The snap's impulse is a per-step
  // amount (+20 x the gap left after the step's allowed drop), not a rate,
  // so a gap that appears within one step is handled differently by each
  // step length. Not a step dependence to fix (first kept as one; a test
  // mistake): the gap here opens at once, a jump no ground the probe reads
  // as it moves gives; for ground that moves at a speed (a slope, a curb's
  // ramp) the gap a step opens is that speed x dt, and the leaving test
  // compares it with the drop the rebound allows in dt: dt cancels, so the
  // same ground leaves (or doesn't) at any step. The jump's extra tolerances
  // (taken before the on-ground ones): up to the whole snap, the rebound
  // +20 x 1 cm, on the impulse, and the corner's speed by that / its mass.
  SpringCase({.w = 1, .contact_offset = -0.01, .partner_previous = 0.05f},
             [](const Recorder& old, const Car& car) {
               const double snap = Suspension(car, 1, 20) * 0.01;
               std::vector<Tolerance> t = {
                   {"impulse", snap,
                    "a 1 cm jump snapped whole (old) or partly dropped freely: up to the "
                    "rebound x 1 cm"},
                   {"speed", snap / Suspension(car, 1, 0),
                    "the snap's impulse over the corner's mass"}};
               const std::vector<Tolerance> ground = SpringOnGround(1, 0.0f)(old, car);
               t.insert(t.end(), ground.begin(), ground.end());
               return t;
             });
}
TEST(state_suspension_spring_moving_down_and_up) {
  // The spring's speed positive (the bump damping +16 x speed) and negative
  // (the rebound's +20 x speed) through the substeps.
  SpringCase({.w = 2, .contact_offset = 0.0, .speed = 0.8f}, SpringOnGround(2, 0.8f));
  SpringCase({.w = 3, .contact_offset = 0.0, .speed = -0.8f}, SpringOnGround(3, -0.8f));
}
TEST(state_suspension_spring_past_travel_limit) {
  // The travel past 0.8 of the travel limit (+120): the spring 21 times
  // stiffer beyond it (omega T ~0.9: the outer step's error larger).
  Car probe = MakeCar();
  const double limit = Suspension(probe, 0, 24) * 0.8;
  SpringCase({.w = 0, .contact_offset = 0.0, .travel = float(limit + 0.01)},
             SpringOnGround(0, 0.0f, 21.0));
}
TEST(state_suspension_spring_leaves_ground) {
  // The ground far below (change < -leaving, leaving > 0): the travel drops
  // by leaving = (rest x spring - anti-roll) / rebound x dt, rest = m g / k
  // + the travel, and the force is -(+128) (the preload taken back: no net
  // force, the speed kept). The drop is a first-order lag of the travel
  // toward -m g / k at the rate k / rebound, stepped by explicit Euler: the
  // old form's single step and the shorter ones differ by about the drop x
  // (k / rebound) x 1/60 / 2.
  Car probe = MakeCar();
  const double rate = Suspension(probe, 0, 12) / Suspension(probe, 0, 20);
  const double drop_bound = 0.04;  // more than the span's drop (checked below)
  Note(std::format("k / rebound {} a second", rate));
  const SpringRun r = SpringCase({.w = 0, .contact_offset = -0.5}, [&](const Recorder&, const Car&) {
    return std::vector<Tolerance>{
        {"travel", drop_bound * rate / 60.0 / 2.0 + 1e-6,
         "explicit Euler of the drop's first-order lag: drop x (k / rebound) x 1/60 / 2"},
        {"speed", 0.0, "untouched when the wheel leaves the ground"},
        {"contact", 0.0, "the speed is 0: the contact doesn't move"},
        {"impulse", 0.0,
         "-(+128) x the span: the old form's 1/60 is a float (0.0166666675), the splits sum to "
         "1/60 in doubles",
         1e-7}};
  });
  Car settled = MakeCar();
  Settle(settled, 1.0);
  CHECK(double(settled.wheel(0)->travel) - Value(r.old, "travel") < drop_bound,
        "the drop under its bound");
  CHECK_NEAR(Value(r.old, "impulse"), -double(Suspension(probe, 0, 32)) * FixedDt(), 1e-6,
             "-(+128) x 1/60");
}
TEST(state_suspension_spring_below_static_deflection) {
  // The travel below -m g / k (as the droop floor can leave it) with the
  // ground far below (a wheel in the air): rest = m g / k + the travel < 0,
  // so leaving <= 0 and the wheel never "leaves the ground": the whole ~1 m
  // gap is snapped with a rebound impulse of +20 x the gap, which throws the
  // corner down at ~9 m/s. In the delta form the next step snaps only what
  // the corner's speed hasn't closed since (the contact moves with it), so
  // the forms differ by the outer step's first-order error, as on the
  // ground (~1% here).
  Car probe = MakeCar();
  const double static_deflection = Suspension(probe, 0, 0) * 9.8 / Suspension(probe, 0, 12);
  const SpringRun r = SpringCase({.w = 0,
                                  .contact_offset = -1.0,
                                  .travel = float(-static_deflection - 0.004),
                                  .droop = float(-static_deflection - 0.01)},
                                 SpringOnGround(0, 0.0f));
  CHECK(Value(r.old, "speed") > 5.0, "thrown down by the snap");
}
TEST(state_suspension_spring_no_substeps) {
  // substep_count 0: the loop skipped, the travel the contact, no force.
  const SpringRun r = SpringCase({.w = 0, .contact_offset = 0.01, .substeps = 0},
                                 [](const Recorder&, const Car&) {
                                   return std::vector<Tolerance>{
                                       {"", 0.0,
                                        "no substeps: the travel jumps to the contact, the speed "
                                        "kept, no force"}};
                                 });
  CHECK_NEAR(Value(r.old, "impulse"), 0.0, 0.0, "no force");
}

// --- UpdateWheelSuspension: the spring from the ground distance and the
// mount's velocity, the travel floored at the droop (+124: no force, off
// the ground), the force (+128 + the spring's) floored at 0.0 (off the
// ground), else on the ground. The body model above: the body's vertical
// velocity set after each step to the wheel's +4 (the spring's speed after
// the step, negated back: the corner's), the contact moved by it. ---

struct WheelSuspensionSetup {
  uint32_t w = 0;
  double contact_offset = 0.0;
  float vertical = 0.0f;  // the body's vertical velocity at the start
  float travel = NAN;     // the travel at the start (NaN: the settled one)
  float droop = NAN;      // the car data axle's +124 (NaN: as set up)
  float preload = NAN;    // the car data axle's +128 (NaN: as set up)
};

void WheelSuspensionCase(
    const WheelSuspensionSetup& s,
    const std::function<std::vector<Tolerance>(const Recorder&, const Car&)>& tolerances,
    int expect_on_ground) {
  Car car = MakeCar();
  Settle(car, 1.0);
  SetVelocity(car, 0.0f, s.vertical, 0.0f);
  SetAngularVelocity(car, 0.0f, 0.0f, 0.0f);
  if (!std::isnan(s.preload)) {
    AxleData(car, s.w)->unknown_128 = s.preload;
  }
  if (!std::isnan(s.droop)) {
    AxleData(car, s.w)->suspension_7 = s.droop;
  }
  schema::VehicleWheelData* hw = car.wheel(s.w);
  if (!std::isnan(s.travel)) {
    hw->travel = s.travel;
  }
  const double contact0 = double(hw->travel) + s.contact_offset;
  double contact = contact0, impulse = 0.0, force_impulse = 0.0;
  const StepForms forms = {
      .step =
          [&](double dt) {
            hw->travel_previous = hw->travel;
            hw->ground_distance = float(double(hw->travel) - contact);
            car.h->wheels_on_ground = 0;
            const double result = cp::VehicleUpdateWheelSuspension(car.h, s.w, Frame() - 176);
            impulse += result * dt;
            force_impulse += double(hw->suspension_force) * dt;
            SetVelocity(car, 0.0f, hw->travel_speed, 0.0f);
            contact -= double(hw->travel_speed) * dt;
          },
      .record =
          [&](Recorder& r) {
            AddWheelSuspension(r, car, s.w, "");
            r.Add("wheels_on_ground", car.h->wheels_on_ground);
            r.Add("contact", contact);
            r.Add("impulse", impulse);
            r.Add("force_impulse", force_impulse);
            contact = contact0;
            impulse = force_impulse = 0.0;
          }};
  const Recorder old = RunOld(car, forms);
  for (const auto& v : old.values()) {
    Note(std::format("old {}: {:.6g}", v.name, v.value));
  }
  const Comparison c = CompareForms(car, forms, tolerances(old, car));
  for (const auto& v : c.worst) {
    Note(std::format("worst |old - delta| of {}: {:.6g}", v.name, v.value));
  }
  CHECK_NEAR(Value(old, "on_ground"), expect_on_ground, 0.0, "on the ground or not");
}

TEST(state_wheel_suspension_on_ground) {
  // The body sinking at 0.3 m/s onto ground 1 cm up: a force, on the
  // ground.
  WheelSuspensionCase(
      {.w = 0, .contact_offset = 0.01, .vertical = -0.3f},
      [](const Recorder& old, const Car& car) {
        // The corner's speed is the travel speed (the spring's, negated).
        const double v_end = -Value(old, "travel_speed");
        std::vector<Tolerance> t = OnGround(v_end - 0.3, v_end, Suspension(car, 0, 0), OmegaT(car, 0));
        const Tolerance& speed = t[2];
        const Tolerance& impulse = t[3];
        t.push_back({"travel_speed", speed.abs, speed.why});
        t.push_back({"force_impulse", impulse.abs, "the impulse with the preload's (the same) added"});
        t.push_back({"suspension_force", 0.0,
                     "the last step's mean force: not comparable across cuts (the impulses are)",
                     1e9});
        t.push_back({"on_ground", 0.0, "on the ground in both"});
        t.push_back({"wheels_on_ground", 0.0, "counted once a step, the count cleared each step"});
        return t;
      },
      1);
}
TEST(state_wheel_suspension_below_droop) {
  // The ground far below and the travel just above a droop (+124) above -m
  // g / k (so rest > 0 and the wheel leaves the ground): its drop takes it
  // below the droop, floored there: no force, off the ground, in both forms.
  Car probe = MakeCar();
  const double static_deflection = Suspension(probe, 1, 0) * 9.8 / Suspension(probe, 1, 12);
  const float droop = float(-static_deflection / 2.0);
  WheelSuspensionCase({.w = 1, .contact_offset = -1.0, .travel = droop + 0.001f, .droop = droop},
                      [](const Recorder&, const Car&) {
                        return std::vector<Tolerance>{
                            {"travel", 0.0, "floored at the droop in both"},
                            {"travel_speed", 0.0, "the body's (the spring skipped when it leaves)"},
                            {"suspension_force", 0.0, "0.0 off the ground"},
                            {"impulse", 0.0, "-(+128) x the span: 1/60 as a float or in doubles",
                             1e-7},
                            {"force_impulse", 0.0, "0.0 off the ground"},
                            {"contact", 0.0, "the speed is 0: the contact doesn't move"},
                            {"on_ground", 0.0, "off the ground in both"},
                            {"wheels_on_ground", 0.0, "none"}};
                      },
                      0);
}
TEST(state_wheel_suspension_force_not_positive) {
  // A strongly negative preload (+128): the force floored at 0.0, off the
  // ground, the travel above the droop.
  WheelSuspensionCase(
      {.w = 2, .contact_offset = 0.0, .preload = -1e6f},
      [](const Recorder& old, const Car& car) {
        const double v_end = -Value(old, "travel_speed");
        std::vector<Tolerance> t = OnGround(v_end, v_end, Suspension(car, 2, 0), OmegaT(car, 2));
        t.push_back({"travel_speed", t[2].abs, t[2].why});
        t.push_back({"suspension_force", 0.0, "floored at 0.0 in both"});
        t.push_back({"force_impulse", 0.0, "floored at 0.0 in both"});
        t.push_back({"on_ground", 0.0, "off the ground in both"});
        t.push_back({"wheels_on_ground", 0.0, "none"});
        return t;
      },
      0);
}

// --- UpdateSuspension: +348 cleared, each wheel's +12 = +0, the wheels
// ordered by load (+2176, a bubble sort from the back), each wheel's
// suspension in that order, each force along the ground's up added to its
// accumulator (+2544; ApplyForces empties them every step, so the case
// clears them before each step and sums force x dt). The body model: one
// body over the four corners, its vertical velocity after the step the
// corners' speeds weighted by their masses (the same momentum), every
// contact moved by it. ---

void SuspensionCase(const float loads[4], const uint32_t expected_order[4]) {
  Car car = MakeCar();
  Settle(car, 1.0);
  SetVelocity(car, 0.0f, -0.2f, 0.0f);
  SetAngularVelocity(car, 0.0f, 0.0f, 0.0f);
  double contact0[4], contact[4], impulse[4] = {};
  for (uint32_t w = 0; w < 4; w++) {
    car.wheel(w)->load = loads[w];
    contact0[w] = contact[w] = double(car.wheel(w)->travel) + 0.004 * double(w);
  }
  double f1 = 0.0;
  const StepForms forms = {
      .step =
          [&](double dt) {
            for (uint32_t w = 0; w < 4; w++) {
              car.wheel(w)->ground_distance = float(double(car.wheel(w)->travel) - contact[w]);
              for (uint32_t i = 0; i < 4; i++) {
                cp::HAt(car.h->wheel_accumulators_0_x, 16 * w + 4 * i) = 0.0f;
              }
            }
            cp::VehicleUpdateSuspension(car.h, Frame() - 144, &f1);
            double momentum = 0.0, mass = 0.0;
            for (uint32_t w = 0; w < 4; w++) {
              impulse[w] += double(cp::HAt(car.h->wheel_accumulators_0_x, 16 * w + 4)) * dt;
              const double m = Suspension(car, w, 0);
              momentum += m * double(car.wheel(w)->travel_speed);
              mass += m;
            }
            const double vy = momentum / mass;
            SetVelocity(car, 0.0f, float(vy), 0.0f);
            for (uint32_t w = 0; w < 4; w++) {
              contact[w] -= vy * dt;
            }
          },
      .record =
          [&](Recorder& r) {
            r.Add("wheels_on_ground", car.h->wheels_on_ground);
            for (uint32_t w = 0; w < 4; w++) {
              r.Add(std::format("order{}", w), cp::HAt(car.h->wheels_by_load_0, 4 * w));
              r.Add(std::format("w{}_travel", w), car.wheel(w)->travel);
              r.Add(std::format("w{}_contact", w), contact[w]);
              r.Add(std::format("w{}_on_ground", w), car.wheel(w)->on_ground);
              r.Add(std::format("w{}_impulse", w), impulse[w]);
              contact[w] = contact0[w];
              impulse[w] = 0.0;
            }
          }};
  const double speed_scale = 0.5;
  const Comparison c = CompareForms(
      car, forms,
      {{"order", 0.0, "the loads aren't changed by the suspension: the same order"},
       {"wheels_on_ground", 0.0, "the same wheels on the ground"},
       {"w0_on_ground", 0.0, "the same"},
       {"w1_on_ground", 0.0, "the same"},
       {"w2_on_ground", 0.0, "the same"},
       {"w3_on_ground", 0.0, "the same"},
       {"w", 1e-3 + 0.02 * speed_scale / 60.0,
        "travel and contact: semi-implicit Euler's first-order error, as OnGround"},
       {"w0_impulse", 2.0 + 0.05 * 300.0 * speed_scale, "the outer step's error x the mass"},
       {"w1_impulse", 2.0 + 0.05 * 300.0 * speed_scale, "the outer step's error x the mass"},
       {"w2_impulse", 2.0 + 0.05 * 300.0 * speed_scale, "the outer step's error x the mass"},
       {"w3_impulse", 2.0 + 0.05 * 300.0 * speed_scale, "the outer step's error x the mass"}});
  for (const auto& v : c.worst) {
    if (v.value > 0.0) {
      Note(std::format("worst |old - delta| of {}: {:.6g}", v.name, v.value));
    }
  }
  const Recorder old = RunOld(car, forms);
  for (uint32_t i = 0; i < 4; i++) {
    CHECK_EQ(uint32_t(Value(old, std::format("order{}", i))), expected_order[i],
             "the order by load");
  }
  // f1: the last wheel's force (wheel 3's, the accumulation's last).
  cp::VehicleUpdateSuspension(car.h, Frame() - 144, &f1);
  CHECK_NEAR(f1, car.wheel(3)->suspension_force, 0.0, "f1: wheel 3's force");
}

TEST(state_update_suspension_sorted_loads) {
  // Loads already rising: no swaps.
  const float loads[4] = {1000.0f, 2000.0f, 3000.0f, 4000.0f};
  const uint32_t order[4] = {0, 1, 2, 3};
  SuspensionCase(loads, order);
}
TEST(state_update_suspension_reversed_loads) {
  // Loads falling: every pair swapped (the lightest first).
  const float loads[4] = {4000.0f, 3000.0f, 2000.0f, 1000.0f};
  const uint32_t order[4] = {3, 2, 1, 0};
  SuspensionCase(loads, order);
}

}  // namespace
}  // namespace unit_tests
