// The step harness (--step_harness, docs/archived_docs/delta-time.md "The step harness"):
// the race's simulation stepped the original way (two physics steps of 1/60
// a tick, the collision world once with 1/30) and delta time's way (n steps
// of any length, the world after each) from the same state, inside one tick
// of RaceWorld::Tick, and the results compared. Every run starts from a raw
// copy of the simulation's state (the vehicles, their bodies and boxes, the
// collision world, the input records, a few .data words and statics) and the
// copy is put back after the last one, so the game's own tick then runs as
// if nothing had happened. Needs --delta_time=false. Main thread only.

#pragma once

#include "vehicle/vehicle.h"

#include <cstdint>
#include <functional>

namespace debug {

// Whether --step_harness names anything (the hook's only cost with it off).
bool StepHarnessWanted();

// RaceWorld::Tick's simulation calls, as closures over its frame and calls
// (race_world/race_stream.cpp):
// - vehicles_tick: RaceManager::TickVehicles (each racer's Vehicle::Tick).
// - vehicles_snapshot, vehicles_sim_step(dt), vehicles_status: delta time's
//   split of it (TickVehiclesSnapshot, SimStepVehicles, TickVehiclesStatus).
// - world_tick: TrackCollision::Tick (the world once with 1/30, the flags).
// - world_step(dt): TrackCollisionWorldStep (one update of `dt`).
// - refresh: RaceManager::RefreshVehicles.
// - tick_call: Vehicle::Tick's guest call (the physics step's and
//   SteerTowards' originals where their plain C++ refuses).
// `frame`: RaceWorld::Tick's.
struct StepHarnessCalls {
  uint32_t world = 0;
  uint32_t frame = 0;
  std::function<void()> vehicles_tick;
  std::function<void()> vehicles_snapshot;
  std::function<void(double dt)> vehicles_sim_step;
  std::function<void()> vehicles_status;
  std::function<void()> world_tick;
  std::function<void(double dt)> world_step;
  std::function<void()> refresh;
  vehicle::GuestCall tick_call;
};

// From RaceWorld::Tick on a logic pass, after the AI drivers' update and
// before the tick's simulation: runs the harness when the tick is one
// --step_harness_ticks names, and leaves the state as it found it.
void StepHarness_OnWorldTick(const StepHarnessCalls& calls);

}  // namespace debug
