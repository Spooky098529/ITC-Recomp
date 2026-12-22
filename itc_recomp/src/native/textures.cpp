#include <format>
#include "textures.h"
#include "base/int_hash.h"
#include "debug/render_phases.h"
#include "debug/slow_frames.h"
#include "frame_costs.h"

#include "buffers.h"
#include "gpu_memory.h"
#include "state.h"
#include "stream_ahead.h"
#include "gpu/backend.h"
#include "memory/heap.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <bit>
#include <cmath>
#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include "base/os_memory.h"
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include "xenos_types.h"
#include "base/flags.h"
#include "base/hash.h"
#include "base/log.h"

#if defined(__aarch64__)
#include <arm_neon.h>
#else
#include <emmintrin.h>
#endif
#if defined(__SSSE3__)
#include <tmmintrin.h>
#endif

ITC_FLAG_INT32(xpr_preload_kb_per_frame, 1024, "ITC",
               "At most this many KB of a newly loaded XPR's textures loaded ahead of their "
               "draws a frame (to give back its data), the rest in the next frames; 0: all in "
               "one frame. Draws still load what they use at once");
ITC_FLAG_BOOL(xpr_convert_on_load, true, "ITC",
              "Untile and byte swap XPR files' textures on the thread that loads the file, so "
              "the render thread only copies them (docs/textures.md, XPR textures)");
ITC_FLAG_BOOL(xpr_convert_check, false, "ITC",
              "A debugging aid: textures --xpr_convert_on_load converted are converted again on "
              "the render thread, an error logged when they differ");
ITC_FLAG_BOOL(give_back_xpr_data, true, "ITC",
              "Upload XPR files' textures at load and give their data's pages back to the "
              "system (docs/archived_docs/pc-renderer.md, step 2b)");
ITC_FLAG_BOOL(share_textures, true, "ITC",
              "Direct3D 9: XPR files' textures with the same contents are one Direct3D texture, "
              "kept for a while once nothing uses it (docs/textures.md, \"Shared textures\")");
ITC_FLAG_INT32(share_textures_unused_mb, 96, "ITC",
               "Direct3D 9: how much of the shared textures nothing uses now is kept, in MB");
ITC_FLAG_BOOL(native_renderer_log_texture_writes, false, "ITC",
              "Log which code writes textures' memory: on first load and when a texture "
              "is found changed, what the library's memcpy wrote there (a debugging aid; "
              "with --native_renderer_verify_textures every change is found)");

ITC_FLAG_DECLARE(bool, log_gpu_memory);
ITC_FLAG_BOOL(native_renderer_cache_texture_bindings, true, "ITC",
              "Answer texture views and samplers from a table of earlier answers by the "
              "fetch constant's words, instead of looking the texture up every binding");

namespace native {

namespace {
// Races left (TextureCache_RaceLeft), counted on the main thread.
std::atomic<uint64_t> g_races_left{0};

// Physical blocks freed (memory::AddPhysicalFreeListener), as the GPU's
// addresses and their sizes, with when, from the freeing threads, for the
// render thread's frame start: the resolve destinations in them are retired
// (State::RetireFreedResolveDestinations).
struct FreedBlock {
  uint32_t start, size;
  std::chrono::steady_clock::time_point when;
};
std::mutex g_freed_mutex;
std::vector<FreedBlock> g_freed_blocks;
void OnPhysicalFreed(uint32_t address, uint32_t size) {
  const auto now = std::chrono::steady_clock::now();
  std::lock_guard lock(g_freed_mutex);
  g_freed_blocks.push_back({GpuPhysicalAddress(address), size, now});
}
}  // namespace


namespace {

ITC_FLAG_INT32(texture_staging_kb, 0, "ITC",
               "A diagnostic: the KB of texture upload staging per frame in flight; 0: by "
               "--texture_quality (16 MB at high, 8 at medium, 4 at low)");

uint32_t Log2Ceil(uint32_t v) {
  return v <= 1 ? 0 : 32 - std::countl_zero(v - 1);
}
uint32_t NextPow2(uint32_t v) {
  return 1u << Log2Ceil(v);
}
uint32_t Align(uint32_t v, uint32_t a) {
  return (v + a - 1) / a * a;
}
uint32_t DivideUp(uint32_t v, uint32_t d) {
  return (v + d - 1) / d;
}

enum class Conversion { kNone, k4444To8888 };

// A guest format as stored (blocks) and the host format it's loaded as.
struct Format {
  gpu::Format format;
  uint32_t block_width, block_height, bytes_per_block;
  // Components the format has; the last is repeated into the missing ones
  // before the fetch constant's swizzle.
  uint32_t components;
  Conversion conversion = Conversion::kNone;
};

// The formats this game's textures use (see "Textures in use" in
// docs/archived_docs/gpu-functions.md), and some neighbors. Packed formats store X in the
// lowest bits (kA2B10G10R10Unorm: R in the low bits).
bool GetFormat(xenos::TextureFormat guest, Format& out) {
  using F = xenos::TextureFormat;
  switch (guest) {
    case F::k_8:
      out = {gpu::Format::kR8Unorm, 1, 1, 1, 1};
      return true;
    case F::k_8_8:
      out = {gpu::Format::kR8G8Unorm, 1, 1, 2, 2};
      return true;
    case F::k_8_8_8_8:
    case F::k_8_8_8_8_AS_16_16_16_16:
      out = {gpu::Format::kR8G8B8A8Unorm, 1, 1, 4, 4};
      return true;
    case F::k_2_10_10_10:
    case F::k_2_10_10_10_AS_16_16_16_16:
      out = {gpu::Format::kA2B10G10R10Unorm, 1, 1, 4, 4};
      return true;
    case F::k_4_4_4_4:
      out = {gpu::Format::kR8G8B8A8Unorm, 1, 1, 2, 4, Conversion::k4444To8888};
      return true;
    case F::k_DXT1:
    case F::k_DXT1_AS_16_16_16_16:
      out = {gpu::Format::kBC1, 4, 4, 8, 4};
      return true;
    case F::k_DXT2_3:
    case F::k_DXT2_3_AS_16_16_16_16:
      out = {gpu::Format::kBC2, 4, 4, 16, 4};
      return true;
    case F::k_DXT4_5:
    case F::k_DXT4_5_AS_16_16_16_16:
      out = {gpu::Format::kBC3, 4, 4, 16, 4};
      return true;
    case F::k_DXN:
      out = {gpu::Format::kBC5, 4, 4, 16, 2};
      return true;
    case F::k_16:
      out = {gpu::Format::kR16Unorm, 1, 1, 2, 1};
      return true;
    case F::k_16_16:
      out = {gpu::Format::kR16G16Unorm, 1, 1, 4, 2};
      return true;
    case F::k_16_16_16_16:
      out = {gpu::Format::kR16G16B16A16Unorm, 1, 1, 8, 4};
      return true;
    case F::k_16_FLOAT:
      out = {gpu::Format::kR16Float, 1, 1, 2, 1};
      return true;
    case F::k_16_16_FLOAT:
      out = {gpu::Format::kR16G16Float, 1, 1, 4, 2};
      return true;
    case F::k_16_16_16_16_FLOAT:
      out = {gpu::Format::kR16G16B16A16Float, 1, 1, 8, 4};
      return true;
    case F::k_32_FLOAT:
      out = {gpu::Format::kR32Float, 1, 1, 4, 1};
      return true;
    case F::k_32_32_FLOAT:
      out = {gpu::Format::kR32G32Float, 1, 1, 8, 2};
      return true;
    case F::k_32_32_32_32_FLOAT:
      out = {gpu::Format::kR32G32B32A32Float, 1, 1, 16, 4};
      return true;
    default:
      return false;  // depth (24_8), YUV, 10_11_11, 5_6_5 and others: not yet
  }
}

xenos::xe_gpu_texture_fetch_t ToFetch(const uint32_t words[6]) {
  xenos::xe_gpu_texture_fetch_t fetch;
  std::memcpy(&fetch, words, sizeof(fetch));
  return fetch;
}

// A 2D (or stacked) or cube texture's size and where its levels are, from
// the fetch constant (as the SDK's GetSubresourcesFromFetchConstant reads
// it).
struct Layout {
  uint32_t width, height, layers;
  uint32_t base_address, mip_address;  // physical; 0 when absent
  uint32_t min_level, max_level;
  uint32_t pitch_texels;               // the base level's row pitch
  uint32_t packed_level = UINT32_MAX;  // the first level in the mip tail
  bool tiled;
  bool cube;
};

bool GetLayout(const xenos::xe_gpu_texture_fetch_t& fetch, Layout& out) {
  switch (fetch.dimension) {
    case xenos::DataDimension::k2DOrStacked:
      out.layers = fetch.stacked ? fetch.size_2d.stack_depth + 1 : 1;
      out.cube = false;
      break;
    case xenos::DataDimension::kCube:
      out.layers = 6;
      out.cube = true;
      break;
    default:
      return false;  // 1D and 3D: not yet
  }
  out.width = fetch.size_2d.width + 1;
  out.height = fetch.size_2d.height + 1;
  out.tiled = fetch.tiled;
  out.pitch_texels = fetch.pitch << 5;
  uint32_t size_max_level = 31 - std::countl_zero(std::max(out.width, out.height));
  uint32_t base_page = fetch.base_address & 0x1FFFF;
  uint32_t mip_page = fetch.mip_address & 0x1FFFF;
  uint32_t min_level = 0, max_level = 0;
  if (mip_page) {
    min_level = std::min(uint32_t(fetch.mip_min_level), size_max_level);
    max_level = std::max(std::min(uint32_t(fetch.mip_max_level), size_max_level), min_level);
  }
  if (max_level) {
    if (!base_page) {
      min_level = std::max(min_level, 1u);
    }
    if (min_level) {
      base_page = 0;
    }
  } else {
    mip_page = 0;
  }
  if (!base_page && !mip_page) {
    return false;
  }
  out.base_address = base_page << 12;
  out.mip_address = mip_page << 12;
  out.min_level = min_level;
  out.max_level = max_level;
  if (fetch.packed_mips) {
    uint32_t log2_size = Log2Ceil(std::min(out.width, out.height));
    out.packed_level = log2_size > 4 ? log2_size - 4 : 0;
  }
  return true;
}

ITC_FLAG_STRING(texture_quality, "high", "ITC",
                "The size of the course's and the cars' textures, for less video memory: high "
                "(as the game's files have them), medium (their largest mip level dropped: half "
                "the width and height) or low (two levels dropped); never below 128 pixels on "
                "the longer side, and only BC (DXT) and 8888 textures from memory with mips. "
                "Read once at start-up");

// --texture_quality, read once: how many top mip levels to drop (0, 1 or 2).
uint32_t TextureQuality() {
  static const uint32_t setting = [] {
    const std::string& s = ITC_FLAG(texture_quality);
    uint32_t levels = 0;
    if (s == "medium") {
      levels = 1;
    } else if (s == "low") {
      levels = 2;
    } else if (s != "high") {
      ITC_LOG_WARN("--texture_quality={}: not high, medium or low; high", s);
    }
    if (levels) {
      ITC_LOG_INFO("native renderer: texture quality {}: up to {} top mip level{} dropped", s,
                   levels, levels == 1 ? "" : "s");
    }
    return levels;
  }();
  return setting;
}

// Per frame in flight: texture data on its way into images (host-visible:
// pinned system memory on a discrete GPU, plain memory on D3D11). A texture
// that doesn't fit what's left of a frame's waits for the next frame
// (placeholders meanwhile); one bigger than all of it is loaded over several
// frames (Upload). 32 MB at every texture_quality, as before less-vram: the
// branch's 16/8/4 MB (by quality) deferred over a thousand textures when the
// garage loaded at 4 MB (the car drawn white for a moment). It's host-visible
// memory, not VRAM. 64 MB before (docs/archived_docs/pc-renderer.md).
uint64_t StagingSize() {
  if (ITC_FLAG(texture_staging_kb) > 0) {
    return uint64_t(ITC_FLAG(texture_staging_kb)) << 10;
  }
  return 32u << 20;
}

// No texture is made smaller than this on its longer side by the quality
// setting.
constexpr uint32_t kQualityFloor = 128;

// How many top mip levels --texture_quality drops from a texture from memory
// of this layout and format: its image starts at that level (CreateTexture,
// Upload), and the levels above it are never read. A function of the fetch
// words alone, so every texture of a texture array's class (keyed by the
// words, texture_layers.cpp) gets the same. Only 2D textures with a base
// level and mips, in BC1/2/3/5 or 8888 (4444 is widened on load, and is the
// UI's and the sprites'), each level dropped only while the new top level
// is at least kQualityFloor on its longer side and, for BC, a whole number
// of blocks (D3D11 decodes other BC sizes to RGBA8 on the CPU). That leaves
// out the UI, fonts, HUD, post effects, vinyls, plates and the lookup
// texture without a list: they are single-level, 4444 or small. Resolve
// destinations never get here (CreateTexture).
uint32_t QualitySkip(const Layout& l, const Format& f) {
  const uint32_t wanted = TextureQuality();
  if (!wanted || l.cube || l.layers != 1 || l.min_level != 0 || !l.base_address ||
      f.conversion != Conversion::kNone) {
    return 0;
  }
  switch (f.format) {
    case gpu::Format::kBC1:
    case gpu::Format::kBC2:
    case gpu::Format::kBC3:
    case gpu::Format::kBC5:
    case gpu::Format::kR8G8B8A8Unorm:
      break;
    default:
      return 0;
  }
  uint32_t skip = 0;
  while (skip < wanted && skip < l.max_level) {
    const uint32_t width = l.width >> (skip + 1), height = l.height >> (skip + 1);
    if (std::max(width, height) < kQualityFloor || !width || !height ||
        width % f.block_width || height % f.block_height) {
      break;
    }
    skip++;
  }
  return skip;
}

// Where a level packed into the mip tail sits in the tail's 32x32 tile, in
// blocks (the SDK's GetPackedMipOffset, for 2D): the tail of a wide texture
// is laid out downwards then rightwards, of a tall or square one the other
// way round.
void PackedMipOffset(const Layout& layout, const Format& format, uint32_t level, uint32_t& x,
                     uint32_t& y) {
  uint32_t log2_width = Log2Ceil(layout.width), log2_height = Log2Ceil(layout.height);
  uint32_t log2_size = std::min(log2_width, log2_height);
  uint32_t packed_base = log2_size > 4 ? log2_size - 4 : 0;
  uint32_t packed = level - packed_base;
  bool wide = log2_width > log2_height;
  x = y = 0;
  if (packed < 3) {
    (wide ? y : x) = 16 >> packed;
  } else {
    uint32_t offset = (1u << ((wide ? log2_width : log2_height) - packed_base)) >> (packed - 2);
    (wide ? x : y) = offset;
  }
  x /= format.block_width;
  y /= format.block_height;
}

// The 360's tiled layout of 2D textures: offset in bytes of block (x, y),
// pitch in blocks (the SDK's GetTiledOffset2D).
uint32_t TiledOffset2D(uint32_t x, uint32_t y, uint32_t pitch, uint32_t bytes_per_block_log2) {
  pitch = Align(pitch, 32);
  uint32_t macro = ((x >> 5) + (y >> 5) * (pitch >> 5)) << (bytes_per_block_log2 + 7);
  uint32_t micro = ((x & 7) + ((y & 0xE) << 2)) << bytes_per_block_log2;
  uint32_t offset = macro + ((micro & ~0xFu) << 1) + (micro & 0xF) + ((y & 1) << 4);
  return ((offset & ~0x1FFu) << 3) + ((y & 16) << 7) + ((offset & 0x1C0) << 2) +
         (((((y & 8) >> 2) + (x >> 3)) & 3) << 6) + (offset & 0x3F);
}

// Where a level's data is stored. The base has the fetch constant's pitch;
// mips are padded as levels of a power-of-two texture; every level's rows
// and row count are padded to 32 blocks, array layers to 4 KB. Mips follow
// each other from the mip address, and the levels from the packed level on
// share the packed level's storage, each at its offset in the tail.
struct Placement {
  uint32_t address;
  uint32_t pitch_blocks, row_pitch_bytes, layer_stride;
  uint32_t x, y;  // offset in blocks
};

Placement Place(const Layout& layout, const Format& format, uint32_t level) {
  Placement p{};
  auto strides = [&](uint32_t stored, bool base) {
    uint32_t pitch_texels =
        base ? layout.pitch_texels : std::max(NextPow2(layout.width) >> stored, 1u);
    uint32_t rows_texels = base ? layout.height : std::max(NextPow2(layout.height) >> stored, 1u);
    p.pitch_blocks = Align(DivideUp(pitch_texels, format.block_width), 32);
    p.row_pitch_bytes = p.pitch_blocks * format.bytes_per_block;
    if (!layout.tiled && !base) {
      p.row_pitch_bytes = Align(p.row_pitch_bytes, 256);
    }
    uint32_t rows = Align(DivideUp(rows_texels, format.block_height), 32);
    p.layer_stride = Align(p.row_pitch_bytes * rows, 4096);
  };
  uint32_t stored = std::min(level, layout.packed_level);
  if (level == 0) {
    p.address = layout.base_address;
    strides(0, true);
  } else {
    p.address = layout.mip_address;
    for (uint32_t s = 1; s < stored; s++) {
      strides(s, false);
      p.address += p.layer_stride * layout.layers;
    }
    strides(stored, false);
  }
  if (level >= layout.packed_level) {
    PackedMipOffset(layout, format, level, p.x, p.y);
  }
  return p;
}

// Where a level's data ends (physical): a tiled level fills whole 32x32
// block tiles, so its last layer's storage; an untiled one ends with its
// last row's data, as the padding after it can hold other data (an untiled
// 300x150 texture's padding rows changed every tick, 2026-10-15).
uint32_t LevelEnd(const Layout& layout, const Format& format, uint32_t level) {
  Placement p = Place(layout, format, level);
  uint32_t last_layer = p.address + (layout.layers - 1) * p.layer_stride;
  if (layout.tiled) {
    return last_layer + p.layer_stride;
  }
  uint32_t width_blocks = DivideUp(std::max(layout.width >> level, 1u), format.block_width);
  uint32_t height_blocks = DivideUp(std::max(layout.height >> level, 1u), format.block_height);
  return last_layer + (p.y + height_blocks - 1) * p.row_pitch_bytes +
         (p.x + width_blocks) * format.bytes_per_block;
}

void SwapEndian(uint8_t* data, size_t size, xenos::Endian endian) {
  size_t i = 0;
#if defined(__SSSE3__)
  // 16 bytes a shuffle; the scalar loops below finish the tail.
  __m128i shuffle;
  switch (endian) {
    case xenos::Endian::k8in16:
      shuffle = _mm_setr_epi8(1, 0, 3, 2, 5, 4, 7, 6, 9, 8, 11, 10, 13, 12, 15, 14);
      break;
    case xenos::Endian::k8in32:
      shuffle = _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
      break;
    case xenos::Endian::k16in32:
      shuffle = _mm_setr_epi8(2, 3, 0, 1, 6, 7, 4, 5, 10, 11, 8, 9, 14, 15, 12, 13);
      break;
    default:
      return;
  }
  for (; i + 16 <= size; i += 16) {
    __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(data + i));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(data + i), _mm_shuffle_epi8(v, shuffle));
  }
#elif defined(__SSE2__)
  // SSE2 alone (Windows' build for CPUs without SSSE3, itc-compat): the
  // bytes of each 16-bit half exchanged by shifts, the halves by shuffles.
  if (endian != xenos::Endian::k8in16 && endian != xenos::Endian::k8in32 &&
      endian != xenos::Endian::k16in32) {
    return;
  }
  const bool swap_bytes = endian != xenos::Endian::k16in32;
  const bool swap_halves = endian != xenos::Endian::k8in16;
  for (; i + 16 <= size; i += 16) {
    __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(data + i));
    if (swap_bytes) {
      v = _mm_or_si128(_mm_slli_epi16(v, 8), _mm_srli_epi16(v, 8));
    }
    if (swap_halves) {
      v = _mm_shufflehi_epi16(_mm_shufflelo_epi16(v, _MM_SHUFFLE(2, 3, 0, 1)),
                              _MM_SHUFFLE(2, 3, 0, 1));
    }
    _mm_storeu_si128(reinterpret_cast<__m128i*>(data + i), v);
  }
