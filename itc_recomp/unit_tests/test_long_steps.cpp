// Steps longer than the original's 1/60 s: with --delta_time a frame takes
// one step to 19.2 ms and two past it (frame_pacing::SimStep_Count), so
// StepScale() is above 1 in slightly late frames (to 1.15) and after hitches
// (to 2). The cases go to 4 (one step of the delta's cap, 1/15 s).
// What the original does once a 1/60 s step then has to happen a step's
// share of times in one step. Each case holds a rate over seconds of game
// time against the fixed step's. Whole cars at these steps:
// test_input_whole_car.cpp's long_steps_*.

#include "unit_tests/fixtures_input_whole.h"
#include "unit_tests/fixtures_update.h"

#include "frame_pacing/sim_step.h"

#include <cmath>
#include <format>

namespace unit_tests {
namespace {

namespace cp = car_physics;

constexpr double kLong[] = {0.017, 1.0 / 50.0, 1.0 / 40.0, 1.0 / 30.0, 0.05, 1.0 / 15.0};

void ClearAccumulators(Car& car) {
  for (uint32_t w = 0; w < 4; w++) {
    cp::SetHVec(cp::HAt(car.h->wheel_accumulators_0_x, 16 * w), {0.0f, 0.0f, 0.0f, 0.0f});
  }
  cp::SetHVec(car.h->body_accumulator_x, {0.0f, 0.0f, 0.0f, 0.0f});
}

void SetStepFields(Car& car, double dt) {
  car.h->dt = float(dt);
  car.h->inverse_dt = float(1.0 / dt);
  car.h->substep_count = vehicle::DeltaSubsteps(dt, 10, FixedDt());
  car.h->substep_dt = float(dt / double(car.h->substep_count));
}

// One step to 15% over 1/60 s, two past it, none for a banked delta.
TEST(long_steps_count) {
  CHECK_EQ(frame_pacing::SimStep_Count(0.0), 0, "a banked delta: no step");
  for (double dt : {1.0 / 1000, 1.0 / 144, 1.0 / 60, 0.01672, 0.018, 0.019}) {
    CHECK_EQ(frame_pacing::SimStep_Count(dt), 1, std::format("one step for {:.5f} s", dt));
  }
  for (double dt : {0.0195, 1.0 / 50, 0.025, 1.0 / 30, 0.05, 1.0 / 15}) {
    CHECK_EQ(frame_pacing::SimStep_Count(dt), 2, std::format("two steps for {:.5f} s", dt));
  }
}

// The substeps stay 1/600 s long, more of them.
TEST(long_steps_substeps) {
  CHECK_EQ(vehicle::DeltaSubsteps(1.0 / 50, 10, FixedDt()), 12, "1/50 s");
  CHECK_EQ(vehicle::DeltaSubsteps(1.0 / 30, 10, FixedDt()), 20, "1/30 s");
  CHECK_EQ(vehicle::DeltaSubsteps(1.0 / 15, 10, FixedDt()), 40, "1/15 s");
}

// Lerps and kept factors: s steps' worth in one, never past the target.
TEST(long_steps_per_step) {
  for (double k : {0.5, 0.2, 0.6, 0.9}) {
    CHECK_NEAR(cp::PerStep(k, 2.0), k * k, 1e-15, "two steps' worth at 1/30 s");
    CHECK_NEAR(cp::PerStep(k, 4.0), k * k * k * k, 1e-15, "four at 1/15 s");
  }
}

// The rev limiter: one 1/60 s step with throttle, three cut, so a quarter of
// it on average at any step.
TEST(long_steps_rev_limiter_duty) {
  Car car = MakeCar();
  Settle(car, 0.5);
  SetGear(car, 3);
  const Snapshot start = Take(car);
  auto mean = [&](auto step_of, bool scoped) {
    double on = 0.0, time = 0.0;
    car.h->rev_limiter = 0.0f;
    for (int i = 0; time < 20.0; i++) {
      const double dt = step_of(i);
      SetStepFields(car, dt);
      car.h->rpm = 0.95f;
      car.h->throttle = 1.0f;
      car.h->clutch = 1.0f;
      if (scoped) {
        const cp::DeltaStepScope scope;
        cp::VehicleUpdateEngineTorque(car.h);
      } else {
        cp::VehicleUpdateEngineTorque(car.h);
      }
      on += double(car.h->throttle_used) * dt;
      time += dt;
    }
    Restore(car, start);
    return on / time;
  };
  const double old = mean([](int) { return FixedDt(); }, false);
  CHECK_NEAR(old, 0.25, 0.002, "the original's: 1 step in 4");
  for (double dt : kLong) {
    CHECK_NEAR(mean([dt](int) { return dt; }, true), old, 0.005,
               std::format("the throttle's mean at {:.2f} ms", dt * 1000));
  }
  CHECK_NEAR(mean([](int i) { return i % 3 == 0 ? 0.030 : i % 3 == 1 ? 0.018 : 0.021; }, true), old,
             0.01, "the throttle's mean at uneven steps");
}

// The engine shake: a push's impulse and count per second, and nothing owed
// building up (which would shake later steps).
TEST(long_steps_engine_shake) {
  Car car = MakeCar();
  Settle(car, 0.5);
  const Snapshot start = Take(car);
  struct Result {
    double impulse = 0.0;
    double owed = 0.0;
  };
  auto run = [&](double dt, bool scoped) {
    Result result;
    car.h->engine_shake = 0.0f;
    car.h->engine_shake_count = 0;
    cp::DeltaStepStates().clear();
    const int steps = int(std::lround(20.0 / dt));
    for (int i = 0; i < steps; i++) {
      SetStepFields(car, dt);
      car.h->rpm = 0.25f;
      car.h->ground_velocity_x = 0.0f;
      car.h->ground_velocity_z = 0.0f;
      cp::SetHVec(car.h->wheel_accumulators_0_x, {0.0f, 0.0f, 0.0f, 0.0f});
      if (scoped) {
        const cp::DeltaStepScope scope;
        cp::VehicleUpdateAero(car.h);
        result.owed = cp::DeltaStepStateOf(car.h).shake_steps;
      } else {
        cp::VehicleUpdateAero(car.h);
      }
      result.impulse += double(cp::HVec(car.h->wheel_accumulators_0_x).y) * dt;
    }
    Restore(car, start);
    cp::DeltaStepStates().clear();
    return result;
  };
  const Result old = run(FixedDt(), false);
  CHECK(std::fabs(old.impulse) > 1.0, "the original shakes at this rpm");
  for (double dt : kLong) {
    const Result r = run(dt, true);
    CHECK_NEAR(r.impulse, old.impulse, 0.01 * std::fabs(old.impulse),
               std::format("the pushes' impulse over 20 s at {:.2f} ms", dt * 1000));
    CHECK(r.owed < 1.0, std::format("under a step owed at {:.2f} ms ({})", dt * 1000, r.owed));
  }
}

// ApplyForces' tip correction: the spin set each step plus 1/60 s of the
// torque, no more at a longer step, and no window running away.
TEST(long_steps_tip_correction) {
  Car car = MakeCar();
  Settle(car, 0.5);
  auto spin = [&](double dt, int steps, bool scoped) {
    Place(car, 0.0f, 50.0f, 0.0f);
    const float a = float(80.0 * std::numbers::pi / 360.0);
    cp::DeltaStepStates().clear();
    vector_library::Vector w{};
    for (int i = 0; i < steps; i++) {
      cp::RigidBodySetOrientation(car.body, {std::sin(a), 0.0f, 0.0f, std::cos(a)}, Frame());
      cp::VehicleRefreshFromBody(car.h, Frame());
      SetStepFields(car, dt);
      car.h->wheels_on_ground = 0;
      car.h->tipped = 0;
      ClearAccumulators(car);
      // A steady push at the left wheels: a torque.
      cp::SetHVec(cp::HAt(car.h->wheel_accumulators_0_x, 0), {0.0f, 2000.0f, 0.0f, 1.0f});
      if (scoped) {
        const cp::DeltaStepScope scope;
        cp::VehicleApplyForces(car.h, Frame() - 352);
      } else {
        cp::VehicleApplyForces(car.h, Frame() - 352);
      }
      w = cp::BodyVector(car.rb, cp::kBodyAngularVelocity);
    }
    const double window = scoped ? double(cp::DeltaStepStateOf(car.h).tip_window) : 0.0;
    CHECK(window <= FixedDt() + 1e-6,
          std::format("the window stays within 1/60 s at {:.2f} ms ({})", dt * 1000, window));
    return w;
  };
  const vector_library::Vector old = spin(FixedDt(), 30, false);
  Note(std::format("old spin {} {} {}", old.x, old.y, old.z));
  for (double dt : kLong) {
    const vector_library::Vector w = spin(dt, 30, true);
    const std::string at = std::format(" at {:.2f} ms", dt * 1000);
    CHECK_NEAR(w.x, old.x, 0.01, "the roll rate" + at);
    CHECK_NEAR(w.y, old.y, 0.01, "the yaw rate" + at);
    CHECK_NEAR(w.z, old.z, 0.01, "the pitch rate" + at);
  }
}

}  // namespace
}  // namespace unit_tests
