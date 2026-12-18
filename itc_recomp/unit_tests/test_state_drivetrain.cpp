// The vehicle's drivetrain (vehicle_state.cpp's UpdateDrivetrain and
// UpdateDrivenAxle, vehicle_step.cpp's UpdateFreeAxle, AxleReactionTorque and
// SetGearValues): each case compares the old form (one 1/60 s step: ten
// 1/600 s substeps) with delta time's (the same 1/60 s cut into shorter
// steps, each of ten substeps of its dt / 10).
//
// The drivetrain runs once a substep (PhysicsStep's substep loop) and takes
// substep_dt; its one DeltaStep() branch is +2224's smoothing (0.2 kept a
// 1/600 s substep: pow(0.2, the substep's share)). Here the tires' forces
// (+308, +332) and the engine's torque (+2240) are held as the case sets
// them (in the step the tire forces are worked out again each substep from
// the spins), so the spins and the engine integrate constant torques.

#include "unit_tests/fixtures_state.h"

#include <cmath>
#include <algorithm>
#include <functional>

namespace unit_tests {
namespace {

using namespace state;

// --- SetGearValues: from the gear (-1 reads gear 0's tables, 0 gear 1's),
// +2324 = +2328, +2320 = 0, +2312 = +2336 + +2328, the total ratio and the
// gear value. No state, no dt. ---

TEST(state_set_gear_values_reverse_neutral_and_gear) {
  for (int32_t gear : {-1, 0, 3}) {
    Car car = MakeCar();
    Settle(car, 0.2);
    car.h->gear = gear;
    CompareForms(car,
                 {.step = [&](double) { cp::VehicleSetGearValues(car.h); },
                  .record =
                      [&](Recorder& r) {
                        r.Add("total_ratio", car.h->total_ratio);
                        r.Add("gear_value", car.h->gear_value);
                        r.Add("unknown_2312", car.h->unknown_2312);
                        r.Add("unknown_2320", car.h->unknown_2320);
                        r.Add("unknown_2324", car.h->unknown_2324);
                      }},
                 {{"", 0.0, "a lookup: no state, no dt, the same bits"}});
    cp::VehicleSetGearValues(car.h);
    const int index = gear == -1 ? 0 : gear == 0 ? 1 : gear;
    const double expected = double(cp::HAt(car.cd->gear_ratios_copy_0, 4 * uint32_t(index))) *
                            double(car.cd->final_drive_copy);
    CHECK_NEAR(car.h->total_ratio, expected, 1e-5 * expected,
               std::format("gear {}: its table's ratio x the final drive", gear));
  }
}

// --- AxleReactionTorque: per wheel (sign(-spin) x |brake| - +308) x the
// radius into +352, summed. No state, no dt. ---

TEST(state_axle_reaction_torque_spin_signs) {
  Car car = MakeCar();
  Settle(car, 0.2);
  const float spins[4] = {0.0f, 12.0f, -7.0f, 3.0f};
  for (uint32_t w = 0; w < 4; w++) {
    car.wheel(w)->spin = spins[w];
    car.wheel(w)->brake_torque = 200.0f + 50.0f * float(w);
    car.wheel(w)->longitudinal_force = 900.0f - 400.0f * float(w);
  }
  double front = 0.0, rear = 0.0;
  CompareForms(car,
               {.step =
                    [&](double) {
                      front = cp::VehicleAxleReactionTorque(car.h, 0);
                      rear = cp::VehicleAxleReactionTorque(car.h, 2);
                    },
                .record =
                    [&](Recorder& r) {
                      r.Add("front", front);
                      r.Add("rear", rear);
                      for (uint32_t w = 0; w < 4; w++) {
                        r.Add(std::format("w{}_reaction_torque", w), car.wheel(w)->reaction_torque);
                      }
                    }},
               {{"", 0.0, "no state, no dt: the same bits"}});
  front = cp::VehicleAxleReactionTorque(car.h, 0);
  const double radius = AxleData(car, 0)->radius;
  CHECK_NEAR(car.wheel(0)->reaction_torque, -900.0 * radius, 1e-3, "spin 0: no brake term");
  CHECK_NEAR(car.wheel(1)->reaction_torque, (-250.0 - 500.0) * radius, 1e-3,
             "spin > 0: the brake against it");
}

// --- UpdateFreeAxle (the undriven axle, once a substep): each wheel's spin
// turned by -(+308 x radius) / (inertia / 2) x substep_dt, then the brake's
// |+300| x radius x substep_dt / (inertia / 2) toward 0.0, not past it; +252
// the momentum; with a brake, +212 its force. Linear in substep_dt while no
// wheel stops: the same spin after any cut. ---

// The spins are stored as floats every substep: 10, 20 or 40 roundings of
// up to half an ulp (~2e-6 at 37 rad/s) each.
constexpr const char* kSpinRounding =
    "linear in substep_dt; the float field rounded every substep (up to 40 half ulps)";

struct FreeAxleSetup {
  float spin[2];
  float brake[2];
  float force[2];  // +308
  uint32_t first = 0;
};

void FreeAxleCase(const FreeAxleSetup& s, const std::vector<Tolerance>& tolerances,
                  const std::function<void(const Car&)>& check = {}) {
  Car car = MakeCar();
  Settle(car, 0.2);
  for (uint32_t i = 0; i < 2; i++) {
    schema::VehicleWheelData* hw = car.wheel(s.first + i);
    hw->spin = s.spin[i];
    hw->brake_torque = s.brake[i];
    hw->longitudinal_force = s.force[i];
    hw->brake_share = 0.5f;
    hw->brake_force = -1.0f;
  }
  CompareForms(car,
               {.step = [&](double) { Substeps(car, [&] { cp::VehicleUpdateFreeAxle(car.h, s.first); }); },
                .record =
                    [&](Recorder& r) {
                      for (uint32_t i = 0; i < 2; i++) {
                        AddWheelSpin(r, car, s.first + i, std::format("w{}_", i));
                      }
                    }},
               tolerances);
  if (check) {
    Substeps(car, [&] { cp::VehicleUpdateFreeAxle(car.h, s.first); });
    check(car);
  }
}

TEST(state_free_axle_rolling_and_braked) {
  // Wheel 0 spinning forward with a brake that doesn't stop it in 1/60 s,
  // wheel 1 backward, also braked but not stopped.
  FreeAxleCase({.spin = {40.0f, -40.0f}, .brake = {300.0f, 300.0f}, .force = {200.0f, -200.0f}},
               {{"w0_spin", 0.0, kSpinRounding, 1e-5},
                {"w1_spin", 0.0, kSpinRounding, 1e-5},
                {"w0_spin_momentum", 0.0, kSpinRounding, 1e-5},
                {"w1_spin_momentum", 0.0, kSpinRounding, 1e-5},
                {"w0_brake_force", 0.0, "the brake's change of spin a second: a rate, constant",
                 1e-4},
                {"w1_brake_force", 0.0, "the brake's change of spin a second: a rate, constant",
                 1e-4}});
}
TEST(state_free_axle_stops) {
  // The brake stops both wheels within the span (from either side), and a
  // wheel already at 0.0 stays (the not-greater and not-less branches).
  // Both forms end at 0.0. The brake force of the substep that stops a wheel
  // is the spin it took away / the substep: the delta form's last substep is
  // shorter, so +212 is not comparable (a stopped wheel's +212 is the last
  // stopping substep's, then it's held: no brake change).
  FreeAxleCase({.spin = {0.3f, -0.3f}, .brake = {800.0f, 800.0f}, .force = {0.0f, 0.0f}},
               {{"w0_spin", 0.0, "stopped in both"},
                {"w1_spin", 0.0, "stopped in both"},
                {"w0_spin_momentum", 0.0, "stopped in both"},
                {"w1_spin_momentum", 0.0, "stopped in both"},
                {"w0_brake_force", 0.0, "0 once stopped (no change of spin) in both"},
                {"w1_brake_force", 0.0, "0 once stopped (no change of spin) in both"}},
               [](const Car& car) {
                 CHECK_NEAR(car.wheel(0)->spin, 0.0, 0.0, "stopped");
                 CHECK_NEAR(car.wheel(1)->spin, 0.0, 0.0, "stopped");
               });
  FreeAxleCase({.spin = {0.0f, 0.0f}, .brake = {100.0f, 0.0f}, .force = {0.0f, 0.0f}, .first = 2},
               {{"", 0.0, "at rest with no drive: 0.0 in both"}});
}
TEST(state_free_axle_no_brake) {
  // No brake (no +212 written): the tire's torque alone.
  FreeAxleCase({.spin = {10.0f, 12.0f}, .brake = {0.0f, 0.0f}, .force = {-300.0f, 100.0f},
                .first = 2},
               {{"w0_spin", 0.0, kSpinRounding, 1e-5},
                {"w1_spin", 0.0, kSpinRounding, 1e-5},
                {"w0_spin_momentum", 0.0, kSpinRounding, 1e-5},
                {"w1_spin_momentum", 0.0, kSpinRounding, 1e-5},
                {"w0_brake_force", 0.0, "not written without a brake"},
                {"w1_brake_force", 0.0, "not written without a brake"}});
}

// --- UpdateDrivenAxle (the driven axle, once a substep, from the
// drivetrain or here directly): the axle's drive split between its wheels
// by the differential (locked when their torques differ by less than the
// lock, else the lock's torque passed from the faster), a wheel whose spin
// would change sign (or a stopped, braked wheel held) locked at 0.0 and its
// excess given to the other, the spins integrated by substep_dt; +2192 the
// mean spin smoothed. ---

struct DrivenAxleSetup {
  double drive = 0.0;  // the axle's acceleration (the drivetrain's argument)
  float spin[2] = {20.0f, 20.0f};
  float brake[2] = {0.0f, 0.0f};    // +300
  float slip[2] = {0.0f, 0.0f};     // +332
  float reaction[2] = {0.0f, 0.0f}; // +352
  float throttle = 0.5f;
  float mean = 20.0f;               // +2192
  float bias_on = NAN, bias_off = NAN, preload = NAN;  // the car data axle's +260, +264, +268
};

double Old(const Recorder& r, const std::string& name) {
  for (const auto& v : r.values()) {
    if (v.name == name) return v.value;
  }
  Fail("no recorded value " + name, __FILE__, __LINE__);
  return 0.0;
}

Recorder DrivenAxleCase(const DrivenAxleSetup& s, const std::vector<Tolerance>& tolerances) {
  Car car = MakeCar();
  Settle(car, 0.2);
  const uint32_t first = 2;  // the default car is rear-drive
  for (uint32_t i = 0; i < 2; i++) {
    schema::VehicleWheelData* hw = car.wheel(first + i);
    hw->spin = s.spin[i];
    hw->brake_torque = s.brake[i];
    hw->longitudinal_force_2 = s.slip[i];
    hw->reaction_torque = s.reaction[i];
    hw->brake_share = 0.5f;
    hw->brake_force = -1.0f;
  }
  car.h->throttle = s.throttle;
  car.h->driven_axle_spin = s.mean;
  schema::CarDataAxleData* ad = AxleData(car, first);
  if (!std::isnan(s.bias_on)) ad->unknown_260 = s.bias_on;
  if (!std::isnan(s.bias_off)) ad->unknown_264 = s.bias_off;
  if (!std::isnan(s.preload)) ad->unknown_268 = s.preload;
  const StepForms forms = {
      .step =
          [&](double) {
            Substeps(car, [&] { cp::VehicleUpdateDrivenAxle(car.h, first, s.drive, Frame()); });
          },
      .record =
          [&](Recorder& r) {
            for (uint32_t i = 0; i < 2; i++) {
              AddWheelSpin(r, car, first + i, std::format("w{}_", i));
            }
            r.Add("mean", car.h->driven_axle_spin);
            r.Add("locked", AxleRecord(car, first)->locked);
          }};
  const Recorder old = RunOld(car, forms);
  for (const auto& v : old.values()) {
    Note(std::format("old {}: {:.6g}", v.name, v.value));
  }
  std::vector<Tolerance> t = tolerances;
  if (std::none_of(t.begin(), t.end(), [](const Tolerance& x) { return x.prefix == "mean"; })) {
    // +2192 keeps half of itself a substep (not scaled by the substep), so it
    // lags the wheels' mean spin by one substep: the spins' change over a
    // substep, an eighth of the span's at most (delta time's substeps are
    // about the original's 1/600 s, vehicle::DeltaSubsteps: 5 of 1/600 at
    // 1/120, 2 of 1/480 at 1/240, the longest).
    double change = 0.0;
    for (uint32_t i = 0; i < 2; i++) {
      change = std::max(change, std::fabs(Old(old, std::format("w{}_spin", i)) - s.spin[i]));
    }
    // And a gap between +2192 and the spins' mean at the start is halved
    // each substep: 2^-10 of it left after the old form's 10, 2^-8 after
    // 4 x 1/240's 8.
    const double gap = std::fabs(double(s.mean) - 0.5 * (double(s.spin[0]) + double(s.spin[1])));
    t.push_back({"mean", change / 8.0 + gap / 256.0 + 1e-4,
                 "half kept a substep (not scaled): the lag of one substep (an eighth of the "
                 "spins' change at most) and the start's gap halved 8 times or more"});
  }
  const Comparison c = CompareForms(car, forms, t);
  for (const auto& v : c.worst) {
    Note(std::format("worst |old - delta| of {}: {:.6g}", v.name, v.value));
  }
  return old;
}
TEST(state_driven_axle_no_drive) {
  // |drive| <= 0.01: braked wheels stop (+2192 decays by 0.25 when not 0),
  // unbraked ones are left. Both forms the same: the braked wheel is stopped
  // in the first substep, and +2192 decays once per braked wheel a substep
  // (a per-substep factor, not scaled: FOUND STEP DEPENDENCE if +2192 were
  // read after it; the drivetrain clears it before each call, so in play
  // it's always 0.0 here and the decay never acts).
  DrivenAxleCase({.drive = 0.0, .brake = {300.0f, 0.0f}, .mean = 0.0f},
                 {{"", 0.0, "the braked wheel stopped, the other untouched, +2192 0.0: no dt"}});
  DrivenAxleCase(
      {.drive = 0.005, .brake = {300.0f, 300.0f}, .mean = 16.0f},
      {{"w", 0.0, "both braked wheels stopped in the first substep: no dt"},
       {"mean", 1e-6,
        "x 0.25 twice a substep: 16 x 2^-40 (old) against 16 x 2^-80 or less (delta): both ~0"},
       {"locked", 0.0, "untouched"}});
}
TEST(state_driven_axle_open_differential) {
  // The wheels' slips equal and no lock (bias and preload 0): each wheel
  // takes its share plus the other's reaction difference; the torques differ
  // by more than the lock (0), so the unlocked path splits by the larger's
  // sign. Constant accelerations: the spins linear in substep_dt.
  DrivenAxleCase({.drive = 40.0,
                  .slip = {0.1f, 0.3f},
                  .reaction = {-30.0f, 10.0f},
                  .bias_on = 0.0f,
                  .bias_off = 0.0f,
                  .preload = 0.0f},
                 {{"w", 0.0, "constant accelerations x substep_dt: linear; float rounding", 1e-5},
                  {"locked", 0.0, "unlocked in both"}});
  // The larger torque negative (the other sign of the split).
  DrivenAxleCase({.drive = -40.0,
                  .spin = {-20.0f, -20.0f},
                  .slip = {0.3f, 0.1f},
                  .reaction = {30.0f, -10.0f},
                  .bias_on = 0.0f,
                  .bias_off = 0.0f,
                  .preload = 0.0f,
                  .mean = -20.0f},
                 {{"w", 0.0, "constant accelerations x substep_dt: linear; float rounding", 1e-5},
                  {"locked", 0.0, "unlocked in both"}});
  // Wheel b's torque the larger.
  DrivenAxleCase({.drive = 40.0,
                  .slip = {0.3f, 0.1f},
                  .reaction = {10.0f, -60.0f},
                  .throttle = 0.0f,
                  .bias_on = 0.0f,
                  .bias_off = 0.0f,
                  .preload = 0.0f},
                 {{"w", 0.0, "constant accelerations x substep_dt: linear; float rounding", 1e-5},
                  {"locked", 0.0, "unlocked in both"}});
  DrivenAxleCase({.drive = -40.0,
                  .spin = {-20.0f, -20.0f},
                  .slip = {0.1f, 0.3f},
                  .reaction = {-10.0f, 60.0f},
                  .throttle = 0.0f,
                  .bias_on = 0.0f,
                  .bias_off = 0.0f,
                  .preload = 0.0f,
                  .mean = -20.0f},
                 {{"w", 0.0, "constant accelerations x substep_dt: linear; float rounding", 1e-5},
                  {"locked", 0.0, "unlocked in both"}});
}
TEST(state_driven_axle_one_wheel_slipping) {
  // Wheel a's slip 0.0, wheel b's not: the split by slips (not the even
  // one), unlocked.
  DrivenAxleCase({.drive = 40.0,
                  .slip = {0.0f, 0.3f},
                  .reaction = {-20.0f, 10.0f},
                  .bias_on = 0.0f,
                  .bias_off = 0.0f,
                  .preload = 0.0f},
                 {{"w", 0.0, "constant accelerations x substep_dt: linear; float rounding", 1e-5},
                  {"locked", 0.0, "unlocked in both"}});
}
// The held wheel's excess against the other wheel's acceleration of the
// other sign: added to it (moved toward 0.0), kept while it doesn't cross.
TEST(state_driven_axle_held_wheel_other_decelerating) {
  DrivenAxleCase({.drive = 20.0,
                  .spin = {0.0f, 15.0f},
                  .brake = {5000.0f, 0.0f},
                  .slip = {0.1f, 0.2f},
                  .reaction = {0.0f, -200.0f},
                  .bias_on = 0.0f,
                  .bias_off = 0.0f,
                  .preload = 0.0f,
                  .mean = 7.0f},
                 {{"w0_", 0.0, "held at 0.0 in both"},
                  {"w1_", 0.0, "constant acceleration x substep_dt: linear", 1e-5},
                  {"locked", 0.0, "untouched (unlocked) in both"}});
}
TEST(state_driven_axle_locked_zero_slip) {
  // No slip on either wheel (the even split) and a large preload: locked,
  // one acceleration for the axle: b's = ((step x drive + a's spin) - b's
  // spin) / (2 step), so a spin difference between the wheels is closed in
  // the first substep (in both forms), then they turn together, linear.
  DrivenAxleCase({.drive = 30.0, .spin = {20.0f, 21.0f}, .preload = 1e6f, .mean = 20.5f},
                 {{"w", 0.0, "the difference closed in the first substep, then linear", 1e-5},
                  {"locked", 0.0, "locked in both"}});
}
TEST(state_driven_axle_spin_crosses_zero) {
  // A strong negative drive against small forward spins: each wheel's spin
  // would change sign within a substep, so it's locked at 0.0 for that
  // substep and its excess goes to the other (moved toward 0.0, floored
  // there when it would cross), then both spin up backward. The substep
  // that crosses zero loses the time after the crossing (the wheel held at
  // 0.0 to its end), so the spins after the span differ by up to the
  // acceleration x a 1/600 s substep (|drive| / 600): first order in the
  // substep.
  constexpr double drive = -2000.0;
  DrivenAxleCase({.drive = drive,
                  .spin = {0.5f, 0.8f},
                  .slip = {0.1f, 0.2f},
                  .bias_on = 0.0f,
                  .bias_off = 0.0f,
                  .preload = 0.0f,
                  .mean = 0.6f},
                 {{"w", std::fabs(drive) / 600.0,
                   "the crossing substep's lost time: up to |drive| x 1/600 (x inertia / 2 for "
                   "the momentum, ~0.86, less)"},
                  {"mean", std::fabs(drive) / 600.0, "the spins' mean: as the spins"},
                  {"locked", 0.0, "untouched (unlocked) in both"}});
}
TEST(state_driven_axle_braked_wheel_held) {
  // A stopped wheel whose brake holds more than the drive (|brake| x grip /
  // inertia > |acceleration|) is held at 0.0, its excess to the other wheel;
  // the other, braked and spinning, gets +212 from its brake's change of
  // spin a second (a rate: comparable).
  DrivenAxleCase({.drive = 20.0,
                  .spin = {0.0f, 15.0f},
                  .brake = {5000.0f, 100.0f},
                  .slip = {0.1f, 0.2f},
                  .bias_on = 0.0f,
                  .bias_off = 0.0f,
                  .preload = 0.0f,
                  .mean = 7.0f},
                 {{"w0_", 0.0, "held at 0.0 in both (+212 not written: its old spin 0.0)"},
                  {"w1_spin", 0.0, "constant acceleration x substep_dt: linear", 1e-5},
                  {"w1_spin_momentum", 0.0, "constant acceleration x substep_dt: linear", 1e-5},
                  {"w1_brake_force", 0.0, "a rate (change of spin a second): constant", 1e-4},
                  {"locked", 0.0, "untouched (unlocked) in both"}});
}

// --- UpdateDrivetrain: +2200 = +2196; the clutch squared (0.0 in neutral
// or with the clutch out), the ratio negated in reverse; the driven axles'
// reactions, the free axle's UpdateFreeAxle; the engine's spin solved with
// the axle (one axle, or both by their shares); the driven axles'
// UpdateDrivenAxle; the engine's momentum and rpm (clamped to idle and the
// limit), +2220, +2212, +2224 (smoothed). ---

struct DriveSetup {
  CarSpec spec;
  int32_t gear = 2;
  float clutch = 1.0f;
  float rpm = 0.0f;       // 0: the driven wheels' speed through the gearing (no clutch slip)
  float speed = 10.0f;    // the car's forward speed, the wheels rolling at it
  float torque = 120.0f;  // the engine's torque +2240
  float tire_force = 0.0f;  // each driven wheel's +308 (the tire's push back)
  float throttle = 0.5f;
};

Recorder DriveCase(const DriveSetup& s, const std::vector<Tolerance>& extra = {},
                   const std::vector<Split>& splits = StandardSplits()) {
  Car car = MakeCar(s.spec);
  Settle(car, 0.5);
  SetForwardSpeed(car, s.speed);
  MatchWheelSpins(car);
  SetGear(car, s.gear);
  car.h->clutch = s.clutch;
  // The engine turning with the wheels (rad/s x the total ratio, in rpm), so
  // the clutch has no gap to close at the start.
  SetRpm(car, s.rpm != 0.0f ? s.rpm
                            : std::fabs(car.wheel(2)->spin * car.h->total_ratio) * 9.5492966f);
  car.h->engine_torque = s.torque;
  car.h->throttle = s.throttle;
  // +2192 as the last substep's UpdateDrivenAxle leaves it: the driven
  // wheels' mean spin (all rolling at the car's speed).
  car.h->driven_axle_spin = car.wheel(2)->spin;
  for (uint32_t w = 0; w < 4; w++) {
    car.wheel(w)->longitudinal_force = s.tire_force;
    car.wheel(w)->longitudinal_force_2 = 0.1f;
    car.wheel(w)->brake_torque = 0.0f;
  }
  const StepForms forms = {
      .step = [&](double) { Substeps(car, [&] { cp::VehicleUpdateDrivetrain(car.h, Frame() - 176); }); },
      .record =
          [&](Recorder& r) {
            r.Add("rpm", car.h->rpm);
            r.Add("engine_momentum", car.h->engine_momentum);
            r.Add("unknown_2212", car.h->unknown_2212);
            r.Add("unknown_2220", car.h->unknown_2220);
            r.Add("unknown_2224", car.h->unknown_2224);
            r.Add("driven_axle_spin", car.h->driven_axle_spin);
            for (uint32_t w = 0; w < 4; w++) {
              r.Add(std::format("w{}_spin", w), car.wheel(w)->spin);
              r.Add(std::format("w{}_reaction_torque", w), car.wheel(w)->reaction_torque);
            }
          }};
  const Recorder old = RunOld(car, forms);
  for (const auto& v : old.values()) {
    Note(std::format("old {}: {:.6g}", v.name, v.value));
  }
  // The engine and the wheels integrate constant torques here, the engine
  // and the driven axle solved together each substep. The solve reads +2192
  // (the driven wheels' mean spin after the last substep) and +2212 (the
  // engine's after it): a one-substep lag in the coupling, so the forms
  // differ by up to one 1/600 s substep's change (a tenth of the span's;
  // measured ~5-7% of it, in proportion to 1/600 - the delta substep), plus
  // the float fields' rounding. +2224 is +2220 smoothed by pow(0.2, the
  // substep's share) (delta) against 0.2 kept a 1/600 s substep (old): the
  // same for a constant +2220; it lags +2220 by a quarter substep, so a
  // quarter of +2220's change a substep more.
  Recorder start;
  forms.record(start);
  std::vector<Tolerance> t;
  for (size_t i = 0; i < old.values().size(); i++) {
    const auto& v = old.values()[i];
    const double change = std::fabs(v.value - start.values()[i].value);
    double abs = change / 10.0 + 1e-5 * std::fabs(v.value) + 1e-6;
    std::string why = "the coupling's one-substep lag: a 1/600 s substep's change; rounding";
    if (v.name == "unknown_2224") {
      abs += std::fabs(Old(old, "unknown_2220") - start.values()[3].value) / 40.0;
      why = "as +2220, plus the smoothing's lag: a quarter of +2220's change a substep";
    }
    t.push_back({v.name, abs, why});
  }
  for (const Tolerance& x : extra) {
    for (Tolerance& y : t) {
      if (y.prefix == x.prefix) y = x;
    }
  }
  const Comparison c = CompareForms(car, forms, t, splits);
  for (const auto& v : c.worst) {
    Note(std::format("worst |old - delta| of {}: {:.6g}", v.name, v.value));
  }
  return old;
}

TEST(state_drivetrain_rear_drive_in_gear) {
  // Rear drive, second gear, clutch in, mid revs: the one-axle solve, the
  // front axle free.
  DriveCase({.tire_force = 600.0f});
}
TEST(state_drivetrain_front_drive) {
  DriveCase({.spec = {.drive_type = 0}, .tire_force = 600.0f});
}
TEST(state_drivetrain_all_wheel_drive) {
  // Both axles driven by their shares (+100 of each axle record).
  DriveCase({.spec = {.drive_type = 2, .front_torque_share = 0.4f}, .tire_force = 300.0f});
}
TEST(state_drivetrain_reverse) {
  // Reverse: the ratio negated.
  DriveCase({.gear = -1, .speed = -3.0f, .tire_force = -500.0f});
}
TEST(state_drivetrain_neutral_and_clutch_out) {
  // Neutral and the clutch out: the engine free (the clutch squared 0.0),
  // revving under its torque.
  DriveCase({.gear = 0, .rpm = 2000.0f, .torque = 30.0f});
  DriveCase({.gear = 3, .clutch = 0.0f, .rpm = 2000.0f, .torque = 30.0f});
}
TEST(state_drivetrain_partial_clutch) {
  // Found by the unit tests and fixed. The clutch half in (as while shifting
  // and pulling away): the engine and the axle are tied by the clutch
  // squared (0.25). The solve's t0 = (the wheels' speed x ratio - +2212) /
  // substep_dt is the acceleration that closes the engine-to-wheels speed
  // gap in one substep, and the clutch passed clutch^2 of it: a fixed share
  // of the gap closed each substep, not each 1/600 s. With 10 substeps a
  // delta step (20 or 40 in 1/60 s), the slipping clutch coupled the engine
  // and the wheels more strongly: the driven wheels' spin 24.48 old against
  // 28.89 at 4 x 1/240. Under the scope the share is now 1 - pow(1 -
  // clutch^2, the substep's share) (vehicle_state.cpp, UpdateDrivetrain;
  // 0.0 and 1.0 stay exact), and the substeps are about 1/600 s
  // (vehicle::DeltaSubsteps). Also 17 x 1/1020 (one substep of 1/1020 a
  // step, the share 0.59: the pow form far from 1). (With the clutch fully
  // in the gap is closed whole every substep, with it out not at all: no
  // dependence, as the other cases show.)
  std::vector<Split> splits = StandardSplits();
  splits.push_back(EvenSplit(17));
  DriveCase({.gear = 1, .clutch = 0.5f, .rpm = 4000.0f, .speed = 4.0f, .tire_force = 400.0f}, {},
            splits);
}
TEST(state_drivetrain_engine_below_idle) {
  // The engine dragged below idle (neutral, negative torque): the spin
  // clamped to idle's, the rpm to the idle (+1628) in both.
  const Recorder old = DriveCase({.gear = 0, .rpm = 950.0f, .torque = -200.0f},
                                 {{"rpm", 0.0, "clamped to the idle in both"},
                                  {"engine_momentum", 200.0 / 600.0 + 1e-4,
                                   "+2208 is set before the clamp: the clamped spin + the torque "
                                   "x the last substep (|torque| / 600 at most apart)"},
                                  {"unknown_2220", 0.0, "the idle x the maximum in both"},
                                  {"unknown_2212", 0.0, "the idle's spin in both"}});
  Car car = MakeCar();
  CHECK_NEAR(Old(old, "rpm"), car.cd->idle_rpm, 1e-6, "at idle");
}
TEST(state_drivetrain_engine_past_limit) {
  // The engine pushed past the maximum (neutral, a large torque): the spin
  // clamped to the maximum's, the rpm to the limit (+1284).
  Car car = MakeCar();
  const Recorder old = DriveCase({.gear = 0, .rpm = 7900.0f, .torque = 2000.0f},
                                 {{"rpm", 0.0, "clamped to the limit in both"},
                                  {"engine_momentum", 2000.0 / 600.0 + 1e-4,
                                   "+2208 is set before the clamp: the clamped spin + the torque "
                                   "x the last substep (|torque| / 600 at most apart)"},
                                  {"unknown_2220", 0.0, "the limit x the maximum in both"},
                                  {"unknown_2212", 0.0, "the maximum's spin in both"}});
  CHECK_NEAR(Old(old, "rpm"), car.cd->rev_limit_normalized, 1e-6, "at the limit");
}
TEST(state_drivetrain_between_limit_and_maximum) {
  // The spin between the rev limit and the maximum: the spin kept, the rpm
  // clamped to the limit.
  Car car = MakeCar();
  const Recorder old = DriveCase({.gear = 0, .rpm = 7500.0f, .torque = 0.0f},
                                 {{"rpm", 0.0, "clamped to the limit in both"},
                                  {"unknown_2220", 0.0, "the limit x the maximum in both"}});
  CHECK_NEAR(Old(old, "rpm"), car.cd->rev_limit_normalized, 1e-6, "at the limit");
}

}  // namespace
}  // namespace unit_tests
