// The unit tests' fixtures (docs/archived_docs/unit-tests.md, "The fixtures"): cars made
// from scratch in the memory the physics expects, their input records,
// setters for the state a case needs, whole steps in the old form and in
// delta time's, and snapshots to run the same start twice.
//
// A car is one of the seven vehicles (Vehicles::Create's block, slot 0 to
// 6), set up the way the game sets one up (Vehicle::SetUp's physics part):
// its car data record (vehicle +3376) filled from a CarSpec's raw values
// (the units Vehicle::SetupFromCar copies from a car's specs: degrees, rpm,
// the car's own torque curve) and finished by the game's own
// CarData::ConvertUnits and CarData::Derive, then Vehicle::SetUpPhysics
// (the rigid body, the box, the collision object in the world, the
// gearing). The spec's defaults are a plausible rear-drive coupe of about
// 1,300 kg, chosen so the car settles on its wheels and drives; they aren't
// any car of the game's.

#pragma once

#include "unit_tests/stubs.h"

#include "car_physics/step_scale.h"
#include "schema/ai_drivers.h"
#include "schema/car_physics.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace unit_tests {

// --- The car's spec (the raw values; see fixtures.cpp for each field's
// destination) ---

enum class Gearbox : uint8_t {
  kManual,     // gear_count > 1, the automatic byte (+2249) clear: shifts on requests
  kAutomatic,  // gear_count > 1, +2249 set: shifts by the speed's shift points
  kCvt,        // gear_count 1 (UpdateGearbox's one-gear path, the CVT's ratio +2288)
};

struct TireSpec {
  float radius = 0.31f;  // m
  float width = 0.21f;   // m
  float mass = 18.0f;    // kg, a wheel's
  // The magic formula's raw values (CarDataTireSource's s0 to s24: the
  // axle's tire_16 = 2 s0 / s4, tire_20 = s0 / s4^2, tire_24 = s8, tire_28
  // = s4, and the same of s16, s20, s24 at +32), the longitudinal then the
  // lateral.
  float long_peak = 1.0f, long_slip = 0.12f, long_shape = 1.0f;
  float lat_peak = 1.0f, lat_slip = 0.15f, lat_shape = 1.0f;
  // s44 to s56, the axle's +180 to +192: the tire wear's rate (x), the
  // grip lost to wear (y), the base grip with and without +2628's mix (z,
  // w: Vehicle::UpdateTireWear sets the axle's grip from them).
  float wear_rate = 1.0f, wear_loss = 0.5f, base_grip = 1.0f, base_grip_mixed = 1.0f;
  // s60 and s64, the axle's +140 and +144: their product the rated load
  // (UpdateTireGrip's load ratio and force limit); +144 alone scales the
  // lateral force for SetSteering's feedback.
  float rated_factor = 1.2f, rated_load = 4000.0f;
};

