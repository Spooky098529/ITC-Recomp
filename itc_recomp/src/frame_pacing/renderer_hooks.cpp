// Frame pacing, in the usual fixed-timestep shape: game logic ticks at a
// fixed 30 Hz, and every pass of the game's main loop draws a frame.
//
// Each pass, the game posts an Update and a Draw message (see
// game_messages.h), then waits for the render thread in
// FrameDriver::WaitForFrame, swaps buffers and has the render thread draw the
// new recording. That wait is replaced to pace the passes: when the next
// 30 Hz tick is due, the coming pass runs normally (a logic pass);
// otherwise it waits for the next frame slot (per --max_fps) and the coming
// pass is render-only: Update messages are skipped, so it redraws without
// advancing the game. Everything else in the pass, including the game's own
// buffer swaps and resource handling, runs exactly as the game does.
//
// Render thread: draws exactly one frame each time it's asked (as the game
// originally did), without the game's 2-vblank wait.

#include <format>
#include "debug/in_between_log.h"
#include "lifted/functions.h"
#include "lifted/originals.h"
#include "debug/frame_state_diff.h"
#include "hooks/native_entry.h"
#include "debug/idle_timer_scan.h"
#include "debug/image_dump.h"
#include "debug/menu_selection_scan.h"
#include "debug/profile_samples.h"
#include "debug/render_phases.h"
#include "debug/replay_stats.h"
#include "debug/slow_frames.h"
#include "debug/state_capture.h"
#include "frame_pacer.h"
#include "game_messages.h"
#include "guest.h"
#include "hooks/frame_driver.h"
#include "hooks/title_screen.h"
#include "interpolation/blend_state.h"
#include "native/renderer.h"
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
              "drawing and presenting, blending), every 2 s");
ITC_FLAG_BOOL(force_even_frame_pace, true, "ITC",
              "With --tick_replay=on in races: time in-between frames from the last frame's "
              "present (less their own draw time) and blend them for when they'll be "
              "presented, so frames come evenly however long the tick frame takes to draw "
              "(docs/known-issues.md, \"Microstutter while driving\"); false: from the last "
              "frame's start, blended at their own start, as before");

ITC_FLAG_DECLARE(bool, log_present_timing);

namespace {

using frame_pacing::GetFramePacer;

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
    int64_t blend_ns, upload_ns;
    interpolation::BlendState_TakeReplayTimes(blend_ns, upload_ns);
    static const char* kNames[kParts] = {"logic pass work", "render-only pass work",
                                         "wait for render thread", "frame cap",
                                         "render thread draw", "render thread draw CPU",
                                         "present"};
    std::lock_guard lock(mutex_);
    std::string line;
    int frames = std::max(stats_[kDraw].count, 1);
    for (int i = 0; i < kParts; i++) {
      const Stat& s = stats_[i];
      line += std::format(" | {} {:.2f} avg {:.2f} worst ({})", kNames[i],
                          s.count ? s.total / s.count : 0.0, s.worst, s.count);
      stats_[i] = {};
    }
    ITC_LOG_INFO("frame times (ms):{} | per frame: blending {:.2f}, constant uploads {:.2f}", line,
                 blend_ns / 1e6 / frames, upload_ns / 1e6 / frames);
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

// Video output object passed to the vblank wait (renderer+64).
constexpr uint32_t kVideoOutputDeviceOffset = 140;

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
  interpolation::BlendState_OnReplayFrameStart();
  native::Renderer_OnReplayStart();
  ctx.r3.u64 = renderer;
  hooks::FrameDriverDrawFrame(ctx);  // FrameDriver::DrawFrame (src/frame_driver/)
  debug::ReplayStats_OnFrame();
  native::Renderer_EndFrame();
  if (timing) {
    GetFrameTimes().Add(FrameTimes::kDraw, FrameTimes::Clock::now() - start);
    GetFrameTimes().Add(FrameTimes::kDrawCpu, ThreadCpuTime() - cpu_start);
  }
}

