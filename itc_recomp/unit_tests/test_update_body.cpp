// Vehicle::UpdateAtRest, Vehicle::UpdateAero (the drag, the downforce, the
// engine's shake) and Vehicle::ApplyForces (the sums, the tip correction,
// the at-rest cancel, the body's integration, its flags), with the matrix
// helpers at the top of vehicle_update.cpp: every branch from a set-up the
// case writes, the old form (one 1/60 s step) against delta time's (the same
// 1/60 s cut shorter, each step in a DeltaStepScope).
//
// Forces a step puts in the accumulators are compared as impulses (force x
// the step's dt, summed over the span): that's what the body gets. The
// accumulators are cleared before each step (the step's start does it in
// the game) and set again where a case needs constant wheel forces.

#include "unit_tests/fixtures_update.h"

#include "matrix_math/matrix_math.h"
#include "memory/handles.h"

#include <cmath>
#include <cstring>
#include <format>

namespace unit_tests {
namespace {

using namespace update;

// --- UpdateAtRest ---

void RecordRest(Recorder& r, const Car& car) {
  r.Add("at_rest", car.h->at_rest);
  r.Add("gear", double(car.h->gear));
  // gear_previous (+2284) is set to the gear before the rest: a history
  // field, the step before's (delta's later steps see gear 0 there), so not
  // compared; the old form's next step gives the same 0.
  for (uint32_t w = 0; w < 4; w++) {
    r.Add(std::format("spin{}", w), car.wheel(w)->spin);
    r.Add(std::format("long{}", w), car.wheel(w)->longitudinal_force);
  }
  AddVector(r, "velocity", BodyVelocity(car));
  AddVector(r, "angular", BodyAngularVelocity(car));
  AddVector(r, "momentum", cp::BodyVector(car.rb, cp::kBodyAngularMomentum));
}

const std::vector<Tolerance> kRestTolerances = {
    {"at_rest", 0.0, "the same test's outcome"},
    {"gear", 0.0, "put to neutral at rest either way"},
    {"spin", 0.0, "zeroed at rest, else untouched"},
    {"long", 0.0, "zeroed at rest, else untouched"},
    {"velocity", 0.0, "x and z zeroed at rest, else untouched"},
    {"angular", 0.0, "zeroed at rest, else untouched"},
    {"momentum", 0.0, "zeroed at rest, else untouched"},
};

struct RestSetUp {
  uint8_t forced = 0;
  float throttle = 0.0f, reverse_throttle = 0.0f;
  int32_t gear = 2;
  uint32_t wheels_on_ground = 4;
  // The speed a step reads, as gained over that step: speed = accel x dt
  // (the 0.08 m/s still test is the speed a stopped car regains in a step;
  // delta time's scales it by the step's share), or a fixed speed when
  // accel is 0.
  float accel = 0.0f;
  float speed = 0.0f;
  uint8_t at_rest = 0;
};

void CompareRest(Car& car, const RestSetUp& s, ScopedContact* contact = nullptr,
                 float contact_force = 0.0f, const char* file = __builtin_FILE(),
                 int line = __builtin_LINE()) {
  car.h->forced_rest = s.forced;
  car.h->gear = s.gear;
  car.h->gear_previous = s.gear;
  car.h->wheels_on_ground = s.wheels_on_ground;
  car.h->at_rest = s.at_rest;
  SetVelocity(car, 0.3f, 0.01f, 0.2f);
  SetAngularVelocity(car, 0.01f, 0.02f, 0.03f);
  for (uint32_t w = 0; w < 4; w++) {
    car.wheel(w)->spin = 1.0f;
    car.wheel(w)->longitudinal_force = 10.0f;
  }
  CompareForms(
      car,
      {
          .step =
              [&, s, contact, contact_force](double dt) {
                car.h->throttle = s.throttle;
                car.h->reverse_throttle = s.reverse_throttle;
                car.h->speed = s.accel != 0.0f ? s.accel * float(dt) : s.speed;
                if (contact) {
                  // The contact's strength is the world update's impulse:
                  // force x its step (1/30 s with the old world, dt with
                  // delta time's, which runs after every step).
                  contact->SetStrength(contact_force *
                                       float(car_physics::DeltaStep() ? dt : 1.0 / 30.0));
                }
                car_physics::VehicleUpdateAtRest(car.h, Frame() - 192);
              },
          .record = [&](Recorder& r) { RecordRest(r, car); },
      },
      kRestTolerances, StandardSplits(), file, line);
}

// Forced (+2386... the forced byte): at rest; the gear to neutral (the
// previous kept), the wheels' spins and forces, the velocity's x and z, the
// angular momentum and velocity zeroed.
TEST(vupdate_at_rest_forced) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareRest(car, {.forced = 1, .speed = 5.0f});
}

// No collision object (+... 0): returns 0 at once, nothing written.
TEST(vupdate_at_rest_no_collision_object) {
  Car car = MakeCar();
  Settle(car, 0.5);
  car.h->at_rest = 0;
  CompareForms(car,
               {
                   .step =
                       [&](double) {
                         const uint32_t object = car.h->collision_object;
                         car.h->collision_object = 0;
                         CHECK_EQ(car_physics::VehicleUpdateAtRest(car.h, Frame() - 192), 0u,
                                  "no object: 0");
                         car.h->collision_object = object;
                       },
                   .record = [&](Recorder& r) { RecordRest(r, car); },
               },
               kRestTolerances);
}

// Moving (speed past 1), the throttle on, or the reverse pedal on: not at
// rest (cleared), and the still test's speed fails too.
TEST(vupdate_at_rest_moving_or_pedal) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareRest(car, {.speed = 5.0f, .at_rest = 1});
  CompareRest(car, {.throttle = 0.5f, .speed = 0.5f, .at_rest = 1});
  CompareRest(car, {.reverse_throttle = 0.5f, .speed = 0.5f, .at_rest = 1});
}

