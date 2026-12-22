#include "debug/slow_frames.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <climits>
#include <format>
#include <string>
#include <utility>

#include "base/flags.h"
#include "base/log.h"
#include "frame_pacing/game_messages.h"
#include "native/frame_costs.h"

#if defined(_WIN32) && !defined(_M_ARM64)
#include <intrin.h>
#define ITC_DRAW_TICKS 1
#endif

ITC_FLAG_BOOL(log_slow_frames, false, "ITC",
              "In races, log every frame much slower than those around it with what the "
              "threads did since the last (textures loaded, shaders and pipelines made, the "
              "tick's list late, the logic's work, file reads), every frame that loaded or "
              "copied textures with what each part took, and every 10 s a count by kind (needs --log_level=info)");

namespace debug {

namespace {

using Clock = std::chrono::steady_clock;

// Written by other threads, taken at each present.
std::atomic<uint64_t> g_file_bytes{0};
std::atomic<int64_t> g_file_ns{0};
std::atomic<uint32_t> g_file_reads{0};
std::atomic<int64_t> g_tick_work_ns{0};  // the longest tick since the last present
std::atomic<int64_t> g_tick_wait_ns{0};  // that tick's wait for the render thread

// Render thread only.
struct RenderSide {
  int64_t list_late_ns = INT64_MIN;  // the latest list since the last present
  Clock::time_point frame_start{}, last_present{};
  bool presented_before = false;
  std::array<double, 64> intervals{};
  uint32_t interval_count = 0, interval_next = 0;
  // The 10 s count.
  Clock::time_point summary_start = Clock::now();
  struct Counts {
    uint32_t frames = 0, slow = 0, with_textures = 0, with_objects = 0, with_late_list = 0,
             with_long_tick = 0, with_reads = 0, with_none = 0;
    double worst_ms = 0;
  } counts;
};
RenderSide g_render;

double Ms(int64_t ns) {
  return ns / 1e6;
}

#ifdef ITC_DRAW_TICKS
// The lists' draws by step, with each step's stalls, and by what's new in them.
std::string Steps(const native::FrameCosts& c, double per_ms) {
  static constexpr const char* kNames[] = {"find",      "pipeline", "state",
                                           "constants", "buffers",  "draw"};
  std::string out = " | steps:";
  for (int i = 0; i < native::FrameCosts::kSteps; i++) {
    out += std::format(" {} {:.1f}", kNames[i], double(c.step_ticks[i]) / per_ms);
    if (c.step_stalls[i]) {
      out += std::format(" (stalls {}: {:.1f})", c.step_stalls[i],
                         double(c.step_stall_ticks[i]) / per_ms);
    }
  }
  return out + std::format("; streams {:.1f}; new textures {} draws {:.1f} ms, new meshes {} "
                           "draws {:.1f} ms, the rest {} draws {:.1f} ms",
                           double(c.stream_ticks) / per_ms, c.new_texture_draws,
                           double(c.new_texture_ticks) / per_ms, c.new_mesh_draws,
                           double(c.new_mesh_ticks) / per_ms, c.old_draws,
                           double(c.old_ticks) / per_ms);
}
#endif

// Direct3D 9's own costs, for the slow frame's line; empty on the others.
std::string D3d9Costs(const native::FrameCosts& c) {
#ifdef ITC_DRAW_TICKS
  // The time stamp counter's rate, over the time since the first call.
  static const auto clock_start = std::chrono::steady_clock::now();
  static const uint64_t ticks_start = __rdtsc();
  const double elapsed =
      std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - clock_start)
          .count();
  if (c.draws == 0 || elapsed < 1000) {
    return {};
  }
  const double per_ms = double(__rdtsc() - ticks_start) / elapsed;
  return std::format(
      " | D3D9: of the shaders reading constants {:.1f} ms, buffers made {} ({:.2f} MB) {:.1f} "
      "ms, draws {} in {:.1f} ms ({} with a new shader {:.1f} ms; the worst other {:.1f} ms), "
      "shaders and states set {:.1f} ms (the worst {:.1f}), textures set {:.1f} ms, {} swizzled "
      "copies {:.1f} ms, textures sent ahead {:.1f} ms; lists' textures found {:.1f} ms, lists drawn {:.1f} ms",
      Ms(c.shader_parse_ns), c.buffers, c.buffer_bytes / 1048576.0, Ms(c.buffer_ns), c.draws,
      double(c.draw_ticks) / per_ms, c.new_shader_draws, double(c.new_shader_ticks) / per_ms,
      double(c.worst_draw_ticks) / per_ms, double(c.bind_ticks) / per_ms,
      double(c.worst_bind_ticks) / per_ms, double(c.texture_set_ticks) / per_ms, c.swizzles,
      Ms(c.swizzle_ns), Ms(c.send_ns), Ms(c.resolve_ns), Ms(c.lists_ns)) +
         Steps(c, per_ms);
#else
  (void)c;
  return {};
#endif
}

void Summarize(RenderSide& r, Clock::time_point now) {
  if (now - r.summary_start < std::chrono::seconds(10)) {
    return;
  }
  const RenderSide::Counts& n = r.counts;
  ITC_LOG_INFO(
      "slow frames: {} of {} in {:.0f} s (worst {:.1f} ms); with textures loaded {}, shaders "
      "or pipelines made {}, the list late {}, a long tick {}, file reads {}, none of these {}",
      n.slow, n.frames, std::chrono::duration<double>(now - r.summary_start).count(), n.worst_ms,
      n.with_textures, n.with_objects, n.with_late_list, n.with_long_tick, n.with_reads,
      n.with_none);
  r.summary_start = now;
  r.counts = {};
}

}  // namespace

