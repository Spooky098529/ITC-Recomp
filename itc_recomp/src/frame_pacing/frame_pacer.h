// Decides when the render thread draws frames and when game logic may tick.
//
// Game logic advances a fixed 1/30 s per tick (see docs/frame-interpolation.md), so
// ticks are released on a steady 30 Hz clock. Between ticks the renderer
// draws as many frames as the frame cap allows. Pure host code: it knows
// nothing about guest state.

#pragma once

#include <atomic>
#include <chrono>

namespace frame_pacing {

class FramePacer {
 public:
  using Clock = std::chrono::steady_clock;

  static constexpr int kTicksPerSecond = 30;
  static constexpr Clock::duration kTickPeriod =
      std::chrono::duration_cast<Clock::duration>(std::chrono::seconds(1)) / kTicksPerSecond;

  // Call just before drawing a frame.
  void OnFrameStarted();

  // Sleeps until the next frame may start, honoring the frame cap.
  // Returns false instead if the next tick is due first.
  bool WaitForNextFrame();

  // Sleeps until the next tick is due.
  void WaitForNextTick();

  // Restarts the 30 Hz grid from now, for ticks released without waiting
  // (--skip_intro), so the grid doesn't run ahead of the clock.
  void RestartTickGrid() { next_tick_ = Clock::now(); }

  // Call when releasing game logic for its next tick. Schedules the tick
  // after it.
  void OnTickReleased();

  // How far the current moment is between the last tick and the next, from
  // 0 to 1. For interpolation.
  float TickProgress() const;
  // Main thread: the current tick's time on the 30 Hz grid (when it was
  // due, not when it ran).
  Clock::time_point TickGridTime() const { return next_tick_ - kTickPeriod; }

  // The tick replay (docs/tick-replay.md): the frame cap's period (zero
  // uncapped), a precise sleep, and a frame drawn by the render thread alone
  // (counted for --log_fps). Any thread.
  Clock::duration FramePeriod() const;
  static void SleepUntil(Clock::time_point until);
  void OnRenderThreadFrame() { render_thread_frames_.fetch_add(1, std::memory_order_relaxed); }

 private:
  std::atomic<int> render_thread_frames_{0};

  Clock::time_point next_tick_{};
  Clock::time_point last_tick_{};
  Clock::time_point last_frame_{};

  // For --log_fps.
  void LogRates(Clock::time_point now);
  Clock::time_point last_log_{};
  int frames_since_log_ = 0;
  int ticks_since_log_ = 0;
  int late_ticks_since_log_ = 0;
  int dropped_ticks_since_log_ = 0;
};

FramePacer& GetFramePacer();

// --tick_replay=on (renderer_hooks.cpp): after FrameDriver::StartFrame has
// handed the render thread the list just recorded, the wait for the tick
// the coming pass runs (main thread, from the tick handlers' hook).
void Renderer_AfterStartFrame();
// --tick_replay=on: the frames the last tick was shown in (its own and its
// in-between frames; 1 until there are any). Any thread.
int Renderer_FramesPerTick();

}  // namespace frame_pacing