#elif defined(__aarch64__)
  // 16 bytes a reversal; the scalar loops below finish the tail.
  switch (endian) {
    case xenos::Endian::k8in16:
      for (; i + 16 <= size; i += 16) {
        vst1q_u8(data + i, vrev16q_u8(vld1q_u8(data + i)));
      }
      break;
    case xenos::Endian::k8in32:
      for (; i + 16 <= size; i += 16) {
        vst1q_u8(data + i, vrev32q_u8(vld1q_u8(data + i)));
      }
      break;
    case xenos::Endian::k16in32:
      for (; i + 16 <= size; i += 16) {
        vst1q_u8(data + i, vreinterpretq_u8_u16(vrev32q_u16(vreinterpretq_u16_u8(vld1q_u8(data + i)))));
      }
      break;
    default:
      return;
  }
#endif
  switch (endian) {
    case xenos::Endian::k8in16:
      for (; i + 2 <= size; i += 2) {
        std::swap(data[i], data[i + 1]);
      }
      break;
    case xenos::Endian::k8in32:
      for (; i + 4 <= size; i += 4) {
        std::swap(data[i], data[i + 3]);
        std::swap(data[i + 1], data[i + 2]);
      }
      break;
    case xenos::Endian::k16in32:
      for (; i + 4 <= size; i += 4) {
        std::swap(data[i], data[i + 2]);
        std::swap(data[i + 1], data[i + 3]);
      }
      break;
    default:
      break;
  }
}

// SwapEndian while copying: src's bytes swapped in registers and stored to
// dst, which is only written (staging is mapped, possibly write-combined
// memory: never read back). The same result as copying, then SwapEndian.
void SwapEndianCopy(const uint8_t* src, uint8_t* dst, size_t size, xenos::Endian endian) {
  if (endian != xenos::Endian::k8in16 && endian != xenos::Endian::k8in32 &&
      endian != xenos::Endian::k16in32) {
    std::memcpy(dst, src, size);
    return;
  }
  size_t i = 0;
#if defined(__SSSE3__)
  __m128i shuffle;
  switch (endian) {
    case xenos::Endian::k8in16:
      shuffle = _mm_setr_epi8(1, 0, 3, 2, 5, 4, 7, 6, 9, 8, 11, 10, 13, 12, 15, 14);
      break;
    case xenos::Endian::k8in32:
      shuffle = _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
      break;
    default:
      shuffle = _mm_setr_epi8(2, 3, 0, 1, 6, 7, 4, 5, 10, 11, 8, 9, 14, 15, 12, 13);
      break;
  }
  for (; i + 16 <= size; i += 16) {
    __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + i));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), _mm_shuffle_epi8(v, shuffle));
  }
#elif defined(__SSE2__)
  const bool swap_bytes = endian != xenos::Endian::k16in32;
  const bool swap_halves = endian != xenos::Endian::k8in16;
  for (; i + 16 <= size; i += 16) {
    __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + i));
    if (swap_bytes) {
      v = _mm_or_si128(_mm_slli_epi16(v, 8), _mm_srli_epi16(v, 8));
    }
    if (swap_halves) {
      v = _mm_shufflehi_epi16(_mm_shufflelo_epi16(v, _MM_SHUFFLE(2, 3, 0, 1)),
                              _MM_SHUFFLE(2, 3, 0, 1));
    }
    _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), v);
  }
#elif defined(__aarch64__)
  switch (endian) {
    case xenos::Endian::k8in16:
      for (; i + 16 <= size; i += 16) {
        vst1q_u8(dst + i, vrev16q_u8(vld1q_u8(src + i)));
      }
      break;
    case xenos::Endian::k8in32:
      for (; i + 16 <= size; i += 16) {
        vst1q_u8(dst + i, vrev32q_u8(vld1q_u8(src + i)));
      }
      break;
    default:
      for (; i + 16 <= size; i += 16) {
        vst1q_u8(dst + i, vreinterpretq_u8_u16(vrev32q_u16(vreinterpretq_u16_u8(vld1q_u8(src + i)))));
      }
      break;
  }
#endif
  // The tail as SwapEndian's (i is a multiple of 16, so of its units); bytes
  // after the last whole unit copied as they are.
  switch (endian) {
    case xenos::Endian::k8in16:
      for (; i + 2 <= size; i += 2) {
        dst[i] = src[i + 1];
        dst[i + 1] = src[i];
      }
      break;
    case xenos::Endian::k8in32:
      for (; i + 4 <= size; i += 4) {
        dst[i] = src[i + 3];
        dst[i + 1] = src[i + 2];
        dst[i + 2] = src[i + 1];
        dst[i + 3] = src[i];
      }
      break;
    default:
      for (; i + 4 <= size; i += 4) {
        dst[i] = src[i + 2];
        dst[i + 1] = src[i + 3];
        dst[i + 2] = src[i];
        dst[i + 3] = src[i + 1];
      }
      break;
  }
  for (; i < size; i++) {
    dst[i] = src[i];
  }
}

// 4444 texels (16 bits, swapped by `endian` first) expanded to 8888: each
// nibble n, from the lowest, becomes the byte n * 17 (n | n << 4). Reads
// `texels` * 2 bytes of src, writes `texels` * 4 bytes of dst (only written).
void Expand4444To8888(const uint8_t* src, uint8_t* dst, size_t texels, xenos::Endian endian) {
  size_t i = 0;
#if defined(__SSE2__)
  // One expansion for compat and main: bytes split into low and high
  // nibbles, interleaved (a texel's four nibbles in channel order), then
  // x | x << 4 (16-bit shifts carry nothing across bytes: each is <= 15).
  const __m128i nibble = _mm_set1_epi8(0x0F);
#if defined(__SSSE3__)
  bool swap = true;
  __m128i shuffle = _mm_setzero_si128();
  switch (endian) {
    case xenos::Endian::k8in16:
      shuffle = _mm_setr_epi8(1, 0, 3, 2, 5, 4, 7, 6, 9, 8, 11, 10, 13, 12, 15, 14);
      break;
    case xenos::Endian::k8in32:
      shuffle = _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
      break;
    case xenos::Endian::k16in32:
      shuffle = _mm_setr_epi8(2, 3, 0, 1, 6, 7, 4, 5, 10, 11, 8, 9, 14, 15, 12, 13);
      break;
    default:
      swap = false;
      break;
  }
#else
  const bool swap_bytes = endian == xenos::Endian::k8in16 || endian == xenos::Endian::k8in32;
  const bool swap_halves = endian == xenos::Endian::k8in32 || endian == xenos::Endian::k16in32;
#endif
  for (; i + 8 <= texels; i += 8) {
    __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + 2 * i));
#if defined(__SSSE3__)
    if (swap) {
      v = _mm_shuffle_epi8(v, shuffle);
    }
#else
    if (swap_bytes) {
      v = _mm_or_si128(_mm_slli_epi16(v, 8), _mm_srli_epi16(v, 8));
    }
    if (swap_halves) {
      v = _mm_shufflehi_epi16(_mm_shufflelo_epi16(v, _MM_SHUFFLE(2, 3, 0, 1)),
                              _MM_SHUFFLE(2, 3, 0, 1));
    }
#endif
    __m128i lo = _mm_and_si128(v, nibble);
    __m128i hi = _mm_and_si128(_mm_srli_epi16(v, 4), nibble);
    __m128i a = _mm_unpacklo_epi8(lo, hi);
    __m128i b = _mm_unpackhi_epi8(lo, hi);
    a = _mm_or_si128(a, _mm_slli_epi16(a, 4));
    b = _mm_or_si128(b, _mm_slli_epi16(b, 4));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + 4 * i), a);
    _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + 4 * i + 16), b);
  }
#elif defined(__aarch64__)
  const uint8x16_t nibble = vdupq_n_u8(0x0F);
  for (; i + 8 <= texels; i += 8) {
    uint8x16_t v = vld1q_u8(src + 2 * i);
    switch (endian) {
      case xenos::Endian::k8in16:
        v = vrev16q_u8(v);
        break;
      case xenos::Endian::k8in32:
        v = vrev32q_u8(v);
        break;
      case xenos::Endian::k16in32:
        v = vreinterpretq_u8_u16(vrev32q_u16(vreinterpretq_u16_u8(v)));
        break;
      default:
        break;
    }
    uint8x16x2_t z = vzipq_u8(vandq_u8(v, nibble), vshrq_n_u8(v, 4));
    vst1q_u8(dst + 4 * i, vsliq_n_u8(z.val[0], z.val[0], 4));
    vst1q_u8(dst + 4 * i + 16, vsliq_n_u8(z.val[1], z.val[1], 4));
  }
#endif
  // The tail (under 8 texels; all of them without SIMD), 8 texels at a time:
  // swapped in a small buffer as SwapEndian swaps the row (2 * i is a
  // multiple of 16, so of its units), then expanded.
  while (i < texels) {
    uint8_t tail[16];
    size_t count = std::min<size_t>(texels - i, 8);
    std::memcpy(tail, src + 2 * i, 2 * count);
    SwapEndian(tail, 2 * count, endian);
    for (size_t t = 0; t < count; i++, t++) {
      uint16_t v;
      std::memcpy(&v, tail + 2 * t, 2);
      for (uint32_t c = 0; c < 4; c++) {
        dst[4 * i + c] = uint8_t(((v >> (4 * c)) & 0xF) * 17);
      }
    }
  }
}

// A row of a tiled level, gathered: blocks [x, x + count) of row y. The
// tiled layout keeps runs of 16 bytes contiguous (8 for 1-byte blocks: the
// micro tile's 8 columns), aligned in x, so whole runs are copied at once
// rather than block by block.
//
// The memory textures are read from: the game's physical memory, or a file's
// data (ConvertXprFile); `base` is where address 0 would be.
struct TexelMemory {
  const uint8_t* base;
  uint32_t size;
};
TexelMemory PhysicalTexels() {
  return {PhysicalHostAddress(0), kPhysicalMemorySize};
}
void GatherTiledRow(const TexelMemory& memory, uint8_t* out, uint32_t layer_address, uint32_t x,
                    uint32_t y, uint32_t count, uint32_t pitch_blocks,
                    uint32_t bytes_per_block_log2) {
  uint32_t run_blocks_log2 = bytes_per_block_log2 ? 4 - std::min(bytes_per_block_log2, 4u) : 3;
  uint32_t run_blocks = 1u << run_blocks_log2;
  uint32_t end = x + count;
  while (x < end) {
    uint32_t address =
        layer_address + TiledOffset2D(x, y, pitch_blocks, bytes_per_block_log2);
    uint32_t n = std::min(run_blocks - (x & (run_blocks - 1)), end - x);
    uint32_t bytes = n << bytes_per_block_log2;
    if (address + bytes <= memory.size) {
      const uint8_t* in = memory.base + address;
      if (bytes == 16) {
        std::memcpy(out, in, 16);
      } else if (bytes == 8) {
        std::memcpy(out, in, 8);
      } else {
        std::memcpy(out, in, bytes);
      }
    }
    out += bytes;
    x += n;
  }
}

// What identifies a texture's data in the fetch constant: pitch and tiling;
// format, endianness, stacking and base address; size; mip levels;
// dimension, packing and mip address. Not the swizzle, signs or sampling.
using TextureKey = std::array<uint32_t, 6>;
TextureKey KeyOf(const uint32_t fetch[6]) {
  return {fetch[0] & 0xFFC00000u, fetch[1] & 0xFFFFF4FFu, fetch[2], 0, fetch[4] & 0x3FCu,
          fetch[5] & 0xFFFFFE00u};
}

// A level's bytes in staging (one layer's), rounded up to 16.
uint32_t OutBytesPerBlock(const Format& f) {
  return f.conversion == Conversion::k4444To8888 ? 4 : f.bytes_per_block;
}
uint64_t RegionBytes(const Layout& l, const Format& f, uint32_t level) {
  const uint32_t w = DivideUp(std::max(l.width >> level, 1u), f.block_width);
  const uint32_t h = DivideUp(std::max(l.height >> level, 1u), f.block_height);
  return Align(w * h * OutBytesPerBlock(f), 16);
}

// The first guest level a texture from memory is loaded from: its base (or
// first mip) level, less those --texture_quality drops (`skip`).
uint32_t FirstLevel(const Layout& l, uint32_t skip) {
  return std::max(l.base_address ? 0u : 1u, skip);
}

// One level and layer read from `memory` into `out` (RegionBytes) as the
// backends take it: untiled, byte swapped, 4444 widened
// (unless `widen` is false: then rows of bytes_per_block blocks). `out` is only
// written, never read back (it may be write-combined staging). `row` holds a
// tiled row's gathered bytes. Any thread.
void ConvertRegion(const TexelMemory& memory, const Layout& l, const Format& f, xenos::Endian endian,
                   uint32_t level, uint32_t layer, uint8_t* out, std::vector<uint8_t>& row,
                   bool widen = true) {
  const Placement p = Place(l, f, level);
  const uint32_t width_blocks = DivideUp(std::max(l.width >> level, 1u), f.block_width);
  const uint32_t height_blocks = DivideUp(std::max(l.height >> level, 1u), f.block_height);
  const uint32_t row_bytes = width_blocks * f.bytes_per_block;
  const uint32_t out_row_bytes = width_blocks * (widen ? OutBytesPerBlock(f) : f.bytes_per_block);
  const uint32_t bytes_per_block_log2 = std::countr_zero(f.bytes_per_block);
  const uint32_t layer_address = p.address + layer * p.layer_stride;
  if (l.tiled && row.size() < row_bytes) {
    row.resize(row_bytes);
  }
  for (uint32_t y = 0; y < height_blocks; y++) {
    // Untiled rows straight from physical memory, tiled ones gathered into
    // `row` first.
    uint8_t* out_row = out + size_t(y) * out_row_bytes;
    const uint8_t* in;
    if (l.tiled) {
      GatherTiledRow(memory, row.data(), layer_address, p.x, y + p.y, width_blocks, p.pitch_blocks,
                     bytes_per_block_log2);
      in = row.data();
    } else {
      const uint32_t address =
          layer_address + (y + p.y) * p.row_pitch_bytes + p.x * f.bytes_per_block;
      if (address + row_bytes > memory.size) {
        // Past the memory: nothing read, the row left zero.
        std::memset(out_row, 0, out_row_bytes);
        continue;
      }
      in = memory.base + address;
    }
    if (widen && f.conversion == Conversion::k4444To8888) {
      Expand4444To8888(in, out_row, width_blocks, endian);
    } else {
      SwapEndianCopy(in, out_row, row_bytes, endian);
    }
  }
}

// A level's layer in a converted XPR file (ConvertXprFile): its bytes, with no
// padding, and where it starts (the base level at the base address, the mips
// one after the other from the mip address).
uint32_t ConvertedBytes(const Layout& l, const Format& f, uint32_t level) {
  return DivideUp(std::max(l.width >> level, 1u), f.block_width) *
         DivideUp(std::max(l.height >> level, 1u), f.block_height) * f.bytes_per_block;
}
uint32_t ConvertedAddress(const Layout& l, const Format& f, uint32_t level, uint32_t layer) {
  uint32_t address = level == 0 ? l.base_address : l.mip_address;
  for (uint32_t m = 1; m < level; m++) {
    address += ConvertedBytes(l, f, m) * l.layers;
  }
  return address + layer * ConvertedBytes(l, f, level);
}

// An XPR file's texture converted on the thread that loaded the file
// (--xpr_convert_on_load): every level from FirstLevel up, each layer by
// layer, RegionBytes each, as Upload stages them. Freed once uploaded.
std::atomic<uint64_t> g_converted_bytes{0};  // held by all of them now
// No more than this held at once: a race's start loads far more than an area
// of the course (4-6 MB), behind a loading screen; past it the render thread
// converts as it uploads.
constexpr uint64_t kMaxConvertedBytes = 32u << 20;
class ConvertedTexture {
 public:
  explicit ConvertedTexture(uint64_t size)
      : data_(std::make_unique_for_overwrite<uint8_t[]>(size)), size_(size) {
    g_converted_bytes.fetch_add(size_, std::memory_order_relaxed);
  }
  ~ConvertedTexture() { g_converted_bytes.fetch_sub(size_, std::memory_order_relaxed); }
  ConvertedTexture(const ConvertedTexture&) = delete;
  ConvertedTexture& operator=(const ConvertedTexture&) = delete;
  uint8_t* data() const { return data_.get(); }

 private:
  std::unique_ptr<uint8_t[]> data_;
  uint64_t size_;
};
using ConvertedTextures = std::map<TextureKey, std::unique_ptr<ConvertedTexture>>;

