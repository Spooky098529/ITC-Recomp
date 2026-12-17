#include "debug/constant_churn.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <format>
#include <string>
#include <unordered_map>
#include <vector>

#include <unordered_set>

#include "base/flags.h"
#include "base/hash.h"
#include "base/log.h"

ITC_FLAG_BOOL(log_constant_churn, false, "ITC",
              "Every 10 s, log how much of each frame's constants differ from the same draw's on "
              "the frame before, by block and per shader (docs/shader-rework.md, step 0)");

namespace debug {

namespace {

constexpr uint32_t kRegister = 16;  // bytes: a float4
constexpr const char* kBlockNames[4] = {"draw constants", "vertex floats", "pixel floats",
                                        "bools and loops"};

struct ShaderInfo {
  bool vertex = false;
  uint64_t port_hash = 0;
  uint32_t float_first = 0;
};

struct PipelineInfo {
  const gpu::Shader* shaders[2] = {};  // vertex, pixel
};

// A draw: its pipeline and its nth bind in the frame.
struct DrawKey {
  const gpu::Pipeline* pipeline;
  uint32_t nth;
  bool operator==(const DrawKey&) const = default;
};
struct DrawKeyHash {
  size_t operator()(const DrawKey& k) const {
    return std::hash<const void*>()(k.pipeline) * 0x9E3779B97F4A7C15ull ^ k.nth;
  }
};

struct DrawBytes {
  std::array<std::vector<uint8_t>, 4> blocks;
};

// A shader's register: how many frames it was bound in and how many it
// differed from the frame before in (in any of the shader's draws).
struct RegisterKey {
  const gpu::Shader* shader;
  uint32_t reg;
  bool operator==(const RegisterKey&) const = default;
};
struct RegisterKeyHash {
  size_t operator()(const RegisterKey& k) const {
    return std::hash<const void*>()(k.shader) * 0x9E3779B97F4A7C15ull ^ k.reg;
  }
};
struct RegisterStat {
  uint64_t frames = 0, changed_frames = 0;
  uint64_t last_frame = UINT64_MAX;     // the frame last counted
  bool changed_this_frame = false;
};

struct ShaderStat {
  uint64_t draws = 0, bytes = 0, changed_bytes = 0, new_bytes = 0;
};

struct BlockStat {
  uint64_t bytes = 0, unchanged = 0, changed = 0, fresh = 0;
  // Whole blocks: binds, those differing from the same draw's the frame
  // before in any byte (in in-between frames too), those that were new
  // draws; and by content: blocks whose bytes were bound by no draw the
  // frame before nor earlier this frame (what a cache by content uploads),
  // and their bytes.
  uint64_t binds = 0, binds_changed = 0, binds_fresh = 0;
  uint64_t kept_binds = 0, kept_binds_changed = 0;
  uint64_t new_contents = 0, new_content_bytes = 0, distinct = 0;
  // Bytes on tick frames alone (not in-between): bound and changed.
  uint64_t tick_bytes = 0, tick_changed = 0;
};

struct State {
  std::unordered_map<const gpu::Shader*, ShaderInfo> shaders;
  std::unordered_map<const gpu::Pipeline*, PipelineInfo> pipelines;
  std::unordered_map<DrawKey, DrawBytes, DrawKeyHash> previous, current;
  std::unordered_map<const gpu::Pipeline*, uint32_t> nth;
  std::unordered_map<RegisterKey, RegisterStat, RegisterKeyHash> registers;
  std::unordered_map<const gpu::Shader*, ShaderStat> shader_stats;
  BlockStat blocks[4];
  uint64_t frame = 0, frames = 0, kept_frames = 0, draws = 0;
  bool in_frame = false, kept = false;
  // Each block kind's contents bound this frame and the frame before.
  std::unordered_set<uint64_t> contents[4], previous_contents[4];
  std::chrono::steady_clock::time_point logged = std::chrono::steady_clock::now();
};

State& S() {
  static State s;
  return s;
}

std::string ShaderName(const gpu::Shader* shader) {
  auto& s = S();
  auto it = s.shaders.find(shader);
  if (it == s.shaders.end()) {
    return shader ? "(ours)" : "(none)";
  }
  return std::format("{}_{:016X}", it->second.vertex ? "vs" : "ps", it->second.port_hash);
}

void Log() {
  auto& s = S();
  if (!s.frames) {
    return;
  }
  const double frames = double(s.frames);
  uint64_t bytes = 0, unchanged = 0, changed = 0, fresh = 0;
  std::string by_block;
  for (int b = 0; b < 4; b++) {
    const BlockStat& st = s.blocks[b];
    bytes += st.bytes;
    unchanged += st.unchanged;
    changed += st.changed;
    fresh += st.fresh;
    if (st.bytes) {
      by_block += std::format("; {} {:.1f} KB ({:.0f}% unchanged, {:.0f}% changed, {:.0f}% new)",
                              kBlockNames[b], double(st.bytes) / frames / 1024.0,
                              100.0 * double(st.unchanged) / double(st.bytes),
                              100.0 * double(st.changed) / double(st.bytes),
                              100.0 * double(st.fresh) / double(st.bytes));
    }
  }
  ITC_LOG_INFO(
      "constant churn: {} frames ({} in-between), {:.0f} draws a frame, {:.1f} KB bound a frame: "
      "{:.1f}% the same as the same draw's the frame before, {:.1f}% changed, {:.1f}% new "
      "draws{}",
      s.frames, s.kept_frames, double(s.draws) / frames, double(bytes) / frames / 1024.0,
      bytes ? 100.0 * double(unchanged) / double(bytes) : 0.0,
      bytes ? 100.0 * double(changed) / double(bytes) : 0.0,
      bytes ? 100.0 * double(fresh) / double(bytes) : 0.0, by_block);

  // Registers by how often they changed, per shader.
  struct Classes {
    uint32_t never = 0, every = 0, sometimes = 0;
    std::vector<uint32_t> every_regs, sometimes_regs;
  };
  std::unordered_map<const gpu::Shader*, Classes> classes;
  uint64_t never = 0, every = 0, sometimes = 0;
  for (const auto& [key, st] : s.registers) {
    if (st.frames < 4) {
      continue;
    }
    Classes& c = classes[key.shader];
    const double rate = double(st.changed_frames) / double(st.frames);
    if (st.changed_frames == 0) {
      c.never++;
      never++;
    } else if (rate >= 0.9) {
      c.every++;
      every++;
      c.every_regs.push_back(key.reg);
    } else {
      c.sometimes++;
      sometimes++;
      c.sometimes_regs.push_back(key.reg);
    }
  }
  ITC_LOG_INFO("constant churn: shader registers (seen in 4 frames or more): {} never changed, "
               "{} changed in 90% of frames or more, {} sometimes",
               never, every, sometimes);
  {
    uint32_t histogram[6] = {};  // changed in 0, <25, <50, <75, <90, >=90% of frames
    for (const auto& [key, st] : s.registers) {
      if (st.frames < 4) {
        continue;
      }
      const double rate = double(st.changed_frames) / double(st.frames);
      histogram[st.changed_frames == 0 ? 0 : rate < 0.25 ? 1 : rate < 0.5 ? 2 : rate < 0.75 ? 3
                                        : rate < 0.9    ? 4
                                                        : 5]++;
    }
    ITC_LOG_INFO("constant churn: slots by the share of frames they changed in: none {}, under "
                 "25% {}, 25-50% {}, 50-75% {}, 75-90% {}, 90% or more {}",
                 histogram[0], histogram[1], histogram[2], histogram[3], histogram[4],
                 histogram[5]);
  }
  for (int b = 0; b < 4; b++) {
    const BlockStat& st = s.blocks[b];
    if (!st.binds) {
      continue;
    }
    ITC_LOG_INFO(
        "constant churn: {}: {:.0f} binds a frame; vs the same draw the frame before: {:.1f}% "
        "differ in any byte ({:.1f}% in in-between frames), {:.1f}% new draws; by content: "
        "{:.0f} distinct blocks a frame, {:.0f} not bound the frame before ({:.1f} KB a frame); "
        "on tick frames {:.1f} KB bound, {:.1f}% of its bytes changed",
        kBlockNames[b], double(st.binds) / frames,
        100.0 * double(st.binds_changed) / double(st.binds),
        st.kept_binds ? 100.0 * double(st.kept_binds_changed) / double(st.kept_binds) : 0.0,
        100.0 * double(st.binds_fresh) / double(st.binds), double(st.distinct) / frames,
        double(st.new_contents) / frames, double(st.new_content_bytes) / frames / 1024.0,
        double(st.tick_bytes) / double(std::max<uint64_t>(1, s.frames - s.kept_frames)) / 1024.0,
        st.tick_bytes ? 100.0 * double(st.tick_changed) / double(st.tick_bytes) : 0.0);
  }
  std::vector<std::pair<const gpu::Shader*, ShaderStat>> order(s.shader_stats.begin(),
                                                               s.shader_stats.end());
  std::sort(order.begin(), order.end(),
            [](const auto& a, const auto& b) { return a.second.bytes > b.second.bytes; });
  auto ranges = [](std::vector<uint32_t> regs) {
    std::sort(regs.begin(), regs.end());
    std::string out;
    for (size_t i = 0; i < regs.size();) {
      size_t j = i;
      while (j + 1 < regs.size() && regs[j + 1] == regs[j] + 1) {
        j++;
      }
      out += std::format("{}c{}", out.empty() ? "" : ",", regs[i]);
      if (j > i) {
        out += std::format("-{}", regs[j]);
      }
      i = j + 1;
    }
    return out.empty() ? std::string("none") : out;
  };
  for (size_t i = 0; i < order.size() && i < 25; i++) {
    const auto& [shader, st] = order[i];
    const Classes& c = classes[shader];
    ITC_LOG_INFO(
        "constant churn: {}: {:.0f} draws, {:.1f} KB a frame, {:.0f}% changed, {:.0f}% new; "
        "registers never changed {}, every frame {} ({}), sometimes {} ({})",
        ShaderName(shader), double(st.draws) / frames, double(st.bytes) / frames / 1024.0,
        st.bytes ? 100.0 * double(st.changed_bytes) / double(st.bytes) : 0.0,
        st.bytes ? 100.0 * double(st.new_bytes) / double(st.bytes) : 0.0, c.never, c.every,
        ranges(c.every_regs), c.sometimes, ranges(c.sometimes_regs));
  }
  s.frames = s.kept_frames = s.draws = 0;
  for (BlockStat& st : s.blocks) {
    st = {};
  }
  s.shader_stats.clear();
  s.registers.clear();
}

}  // namespace

bool ConstantChurn_On() {
  return ITC_FLAG(log_constant_churn);
}

void ConstantChurn_Shader(const gpu::Shader* shader, bool vertex, uint64_t port_hash,
                          uint32_t float_first) {
  if (!ConstantChurn_On()) {
    return;
  }
  S().shaders[shader] = {vertex, port_hash, float_first};
}

void ConstantChurn_Pipeline(const gpu::Pipeline* pipeline, const gpu::Shader* vertex,
                            const gpu::Shader* pixel) {
  if (!ConstantChurn_On()) {
    return;
  }
  S().pipelines[pipeline] = {{vertex, pixel}};
}

void ConstantChurn_BeginFrame(bool kept) {
  if (!ConstantChurn_On()) {
    return;
  }
  auto& s = S();
  if (s.in_frame) {
    s.previous.swap(s.current);
    s.current.clear();
    s.frames++;
    for (int b = 0; b < 4; b++) {
      s.blocks[b].distinct += s.contents[b].size();
      s.previous_contents[b].swap(s.contents[b]);
      s.contents[b].clear();
    }
  }
  s.kept = kept;
  s.nth.clear();
  s.in_frame = true;
  s.frame++;
  s.kept_frames += kept;
  const auto now = std::chrono::steady_clock::now();
  if (now - s.logged >= std::chrono::seconds(10)) {
    s.logged = now;
    Log();
  }
}

void ConstantChurn_Bind(const gpu::Pipeline* pipeline, const uint8_t* const bytes[4],
                        const uint32_t sizes[4]) {
  if (!ConstantChurn_On()) {
    return;
  }
  auto& s = S();
  if (!s.in_frame) {
    return;
  }
  s.draws++;
  const DrawKey key{pipeline, s.nth[pipeline]++};
  DrawBytes& now = s.current[key];
  auto before = s.previous.find(key);
  const PipelineInfo* info = nullptr;
  if (auto p = s.pipelines.find(pipeline); p != s.pipelines.end()) {
    info = &p->second;
  }
  for (int b = 0; b < 4; b++) {
    const uint32_t size = bytes[b] ? sizes[b] : 0;
    now.blocks[b].assign(bytes[b], bytes[b] + size);
    if (!size) {
      continue;
    }
    BlockStat& st = s.blocks[b];
    st.bytes += size;
    // The float blocks' registers belong to their shader.
    const gpu::Shader* shader = info && (b == 1 || b == 2) ? info->shaders[b - 1] : nullptr;
    uint32_t first_reg = 0;
    if (shader) {
      if (auto it = s.shaders.find(shader); it != s.shaders.end()) {
        first_reg = it->second.float_first;
      }
    }
    ShaderStat* shader_stat = shader ? &s.shader_stats[shader] : nullptr;
    if (shader_stat) {
      shader_stat->bytes += size;
      shader_stat->draws++;
    }
    const std::vector<uint8_t>* old =
        before != s.previous.end() ? &before->second.blocks[b] : nullptr;
    {
      const bool fresh = !old || old->size() != size;
      const bool differs = !fresh && std::memcmp(old->data(), bytes[b], size) != 0;
      st.binds++;
      st.binds_fresh += fresh;
      st.binds_changed += differs;
      if (s.kept) {
        st.kept_binds++;
        st.kept_binds_changed += differs;
      }
      const uint64_t hash = base::Hash64(bytes[b], size);
      if (s.contents[b].insert(hash).second && !s.previous_contents[b].count(hash)) {
        st.new_contents++;
        st.new_content_bytes += size;
      }
    }
    for (uint32_t at = 0; at < size; at += kRegister) {
      const uint32_t n = std::min(kRegister, size - at);
      bool fresh = !old || old->size() < at + n;
      bool differs = !fresh && std::memcmp(old->data() + at, bytes[b] + at, n) != 0;
      if (fresh) {
        st.fresh += n;
      } else if (differs) {
        st.changed += n;
      } else {
        st.unchanged += n;
      }
      if (!s.kept) {
        st.tick_bytes += n;
        st.tick_changed += differs ? n : 0;
      }
      if (shader_stat) {
        shader_stat->changed_bytes += differs ? n : 0;
        shader_stat->new_bytes += fresh ? n : 0;
        RegisterStat& r = s.registers[{shader, first_reg + at / kRegister}];
        if (r.last_frame != s.frame) {
          r.last_frame = s.frame;
          r.frames++;
          r.changed_this_frame = false;
        }
        if (differs && !r.changed_this_frame) {
          r.changed_this_frame = true;
          r.changed_frames++;
        }
      }
    }
  }
}

}  // namespace debug
