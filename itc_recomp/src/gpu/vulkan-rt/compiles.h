// Pipelines compiled on threads of their own, so the game goes on meanwhile: the ray traced shaders take
// up to seconds each the first time (then they're in cache/pipelines_rt.bin). Until one is ready its
// draws aren't made. (docs/ray-tracing.md, step 21)

#pragma once

#include "gpu/vulkan-rt/functions.h"

#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <vector>

namespace gpu::vulkan_rt {

class Compiles {
 public:
  // The render thread: `make` runs on another thread, then `done` with what it made (null if it
  // couldn't be) on this one, in a later Finish.
  void Add(std::function<VkPipeline()> make, std::function<void(VkPipeline)> done);
  // The render thread, at a frame's start: what's been made since the last.
  void Finish();
  // Those asked for and not finished.
  uint32_t left() const { return left_; }

 private:
  struct Job {
    std::function<VkPipeline()> make;
    std::function<void(VkPipeline)> done;
    VkPipeline made = VK_NULL_HANDLE;
  };
  void Work();

  std::mutex mutex_;
  std::condition_variable wake_;
  std::deque<Job> jobs_;
  std::vector<Job> made_;
  uint32_t left_ = 0;  // the render thread's
  bool started_ = false;
};

}  // namespace gpu::vulkan_rt
