// The game's time step and the main loop's pacing (docs/archived_docs/delta-time.md).
// The 30 Hz side (logic passes) is decided by an accumulator of real time;
// the frames between run render-only passes up to --max_fps. GetTimeDelta()
// is the step the current pass's simulation covers: 1/30 s exactly unless
// --delta_time. Main thread only, but SleepUntil and kTickPeriod.

#pragma once

#include <chrono>

namespace frame_pacing {

using Clock = std::chrono::steady_clock;
inline constexpr int kTicksPerSecond = 30;
inline constexpr Clock::duration kTickPeriod =
    std::chrono::duration_cast<Clock::duration>(std::chrono::seconds(1)) / kTicksPerSecond;

// The seconds the current pass's simulation step covers, set once at the
// pass's start: exactly 1.0f / 30 (the game's [0x820029EC], 0x3D088889)
// unless --delta_time, then the simulation time due since the last pass's:
// real time, but kept to the logic's (the ticks run x 1/30 plus the current
// tick's elapsed part), at most 1/15 s, and 0 when under 1/1000 s (banked
// for the next pass: no step this pass).
float GetTimeDelta();
// GetTimeDelta() x 30: exactly 1.0f unless --delta_time.
float GetTimeScale();
// Whether --delta_time is on.
bool DeltaTimeOn();

// Main thread, once a pass (FrameDriver::WaitForFrame): sleeps until the
// coming pass may start and returns whether it's a logic pass. In races: a
// logic pass once a tick is due, else a render-only pass at the next frame
// slot (--max_fps) if that comes first. In menus: always a logic pass, after
// waiting for the tick to be due, or at once with `skip_tick_wait`
// (--skip_intro, restarting the accumulator).
bool TimeStep_WaitForPass(bool in_race, bool skip_tick_wait);
// Main thread, right after: the coming pass starts. A logic pass takes its
// tick from the accumulator; GetTimeDelta's value is set; --log_fps.
void TimeStep_StartPass(bool logic_pass);
// --delta_time only (else nothing): the simulation's clock started again, for
// a replay's start and the race's countdown (frame_pacing::
// SimStep_ResetForReplay): the next pass is a logic pass, the clock counts
// from it, and the rest of the current pass takes 1/30 s.
void TimeStep_RestartForReplay();

// A precise sleep. Any thread.
void SleepUntil(Clock::time_point until);

}  // namespace frame_pacing