bool SlowFrames_On() {
  return ITC_FLAG(log_slow_frames);
}

void SlowFrames_AddFileRead(uint64_t bytes, int64_t ns) {
  g_file_bytes.fetch_add(bytes, std::memory_order_relaxed);
  g_file_ns.fetch_add(ns, std::memory_order_relaxed);
  g_file_reads.fetch_add(1, std::memory_order_relaxed);
}

void SlowFrames_AddTickWork(int64_t ns, int64_t wait_for_render_ns) {
  // Only the main thread writes; the render thread only takes (exchanges).
  if (ns > g_tick_work_ns.load(std::memory_order_relaxed)) {
    g_tick_work_ns.store(ns, std::memory_order_relaxed);
    g_tick_wait_ns.store(wait_for_render_ns, std::memory_order_relaxed);
  }
}

void SlowFrames_ListArrived(int64_t late_ns) {
  g_render.list_late_ns = late_ns;
}

void SlowFrames_FrameStart() {
  g_render.frame_start = Clock::now();
}

void SlowFrames_OnPresent(const native::FrameCosts* costs, int64_t present_ns) {
  RenderSide& r = g_render;
  const Clock::time_point now = Clock::now();
  const uint64_t file_bytes = g_file_bytes.exchange(0, std::memory_order_relaxed);
  const int64_t file_ns = g_file_ns.exchange(0, std::memory_order_relaxed);
  const uint32_t file_reads = g_file_reads.exchange(0, std::memory_order_relaxed);
  const int64_t tick_ns = g_tick_work_ns.exchange(0, std::memory_order_relaxed);
  const int64_t tick_wait_ns = g_tick_wait_ns.exchange(0, std::memory_order_relaxed);
  const int64_t list_late_ns = std::exchange(r.list_late_ns, INT64_MIN);
  const bool before = std::exchange(r.presented_before, true);
  const Clock::time_point last = std::exchange(r.last_present, now);
  if (!before || !frame_pacing::GameMessages_InRace()) {
    r.interval_count = 0;  // the median and the count start again in each race
    r.summary_start = now;
    r.counts = {};
    return;
  }
  const double ms = std::chrono::duration<double, std::milli>(now - last).count();
  double median = 0;
  if (r.interval_count >= 32) {
    std::array<double, 64> sorted = r.intervals;
    auto end = sorted.begin() + r.interval_count;
    auto middle = sorted.begin() + r.interval_count / 2;
    std::nth_element(sorted.begin(), middle, end);
    median = *middle;
  }
  r.intervals[r.interval_next] = ms;
  r.interval_next = (r.interval_next + 1) % r.intervals.size();
  r.interval_count = std::min<uint32_t>(r.interval_count + 1, r.intervals.size());
  RenderSide::Counts& n = r.counts;
  n.frames++;
  if (n.frames == 1) {
    D3d9Costs({});  // starts its clock
  }
  // Every frame that loaded or copied textures, slow or not: a fast PC shows
  // here what a slow one feels.
  if (costs && (costs->textures || costs->shared_textures || costs->layer_copies || costs->layer_grown || costs->shaders ||
                costs->buffers || costs->shared_buffers)) {
    const native::FrameCosts& c = *costs;
    ITC_LOG_INFO(
        "streaming frame: {:.2f} ms (median {:.2f}), drawn in {:.2f} | textures {} ({:.2f} MB) "
        "{:.2f} ms ({} converted at load): preloaded {} ({:.2f} MB), by array walks {} ({:.2f} MB), by draws {} | "
        "preload {:.2f} ms, walks {:.2f} ms ({} layer copies, {} arrays grown), images made {} "
        "in {:.2f} ms ({} textures shared one held), destroying {:.2f} ms | shaders {} in {:.2f} ms | meshes {} ({:.2f} MB) {:.2f} "
        "ms ({} buffers shared one held){}",
        ms, median, std::chrono::duration<double, std::milli>(now - r.frame_start).count(),
        c.textures, c.texture_bytes / 1048576.0, Ms(c.texture_ns), c.converted_textures, c.preload_textures,
        c.preload_bytes / 1048576.0, c.layer_textures, c.layer_bytes / 1048576.0,
        c.textures - c.preload_textures - c.layer_textures, Ms(c.preload_ns), Ms(c.layer_ns),
        c.layer_copies, c.layer_grown, c.creates, Ms(c.create_ns), c.shared_textures, Ms(c.destroy_ns),
        c.shaders, Ms(c.shader_ns), c.mesh_pieces, c.mesh_bytes / 1048576.0, Ms(c.mesh_ns),
        c.shared_buffers, D3d9Costs(c));
  }
  if (median > 0 && ms > 1.5 * median && ms > median + 4.0) {
    const native::FrameCosts c = costs ? *costs : native::FrameCosts{};
    const bool textures = c.textures > 0;
    const bool objects = c.shaders > 0 || c.pipelines > 0 || c.compiles > 0;
    const bool late_list = list_late_ns != INT64_MIN && list_late_ns > 4'000'000;
    const bool long_tick = tick_ns - tick_wait_ns > 33'333'333 / 2;  // its own work over half a tick
    const bool reads = file_reads > 0;
    n.slow++;
    n.worst_ms = std::max(n.worst_ms, ms);
    n.with_textures += textures;
    n.with_objects += objects;
    n.with_late_list += late_list;
    n.with_long_tick += long_tick;
    n.with_reads += reads;
    n.with_none += !(textures || objects || late_list || long_tick || reads);
    const std::string list =
        list_late_ns == INT64_MIN ? std::string("no list")
                                  : std::format("list {:.1f} ms late", Ms(list_late_ns));
    const std::string present =
        present_ns < 0 ? std::string("-") : std::format("{:.1f} ms", Ms(present_ns));
    ITC_LOG_INFO(
        "slow frame: {:.1f} ms since the last present (median {:.1f}); {} frame drawn in "
        "{:.1f} ms, present {} | textures {} ({:.1f} MB) {:.1f} ms, hashing {:.1f} ms | "
        "shaders made {} in {:.1f} ms (HLSL compiled {} in {:.1f} ms) | pipelines made {} in "
        "{:.1f} ms | {}, longest tick's logic {:.1f} ms (waiting for render {:.1f}) | file "
        "reads {} ({:.2f} MB) {:.1f} ms | meshes {} ({:.2f} MB) {:.1f} ms{}",
        ms, median, costs ? "tick" : "in-between",
        std::chrono::duration<double, std::milli>(now - r.frame_start).count(), present,
        c.textures, c.texture_bytes / 1048576.0, Ms(c.texture_ns), Ms(c.hash_ns), c.shaders,
        Ms(c.shader_ns), c.compiles, Ms(c.compile_ns), c.pipelines, Ms(c.pipeline_ns), list,
        Ms(tick_ns), Ms(tick_wait_ns), file_reads, file_bytes / 1048576.0, Ms(file_ns),
        c.mesh_pieces, c.mesh_bytes / 1048576.0, Ms(c.mesh_ns), D3d9Costs(c));
  }
  Summarize(r, now);
}

}  // namespace debug
