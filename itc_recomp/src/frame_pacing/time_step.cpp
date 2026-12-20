#include "time_step.h"

#include "base/flags.h"
#include "base/log.h"
#include "replays/replay_play.h"

#include <algorithm>
#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <timeapi.h>
#pragma comment(lib, "winmm")  // timeBeginPeriod
#endif

ITC_FLAG_INT32(max_fps, 0, "ITC", "Frame rate cap; 0 means unlimited");
ITC_FLAG_BOOL(log_fps, false, "ITC", "Log frames and game ticks per second");
ITC_FLAG_BOOL(delta_time, false, "ITC",
              "Experimental: the race simulation stepped by each frame's time (GetTimeDelta) "
              "instead of a fixed 1/30 s (docs/archived_docs/delta-time.md)");
ITC_FLAG_BOOL(smooth_delta, true, "ITC",
              "With --delta_time: each pass steps the simulation by the recent frames' "
              "average time plus a share of what it owes, so an uneven frame is spread over "
              "the next few instead of moving everything at once (docs/delta-time.md)");

ITC_FLAG_INT32(debug_stall_ms, 0, "ITC",
               "Testing: sleep this many ms in every --debug_stall_every'th pass (0: off), "
               "to reproduce a slow PC's uneven frames");
ITC_FLAG_INT32(debug_stall_every, 20, "ITC", "Testing: the passes between --debug_stall_ms's");

namespace frame_pacing {

namespace {

constexpr float kFixedDelta = 1.0f / 30.0f;  // 0x3D088889, as [0x820029EC]
// --delta_time: the simulation's time follows the logic's, not the wall
// clock's. Its clock reads the logic passes run times 1/30 plus how far into
// the current tick real time is (the accumulator, at most a tick), so it
// never gains on the ticks: uncapped, a delta under the floor is banked (0,
// carried to the next pass) rather than raised to it, and below 30 fps, when
// the accumulator drops the backlog, the simulation drops it too. Between
// two passes it advances at most two ticks, the ceiling.
constexpr double kMinDelta = 1.0 / 1000, kMaxDelta = 1.0 / 15;
Clock::duration g_logic_time{};  // logic passes run x kTickPeriod
Clock::duration g_sim_time{};    // what the deltas handed out add up to

// The accumulator: real time since the current tick's slot (when it was due,
// not when it ran), as of `g_acc_time`. A tick is due once it reaches
// kTickPeriod. Integer clock units, so it never drifts. Starting at one tick
// with g_acc_time at the epoch makes the first pass a logic pass, counted as
// late and a restart, as the old grid did.
Clock::duration g_acc = kTickPeriod;
Clock::time_point g_acc_time{};
Clock::time_point g_pass_start{};  // the last pass's start (after its sleep)
float g_delta = kFixedDelta, g_scale = 1.0f;

// --smooth_delta: the passes' recent interval (an exponential average of the
// real time between pass starts, each capped at kMaxDelta), and the share of
// what's owed beyond it a pass pays. A long frame's time then reaches the
// simulation over the next few passes (the owed part shrinks by about a
// quarter a pass) instead of all at once, and a late tick's catch-up the
// same way. The handed-out deltas never pass the clock's target, so the
// simulation still never gains on the ticks; what's owed beyond kMaxDelta is
// dropped, as without the flag.
constexpr double kSmoothAverage = 0.1, kSmoothCatchUp = 0.25;
double g_smooth_interval = 0.0;  // 0: no interval measured yet

double SmoothedDelta(double pending, Clock::time_point start) {
  if (g_pass_start != Clock::time_point{}) {
    const double interval = std::min(
        std::chrono::duration<double>(start - g_pass_start).count(), kMaxDelta);
    g_smooth_interval = g_smooth_interval == 0.0
                            ? interval
                            : g_smooth_interval + kSmoothAverage * (interval - g_smooth_interval);
  }
  if (g_smooth_interval == 0.0 || pending <= g_smooth_interval) {
    return pending;
  }
  return g_smooth_interval + kSmoothCatchUp * (pending - g_smooth_interval);
}

// For --log_fps.
Clock::time_point g_last_log{};
int g_frames = 0, g_ticks = 0, g_late = 0, g_restarts = 0;

void Accumulate(Clock::time_point now) {
  g_acc += now - g_acc_time;
  g_acc_time = now;
}

// When the next tick is due (the old grid's next tick).
Clock::time_point TickDue() {
  return g_acc_time + (kTickPeriod - g_acc);
}

// The frame cap's period (zero uncapped).
Clock::duration FramePeriod() {
  int max_fps = ITC_FLAG(max_fps);
  if (max_fps <= 0) {
    return Clock::duration::zero();
  }
  return std::chrono::duration_cast<Clock::duration>(std::chrono::seconds(1)) / max_fps;
}

void LogRates(Clock::time_point now) {
  if (!ITC_FLAG(log_fps)) {
    return;
  }
  if (now - g_last_log < std::chrono::seconds(1)) {
    return;
  }
  ITC_LOG_INFO("fps {} ticks/s {} (late {}, grid restarts {})", g_frames, g_ticks, g_late,
               g_restarts);
  g_last_log = now;
  g_frames = 0;
  g_ticks = 0;
  g_late = 0;
  g_restarts = 0;
}

#ifdef _WIN32
// Windows rounds sleeps up to the system timer (often 15.6 ms), far too
// coarse for a 144 fps cap. Sleep on a high-resolution waitable timer until
// a millisecond before, then spin the rest. Before Windows 10 1803 there's no
// high-resolution timer: a plain one with the system timer at 1 ms
// (timeBeginPeriod), sleeping until 2 ms before. Without it every wait was
// spun whole, a core taken from the game's threads (Windows 7, 2026-11-29).
HANDLE MakeTimer(bool& high_resolution) {
  HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                        TIMER_ALL_ACCESS);
  high_resolution = timer != nullptr;
  if (!timer) {
    static const bool period = [] {
      timeBeginPeriod(1);
      ITC_LOG_INFO("frame pacing: no high-resolution timer (before Windows 10 1803): the "
                   "system timer at 1 ms");
      return true;
    }();
    (void)period;
    timer = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
  }
  return timer;
}
#endif

}  // namespace

