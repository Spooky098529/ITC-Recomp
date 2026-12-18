#include <format>
#include "passes.h"
#include "native/scene/frame.h"
#include "base/int_hash.h"
#include "base/round.h"
#include "debug/constant_churn.h"
#include "debug/render_phases.h"
#include <cstdlib>
#include <optional>
#include "vertex_arena.h"
#include "kept_frame.h"
#include "shader_ports.h"
#include "graphics/shader_patch.h"
#include "render/state.h"
#include "gpu/backend.h"
#include "frame_costs.h"
#include "base/log.h"
#include "disk_cache.h"

#include "xbox_gamma_table.h"

#include "buffers.h"
#include "gpu_memory.h"
#include "command_list/command_list.h"
#include "guest.h"
#include "renderer.h"
#include "shaders.h"
#include "layer_arrays.h"
#include "state.h"
#include "draw_registers.h"
#include "draw_constants.h"
#include "native/scene_draws.h"

#include <algorithm>
#include <bit>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <set>
#include <tuple>
#include <unordered_map>
#include <mutex>
#include <unordered_set>
#include <vector>
#include "xenos_types.h"
#include "base/flags.h"
#include "base/hash.h"
#include "base/log.h"

#if defined(_WIN32) && defined(__SSE2__)
#if defined(__SSE2__)
#include <emmintrin.h>
#endif
#endif

ITC_FLAG_DECLARE(std::string, log_level);

ITC_FLAG_BOOL(filter_ui_sprites, true, "ITC",
              "sample the 2D shaders' textures (glsl/boot/sprite.frag: the HUD's and "
              "menus' elements, the font) with linear filtering where the game asks for point, "
              "so they scale smoothly above 1280x720 (the game's own sampling is point, "
              "for 1:1 pixels at 720p)");
ITC_FLAG_BOOL(log_vertex_declarations, false, "ITC",
              "Log each vertex shader's vertex declaration once (its elements' "
              "streams, offsets, types and usages; docs/shader-rework.md)");
ITC_FLAG_BOOL(log_texture_classes, false, "ITC",
              "A debugging aid: log every 900 frames the passes draw (30 s of race ticks) each shader pair's draws a frame and each "
              "pixel shader's textures by format, size and levels (docs/scenery-batches.md, "
              "merged objects: the texture array classes)");
ITC_FLAG_BOOL(log_tick_repeats, false, "ITC",
              "Log every 5 s how far a race's render-only frames repeat their tick's first "
              "frame, draw by draw (docs/tick-replay.md: the shaders, pipeline, targets and "
              "draw; the render states; the textures and streams; each constant block)");
ITC_FLAG_STRING(msaa, "game", "ITC",
                "Multisampling for the targets the game draws with MSAA: game (its own: 2x "
                "for the 3D view, 4x for the mirror, reflections, minimap and menus), off, 2x, "
                "4x or 8x (as far as the GPU goes); targets without MSAA stay as they are");
ITC_FLAG_STRING(xbox_gamma, "off", "ITC",
                "Show the frame through the display gamma table the game sets for a kind "
                "of display, as the Xbox 360's video output does (native renderer): off "
                "(a PC monitor, sRGB: no change), hdtv (darker mid-tones and shadows), "
                "power (lighter shadows)");

namespace native {

namespace {
// --log_texture_classes (render thread only).
struct TextureClasses {
  struct Texture {
    uint32_t format, width, height, levels;
  };
  // By (vertex port, pixel port): draws, main view draws.
  std::map<std::pair<uint64_t, uint64_t>, std::pair<uint64_t, uint64_t>> pairs;
  // By pixel port: its textures (by image), and fetches GetImage refused
  // (resolve destinations, cubes).
  std::map<uint64_t, std::map<const void*, Texture>> textures;
  std::map<uint64_t, uint64_t> refused;
  uint64_t frames = 0;
  // This frame's, by (pixel port, main view): its draws' texture sets (by
  // image) and class sets (format, size, levels each), and their sums
  // over frames: draws, distinct sets, distinct class sets.
  struct Frame {
    uint64_t draws = 0;
    std::set<std::vector<const void*>> sets;
    std::set<std::vector<uint64_t>> classes;
  };
  std::map<std::pair<uint64_t, bool>, Frame> frame;
  std::map<std::pair<uint64_t, bool>, std::array<uint64_t, 3>> sums;
  // Joins within a shape (a vertex stream: the draws of one model's shape):
  // by pixel port, its main view draws' distinct groups by (shaders,
  // pipeline key) plus 0 the textures and constants, 1 the textures, 2 the
  // classes and constants, 3 the classes.
  struct ShapeFrame {
    uint64_t draws = 0;
    std::array<std::set<uint64_t>, 4> groups;
    // Its first draw's float constants (vertex, pixel), to compare the
    // others with.
    std::vector<float> first[2];
  };
  // By pixel port: draws compared, and each register's count of draws
  // whose value differs from its shape's first draw's (vertex 0-255,
  // pixel 256-511).
  std::map<uint64_t, std::pair<uint64_t, std::array<uint64_t, 512>>> differs;
  std::map<std::pair<uint64_t, uint32_t>, ShapeFrame> shapes;
  std::map<uint64_t, std::array<uint64_t, 5>> shape_sums;
  void EndFrame() {
    for (auto& [key, f] : shapes) {
      auto& sum = shape_sums[key.first];
      sum[0] += f.draws;
      for (int k = 0; k < 4; k++) sum[1 + k] += f.groups[k].size();
    }
    shapes.clear();
    for (auto& [key, f] : frame) {
      auto& sum = sums[key];
      sum[0] += f.draws;
      sum[1] += f.sets.size();
      sum[2] += f.classes.size();
    }
    frame.clear();
  }

  void Log() {
    for (const auto& [port, d] : differs) {
      std::string line;
      for (uint32_t r = 0; r < 512; r++) {
        if (d.second[r] * 20 >= d.first) {  // in 5% of the draws or more
          line += std::format(" {}c{} {:.0f}%", r < 256 ? "v" : "p", r & 255,
                              100.0 * double(d.second[r]) / double(d.first));
        }
      }
      ITC_LOG_INFO("texture classes: differs ps_{:016X} ({} draws):{}", port, d.first, line);
    }
    for (const auto& [port, sum] : shape_sums) {
      ITC_LOG_INFO("texture classes: joins ps_{:016X}: {:.1f} main view draws a frame; groups "
                   "a shape: same textures and constants {:.1f}, same textures {:.1f}, same "
                   "classes and constants {:.1f}, same classes {:.1f}",
                   port, double(sum[0]) / double(frames), double(sum[1]) / double(frames),
                   double(sum[2]) / double(frames), double(sum[3]) / double(frames),
                   double(sum[4]) / double(frames));
    }
    for (const auto& [key, sum] : sums) {
      ITC_LOG_INFO("texture classes: sets ps_{:016X} {}: {:.1f} draws a frame, {:.1f} distinct "
                   "texture sets, {:.1f} distinct class sets",
                   key.first, key.second ? "main" : "other", double(sum[0]) / double(frames),
                   double(sum[1]) / double(frames), double(sum[2]) / double(frames));
    }
    ITC_LOG_INFO("texture classes: {} frames", frames);
    for (const auto& [ports, counts] : pairs) {
      ITC_LOG_INFO("texture classes: pair vs_{:016X} ps_{:016X}: {:.1f} draws a frame, {:.1f} "
                   "main view",
                   ports.first, ports.second, double(counts.first) / double(frames),
                   double(counts.second) / double(frames));
    }
    std::map<std::tuple<uint32_t, uint32_t, uint32_t, uint32_t>, uint64_t> all;
    for (const auto& [port, images] : textures) {
      std::map<std::tuple<uint32_t, uint32_t, uint32_t, uint32_t>, uint64_t> classes;
      for (const auto& [image, t] : images) {
        classes[{t.format, t.width, t.height, t.levels}]++;
      }
      std::string line;
      for (const auto& [c, n] : classes) {
        line += std::format(" [fmt {} {}x{} L{}: {}]", std::get<0>(c), std::get<1>(c),
                            std::get<2>(c), std::get<3>(c), n);
      }
      ITC_LOG_INFO("texture classes: ps_{:016X}: {} textures, {} refused fetches:{}", port,
                   images.size(), refused[port], line);
    }
    std::map<const void*, Texture> distinct;
    for (const auto& [port, images] : textures) {
      distinct.insert(images.begin(), images.end());
    }
    for (const auto& [image, t] : distinct) {
      all[{t.format, t.width, t.height, t.levels}]++;
    }
    for (const auto& [c, n] : all) {
      ITC_LOG_INFO("texture classes: all: fmt {} {}x{} L{}: {} textures", std::get<0>(c),
                   std::get<1>(c), std::get<2>(c), std::get<3>(c), n);
    }
  }
};
TextureClasses g_texture_classes;
}  // namespace


namespace {

// --log_tick_repeats (docs/tick-replay.md, "First step"): each draw's inputs
// hashed in parts, a frame's draws kept, and each render-only frame compared
// with the last logic frame (its tick's first), draw by draw in order.
class TickRepeats {
 public:
  // The parts of a draw: what it is (shaders, pipeline, targets, type and
  // counts, index buffer), its render states, its textures' and streams'
  // fetch words and buffers, and the four constant blocks' bytes (system,
  // vertex floats, pixel floats, bool/loop).
  enum Part { kDraw, kStates, kResources, kSystem, kVertexFloats, kPixelFloats, kBoolLoop,
              kParts };
  struct Hashes {
    uint64_t part[kParts];
    bool inline_vertices;
    uint64_t pixel_shader;
  };

  void OnDraw(bool logic_frame, const Hashes& hashes) {
    if (!started_) {
      started_ = true;
      frame_logic_ = logic_frame;
    }
    frame_.push_back(hashes);
  }

  void OnFrameStart() {
    if (started_) {
      if (frame_logic_) {
        tick_.swap(frame_);
        have_tick_ = true;
      } else if (have_tick_) {
        Compare();
      }
    }
    frame_.clear();
    started_ = false;
    MaybeLog();
  }

 private:
  void Compare() {
    frames_++;
    frames_same_count_ += frame_.size() == tick_.size();
    const size_t n = std::min(frame_.size(), tick_.size());
    size_t first_diff = n;
    bool all_structure = frame_.size() == tick_.size();
    for (size_t i = 0; i < n; i++) {
      const Hashes& a = frame_[i];
      const Hashes& b = tick_[i];
      draws_++;
      inline_ += a.inline_vertices;
      bool structure = true;
      for (int p = 0; p < 3; p++) {
        const bool same = a.part[p] == b.part[p];
        part_same_[p] += same;
        structure = structure && same;
      }
      if (!structure) {
        if (a.part[0] == b.part[0] && a.part[1] == b.part[1]) {
          resources_only_++;
          resources_only_inline_ += a.inline_vertices;
          resources_by_shader_[a.pixel_shader]++;
        }
        all_structure = false;
        if (first_diff == n) first_diff = i;
        continue;
      }
      structure_same_++;
      bool constants = true;
      for (int p = 3; p < kParts; p++) {
        const bool same = a.part[p] == b.part[p];
        part_same_[p] += same;
        constants = constants && same;
      }
      all_same_ += constants;
    }
    draws_unmatched_ += std::max(frame_.size(), tick_.size()) - n;
    frames_structure_same_ += all_structure;
    if (first_diff < n) {
      first_diff_sum_ += double(first_diff) / double(n ? n : 1);
      frames_diverged_++;
    }
  }

  void MaybeLog() {
    const auto now = std::chrono::steady_clock::now();
    if (now - last_log_ < std::chrono::seconds(5)) {
      return;
    }
    last_log_ = now;
    if (!frames_) {
      return;
    }
    auto pct = [](uint64_t a, uint64_t b) { return b ? 100.0 * double(a) / double(b) : 0.0; };
    ITC_LOG_INFO(
        "native renderer: tick repeats: {} render-only frames, {:.1f}% with the tick's draw "
        "count, {:.1f}% the same draws throughout (constants aside); {} draws in order "
        "({} unmatched past the shorter list, {:.1f}% inline): the same draw {:.1f}%, states "
        "{:.1f}%, textures and streams {:.1f}%, all three {:.1f}%; of those, the same system "
        "constants {:.1f}%, vertex floats {:.1f}%, pixel floats {:.1f}%, bool/loop {:.1f}%, "
        "everything {:.1f}%; frames diverging {:.1f}% of the way in on average",
        frames_, pct(frames_same_count_, frames_), pct(frames_structure_same_, frames_), draws_,
        draws_unmatched_, pct(inline_, draws_), pct(part_same_[kDraw], draws_),
        pct(part_same_[kStates], draws_), pct(part_same_[kResources], draws_),
        pct(structure_same_, draws_), pct(part_same_[kSystem], structure_same_),
        pct(part_same_[kVertexFloats], structure_same_),
        pct(part_same_[kPixelFloats], structure_same_), pct(part_same_[kBoolLoop], structure_same_),
        pct(all_same_, structure_same_),
        frames_diverged_ ? 100.0 * first_diff_sum_ / double(frames_diverged_) : 100.0);
    {
      std::vector<std::pair<uint64_t, uint64_t>> top;
      for (const auto& [k, v] : resources_by_shader_) top.push_back({v, k});
      std::sort(top.rbegin(), top.rend());
      std::string line;
      for (size_t i = 0; i < top.size() && i < 8; i++) {
        line += std::format(" {:016X}:{}", top[i].second, top[i].first);
      }
      ITC_LOG_INFO("native renderer: tick repeats: {} draws differ in textures or streams only "
                   "({} inline); by pixel shader:{}",
                   resources_only_, resources_only_inline_, line);
    }
    *this = TickRepeats{tick_, have_tick_, now};
  }

  TickRepeats(std::vector<Hashes> tick, bool have_tick, std::chrono::steady_clock::time_point at)
      : tick_(std::move(tick)), have_tick_(have_tick), last_log_(at) {}

 public:
  TickRepeats() = default;

 private:
  std::vector<Hashes> tick_, frame_;
  bool have_tick_ = false, started_ = false, frame_logic_ = false;
  std::chrono::steady_clock::time_point last_log_{};
  uint64_t frames_ = 0, frames_same_count_ = 0, frames_structure_same_ = 0, frames_diverged_ = 0;
  uint64_t draws_ = 0, draws_unmatched_ = 0, inline_ = 0, structure_same_ = 0, all_same_ = 0;
  uint64_t part_same_[kParts] = {};
  uint64_t resources_only_ = 0, resources_only_inline_ = 0;
  std::unordered_map<uint64_t, uint64_t, base::IntHash> resources_by_shader_;
  double first_diff_sum_ = 0;
};

// Every depth surface (24_8 and 24_8_FLOAT) is drawn as this.
constexpr gpu::Format kDepthFormat = gpu::Format::kD32FloatS8Uint;

// The main view, which is shown: its surface (pitch 1040, 2x MSAA, 7e3
// color, drawn as RGBA16F) and the part of it drawn (its viewport).
constexpr uint32_t kMainViewPitch = 1040;
// The glow's history cross-fade: blends last frame's glow (a 256x144
// texture) over this frame's downsample (see "The bloom" in
// docs/native-renderer.md's known issues).
constexpr uint64_t kGlowCrossFade = 0xE0D070FB58A4EA03ull;
// The 2D shaders with a texture (glsl/boot/sprite.frag): the HUD's and
// menus' elements, the billboards, the font.
bool IsSpritePixelShader(uint64_t hash) {
  switch (hash) {
    case 0x9567C79307ACC6F5ull:  // texture times vertex color
    case 0x800BAA981E59B832ull:  // texture
    case 0xE2CEF62EAE21A6ABull:  // the font (a channel as the alpha)
    case 0x95CDB2FE143FD9E7ull:
    case 0xCA0FB1474BA9BB09ull:
    case 0x958E44CCD28B2BE7ull:
      return true;
    default:
      return false;
  }
}
constexpr uint32_t kMainViewWidth = 1024, kMainViewHeight = 576;
// What's shown is copied into an image of this size.
constexpr uint32_t kShownWidth = 1280, kShownHeight = 720;
constexpr gpu::Format kShownFormat = gpu::Format::kR16G16B16A16Float;

// EDRAM: 2048 tiles of 80x16 samples at 32 bits a sample.

// Device fields: the bound surfaces (render targets 0-3, then depth).
constexpr uint32_t kDeviceDepthStencil = 12200;

// A surface object's words (see "Resources" in docs/gpu-functions.md):
// +24 RB_SURFACE_INFO (pitch in bits 0-13, MSAA in bits 16-17), +28
// RB_COLOR_INFO or RB_DEPTH_INFO (EDRAM base in bits 0-11, format in bits
// 16-19).
// A render target as the game made it (graphics::CreateSurface): +24 the
// pitch and samples, +28 the format (and its EDRAM base, which we don't
// use: docs/pc-renderer.md, step 4), +36 the size (width - 1 from bit 18,
// height - 1 from bit 3).
struct Surface {
  uint32_t pitch, msaa, edram_base, format, width, height;
};
Surface ReadSurface(uint32_t object) {
  uint32_t surface_info = guest::LoadU32(object + 24);
  uint32_t info = guest::LoadU32(object + 28);
  uint32_t size = guest::LoadU32(object + 36);
  return {surface_info & 0x3FFF, (surface_info >> 16) & 3, info & 0xFFF, (info >> 16) & 0xF,
          (size >> 18) + 1, ((size >> 3) & 0x7FFF) + 1};
}

// How a color format is drawn. 7e3 and its high-precision blending
// variant (which draws switch between, see render states 308-320) share
// one; the fixed-point -32..32 formats are drawn as floats.
gpu::Format ColorFormat(uint32_t format) {
  switch (xenos::ColorRenderTargetFormat(format)) {
    case xenos::ColorRenderTargetFormat::k_8_8_8_8:
    case xenos::ColorRenderTargetFormat::k_8_8_8_8_GAMMA:
      return gpu::Format::kR8G8B8A8Unorm;
    case xenos::ColorRenderTargetFormat::k_2_10_10_10:
    case xenos::ColorRenderTargetFormat::k_2_10_10_10_AS_10_10_10_10:
      return gpu::Format::kA2B10G10R10Unorm;
    case xenos::ColorRenderTargetFormat::k_2_10_10_10_FLOAT:
    case xenos::ColorRenderTargetFormat::k_2_10_10_10_FLOAT_AS_16_16_16_16:
    case xenos::ColorRenderTargetFormat::k_16_16_16_16:
    case xenos::ColorRenderTargetFormat::k_16_16_16_16_FLOAT:
      return gpu::Format::kR16G16B16A16Float;
    case xenos::ColorRenderTargetFormat::k_16_16:
    case xenos::ColorRenderTargetFormat::k_16_16_FLOAT:
      return gpu::Format::kR16G16Float;
    case xenos::ColorRenderTargetFormat::k_32_FLOAT:
      return gpu::Format::kR32Float;
    case xenos::ColorRenderTargetFormat::k_32_32_FLOAT:
      return gpu::Format::kR32G32Float;
    default:
      return gpu::Format::kUndefined;
  }
}

// The components a color format has (0 for others).
uint32_t FormatComponents(gpu::Format format) {
  switch (format) {
    case gpu::Format::kR8Unorm:
    case gpu::Format::kR16Unorm:
    case gpu::Format::kR16Float:
    case gpu::Format::kR32Float:
      return 1;
    case gpu::Format::kR8G8Unorm:
    case gpu::Format::kR16G16Unorm:
    case gpu::Format::kR16G16Float:
    case gpu::Format::kR32G32Float:
      return 2;
    case gpu::Format::kR8G8B8A8Unorm:
    case gpu::Format::kA2B10G10R10Unorm:
    case gpu::Format::kR16G16B16A16Unorm:
    case gpu::Format::kR16G16B16A16Float:
    case gpu::Format::kR32G32B32A32Float:
      return 4;
    default:
      return 0;
  }
}

bool IsUnorm(gpu::Format format) {
  switch (format) {
    case gpu::Format::kR8Unorm:
    case gpu::Format::kR16Unorm:
    case gpu::Format::kR8G8Unorm:
    case gpu::Format::kR16G16Unorm:
    case gpu::Format::kR8G8B8A8Unorm:
    case gpu::Format::kA2B10G10R10Unorm:
    case gpu::Format::kR16G16B16A16Unorm:
      return true;
    default:
      return false;
  }
}

uint32_t SampleCount(uint32_t msaa) {
  return msaa == 2 ? 4 : msaa == 1 ? 2 : 1;
}

// --msaa's samples for a surface the game draws with MSAA (`msaa` its
// RB_SURFACE_INFO value, not 0): the game's own, or the player's choice;
// 0 for a value the flag doesn't know (then the game's).
uint32_t PlayerSamples(uint32_t msaa) {
  const std::string& setting = ITC_FLAG(msaa);
  if (setting == "off") return 1;
  if (setting == "2x") return 2;
  if (setting == "4x") return 4;
  if (setting == "8x") return 8;
  return SampleCount(msaa);
}

// What of a target a clear takes (bits).
enum : uint32_t { kAspectColor = 1, kAspectDepth = 2, kAspectStencil = 4 };

// A clear's values: a color target's, or a depth target's depth and
// stencil.
struct ClearValue {
  float color[4] = {};
  float depth = 0.0f;
  uint32_t stencil = 0;
};

// Per frame in flight: the draws' constants, in blocks of this size (about
// 1,750 draws each, fewer reused); a frame that fills its blocks gets
// another, kept for later frames. Host-visible, so pinned system memory on
// a discrete GPU: 16 MB since docs/pc-renderer.md (64 before).
constexpr uint64_t kConstantBlockSize = 16u << 20;
// Fixed descriptor ranges of the constant buffers (set 1), so one set per
// frame serves every draw through dynamic offsets.
constexpr uint32_t kFloatConstantsRange = 256 * 16;
constexpr uint32_t kBoolLoopConstantsRange = sizeof(render::BoolLoopConstants);
// The constant blocks: system, vertex floats, pixel floats, bool/loop.
constexpr uint32_t kConstantBlocks = 4;
// The fetch constants the draw reads (textures 0-31, 6 words each; vertex
// fetch constants 2 words each, the same space).
constexpr uint32_t kFetchConstantsBytes = 32 * 6 * 4;

// The built-in index lists (rectangle and quad lists) live in the vertex
// arena (vertex_arena.h), with the frame's inline vertices.
constexpr uint32_t kQuadIndices = VertexArena::kQuadIndices;

// An inline draw's vertices: vertex fetch constant 95 (stream 0), as the
// library's BeginVertices (sub_825BD8F0) writes it into the command buffer
// instead of the shadow, with 93 and 94 as [1, 0] (the same register write)
// and VGT_INDX_OFFSET 0; endianness 8-in-32.
constexpr uint32_t kInlineFetchConstant = 95;

// A vertex shader's vertex input (docs/pc-renderer.md, step 2): a fetch's
// attributes at locations 3n to 3n + 2 (xe_interface.glsl's XE_VF_IN), so
// up to 8 fetches; a rectangle list's shaders (the screen quads') have at
// most 4, three bindings each.
constexpr uint32_t kMaxVertexFetches = 8;
constexpr uint32_t kMaxVertexBindings = 3 * kMaxVertexFetches;

// The attribute format holding a fetch's raw words.
gpu::Format RawWordsFormat(uint32_t words) {
  switch (words) {
    case 1:
      return gpu::Format::kR32Uint;
    case 2:
      return gpu::Format::kR32G32Uint;
    case 3:
      return gpu::Format::kR32G32B32Uint;
    default:
      return gpu::Format::kR32G32B32A32Uint;
  }
}

// A draw: command 18's item (an indexed draw) or an inline one.
struct DrawCall {
  uint32_t type;
  // Command 18: the item's base vertex << 16 | start index, and its
  // primitive count.
  uint32_t base_start = 0, primitive_count = 0;
  // Inline vertices: their count, and their offset in the vertex arena.
  bool inline_vertices = false;
  uint32_t vertex_count = 0, vertex_address = 0;
  uint32_t inline_stride = 0;  // bytes
};

// Command 18's item: [primitive type, base vertex << 16 | start index,
// primitive count]; the index count is count * a + b (the table at
// 0x82000950, see docs/gpu-functions.md).
struct PrimitiveInfo {
  gpu::Topology topology;
  uint32_t a, b;
  bool strip;
  bool polygonal;
};

bool GetPrimitiveInfo(uint32_t type, PrimitiveInfo& out) {
  switch (type) {
    case 1:
      out = {gpu::Topology::kPointList, 1, 0, false, false};
      return true;
    case 2:
      out = {gpu::Topology::kLineList, 2, 0, false, false};
      return true;
    case 3:
      out = {gpu::Topology::kLineStrip, 1, 1, true, false};
      return true;
    case 4:
      out = {gpu::Topology::kTriangleList, 3, 0, false, true};
      return true;
    case 5:
      out = {gpu::Topology::kTriangleFan, 1, 2, true, true};
      return true;
    case 6:
      out = {gpu::Topology::kTriangleStrip, 1, 2, true, true};
      return true;
    case 8:  // rectangle list: inline draws only, as two-triangle strips
      out = {gpu::Topology::kTriangleStrip, 3, 0, false, true};
      return true;
    case 13:  // quad list: inline draws only, as a triangle list
      out = {gpu::Topology::kTriangleList, 4, 0, false, true};
      return true;
    default:
      return false;
  }
}


// Everything that selects a pipeline (the backend's description).
using PipelineKey = gpu::PipelineDesc;
struct PipelineKeyHash {
  size_t operator()(const PipelineKey& key) const {
    return size_t(base::Hash64(&key, sizeof(key)));
  }
};
// Two pipeline keys the same (they have no padding: compared as words,
// inline, rather than through memcmp).
static_assert(sizeof(PipelineKey) % 8 == 0);
inline bool SamePipelineKey(const PipelineKey& a, const PipelineKey& b) {
  uint64_t differ = 0;
  for (size_t i = 0; i < sizeof(PipelineKey); i += 8) {
    uint64_t x, y;
    std::memcpy(&x, reinterpret_cast<const uint8_t*>(&a) + i, 8);
    std::memcpy(&y, reinterpret_cast<const uint8_t*>(&b) + i, 8);
    differ |= x ^ y;
  }
  return differ == 0;
}

// Whether `size` bytes at a and b are the same (memcmp's == 0). The constant
// blocks' compares (up to 4 KB, most draws): on Windows the C runtime's
// memcmp works out the order 8 bytes at a time (~3% of the render thread on
// an Athlon II), so equality is compared 64 bytes a step in SSE2 there;
// glibc's memcmp is as fast elsewhere.
inline bool SameBytes(const void* a, const void* b, size_t size) {
#if defined(_WIN32) && defined(__SSE2__)
  const uint8_t* p = static_cast<const uint8_t*>(a);
  const uint8_t* q = static_cast<const uint8_t*>(b);
  size_t i = 0;
  auto eq = [&](size_t at) {
    return _mm_cmpeq_epi8(_mm_loadu_si128(reinterpret_cast<const __m128i*>(p + at)),
                          _mm_loadu_si128(reinterpret_cast<const __m128i*>(q + at)));
  };
  for (; i + 64 <= size; i += 64) {
    __m128i all = _mm_and_si128(_mm_and_si128(eq(i), eq(i + 16)),
                                _mm_and_si128(eq(i + 32), eq(i + 48)));
    if (_mm_movemask_epi8(all) != 0xFFFF) {
      return false;
    }
  }
  for (; i + 16 <= size; i += 16) {
    if (_mm_movemask_epi8(eq(i)) != 0xFFFF) {
      return false;
    }
  }
  return i == size || !std::memcmp(p + i, q + i, size - i);
#else
  return !std::memcmp(a, b, size);
#endif
}



// A surface's image: what's drawn while it's bound, and resolved from.
struct Target {
  bool depth;
  Surface surface;
  gpu::Format format;
  uint32_t samples;
  gpu::Extent2D guest_extent;  // the surface's, in the guest's pixels
  gpu::Extent2D extent;        // the image's: guest_extent times scale
  float scale;              // the resolution scale it's drawn at
  // Drawn into (a depth image's depth and stencil); its view for drawing,
  // and for resolving and sampling (a depth image's depth alone).
  gpu::Image* image = nullptr;
  // Its image was handed to a resolve destination (HandOver) and it hasn't
  // been cleared since: what it held is in that image, copied back before
  // it's drawn into or read (RestoreContents) while the destination holds
  // it.
  gpu::Image* handed_image = nullptr;
  uint32_t handed_fetch[6] = {};
  float handed_scale = 1.0f;
  uint32_t aspects() const { return depth ? kAspectDepth | kAspectStencil : kAspectColor; }
};


// The lowest and highest of `count` indices as the GPU reads them, leaving
// out the restart index (all ones) when `skip_restart`; {UINT32_MAX, 0} if
// there are none. One plain loop per format, so the compiler vectorizes it
// (scanning an index at a time with the format checks inside was ~20% of
// the render thread).
template <typename T, typename Swap>
std::pair<uint32_t, uint32_t> IndexRangeOf(const uint8_t* data, uint32_t count, bool skip_restart,
                                           Swap swap) {
  constexpr T kRestart = T(~T(0));
  T low = kRestart, high = 0;
  if (skip_restart) {
    // The restart index is the type's largest value, so it never lowers the
    // minimum; it's left out of the maximum.
    for (uint32_t i = 0; i < count; i++) {
      T value;
      std::memcpy(&value, data + sizeof(T) * i, sizeof(T));
      value = swap(value);
      low = std::min(low, value);
      high = std::max(high, value == kRestart ? T(0) : value);
    }
    if (low == kRestart) {
      return {UINT32_MAX, 0};  // only restarts
    }
  } else {
    for (uint32_t i = 0; i < count; i++) {
      T value;
      std::memcpy(&value, data + sizeof(T) * i, sizeof(T));
      value = swap(value);
      low = std::min(low, value);
      high = std::max(high, value);
    }
  }
  if (!count) {
    return {UINT32_MAX, 0};
  }
  return {low, high};
}

std::pair<uint32_t, uint32_t> IndexRange(const uint8_t* data, uint32_t count, bool index_32bit,
                                         uint32_t endian, bool skip_restart) {
  if (!index_32bit) {
    if (endian == uint32_t(xenos::Endian::k8in16)) {
      return IndexRangeOf<uint16_t>(data, count, skip_restart,
                                    [](uint16_t v) { return uint16_t(__builtin_bswap16(v)); });
    }
    return IndexRangeOf<uint16_t>(data, count, skip_restart, [](uint16_t v) { return v; });
  }
  switch (xenos::Endian(endian)) {
    case xenos::Endian::k8in32:
      return IndexRangeOf<uint32_t>(data, count, skip_restart,
                                    [](uint32_t v) { return __builtin_bswap32(v); });
    case xenos::Endian::k8in16:
      return IndexRangeOf<uint32_t>(data, count, skip_restart, [](uint32_t v) {
        return ((v & 0x00FF00FFu) << 8) | ((v >> 8) & 0x00FF00FFu);
      });
    case xenos::Endian::k16in32:
      return IndexRangeOf<uint32_t>(data, count, skip_restart,
                                    [](uint32_t v) { return (v << 16) | (v >> 16); });
    default:
      return IndexRangeOf<uint32_t>(data, count, skip_restart, [](uint32_t v) { return v; });
  }
}

// Draws' index ranges (IndexRange's result) by address, count and format,
// so a range drawn again needn't be scanned: index data is written by the
// library's memcpy and nothing else (measured with
// --native_renderer_log_index_ranges), so a result holds while
// Buffers_NewestWrite says the range wasn't written since its scan. That's
// asked once a frame per range (as the mirror does), and the ~60% of draws
// repeating a range already drawn this frame only look it up. An
// open-addressed table (a multiply and a probe), emptied when it fills.
class IndexRangeCache {
 public:
  struct Entry {
    uint64_t key;  // see Key; 0 for an empty slot
    uint64_t sequence;  // Buffers_Sequence when scanned
    uint64_t frame;     // the frame it was last found unwritten in
    uint32_t low, high;
  };

