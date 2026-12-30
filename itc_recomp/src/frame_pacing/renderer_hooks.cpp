// Frame pacing, in the usual fixed-timestep shape: game logic ticks at a
// fixed 30 Hz, and every pass of the game's main loop draws a frame.
//
// Each pass, the game posts an Update and a Draw message (see
// game_messages.h), then waits for the render thread in
// FrameDriver::WaitForFrame, swaps buffers and has the render thread draw the
// new recording. That wait is replaced to pace the passes, by the time
// step's accumulator (time_step.h): when the next 30 Hz tick is due, the
// coming pass runs normally (a logic pass);
// otherwise it waits for the next frame slot (per --max_fps) and the coming
// pass is render-only: Update messages are skipped, so it redraws without
// advancing the game. Everything else in the pass, including the game's own
// buffer swaps and resource handling, runs exactly as the game does.
//
// Render thread: draws exactly one frame each time it's asked (as the game
// originally did), without the game's 2-vblank wait.

#include <format>
#include "draws/draws.h"
#include "lifted/functions.h"
#include "lifted/originals.h"
#include "debug/frame_state_diff.h"
#include "hooks/native_entry.h"
#include "debug/idle_timer_scan.h"
#include "debug/image_dump.h"
#include "debug/menu_selection_scan.h"
#include "debug/profile_samples.h"
#include "debug/render_phases.h"
#include "debug/slow_frames.h"
#include "debug/tick_parts.h"
#include "debug/state_capture.h"
#include "time_step.h"
#include "game_messages.h"
#if defined(ITC_MODDING_ENABLED)
#include "mods/overlay.h"
#endif
#include "guest.h"
#include "hooks/frame_driver.h"
#include "hooks/title_screen.h"
#include "native/renderer.h"
#include "multiplayer/client.h"
#include "gpu/frame_time_log.h"
#include "game_state/game_state.h"
#include <algorithm>
#include <atomic>
#include <optional>
#include <utility>
#include <string>
#include <mutex>
#include <chrono>
#include <ctime>
#include "base/log.h"
#include "base/flags.h"
#include "lifted/sdk.h"

ITC_FLAG_BOOL(log_frame_times, false, "ITC",
              "Log where frame time goes (main thread work, waits, render thread "
              "drawing and presenting), every 2 s");

namespace {

// Diagnostics (--log_frame_times): durations of each part of a frame, as
// average and worst over 2 s.
class FrameTimes {
 public:
  using Clock = std::chrono::steady_clock;
  enum Part {
    kLogicWork,       // main thread: a logic pass's work (tick handlers)
    kRenderOnlyWork,  // main thread: a render-only pass's work
    kWaitForRender,   // main thread: the game's wait for the frame in flight
    kPacing,          // main thread: held back by the frame cap
    kDraw,            // render thread: drawing a frame, present included
    kDrawCpu,         // render thread: CPU time used while drawing (kDraw less waits)
    kPresent,         // render thread: present (FrameDriver::Present)
    kParts
  };

  void Add(Part part, Clock::duration d) {
    std::lock_guard lock(mutex_);
    Stat& s = stats_[part];
    double ms = std::chrono::duration<double, std::milli>(d).count();
    s.total += ms;
    s.worst = std::max(s.worst, ms);
    s.count++;
  }

  // Main thread, once per pass.
  void MaybeLog() {
    auto now = Clock::now();
    if (now - last_log_ < std::chrono::seconds(2)) {
      return;
    }
    last_log_ = now;
    static const char* kNames[kParts] = {"logic pass work", "render-only pass work",
                                         "wait for render thread", "frame cap",
                                         "render thread draw", "render thread draw CPU",
                                         "present"};
    std::lock_guard lock(mutex_);
    std::string line;
    for (int i = 0; i < kParts; i++) {
      const Stat& s = stats_[i];
      line += std::format(" | {} {:.2f} avg {:.2f} worst ({})", kNames[i],
                          s.count ? s.total / s.count : 0.0, s.worst, s.count);
      stats_[i] = {};
    }
    ITC_LOG_INFO("frame times (ms):{}", line);
  }

  Clock::time_point pass_start;
  bool pass_render_only = false;
  bool pass_started = false;