// Still with no contact (FirstContact 0: the contact test skipped): at rest
// by the still test when the speed a step regains is below 0.08 m/s a 1/60 s
// step (3 m/s/s: 0.05), not when past it (6 m/s/s: 0.1); delta's threshold
// the step's share, as its speed is. In neutral with the throttle on (the
// still test's "or gear 0"); not with no wheels down.
TEST(vupdate_at_rest_still_test) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareRest(car, {.accel = 3.0f});
  CompareRest(car, {.accel = 6.0f});
  CompareRest(car, {.throttle = 0.5f, .gear = 0, .accel = 3.0f});
  CompareRest(car, {.wheels_on_ground = 0, .accel = 3.0f});
}

// On a contact (flags 0x01000000 in FirstContact's mask), at 0.5 m/s (the
// still test fails): weak (1,000 N: 33 < 70 in the old world's units; delta
// divides its impulse by dt x 30 for the same), the center of mass above it
// along the ground's up: at rest; strong (3,000 N): not decided by it. The
// ground's up tilted so the contact behind the car is below it (up . the
// horizontal difference < 0): not at rest.
TEST(vupdate_at_rest_on_contact) {
  Car car = MakeCar();
  Settle(car, 0.5);
  const vl::Vector at = BodyPosition(car);
  {
    ScopedContact contact(car, 0x01000000u, {at.x, 0.0f, at.z, 1.0f});
    CompareRest(car, {.speed = 0.5f}, &contact, 1000.0f);
    CompareRest(car, {.speed = 0.5f}, &contact, 3000.0f);
  }
  {
    ScopedContact contact(car, 0x01000000u, {at.x - 1.0f, 0.0f, at.z, 1.0f});
    cp::SetHVec(car.h->ground_up_x, {-0.1f, 0.995f, 0.0f, 0.0f});
    CompareRest(car, {.speed = 0.5f}, &contact, 1000.0f);
    cp::SetHVec(car.h->ground_up_x, {0.1f, 0.995f, 0.0f, 0.0f});
    CompareRest(car, {.speed = 0.5f}, &contact, 1000.0f);
  }
  // A contact outside the mask (flags 0x00000001): FirstContact passes it.
  {
    ScopedContact contact(car, 0x00000001u, {at.x, 0.0f, at.z, 1.0f});
    CompareRest(car, {.speed = 0.5f}, &contact, 1000.0f);
  }
}

