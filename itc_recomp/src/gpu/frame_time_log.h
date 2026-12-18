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

// The refresh the last present will be shown at, as the backend learned it
// (D3D11 with the compositor: its refresh count and time; none elsewhere,
// period zero), for the frame pacer (frame_pacing/renderer_hooks.cpp).
struct ShownAt {
  uint64_t refresh = 0;
  std::chrono::steady_clock::time_point time{};  // that refresh's
  std::chrono::nanoseconds period{};
};
void NoteShownAt(const ShownAt& shown);  // the backend's thread, after a present
ShownAt LastShownAt();                   // any thread

// --log_frame_costs: each frame's kind (L a tick's list, i an in-between
// frame, - other), its time recording on the render thread (after the wait
// for a free slot), the D3D11 submit thread's time in the backend's calls
// (the wait for the GPU apart) and the GPU's, logged once a second. Frames
// are matched by their order: each part calls once a frame, in order.
bool LogFrameCosts();
void FrameCost_SetKind(char kind);                    // the render thread, before a frame
void FrameCost_Render(double ms, double wait_ms);     // the render thread, at a frame's end
uint64_t FrameCost_Submit(double ms, double wait_ms); // the submit thread, at EndFrame; its serial
uint64_t FrameCost_SubmitSerial();                    // the submit thread: the frame begun's serial
void FrameCost_Gpu(uint64_t serial, double ms);       // whichever thread reads the GPU's times
void FrameCost_MaybeLog();                            // the render thread, once a frame

}  // namespace gpu