// The loading thread's: `fetches` with the GPU's addresses.
ConvertedTextures ConvertXpr(const std::vector<std::array<uint32_t, 6>>& fetches) {
  ConvertedTextures converted;
  std::vector<uint8_t> row;
  const auto start = std::chrono::steady_clock::now();
  uint64_t bytes = 0;
  for (const auto& fetch : fetches) {
    const xenos::xe_gpu_texture_fetch_t words = ToFetch(fetch.data());
    Layout l;
    Format f;
    if (words.type != xenos::FetchConstantType::kTexture || !GetLayout(words, l) ||
        !GetFormat(words.format, f)) {
      continue;
    }
    std::unique_ptr<ConvertedTexture>& texture = converted[KeyOf(fetch.data())];
    if (texture) {
      continue;  // two records with the same words
    }
    const uint32_t first = FirstLevel(l, QualitySkip(l, f));
    uint64_t size = 0;
    for (uint32_t level = first; level <= l.max_level; level++) {
      size += RegionBytes(l, f, level) * l.layers;
    }
    if (g_converted_bytes.load(std::memory_order_relaxed) + size > kMaxConvertedBytes) {
      converted.erase(KeyOf(fetch.data()));
      break;
    }
    texture = std::make_unique<ConvertedTexture>(size);
    uint8_t* out = texture->data();
    for (uint32_t level = first; level <= l.max_level; level++) {
      for (uint32_t layer = 0; layer < l.layers; layer++) {
        ConvertRegion(PhysicalTexels(), l, f, words.endianness, level, layer, out, row);
        out += RegionBytes(l, f, level);
      }
    }
    bytes += size;
  }
  if (debug::SlowFrames_On()) {
    ITC_LOG_INFO("XPR textures converted on the loading thread: {} of {} ({:.2f} MB) in {:.2f} ms",
                 converted.size(), fetches.size(), bytes / 1048576.0,
                 std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                     .count());
  }
  return converted;
}

// Textures with the same contents share one image (State::Shared): on
// Direct3D 9 only, where making one costs the most and none move into texture
// arrays. Set by Init.
std::atomic<bool> g_share_textures{false};

// An XPR file's textures' contents' hashes by key. The asset cache's files hold
// them (ConvertXprFile); this hashes those ConvertXpr converted instead, on the
// loading thread, every level: `fetches` with the GPU's addresses.
using Fingerprints = std::map<TextureKey, uint64_t>;
Fingerprints FingerprintsOf(const std::vector<std::array<uint32_t, 6>>& fetches,
                            const ConvertedTextures& converted) {
  Fingerprints prints;
  for (const auto& fetch : fetches) {
    const xenos::xe_gpu_texture_fetch_t words = ToFetch(fetch.data());
    Layout l;
    Format f;
    if (words.type != xenos::FetchConstantType::kTexture || !GetLayout(words, l) ||
        !GetFormat(words.format, f) || !l.base_address) {
      continue;
    }
    const TextureKey key = KeyOf(fetch.data());
    if (auto c = converted.find(key); c != converted.end() && c->second) {
      uint64_t hash = 0;
      const uint8_t* in = c->second->data();
      for (uint32_t level = FirstLevel(l, QualitySkip(l, f)); level <= l.max_level; level++) {
        const size_t used = size_t(DivideUp(std::max(l.width >> level, 1u), f.block_width)) *
                            DivideUp(std::max(l.height >> level, 1u), f.block_height) *
                            OutBytesPerBlock(f);
        for (uint32_t layer = 0; layer < l.layers; layer++) {
          hash = base::Hash64(in, used, hash);  // (not the padding, never written)
          in += RegionBytes(l, f, level);
        }
      }
      prints[key] = hash ? hash : 1;  // 0: none
    }
  }
  return prints;
}

// XPR files loaded and released (TextureCache_XprLoaded, _XprReleased),
// from the threads that load them, for the render thread's frame start.
struct XprEvent {
  bool loaded;
  uint32_t data, size;
  std::vector<std::array<uint32_t, 6>> fetches;  // with the GPU's addresses
  ConvertedTextures converted;
  bool ready;  // its data holds the textures converted (ConvertXprFile)
  Fingerprints fingerprints;  // with g_share_textures
};
std::mutex g_xpr_mutex;
// (A deque: MSVC's vector copies as it grows, which these can't be.)
std::deque<XprEvent> g_xpr_events;
// Whether a file loaded since the frame began (its event not taken yet) holds
// `key`'s texture converted already (ConvertXprFile): a draw can ask for one
// as soon as the loading thread has said it's there.
bool LoadedReady(const TextureKey& key) {
  std::lock_guard lock(g_xpr_mutex);
  for (auto e = g_xpr_events.rbegin(); e != g_xpr_events.rend(); ++e) {
    if (e->loaded && std::any_of(e->fetches.begin(), e->fetches.end(), [&](const auto& fetch) {
          return KeyOf(fetch.data()) == key;
        })) {
      return e->ready;
    }
  }
  return false;
}

// GetView's answers by what it's asked: the fetch constant's 6 words and
// the view type.
// An entry holds while its generation is current; nearly every call
// repeats an earlier one ("Texture binding" in docs/archived_docs/native-renderer.md).
//
// The key is two 16-byte halves built in registers. Assembled on the stack
// from the words (stores of 16, 8 and 4 bytes) and read back with 16-byte
// loads, it cost most of the lookup: a load spanning several stores waits
// for them to be written (store forwarding fails).
class BindingTable {
 public:
  struct Key {
#if defined(__aarch64__)
    uint32x4_t low, high;  // words 0-3; words 4-5, the extra word and 0

    Key(const uint32_t words[6], uint32_t extra)
        : low(vld1q_u32(words)), high(uint32x4_t{words[4], words[5], extra, 0}) {}
    Key() : low(vdupq_n_u32(0)), high(vdupq_n_u32(0)) {}
    bool operator==(const Key& other) const {
      return vmaxvq_u32(vorrq_u32(veorq_u32(low, other.low), veorq_u32(high, other.high))) == 0;
    }
#else
    __m128i low, high;  // words 0-3; words 4-5, the extra word and 0

    Key(const uint32_t words[6], uint32_t extra)
        : low(_mm_loadu_si128(reinterpret_cast<const __m128i*>(words))),
          high(_mm_unpacklo_epi64(
              _mm_loadl_epi64(reinterpret_cast<const __m128i*>(words + 4)),
              _mm_cvtsi32_si128(int(extra)))) {}
    Key() : low(_mm_setzero_si128()), high(_mm_setzero_si128()) {}
    bool operator==(const Key& other) const {
      __m128i differ = _mm_or_si128(_mm_xor_si128(low, other.low), _mm_xor_si128(high, other.high));
      return _mm_movemask_epi8(_mm_cmpeq_epi8(differ, _mm_setzero_si128())) == 0xFFFF;
    }
#endif
  };
  struct Entry {
    Key key;
    bool used;
    uint64_t value;       // the handle
    uint64_t generation;  // UINT64_MAX: not to be kept
  };

  // The key's entry, added unfilled (generation UINT64_MAX) if new. Valid
  // until the next call.
  Entry& Find(const Key& key) {
    if (used_ * 2 >= entries_.size()) {
      Grow();
    }
    size_t mask = entries_.size() - 1;
    for (size_t i = HashOf(key) & mask;; i = (i + 1) & mask) {
      Entry& e = entries_[i];
      if (!e.used) {
        e = {key, true, 0, UINT64_MAX};
        used_++;
        return e;
      }
      if (e.key == key) {
        return e;
      }
    }
  }

 private:
  static size_t HashOf(const Key& key) {
#if defined(__aarch64__)
    uint64_t words[4] = {vgetq_lane_u64(vreinterpretq_u64_u32(key.low), 0),
                         vgetq_lane_u64(vreinterpretq_u64_u32(key.low), 1),
                         vgetq_lane_u64(vreinterpretq_u64_u32(key.high), 0),
                         vgetq_lane_u64(vreinterpretq_u64_u32(key.high), 1)};
#else
    uint64_t words[4] = {uint64_t(_mm_cvtsi128_si64(key.low)),
                         uint64_t(_mm_cvtsi128_si64(_mm_unpackhi_epi64(key.low, key.low))),
                         uint64_t(_mm_cvtsi128_si64(key.high)),
                         uint64_t(_mm_cvtsi128_si64(_mm_unpackhi_epi64(key.high, key.high)))};
#endif
    uint64_t h = 0;
    for (uint64_t word : words) {
      h = (h ^ word) * 0x9E3779B97F4A7C15ull;
    }
    // Multiplying carries bits only upward, and the address is in the high
    // half of a word: mixed down (MurmurHash3's finalizer), or the index
    // (the low bits) hardly depended on it (6-10 probes a lookup, not ~1).
    h ^= h >> 33;
    h *= 0xFF51AFD7ED558CCDull;
    h ^= h >> 33;
    h *= 0xC4CEB9FE1A85EC53ull;
    h ^= h >> 33;
    return size_t(h);
  }
  void Grow() {
    std::vector<Entry> old = std::move(entries_);
    entries_.assign(std::max<size_t>(old.size() * 2, 4096), Entry{});
    size_t mask = entries_.size() - 1;
    for (const Entry& e : old) {
      if (!e.used) {
        continue;
      }
      size_t i = HashOf(e.key) & mask;
      while (entries_[i].used) {
        i = (i + 1) & mask;
      }
      entries_[i] = e;
    }
  }
  std::vector<Entry> entries_;
  size_t used_ = 0;
};

}  // namespace

struct TextureCache::State {
  // XPR files' data blocks (by physical address): their textures, uploaded
  // at a frame's start; once all are on the GPU, the block's pages are
  // given back (`dropped`).
  struct Xpr {
    uint32_t size = 0;
    std::vector<std::array<uint32_t, 6>> fetches;
    bool dropped = false;
    uint32_t frames_waited = 0;
    // Those the loading thread converted and Upload hasn't taken yet.
    ConvertedTextures converted;
    // From the asset cache: its data holds its textures converted already
    // (ConvertXprFile), until its pages are given back.
    bool ready = false;
    Fingerprints fingerprints;
    bool Has(const TextureKey& key) const {
      return std::any_of(fetches.begin(), fetches.end(),
                         [&](const auto& fetch) { return KeyOf(fetch.data()) == key; });
    }
  };
  std::map<uint32_t, Xpr> xprs;
  // Events taken before the frame's writes are (BeginFrame), so the copy of
  // its data each load made is among those writes or earlier ones.
  std::deque<XprEvent> xpr_events;
  uint64_t xpr_dropped_bytes = 0;
  uint32_t logged_dropped_misses = 0;
  uint32_t logged_dropped_writes = 0;
  uint64_t released_by_writes = 0;
  // An XPR released (or its memory written over): its textures leave (their
  // data is gone or about to be).
  void ReleaseXpr(std::map<uint32_t, Xpr>::iterator it) {
    for (const auto& fetch : it->second.fetches) {
      auto t = textures.find(KeyOf(fetch.data()));
      if (t == textures.end() || !t->second.kept) {
        continue;
      }
      t->second.kept = false;
      t->second.changed = true;  // so RetireOverwritten takes it for what replaces it
      RetireOverwritten(t->second);
    }
    if (it->second.dropped) {
      xpr_dropped_bytes -= it->second.size;
    }
    xprs.erase(it);
  }
  // The XPR whose data `address` is in, null for none.
  Xpr* XprAt(uint32_t address) {
    auto it = xprs.upper_bound(address);
    if (it == xprs.begin()) {
      return nullptr;
    }
    --it;
    return address - it->first < it->second.size ? &it->second : nullptr;
  }
  // The XPR whose converted textures hold `key`'s, its data at `address`; null
  // for none.
  Xpr* ConvertedAt(uint32_t address, const TextureKey& key) {
    Xpr* x = XprAt(address);
    return x && x->converted.contains(key) ? x : nullptr;
  }
  // Memory written: XPRs' textures converted from it aren't what it holds.
  void DropConverted(uint32_t start, uint32_t end) {
    for (auto it = xprs.lower_bound(end); it != xprs.begin();) {
      --it;
      if (it->first + it->second.size <= start) {
        break;  // XPRs' data don't overlap
      }
      it->second.converted.clear();
      it->second.fingerprints.clear();
      if (it->second.ready && !it->second.dropped) {
        // What it held can't be read as the game's own layout: its memory is
        // another's now.
        const auto gone = it++;
        ReleaseXpr(gone);
        stats.marked++;
      }
    }
  }
  bool InDroppedXpr(uint32_t start, uint32_t end) const {
    auto it = xprs.upper_bound(start);
    if (it == xprs.begin()) {
      return false;
    }
    --it;
    return it->second.dropped && start < it->first + it->second.size && end > it->first;
  }
  uint64_t mismatched_total = 0;
  gpu::Backend* backend = nullptr;

  struct Frame {
    gpu::Buffer* staging_object = nullptr;
    uint8_t* staging_mapped = nullptr;
  };
  std::vector<Frame> frames;
  uint32_t frame = 0;
  uint64_t frame_number = 0;
  uint64_t staging_used = 0;
  uint64_t staging_size = 0;  // a frame's (StagingSize)
  uint64_t largest_needed = 0;  // the largest texture's bytes in staging so far
  // Staging buffers of their own for texture levels bigger than a frame's
  // staging (Upload), with the frame they were used in: destroyed once it's
  // done.
  std::vector<std::pair<uint64_t, gpu::Buffer*>> own_staging;

  // An image textures with the same contents share (g_share_textures), with its
  // views; kept once nothing uses it, up to --share_textures_unused_mb, the
  // longest unused going first (EvictShared).
  // The key: the contents' hash (FingerprintsOf), the image's size and layers,
  // its levels, type and format.
  using ShareKey = std::array<uint64_t, 3>;
  struct Shared {
    ShareKey key{};
    gpu::Image* object = nullptr;
    uint64_t memory_size = 0;
    uint32_t users = 0;
    uint64_t unused_since = 0;  // the frame
    bool loaded = false;        // all its data uploaded
    std::unordered_map<uint32_t, gpu::View*, base::IntHash> views;  // by swizzle
  };
  std::map<ShareKey, Shared> shared;
  std::deque<std::pair<uint64_t, ShareKey>> unused;  // by unused_since; some used again
  uint64_t unused_bytes = 0;
  // An image left by a texture still held: answers and last sets hold its views.
  bool views_moved = false;

  struct Texture {
    TextureKey key{};
    // Whose image `object` is, null for its own.
    Shared* shared = nullptr;
    Layout layout{};
    Format format{};
    xenos::Endian endian = xenos::Endian::kNone;
    // Its own image; none while it lives in a texture array's layer (`home`,
    // MoveIntoLayer: drawn from there, its own image let go).
    gpu::Image* object = nullptr;
    gpu::Image* home = nullptr;
    uint32_t home_layer = 0;
    uint64_t memory_size = 0;
    // With --log_gpu_memory: the second (State::now_s) it was last looked up
    // (with --native_renderer_cache_texture_bindings=false, last drawn).
    uint32_t last_drawn_s = 0;
    uint32_t levels = 0;
    // Top mip levels left out by --texture_quality (QualitySkip): the
    // image's level 0 is the guest's level `skip`. `layout` stays the
    // guest's.
    uint32_t skip = 0;
    bool loaded = false;
    bool sent = false;  // gpu::Backend::SendImage called (ProcessXprs)
    // Moves with each upload (ImageInfo's serial).
    uint64_t serial = 0;
    // An XPR file's texture whose data's pages were given back once it was
    // on the GPU (docs/archived_docs/pc-renderer.md, step 2b): kept through race ends,
    // retired when the XPR is released.
    bool kept = false;
    // The library's memcpy wrote its memory since it was loaded: reload.
    bool changed = false;
    // memcpy's writes into its memory so far (MarkWritten), and those when a
    // load split over frames started: one since starts it again.
    uint64_t writes = 0, split_writes = 0;
    // A load split over frames (bigger than a frame's staging, Upload): the
    // guest level + 1 and the layer it goes on from (0: none going on).
    uint32_t split_level = 0, split_layer = 0;
    // Its last load's bytes in staging (MoveIntoLayer leaves out split ones).
    uint64_t staging_bytes = 0;
    // With verify_every_frame_: its memory's hash when loaded or last
    // checked, and when that was.
    uint64_t hash = 0;
    uint64_t verified_frame = 0;
    uint64_t loaded_frame = 0;
    // The guest memory it's read from: base and mips (address, size).
    std::array<std::pair<uint32_t, uint32_t>, 2> ranges{};
    std::unordered_map<uint32_t, gpu::View*, base::IntHash> views;  // by swizzle
    // A resolve destination: drawn into, never loaded.
    bool resolved = false;
    uint32_t guest_format = 0;
    uint32_t host_width = 0, host_height = 0;  // the image's (scaled)
    float scale = 1.0f;
    // A resolve destination holding a pass's image (HandOver): its format
    // (format.format is the image's), and what readers apply.
    bool handed = false;
    gpu::Format native_format = gpu::Format::kUndefined;
    bool normalized = false;  // the guest's format is 0-1 (ResolveDestination)
    bool swap_red_blue = false;
    float reader_scale = 0.0f;
    bool copied = false;  // a resolve copied into it (never handed images then)
    // A handed depth image: its views take the depth alone.
    bool depth = false;
    // A resolve destination's last resolve (GetResolveDestination).
    std::chrono::steady_clock::time_point last_resolved{};
  };
  std::map<TextureKey, Texture> textures;
  // Textures living in a texture array's layer (Texture::home), by the
  // array's image and the layer.
  std::map<std::pair<gpu::Image*, uint32_t>, TextureKey> homes;
  uint64_t layer_leaves = 0;  // copied back out of a layer (TakeLayerLeaves)
  // Loaded textures' ranges by start address (with the longest range's
  // size, to find those overlapping a write), and memcpy's writes taken
  // this frame.
  std::multimap<uint32_t, std::pair<uint32_t, Texture*>> by_address;
  uint32_t longest_range = 0;
  std::vector<std::pair<uint32_t, uint32_t>> new_writes;
  void MarkWritten();
  // Resolve destinations by base address (page) and the scale they're
  // drawn at (ResolveKey): one image per scale, for an address resolved
  // into from targets of different scales (the menus' frame and the race's
  // 3D view share one); draws sample the one written last (`current`).
  std::unordered_map<uint64_t, Texture, base::IntHash> resolved;
  std::unordered_map<uint32_t, Texture*, base::IntHash> current;
  static uint64_t ResolveKey(uint32_t page, float scale) {
    return uint64_t(std::bit_cast<uint32_t>(scale)) << 32 | page;
  }
  // By SamplerFor's key; hashed with one multiply, mixed down (the standard
  // library's on Windows hashes a byte at a time).
  struct SamplerKeyHash {
    size_t operator()(uint64_t key) const noexcept {
      const uint64_t h = key * 0x9E3779B97F4A7C15ull;
      return size_t(h ^ (h >> 32));
    }
  };
  std::unordered_map<uint64_t, gpu::Sampler*, SamplerKeyHash> samplers;
  // GetSampler's last answer for each stage sampler's state, with the fetch
  // words and base_level_only_ it came from: a
  // texture set rebuilt (a draw changing shaders, ~40% of them) asks again
  // for samplers mostly as before, and each answer had worked out the
  // texture's layout and hashed a description. Samplers are never
  // destroyed.
  struct LastSampler {
    const render::SamplerState* slot = nullptr;
    render::SamplerState state;
    uint32_t fetch[6] = {};
    bool base_level_only = false;
    gpu::Sampler* sampler = nullptr;
  };
  std::array<LastSampler, 32> last_samplers{};
  BindingTable view_answers;
  // Each fetch constant's last answer from them (a copy of the entry, so
  // with its generation: an answer not kept never matches).
  static std::array<BindingTable::Entry, 32> Unfilled() {
    std::array<BindingTable::Entry, 32> entries{};
    for (BindingTable::Entry& e : entries) {
      e.generation = UINT64_MAX;
    }
    return entries;
  }
  std::array<BindingTable::Entry, 32> last_views = Unfilled();
  Stats stats;