// --- UpdateAero ---

struct AeroSums {
  Sum body[3], front_y, rear_y;
  void Add(const Car& car, double dt) {
    const vl::Vector b = cp::HVec(car.h->body_accumulator_x);
    body[0].Add(double(b.x) * dt);
    body[1].Add(double(b.y) * dt);
    body[2].Add(double(b.z) * dt);
    front_y.Add(double(car.h->wheel_accumulators_0_y) * dt);
    rear_y.Add(double(car.h->wheel_accumulators_2_y) * dt);
  }
  void Record(Recorder& r) {
    r.Add("impulse.body.x", body[0].Take());
    r.Add("impulse.body.y", body[1].Take());
    r.Add("impulse.body.z", body[2].Take());
    r.Add("impulse.front.y", front_y.Take());
    r.Add("impulse.rear.y", rear_y.Take());
  }
};

void ClearAccumulators(Car& car) {
  const vl::Vector zero = {0.0f, 0.0f, 0.0f, 0.0f};
  cp::SetHVec(car.h->body_accumulator_x, zero);
  for (uint32_t w = 0; w < 4; w++) {
    cp::SetHVec(cp::HAt(car.h->wheel_accumulators_0_x, 16 * w), zero);
  }
}

struct AeroSetUp {
  float forward = 20.0f, side = 3.0f;  // the ground velocity's +384 and +392
  float rpm = 0.1f;
  float shake = 0.0f;
  int32_t count = 0;
};

void CompareAero(Car& car, const AeroSetUp& s, int spans = 1,
                 const std::vector<Split>& splits = StandardSplits(),
                 const char* file = __builtin_FILE(), int line = __builtin_LINE()) {
  car.h->ground_velocity_x = s.forward;
  car.h->ground_velocity_z = s.side;
  car.h->rpm = s.rpm;
  car.h->engine_shake = s.shake;
  car.h->engine_shake_count = s.count;
  AeroSums sums;
  CompareForms(
      car,
      {
          .step =
              [&](double dt) {
                ClearAccumulators(car);
                car_physics::VehicleUpdateAero(car.h);
                sums.Add(car, dt);
              },
          .record =
              [&](Recorder& r) {
                sums.Record(r);
                r.Add("shake", car.h->engine_shake);
                r.Add("count", double(car.h->engine_shake_count));
              },
          .spans = spans,
      },
      {{"impulse", 1e-7,
        "the drag and downforce from the velocity (held): x dt summed; the shake's push x 1 / "
        "the share over its step: the same impulse",
        1e-6},
       {"shake", 1e-6, "the phase + rpm x 5 once each whole 1/60 s step owed"},
       {"count", 0.0, "the same pushes counted"}},
      splits, file, line);
}

// Moving forward and right (both drags negated), the downforce on (forward
// past 0); the shake's phase not reaching 1 (rpm 0.1: +0.5 a step).
TEST(vupdate_aero_drag_downforce) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareAero(car, {});
}

// Moving backward and left: the drags not negated, no downforce.
TEST(vupdate_aero_backward_no_downforce) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareAero(car, {.forward = -10.0f, .side = -2.0f});
}

// The shake firing (rpm 0.25: the phase past 1 every step): count 0 (the
// push -12 x amount), count 2 (x 5), count 1 (no push), count 5 (no push,
// back to 0). Delta: the step that owes a whole 1/60 s runs it, its push x
// 1 / the share.
TEST(vupdate_aero_engine_shake) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareAero(car, {.rpm = 0.25f, .count = 0});
  CompareAero(car, {.rpm = 0.25f, .count = 2});
  CompareAero(car, {.rpm = 0.25f, .count = 1});
  CompareAero(car, {.rpm = 0.25f, .count = 5});
}

// The shake over 8 spans from count 0 (pushes at counts 0, 2, 4... the
// count running 0 .. 5): the same pushes and impulse.
TEST(vupdate_aero_engine_shake_spans) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareAero(car, {.rpm = 0.25f, .count = 0}, 8, {EvenSplit(2), EvenSplit(4)});
}