float GetTimeDelta() {
  return g_delta;
}

float GetTimeScale() {
  return g_scale;
}

bool DeltaTimeOn() {
  return ITC_FLAG(delta_time);
}

bool TimeStep_WaitForPass(bool in_race, bool skip_tick_wait) {
  if (ITC_FLAG(delta_time)) {
    // A replay's entries (replays/replay_play.h): the pass that just ran
    // recorded or its entries taken; while they drive, the coming pass is
    // the one the next entries due by real time make.
    replays::OnPassFinished();
    if (in_race && replays::Driving()) {
      return replays::WaitForDrivenPass(g_pass_start + FramePeriod());
    }
  }
  if (!in_race) {
    if (skip_tick_wait) {
      // Ticks released without waiting (--skip_intro): the tick due now, so
      // the accumulator doesn't run ahead of the clock.
      g_acc = kTickPeriod;
      g_acc_time = Clock::now();
    } else {
      SleepUntil(TickDue());
    }
    return true;
  }
  // A tick that's already due goes first. The frame slot below counts from
  // the last frame's start, so after a frame longer than the cap's period it
  // lies in the past and could otherwise win over an overdue tick: on slow
  // machines (the Steam Deck) that held ticks back a frame at a time, and the
  // game ran at half speed.
  Accumulate(Clock::now());
  if (g_acc >= kTickPeriod) {
    return true;
  }
  const Clock::time_point due = TickDue();
  const Clock::time_point next_frame = g_pass_start + FramePeriod();
  if (next_frame >= due) {
    SleepUntil(due);
    return true;
  }
  SleepUntil(next_frame);
  return false;
}

