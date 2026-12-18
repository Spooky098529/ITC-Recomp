#include <format>
#include "replay_stats.h"

#include "command_list/command_list.h"
#include "guest.h"
#include <array>
#include <map>
#include <set>
#include <vector>
#include "base/hash.h"
#include <tuple>
#include <chrono>
#include <string>
#include "base/log.h"
#include "base/flags.h"

ITC_FLAG_BOOL(log_replay_commands, false, "ITC",
              "Log how often each render command is replayed per frame, and sample "
              "arguments of the unidentified ones, every 2 s");

ITC_FLAG_INT32(log_recorded_commands, 0, "ITC",
               "Every N frames (0: never), log the commands the game recorded into the command "
               "list that frame, counted as the replay meets them, by command id, the 0x44 "
               "markers of our draws' lists aside, with the render queue's bucket and key of "
               "the chunks holding them (docs/shader-rework-step5-frame.md: 0 when nothing "
               "records into the list)");

namespace {

constexpr uint32_t kCommandCount = 38;

// The graphics library's device (see docs/gpu-functions.md).
constexpr uint32_t kDevicePointer = 0x8296BD90;
constexpr uint32_t kRenderStateSetters = 56;    // device + 56 + state
constexpr uint32_t kSamplerStateSetters = 440;  // device + 440 + state

// A render or sampler state id seen, with its setter and values.
struct StateUse {
  uint32_t setter = 0;
  uint32_t last_value = 0;
  uint32_t distinct_values = 0;
  uint64_t count = 0;
};

// Commands not identified from the code yet (docs/gpu-functions.md).
constexpr bool IsUnknown(uint32_t id) {
  switch (id) {
    case 3: case 8: case 9: case 10: case 12: case 20: case 22: case 28: case 32: case 33:
      return true;
    default:
      return false;
  }
}

struct Stats {
  std::array<uint64_t, kCommandCount> commands{};  // calls
  std::array<uint64_t, kCommandCount> items{};     // sum of arg1
  std::array<std::string, kCommandCount> sample;   // last arguments seen
  uint32_t frames = 0;
  // Kept for the whole run; logged when something new turns up.
  std::map<uint32_t, StateUse> render_states, sampler_states;
  std::map<std::tuple<uint32_t, uint32_t, uint32_t>, uint64_t> texture_fetches;
  bool new_states = false;
  std::set<std::pair<uint32_t, uint64_t>> shaders;  // (object, microcode hash)
  std::set<uint32_t> declarations, index_buffers;
  // Frame pass trace: one whole frame every 10 s.
  bool tracing = false;
  uint32_t trace_draws = 0;  // draws since the last traced command
  std::chrono::steady_clock::time_point last_trace = std::chrono::steady_clock::now();
  std::chrono::steady_clock::time_point last_log = std::chrono::steady_clock::now();
};

// Render thread only.
Stats& GetStats() {
  static Stats stats;
  return stats;
}

std::string Words(uint32_t address, uint32_t count) {
  std::string words;
  for (uint32_t i = 0; i < count; i++) {
    words += std::format(" {:08X}", guest::LoadU32(address + 4 * i));
  }
  return words;
}

// The same for words of the command list (host order, command_list.h).
std::string ListWords(uint32_t address, uint32_t count) {
  std::string words;
  for (uint32_t i = 0; i < count; i++) {
    words += std::format(" {:08X}", command_list::Load(address + 4 * i));
  }
  return words;
}

// A surface: +24 surface info (pitch, MSAA), +28 color/depth info (EDRAM
// base, format), +32 HiZ (depth).
std::string Surface(uint32_t surface) {
  if (!surface) {
    return "none";
  }
  return std::format("{:08X} [info{}]", surface, Words(surface + 24, 3));
}

// A texture: its fetch constant (+28..+48).
std::string Texture(uint32_t texture) {
  if (!texture) {
    return "none";
  }
  return std::format("{:08X} [fetch{}]", texture, Words(texture + 28, 6));
}

// One line per pass-structure command of a traced frame.
void TraceCommand(uint32_t id, uint32_t payload, uint32_t arg1, uint32_t arg2) {
  Stats& s = GetStats();
  if (id == 17 || id == 18 || id == 19 || id == 15 || id == 27) {
    s.trace_draws++;
    return;
  }
  std::string what;
  switch (id) {
    case 23:
      for (uint32_t i = 0; i < arg1; i++) {
        what += std::format(" rt{}={}", command_list::Load(payload + 16 * i),
                            Surface(command_list::Load(payload + 16 * i + 4)));
      }
      break;
    case 24:
      for (uint32_t i = 0; i < arg1; i++) {
        what += " depth=" + Surface(command_list::Load(payload + 16 * i));
      }
      break;
    case 25:
      for (uint32_t i = 0; i < arg1; i++) {
        uint32_t item = payload + 68 * i;
        uint32_t present = command_list::Load(item);
        what += std::format(" [flags {:08X}", command_list::Load(item + 4));
        if (present & 1) {
          what += " rect" + ListWords(item + 8, 4);
        }
        if (present & 2) {
          what += " dest " + Texture(command_list::Load(item + 24));
        }
        if (present & 4) {
          what += " point" + ListWords(item + 28, 2);
        }
        what += std::format(" level {} slice {}", command_list::Load(item + 36),
                            command_list::Load(item + 40));
        if (present & 8) {
          what += std::format(" clear color {:08X}", command_list::Load(item + 44));
        }
        what += std::format(" z {:08X} stencil {}]", command_list::Load(item + 48),
                            command_list::Load(item + 52));
      }
      break;
    case 26:
      for (uint32_t i = 0; i < arg1; i++) {
        uint32_t item = payload + 280 * i;
        what += std::format(" [rects {} flags {:08X} color {:08X} z {:08X} stencil {}]",
                            command_list::Load(item + 4), command_list::Load(item + 8),
                            command_list::Load(item + 268), command_list::Load(item + 272),
                            command_list::Load(item + 276));
      }
      break;
    case 29:
      what = std::format(" mask {:08X}", command_list::Load(payload));
      break;
    case 30:
      what = ListWords(payload, 4 * arg1);
      break;
    case 34:
    case 35:
      break;
    default:
      return;
  }
  ITC_LOG_INFO("frame trace: {} draws, then command {}:{}", s.trace_draws, id, what);
  s.trace_draws = 0;
}

// Kept out of line: inlined, its stack frame was set up on every replayed
// command before the flag was checked (~0.6% of the render thread with the
// log off).
[[gnu::noinline]] void OnCommandLogged(uint32_t id, uint32_t payload,
                                       uint32_t arg1, uint32_t arg2) {
  Stats& s = GetStats();
  if (s.tracing) {
    TraceCommand(id, payload, arg1, arg2);
  }
  s.commands[id]++;
  s.items[id] += arg1;
  if (id == 1 || id == 2) {
    // Items: [state, value] (render) or [sampler, state, value].
    uint32_t device = guest::LoadU32(kDevicePointer);
    for (uint32_t i = 0; i < arg1; i++) {
      uint32_t item = payload + 16 * i;
      uint32_t state = command_list::Load(item + (id == 1 ? 0 : 4));
      uint32_t value = command_list::Load(item + (id == 1 ? 4 : 8));
      auto& uses = id == 1 ? s.render_states : s.sampler_states;
      auto [it, added] = uses.try_emplace(state);
      StateUse& use = it->second;
      if (added) {
        use.setter = guest::LoadU32(device + (id == 1 ? kRenderStateSetters : kSamplerStateSetters) + state);
        use.last_value = value;
        use.distinct_values = 1;
        s.new_states = true;
      } else if (use.last_value != value && use.distinct_values < 1000) {
        use.distinct_values++;
        use.last_value = value;
      }
      use.count++;
    }
  }
  if (id == 4) {
    // Items: [sampler, texture]. The texture's fetch constant is +28..+48.
    for (uint32_t i = 0; i < arg1; i++) {
      uint32_t texture = command_list::Load(payload + 16 * i + 4);
      if (!texture) {
        continue;
      }
      auto key = std::make_tuple(guest::LoadU32(texture + 28),
                                 guest::LoadU32(texture + 32) & 0xFFF,
                                 guest::LoadU32(texture + 36));
      if (s.texture_fetches[key]++ == 0) {
        ITC_LOG_INFO("replay texture fetch (new): dword0 {:08X} dword1&FFF {:03X} dword2 {:08X}",
                     std::get<0>(key), std::get<1>(key), std::get<2>(key));
      }
    }
  }
  if (id == 8 || id == 9) {
    // [shader]. Vertex shader: microcode at +48, size in bytes at +600.
    // Pixel shader: microcode at +24, size at +64 (see docs/gpu-functions.md).
    uint32_t shader = command_list::Load(payload);
    if (shader) {
      bool vertex = id == 8;
      uint32_t ucode = guest::LoadU32(shader + (vertex ? 48 : 24));
      uint32_t size = guest::LoadU32(shader + (vertex ? 600 : 64));
      std::vector<uint8_t> bytes(size < 0x40000 ? size : 0);
      for (uint32_t i = 0; i < bytes.size(); i++) {
        bytes[i] = guest::LoadU8(ucode + i);
      }
      uint64_t hash = base::Hash64(bytes.data(), bytes.size());
      if (s.shaders.emplace(shader, hash).second) {
        std::string header;
        for (uint32_t i = 0; i < 20; i++) {
          header += std::format(" {:08X}", guest::LoadU32(shader + 4 * i));
        }
        ITC_LOG_INFO("replay {} shader (new) {:08X}: microcode {:08X}, {} bytes, hash {:016X}; "
                     "words 0-19:{}",
                     vertex ? "vertex" : "pixel", shader, ucode, size, hash, header);
      }
    }
  }
  if (id == 10 || id == 12) {
    // [declaration] or [index buffer]: log each new one's first words.
    uint32_t object = command_list::Load(payload);
    auto& seen = id == 10 ? s.declarations : s.index_buffers;
    if (object && seen.insert(object).second) {
      std::string words;
      for (uint32_t i = 0; i < 16; i++) {
        words += std::format(" {:08X}", guest::LoadU32(object + 4 * i));
      }
      ITC_LOG_INFO("replay {} (new) {:08X}: words 0-15:{}",
                   id == 10 ? "vertex declaration" : "index buffer", object, words);
    }
  }
  if (IsUnknown(id)) {
    std::string words;
    for (uint32_t i = 0; i < 8; i++) {
      words += std::format(" {:08X}", command_list::Load(payload + 4 * i));
    }
    s.sample[id] = std::format("arg1 {} arg2 {:08X} payload{}", arg1, arg2, words);
  }
}

}  // namespace