bool Renderer_IsRunning(uint32_t renderer) {
  return guest::LoadU8(renderer + kRendererRunningOffset) != 0;
}

// --tick_replay=on (docs/tick-replay.md, "The flow of a tick"): the main
// thread runs only logic passes in races, its wait for the tick moved after
// the kick (Renderer_AfterStartFrame); the render thread draws each list as
// it comes and, between lists, in-between frames from the kept frame.
bool g_deferred_tick = false;  // main thread: the next pass waits after its kick
bool g_tick_waited = false;    // main thread: this pass's tick was waited for there
// Render thread: frames drawn since the last list; the last tick's count.
int g_frames_since_list = 0;
std::atomic<int> g_frames_per_tick{1};

// Render thread: the last list's frame, when it started and its amount; the
// last frame's start (the frame cap counts from it); how long in-between
// frames take (to not start one that would hold up the next list).
struct InBetween {
  FrameTimes::Clock::time_point list_start{}, frame_start{};
  // --force_even_frame_pace: when the list's frame and the last frame were
  // presented.
  FrameTimes::Clock::time_point list_shown{}, last_shown{};
  float list_amount = 1;
  FrameTimes::Clock::duration cost{};
  // --log_present_timing: each frame's moment of the game (ticks since the
  // first list plus its amount), and the steps between frames once a second.
  int64_t lists = 0;
  double last_moment = -1;
  int steps = 0, short_steps = 0, long_steps = 0;
  double step_min = 1e9, step_max = 0;
  FrameTimes::Clock::time_point steps_logged{};
};

// --log_present_timing: a frame shown at `amount` past list `in_between.lists`.
// At an even pace each step is a tick's share of a frame (0.5 at 60 fps);
// steps far shorter or longer show frames blended for the wrong moment.
void NoteBlendStep(InBetween& in_between, float amount) {
  if (!ITC_FLAG(log_present_timing)) {
    return;
  }
  if (!native::Renderer_TickReplayOn() || !frame_pacing::GameMessages_InRace()) {
    in_between.last_moment = -1;  // only races' frames
    return;
  }
  const double moment = double(in_between.lists) + double(amount);
  const auto now = FrameTimes::Clock::now();
  if (in_between.last_moment >= 0) {
    const double step = moment - in_between.last_moment;
    const auto period = GetFramePacer().FramePeriod();
    const double even = period.count() ? std::chrono::duration<double>(period).count() * 30.0 : 0;
    in_between.steps++;
    in_between.step_min = std::min(in_between.step_min, step);
    in_between.step_max = std::max(in_between.step_max, step);
    if (even > 0 && step < even * 0.6) {
      in_between.short_steps++;
    } else if (even > 0 && step > even * 1.4) {
      in_between.long_steps++;
    }
  }
  in_between.last_moment = moment;
  if (now - in_between.steps_logged >= std::chrono::seconds(1)) {
    if (in_between.steps > 0) {
      ITC_LOG_INFO("blend steps: {} frames, steps of {:.2f} to {:.2f} ticks, {} short, {} long",
                   in_between.steps, in_between.step_min, in_between.step_max,
                   in_between.short_steps, in_between.long_steps);
    }
    in_between.steps_logged = now;
    in_between.steps = in_between.short_steps = in_between.long_steps = 0;
    in_between.step_min = 1e9;
    in_between.step_max = 0;
  }
}

