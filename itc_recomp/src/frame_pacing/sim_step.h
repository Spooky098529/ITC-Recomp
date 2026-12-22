// Delta time's per-pass simulation step (docs/archived_docs/delta-time.md, step 2; only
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

// The number of equal steps a pass of `delta` seconds takes: one up to 15%
// over the original's 1/60 s (19.2 ms), so a frame slightly late doesn't cost
// two; else two, however long it is (the delta is at most 1/15 s,
// time_step.h), so slow frames don't pile steps up; none for a delta of 0
// (banked).
inline int SimStep_Count(double delta) {
  if (delta <= 0.0) {
    return 0;
  }
  return delta * 60.0 <= 1.15 ? 1 : 2;
}

// A logic pass starts (GameMessages_SetRenderOnlyPass): the notes cleared,
// so a render-only pass uses only what the latest logic pass ran.
void SimStep_OnLogicPassStart();
// The game mode changes (Modes::Tick, before the old mode is deleted): the
// notes cleared, so no render-only pass steps the old race's world.
void SimStep_OnModeChange();
// --delta_time only (else nothing): delta time's own per-race state put back
// to its start, the same in a race and in its replay, at RaceReplay::
// SaveStart (the race's countdown), RestoreStart (the replay's and the
// theater's start) and RestoreEnd, and at the replay's anchor
// (RaceStates::OnCountdown with flags 0x40). Cleared: the track collision's
// kept tick contacts and the pairs' owed solve time (the kept solve boxes
// are taken again with nothing owed), the world's shares, the latched input
// edges, every vehicle's DeltaStepState, these notes (the world, director
// and scene, the pass stepped, the camera passes, the time since the
// tick's steps); then the simulation's clock restarted
// (TimeStep_RestartForReplay).
void SimStep_ResetForReplay();

// RaceWorld::Tick ran its `steps` steps of `step_dt` on this logic pass
// (`world` the race world, its state machine); the current dispatcher noted.
void SimStep_NoteWorld(uint32_t world, int steps, double step_dt);
// The camera director's update ran on this logic pass.
void SimStep_NoteDirector(uint32_t director);
// RaceScene::Update ran on this logic pass.
void SimStep_NoteScene(uint32_t scene);

// GameMessages' dispatch, before delivering Draw on `dispatcher` (and,
// since step 3b, before a render-only pass's Update handlers, so the race
// overlays record after the step; once a pass either way): on a render-only
// pass in a simulating race, the pass's simulation steps, the camera's
// update (views 0, 1, 2 and 4), the camera passes set from the viewports
// and the pose's copy.
void SimStep_BeforeDraw(lifted::Regs& ctx, uint32_t dispatcher);

// On a render-only pass whose camera passes SimStep_BeforeDraw has set from
// the viewports after its steps, those passes (bit n: pass n; the race
// overlays then record with them instead of the logic pass's); else 0.
uint32_t SimStep_CurrentCameraPasses();
// How far into the next tick the simulation is: the simulated time since the
// latest logic pass's steps, in ticks (0 to 1). Meaningful on a render-only
// pass that stepped (SimStep_CurrentCameraPasses not 0).
double SimStep_TickFraction();
// The time the race simulation stepped on this pass, in seconds: a logic
// pass's RaceWorld::Tick steps, a render-only pass's steps (0 for a banked
// delta or a world out of state 7, a paused replay's cut entries' time).
// A pass that ran no race step (the front end, a paused race): the tick's
// 1/30 s on a logic pass, 0 on a render-only one. For what's stepped once
// a Draw (the interior accessory's swing, SceneModel::Update), so it moves
// with the cars and keeps the tick's pace outside races.
double SimStep_PassDelta();
// The time the race simulation stepped on this pass, in seconds, as
// SimStep_PassDelta, but 0 on a pass that ran no race step (the front end,
// a paused race, a logic pass before RaceWorld::Tick). For what's stepped
// once a race pass under --delta_time (the lights' red trails, ParticlesC).
double SimStep_RaceStepDelta();
// A count of the resets that empty what's stepped once a race pass (the
// red trails): SimStep_ResetForReplay (with --delta_time) and mode changes.
uint32_t SimStep_ResetEpoch();

}  // namespace frame_pacing