  // --native_renderer_log_texture_writes: who wrote textures' memory.
  struct WriteStats {
    uint64_t first = 0, first_bytes = 0, covered = 0, partly = 0, uncovered = 0,
             uncovered_bytes = 0;
    std::map<uint32_t, uint64_t> first_callers;
    // Textures changed without a recorded write (found by verify_every_frame_):
    // address: changes, and a description.
    std::map<uint32_t, std::pair<uint64_t, std::string>> unrecorded_by;
  } writes;
  // Textures changed without a recorded write: their memory when last
  // checked, to log which bytes changed.
  std::unordered_map<uint32_t, std::vector<uint8_t>> write_snapshots;

  // Textures freed after a race: destroyed once the frames that may still
  // use them are done (RetireLoaded, DestroyRetired).
  struct Retired {
    uint64_t frame_number;
    gpu_memory::Kind kind;
    // Destroyed by the backend (with its own views; `views` holds only the
    // cache's).
    gpu::Image* object;
    uint64_t memory_size;
    std::vector<gpu::View*> views;
  };
  std::vector<Retired> retired;
  // A handed image's views for sampling (a pass's image a resolve
  // destination draws from, HandOver), kept with the image by their
  // description and destroyed with it (DestroyRetired destroys every image
  // the cache lets go of; Passes destroys none): the images go back and forth
  // between the passes and the destinations, ~19 hand-overs a frame in a
  // race, each of which had made new views and destroyed the old ones (and
  // so every texture set kept, by the views' handles).
  struct ImageView {
    gpu::ViewDesc desc;
    gpu::View* view;
  };
  std::unordered_map<gpu::Image*, std::vector<ImageView>> image_views;
  void Retire(const Texture& t);
  void RetireOverwritten(const Texture& t);
  void RetireResolveDestination(uint64_t key);
  void RetireMovedResolveDestinations(const Texture& t);
  static std::pair<uint32_t, uint32_t> ResolveRange(const Texture& t);
  void RetireLoaded();
  void DestroyRetired();
  // Retires the resolve destinations in the physical blocks freed since the
  // last frame start, but those resolved into since the free (the memory
  // given again and resolved into before this frame); returns how many.
  // Left held, a texture the game later loads into the memory was drawn
  // with the old image (a race's 3D view in the parking area's dialog
  // buttons).
  size_t RetireFreedResolveDestinations();
  // Logs lookups a resolve destination answered with another format or size
  // than the fetch's (once each, up to 200 lines).
  void LogResolvedLookup(const xenos::xe_gpu_texture_fetch_t& fetch, const Texture& t);
  std::unordered_set<uint64_t> logged_resolved_lookups;

  // --log_gpu_memory: seconds since the cache started (set each frame), and
  // what new textures overlapped (NoteOverlaps), logged every 5 s
  // (LogAges).
  bool log_memory = false;
  std::chrono::steady_clock::time_point start_time = std::chrono::steady_clock::now();
  uint32_t now_s = 0, logged_s = 0;
  struct Overlaps {
    uint64_t created = 0, overlapping = 0, old = 0, old_changed = 0, old_bytes = 0;
    uint64_t freed = 0, freed_bytes = 0;
  } overlaps;
  void NoteOverlaps(const Texture& t);
  void LogAges();
  uint32_t write_lines = 200;
  std::chrono::steady_clock::time_point writes_logged = std::chrono::steady_clock::now();
  void LogFirstLoad(const Texture& t);
  void LogUnrecordedChange(const Texture& t);
  void LogWriteSummary();

  bool CreateTexture(Texture& texture);
  // The key of a texture's contents, for those in an XPR whose data is as it
  // was loaded; nothing for others.
  std::optional<ShareKey> ShareKeyOf(const Texture& texture) const;
  void UseShared(Texture& texture, Shared& image);
  // One texture fewer uses it.
  void LeaveShared(Shared& image);
  void DestroyShared(std::map<ShareKey, Shared>::iterator it);
  void EvictShared();
  // A texture to load (or load again): given the image that holds its contents
  // already, if there's one. True when nothing is left to load.
  bool FindShared(Texture& texture);
  // A texture from memory's own image's description (its size after
  // --texture_quality's skip).
  static gpu::ImageDesc OwnImageDesc(const Texture& texture);
  // Its views retired (the image they view changes).
  void RetireViews(Texture& texture);
  // A texture living in a layer given its own image again: a copy of the
  // layer (outside a render pass), or (copy false) an image to upload into.
  bool LeaveHome(Texture& texture, bool copy);
  uint64_t Hash(const Texture& texture) const;
  gpu::View* GetSwizzledView(Texture& texture, uint32_t swizzle, gpu::ImageType natural);
  uint64_t upload_serial = 0;
  // Upload's buffers, kept across uploads: the copies for the backend and a
  // tiled row's gathered bytes.
  std::vector<gpu::ImageUpload> upload_copies;
  std::vector<uint8_t> upload_row;
  bool Upload(Texture& texture);
};

std::string WriteCallers(const std::map<uint32_t, uint64_t>& callers) {
  std::string text;
  for (auto& [caller, count] : callers) {
    text += std::format(" {:08X}={}", caller, count);
  }
  return text.empty() ? " none" : text;
}

// A texture loaded for the first time: what the library's memcpy wrote
// into its memory.
void TextureCache::State::LogFirstLoad(const Texture& t) {
  uint64_t size = 0, bytes = 0;
  uint32_t first_caller = 0;
  for (const auto& [address, range_size] : t.ranges) {
    if (!range_size) {
      continue;
    }
    Buffers_Coverage c = Buffers_CoverageOf(address, range_size);
    size += range_size;
    bytes += c.bytes;
    if (c.bytes && !first_caller) {
      first_caller = c.first_caller;
    }
  }
  uint32_t address = t.layout.base_address ? t.layout.base_address : t.layout.mip_address;
  WriteStats& w = writes;
  w.first++;
  w.first_bytes += size;
  if (bytes >= size) {
    w.covered++;
  } else if (bytes) {
    w.partly++;
  } else {
    w.uncovered++;
    w.uncovered_bytes += size;
  }
  if (bytes) {
    w.first_callers[first_caller]++;
  }
  if (bytes < size && write_lines) {
    write_lines--;
    ITC_LOG_INFO("native renderer: texture writes: {:08X} ({}x{}, {} bytes) first loaded with "
                 "{} bytes written by memcpy{}",
                 address, t.layout.width, t.layout.height, size, bytes,
                 bytes ? std::format(" (first from {:08X})", first_caller) : std::string());
  }
}

// A texture whose memory changed with no write recorded: which bytes of its
// first range changed since the last such change.
void TextureCache::State::LogUnrecordedChange(const Texture& t) {
  uint32_t address = t.layout.base_address ? t.layout.base_address : t.layout.mip_address;
  auto& [count, text] = writes.unrecorded_by[address];
  if (!count++) {
    text = std::format("{}x{} format {} levels {}-{}", t.layout.width, t.layout.height,
                       int(t.format.format), t.layout.min_level, t.layout.max_level);
  }
  auto [start, range_size] = t.ranges[0].second ? t.ranges[0] : t.ranges[1];
  const uint8_t* now = PhysicalHostAddress(start);
  std::vector<uint8_t>& was = write_snapshots[address];
  if (was.size() == range_size && write_lines) {
    uint32_t first = UINT32_MAX, last = 0, changed = 0;
    for (uint32_t i = 0; i < range_size; i++) {
      if (now[i] != was[i]) {
        first = std::min(first, i);
        last = i;
        changed++;
      }
    }
    write_lines--;
    ITC_LOG_INFO("native renderer: texture writes: {:08X}: {} bytes changed, offsets {}-{}",
                 address, changed, first, last);
  }
  was.assign(now, now + range_size);
}

void TextureCache::State::LogWriteSummary() {
  auto now = std::chrono::steady_clock::now();
  if (now - writes_logged < std::chrono::seconds(5)) {
    return;
  }
  writes_logged = now;
  WriteStats& w = writes;
  ITC_LOG_INFO("native renderer: texture writes: {} first loads ({:.1f} MB): {} written wholly by "
               "memcpy, {} partly, {} not at all ({:.1f} MB); by first writer:{}",
               w.first, w.first_bytes / 1048576.0, w.covered, w.partly, w.uncovered,
               w.uncovered_bytes / 1048576.0, WriteCallers(w.first_callers));
  for (auto& [address, entry] : w.unrecorded_by) {
    ITC_LOG_INFO("native renderer: texture writes: {:08X} ({}) changed {} times without a "
                 "recorded write",
                 address, entry.second, entry.first);
  }
  w = WriteStats{};
}

gpu::ImageDesc TextureCache::State::OwnImageDesc(const Texture& t) {
  const Layout& l = t.layout;
  gpu::ImageDesc desc;
  desc.type = t.resolved ? gpu::ImageType::k2D
              : l.cube   ? gpu::ImageType::kCube
                         : gpu::ImageType::k2DArray;
  desc.format = t.format.format;
  desc.width = t.resolved ? t.host_width : std::max(l.width >> t.skip, 1u);
  desc.height = t.resolved ? t.host_height : std::max(l.height >> t.skip, 1u);
  desc.layers = l.layers;
  desc.levels = t.levels;
  desc.usage = t.resolved ? gpu::kImageSampled | gpu::kImageColorTarget | gpu::kImageCopySource
                          : gpu::kImageSampled | gpu::kImageCopyDest | gpu::kImageCopySource;
  return desc;
}

void TextureCache::State::RetireViews(Texture& t) {
  Retired r{frame_number, gpu_memory::Kind::kTexture, nullptr, 0, {}};
  for (const auto& [swizzle, view] : t.views) {
    if (view) {
      r.views.push_back(view);
    }
  }
  t.views.clear();
  if (!r.views.empty()) {
    retired.push_back(std::move(r));
  }
}

bool TextureCache::State::LeaveHome(Texture& t, bool copy) {
  gpu::Image* image = backend->CreateImage(OwnImageDesc(t));
  if (!image) {
    ITC_LOG_ERROR("native renderer: couldn't create a {}x{} texture of format {} to take it out "
                  "of its texture array's layer",
                  std::max(t.layout.width >> t.skip, 1u), std::max(t.layout.height >> t.skip, 1u),
                  int(t.format.format));
    return false;
  }
  if (copy) {
    layer_leaves++;
    backend->Use(image, gpu::Usage::kUndefined);
    backend->Use(image, gpu::Usage::kCopyDest);
    backend->Use(t.home, gpu::Usage::kCopySource);
    backend->CopyImageLayer(t.home, t.home_layer, image, 0, t.levels);
    backend->Use(t.home, gpu::Usage::kSampled);
    backend->Use(image, gpu::Usage::kSampled);
  }
  homes.erase({t.home, t.home_layer});
  t.home = nullptr;
  t.home_layer = 0;
  RetireViews(t);
  t.object = image;
  t.memory_size = backend->MemorySize(image);
  gpu_memory::Allocated(gpu_memory::Kind::kTexture, t.memory_size);
  return true;
}

std::optional<TextureCache::State::ShareKey> TextureCache::State::ShareKeyOf(
    const Texture& t) const {
  if (!g_share_textures.load(std::memory_order_relaxed) || t.resolved || !t.layout.base_address) {
    return std::nullopt;
  }
  uint64_t hash = 0;
  bool pending = false;  // loaded since the frame began (as LoadedReady)
  {
    std::lock_guard lock(g_xpr_mutex);
    for (auto e = g_xpr_events.rbegin(); e != g_xpr_events.rend() && !pending; ++e) {
      if (e->loaded && std::any_of(e->fetches.begin(), e->fetches.end(), [&](const auto& fetch) {
            return KeyOf(fetch.data()) == t.key;
          })) {
        pending = true;
        if (auto f = e->fingerprints.find(t.key); f != e->fingerprints.end()) {
          hash = f->second;
        }
      }
    }
  }
  if (!pending) {
    auto x = xprs.upper_bound(t.layout.base_address);
    if (x == xprs.begin()) {
      return std::nullopt;
    }
    --x;
    if (auto f = x->second.fingerprints.find(t.key); f != x->second.fingerprints.end()) {
      hash = f->second;
    }
  }
  if (!hash) {
    return std::nullopt;
  }
  const gpu::ImageDesc d = OwnImageDesc(t);
  return ShareKey{hash, uint64_t(d.width) | uint64_t(d.height) << 16 | uint64_t(d.layers) << 32,
                  uint64_t(d.levels) | uint64_t(d.type) << 8 | uint64_t(t.format.format) << 16};
}

void TextureCache::State::UseShared(Texture& t, Shared& image) {
  if (image.users++ == 0 && image.loaded) {
    unused_bytes -= image.memory_size;
  }
  t.shared = &image;
  t.object = image.object;
  t.memory_size = image.memory_size;
}

void TextureCache::State::LeaveShared(Shared& image) {
  if (--image.users) {
    return;
  }
  if (!image.loaded) {  // part of its data only
    DestroyShared(shared.find(image.key));
    return;
  }
  image.unused_since = frame_number;
  unused.push_back({frame_number, image.key});
  unused_bytes += image.memory_size;
}

// Once the frames that may still use it are done.
void TextureCache::State::DestroyShared(std::map<ShareKey, Shared>::iterator it) {
  Shared& image = it->second;
  Retired r{frame_number, gpu_memory::Kind::kTexture, image.object, image.memory_size, {}};
  for (const auto& [swizzle, view] : image.views) {
    if (view) {
      r.views.push_back(view);
    }
  }
  retired.push_back(std::move(r));
  shared.erase(it);
}

void TextureCache::State::EvictShared() {
  const uint64_t most = uint64_t(std::max(ITC_FLAG(share_textures_unused_mb), 0)) << 20;
  // Two a frame: destroying one takes a slow PC about 0.1 ms.
  for (uint32_t gone = 0; gone < 2 && unused_bytes > most && !unused.empty();) {
    const auto [since, key] = unused.front();
    unused.pop_front();
    auto it = shared.find(key);
    if (it == shared.end() || it->second.users || it->second.unused_since != since) {
      continue;  // used again since
    }
    unused_bytes -= it->second.memory_size;
    DestroyShared(it);
    gone++;
  }
}

bool TextureCache::State::FindShared(Texture& t) {
  const std::optional<ShareKey> key = ShareKeyOf(t);
  if (!key) {
    return false;
  }
  if (t.shared && t.shared->key == *key) {
    // Written over with what it held, or loaded meanwhile for another texture.
    t.changed = false;
    if (t.shared->loaded && !t.loaded) {
      t.loaded = true;
      t.serial = ++upload_serial;
    }
    return t.loaded;
  }
  auto it = shared.find(*key);
  if (it == shared.end() || !it->second.loaded || t.home) {
    return false;
  }
  if (t.shared) {
    LeaveShared(*t.shared);
  } else if (t.object) {
    Retire(t);
    t.views.clear();
  }
  UseShared(t, it->second);
  t.split_level = 0;
  t.changed = false;
  t.loaded = true;
  t.serial = ++upload_serial;
  views_moved = true;
  g_frame_costs.shared_textures++;
  return true;
}

bool TextureCache::State::CreateTexture(Texture& t) {
  const Layout& l = t.layout;
  t.skip = t.resolved ? 0 : QualitySkip(l, t.format);
  t.levels = t.resolved ? 1 : l.max_level + 1 - t.skip;
  const gpu::ImageDesc desc = OwnImageDesc(t);
  if (desc.format == gpu::Format::kUndefined) {
    ITC_LOG_ERROR("native renderer: texture format {} has no gpu::Format", int(t.format.format));
    return false;
  }
  const std::optional<ShareKey> share = ShareKeyOf(t);
  if (auto held = share ? shared.find(*share) : shared.end(); held != shared.end()) {
    UseShared(t, held->second);
    if (held->second.loaded) {
      t.loaded = true;
      t.loaded_frame = frame_number;
      t.serial = ++upload_serial;
      g_frame_costs.shared_textures++;
    }
  } else {
    ScopedCost cost(g_frame_costs.create_ns);
    g_frame_costs.creates++;
    t.object = backend->CreateImage(desc);
  }
  if (!t.object) {
    ITC_LOG_ERROR("native renderer: couldn't create a {}x{} texture of format {}", desc.width,
                  desc.height, int(t.format.format));
    return false;
  }
  if (!t.shared) {
    t.memory_size = backend->MemorySize(t.object);
    gpu_memory::Allocated(t.resolved ? gpu_memory::Kind::kResolved : gpu_memory::Kind::kTexture,
                          t.memory_size);
    if (share) {
      Shared& image = shared[*share];
      image.key = *share;
      image.object = t.object;
      image.memory_size = t.memory_size;
      UseShared(t, image);
    }
  }
  if (t.resolved) {
    stats.textures++;
    return true;
  }

  // The memory it's read from: the base level, and the mips up to the end of
  // the furthest one's data.
  const Layout& layout = t.layout;
  if (layout.base_address) {
    t.ranges[0] = {layout.base_address, LevelEnd(layout, t.format, 0) - layout.base_address};
  }
  if (layout.mip_address && layout.max_level) {
    uint32_t end = layout.mip_address;
    for (uint32_t level = 1; level <= layout.max_level; level++) {
      end = std::max(end, LevelEnd(layout, t.format, level));
    }
    t.ranges[1] = {layout.mip_address, end - layout.mip_address};
  }
  for (auto& [address, size] : t.ranges) {
    if (address >= kPhysicalMemorySize) {
      size = 0;
    } else {
      size = std::min(size, kPhysicalMemorySize - address);
    }
  }
  stats.textures++;
  return true;
}

