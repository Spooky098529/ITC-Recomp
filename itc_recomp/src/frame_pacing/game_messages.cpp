#include <format>
#include "c_runtime/arrays.h"
#include "debug/render_phases.h"
#include "debug/tick_parts.h"
#include "lifted/names.h"
#include "lifted/entries.h"
#include "game_messages.h"
#include "frame_pacing/sim_step.h"
#include "frame_pacing/time_step.h"
#include "cameras/cameras.h"
#include "lifted/originals.h"
#include "hooks/native_entry.h"

#include "debug/frame_state_diff.h"
#include "debug/idle_timer_scan.h"
#include "debug/menu_selection_scan.h"
#include "debug/state_digest.h"
#include "input/pad_ticks.h"
#include "guest.h"
#include "memory/mapping.h"
#ifndef ITC_NO_HARNESSES
#include "harnesses/harness.h"
#endif
#include "framework/delegate_call.h"
#include "game_modes/game_modes.h"
#include "hooks/framework.h"
#include "hooks/input_update.h"
#include "hooks/lifted_call.h"
#include "native/layer_arrays.h"
#include "native/textures.h"
#include "race_update/draw_step.h"
#include "schema/app_states.h"
#include "schema/boot_mode.h"
#include "schema/input.h"

#include "base/flags.h"
#include "base/log.h"

#include <algorithm>
#include <bit>
#include <atomic>
#include <chrono>
#include <unordered_map>
#include <cstring>
#include <vector>
#include <string>
#include <map>
#include <optional>
#include <tuple>
#include <thread>
#include "lifted/sdk.h"

ITC_FLAG_BOOL(native_race_draw_step, true, "ITC",
              "Run the race's draw step (Race::DrawStep sub_8215B4F8, "
              "docs/functions/functions.md) natively inside its wrap instead of through the "
              "translated code (its callees through their overrides or the recompiled code; "
              "render-path code, checked by frame dumps)");
ITC_FLAG_BOOL(log_dispatch_changes, false, "ITC",
              "Log a message dispatcher's call when the message ids it delivers differ from "
              "its last call's, with the ring's start and count (a debugging aid)");
ITC_FLAG_BOOL(log_race_changes, false, "ITC",
              "Log when the game enters and leaves a race (the race's draw step starts or "
              "stops running)");
ITC_FLAG_BOOL(game_rand_by_tick, true, "ITC",
              "Render-only passes don't advance the game's own random number generator "
              "(sub_82293568's seed): the camera shake drew from it on every frame, so the "
              "race's traffic and other draws depended on the frame rate");
ITC_FLAG_BOOL(log_game_messages, false, "ITC",
              "Log game messages delivered and skipped, once a second");
ITC_FLAG_STRING(render_only_update_handlers, "", "ITC",
                "Testing: message handler targets (hex, comma-separated) that still get "
                "Update on render-only passes");
ITC_FLAG_BOOL(redraw_race_overlays, true, "ITC",
              "Record the race overlays (the marker above opponent cars) on render-only "
              "passes too");
ITC_FLAG_BOOL(redraw_rival_logo, true, "ITC",
              "Draw the rival's logo in the rival intro cutscene on render-only passes "
              "too (the cutscene still steps once a tick)");
ITC_FLAG_BOOL(log_recording_handlers, false, "ITC",
              "Log which message handlers record render commands, by message, once a "
              "second");
// Testing: main loop tick handlers or message handlers to skip on
// render-only passes, by target (comma-separated hex), to find which one
// counts frames.
ITC_FLAG_STRING(render_only_skip, "", "ITC",
                "Testing: tick handler or message handler targets (hex, "
                "comma-separated) to skip on render-only passes");
// docs/archived_docs/pause-menu-fix.md, step 0.
ITC_FLAG_BOOL(log_input, false, "ITC",
              "Log the input manager's objects once a race, the pause signs on change, "
              "and the handlers run by pass type and pause sign, once a second");
ITC_FLAG_BOOL(log_input_writes, false, "ITC",
              "Log which tick and message handlers write to the input manager and its "
              "listener objects, by pass type and pause sign, once a second");
ITC_FLAG_BOOL(log_input_reads, false, "ITC",
              "Log calls to the input processors' button tests by caller, pass type and "
              "pause, once a second");