void Renderer_DrawList(lifted::Regs& ctx, uint32_t renderer, InBetween& in_between) {
  debug::StateCapture_OnTickDone();
  if (g_frames_since_list > 0) {
    g_frames_per_tick.store(g_frames_since_list, std::memory_order_relaxed);
  }
  g_frames_since_list = 1;
  const FrameTimes::Clock::time_point last_list = in_between.list_start;
  in_between.list_start = in_between.frame_start = FrameTimes::Clock::now();
  if (debug::SlowFrames_On() && last_list != FrameTimes::Clock::time_point{}) {
    debug::SlowFrames_ListArrived(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                      in_between.list_start -
                                      (last_list + frame_pacing::FramePacer::kTickPeriod))
                                      .count());
  }
  Renderer_DrawFrame(ctx, renderer);
  in_between.list_shown = in_between.last_shown = FrameTimes::Clock::now();
  if (debug::InBetweenLog_On()) [[unlikely]] {
    debug::InBetweenLog_Shown();
    debug::InBetweenLog_TickFrame(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                      in_between.list_shown - in_between.list_start)
                                      .count());
  }
  in_between.list_amount = interpolation::BlendState_ReplayAmount();
  in_between.lists++;
  NoteBlendStep(in_between, in_between.list_amount);
  Event_Signal(ctx, renderer + kRendererFrameDoneEventOffset);
  debug::phases::FrameDone();
}

