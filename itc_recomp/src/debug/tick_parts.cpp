// See tick_parts.h.

#include "debug/tick_parts.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <format>
#include <map>
#include <string>
#include <tuple>
#include <vector>

#include "base/log.h"
#include "debug/slow_frames.h"

namespace debug::tick_parts {

namespace {

using Clock = std::chrono::steady_clock;

struct Key {
  const char* name = nullptr;
  uint32_t function = 0, message = 0xFFFFFFFFu;
  bool operator<(const Key& k) const {
    // (Equal names can have different addresses in different files.)
    const int names = std::strcmp(name ? name : "", k.name ? k.name : "");
    return names ? names < 0 : std::tie(function, message) < std::tie(k.function, k.message);
  }
};
struct Part {
  double ms = 0;     // this pass
  double kind_total[2] = {};  // since the means were last logged, by the pass's kind
  uint32_t entries = 0;
};

struct Passes {
  std::map<Key, Part> parts;
  std::vector<Part*> stack;  // (a map's nodes don't move)
  Clock::time_point last;
  bool started = false, logic = false;
  std::array<double, 64> recent[2] = {};
  uint32_t count[2] = {};      // passes so far
  uint32_t averaged[2] = {};   // passes in kind_total
  Clock::time_point logged = Clock::now();

  void Spend(Clock::time_point now) {
    if (!stack.empty()) {
      stack.back()->ms += std::chrono::duration<double, std::milli>(now - last).count();
    }
    last = now;
  }
};
thread_local Passes* t_passes = nullptr;  // the main thread's

std::string NameOf(const Key& k) {
  if (k.name) {
    return k.name;
  }
  return k.message == 0xFFFFFFFFu ? std::format("{:08X}", k.function)
                                  : std::format("{:08X} (message {})", k.function, k.message);
}

}  // namespace

Scope::Scope(const char* name, uint32_t function, uint32_t message) : on_(t_passes != nullptr) {
  if (on_) [[unlikely]] {
    Passes& p = *t_passes;
    p.Spend(Clock::now());
    Part& part = p.parts[{name, function, message}];
    part.entries++;
    p.stack.push_back(&part);
  }
}

Scope::~Scope() {
  if (on_) [[unlikely]] {
    Passes& p = *t_passes;
    p.Spend(Clock::now());
    p.stack.pop_back();
  }
}

void PassEnds(bool in_race) {
  if (!SlowFrames_On() || !t_passes || !t_passes->started) {
    return;
  }
  Passes& p = *t_passes;
  const Clock::time_point now = Clock::now();
  p.Spend(now);
  p.started = false;
  if (auto wait = p.parts.find({kWaitForRender}); wait != p.parts.end()) {
    wait->second.ms = 0;
  }
  const int kind = p.logic ? 1 : 0;
  double total = 0;
  for (auto& [key, part] : p.parts) {
    total += part.ms;
  }
  if (in_race) {
    const uint32_t n = std::min<uint32_t>(p.count[kind], 64);
    std::array<double, 64> sorted = p.recent[kind];
    std::nth_element(sorted.begin(), sorted.begin() + n / 2, sorted.begin() + n);
    const double median = n ? sorted[n / 2] : 0;
    if (n >= 16 && total > 1.4 * median && total > median + 5) {
      std::vector<std::pair<double, std::string>> longest;
      for (const auto& [key, part] : p.parts) {
        const double mean = p.averaged[kind] ? part.kind_total[kind] / p.averaged[kind] : 0;
        if (part.ms >= 0.3) {
          longest.push_back({part.ms, std::format("{} {:.1f} (x{}, usually {:.1f})", NameOf(key),
                                                  part.ms, part.entries, mean)});
        }
      }
      std::ranges::sort(longest, std::greater{});
      std::string line;
      for (size_t i = 0; i < longest.size() && i < 12; i++) {
        line += (i ? ", " : "") + longest[i].second;
      }
      ITC_LOG_INFO("long pass ({}): {:.1f} ms (median {:.1f}): {}",
                   kind ? "logic" : "render only", total, median, line);
    }
    p.recent[kind][p.count[kind]++ % 64] = total;
    p.averaged[kind]++;
    for (auto& [key, part] : p.parts) {
      part.kind_total[kind] += part.ms;
    }
  }
  if (p.averaged[1] && now - p.logged > std::chrono::seconds(10)) {
    p.logged = now;
    for (int k = 0; k < 2; k++) {
      if (!p.averaged[k]) {
        continue;
      }
      std::vector<std::pair<double, std::string>> longest;
      double mean = 0;
      for (auto& [key, part] : p.parts) {
        const double each = part.kind_total[k] / p.averaged[k];
        mean += each;
        if (each >= 0.05) {
          longest.push_back({each, NameOf(key)});
        }
      }
      std::ranges::sort(longest, std::greater{});
      std::string line;
      for (size_t i = 0; i < longest.size() && i < 16; i++) {
        line += std::format("{}{} {:.2f}", i ? ", " : "", longest[i].second, longest[i].first);
      }
      ITC_LOG_INFO("usual pass ({}): {:.1f} ms over {}: {}", k ? "logic" : "render only", mean,
                   p.averaged[k], line);
      p.averaged[k] = 0;
      for (auto& [key, part] : p.parts) {
        part.kind_total[k] = 0;
      }
    }
  }
}

void PassStarts(bool logic) {
  if (!SlowFrames_On()) {
    return;
  }
  if (!t_passes) {
    t_passes = new Passes;  // for the thread's (the process's) life
  }
  Passes& p = *t_passes;
  for (auto& [key, part] : p.parts) {
    part.ms = 0;
    part.entries = 0;
  }
  p.last = Clock::now();
  p.started = true;
  p.logic = logic;
}

}  // namespace debug::tick_parts