namespace {

// --log_recorded_commands' counts for the frame being replayed.
struct Recorded {
  std::array<uint32_t, kCommandCount> commands{};  // commands, by id
  std::array<uint32_t, kCommandCount> singles{};   // single commands, by id
  // The chunk running (its bucket, key) and, by chunk, the ids it held.
  uint32_t bucket = 0;
  double key = 0.0;
  std::map<std::pair<uint32_t, double>, std::map<uint32_t, uint32_t>> by_chunk;
  uint32_t markers = 0;
  uint32_t frames = 0;
};

Recorded& GetRecorded() {
  static Recorded recorded;
  return recorded;
}

// The draws (15 to 19, 27): another unit's; everything else this check's.
constexpr bool IsDraw(uint32_t id) {
  return (id >= 15 && id <= 19) || id == 27;
}

[[gnu::noinline]] void CountRecorded(uint32_t id, uint32_t arg2, bool single) {
  Recorded& r = GetRecorded();
  if (!single && id == 7 && ((arg2 >> 16) & 0xFF) == 0x44) {
    r.markers++;
    return;
  }
  (single ? r.singles : r.commands)[id]++;
  r.by_chunk[{r.bucket, r.key}][single ? 100 + id : id]++;
}

}  // namespace

bool debug::RecordedCommands_On() { return ITC_FLAG(log_recorded_commands) > 0; }