 private:
  struct Stat {
    double total = 0, worst = 0;
    int count = 0;
  };
  std::mutex mutex_;
  Stat stats_[kParts];
  Clock::time_point last_log_ = Clock::now();
};

// CPU time used by the calling thread; time it spends blocked doesn't count.
FrameTimes::Clock::duration ThreadCpuTime() {
#ifdef _WIN32
  // Not supported on Windows (a diagnostic): reads as zero.
  return FrameTimes::Clock::duration::zero();
#else
  timespec ts;
  clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
  return std::chrono::seconds(ts.tv_sec) + std::chrono::nanoseconds(ts.tv_nsec);
#endif
}

FrameTimes& GetFrameTimes() {
  static FrameTimes times;
  return times;
}

// The frame driver object (see FrameDriver::Init, sub_82092358).
constexpr uint32_t kRendererTickDoneEventOffset = 388;   // set by logic after a tick
constexpr uint32_t kRendererFrameDoneEventOffset = 392;  // set to let logic tick
constexpr uint32_t kRendererRunningOffset = 396;         // u8

// The video output in the frame driver.
constexpr uint32_t kFrameDriverVideoOutput = 64;

constexpr uint32_t kInfiniteTimeout = 0xFFFFFFFF;

// Waits for a game event; the timeout is in milliseconds (sub_82297D38
// converts it for NtWaitForSingleObjectEx). Returns whether it was set.
bool Event_Wait(lifted::Regs& ctx, uint32_t event,
                uint32_t timeout_ms = kInfiniteTimeout) {
  guest::StackFrame frame(ctx, 96);
  uint32_t timeout = frame.Local(80);
  guest::StoreU32(timeout, timeout_ms);
  ctx.r3.u64 = event;
  ctx.r4.u64 = timeout;
  lifted::Enter(ctx, lifted::e8258DD90);
  return ctx.r3.u32 != 0;
}

void Event_Signal(lifted::Regs& ctx, uint32_t event) {
  ctx.r3.u64 = event;
  lifted::Enter(ctx, lifted::e8258DD78);
}

// --log_slow_frames: main thread, when the last tick was released, and its
// wait for the render thread since.
FrameTimes::Clock::time_point g_tick_release{};
FrameTimes::Clock::duration g_tick_wait_for_render{};

// Main thread: the wait for the next tick starts, ending the last's work.
void SlowFrames_TickWaitStarts(FrameTimes::Clock::time_point now) {
  if (!debug::SlowFrames_On() || g_tick_release == FrameTimes::Clock::time_point{}) {
    return;
  }
  using std::chrono::duration_cast;
  using std::chrono::nanoseconds;
  debug::SlowFrames_AddTickWork(duration_cast<nanoseconds>(now - g_tick_release).count(),
                                duration_cast<nanoseconds>(g_tick_wait_for_render).count());
  g_tick_release = {};
  g_tick_wait_for_render = {};
}

void SlowFrames_TickReleased() {
  if (debug::SlowFrames_On()) {
    g_tick_release = FrameTimes::Clock::now();
  }
}

void Renderer_DrawFrame(lifted::Regs& ctx, uint32_t renderer) {
  if (debug::SlowFrames_On()) {
    debug::SlowFrames_FrameStart();
  }
  bool timing = ITC_FLAG(log_frame_times);
  auto start = FrameTimes::Clock::now();
  auto cpu_start = timing ? ThreadCpuTime() : FrameTimes::Clock::duration{};
  native::Renderer_OnReplayStart();
  ctx.r3.u64 = renderer;
  hooks::FrameDriverDrawFrame(ctx);  // FrameDriver::DrawFrame (src/frame_driver/)
  native::Renderer_EndFrame();
  if (timing) {
    GetFrameTimes().Add(FrameTimes::kDraw, FrameTimes::Clock::now() - start);
    GetFrameTimes().Add(FrameTimes::kDrawCpu, ThreadCpuTime() - cpu_start);
  }
}

bool Renderer_IsRunning(uint32_t renderer) {
  return guest::LoadU8(renderer + kRendererRunningOffset) != 0;
}

// Render thread: the last list's arrival (--log_slow_frames).
FrameTimes::Clock::time_point g_last_list{};

void Renderer_DrawList(lifted::Regs& ctx, uint32_t renderer) {
  debug::StateCapture_OnTickDone();
  const FrameTimes::Clock::time_point last_list = std::exchange(g_last_list, FrameTimes::Clock::now());
  if (debug::SlowFrames_On() && last_list != FrameTimes::Clock::time_point{}) {
    debug::SlowFrames_ListArrived(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                      g_last_list -
                                      (last_list + frame_pacing::kTickPeriod))
                                      .count());
  }
  if (gpu::LogFrameCosts() && frame_pacing::GameMessages_InRace()) {
    gpu::FrameCost_SetKind('L');
  }
  Renderer_DrawFrame(ctx, renderer);
  Event_Signal(ctx, renderer + kRendererFrameDoneEventOffset);
  debug::phases::FrameDone();
}

// Render thread: one frame per request from the main thread.
void Renderer_ThreadLoop(lifted::Regs& ctx, uint32_t renderer) {
  // The game starts all its threads through 8258DE50 ("game thread
  // 8258DE50"): this one named apart, for --profile_samples and perf.
  debug::NameCurrentThread("render thread");
  debug::phases::RegisterThread(debug::phases::Thread::kRender);
  const uint32_t tick_done = renderer + kRendererTickDoneEventOffset;
  while (Renderer_IsRunning(renderer)) {
    {
      debug::phases::Scope phase(debug::phases::kRenderWaitTick);
      Event_Wait(ctx, tick_done);
    }
    Renderer_DrawList(ctx, renderer);
  }
}

