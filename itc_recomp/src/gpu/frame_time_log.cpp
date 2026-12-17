#include "gpu/frame_time_log.h"

#include <atomic>
#include <format>
#include <mutex>
#include <string>

#include <algorithm>

#include "base/flags.h"
#include "base/log.h"

ITC_FLAG_BOOL(log_gpu_frame_time, false, "ITC",
              "Log the GPU's time a frame (timestamp queries), mean and worst, once a second");

namespace gpu {

bool LogGpuFrameTime() {
  return ITC_FLAG(log_gpu_frame_time);
}

void GpuFrameTimes::Add(double ms) {
  sum_ += ms;
  worst_ = std::max(worst_, ms);
  frames_++;
  MaybeLog();
}

void GpuFrameTimes::Missed() {
  missed_++;
  MaybeLog();
}

void GpuFrameTimes::MaybeLog() {
  const auto now = std::chrono::steady_clock::now();
  if (now - last_ < std::chrono::seconds(1)) {
    return;
  }
  last_ = now;
  ITC_LOG_INFO("gpu frame time (ms): {:.2f} avg {:.2f} worst ({} frames, {} not read)",
               frames_ ? sum_ / frames_ : 0.0, worst_, frames_, missed_);
  sum_ = worst_ = 0.0;
  frames_ = missed_ = 0;
}

ITC_FLAG_BOOL(log_frame_costs, false, "ITC",
              "Log once a second each frame's kind (a tick's list or in-between), its time on "
              "the render thread, on the D3D11 submit thread and on the GPU");

namespace {
struct FrameCost {
  char kind = '?';
  double render = -1, render_wait = -1, submit = -1, submit_wait = -1, gpu = -1;
};
constexpr uint64_t kCostRing = 512;
std::mutex g_cost_mutex;
FrameCost g_costs[kCostRing];
uint64_t g_render_serial = 0, g_submit_serial = 0, g_logged_serial = 0;
std::atomic<char> g_next_kind{'-'};
std::chrono::steady_clock::time_point g_costs_logged{};
}  // namespace

bool LogFrameCosts() {
  return ITC_FLAG(log_frame_costs);
}

void FrameCost_SetKind(char kind) {
  g_next_kind.store(kind, std::memory_order_relaxed);
}

void FrameCost_Render(double ms, double wait_ms) {
  std::lock_guard lock(g_cost_mutex);
  FrameCost& c = g_costs[g_render_serial++ % kCostRing];
  c.kind = g_next_kind.exchange('-', std::memory_order_relaxed);
  c.render = ms;
  c.render_wait = wait_ms;
}

uint64_t FrameCost_Submit(double ms, double wait_ms) {
  std::lock_guard lock(g_cost_mutex);
  const uint64_t serial = g_submit_serial++;
  FrameCost& c = g_costs[serial % kCostRing];
  c.submit = ms;
  c.submit_wait = wait_ms;
  return serial;
}

uint64_t FrameCost_SubmitSerial() {
  std::lock_guard lock(g_cost_mutex);
  return g_submit_serial;
}

void FrameCost_Gpu(uint64_t serial, double ms) {
  std::lock_guard lock(g_cost_mutex);
  if (serial + kCostRing > g_submit_serial) {
    g_costs[serial % kCostRing].gpu = ms;
  }
}

void FrameCost_MaybeLog() {
  const auto now = std::chrono::steady_clock::now();
  if (now - g_costs_logged < std::chrono::seconds(1)) {
    return;
  }
  g_costs_logged = now;
  std::string line;
  int frames = 0;
  {
    std::lock_guard lock(g_cost_mutex);
    // Frames a few behind the submit thread: their GPU times read.
    const uint64_t until = std::min(g_render_serial, g_submit_serial);
    const uint64_t end = until > 6 ? until - 6 : 0;
    if (g_logged_serial + kCostRing < end) {
      g_logged_serial = end - kCostRing / 2;
    }
    auto ms = [](double v) { return v < 0 ? std::string("-") : std::format("{:.1f}", v); };
    for (; g_logged_serial < end; g_logged_serial++) {
      FrameCost& c = g_costs[g_logged_serial % kCostRing];
      if (c.kind == 'L' || c.kind == 'i') {
        line += std::format(" {}{}/{}/{}/{}/{}", c.kind, ms(c.render), ms(c.render_wait),
                            ms(c.submit), ms(c.submit_wait), ms(c.gpu));
        frames++;
      }
      c = {};
    }
  }
  if (frames) {
    ITC_LOG_INFO("frame costs (kind render/render's wait for a slot/submit/submit's wait for the "
                 "GPU/GPU, ms):{}",
                 line);
  }
}

namespace {
std::mutex g_shown_mutex;
ShownAt g_shown;
}  // namespace

void NoteShownAt(const ShownAt& shown) {
  std::lock_guard lock(g_shown_mutex);
  g_shown = shown;
}

ShownAt LastShownAt() {
  std::lock_guard lock(g_shown_mutex);
  return g_shown;
}

}  // namespace gpu