void debug::RecordedCommands_OnChunk(uint32_t bucket, double key) {
  Recorded& r = GetRecorded();
  r.bucket = bucket;
  r.key = key;
}

void debug::RecordedCommands_OnSingle(uint32_t id) {
  if (RecordedCommands_On() && id < kCommandCount) {
    CountRecorded(id, 0, true);
  }
}

void debug::ReplayStats_OnCommand(uint32_t id, uint32_t payload, uint32_t arg1,
                                  uint32_t arg2) {
  if (ITC_FLAG(log_recorded_commands) > 0 && id < kCommandCount) [[unlikely]] {
    CountRecorded(id, arg2, false);
  }
  if (ITC_FLAG(log_replay_commands) && id < kCommandCount) {
    OnCommandLogged(id, payload, arg1, arg2);
  }
}

namespace {

void RecordedCommands_OnFrame() {
  Recorded& r = GetRecorded();
  r.frames++;
  if (r.frames % uint32_t(ITC_FLAG(log_recorded_commands)) == 0) {
    uint32_t total = 0, draws = 0;
    std::string ids;
    for (uint32_t id = 0; id < kCommandCount; id++) {
      const uint32_t n = r.commands[id] + r.singles[id];
      total += n;
      if (IsDraw(id)) {
        draws += n;
      }
      if (r.commands[id]) {
        ids += std::format(" {}:{}", id, r.commands[id]);
      }
      if (r.singles[id]) {
        ids += std::format(" s{}:{}", id, r.singles[id]);
      }
    }
    // The commands in chunks holding no draw (the frame's structure's, not
    // a draw's own state).
    uint32_t alone = 0;
    for (const auto& [chunk, counts] : r.by_chunk) {
      bool any_draw = false;
      uint32_t n = 0;
      for (const auto& [id, count] : counts) {
        any_draw = any_draw || IsDraw(id >= 100 ? id - 100 : id);
        n += count;
      }
      if (!any_draw) {
        alone += n;
      }
    }
    ITC_LOG_INFO("recorded commands, frame {}: {} ({} not draws, {} in chunks with no draw; {} "
                 "markers aside):{}",
                 r.frames, total, total - draws, alone, r.markers, ids);
    for (const auto& [chunk, counts] : r.by_chunk) {
      std::string line;
      for (const auto& [id, n] : counts) {
        line += id >= 100 ? std::format(" s{}:{}", id - 100, n) : std::format(" {}:{}", id, n);
      }
      ITC_LOG_INFO("recorded commands:   bucket {} key {}:{}", chunk.first, chunk.second, line);
    }
  }
  r.commands = {};
  r.singles = {};
  r.by_chunk.clear();
  r.markers = 0;
}

}  // namespace

