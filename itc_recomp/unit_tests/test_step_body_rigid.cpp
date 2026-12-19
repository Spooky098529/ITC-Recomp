// rigid_body.cpp (and the accessors' AddForce, AddForceAt, AddTorqueAt):
// standalone bodies, in host memory (every body in play) and in the heap's
// guest memory (rigid_body.cpp's address way, kept for bodies outside host
// memory; none in play), each case run on both and the two ways checked to
// give the same bits, then the old form (one 1/60 s step) against delta
// time's (2 x 1/120, 4 x 1/240, 7 ms + 9.67 ms).
//
// The rigid body has no DeltaStep() branch: every rate is multiplied by the
// dt it's given (docs/archived_docs/delta-time.md's audit: "the rigid body (every rate x
// the dt it's given, no damping)"). So:
// - the momenta (force x dt, torque x dt) are linear in the step: exact up
//   to float rounding;
// - the position and the orientation follow semi-implicit Euler (moved by
//   the step's end velocity and spin): under a constant acceleration a a
//   span T cut into k steps moves a T^2 (k - 1) / (2 k) less than the one
//   step (at most a T^2 / 2);
// - damping, a factor (1 - c dt) a step, compounds: (1 - c T) against
//   (1 - c T / k)^k, which differ by ~c^2 T^2 (k - 1) / (2 k) of the
//   momentum;
// - the impulses and the effective mass have no dt: functions of the
//   body's state, the same bits at any step.

#include "unit_tests/fixtures_step_body.h"

#include "car_physics/float_ops.h"
#include "vehicle_accessors/vehicle_accessors.h"

#include <cmath>

