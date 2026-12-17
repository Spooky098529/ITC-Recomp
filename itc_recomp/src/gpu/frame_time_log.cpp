#include "gpu/frame_time_log.h"

#include <mutex>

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
