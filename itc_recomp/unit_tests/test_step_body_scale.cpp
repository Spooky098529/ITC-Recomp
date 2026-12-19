// step_scale.h itself (docs/archived_docs/delta-time.md, step 3a): DeltaStep() and its
// scope, StepScale() and SubstepScale(), PerStep(), the per-vehicle
// DeltaStepState and where it's erased, and the world share's default.
// The old form here is the scope closed (DeltaStep() false: every caller's
// original arithmetic); the delta form a scope per step.

#include "unit_tests/fixtures_step_body.h"

#include <algorithm>
#include <cmath>

namespace unit_tests {
namespace {

using namespace step_body;

TEST(step_body_scale_scope_nests) {
  CHECK(!cp::DeltaStep(), "closed between tests (BeginTest)");
  {
    const cp::DeltaStepScope outer;
    CHECK(cp::DeltaStep(), "open inside a scope");
    {
      const cp::DeltaStepScope inner;
      CHECK(cp::DeltaStep(), "open inside a nested scope");
    }
    CHECK(cp::DeltaStep(), "the inner scope's end leaves the outer open (it puts back what it found)");
  }
  CHECK(!cp::DeltaStep(), "closed again after the outer scope");
  CHECK_EQ_BITS(cp::g_world_share, 1.0, "the world share's default (BeginTest)");
}

TEST(step_body_scale_step_and_substep_scales) {
  Car car = MakeCar();
  // The fixed step's fields, as the game sets them (the float at
  // 0x82601838 and a tenth of it).
  CHECK_EQ(car.h->substep_count, 10u, "10 substeps a step");
  CHECK_EQ_BITS(car.h->substep_dt, float(FixedSubstepDt()), "substep_dt is the fixed step / 10");
  car.h->dt = float(FixedDt());
  car.h->substep_dt = float(FixedDt() / 10.0);
  // float(1/60) x 60 is 1 + 8e-8 (the float's rounding), not 1 exactly.
  CHECK_NEAR(cp::StepScale(car.h), 1.0, 1e-7, "StepScale at 1/60 s: 1 within a float's rounding");
  CHECK_NEAR(cp::SubstepScale(car.h), 1.0, 1e-7, "SubstepScale at 1/600 s");
  CHECK_EQ_BITS(cp::StepScale(car.h), double(car.h->dt) * 60.0, "StepScale is dt x 60 in double");
  CHECK_EQ_BITS(cp::SubstepScale(car.h), double(car.h->substep_dt) * 600.0,
                "SubstepScale is substep_dt x 600 in double");
  // The standard splits' shares sum to the old form's 1.0.
  for (const Split& split : StandardSplits()) {
    double sum = 0.0, sub = 0.0;
    for (double dt : split.steps) {
      car.h->dt = float(dt);
      car.h->substep_dt = float(dt / 10.0);
      sum += cp::StepScale(car.h);
      sub += cp::SubstepScale(car.h) * 10.0;
    }
    CHECK_NEAR(sum, 1.0, 3e-7, "the shares of " + split.label + " sum to one step (floats' rounding)");
    CHECK_NEAR(sub, 10.0, 3e-6, "the substep shares of " + split.label + " sum to ten substeps");
  }
  // 144 fps and SimStep_Count's 0.1% over.
  car.h->dt = float(1.0 / 144.0);
  CHECK_NEAR(cp::StepScale(car.h), 60.0 / 144.0, 1e-7, "StepScale at 144 fps");
  car.h->dt = float(1.001 / 60.0);
  CHECK_NEAR(cp::StepScale(car.h), 1.001, 1e-7, "StepScale may run 0.1% over (not clamped)");
}

TEST(step_body_scale_per_step_composes) {
  // PerStep(k, s) is pow(k, s): k at s = 1 exactly, 1 at s = 0, and the
  // shares of a split multiply back to k (pow's own rounding, ~1 ulp each).
  for (double k : {0.5, 0.2, 0.99654, 1.00347, 0.6}) {
    CHECK_EQ_BITS(cp::PerStep(k, 1.0), k, std::format("PerStep({}, 1) is k exactly", k));
    CHECK_EQ_BITS(cp::PerStep(k, 0.0), 1.0, std::format("PerStep({}, 0) is 1", k));
    for (const Split& split : StandardSplits()) {
      double product = 1.0;
      for (double dt : split.steps) {
        product *= cp::PerStep(k, dt * 60.0);
      }
      CHECK_NEAR(product, k, 4e-16 * double(split.steps.size()),
                 std::format("PerStep({}) over {} multiplies back to k", k, split.label));
    }
  }
}

// The conversion's pattern as a callers' (UpdateSteering's smoothing: half
// kept a 1/60 s step): the old form's x 0.5, delta time's x pow(0.5, the
// share), on a car field so CompareForms runs it over the splits. Exact up
// to the float field's rounding between the steps (one rounding a step,
// ~6e-8 of the value each).
TEST(step_body_scale_per_step_pattern_old_vs_delta) {
  Car car = MakeCar();
  car.h->unknown_2448 = 0.8f;
  const Comparison c = CompareForms(
      car,
      {.step =
           [&](double) {
             const double kept = cp::DeltaStep() ? cp::PerStep(0.5, cp::StepScale(car.h)) : 0.5;
             car.h->unknown_2448 = float(double(car.h->unknown_2448) * kept + 0.1 * (1.0 - kept));
           },
       .record = [&](Recorder& r) { r.Add("smoothed", car.h->unknown_2448); },
       .spans = 3},
      {{"smoothed", 0.0, "pow(0.5, s) over the shares is 0.5; float field rounding a step", 4e-7}});
  NoteWorst(c);
}

TEST(step_body_scale_delta_state_erased_with_physics) {
  Car car = MakeCar();
  cp::DeltaStepState& s = cp::DeltaStepStateOf(car.h);
  s.traction = 3.5f;
  s.shake_steps = 0.25f;
  CHECK_EQ(cp::DeltaStepStates().count(car.h), 1u, "DeltaStepStateOf makes the entry");
  CHECK_EQ_BITS(cp::DeltaStepStateOf(car.h).traction, 3.5f, "and keeps it");
  cp::EraseDeltaStepState(car.h);
  CHECK_EQ(cp::DeltaStepStates().count(car.h), 0u, "EraseDeltaStepState removes it");
  // Vehicle::SetUpPhysics (SetUp) erases it: a car made again in the slot.
  cp::DeltaStepStateOf(car.h).traction = 7.0f;
  Car again = MakeCar({}, car.slot);
  CHECK_EQ(cp::DeltaStepStates().count(again.h), 0u, "SetUp erases the vehicle's entry");
  // Vehicle::DestroyPhysics erases it.
  cp::DeltaStepStateOf(again.h).traction = 7.0f;
  uint32_t r3 = 0;
  CHECK(cp::VehicleDestroyPhysics(again.vehicle, &r3), "DestroyPhysics runs natively");
  CHECK_EQ(cp::DeltaStepStates().count(again.h), 0u, "DestroyPhysics erases the vehicle's entry");
}

// Vehicle::ResetPhysics (a respawn's or placement's reset) erases it too,
// and keeps the body.
TEST(step_body_scale_delta_state_erased_by_reset) {
  Car car = MakeCar();
  Settle(car, 0.5);
  cp::DeltaStepStateOf(car.h).shake_steps = 0.5f;
  const uint32_t body = car.h->body;
  double f1 = 0.0;
  uint32_t r3 = 0;
  CHECK(cp::VehicleResetPhysics(car.vehicle, car.data, 7, Frame(), &f1, &r3),
        "ResetPhysics runs natively");
  CHECK_EQ(cp::DeltaStepStates().count(car.h), 0u, "ResetPhysics erases the vehicle's entry");
  CHECK_EQ(car.h->body, body, "the body is kept");
}

// Vehicle::SetUpPhysics' other paths (set-up, not the step: here because
// SetUp also erases the DeltaStepState): a one-gear car (a CVT: the gear
// values set as SetGearValues would) and the gauges' clamp (a mass share
// over the divisor: clamped to 1; never in play, the shares are fractions). The CVT car then steps both ways within
// the whole step's bounds (test_step_body_physics.cpp's kWholeStep, here
// for the body's velocity and the rpm: 0.05 m/s, 1%).
TEST(step_body_setup_cvt_and_gauges) {
  CarSpec spec;
  spec.gearbox = Gearbox::kCvt;
  Car car = MakeCar(spec);
  CHECK_EQ(car.cd->gear_count, 1u, "one gear");
  CHECK_EQ_BITS(car.h->cvt_ratio, cp::HAt(car.cd->gear_ratios_copy_0, 4), "the CVT's ratio from entry 1");
  // The car data's converted shares over the divisor (set after Derive,
  // which converts the spec's), then the set-up again (ResetPhysics).
  // The divisor is 1 - (the axles' +144 sum) x the mass x a scale: about
  // 1.3e6 for the spec's car, so shares of 1e7 (and -1e7: the Fabs first)
  // put both gauges over 1.
  car.cd->front_mass_share = 1e7f;
  car.cd->rear_mass_share = -1e7f;
  double f1 = 0.0;
  uint32_t r3 = 0;
  CHECK(cp::VehicleResetPhysics(car.vehicle, car.data, 7, Frame(), &f1, &r3), "ResetPhysics runs natively");
  CHECK_EQ_BITS(car.h->gauge_2, 1.0f, "gauge 2 clamped to 1");
  CHECK_EQ_BITS(car.h->gauge_3, 1.0f, "gauge 3 clamped to 1");
  car.cd->front_mass_share = 0.5f;
  car.cd->rear_mass_share = 0.5f;
  CHECK(cp::VehicleResetPhysics(car.vehicle, car.data, 7, Frame(), &f1, &r3), "and back");
  Place(car, 0.0f, car.cd->center_of_mass_ground_y - std::min(cp::HCarDataFrontAxleOf(car.cd)->point_y,
                                                           cp::HCarDataRearAxleOf(car.cd)->point_y),
        0.0f);
  Settle(car, 1.0);
  SetInput(car, {.throttle = 0.6f});
  Settle(car, 0.5);
  CompareForms(car,
               {.step = [&](double dt) { PhysicsStep(car, dt); },
                .record =
                    [&](Recorder& r) {
                      RecordVec(r, "velocity", BodyVec(car.body, cp::kBodyVelocity));
                      r.Add("rpm", car.h->rpm);
                    }},
               {{"velocity", 0.05, "Euler: T x half the acceleration's change in the span"},
                {"rpm", 0.0, "the drivetrain's spin", 0.01}});
}

}  // namespace
}  // namespace unit_tests
