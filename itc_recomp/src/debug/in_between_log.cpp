#include "debug/in_between_log.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>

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
  // Intervals between presents: count, sum, sum of squares, shortest,
  // longest, and those more than 4 ms off the second's mean (counted at the
  // log from the kept list).
  uint64_t intervals = 0;
  double interval_sum = 0, interval_squares = 0, interval_min = 1e9, interval_max = 0;
  std::vector<double> interval_list;
};
Counts g_counts;
Clock::time_point g_start = Clock::now();
Clock::time_point g_last_shown{};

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
  if (c.intervals > 1) {
    const double mean = c.interval_sum / double(c.intervals);
    const double deviation =
        std::sqrt(std::max(0.0, c.interval_squares / double(c.intervals) - mean * mean));
    uint64_t off = 0;
    for (double v : c.interval_list) {
      off += std::fabs(v - mean) > 4.0;
    }
    ITC_LOG_INFO(
        "in-between frames: presents {:.2f} ms apart on average, deviation {:.2f}, shortest "
        "{:.2f}, longest {:.2f}; {} of {} more than 4 ms off the average",
        mean, deviation, c.interval_min, c.interval_max, off, c.intervals);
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

void InBetweenLog_Shown() {
  const Clock::time_point now = Clock::now();
  if (g_last_shown != Clock::time_point{}) {
    const double ms = std::chrono::duration<double, std::milli>(now - g_last_shown).count();
    if (ms < 200) {  // not across a pause or a load
      Counts& c = g_counts;
      c.intervals++;
      c.interval_sum += ms;
      c.interval_squares += ms * ms;
      c.interval_min = std::min(c.interval_min, ms);
      c.interval_max = std::max(c.interval_max, ms);
      c.interval_list.push_back(ms);
    }
  }
  g_last_shown = now;
}

void InBetweenLog_Skip(InBetweenSkip why) { g_counts.skips[int(why)]++; }

void InBetweenLog_WaitTick(int64_t ns) { g_counts.wait_tick_ns += ns; }

void InBetweenLog_Wait(InBetweenWait what, int64_t ns) {
  g_counts.waits[int(what)] += ns;
  g_counts.waits_worst[int(what)] = std::max(g_counts.waits_worst[int(what)], ns);
}

}  // namespace debug