// --- ApplyForces ---

struct ForcesSetUp {
  uint32_t wheels_on_ground = 4;
  uint8_t upright = 0;  // +3132: 1 the in-air center of mass
  uint8_t tipped = 0;
  uint8_t at_rest = 0;
  float roll = 0.0f;
  vl::Vector angular = {0.0f, 0.0f, 0.0f, 0.0f};
  // At rest by default: the wheels' contact points (where the forces are
  // applied) are set by ProbeGround, which these cases don't run between
  // steps; a moving body would move away from them.
  vl::Vector velocity = {0.0f, 0.0f, 0.0f, 0.0f};
  float wheel_force = 1000.0f;  // each wheel's accumulator, forward
  float wheel_lift = 2900.0f;   // and up
  int32_t gear = 2;
  float throttle = 0.7f, reverse_throttle = 0.0f;
  bool aero = false;  // UpdateAero before (its drag and shake in the sums)
  float rpm = 0.1f;
};

void CompareForces(Car& car, const ForcesSetUp& s, std::vector<Tolerance> tolerances,
                   const std::vector<Split>& splits = StandardSplits(),
                   const char* file = __builtin_FILE(), int line = __builtin_LINE()) {
  if (s.roll != 0.0f) {
    Roll(car, s.roll);
  }
  SetVelocity(car, s.velocity.x, s.velocity.y, s.velocity.z);
  SetAngularVelocity(car, s.angular.x, s.angular.y, s.angular.z);
  cp::VehicleSyncFromBody(car.h, Frame() - 368);
  car.h->wheels_on_ground = s.wheels_on_ground;
  car.h->upright = s.upright;
  car.h->tipped = s.tipped;
  car.h->at_rest = s.at_rest;
  car.h->gear = s.gear;
  car.h->rpm = s.rpm;
  car.h->ground_velocity_x = s.velocity.x;
  car.h->engine_shake = 0.0f;
  car.h->engine_shake_count = 0;
  cp::SetHVec(car.h->ground_up_x, {0.0f, 1.0f, 0.0f, 0.0f});
  CompareForms(
      car,
      {
          .step =
              [&, s](double) {
                car.h->throttle = s.throttle;
                car.h->reverse_throttle = s.reverse_throttle;
                ClearAccumulators(car);
                for (uint32_t w = 0; w < 4; w++) {
                  cp::SetHVec(cp::HAt(car.h->wheel_accumulators_0_x, 16 * w),
                              {s.wheel_force, s.wheel_lift, 0.0f, 1.0f});
                }
                if (s.aero) {
                  car_physics::VehicleUpdateAero(car.h);
                }
                car_physics::VehicleApplyForces(car.h, Frame() - 352);
                // The step's next part: the vehicle's copies of the body
                // (its rows, which the tip test reads, the speed).
                cp::VehicleSyncFromBody(car.h, Frame() - 368);
                car.h->wheels_on_ground = s.wheels_on_ground;
              },
          .record =
              [&](Recorder& r) {
                AddVector(r, "velocity", BodyVelocity(car));
                AddVector(r, "angular", BodyAngularVelocity(car));
                AddVector(r, "position", BodyPosition(car));
                const vl::Vector q = BodyOrientation(car);
                AddVector(r, "orientation", q);
                r.Add("orientation.w", q.w);
                r.Add("u80", car.h->unknown_80);
                r.Add("u84", car.h->unknown_84);
                r.Add("upright", car.h->upright);
                r.Add("tipped", car.h->tipped);
                r.Add("flags", schema::RigidBody(car.body).flags() & 3u);
                AddVector(r, "body_force", cp::HVec(car.h->body_force_x));
              },
      },
      tolerances, splits, file, line);
}