// Render thread: one frame per request from the main thread, and with
// --tick_replay=on in a race, in-between frames of its own until the next.
void Renderer_ThreadLoop(lifted::Regs& ctx, uint32_t renderer) {
  // The game starts all its threads through 8258DE50 ("game thread
  // 8258DE50"): this one named apart, for --profile_samples and perf.
  debug::NameCurrentThread("render thread");
  debug::phases::RegisterThread(debug::phases::Thread::kRender);
  using Clock = FrameTimes::Clock;
  InBetween in_between;
  auto& pacer = GetFramePacer();
  const uint32_t tick_done = renderer + kRendererTickDoneEventOffset;
  while (Renderer_IsRunning(renderer)) {
    float kept_amount = 1;
    if (!native::Renderer_TickReplayOn() || !frame_pacing::GameMessages_InRace() ||
        !native::Renderer_CanDrawInBetween(kept_amount)) {
      {
        debug::phases::Scope phase(debug::phases::kRenderWaitTick);
        Event_Wait(ctx, tick_done);
      }
      Renderer_DrawList(ctx, renderer, in_between);
      continue;
    }
    // The next in-between frame: at the next frame slot, its amount as far
    // past the list's as its start is past the list's frame's (the same time
    // from the game's state to the screen as the list's frame). None once
    // the newer tick is reached.
    // --force_even_frame_pace: the slot and the amounts by presents instead: it
    // starts a frame period after the last present less its own draw time,
    // and is blended as far past the list's amount as its present (its
    // start plus its draw time) is past the list frame's present. The list
    // frame takes longer to draw (the whole replay) than one from the kept
    // frame, so timing by starts put the in-between frames early on screen
    // and blended for the wrong moment (on a slow CPU, 12.7 and 20.6 ms
    // apart at 60 fps instead of 16.7 and 16.7).
    const bool by_present = ITC_FLAG(force_even_frame_pace);
    const Clock::time_point next_list = in_between.list_start + frame_pacing::FramePacer::kTickPeriod;
    const Clock::time_point slot =
        by_present ? in_between.last_shown + pacer.FramePeriod() - in_between.cost
                   : in_between.frame_start + pacer.FramePeriod();
    const Clock::time_point amount_origin = by_present ? in_between.list_shown : in_between.list_start;
    const Clock::duration show_delay = by_present ? in_between.cost : Clock::duration{};
    auto amount_at = [&](Clock::time_point start) {
      return in_between.list_amount +
             std::chrono::duration<float>(start + show_delay - amount_origin).count() /
                 std::chrono::duration<float>(frame_pacing::FramePacer::kTickPeriod).count();
    };
    // One that would end after the next list is due is drawn too (the list's
    // frame waits for it): skipping those, by a cost that counted waits for
    // the GPU, dropped frames on slow machines (the Thor, the Athlon) with
    // the GPU idle.
    const bool past_tick = amount_at(slot) >= 1.0f;
    if (past_tick) {
      const bool log = debug::InBetweenLog_On();
      const Clock::time_point wait_start = log ? Clock::now() : Clock::time_point{};
      if (log) [[unlikely]] {
        debug::InBetweenLog_Skip(past_tick ? debug::InBetweenSkip::kAmount
                                           : debug::InBetweenSkip::kCost);
      }
      {
        debug::phases::Scope phase(debug::phases::kRenderWaitTick);
        // Until the next list, or a little past when it's due.
        const auto wait = std::chrono::duration_cast<std::chrono::milliseconds>(
            next_list - Clock::now() + std::chrono::milliseconds(2));
        if (!past_tick && wait.count() > 0) {
          if (!Event_Wait(ctx, tick_done, uint32_t(wait.count()))) {
            continue;  // late: look again
          }
        } else {
          Event_Wait(ctx, tick_done);
        }
      }
      if (log) [[unlikely]] {
        debug::InBetweenLog_WaitTick(
            std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - wait_start)
                .count());
      }
      Renderer_DrawList(ctx, renderer, in_between);
      continue;
    }
    bool listed;
    const Clock::time_point slot_wait_start =
        debug::InBetweenLog_On() ? Clock::now() : Clock::time_point{};
    {
      debug::phases::Scope phase(debug::phases::kRenderWaitTick);
      const auto until = std::chrono::duration_cast<std::chrono::milliseconds>(slot - Clock::now());
      listed = Event_Wait(ctx, tick_done, uint32_t(std::max<int64_t>(until.count(), 0)));
      if (!listed && Clock::now() < slot) {
        frame_pacing::FramePacer::SleepUntil(slot);
        listed = Event_Wait(ctx, tick_done, 0);
      }
    }
    if (debug::InBetweenLog_On()) [[unlikely]] {
      debug::InBetweenLog_WaitTick(
          std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - slot_wait_start)
              .count());
    }
    if (listed) {
      Renderer_DrawList(ctx, renderer, in_between);
      continue;
    }
    const Clock::time_point start = Clock::now();
    in_between.frame_start = start;
    if (debug::SlowFrames_On()) {
      debug::SlowFrames_FrameStart();
    }
    const float amount = std::min(amount_at(start), 1.0f);
    if (native::Renderer_DrawInBetween(amount)) {
      NoteBlendStep(in_between, amount);
      pacer.OnRenderThreadFrame();
      g_frames_since_list++;
      const Clock::time_point shown = Clock::now();
      in_between.last_shown = shown;
      const Clock::duration took = shown - start;
      if (debug::InBetweenLog_On()) [[unlikely]] {
        debug::InBetweenLog_Shown();
        debug::InBetweenLog_InBetween(
            std::chrono::duration_cast<std::chrono::nanoseconds>(took).count(),
            std::chrono::duration_cast<std::chrono::nanoseconds>(in_between.cost).count());
      }
      in_between.cost = in_between.cost == Clock::duration{} ? took : (in_between.cost * 7 + took) / 8;
    }
    debug::phases::FrameDone();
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
  native::Renderer_OnListHandedOver(!frame_pacing::GameMessages_IsRenderOnlyPass());
  ctx.r3.u64 = renderer;
  {
    debug::phases::Scope phase(debug::phases::kMainWaitRender);
    lifted::original::c820920D8(ctx);
  }
  auto pacing_start = FrameTimes::Clock::now();
  g_tick_wait_for_render += pacing_start - wait_start;

  auto& pacer = GetFramePacer();
  frame_pacing::GameMessages_OnPassFinished();
  bool render_only;
  // --tick_replay=on: this pass's tick already waited for and released,
  // after the kick (Renderer_AfterStartFrame).
  const bool tick_waited = std::exchange(g_tick_waited, false);
  if (!tick_waited) {
    SlowFrames_TickWaitStarts(pacing_start);
  }
  std::optional<debug::phases::Scope> pacing_phase(std::in_place, debug::phases::kMainPacing);
  if (frame_pacing::GameMessages_InRace()) {
    hooks::TitleScreen_SkipTickWait(true);
    if (native::Renderer_TickReplayOn()) {
      // Only logic passes; from the next on, the tick waited for after the
      // kick (the first in a race waits here).
      render_only = false;
      if (!tick_waited) {
        pacer.WaitForNextTick();
      }
      g_deferred_tick = true;
    } else {
      render_only = pacer.WaitForNextFrame();  // false once the next tick is due
    }
  } else {
    // Menus run at the game's 30 fps (see game_messages.h).
    if (tick_waited) {
    } else if (hooks::TitleScreen_SkipTickWait(false)) {
      pacer.RestartTickGrid();
    } else {
      pacer.WaitForNextTick();
    }
    render_only = false;
  }
  pacing_phase.reset();
  if (!render_only && !tick_waited) {
    {
      debug::phases::Scope phase(debug::phases::kMainInterpolation);
      interpolation::BlendState_OnLogicPassStart();
      interpolation::BlendState_OnReplayTick();
    }
    pacer.OnTickReleased();
    SlowFrames_TickReleased();
  }
  if (!tick_waited) {
    pacer.OnFrameStarted();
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
  debug::FrameStateDiff_OnPassStart(render_only);
  debug::IdleTimerScan_OnPassStart(render_only, frame_pacing::GameMessages_InRace());
  debug::MenuSelectionScan_OnPassStart(render_only, frame_pacing::GameMessages_Paused(),
                                       frame_pacing::GameMessages_InputListener0());
}

}  // namespace