void debug::ReplayStats_OnFrame() {
  if (RecordedCommands_On()) [[unlikely]] {
    RecordedCommands_OnFrame();
  }
  if (!ITC_FLAG(log_replay_commands)) {
    return;
  }
  Stats& s = GetStats();
  s.frames++;
  auto now = std::chrono::steady_clock::now();
  if (s.tracing) {
    ITC_LOG_INFO("frame trace: {} draws, then the frame ends", s.trace_draws);
    s.tracing = false;
  } else if (now - s.last_trace >= std::chrono::seconds(10)) {
    ITC_LOG_INFO("frame trace: starts");
    s.tracing = true;
    s.trace_draws = 0;
    s.last_trace = now;
  }
  if (now - s.last_log < std::chrono::seconds(2)) {
    return;
  }
  std::string line;
  for (uint32_t id = 0; id < kCommandCount; id++) {
    if (s.commands[id]) {
      line += std::format(" | {}: {:.1f} ({:.1f} items)", id, double(s.commands[id]) / s.frames,
                          double(s.items[id]) / s.frames);
    }
  }
  ITC_LOG_INFO("replay commands per frame ({} frames):{}", s.frames, line);
  for (uint32_t id = 0; id < kCommandCount; id++) {
    if (!s.sample[id].empty()) {
      ITC_LOG_INFO("replay command {} sample: {}", id, s.sample[id]);
    }
  }
  if (s.new_states) {
    for (auto& [name, uses] : {std::pair{"render", &s.render_states},
                               std::pair{"sampler", &s.sampler_states}}) {
      for (auto& [state, use] : *uses) {
        ITC_LOG_INFO("replay {} state {} (0x{:X}): setter {:08X}, {} uses, {} values, last {:08X}",
                     name, state, state, use.setter, use.count, use.distinct_values,
                     use.last_value);
      }
    }
    s.new_states = false;
  }
  s.commands = {};
  s.items = {};
  s.sample = {};
  s.frames = 0;
  s.last_log = now;
}