// The tolerances of a car moving under constant forces (the body's
// semi-implicit Euler step: the velocity exact up to rounding, the position
// off by a x (T^2 - sum dt^2) / 2 <= |a| / 7200 m; the orientation the
// same in the angular terms).
std::vector<Tolerance> ConstantForceTolerances(double accel, double angular_accel) {
  return {
      {"velocity", 2e-5, "a constant force: v + a x the dt's sum, float rounding", 1e-6},
      {"angular", 2e-5, "a constant torque: w + the torque's / I x the dt's sum", 1e-6},
      {"position", accel / 7200.0 + 1e-5,
       "semi-implicit Euler: x is off by a x (T^2 - sum dt^2) / 2, at most |a| / 7200"},
      {"orientation", angular_accel / 7200.0 + 1e-6,
       "the orientation's step as the position's, in the angular terms"},
      {"u80", 1e-6, "from the summed force: no dt", 1e-5},
      {"u84", 1e-6, "from the summed force: no dt", 1e-5},
      {"upright", 0.0, "the same toggle"},
      {"tipped", 0.0, "the same test"},
      {"flags", 0.0, "the same tests"},
      {"body_force", 1e-3, "the wheels' force at its point: no dt (the body's turn moves "
                           "the points a little between steps)", 1e-5},
  };
}

// On the ground, upright, constant forward and lifting wheel forces: the
// sums, the body's integration over the step (velocity linear in dt,
// position second order), the flags (accelerating: a forward gear with the
// throttle past 0.5; on the ground). The center of mass's switch to the
// wheels-down one (+3132 set while on the ground).
TEST(vupdate_apply_forces_on_ground) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareForces(car, {}, ConstantForceTolerances(4.0, 0.5));
  CompareForces(car, {.upright = 1}, ConstantForceTolerances(4.0, 0.5));
}

// The flags' other arms: reverse with the reverse pedal (accelerating), a
// forward gear with the throttle at 0.5 (not), neutral.
TEST(vupdate_apply_forces_flags) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareForces(car, {.gear = -1, .throttle = 0.0f, .reverse_throttle = 0.8f},
                ConstantForceTolerances(4.0, 0.5));
  CompareForces(car, {.gear = -1, .throttle = 0.0f, .reverse_throttle = 0.2f},
                ConstantForceTolerances(4.0, 0.5));
  CompareForces(car, {.throttle = 0.5f}, ConstantForceTolerances(4.0, 0.5));
  CompareForces(car, {.gear = 0, .throttle = 0.9f}, ConstantForceTolerances(4.0, 0.5));
}

// At rest: the force's horizontal part cancelled (and +2464's x and z
// zeroed): the velocity's x and z kept.
TEST(vupdate_apply_forces_at_rest) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareForces(car, {.at_rest = 1, .velocity = {0.0f, 0.0f, 0.0f, 0.0f}},
                ConstantForceTolerances(2.0, 0.5));
}

// In the air, level (no wheel forces): the in-air center of mass (+3132
// clear: switched), tipped set (level: up . world up past 0.99), the other
// wheels then in the tipped arm with the tilt past 0.95 (nothing set).
// Already switched (+3132 set): no switch.
TEST(vupdate_apply_forces_airborne_level) {
  Car car = MakeCar();
  Settle(car, 0.5);
  Place(car, 0.0f, 5.0f, 0.0f);
  CompareForces(car, {.wheels_on_ground = 0, .wheel_force = 0.0f, .wheel_lift = 0.0f},
                ConstantForceTolerances(10.0, 0.1));
  CompareForces(car, {.wheels_on_ground = 0, .upright = 1, .wheel_force = 0.0f, .wheel_lift = 0.0f},
                ConstantForceTolerances(10.0, 0.1));
}

// The tip correction's tolerances: the angular velocity is set (not added
// to) from up x the ground's up each step, then the step's torque added
// (delta: / the share, so the original's 1/60 s spin). The set value reads
// the body's up at the step's start, which turns by ~w x dt between delta's
// steps: w ~0.9 rad/s, so up moves ~0.008 rad over the span's first half.
// A tolerance list with `with`'s entries replacing those of the same prefix.
std::vector<Tolerance> Replace(std::vector<Tolerance> t, const std::vector<Tolerance>& with) {
  for (const Tolerance& e : with) {
    std::erase_if(t, [&](const Tolerance& x) { return x.prefix == e.prefix; });
    t.push_back(e);
  }
  return t;
}