namespace frame_pacing {
namespace {
uint32_t g_current_handler = 0;
uint32_t g_current_message = ~0u;
}  // namespace

void GameMessages_CurrentHandler(uint32_t& handler, uint32_t& message) {
  handler = g_current_handler;
  message = g_current_message;
}

namespace {

bool InTargetList(const std::string& list, uint32_t target) {
  size_t start = 0;
  while (start < list.size()) {
    size_t end = list.find(',', start);
    std::string item = list.substr(start, end == std::string::npos ? std::string::npos : end - start);
    if (!item.empty() && uint32_t(std::stoul(item, nullptr, 16)) == target) {
      return true;
    }
    if (end == std::string::npos) {
      break;
    }
    start = end + 1;
  }
  return false;
}

bool SkipOnRenderOnlyPass(uint32_t target) {
  // The flags don't change after start-up: an empty list (the default)
  // skips nothing, answered without copying it.
  static const bool none = ITC_FLAG(render_only_skip).empty();
  if (none) {
    return false;
  }
  static std::string parsed_from;
  static std::vector<uint32_t> targets;
  std::string list = ITC_FLAG(render_only_skip);
  if (list != parsed_from) {
    parsed_from = list;
    targets.clear();
    size_t start = 0;
    while (start < list.size()) {
      size_t end = list.find(',', start);
      std::string item = list.substr(start, end == std::string::npos ? std::string::npos : end - start);
      if (!item.empty()) {
        targets.push_back(uint32_t(std::stoul(item, nullptr, 16)));
      }
      if (end == std::string::npos) {
        break;
      }
      start = end + 1;
    }
  }
  return std::find(targets.begin(), targets.end(), target) != targets.end();
}

// Message dispatcher object (r3 of sub_821062E8; a mode's +36): read through
// schema::ModeDispatcher, a dual view (E5 step 4: the 852-byte modes are in
// host memory, the boot and race modes in guest memory). Its handlers (+0)
// and ring (+204) are bytes in guest order, its counts +200, +804 and +808.
constexpr uint32_t kQueueCapacity = 50;
constexpr uint32_t kMessageBytes = 12;  // id and two arguments

enum MessageId : uint32_t {
  kUpdate = 0,
  kDraw = 1,
};

bool g_render_only_pass = false;
bool g_race_draw_step_seen = false;  // during the current logic pass
bool g_in_race = false;              // as of the last logic pass
// --log_input_reads: the pause screen's Draw handler (8216CF08) delivered on
// this pass, and on the pass before (taken as paused).
constexpr uint32_t kPauseScreenDraw = 0x8216CF08;
bool g_pause_drawn_this_pass = false;
bool g_paused = false;
uint32_t g_current_tick = 0;  // the tick handler running (its target), or 0
uint32_t g_input_listener0 = 0;

// Diagnostics (--log_input): the pause signs as of the race draw step's last
// entry, and the message and tick handlers run, by pass type and those signs.
struct PauseSigns {
  uint32_t records[3] = {};  // LoadU32(0x826BAC00 + 588 + 592k)
  uint32_t mode = 0;         // LoadU32([0x826C5B2C] + 0xA3AF0)
  bool operator==(const PauseSigns&) const = default;
};
PauseSigns g_pause_signs;

// Bits: 1 render-only, 2 in a race, 8 record 0's +588 non-zero (4, the
// draw step's caller's r31 + 588, isn't carried since the rewiring: 0).
int InputLogCombo() {
  return (g_render_only_pass ? 1 : 0) | (g_in_race ? 2 : 0) |
         (g_pause_signs.records[0] ? 8 : 0);
}

constexpr int kMessageRun = 0;
constexpr int kTickRun = 1;
// (combo, kind, message id or tick function, target) -> calls.
std::map<std::tuple<int, int, uint32_t, uint32_t>, int> g_input_log_runs;
uint64_t g_input_log_passes[16] = {};
std::chrono::steady_clock::time_point g_input_log_last{};

[[gnu::noinline]] void InputLog_Count(int kind, uint32_t id, uint32_t target) {
  g_input_log_runs[{InputLogCombo(), kind, id, target}]++;
}

inline void InputLog_Run(int kind, uint32_t id, uint32_t target) {
  if (ITC_FLAG(log_input)) {
    InputLog_Count(kind, id, target);
  }
}

// --log_input_writes: guest ranges watched (the input manager and its
// listener objects; set by the sub_820990F0 override), and the words each
// handler changed in them, logged once a second.
struct InputRange {
  uint32_t start;
  uint32_t words;
  const char* name;
  int index;
};
std::vector<InputRange> g_input_ranges;
std::vector<uint32_t> g_input_before, g_input_after;
struct InputWrite {
  int count = 0;
  uint32_t before = 0, after = 0;  // the last change
};
// (combo, kind, target, range, offset) -> writes.
std::map<std::tuple<int, int, uint32_t, int, uint32_t>, InputWrite> g_input_writes;
std::chrono::steady_clock::time_point g_input_writes_last{};

void InputWatch_SetRanges(std::vector<InputRange> ranges) {
  g_input_ranges = std::move(ranges);
}

[[gnu::noinline]] void InputWatch_Copy(std::vector<uint32_t>& out) {
  size_t words = 0;
  for (const InputRange& r : g_input_ranges) {
    words += r.words;
  }
  out.resize(words);
  size_t at = 0;
  for (const InputRange& r : g_input_ranges) {
    guest::CopyU32s(r.start, out.data() + at, r.words);
    at += r.words;
  }
}

inline void InputWatch_Before() {
  if (ITC_FLAG(log_input_writes) && !g_input_ranges.empty()) {
    InputWatch_Copy(g_input_before);
  }
}

[[gnu::noinline]] void InputWatch_Compare(int kind, uint32_t target) {
  InputWatch_Copy(g_input_after);
  if (g_input_after.size() != g_input_before.size()) {
    return;
  }
  size_t at = 0;
  int combo = InputLogCombo();
  for (size_t r = 0; r < g_input_ranges.size(); r++) {
    for (uint32_t w = 0; w < g_input_ranges[r].words; w++, at++) {
      if (g_input_before[at] != g_input_after[at]) {
        InputWrite& write = g_input_writes[{combo, kind, target, int(r), 4 * w}];
        write.count++;
        write.before = g_input_before[at];
        write.after = g_input_after[at];
      }
    }
  }
}

inline void InputWatch_After(int kind, uint32_t target) {
  if (!ITC_FLAG(log_input_writes) || g_input_ranges.empty() || g_input_before.empty()) {
    return;
  }
  InputWatch_Compare(kind, target);
}

void InputWatch_Flush() {
  constexpr size_t kMaxLines = 120;
  size_t lines = 0;
  for (const auto& [key, write] : g_input_writes) {
    auto [combo, kind, target, range, offset] = key;
    if (lines++ == kMaxLines) {
      ITC_LOG_INFO("input writes: {} more", g_input_writes.size() - kMaxLines);
      break;
    }
    const InputRange& r = g_input_ranges[std::min<size_t>(range, g_input_ranges.size() - 1)];
    ITC_LOG_INFO(
        "input writes: {} in_race {} record0 {} ({} passes): {} {:08X}: {} {} +{:X} "
        "x{} (last {:08X} -> {:08X})",
        (combo & 1) ? "render-only" : "logic", (combo >> 1) & 1, (combo >> 3) & 1, g_input_log_passes[combo], kind == kMessageRun ? "message" : "tick",
        target, r.name, r.index, offset, write.count, write.before, write.after);
  }
  g_input_writes.clear();
}

// At a pass's start: counts the pass, and logs what ran once a second.
void InputLog_OnPassStart() {
  if (!ITC_FLAG(log_input)) {
    return;
  }
  auto now = std::chrono::steady_clock::now();
  if (now - g_input_log_last >= std::chrono::seconds(1)) {
    g_input_log_last = now;
    std::string line;
    auto flush = [&] {
      if (!line.empty()) {
        ITC_LOG_INFO("{}", line);
        line.clear();
      }
    };
    int last_combo = -1, last_kind = -1;
    uint32_t last_id = 0;
    for (const auto& [key, n] : g_input_log_runs) {
      auto [combo, kind, id, target] = key;
      if (combo != last_combo || kind != last_kind || id != last_id) {
        flush();
        line = std::format("input runs: {} in_race {} record0 {} ({} passes): {} {:X}:",
                           (combo & 1) ? "render-only" : "logic", (combo >> 1) & 1,
                           (combo >> 3) & 1, g_input_log_passes[combo],
                           kind == kMessageRun ? "message" : "tick", id);
        last_combo = combo;
        last_kind = kind;
        last_id = id;
      }
      line += std::format(" {:08X}x{}", target, n);
    }
    flush();
    g_input_log_runs.clear();
    InputWatch_Flush();
    std::fill(std::begin(g_input_log_passes), std::end(g_input_log_passes), 0);
  }
  g_input_log_passes[InputLogCombo()]++;
}

// As the race draw step is entered: logs the pause signs when any changed.
void InputLog_PauseSigns();

struct Counts {
  int updates = 0;
  int updates_skipped = 0;
  int draws = 0;
  int others = 0;
  std::chrono::steady_clock::time_point last_log{};
};

Counts& GetCounts() {
  static Counts counts;
  return counts;
}

void LogCounts() {
  if (!ITC_FLAG(log_game_messages)) {
    return;
  }
  Counts& c = GetCounts();
  auto now = std::chrono::steady_clock::now();
  if (now - c.last_log < std::chrono::seconds(1)) {
    return;
  }
  ITC_LOG_INFO("game messages: {} updates ({} skipped), {} draws, {} others", c.updates,
               c.updates_skipped, c.draws, c.others);
  c = {};
  c.last_log = now;
}

// Diagnostics (--log_recording_handlers): command slots recorded per message
// handler, by message id, once a second.
void LogRecording(uint32_t message, uint32_t handler, int slots) {
  static std::map<std::pair<uint32_t, uint32_t>, std::pair<int, int>> recorded;
  static auto last = std::chrono::steady_clock::now();
  auto& entry = recorded[{message, handler}];
  entry.first++;
  entry.second += slots;
  auto now = std::chrono::steady_clock::now();
  if (now - last < std::chrono::seconds(1)) {
    return;
  }
  last = now;
  for (const auto& [key, value] : recorded) {
    ITC_LOG_INFO("recording: message {} handler {:08X}: {} calls, {} slots", key.first,
                 key.second, value.first, value.second);
  }
  recorded.clear();
}

// Delivers one message to every handler, as the game does.
void Deliver(lifted::Regs& ctx, uint32_t dispatcher, uint32_t message,
             const std::string* only_targets = nullptr) {
  const schema::ModeDispatcher d(dispatcher);
  uint32_t handler_count = d.handler_count();
  for (uint32_t i = 0; i < handler_count; i++) {
    // sub_82106280 picks the object that handles this message for handler i;
    // its first virtual method takes it.
    // Its plain C++ called directly (its entry, which the original's call
    // reaches, runs it whatever --native_game_modes says): the r3 the entry
    // leaves has the part in its low word, all that's read of it.
    bool found = false;
    const uint8_t* part_bytes = nullptr;
    const uint32_t part = game_modes::StateMachineHandle(
        schema::host::LoadU32(d.handlers() + 4 * i), message, &found, &part_bytes);
    // The part (the functor pointer at +0, and its storage at +4 where
    // StateMachine::Add points it) found once, rather than each word through
    // its handle (a found part is in its machine's table, in a host owner):
    // the bytes StateMachine::Handle found it at in the table, else looked
    // up here. The functor's words are read from it where the functor is the
    // part's storage, else from the functor found once; each word where it
    // was.
    const memory::ObjectWords part_words = part_bytes
                                               ? memory::ObjectWords::FromPlain(part, part_bytes)
                                               : memory::ObjectWords(part, 20);
    uint32_t object = part_words.U32(0);
    const bool in_part = object == part + 4;
    std::optional<memory::ObjectWords> functor_words;
    if (!in_part) {
      functor_words.emplace(object, 16);
    }
    const memory::ObjectWords& words = in_part ? part_words : *functor_words;
    const uint32_t at = in_part ? 4 : 0;
    uint32_t method = guest::LoadU32(words.U32(at));
    ctx.r3.u64 = object;
    ctx.r4.u64 = dispatcher;
    ctx.lr = 0x82106388;
    // Delegates (sub_8223A3F0, sub_82233460) keep their real target at +8.
    uint32_t target = (method == 0x8223A3F0 || method == 0x82233460)
                          ? words.U32(at + 8)
                          : method;
    if (g_render_only_pass && SkipOnRenderOnlyPass(target)) {
      continue;
    }
    if (only_targets && !InTargetList(*only_targets, target)) {
      continue;
    }
    if (debug::IsHidden(target)) {
      continue;
    }
    // The command list recorders write to, and its slots used.
    constexpr uint32_t kCommandListPointer = 0x8296B918;
    constexpr uint32_t kCommandListUsedOffset = 12;
    uint32_t list = guest::LoadU32(kCommandListPointer);
    uint32_t used_before = list ? guest::LoadU32(list + kCommandListUsedOffset) : 0;
    debug::FrameStateDiff_Before();
    debug::IdleTimerScan_Before();
    debug::MenuSelectionScan_Before();
    g_current_handler = target;
    g_current_message = guest::LoadU32(message);
    InputLog_Run(kMessageRun, g_current_message, target);
    if (target == kPauseScreenDraw) {
      g_pause_drawn_this_pass = true;
    }
    InputWatch_Before();
    const debug::tick_parts::Scope timed(target, g_current_message);
    if (method == 0x82106540) {
      // The empty destructor (blr) shared by handlers with nothing to do:
      // its entry's work (every register left) without the call.
      ctx.ctr.u64 = method;
      c_runtime::EmptyDestructor();
    } else if (framework::IsDelegateInvoke(method)) {
      // The delegate thunks' work here, their function (`target`, read
      // above) called directly.
      framework::InvokeDelegate(ctx, method, target, words, at);
    } else {
      framework::CallFromContextThroughDelegates(ctx, method);
    }
    InputWatch_After(kMessageRun, target);
    g_current_handler = 0;
    g_current_message = ~0u;
    debug::MenuSelectionScan_After("message handler", target);
    debug::IdleTimerScan_After("message handler", target);
    debug::FrameStateDiff_After("message handler", target);
    if (ITC_FLAG(log_recording_handlers) && list &&
        guest::LoadU32(kCommandListPointer) == list) {
      uint32_t used_after = guest::LoadU32(list + kCommandListUsedOffset);
      if (used_after != used_before) {
        LogRecording(guest::LoadU32(message), target, int(used_after - used_before));
      }
    }
  }
}

// --log_dispatch_changes: each dispatcher's last call's message ids.
struct DispatchCall {
  uint32_t start = 0, count = 0;
  std::vector<uint32_t> ids;
};
std::unordered_map<uint32_t, DispatchCall> g_dispatch_calls;
uint64_t g_dispatch_calls_made = 0;
int g_dispatch_lines = 0;
std::chrono::steady_clock::time_point g_dispatch_second{};

void LogDispatchChange(uint32_t dispatcher, DispatchCall&& now) {
  const uint64_t call = ++g_dispatch_calls_made;
  DispatchCall& last = g_dispatch_calls[dispatcher];
  const auto time = std::chrono::steady_clock::now();
  if (time - g_dispatch_second >= std::chrono::seconds(1)) {
    g_dispatch_second = time;
    g_dispatch_lines = 0;
  }
  if (now.ids != last.ids && g_dispatch_lines < 60) {
    g_dispatch_lines++;
    auto list = [](const std::vector<uint32_t>& ids) {
      std::string s;
      for (uint32_t id : ids) {
        s += std::format("{}{}", s.empty() ? "" : " ", id);
      }
      return s;
    };
    ITC_LOG_INFO(
        "dispatch changes: call {}: dispatcher {:08X} start {} count {}: messages [{}], "
        "last call (start {} count {}) [{}]",
        call, dispatcher, now.start, now.count, list(now.ids),
        last.start, last.count, list(last.ids));
  }
  last = std::move(now);
}

// The dispatcher DispatchMessages is delivering for (0 outside it), for
// delta time's notes (sim_step.cpp).
uint32_t g_dispatcher = 0;

void DispatchMessages(lifted::Regs& ctx, uint32_t dispatcher) {
  guest::StackFrame frame(ctx, 144);
  struct CurrentDispatcher {
    uint32_t saved;
    explicit CurrentDispatcher(uint32_t now) : saved(g_dispatcher) { g_dispatcher = now; }
    ~CurrentDispatcher() { g_dispatcher = saved; }
  } current_dispatcher(dispatcher);
  uint32_t message = frame.Local(80);
  Counts& counts = GetCounts();
  const schema::ModeDispatcher d(dispatcher);
  const bool log_changes = ITC_FLAG(log_dispatch_changes);
  DispatchCall this_call;
  if (log_changes) {
    this_call.start = d.ring_start();
    this_call.count = d.ring_count();
  }
  struct LogAtEnd {
    bool on;
    uint32_t dispatcher;
    DispatchCall& call;
    ~LogAtEnd() {
      if (on) {
        LogDispatchChange(dispatcher, std::move(call));
      }
    }
  } log_at_end{log_changes, dispatcher, this_call};
  while (d.ring_count() != 0) {
    // Pop the oldest message into a local copy.
    uint32_t count = d.ring_count();
    uint32_t read = d.ring_start();
    d.set_ring_count(count - 1);
    d.set_ring_start(read + 1);
    const uint32_t slot = (read % kQueueCapacity) * kMessageBytes;
    for (uint32_t k = 0; k < kMessageBytes; k += 4) {
      guest::StoreU32(message + k, schema::host::LoadU32(d.ring() + slot + k));
    }

    uint32_t id = guest::LoadU32(message);
    if (log_changes) {
      this_call.ids.push_back(id);
    }
    if (id == kUpdate) {
      counts.updates++;
      if (g_render_only_pass) {
        counts.updates_skipped++;
        // The race overlays' Update handler (sub_8215E150) records the
        // marker above opponent cars; on render-only passes it only records
        // (per_frame_logic.cpp).
        // The rival intro cutscene's handler (82159948, sub_821594B8): on
        // render-only passes it only draws the rival's logo
        // (per_frame_logic.cpp). Built once: the flags don't change after
        // start-up.
        static const std::string only = [] {
          std::string list = ITC_FLAG(render_only_update_handlers);
          if (ITC_FLAG(redraw_race_overlays)) {
            list += list.empty() ? "8215E150,8215E158" : ",8215E150,8215E158";
          }
          if (ITC_FLAG(redraw_rival_logo)) {
            list += list.empty() ? "82159948" : ",82159948";
          }
          return list;
        }();
        if (!only.empty()) {
          // Delta time (step 3b): the pass's simulation step, camera,
          // camera passes and pose copy before the handlers that record
          // (the race overlays), not only before Draw; the step runs once a
          // pass (sim_step.cpp).
          if (DeltaTimeOn()) {
            const debug::tick_parts::Scope part("the simulation's step");
            SimStep_BeforeDraw(ctx, dispatcher);
          }
          Deliver(ctx, dispatcher, message, &only);
        }
        continue;
      }
    } else if (id == kDraw) {
      counts.draws++;
      // Delta time: a render-only pass's simulation step, camera and pose
      // copy, before its Draw (sim_step.cpp).
      if (DeltaTimeOn()) {
        const debug::tick_parts::Scope part("the simulation's step");
        SimStep_BeforeDraw(ctx, dispatcher);
      }
      debug::phases::Scope phase(debug::phases::kMainDrawStep);
      Deliver(ctx, dispatcher, message);
      continue;
    } else {
      counts.others++;
    }
    Deliver(ctx, dispatcher, message);
  }
  LogCounts();
}

}  // namespace

void GameMessages_OnPassFinished() {
  if (!g_render_only_pass) {
    // The pass that just ran was a logic pass: it decides whether we're in a race.
    if (g_in_race != g_race_draw_step_seen) {
      if (ITC_FLAG(log_race_changes)) {
        ITC_LOG_INFO("game messages: {} a race", g_race_draw_step_seen ? "entered" : "left");
      }
      if (!g_race_draw_step_seen) {
        native::TextureCache_RaceLeft();
        native::LayerArrays_RaceLeft();
      }
    }
    if (g_race_draw_step_seen && !g_in_race) {
      debug::StateDigest_OnRaceEntered();
      input::PadTicks_OnRaceEntered();
    }
    g_in_race = g_race_draw_step_seen;
    g_race_draw_step_seen = false;
    if (g_in_race) {
      debug::StateDigest_OnRaceTick();
    }
  }
}

uint64_t g_passes[2] = {0, 0};  // logic, render-only
// For other threads: the pass number << 1 | render-only, and the main thread.
std::atomic<uint64_t> g_pass_snapshot{0};
std::atomic<std::thread::id> g_main_thread{};

uint64_t GameMessages_PassNumber() {
  return g_passes[0] + g_passes[1];
}

void GameMessages_PassCounts(uint64_t& logic, uint64_t& render_only) {
  logic = g_passes[0];
  render_only = g_passes[1];
}

uint32_t GameMessages_CurrentDispatcher() {
  return g_dispatcher;
}

void GameMessages_SetRenderOnlyPass(bool render_only) {
  if (!render_only && DeltaTimeOn()) {
    SimStep_OnLogicPassStart();
  }
  // The game's own random generator advances only on logic passes, as at the
  // original 30 fps: its seed saved when a render-only pass starts, put back
  // when the next pass starts (the camera shake draws from it every frame).
  if (ITC_FLAG(game_rand_by_tick)) {
    constexpr uint32_t kGameRandSeed = 0x82638188;  // race-overlays.toml's rand_seed
    static bool saved = false;
    static uint32_t seed = 0;
    if (saved) {
      guest::StoreU32(kGameRandSeed, seed);
      saved = false;
    }
    if (render_only) {
      seed = guest::LoadU32(kGameRandSeed);
      saved = true;
    }
  }
  g_passes[render_only ? 1 : 0]++;
  g_render_only_pass = render_only;
  if (g_in_race) {
    cameras::StartPassReflections(render_only);
  }
  g_paused = g_pause_drawn_this_pass;
  g_pause_drawn_this_pass = false;
  InputLog_OnPassStart();
  g_pass_snapshot.store((GameMessages_PassNumber() << 1) | render_only, std::memory_order_relaxed);
  g_main_thread.store(std::this_thread::get_id(), std::memory_order_relaxed);
}

void GameMessages_PassFromAnyThread(uint64_t& number, bool& render_only, bool& main_thread) {
  uint64_t snapshot = g_pass_snapshot.load(std::memory_order_relaxed);
  number = snapshot >> 1;
  render_only = snapshot & 1;
  main_thread = g_main_thread.load(std::memory_order_relaxed) == std::this_thread::get_id();
}

bool GameMessages_InRace() {
  return g_in_race;
}

bool GameMessages_Paused() {
  return g_paused;
}

uint32_t GameMessages_InputListener0() {
  return g_input_listener0;
}

bool SkipTickHandlerOnRenderOnlyPass(uint32_t target) {
  return SkipOnRenderOnlyPass(target);
}

bool GameMessages_IsRenderOnlyPass() {
  return g_render_only_pass;
}

namespace {

void InputLog_PauseSigns() {
  if (!ITC_FLAG(log_input)) {
    return;
  }
  // sub_8215B4F8 reads +588 of record 0 of 0x826BAC00 (21 records of 592
  // bytes), or of records 1 and 2 when the mode word is 4.
  constexpr uint32_t kRecords = 0x826BAC00;
  constexpr uint32_t kRecordBytes = 592;
  PauseSigns signs;
  for (uint32_t k = 0; k < 3; k++) {
    signs.records[k] = guest::LoadU32(kRecords + k * kRecordBytes + 588);
  }
  uint32_t mode_object = guest::LoadU32(0x826C5B2C);
  signs.mode = mode_object ? guest::LoadU32(mode_object + 0xA3AF0) : ~0u;
  if (signs == g_pause_signs) {
    return;
  }
  g_pause_signs = signs;
  ITC_LOG_INFO(
      "input pause signs: pass {} {}: record0+588 {:08X} record1 {:08X} record2 {:08X} mode {:X}",
      GameMessages_PassNumber(), g_render_only_pass ? "render-only" : "logic", signs.records[0],
      signs.records[1], signs.records[2], signs.mode);
}

}  // namespace

}  // namespace frame_pacing