  static uint64_t Key(uint32_t address, uint32_t count, bool index_32bit, uint32_t endian,
                      bool skip_restart) {
    // A draw's count is far below 2^28, leaving room for the format; the
    // address is a physical one (below 2^29), so a key is never 0.
    return (uint64_t(address | 0x80000000u) << 32) | (count & 0x0FFFFFFFu) |
           (uint64_t(index_32bit) << 28) | (uint64_t(endian & 3) << 29) |
           (uint64_t(skip_restart) << 31);
  }

  // The entry for `key`, or an empty slot to fill (its key 0).
  Entry& Find(uint64_t key) {
    if (size_ * 2 >= slots_.size()) {
      Reset(slots_.size() < kMaxSlots ? slots_.size() * 2 : slots_.size());
    }
    size_t mask = slots_.size() - 1;
    size_t i = (key * 0x9E3779B97F4A7C15ull) >> shift_;
    while (slots_[i].key && slots_[i].key != key) {
      i = (i + 1) & mask;
    }
    return slots_[i];
  }

  // After filling the slot Find returned.
  void Added() { size_++; }

 private:
  static constexpr size_t kMaxSlots = size_t(1) << 16;
  void Reset(size_t slots) {
    slots = std::max<size_t>(slots, 4096);
    shift_ = 64 - std::countr_zero(slots);
    slots_.assign(slots, Entry{});
    size_ = 0;
  }
  std::vector<Entry> slots_;
  size_t size_ = 0;
  uint32_t shift_ = 64;
};

// What a draw's shader lookup finds: the translations, how they connect,
// and the microcodes' hashes (for the diagnostics keyed by them).
struct ShaderLookup {
  TranslatedShader* vertex = nullptr;
  TranslatedShader* pixel = nullptr;
  // Their layer versions (merged objects' group draws), if both have one.
  TranslatedShader* layer_vertex = nullptr;
  TranslatedShader* layer_pixel = nullptr;
  TranslatedShader* layer_part_vertex = nullptr;  // a car's (part matrices)
  ShaderCache::Interface interface;
  uint64_t vertex_hash = 0, pixel_hash = 0;
};

// Shader lookups kept by what the draw reads from the shader objects instead
// of the microcode's hash (see "Shader lookup" in docs/native-renderer.md):
// both objects, their microcode's address and size, the bound declaration
// (its address and id) and the stream strides the vertex fetches take their
// fields from, and the registers and flags the interface depends on (the
// microcode itself isn't changed since the library's patch stopped running,
// docs/pc-renderer.md, step 2). Shaders are never freed, so their pointers
// stay good. An open-addressed table, at most half
// full; never emptied (a session meets ~600 keys).
class ShaderLookupTable {
 public:
  struct Key {
    uint32_t words[16];
    // By words, inline (clang-cl called the C runtime's memcmp for this,
    // twice a draw).
    bool operator==(const Key& other) const {
      uint32_t differ = 0;
      for (int i = 0; i < 16; i++) {
        differ |= words[i] ^ other.words[i];
      }
      return differ == 0;
    }
  };

  // The key's answer, or null.
  const ShaderLookup* Find(const Key& key) const {
    if (slots_.empty()) {
      return nullptr;
    }
    size_t mask = slots_.size() - 1;
    for (size_t i = HashOf(key) & mask;; i = (i + 1) & mask) {
      const Slot& slot = slots_[i];
      if (!slot.used) {
        return nullptr;
      }
      if (slot.key == key) {
        return &slot.value;
      }
    }
  }

  // After Find gave null.
  void Add(const Key& key, const ShaderLookup& value) {
    if ((size_ + 1) * 2 > slots_.size()) {
      Grow();
    }
    Place(key, value);
    size_++;
  }

 private:
  struct Slot {
    Key key;
    bool used;
    ShaderLookup value;
  };
  static size_t HashOf(const Key& key) {
    uint64_t h = 0;
    for (int i = 0; i < 16; i += 2) {
      uint64_t word;
      std::memcpy(&word, &key.words[i], 8);
      h = (h ^ word) * 0x9E3779B97F4A7C15ull;
    }
    // Mixed down (MurmurHash3's finalizer), as multiplying carries bits
    // only upward.
    h ^= h >> 33;
    h *= 0xFF51AFD7ED558CCDull;
    h ^= h >> 33;
    h *= 0xC4CEB9FE1A85EC53ull;
    h ^= h >> 33;
    return size_t(h);
  }
  void Place(const Key& key, const ShaderLookup& value) {
    size_t mask = slots_.size() - 1;
    size_t i = HashOf(key) & mask;
    while (slots_[i].used) {
      i = (i + 1) & mask;
    }
    slots_[i] = {key, true, value};
  }
  void Grow() {
    std::vector<Slot> old = std::move(slots_);
    slots_.assign(std::max<size_t>(old.size() * 2, 1024), Slot{});
    for (const Slot& slot : old) {
      if (slot.used) {
        Place(slot.key, slot.value);
      }
    }
  }
  std::vector<Slot> slots_;
  size_t size_ = 0;
};

}  // namespace

struct Passes::State {
  // DrawQueue's order of the packet's places (kept for its capacity).
  std::vector<const draws::Place*> queue_order;
  gpu::Backend* backend = nullptr;
  std::unique_ptr<SceneDraws> scene;  // our own draws (scene_draws.h)
  KeepingBackend* keeper = nullptr;  // --tick_replay
  std::array<KeptPatch, 256> kept_patches;  // a block's, the first kept_patch_count
  uint32_t frames_in_flight = 0;

  // Resolution scaling (see "Resolution" in docs/native-renderer.md): every
  // target and resolve destination is this many times its guest size, and
  // positions in the guest's pixels (viewports, scissors, resolve
  // rectangles) are scaled and rounded to whole pixels. Shaders are
  // translated unscaled: none of this game's reads the pixel position or
  // fetches in texels.
  float scale = 1.0f;
  // Above or below 1, the 3D view (1024x576, upscaled to the 1280x720 frame
  // by the game) is drawn 1.25 times larger again, as are the textures it's
  // resolved into, so the game's upscale becomes a copy one to one.
  float main_view_scale = 1.0f;
  static int32_t ScaledBy(int32_t guest, float by) { return int32_t(base::LRound(guest * by)); }
  static uint32_t ScaledBy(uint32_t guest, float by) {
    return uint32_t(base::LRound(guest * by));
  }
  static gpu::Extent2D ScaledBy(gpu::Extent2D guest, float by) {
    return {std::max(ScaledBy(guest.width, by), 1u), std::max(ScaledBy(guest.height, by), 1u)};
  }
  gpu::Extent2D Scaled(gpu::Extent2D guest) const { return ScaledBy(guest, scale); }
  // The main view's surfaces (color and depth): pitch 1040, 2x MSAA.
  static bool IsMainViewSurface(const Surface& surface) {
    return surface.pitch == kMainViewPitch && surface.msaa == 1;
  }
  // What's shown and the main view's drawn part, scaled.
  gpu::Extent2D shown_extent{kShownWidth, kShownHeight};
  gpu::Extent2D main_view_extent{kMainViewWidth, kMainViewHeight};

  // The vertex and index data draws read (set 0 and the index buffer):
  // device-local, the ranges draws use copied in (docs/pc-renderer.md
  // step 1).
  VertexArena arena;
  // With check_mirror: each range's hash when copied, to find ranges whose
  // contents change within a frame (draws after the change get the first).
  bool check_mirror = false;
  // With watch_draws: each main view draw's inputs, by the draw (shaders,
  // index address, primitive count, and which of the frame's draws with
  // those it is), to log what changes between frames when the camera
  // stands still.
  bool watch_draws = false;
  // The draw ID pass (with record_draws): each main view draw drawn again
  // after the frame, with its vertex shader, geometry, constants and depth
  // state, writing its number in recorded_draws into an R32_UINT image.
  struct IdDraw {
    uint32_t number;
    gpu::TextureSet* vertex_textures;
    gpu::Buffer* constants;
    uint32_t offsets[kConstantBlocks];
    gpu::Viewport viewport;
    gpu::Rect scissor;
    uint64_t index_offset;
    bool index_32bit;
    uint32_t index_count;
    int32_t base_vertex;
    uint32_t vertex_bindings;
    uint64_t vertex_offsets[kMaxVertexBindings];
    PipelineKey key;
    float bias_constant, bias_slope;
  };
  std::vector<IdDraw> id_draws;
  gpu::Image* id_image = nullptr;
  gpu::Image* id_depth = nullptr;
  bool id_drawn = false;  // this frame, for the dump
  void DrawIds();
  uint64_t watch_pixel_shader = 0;  // only its draws, if set
  bool hide_cubes = false;
  uint64_t mismatched_seen = 0;
  std::unordered_set<std::string> mismatch_lines;
  // Pixel shaders given PsParamGen (interpolators, a bit each), and the
  // interpolator masks each was translated with (bits 16-31: with
  // SQ_PROGRAM_CNTL's param_gen set).
  std::map<uint64_t, uint32_t> param_gen_by_shader;
  std::map<uint64_t, uint64_t> interpolators_by_shader;  // placeholders for cube maps (debugging aid)
  // Whether to fill the two maps above: they're only logged (at info level),
  // and cost two shader hashes a draw.
  bool collect_interfaces = true;
  struct WatchedDraw {
    uint64_t frame = 0;
    std::vector<uint32_t> system, vertex_floats, pixel_floats, bool_loop, fetch;
    std::string key;
  };
  std::map<std::tuple<uint64_t, uint64_t, uint32_t, uint32_t, uint32_t>, WatchedDraw> watched;
  std::map<std::tuple<uint64_t, uint64_t, uint32_t, uint32_t>, uint32_t> watched_this_frame;
  uint64_t watched_changes = 0, watched_draws = 0;
  std::vector<std::string> watch_lines;
  void WatchDraw(const TranslatedShader* vertex, const TranslatedShader* pixel,
                 uint32_t index_address, uint32_t primitive_count, const PipelineKey& key,
                 const uint32_t* system, const uint32_t* vertex_floats,
                 const uint32_t* pixel_floats, const uint32_t* bool_loop, const uint32_t* fetch);
  std::unordered_map<uint64_t, uint64_t> mirrored_hashes;
  // With check_mirror_frames: each range's hash in the frame it was last
  // copied, and how often it changed since the last log.
  bool check_mirror_frames = false;
  // Copy every range every frame, as before memcpy's writes were tracked;
  // compare each range not copied with guest memory (debugging aids).
  bool copy_all = false, verify_mirror = false;
  // Don't record state calls that repeat what the command buffer holds.
  bool skip_repeated_state = true;
  // With check_late_writes: the ranges copied this frame and their hashes
  // then, to find ranges written after we copied them (the emulated GPU
  // reads them much later).
  bool check_late_writes = false;
  struct CopiedRange {
    uint32_t address, size;
    uint64_t hash;
    bool index;
    uint64_t vertex_shader;
  };
  std::vector<CopiedRange> copied_ranges;
  uint64_t current_vertex_shader = 0, current_pixel_shader = 0;
  // With check_clobbers: the ranges copied this frame, by start (end,
  // index or not, the shaders of the draw that copied it), to find copies
  // that change bytes an earlier draw's copy put in the mirror (the GPU
  // draws the whole frame after its copies, so that draw gets the new
  // bytes). Counted per pair of shaders: earlier draw's, then this one's.
  bool check_clobbers = false;
  struct ClobberRange {
    uint32_t end;
    bool index;
    uint64_t vertex_shader, pixel_shader;
  };
  std::multimap<uint32_t, ClobberRange> clobber_ranges;
  uint32_t clobber_longest = 0;
  uint64_t clobbers = 0, clobbered_bytes = 0, clobber_copies = 0;
  std::map<std::array<uint64_t, 4>, uint64_t> clobbers_by_shaders;
  std::string clobber_sample;
  bool drew_any = false;  // a draw has run (late writes and resolve dumps wait on one)
  uint64_t late_written = 0, late_checked = 0;
  std::map<uint64_t, uint64_t> late_by_shader;  // vertex shader: count
  std::string late_sample;
  struct RangeHistory {
    uint64_t hash;
    uint32_t changes;
    bool index;
  };
  std::unordered_map<uint64_t, RangeHistory> range_history;
  // Also with check_mirror_frames, a frame at a time: bytes copied whose
  // contents differ from that range's last copy, and bytes of ranges never
  // copied before; and what copying only each draw's vertices (from its
  // lowest to its highest) would copy, each range once a frame.
  uint64_t mirror_frames = 0, mirror_changed_bytes = 0, mirror_new_bytes = 0,
           mirror_vertex_bytes = 0, used_vertex_bytes = 0;
  std::unordered_set<uint64_t> used_mirrored;
  IndexRangeCache index_cache;
  bool cache_index_ranges = true;
  // IndexRange's result for the draw's indices, from index_cache when it
  // holds.
  // With log_index_ranges: each draw's index range (address, count and
  // format) as last scanned, to see how often a scan could be reused (the
  // range not written by memcpy since) and whether the reused result would
  // be the same; and how often the mirror's question to Buffers_NewestWrite
  // comes with no write taken since the range was copied.
  bool log_index_ranges = false;
  struct IndexRangeSeen {
    uint64_t sequence;  // Buffers_Sequence when scanned
    uint32_t low, high;
    uint64_t frame;  // mirror_frames when last seen
  };
  std::unordered_map<uint64_t, IndexRangeSeen> index_ranges_seen;
  struct IndexRangeCounts {
    uint64_t frames = 0, scans = 0, indices = 0, first = 0, same_frame = 0, written = 0,
             unchanged = 0, unchanged_indices = 0, mismatched = 0, distinct = 0,
             mirror_calls = 0, mirror_repeats = 0, newest_asked = 0, nothing_taken = 0,
             writes = 0;
    uint64_t frame_sequence = 0;  // Buffers_Sequence at the frame's start
    uint32_t mismatch_sample[6] = {};  // address, count, cached low/high, scanned low/high
  } index_range_counts;
  // With log_texture_bindings: how much of texture binding repeats, to
  // judge caching it (TakeTextureBindings describes it). A binding repeats
  // its fetch constant's last when the words (and view type, or filter
  // overrides) are the same with no texture cache generation between;
  // "seen" counts those met earlier in the same generation (any fetch
  // constant). A draw repeats the last when both shaders and the fetch
  // constants they read do.
  bool log_texture_bindings = false;
  // --tick_replay=check: unwritten registers noted as patches too (its counts).
  bool keep_leftover_patches = false;
  struct TextureBindingCounts {
    uint64_t frames = 0, draws = 0, draws_textured = 0, draws_same = 0, draws_same_words = 0,
             vertex_same = 0, pixel_same = 0, views = 0, view_same_slot = 0,
             view_same_slot_words = 0, view_seen = 0, samplers = 0, sampler_same_slot = 0,
             sampler_seen = 0, sets = 0, sets_found = 0;
    uint64_t generation = 0;  // the texture cache's when last taken
  } binding_counts;
  struct LastBinding {
    uint32_t words[10];  // the fetch constant, then the view type or overrides
    uint64_t generation;
    bool valid;
  };
  LastBinding last_view[32] = {}, last_sampler[32] = {};
  std::unordered_map<uint64_t, uint64_t> views_seen;  // by key hash: generation
  std::unordered_set<uint64_t> samplers_seen;
  struct LastDraw {
    const TranslatedShader* vertex = nullptr;
    const TranslatedShader* pixel = nullptr;
    uint64_t generation = 0;
    uint32_t fetch[192] = {};
    bool valid = false;
  } last_draw;
  void CountBinding(bool view, uint32_t slot, const uint32_t* fetch, const uint32_t extra[4]);
  void CountDrawBindings(const TranslatedShader* vertex, const TranslatedShader* pixel);
  void LogGlow();
  // Debugging aids: draws of this pixel shader (hash) are skipped; with
  // record_draws, each draw is described in a line (written with a dump).
  uint64_t skip_pixel_shader = 0;
  bool skip_motion_blur = false;  // --motion_blur=false
  // A resolve that is a whole-image copy from a single-sample color target
  // hands the target's image to the destination texture instead
  // (docs/pc-renderer.md, step 4; --native_renderer_hand_over_resolves).
  bool hand_over_resolves = true;
  // The depth format can be sampled with linear filtering (the depth
  // resolves' readers' samplers may ask for it).
  bool depth_filterable = false;
  uint32_t logged_new_target_images = 0;
  std::unordered_set<uint64_t> logged_copy_backs;
  bool CreateTargetImage(Target& t);
  // A target's samples: 1 without MSAA, else --msaa's as far as the GPU
  // goes (TargetSamples' answers kept by format and wanted count).
  uint32_t TargetSamples(uint32_t msaa, gpu::Format format);
  struct MaxSamplesEntry {
    gpu::Format format;
    uint32_t wanted, samples;
  };
  std::vector<MaxSamplesEntry> max_samples;
  void RestoreContents(Target& t);
  bool record_draws = false;
  // With log_glow: per frame, the glow history's cross-fade draws (pixel
  // shader kGlowCrossFade) and the texture they read, and 256x144 resolves
  // without a clear (the history written back); logged once a second by
  // whether a logic pass recorded the frame.
  bool log_glow = false;
  struct GlowFrame {
    uint32_t cross_fades = 0, history_resolves = 0, cross_fade_texture = 0,
             history_address = 0;
    std::vector<uint32_t> addresses;  // the 256x144 resolves without a clear
    std::string constants;  // the cross-fade's pixel float constants
  } glow_frame;
  std::array<std::string, 2> glow_addresses;  // an example frame's, by kind
  std::array<std::string, 2> glow_constants;  // the last cross-fade's, by kind
  struct GlowCounts {
    uint64_t frames = 0, cross_fades = 0, history_resolves = 0, reads_history = 0;
  };
  std::array<GlowCounts, 2> glow_counts{};  // render-only, logic
  std::string glow_pattern;
  std::chrono::steady_clock::time_point glow_last_log{};
  struct RecordedDraw {
    bool main_view, has_color, has_depth, inline_vertices;
    Surface surface;
    uint64_t vertex, pixel;
    uint32_t type, count;
    // RB_DEPTHCONTROL, RB_BLENDCONTROL0, RB_COLORCONTROL, RB_MODECONTROL,
    // RB_COLOR_MASK, RB_BLEND_RED/GREEN/BLUE/ALPHA, RB_ALPHA_REF.
    std::array<uint32_t, 10> render_state;
    // The vertex fetch constants the vertex shader reads: index, then words.
    std::vector<std::array<uint32_t, 3>> vertex_fetches;
    struct Texture {
      bool pixel;
      ShaderTexture texture;
      uint32_t fetch[6];
      // The stage sampler's filters (the game's sampler states).
      gpu::Filter mag, min;
      gpu::MipMode mip;
    };
    std::vector<Texture> textures;
    // Set where the draw is issued (with log_draw_changes); not drawn when
    // it stopped before (nothing visible, or skipped).
    bool issued = false;
    gpu::Viewport viewport{};
    gpu::Rect scissor{};
    // With record_draws, a main view draw's vertex constants c0-c7 (most
    // model shaders' matWVPVS and matWorldVS, rows for v * M) and c100-c103
    // (the velocity pass's matOldWVPVS): to work out where surfaces are and
    // how they move (a debugging aid).
    bool has_vertex_constants = false;
    std::array<float, 48> vertex_constants{};
  };
  std::vector<RecordedDraw> recorded_draws;
  bool log_draw_changes = false;
  std::vector<std::string> last_draw_lines;
  uint64_t draw_change_frame = 0;
  int draw_change_lines = 0;
  std::chrono::steady_clock::time_point draw_change_second{};
  // The pixel shaders drawn into the main view this frame and the last.
  std::vector<uint64_t> frame_pixel_shaders, last_pixel_shaders;

  // Targets by surface (color or depth, EDRAM base, pitch, samples, the
  // format they're drawn in), and the ones being drawn into now.
  std::map<std::array<uint32_t, 7>, Target> targets;
  // The last targets GetTarget found, by their keys (a draw asks for its
  // color and depth targets, mostly the same few; ~3,500 calls a frame in a
  // race): checked before the map, whose 7-word keys cost more to compare
  // along its path. Its entries are never removed, so the pointers stay
  // good.
  struct RecentTarget {
    std::array<uint32_t, 7> key{};
    Target* target = nullptr;
  };
  std::array<RecentTarget, 4> recent_targets{};
  uint32_t recent_target_next = 0;
  Target* bound_color = nullptr;
  Target* bound_depth = nullptr;
  gpu::Extent2D render_extent{};
  bool rendering = false;
  Target* main_view = nullptr;  // drawn into this frame
  // The target resolved to the front buffer this frame, and the front
  // buffer's size.
  Target* front = nullptr;
  gpu::Extent2D front_extent{};
  bool logged_front = false;
  std::unordered_set<uint64_t> logged_tilings, logged_tiled_resolves;

  // What's shown, and this frame's resolve destinations (for showing one).
  gpu::Image* shown = nullptr;
  // --xbox_gamma: a gamma table (xbox_gamma_table.h) applied to `shown` in
  // place (gamma.comp).
  const uint16_t* gamma_values = nullptr;
  bool logged_gamma_failure = false;
  struct Resolved {
    gpu::Image* object;
    gpu::Extent2D extent;
    uint32_t address, format, flags;
    gpu::Format host_format;
    uint32_t fetch[6];  // the destination's fetch constant, addresses physical
    // A target's image handed over (at the target's scale): held by the
    // destination only until a later hand-over gives it back to a target.
    bool handed = false;
    float scale = 1.0f;
    bool depth = false;  // a depth target's image handed over
  };
  std::vector<Resolved> frame_resolves;
  // The resolve's image still in SHADER_READ_ONLY_OPTIMAL as its texture's.
  bool Held(const Resolved& r) const {
    return !r.handed || textures.HoldsHanded(r.fetch, r.scale, r.object);
  }
  uint64_t frames = 0;  // for logging the resolve list now and then
  size_t last_frame_resolves = 0;

  // A dump being read back: the images' data, one after another.
  struct Dumped {
    std::string name;
    gpu::Format format;
    gpu::Extent2D extent;
    uint64_t offset;
    std::vector<uint8_t> cpu;  // if not empty, the data (not in the buffer)
  };
  std::vector<Dumped> dumped;
  gpu::Buffer* dump_object = nullptr;
  void RecordDump(gpu::Extent2D shown_extent, const std::string& prefix,
                  bool with_resolves);
  void DumpGuestResolves();
  bool logged_extra_targets = false;

  // Resolves drawn (the backend's DrawResolve): source and destination
  // pairs logged so far.
  std::unordered_set<uint64_t> logged_resolves;

  // Movies' frames (DrawMovie, drawn by the backend): per frame in
  // flight, the three planes and the buffer they're uploaded through. Made
  // at the first frame, for its size.
  struct MovieUpload {
    gpu::Image* planes[3] = {};
    gpu::Buffer* staging = nullptr;
    uint8_t* mapped = nullptr;
  };
  std::vector<MovieUpload> movie_uploads;
  gpu::Extent2D movie_extent{};
  bool movie_failed = false;

  struct ConstantBlock {
    gpu::Buffer* object = nullptr;
    uint8_t* mapped = nullptr;
  };
  struct Ring {
    std::vector<ConstantBlock> blocks;
    size_t block = 0;  // the one in use this frame
  };
  std::vector<Ring> rings;
  uint32_t frame = 0;
  uint64_t ring_offset = 0;  // in the block in use

  // Textures, and white 1x1 placeholders of each declared type for what
  // can't be had yet.
  TextureCache textures;
  // The merged objects' group draws (TakeLayerDraw; layer_arrays.h): the
  // next draw's classes when pending, and the counts logged.
  LayerArrays layer_arrays;
  bool layer_pending = false;
  bool layer_parts = false;  // a car's group
  uint32_t layer_classes[2] = {};
  // A car's parts (TakeCarPart): each part's c0-c7 and their sources (the
  // kept frame's patches), and which were taken in the current run.
  static constexpr uint32_t kCarParts = 16;
  float car_parts[kCarParts][8][4] = {};
  uint32_t car_part_sources[kCarParts][8] = {};
  uint32_t car_parts_taken = 0;
  uint64_t layer_draws = 0, layer_unmatched = 0, layer_frames = 0;
  std::chrono::steady_clock::time_point layer_logged{};
  gpu::TextureSet* LayerTextureSet(const TranslatedShader* shader);
  gpu::Image* dummy_2d_array = nullptr;
  gpu::Image* dummy_3d = nullptr;
  gpu::Image* dummy_cube = nullptr;
  // Zero (transparent black) ones for a texture of another dimension than
  // the shader declares: the plugin binds a null descriptor, which reads
  // as zero.
  gpu::Image* zero_2d_array = nullptr;
  gpu::Image* zero_3d = nullptr;
  gpu::Image* zero_cube = nullptr;
  // Their views, and the sampler for a sampler that can't be had.
  gpu::View* dummy_views[3] = {};  // 2D array, 3D, cube
  gpu::View* zero_views[3] = {};
  gpu::Sampler* sampler = nullptr;
  // GetTextureSet's buffers, kept to save allocating them every draw.
  std::vector<gpu::View*> set_views;
  std::vector<gpu::Sampler*> set_samplers;