struct CarSpec {
  float mass = 1200.0f;  // the body's, kg (the wheels add 2 x each axle's tire mass)
  float wheelbase = 2.6f, front_track = 1.5f, rear_track = 1.5f;  // m
  float length = 4.4f, height = 1.3f, width = 1.75f;                // m (the aero's areas)
  // The inertia's factors (x roll, y yaw, z pitch): inertia = factor x the
  // total mass x 0.8 (CarData::Derive).
  float inertia_roll = 0.45f, inertia_yaw = 2.2f, inertia_pitch = 2.0f;
  // Added to the four wheel points' mean for the center of mass.
  float com_x = 0.0f, com_y = 0.25f, com_z = 0.0f;
  float front_height = 0.0f, rear_height = 0.0f;  // the axles' mount heights (+1736, +1756)
  float roll_center = 0.2f;                       // the axles' +256 (load transfer's heights)
  float camber_front = 0.0f, camber_rear = 0.0f;  // degrees (the axles' +204)
  float handbrake_time = 0.5f;  // s to full (+128, inverted by ConvertUnits)
  float reverse_time = 0.5f;    // s to full (+1264, inverted)
  float brake_split = 0.6f;     // +312, the front's share
  float front_brake = 1.0f, rear_brake = 1.0f;  // +132, +136
  float abs_front = 0.15f, abs_rear = 0.15f;    // +140, +144 (slip thresholds)
  float brake_heat_limit = 600.0f, brake_heat_start = 300.0f;  // +164, +168
  uint32_t drive_type = 1;           // 0 front, 1 rear, 2 all-wheel
  float front_torque_share = 0.0f;   // +180 (all-wheel's split)
  uint32_t axle_table_index = 0;     // into the image's table at 0x8260181C
  float steering_316 = 1.0f;         // raw (inverted by ConvertUnits with two scales)
  float steering_320 = 0.0f;         // raw; 0: the game's default (the float at 0x82002950)
  float max_steering_angle = 35.0f;  // degrees
  float steering_328 = 20.0f;        // the speed-sensitive steering's term (m/s)
  TireSpec front_tire, rear_tire;
  Gearbox gearbox = Gearbox::kManual;
  // Reverse, then the forward gears (gear_count = the forward gears + 1;
  // a CVT keeps one entry past reverse).
  std::vector<float> gear_ratios = {3.3f, 3.6f, 2.2f, 1.5f, 1.15f, 0.9f};
  float final_drive = 3.9f;
  float drivetrain_inertia = 0.02f;  // +1540 (x final drive^2: +2328)
  float gear_efficiency = 1.0f;      // +1544, with gear_table_3's 1.0s
  float shift_time = 0.25f;          // s, each gear's (+1632 on; rates their inverse)
  float max_rpm = 8000.0f, rev_limit = 7200.0f, idle_rpm = 900.0f;
  // +1420: the peak torque (N m), x the curve (Vehicle::EngineTorque); with
  // the curve's sum also the engine's inertia (x 0.00002, CarData::Derive).
  float torque = 200.0f;
  float displacement = 2000.0f;
  // +1552 (named engine_braking in the schema): the share of the torque at
  // full throttle (at most 1.0 after the tuning); +1556 the engine braking.
  float engine_braking = 1.0f, engine_braking_2 = 0.05f, engine_inertia_2 = 0.15f;
  bool turbo = false;
  bool blow_off = false;
  float boost_1612 = 0.5f, boost_1616 = 0.5f, boost_1620 = 1.2f, boost_1624 = 0.6f;
  float turbo_1608 = 0.0f;
  float front_spring = 4.0f, rear_spring = 4.0f;  // raw (x 9,800 at 0x82002960: N/m)
  float front_damping = 0.4f, rear_damping = 0.4f;  // x the critical damping
  float front_damping_2 = 0.4f, rear_damping_2 = 0.4f;
  float front_anti_roll = 5.0f, rear_anti_roll = 3.0f;
  float box_half_x = 2.2f, box_half_y = 0.6f, box_half_z = 0.85f;  // +1760 (the collision box)
  float box_offset_y = 0.5f;                                       // +1776's y
  float aero_front = 0.35f, aero_side = 0.9f;  // x width x height, x length x height
  float drag = 0.6f;                            // +1704 (-> +1808: the drag's factor)
  float downforce_front = 30.0f, downforce_rear = 30.0f;  // +1712, +1716 (x 0.00058)
  // The axles' (both): +120 the suspension's travel limit (m; past 0.8 of
  // it the spring is 21 times stiffer), +124 its droop (clamped by Derive
  // to the static deflection's negative), +148 the grip's factor, +48 the
  // camber's change with travel, +260 and +264 the differential's locking
  // with and without the throttle, +268 its preload.
  float travel_limit = 0.15f, droop = -0.1f, grip_factor = 1.0f, camber_gain = 0.0f;
  float lsd_on = 150.0f, lsd_off = 75.0f, lsd_preload = 30.0f;
  float load_transfer[3] = {0.5f, 0.5f, 0.5f};
  float torque_split_1832 = 0.0f;
  float front_mass_share = 0.5f, rear_mass_share = 0.5f;
  bool abs = true;           // the vehicle's byte +2386
  float nitrous = 0.0f;      // the vehicle's +2420 (the shots left; 0: none)
  float nitrous_factor = 1.0f;
  // The torque curve's 32 points over 0 to max_rpm (normalized: the peak
  // 1.0 exactly, which the tuning looks for).
  std::vector<float> torque_curve;  // empty: a smooth default
};

// --- A car ---

struct Car {
  uint32_t slot = 0;     // the vehicle's index, also its racer index (its input record's)
  uint32_t vehicle = 0;  // the vehicle's handle address
  uint32_t data = 0;     // its car data record's address (vehicle +3376)
  uint32_t body = 0;     // its rigid body's handle
  uint32_t input = 0;    // its input record's handle ([0x826C5B30 + 4 x slot])
  schema::VehicleData* h = nullptr;
  schema::CarDataData* cd = nullptr;
  schema::RigidBodyData* rb = nullptr;
  schema::CarInputData* in = nullptr;

  schema::VehicleWheelData* wheel(uint32_t w) const;
  schema::VehicleAxleData* front_axle() const;
  schema::VehicleAxleData* rear_axle() const;
};