uint64_t TextureCache::State::Hash(const Texture& t) const {
  ScopedCost cost(g_frame_costs.hash_ns);
  uint64_t hash = 0;
  for (const auto& [address, size] : t.ranges) {
    if (size) {
      hash = base::Hash64(PhysicalHostAddress(address), size, hash);
    }
  }
  return hash;
}

bool TextureCache::State::Upload(Texture& t) {
  const Layout& l = t.layout;
  const Format& f = t.format;
  // The levels --texture_quality drops (t.skip) aren't read: each level
  // left is still read from its own place in guest memory (Place), and goes
  // to the image's level `level - skip`.
  const uint32_t skip = t.skip;
  uint32_t first_level = FirstLevel(l, skip);
  auto region_bytes = [&](uint32_t level) { return RegionBytes(l, f, level); };

  // The whole texture's size in staging, to fit it in one go.
  uint64_t needed = 0;
  for (uint32_t level = first_level; level <= l.max_level; level++) {
    needed += region_bytes(level) * uint64_t(l.layers);
  }
  if (needed > largest_needed) {
    largest_needed = needed;
    if (needed >= (1u << 20)) {
      ITC_LOG_INFO("native renderer: the largest texture loaded so far: {}x{}x{} format {}, "
                   "levels {}-{}, {:.1f} MB in staging (a frame's staging {:.1f} MB)",
                   l.width >> skip, l.height >> skip, l.layers, int(f.format), first_level - skip,
                   l.max_level - skip, needed / 1048576.0, staging_size / 1048576.0);
    }
  }
  // A texture bigger than a frame's staging (none in a race at 4 MB) is
  // loaded a level and layer at a time over the next frames, as much as
  // fits each frame, and drawn once all of it is in (a reload keeps drawing
  // the old contents meanwhile, the levels written so far mixed in); a
  // single level and layer bigger than all of a frame's staging gets a
  // staging buffer of its own.
  t.staging_bytes = needed;
  const bool split = needed > staging_size;
  if (!split && staging_used + needed > staging_size) {
    stats.deferred++;
    return false;
  }
  uint32_t start_level = first_level, start_layer = 0;
  if (split) {
    if (t.split_level == 0 || t.split_writes != t.writes) {
      // Starting (or its memory written since it started: from the top).
      t.split_level = first_level + 1;  // (+1: 0 is "not started")
      t.split_layer = 0;
      t.split_writes = t.writes;
    }
    start_level = t.split_level - 1;
    start_layer = t.split_layer;
    if (staging_used + region_bytes(start_level) > staging_size &&
        region_bytes(start_level) <= staging_size) {
      stats.deferred++;
      return false;
    }
  }
  if (t.shared && t.changed) {
    // Its memory holds something else now: the others keep the image.
    LeaveShared(*t.shared);
    t.shared = nullptr;
    t.object = nullptr;
    t.memory_size = 0;
    views_moved = true;
  }
  if (!t.object && !LeaveHome(t, false)) {
    // Reloaded while living in a layer (only a texture with its base level
    // does, so every level is written): an image of its own to load into.
    return false;
  }
  ScopedCost cost(g_frame_costs.texture_ns);
  debug::phases::Scope phase(debug::phases::kRenderTextureLoads);
  g_frame_costs.textures++;

  Frame& frame_data = frames[frame];
  std::vector<gpu::ImageUpload>& copies = upload_copies;
  std::vector<uint8_t>& row = upload_row;
  copies.clear();
  // Converted already by the thread that loaded its XPR: only copied.
  Xpr* const xpr = ConvertedAt(l.base_address ? l.base_address : l.mip_address, t.key);
  const Xpr* const at = XprAt(l.base_address ? l.base_address : l.mip_address);
  const bool ready = (at && at->ready && at->Has(t.key)) || LoadedReady(t.key);
  g_frame_costs.converted_textures += ready;
  const uint8_t* converted = xpr ? xpr->converted.find(t.key)->second->data() : nullptr;
  if (converted) {
    g_frame_costs.converted_textures++;
    for (uint32_t level = first_level; level < start_level; level++) {
      converted += region_bytes(level) * l.layers;
    }
    converted += region_bytes(start_level) * start_layer;
  }
  uint64_t staged = 0;
  bool done = true;
  for (uint32_t level = start_level; level <= l.max_level && done; level++) {
    uint32_t level_width = std::max(l.width >> level, 1u);
    uint32_t level_height = std::max(l.height >> level, 1u);
    uint32_t width_blocks = DivideUp(level_width, f.block_width);
    uint32_t height_blocks = DivideUp(level_height, f.block_height);
    const uint64_t bytes = region_bytes(level);
    for (uint32_t layer = level == start_level ? start_layer : 0; layer < l.layers; layer++) {
      // A split load: what doesn't fit waits for the next frame; a level
      // too big for any frame's staging, a buffer of its own.
      gpu::Buffer* own_buffer = nullptr;
      uint8_t* out;
      if (split && staging_used + bytes > staging_size) {
        if (bytes <= staging_size || !copies.empty()) {
          t.split_level = level + 1;
          t.split_layer = layer;
          done = false;
          break;
        }
        own_buffer = backend->CreateBuffer({bytes, gpu::kBufferCopySource, true});
        if (!own_buffer) {
          ITC_LOG_ERROR("native renderer: couldn't create a {:.1f} MB staging buffer for a "
                        "texture level",
                        bytes / 1048576.0);
          t.split_level = level + 1;
          t.split_layer = layer;
          done = false;
          break;
        }
        gpu_memory::Allocated(gpu_memory::Kind::kStaging, backend->MemorySize(own_buffer));
        own_staging.push_back({frame_number, own_buffer});
        out = backend->Mapped(own_buffer);
      } else {
        out = frame_data.staging_mapped + staging_used;
      }
      if (converted) {
        std::memcpy(out, converted, bytes);
        if (ITC_FLAG(xpr_convert_check)) [[unlikely]] {
          std::vector<uint8_t> now(bytes);
          ConvertRegion(PhysicalTexels(), l, f, t.endian, level, layer, now.data(), row);
          static uint64_t checked = 0, differ = 0;
          const size_t used = size_t(width_blocks) * height_blocks * OutBytesPerBlock(f);
          if (std::memcmp(now.data(), converted, used) != 0 && differ++ < 40) {
            ITC_LOG_ERROR("XPR texture at {:08X} level {} layer {}: converted at load isn't what "
                          "its memory gives now",
                          l.base_address ? l.base_address : l.mip_address, level, layer);
          }
          if (++checked % 1000 == 0) {
            ITC_LOG_INFO("XPR textures' conversion checked: {} levels, {} differ", checked, differ);
          }
        }
        converted += bytes;
      } else if (ready) {
        const uint8_t* in = PhysicalHostAddress(ConvertedAddress(l, f, level, layer));
        if (f.conversion == Conversion::k4444To8888) {
          Expand4444To8888(in, out, size_t(width_blocks) * height_blocks, xenos::Endian::kNone);
        } else {
          std::memcpy(out, in, ConvertedBytes(l, f, level));
        }
      } else {
        ConvertRegion(PhysicalTexels(), l, f, t.endian, level, layer, out, row);
      }
      if (ITC_FLAG(xpr_convert_check)) [[unlikely]] {
        // What two runs uploaded can be compared by these lines.
        ITC_LOG_INFO("texture bytes: {}x{} block {} level {} layer {} hash {:016X}", l.width,
                     l.height, f.bytes_per_block, level, layer,
                     base::Hash64(out, size_t(width_blocks) * height_blocks * OutBytesPerBlock(f)));
      }
      gpu::ImageUpload copy;
      copy.offset = own_buffer ? 0 : staging_used;
      copy.row_texels = width_blocks * f.block_width;
      copy.rows = height_blocks * f.block_height;
      copy.level = level - skip;
      copy.layer = layer;
      copy.width = level_width;
      copy.height = level_height;
      staged += bytes;
      if (own_buffer) {
        backend->UploadImage(own_buffer, t.object, &copy, 1);
        // The rest from the next frame on (this frame's staging used too).
        t.split_level = layer + 1 < l.layers ? level + 1 : level + 2;
        t.split_layer = layer + 1 < l.layers ? layer + 1 : 0;
        if (t.split_level - 1 <= l.max_level) {
          done = false;
        }
        break;
      }
      copies.push_back(copy);
      staging_used += bytes;
    }
  }

  if (!copies.empty()) {
    backend->UploadImage(frame_data.staging_object, t.object, copies.data(),
                         uint32_t(copies.size()));
  }
  g_frame_costs.texture_bytes += staged;
  stats.loaded_bytes += staged;
  if (!done) {
    stats.deferred++;
    return false;
  }
  t.split_level = 0;
  if (xpr) {
    xpr->converted.erase(t.key);
  }
  (t.loaded ? stats.reloaded : stats.loaded)++;
  t.loaded = true;
  if (t.shared) {
    t.shared->loaded = true;
  }
  t.serial = ++upload_serial;
  return true;
}

TextureCache::TextureCache() : state_(std::make_unique<State>()) {}
TextureCache::~TextureCache() = default;

bool TextureCache::Init(gpu::Backend& backend, uint32_t frames_in_flight) {
  State& s = *state_;
  s.backend = &backend;
  s.frames.resize(frames_in_flight);
  s.staging_size = StagingSize();
  ITC_LOG_INFO("native renderer: texture staging {:.1f} MB per frame in flight",
               s.staging_size / 1048576.0);
  for (State::Frame& f : s.frames) {
    f.staging_object = backend.CreateBuffer({s.staging_size, gpu::kBufferCopySource, true});
    if (!f.staging_object) {
      return false;
    }
    f.staging_mapped = backend.Mapped(f.staging_object);
    gpu_memory::Allocated(gpu_memory::Kind::kStaging, backend.MemorySize(f.staging_object));
  }
  memory::AddPhysicalFreeListener(&OnPhysicalFreed);
  g_share_textures = ITC_FLAG(share_textures) && backend.MaxArrayLayers() == 1;
  return true;
}

void TextureCache::BeginFrame(uint32_t frame_index) {
  State& s = *state_;
  s.frame = frame_index;
  s.frame_number++;
  s.staging_used = 0;
  std::erase_if(s.own_staging, [&](const std::pair<uint64_t, gpu::Buffer*>& b) {
    if (s.frame_number < b.first + s.frames.size()) {
      return false;
    }
    gpu_memory::Freed(gpu_memory::Kind::kStaging, s.backend->MemorySize(b.second));
    s.backend->DestroyBuffer(b.second);
    return true;
  });
  cache_bindings_ = ITC_FLAG(native_renderer_cache_texture_bindings);
  log_writes_ = ITC_FLAG(native_renderer_log_texture_writes);
  if (log_writes_) {
    s.LogWriteSummary();
  }
  {
    ScopedCost cost(g_frame_costs.destroy_ns);
    s.DestroyRetired();
    s.EvictShared();
  }
  if (s.RetireFreedResolveDestinations()) {
    generation_++;  // answers and last texture sets may hold their views
    memory_generation_++;
  }
  s.log_memory = ITC_FLAG(log_gpu_memory);
  if (s.log_memory) {
    s.now_s = uint32_t(std::chrono::duration_cast<std::chrono::seconds>(
                           std::chrono::steady_clock::now() - s.start_time)
                           .count());
    if (s.now_s >= s.logged_s + 5) {
      s.logged_s = s.now_s;
      s.LogAges();
    }
  }
  if (uint64_t races = g_races_left.load(std::memory_order_relaxed); races != races_seen_) {
    races_seen_ = races;
    s.RetireLoaded();
    generation_++;  // answers and last texture sets hold their views
    memory_generation_++;
  }
  {
    std::lock_guard lock(g_xpr_mutex);
    s.xpr_events.swap(g_xpr_events);
  }
  uint64_t marked = s.stats.marked;
  s.MarkWritten();
  if (s.stats.marked != marked) {
    generation_++;
    memory_generation_++;
    events_.marked_frames++;
  }
  const uint32_t textures = g_frame_costs.textures;
  const uint64_t bytes = g_frame_costs.texture_bytes;
  {
    ScopedCost cost(g_frame_costs.preload_ns);
    ProcessXprs();
  }
  g_frame_costs.preload_textures += g_frame_costs.textures - textures;
  g_frame_costs.preload_bytes += g_frame_costs.texture_bytes - bytes;
}

uint32_t ConvertXprFile(uint8_t* file, size_t bytes) {
  auto big = [&](size_t at) {
    return uint32_t(file[at]) << 24 | uint32_t(file[at + 1]) << 16 | uint32_t(file[at + 2]) << 8 |
           file[at + 3];
  };
  if (bytes < 16 || big(0) != kXpr2Magic) {
    return 0;
  }
  const uint32_t header_bytes = big(4), data_bytes = big(8);
  if (header_bytes < 4 || uint64_t(12) + header_bytes + data_bytes > bytes ||
      data_bytes >= kPhysicalMemorySize) {
    return 0;
  }
  // The header block: the record count, then 16 bytes a record (its type, its
  // header's offset, ..), as XPR::Create reads them.
  const uint32_t count = big(12);
  if (count == 0 || count > (header_bytes - 4) / 16) {
    return 0;
  }
  // The addresses in the headers are offsets in the data; 0 would be none, so
  // the data is taken to start a page in.
  constexpr uint32_t kStart = 0x1000;
  uint8_t* const data = file + 12 + header_bytes;
  struct Item {
    Layout layout;
    Format format;
    xenos::Endian endian;
  };
  std::map<TextureKey, Item> items;
  std::vector<std::pair<size_t, TextureKey>> headers;  // each texture's, in the file
  for (uint32_t i = 0; i < count; i++) {
    const size_t record = 16 + size_t(i) * 16;
    const uint32_t header = big(record + 4);
    if ((big(record) >> 16) != 0x5458 || header > header_bytes || header_bytes - header < 52) {
      return 0;  // not a texture ('TX')
    }
    // Where its fingerprint goes: the same in every one of the game's files.
    if (big(12 + size_t(header) + kXprFingerprintAt) != kXprFingerprintWas ||
        big(12 + size_t(header) + kXprFingerprintAt + 4) != kXprFingerprintWas) {
      return 0;
    }
    uint32_t words[6];
    for (uint32_t w = 0; w < 6; w++) {
      words[w] = big(12 + size_t(header) + 28 + 4 * w);
    }
    words[1] += kStart;
    if ((words[4] >> 6) & 0xF) {  // more than one level (RelocateTexture)
      words[5] += kStart;
    }
    const xenos::xe_gpu_texture_fetch_t fetch = ToFetch(words);
    Item item;
    if (fetch.type != xenos::FetchConstantType::kTexture || !GetLayout(fetch, item.layout) ||
        !GetFormat(fetch.format, item.format)) {
      return 0;
    }
    item.endian = fetch.endianness;
    items.emplace(KeyOf(words), item);
    headers.push_back({12 + size_t(header), KeyOf(words)});
  }
  // Each level's layers converted from a copy of the data, back into it.
  const std::vector<uint8_t> original(data, data + data_bytes);
  const TexelMemory memory{original.data() - kStart, kStart + data_bytes};
  std::vector<uint8_t> converted(data_bytes), row;
  std::vector<std::pair<uint32_t, uint32_t>> written;
  for (const auto& [key, item] : items) {
    const Layout& l = item.layout;
    for (uint32_t level = l.base_address ? 0 : 1; level <= l.max_level; level++) {
      if (LevelEnd(l, item.format, level) > memory.size) {
        return 0;
      }
      for (uint32_t layer = 0; layer < l.layers; layer++) {
        const uint32_t start = ConvertedAddress(l, item.format, level, layer);
        const uint32_t end = start + ConvertedBytes(l, item.format, level);
        if (start < kStart || end > memory.size) {
          return 0;
        }
        ConvertRegion(memory, l, item.format, item.endian, level, layer,
                      converted.data() + (start - kStart), row, false);
        written.push_back({start, end});
      }
    }
  }
  // Textures sharing memory can't both be converted in it.
  std::sort(written.begin(), written.end());
  for (size_t i = 1; i < written.size(); i++) {
    if (written[i].first < written[i - 1].second) {
      return 0;
    }
  }
  // Each texture's contents hashed, every level, into its header (0: one with
  // no base level).
  for (const auto& [at, key] : headers) {
    const Item& item = items.at(key);
    const Layout& l = item.layout;
    uint64_t hash = 0;
    if (l.base_address) {
      for (uint32_t level = 0; level <= l.max_level; level++) {
        hash = base::Hash64(converted.data() + (ConvertedAddress(l, item.format, level, 0) - kStart),
                            size_t(ConvertedBytes(l, item.format, level)) * l.layers, hash);
      }
      hash = hash ? hash : 1;
    }
    for (uint32_t i = 0; i < 8; i++) {
      file[at + kXprFingerprintAt + i] = uint8_t(hash >> (56 - 8 * i));
    }
  }
  std::memcpy(data, converted.data(), data_bytes);
  file[3] = uint8_t(kConvertedXprMagic);
  return uint32_t(items.size());
}

void TextureCache_XprLoaded(uint32_t data, uint32_t size,
                            std::vector<std::array<uint32_t, 6>> fetches, bool ready,
                            const std::vector<uint64_t>& file_fingerprints) {
  // The headers' base and mip addresses (words 1 and 5, 4 KB units) are
  // the CPU's view of the physical memory (0xE0000000, 4 KB back), as
  // RelocateTexture writes them; SetTexture binds the GPU's address. As
  // the draws will have them, or each texture is uploaded under a key no
  // draw asks for and the draws read the given-back pages' zeros (the
  // menus' 2D elements and much of a race, 2026-11-26). The sampler
  // fields set at binding aren't in the key (KeyOf).
  for (auto& fetch : fetches) {
    for (uint32_t w : {1u, 5u}) {
      if (fetch[w] & 0xFFFFF000u) {
        fetch[w] = GpuPhysicalAddress(fetch[w] & 0xFFFFF000u) | (fetch[w] & 0xFFFu);
      }
    }
  }
  // Converted here, on the loading thread, before anything knows the file is
  // loaded: the render thread never waits for it.
  ConvertedTextures converted;
  if (!ready && ITC_FLAG(give_back_xpr_data) && ITC_FLAG(xpr_convert_on_load)) {
    converted = ConvertXpr(fetches);
  }
  if (ITC_FLAG(give_back_xpr_data)) {
    stream_ahead::XprPending(GpuPhysicalAddress(data));
  }
  Fingerprints fingerprints;
  if (g_share_textures.load(std::memory_order_relaxed) && ITC_FLAG(give_back_xpr_data)) {
    if (ready) {
      for (size_t i = 0; i < fetches.size() && i < file_fingerprints.size(); i++) {
        if (file_fingerprints[i]) {
          fingerprints[KeyOf(fetches[i].data())] = file_fingerprints[i];
        }
      }
    } else {
      fingerprints = FingerprintsOf(fetches, converted);
    }
  }
  std::lock_guard lock(g_xpr_mutex);
  g_xpr_events.push_back({true, data, size, std::move(fetches), std::move(converted), ready,
                          std::move(fingerprints)});
}