  std::unique_ptr<ShaderCache> shaders;
  // The draw's state, from the device's shadow (ReadState).
  DrawRegisters regs;
  Stats stats;
  // The state the last draw recorded into the frame's command buffer, to
  // count the state calls that repeat it (stats.state_repeated). Forgotten
  // at each frame's start and after anything else that sets state (a
  // resolve's draw, the ID pass).
  struct RecordedState {
    bool valid = false;
    gpu::Viewport viewport;
    gpu::Rect scissor;
    float bias[2];
    float blend_constants[4];
    gpu::Pipeline* pipeline;
    const void* layout;  // the pipeline's ResourceLayout
    gpu::TextureSet* sets[2];  // vertex, pixel
    gpu::Buffer* constants;
    uint32_t offsets[kConstantBlocks];  // the constants' dynamic offsets
    bool indexed;  // index buffer below bound
    gpu::Buffer* index_buffer;
    uint64_t index_offset;
    bool index_32bit;
    // The vertex buffers bound (the arena at these offsets).
    uint32_t vertex_bindings;
    uint64_t vertex_offsets[kMaxVertexBindings];
  } recorded;
  TickRepeats tick_repeats;  // --log_tick_repeats
  // Each vertex shader module's vertex input: a binding a fetch (three for
  // a rectangle list, at instance rate), its attributes the raw words.
  // The constants each block (system, vertex floats, pixel floats,
  // bool/loop) last had written into the constant block in use: a
  // copy of the bytes and where they went, so a draw whose block holds the
  // same bytes points at them instead of writing them again
  // (reuse_constants). Forgotten when the frame or the block changes.
  struct LastConstants {
    bool valid[kConstantBlocks] = {};
    uint32_t offsets[kConstantBlocks];
    uint32_t sizes[kConstantBlocks];  // bytes written
    alignas(16) uint8_t bytes[kConstantBlocks][kFloatConstantsRange];
  } last_constants;
  bool reuse_constants = true;
  // Whether placed constants are written into the ring: not when the backend
  // copies them from last_constants as it binds (CopiesConstantsAtBind, D3D11
  // on Windows 7) and nothing reads the ring later (the draw ID pass,
  // --watch_draws). Set at each frame's start and by their setters, which
  // the renderer calls after BeginFrame but before the frame's draws.
  bool write_ring = true;
  void UpdateWriteRing() {
    write_ring = !(backend && backend->CopiesConstantsAtBind()) || record_draws || watch_draws;
  }
  bool log_constant_changes = false;
  bool last_main_view = false;  // the last draw was the main view's (log_constant_changes)
  bool last_plain = false;  // and an indexed draw of its own indices
  int32_t last_base_vertex = 0;
  uint64_t last_index_end = 0;  // the byte after its indices
  // --log_draw_lights: each pixel shader's states logged (its loop constants
  // and the float registers it's given), the first kMaxLightStates distinct
  // ones a shader.
  bool log_draw_lights = false;
  std::unordered_map<uint64_t, std::vector<uint64_t>> light_states;
  std::vector<uint64_t> light_resolves;
  std::vector<std::string> light_depth_states;
  void LogLightDepthState(const std::string& line) {
    if (light_depth_states.size() < 64 &&
        std::find(light_depth_states.begin(), light_depth_states.end(), line) ==
            light_depth_states.end()) {
      light_depth_states.push_back(line);
      ITC_LOG_INFO("draw lights: {}", line);
    }
  }
  // Resolves by destination address since the last summary (once a second).
  std::vector<std::pair<uint32_t, uint32_t>> light_resolve_counts;
  std::chrono::steady_clock::time_point light_resolve_second{};
  void LogDrawLights(const TranslatedShader& vertex, const TranslatedShader& pixel, bool main_view);
  // ReadState's last copy: the render state's fetch generation then, and
  // whether a draw has written regs.fetch since (an inline draw's fetch
  // constants): unchanged and untouched, the copy is skipped (~2,000 draws
  // a frame, most with the same textures and streams as the one before).
  uint64_t fetch_read_generation = UINT64_MAX;
  bool fetch_patched = false;
  // The bool and loop constants' generation when their block was last
  // placed (its copy in last_constants then theirs): unchanged, the draw
  // skips the block's compare (544 bytes, most draws).
  uint64_t bool_loop_placed_generation = UINT64_MAX;
  void ReadState(uint32_t) {
    // The fetch constants from the renderer's own state (render/state.h):
    // the sampler stages' texture descriptors (constants 0-25, 6 words
    // each), and each stream's vertex fetch constant (95 - stream, 2
    // words, in the same space).
    const uint64_t generation = render::FetchGeneration();
    if (generation == fetch_read_generation && !fetch_patched) {
      return;
    }
    fetch_read_generation = generation;
    fetch_patched = false;
    std::memset(regs.fetch, 0, sizeof(regs.fetch));
    for (uint32_t stage = 0; stage < 26; stage++) {
      std::memcpy(&regs.fetch[6 * stage], render::TextureDescriptor(stage), 24);
    }
    const render::Bindings& bound = render::BoundResources();
    for (uint32_t stream = 0; stream < 16; stream++) {
      regs.fetch[2 * (95 - stream)] = bound.stream_fetch[stream][0];
      regs.fetch[2 * (95 - stream) + 1] = bound.stream_fetch[stream][1];
    }
  }
  // Points offset at a copy of the block's size bytes in the constant
  // block in use: the last one written if the same (and reuse_constants),
  // or a new one, reserving range bytes. With copied, the bytes are
  // already in last_constants.bytes[block] and differ from the last ones
  // written unless same.
  bool PlaceConstants(uint32_t block, const void* bytes, uint32_t size, uint32_t range,
                      uint32_t& offset, bool copied = false, bool same = false);

