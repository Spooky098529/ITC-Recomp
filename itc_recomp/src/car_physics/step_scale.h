// Delta time's step scale for the car physics (docs/archived_docs/delta-time.md, step
// 3a). The physics step is 1/60 s (10 substeps of 1/600) with the fixed
// step; with --delta_time, vehicle::VehicleSimStep steps it by delta / n
// instead and opens a DeltaStepScope around the step. Inside it, the values
// the game changes by a fixed amount a step (no dt in them) scale with the
// step: StepScale() = dt x 60 a physics step, SubstepScale() = substep_dt x
// 600 a substep. Outside a scope (the flag off, and the fixed-step runs with
// it on: Settle, the placement steps) DeltaStep() is false and every caller
// keeps the original's constants and arithmetic, bit for bit. Main thread
// only.

#pragma once

#include "schema/car_physics.h"

#include <cmath>
#include <unordered_map>

namespace car_physics {

inline bool g_delta_step = false;

// Whether the current physics step is one of delta time's (the scaled
// conversions apply).
inline bool DeltaStep() {
  return g_delta_step;
}

// Opened by VehicleSimStep around the physics step (--delta_time only).
class DeltaStepScope {
 public:
  DeltaStepScope() : was_(g_delta_step) { g_delta_step = true; }
  ~DeltaStepScope() { g_delta_step = was_; }
  DeltaStepScope(const DeltaStepScope&) = delete;
  DeltaStepScope& operator=(const DeltaStepScope&) = delete;

 private:
  bool was_;
};

// The collision world's update as a share of the original's (once a tick,
// 1/30 s): the step's dt x 30, set by track_collision's
// TrackCollisionWorldStep (--delta_time only) before each update it runs,
// inside a DeltaStepScope. Read only under DeltaStep() by the world's
// conversions (SolvePairs' push-out share, the wall query's move
// allowances); h->dt and StepScale() don't apply there (dt is pinned back
// to 1/60 after the vehicle step).
inline double g_world_share = 1.0;

// The car-to-car pairs' solve (CollisionWorld::SolvePairs, with the pairs'
// end-of-update push) runs once per 1/30 s of game time with delta time's
// world updates, as the original's once-a-tick update solved them: a crash
// settles over the solves (each takes a share of the closing speed), so a
// solve after every step settled it 2x to 33x faster and summed the tick's
// crash strengths. The ground and the walls still respond every update.
// The tick shares owed since the last solve (CollisionWorldUpdate, under
// DeltaStep() only); dropped on a mode change.
inline double g_world_pairs_owed = 0.0;
// The share SolvePairs' push-out conversion takes: the solve's owed share
// (~1.0) while CollisionWorldUpdate runs it, else the update's own.
inline double g_pairs_share = 1.0;

// The step in 1/60 s units (BeginStep's dt x 60; 1.0 for a 1/60 step). Above
// 1 where a pass takes few long steps (SimStep_Count): to 1.15 in one step,
// to 2 after a hitch (two steps of the delta's cap, 1/15 s). Unit tests:
// test_long_steps.cpp, to 4.
inline double StepScale(const schema::VehicleData* h) {
  return double(h->dt) * 60.0;
}
// The substep in 1/600 s units (substep_dt x 600).
inline double SubstepScale(const schema::VehicleData* h) {
  return double(h->substep_dt) * 600.0;
}
// A factor `k` kept a step, raised to the step's share: pow(k, scale).
inline double PerStep(double k, double scale) {
  return std::pow(k, scale);
}

// What the scaled conversions keep beside the vehicle's own fields, which
// keep the original's types (the replay snapshots copy them):
// - traction: TractionControl's counter as a float (the field holds its
//   whole part; when the field no longer matches, as after a snapshot's
//   restore, it's taken from the field again).
// - shake_steps: UpdateAero's engine shake, the 1/60 s steps owed: the
//   original's per-step shake runs once each whole step.
struct DeltaStepState {
  float traction = 0.0f;
  float shake_steps = 0.0f;
  // UpdateAero's engine shake: the push added above the 1/60 s step's this
  // step (ApplyForces takes it back out of the ground-frame sum for
  // +80/+84).
  float shake_extra = 0.0f;
  // ApplyForces' tip correction: the 1/60 s window's time so far and the
  // angular momentum the torques built in it (world axes), carried over
  // the window's steps while the spin is set.
  float tip_window = 0.0f;
  float tip_built[3] = {0.0f, 0.0f, 0.0f};
};
// Kept by the vehicle's address; Vehicle::DestroyPhysics erases its entry,
// so a vehicle made later at that address starts from nothing.
inline std::unordered_map<const schema::VehicleData*, DeltaStepState>& DeltaStepStates() {
  static std::unordered_map<const schema::VehicleData*, DeltaStepState> states;
  return states;
}
inline DeltaStepState& DeltaStepStateOf(const schema::VehicleData* h) {
  return DeltaStepStates()[h];
}
inline void EraseDeltaStepState(const schema::VehicleData* h) {
  DeltaStepStates().erase(h);
}

}  // namespace car_physics