// The car in `slot` from `spec`, placed at rest above the origin heading
// along +x (the wheels just touching the flat ground), input record
// cleared (kind 0, no pedals). Replaces a car already in the slot.
Car MakeCar(const CarSpec& spec = {}, uint32_t slot = 0);
// Every slot's physics destroyed (EndTest's).
void DestroyAllCars();

// Runs `seconds` of the original's fixed steps (the old form's whole step:
// FixedStep) with the input as it is, so the suspension settles.
void Settle(Car& car, double seconds = 1.0);

// --- Setters ---

// The body's position (its center of mass) and heading (a turn about +y,
// radians; 0 faces +x), the orientation otherwise level.
void Place(Car& car, float x, float y, float z, float heading = 0.0f);
// The body's velocity (m/s, world axes) and angular velocity (rad/s).
void SetVelocity(Car& car, float vx, float vy, float vz);
void SetAngularVelocity(Car& car, float wx, float wy, float wz);
// The velocity along the car's heading (its body x axis).
void SetForwardSpeed(Car& car, float speed);
// Every wheel's spin to roll at the car's forward speed (spin x radius).
void MatchWheelSpins(Car& car);
// The engine: rpm (and the spin behind it), gear (-1 reverse, 0 neutral, 1
// on), with the gear's values (Vehicle::SetGearValues).
void SetRpm(Car& car, float rpm);
void SetGear(Car& car, int32_t gear);

// --- Input records (schema::CarInput, 20 bytes) ---

enum class InputKind : uint8_t {
  kPad = 0,     // steering through Vehicle::SteerTowards
  kWheel = 1,   // a steering wheel's (sub_820B6170's steps)
  kAi = 2,      // an AI driver's (Vehicle::SetSteering)
  kNone = 3,    // no steering written
};
// CarInput's flag bits (vehicle.cpp's ApplyInput).
constexpr uint32_t kInputShiftUp = 0x1;
constexpr uint32_t kInputShiftDown = 0x2;
constexpr uint32_t kInputReverse = 0x200;
constexpr uint32_t kInputGearRequest = 0x2000;  // the automatic's request (+2286)
constexpr uint32_t kInputNitrous = 0x10000;
constexpr uint32_t kInputDigitalSteer = 0x02000000;  // the pad's full left and right
constexpr uint32_t kInputDigitalThrottle = 0x08000000;
constexpr uint32_t kInputDigitalBrake = 0x20000000;
constexpr uint32_t kInputDigitalHandbrake = 0x80000000;

struct InputSpec {
  InputKind kind = InputKind::kPad;
  float steering = 0.0f;   // -1 (left) to 1
  float throttle = 0.0f;   // 0 to 1
  float brake = 0.0f;      // 0 to 1
  float handbrake = 0.0f;  // 0 to 1
  uint32_t flags = 0;
  uint8_t steering_rate = 10, throttle_rate = 10, brake_rate = 10;  // rate bytes (signed, +10)
};
// The car's input record written (the pedals and steering as the
// controllers write them: x 32,767).
void SetInput(Car& car, const InputSpec& input);

// --- Steps ---

// The old form's whole step: Vehicle::Tick's step (ApplyInput with the
// fixed step, the edge flags cleared, Vehicle::PhysicsStep with the float
// at 0x82601838, UpdateTrackPositions), no DeltaStepScope.
void FixedStep(Car& car);
// Delta time's whole step: vehicle::VehicleSimStep with `dt` (its own
// DeltaStepScope, substep_dt = dt / 10, dt and 1/dt pinned back after).
void DeltaSimStep(Car& car, double dt);
// Vehicle::PhysicsStep alone with `dt` (as VehicleSimStep calls it: with
// substep_dt = dt / the count, put back after; inside a DeltaStepScope when
// one is open). No ApplyInput.
void PhysicsStep(Car& car, double dt);
// The fixed step's seconds (the float at 0x82601838) and substep's.
double FixedDt();
double FixedSubstepDt();

// --- Snapshots ---

// Everything a step touches for one car: the vehicle's struct (its wheels,
// axles, car data, track positions, status), its rigid body, its
// collision object (320 bytes in the world's block), its input record and
// its DeltaStepState (present or not).
struct Snapshot {
  std::vector<uint8_t> vehicle, body, object, input;
  std::optional<car_physics::DeltaStepState> delta;
};
Snapshot Take(const Car& car);
void Restore(Car& car, const Snapshot& s);

}  // namespace unit_tests