void TextureCache_XprReleased(uint32_t data) {
  std::lock_guard lock(g_xpr_mutex);
  g_xpr_events.push_back({false, data, 0, {}, {}, false, {}});
}

void TextureCache::ProcessXprs() {
  State& s = *state_;
  std::deque<XprEvent> events;
  events.swap(s.xpr_events);
  if (!ITC_FLAG(give_back_xpr_data)) {
    return;
  }
  for (XprEvent& e : events) {
    uint32_t data = GpuPhysicalAddress(e.data);
    if (e.loaded) {
      State::Xpr& x = s.xprs[data];
      x = {};
      x.size = e.size;
      x.fetches = std::move(e.fetches);
      x.converted = std::move(e.converted);
      x.ready = e.ready;
      x.fingerprints = std::move(e.fingerprints);
      // The writes taken this frame (MarkWritten) are the load's own copy of
      // the data and those before it, unless the memory was written again
      // since: then what was converted is stale.
      for (auto w = s.new_writes.rbegin(); w != s.new_writes.rend(); ++w) {
        if (w->first < data + x.size && w->second > data) {
          if (w->first > data || w->second < data + x.size) {
            x.converted.clear();
            x.fingerprints.clear();
            if (x.ready) {
              s.xprs.erase(data);
              stream_ahead::XprDone(data);
            }
          }
          break;
        }
      }
      continue;
    }
    stream_ahead::XprDone(data);
    auto it = s.xprs.find(data);
    if (it == s.xprs.end()) {
      continue;
    }
    s.ReleaseXpr(it);
    generation_++;
    memory_generation_++;
  }
  // Each XPR not yet given back: its textures uploaded (as a draw would;
  // one that doesn't fit this frame's staging waits for the next), then its
  // pages given back. At most --xpr_preload_kb_per_frame of them a frame:
  // an area of the course brings 40-60 textures (4-6 MB) at once, which on
  // a slow CPU made that frame 5-8 ms longer (docs/archived_docs/known-issues.md,
  // "Microstutter while driving"); the rest wait for the next frames (draws
  // still load what they use themselves).
  const uint64_t budget = uint64_t(std::max(ITC_FLAG(xpr_preload_kb_per_frame), 0)) * 1024;
  const uint64_t bytes_before = g_frame_costs.texture_bytes;
  // While pieces of the course wait for their textures (stream_ahead.h), a
  // time as well: a slow PC takes about 1 ms to make and send one, however
  // small.
  constexpr auto kStreamTime = std::chrono::microseconds(4000);
  const bool streaming = stream_ahead::Streaming();
  const auto start = std::chrono::steady_clock::now();
  for (auto& [data, x] : s.xprs) {
    if (x.dropped) {
      continue;
    }
    bool all = true;
    bool over_budget = false;
    for (const auto& fetch : x.fetches) {
      if ((budget && g_frame_costs.texture_bytes - bytes_before >= budget) ||
          (streaming && std::chrono::steady_clock::now() - start >= kStreamTime)) {
        over_budget = true;
        break;
      }
      xenos::xe_gpu_texture_fetch_t f = ToFetch(fetch.data());
      gpu::ImageType natural = f.dimension == xenos::DataDimension::kCube
                                   ? gpu::ImageType::kCube
                                   : gpu::ImageType::k2DArray;
      bool cacheable = false;
      LookUpView(fetch.data(), natural, cacheable);
      auto t = s.textures.find(KeyOf(fetch.data()));
      if (t == s.textures.end()) {
        continue;  // a format we can't draw: nothing to keep
      }
      if (!t->second.loaded) {
        all = false;
      } else if (!t->second.sent) {
        t->second.sent = true;
        if (t->second.object) {
          ScopedCost cost(g_frame_costs.send_ns);
          s.backend->SendImage(t->second.object);
        }
      }
    }
    if (over_budget) {
      continue;  // not a frame of trying: its next textures this frame's budget left out
    }
    if (!all && ++x.frames_waited < 600) {
      continue;
    }
    if (!all && x.ready) {
      continue;  // only its uploads can read its data
    }
    if (!all) {
      // Left as is (its data stays) after 600 frames of trying.
      x.dropped = false;
      x.fetches.clear();
      x.converted.clear();
      stream_ahead::XprDone(data);
      continue;
    }
    stream_ahead::XprDone(data);
    for (const auto& fetch : x.fetches) {
      if (auto t = s.textures.find(KeyOf(fetch.data())); t != s.textures.end()) {
        t->second.kept = true;
      }
    }
    uint8_t* host = PhysicalHostAddress(data);
    uintptr_t first = (reinterpret_cast<uintptr_t>(host) + 0xFFF) & ~uintptr_t(0xFFF);
    uintptr_t end = (reinterpret_cast<uintptr_t>(host) + x.size) & ~uintptr_t(0xFFF);
    if (end > first) {
      base::DropPages(reinterpret_cast<void*>(first), end - first);
    }
    x.dropped = true;
    x.converted.clear();
    s.xpr_dropped_bytes += x.size;
  }
}

// The textures already held that a new one's memory overlaps: the game
// putting a texture where another was (the old one is then likely dead).
void TextureCache::State::NoteOverlaps(const Texture& t) {
  overlaps.created++;
  std::vector<const Texture*> found;
  for (const auto& [start, size] : t.ranges) {
    if (!size) {
      continue;
    }
    uint32_t end = start + size;
    auto it = by_address.lower_bound(start > longest_range ? start - longest_range : 0);
    for (; it != by_address.end() && it->first < end; ++it) {
      const Texture* old = it->second.second;
      if (it->first + it->second.first > start &&
          std::find(found.begin(), found.end(), old) == found.end()) {
        found.push_back(old);
      }
    }
  }
  overlaps.overlapping += !found.empty();
  for (const Texture* old : found) {
    overlaps.old++;
    overlaps.old_changed += old->changed;
    overlaps.old_bytes += old->memory_size;
  }
}

// Textures held by time since last looked up, and the overlaps since the
// last log.
void TextureCache::State::LogAges() {
  static constexpr uint32_t kLimits[] = {1, 10, 30, 60, UINT32_MAX};
  static constexpr const char* kNames[] = {"<1 s", "1-10 s", "10-30 s", "30-60 s", ">60 s"};
  uint64_t counts[5] = {}, bytes[5] = {};
  for (const auto& [key, t] : textures) {
    uint32_t age = now_s - t.last_drawn_s;
    size_t i = 0;
    while (age >= kLimits[i]) {
      i++;
    }
    counts[i]++;
    bytes[i] += t.memory_size;
  }
  std::string ages;
  for (size_t i = 0; i < 5; i++) {
    ages += std::format("{}{} {} ({:.1f} MB)", i ? ", " : "", kNames[i], counts[i],
                        bytes[i] / 1048576.0);
  }
  ITC_LOG_INFO("native renderer: textures by time since drawn: {}; new {}, {} overlapping "
               "held textures: {} of them ({} written since loaded, {:.1f} MB); overwritten "
               "freed {} ({:.1f} MB)",
               ages, overlaps.created, overlaps.overlapping, overlaps.old, overlaps.old_changed,
               overlaps.old_bytes / 1048576.0, overlaps.freed, overlaps.freed_bytes / 1048576.0);
  overlaps = {};
}

void TextureCache_RaceLeft() {
  g_races_left.fetch_add(1, std::memory_order_relaxed);
}

// Every texture loaded from guest memory (not resolve destinations, which
// guest memory doesn't hold) leaves the cache; draws load them again.
// Called before this frame's draws, so only earlier frames can use them.
void TextureCache::State::RetireLoaded() {
  uint64_t bytes = 0;
  // XPR textures whose data's pages were given back stay: they can't be
  // loaded again (they leave when their XPR is released).
  std::vector<TextureKey> kept_keys;
  for (auto& [key, t] : textures) {
    if (t.kept) {
      kept_keys.push_back(key);
      continue;
    }
    bytes += t.memory_size;
    Retire(t);
  }
  if (log_memory) {
    ITC_LOG_INFO("native renderer: a race ended: {} textures freed ({:.1f} MB)", textures.size(),
                 bytes / 1048576.0);
  }
  std::erase_if(textures, [](const auto& entry) { return !entry.second.kept; });
  by_address.clear();
  longest_range = 0;
  for (auto& [key, t] : textures) {
    for (const auto& [address, size] : t.ranges) {
      if (size) {
        by_address.emplace(address, std::make_pair(size, &t));
        longest_range = std::max(longest_range, size);
      }
    }
  }
  write_snapshots.clear();
}

// Its image, memory and views are destroyed once the frames that may
// use them are done; the caller drops it from the maps.
void TextureCache::State::Retire(const Texture& t) {
  if (t.shared) {
    LeaveShared(*t.shared);
    return;
  }
  if (t.home) {
    // Its views of the layer go; the layer is the array's.
    homes.erase({t.home, t.home_layer});
  }
  // The image and its own views go with the object.
  Retired r{frame_number,
            t.resolved ? gpu_memory::Kind::kResolved : gpu_memory::Kind::kTexture,
            t.object,
            t.memory_size,
            {}};
  // (A handed image's views are the image's: image_views.)
  for (const auto& [swizzle, view] : t.views) {
    if (view && !t.handed) {
      r.views.push_back(view);
    }
  }
  retired.push_back(std::move(r));
}

// A resolve destination leaves `resolved` (and `current`, if it's the one
// drawn from its address).
void TextureCache::State::RetireResolveDestination(uint64_t key) {
  auto it = resolved.find(key);
  uint32_t page = it->second.layout.base_address >> 12;
  if (auto c = current.find(page); c != current.end() && c->second == &it->second) {
    current.erase(c);
  }
  Retire(it->second);
  resolved.erase(it);
}

size_t TextureCache::State::RetireFreedResolveDestinations() {
  std::vector<FreedBlock> blocks;
  {
    std::lock_guard lock(g_freed_mutex);
    blocks.swap(g_freed_blocks);
  }
  std::vector<uint64_t> keys;
  for (const FreedBlock& b : blocks) {
    const uint64_t end = uint64_t(b.start) + b.size;
    for (const auto& [key, t] : resolved) {
      const uint32_t base = t.layout.base_address;
      if (base < b.start || base >= end) {
        continue;
      }
      if (t.last_resolved > b.when) {
        ITC_LOG_INFO("native renderer: resolve destination at {:08X} (format {} {}x{}) kept: "
                     "resolved into since its memory was freed",
                     base, t.guest_format, t.layout.width, t.layout.height);
        continue;
      }
      if (std::find(keys.begin(), keys.end(), key) == keys.end()) {
        ITC_LOG_INFO("native renderer: resolve destination at {:08X} (format {} {}x{}, scale {}) "
                     "retired: its memory was freed",
                     base, t.guest_format, t.layout.width, t.layout.height, t.scale);
        keys.push_back(key);
      }
    }
  }
  for (uint64_t key : keys) {
    RetireResolveDestination(key);
  }
  return keys.size();
}

void TextureCache::State::LogResolvedLookup(const xenos::xe_gpu_texture_fetch_t& fetch,
                                            const Texture& t) {
  if (logged_resolved_lookups.size() >= 200) {
    return;
  }
  const uint32_t width = fetch.size_2d.width + 1u, height = fetch.size_2d.height + 1u;
  // The page (17 bits), the format (6) and the size (13 and 13).
  const uint64_t key = uint64_t(fetch.base_address & 0x1FFFF) << 32 |
                       uint64_t(uint32_t(fetch.format) & 0x3F) << 26 |
                       uint64_t((width - 1) & 0x1FFF) << 13 | uint64_t((height - 1) & 0x1FFF);
  if (!logged_resolved_lookups.insert(key).second) {
    return;
  }
  ITC_LOG_INFO("native renderer: texture at {:08X} (format {} {}x{}) answered with the resolve "
               "destination there (format {} {}x{})",
               (fetch.base_address & 0x1FFFF) << 12, uint32_t(fetch.format), width, height,
               t.guest_format, t.layout.width, t.layout.height);
}

// The guest memory a resolve destination stands for: its size in 32x32
// tiles (the game's own spacing of them matches).
std::pair<uint32_t, uint32_t> TextureCache::State::ResolveRange(const Texture& t) {
  uint32_t width = (t.layout.width + 31) & ~31u, height = (t.layout.height + 31) & ~31u;
  return {t.layout.base_address, t.layout.base_address + width * height * t.format.bytes_per_block};
}

// A new resolve destination t (not yet held) is made: the held ones at
// other addresses whose memory it overlaps were moved there by the game
// (its glow chain is allocated again per race), so they go. Not one
// resolved into in the last 2 s: a resolve into part of a bigger one.
void TextureCache::State::RetireMovedResolveDestinations(const Texture& t) {
  auto [start, end] = ResolveRange(t);
  auto now = std::chrono::steady_clock::now();
  std::vector<uint64_t> moved;
  for (const auto& [key, old] : resolved) {
    auto [old_start, old_end] = ResolveRange(old);
    if (old.layout.base_address != t.layout.base_address && old_start < end && start < old_end &&
        now - old.last_resolved >= std::chrono::seconds(2)) {
      if (log_memory) {
        ITC_LOG_INFO("native renderer: resolve destination at {:08X} (format {} {}x{}) freed: "
                     "one made at {:08X} (format {} {}x{}) over its memory",
                     old.layout.base_address, old.guest_format, old.layout.width,
                     old.layout.height, t.layout.base_address, t.guest_format, t.layout.width,
                     t.layout.height);
      }
      moved.push_back(key);
    }
  }
  for (uint64_t key : moved) {
    RetireResolveDestination(key);
  }
}

// A new texture t (not yet held) is loaded: the held textures its memory
// overlaps that the game wrote over since they were loaded are dead (the
// memory holds t now; drawn again, they'd reload t's data), so they go.
// Not those unwritten: two textures reading the same memory both stay.
void TextureCache::State::RetireOverwritten(const Texture& t) {
  std::vector<Texture*> found;
  for (const auto& [start, size] : t.ranges) {
    if (!size) {
      continue;
    }
    uint32_t end = start + size;
    auto it = by_address.lower_bound(start > longest_range ? start - longest_range : 0);
    for (; it != by_address.end() && it->first < end; ++it) {
      Texture* old = it->second.second;
      if (it->first + it->second.first > start && old->changed &&
          std::find(found.begin(), found.end(), old) == found.end()) {
        found.push_back(old);
      }
    }
  }
  for (Texture* old : found) {
    overlaps.freed++;
    overlaps.freed_bytes += old->memory_size;
    Retire(*old);
    for (const auto& [address, size] : old->ranges) {
      if (!size) {
        continue;
      }
      auto [first, last] = by_address.equal_range(address);
      for (auto it = first; it != last;) {
        it = it->second.second == old ? by_address.erase(it) : std::next(it);
      }
    }
    TextureKey key = old->key;  // not a reference into the node erased
    textures.erase(key);
  }
}

// Each frame's start waits for its slot's last use, so a texture retired
// at frame N is unused once frame N + frames in flight starts.
void TextureCache::State::DestroyRetired() {
  if (retired.empty() || frame_number < retired.front().frame_number + frames.size()) {
    return;
  }
  auto due = std::partition_point(retired.begin(), retired.end(), [&](const Retired& r) {
    return frame_number >= r.frame_number + frames.size();
  });
  // In a race on Direct3D 9, for about 1 ms a frame (at least one): a piece of
  // the course's all at once took a slow PC up to 18 ms.
  const bool spread = stream_ahead::Streaming();
  const auto start = std::chrono::steady_clock::now();
  for (auto next = retired.begin(); next != due; ++next) {
    if (spread && next != retired.begin() &&
        std::chrono::steady_clock::now() - start >= std::chrono::milliseconds(1)) {
      due = next;
      break;
    }
    Retired& r = *next;
    for (gpu::View* view : r.views) {
      backend->DestroyView(view);
    }
    gpu_memory::Created(gpu_memory::Object::kImageView, -int64_t(r.views.size()));
    if (r.object) {
      if (auto kept = image_views.find(r.object); kept != image_views.end()) {
        for (const ImageView& v : kept->second) {
          backend->DestroyView(v.view);
        }
        gpu_memory::Created(gpu_memory::Object::kImageView, -int64_t(kept->second.size()));
        image_views.erase(kept);
      }
      backend->DestroyImage(r.object);
      // Only records holding an image: HandOver queues one with its old
      // views alone (no image, no bytes), ~19 a frame in a race, which made
      // the resolve destinations' count go negative.
      gpu_memory::Freed(r.kind, r.memory_size);
    }
  }
  retired.erase(retired.begin(), due);
}

TextureCache::GenerationEvents TextureCache::TakeGenerationEvents() {
  GenerationEvents events = events_;
  events_ = {};
  return events;
}

// The textures memcpy has written since the last frame are marked to be
// reloaded (the game writes textures' memory with the library's memcpy:
// see docs/archived_docs/texture-handling-optimization.md).
void TextureCache::State::MarkWritten() {
  new_writes.clear();
  Buffers_TakeNewWrites(new_writes);
  ScopedCost cost(g_frame_costs.mark_ns);
  stats.writes += new_writes.size();
  for (const auto& [start, end] : new_writes) {
    // An XPR's data given back and written over: its memory was reused
    // without its release seen (seen leaving the tuning screen), so it's
    // taken as released, its textures retired.
    while (InDroppedXpr(start, end)) {
      auto it = std::prev(xprs.upper_bound(start));
      if (logged_dropped_writes < 20) {
        logged_dropped_writes++;
        ITC_LOG_INFO("native renderer: memcpy wrote {:08X}-{:08X} over the XPR data at {:08X} "
                     "({} bytes) given back: taken as released",
                     start, end, it->first, it->second.size);
      }
      ReleaseXpr(it);
      released_by_writes++;
      stats.marked++;  // the bindings' answers may hold its textures' views
    }
    DropConverted(start, end);
    auto it = by_address.lower_bound(start > longest_range ? start - longest_range : 0);
    for (; it != by_address.end() && it->first < end; ++it) {
      auto& [size, texture] = it->second;
      if (it->first + size > start) {
        texture->writes++;
        if (!texture->changed) {
          texture->changed = true;
          stats.marked++;
        }
      }
    }
  }
}

