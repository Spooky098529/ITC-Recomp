#include "gpu/vulkan-rt/compiles.h"

#include "base/log.h"

#include <algorithm>
#include <thread>
#include <utility>

namespace gpu::vulkan_rt {

void Compiles::Add(std::function<VkPipeline()> make, std::function<void(VkPipeline)> done) {
  if (!started_) {
    started_ = true;
    // Half the processor's threads: the game needs the rest. They live as long as the program, as the
    // backend does.
    const uint32_t threads = std::clamp(std::thread::hardware_concurrency() / 2, 1u, 8u);
    for (uint32_t i = 0; i < threads; i++) {
      std::thread([this] { Work(); }).detach();
    }
    ITC_LOG_INFO("native renderer: ray traced shaders compiled on {} threads", threads);
  }
  left_++;
  {
    std::lock_guard lock(mutex_);
    jobs_.push_back({std::move(make), std::move(done)});
  }
  wake_.notify_one();
}

void Compiles::Work() {
  for (;;) {
    std::unique_lock lock(mutex_);
    wake_.wait(lock, [this] { return !jobs_.empty(); });
    Job job = std::move(jobs_.front());
    jobs_.pop_front();
    lock.unlock();
    job.made = job.make();
    lock.lock();
    made_.push_back(std::move(job));
  }
}

void Compiles::Finish() {
  if (!left_) {
    return;
  }
  std::vector<Job> made;
  {
    std::lock_guard lock(mutex_);
    made.swap(made_);
  }
  for (Job& job : made) {
    job.done(job.made);
  }
  left_ -= uint32_t(made.size());
  if (!made.empty() && !left_) {
    ITC_LOG_INFO("native renderer: the ray traced shaders asked for are compiled");
  }
}

}  // namespace gpu::vulkan_rt