// Guest entry points. These keep the generated names so the game's calls and
// the function table reach them; they only unpack registers and forward.

// Input manager update (a main-loop handler; reads the controllers through
// sub_825BA3F8, XInputGetState): r3 = input manager. Skipped on render-only
// passes, so input is read and acted on once per 30 Hz tick as the game
// expects. Otherwise presses read on a render-only pass were lost before
// game logic saw them, and menu auto-repeat (counted in reads) ran 5x fast.
namespace {

// --log_input: the input manager's objects (layout in
// docs/archived_docs/pause-menu-fix.md, "Input::Update"), once a race.
void LogInputManager(lifted::Regs& ctx, uint32_t manager) {
  constexpr uint32_t kLogicalPads = 8, kLogicalPadBytes = 196;
  constexpr uint32_t kPhysicalPads = 988, kPhysicalPadBytes = 212;
  constexpr uint32_t kProcessors = 1840, kProcessorBytes = 416;
  constexpr uint32_t kListeners = 3924, kListenerBytes = 12;
  auto slot1 = [&](uint32_t object) {
    return guest::LoadU32(guest::LoadU32(object) + 4);
  };
  ITC_LOG_INFO("input manager {:08X}", manager);
  for (uint32_t i = 0; i < 4; i++) {
    uint32_t pad = manager + kPhysicalPads + kPhysicalPadBytes * i;
    ITC_LOG_INFO("input physical pad {} at {:08X}: vtable {:08X} slot 1 {:08X} flags {:X}", i, pad,
                 guest::LoadU32(pad), slot1(pad), guest::LoadU32(pad + 4));
  }
  for (uint32_t j = 0; j < 5; j++) {
    uint32_t processor = manager + kProcessors + kProcessorBytes * j;
    ITC_LOG_INFO("input processor {} at {:08X}: vtable {:08X} slot 1 {:08X}", j, processor,
                 guest::LoadU32(processor), slot1(processor));
  }
  for (uint32_t j = 0; j < 5; j++) {
    uint32_t s = manager + kListeners + kListenerBytes * j;
    uint32_t count = guest::LoadU32(s + 4);
    uint32_t head = guest::LoadU32(s);
    if (!count || !head) {
      ITC_LOG_INFO("input listener slot {}: count {} head {:08X}", j, count, head);
      continue;
    }
    uint32_t node = guest::LoadU32(head + 4);
    if (node == head) {
      ITC_LOG_INFO("input listener slot {}: count {} head {:08X}, empty list", j, count, head);
      continue;
    }
    uint32_t object = guest::LoadU32(node + 8);
    ITC_LOG_INFO("input listener slot {}: count {} object {:08X} vtable {:08X} slot 1 {:08X}", j,
                 count, object, guest::LoadU32(object), slot1(object));
  }
  // Each binding's slot 1 is called as sub_82591918 calls it (r3 = device,
  // returns the values' address in r3); the caller's r3 and lr are kept.
  uint64_t saved_r3 = ctx.r3.u64;
  uint64_t saved_lr = ctx.lr;
  for (uint32_t j = 0; j < 5; j++) {
    uint32_t pad = manager + kLogicalPads + kLogicalPadBytes * j;
    for (uint32_t k = 0; k < 4; k++) {
      uint32_t enabled = guest::LoadU8(pad + 4 + 8 * k);
      uint32_t device = guest::LoadU32(pad + 8 + 8 * k);
      if (!device) {
        ITC_LOG_INFO("input logical pad {} binding {}: enabled {} device 0", j, k, enabled);
        continue;
      }
      int physical = -1;
      if (device >= manager + kPhysicalPads &&
          (device - manager - kPhysicalPads) % kPhysicalPadBytes == 0 &&
          (device - manager - kPhysicalPads) / kPhysicalPadBytes < 4) {
        physical = int((device - manager - kPhysicalPads) / kPhysicalPadBytes);
      }
      uint32_t function = slot1(device);
      std::string values = "not called (disabled)";
      if (enabled) {
        ctx.r3.u64 = device;
        ctx.lr = 0x82591970;
        lifted::CallFromContext(ctx, function);
        uint32_t v = ctx.r3.u32;
        values = std::format("returns {:08X} (device + 8: {})", v, v == device + 8);
      }
      ITC_LOG_INFO(
          "input logical pad {} binding {}: enabled {} device {:08X} (physical pad {}) vtable "
          "{:08X} slot 1 {:08X} {}",
          j, k, enabled, device, physical, guest::LoadU32(device), function, values);
    }
  }
  ctx.r3.u64 = saved_r3;
  ctx.lr = saved_lr;
  for (uint32_t address :
       {0x82000A30u, 0x82000A34u, 0x82001BE0u, 0x82002200u, 0x8200223Cu, 0x82002BD4u,
        0x8206CBFCu}) {
    uint32_t bits = guest::LoadU32(address);
    ITC_LOG_INFO("input constant {:08X}: {:08X} = {}", address, bits, std::bit_cast<float>(bits));
  }
}

bool g_input_manager_logged = false;  // this race

}  // namespace