bool TextureCache::Holds(uint32_t start, uint32_t end) const {
  const State& s = *state_;
  auto it = s.by_address.lower_bound(start > s.longest_range ? start - s.longest_range : 0);
  for (; it != s.by_address.end() && it->first < end; ++it) {
    if (it->first + it->second.first > start) {
      return true;
    }
  }
  return false;
}

namespace {
template <typename Handle>
uint64_t HandleBits(Handle handle) {
  return uint64_t(reinterpret_cast<uintptr_t>(handle));
}
template <typename Handle>
Handle FromBits(uint64_t bits) {
  return reinterpret_cast<Handle>(uintptr_t(bits));
}
}  // namespace

gpu::View* TextureCache::GetView(const uint32_t fetch_words[6], gpu::ImageType view_type,
                                 uint32_t fetch_constant) {
  bool cacheable;
  // Hashing every texture every frame needs every call.
  if (!cache_bindings_ || verify_every_frame_) {
    unkept_answers_++;
    last_view_resolved_ = true;
    return LookUpView(fetch_words, view_type, cacheable);
  }
  State& s = *state_;
  BindingTable::Key key(fetch_words, uint32_t(view_type));
  // An answer's stamp: a resolve destination's the generation with the top
  // bit set, good until the next change of any texture; a texture from
  // memory's the memory generation, which a resolve destination's next
  // image doesn't move (several a frame, each of which had sent every
  // answer back to LookUpView).
  constexpr uint64_t kResolvedStamp = 1ull << 63;
  auto good = [this](uint64_t stamp) {
    return (stamp & kResolvedStamp) ? stamp == (generation_ | kResolvedStamp)
                                    : stamp == memory_generation_;
  };
  // The same as this fetch constant's last call (about 44% of calls in a
  // race): no need to hash.
  BindingTable::Entry& last = s.last_views[fetch_constant & 31];
  if (good(last.generation) && last.key == key) {
    last_view_resolved_ = (last.generation & kResolvedStamp) != 0;
    return FromBits<gpu::View*>(last.value);
  }
  BindingTable::Entry& e = s.view_answers.Find(key);
  if (!good(e.generation)) {
    gpu::View* view = LookUpView(fetch_words, view_type, cacheable);
    e.value = HandleBits(view);
    // Not kept: nothing (a placeholder, maybe only until staging has room),
    // or a texture still to be reloaded.
    e.generation = !(cacheable && view)     ? UINT64_MAX
                   : last_lookup_resolved_ ? (generation_ | kResolvedStamp)
                                           : memory_generation_;
    unkept_answers_ += e.generation == UINT64_MAX;
  }
  last = e;
  last_view_resolved_ = (e.generation & kResolvedStamp) != 0;  // unkept too (all bits)
  return FromBits<gpu::View*>(e.value);
}

bool TextureCache::GetImage(const uint32_t fetch_words[6], uint32_t fetch_constant,
                            ImageInfo& out) {
  if (!GetView(fetch_words, gpu::ImageType::k2DArray, fetch_constant) || last_view_resolved_) {
    return false;
  }
  State& s = *state_;
  auto it = s.textures.find(KeyOf(fetch_words));
  if (it == s.textures.end() || !it->second.loaded || it->second.resolved ||
      it->second.layout.cube || it->second.layout.layers != 1) {
    return false;
  }
  const State::Texture& t = it->second;
  out.image = t.home ? t.home : t.object;
  out.layer = t.home ? t.home_layer : 0;
  out.in_layer = t.home != nullptr;
  out.format = t.format.format;
  // The image's (smaller by --texture_quality's skip): texture arrays are
  // sized from it.
  out.width = std::max(t.layout.width >> t.skip, 1u);
  out.height = std::max(t.layout.height >> t.skip, 1u);
  out.levels = t.levels;
  out.swizzle = uint32_t(ToFetch(fetch_words).swizzle);
  for (uint32_t i = 0; i < 4; i++) {
    const uint32_t select = (out.swizzle >> (3 * i)) & 7;
    out.components[i] = select == 4  ? gpu::Swizzle::kZero
                        : select >= 5 ? gpu::Swizzle::kOne
                                      : gpu::Swizzle(std::min(select, t.format.components - 1));
  }
  out.serial = t.serial;
  return true;
}

gpu::View* TextureCache::LookUpView(const uint32_t fetch_words[6], gpu::ImageType view_type,
                                    bool& cacheable) {
  State& s = *state_;
  cacheable = false;
  last_lookup_resolved_ = false;
  xenos::xe_gpu_texture_fetch_t fetch = ToFetch(fetch_words);
  if (fetch.type != xenos::FetchConstantType::kTexture) {
    s.stats.unsupported++;
    return nullptr;
  }
  // A resolve destination at this address takes the place of guest memory.
  if (auto r = s.current.find(fetch.base_address & 0x1FFFF);
      r != s.current.end() && r->second->loaded) {
    State::Texture& t = *r->second;
    s.stats.resolved_hits++;
    last_lookup_resolved_ = true;
    if (debug_hide_ == Hide::kResolved ||
        (debug_hide_ == Hide::kResolvedAddress && debug_hide_value_ == t.layout.base_address)) {
      return nullptr;
    }
    const bool mismatched = t.guest_format != uint32_t(fetch.format) ||
                            t.layout.width != fetch.size_2d.width + 1u ||
                            t.layout.height != fetch.size_2d.height + 1u;
    if (mismatched) {
      s.stats.resolved_mismatched++;
    }
    if (mismatched) {
      s.LogResolvedLookup(fetch, t);
    }
    if (view_type != gpu::ImageType::k2DArray) {
      s.stats.mismatched++;
    s.mismatched_total++;
      return nullptr;
    }
    cacheable = true;
    return s.GetSwizzledView(t, fetch.swizzle, gpu::ImageType::k2DArray);
  }

  if (debug_hide_ == Hide::kMemory ||
      (debug_hide_ == Hide::kMemoryFormat && debug_hide_value_ == uint32_t(fetch.format))) {
    return nullptr;
  }
  TextureKey key = KeyOf(fetch_words);
  auto it = s.textures.find(key);
  if (it == s.textures.end()) {
    State::Texture t;
    if (!GetLayout(fetch, t.layout) || !GetFormat(fetch.format, t.format)) {
      s.stats.unsupported++;
      if (s.stats.unsupported_sample == UINT32_MAX) {
        s.stats.unsupported_sample = uint32_t(fetch.format) << 8 | uint32_t(fetch.dimension);
      }
      return nullptr;
    }
    t.endian = fetch.endianness;
    t.key = key;
    if (s.logged_dropped_misses < 40) {
      uint32_t start = t.layout.base_address ? t.layout.base_address : t.layout.mip_address;
      if (const State::Xpr* x = s.XprAt(start); x && x->ready && !x->dropped && !x->Has(key)) {
        s.logged_dropped_misses++;
        ITC_LOG_ERROR("native renderer: a texture at {:08X} ({}x{}) asked for from an XPR the "
                      "asset cache converted, which has none with its words",
                      start, t.layout.width, t.layout.height);
      }
      if (s.InDroppedXpr(start, start + 1)) {
        s.logged_dropped_misses++;
        std::string header;
        for (const auto& [data, x] : s.xprs) {
          if (start < data || start >= data + x.size) {
            continue;
          }
          header += std::format(" (in XPR data {:08X}-{:08X}:", data, data + x.size);
          for (const auto& f : x.fetches) {
            header += std::format(" [{:08X} {:08X} {:08X} {:08X} {:08X} {:08X}]", f[0], f[1], f[2],
                                  f[3], f[4], f[5]);
          }
          header += ")";
        }
        const uint8_t* bytes = PhysicalHostAddress(start);
        uint32_t nonzero = 0;
        for (uint32_t i = 0; i < 65536; i++) {
          nonzero += bytes[i] != 0;
        }
        ITC_LOG_ERROR("native renderer: a texture at {:08X} (format {}, {}x{}) asked for from an "
                      "XPR whose data was given back ({} of its first 64 KB not zero); fetch "
                      "{:08X} {:08X} {:08X} {:08X} {:08X} {:08X}{}",
                      start, uint32_t(fetch.format), t.layout.width, t.layout.height, nonzero,
                      fetch_words[0], fetch_words[1], fetch_words[2], fetch_words[3],
                      fetch_words[4], fetch_words[5], header);
      }
    }
    if (!s.CreateTexture(t)) {
      return nullptr;
    }
    if (t.format.block_width == 1) {
      // Uncompressed: few, and the likeliest to be decoded wrong.
      ITC_LOG_INFO("native renderer: texture at {:08X}: format {} {}x{}x{} levels {}-{}, endian "
                   "{}, tiled {}, pitch {}, signs {:02X}, swizzle {:03o}, exp adjust {}",
                   t.layout.base_address ? t.layout.base_address : t.layout.mip_address,
                   uint32_t(fetch.format), t.layout.width, t.layout.height, t.layout.layers,
                   t.layout.min_level, t.layout.max_level, uint32_t(t.endian), t.layout.tiled,
                   t.layout.pitch_texels, (fetch.dword_0 >> 2) & 0xFF, uint32_t(fetch.swizzle),
                   int32_t(fetch.exp_adjust));
    }
    if (s.log_memory) {
      s.NoteOverlaps(t);
    }
    size_t held = s.textures.size();
    s.RetireOverwritten(t);
    if (s.textures.size() != held) {
      generation_++;  // answers and last texture sets may hold their views
      memory_generation_++;
    }
    it = s.textures.emplace(key, std::move(t)).first;
    events_.created++;
    State::Texture& added = it->second;
    for (const auto& [address, size] : added.ranges) {
      if (size) {
        s.by_address.emplace(address, std::make_pair(size, &added));
        s.longest_range = std::max(s.longest_range, size);
      }
    }
  }
  State::Texture& t = it->second;
  gpu::ImageType natural = t.layout.cube ? gpu::ImageType::kCube : gpu::ImageType::k2DArray;
  if (view_type != natural) {
    // Counted in mismatched_total too: the caller binds a transparent black
    // texture for it, not the white placeholder for one not loaded yet. The
    // car parts' cube-mapped trim (ps_08, 919CB09ADFA6FA77) is given a 2D
    // texture at fetch constant 6 in the front end (asset 141's), and drew
    // white without this (2026-12-11; races' resolve destination was
    // already counted).
    s.stats.mismatched++;
    s.mismatched_total++;
    if (s.stats.mismatched_sample == UINT32_MAX) {
      s.stats.mismatched_sample = uint32_t(view_type) << 16 | uint32_t(fetch.format) << 8 |
                                  uint32_t(fetch.dimension);
      s.stats.mismatched_width = t.layout.width;
      s.stats.mismatched_height = t.layout.height;
    }
    return nullptr;
  }

  // Load; reload when memcpy has written its memory since (MarkWritten).
  // With verify_every_frame_, also hash it every frame, and reload it (and
  // log it) if it changed without a recorded write.
  bool log_writes = log_writes_;
  if (!t.loaded || t.changed) {
    s.FindShared(t);
  }
  if (!t.loaded) {
    if (verify_every_frame_) {
      t.hash = s.Hash(t);
      t.verified_frame = s.frame_number;
    }
    if (!s.Upload(t)) {
      return nullptr;
    }
    t.changed = false;
    t.loaded_frame = s.frame_number;
    if (log_writes) {
      s.LogFirstLoad(t);
    }
  } else if (t.changed) {
    uint64_t hash = verify_every_frame_ ? s.Hash(t) : 0;
    if (s.Upload(t)) {  // else the old contents until it fits
      t.changed = false;
      t.hash = hash;
      t.verified_frame = s.frame_number;
    }
  } else if (verify_every_frame_ && t.verified_frame != s.frame_number) {
    t.verified_frame = s.frame_number;
    if (uint64_t hash = s.Hash(t); hash != t.hash) {
      s.stats.unrecorded++;
      if (s.stats.unrecorded_sample == UINT32_MAX) {
        s.stats.unrecorded_sample =
            t.layout.base_address ? t.layout.base_address : t.layout.mip_address;
        s.stats.unrecorded_frames = uint32_t(s.frame_number - t.loaded_frame);
      }
      if (log_writes) {
        s.LogUnrecordedChange(t);
      }
      if (s.Upload(t)) {
        t.hash = hash;
      }
    }
  }

  if (s.views_moved) {
    s.views_moved = false;
    generation_++;
    memory_generation_++;
  }
  if (!t.object && !t.home) {
    return nullptr;  // no image to be had (memory short)
  }
  cacheable = !t.changed;  // else staging was full: try again next call
  t.last_drawn_s = s.now_s;
  return s.GetSwizzledView(t, fetch.swizzle, natural);
}

gpu::View* TextureCache::State::GetSwizzledView(Texture& t, uint32_t swizzle,
                                                gpu::ImageType natural) {
  gpu::View*& view = (t.shared ? t.shared->views : t.views)[swizzle];
  if (!view) {
    auto component = [&](uint32_t i) {
      uint32_t select = (swizzle >> (3 * i)) & 7;
      // A handed pass's image isn't red and blue exchanged as a resolve's
      // copy is: the swizzle's X and Z exchanged instead.
      if (t.swap_red_blue && (select == 0 || select == 2)) {
        select ^= 2;
      }
      if (select == 4) {
        return gpu::Swizzle::kZero;
      }
      if (select >= 5) {
        return gpu::Swizzle::kOne;
      }
      return gpu::Swizzle(std::min(select, t.format.components - 1));
    };
    gpu::ViewDesc desc;
    desc.type = natural;
    for (uint32_t i = 0; i < 4; i++) {
      desc.swizzle[i] = component(i);
    }
    desc.depth_only = t.depth;
    if (t.handed) {
      std::vector<ImageView>& kept = image_views[t.object];
      for (const ImageView& v : kept) {
        if (v.desc.type == desc.type && v.desc.depth_only == desc.depth_only &&
            std::equal(std::begin(v.desc.swizzle), std::end(v.desc.swizzle),
                       std::begin(desc.swizzle))) {
          view = v.view;
          return view;
        }
      }
      view = backend->CreateView(t.object, desc);
      if (view) {
        gpu_memory::Created(gpu_memory::Object::kImageView);
        kept.push_back({desc, view});
      }
      return view;
    }
    gpu::Image* image = t.object;
    if (t.home) {
      // Living in a texture array's layer: a view of that layer alone.
      image = t.home;
      desc.base_layer = t.home_layer;
      desc.layers = 1;
    }
    view = backend->CreateView(image, desc);
    if (view) {
      gpu_memory::Created(gpu_memory::Object::kImageView);
    }
  }
  return view;
}

bool TextureCache::MoveIntoLayer(const uint32_t fetch_words[6], uint64_t serial,
                                 gpu::Image* array, uint32_t layer) {
  State& s = *state_;
  auto it = s.textures.find(KeyOf(fetch_words));
  if (it == s.textures.end()) {
    return false;
  }
  State::Texture& t = it->second;
  // Only a texture from memory with its base level (so a reload writes every
  // level of a new image, Upload), loaded and unchanged since the layer's
  // copy, with an image of its own.
  if (!t.object || t.shared || t.home || t.resolved || t.handed || !t.loaded || t.changed ||
      t.serial != serial || t.layout.cube || t.layout.layers != 1 || !t.layout.base_address ||
      t.staging_bytes > s.staging_size) {
    // (One loaded over several frames would be reloaded into an empty image
    // drawn meanwhile.)
    return false;
  }
  if (s.homes.contains({array, layer})) {
    return false;  // (the caller lets the one there leave first)
  }
  // Its own image goes once no frame in flight can use it (with its views);
  // the layer keeps the texels.
  s.retired.push_back({s.frame_number, gpu_memory::Kind::kTexture, t.object, t.memory_size, {}});
  s.RetireViews(t);
  t.object = nullptr;
  t.memory_size = 0;
  t.home = array;
  t.home_layer = layer;
  s.homes.emplace(std::make_pair(array, layer), t.key);
  generation_++;  // answers and last texture sets may hold its views
  memory_generation_++;
  return true;
}

void TextureCache::LeaveLayer(gpu::Image* array, uint32_t layer) {
  State& s = *state_;
  auto home = s.homes.find({array, layer});
  if (home == s.homes.end()) {
    return;
  }
  auto it = s.textures.find(home->second);
  if (it == s.textures.end()) {
    s.homes.erase(home);
    return;
  }
  if (!s.LeaveHome(it->second, true)) {
    // No image to copy into (memory short): the texture is left out; drawn
    // again, it loads from memory if it can (its XPR's pages may be gone).
    TextureKey key = it->first;
    s.Retire(it->second);
    for (const auto& [address, size] : it->second.ranges) {
      auto [first, last] = s.by_address.equal_range(address);
      for (auto at = first; at != last;) {
        at = at->second.second == &it->second ? s.by_address.erase(at) : std::next(at);
      }
    }
    s.textures.erase(key);
  }
  generation_++;
  memory_generation_++;
}

void TextureCache::LeaveArray(gpu::Image* array) {
  State& s = *state_;
  std::vector<uint32_t> layers;
  for (auto it = s.homes.lower_bound({array, 0}); it != s.homes.end() && it->first.first == array;
       ++it) {
    layers.push_back(it->first.second);
  }
  for (uint32_t layer : layers) {
    LeaveLayer(array, layer);
  }
}

void TextureCache::MoveArray(gpu::Image* array, gpu::Image* to, uint32_t layers) {
  State& s = *state_;
  std::vector<std::pair<uint32_t, TextureKey>> moved;
  for (auto it = s.homes.lower_bound({array, 0}); it != s.homes.end() && it->first.first == array;) {
    moved.emplace_back(it->first.second, it->second);
    it = s.homes.erase(it);
  }
  for (const auto& [layer, key] : moved) {
    auto it = s.textures.find(key);
    if (it == s.textures.end()) {
      continue;
    }
    State::Texture& t = it->second;
    if (layer >= layers) {
      // (LeaveLayer should have taken it out first.) The old array is still
      // there until the frames in flight are done: copied out of it.
      ITC_LOG_WARN("native renderer: a texture in layer {} of a texture array cut to {} layers",
                   layer, layers);
      if (!s.LeaveHome(t, true)) {
        // Its views are of the old array, destroyed after the frames in
        // flight: they go with it.
        s.RetireViews(t);
        t.home = nullptr;
        t.home_layer = 0;
        t.loaded = false;  // loaded again if its memory still holds it
      }
      continue;
    }
    s.RetireViews(t);
    t.home = to;
    s.homes.emplace(std::make_pair(to, layer), key);
  }
  if (!moved.empty()) {
    generation_++;
    memory_generation_++;
  }
}

