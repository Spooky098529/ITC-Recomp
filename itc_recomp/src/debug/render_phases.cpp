// --log_render_phases: see render_phases.h.

#include "debug/render_phases.h"

#include <algorithm>
#include <chrono>
#include <format>
#include <string>

#include "base/flags.h"
#include "base/log.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

ITC_FLAG_BOOL(log_render_phases, false, "ITC",
              "Log once a second the mean CPU cycles a frame the render thread and the main "
              "thread spend in each phase of their frames (replay, constants, draws, backend "
              "calls, present, waits; the game's Draw step, interpolation)");

namespace debug::phases {

thread_local ThreadPhases* t_phases = nullptr;

namespace {

constexpr const char* kNames[kCount] = {
    "other", "wait for tick", "replay", "constants", "draws", "texture sets",
    "backend state", "backend resources", "backend draws", "backend passes",
    "clears and resolves", "texture loads", "begin frame", "end passes", "present",
    "in-between frames",
    "other", "wait for render", "pacing", "draw step", "interpolation", "tick plans",
};

struct PerThread {
  ThreadPhases phases;
  const char* name = "";
  Phase first = kRenderOther, last = kRenderInBetween;
  uint64_t frames = 0;
  uint64_t interval_tsc = 0;
  double rdtsc_cost = 0;  // TSC cycles a read
  std::chrono::steady_clock::time_point interval_start{};
  ThreadPhases at_interval;  // the counts at the interval's start
  // Each frame on its own: a frame much longer than the usual one is logged
  // with its phases.
  ThreadPhases at_frame;
  uint64_t frame_tsc = 0;
  std::chrono::steady_clock::time_point frame_start{};
  double usual_ms = 0;
};

PerThread g_render, g_main;

// The time stamp counter's cost a read, in its own cycles.
double RdtscCost() {
  const uint64_t start = ReadTsc();
  for (int i = 0; i < 1000; i++) {
    (void)ReadTsc();
  }
  return double(ReadTsc() - start) / 1001.0;
}

}  // namespace

void RegisterThread(Thread thread) {
  if (!ITC_FLAG(log_render_phases)) {
    return;
  }
  PerThread& p = thread == Thread::kRender ? g_render : g_main;
  p.name = thread == Thread::kRender ? "render thread" : "main thread";
  p.first = thread == Thread::kRender ? kRenderOther : kMainOther;
  p.last = thread == Thread::kRender ? kRenderInBetween : kMainTickPlans;
  p.phases.current = p.first;
  p.phases.last = ReadTsc();
  p.interval_tsc = p.phases.last;
  p.interval_start = std::chrono::steady_clock::now();
  t_phases = &p.phases;
  p.rdtsc_cost = RdtscCost();
  std::string timer;
#if defined(_WIN32)
  LARGE_INTEGER frequency{};
  QueryPerformanceFrequency(&frequency);
  timer = std::format(", QueryPerformanceFrequency {} Hz", frequency.QuadPart);
#endif
  ITC_LOG_INFO("render phases: {} counted (an rdtsc read takes {:.0f} TSC cycles, taken off "
               "each phase's figures{})",
               p.name, p.rdtsc_cost, timer);
  g_on.store(true, std::memory_order_relaxed);
}

void FrameDone() {
  ThreadPhases* s = g_on.load(std::memory_order_relaxed) ? t_phases : nullptr;
  if (!s) {
    return;
  }
  PerThread& p = s == &g_render.phases ? g_render : g_main;
  const uint64_t now = ReadTsc();
  s->cycles[s->current] += now - s->last;
  s->intervals[s->current]++;
  s->last = now;
  p.frames++;
  const auto clock = std::chrono::steady_clock::now();
  if (p.frame_tsc && now > p.frame_tsc) {
    const double ms = std::chrono::duration<double, std::milli>(clock - p.frame_start).count();
    const double per_ms = double(now - p.frame_tsc) / ms;
    if (p.usual_ms > 0 && ms > 40.0 && ms > 2.5 * p.usual_ms) {
      std::string line;
      for (int i = p.first; i <= p.last; i++) {
        const double took = double(s->cycles[i] - p.at_frame.cycles[i]) / per_ms;
        if (took >= 0.5) {
          line += std::format("{}{} {:.1f}", line.empty() ? "" : ", ", kNames[i], took);
        }
      }
      ITC_LOG_INFO("render phases: {}: long frame {:.1f} ms (usual {:.1f}), ms: {}", p.name, ms,
                   p.usual_ms, line);
    }
    p.usual_ms = p.usual_ms > 0 ? p.usual_ms * 0.95 + (std::min)(ms, 2 * p.usual_ms) * 0.05 : ms;
  }
  p.at_frame = *s;
  p.frame_tsc = now;
  p.frame_start = clock;
  const double seconds = std::chrono::duration<double>(clock - p.interval_start).count();
  if (seconds < 1.0) {
    return;
  }
  const double frames = double(p.frames);
  const double tsc_hz = double(now - p.interval_tsc) / seconds;
  // Each phase's cycles less the reads' own cost in its spans.
  double cycles[kCount] = {};
  double total = 0, timer = 0;
  for (int i = p.first; i <= p.last; i++) {
    const double spans = double(s->intervals[i] - p.at_interval.intervals[i]);
    const double raw = double(s->cycles[i] - p.at_interval.cycles[i]);
    cycles[i] = (std::max)(0.0, raw - spans * p.rdtsc_cost);
    total += raw;
    timer += raw - cycles[i];
  }
  std::string line;
  for (int i = p.first; i <= p.last; i++) {
    const double mcycles = cycles[i] / frames / 1e6;
    const double entries = double(s->entries[i] - p.at_interval.entries[i]) / frames;
    line += std::format("{}{} {:.2f}", line.empty() ? "" : ", ", kNames[i], mcycles);
    if (entries >= 0.5 && i != p.first) {
      line += std::format(" ({:.0f})", entries);
    }
  }
  ITC_LOG_INFO("render phases: {}: {} frames, {:.2f} Mcycles a frame ({:.2f} ms, TSC {:.2f} GHz), "
               "{:.2f} of them the timer's own; Mcycles a frame (entries a frame): {}",
               p.name, p.frames, total / frames / 1e6, total / frames / tsc_hz * 1e3,
               tsc_hz / 1e9, timer / frames / 1e6, line);
  p.at_interval = *s;
  p.frames = 0;
  p.interval_tsc = now;
  p.interval_start = clock;
}

}  // namespace debug::phases