ITC_NATIVE_ENTRY_ALWAYS(820990F0) {
  
#ifndef ITC_NO_HARNESSES
  {
    base::InHarnessScope in_harness;  // ITC_NATIVE_RUNNING's harness lines
    // --run_harnesses, once (on the thread's SDK context: the harnesses keep it)
    lifted::Sdk(ctx, harness::RunRequested);
  }
#endif
  if (frame_pacing::GameMessages_IsRenderOnlyPass()) {
    return;
  }
  if (!frame_pacing::GameMessages_InRace()) {
    g_input_manager_logged = false;
  } else if (ITC_FLAG(log_input) && !g_input_manager_logged) {
    g_input_manager_logged = true;
    LogInputManager(ctx, ctx.r3.u32);
  }
  {
    // Listener 0's object (first node of listener slot 0), for diagnostics.
    // The manager is in host memory (E5 step 4): its list through the views.
    const schema::PtrList list = schema::InputManager(ctx.r3.u32).listener_list(0);
    const schema::PtrListNode head = list.head<schema::PtrListNode>();
    const schema::PtrListNode node =
        head.address && list.size() ? head.previous() : schema::PtrListNode(0);
    frame_pacing::g_input_listener0 =
        node.address && node.address != head.address ? node.value() : 0;
  }
  if (ITC_FLAG(log_input_writes)) {
    // The manager (its last part, the listener slots, ends at +3984) and
    // each listener's first object, 416 bytes (the processors' size: they
    // share the processors' vtable).
    uint32_t manager = ctx.r3.u32;
    std::vector<frame_pacing::InputRange> ranges{{manager, 3984 / 4, "manager", 0}};
    for (uint32_t j = 0; j < 5; j++) {
      uint32_t s = manager + 3924 + 12 * j;
      uint32_t head = guest::LoadU32(s);
      if (!guest::LoadU32(s + 4) || !head) {
        continue;
      }
      uint32_t node = guest::LoadU32(head + 4);
      if (node != head) {
        ranges.push_back({guest::LoadU32(node + 8), 416 / 4, "listener", int(j)});
      }
    }
    frame_pacing::InputWatch_SetRanges(std::move(ranges));
  }
  input_hooks::InputUpdate_Run(ctx);
}

