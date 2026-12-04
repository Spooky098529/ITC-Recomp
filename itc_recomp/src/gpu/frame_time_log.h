// --log_gpu_frame_time: the GPU's time a frame, from timestamp queries the
// backends read back a few frames later (never waiting on them), logged once
// a second as the mean and the worst.

#pragma once

#include <chrono>
#include <cstdint>

namespace gpu {

// Whether --log_gpu_frame_time is set.
bool LogGpuFrameTime();

class GpuFrameTimes {
 public:
  // A frame's GPU time, or a frame whose timestamps couldn't be read (not
  // ready yet, or the GPU's clock changed during it).
  void Add(double ms);
  void Missed();

 private:
  void MaybeLog();

  double sum_ = 0.0, worst_ = 0.0;
  uint32_t frames_ = 0, missed_ = 0;
  std::chrono::steady_clock::time_point last_ = std::chrono::steady_clock::now();
};

}  // namespace gpu