uint32_t TextureCache::TexturesInLayers() const {
  return uint32_t(state_->homes.size());
}

uint64_t TextureCache::TakeLayerLeaves() {
  return std::exchange(state_->layer_leaves, 0);
}

bool TextureCache::GetResolveDestination(const uint32_t fetch_words[6], float scale,
                                         ResolveDestination& out) {
  State& s = *state_;
  xenos::xe_gpu_texture_fetch_t fetch = ToFetch(fetch_words);
  uint32_t page = fetch.base_address & 0x1FFFF;
  uint32_t width = fetch.size_2d.width + 1, height = fetch.size_2d.height + 1;
  uint64_t key = State::ResolveKey(page, scale);
  auto it = s.resolved.find(key);
  if (it != s.resolved.end() && (it->second.guest_format != uint32_t(fetch.format) ||
                                 it->second.layout.width != width ||
                                 it->second.layout.height != height)) {
    // Another texture at the same address: start over (the old image is
    // destroyed once the frames in flight that may use it are done).
    ITC_LOG_WARN("native renderer: resolve destination at {:08X} changed from format {} {}x{} "
                 "to format {} {}x{}",
                 page << 12, it->second.guest_format, it->second.layout.width,
                 it->second.layout.height, uint32_t(fetch.format), width, height);
    s.RetireResolveDestination(key);
    it = s.resolved.end();
  }
  if (it == s.resolved.end()) {
    State::Texture t;
    t.resolved = true;
    t.guest_format = uint32_t(fetch.format);
    if (fetch.format == xenos::TextureFormat::k_24_8 ||
        fetch.format == xenos::TextureFormat::k_24_8_FLOAT) {
      t.format = {gpu::Format::kR32Float, 1, 1, 4, 1};  // depth, as the translator samples it
    } else if (!GetFormat(fetch.format, t.format) || t.format.block_width != 1 ||
               t.format.conversion != Conversion::kNone) {
      return false;
    }
    // 16-bit normalized destinations kept as 16-bit floats: the glow's
    // history is blended into its own resolve every frame, and at high
    // frame rates (a small weight a frame, raised to the frame's share of a
    // tick) a step under half of the format's 1/65535 was lost, leaving the
    // glowing objects' last light on screen. Floats keep ~11 bits at any
    // size; the resolve clamps to 0-1, as the normalized format did.
    switch (t.format.format) {
      case gpu::Format::kR8Unorm:
      case gpu::Format::kR16Unorm:
      case gpu::Format::kR8G8Unorm:
      case gpu::Format::kR16G16Unorm:
      case gpu::Format::kR8G8B8A8Unorm:
      case gpu::Format::kA2B10G10R10Unorm:
        t.normalized = true;
        break;
      case gpu::Format::kR16G16B16A16Unorm:
        t.normalized = true;
        t.format.format = gpu::Format::kR16G16B16A16Float;
        break;
      default:
        break;
    }
    t.native_format = t.format.format;
    t.layout.width = width;
    t.layout.height = height;
    t.scale = scale;
    t.host_width = std::max(uint32_t(std::lround(width * scale)), 1u);
    t.host_height = std::max(uint32_t(std::lround(height * scale)), 1u);
    t.layout.layers = 1;
    t.layout.base_address = page << 12;
    if (!s.CreateTexture(t)) {
      return false;
    }
    ITC_LOG_INFO("native renderer: resolve destination at {:08X}: format {} {}x{} (host format {}, "
                 "{}x{}, scale {})",
                 page << 12, t.guest_format, width, height, int(t.format.format), t.host_width,
                 t.host_height, scale);
    size_t held = s.resolved.size();
    s.RetireMovedResolveDestinations(t);
    if (s.resolved.size() != held) {
      generation_++;  // answers and last texture sets may hold their views
      memory_generation_++;
    }
    it = s.resolved.emplace(key, std::move(t)).first;
    events_.created++;
  }
  State::Texture& t = it->second;
  t.last_resolved = std::chrono::steady_clock::now();
  if (State::Texture*& current = s.current[page]; current != &t || !t.loaded) {
    current = &t;
    generation_++;
    memory_generation_++;
    events_.resolve_changes++;
  }
  out = {t.object,      t.format.format, width,    height,   t.host_width,
         t.host_height, t.scale,         !t.loaded, t.handed, t.native_format,
         t.normalized, t.copied};
  t.loaded = true;  // written by the caller
  return true;
}

TextureCache::HandedImage TextureCache::HandOver(const uint32_t fetch_words[6], float scale,
                                                 const HandedImage& image, bool swap_red_blue,
                                                 float reader_scale) {
  State& s = *state_;
  xenos::xe_gpu_texture_fetch_t fetch = ToFetch(fetch_words);
  uint32_t page = fetch.base_address & 0x1FFFF;
  auto it = s.resolved.find(State::ResolveKey(page, scale));
  if (it == s.resolved.end()) {
    return {};
  }
  State::Texture& t = it->second;
  const bool was_loaded = t.loaded;
  // The views of the image it held go once no frame in flight can use them
  // (this frame's earlier draws may have sampled it).
  // (A handed image's are the image's, kept with it: State::image_views.)
  State::Retired views{s.frame_number, gpu_memory::Kind::kResolved, nullptr, 0, {}};
  for (const auto& [swizzle, view] : t.views) {
    if (view && !t.handed) {
      views.views.push_back(view);
    }
  }
  t.views.clear();
  HandedImage back;
  if (t.handed && t.format.format == image.format) {
    // A pass's image before: back to drawing (its views for sampling go).
    back = {t.object, t.format.format, t.depth};
    gpu_memory::Freed(gpu_memory::Kind::kResolved, t.memory_size);
    gpu_memory::Allocated(gpu_memory::Kind::kImage, t.memory_size);
  } else {
    // Its own image, or a handed one of another format: the backend's to
    // destroy.
    views.object = t.object;
    views.memory_size = t.memory_size;
  }
  s.retired.push_back(std::move(views));
  t.object = image.object;
  t.depth = image.depth;
  t.memory_size = s.backend->MemorySize(image.object);
  gpu_memory::Freed(gpu_memory::Kind::kImage, t.memory_size);
  gpu_memory::Allocated(gpu_memory::Kind::kResolved, t.memory_size);
  t.format.format = image.format;
  t.handed = true;
  t.swap_red_blue = swap_red_blue;
  t.reader_scale = reader_scale;
  t.loaded = true;
  // A new page or a destination not yet drawn from changes what the page's
  // address answers for textures from memory; the next image of the one
  // already drawn from it changes only its own views.
  if (State::Texture* before = s.current[page]; before != &t || !was_loaded) {
    memory_generation_++;
  }
  s.current[page] = &t;
  generation_++;  // answers and last texture sets hold the old views
  events_.resolve_changes++;
  return back;
}

bool TextureCache::RestoreResolveDestination(const uint32_t fetch_words[6], float scale,
                                             ResolveDestination& out) {
  State& s = *state_;
  xenos::xe_gpu_texture_fetch_t fetch = ToFetch(fetch_words);
  uint32_t page = fetch.base_address & 0x1FFFF;
  auto it = s.resolved.find(State::ResolveKey(page, scale));
  if (it == s.resolved.end()) {
    return false;
  }
  State::Texture& t = it->second;
  t.copied = true;
  if (t.handed) {
    s.Retire(t);
    t.object = nullptr;
    t.depth = false;
    t.views.clear();
    t.format.format = t.native_format;
    t.handed = false;
    t.swap_red_blue = false;
    t.reader_scale = 0.0f;
    t.loaded = false;
    if (!s.CreateTexture(t)) {
      return false;
    }
    generation_++;
    memory_generation_++;
  }
  return GetResolveDestination(fetch_words, scale, out);
}

bool TextureCache::HoldsHanded(const uint32_t fetch_words[6], float scale,
                               const gpu::Image* image) const {
  const State& s = *state_;
  xenos::xe_gpu_texture_fetch_t fetch = ToFetch(fetch_words);
  auto it = s.resolved.find(State::ResolveKey(fetch.base_address & 0x1FFFF, scale));
  return it != s.resolved.end() && it->second.handed && it->second.object == image;
}

void TextureCache::RetirePassImage(gpu::Image* image) {
  State& s = *state_;
  if (!image) {
    return;
  }
  // DestroyRetired destroys its kept views (image_views) with it.
  s.retired.push_back(
      {s.frame_number, gpu_memory::Kind::kImage, image, s.backend->MemorySize(image), {}});
}

float TextureCache::ReaderScale(const uint32_t fetch_words[6]) const {
  const State& s = *state_;
  xenos::xe_gpu_texture_fetch_t fetch = ToFetch(fetch_words);
  auto r = s.current.find(fetch.base_address & 0x1FFFF);
  if (r == s.current.end() || !r->second->loaded || !r->second->handed) {
    return 0.0f;
  }
  return r->second->reader_scale;
}

uint64_t TextureCache::mismatched_total() const {
  return state_->mismatched_total;
}

bool TextureCache::DecodeGuest(const uint32_t fetch_words[6],
                               std::vector<uint8_t>& out, gpu::Format& format, uint32_t& width,
                               uint32_t& height) {
  xenos::xe_gpu_texture_fetch_t fetch = ToFetch(fetch_words);
  Layout l;
  Format f;
  if (!GetLayout(fetch, l) || !l.base_address || !GetFormat(fetch.format, f) ||
      f.block_width != 1 || f.conversion != Conversion::kNone) {
    return false;
  }
  Placement p = Place(l, f, 0);
  uint32_t bytes_per_block_log2 = std::countr_zero(f.bytes_per_block);
  out.assign(size_t(l.width) * l.height * f.bytes_per_block, 0);
  for (uint32_t y = 0; y < l.height; y++) {
    uint8_t* row = out.data() + size_t(y) * l.width * f.bytes_per_block;
    for (uint32_t x = 0; x < l.width; x++) {
      uint32_t address =
          p.address + (l.tiled ? TiledOffset2D(x, y, p.pitch_blocks, bytes_per_block_log2)
                               : y * p.row_pitch_bytes + x * f.bytes_per_block);
      if (address + f.bytes_per_block <= kPhysicalMemorySize) {
        std::memcpy(row + x * f.bytes_per_block, PhysicalHostAddress(address),
                    f.bytes_per_block);
      }
    }
    SwapEndian(row, size_t(l.width) * f.bytes_per_block, fetch.endianness);
  }
  format = f.format;
  width = l.width;
  height = l.height;
  return true;
}

namespace {

ITC_FLAG_STRING(texture_filtering, "16x", "ITC",
                "The filtering of the course's and the cars' textures that have mips and that "
                "the game samples linearly with linear mips: game (its own: 2x anisotropic on "
                "the course, trilinear on the cars), bilinear, trilinear, or 2x, 4x, 8x, 16x "
                "anisotropic (as far as the GPU goes); other textures stay as the game sets "
                "them");

// --texture_filtering, read once: -1 the game's, 0 bilinear, 1 trilinear,
// else the anisotropy.
int TextureFiltering() {
  static const int setting = [] {
    const std::string& s = ITC_FLAG(texture_filtering);
    if (s == "game") return -1;
    if (s == "bilinear") return 0;
    if (s == "trilinear") return 1;
    if (s == "2x") return 2;
    if (s == "4x") return 4;
    if (s == "8x") return 8;
    if (s == "16x") return 16;
    ITC_LOG_WARN("--texture_filtering={}: not game, bilinear, trilinear, 2x, 4x, 8x or 16x; "
                 "the game's", s);
    return -1;
  }();
  return setting;
}

// A sampler as the stage's state describes it, for a texture of these
// levels (a cube map clamps to the edge). skip: the top levels
// --texture_quality left out of its image (QualitySkip), whose level 0 is
// the guest's level `skip`: the level range is moved down by it. The
// hardware picks levels from the image's own (smaller) size, so no bias.
gpu::SamplerDesc DescFromState(const render::SamplerState& state, bool cube, uint32_t min_level,
                               uint32_t max_level, bool base_level_only, uint32_t skip) {
  gpu::SamplerDesc desc;
  desc.mag_filter = state.mag_filter;
  desc.min_filter = state.min_filter;
  desc.mip_mode = state.mip_mode;
  for (uint32_t i = 0; i < 3; i++) {
    desc.address[i] = cube ? gpu::AddressMode::kClampToEdge : state.address[i];
  }
  desc.max_anisotropy = state.max_anisotropy;
  desc.mip_lod_bias = state.mip_lod_bias;
  desc.min_lod = float(min_level);
  desc.max_lod = float(state.base_level_only || base_level_only ? min_level : max_level);
  desc.border = state.border;
  if (state.world && desc.max_lod > desc.min_lod) {
    // --texture_filtering over the game's, for a world texture with mips.
    const int filtering = TextureFiltering();
    if (filtering >= 0) {
      desc.min_filter = desc.mag_filter = gpu::Filter::kLinear;
      desc.mip_mode = filtering == 0 ? gpu::MipMode::kNearest : gpu::MipMode::kLinear;
      desc.max_anisotropy = filtering >= 2 ? float(filtering) : 0.0f;
    }
  }
  // After the filtering's choice (made on the guest's levels, as at high).
  if (skip) {
    desc.min_lod = float(min_level > skip ? min_level - skip : 0);
    desc.max_lod = std::max(desc.min_lod, desc.max_lod - float(skip));
  }
  return desc;
}

// QualitySkip for a fetch constant's texture (0 when it has no layout or
// format we load).
uint32_t QualitySkipOf(const xenos::xe_gpu_texture_fetch_t& fetch, const Layout& layout) {
  Format format;
  return GetFormat(fetch.format, format) ? QualitySkip(layout, format) : 0;
}

}  // namespace

gpu::Sampler* TextureCache::GetSampler(const render::SamplerState& state,
                                       const uint32_t fetch_words[6]) {
  State& s = *state_;
  // By the fetch constant's words (the draw's copy of them, 24 bytes each in
  // one array): distinct slots for the 32 constants.
  State::LastSampler& last =
      s.last_samplers[(reinterpret_cast<uintptr_t>(fetch_words) / 24) % s.last_samplers.size()];
  if (last.sampler && last.slot == &state && last.base_level_only == base_level_only_ &&
      !std::memcmp(last.fetch, fetch_words, sizeof(last.fetch)) && last.state == state) {
    return last.sampler;
  }
  xenos::xe_gpu_texture_fetch_t fetch = ToFetch(fetch_words);
  Layout layout;
  uint32_t min_level = 0, max_level = 0, skip = 0;
  if (GetLayout(fetch, layout)) {
    min_level = layout.min_level;
    max_level = layout.max_level;
    skip = QualitySkipOf(fetch, layout);
  }
  gpu::Sampler* sampler =
      SamplerFor(DescFromState(state, fetch.dimension == xenos::DataDimension::kCube, min_level,
                               max_level, base_level_only_, skip));
  last.slot = &state;
  last.state = state;
  std::memcpy(last.fetch, fetch_words, sizeof(last.fetch));
  last.base_level_only = base_level_only_;
  last.sampler = sampler;
  return sampler;
}

bool TextureCache::DescribeSampler(const render::SamplerState& state,
                                   const uint32_t fetch_words[6], gpu::SamplerDesc& desc,
                                   uint32_t& width, uint32_t& height, uint32_t& min_level,
                                   uint32_t& max_level, bool& cube) const {
  xenos::xe_gpu_texture_fetch_t fetch = ToFetch(fetch_words);
  Layout layout;
  const bool had = GetLayout(fetch, layout);
  width = had ? layout.width : 0;
  height = had ? layout.height : 0;
  min_level = had ? layout.min_level : 0;
  max_level = had ? layout.max_level : 0;
  cube = fetch.dimension == xenos::DataDimension::kCube;
  desc = DescFromState(state, cube, min_level, max_level, base_level_only_,
                       had ? QualitySkipOf(fetch, layout) : 0);
  return had;
}

gpu::Sampler* TextureCache::SamplerFor(const gpu::SamplerDesc& desc) {
  State& s = *state_;
  // Keyed by the description's fields.
  uint64_t key = uint64_t(desc.mag_filter) | uint64_t(desc.min_filter) << 1 |
                 uint64_t(desc.mip_mode) << 2 | uint64_t(desc.address[0]) << 3 |
                 uint64_t(desc.address[1]) << 6 | uint64_t(desc.address[2]) << 9 |
                 uint64_t(desc.border) << 12 |
                 uint64_t(std::bit_cast<uint32_t>(desc.max_anisotropy) >> 23 & 0xFF) << 16 |
                 uint64_t(uint32_t(desc.min_lod) & 0xF) << 24 |
                 uint64_t(uint32_t(desc.max_lod) & 0xF) << 28 |
                 uint64_t(std::bit_cast<uint32_t>(desc.mip_lod_bias)) << 32;
  gpu::Sampler*& sampler = s.samplers[key];
  if (sampler) {
    return sampler;
  }
  sampler = s.backend->CreateSampler(desc);
  if (sampler) {
    s.stats.samplers++;
    gpu_memory::Created(gpu_memory::Object::kSampler);
  }
  return sampler;
}

uint8_t TextureCache::SwizzledSigns(const uint32_t fetch_words[6]) {
  // As the SDK's xenos::SwizzleSigns: each result component's sign
  // after the swizzle; constant components take signed only if everything
  // else is signed.
  xenos::xe_gpu_texture_fetch_t fetch = ToFetch(fetch_words);
  uint8_t signs = 0, constant_mask = 0;
  bool any_signed = false, any_not_signed = false;
  for (uint32_t i = 0; i < 4; i++) {
    uint32_t select = (fetch.swizzle >> (3 * i)) & 7;
    if (select & 4) {
      constant_mask |= uint8_t(1) << (2 * i);
      continue;
    }
    uint32_t sign = (fetch.dword_0 >> (2 + 2 * select)) & 3;
    signs |= uint8_t(sign << (2 * i));
    (sign == uint32_t(xenos::TextureSign::kSigned) ? any_signed : any_not_signed) = true;
  }
  uint32_t constants_sign = 0;
  if (constant_mask == 0b01010101) {
    if (((fetch.dword_0 >> 2) & 0xFF) == 0b01010101) {
      constants_sign = 1;
    }
  } else if (any_signed && !any_not_signed) {
    constants_sign = 1;
  }
  return uint8_t(signs | constants_sign * constant_mask);
}

TextureCache::Stats TextureCache::TakeStats() {
  Stats stats = state_->stats;
  uint32_t textures = stats.textures, samplers = stats.samplers;
  state_->stats = {};
  state_->stats.textures = textures;
  state_->stats.samplers = samplers;
  return stats;
}

}  // namespace native