// The race's draw step: r3 = its argument. Noted to tell races from menus.
// Its work: the plain C++ (src/race_update/draw_step.h) with
// --native_race_draw_step, else the original. (The input log once also
// read the record the caller's r31 pointed at: not carried since the
// rewiring; it reads the records themselves.)
ITC_NATIVE_ENTRY_ALWAYS(8215B4F8) {
  frame_pacing::InputLog_PauseSigns();
  frame_pacing::g_race_draw_step_seen = true;
  if (ITC_FLAG(native_race_draw_step)) {
    lifted_call::EnterR3<race_update::RaceDrawStep>(ctx);
  } else {
    lifted::original::c8215B4F8(ctx);
  }
}

// Message dispatcher: r3 = dispatcher object.
ITC_NATIVE_ENTRY_ALWAYS(821062E8) {
  
  frame_pacing::DispatchMessages(ctx, ctx.r3.u32);
}

// Diagnostics (--log_tick_handlers): the main loop's tick handlers that run
// on render-only passes, once a second. Each handler is an object whose
// vtable slot 1 is its tick; delegates keep their target at +8.
ITC_FLAG_BOOL(log_tick_handlers, false, "ITC",
              "Log the main loop tick handlers run on render-only passes, once a second");

namespace {
std::map<std::pair<uint32_t, uint32_t>, int> g_tick_handlers;
std::chrono::steady_clock::time_point g_tick_handlers_logged{};
}  // namespace

