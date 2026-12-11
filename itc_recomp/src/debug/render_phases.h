// Diagnostics (--log_render_phases): where the render thread's and the main
// thread's frames go, in CPU cycles (rdtsc), logged once a second as each
// phase's mean a frame. Made to compare a slow machine's phases with this
// PC's (docs/windows.md, round thirteen): the ratio a phase shows says what
// that machine is slow at.
//
// A phase is a span of a thread's time; phases nest, and each counts only its
// own time (a nested phase's time is its own, not its parent's). A thread's
// time outside any phase is its "other". Each change of phase reads the time
// stamp counter once; with the flag off a scope costs a load and a branch.
// Each span timed holds one read's cost, measured as the thread registers and
// taken off its phase in the log (a phase entered often would look slower).
// Only the threads registered (the render thread and the main thread) count;
// a scope on another thread does nothing.

#pragma once

#include <atomic>
#include <cstdint>

#if defined(__aarch64__)
#include <arm_acle.h>
#elif defined(_WIN32)
#include <intrin.h>
#else
#include <x86intrin.h>
#endif

namespace debug::phases {

// The time stamp counter (rdtsc). On ARM, the virtual counter (cntvct_el0):
// a fixed rate, not the CPU's cycles, which still compares phases.
inline uint64_t ReadTsc() {
#if defined(__aarch64__)
  return __arm_rsr64("cntvct_el0");
#else
  return __rdtsc();
#endif
}

enum Phase : uint8_t {
  // The render thread (FrameDriver::ThreadLoop).
  kRenderOther,           // the frame driver's own code and what isn't below
  kRenderWaitTick,        // waiting for the main thread's frame
  kRenderReplay,          // the render queue's replay, outside what's below
  kRenderConstants,       // interpolation's constant replay (BlendState_ReplayConstants,
                          // with the upload it wraps) and its frame start
  kRenderDraw,            // Passes' draws (ReadState and Draw's own work)
  kRenderTextureSets,     // Passes::State::GetTextureSet (and the backend's MakeTextureSet)
  kRenderBackendState,    // backend: viewport, scissor, bias, blend constants, pipeline, buffers
  kRenderBackendResources,  // backend: BindResources (textures, samplers, constant blocks)
  kRenderBackendDraw,     // backend: Draw and DrawIndexed
  kRenderBackendPasses,   // backend: render passes begun and ended (target changes)
  kRenderClearsResolves,  // Passes' clears, resolves and tiling
  kRenderTextureLoads,    // the texture cache's loads (staging copies and uploads)
  kRenderBeginFrame,      // the backend's BeginFrame (a frame slot) and Passes::BeginFrame
  kRenderEndPasses,       // Passes::EndFrame (the frame's last passes) and its uploads
  kRenderPresent,         // the backend's EndFrame (the present)
  kRenderInBetween,       // --tick_replay=on: an in-between frame's own work (the kept
                          // frame's patches and calls; the backend's under its phases)
  // The main thread.
  kMainOther,             // the game's Update and the rest of the main loop
  kMainWaitRender,        // the game's wait for the frame in flight (the render thread)
  kMainPacing,            // frame pacing (the frame cap's wait)
  kMainDrawStep,          // the game's Draw step, outside interpolation
  kMainInterpolation,     // interpolation's DrawState (BeforeDraw, AfterDraw, its notes)
  kMainTickPlans,         // interpolation's once-a-tick work (MatchTick, PlanTick, in AfterDraw)
  kCount
};

struct ThreadPhases {
  uint64_t last = 0;
  uint64_t cycles[kCount] = {};
  uint64_t entries[kCount] = {};
  uint64_t intervals[kCount] = {};  // spans timed (each holds one rdtsc's cost)
  uint8_t current = 0;
  uint8_t depth = 0;
  uint8_t stack[30] = {};
};

// Set once, from the flag, as the first thread registers.
inline std::atomic<bool> g_on{false};
extern thread_local ThreadPhases* t_phases;

inline void Enter(ThreadPhases& s, Phase phase) {
  const uint64_t now = ReadTsc();
  s.cycles[s.current] += now - s.last;
  s.intervals[s.current]++;
  s.last = now;
  if (s.depth < sizeof(s.stack)) {
    s.stack[s.depth] = s.current;
  }
  s.depth++;
  s.current = phase;
  s.entries[phase]++;
}

inline void Leave(ThreadPhases& s) {
  const uint64_t now = ReadTsc();
  s.cycles[s.current] += now - s.last;
  s.intervals[s.current]++;
  s.last = now;
  s.depth--;
  if (s.depth < sizeof(s.stack)) {
    s.current = s.stack[s.depth];
  }
}

// The calling thread's time in `phase` until the scope ends.
class Scope {
 public:
  explicit Scope(Phase phase) {
    s_ = g_on.load(std::memory_order_relaxed) ? t_phases : nullptr;
    if (s_) [[unlikely]] {
      Enter(*s_, phase);
    }
  }
  ~Scope() {
    if (s_) [[unlikely]] {
      Leave(*s_);
    }
  }
  Scope(const Scope&) = delete;
  Scope& operator=(const Scope&) = delete;

 private:
  ThreadPhases* s_;
};

enum class Thread { kRender, kMain };

// The calling thread counts as `thread` from now on (when the flag is on).
void RegisterThread(Thread thread);

// The end of one of the calling thread's frames; logs its phases once a
// second.
void FrameDone();

}  // namespace debug::phases
