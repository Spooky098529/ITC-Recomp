// Delta time's per-pass simulation step (docs/delta-time.md, step 2; only
// with --delta_time). In a race the simulation (the vehicles' physics steps,
// the collision world after each, RaceManager::RefreshVehicles), the race
// camera's own update and the pose's copy to the cars' draw blocks run on
// every main-loop pass, stepped by GetTimeDelta(); the rest of the race keeps
// the logic passes (the 30 Hz ticks).
//
// On a logic pass RaceWorld::Tick runs the pass's steps in place of its
// three simulation calls, and the camera and the copy run where they run
// today, after it in the same pass (the notes below say they ran). On a
// render-only pass SimStep_BeforeDraw runs the same steps, then the camera,
// then the copy, just before the race dispatcher's Draw, but only when the
// latest logic pass ran RaceWorld::Tick and the world is still in its state
// 7 (not paused, not ended, not loading).
//
// Main thread only.

#pragma once

#include <cstdint>

#include "guest.h"

namespace frame_pacing {

// The number of steps a pass of `delta` seconds takes, each at most 1/60 s
// (a jittery ~1/30 still gives 2); 0 for a delta of 0 (banked, no step).
int SimStep_Count(double delta);

// A logic pass starts (GameMessages_SetRenderOnlyPass): the notes cleared,
// so a render-only pass uses only what the latest logic pass ran.
void SimStep_OnLogicPassStart();
// The game mode changes (Modes::Tick, before the old mode is deleted): the
// notes cleared, so no render-only pass steps the old race's world.
void SimStep_OnModeChange();

// RaceWorld::Tick ran its `steps` steps of `step_dt` on this logic pass
// (`world` the race world, its state machine); the current dispatcher noted.
void SimStep_NoteWorld(uint32_t world, int steps, double step_dt);
// The camera director's update ran on this logic pass.
void SimStep_NoteDirector(uint32_t director);
// RaceScene::Update ran on this logic pass.
void SimStep_NoteScene(uint32_t scene);

// GameMessages' dispatch, before delivering Draw on `dispatcher`: on a
// render-only pass in a simulating race, the pass's simulation steps, the
// camera's update (views 0, 1, 2 and 4) and the pose's copy.
void SimStep_BeforeDraw(lifted::Regs& ctx, uint32_t dispatcher);

}  // namespace frame_pacing