// TickHandler_Invoke: r3 = app, r4 = (handler object in the low word).
ITC_NATIVE_ENTRY_ALWAYS(82099A98) {
  
  if (frame_pacing::GameMessages_IsRenderOnlyPass() &&
      frame_pacing::SkipTickHandlerOnRenderOnlyPass(guest::LoadU32(ctx.r4.u32 + 8))) {
    return;
  }
  if (ITC_FLAG(log_tick_handlers) && frame_pacing::GameMessages_IsRenderOnlyPass()) {
    uint32_t handler = ctx.r4.u32;
    uint32_t tick = guest::LoadU32(guest::LoadU32(handler) + 4);
    uint32_t target = guest::LoadU32(handler + 8);
    g_tick_handlers[{tick, target}]++;
    auto now = std::chrono::steady_clock::now();
    if (now - g_tick_handlers_logged >= std::chrono::seconds(1)) {
      for (const auto& [key, n] : g_tick_handlers) {
        ITC_LOG_INFO("tick handler on render-only passes: tick {:08X} target {:08X}: {} calls",
                     key.first, key.second, n);
      }
      g_tick_handlers.clear();
      g_tick_handlers_logged = now;
    }
  }
  uint32_t target = guest::LoadU32(ctx.r4.u32 + 8);
  if (ITC_FLAG(log_input)) {
    frame_pacing::InputLog_Run(frame_pacing::kTickRun,
                               guest::LoadU32(guest::LoadU32(ctx.r4.u32) + 4), target);
  }
  debug::FrameStateDiff_Before();
  debug::IdleTimerScan_Before();
  debug::MenuSelectionScan_Before();
  frame_pacing::InputWatch_Before();
  frame_pacing::g_current_tick = target;
  const debug::tick_parts::Scope part(target);
  if (hooks::NativeFramework()) {
    hooks::TickHandlerInvoke(ctx);
  } else {
    lifted::original::c82099A98(ctx);
  }
  frame_pacing::g_current_tick = 0;
  frame_pacing::InputWatch_After(frame_pacing::kTickRun, target);
  debug::MenuSelectionScan_After("tick handler", target);
  debug::IdleTimerScan_After("tick handler", target);
  debug::FrameStateDiff_After("tick handler", target);
}