std::vector<Tolerance> TipTolerances() {
  return Replace(
      ConstantForceTolerances(10.0, 20.0),
      {{"angular", 0.02,
        "set from up x ground up at the last step's start: up turned by w x (1/60 - dt) since "
        "(~0.008 rad x |w| ~1)"},
      {"orientation", 0.005, "turned at the set w: the w's difference x the span"},
      {"position", 0.005, "semi-implicit Euler, a ~10 m/s/s fall: |a| / 7200 and the "
                          "center of mass's offset turned with the body"},
      {"velocity", 1e-3, "gravity and the wheels' forces, turned with the body"},
      {"body_force", 50.0, "the wheels' forces at points that turn with the body (~0.5 "
                           "degree between the forms' last steps)"}});
}

// On the ground but rolled 60 degrees (up . world up 0.5 < 0.9): the
// angular velocity set to up x the ground's up (Vec3::Cross), the torque
// then scaled by 1 / the share with delta time's step.
TEST(vupdate_apply_forces_tipped_on_ground) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareForces(car, {.roll = 1.0472f, .velocity = {0.0f, 0.0f, 0.0f, 0.0f}}, TipTolerances());
}

// In the air, not yet tipped, rolled 30 degrees (0.87 < 0.99): the same
// correction.
TEST(vupdate_apply_forces_tipped_in_air) {
  Car car = MakeCar();
  Settle(car, 0.5);
  Place(car, 0.0f, 5.0f, 0.0f);
  CompareForces(car, {.wheels_on_ground = 0, .roll = 0.5236f, .wheel_force = 0.0f,
                      .wheel_lift = 0.0f, .velocity = {0.0f, 0.0f, 0.0f, 0.0f}},
                TipTolerances());
}

// In the air and tipped, rolled 60 degrees (tilt 0.5 < 0.95): with no spin,
// up . (w x up) is 0 < the tilt: the angular velocity set to 0. Upside down
// past 90 degrees (tilt -0.5, not above 0): nothing set.
TEST(vupdate_apply_forces_tipped_flag_set) {
  Car car = MakeCar();
  Settle(car, 0.5);
  Place(car, 0.0f, 5.0f, 0.0f);
  CompareForces(car, {.wheels_on_ground = 0, .tipped = 1, .roll = 1.0472f, .wheel_force = 0.0f,
                      .wheel_lift = 0.0f, .velocity = {0.0f, 0.0f, 0.0f, 0.0f}},
                TipTolerances());
  Place(car, 0.0f, 5.0f, 0.0f);
  CompareForces(car, {.wheels_on_ground = 0, .tipped = 1, .roll = 2.0944f, .wheel_force = 0.0f,
                      .wheel_lift = 0.0f, .velocity = {0.0f, 0.0f, 0.0f, 0.0f}},
                TipTolerances());
}

// UpdateAero then ApplyForces with the shake firing (rpm 0.25): delta's
// pushing step scales the push by 1 / the share and ApplyForces takes the
// part above the 1/60 s step's push back out of the ground-frame sum, so
// +80 and +84 read the original's; the body's impulse the same. (+2464, the
// body's force before the body accumulator, is the next case's.)
TEST(vupdate_apply_forces_with_engine_shake) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareForces(car, {.aero = true, .rpm = 0.25f},
                Replace(ConstantForceTolerances(4.0, 2.0),
                        {{"body_force", 1e30, "compared in the next case"}}),
                {EvenSplit(2), EvenSplit(4)});
}

// +2464 (the body's force before the body accumulator, copied out each
// step) holds the shaking step's push x 1 / the share (the same impulse
// over a shorter step). ApplyForces takes the extra back out of the
// ground-frame sum (+368, read for +80/+84, which UpdateTorqueSplit reads
// each step) but not out of +2464, which nothing in src/ reads: a force
// snapshot, not a step dependence (first kept as one; a test mistake).
TEST(vupdate_apply_forces_shake_body_force) {
  Car car = MakeCar();
  Settle(car, 0.5);
  // +2464 is the body's force (a snapshot of the last step's, before the
  // accumulator), not an impulse: on the step that owes the shake its push
  // is x 1 / the share (the same impulse over the shorter step), so with n
  // even steps the last step's +2464 differs from the old step's by (n - 1)
  // pushes of ~459 N (the shake lands in the last step here). The body's
  // motion (the impulse) agrees, and nothing in src/ reads +2464.
  CompareForces(car, {.aero = true, .rpm = 0.25f},
                Replace(ConstantForceTolerances(4.0, 2.0),
                        {{"body_force", 1.4e3,
                          "a force snapshot: the shaking step's push x 1 / the share, up to 3 "
                          "extra pushes of ~459 N at 4 x 1/240 (the same impulse)"}}),
                {EvenSplit(2), EvenSplit(4)});
}