// Main thread, once per main-loop pass: the game's own wait for the frame in
// flight (and its deferred work), then pacing for the coming pass.
void Renderer_WaitForFrame(lifted::Regs& ctx, uint32_t renderer) {
  if (static bool registered = false; !registered) {
    registered = true;
    debug::phases::RegisterThread(debug::phases::Thread::kMain);
  }
  debug::phases::FrameDone();
  bool timing = ITC_FLAG(log_frame_times);
  FrameTimes& times = GetFrameTimes();
  auto wait_start = FrameTimes::Clock::now();
  if (timing && times.pass_started) {
    times.Add(times.pass_render_only ? FrameTimes::kRenderOnlyWork : FrameTimes::kLogicWork,
              wait_start - times.pass_start);
  }
  debug::ImageDump_OnPass();
  std::optional<debug::tick_parts::Scope> hand_over(std::in_place, "handing over the draws");
#if defined(ITC_MODDING_ENABLED)
  mods::overlay::Update();
#endif
  draws::HandOver();  // our own draws' packet, with the list (draws/draws.h)
  native::Renderer_OnListHandedOver(!frame_pacing::GameMessages_IsRenderOnlyPass());
  hand_over.reset();
  ctx.r3.u64 = renderer;
  {
    debug::tick_parts::Scope part(debug::tick_parts::kWaitForRender);
    debug::phases::Scope phase(debug::phases::kMainWaitRender);
    lifted::original::c820920D8(ctx);
  }
  debug::tick_parts::PassEnds(frame_pacing::GameMessages_InRace());
  auto pacing_start = FrameTimes::Clock::now();
  g_tick_wait_for_render += pacing_start - wait_start;

  frame_pacing::GameMessages_OnPassFinished();
  SlowFrames_TickWaitStarts(pacing_start);
  // The 30 fps limit is off in the race's mode alone, once the race runs (while it loads, a
  // render-only pass has nothing to draw).
  const bool in_race = game_state::g_state.mode == game_state::Mode::kRace &&
                       frame_pacing::GameMessages_InRace();
  std::optional<debug::phases::Scope> pacing_phase(std::in_place, debug::phases::kMainPacing);
  const bool render_only = !frame_pacing::TimeStep_WaitForPass(in_race);
  pacing_phase.reset();
  frame_pacing::TimeStep_StartPass(!render_only);
  if (!render_only) {
    SlowFrames_TickReleased();
  }
  if (timing) {
    auto now = FrameTimes::Clock::now();
    times.Add(FrameTimes::kWaitForRender, pacing_start - wait_start);
    times.Add(FrameTimes::kPacing, now - pacing_start);
    times.pass_start = now;
    times.pass_render_only = render_only && frame_pacing::GameMessages_InRace();
    times.pass_started = true;
    times.MaybeLog();
  }
  frame_pacing::GameMessages_SetRenderOnlyPass(render_only);
  debug::tick_parts::PassStarts(!render_only);
  debug::FrameStateDiff_OnPassStart(render_only);
  debug::IdleTimerScan_OnPassStart(render_only, frame_pacing::GameMessages_InRace());
  debug::MenuSelectionScan_OnPassStart(render_only, frame_pacing::GameMessages_Paused(),
                                       frame_pacing::GameMessages_InputListener0());
  // After the pacing's wait: the coming pass has what came during it.
  multiplayer::Update();
}



}  // namespace

// Guest entry points. These keep the generated names so the game's calls and
// the function table reach them; they only unpack registers and forward.

// Renderer_ThreadLoop: r3 = renderer.
ITC_NATIVE_ENTRY_ALWAYS(82091EF8) {
  
  uint32_t r1 = ctx.r1.u32;
  Renderer_ThreadLoop(ctx, ctx.r3.u32);
  ctx.r1.u32 = r1;
  ctx.r3.u64 = 0;
}

// Renderer_WaitForFrame: r3 = renderer. A tick handler on the main thread.
ITC_NATIVE_ENTRY_ALWAYS(820920D8) {
  
  uint32_t r1 = ctx.r1.u32;
  Renderer_WaitForFrame(ctx, ctx.r3.u32);
  ctx.r1.u32 = r1;
}

// FrameDriver::Present: r3 = the frame driver. The frame is shown by the
// renderer (Renderer_EndFrame); of VideoOutput::Present (sub_8258DC58, on
// the video output at +64) only the front buffer index's flip is kept
// (+268: 0 and 1 by turns, which VideoOutput::ResolveFrontBuffer reads).
// Its shader register split, vblank wait (sub_8258DAA8) and Device::Swap,
// and VideoOutput::UnbindAll (sub_8258D9F8), are dropped. Timed for
// --log_frame_times.
ITC_NATIVE_ENTRY_ALWAYS(82091A60) {
  const auto start = FrameTimes::Clock::now();
  const uint32_t front_buffer_index = ctx.r3.u32 + kFrameDriverVideoOutput + 268;
  guest::StoreU32(front_buffer_index, guest::LoadU32(front_buffer_index) == 0 ? 1 : 0);
  if (ITC_FLAG(log_frame_times)) {
    GetFrameTimes().Add(FrameTimes::kPresent, FrameTimes::Clock::now() - start);
  }
}
