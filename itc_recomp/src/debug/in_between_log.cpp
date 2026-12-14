#include "debug/in_between_log.h"

#include <algorithm>
#include <chrono>

#include "base/flags.h"
#include "base/log.h"

ITC_FLAG_BOOL(log_in_between_frames, false, "ITC",
              "With --tick_replay=on in a race, log each second the tick frames and "
              "in-between frames the render thread drew and their times, in-between frames "
              "skipped and why, and its waits (the next tick, the frame slot's fence, the "
              "swapchain image, submit, present); needs --log_level=info");

namespace debug {

namespace {

using Clock = std::chrono::steady_clock;

struct Counts {
  uint64_t ticks = 0, in_between = 0;
  int64_t tick_ns = 0, tick_worst = 0, in_between_ns = 0, in_between_worst = 0,
          estimate_ns = 0, wait_tick_ns = 0;
  uint64_t skips[int(InBetweenSkip::kCount)] = {};
  int64_t waits[int(InBetweenWait::kCount)] = {};
  int64_t waits_worst[int(InBetweenWait::kCount)] = {};
};
Counts g_counts;
Clock::time_point g_start = Clock::now();

double Ms(int64_t ns) { return ns / 1e6; }

void MaybeLog() {
  const Clock::time_point now = Clock::now();
  if (now - g_start < std::chrono::seconds(1)) {
    return;
  }
  g_start = now;
  const Counts& c = g_counts;
  const uint64_t frames = c.ticks + c.in_between;
  if (frames) {
    auto per = [&](InBetweenWait w) { return Ms(c.waits[int(w)]) / double(frames); };
    auto worst = [&](InBetweenWait w) { return Ms(c.waits_worst[int(w)]); };
    ITC_LOG_INFO(
        "in-between frames: {} tick frames {:.2f} ms avg {:.2f} worst | {} in-between {:.2f} ms "
        "avg {:.2f} worst (estimated {:.2f}) | skipped: amount past 1 {}, would end after the "
        "next list {} | waiting for the tick {:.1f} ms in all | a frame: fence {:.2f} ({:.2f} "
        "worst), acquire {:.2f} ({:.2f}), submit {:.2f} ({:.2f}), present {:.2f} ({:.2f})",
        c.ticks, c.ticks ? Ms(c.tick_ns) / double(c.ticks) : 0.0, Ms(c.tick_worst),
        c.in_between, c.in_between ? Ms(c.in_between_ns) / double(c.in_between) : 0.0,
        Ms(c.in_between_worst), c.in_between ? Ms(c.estimate_ns) / double(c.in_between) : 0.0,
        c.skips[int(InBetweenSkip::kAmount)], c.skips[int(InBetweenSkip::kCost)],
        Ms(c.wait_tick_ns), per(InBetweenWait::kFence), worst(InBetweenWait::kFence),
        per(InBetweenWait::kAcquire), worst(InBetweenWait::kAcquire),
        per(InBetweenWait::kSubmit), worst(InBetweenWait::kSubmit),
        per(InBetweenWait::kPresent), worst(InBetweenWait::kPresent));
  }
  g_counts = {};
}

}  // namespace

bool InBetweenLog_On() { return ITC_FLAG(log_in_between_frames); }

void InBetweenLog_TickFrame(int64_t ns) {
  g_counts.ticks++;
  g_counts.tick_ns += ns;
  g_counts.tick_worst = std::max(g_counts.tick_worst, ns);
  MaybeLog();
}

void InBetweenLog_InBetween(int64_t ns, int64_t estimated_cost_ns) {
  g_counts.in_between++;
  g_counts.in_between_ns += ns;
  g_counts.in_between_worst = std::max(g_counts.in_between_worst, ns);
  g_counts.estimate_ns += estimated_cost_ns;
  MaybeLog();
}

void InBetweenLog_Skip(InBetweenSkip why) { g_counts.skips[int(why)]++; }

void InBetweenLog_WaitTick(int64_t ns) { g_counts.wait_tick_ns += ns; }

void InBetweenLog_Wait(InBetweenWait what, int64_t ns) {
  g_counts.waits[int(what)] += ns;
  g_counts.waits_worst[int(what)] = std::max(g_counts.waits_worst[int(what)], ns);
}

}  // namespace debug