// --- The matrix helpers (not on the step's path: Matrix::CopyRows and the
// MultiplyTranslation forms) ---

// Matrix::CopyRows copies 64 bytes; MultiplyTranslation's forms give m x
// the translation (identity m: the translation's rows, the vector in row 3),
// from a guest address, a handle's vector, a host vector, and host
// matrices. No dt: checked against the expected words directly.
TEST(vupdate_matrix_helpers) {
  namespace mm = matrix_math;
  const uint32_t scratch = Frame() - 4096;  // 4 matrices and a vector, below the frame
  const uint32_t m = scratch, out = scratch + 64, copy = scratch + 128, vec = scratch + 192;
  const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  for (uint32_t i = 0; i < 16; i++) {
    guest::StoreFloat(m + 4 * i, identity[i]);
  }
  guest::StoreFloat(vec, 1.5f);
  guest::StoreFloat(vec + 4, -2.0f);
  guest::StoreFloat(vec + 8, 3.25f);
  auto check_translation = [&](uint32_t at, float x, float y, float z, const char* what) {
    CHECK_EQ_BITS(guest::LoadFloat(at + 48), x, std::string(what) + ": row 3 x");
    CHECK_EQ_BITS(guest::LoadFloat(at + 52), y, std::string(what) + ": row 3 y");
    CHECK_EQ_BITS(guest::LoadFloat(at + 56), z, std::string(what) + ": row 3 z");
    CHECK_EQ_BITS(guest::LoadFloat(at + 60), 1.0f, std::string(what) + ": row 3 w");
    CHECK_EQ_BITS(guest::LoadFloat(at + 0), 1.0f, std::string(what) + ": row 0 x");
  };
  car_physics::MatrixMultiplyTranslation(out, m, vec, Frame());
  check_translation(out, 1.5f, -2.0f, 3.25f, "from a guest vector");
  car_physics::MatrixCopyRows(copy, out);
  check_translation(copy, 1.5f, -2.0f, 3.25f, "CopyRows");
  car_physics::MatrixMultiplyTranslation(out, m, vl::Vector{4.0f, 5.0f, 6.0f, 0.0f}, Frame());
  check_translation(out, 4.0f, 5.0f, 6.0f, "from a host vector");
  // A vector in a host object (a car's body: its center of mass).
  Car car = MakeCar();
  const uint32_t com = car.body + cp::kBodyCenterOfMass;
  CHECK(memory::IsHandle(com), "the body's vector is a handle's");
  const vl::Vector c = BodyPosition(car);
  car_physics::MatrixMultiplyTranslation(out, m, com, Frame());
  check_translation(out, c.x, c.y, c.z, "from a handle's vector");
  // Host matrices.
  vl::Mat4 hm, ho;
  std::memcpy(&hm, identity, sizeof(hm));
  car_physics::MatrixMultiplyTranslation(ho, hm, vl::Vector{7.0f, 8.0f, 9.0f, 0.0f},
                                         car_physics::TranslationIds{out, m}, Frame());
  CHECK_EQ_BITS(ho.r[3].x, 7.0f, "host: row 3 x");
  CHECK_EQ_BITS(ho.r[3].z, 9.0f, "host: row 3 z");
  car_physics::MatrixMultiplyTranslation(out, hm, m, vl::Vector{-1.0f, 2.0f, -3.0f, 0.0f},
                                         Frame());
  check_translation(out, -1.0f, 2.0f, -3.0f, "host m, guest out");
}

}  // namespace
}  // namespace unit_tests