namespace unit_tests {
namespace {

using namespace step_body;
namespace va = vehicle_accessors;

constexpr double kT = 1.0 / 60.0;

// A body at `position` (its center of mass), mass `mass`, gravity -9.8 (or
// none), at rest.
void SetUpBody(uint32_t body, const vl::Vector& position, double mass = 1200.0,
               bool gravity = true) {
  va::RigidBodySetMass(body, mass);
  const uint32_t g = PutVector(0, V(0.0f, gravity ? -9.8f : 0.0f, 0.0f));
  va::RigidBodySetGravity(body, g);
  const uint32_t inertia = PutVector(1, V(800.0f, 800.0f, 800.0f));
  cp::RigidBodySetInertia(body, inertia, Frame());
  cp::RigidBodySetCenterOfMassPosition(body, position, Frame());
  cp::RigidBodySetVelocity(body, V(0.0f, 0.0f, 0.0f), Frame());
  cp::RigidBodySetAngularVelocity(body, V(0.0f, 0.0f, 0.0f), Frame());
}

// The two ways give the same bits: the same steps on a host and a guest
// body.
void CheckWaysAgree(uint32_t host, uint32_t guest, const std::string& what) {
  Recorder a, b;
  RecordBody(a, host);
  RecordBody(b, guest);
  bool same = a.values().size() == b.values().size();
  for (size_t i = 0; same && i < a.values().size(); i++) {
    const double x = a.values()[i].value, y = b.values()[i].value;
    if (!(x == y || (std::isnan(x) && std::isnan(y)))) {
      Note(std::format("{}: {} host {:.9g} guest {:.9g}", what, a.values()[i].name, x, y));
      same = false;
    }
  }
  CHECK(same, what + ": the host and address ways give the same bits");
  CHECK_EQ_BITS(schema::RigidBody(host).effective_mass(), schema::RigidBody(guest).effective_mass(),
                what + ": the effective mass");
}

// Both bodies set up the same, a function run on each.
struct Pair {
  uint32_t host = HostBody();
  uint32_t guest = GuestBody();
  void Each(const std::function<void(uint32_t)>& f) const {
    f(host);
    f(guest);
  }
  ~Pair() { memory::Free(guest); }
};

const std::vector<Tolerance> kIntegrate = {
    {"body.position", 1.4e-3 + 1e-5, "Euler: a T^2 (k-1)/(2k) <= g T^2 / 2"},
    {"body.origin", 1.4e-3 + 1e-5, "Euler: the position's"},
    {"body.velocity", 1e-5, "linear in time; float rounding"},
    {"body.momentum", 1e-2, "linear in time; float rounding (x the mass)"},
    {"body.speed", 1e-5, "the velocity's"},
    {"body.spin", 1e-6, "no torque"},
    {"body.angular_momentum", 1e-4, "no torque"},
    {"body.orientation", 1e-6, "no turn"},
    {"body.force", 0.0, "cleared each step"},
    {"body.torque", 0.0, "cleared each step"},
};

// --- Integrate ---

TEST(step_body_rigid_integrate_free_fall) {
  Pair p;
  p.Each([](uint32_t b) {
    SetUpBody(b, V(0.0f, 10.0f, 0.0f));
    cp::RigidBodySetVelocity(b, V(5.0f, 2.0f, 0.0f), Frame());
  });
  const auto step = [&](uint32_t b) { return [b](double dt) { cp::RigidBodyIntegrate(b, dt, Frame()); }; };
  const auto record = [&](uint32_t b) { return [b](Recorder& r) { RecordBody(r, b); }; };
  p.Each([&](uint32_t b) {
    const Comparison c = CompareBodyForms(b, step(b), record(b), kIntegrate);
    NoteWorst(c);
  });
  // The drop's difference by the formula: at 4 x 1/240, g T^2 3/8 higher.
  const BodyBytes start = TakeBody(p.host);
  cp::RigidBodyIntegrate(p.host, kT, Frame());
  const double old_y = BodyVec(p.host, cp::kBodyCenterOfMass).y;
  CHECK_EQ(cp::RigidBodyIntegrate(p.host, 0.0, Frame()), p.host + cp::kBodyMatrix + 48,
           "r3: the body matrix's translation");
  RestoreBody(p.host, start);
  for (int i = 0; i < 4; i++) {
    cp::RigidBodyIntegrate(p.host, kT / 4.0, Frame());
  }
  const double four_y = BodyVec(p.host, cp::kBodyCenterOfMass).y;
  RestoreBody(p.host, start);
  const double g = double(-9.8f);
  CHECK_NEAR(four_y - old_y, -g * kT * kT * 3.0 / 8.0, 2e-6,
             "semi-implicit Euler: the drop at 4 x 1/240 is g T^2 3/8 less");
  // Both ways, the same steps.
  p.Each([](uint32_t b) {
    for (int i = 0; i < 3; i++) {
      cp::RigidBodyIntegrate(b, kT, Frame());
    }
  });
  CheckWaysAgree(p.host, p.guest, "free fall");
}

TEST(step_body_rigid_integrate_spin) {
  // A constant spin (no torque, no gravity), the inertia the same on every
  // axis (so the spin stays the angular momentum / I): rotations about one
  // axis compose exactly, so the orientation agrees to float rounding.
  Pair p;
  p.Each([](uint32_t b) {
    SetUpBody(b, V(0.0f, 0.0f, 0.0f), 1200.0, false);
    cp::RigidBodySetAngularVelocity(b, V(0.3f, 1.2f, -0.6f), Frame());
    cp::RigidBodySetVelocity(b, V(1.0f, 0.0f, 0.0f), Frame());
  });
  std::vector<Tolerance> t = kIntegrate;
  t[0] = {"body.position", 1e-6, "no acceleration: v T either way"};
  t[1] = {"body.origin", 1e-6, "the position's (the offset 0)"};
  t[5] = {"body.spin", 1e-6, "constant"};
  t[7] = {"body.orientation", 2e-6, "turns about one axis compose; float rounding"};
  p.Each([&](uint32_t b) {
    const Comparison c = CompareBodyForms(
        b, [b](double dt) { cp::RigidBodyIntegrate(b, dt, Frame()); },
        [b](Recorder& r) { RecordBody(r, b); }, t, StandardSplits(), 3);
    NoteWorst(c);
  });
  p.Each([](uint32_t b) { cp::RigidBodyIntegrate(b, kT, Frame()); });
  CheckWaysAgree(p.host, p.guest, "spin");
}

TEST(step_body_rigid_integrate_torque_and_force_at) {
  // A force at a point off the center (AddForceAt: a force and a torque)
  // added before each step, as ApplyForces does: the momenta are linear
  // (exact up to rounding); the orientation follows the spin's Euler (the
  // angular acceleration's alpha T^2 (k-1)/(2k) <= alpha T^2 / 2).
  Pair p;
  p.Each([](uint32_t b) { SetUpBody(b, V(0.0f, 1.0f, 0.0f)); });
  const vl::Vector force = V(2000.0f, 500.0f, -300.0f);
  const vl::Vector at = V(1.0f, 1.5f, 0.5f);
  // alpha = |(at - c) x F| / I: |(1, 0.5, 0.5) x F| ~ 2,000 N m / 800.
  const double alpha = 3.0;
  std::vector<Tolerance> t = kIntegrate;
  t[0] = {"body.position", 1.4e-3 + 2000.0 / 1200.0 * kT * kT / 2.0, "Euler: (g + F/m) T^2 / 2"};
  t[1] = {"body.origin", 1.4e-3 + 2000.0 / 1200.0 * kT * kT / 2.0 + alpha * kT * kT, "the position's, turned"};
  t[2] = {"body.velocity", 1e-5, "linear in time (the force constant)"};
  // The torque x dt is linear, but the torque's lever (the point, fixed in
  // the world, less the center of mass) moves with the body within the
  // span: by up to |F/m + g| T^2 / 2 = 1.4e-3 m, so the torque by up to
  // 1.4e-3 x 2,000 N = 2.9 N m, x T on the angular momentum (0.05), / I
  // (800) on the spin.
  t[5] = {"body.spin", 6e-5, "the torque's lever moves with the body within the span"};
  t[6] = {"body.angular_momentum", 0.05, "the torque's lever moves with the body within the span"};
  t[7] = {"body.orientation", alpha * kT * kT / 4.0 + 1e-6, "Euler: alpha T^2 / 2 of a half-angle"};
  p.Each([&](uint32_t b) {
    const Comparison c = CompareBodyForms(
        b,
        [&, b](double dt) {
          va::RigidBodyAddForceAt(b, force, at);
          cp::RigidBodyIntegrate(b, dt, Frame());
        },
        [b](Recorder& r) { RecordBody(r, b); }, t);
    NoteWorst(c);
  });
  // The accessors' other forms add the same: AddForceAt by addresses,
  // AddForce + AddTorqueAt (host and address forms).
  const BodyBytes start = TakeBody(p.host);
  va::RigidBodyAddForceAt(p.host, force, at);
  Recorder one;
  RecordBody(one, p.host);
  RestoreBody(p.host, start);
  va::RigidBodyAddForceAt(p.host, PutVector(2, force), PutVector(3, at));
  Recorder two;
  RecordBody(two, p.host);
  RestoreBody(p.host, start);
  va::RigidBodyAddForce(p.host, force);
  va::RigidBodyAddTorqueAt(p.host, force, at);
  Recorder three;
  RecordBody(three, p.host);
  RestoreBody(p.host, start);
  va::RigidBodyAddForce(p.host, PutVector(2, force));
  va::RigidBodyAddTorqueAt(p.host, PutVector(2, force), PutVector(3, at));
  va::RigidBodyAddTorqueAt(p.host, PutVector(2, V(0.0f, 0.0f, 0.0f)), at);
  Recorder four;
  RecordBody(four, p.host);
  RestoreBody(p.host, start);
  for (size_t i = 0; i < one.values().size(); i++) {
    CHECK_EQ_BITS(one.values()[i].value, two.values()[i].value, "AddForceAt's forms: " + one.values()[i].name);
    CHECK_EQ_BITS(one.values()[i].value, three.values()[i].value, "AddForce + AddTorqueAt: " + one.values()[i].name);
    CHECK_EQ_BITS(one.values()[i].value, four.values()[i].value, "the address forms: " + one.values()[i].name);
  }
  p.Each([&](uint32_t b) {
    for (int i = 0; i < 3; i++) {
      va::RigidBodyAddForceAt(b, force, at);
      cp::RigidBodyIntegrate(b, kT, Frame());
    }
  });
  CheckWaysAgree(p.host, p.guest, "force at a point");
}

TEST(step_body_rigid_integrate_damping) {
  // Angular and linear damping (0.5 and 0.8 a second; 0 for every body in
  // play: Reset clears them and nothing sets them): the momenta x (1 - c
  // dt) a step compound, (1 - c T/k)^k against (1 - c T): c^2 T^2
  // (k-1)/(2k) of the momentum, at most 0.64 x 2.8e-4 / 2 = 9e-5 of it.
  Pair p;
  p.Each([](uint32_t b) {
    SetUpBody(b, V(0.0f, 0.0f, 0.0f), 1200.0, false);
    schema::RigidBody(b).set_angular_damping(0.5f);
    schema::RigidBody(b).set_linear_damping(0.8f);
    cp::RigidBodySetVelocity(b, V(10.0f, 0.0f, 3.0f), Frame());
    cp::RigidBodySetAngularVelocity(b, V(0.0f, 2.0f, 0.0f), Frame());
  });
  const double c2 = 0.8 * 0.8 * kT * kT / 2.0;
  std::vector<Tolerance> t = kIntegrate;
  // The position: Euler under the damping's deceleration c v (8 m/s^2 at
  // 10 m/s): c v T^2 (k-1)/(2k) <= c v T^2 / 2 = 1.1e-3 m; the orientation
  // the same of the spin's (a half-angle: c w T^2 / 4 = 6.9e-5).
  t[0] = {"body.position", 1e-5 + 0.8 * 10.0 * kT * kT / 2.0, "Euler under the damping's deceleration"};
  t[1] = {"body.origin", 1e-5 + 0.8 * 10.0 * kT * kT / 2.0, "the position's"};
  t[2] = {"body.velocity", 1e-6, "damping compounds: c^2 T^2 (k-1)/(2k)", c2};
  t[3] = {"body.momentum", 1e-3, "damping compounds", c2};
  t[4] = {"body.speed", 1e-6, "damping compounds", c2};
  t[5] = {"body.spin", 1e-7, "angular damping compounds", c2};
  t[6] = {"body.angular_momentum", 1e-4, "angular damping compounds", c2};
  t[7] = {"body.orientation", 1e-6 + 0.5 * 2.0 * kT * kT / 4.0, "Euler under the angular damping (a half-angle)"};
  p.Each([&](uint32_t b) {
    const Comparison c = CompareBodyForms(
        b, [b](double dt) { cp::RigidBodyIntegrate(b, dt, Frame()); },
        [b](Recorder& r) { RecordBody(r, b); }, t);
    NoteWorst(c);
  });
  p.Each([](uint32_t b) { cp::RigidBodyIntegrate(b, kT, Frame()); });
  CheckWaysAgree(p.host, p.guest, "damping");
}

TEST(step_body_rigid_integrate_caps) {
  // The speed cap (+48) and spin cap (+112) below the body's: clamped each
  // step, so a span ends at the caps either way (the position moves at the
  // capped speed within each step: the same).
  Pair p;
  p.Each([](uint32_t b) {
    SetUpBody(b, V(0.0f, 0.0f, 0.0f), 1200.0, false);
    schema::RigidBody(b).set_speed_cap(5.0f);
    schema::RigidBody(b).set_spin_cap(1.0f);
    // Above the caps: set through the momenta (the setters clamp too).
    SetBodyVec(b, cp::kBodyMomentum, V(12000.0f, 0.0f, 0.0f));
    SetBodyVec(b, cp::kBodyAngularMomentum, V(0.0f, 2400.0f, 0.0f));
  });
  std::vector<Tolerance> t = kIntegrate;
  t[0] = {"body.position", 1e-6, "at the capped speed either way"};
  t[1] = {"body.origin", 1e-6, "the position's"};
  t[5] = {"body.spin", 1e-6, "capped"};
  t[7] = {"body.orientation", 1e-6, "at the capped spin either way"};
  p.Each([&](uint32_t b) {
    CompareBodyForms(b, [b](double dt) { cp::RigidBodyIntegrate(b, dt, Frame()); },
                     [b](Recorder& r) { RecordBody(r, b); }, t);
  });
  p.Each([](uint32_t b) { cp::RigidBodyIntegrate(b, kT, Frame()); });
  CHECK_NEAR(schema::RigidBody(p.host).speed(), 5.0, 1e-6, "speed capped");
  CHECK_NEAR(BodyVec(p.host, cp::kBodyAngularVelocity).y, 1.0, 1e-6, "spin capped");
  CheckWaysAgree(p.host, p.guest, "caps");
}

TEST(step_body_rigid_integrate_still_and_fixed) {
  // Still, no gravity: the speed 0 (UpdateVelocity's (1, 0, 0) direction),
  // no spin (no turn). Then fixed (+0 set): Integrate and ApplyImpulses do
  // nothing and return the body.
  Pair p;
  p.Each([](uint32_t b) { SetUpBody(b, V(1.0f, 2.0f, 3.0f), 1200.0, false); });
  p.Each([&](uint32_t b) {
    CompareBodyForms(b, [b](double dt) { cp::RigidBodyIntegrate(b, dt, Frame()); },
                     [b](Recorder& r) {
                       RecordBody(r, b);
                       RecordVec(r, "direction", BodyVec(b, cp::kBodyVelocityDirection));
                     },
                     {{"", 0.0, "nothing moves"}});
  });
  p.Each([](uint32_t b) { cp::RigidBodyIntegrate(b, kT, Frame()); });
  CHECK_EQ_BITS(BodyVec(p.host, cp::kBodyVelocityDirection).x, 1.0f, "still: the direction (1, 0, 0)");
  CheckWaysAgree(p.host, p.guest, "still");
  p.Each([](uint32_t b) {
    schema::RigidBody(b).set_fixed(1);
    cp::RigidBodySetVelocity(b, V(3.0f, 0.0f, 0.0f), Frame());
    SetBodyVec(b, cp::kBodyForce, V(100.0f, 0.0f, 0.0f));
  });
  p.Each([&](uint32_t b) {
    CompareBodyForms(b,
                     [b](double dt) {
                       CHECK_EQ(cp::RigidBodyIntegrate(b, dt, Frame()), b, "fixed: r3 the body");
                       CHECK_EQ(cp::RigidBodyApplyImpulses(b, dt, Frame()), b, "fixed: r3 the body");
                     },
                     [b](Recorder& r) { RecordBody(r, b); }, {{"", 0.0, "fixed: nothing moves"}});
  });
}

// --- ApplyImpulses ---

TEST(step_body_rigid_apply_impulses) {
  // The force and torque x dt into the momenta, no position: linear in
  // the step, exact up to float rounding.
  Pair p;
  p.Each([](uint32_t b) { SetUpBody(b, V(0.0f, 0.0f, 0.0f)); });
  const auto step = [](uint32_t b) {
    return [b](double dt) {
      va::RigidBodyAddForce(b, V(600.0f, -1200.0f, 30.0f));
      va::RigidBodyAddTorque(b, V(10.0f, 400.0f, -80.0f));
      cp::RigidBodyApplyImpulses(b, dt, Frame());
    };
  };
  std::vector<Tolerance> t = kIntegrate;
  t[0] = {"body.position", 0.0, "not moved by ApplyImpulses"};
  t[1] = {"body.origin", 0.0, "not moved"};
  t[5] = {"body.spin", 1e-6, "torque x dt: linear"};
  t[6] = {"body.angular_momentum", 1e-4, "torque x dt: linear"};
  t[7] = {"body.orientation", 0.0, "not turned"};
  p.Each([&](uint32_t b) {
    const Comparison c = CompareBodyForms(b, step(b), [b](Recorder& r) { RecordBody(r, b); }, t);
    NoteWorst(c);
  });
  p.Each([&](uint32_t b) {
    step(b)(kT);
    step(b)(kT);
  });
  CHECK_NEAR(BodyVec(p.host, cp::kBodyMomentum).x, 2.0 * 600.0 * kT, 1e-4, "momentum: force x dt twice");
  CheckWaysAgree(p.host, p.guest, "impulses");
}

// --- The setters ---

TEST(step_body_rigid_set_velocities) {
  // SetVelocity and SetAngularVelocity (host vectors and addresses): no
  // dt; the momenta from the velocity, then the update (capped).
  Pair p;
  p.Each([](uint32_t b) {
    SetUpBody(b, V(0.0f, 0.0f, 0.0f));
    const uint32_t q = PutVector(4, V(0.0f, 0.38268343f, 0.0f, 0.92387953f));
    cp::RigidBodySetOrientation(b, q, Frame());
    const uint32_t inertia = PutVector(1, V(500.0f, 1500.0f, 900.0f));
    cp::RigidBodySetInertia(b, inertia, Frame());
  });
  const auto set = [](uint32_t b) {
    return [b](double) {
      cp::RigidBodySetVelocity(b, PutVector(5, V(4.0f, -1.0f, 2.5f)), Frame());
      cp::RigidBodySetAngularVelocity(b, PutVector(6, V(0.2f, -0.7f, 1.1f)), Frame());
    };
  };
  p.Each([&](uint32_t b) {
    CompareBodyForms(b, set(b), [b](Recorder& r) { RecordBody(r, b); }, {{"", 0.0, "no dt: setters"}});
  });
  p.Each([&](uint32_t b) { set(b)(kT); });
  CheckWaysAgree(p.host, p.guest, "set by address");
  const vl::Vector w = BodyVec(p.host, cp::kBodyAngularVelocity);
  CHECK_NEAR(w.x, 0.2, 1e-5, "the spin set (back through the inertia)");
  CHECK_NEAR(w.z, 1.1, 1e-5, "the spin set");
  p.Each([](uint32_t b) {
    cp::RigidBodySetVelocity(b, V(-3.0f, 0.5f, 0.0f), Frame());
    cp::RigidBodySetAngularVelocity(b, V(0.0f, 0.4f, 0.0f), Frame());
  });
  CheckWaysAgree(p.host, p.guest, "set from host vectors");
}

TEST(step_body_rigid_set_position_and_orientation) {
  // The set-up's setters: SetPosition, SetOrientation and
  // SetCenterOfMassPosition by address (a host body's own words: the
  // address way on a host body too) and from host vectors, with an offset
  // center of mass.
  Pair p;
  p.Each([](uint32_t b) {
    SetUpBody(b, V(0.0f, 0.0f, 0.0f));
    va::RigidBodySetCenterOfMass(b, PutVector(7, V(0.1f, -0.2f, 0.3f)));
    cp::RigidBodySetOrientation(b, V(0.0f, 0.6f, 0.0f, 0.8f), Frame());
    cp::RigidBodySetPosition(b, PutVector(8, V(5.0f, 1.0f, -2.0f, 1.0f)), Frame());
    cp::RigidBodySetOrientation(b, PutVector(9, V(0.0f, 0.0f, 0.6f, 0.8f)), Frame());
    // The orientation from the body's own words (+80): not Apart, the
    // address way.
    cp::RigidBodySetOrientation(b, b + cp::kBodyOrientation, Frame());
    cp::RigidBodySetCenterOfMassPosition(b, PutVector(10, V(1.0f, 2.0f, 3.0f, 1.0f)), Frame());
    cp::RigidBodySetCenterOfMassPosition(b, b + cp::kBodyCenterOfMass, Frame());
    cp::RigidBodyUpdateOrigin(b, Frame());
    cp::RigidBodyUpdateOrientation(b, Frame());
    cp::RigidBodyUpdateVelocity(b, Frame());
    cp::RigidBodyUpdateAngularVelocity(b, Frame());
  });
  CheckWaysAgree(p.host, p.guest, "the set-up's setters");
  p.Each([&](uint32_t b) {
    CompareBodyForms(b, [b](double) { cp::RigidBodyUpdateOrigin(b, Frame()); },
                     [b](Recorder& r) { RecordBody(r, b); }, {{"", 0.0, "no dt: the origin from the matrix"}});
  });
  const vl::Vector q = BodyVec(p.host, cp::kBodyOrientation);
  CHECK_NEAR(q.z, 0.6, 1e-6, "the orientation set (normalized)");
  CHECK_NEAR(BodyVec(p.host, cp::kBodyCenterOfMass).y, 2.0, 1e-6, "the center of mass placed");
}

// --- The impulses ---

void ZeroFrameLeftovers() {
  // ContactImpulseWith's fixed-body term reads its frame's +80 and +96 as
  // they were: zeros here, so the cases repeat.
  for (uint32_t at = 80; at < 112; at += 4) {
    guest::StoreU32(Frame() + at, 0);
  }
}

TEST(step_body_rigid_contact_impulse) {
  // vn = -(the point's velocity . the normal): below 0 (separating)
  // returns 0; else the impulse vn / (1/m + ((I^-1 (r x n)) x r) . n), the
  // effective mass stored. No dt.
  Pair p;
  p.Each([](uint32_t b) {
    SetUpBody(b, V(0.0f, 0.5f, 0.0f));
    cp::RigidBodySetVelocity(b, V(2.0f, -3.0f, 0.0f), Frame());
    cp::RigidBodySetAngularVelocity(b, V(0.0f, 0.0f, 0.5f), Frame());
  });
  const uint32_t point = PutVector(11, V(1.0f, 0.0f, 0.5f, 1.0f));
  const uint32_t up = PutVector(12, V(0.0f, 1.0f, 0.0f));
  const uint32_t down = PutVector(13, V(0.0f, -1.0f, 0.0f));
  double impulse[2] = {}, apart[2] = {};
  uint32_t r3[2] = {}, r3_apart[2] = {};
  int i = 0;
  p.Each([&](uint32_t b) {
    CompareBodyForms(b,
                     [&, b](double) {
                       cp::RigidBodyContactImpulse(b, point, up, Frame(), nullptr);
                     },
                     [b, point, up](Recorder& r) {
                       uint32_t ignored = 0;
                       r.Add("impulse", cp::RigidBodyContactImpulse(b, point, up, Frame(), &ignored));
                       r.Add("effective_mass", schema::RigidBody(b).effective_mass());
                     },
                     {{"", 0.0, "no dt: the body's state"}});
    impulse[i] = cp::RigidBodyContactImpulse(b, point, up, Frame(), &r3[i]);
    apart[i] = cp::RigidBodyContactImpulse(b, point, down, Frame(), &r3_apart[i]);
    CHECK_EQ_BITS(cp::RigidBodyContactImpulse(b, point, down, Frame(), nullptr), 0.0,
                  "separating, no r3 asked: 0");
    i++;
  });
  CHECK(impulse[0] > 0.0, "approaching the ground: a positive impulse");
  CHECK_EQ_BITS(apart[0], 0.0, "separating: 0");
  CHECK_EQ_BITS(impulse[0], impulse[1], "the two ways' impulse");
  CHECK_EQ(r3[0], Frame() + 128, "r3: frame + 128 (approaching)");
  CHECK_EQ(r3_apart[0], Frame() + 112, "r3: frame + 112 (separating)");
  CHECK_EQ(r3[1], r3[0], "the address way's r3");
  CHECK_EQ(r3_apart[1], r3_apart[0], "the address way's r3 (separating)");
  CheckWaysAgree(p.host, p.guest, "contact impulse");
}

TEST(step_body_rigid_friction_impulse) {
  // out = the sliding direction across the normal x min(f1 x f2, the
  // impulse along it); zeros when still or sliding only along the normal.
  // No dt.
  Pair p;
  p.Each([](uint32_t b) { SetUpBody(b, V(0.0f, 0.5f, 0.0f)); });
  const uint32_t point = PutVector(11, V(0.5f, 0.0f, 0.2f, 1.0f));
  const uint32_t up = PutVector(12, V(0.0f, 1.0f, 0.0f));
  const uint32_t out_host = Scratch(14), out_guest = Scratch(15);
  struct Case {
    vl::Vector velocity;
    double f1, f2;
    const char* what;
  };
  for (const Case& k : {Case{V(0.0f, 0.0f, 0.0f), 1.0, 1.0, "still: zeros"},
                        Case{V(0.0f, -2.0f, 0.0f), 1.0, 1.0, "along the normal only: zeros"},
                        Case{V(3.0f, -1.0f, 1.0f), 0.5, 100.0, "sliding, the limit f1 f2 smaller"},
                        Case{V(3.0f, -1.0f, 1.0f), 1e6, 1e6, "sliding, the impulse smaller"}}) {
    p.Each([&](uint32_t b) {
      cp::RigidBodySetVelocity(b, k.velocity, Frame());
      cp::RigidBodySetAngularVelocity(b, V(0.0f, 0.0f, 0.0f), Frame());
      CompareBodyForms(b,
                       [&, b](double) {
                         cp::RigidBodyFrictionImpulse(out_host, b, point, up, k.f1, k.f2, Frame());
                       },
                       [&, b](Recorder& r) {
                         RecordVec(r, "out", GetVector(out_host));
                         RecordBody(r, b);
                       },
                       {{"", 0.0, std::string("no dt: ") + k.what}});
    });
    vl::StoreVector(out_host, V(9.0f, 9.0f, 9.0f, 9.0f));
    vl::StoreVector(out_guest, V(9.0f, 9.0f, 9.0f, 9.0f));
    cp::RigidBodyFrictionImpulse(out_host, p.host, point, up, k.f1, k.f2, Frame());
    cp::RigidBodyFrictionImpulse(out_guest, p.guest, point, up, k.f1, k.f2, Frame());
    const vl::Vector a = GetVector(out_host), b = GetVector(out_guest);
    CHECK(a.x == b.x && a.y == b.y && a.z == b.z && a.w == b.w,
          std::string(k.what) + ": the two ways' result");
    Note(std::format("{}: ({}, {}, {})", k.what, a.x, a.y, a.z));
    if (k.velocity.x == 0.0f) {
      CHECK(a.x == 0.0f && a.y == 0.0f && a.z == 0.0f, std::string(k.what) + ": zeros");
    } else {
      CHECK(a.x < 0.0f, std::string(k.what) + ": against the slide");
    }
    if (k.f1 == 0.5) {
      CHECK_NEAR(std::sqrt(a.x * a.x + a.z * a.z), 50.0, 1e-3, std::string(k.what) + ": |out| = f1 f2");
    }
  }
}

TEST(step_body_rigid_contact_impulse_with) {
  // Two bodies' contact: separating (vn <= 0: 0), approaching with neither
  // fixed, a fixed, b fixed; host pairs (the host way) and guest pairs
  // (the address way). No dt.
  Pair a, b;
  const auto setup = [](uint32_t body, float x, float vx) {
    SetUpBody(body, V(x, 0.5f, 0.0f));
    cp::RigidBodySetVelocity(body, V(vx, 0.0f, 0.0f), Frame());
    cp::RigidBodySetAngularVelocity(body, V(0.0f, 0.3f, 0.0f), Frame());
  };
  setup(a.host, 0.0f, 5.0f);
  setup(a.guest, 0.0f, 5.0f);
  setup(b.host, 2.0f, -1.0f);
  setup(b.guest, 2.0f, -1.0f);
  const uint32_t point = PutVector(11, V(1.0f, 0.6f, 0.1f, 1.0f));
  const uint32_t toward_a = PutVector(12, V(-1.0f, 0.0f, 0.0f));
  const uint32_t toward_b = PutVector(13, V(1.0f, 0.0f, 0.0f));
  struct Result {
    double f1 = 0.0;
    uint32_t r3 = 0;
    float k = 0.0f;
  };
  const auto with = [&](uint32_t x, uint32_t y, uint32_t normal) {
    ZeroFrameLeftovers();
    Result r;
    CHECK(cp::RigidBodyContactImpulseWith(x, point, normal, y, Frame(), &r.f1, &r.r3), "native");
    r.k = schema::RigidBody(x).effective_mass();
    return r;
  };
  for (int fixed = 0; fixed < 3; fixed++) {
    for (uint32_t body : {a.host, a.guest}) {
      schema::RigidBody(body).set_fixed(fixed == 1 ? 1 : 0);
    }
    for (uint32_t body : {b.host, b.guest}) {
      schema::RigidBody(body).set_fixed(fixed == 2 ? 1 : 0);
    }
    const char* what = fixed == 0 ? "neither fixed" : fixed == 1 ? "a fixed" : "b fixed";
    for (uint32_t normal : {toward_a, toward_b}) {
      const Result h = with(a.host, b.host, normal);
      const Result g = with(a.guest, b.guest, normal);
      const Result m = with(a.host, b.guest, normal);
      CHECK_EQ_BITS(h.f1, g.f1, std::format("{}: the two ways' impulse", what));
      CHECK_EQ_BITS(h.f1, m.f1, std::format("{}: a host and a guest body (the address way)", what));
      CHECK_EQ(h.r3 - Frame(), g.r3 - Frame(), std::format("{}: r3", what));
      CHECK_EQ_BITS(h.k, g.k, std::format("{}: the effective mass", what));
      Note(std::format("{} normal {}: impulse {} r3 +{}", what, normal == toward_a ? "-x" : "+x", h.f1,
                       h.r3 - Frame()));
      if (normal == toward_b) {
        CHECK_EQ_BITS(h.f1, 0.0, std::format("{}: separating along +x: 0", what));
        CHECK_EQ(h.r3, Frame() + 160, std::format("{}: separating: r3 frame + 160", what));
      } else {
        CHECK(h.f1 > 0.0, std::format("{}: approaching: a positive impulse", what));
        CHECK_EQ(h.r3, Frame() + 80, std::format("{}: r3 frame + 80", what));
      }
      CompareBodyForms(a.host, [&](double) { with(a.host, b.host, normal); },
                       [&](Recorder& r) { r.Add("impulse", with(a.host, b.host, normal).f1); },
                       {{"", 0.0, "no dt: the bodies' state"}});
    }
  }
}

TEST(step_body_rigid_effective_mass_at) {
  // The set-up's (the car data's axles): for each world axis e, 1 / (e .
  // (e / m + ((r x e) I^-1) x r)). No dt; the address way for every body.
  Pair p;
  p.Each([](uint32_t b) { SetUpBody(b, V(0.0f, 0.0f, 0.0f), 1000.0); });
  const uint32_t point = PutVector(11, V(1.0f, 0.0f, 0.0f, 1.0f));
  double dot[2] = {};
  vl::Vector out[2];
  int i = 0;
  p.Each([&](uint32_t b) {
    const uint32_t at = Scratch(14 + uint32_t(i));
    CompareBodyForms(b, [&, b](double) { cp::RigidBodyEffectiveMassAt(b, at, point, Frame()); },
                     [&](Recorder& r) { RecordVec(r, "out", GetVector(at)); },
                     {{"", 0.0, "no dt: the body's state"}});
    dot[i] = cp::RigidBodyEffectiveMassAt(b, at, point, Frame());
    out[i] = GetVector(at);
    i++;
  });
  // r = (1, 0, 0), I = 800 on each axis: x: m = 1000; y and z: 1 / (1/1000
  // + 1/800).
  CHECK_NEAR(out[0].x, 1000.0, 1e-2, "along r: the mass");
  CHECK_NEAR(out[0].y, 1.0 / (1.0 / 1000.0 + 1.0 / 800.0), 1e-2, "across r: with the inertia's share");
  CHECK_NEAR(out[0].z, 1.0 / (1.0 / 1000.0 + 1.0 / 800.0), 1e-2, "across r");
  CHECK_EQ_BITS(dot[0], dot[1], "the two bodies' returned dot");
  CHECK(out[0].x == out[1].x && out[0].y == out[1].y && out[0].z == out[1].z, "host and guest agree");
}

}  // namespace
}  // namespace unit_tests