void TimeStep_StartPass(bool logic_pass) {
  // A pass a replay's entries drive keeps out of the accumulator (it starts
  // again when they stop driving).
  const bool driven = ITC_FLAG(delta_time) && replays::PassDriven();
  if (logic_pass && driven) {
    g_ticks++;
  }
  if (logic_pass && !driven) {
    Accumulate(Clock::now());
    // For --log_fps: ticks released more than a quarter of a tick late.
    if (g_acc - kTickPeriod > kTickPeriod / 4) {
      g_late++;
    }
    g_acc -= kTickPeriod;
    // Over a whole tick behind (a loading screen, say): the backlog dropped
    // (time the game lost) rather than ticks rushed to catch up.
    if (g_acc > kTickPeriod) {
      g_acc = Clock::duration::zero();
      g_restarts++;
    }
    g_ticks++;
  }
  const Clock::time_point start = Clock::now();
  if (ITC_FLAG(delta_time)) {
    if (!driven) {
      if (logic_pass) {
        g_logic_time += kTickPeriod;
      } else {
        Accumulate(start);
      }
      const Clock::duration target =
          g_logic_time + std::clamp(g_acc, Clock::duration::zero(), kTickPeriod);
      double pending = std::chrono::duration<double>(target - g_sim_time).count();
      if (ITC_FLAG(smooth_delta)) {
        // Owed beyond the ceiling: dropped (the race slows, as below 30 fps
        // without the flag), so what's carried stays under two ticks.
        if (pending > kMaxDelta) {
          g_sim_time = target - std::chrono::duration_cast<Clock::duration>(
                                    std::chrono::duration<double>(kMaxDelta));
          pending = std::chrono::duration<double>(target - g_sim_time).count();
        }
        const double delta = SmoothedDelta(pending, start);
        if (delta < kMinDelta) {
          g_delta = 0.0f;  // banked
        } else {
          g_delta = float(delta);
          g_sim_time += std::chrono::duration_cast<Clock::duration>(
              std::chrono::duration<double>(double(g_delta)));
          g_sim_time = std::min(g_sim_time, target);
        }
      } else if (pending < kMinDelta) {
        g_delta = 0.0f;  // banked (or, after a dropped backlog, nothing due)
      } else {
        g_delta = float(std::min(pending, kMaxDelta));
        g_sim_time = target;
      }
    }
    // Recorded, or (playing) the entries' delta in its place.
    g_delta = replays::OnPassStart(logic_pass, start, g_delta);
    g_scale = g_delta * 30.0f;
  } else {
    g_delta = kFixedDelta;
    g_scale = 1.0f;
  }
  g_pass_start = start;
  g_frames++;
  LogRates(start);
  static uint64_t stall_count = 0;
  if (ITC_FLAG(debug_stall_ms) > 0 && ITC_FLAG(debug_stall_every) > 0 &&
      ++stall_count % uint64_t(ITC_FLAG(debug_stall_every)) == 0) {
    std::this_thread::sleep_for(std::chrono::milliseconds(ITC_FLAG(debug_stall_ms)));
  }
}

void TimeStep_RestartForReplay() {
  if (!ITC_FLAG(delta_time)) {
    return;
  }
  // A tick due at once (as the accumulator's start), the simulation's clock
  // level with the logic's (nothing owed from before), and what's left of
  // this pass at the fixed step, whatever its own delta was: the race and its
  // replay reach this point on different passes of their own timing.
  g_acc = kTickPeriod;
  g_acc_time = Clock::now();
  g_sim_time = g_logic_time;
  g_smooth_interval = 0.0;
  g_delta = kFixedDelta;
  g_scale = 1.0f;
}

#ifdef _WIN32
void SleepUntil(Clock::time_point until) {
  thread_local bool high_resolution = false;
  thread_local HANDLE timer = MakeTimer(high_resolution);
  const auto kSpin = std::chrono::milliseconds(high_resolution ? 1 : 2);
  auto sleep = until - Clock::now() - kSpin;
  if (timer && sleep > Clock::duration::zero()) {
    LARGE_INTEGER due;
    // Relative, in 100 ns units.
    due.QuadPart = -std::chrono::duration_cast<std::chrono::nanoseconds>(sleep).count() / 100;
    // SetWaitableTimer, not ...Ex (Windows 7's): the same here, and on Vista.
    if (SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) {
      WaitForSingleObject(timer, INFINITE);
    }
  }
  while (Clock::now() < until) {
#if defined(ITC_COMPAT_CPU)
    // Windows' build for older CPUs (itc-compat): the rest given to any ready
    // thread instead of spun (4% of an Athlon II's main thread, 2026-11-29).
    SwitchToThread();
#else
    YieldProcessor();
#endif
  }
}
#else
void SleepUntil(Clock::time_point until) {
  std::this_thread::sleep_until(until);
}
#endif

}  // namespace frame_pacing
