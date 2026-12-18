// Vehicle::UpdateBrakeHeat (vehicle_update.cpp): every branch from a set-up
// the case writes, the old form (one 1/60 s step) against delta time's (the
// same 1/60 s cut shorter, each step in a DeltaStepScope).
//
// The heat each braking wheel adds is linear in dt (spin x radius x brake
// force x dt x 0.01); the cooling takes (heat - 20) x a rate x dt / (limit -
// 20) off each step, an explicit step of an exponential decay: over shorter
// steps it compounds, a second-order difference (the rate x dt is ~0.004 a
// 1/60 s step here, so the heat differs by ~(heat added) x 0.002). The fade
// builds by 0.2 x the excess a 1/60 s step (delta: x the step's share) and
// runs down by dt x 0.5: linear, but read from the heat after each step, so
// it follows the heat's path inside the span.

#include "unit_tests/fixtures_update.h"

#include <format>

namespace unit_tests {
namespace {

using namespace update;

struct BrakeSetUp {
  float speed = 20.0f;
  float brake = 1.0f;
  float spin = 60.0f;          // every wheel's
  float brake_force = 3000.0f;  // every wheel's +... (the brake torque's force)
  float heat[4] = {350.0f, 350.0f, 350.0f, 350.0f};
  float fade = 0.0f;
  float front_brake = 1.0f, rear_brake = 1.0f;  // car data +132, +136
};

void SetUpBrakes(Car& car, const BrakeSetUp& s) {
  car.h->speed = s.speed;
  car.h->brake = s.brake;
  car.h->brake_fade = s.fade;
  car.cd->front_brake = s.front_brake;
  car.cd->rear_brake = s.rear_brake;
  for (uint32_t w = 0; w < 4; w++) {
    car.wheel(w)->spin = s.spin;
    car.wheel(w)->brake_force = s.brake_force;
    car.wheel(w)->brake_heat = s.heat[w];
  }
}

void CompareBrakes(Car& car, const BrakeSetUp& s, double heat_tol, double fade_tol,
                   const char* file = __builtin_FILE(), int line = __builtin_LINE()) {
  SetUpBrakes(car, s);
  CompareForms(
      car,
      {
          .step = [&](double) { car_physics::VehicleUpdateBrakeHeat(car.h); },
          .record =
              [&](Recorder& r) {
                for (uint32_t w = 0; w < 4; w++) {
                  r.Add(std::format("heat{}", w), car.wheel(w)->brake_heat);
                }
                r.Add("fade", car.h->brake_fade);
                r.Add("fade_copy", car.h->brake_fade_copy);
              },
      },
      {{"heat", heat_tol,
        "the cooling's explicit decay compounds over shorter steps (second order); float sums"},
       {"fade", fade_tol, "built from the heat after each step: follows the heat's path"}},
      StandardSplits(), file, line);
}

// The speed's part of the cooling (the global at 0x826C2D74, 0 in the
// image) set for these cases, so the speed term counts.
// The fade follows the heat inside the span: each of the four wheels' build
// reads (heat - 300) / 600 after its step, and delta's steps read heats
// that haven't had all the span's added heat yet: on average (1 - 1/n) / 2
// of the 9.3 a span adds less, so 4 x 0.2 x 9.3 x 0.5 / 600 = 0.0062 at
// most.
constexpr double kFadeTolerance = 0.0065;

ScopedFloat SpeedCooling() {
  return ScopedFloat(schema::CarPhysicsGlobals::brake_cooling_by_speed_address(), 0.05f);
}

// Braking hard past the fade's start (heat 350 > 300): heat added past the
// cooling, the fade built (0.2 x the excess / the limit a 1/60 s step) and
// within 0 .. 100; then run down by dt x 0.5. The heat path: each step adds
// ~4.6 (at 1/120) before the decay; the old one 9.3 then decays once: the
// decay's share of the added heat differs by ~9.3 x 0.004 / 2.
TEST(vupdate_brake_heat_braking_fades) {
  ScopedFloat cooling = SpeedCooling();
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareBrakes(car, {}, 0.05, kFadeTolerance);
}

// Not braking: cooling only (the heat toward 20), the fade only run down.
TEST(vupdate_brake_heat_cooling_only) {
  ScopedFloat cooling = SpeedCooling();
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareBrakes(car, {.brake = 0.0f, .heat = {400.0f, 300.0f, 200.0f, 100.0f}, .fade = 1.0f},
                0.01, 1e-6);
}

// The heat's clamps: below 20 (raised to it) and past the limit (600: held
// there), not braking. The fade past 100 brought back to 100 by the final
// clamp, and below 0 to 0.
TEST(vupdate_brake_heat_clamps) {
  Car car = MakeCar();
  Settle(car, 0.5);
  // The fade past 100 is a set-up no step leaves either (each clamps): the
  // old form clamps it at its step's end, delta at its first step's end and
  // then runs it down by dt x 0.5 for the rest: 0.5 x (1/60 - the first
  // step) <= 0.0063 lower.
  CompareBrakes(car, {.brake = 0.0f, .heat = {10.0f, 30.0f, 20.0f, 5.0f}, .fade = 150.0f}, 0.01,
                0.0065);
  CompareBrakes(car, {.brake = 0.0f, .fade = -5.0f}, 0.01, 1e-6);
  // Braking past the limit (700, 650): clamped to 600 after each step either
  // way (the heat added past the cooling).
  CompareBrakes(car, {.heat = {700.0f, 650.0f, 600.0f, 599.0f}}, 0.05, kFadeTolerance);
  // Not braking from past the limit: a set-up no step leaves (each clamps),
  // so the old form clamps it at its one step's end, delta at its first
  // step's end and then cools it for the rest of the span: 150 x (1/60 -
  // the first step) <= 1.9 lower.
  CompareBrakes(car, {.brake = 0.0f, .heat = {700.0f, 650.0f, 600.0f, 599.0f}}, 1.9, 1e-6);
}

// The fade's clamps while it builds: past 100 (99.99 + the build), below 0
// (-5 + the build).
TEST(vupdate_brake_heat_fade_clamps_while_building) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareBrakes(car, {.fade = 99.99f}, 0.05, kFadeTolerance);
  // From below 0 (a set-up no step leaves: each clamps): the first wheel's
  // build clamps it to 0 in both forms; the old form's other three wheels
  // then build once, delta's first step does the same and its later steps
  // build all four, the first wheel's (1 - the first step's share) more:
  // 0.2 x (400 - 300) / 600 x 0.75 = 0.0125 at most, besides the heat path.
  CompareBrakes(car, {.fade = -5.0f}, 0.05, 0.0125 + kFadeTolerance);
}

// Braking with the rear brakes off (car data +136 0.0): wheels 2 and 3 add
// none of their own, but the heat added is kept from the wheel before (the
// original's register): they take wheel 1's. Braking below the fade's start
// (heat 100: no fade built); braking with the heat added below the cooling
// (a slow wheel: no fade built).
TEST(vupdate_brake_heat_rear_off_and_no_fade) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareBrakes(car, {.rear_brake = 0.0f}, 0.05, kFadeTolerance);
  CompareBrakes(car, {.heat = {100.0f, 100.0f, 100.0f, 100.0f}}, 0.05, 1e-6);
  CompareBrakes(car, {.spin = 0.5f}, 0.01, 1e-6);
}

}  // namespace
}  // namespace unit_tests