// --log_input_reads: the input processors' (and listeners') button tests,
// each r3 = processor, r4 = pointer to a button mask, returning a bool:
// 825924E0 all held (+272), 82592500 any set in +264, 82592520 pressed or
// repeating (a held button's counter at +284 + 4 * bit is 1 or has reached
// +276). Their only direct callers are the wrappers 8258CF10, 8258CEB0 and
// 8258CEE0 (same arguments). They read the state Input::Update left, which
// changes once a tick, so a caller that acts on them on every pass acts
// several times a tick.
namespace {

struct InputReadKey {
  bool render_only, paused;
  uint32_t message, handler, tick, function, caller, object, mask, result;
  auto operator<=>(const InputReadKey&) const = default;
};
std::map<InputReadKey, int> g_input_reads;
std::chrono::steady_clock::time_point g_input_reads_logged{};

void InputRead_Note(uint32_t function, uint32_t caller, uint32_t object, uint32_t mask,
                    uint32_t result) {
  using namespace frame_pacing;
  g_input_reads[{g_render_only_pass, g_paused, g_current_message, g_current_handler,
                 g_current_tick, function, caller, object, mask, result}]++;
  auto now = std::chrono::steady_clock::now();
  if (now - g_input_reads_logged < std::chrono::seconds(1)) {
    return;
  }
  g_input_reads_logged = now;
  constexpr size_t kMaxLines = 400;
  size_t lines = 0;
  for (const auto& [k, n] : g_input_reads) {
    if (lines++ == kMaxLines) {
      ITC_LOG_INFO("input reads: {} more", g_input_reads.size() - kMaxLines);
      break;
    }
    ITC_LOG_INFO(
        "input reads: {} paused {} message {:X} handler {:08X} tick {:08X}: {:08X} from {:08X} "
        "object {:08X} mask {:08X} -> {} x{}",
        k.render_only ? "render-only" : "logic", int(k.paused), k.message, k.handler, k.tick,
        k.function, k.caller, k.object, k.mask, k.result, n);
  }
  g_input_reads.clear();
}

}  // namespace

bool frame_pacing::GameMessages_LogInputReads() {
  return ITC_FLAG(log_input_reads);
}

void frame_pacing::GameMessages_NoteInputRead(uint32_t function, uint32_t caller,
                                              uint32_t object, uint32_t mask, uint32_t result) {
  InputRead_Note(function, caller, object, mask, result);
}

// The button tests and the pads' values are native (--native_input): their
// adapters, src/hooks/input_manager.cpp, note them the same way, as the
// action mappers' (src/hooks/action_mappers.cpp) note 825924E0 and 8258CF10.