// --tick_replay=on: the coming logic pass's wait for its tick, after
// FrameDriver::StartFrame handed the render thread the list just recorded
// (so it's drawn at once, as before, rather than after the wait).
int frame_pacing::Renderer_FramesPerTick() {
  return g_frames_per_tick.load(std::memory_order_relaxed);
}

void frame_pacing::Renderer_AfterStartFrame() {
  if (!g_deferred_tick) {
    return;
  }
  g_deferred_tick = false;
  auto& pacer = GetFramePacer();
  SlowFrames_TickWaitStarts(FrameTimes::Clock::now());
  {
    debug::phases::Scope phase(debug::phases::kMainPacing);
    pacer.WaitForNextTick();
  }
  {
    debug::phases::Scope phase(debug::phases::kMainInterpolation);
    interpolation::BlendState_OnLogicPassStart();
    interpolation::BlendState_OnReplayTick();
  }
  pacer.OnTickReleased();
  SlowFrames_TickReleased();
  pacer.OnFrameStarted();
  g_tick_waited = true;
}

namespace {

void VideoOutput_WaitForVblank(lifted::Regs& ctx, uint32_t video_output) {
  // Keep the graphics device call that precedes the wait; drop the wait
  // itself, which held each frame for the game's 2-vblank interval.
  ctx.r3.u64 = guest::LoadU32(video_output + kVideoOutputDeviceOffset);
  lifted::Enter(ctx, lifted::e822A0718);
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

// FrameDriver::Present: r3 = the frame driver. Its work is the original,
// lifted (lifted::original, the rewiring's stage 4: no recompiled code in
// play); timed for --log_frame_times.
ITC_NATIVE_ENTRY_ALWAYS(82091A60) {
  if (!ITC_FLAG(log_frame_times)) {
    lifted::original::c82091A60(ctx);
    return;
  }
  auto start = FrameTimes::Clock::now();
  lifted::original::c82091A60(ctx);
  GetFrameTimes().Add(FrameTimes::kPresent, FrameTimes::Clock::now() - start);
}

// VideoOutput_WaitForVblank: r3 = video output.
ITC_NATIVE_ENTRY_ALWAYS(8258DAA8) {
  
  VideoOutput_WaitForVblank(ctx, ctx.r3.u32);
}