  // An image from the backend, its memory counted (gpu_memory.h).
  gpu::Image* NewImage(const gpu::ImageDesc& desc, const void* initial = nullptr) {
    gpu::Image* image = backend->CreateImage(desc, initial);
    if (image) {
      gpu_memory::Allocated(gpu_memory::Kind::kImage, backend->MemorySize(image));
    }
    return image;
  }
  // The bound surface's target, made (and cleared) on first use; null if
  // its format isn't drawn.
  Target* GetTarget(uint32_t object, bool depth);
  // Clears the whole target (aspects: all if 0).
  void ClearTarget(Target& target, const ClearValue& value, uint32_t aspects = 0);
  // Draws the source's rectangle (left, top, right, bottom; the whole
  // destination if null) into the resolve's destination texture at the
  // point (x, y; 0, 0 if null).
  bool ResolveInto(Target& source, uint32_t destination,
                   const int32_t* rect, const int32_t* point, uint32_t flags);
  // A resolve as the library's Resolve (sub_822AFA58) takes it: flags as
  // the XDK's D3DRESOLVE, from the device's bound surfaces; then the clears
  // its flags ask for (0x100 color, 0x200 depth and stencil), if
  // apply_clears.
  void Resolve(uint32_t device, uint32_t flags,
               const int32_t* rect, uint32_t destination, const int32_t* point,
               bool level_or_slice, const float* clear_color, float clear_z,
               uint32_t clear_stencil, bool apply_clears);
  // Predicated tiling (commands 32 and 33; see "Predicated tiling" in
  // docs/gpu-functions.md): the surfaces are drawn whole, not tile by tile,
  // so targets made while tiling are as large as the tiles together.
  bool tiling = false;
  gpu::Extent2D tiling_extent{};
  bool CreateMovieResources(gpu::Extent2D extent);
  void EndRendering();
  bool CreateRings();
  bool CreateConstantBlock(Ring& ring);
  // Makes room for a draw's constants in one block, moving to the next
  // block (made if needed) when the one in use can't hold them.
  bool ReserveDrawConstants();
  ConstantBlock& constant_block() { return rings[frame].blocks[rings[frame].block]; }
  bool CreateDescriptors();
  bool CreateDummyTextures();
  // The texture set for the shader's bindings from the current fetch
  // constants (stage: 0 vertex, 1 pixel): the last one for the stage again
  // when nothing it was built from changed (reuse_texture_sets), else
  // BuildTextureSet's.
  gpu::TextureSet* GetTextureSet(const TranslatedShader* shader, uint32_t stage);
  gpu::TextureSet* BuildTextureSet(const TranslatedShader* shader, uint32_t stage);
  // Each stage's last texture sets and what each was built from: the
  // shader, the fetch constants the shader reads (a bit each, and their
  // words), and the texture cache's generations. Null set: none to reuse
  // (forgotten each frame, as sets are; not kept when an answer it was
  // built from wasn't kept by the texture cache, e.g. a placeholder). Two
  // a stage (draws often take turns between two), the last one used tried
  // first; the rest are found in held_texture_sets (with 8 here, a race's
  // tick frame probed them for ~1,150 sets a frame, then built them).
  // A set whose views are all textures from memory (not resolve
  // destinations) holds while the texture cache's memory generation does, as
  // GetView's answers for them (resolves, several a frame, move only the
  // full generation); one with a resolve destination's view only while the
  // full generation holds.
  struct LastTextureSet {
    const TranslatedShader* shader = nullptr;
    uint64_t generation = 0, sampler_generation = 0;
    bool resolved = true;
    uint32_t fetch_mask = 0;
    uint32_t fetch[32 * 6];
    gpu::TextureSet* set = nullptr;
  };
  static constexpr uint32_t kKeptTextureSets = 2;
  LastTextureSet last_texture_sets[2][kKeptTextureSets];
  // Whether BuildTextureSet's views took a resolve destination's (GetView's
  // last_view_resolved).
  bool built_resolved = false;
  // Texture sets held across frames (a race's frame has ~1,000 a stage, too
  // many for last_texture_sets, which a frame's draws mostly miss): by the
  // shader and the words of the fetch constants it reads, the views and
  // samplers BuildTextureSet gave, good while the texture cache's
  // generations hold (as last_texture_sets'), and the backend's set for each
  // frame slot while its TextureSetGeneration holds.
  struct HeldTextureSet {
    static constexpr uint32_t kSlots = 4;
    const TranslatedShader* shader;
    uint64_t hash;
    uint32_t words_at, word_count;
    uint64_t generation, sampler_generation;
    bool resolved;
    uint32_t views_at, view_count, samplers_at, sampler_count;
    gpu::TextureSet* sets[kSlots];
    uint64_t set_generations[kSlots];
    // The keeper's recording when last made or noted to it (recording_serial).
    uint64_t noted_recording;
  };
  struct HeldTextureSets {
    std::vector<int32_t> table;  // open-addressed, at most half full: entries' indices
    std::vector<HeldTextureSet> entries;
    std::vector<uint32_t> words;
    std::vector<gpu::View*> views;
    std::vector<gpu::Sampler*> samplers;
    int32_t Find(const TranslatedShader* shader, uint64_t hash, const uint32_t* key,
                 uint32_t count) const {
      if (table.empty()) {
        return -1;
      }
      const size_t mask = table.size() - 1;
      for (size_t i = size_t(hash) & mask;; i = (i + 1) & mask) {
        const int32_t index = table[i];
        if (index < 0) {
          return -1;
        }
        const HeldTextureSet& e = entries[index];
        if (e.hash == hash && e.shader == shader && e.word_count == count &&
            !std::memcmp(words.data() + e.words_at, key, 4 * count)) {
          return index;
        }
      }
    }
    int32_t Add(const TranslatedShader* shader, uint64_t hash, const uint32_t* key,
                uint32_t count, uint32_t view_count, uint32_t sampler_count) {
      if (entries.size() >= 32768) {  // texture streaming's old addresses
        table.clear();
        entries.clear();
        words.clear();
        views.clear();
        samplers.clear();
      }
      if (2 * (entries.size() + 1) > table.size()) {
        table.assign(std::max<size_t>(2 * table.size(), 4096), -1);
        const size_t mask = table.size() - 1;
        for (size_t k = 0; k < entries.size(); k++) {
          size_t i = size_t(entries[k].hash) & mask;
          while (table[i] >= 0) {
            i = (i + 1) & mask;
          }
          table[i] = int32_t(k);
        }
      }
      const size_t mask = table.size() - 1;
      size_t i = size_t(hash) & mask;
      while (table[i] >= 0) {
        i = (i + 1) & mask;
      }
      table[i] = int32_t(entries.size());
      HeldTextureSet e{};
      e.shader = shader;
      e.hash = hash;
      e.words_at = uint32_t(words.size());
      e.word_count = count;
      e.views_at = uint32_t(views.size());
      e.view_count = view_count;
      e.samplers_at = uint32_t(samplers.size());
      e.sampler_count = sampler_count;
      words.insert(words.end(), key, key + count);
      views.resize(views.size() + view_count);
      samplers.resize(samplers.size() + sampler_count);
      entries.push_back(e);
      return int32_t(entries.size() - 1);
    }
  };
  HeldTextureSets held_texture_sets[2];
  // --native_renderer_check_held_texture_sets: hits checked, differing.
  bool check_held_texture_sets = false;
  uint64_t held_checked = 0, held_differing = 0;
  std::chrono::steady_clock::time_point held_logged{};
  void CheckHeldTextureSet(const HeldTextureSet& e, uint32_t stage);
  uint32_t texture_set_used[2] = {};  // the last one used (tried first)
  uint32_t texture_set_next[2] = {};  // the one replaced next
  bool reuse_texture_sets = true;
  // --filter_ui_sprites.
  bool filter_sprites = true;
  // Each texture fetch constant's reader scale (TextureCache::ReaderScale)
  // for its words while the texture cache's generation holds (the answer
  // changes only with a generation), kept only for words without signs or
  // an exponent bias (those are logged, by shader, at every draw).
  struct ReaderScaleSlot {
    uint32_t words[6];
    uint64_t generation;
    float scale;
    bool valid = false;
  } reader_scales[32];
  // The last pipelines GetPipeline gave (they're never destroyed), the last
  // one first: the backend's lookup hashes the whole key; ~73% of draws
  // repeat the last draw's pipeline.
  struct RecentPipeline {
    PipelineKey key;
    gpu::Pipeline* pipeline = nullptr;
    const void* layout = nullptr;  // backend->ResourceLayout(pipeline)
  };
  std::array<RecentPipeline, 4> recent_pipelines{};
  uint32_t recent_pipeline_last = 0, recent_pipeline_next = 0;
  // The last pixel shader found in (or added to) frame_pixel_shaders this
  // frame, so draws repeating it skip the search.
  uint64_t listed_pixel_shader = 0;
  bool listed_pixel_shader_valid = false;
  // Draws' shader lookups kept by what they read from the shader objects
  // (cache_shader_lookups; ShaderLookupTable), the last draw's checked
  // first.
  bool cache_shader_lookups = true;
  ShaderLookupTable shader_lookups;
  ShaderLookupTable::Key last_shader_key = {};
  ShaderLookup last_shader_lookup;
  bool last_shader_valid = false;
  // The shader's backend object, made at its first use.
  gpu::Shader* GetShader(const TranslatedShader* shader);
  bool Reserve(uint64_t size, uint32_t& offset, uint8_t*& data);
  void BeginRendering(Target* color, Target* depth);
  void Draw(uint32_t device, const DrawCall& call);
};

bool Passes::State::CreateRings() {
  rings.resize(frames_in_flight);
  return true;
}

// Called once constants_layout exists (CreateDescriptors).
bool Passes::State::CreateConstantBlock(Ring& ring) {
  ConstantBlock block;
  block.object = backend->CreateBuffer({kConstantBlockSize, gpu::kBufferUniform, true});
  if (!block.object) {
    return false;
  }
  block.mapped = backend->Mapped(block.object);
  gpu_memory::Allocated(gpu_memory::Kind::kConstants, backend->MemorySize(block.object));
  const uint32_t ranges[kConstantBlocks] = {uint32_t(sizeof(DrawConstants)),
                                            kFloatConstantsRange, kFloatConstantsRange,
                                            kBoolLoopConstantsRange};
  if (!backend->DescribeConstants(block.object, ranges)) {
    return false;
  }
  ring.blocks.push_back(block);
  return true;
}

bool Passes::State::CreateDescriptors() {
  for (Ring& ring : rings) {
    if (!CreateConstantBlock(ring)) {
      return false;
    }
  }

  gpu::SamplerDesc sampler_desc;
  sampler_desc.mag_filter = sampler_desc.min_filter = gpu::Filter::kLinear;
  sampler_desc.max_lod = 1000.0f;  // all levels
  sampler = backend->CreateSampler(sampler_desc);
  return sampler != nullptr;
}

bool Passes::State::CreateDummyTextures() {
  // White or zero, ready to sample.
  const uint8_t white[6][4] = {{255, 255, 255, 255}, {255, 255, 255, 255}, {255, 255, 255, 255},
                               {255, 255, 255, 255}, {255, 255, 255, 255}, {255, 255, 255, 255}};
  const uint8_t zero[6][4] = {};
  for (bool is_white : {true, false}) {
    const void* texels = is_white ? &white : &zero;
    gpu::ImageDesc desc;
    desc.format = gpu::Format::kR8G8B8A8Unorm;
    desc.usage = gpu::kImageSampled | gpu::kImageCopyDest;
    desc.type = gpu::ImageType::k2DArray;
    gpu::Image* array = NewImage(desc, texels);
    desc.type = gpu::ImageType::k3D;
    gpu::Image* volume = NewImage(desc, texels);
    desc.type = gpu::ImageType::kCube;
    desc.layers = 6;
    gpu::Image* cube = NewImage(desc, texels);
    if (!array || !volume || !cube) {
      return false;
    }
    (is_white ? dummy_2d_array : zero_2d_array) = array;
    (is_white ? dummy_3d : zero_3d) = volume;
    (is_white ? dummy_cube : zero_cube) = cube;
    gpu::View** views = is_white ? dummy_views : zero_views;
    const gpu::ImageType types[3] = {gpu::ImageType::k2DArray, gpu::ImageType::k3D,
                                     gpu::ImageType::kCube};
    gpu::Image* images[3] = {array, volume, cube};
    for (uint32_t i = 0; i < 3; i++) {
      gpu::ViewDesc view;
      view.type = types[i];
      views[i] = backend->CreateView(images[i], view);
      if (!views[i]) {
        return false;
      }
    }
  }
  return true;
}

gpu::TextureSet* Passes::State::GetTextureSet(const TranslatedShader* shader, uint32_t stage) {
  LastTextureSet* kept = last_texture_sets[stage];
  const uint32_t* fetch = regs.fetch;
  const uint64_t generation = textures.generation();
  const uint64_t memory_generation = textures.memory_generation();
  uint64_t sampler_generation = textures.sampler_generation();
  if (reuse_texture_sets) {
    // The last one used first, then the others.
    const uint32_t first = texture_set_used[stage];
    for (uint32_t n = 0; n < kKeptTextureSets; n++) {
      const uint32_t at = n == 0 ? first : (n <= first ? n - 1 : n);
      const LastTextureSet& last = kept[at];
      if (!last.set || last.shader != shader ||
          last.generation != (last.resolved ? generation : memory_generation) ||
          last.sampler_generation != sampler_generation) {
        continue;
      }
      bool same = true;
      for (uint32_t mask = last.fetch_mask; mask && same; mask &= mask - 1) {
        uint32_t i = 6 * uint32_t(std::countr_zero(mask));
        same = !std::memcmp(last.fetch + i, fetch + i, 24);
      }
      if (same) {
        texture_set_used[stage] = at;
        return last.set;
      }
    }
  }
  // Held from an earlier frame: no views and samplers to look up, and the
  // backend's set itself again while it holds.
  const bool hold = reuse_texture_sets && shader && !hide_cubes;
  HeldTextureSets& held = held_texture_sets[stage];
  uint32_t key[32 * 6];
  uint32_t key_count = 0;
  uint64_t hash = 0;
  int32_t index = -1;
  gpu::TextureSet* set = nullptr;
  if (hold) {
    for (uint32_t mask = shader->TextureFetchMask(); mask; mask &= mask - 1) {
      std::memcpy(key + key_count, fetch + 6 * uint32_t(std::countr_zero(mask)), 24);
      key_count += 6;
    }
    hash = base::Hash64(key, 4 * key_count, uint64_t(reinterpret_cast<uintptr_t>(shader)));
    index = held.Find(shader, hash, key, key_count);
    if (index >= 0) {
      HeldTextureSet& e = held.entries[index];
      if (e.generation == (e.resolved ? generation : memory_generation) &&
          e.sampler_generation == sampler_generation) {
        gpu::View* const* views = held.views.data() + e.views_at;
        gpu::Sampler* const* samplers = held.samplers.data() + e.samplers_at;
        const uint64_t set_generation = backend->TextureSetGeneration();
        const auto backend_stage = stage == 0 ? gpu::ShaderStage::kVertex : gpu::ShaderStage::kPixel;
        if (set_generation && frame < HeldTextureSet::kSlots &&
            e.set_generations[frame] == set_generation && e.sets[frame]) {
          set = e.sets[frame];
          if (keeper && e.noted_recording != keeper->recording_serial()) {
            keeper->NoteTextureSet(set, GetShader(shader), backend_stage, views, e.view_count,
                                   samplers, e.sampler_count);
          }
        } else {
          set = backend->MakeTextureSet(GetShader(shader), backend_stage, views, e.view_count,
                                        samplers, e.sampler_count);
          if (set && frame < HeldTextureSet::kSlots) {
            e.sets[frame] = set;
            e.set_generations[frame] = set_generation;
          }
        }
        e.noted_recording = keeper ? keeper->recording_serial() : 0;
        if (set) {
          built_resolved = e.resolved;
          if (check_held_texture_sets) [[unlikely]] {
            CheckHeldTextureSet(e, stage);
          }
        }
      }
    }
  }
  if (!set) {
    uint64_t unkept = textures.unkept_answers();
    built_resolved = false;
    set = BuildTextureSet(shader, stage);
    if (textures.unkept_answers() != unkept || (hide_cubes && shader)) {
      return set;  // not kept
    }
    if (hold && set) {
      if (index < 0) {
        index = held.Add(shader, hash, key, key_count, uint32_t(set_views.size()),
                         uint32_t(set_samplers.size()));
      }
      HeldTextureSet& e = held.entries[index];
      std::copy(set_views.begin(), set_views.end(), held.views.begin() + e.views_at);
      std::copy(set_samplers.begin(), set_samplers.end(), held.samplers.begin() + e.samplers_at);
      e.resolved = built_resolved;
      e.generation = built_resolved ? generation : memory_generation;
      e.sampler_generation = sampler_generation;
      std::fill(std::begin(e.sets), std::end(e.sets), nullptr);
      std::fill(std::begin(e.set_generations), std::end(e.set_generations), 0);
      if (frame < HeldTextureSet::kSlots) {
        e.sets[frame] = set;
        e.set_generations[frame] = backend->TextureSetGeneration();
      }
      e.noted_recording = keeper ? keeper->recording_serial() : 0;
    }
  }
  const uint32_t at = texture_set_next[stage];
  texture_set_next[stage] = (at + 1) % kKeptTextureSets;
  texture_set_used[stage] = at;
  LastTextureSet& last = kept[at];
  if (shader != last.shader || !last.set) {
    last.shader = shader;
    last.fetch_mask = shader ? shader->TextureFetchMask() : 0;
  }
  last.resolved = built_resolved;
  last.generation = built_resolved ? generation : memory_generation;
  last.sampler_generation = sampler_generation;
  for (uint32_t mask = last.fetch_mask; mask; mask &= mask - 1) {
    uint32_t i = 6 * uint32_t(std::countr_zero(mask));
    std::memcpy(last.fetch + i, fetch + i, 24);
  }
  last.set = set;
  return set;
}

void Passes::State::CheckHeldTextureSet(const HeldTextureSet& e, uint32_t stage) {
  BuildTextureSet(e.shader, stage);
  held_checked++;
  held_differing +=
      set_views.size() != e.view_count || set_samplers.size() != e.sampler_count ||
      !std::equal(set_views.begin(), set_views.end(),
                  held_texture_sets[stage].views.begin() + e.views_at) ||
      !std::equal(set_samplers.begin(), set_samplers.end(),
                  held_texture_sets[stage].samplers.begin() + e.samplers_at);
  const auto now = std::chrono::steady_clock::now();
  if (now - held_logged >= std::chrono::seconds(5)) {
    held_logged = now;
    ITC_LOG_INFO("native renderer: held texture sets: {} checked, {} differing", held_checked,
                 held_differing);
  }
}

gpu::TextureSet* Passes::State::LayerTextureSet(const TranslatedShader* shader) {
  // The set as the stage's (BuildTextureSet), stages 0 and 1 the classes'
  // arrays (made up to date first, outside the render pass).
  gpu::View* arrays[2] = {};
  for (uint32_t k = 0; k < 2; k++) {
    if (layer_classes[k]) {
      arrays[k] = layer_arrays.View(layer_classes[k], k, [this] { EndRendering(); });
    }
  }
  if (!BuildTextureSet(shader, 1)) {
    return nullptr;
  }
  for (size_t i = 0; i < set_views.size(); i++) {
    const uint32_t constant = shader->textures[i].fetch_constant;
    if (constant < 2 && arrays[constant]) {
      set_views[i] = arrays[constant];
    }
  }
  return backend->MakeTextureSet(GetShader(shader), gpu::ShaderStage::kPixel, set_views.data(),
                                 uint32_t(set_views.size()), set_samplers.data(),
                                 uint32_t(set_samplers.size()));
}

gpu::TextureSet* Passes::State::BuildTextureSet(const TranslatedShader* shader, uint32_t stage) {
  // The views and samplers for the shader's bindings, from the current
  // fetch constants; placeholders for what can't be had.
  size_t texture_count = shader ? shader->textures.size() : 0;
  size_t sampler_count = shader ? shader->samplers.size() : 0;
  std::vector<gpu::View*>& views = set_views;
  std::vector<gpu::Sampler*>& samplers = set_samplers;
  views.resize(texture_count);
  samplers.resize(sampler_count);
  for (size_t i = 0; i < texture_count; i++) {
    const ShaderTexture& texture = shader->textures[i];
    const uint32_t* fetch =
        &regs.fetch[6 * texture.fetch_constant];
    if (log_texture_bindings) {
      uint32_t extra[4] = {uint32_t(texture.view_type), 0, 0, 0};
      CountBinding(true, texture.fetch_constant, fetch, extra);
    }
    gpu::View* view = hide_cubes && texture.view_type == gpu::ImageType::kCube
                          ? nullptr
                          : textures.GetView(fetch, texture.view_type, texture.fetch_constant);
    built_resolved |= view && textures.last_view_resolved();
    bool mismatched = false;
    if (uint64_t total = textures.mismatched_total(); total != mismatched_seen) {
      mismatched = true;
      mismatched_seen = total;
    }
    // Which shaders sample a texture of another dimension than declared.
    if (mismatched && mismatch_lines.size() < 20 && base::InfoLogEnabled()) {
      std::string key = std::format(
          "{} shader {:016X} fetch constant {} declares view type {}; texture {:08X} format {} "
          "dimension {} {}x{}",
          shader->stage == ShaderStage::kVertex ? "vertex" : "pixel", shader->hash,
          texture.fetch_constant, int(texture.view_type), fetch[1] & 0xFFFFF000u, fetch[1] & 0x3F,
          (fetch[5] >> 9) & 3, (fetch[2] & 0x1FFF) + 1, ((fetch[2] >> 13) & 0x1FFF) + 1);
      if (mismatch_lines.insert(key).second) {
        ITC_LOG_INFO("native renderer: dimension mismatch: {} (frame {})", key, frames);
      }
    }
    if (!view) {
      const uint32_t type = texture.view_type == gpu::ImageType::k3D     ? 1
                            : texture.view_type == gpu::ImageType::kCube ? 2
                                                                         : 0;
      view = (mismatched ? zero_views : dummy_views)[type];
    }
    views[i] = view;
  }
  for (size_t i = 0; i < sampler_count; i++) {
    const ShaderSampler& binding = shader->samplers[i];
    const uint32_t* fetch =
        &regs.fetch[6 * binding.fetch_constant];
    if (log_texture_bindings) {
      uint32_t extra[4] = {binding.mag_filter, binding.min_filter, binding.mip_filter,
                           binding.aniso_filter};
      CountBinding(false, binding.fetch_constant, fetch, extra);
    }
    const render::SamplerState& stage_state = render::StageSampler(binding.fetch_constant);
    gpu::Sampler* texture_sampler;
    if (filter_sprites && IsSpritePixelShader(shader->hash) &&
        (stage_state.mag_filter == gpu::Filter::kNearest ||
         stage_state.min_filter == gpu::Filter::kNearest)) {
      render::SamplerState linear = stage_state;
      linear.mag_filter = linear.min_filter = gpu::Filter::kLinear;
      texture_sampler = textures.GetSampler(linear, fetch);
    } else {
      texture_sampler = textures.GetSampler(stage_state, fetch);
    }
    samplers[i] = texture_sampler ? texture_sampler : sampler;
  }

  // The backend's set of them (one per distinct contents a frame).
  bool found = false;
  gpu::TextureSet* set = backend->MakeTextureSet(
      GetShader(shader), stage == 0 ? gpu::ShaderStage::kVertex : gpu::ShaderStage::kPixel,
      views.data(), uint32_t(texture_count), samplers.data(), uint32_t(sampler_count), &found);
  if (log_texture_bindings) {
    binding_counts.sets++;
    binding_counts.sets_found += found;
  }
  return set;
}

void Passes::State::CountBinding(bool view, uint32_t slot, const uint32_t* fetch,
                                 const uint32_t extra[4]) {
  TextureBindingCounts& c = binding_counts;
  uint64_t generation = textures.generation();
  uint32_t words[10];
  std::memcpy(words, fetch, 24);
  std::memcpy(words + 6, extra, 16);
  LastBinding& last = (view ? last_view : last_sampler)[slot & 31];
  bool same_words = last.valid && !std::memcmp(last.words, words, sizeof(words));
  // Samplers don't depend on textures: no generation.
  bool same = same_words && (!view || last.generation == generation);
  std::memcpy(last.words, words, sizeof(words));
  last.generation = generation;
  last.valid = true;
  uint64_t hash = base::Hash64(words, sizeof(words));
  if (view) {
    c.views++;
    c.view_same_slot += same;
    c.view_same_slot_words += same_words;
    auto [it, added] = views_seen.try_emplace(hash, generation);
    c.view_seen += !added && it->second == generation;
    it->second = generation;
    if (views_seen.size() > (1u << 20)) {
      views_seen.clear();
    }
  } else {
    c.samplers++;
    c.sampler_same_slot += same;
    c.sampler_seen += !samplers_seen.insert(hash).second;
  }
}

void Passes::State::CountDrawBindings(const TranslatedShader* vertex,
                                      const TranslatedShader* pixel) {
  TextureBindingCounts& c = binding_counts;
  const uint32_t* fetch = regs.fetch;
  uint64_t generation = textures.generation();
  LastDraw& last = last_draw;
  // Whether a stage's shader and the fetch constants it reads are as at the
  // last draw.
  auto stage_same = [&](const TranslatedShader* shader, const TranslatedShader* last_shader) {
    if (!last.valid || shader != last_shader) {
      return false;
    }
    if (!shader) {
      return true;
    }
    for (const ShaderTexture& texture : shader->textures) {
      uint32_t i = 6 * (texture.fetch_constant & 31);
      if (std::memcmp(last.fetch + i, fetch + i, 24)) {
        return false;
      }
    }
    for (const ShaderSampler& sampler : shader->samplers) {
      uint32_t i = 6 * (sampler.fetch_constant & 31);
      if (std::memcmp(last.fetch + i, fetch + i, 24)) {
        return false;
      }
    }
    return true;
  };
  bool vertex_same = stage_same(vertex, last.vertex);
  bool pixel_same = stage_same(pixel, last.pixel);
  bool same_generation = last.generation == generation;
  c.draws++;
  c.draws_textured += (vertex && (!vertex->textures.empty() || !vertex->samplers.empty())) ||
                      (pixel && (!pixel->textures.empty() || !pixel->samplers.empty()));
  c.draws_same_words += vertex_same && pixel_same;
  c.draws_same += vertex_same && pixel_same && same_generation;
  c.vertex_same += vertex_same && same_generation;
  c.pixel_same += pixel_same && same_generation;
  last.vertex = vertex;
  last.pixel = pixel;
  last.generation = generation;
  std::memcpy(last.fetch, fetch, sizeof(last.fetch));
  last.valid = true;
}

gpu::Shader* Passes::State::GetShader(const TranslatedShader* shader) {
  if (!shader) {
    return nullptr;
  }
  if (!shader->gpu) {
    gpu::ShaderDesc desc;
    desc.stage = shader->stage == ShaderStage::kVertex ? gpu::ShaderStage::kVertex
                                                       : gpu::ShaderStage::kPixel;
    desc.spirv = shader->spirv.data();
    desc.spirv_words = shader->spirv.size();
    desc.hlsl = shader->hlsl;
    desc.defines = shader->hlsl_defines;
    for (const ShaderTexture& texture : shader->textures) {
      desc.textures.push_back(texture.view_type);
    }
    desc.samplers = uint32_t(shader->samplers.size());
    desc.samplers_at_zero = shader->samplers_at_zero;
    if (shader->stage == ShaderStage::kVertex) {
      const auto& fetches = shader->vertex_fetches;
      for (uint32_t n = 0; n < fetches.size() && n < kMaxVertexFetches; n++) {
        uint32_t stride = 4 * fetches[n].stride_words;
        gpu::Format format = RawWordsFormat(fetches[n].words);
        for (uint32_t g = 0; g < 3; g++) {
          uint32_t binding = shader->rectangle_list ? 3 * n + g : n;
          if (shader->rectangle_list || g == 0) {
            desc.bindings.push_back({binding, shader->rectangle_list ? 3 * stride : stride,
                                     shader->rectangle_list});
          }
          desc.attributes.push_back({3 * n + g, binding, format, 0});
        }
      }
    }
    // (A cache of the shader's: kept with it.)
    ScopedCost cost(g_frame_costs.shader_ns);
    g_frame_costs.shaders++;
    const_cast<TranslatedShader*>(shader)->gpu = backend->CreateShader(desc);
    debug::ConstantChurn_Shader(shader->gpu, shader->stage == ShaderStage::kVertex,
                                shader->port_hash, shader->float_first);
  }
  return shader->gpu;
}

bool Passes::State::Reserve(uint64_t size, uint32_t& offset, uint8_t*& data) {
  uint64_t alignment = std::max<uint64_t>(backend->ConstantsAlignment(), 16);
  uint64_t start = (ring_offset + alignment - 1) / alignment * alignment;
  if (start + size > kConstantBlockSize) {
    return false;
  }
  ring_offset = start + size;
  offset = uint32_t(start);
  data = constant_block().mapped + start;
  return true;
}

bool Passes::State::ReserveDrawConstants() {
  uint64_t alignment = std::max<uint64_t>(backend->ConstantsAlignment(), 16);
  const uint64_t kDrawConstants =
      sizeof(DrawConstants) + 2 * kFloatConstantsRange + kBoolLoopConstantsRange;
  if (ring_offset + kDrawConstants + kConstantBlocks * alignment <= kConstantBlockSize) {
    return true;
  }
  Ring& ring = rings[frame];
  if (ring.block + 1 == ring.blocks.size()) {
    if (!CreateConstantBlock(ring)) {
      return false;
    }
    ITC_LOG_INFO("native renderer: frame {} constants: block {} added ({} MB each)", frame,
                 ring.blocks.size(), kConstantBlockSize >> 20);
  }
  ring.block++;
  ring_offset = 0;
  std::fill(std::begin(last_constants.valid), std::end(last_constants.valid), false);
  return true;
}

bool Passes::State::PlaceConstants(uint32_t block, const void* bytes, uint32_t size,
                                   uint32_t range, uint32_t& offset, bool copied, bool same) {
  LastConstants& last = last_constants;
  uint8_t* copy = last.bytes[block];
  if (!copied) {
    same = last.valid[block] && last.sizes[block] == size && SameBytes(copy, bytes, size);
  }
  // (A block with nothing to read can point anywhere.)
  if (reuse_constants && last.valid[block] &&
      (size == 0 || (same && last.sizes[block] == size))) {
    offset = last.offsets[block];
    stats.constants_reused[block]++;
    return true;
  }
  uint8_t* data;
  if (!Reserve(range, offset, data)) {
    last.valid[block] = false;
    return false;
  }
  if (!copied) {
    std::memcpy(copy, bytes, size);
  }
  if (write_ring) {
    std::memcpy(data, copy, size);
  }
  last.valid[block] = true;
  last.offsets[block] = offset;
  last.sizes[block] = size;
  stats.constant_bytes += size;
  return true;
}

void Passes::State::EndRendering() {
  if (rendering) {
    debug::phases::Scope phase(debug::phases::kRenderBackendPasses);
    backend->EndPass();
    rendering = false;
  }
}

void Passes::State::BeginRendering(Target* color, Target* depth) {
  if (rendering && bound_color == color && bound_depth == depth) {
    return;
  }
  debug::phases::Scope phase(debug::phases::kRenderBackendPasses);
  EndRendering();
  if (color) {
    RestoreContents(*color);
  }
  if (depth) {
    RestoreContents(*depth);
  }
  gpu::PassTarget color_target, depth_target;
  gpu::Extent2D extent{UINT32_MAX, UINT32_MAX};
  if (color) {
    backend->Use(color->image, gpu::Usage::kColorTarget);
    color_target.image = color->image;
    extent = color->extent;
  }
  if (depth) {
    backend->Use(depth->image, gpu::Usage::kDepthTarget);
    depth_target.image = depth->image;
    extent = {std::min(extent.width, depth->extent.width),
              std::min(extent.height, depth->extent.height)};
  }
  backend->BeginPass(color_target, depth_target, {0, 0, extent.width, extent.height});
  bound_color = color;
  bound_depth = depth;
  render_extent = extent;
  rendering = true;
}

Target* Passes::State::GetTarget(uint32_t object,
                                 bool depth) {
  Surface surface = ReadSurface(object);
  gpu::Format format = depth ? kDepthFormat : ColorFormat(surface.format);
  if (format == gpu::Format::kUndefined || !surface.pitch) {
    return nullptr;
  }
  // A target an image, by the surface object the game made it as, its size,
  // samples and format. Surfaces drawn while tiling get targets of their
  // own, as large as the tiles together.
  const uint32_t k0 = uint32_t(depth), k1 = object, k2 = surface.width, k3 = surface.height,
                 k4 = surface.msaa, k5 = uint32_t(format), k6 = tiling ? 1u : 0u;
  // Compared word by word with the values in registers (a key built in the
  // stack and read back in vectors stalls: the loads wider than the stores).
  for (const RecentTarget& r : recent_targets) {
    const uint32_t* k = r.key.data();
    if (r.target && ((k[0] ^ k0) | (k[1] ^ k1) | (k[2] ^ k2) | (k[3] ^ k3) | (k[4] ^ k4) |
                     (k[5] ^ k5) | (k[6] ^ k6)) == 0) {
      return r.target->image ? r.target : nullptr;
    }
  }
  const std::array<uint32_t, 7> key{k0, k1, k2, k3, k4, k5, k6};
  auto [it, added] = targets.try_emplace(key);
  Target& t = it->second;
  recent_targets[recent_target_next] = {key, &t};
  recent_target_next = (recent_target_next + 1) % recent_targets.size();
  if (!added) {
    return t.image ? &t : nullptr;
  }
  t.depth = depth;
  t.surface = surface;
  t.format = format;
  t.samples = TargetSamples(surface.msaa, format);
  t.guest_extent = {std::clamp(surface.width, 1u, 8192u), std::clamp(surface.height, 1u, 8192u)};
  if (tiling) {
    t.guest_extent = {std::max(t.guest_extent.width, tiling_extent.width),
                      std::max(t.guest_extent.height, tiling_extent.height)};
  }
  t.scale = IsMainViewSurface(surface) ? main_view_scale : scale;
  t.extent = ScaledBy(t.guest_extent, t.scale);
  if (!CreateTargetImage(t)) {
    ITC_LOG_ERROR("native renderer: couldn't create a {}x{} target", t.extent.width,
                  t.extent.height);
    t.image = nullptr;
    return nullptr;
  }
  ITC_LOG_INFO("native renderer: {} target: surface {:08X}, pitch {}, MSAA {}, format {}; {}x{}{} "
               "({}x{} drawn, {} samples)",
               depth ? "depth" : "color", object, surface.pitch, surface.msaa,
               surface.format, t.guest_extent.width, t.guest_extent.height,
               tiling ? " (tiled)" : "", t.extent.width, t.extent.height, t.samples);
  stats.targets++;
  ClearValue initial;
  initial.depth = 1.0f;
  ClearTarget(t, initial);
  return &t;
}

uint32_t Passes::State::TargetSamples(uint32_t msaa, gpu::Format format) {
  if (msaa == 0) {
    return 1;
  }
  const uint32_t wanted = PlayerSamples(msaa);
  // What the GPU takes for this format and for depth alike (a target's
  // color and depth must match), by format, once.
  for (const auto& [f, w, samples] : max_samples) {
    if (f == format && w == wanted) {
      return samples;
    }
  }
  const uint32_t samples =
      std::min(backend->MaxSamples(format, wanted), backend->MaxSamples(kDepthFormat, wanted));
  if (samples != wanted) {
    ITC_LOG_WARN("native renderer: {}x MSAA isn't available for format {}; {}x instead",
                    wanted, uint32_t(format), samples);
  }
  max_samples.push_back({format, wanted, samples});
  return samples;
}

bool Passes::State::CreateTargetImage(Target& t) {
  gpu::ImageDesc desc;
  desc.format = t.format;
  desc.width = t.extent.width;
  desc.height = t.extent.height;
  desc.samples = t.samples;
  desc.usage = gpu::kImageSampled | gpu::kImageCopySource | gpu::kImageCopyDest |
               (t.depth ? gpu::kImageDepthTarget : gpu::kImageColorTarget);
  t.image = NewImage(desc);
  return t.image != nullptr;
}

void Passes::State::RestoreContents(Target& t) {
  if (!t.handed_image) {
    return;
  }
  gpu::Image* handed = t.handed_image;
  t.handed_image = nullptr;
  if (!textures.HoldsHanded(t.handed_fetch, t.handed_scale, handed)) {
    return;  // gone (a race's end): as after a clear
  }
  EndRendering();
  // The destination keeps its image ready to sample.
  backend->Use(handed, gpu::Usage::kCopySource);
  backend->Use(t.image, gpu::Usage::kCopyDest);
  backend->CopyImage(handed, t.image, t.extent.width, t.extent.height);
  backend->Use(handed, gpu::Usage::kSampled);
  recorded.valid = false;
  stats.resolves_copied_back++;
  if (logged_copy_backs.insert(uint64_t(t.surface.pitch) << 32 | t.handed_fetch[1]).second) {
    ITC_LOG_INFO("native renderer: target (pitch {}, format {}) drawn or read again without a "
                 "clear after handing its image to {:08X}: copied back",
                 t.surface.pitch, t.surface.format, t.handed_fetch[1] & 0xFFFFF000u);
  }
}

void Passes::State::ClearTarget(Target& target, const ClearValue& value, uint32_t aspects) {
  if (log_draw_lights && target.depth) [[unlikely]] {
    LogLightDepthState(std::format("depth clear: pitch {} format {} to {:g} (aspects {})",
                                   target.surface.pitch, target.surface.format, value.depth,
                                   aspects));
  }
  EndRendering();
  if (!aspects || aspects == target.aspects()) {
    target.handed_image = nullptr;  // all of it cleared
  }
  backend->Use(target.image, gpu::Usage::kCopyDest);
  const uint32_t cleared = aspects ? aspects : target.aspects();
  if (target.depth) {
    backend->ClearDepthStencil(target.image, value.depth, value.stencil,
                               (cleared & kAspectDepth) != 0, (cleared & kAspectStencil) != 0);
  } else {
    uint32_t bits[4];
    std::memcpy(bits, value.color, sizeof(bits));
    backend->ClearColor(target.image, bits);
  }
}

bool Passes::State::ResolveInto(Target& source,
                                uint32_t destination, const int32_t* rect,
                                const int32_t* point, uint32_t flags) {
  // The destination texture's fetch constant (+28..+48), its addresses
  // made physical as SetTexture makes them.
  uint32_t fetch[6];
  for (uint32_t k = 0; k < 6; k++) {
    fetch[k] = guest::LoadU32(destination + 28 + 4 * k);
  }
  fetch[1] = (fetch[1] & 0xFFFu) | GpuPhysicalAddress(fetch[1] & 0xFFFFF000u);
  fetch[5] = (fetch[5] & 0xFFFu) | GpuPhysicalAddress(fetch[5] & 0xFFFFF000u);
  RestoreContents(source);
  TextureCache::ResolveDestination dest;
  if (!textures.GetResolveDestination(fetch, source.scale, dest)) {
    return false;
  }
  if (log_draw_lights) [[unlikely]] {
    const uint32_t address = fetch[1] & 0xFFFFF000u;
    auto counted = std::find_if(light_resolve_counts.begin(), light_resolve_counts.end(),
                                [&](const auto& c) { return c.first == address; });
    if (counted == light_resolve_counts.end()) {
      light_resolve_counts.push_back({address, 1});
    } else {
      counted->second++;
    }
    const auto now = std::chrono::steady_clock::now();
    if (now - light_resolve_second >= std::chrono::seconds(1)) {
      light_resolve_second = now;
      std::string line;
      for (const auto& [a, n] : light_resolve_counts) {
        line += std::format(" {:08X}x{}", a, n);
      }
      ITC_LOG_INFO("draw lights: resolves in the last second:{}", line);
      light_resolve_counts.clear();
    }
    const uint64_t key = uint64_t(fetch[1] & 0xFFFFF000u) << 32 ^ uint64_t(fetch[1] & 0x3F) << 26 ^
                         uint64_t(dest.width) << 13 ^ dest.height ^ uint64_t(source.depth) << 25;
    if (std::find(light_resolves.begin(), light_resolves.end(), key) == light_resolves.end()) {
      light_resolves.push_back(key);
      ITC_LOG_INFO("draw lights: resolve of a {} target (pitch {}, format {}) into {:08X} format "
                   "{} {}x{}{}",
                   source.depth ? "depth" : "color", source.surface.pitch, source.surface.format,
                   fetch[1] & 0xFFFFF000u, fetch[1] & 0x3F, dest.width, dest.height,
                   hand_over_resolves ? "" : " (hand-over off)");
    }
  }
  // Source rectangle (left, top, right, bottom) and destination point.
  int32_t left = 0, top = 0, right = int32_t(dest.width), bottom = int32_t(dest.height);
  if (rect) {
    left = rect[0];
    top = rect[1];
    right = rect[2];
    bottom = rect[3];
  }
  int32_t x = point ? point[0] : 0, y = point ? point[1] : 0;
  left = std::max(left, 0);
  top = std::max(top, 0);
  right = std::min(right, int32_t(source.guest_extent.width));
  bottom = std::min(bottom, int32_t(source.guest_extent.height));
  int32_t width = std::min(right - left, int32_t(dest.width) - x);
  int32_t height = std::min(bottom - top, int32_t(dest.height) - y);
  uint64_t log_key = uint64_t(reinterpret_cast<uintptr_t>(&source)) * 31 + (fetch[1] >> 12);
  if (logged_resolves.insert(log_key).second) {
    ITC_LOG_INFO("native renderer: resolve from {} target (EDRAM base {}, pitch {}, MSAA {}, "
                 "format {}) rect {},{}-{},{} to {:08X} at {},{}, flags {:08X}",
                 source.depth ? "depth" : "color", source.surface.edram_base,
                 source.surface.pitch, source.surface.msaa, source.surface.format, left, top, right,
                 bottom, fetch[1] & 0xFFFFF000u, x, y, flags);
  }
  if (width <= 0 || height <= 0 || x < 0 || y < 0) {
    return false;
  }
  // In the images' pixels: each edge scaled and rounded, the same in the
  // source and the destination (made at the source's scale), so the copy
  // stays one to one.
  float source_scale = source.scale, dest_scale = dest.scale;
  int32_t host_x = ScaledBy(x, dest_scale), host_y = ScaledBy(y, dest_scale);
  int32_t host_left = ScaledBy(left, source_scale), host_top = ScaledBy(top, source_scale);
  int32_t host_width =
      std::min({ScaledBy(x + width, dest_scale) - host_x,
                ScaledBy(left + width, source_scale) - host_left,
                int32_t(dest.host_width) - host_x, int32_t(source.extent.width) - host_left});
  int32_t host_height =
      std::min({ScaledBy(y + height, dest_scale) - host_y,
                ScaledBy(top + height, source_scale) - host_top,
                int32_t(dest.host_height) - host_y, int32_t(source.extent.height) - host_top});
  if (host_width <= 0 || host_height <= 0) {
    return false;
  }
  // Red and blue swapped as the library's Resolve sets RB_COPY_DEST_INFO's
  // copy_dest_swap: when the destination's swizzle takes X from another
  // component than the first (bits 1-3 of fetch word 3), so sampling it
  // through the swizzle swaps them back.
  bool swap = !source.depth && ((fetch[3] >> 1) & 7) != 0;
  // The exponent bias: flags bits 26-31, signed (likely; 0xF4000000 is -3
  // on the main view's HDR copies).
  int32_t bias = int32_t(flags) >> 26;
  // A whole-image copy from a single-sample color target: the pass has drawn
  // into its texture. The target's image is handed to the destination, and
  // what the copy did is left to the readers (the views' swizzle, the
  // reader scale); the target draws next into the image the destination
  // held (or a new one).
  bool whole = host_x == 0 && host_y == 0 && host_left == 0 && host_top == 0 &&
               uint32_t(host_width) == dest.host_width &&
               uint32_t(host_height) == dest.host_height &&
               dest.host_width == source.extent.width && dest.host_height == source.extent.height;
  // A depth target's image is sampled as depth (the copy is the depth as
  // is, into an R32F texture), where its format can be filtered.
  bool color_hand_over = !source.depth &&
                         FormatComponents(source.format) == FormatComponents(dest.native_format) &&
                         FormatComponents(source.format) != 0;
  bool depth_hand_over = source.depth && dest.native_format == gpu::Format::kR32Float &&
                         bias == 0 && depth_filterable;
  if (hand_over_resolves && whole && !dest.copied && source.samples == 1 &&
      (color_hand_over || depth_hand_over)) {
    float reader_scale = 0.0f;
    float factor = std::ldexp(1.0f, bias);
    if (dest.normalized) {
      // What the normalized format kept: 0-1 (nothing to do for a
      // normalized target and no bias).
      if (bias != 0 || !IsUnorm(source.format)) {
        reader_scale = factor;
      }
    } else if (bias != 0) {
      reader_scale = -factor;
    }
    EndRendering();
    backend->Use(source.image, gpu::Usage::kSampled);
    TextureCache::HandedImage handed{source.image, source.format, source.depth};
    TextureCache::HandedImage back =
        textures.HandOver(fetch, source.scale, handed, swap, reader_scale);
    if (back.object) {
      source.image = back.object;  // ready to sample, as handed
    } else {
      if (logged_new_target_images < 40) {
        logged_new_target_images++;
        ITC_LOG_INFO("native renderer: hand-over to {:08X} ({}x{}, held its own {} format {}) "
                     "from target {:08X} format {}: a new target image",
                     fetch[1] & 0xFFFFF000u, dest.host_width, dest.host_height,
                     dest.handed ? "no:" : "yes:", int(dest.format), source.surface.pitch,
                     int(source.format));
      }
      source.image = nullptr;
      if (!CreateTargetImage(source)) {
        ITC_LOG_ERROR("native renderer: couldn't create a {}x{} target", source.extent.width,
                      source.extent.height);
      }
      stats.targets++;
    }
    source.handed_image = handed.object;
    std::copy(fetch, fetch + 6, source.handed_fetch);
    source.handed_scale = source.scale;
    recorded.valid = false;
    stats.resolves_handed++;
    Resolved& resolved = frame_resolves.emplace_back();
    resolved = {handed.object, {dest.host_width, dest.host_height}, fetch[1] & 0xFFFFF000u,
                fetch[1] & 0x3F, flags,
                source.depth ? gpu::Format::kR32Float : source.format};
    std::copy(fetch, fetch + 6, resolved.fetch);
    resolved.handed = true;
    resolved.scale = source.scale;
    resolved.depth = source.depth;
    return true;
  }
  if (!dest.copied && !textures.RestoreResolveDestination(fetch, source.scale, dest)) {
    return false;
  }
  EndRendering();
  backend->Use(source.image, source.depth ? gpu::Usage::kDepthSampled : gpu::Usage::kSampled);
  backend->Use(dest.object, gpu::Usage::kColorTarget);
  gpu::ResolveDraw draw;
  draw.source = source.image;
  draw.dest = dest.object;
  draw.area = {host_x, host_y, uint32_t(host_width), uint32_t(host_height)};
  draw.offset[0] = host_left - host_x;
  draw.offset[1] = host_top - host_y;
  draw.samples = source.depth ? 1 : int32_t(source.samples);
  draw.scale = std::ldexp(1.0f, bias);
  draw.swap_red_blue = swap;
  // A normalized destination kept as floats (TextureCache's
  // GetResolveDestination): clamped as the normalized format would.
  draw.clamp_unit = dest.normalized && !IsUnorm(dest.format);
  if (!backend->DrawResolve(draw)) {
    return false;
  }
  recorded.valid = false;
  backend->Use(dest.object, gpu::Usage::kSampled);
  Resolved& resolved = frame_resolves.emplace_back();
  resolved = {dest.object, {dest.host_width, dest.host_height}, fetch[1] & 0xFFFFF000u,
              fetch[1] & 0x3F, flags, dest.format};
  std::copy(fetch, fetch + 6, resolved.fetch);
  if (log_glow && dest.width == 256 && dest.height == 144 && !(flags & 0x100)) {
    uint32_t address = resolved.address & 0x1FFFF000u;
    glow_frame.addresses.push_back(address);
    if (address == glow_frame.cross_fade_texture) {
      // The texture the cross-fade reads: the history.
      glow_frame.history_resolves++;
      glow_frame.history_address = address;
    }
  }
  return true;
}

bool Passes::State::CreateMovieResources(gpu::Extent2D extent) {
  // Another size than the last movie's (none in the game: all are
  // 1280x720): the old planes are left, as the renderer leaves its other
  // images at exit.
  movie_uploads.assign(frames_in_flight, {});
  movie_extent = extent;
  const gpu::Extent2D sizes[3] = {extent,
                               {extent.width / 2, extent.height / 2},
                               {extent.width / 2, extent.height / 2}};
  const uint64_t staging_size = uint64_t(extent.width) * extent.height * 3 / 2;
  for (MovieUpload& upload : movie_uploads) {
    for (uint32_t i = 0; i < 3; i++) {
      gpu::ImageDesc desc;
      desc.format = gpu::Format::kR8Unorm;
      desc.width = sizes[i].width;
      desc.height = sizes[i].height;
      desc.usage = gpu::kImageSampled | gpu::kImageCopyDest;
      upload.planes[i] = NewImage(desc);
      if (!upload.planes[i]) {
        return false;
      }
    }
    upload.staging = backend->CreateBuffer({staging_size, gpu::kBufferCopySource, true});
    if (!upload.staging) {
      return false;
    }
    upload.mapped = backend->Mapped(upload.staging);
    gpu_memory::Allocated(gpu_memory::Kind::kOther, backend->MemorySize(upload.staging));
  }
  return true;
}

void Passes::DrawMovie(uint32_t device,
                       const MoviePlanes& planes) {
  State& s = *state_;
  if (s.movie_failed || !planes.width || !planes.height) {
    return;
  }
  if (planes.width != s.movie_extent.width || planes.height != s.movie_extent.height) {
    if (!s.CreateMovieResources({planes.width, planes.height})) {
      ITC_LOG_ERROR("native renderer: couldn't make the movies' resources; movies aren't drawn");
      s.movie_failed = true;
      return;
    }
    ITC_LOG_INFO("native renderer: movies drawn from {}x{} planes", planes.width, planes.height);
  }
  uint32_t object = render::BoundTargets().color[0];
  Target* target = object ? s.GetTarget(object, false) : nullptr;
  if (!target) {
    return;
  }
  State::MovieUpload& upload = s.movie_uploads[s.frame];
  // The planes into this frame's buffer, then into its images.
  const gpu::Extent2D sizes[3] = {{planes.width, planes.height},
                               {planes.width / 2, planes.height / 2},
                               {planes.width / 2, planes.height / 2}};
  const uint8_t* sources[3] = {planes.y, planes.u, planes.v};
  uint64_t offsets[3];
  uint64_t offset = 0;
  for (uint32_t i = 0; i < 3; i++) {
    offsets[i] = offset;
    uint64_t bytes = uint64_t(sizes[i].width) * sizes[i].height;
    std::memcpy(upload.mapped + offset, sources[i], bytes);
    offset += bytes;
  }
  s.EndRendering();
  for (uint32_t i = 0; i < 3; i++) {
    s.backend->Use(upload.planes[i], gpu::Usage::kCopyDest);
    gpu::ImageUpload copy;
    copy.offset = offsets[i];
    copy.width = sizes[i].width;
    copy.height = sizes[i].height;
    s.backend->CopyBufferToImage(upload.staging, upload.planes[i], &copy, 1);
    s.backend->Use(upload.planes[i], gpu::Usage::kSampled);
  }
  // The library's rectangle: the target's top-left 1280x720 guest pixels.
  int32_t width = std::min(State::ScaledBy(1280, target->scale), int32_t(target->extent.width));
  int32_t height = std::min(State::ScaledBy(720, target->scale), int32_t(target->extent.height));
  if (width <= 0 || height <= 0) {
    return;
  }
  s.RestoreContents(*target);
  s.backend->Use(target->image, gpu::Usage::kColorTarget);
  if (!s.backend->DrawMovie(upload.planes, target->image,
                           {0, 0, uint32_t(width), uint32_t(height)})) {
    return;
  }
  s.recorded.valid = false;
  s.stats.movie_draws++;
}

Passes::Passes() : state_(std::make_unique<State>()) {}
Passes::~Passes() = default;

bool Passes::Init(gpu::Backend& backend, uint32_t frames_in_flight, float resolution_scale) {
  State& s = *state_;
  s.backend = &backend;
  s.scene = std::make_unique<SceneDraws>(backend);
  s.scale = resolution_scale > 0.0f ? resolution_scale : 1.0f;
  s.main_view_scale =
      s.scale == 1.0f ? 1.0f : s.scale * float(kShownWidth) / float(kMainViewWidth);
  s.shown_extent = s.Scaled(gpu::Extent2D{kShownWidth, kShownHeight});
  s.main_view_extent = State::ScaledBy(gpu::Extent2D{kMainViewWidth, kMainViewHeight},
                                       s.main_view_scale);
  ITC_LOG_INFO("native renderer: resolution scale {}: frame {}x{}, 3D view {}x{} (scale {})",
               s.scale, s.shown_extent.width, s.shown_extent.height, s.main_view_extent.width,
               s.main_view_extent.height, s.main_view_scale);
  s.frames_in_flight = frames_in_flight;
  const std::string& log_level = ITC_FLAG(log_level);
  // Debug only: a map lookup or two each draw, which the measuring runs (at
  // info) shouldn't pay where players (logging off) don't.
  s.collect_interfaces = log_level == "trace" || log_level == "debug";
  s.filter_sprites = ITC_FLAG(filter_ui_sprites);
  if (!s.arena.Init(backend, frames_in_flight)) {
    return false;
  }
  const std::string& gamma = ITC_FLAG(xbox_gamma);
  if (gamma == "hdtv") {
    s.gamma_values = kXboxGammaHdtv;
  } else if (gamma == "power") {
    s.gamma_values = kXboxGammaPower;
  } else if (gamma != "off") {
    ITC_LOG_WARN("native renderer: --xbox_gamma={}: not off, hdtv or power; off", gamma);
  }
  if (s.gamma_values) {
    ITC_LOG_INFO("native renderer: --xbox_gamma={}: the Xbox 360's gamma table for that display "
                 "is applied to the frame",
                 gamma);
  }
  gpu::ImageDesc shown_desc;
  shown_desc.format = gpu::Format::kR16G16B16A16Float;  // kShownFormat
  shown_desc.width = s.shown_extent.width;
  shown_desc.height = s.shown_extent.height;
  shown_desc.usage = gpu::kImageCopySource | gpu::kImageCopyDest |
                     (s.gamma_values ? gpu::kImageStorage : 0);
  s.shown = s.NewImage(shown_desc);
  if (!s.shown ||
      !s.CreateRings() || !s.CreateDescriptors() || !s.CreateDummyTextures() ||
      !s.textures.Init(backend, frames_in_flight)) {
    ITC_LOG_ERROR("native renderer: couldn't create the passes' resources");
    return false;
  }
  s.layer_arrays.Init(&backend, &s.textures);
  s.scene->SetTextureSources(&s.textures, &s.layer_arrays, [&s] { s.EndRendering(); },
                             s.dummy_views, s.zero_views);
  s.depth_filterable = backend.CanFilter(kDepthFormat);
  ITC_LOG_INFO("native renderer: depth targets {} handed to their resolves' textures (linear "
               "filtering of the depth format {})",
               s.depth_filterable ? "can be" : "can't be",
               s.depth_filterable ? "supported" : "not supported");
  s.shaders = std::make_unique<ShaderCache>();
  backend.OpenDiskCache(DiskCacheDirectory());
  return true;
}

void Passes::SetKeeper(KeepingBackend* keeper) {
  State& s = *state_;
  s.keeper = keeper;
  if (keeper) {
    keeper->SetInlineRegion(s.arena.object(), s.arena.inline_start(),
                            VertexArena::inline_slot_bytes());
  }
}

void Passes::BeginKeptFrame(uint32_t frame_index) {
  State& s = *state_;
  s.frame = frame_index;
  s.ring_offset = 0;
  s.rings[frame_index].block = 0;
  std::fill(std::begin(s.last_constants.valid), std::end(s.last_constants.valid), false);
  s.arena.BeginKeptFrame(frame_index);
}

bool Passes::ReserveKeptConstants(uint32_t range, gpu::Buffer*& buffer, uint32_t& offset,
                                  uint8_t*& data) {
  State& s = *state_;
  if (!s.Reserve(range, offset, data)) {
    State::Ring& ring = s.rings[s.frame];
    if (ring.block + 1 == ring.blocks.size() && !s.CreateConstantBlock(ring)) {
      return false;
    }
    ring.block++;
    s.ring_offset = 0;
    if (!s.Reserve(range, offset, data)) {
      return false;
    }
  }
  buffer = s.constant_block().object;
  return true;
}

uint32_t Passes::PlaceKeptInline(const void* data, uint32_t size, uint64_t slot_offset) {
  return state_->arena.PlaceKeptInline(data, size, slot_offset);
}

void Passes::BeginFrame(uint32_t frame_index) {
  State& s = *state_;
  if (ITC_FLAG(log_texture_classes)) [[unlikely]] {
    g_texture_classes.EndFrame();
    if (++g_texture_classes.frames % 900 == 0) {
      g_texture_classes.Log();
    }
  }
  s.layer_arrays.BeginFrame();
  s.layer_pending = false;
  s.layer_frames++;
  if (s.layer_draws || s.layer_unmatched) {
    const auto now = std::chrono::steady_clock::now();
    if (now - s.layer_logged >= std::chrono::seconds(5)) {
      ITC_LOG_INFO("merged objects: {:.1f} group draws a frame, {} without layer versions; {}",
                   double(s.layer_draws) / double(std::max<uint64_t>(s.layer_frames, 1)),
                   s.layer_unmatched, s.layer_arrays.TakeStats());
      s.layer_logged = now;
      s.layer_draws = s.layer_unmatched = s.layer_frames = 0;
    }
  }
  s.frame = frame_index;
  s.ring_offset = 0;
  s.rings[frame_index].block = 0;
  s.rendering = false;
  s.recorded.valid = false;
  s.bound_color = s.bound_depth = nullptr;
  std::fill(std::begin(s.last_constants.valid), std::end(s.last_constants.valid), false);
  s.main_view = nullptr;
  s.front = nullptr;
  s.frame_resolves.clear();
  Buffers_KeepSegments(false);
  s.arena.BeginFrame(frame_index);
  if (Buffers_LogPhysicalWrites()) {
    Buffers_OnFrameStart([&s](uint32_t start, uint32_t end) { return s.textures.Holds(start, end); });
  }
  if (s.log_texture_bindings) {
    s.binding_counts.frames++;
  }
  s.id_draws.clear();
  s.id_drawn = false;
  s.UpdateWriteRing();
  s.watched_this_frame.clear();
  s.frame_pixel_shaders.clear();
  s.listed_pixel_shader_valid = false;
  for (auto& stage : s.last_texture_sets) {
    for (State::LastTextureSet& last : stage) {
      last.set = nullptr;
    }
  }
  s.textures.BeginFrame(frame_index);
  if (ITC_FLAG(log_tick_repeats)) {
    s.tick_repeats.OnFrameStart();
  }
}

void Passes::EndUploads() {
  state_->arena.EndUploads();
}

std::string Passes::TakeArenaStats() {
  return state_->arena.TakeStats();
}

// --log_draw_lights: a draw's pixel shader with its bools, loop constants
// and the float registers it reads, logged when that shader's state hasn't
// been seen (the first kMaxLightStates a shader). To compare a shader's
// lights between screens (the parking area's cars).
void Passes::State::LogDrawLights(const TranslatedShader& vertex, const TranslatedShader& pixel,
                                  bool main_view) {
  State& s = *this;
  const uint64_t vertex_hash = vertex.hash;
  constexpr size_t kMaxLightStates = 24;
  const render::Constants& c = render::ShaderConstants();
  std::string state = std::format("bools {:08X} {:08X} {:08X} {:08X}; loops",
                                  c.bool_loop.bools[1][0], c.bool_loop.bools[1][1],
                                  c.bool_loop.bools[1][2], c.bool_loop.bools[1][3]);
  for (uint32_t i = 0; i < 16; i++) {
    const int32_t* l = c.bool_loop.loops[1][i];
    if (l[0] || l[1] || l[2]) {
      state += std::format(" {}=({},{},{})", i, l[0], l[1], l[2]);
    }
  }
  for (const ShaderTexture& texture : pixel.textures) {
    const uint32_t* f = &s.regs.fetch[6 * texture.fetch_constant];
    state += std::format("; tex {}: {:08X} format {} {}x{}", texture.fetch_constant,
                         f[1] & 0xFFFFF000u, f[1] & 0x3F, (f[2] & 0x1FFF) + 1,
                         ((f[2] >> 13) & 0x1FFF) + 1);
  }
  state += "; floats";
  for (uint32_t r = 0; r < 256; r++) {
    if (pixel.float_constants[r >> 6] >> (r & 63) & 1) {
      const float* f = c.floats[1][r];
      state += std::format(" c{}=({:g},{:g},{:g},{:g})", r, f[0], f[1], f[2], f[3]);
    }
  }
  std::vector<uint64_t>& seen = s.light_states[pixel.hash];
  const uint64_t key = std::hash<std::string>{}(state) ^ vertex_hash * 0x9E3779B97F4A7C15ull ^
                       uint64_t(main_view);
  if (seen.size() >= kMaxLightStates ||
      std::find(seen.begin(), seen.end(), key) != seen.end()) {
    return;
  }
  seen.push_back(key);
  ITC_LOG_INFO("draw lights: ps {:016X} (port {:016X}) vs {:016X} (port {:016X}){} state {}: {}",
               pixel.hash, pixel.port_hash, vertex_hash, vertex.port_hash,
               main_view ? " main view" : "", seen.size(), state);
}

namespace {
// --log_vertex_declarations: a declaration's elements (D3DVERTEXELEMENT9
// as the library keeps them: +24 the count, +52 12-byte elements: +0 the
// stream, +2 the offset, +4 the type, +9 the usage, +10 the usage index),
// once for each vertex shader and declaration.
void LogVertexDeclaration(uint64_t vertex, uint64_t pixel, uint32_t declaration,
                          const uint8_t strides[16]) {
  static std::mutex mutex;
  static std::unordered_set<uint64_t> seen;
  const uint32_t count = std::min<uint32_t>(guest::LoadU32(declaration + 24), 32);
  std::string elements;
  uint64_t key = vertex;
  for (uint32_t i = 0; i < count; i++) {
    const uint32_t e = declaration + 52 + 12 * i;
    const uint32_t stream = guest::LoadU16(e), offset = guest::LoadU16(e + 2);
    const uint32_t type = guest::LoadU32(e + 4);
    const uint32_t usage = guest::LoadU8(e + 9), index = guest::LoadU8(e + 10);
    key = key * 31 + (uint64_t(stream) << 48 ^ uint64_t(offset) << 32 ^ type ^ usage << 8 ^ index);
    elements += std::format(" [s{} +{} type {:08X} usage {}.{}]", stream, offset, type, usage,
                            index);
  }
  {
    std::lock_guard lock(mutex);
    if (!seen.insert(key).second) {
      return;
    }
  }
  ITC_LOG_INFO("vertex declaration: vs_{:016X} (with ps_{:016X}), strides (words) {} {} {}:{}",
               vertex, pixel, strides[0], strides[1], strides[2], elements);
}
}  // namespace

void Passes::State::Draw(uint32_t device,
                         const DrawCall& call) {
  State& s = *this;
  auto& regs = s.regs;
  // The bound surfaces: render target 0 and depth (others aren't drawn).
  uint32_t color_object = render::BoundTargets().color[0];
  uint32_t depth_object = render::BoundTargets().depth;
  for (uint32_t i = 1; i < 4; i++) {
    // The same surface in another slot (seen: target 1 = target 0) adds
    // nothing.
    if (uint32_t object = render::BoundTargets().color[i];
        object && object != color_object) {
      if (!s.logged_extra_targets) {
        s.logged_extra_targets = true;
        Surface extra = ReadSurface(object);
        Surface first = color_object ? ReadSurface(color_object) : Surface{};
        ITC_LOG_INFO("native renderer: render target {} bound ({:08X}: EDRAM base {}, pitch {}, "
                     "MSAA {}, format {}) with target 0 {:08X} (EDRAM base {}, pitch {}, MSAA {}, "
                     "format {})",
                     i, object, extra.edram_base, extra.pitch, extra.msaa, extra.format,
                     color_object, first.edram_base, first.pitch, first.msaa, first.format);
      }
      s.stats.extra_targets++;
      break;
    }
  }
  Target* color = color_object ? s.GetTarget(color_object, false) : nullptr;
  Target* depth = depth_object ? s.GetTarget(depth_object, true) : nullptr;
  if (!color && !depth) {
    s.stats.failed++;
    s.stats.failed_by[0]++;
    return;
  }
  if (color && depth && color->samples != depth->samples) {
    s.stats.mismatched_samples++;
    return;
  }
  // The area both can be drawn in, in the guest's pixels and the images'.
  gpu::Extent2D guest_extent = color ? color->guest_extent : depth->guest_extent;
  gpu::Extent2D extent = color ? color->extent : depth->extent;
  if (color && depth) {
    guest_extent = {std::min(color->guest_extent.width, depth->guest_extent.width),
                    std::min(color->guest_extent.height, depth->guest_extent.height)};
    extent = {std::min(color->extent.width, depth->extent.width),
              std::min(color->extent.height, depth->extent.height)};
  }

  uint32_t type = call.type;
  uint32_t base_start = call.base_start;
  uint32_t primitive_count = call.primitive_count;
  PrimitiveInfo primitive;
  bool rectangle_list = type == 8, quad_list = type == 13;
  if (!GetPrimitiveInfo(type, primitive) ||
      ((rectangle_list || quad_list) && !call.inline_vertices)) {
    s.stats.unsupported++;
    return;
  }
  // The base vertex added to each index: the draw's own (the item's upper
  // half, as the library's DrawIndexedVertices puts it in VGT_INDX_OFFSET:
  // never another in the runs that compared them); 0 for inline draws.
  int32_t base_vertex = call.inline_vertices ? 0 : int32_t(base_start) >> 16;
  uint32_t start_index = base_start & 0xFFFF;
  // Inline draws: the vertices in order (indices only to expand rectangle
  // and quad lists).
  uint32_t index_count = call.inline_vertices ? call.vertex_count
                                              : primitive_count * primitive.a + primitive.b;

  // Shaders, read through physical memory as the GPU reads them.
  const render::Bindings& bound = render::BoundResources();
  uint32_t program_control, context_misc;
  render::ShaderControls(program_control, context_misc);
  uint32_t vertex_object = bound.vertex_shader;
  uint32_t pixel_object = bound.pixel_shader;
  if (!vertex_object) {
    s.stats.failed++;
    s.stats.failed_by[1]++;
    return;
  }
  uint32_t vertex_address = guest::LoadU32(vertex_object + 48);
  const uint8_t* vertex_ucode = PhysicalHostAddress(GpuPhysicalAddress(vertex_address));
  uint32_t vertex_size = guest::LoadU32(vertex_object + 600);
  uint32_t declaration = bound.declaration;
  // The fetches take their fields from the declaration and the stream
  // strides (the library's patch of the microcode no longer runs), unless
  // the shader is one the library doesn't patch (its +592 bit 6).
  bool fields_from_declaration =
      declaration && !(guest::LoadU32(vertex_object + 592) & 0x40);
  // Each stream's stride in words; an inline draw's stream 0 its own.
  uint8_t stream_strides[16];
  std::memcpy(stream_strides, bound.strides, sizeof(stream_strides));
  if (call.inline_vertices) {
    stream_strides[0] = uint8_t(call.inline_stride >> 2);
  }
  uint32_t strides[4] = {};
  if (fields_from_declaration) {
    std::memcpy(strides, stream_strides, sizeof(strides));
  }
  uint32_t pixel_address = pixel_object ? guest::LoadU32(pixel_object + 24) : 0;
  const uint8_t* pixel_ucode =
      pixel_object ? PhysicalHostAddress(GpuPhysicalAddress(pixel_address)) : nullptr;
  uint32_t pixel_size = pixel_object ? guest::LoadU32(pixel_object + 64) : 0;
  // The lookup in full: each microcode hashed once (the cache's lookups take
  // the hash), which interpolators connect them (an unconnected one the
  // pixel shader reads would be undefined), and the translations.
  auto look_up = [&] {
    ShaderLookup r;
    r.vertex_hash = MicrocodeHash(vertex_ucode, vertex_size);
    r.pixel_hash = pixel_ucode ? MicrocodeHash(pixel_ucode, pixel_size) : 0;
    // The file's microcode with the fetches' fields made for the
    // declaration, for its GLSL (shader_ports.h): the object keeps its
    // fetches' records (+60, +64) and file instructions (+192).
    VertexFetchRemap remap;
    uint32_t fetch_count = guest::LoadU32(vertex_object + 60);
    bool remapped = false;
    if (fetch_count <= 32) {
      uint32_t records[32];
      std::array<uint32_t, 3> made[32];
      for (uint32_t j = 0; j < fetch_count; j++) {
        records[j] = guest::LoadU32(vertex_object + 64 + 4 * j);
        uint32_t original[3];
        for (uint32_t w = 0; w < 3; w++) {
          original[w] = guest::LoadU32(vertex_object + 192 + 12 * j + 4 * w);
        }
        if (fields_from_declaration) {
          graphics::shader_patch::Fetch fetch = graphics::shader_patch::FetchFromDeclaration(
              records[j], original, declaration, stream_strides);
          made[j] = {fetch.words[0], fetch.words[1], fetch.words[2]};
        } else {
          made[j] = {original[0], original[1], original[2]};
        }
      }
      remapped = FitVertexFetches(vertex_ucode, vertex_size, fetch_count, records,
                                  guest::Pointer(vertex_object + 192), made, remap);
    }
    if (remapped) {
      // The shader as fitted, for the caches.
      r.vertex_hash = MicrocodeHash(remap.ucode.data(), vertex_size) ^
                      base::Hash64(remap.swizzles.data(),
                                   remap.swizzles.size() * sizeof(remap.swizzles[0]));
    }
    r.interface = s.shaders->GetInterface(vertex_ucode, vertex_size, r.vertex_hash, pixel_ucode,
                                          pixel_size, r.pixel_hash, program_control,
                                          context_misc, remapped ? &remap : nullptr);
    r.interface.param_gen_point = type == 1;  // point list
    r.interface.rectangle_list = rectangle_list;
    r.vertex = s.shaders->Get(ShaderStage::kVertex, vertex_ucode, vertex_size, r.vertex_hash,
                              r.interface, remapped ? &remap : nullptr);
    if (pixel_object) {
      r.pixel = s.shaders->Get(ShaderStage::kPixel, pixel_ucode, pixel_size, r.pixel_hash,
                               r.interface);
    }
    if (ITC_FLAG(log_vertex_declarations) && declaration && r.vertex) [[unlikely]] {
      LogVertexDeclaration(r.vertex->port_hash, r.pixel ? r.pixel->port_hash : 0, declaration,
                           stream_strides);
    }
    // The layer versions (merged objects): the layers in interpolator 15.
    if (r.vertex && r.pixel && !rectangle_list && !(r.interface.interpolator_mask >> 15 & 1) &&
        FindLayerShader(r.vertex->port_hash) && FindLayerShader(r.pixel->port_hash)) {
      ShaderCache::Interface layers = r.interface;
      layers.interpolator_mask |= 1u << 15;
      r.layer_vertex = s.shaders->Get(ShaderStage::kVertex, vertex_ucode, vertex_size,
                                      r.vertex_hash, layers, remapped ? &remap : nullptr, 1);
      r.layer_pixel = s.shaders->Get(ShaderStage::kPixel, pixel_ucode, pixel_size, r.pixel_hash,
                                     layers, nullptr, 1);
      if (FindLayerShader(r.vertex->port_hash, true)) {
        r.layer_part_vertex = s.shaders->Get(ShaderStage::kVertex, vertex_ucode, vertex_size,
                                             r.vertex_hash, layers,
                                             remapped ? &remap : nullptr, 2);
      }
    }
    return r;
  };
  // Kept by what the draw read from the shader objects and the
  // declaration (ShaderLookupTable).
  ShaderLookup lookup;
  if (s.cache_shader_lookups) {
    ShaderLookupTable::Key key = {{vertex_object, vertex_address, vertex_size,
                                   uint32_t(bound.declaration_hash >> 32),
                                   uint32_t(bound.declaration_hash), strides[0], strides[1], strides[2],
                                   strides[3], pixel_object, pixel_address, pixel_size,
                                   program_control, context_misc,
                                   uint32_t(type == 1) | uint32_t(rectangle_list) << 1 |
                                       uint32_t(fields_from_declaration) << 2,
                                   0}};
    const ShaderLookup* kept = nullptr;
    bool last = s.last_shader_valid && key == s.last_shader_key;
    if (last) {
      kept = &s.last_shader_lookup;
    } else {
      kept = s.shader_lookups.Find(key);
    }
    if (kept) {
      lookup = *kept;
    } else {
      lookup = look_up();
      // Failed translations aren't kept.
      if (lookup.vertex && (!pixel_object || lookup.pixel)) {
        s.shader_lookups.Add(key, lookup);
      }
    }
    s.last_shader_key = key;
    s.last_shader_lookup = lookup;
    s.last_shader_valid = lookup.vertex && (!pixel_object || lookup.pixel);
  } else {
    lookup = look_up();
  }
  const ShaderCache::Interface& interface = lookup.interface;
  uint64_t pixel_hash = lookup.pixel_hash;
  if (pixel_ucode && interface.param_gen_interpolator < 16) {
    s.stats.param_gen_draws++;
    if (s.collect_interfaces) {
      s.param_gen_by_shader[pixel_hash] |=
          1u << interface.param_gen_interpolator;
    }
  }
  if (pixel_ucode && s.collect_interfaces) {
    s.interpolators_by_shader[pixel_hash] |=
        uint64_t(interface.interpolator_mask) << 16 * (program_control >> 18 & 1);
  }
  TranslatedShader* vertex = lookup.vertex;
  TranslatedShader* pixel = lookup.pixel;
  // A merged objects' group (TakeLayerDraw): the layer versions; without
  // them it's drawn as its first material (the others' textures wrong),
  // counted.
  bool layer_draw = false;
  if (s.layer_pending) [[unlikely]] {
    s.layer_pending = false;
    TranslatedShader* layer_vertex = s.layer_parts ? lookup.layer_part_vertex
                                                   : lookup.layer_vertex;
    if (layer_vertex && lookup.layer_pixel && !call.inline_vertices) {
      vertex = layer_vertex;
      pixel = lookup.layer_pixel;
      layer_draw = true;
      s.layer_draws++;
    } else if (s.layer_unmatched++ < 5) {
      ITC_LOG_ERROR("merged objects: a {}group's draw without layer versions (vertex {:016X}, "
                    "pixel {:016X})",
                    s.layer_parts ? "car " : "", vertex ? vertex->port_hash : 0,
                    pixel ? pixel->port_hash : 0);
    }
  }
  if (!vertex || (pixel_object && !pixel)) {
    s.stats.failed++;
    s.stats.failed_by[2]++;
    return;
  }
  bool main_view_draw = color && color->surface.pitch == kMainViewPitch &&
                        color->surface.msaa == 1;
  if (pixel) {
    if (main_view_draw && !(listed_pixel_shader_valid && listed_pixel_shader == pixel->hash)) {
      if (std::find(frame_pixel_shaders.begin(), frame_pixel_shaders.end(), pixel->hash) ==
          frame_pixel_shaders.end()) {
        frame_pixel_shaders.push_back(pixel->hash);
      }
      listed_pixel_shader = pixel->hash;
      listed_pixel_shader_valid = true;
    }
    if (pixel->hash == skip_pixel_shader) {
      return;  // debugging aid
    }
    // The game's velocity-based motion blur: leaving its one draw out
    // leaves the frame as drawn, unblurred; and then the velocity pass it
    // reads (the scene drawn again at half resolution, ~350-470 draws a
    // frame, its own pixel shader) isn't needed either.
    constexpr uint64_t kMotionBlur = 0x7EB16456AAD56CBAull;
    constexpr uint64_t kMotionBlurVelocity = 0xECCA4F5E7E71FB5Full;
    if (skip_motion_blur && (pixel->hash == kMotionBlur || pixel->hash == kMotionBlurVelocity)) {
      return;
    }
  } else if (skip_pixel_shader == kSkipNoPixelShader) {
    return;
  }
  if (s.log_draw_lights && pixel) [[unlikely]] {
    s.LogDrawLights(*vertex, *pixel, main_view_draw);
  }
  if (record_draws || log_draw_changes) {
    // Raw, to keep recording at its usual speed (the effect being looked for
    // depends on timing); formatted with the dump.
    RecordedDraw& r = recorded_draws.emplace_back();
    r.main_view = main_view_draw;
    r.surface = color ? color->surface : depth->surface;
    r.has_color = color != nullptr;
    r.has_depth = depth != nullptr;
    r.vertex = vertex->hash;
    r.pixel = pixel ? pixel->hash : 0;
    r.type = type;
    r.count = call.inline_vertices ? call.vertex_count : primitive_count;
    r.inline_vertices = call.inline_vertices;
    if (record_draws && main_view_draw) {
      r.has_vertex_constants = true;
      const render::Constants& constants = render::ShaderConstants();
      for (uint32_t i = 0; i < 48; i++) {
        const uint32_t c = i < 32 ? i / 4 : 100 + (i - 32) / 4;
        r.vertex_constants[i] = constants.floats[0][c][i % 4];
      }
    }
    for (uint32_t k = 0; k < 96; k++) {
      if (vertex->vertex_fetch_constants[k >> 5] & (1u << (k & 31))) {
        r.vertex_fetches.push_back({k, regs.fetch[2 * k],
                                    regs.fetch[2 * k + 1]});
      }
    }
    // The render states in the registers' layouts the dump prints them in.
    const render::RenderStates& rs = render::States();
    r.render_state = {uint32_t(rs.z_enable) << 1 | uint32_t(rs.z_write) << 2 |
                          uint32_t(rs.z_func) << 4,
                      rs.blend[0].fields,
                      uint32_t(rs.alpha_func) | uint32_t(rs.alpha_test) << 3,
                      pixel_object ? 4u : 5u,
                      rs.color_write[0],
                      std::bit_cast<uint32_t>(rs.blend_constants[0]),
                      std::bit_cast<uint32_t>(rs.blend_constants[1]),
                      std::bit_cast<uint32_t>(rs.blend_constants[2]),
                      std::bit_cast<uint32_t>(rs.blend_constants[3]),
                      std::bit_cast<uint32_t>(rs.alpha_ref)};
    for (const TranslatedShader* shader : {vertex, pixel}) {
      for (size_t i = 0; shader && i < shader->textures.size(); i++) {
        const ShaderTexture& texture = shader->textures[i];
        RecordedDraw::Texture& t = r.textures.emplace_back();
        t.pixel = shader == pixel;
        t.texture = texture;
        std::memcpy(t.fetch,
                    &regs.fetch[6 * texture.fetch_constant],
                    sizeof(t.fetch));
        const render::SamplerState& sampler_state = render::StageSampler(texture.fetch_constant);
        t.mag = sampler_state.mag_filter;
        t.min = sampler_state.min_filter;
        t.mip = sampler_state.mip_mode;
      }
    }
  }

  if (log_glow && pixel && pixel->hash == kGlowCrossFade) {
    glow_frame.cross_fades++;
    glow_frame.constants.clear();
    for (uint32_t c = 0; c < 256; c++) {
      if (pixel->float_constants[c >> 6] & (uint64_t(1) << (c & 63))) {
        uint32_t at = device + kDevicePixelFloatConstants + 16 * c;
        glow_frame.constants += std::format(
            "c{} {:.4g} {:.4g} {:.4g} {:.4g}; ", c, guest::LoadFloat(at),
            guest::LoadFloat(at + 4), guest::LoadFloat(at + 8),
            guest::LoadFloat(at + 12));
      }
    }
    for (const ShaderTexture& texture : pixel->textures) {
      glow_frame.cross_fade_texture =
          regs.fetch[6 * texture.fetch_constant + 1] &
          0x1FFFF000u;
      break;
    }
  }

  current_vertex_shader = vertex->hash;
  current_pixel_shader = pixel ? pixel->hash : 0;
  drew_any = true;

  // Index buffer: +0 bit 31 = 32-bit, bits 29-30 = endianness; +24 address.
  bool index_32bit = false;
  uint32_t index_endian = 0, index_address = 0;
  if (!call.inline_vertices) {
    uint32_t index_buffer = bound.index_buffer;
    if (!index_buffer) {
      s.stats.failed++;
      s.stats.failed_by[3]++;
      return;
    }
    uint32_t index_word = guest::LoadU32(index_buffer);
    index_32bit = index_word >> 31;
    index_endian = (index_word >> 29) & 3;
    index_address = GpuPhysicalAddress(guest::LoadU32(index_buffer + 24)) +
                    start_index * (index_32bit ? 4 : 2);
  }

  // Viewport and scissor.
  bool z_enable = false, z_write = false;
  uint32_t z_func = 0;
  const render::RenderStates& states = render::States();
  // No depth drawn (RB_MODECONTROL), or a test that always passes and
  // doesn't write: off.
  {  // Depth is drawn with a pixel shader or without (depth only).
    z_enable = states.z_enable;
    z_write = states.z_write;
    z_func = uint32_t(states.z_func);
    if (z_enable && !z_write && states.z_func == gpu::CompareOp::kAlways) {
      z_enable = false;
    }
  }
  // D3D's viewport clamped to the target drawn into (a tiled target is the
  // tiles' whole size).
  render::Viewport set_viewport = render::BoundTargets().viewport;
  {
    uint64_t right = std::min<uint64_t>(uint64_t(set_viewport.x) + set_viewport.width,
                                        guest_extent.width);
    uint64_t bottom = std::min<uint64_t>(uint64_t(set_viewport.y) + set_viewport.height,
                                         guest_extent.height);
    set_viewport.width = right > set_viewport.x ? uint32_t(right - set_viewport.x) : 0;
    set_viewport.height = bottom > set_viewport.y ? uint32_t(bottom - set_viewport.y) : 0;
  }
  const DrawRegisters::Viewport viewport_info =
      HostViewport(set_viewport, states.viewport_enable, states.half_pixel_offset);
  // Scissor: the window scissor registers aren't in the shadow's flushed
  // blocks, so take it as the library keeps it: enabled by render state 200
  // (device +11600), rectangle (left, top, right, bottom) at +12416 from
  // SetScissorRect; otherwise the whole target.
  struct {
    uint32_t offset[2], extent[2];
  } scissor{{0, 0}, {guest_extent.width, guest_extent.height}};
  if (states.scissor_enable) {
    int32_t left = states.scissor[0];
    int32_t top = states.scissor[1];
    int32_t right = states.scissor[2];
    int32_t bottom = states.scissor[3];
    scissor.offset[0] = uint32_t(std::max(left, 0));
    scissor.offset[1] = uint32_t(std::max(top, 0));
    scissor.extent[0] = uint32_t(std::max(right - int32_t(scissor.offset[0]), 0));
    scissor.extent[1] = uint32_t(std::max(bottom - int32_t(scissor.offset[1]), 0));
  }
  uint32_t scissor_right = std::min(scissor.offset[0] + scissor.extent[0], guest_extent.width);
  uint32_t scissor_bottom = std::min(scissor.offset[1] + scissor.extent[1], guest_extent.height);
  if (!viewport_info.extent[0] || !viewport_info.extent[1] ||
      scissor.offset[0] >= scissor_right || scissor.offset[1] >= scissor_bottom) {
    s.stats.invisible++;
    if (!s.stats.invisible_sample[0]) {  // one example per log line
      s.stats.invisible_sample = {viewport_info.offset[0], viewport_info.offset[1],
                                  viewport_info.extent[0], viewport_info.extent[1],
                                  scissor.offset[0], scissor.offset[1], scissor.extent[0],
                                  scissor.extent[1]};
      s.stats.invisible_sample[0] |= 0x80000000u;  // mark as set
    }
    return;  // nothing visible
  }

  // The draw's own constants (draw_constants.h).
  DrawConstants system{};
  uint32_t flags = 0;
  if (primitive.polygonal) {
    flags |= kFlagPrimitivePolygonal;
  } else if (type == 2 || type == 3) {
    flags |= kFlagPrimitiveLine;
  }
  // 7: always.
  uint32_t alpha_function = states.alpha_test ? uint32_t(states.alpha_func) : 7;
  flags |= alpha_function << kFlagAlphaTestShift;
  system.flags = flags;
  for (uint32_t i = 0; i < 3; i++) {
    system.ndc_scale[i] = viewport_info.ndc_scale[i];
    system.ndc_offset[i] = viewport_info.ndc_offset[i];
  }
  system.alpha_test_reference = states.alpha_ref;
  // Each sampled texture's reader scale. The shaders sample a texture's
  // view as it is: signed, biased or gamma components and an exponent bias
  // in the texture aren't applied (none of the game's textures has them in
  // the attract race or the pad replay; logged once each if one does). Its
  // LOD bias is the sampler's (render::SamplerState).
  const uint64_t texture_generation = s.textures.generation();
  for (const TranslatedShader* shader : {vertex, pixel}) {
    if (!shader) {
      continue;
    }
    for (const ShaderTexture& texture : shader->textures) {
      uint32_t index = texture.fetch_constant;
      const uint32_t* words = &regs.fetch[6 * index];
      State::ReaderScaleSlot& kept = s.reader_scales[index & 31];
      if (kept.valid && kept.generation == texture_generation &&
          !std::memcmp(kept.words, words, sizeof(kept.words))) {
        // The same words without signs or an exponent bias, in the same
        // generation: the same scale, nothing to log.
        system.texture_scale[index & 31] = kept.scale;
        continue;
      }
      system.texture_scale[index & 31] = s.textures.ReaderScale(words);
      uint8_t signs = TextureCache::SwizzledSigns(words);
      int32_t exponent = int32_t(words[3] << 13) >> 26;
      kept.valid = !signs && !exponent;
      if (kept.valid) {
        std::memcpy(kept.words, words, sizeof(kept.words));
        kept.generation = texture_generation;
        kept.scale = system.texture_scale[index & 31];
      }
      if (signs || exponent) [[unlikely]] {
        static std::unordered_set<uint64_t> logged;
        if (logged.insert(shader->hash ^ (uint64_t(words[1]) << 32) ^ signs).second) {
          ITC_LOG_ERROR("native renderer: {} shader {:016X} samples texture {:08X} (format {}) "
                        "with signs {:02X} or exponent bias {}, which the shaders don't apply",
                        shader == vertex ? "vertex" : "pixel", shader->hash,
                        words[1] & 0xFFFFF000u, words[1] & 63, signs, exponent);
        }
      }
    }
  }
  // Each bound target's exponent bias, from its surface's color info (+28,
  // bits 20-25).
  // (Read once: the pipeline's key takes the formats from them too.)
  uint32_t color_infos[4];
  for (uint32_t i = 0; i < 4; i++) {
    uint32_t surface = render::BoundTargets().color[i];
    uint32_t info = surface ? guest::LoadU32(surface + 28) : 0;
    color_infos[i] = info;
    int32_t bias = int32_t(info << 6) >> 26;
    uint32_t scale_bits = uint32_t(0x3F800000 + (bias << 23));
    std::memcpy(&system.color_exp_bias[i], &scale_bits, 4);
  }

  // Constants into this frame's ring: system, vertex float, pixel float,
  // bool/loop, fetch. A block the same as the last one written points at it.
  static_assert(sizeof(system) <= kFloatConstantsRange);
  uint32_t offsets[kConstantBlocks];
  if (!s.ReserveDrawConstants() ||
      !s.PlaceConstants(0, &system, sizeof(system), sizeof(system), offsets[0])) {
    s.stats.failed++;
    s.stats.failed_by[4]++;
    return;
  }
  for (uint32_t stage = 0; stage < 2; stage++) {
    const TranslatedShader* shader = stage == 0 ? vertex : pixel;
    const float(*source)[4] = render::ShaderConstants().floats[stage];
    // The registers the shader is given, from its lowest to its highest,
    // into the last copy, noting whether any differ.
    uint32_t* copy = reinterpret_cast<uint32_t*>(s.last_constants.bytes[1 + stage]);
    bool same = s.last_constants.valid[1 + stage];
    const uint32_t packed = shader ? shader->float_count : 0;
    if (packed) {
      const float* from = source[shader->float_first];
      if (shader->part_matrices) [[unlikely]] {
        // A car's group: c0-c127 as set, then part k's c0-c7 at c128 + 8k
        // (zero for a part the run didn't take).
        std::memcpy(copy, from, 16 * 128);
        for (uint32_t k = 0; k < State::kCarParts; k++) {
          float* to = reinterpret_cast<float*>(copy) + 4 * (128 + 8 * k);
          if (s.car_parts_taken >> k & 1) {
            std::memcpy(to, s.car_parts[k], sizeof(s.car_parts[k]));
          } else {
            std::memset(to, 0, sizeof(s.car_parts[k]));
          }
        }
        same = false;
      } else if (!same || !SameBytes(copy, from, 16 * packed)) {
        std::memcpy(copy, from, 16 * packed);
        same = false;
      }
    }
    const uint64_t reused_before = s.stats.constants_reused[1 + stage];
    if (!s.PlaceConstants(1 + stage, copy, 16 * packed, kFloatConstantsRange,
                          offsets[1 + stage], true, same)) {
      s.stats.failed++;
      s.stats.failed_by[4]++;
      return;
    }
    // A kept frame (the tick replay): the registers interpolation blended
    // in a block placed anew, as patches.
    // Registers not written yet this frame (what an earlier frame left) are
    // noted too under --tick_replay=check, for its counts (DrawKept skips
    // them).
    if (s.keeper && packed && s.stats.constants_reused[1 + stage] == reused_before &&
        s.keeper->keeping()) [[unlikely]] {
      // The registers with a source, or not written (a word of registers'
      // bits at a time: most have neither), from the lowest.
      const uint32_t first = shader->float_first;
      uint32_t count = 0;
      if (shader->part_matrices) [[unlikely]] {
        // c0-c127 by their sources, then the parts' c0-c7 by theirs.
        for (uint32_t reg = 0; reg < 128 && count < s.kept_patches.size(); reg++) {
          if (uint32_t source = render::ConstantSource(stage, reg)) {
            s.kept_patches[count++] = {16 * reg, source};
          } else if (s.keep_leftover_patches && !render::ConstantWritten(stage, reg)) {
            s.kept_patches[count++] = {16 * reg, kKeptLeftover};
          }
        }
        for (uint32_t k = 0; k < State::kCarParts; k++) {
          for (uint32_t r = 0; r < 8 && (s.car_parts_taken >> k & 1); r++) {
            if (const uint32_t source = s.car_part_sources[k][r];
                source && count < s.kept_patches.size()) {
              s.kept_patches[count++] = {16 * (128 + 8 * k + r), source};
            }
          }
        }
      } else if (first + packed <= 256) [[likely]] {
        render::ForEachConstantWord(first, packed, [&](uint32_t word, uint64_t mask) {
          const uint64_t leftover =
              s.keep_leftover_patches ? ~render::g_written_constants[stage][word] : 0;
          const uint64_t bits = (render::g_constant_source_any[stage][word] | leftover) & mask;
          for (uint64_t b = bits; b; b &= b - 1) {
            const uint32_t reg = 64 * word + uint32_t(std::countr_zero(b));
            const uint32_t source = render::ConstantSource(stage, reg);
            s.kept_patches[count++] = {16 * (reg - first), source ? source : kKeptLeftover};
          }
        });
      } else {
        for (uint32_t r = 0; r < packed && count < s.kept_patches.size(); r++) {
          const uint32_t reg = first + r;
          if (uint32_t source = render::ConstantSource(stage, reg)) {
            s.kept_patches[count++] = {16 * r, source};
          } else if (s.keep_leftover_patches && !render::ConstantWritten(stage, reg)) {
            s.kept_patches[count++] = {16 * r, kKeptLeftover};
          }
        }
      }
      if (count) {
        s.keeper->NotePatches(s.constant_block().object, offsets[1 + stage],
                              std::span<const KeptPatch>(s.kept_patches.data(), count));
      }
    }
  }
  // The draw's vertex streams and indices in the vertex arena: each stream
  // the vertex shader reads gets its range's arena offset in place of the
  // address (word 0, low 2 bits the type; word 1 bits 2-25 the size in
  // words). An inline draw's stream points into the arena already.
  // Only word 0 of the fetch constants the vertex shader reads changes (an
  // indexed draw's; kept apart, not in a copy of all of them made every
  // draw): a vertex fetch constant k's words are the stream's as bound for
  // an indexed draw's streams (k 80-95: 95 - stream), else regs.fetch's.
  const bool indexed_streams = !call.inline_vertices;
  auto fetch_words = [&](uint32_t k) -> const uint32_t* {
    return indexed_streams && k >= 80 ? bound.stream_fetch[95 - k] : &regs.fetch[2 * k];
  };
  uint32_t placed_word0[96];  // for the fetch constants in vertex_fetch_constants
  uint32_t index_offset = 0;
  if (!call.inline_vertices) {
    for (uint32_t m = 0; m < 3; m++) {
      for (uint32_t bits = vertex->vertex_fetch_constants[m]; bits; bits &= bits - 1) {
        const uint32_t k = 32 * m + uint32_t(std::countr_zero(bits));
        const uint32_t* words = fetch_words(k);
        uint32_t word0 = words[0];
        uint32_t word1 = words[1];
        uint32_t size = ((word1 >> 2) & 0xFFFFFFu) * 4;
        // A buffer the arena holds by its object, else placed by address, in
        // the host's byte order (the fetch constant's endian mode).
        uint32_t offset = UINT32_MAX;
        if (k >= 80) {
          if (uint32_t object = bound.stream_buffer[95 - k]) {
            offset = s.arena.HeldBuffer(object, word0 & 0x1FFFFFFCu, word1 & 3);
          }
        }
        if (offset == UINT32_MAX) {
          offset = s.arena.Place(word0 & 0x1FFFFFFCu, size, word1 & 3);
        }
        if (offset == UINT32_MAX) {
          s.stats.failed++;
          s.stats.failed_by[7]++;
          return;
        }
        placed_word0[k] = offset | (word0 & 3);
      }
    }
    // In the host's byte order, as the vertex input fetches by them: held by
    // its object, else placed by address.
    index_offset = s.arena.HeldBuffer(bound.index_buffer, index_address, index_endian);
    if (index_offset == UINT32_MAX) {
      index_offset =
          s.arena.Place(index_address, index_count * (index_32bit ? 4 : 2), index_endian);
    }
    if (index_offset == UINT32_MAX) {
      s.stats.failed++;
      s.stats.failed_by[7]++;
      return;
    }
  }
  // The vertex buffers: each fetch's stream in the arena, bound at its
  // element (the fetch's offset in the vertex); a rectangle list's three
  // times, a vertex apart.
  uint64_t vertex_offsets[kMaxVertexBindings];
  uint32_t vertex_bindings = 0;
  if (vertex->vertex_fetches.size() > kMaxVertexFetches) {
    s.stats.failed++;
    s.stats.failed_by[7]++;
    return;
  }
  for (const TranslatedShader::VertexFetch& f : vertex->vertex_fetches) {
    const uint32_t k = f.fetch_constant;
    const uint32_t word0 =
        indexed_streams && (vertex->vertex_fetch_constants[k >> 5] & (1u << (k & 31)))
            ? placed_word0[k]
            : fetch_words(k)[0];
    int64_t at = int64_t(word0 & 0x1FFFFFFCu) + 4 * int64_t(f.offset_words);
    if (at < 0) {
      s.stats.failed++;
      s.stats.failed_by[7]++;
      return;
    }
    for (uint32_t g = 0; g < (rectangle_list ? 3u : 1u); g++) {
      vertex_offsets[vertex_bindings++] = uint64_t(at) + 4 * f.stride_words * g;
    }
  }
  const uint64_t bool_loop_generation = render::BoolLoopGeneration();
  const bool bool_loop_same = s.bool_loop_placed_generation == bool_loop_generation;
  if (!s.PlaceConstants(3, &render::ShaderConstants().bool_loop,
                        kBoolLoopConstantsRange, kBoolLoopConstantsRange, offsets[3],
                        bool_loop_same, bool_loop_same)) {
    s.bool_loop_placed_generation = UINT64_MAX;
    s.stats.failed++;
    s.stats.failed_by[4]++;
    return;
  }
  s.bool_loop_placed_generation = bool_loop_generation;
  s.stats.constants_draws++;
  // The bytes written at each offset (a block reused with nothing to read
  // keeps the size it was written with), for backends that copy the blocks
  // again (D3D11).
  uint32_t constant_sizes[kConstantBlocks];
  std::copy(s.last_constants.sizes, s.last_constants.sizes + kConstantBlocks, constant_sizes);

  // Pipeline and textures.
  if (!s.GetShader(vertex) || (pixel && !s.GetShader(pixel))) {
    s.stats.failed++;
    s.stats.failed_by[5]++;
    return;
  }
  if (s.log_texture_bindings) {
    s.CountDrawBindings(vertex, pixel);
  }
  gpu::TextureSet* vertex_textures;
  gpu::TextureSet* pixel_textures;
  {
    debug::phases::Scope phase(debug::phases::kRenderTextureSets);
    vertex_textures = s.GetTextureSet(vertex, 0);
    pixel_textures = layer_draw ? s.LayerTextureSet(pixel) : s.GetTextureSet(pixel, 1);
  }
  if (!vertex_textures || !pixel_textures) {
    s.stats.failed++;
    s.stats.failed_by[6]++;
    return;
  }
  if (ITC_FLAG(log_texture_classes) && pixel) [[unlikely]] {
    TextureClasses& tc = g_texture_classes;
    auto& counts = tc.pairs[{vertex->port_hash, pixel->port_hash}];
    counts.first++;
    counts.second += main_view_draw ? 1 : 0;
    auto& images = tc.textures[pixel->port_hash];
    TextureClasses::Frame& f = tc.frame[{pixel->port_hash, main_view_draw}];
    f.draws++;
    std::vector<const void*> set;
    std::vector<uint64_t> classes;
    for (uint32_t mask = pixel->TextureFetchMask(); mask; mask &= mask - 1) {
      const uint32_t fc = uint32_t(std::countr_zero(mask));
      TextureCache::ImageInfo info;
      if (s.textures.GetImage(&s.regs.fetch[6 * fc], fc, info) && info.image) {
        images[info.image] = {uint32_t(info.format), info.width, info.height, info.levels};
        set.push_back(info.image);
        classes.push_back(uint64_t(info.format) << 48 | uint64_t(info.width) << 32 |
                          uint64_t(info.height) << 16 | info.levels);
      } else {
        tc.refused[pixel->port_hash]++;
        // A resolve destination or cube: its fetch's address stands in.
        set.push_back(reinterpret_cast<const void*>(uintptr_t(s.regs.fetch[6 * fc + 1])));
        classes.push_back(~uint64_t(fc));
      }
    }
    f.sets.insert(std::move(set));
    f.classes.insert(std::move(classes));
  }
  PipelineKey key;
  std::memset(&key, 0, sizeof(key));
  key.vertex = s.GetShader(vertex);
  key.pixel = s.GetShader(pixel);
  key.topology = uint32_t(primitive.topology);  // gpu::Topology's numbers
  key.primitive_restart = primitive.strip && states.primitive_restart;
  key.cull_mode = uint32_t(states.cull);
  key.front_clockwise = states.front_clockwise;
  if (depth) {
    key.z_enable = z_enable;
    key.z_write = z_write;
    key.z_func = z_func;
  }
  key.color_format = uint32_t(color ? color->format : gpu::Format::kUndefined);
  key.depth = depth != nullptr;
  key.samples = color ? color->samples : depth->samples;
  const render::BlendState& blend = states.blend[0];
  key.src_color = uint32_t(blend.src_color);
  key.dst_color = uint32_t(blend.dst_color);
  key.color_op = uint32_t(blend.color_op);
  key.src_alpha = uint32_t(blend.src_alpha);
  key.dst_alpha = uint32_t(blend.dst_alpha);
  key.alpha_op = uint32_t(blend.alpha_op);
  key.blend_enable =
      !(blend.src_color == gpu::BlendFactor::kOne && blend.dst_color == gpu::BlendFactor::kZero &&
        blend.color_op == gpu::BlendOp::kAdd && blend.src_alpha == gpu::BlendFactor::kOne &&
        blend.dst_alpha == gpu::BlendFactor::kZero && blend.alpha_op == gpu::BlendOp::kAdd);
  // Each bound target's color format, from its surface's color info.
  uint32_t target_formats[4];
  for (uint32_t i = 0; i < 4; i++) {
    target_formats[i] = color_infos[i] >> 16 & 0xF;
  }
  // As the plugin normalizes it: nothing without a pixel shader, for a
  // target the pixel shader doesn't write, or in depth-only EDRAM mode.
  // (With the raw mask, those draws wrote Vulkan's undefined fragment output:
  // the rainbow effect on buildings, from ~230 main view draws a frame
  // without a pixel shader.)
  key.write_mask =
      regs.NormalizedColorMask(pixel ? pixel->writes_color_targets : 0, states.color_write,
                               pixel_object != 0, target_formats) &
      0xF;
  if (!key.vertex || (pixel && !key.pixel)) {
    s.stats.failed++;
    return;
  }
  if (ITC_FLAG(log_texture_classes) && pixel && main_view_draw && !call.inline_vertices)
      [[unlikely]] {
    const render::Bindings& shape_bound = render::BoundResources();
    TextureClasses::ShapeFrame& f =
        g_texture_classes.shapes[{pixel->port_hash, shape_bound.stream_fetch[0][0] & ~3u}];
    f.draws++;
    const uint64_t base = base::Hash64(&key, sizeof(key)) ^ vertex->port_hash * 31;
    uint64_t images = 0, classes = 0;
    for (uint32_t mask = pixel->TextureFetchMask(); mask; mask &= mask - 1) {
      const uint32_t fc = uint32_t(std::countr_zero(mask));
      TextureCache::ImageInfo info;
      uint64_t image, cls;
      if (s.textures.GetImage(&s.regs.fetch[6 * fc], fc, info) && info.image) {
        image = uint64_t(reinterpret_cast<uintptr_t>(info.image));
        cls = uint64_t(info.format) << 48 | uint64_t(info.width) << 32 |
              uint64_t(info.height) << 16 | info.levels;
      } else {
        image = cls = s.regs.fetch[6 * fc + 1];
      }
      images = images * 1000003 + image;
      classes = classes * 1000003 + cls;
    }
    uint64_t constants = 0;
    const bool compare = f.draws > 1;
    auto& d = g_texture_classes.differs[pixel->port_hash];
    if (compare) {
      d.first++;
    }
    for (int stage = 0; stage < 2; stage++) {
      const TranslatedShader* shader = stage == 0 ? vertex : pixel;
      if (shader->float_count) {
        const float(*source)[4] = render::ShaderConstants().floats[stage];
        constants = constants * 31 +
                    base::Hash64(source[shader->float_first], 16 * shader->float_count);
        const float* now = source[0];
        if (!compare) {
          f.first[stage].assign(now, now + 1024);
        } else if (f.first[stage].size() == 1024) {
          for (uint32_t r = shader->float_first; r < shader->float_first + shader->float_count;
               r++) {
            if (std::memcmp(&f.first[stage][4 * r], now + 4 * r, 16)) {
              d.second[256 * stage + r]++;
            }
          }
        }
      }
    }
    f.groups[0].insert(base ^ images * 7 ^ constants * 13);
    f.groups[1].insert(base ^ images * 7);
    f.groups[2].insert(base ^ classes * 7 ^ constants * 13);
    f.groups[3].insert(base ^ classes * 7);
  }
  // The backend's pipeline for the key: one of the last few again, else the
  // backend's lookup (whose hits are the same pipelines: none is destroyed).
  gpu::Pipeline* pipeline_object = nullptr;
  const void* pipeline_layout = nullptr;
  {
    const uint32_t last = s.recent_pipeline_last;
    const uint32_t count = uint32_t(s.recent_pipelines.size());
    for (uint32_t n = 0; n < count; n++) {
      const uint32_t at = n == 0 ? last : (n <= last ? n - 1 : n);
      const State::RecentPipeline& r = s.recent_pipelines[at];
      if (r.pipeline && SamePipelineKey(r.key, key)) {
        pipeline_object = r.pipeline;
        pipeline_layout = r.layout;
        s.recent_pipeline_last = at;
        break;
      }
    }
    if (!pipeline_object) {
      bool pipeline_made = false;
      pipeline_object = s.backend->GetPipeline(key, &pipeline_made);
      s.stats.pipelines += pipeline_made && pipeline_object;
      if (pipeline_object) {
        pipeline_layout = s.backend->ResourceLayout(pipeline_object);
        const uint32_t at = s.recent_pipeline_next;
        s.recent_pipeline_next = (at + 1) % count;
        s.recent_pipeline_last = at;
        s.recent_pipelines[at] = {key, pipeline_object, pipeline_layout};
      }
    }
  }
  if (s.watch_draws && main_view_draw &&
      (!s.watch_pixel_shader || (pixel && pixel->hash == s.watch_pixel_shader))) {
    s.WatchDraw(vertex, pixel, index_address, primitive_count, key,
                reinterpret_cast<const uint32_t*>(s.constant_block().mapped + offsets[0]),
                reinterpret_cast<const uint32_t*>(s.constant_block().mapped + offsets[1]),
                reinterpret_cast<const uint32_t*>(s.constant_block().mapped + offsets[2]),
                reinterpret_cast<const uint32_t*>(&render::ShaderConstants().bool_loop),
                regs.fetch);
  }
  if (!pipeline_object) {
    s.stats.failed++;
    return;
  }

  if (ITC_FLAG(log_tick_repeats)) {
    TickRepeats::Hashes h{};
    {
      const uint64_t words[] = {color_object, depth_object, type, base_start, primitive_count,
                                call.inline_vertices, call.vertex_count, call.inline_stride,
                                vertex->hash, pixel ? pixel->hash : 0,
                                reinterpret_cast<uintptr_t>(pipeline_object), index_address,
                                bound.index_buffer, bound.declaration};
      h.part[TickRepeats::kDraw] = base::Hash64(words, sizeof(words));
    }
    h.part[TickRepeats::kStates] = base::Hash64(&render::States(), sizeof(render::States()));
    {
      std::vector<uint32_t> words;
      for (const TranslatedShader* shader : {vertex, pixel}) {
        for (size_t i = 0; shader && i < shader->textures.size(); i++) {
          const uint32_t* fetch = &regs.fetch[6 * shader->textures[i].fetch_constant];
          words.insert(words.end(), fetch, fetch + 6);
        }
      }
      for (uint32_t k = 0; k < 96; k++) {
        if (vertex->vertex_fetch_constants[k >> 5] & (1u << (k & 31))) {
          words.push_back(regs.fetch[2 * k]);
          words.push_back(regs.fetch[2 * k + 1]);
        }
      }
      words.insert(words.end(), &bound.stream_buffer[0], &bound.stream_buffer[16]);
      h.part[TickRepeats::kResources] = base::Hash64(words.data(), words.size() * 4);
    }
    for (uint32_t b = 0; b < kConstantBlocks; b++) {
      h.part[TickRepeats::kSystem + b] =
          base::Hash64(s.last_constants.bytes[b], s.last_constants.sizes[b]);
    }
    h.inline_vertices = call.inline_vertices;
    h.pixel_shader = pixel ? pixel->hash : 0;
    s.tick_repeats.OnDraw(Renderer_ReplayingLogicList(), h);
  }

  // Draw.
  s.BeginRendering(color, depth);
  if (color && color->surface.pitch == kMainViewPitch && color->surface.msaa == 1 &&
      color->format == gpu::Format::kR16G16B16A16Float) {
    s.main_view = color;
  }
  // Both scaled from the guest's pixels (the NDC scale and offset are
  // ratios, unchanged), by the targets' scale (color and depth share one:
  // the main view's surfaces are both scaled alike).
  float draw_scale = color ? color->scale : depth->scale;
  gpu::Viewport viewport{float(viewport_info.offset[0]) * draw_scale,
                      float(viewport_info.offset[1]) * draw_scale,
                      float(viewport_info.extent[0]) * draw_scale,
                      float(viewport_info.extent[1]) * draw_scale,
                      viewport_info.z_min,
                      viewport_info.z_max};
  uint32_t scissor_left = State::ScaledBy(scissor.offset[0], draw_scale);
  uint32_t scissor_top = State::ScaledBy(scissor.offset[1], draw_scale);
  uint32_t scissor_right_scaled = State::ScaledBy(scissor_right, draw_scale);
  uint32_t scissor_bottom_scaled = State::ScaledBy(scissor_bottom, draw_scale);
  gpu::Rect scissor_rect{
      int32_t(scissor_left), int32_t(scissor_top),
      std::min(scissor_right_scaled, extent.width) - std::min(scissor_left, extent.width),
       std::min(scissor_bottom_scaled, extent.height) - std::min(scissor_top, extent.height)};
  // Set for every pipeline (it's dynamic in all of them), used with depth.
  float slope = 0.0f, constant = 0.0f;
  if (depth) {
    // As the plugin sets it for its host render targets: the guest's depth
    // is float24 (24_8_FLOAT) or unorm24, the slope in 1/16 pixels.
    // Both faces take the same bias (D3D's DepthBias and SlopeScaleDepthBias),
    // on when either isn't 0; lines take none.
    if (primitive.polygonal &&
        (states.depth_bias_slope != 0.0f || states.depth_bias_constant != 0.0f) &&
        states.cull != gpu::CullMode::kFrontAndBack) {
      slope = states.depth_bias_slope;
      constant = states.depth_bias_constant;
    }
    // D3D10's factors: 2^24 - 1 for unorm24 (D24S8, format 0), 2^24 for float24.
    constant *= depth->surface.format == 0 ? float((1u << 24) - 1) : float(1u << 24);
    // Per pixel: scaled pixels are smaller, so the slope (as the plugin
    // scales it).
    slope *= xenos::kPolygonOffsetScaleSubpixelUnit * std::max(draw_scale, 1.0f);
    if (constant != 0.0f || slope != 0.0f) {
      s.stats.depth_biased++;
    }
    if (s.log_draw_lights && (constant != 0.0f || slope != 0.0f)) [[unlikely]] {
      s.LogLightDepthState(std::format(
          "biased draw: depth target pitch {} format {}; guest bias constant {:g} slope {:g} "
          "(host {:g}, {:g}); z test {} write {} func {}; cull {}; ps {:016X}; viewport "
          "{} z {:g} to {:g} (host {:g} to {:g}, ndc z scale {:g} offset {:g}), {}x{}",
          depth->surface.pitch, depth->surface.format, states.depth_bias_constant,
          states.depth_bias_slope, constant, slope, int(key.z_enable), int(states.z_write),
          int(key.z_func), int(states.cull), pixel ? pixel->hash : 0,
          states.viewport_enable ? "on" : "off", set_viewport.min_z, set_viewport.max_z,
          viewport_info.z_min, viewport_info.z_max, viewport_info.ndc_scale[2],
          viewport_info.ndc_offset[2], set_viewport.width, set_viewport.height));
    }
    if (key.z_enable && gpu::CompareOp(key.z_func) == gpu::CompareOp::kEqual) {
      s.stats.depth_equal++;
    }
  }
  // RB_BLEND_RED/GREEN/BLUE/ALPHA, for the constant blend factors.
  float blend_constants[4];
  std::memcpy(blend_constants, states.blend_constants, sizeof(blend_constants));

  // The state this draw needs. Indexed draws bind the mirror at offset 0
  // and start at their indices with firstIndex, so consecutive draws share
  // the binding (unless an address isn't a multiple of the index size).
  // (Not value-initialized: every field compared or kept is set below, and
  // zeroing the whole state, its 24 vertex offsets included, then storing
  // over it was ~0.5% of the render thread.)
  State::RecordedState now;
  now.valid = true;
  now.index_offset = 0;
  now.viewport = viewport;
  now.scissor = scissor_rect;
  if ((s.record_draws || s.log_draw_changes) && !s.recorded_draws.empty()) {
    State::RecordedDraw& r = s.recorded_draws.back();
    r.issued = true;
    r.viewport = viewport;
    r.scissor = scissor_rect;
  }
  now.bias[0] = constant;
  now.bias[1] = slope;
  std::memcpy(now.blend_constants, blend_constants, sizeof(blend_constants));
  now.pipeline = pipeline_object;
  now.layout = pipeline_layout;
  now.sets[0] = vertex_textures;
  now.sets[1] = pixel_textures;
  now.constants = s.constant_block().object;
  std::memcpy(now.offsets, offsets, sizeof(offsets));
  now.indexed = quad_list || !call.inline_vertices;
  now.index_buffer = s.arena.object();
  now.index_32bit = quad_list || index_32bit;
  uint32_t index_bytes = now.index_32bit ? 4 : 2;
  uint64_t index_start = quad_list ? kQuadIndices : index_offset;
  now.vertex_bindings = vertex_bindings;
  std::copy(vertex_offsets, vertex_offsets + vertex_bindings, now.vertex_offsets);
  uint32_t first_index = 0;
  if (s.skip_repeated_state && index_start % index_bytes == 0) {
    first_index = uint32_t(index_start / index_bytes);
  } else {
    now.index_offset = index_start;
  }

  // Which state calls repeat what the command buffer already holds (the
  // previous draw's, with nothing else recorded since); with
  // skip_repeated_state they aren't recorded again.
  // Compared with the draw's own values field by field, as the bits (not
  // through `now`: wide loads of fields just stored narrower can't be
  // forwarded from the stores, a stall on every draw that was ~1.4% of the
  // render thread). `&`, not `&&`, so the compiler doesn't merge the chains
  // into wide loads again.
  const State::RecordedState& last = s.recorded;
  auto bits = [](float f) { return std::bit_cast<uint32_t>(f); };
  bool repeated[9] = {};
  bool both_indexed = last.valid && now.indexed && last.indexed;
  if (last.valid) {
    repeated[0] = (bits(last.viewport.x) == bits(viewport.x)) &
                  (bits(last.viewport.y) == bits(viewport.y)) &
                  (bits(last.viewport.width) == bits(viewport.width)) &
                  (bits(last.viewport.height) == bits(viewport.height)) &
                  (bits(last.viewport.min_depth) == bits(viewport.min_depth)) &
                  (bits(last.viewport.max_depth) == bits(viewport.max_depth));
    repeated[1] = (last.scissor.x == scissor_rect.x) & (last.scissor.y == scissor_rect.y) &
                  (last.scissor.width == scissor_rect.width) &
                  (last.scissor.height == scissor_rect.height);
    repeated[2] = (bits(last.bias[0]) == bits(constant)) & (bits(last.bias[1]) == bits(slope));
    repeated[3] = (bits(last.blend_constants[0]) == bits(blend_constants[0])) &
                  (bits(last.blend_constants[1]) == bits(blend_constants[1])) &
                  (bits(last.blend_constants[2]) == bits(blend_constants[2])) &
                  (bits(last.blend_constants[3]) == bits(blend_constants[3]));
    repeated[4] = last.pipeline == pipeline_object;
    repeated[5] = (last.layout == pipeline_layout) & (last.sets[0] == vertex_textures) &
                  (last.sets[1] == pixel_textures) &
                  (last.constants == s.constant_block().object);
    repeated[6] = both_indexed && last.index_buffer == now.index_buffer &&
                  last.index_offset == now.index_offset && last.index_32bit == now.index_32bit;
    repeated[7] = both_indexed && last.index_buffer == now.index_buffer &&
                  last.index_32bit == now.index_32bit;
    repeated[8] = repeated[5] & (last.offsets[0] == offsets[0]) & (last.offsets[1] == offsets[1]) &
                  (last.offsets[2] == offsets[2]) & (last.offsets[3] == offsets[3]);
    s.stats.state_compared++;
    for (int i = 0; i < 9; i++) {
      s.stats.state_repeated[i] += repeated[i];
    }
    if (s.log_constant_changes && main_view_draw) {
      s.stats.main_draws++;
      s.stats.main_small += primitive_count <= 50;
      if (s.last_main_view && repeated[4] && repeated[5]) {
        s.stats.main_same_state++;
        s.stats.main_same_constants += repeated[8];
        // One longer draw if this one's indices follow the last's, with the
        // same vertices; else the same vertices at least (a merged index list).
        const bool plain = !rectangle_list && !quad_list && !call.inline_vertices;
        const bool same_vertices =
            last.vertex_bindings == vertex_bindings &&
            std::equal(vertex_offsets, vertex_offsets + vertex_bindings, last.vertex_offsets) &&
            s.last_base_vertex == base_vertex;
        if (repeated[8] && plain && s.last_plain && same_vertices) {
          s.stats.main_same_vertices++;
          s.stats.main_contiguous += s.last_index_end == index_start;
        }
        for (uint32_t i = 0; i < kConstantBlocks; i++) {
          s.stats.main_differs[i] += last.offsets[i] != now.offsets[i];
        }
      }
    }
    s.last_main_view = main_view_draw;
    s.last_plain = !rectangle_list && !quad_list && !call.inline_vertices;
    s.last_base_vertex = base_vertex;
    s.last_index_end = index_start + uint64_t(index_count) * index_bytes;
    if (s.log_constant_changes && repeated[5] && !repeated[8]) {
      s.stats.offsets_differ++;
      for (uint32_t i = 0; i < kConstantBlocks; i++) {
        if (last.offsets[i] != now.offsets[i]) {
          s.stats.offset_differs[i]++;
        }
      }
    }
  }
  bool skip = s.skip_repeated_state;
  gpu::Backend& backend = *s.backend;
  std::optional<debug::phases::Scope> backend_phase(std::in_place,
                                                    debug::phases::kRenderBackendState);
  if (!(skip && repeated[0])) {
    backend.SetViewport(viewport);
  }
  if (!(skip && repeated[1])) {
    backend.SetScissor(scissor_rect);
  }
  if (!(skip && repeated[2])) {
    backend.SetDepthBias(constant, slope);
  }
  if (!(skip && repeated[3])) {
    backend.SetBlendConstants(blend_constants);
  }
  if (!(skip && repeated[4])) {
    backend.BindPipeline(pipeline_object);
  }
  if (!(skip && repeated[8])) {
    // Without the ring written, the blocks from their last copies (each block
    // bound is the one last placed, so last_constants holds its bytes).
    const uint8_t* constant_sources[kConstantBlocks];
    for (uint32_t b = 0; b < kConstantBlocks; b++) {
      constant_sources[b] = s.last_constants.bytes[b];
    }
    if (s.keeper && s.keeper->keeping()) [[unlikely]] {
      s.keeper->NoteBlockBytes(constant_sources);
    }
    debug::phases::Scope resources_phase(debug::phases::kRenderBackendResources);
    backend.BindResources(pipeline_object, vertex_textures, pixel_textures,
                          s.constant_block().object, offsets, constant_sizes,
                          s.write_ring ? nullptr : constant_sources);
  }
  if (now.indexed && !(skip && repeated[6])) {
    backend.BindIndexBuffer(s.arena.object(), now.index_offset, now.index_32bit);
  }
  bool vertex_repeated = last.valid && last.vertex_bindings == vertex_bindings &&
                         std::equal(vertex_offsets, vertex_offsets + vertex_bindings,
                                    last.vertex_offsets);
  if (vertex_bindings && !(skip && vertex_repeated)) {
    backend.BindVertexBuffers(s.arena.object(), vertex_bindings, vertex_offsets);
  }
  // The base vertex is the vertex input's (VGT_INDX_OFFSET; 0 for inline
  // draws). A rectangle list is an instance a rectangle, four vertices each
  // (the vertex shader makes the fourth corner).
  backend_phase.reset();
  backend_phase.emplace(debug::phases::kRenderBackendDraw);
  if (rectangle_list) {
    backend.Draw(4, index_count / 3, 0, 0);
  } else if (quad_list) {
    backend.DrawIndexed(index_count / 4 * 6, 1, first_index, base_vertex, 0);
  } else if (call.inline_vertices) {
    backend.Draw(index_count, 1, uint32_t(base_vertex), 0);
  } else {
    backend.DrawIndexed(index_count, 1, first_index, base_vertex, 0);
  }
  backend_phase.reset();
  if (!now.indexed && last.valid) {
    // A draw without indices leaves the earlier binding in place.
    now.indexed = last.indexed;
    now.index_buffer = last.index_buffer;
    now.index_offset = last.index_offset;
    now.index_32bit = last.index_32bit;
  }
  s.recorded = now;
  s.stats.drawn++;
  if (call.inline_vertices) {
    s.stats.inline_draws++;
    s.stats.inline_by_type[type & 15]++;
  }
  // (The draw ID pass redraws indexed draws only.)
  if (s.record_draws && main_view_draw && !call.inline_vertices) {
    IdDraw& id = s.id_draws.emplace_back();
    id.number = uint32_t(s.recorded_draws.size() - 1);
    id.vertex_textures = vertex_textures;
    id.constants = s.constant_block().object;
    std::copy(offsets, offsets + kConstantBlocks, id.offsets);
    id.viewport = viewport;
    id.scissor = scissor_rect;
    id.index_offset = index_offset;
    id.index_32bit = index_32bit;
    id.index_count = index_count;
    id.base_vertex = base_vertex;
    id.vertex_bindings = vertex_bindings;
    std::copy(vertex_offsets, vertex_offsets + vertex_bindings, id.vertex_offsets);
    id.key = key;
    id.bias_constant = constant;
    id.bias_slope = slope;
  }
}

void Passes::State::DrawIds() {
  if (!id_image) {
    gpu::ImageDesc desc;
    desc.width = main_view_extent.width;
    desc.height = main_view_extent.height;
    desc.format = gpu::Format::kR32Uint;
    desc.usage = gpu::kImageColorTarget | gpu::kImageCopySource;
    id_image = NewImage(desc);
    desc.format = gpu::Format::kD32FloatS8Uint;
    desc.usage = gpu::kImageDepthTarget | gpu::kImageCopySource;  // the dump's depth
    id_depth = NewImage(desc);
    if (!id_image || !id_depth) {
      return;
    }
  }
  EndRendering();
  // Drawn from nothing every time.
  backend->Use(id_image, gpu::Usage::kUndefined);
  backend->Use(id_depth, gpu::Usage::kUndefined);
  backend->Use(id_image, gpu::Usage::kColorTarget);
  backend->Use(id_depth, gpu::Usage::kDepthTarget);
  // Depth cleared to far: 0 for the game's reversed depth (greater tests).
  bool reversed = false;
  for (const IdDraw& draw : id_draws) {
    const gpu::CompareOp z_func = gpu::CompareOp(draw.key.z_func);
    reversed |= draw.key.z_enable && (z_func == gpu::CompareOp::kGreater ||
                                      z_func == gpu::CompareOp::kGreaterOrEqual);
  }
  gpu::PassTarget color, depth;
  color.image = id_image;
  color.load = gpu::LoadOp::kClear;
  color.clear_color[0] = UINT32_MAX;
  depth.image = id_depth;
  depth.load = gpu::LoadOp::kClear;
  depth.store = gpu::StoreOp::kStore;  // the dump's depth (RecordDump)
  depth.clear_depth = reversed ? 0.0f : 1.0f;
  backend->BeginPass(color, depth, {0, 0, main_view_extent.width, main_view_extent.height});
  for (const IdDraw& draw : id_draws) {
    gpu::Pipeline* pipeline = backend->GetIdPipeline(draw.key);
    if (!pipeline) {
      continue;
    }
    gpu::Rect scissor = draw.scissor;
    scissor.width = std::min<uint32_t>(
        scissor.width, uint32_t(std::max(0, int32_t(main_view_extent.width) - scissor.x)));
    scissor.height = std::min<uint32_t>(
        scissor.height, uint32_t(std::max(0, int32_t(main_view_extent.height) - scissor.y)));
    backend->SetViewport(draw.viewport);
    backend->SetScissor(scissor);
    backend->SetDepthBias(draw.bias_constant, draw.bias_slope);
    backend->BindPipeline(pipeline);
    backend->BindResources(pipeline, draw.vertex_textures, nullptr, draw.constants, draw.offsets,
                            nullptr, nullptr);
    backend->SetDrawId(draw.number);
    backend->BindIndexBuffer(arena.object(), draw.index_offset, draw.index_32bit);
    if (draw.vertex_bindings) {
      backend->BindVertexBuffers(arena.object(), draw.vertex_bindings, draw.vertex_offsets);
    }
    backend->DrawIndexed(draw.index_count, 1, 0, draw.base_vertex, 0);
  }
  backend->EndPass();
  recorded.valid = false;
  backend->Use(id_image, gpu::Usage::kCopySource);
  backend->Use(id_depth, gpu::Usage::kCopySource);
  id_drawn = true;
}

void Passes::DrawIndexed(uint32_t type, uint32_t base_start,
                         uint32_t primitive_count) {
  debug::phases::Scope phase(debug::phases::kRenderDraw);
  State& s = *state_;
  uint32_t device = guest::LoadU32(kDevicePointer);
  s.ReadState(device);
  DrawCall call;
  call.type = type;
  call.base_start = base_start;
  call.primitive_count = primitive_count;
  s.Draw(device, call);
}

void Passes::InlineDraw(uint32_t type, uint32_t count,
                        uint32_t stride, uint32_t data) {
  debug::phases::Scope phase(debug::phases::kRenderDraw);
  State& s = *state_;
  uint32_t size = count * stride;
  // Inline vertices are host order wherever they are (the command list's
  // payloads: the font's, the sprites', the UI movies', command_list.h; a
  // post effect's own vertex buffer, PostEffect::AddQuad): copied as they
  // are.
  const uint32_t endian = uint32_t(xenos::Endian::kNone);
  uint32_t offset = count && stride
                        ? s.arena.PlaceInline(guest::Pointer(data), size, endian)
                        : UINT32_MAX;
  if (offset == UINT32_MAX) {
    s.stats.failed++;
    s.stats.failed_by[7]++;
    return;
  }
  DrawCall call;
  call.type = type;
  call.inline_vertices = true;
  call.vertex_count = count;
  call.vertex_address = offset;
  call.inline_stride = stride;
  s.stats.mirrored_bytes += size;
  uint32_t device = guest::LoadU32(kDevicePointer);
  s.ReadState(device);
  // What BeginVertices wrote to the GPU instead of the shadow.
  uint32_t* fetch = s.regs.fetch;
  s.fetch_patched = true;
  fetch[2 * (kInlineFetchConstant - 2)] = 1;
  fetch[2 * (kInlineFetchConstant - 2) + 1] = 0;
  fetch[2 * (kInlineFetchConstant - 1)] = 1;
  fetch[2 * (kInlineFetchConstant - 1) + 1] = 0;
  fetch[2 * kInlineFetchConstant] = call.vertex_address | 3;
  fetch[2 * kInlineFetchConstant + 1] =
      0x10000000u | ((size / 4) << 2) | uint32_t(xenos::Endian::k8in32);
  s.Draw(device, call);
}

void Passes::Clear(uint32_t flags, uint32_t color, float z,
                   uint32_t stencil, bool rects) {
  debug::phases::Scope phase(debug::phases::kRenderClearsResolves);
  State& s = *state_;
  // Flags: bits 0-3 render targets 0-3, 0x10 Z, 0x20 stencil; color a
  // D3DCOLOR. Rects aren't kept: the whole target is cleared.
  s.stats.clears++;
  if (rects) {
    s.stats.clear_rects++;
  }
  if (flags & 0xF) {
    ClearValue value;
    value.color[0] = float((color >> 16) & 0xFF) / 255.0f;
    value.color[1] = float((color >> 8) & 0xFF) / 255.0f;
    value.color[2] = float(color & 0xFF) / 255.0f;
    value.color[3] = float(color >> 24) / 255.0f;
    if (flags & 0xE) {
      s.stats.extra_targets++;
    }
    if (uint32_t object = render::BoundTargets().color[0]; object && (flags & 1)) {
      if (Target* target = s.GetTarget(object, false)) {
        s.ClearTarget(*target, value);
      }
    }
  }
  if (flags & 0x30) {
    uint32_t object = render::BoundTargets().depth;
    Target* target = object ? s.GetTarget(object, true) : nullptr;
    if (target) {
      ClearValue value;
      value.depth = z;
      value.stencil = stencil & 0xFF;
      s.ClearTarget(*target, value,
                    ((flags & 0x10) ? kAspectDepth : 0) | ((flags & 0x20) ? kAspectStencil : 0));
    }
  }
}

void Passes::Resolve(uint32_t flags, const int32_t* rect,
                     uint32_t destination, const int32_t* point, bool level_or_slice,
                     const float* clear_color, float clear_z, uint32_t clear_stencil) {
  debug::phases::Scope phase(debug::phases::kRenderClearsResolves);
  State& s = *state_;
  s.Resolve(guest::LoadU32(kDevicePointer), flags, rect, destination, point,
            level_or_slice, clear_color, clear_z, clear_stencil, true);
}

void Passes::State::Resolve(uint32_t device,
                            uint32_t flags, const int32_t* rect, uint32_t destination,
                            const int32_t* point, bool level_or_slice, const float* clear_color,
                            float clear_z, uint32_t clear_stencil, bool apply_clears) {
  // Flags as the XDK's D3DRESOLVE ones, likely: bits 0-1 render target, 0x4
  // depth instead, 0x100 then clear the render target, 0x200 clear depth
  // and stencil, bits 26-31 exponent bias.
  constexpr uint32_t kKnownFlags = 0xFC000000u | 0x300 | 0x7;
  if (flags & ~kKnownFlags) {
    stats.resolve_unknown_flags++;
    stats.resolve_flags_sample = flags;
  }
  bool from_depth = flags & 4;
  uint32_t color_object = render::BoundTargets().color[flags & 3];
  uint32_t depth_object = render::BoundTargets().depth;
  uint32_t source_object = from_depth ? depth_object : color_object;
  Target* source = source_object ? GetTarget(source_object, from_depth) : nullptr;
  if (source && destination && !level_or_slice &&
      ResolveInto(*source, destination, rect, point, flags)) {
    stats.resolves++;
  } else {
    stats.resolves_skipped++;
  }
  if (!apply_clears) {
    return;
  }
  if ((flags & 0x100) && color_object) {
    if (Target* target = GetTarget(color_object, false)) {
      ClearValue value;
      for (uint32_t c = 0; clear_color && c < 4; c++) {
        value.color[c] = clear_color[c];
      }
      ClearTarget(*target, value);
    }
  }
  if ((flags & 0x200) && depth_object) {
    if (Target* target = GetTarget(depth_object, true)) {
      ClearValue value;
      value.depth = clear_z;
      value.stencil = clear_stencil & 0xFF;
      ClearTarget(*target, value);
    }
  }
}

void Passes::BeginTiling(uint32_t width, uint32_t height,
                         float clear) {
  debug::phases::Scope phase(debug::phases::kRenderClearsResolves);
  State& s = *state_;
  if (s.logged_tilings.insert(uint64_t(width) << 32 | height).second) {
    ITC_LOG_INFO("native renderer: begin tiling: {}x{}; clear color and Z {}", width, height,
                 clear);
  }
  s.EndRendering();
  s.tiling = true;
  s.tiling_extent = {std::min(width, 8192u), std::min(height, 8192u)};
  s.stats.tilings++;
  // Each tile starts cleared to these.
  if (uint32_t object = render::BoundTargets().color[0]) {
    if (Target* target = s.GetTarget(object, false)) {
      ClearValue value;
      std::fill(std::begin(value.color), std::end(value.color), clear);
      s.ClearTarget(*target, value);
    }
  }
  if (uint32_t object = render::BoundTargets().depth) {
    if (Target* target = s.GetTarget(object, true)) {
      ClearValue value;
      value.depth = clear;
      s.ClearTarget(*target, value);
    }
  }
}

void Passes::EndTiling(uint32_t flags, uint32_t destination,
                       float clear) {
  debug::phases::Scope phase(debug::phases::kRenderClearsResolves);
  State& s = *state_;
  // The tiled target drawn whole: one resolve of all of it (the library's
  // EndTiling resolves each tile to its place, the same rectangle in all),
  // then the clears its flags ask for (the library's last tile's: it
  // clears the target after each tile for the next).
  const int32_t rect[4] = {0, 0, int32_t(s.tiling_extent.width),
                           int32_t(s.tiling_extent.height)};
  const int32_t point[2] = {0, 0};
  const float color[4] = {clear, clear, clear, clear};
  if (s.logged_tiled_resolves.insert(uint64_t(destination) << 32 | flags).second) {
    ITC_LOG_INFO("native renderer: end tiling: flags {:08X}, {}x{} to {:08X}", flags,
                 rect[2], rect[3], destination);
  }
  s.Resolve(guest::LoadU32(kDevicePointer), flags, rect, destination, point, false,
            color, clear, 0, true);
  s.stats.tiled_resolves++;
  s.tiling = false;
}

void Passes::FrontBufferResolve(uint32_t device,
                                uint32_t front_buffer) {
  debug::phases::Scope phase(debug::phases::kRenderClearsResolves);
  State& s = *state_;
  uint32_t object = render::BoundTargets().color[0];
  Target* target = object ? s.GetTarget(object, false) : nullptr;
  // The front buffer's size, from its fetch constant's word 2 (2D: width - 1
  // in bits 0-12, height - 1 in bits 13-25).
  uint32_t size = front_buffer ? guest::LoadU32(front_buffer + 28 + 8) : 0;
  s.front_extent = {(size & 0x1FFF) + 1, ((size >> 13) & 0x1FFF) + 1};
  s.front = target;
  if (!s.logged_front) {
    s.logged_front = true;
    Surface surface = object ? ReadSurface(object) : Surface{};
    uint32_t format = front_buffer ? guest::LoadU32(front_buffer + 28 + 4) & 0x3F : 0;
    ITC_LOG_INFO("native renderer: front buffer resolve: device {:08X} (ours {:08X}), render "
                 "target 0 {:08X} (pitch {}, MSAA {}, format {}, EDRAM base {}), into {:08X}: "
                 "{}x{} format {}",
                 device, guest::LoadU32(kDevicePointer), object, surface.pitch, surface.msaa,
                 surface.format, surface.edram_base, front_buffer, s.front_extent.width,
                 s.front_extent.height, format);
  }
}

void Passes::State::LogGlow() {
  bool logic = Renderer_ReplayingLogicList();
  GlowCounts& counts = glow_counts[logic];
  counts.frames++;
  counts.cross_fades += glow_frame.cross_fades;
  counts.history_resolves += glow_frame.history_resolves;
  counts.reads_history += glow_frame.cross_fades && glow_frame.history_resolves &&
                          glow_frame.cross_fade_texture == glow_frame.history_address;
  if (glow_frame.cross_fades) {
    glow_constants[logic] = glow_frame.constants;
  }
  if (glow_addresses[logic].empty()) {
    for (uint32_t address : glow_frame.addresses) {
      glow_addresses[logic] += std::format("{:08X} ", address);
    }
  }
  // A frame: L (logic) or r, then x if it cross-faded, h if it wrote the
  // history back.
  if (glow_pattern.size() < 120) {
    glow_pattern += logic ? 'L' : 'r';
    if (glow_frame.cross_fades) {
      glow_pattern += 'x';
    }
    if (glow_frame.history_resolves) {
      glow_pattern += 'h';
    }
    glow_pattern += ' ';
  }
  auto now = std::chrono::steady_clock::now();
  if (now - glow_last_log >= std::chrono::seconds(1)) {
    glow_last_log = now;
    ITC_LOG_INFO("native renderer: glow: logic frames {} (cross-fades {}, history resolves {}, "
                 "reading the history {}), render-only frames {} ({}, {}, {}); last read "
                 "{:08X}, last history {:08X}; 256x144 resolves of a logic frame: {}, of a "
                 "render-only frame: {}; frames: {}",
                 glow_counts[1].frames, glow_counts[1].cross_fades,
                 glow_counts[1].history_resolves, glow_counts[1].reads_history,
                 glow_counts[0].frames, glow_counts[0].cross_fades,
                 glow_counts[0].history_resolves, glow_counts[0].reads_history,
                 glow_frame.cross_fade_texture, glow_frame.history_address, glow_addresses[1],
                 glow_addresses[0], glow_pattern);
    ITC_LOG_INFO("native renderer: glow cross-fade constants: logic frame: {}render-only "
                 "frame: {}",
                 glow_constants[1], glow_constants[0]);
    glow_counts = {};
    glow_addresses = {};
    glow_pattern.clear();
  }
  glow_frame.cross_fades = glow_frame.history_resolves = 0;
  glow_frame.history_address = 0;
  glow_frame.addresses.clear();
}

void Passes::set_log_glow(bool log) {
  state_->log_glow = log;
}

void Passes::set_skip_pixel_shader(uint64_t hash) {
  state_->skip_pixel_shader = hash;
}

void Passes::set_skip_motion_blur(bool skip) {
  state_->skip_motion_blur = skip;
}

void Passes::set_record_draws(bool record) {
  state_->record_draws = record;
  state_->UpdateWriteRing();
}

void Passes::set_log_draw_changes(bool log) {
  state_->log_draw_changes = log;
}

void Passes::LogDrawChanges() {
  State& s = *state_;
  if (!s.log_draw_changes) {
    return;
  }
  const uint64_t frame = ++s.draw_change_frame;
  std::vector<std::string> lines;
  lines.reserve(s.recorded_draws.size());
  for (const State::RecordedDraw& r : s.recorded_draws) {
    std::string line = std::format(
        "{} {} target pitch {} format {} color {} depth {}; vs {:016X} ps {:016X}; primitive {} "
        "x{}{}; viewport {:g},{:g} {:g}x{:g} z {:g}-{:g}; scissor {},{} {}x{}",
        r.issued ? "drawn" : "NOT DRAWN", r.main_view ? "main view" : "other", r.surface.pitch,
        r.surface.format, r.has_color, r.has_depth, r.vertex, r.pixel, r.type, r.count,
        r.inline_vertices ? " inline" : "", r.viewport.x, r.viewport.y, r.viewport.width,
        r.viewport.height, r.viewport.min_depth, r.viewport.max_depth, r.scissor.x, r.scissor.y,
        r.scissor.width, r.scissor.height);
    const auto& rs = r.render_state;
    line += std::format("; depth {:08X} blend {:08X} alpha test {:08X} mode {:08X} mask {:08X}",
                        rs[0], rs[1], rs[2], rs[3], rs[4]);
    for (const State::RecordedDraw::Texture& t : r.textures) {
      const uint32_t* f = t.fetch;
      line += std::format("; {} tex {}: {:08X} format {} {}x{}", t.pixel ? "ps" : "vs",
                          t.texture.fetch_constant, f[1] & 0xFFFFF000u, f[1] & 0x3F,
                          (f[2] & 0x1FFF) + 1, ((f[2] >> 13) & 0x1FFF) + 1);
      const auto name = [](bool linear) { return linear ? "linear" : "point"; };
      line += std::format(" mag {} min {} mip {}", name(t.mag == gpu::Filter::kLinear),
                          name(t.min == gpu::Filter::kLinear),
                          name(t.mip == gpu::MipMode::kLinear));
    }
    if (!r.inline_vertices) {
      for (const auto& v : r.vertex_fetches) {
        line += std::format("; vfetch {} at {:08X}", v[0], v[1] & 0x1FFFFFFCu);
      }
    }
    lines.push_back(std::move(line));
  }
  if (!s.record_draws) {
    s.recorded_draws.clear();
  }
  const auto now = std::chrono::steady_clock::now();
  if (now - s.draw_change_second >= std::chrono::seconds(1)) {
    s.draw_change_second = now;
    s.draw_change_lines = 0;
  }
  const std::vector<std::string>& last = s.last_draw_lines;
  if (!last.empty() && lines != last) {
    size_t prefix = 0;
    while (prefix < lines.size() && prefix < last.size() && lines[prefix] == last[prefix]) {
      prefix++;
    }
    size_t suffix = 0;
    while (suffix < lines.size() - prefix && suffix < last.size() - prefix &&
           lines[lines.size() - 1 - suffix] == last[last.size() - 1 - suffix]) {
      suffix++;
    }
    const size_t old_count = last.size() - prefix - suffix;
    const size_t new_count = lines.size() - prefix - suffix;
    if (s.draw_change_lines < 80) {
      s.draw_change_lines++;
      ITC_LOG_INFO(
          "draw changes: frame {}: {} draws -> {}; draws {} to {} of the last frame became {} "
          "to {}",
          frame, last.size(), lines.size(), prefix, prefix + old_count, prefix,
          prefix + new_count);
      // The changed stretch, both sides, when short (a frame with many
      // changes, such as a moving 3D view, is left at the summary).
      if (old_count + new_count <= 24) {
        for (size_t k = 0; k < old_count; k++) {
          ITC_LOG_INFO("draw changes: frame {}: was draw {}: {}", frame, prefix + k,
                       last[prefix + k]);
        }
        for (size_t k = 0; k < new_count; k++) {
          ITC_LOG_INFO("draw changes: frame {}: now draw {}: {}", frame, prefix + k,
                       lines[prefix + k]);
        }
        s.draw_change_lines += int(old_count + new_count);
      }
    }
  }
  s.last_draw_lines = std::move(lines);
}

std::vector<uint64_t> Passes::main_view_pixel_shaders() const {
  return state_->last_pixel_shaders;
}

void Passes::set_skip_repeated_state(bool skip) {
  state_->skip_repeated_state = skip;
}

void Passes::set_reuse_constants(bool reuse) {
  state_->reuse_constants = reuse;
}

void Passes::set_log_constant_changes(bool log) {
  state_->log_constant_changes = log;
}

void Passes::set_log_draw_lights(bool log) {
  state_->log_draw_lights = log;
}

void Passes::set_check_held_texture_sets(bool check) {
  state_->check_held_texture_sets = check;
}

void Passes::set_reuse_texture_sets(bool reuse) {
  state_->reuse_texture_sets = reuse;
}

void Passes::set_keep_leftover_patches(bool keep) {
  state_->keep_leftover_patches = keep;
}

void Passes::set_log_texture_bindings(bool log) {
  state_->log_texture_bindings = log;
}

std::string Passes::TakeTextureBindings() {
  State& s = *state_;
  State::TextureBindingCounts& c = s.binding_counts;
  TextureCache::GenerationEvents e = s.textures.TakeGenerationEvents();
  double frames = double(std::max<uint64_t>(c.frames, 1));
  auto share = [](uint64_t n, uint64_t of) { return 100.0 * double(n) / double(std::max<uint64_t>(of, 1)); };
  uint64_t generations = s.textures.generation() - c.generation;
  std::string text = std::format(
      "texture bindings: {:.1f} draws a frame ({:.1f} with textures or samplers), repeating the "
      "last draw's shaders and the fetch constants they read {:.1f}% ({:.1f}% ignoring "
      "generations; vertex stage {:.1f}%, pixel {:.1f}%); {:.1f} views a frame, the same as the "
      "fetch constant's last {:.1f}% ({:.1f}% ignoring generations), seen this generation "
      "{:.1f}%; {:.1f} samplers a frame, the same as the fetch constant's last {:.1f}%, seen "
      "before {:.1f}%; {:.1f} sets a frame, found this frame {:.1f}%; in {} frames, {} "
      "generations (frames with textures marked written {}, resolves changing an address's "
      "image {}), {} textures made",
      c.draws / frames, c.draws_textured / frames, share(c.draws_same, c.draws),
      share(c.draws_same_words, c.draws), share(c.vertex_same, c.draws),
      share(c.pixel_same, c.draws), c.views / frames, share(c.view_same_slot, c.views),
      share(c.view_same_slot_words, c.views), share(c.view_seen, c.views), c.samplers / frames,
      share(c.sampler_same_slot, c.samplers), share(c.sampler_seen, c.samplers), c.sets / frames,
      share(c.sets_found, c.sets), c.frames, generations, e.marked_frames,
      e.resolve_changes, e.created);
  c = {};
  c.generation = s.textures.generation();
  return text;
}

void Passes::set_cache_shader_lookups(bool cache) {
  state_->cache_shader_lookups = cache;
}

namespace {

// The float constant registers a shader reads, in packed order.
// The registers a shader is given, in its block's order.
std::vector<uint32_t> FloatRegisters(const TranslatedShader* shader) {
  std::vector<uint32_t> registers;
  for (uint32_t i = 0; shader && i < shader->float_count; i++) {
    registers.push_back(shader->float_first + i);
  }
  return registers;
}

// "name: word 3 a -> b, ..." for the words that differ (at most 4 shown).
std::string DescribeChange(const char* name, const std::vector<uint32_t>& before,
                           const std::vector<uint32_t>& after,
                           const std::vector<uint32_t>* float_registers) {
  std::string text;
  uint32_t shown = 0, changed = 0;
  for (size_t i = 0; i < before.size() && i < after.size(); i++) {
    if (before[i] == after[i]) {
      continue;
    }
    if (float_registers) {
      // The camera moves in its last digits even standing still: ignore
      // changes under 0.1%.
      float a, b;
      std::memcpy(&a, &before[i], 4);
      std::memcpy(&b, &after[i], 4);
      if (std::abs(a - b) <= 1e-3f * std::max(1.0f, std::abs(a))) {
        continue;
      }
    }
    changed++;
    if (shown++ < 4) {
      float a, b;
      std::memcpy(&a, &before[i], 4);
      std::memcpy(&b, &after[i], 4);
      if (float_registers) {
        text += std::format(" c{}.{} {:.4g}->{:.4g}", (*float_registers)[i / 4], "xyzw"[i % 4], a,
                            b);
      } else {
        text += std::format(" word {} {:08X}->{:08X}", i, before[i], after[i]);
      }
    }
  }
  return changed ? std::format("; {} ({} words):{}", name, changed, text) : std::string();
}

}  // namespace

void Passes::State::WatchDraw(const TranslatedShader* vertex, const TranslatedShader* pixel,
                              uint32_t index_address, uint32_t primitive_count,
                              const PipelineKey& key, const uint32_t* system,
                              const uint32_t* vertex_floats, const uint32_t* pixel_floats,
                              const uint32_t* bool_loop, const uint32_t* fetch) {
  uint64_t ps = pixel ? pixel->hash : 0;
  uint32_t occurrence =
      watched_this_frame[{vertex->hash, ps, index_address, primitive_count}]++;
  WatchedDraw now;
  now.frame = frames;
  now.system.assign(system, system + sizeof(DrawConstants) / 4);
  std::vector<uint32_t> vertex_registers = FloatRegisters(vertex);
  std::vector<uint32_t> pixel_registers = FloatRegisters(pixel);
  now.vertex_floats.assign(vertex_floats, vertex_floats + 4 * vertex_registers.size());
  now.pixel_floats.assign(pixel_floats, pixel_floats + 4 * pixel_registers.size());
  now.bool_loop.assign(bool_loop, bool_loop + kBoolLoopConstantsRange / 4);
  // Only the fetch constants the shaders read (the space is shared: texture
  // slot n is vertex buffers 3n-3n+2); unused ones are zeroed.
  now.fetch.assign(kFetchConstantsBytes / 4, 0);
  for (const TranslatedShader* shader : {vertex, pixel}) {
    for (size_t i = 0; shader && i < shader->textures.size(); i++) {
      uint32_t slot = shader->textures[i].fetch_constant;
      std::copy(fetch + 6 * slot, fetch + 6 * slot + 6, now.fetch.begin() + 6 * slot);
    }
  }
  for (uint32_t k = 0; k < 96; k++) {
    if (vertex->vertex_fetch_constants[k >> 5] & (1u << (k & 31))) {
      std::copy(fetch + 2 * k, fetch + 2 * k + 2, now.fetch.begin() + 2 * k);
    }
  }
  now.key.assign(reinterpret_cast<const char*>(&key), sizeof(key));
  watched_draws++;
  WatchedDraw& last = watched[{vertex->hash, ps, index_address, primitive_count, occurrence}];
  if (last.frame + 1 == frames) {
    std::string change =
        DescribeChange("system", last.system, now.system, nullptr) +
        DescribeChange("vertex floats", last.vertex_floats, now.vertex_floats,
                       &vertex_registers) +
        DescribeChange("pixel floats", last.pixel_floats, now.pixel_floats, &pixel_registers) +
        DescribeChange("bool/loop", last.bool_loop, now.bool_loop, nullptr) +
        DescribeChange("fetch (used)", last.fetch, now.fetch, nullptr) +
        (last.key != now.key ? std::string("; pipeline") : std::string());
    if (!change.empty()) {
      watched_changes++;
      if (watch_lines.size() < (watch_pixel_shader ? 200u : 40u)) {
        watch_lines.push_back(std::format("vs {:016X} ps {:016X} indices {:08X} x{} #{}{}",
                                          vertex->hash, ps, index_address, primitive_count,
                                          occurrence, change));
      }
    }
  }
  last = std::move(now);
}

void Passes::set_verify_textures(bool every_frame) {
  state_->textures.set_verify_every_frame(every_frame);
}

void Passes::set_base_level_only(bool base_only) {
  state_->textures.set_base_level_only(base_only);
}

std::string Passes::TakeInterfaces() {
  State& s = *state_;
  std::string text;
  for (const auto& [hash, interpolators] : s.param_gen_by_shader) {
    text += std::format(" ps {:016X} param gen in {:04X};", hash, interpolators);
  }
  for (const auto& [hash, masks] : s.interpolators_by_shader) {
    text += std::format(" ps {:016X} interpolators {:08X};", hash, masks);
  }
  s.param_gen_by_shader.clear();
  s.interpolators_by_shader.clear();
  return text;
}


void Passes::set_hand_over_resolves(bool hand_over) {
  state_->hand_over_resolves = hand_over;
}

void Passes::set_hide_cubes(bool hide) {
  state_->hide_cubes = hide;
}

void Passes::set_watch_draws(bool watch, uint64_t pixel_shader) {
  state_->watch_draws = watch;
  state_->watch_pixel_shader = pixel_shader;
  state_->UpdateWriteRing();
}

std::vector<std::string> Passes::TakeWatchLines(uint64_t& changes, uint64_t& draws) {
  State& s = *state_;
  changes = s.watched_changes;
  draws = s.watched_draws;
  s.watched_changes = s.watched_draws = 0;
  return std::exchange(s.watch_lines, {});
}

void Passes::set_debug_hide(TextureCache::Hide hide, uint32_t value) {
  state_->textures.set_debug_hide(hide, value);
}

std::vector<uint32_t> Passes::resolve_addresses() const {
  std::vector<uint32_t> addresses;
  for (const State::Resolved& r : state_->frame_resolves) {
    if (std::find(addresses.begin(), addresses.end(), r.address) == addresses.end()) {
      addresses.push_back(r.address);
    }
  }
  return addresses;
}

gpu::Extent2D Passes::EndFrame(int32_t show_resolve, bool dump,
                            const std::string& dump_prefix, bool dump_resolves) {
  State& s = *state_;
  s.EndRendering();
  if (Buffers_LogPhysicalWrites()) {
    Buffers_OnFrameEnd();
  }
  s.last_frame_resolves = s.frame_resolves.size();
  if (s.log_glow) {
    s.LogGlow();
  }
  if (s.check_late_writes && s.drew_any) {
    for (const State::CopiedRange& r : s.copied_ranges) {
      s.late_checked++;
      if (base::Hash64(PhysicalHostAddress(r.address), r.size) != r.hash) {
        s.late_written++;
        s.late_by_shader[r.vertex_shader]++;
        if (s.late_sample.empty()) {
          s.late_sample = std::format("{} {:08X} ({} bytes) of vs {:016X}",
                                      r.index ? "index" : "vertex", r.address, r.size,
                                      r.vertex_shader);
        }
      }
    }
  }
  s.copied_ranges.clear();
  s.last_pixel_shaders = s.frame_pixel_shaders;
  // The frame's resolves, now and then, to pick one to show.
  if (s.frames++ % 1200 == 600 && !s.frame_resolves.empty()) {
    std::string list;
    for (size_t i = 0; i < s.frame_resolves.size(); i++) {
      const State::Resolved& r = s.frame_resolves[i];
      list += std::format("{}{}: {:08X} format {} {}x{} flags {:X}", i ? "; " : "", i, r.address,
                          r.format, r.extent.width, r.extent.height, r.flags);
    }
    ITC_LOG_INFO("native renderer: this frame's resolves: {}", list);
  }
  s.backend->Use(s.shown, gpu::Usage::kCopyDest);
  gpu::Extent2D extent = s.main_view_extent;
  if (show_resolve >= 0 && size_t(show_resolve) < s.frame_resolves.size() &&
      s.Held(s.frame_resolves[show_resolve]) &&
      !s.frame_resolves[show_resolve].depth) {
    // A resolve destination, as is.
    const State::Resolved& resolved = s.frame_resolves[show_resolve];
    extent = {std::min(resolved.extent.width, s.shown_extent.width),
              std::min(resolved.extent.height, s.shown_extent.height)};
    // (Its texture's: sampled again after.)
    s.backend->Use(resolved.object, gpu::Usage::kCopySource);
    const gpu::Rect all{0, 0, extent.width, extent.height};
    s.backend->BlitImage(resolved.object, all, s.shown, all, gpu::Filter::kNearest);
    s.backend->Use(resolved.object, gpu::Usage::kSampled);
  } else if (Target* front = s.front) {
    // The frame as the game resolves it to the front buffer.
    s.EndRendering();
    s.RestoreContents(*front);
    s.backend->Use(front->image, gpu::Usage::kCopySource);
    gpu::Extent2D front_extent = s.Scaled(s.front_extent);
    extent = {std::min({front_extent.width, front->extent.width, s.shown_extent.width}),
              std::min({front_extent.height, front->extent.height, s.shown_extent.height})};
    if (front->samples == 1) {
      const gpu::Rect all{0, 0, extent.width, extent.height};
      s.backend->BlitImage(front->image, all, s.shown, all, gpu::Filter::kNearest);
    } else if (front->format == kShownFormat) {  // a resolve doesn't convert
      s.backend->ResolveImage(front->image, s.shown, extent.width, extent.height);
    }
  } else if (Target* main = s.main_view) {
    // The main view's drawn part, its samples averaged.
    s.backend->Use(main->image, gpu::Usage::kCopySource);
    extent = {std::min(s.main_view_extent.width, main->extent.width),
              std::min(s.main_view_extent.height, main->extent.height)};
    s.backend->ResolveImage(main->image, s.shown, extent.width, extent.height);
  } else {
    // No main view this frame (menus): dark blue.
    const float color[4] = {0.0f, 0.05f, 0.15f, 1.0f};
    uint32_t bits[4];
    std::memcpy(bits, color, sizeof(bits));
    s.backend->ClearColor(s.shown, bits);
  }
  if (s.gamma_values) {
    s.backend->Use(s.shown, gpu::Usage::kStorage);
    if (!s.backend->ApplyGamma(s.shown, {s.shown_extent.width, s.shown_extent.height},
                               s.gamma_values) &&
        !s.logged_gamma_failure) {
      s.logged_gamma_failure = true;
      ITC_LOG_ERROR("native renderer: --xbox_gamma: couldn't make the gamma pass");
    }
  }
  s.backend->Use(s.shown, gpu::Usage::kCopySource);
  if (dump) {
    if (!s.id_draws.empty()) {
      s.DrawIds();
    }
    s.RecordDump(extent, dump_prefix, dump_resolves);
    if (dump_resolves && s.drew_any) {
      s.DumpGuestResolves();
    }
  }
  return extent;
}

void Passes::DumpShown(gpu::Extent2D extent, const std::string& name) {
  State& s = *state_;
  const bool ids = std::exchange(s.id_drawn, false);
  s.RecordDump(extent, name, false);
  s.id_drawn = ids;
}

size_t Passes::frame_resolve_count() const {
  return state_->last_frame_resolves;
}

namespace {

uint32_t BytesPerPixel(gpu::Format format) {
  switch (format) {
    case gpu::Format::kR16G16B16A16Unorm:
    case gpu::Format::kR16G16B16A16Float:
    case gpu::Format::kR32G32Float:
      return 8;
    case gpu::Format::kR32G32B32A32Float:
      return 16;
    case gpu::Format::kR8Unorm:
      return 1;
    case gpu::Format::kR8G8Unorm:
    case gpu::Format::kR16Unorm:
    case gpu::Format::kR16Float:
      return 2;
    default:
      return 4;
  }
}

float HalfToFloat(uint16_t h) {
  uint32_t sign = uint32_t(h >> 15) << 31, exponent = (h >> 10) & 0x1F, mantissa = h & 0x3FF;
  float value;
  if (exponent == 0) {
    value = std::ldexp(float(mantissa), -24);
  } else if (exponent == 31) {
    value = mantissa ? NAN : INFINITY;
  } else {
    value = std::ldexp(float(mantissa | 0x400), int(exponent) - 25);
  }
  return sign ? -value : value;
}

// A pixel as RGB floats (missing components 0).
void ToRgb(gpu::Format format, const uint8_t* p, float out[3]) {
  out[0] = out[1] = out[2] = 0.0f;
  uint16_t h[4];
  uint32_t w;
  float f;
  switch (format) {
    case gpu::Format::kR8G8B8A8Unorm:
      for (int c = 0; c < 3; c++) out[c] = p[c] / 255.0f;
      break;
    case gpu::Format::kA2B10G10R10Unorm:
      std::memcpy(&w, p, 4);
      for (int c = 0; c < 3; c++) out[c] = float((w >> (10 * c)) & 0x3FF) / 1023.0f;
      break;
    case gpu::Format::kR16G16B16A16Unorm:
      std::memcpy(h, p, 8);
      for (int c = 0; c < 3; c++) out[c] = h[c] / 65535.0f;
      break;
    case gpu::Format::kR16G16Unorm:
      std::memcpy(h, p, 4);
      for (int c = 0; c < 2; c++) out[c] = h[c] / 65535.0f;
      break;
    case gpu::Format::kR16G16B16A16Float:
      std::memcpy(h, p, 8);
      for (int c = 0; c < 3; c++) out[c] = HalfToFloat(h[c]);
      break;
    case gpu::Format::kR16G16Float:
      std::memcpy(h, p, 4);
      for (int c = 0; c < 2; c++) out[c] = HalfToFloat(h[c]);
      break;
    case gpu::Format::kR32Uint:
      std::memcpy(&w, p, 4);
      out[0] = out[1] = out[2] = w == UINT32_MAX ? -1.0f : float(w);
      break;
    case gpu::Format::kR32Float:
      std::memcpy(&f, p, 4);
      out[0] = out[1] = out[2] = f;
      break;
    default:
      break;
  }
}

}  // namespace

void Passes::State::RecordDump(gpu::Extent2D shown_extent,
                               const std::string& prefix, bool with_resolves) {
  dumped.clear();
  // Not part of a frame the tick replay keeps.
  struct Unkept {
    KeepingBackend* keeper;
    ~Unkept() {
      if (keeper) keeper->PauseRecording(false);
    }
  } unkept{keeper};
  if (keeper) {
    keeper->PauseRecording(true);
  }
  uint64_t size = 0;
  auto add = [&](std::string name, gpu::Format format, gpu::Extent2D extent) {
    dumped.push_back({std::move(name), format, extent, size});
    size += (uint64_t(extent.width) * extent.height * BytesPerPixel(format) + 15) & ~15ull;
  };
  add(prefix, kShownFormat, shown_extent);
  std::vector<gpu::Image*> images = {shown};
  for (size_t i = 0; with_resolves && i < frame_resolves.size(); i++) {
    const Resolved& r = frame_resolves[i];
    if (!Held(r)) {
      continue;  // a handed image back with its target since
    }
    add(std::format("resolve_{:02}_{:08X}_format{}", i, r.address, r.format), r.host_format,
        r.extent);
    images.push_back(r.object);
  }
  size_t resolve_end = images.size();
  if (id_drawn) {
    add("draw_ids", gpu::Format::kR32Uint, main_view_extent);
    images.push_back(id_image);
    // The depth that picked each pixel's draw (the ID pass's, single-sample:
    // the game's reversed depth, 1 near), named by the image it goes with
    // (a frame with a pixel shader left out has its own).
    add(prefix + "_depth", gpu::Format::kR32Float, main_view_extent);
    images.push_back(id_depth);
  }
  dump_object = backend->CreateBuffer({size, gpu::kBufferCopyDest, true});
  if (!dump_object) {
    dumped.clear();
    return;
  }
  for (size_t i = 0; i < dumped.size(); i++) {
    // The resolves' images are their textures' (sampled again after); the
    // shown and ID images are copy sources already.
    const bool resolve = i && i < resolve_end;
    if (resolve) {
      backend->Use(images[i], gpu::Usage::kCopySource);
    }
    backend->CopyImageToBuffer(images[i], dump_object, dumped[i].offset, dumped[i].extent.width,
                               dumped[i].extent.height);
    if (resolve) {
      backend->Use(images[i], gpu::Usage::kSampled);
    }
  }
}

// Each of the frame's resolve destinations as guest memory holds it at
// the end of the frame (the last resolve to each address): with
// --readback_resolve=full, the emulated GPU's result, to compare ours with.
void Passes::State::DumpGuestResolves() {
  std::unordered_set<uint32_t> done;
  for (size_t i = frame_resolves.size(); i-- > 0;) {
    const Resolved& r = frame_resolves[i];
    if (!done.insert(r.address).second) {
      continue;
    }
    Dumped d;
    uint32_t width, height;
    if (!TextureCache::DecodeGuest(r.fetch, d.cpu, d.format, width, height)) {
      continue;
    }
    d.name = std::format("guest_resolve_{:02}_{:08X}_format{}", i, r.address, r.format);
    d.extent = {width, height};
    d.offset = 0;
    dumped.push_back(std::move(d));
  }
}

void Passes::WriteDump(const std::string& directory) {
  State& s = *state_;
  if (s.dumped.empty()) {
    return;
  }
  uint8_t* data = s.backend->Mapped(s.dump_object);
  for (const State::Dumped& d : s.dumped) {
    std::string path = directory + "/" + d.name + ".pfm";
    FILE* file = std::fopen(path.c_str(), "wb");
    if (!file) {
      ITC_LOG_ERROR("native renderer: couldn't write {}", path);
      continue;
    }
    // PFM: rows bottom to top, little-endian floats.
    std::fprintf(file, "PF\n%u %u\n-1.0\n", d.extent.width, d.extent.height);
    uint32_t bpp = BytesPerPixel(d.format);
    std::vector<float> row(size_t(d.extent.width) * 3);
    const uint8_t* source = d.cpu.empty() ? data + d.offset : d.cpu.data();
    for (uint32_t y = d.extent.height; y-- > 0;) {
      for (uint32_t x = 0; x < d.extent.width; x++) {
        ToRgb(d.format, source + (size_t(y) * d.extent.width + x) * bpp, &row[3 * x]);
      }
      std::fwrite(row.data(), sizeof(float), row.size(), file);
    }
    std::fclose(file);
  }
  ITC_LOG_INFO("native renderer: dumped {} images into {}", s.dumped.size(), directory);
  if (!s.recorded_draws.empty()) {
    if (FILE* file = std::fopen((directory + "/draws.txt").c_str(), "w")) {
      for (size_t n = 0; n < s.recorded_draws.size(); n++) {
        const State::RecordedDraw& r = s.recorded_draws[n];
        std::string line = std::format(
            "draw {}: {} target pitch {} MSAA {} format {}, color {}, depth {}; vs {:016X} ps "
            "{:016X}; primitive {} x{}{}",
            n, r.main_view ? "main view" : "other", r.surface.pitch, r.surface.msaa,
            r.surface.format, r.has_color, r.has_depth, r.vertex, r.pixel, r.type, r.count,
            r.inline_vertices ? " inline" : "");
        const auto& rs = r.render_state;
        float blend[4], alpha_ref;
        std::memcpy(blend, &rs[5], 16);
        std::memcpy(&alpha_ref, &rs[9], 4);
        line += std::format(
            "; depthcontrol {:08X} blendcontrol {:08X} colorcontrol {:08X} modecontrol {:08X} "
            "color mask {:08X} blend constant {:.3g} {:.3g} {:.3g} {:.3g} alpha ref {:.3g}",
            rs[0], rs[1], rs[2], rs[3], rs[4], blend[0], blend[1], blend[2], blend[3], alpha_ref);
        for (const auto& v : r.vertex_fetches) {
          line += std::format("; vfetch {}: {:08X} {:08X} (address {:08X}, {} bytes)", v[0], v[1],
                              v[2], v[1] & 0x1FFFFFFCu, ((v[2] >> 2) & 0xFFFFFFu) * 4);
        }
        for (const State::RecordedDraw::Texture& t : r.textures) {
          const uint32_t* f = t.fetch;
          line += std::format(
              "; {} tex {}: {:08X} format {} {}x{} dim {} declared {} words {:08X} {:08X} "
              "{:08X} {:08X} {:08X} {:08X}",
              t.pixel ? "ps" : "vs", t.texture.fetch_constant,
              f[1] & 0xFFFFF000u, f[1] & 0x3F, (f[2] & 0x1FFF) + 1, ((f[2] >> 13) & 0x1FFF) + 1,
              (f[5] >> 9) & 3, int(t.texture.view_type), f[0], f[1], f[2], f[3], f[4], f[5]);
          const auto name = [](bool linear) { return linear ? "linear" : "point"; };
          line += std::format(" sampler mag {} min {} mip {}",
                              name(t.mag == gpu::Filter::kLinear),
                              name(t.min == gpu::Filter::kLinear),
                              name(t.mip == gpu::MipMode::kLinear));
        }
        if (r.has_vertex_constants) {
          line += "; vs c0-c7:";
          for (size_t i = 0; i < r.vertex_constants.size(); i++) {
            line += std::format("{}{:.9g}", i == 32 ? "; vs c100-c103: " : " ",
                                r.vertex_constants[i]);
          }
        }
        std::fprintf(file, "%s\n", line.c_str());
      }
      std::fclose(file);
    }
    s.recorded_draws.clear();
  }
  s.backend->DestroyBuffer(s.dump_object);
  s.dump_object = nullptr;
  s.dumped.clear();
}

gpu::Image* Passes::shown() const {
  return state_->shown;
}

void Passes::TakeCarPart(uint32_t number) {
  State& s = *state_;
  if (number == 0) {
    s.car_parts_taken = 0;
  }
  if (number >= State::kCarParts) {
    return;
  }
  std::memcpy(s.car_parts[number], render::ShaderConstants().floats[0][0],
              sizeof(s.car_parts[number]));
  for (uint32_t r = 0; r < 8; r++) {
    s.car_part_sources[number][r] = render::ConstantSource(0, r);
  }
  s.car_parts_taken |= 1u << number;
}

void Passes::BeginScenePacket(const draws::Packet* packet) {
  state_->scene->BeginPacket(packet);
}

// A list's marker: its draws in the pass of the bound targets, over the
// viewport the game set (its scissor too, when on), as the replay's draws.
void Passes::DrawSceneList(uint32_t list) {
  State& s = *state_;
  // A pass list (the frame's structure): its ops applied here, every time
  // (native/scene/frame.h).
  if (const std::span<const draws::PassOp> ops = s.scene->Ops(list); !ops.empty()) {
    scene_frame::Apply(ops);
    return;
  }
  const uint32_t color_object = render::BoundTargets().color[0];
  const uint32_t depth_object = render::BoundTargets().depth;
  Target* color = color_object ? s.GetTarget(color_object, false) : nullptr;
  Target* depth = depth_object ? s.GetTarget(depth_object, true) : nullptr;
  if ((!color && !depth) || (color && depth && color->samples != depth->samples)) {
    return;
  }
  SceneDraws::PassInfo pass;
  pass.color_format = color ? color->format : gpu::Format::kUndefined;
  pass.depth = depth != nullptr;
  pass.samples = color ? color->samples : depth->samples;
  pass.main_view = color && color->surface.pitch == kMainViewPitch && color->surface.msaa == 1 &&
                   color->format == gpu::Format::kR16G16B16A16Float;
  if (!s.scene->Wants(list, pass)) {
    return;
  }
  gpu::Extent2D guest_extent = color ? color->guest_extent : depth->guest_extent;
  gpu::Extent2D extent = color ? color->extent : depth->extent;
  if (color && depth) {
    guest_extent = {std::min(color->guest_extent.width, depth->guest_extent.width),
                    std::min(color->guest_extent.height, depth->guest_extent.height)};
    extent = {std::min(color->extent.width, depth->extent.width),
              std::min(color->extent.height, depth->extent.height)};
  }
  // The viewport as the replay works it out (clamped to the target, the
  // ViewportEnable and HalfPixelOffset states). The replay's shaders add
  // ndc_offset * w to the (host, y down) clip position; ours don't, so the
  // viewport moves by the same amount (half the extent per unit of clip
  // space, in pixels, y down in both).
  render::Viewport v = render::BoundTargets().viewport;
  const uint64_t right = std::min<uint64_t>(uint64_t(v.x) + v.width, guest_extent.width);
  const uint64_t bottom = std::min<uint64_t>(uint64_t(v.y) + v.height, guest_extent.height);
  v.width = right > v.x ? uint32_t(right - v.x) : 0;
  v.height = bottom > v.y ? uint32_t(bottom - v.y) : 0;
  const render::RenderStates& states = render::States();
  const DrawRegisters::Viewport vi =
      HostViewport(v, states.viewport_enable, states.half_pixel_offset);
  if (!vi.extent[0] || !vi.extent[1]) {
    return;
  }
  // Its textures had and their sets made first, outside the pass (as the
  // replay's draws make theirs before BeginRendering).
  s.scene->PrepareList(list);
  s.BeginRendering(color, depth);
  const float scale = color ? color->scale : depth->scale;
  pass.width = extent.width;
  pass.height = extent.height;
  pass.scale = scale;
  const float shift_x = vi.ndc_offset[0] * 0.5f * float(vi.extent[0]);
  const float shift_y = vi.ndc_offset[1] * 0.5f * float(vi.extent[1]);
  s.backend->SetViewport({(float(vi.offset[0]) + shift_x) * scale,
                          (float(vi.offset[1]) + shift_y) * scale, float(vi.extent[0]) * scale,
                          float(vi.extent[1]) * scale, vi.z_min, vi.z_max});
  s.backend->SetScissor({0, 0, extent.width, extent.height});
  // The depth bias as the replay's draw would set it from the game's
  // states at the marker (the course's decals, signs and panels lie on
  // other surfaces); dynamic state, so not setting it left the previous
  // draw's.
  {
    float slope = 0.0f, constant = 0.0f;
    if (depth) {
      if ((states.depth_bias_slope != 0.0f || states.depth_bias_constant != 0.0f) &&
          states.cull != gpu::CullMode::kFrontAndBack) {
        slope = states.depth_bias_slope;
        constant = states.depth_bias_constant;
      }
      constant *= depth->surface.format == 0 ? float((1u << 24) - 1) : float(1u << 24);
      slope *= xenos::kPolygonOffsetScaleSubpixelUnit * std::max(scale, 1.0f);
      // A draw's own bias (draws::Draw::depth_bias) by the same factors, its
      // slope a render state's (times 16, as render::SetRenderState takes it).
      pass.bias_constant_scale =
          depth->surface.format == 0 ? float((1u << 24) - 1) : float(1u << 24);
      pass.bias_slope_scale =
          16.0f * xenos::kPolygonOffsetScaleSubpixelUnit * std::max(scale, 1.0f);
    }
    s.backend->SetDepthBias(constant, slope);
    pass.bias_constant = constant;
    pass.bias_slope = slope;
  }
  s.scene->DrawList(list, pass);
  s.recorded.valid = false;  // the replay's next draw sets its state again
}

void Passes::DrawQueue(uint32_t queue) {
  State& s = *state_;
  const draws::Packet* packet = s.scene->packet();
  if (!packet) {
    return;
  }
  // As RenderQueue::Replay sorted its pass list: each bucket in turn, its
  // items by key, equal keys by sequence (the queue's count of adds: no two
  // the same).
  std::vector<const draws::Place*>& order = s.queue_order;
  order.clear();
  for (const draws::Place& place : packet->places) {
    if (place.queue == queue) {
      order.push_back(&place);
    }
  }
  std::sort(order.begin(), order.end(), [](const draws::Place* a, const draws::Place* b) {
    if (a->bucket != b->bucket) {
      return a->bucket < b->bucket;
    }
    if (a->key != b->key) {
      return a->key < b->key;
    }
    return a->sequence < b->sequence;
  });
  for (const draws::Place* place : order) {
    for (const uint32_t list : packet->chunks[place->chunk - 1]) {
      DrawSceneList(list);
    }
  }
}

void Passes::TakeLayerDraw(uint32_t class0, uint32_t class1, bool parts) {
  state_->layer_pending = true;
  state_->layer_parts = parts;
  state_->layer_classes[0] = class0;
  state_->layer_classes[1] = class1;
}

Passes::Stats Passes::TakeStats() {
  Stats stats = state_->stats;
  stats.textures = state_->textures.TakeStats();
  stats.shaders_ported = state_->shaders->ported();
  uint32_t pipelines = state_->stats.pipelines, targets = state_->stats.targets;
  state_->stats = {};
  state_->stats.pipelines = pipelines;
  state_->stats.targets = targets;
  return stats;
}

}  // namespace native
