// The Direct3D 11 backend (backend.h; docs/d3d11-backend.md, step 5).

#include "gpu/d3d11/backend.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstring>
#include <format>
#include <fstream>
#include <map>
#include <mutex>
#include <span>
#include <thread>

#include <intrin.h>

#include <d3dcompiler.h>
#include <dwmapi.h>
#pragma comment(lib, "dwmapi")  // DwmGetCompositionTimingInfo

#include "base/flags.h"
#include "base/hash.h"
#include "base/log.h"
#include "base/round.h"
#include "gpu/frame_time_log.h"
#include "native/frame_costs.h"
#include "native/gpu_memory.h"
#include "native/generated_blit_frag_hlsl.h"
#include "native/generated_gamma_comp_hlsl.h"
#include "native/generated_id_frag_hlsl.h"
#include "native/generated_movie_frag_hlsl.h"
#include "native/generated_resolve_frag_hlsl.h"
#include "native/generated_resolve_ms_frag_hlsl.h"
#include "native/generated_resolve_vert_hlsl.h"
#include "native/generated_swizzle_frag_hlsl.h"

namespace gpu::d3d11 {

namespace {

// The texels' format (a depth image's typeless, for its depth and sampled
// views); also the vertex attributes'.
DXGI_FORMAT TexelFormat(Format format) {
  switch (format) {
    case Format::kR8Unorm: return DXGI_FORMAT_R8_UNORM;
    case Format::kR8G8Unorm: return DXGI_FORMAT_R8G8_UNORM;
    case Format::kR8G8B8A8Unorm: return DXGI_FORMAT_R8G8B8A8_UNORM;
    case Format::kA2B10G10R10Unorm: return DXGI_FORMAT_R10G10B10A2_UNORM;  // R low, as Vulkan's
    case Format::kR16Unorm: return DXGI_FORMAT_R16_UNORM;
    case Format::kR16G16Unorm: return DXGI_FORMAT_R16G16_UNORM;
    case Format::kR16G16B16A16Unorm: return DXGI_FORMAT_R16G16B16A16_UNORM;
    case Format::kR16Float: return DXGI_FORMAT_R16_FLOAT;
    case Format::kR16G16Float: return DXGI_FORMAT_R16G16_FLOAT;
    case Format::kR16G16B16A16Float: return DXGI_FORMAT_R16G16B16A16_FLOAT;
    case Format::kR32Float: return DXGI_FORMAT_R32_FLOAT;
    case Format::kR32G32Float: return DXGI_FORMAT_R32G32_FLOAT;
    case Format::kR32G32B32A32Float: return DXGI_FORMAT_R32G32B32A32_FLOAT;
    case Format::kR32Uint: return DXGI_FORMAT_R32_UINT;
    case Format::kR32G32Uint: return DXGI_FORMAT_R32G32_UINT;
    case Format::kR32G32B32Uint: return DXGI_FORMAT_R32G32B32_UINT;
    case Format::kR32G32B32A32Uint: return DXGI_FORMAT_R32G32B32A32_UINT;
    case Format::kD32FloatS8Uint: return DXGI_FORMAT_R32G8X24_TYPELESS;
    case Format::kD32Float: return DXGI_FORMAT_R32_TYPELESS;  // views: D32_FLOAT, R32_FLOAT
    case Format::kBC1: return DXGI_FORMAT_BC1_UNORM;
    case Format::kBC2: return DXGI_FORMAT_BC2_UNORM;
    case Format::kBC3: return DXGI_FORMAT_BC3_UNORM;
    case Format::kBC5: return DXGI_FORMAT_BC5_UNORM;
    default: return DXGI_FORMAT_UNKNOWN;
  }
}

bool IsDepth(Format format) {
  return format == Format::kD32Float || format == Format::kD32FloatS8Uint;
}
bool HasStencil(Format format) { return format == Format::kD32FloatS8Uint; }
// A depth image's views: drawn into, and sampled (its depth alone). Every
// depth target is kD32Float (native/passes.cpp): R32 typeless, viewed as
// D32_FLOAT and R32_FLOAT, which feature level 10_0 has too.
DXGI_FORMAT DepthView(Format format) {
  return HasStencil(format) ? DXGI_FORMAT_D32_FLOAT_S8X24_UINT : DXGI_FORMAT_D32_FLOAT;
}
DXGI_FORMAT DepthSampled(Format format) {
  return HasStencil(format) ? DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS : DXGI_FORMAT_R32_FLOAT;
}
bool IsCompressed(Format format) {
  return format == Format::kBC1 || format == Format::kBC2 || format == Format::kBC3 ||
         format == Format::kBC5;
}
bool IsInteger(Format format) {
  return format == Format::kR32Uint || format == Format::kR32G32Uint ||
         format == Format::kR32G32B32Uint || format == Format::kR32G32B32A32Uint;
}
// Components a format's views give (the rest read as 0, 0, 1 for G, B, A):
// a depth image's sampled view has one, the depth.
uint32_t Components(Format format) {
  switch (format) {
    case Format::kR8Unorm: case Format::kR16Unorm: case Format::kR16Float:
    case Format::kR32Float: case Format::kR32Uint: case Format::kD32FloatS8Uint:
    case Format::kD32Float:
      return 1;
    case Format::kR8G8Unorm: case Format::kR16G16Unorm: case Format::kR16G16Float:
    case Format::kR32G32Float: case Format::kR32G32Uint: case Format::kBC5:
      return 2;
    case Format::kR32G32B32Uint:
      return 3;
    default:
      return 4;
  }
}
// Can be drawn into (cleared, blitted to) as well as copied to.
bool IsRenderable(Format format) {
  return !IsDepth(format) && !IsCompressed(format) && format != Format::kR32G32B32Uint &&
         format != Format::kUndefined;
}

// Bytes a texel (a 4x4 block for the compressed formats), as Vulkan's.
uint32_t TexelBytes(Format format) {
  switch (format) {
    case Format::kR8Unorm: return 1;
    case Format::kR8G8Unorm: case Format::kR16Unorm: case Format::kR16Float: return 2;
    case Format::kR16G16B16A16Unorm: case Format::kR16G16B16A16Float: case Format::kR32G32Float:
    case Format::kR32G32Uint: case Format::kD32FloatS8Uint: case Format::kBC1: return 8;
    case Format::kR32G32B32Uint: return 12;
    case Format::kR32G32B32A32Float: case Format::kR32G32B32A32Uint: case Format::kBC2:
    case Format::kBC3: case Format::kBC5: return 16;
    case Format::kUndefined: return 0;
    default: return 4;
  }
}

// An image's bytes as D3D11 holds it, for MemorySize: each of its levels
// (a single-level target counts once, not with a mip chain's third more),
// every layer (or a 3D image's slices, halved each level) and sample. A
// compressed image held decoded counts 4 bytes a texel (2 for BC5). Drivers
// pad and align; this is the data's size.
uint64_t ImageBytes(const ImageDesc& desc, bool decoded) {
  uint32_t levels = desc.levels;
  if (!levels) {  // D3D11's 0: the whole chain
    levels = 1;
    for (uint32_t side = std::max({desc.width, desc.height, desc.depth}); side > 1; side >>= 1) {
      levels++;
    }
  }
  const bool blocks = IsCompressed(desc.format) && !decoded;
  const uint64_t texel_bytes =
      decoded ? (desc.format == Format::kBC5 ? 2 : 4) : TexelBytes(desc.format);
  uint64_t bytes = 0;
  for (uint32_t level = 0; level < levels; level++) {
    const uint32_t width = std::max(desc.width >> level, 1u);
    const uint32_t height = std::max(desc.height >> level, 1u);
    const uint64_t slices =
        desc.type == ImageType::k3D ? std::max(desc.depth >> level, 1u) : desc.layers;
    const uint64_t wide = blocks ? (width + 3) / 4 : width;
    const uint64_t high = blocks ? (height + 3) / 4 : height;
    bytes += wide * high * texel_bytes * slices;
  }
  return bytes * std::max(desc.samples, 1u);
}

// A row's and a layer's bytes in an upload: rows of `row_texels`, `rows` a
// layer (in 4x4 blocks for the compressed formats).
void Pitches(Format format, uint32_t row_texels, uint32_t rows, UINT& row_pitch,
             UINT& layer_pitch) {
  if (IsCompressed(format)) {
    row_pitch = (row_texels + 3) / 4 * TexelBytes(format);
    layer_pitch = (rows + 3) / 4 * row_pitch;
  } else {
    row_pitch = row_texels * TexelBytes(format);
    layer_pitch = rows * row_pitch;
  }
}

// BC blocks decoded (for a compressed image D3D11 can't hold as such): a
// block's 16 texels as RGBA8, or RG8 for BC5.
void DecodeColorBlock(const uint8_t* block, uint8_t out[16][4], bool opaque_only) {
  const uint16_t c0 = uint16_t(block[0] | block[1] << 8), c1 = uint16_t(block[2] | block[3] << 8);
  uint8_t colors[4][4];
  auto expand = [](uint16_t c, uint8_t* rgb) {
    rgb[0] = uint8_t(((c >> 11) & 31) * 255 / 31);
    rgb[1] = uint8_t(((c >> 5) & 63) * 255 / 63);
    rgb[2] = uint8_t((c & 31) * 255 / 31);
  };
  expand(c0, colors[0]);
  expand(c1, colors[1]);
  colors[0][3] = colors[1][3] = 255;
  if (c0 > c1 || opaque_only) {
    for (int i = 0; i < 3; i++) {
      colors[2][i] = uint8_t((2 * colors[0][i] + colors[1][i] + 1) / 3);
      colors[3][i] = uint8_t((colors[0][i] + 2 * colors[1][i] + 1) / 3);
    }
    colors[2][3] = colors[3][3] = 255;
  } else {
    for (int i = 0; i < 3; i++) {
      colors[2][i] = uint8_t((colors[0][i] + colors[1][i] + 1) / 2);
      colors[3][i] = 0;
    }
    colors[2][3] = 255;
    colors[3][3] = 0;
  }
  const uint32_t indices = uint32_t(block[4] | block[5] << 8 | block[6] << 16 | block[7] << 24);
  for (int t = 0; t < 16; t++) {
    std::memcpy(out[t], colors[(indices >> (2 * t)) & 3], 4);
  }
}

// A BC3 or BC5 channel block (8 bytes): 16 values.
void DecodeChannelBlock(const uint8_t* block, uint8_t out[16]) {
  const uint32_t a0 = block[0], a1 = block[1];
  uint8_t values[8] = {uint8_t(a0), uint8_t(a1)};
  if (a0 > a1) {
    for (uint32_t i = 1; i < 7; i++) {
      values[i + 1] = uint8_t(((7 - i) * a0 + i * a1 + 3) / 7);
    }
  } else {
    for (uint32_t i = 1; i < 5; i++) {
      values[i + 1] = uint8_t(((5 - i) * a0 + i * a1 + 2) / 5);
    }
    values[6] = 0;
    values[7] = 255;
  }
  uint64_t bits = 0;
  for (int i = 0; i < 6; i++) {
    bits |= uint64_t(block[2 + i]) << (8 * i);
  }
  for (int t = 0; t < 16; t++) {
    out[t] = values[(bits >> (3 * t)) & 7];
  }
}

// Rows of blocks (row_pitch bytes a row of blocks) into texels, `width` x
// `height` of them, `texel_bytes` (4, or 2 for BC5) each, rows of `out_pitch`.
void DecodeBlocks(Format format, const uint8_t* in, uint32_t row_pitch, uint32_t width,
                  uint32_t height, uint8_t* out, uint32_t out_pitch) {
  const uint32_t block_bytes = format == Format::kBC1 ? 8 : 16;
  for (uint32_t by = 0; by * 4 < height; by++) {
    for (uint32_t bx = 0; bx * 4 < width; bx++) {
      const uint8_t* block = in + size_t(by) * row_pitch + size_t(bx) * block_bytes;
      uint8_t texels[16][4];
      if (format == Format::kBC5) {
        uint8_t red[16], green[16];
        DecodeChannelBlock(block, red);
        DecodeChannelBlock(block + 8, green);
        for (int t = 0; t < 16; t++) {
          texels[t][0] = red[t];
          texels[t][1] = green[t];
        }
      } else if (format == Format::kBC1) {
        DecodeColorBlock(block, texels, false);
      } else {
        DecodeColorBlock(block + 8, texels, true);
        if (format == Format::kBC2) {
          for (int t = 0; t < 16; t++) {
            texels[t][3] = uint8_t(((block[t / 2] >> (4 * (t & 1))) & 15) * 17);
          }
        } else {
          uint8_t alpha[16];
          DecodeChannelBlock(block, alpha);
          for (int t = 0; t < 16; t++) {
            texels[t][3] = alpha[t];
          }
        }
      }
      const uint32_t bytes = format == Format::kBC5 ? 2 : 4;
      for (uint32_t t = 0; t < 16; t++) {
        const uint32_t x = bx * 4 + t % 4, y = by * 4 + t / 4;
        if (x < width && y < height) {
          std::memcpy(out + size_t(y) * out_pitch + size_t(x) * bytes, texels[t], bytes);
        }
      }
    }
  }
}

// Where a frame of `source`'s shape goes in `target`: as large as fits,
// centered (as the Vulkan backend's FitOffsets).
Rect Fit(Extent2D source, Extent2D target) {
  uint64_t width = target.width, height = target.height;
  if (uint64_t(target.width) * source.height > uint64_t(target.height) * source.width) {
    width = (uint64_t(target.height) * source.width + source.height / 2) / source.height;
  } else {
    height = (uint64_t(target.width) * source.height + source.width / 2) / source.width;
  }
  return {int32_t((target.width - width) / 2), int32_t((target.height - height) / 2),
          uint32_t(width), uint32_t(height)};
}

D3D11_BLEND Blend(BlendFactor factor, bool alpha) {
  using F = BlendFactor;
  switch (factor) {
    case F::kZero: return D3D11_BLEND_ZERO;
    case F::kOne: return D3D11_BLEND_ONE;
    // An alpha factor can't be a color one in D3D: the same value's alpha.
    case F::kSrcColor: return alpha ? D3D11_BLEND_SRC_ALPHA : D3D11_BLEND_SRC_COLOR;
    case F::kOneMinusSrcColor: return alpha ? D3D11_BLEND_INV_SRC_ALPHA : D3D11_BLEND_INV_SRC_COLOR;
    case F::kSrcAlpha: return D3D11_BLEND_SRC_ALPHA;
    case F::kOneMinusSrcAlpha: return D3D11_BLEND_INV_SRC_ALPHA;
    case F::kDstColor: return alpha ? D3D11_BLEND_DEST_ALPHA : D3D11_BLEND_DEST_COLOR;
    case F::kOneMinusDstColor:
      return alpha ? D3D11_BLEND_INV_DEST_ALPHA : D3D11_BLEND_INV_DEST_COLOR;
    case F::kDstAlpha: return D3D11_BLEND_DEST_ALPHA;
    case F::kOneMinusDstAlpha: return D3D11_BLEND_INV_DEST_ALPHA;
    // The constant: D3D has one factor for all four (the constant's alpha
    // for color is given by setting the factor's color to its alpha).
    case F::kConstantColor: case F::kConstantAlpha: return D3D11_BLEND_BLEND_FACTOR;
    case F::kOneMinusConstantColor: case F::kOneMinusConstantAlpha:
      return D3D11_BLEND_INV_BLEND_FACTOR;
    case F::kSrcAlphaSaturate: return D3D11_BLEND_SRC_ALPHA_SAT;
  }
  return D3D11_BLEND_ONE;
}

D3D11_BLEND_OP BlendOperation(BlendOp op) {
  switch (op) {
    case BlendOp::kAdd: return D3D11_BLEND_OP_ADD;
    case BlendOp::kSubtract: return D3D11_BLEND_OP_SUBTRACT;
    case BlendOp::kReverseSubtract: return D3D11_BLEND_OP_REV_SUBTRACT;
    case BlendOp::kMin: return D3D11_BLEND_OP_MIN;
    case BlendOp::kMax: return D3D11_BLEND_OP_MAX;
  }
  return D3D11_BLEND_OP_ADD;
}

D3D11_TEXTURE_ADDRESS_MODE Address(AddressMode mode) {
  switch (mode) {
    case AddressMode::kRepeat: return D3D11_TEXTURE_ADDRESS_WRAP;
    case AddressMode::kMirroredRepeat: return D3D11_TEXTURE_ADDRESS_MIRROR;
    case AddressMode::kClampToEdge: return D3D11_TEXTURE_ADDRESS_CLAMP;
    case AddressMode::kClampToBorder: return D3D11_TEXTURE_ADDRESS_BORDER;
    case AddressMode::kMirrorClampToEdge: return D3D11_TEXTURE_ADDRESS_MIRROR_ONCE;
  }
  return D3D11_TEXTURE_ADDRESS_WRAP;
}

// Without ClearView (D3D11.0): a constant color drawn over part of a target.
constexpr char kClearHlsl[] = R"hlsl(cbuffer Constants : register(b0) { float4 color; };
float4 main() : SV_Target0 { return color; }
)hlsl";

// Whether this is Windows 8 or later, by RtlGetVersion (GetVersionEx's
// answer depends on the executable's manifest).
bool WindowsAtLeast8() {
  using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
  static const bool at_least = [] {
    OSVERSIONINFOW info{};
    info.dwOSVersionInfoSize = sizeof(info);
    const auto get = reinterpret_cast<RtlGetVersionFn>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion")));
    if (!get || get(&info) != 0) {
      return true;
    }
    return info.dwMajorVersion > 6 || (info.dwMajorVersion == 6 && info.dwMinorVersion >= 2);
  }();
  return at_least;
}

// A feature level as Direct3D names it (11_0).
std::string LevelName(D3D_FEATURE_LEVEL level) {
  return std::format("{}_{}", (uint32_t(level) >> 12) & 0xF, (uint32_t(level) >> 8) & 0xF);
}

// A clear value's bits as D3D's floats: an integer format's as numbers.
void ClearFloats(Format format, const uint32_t bits[4], float out[4]) {
  for (int i = 0; i < 4; i++) {
    out[i] = IsInteger(format) ? float(bits[i]) : std::bit_cast<float>(bits[i]);
  }
}

// An address no object has: what Backend::bound_ holds where what's bound
// isn't known.
template <typename T>
T* Stale() {
  return reinterpret_cast<T*>(~uintptr_t(0));
}

// The range of [0, n) where `now` differs from `held` (first, end), or
// first == n where it doesn't.
template <typename T>
void ChangedRange(T* const* now, T* const* held, uint32_t n, uint32_t& first, uint32_t& end) {
  first = 0;
  while (first < n && now[first] == held[first]) {
    first++;
  }
  end = n;
  while (end > first && now[end - 1] == held[end - 1]) {
    end--;
  }
}

}  // namespace

size_t Backend::DescHash::operator()(const PipelineDesc& desc) const {
  return size_t(base::Hash64(&desc, sizeof(desc)));
}

Backend::Backend(const Options& options) : options_(options) {
  frames_ = std::vector<Frame>(std::max<uint32_t>(options.frames_in_flight, 1));
  ForgetBound();
}

// Nothing bound is known: every piece set again by its next call.
// --log_d3d11_stalls: each kind of backend call's time in a frame (by the
// TSC, rated against the steady clock each frame), and on a frame much
// longer than the usual one, where its time went. A kind's time includes
// the kinds inside it (a draw's includes its constants' and the driver's
// draw); "in the backend" counts only the outermost.
ITC_FLAG_BOOL(log_d3d11_stalls, false, "ITC",
              "On D3D11, log where a frame much longer than usual spent its time in the "
              "backend: each kind of call's total, count and longest");

namespace call_times {
enum Kind {
  kBeginFrame, kWaitFrame, kReadbacks, kEndFrame, kPresent, kCreate, kCreateImage, kCreateView,
  kDestroy, kUploadImage, kUploadBuffer, kWriteStream, kGetPipeline, kTextureSet,
  kBindResources, kSetBlocks, kConstants, kFlushDraw, kDraw, kDriverDraw, kBeginPass, kEndPass,
  kClear, kCopy, kResolve, kOwnDraws, kCount
};
constexpr const char* kNames[kCount] = {
    "BeginFrame", "waiting for an old frame", "readbacks", "EndFrame", "Present", "creating",
    "creating images", "creating views", "destroying", "image uploads", "buffer uploads",
    "stream writes", "pipelines", "texture sets", "binding", "constant blocks bound",
    "constant blocks written", "draw state", "draws", "the driver's draw calls", "BeginPass",
    "EndPass", "clears", "copies", "resolves", "own draws"};
struct Stat {
  uint64_t total = 0, longest = 0;
  uint32_t count = 0;
};
bool g_on = false;
Stat g_stats[kCount];
int g_depth = 0;
uint64_t g_inside = 0;
uint64_t g_frame_tsc = 0;
std::chrono::steady_clock::time_point g_frame_time{};
double g_usual_ms = 0;

struct Scope {
  explicit Scope(Kind k) : kind(k) {
    if (g_on) {
      top = g_depth++ == 0;
      start = __rdtsc();
    }
  }
  ~Scope() {
    if (!g_on || !start) {
      return;
    }
    const uint64_t took = __rdtsc() - start;
    Stat& st = g_stats[kind];
    st.total += took;
    st.longest = std::max(st.longest, took);
    st.count++;
    g_depth--;
    if (top) {
      g_inside += took;
    }
  }
  Kind kind;
  bool top = false;
  uint64_t start = 0;
};

void EndOfFrame() {
  const bool on = ITC_FLAG(log_d3d11_stalls) || gpu::LogFrameCosts();
  const uint64_t tsc = __rdtsc();
  const auto now = std::chrono::steady_clock::now();
  if (gpu::LogFrameCosts()) {
    // This frame's time in the backend, its waits for the GPU apart.
    double inside = -1, wait = -1;
    if (g_on && g_frame_tsc && tsc > g_frame_tsc) {
      const double ms = std::chrono::duration<double, std::milli>(now - g_frame_time).count();
      const double per_ms = double(tsc - g_frame_tsc) / ms;
      wait = double(g_stats[kWaitFrame].total) / per_ms;
      inside = double(g_inside) / per_ms - wait;
    }
    gpu::FrameCost_Submit(inside, wait);
  }
  if (g_on && ITC_FLAG(log_d3d11_stalls) && g_frame_tsc && tsc > g_frame_tsc) {
    const double ms = std::chrono::duration<double, std::milli>(now - g_frame_time).count();
    const double per_ms = double(tsc - g_frame_tsc) / ms;
    if (g_usual_ms > 0 && ms > 40.0 && ms > 2.5 * g_usual_ms) {
      int order[kCount];
      for (int i = 0; i < kCount; i++) {
        order[i] = i;
      }
      std::sort(order, order + kCount,
                [](int a, int b) { return g_stats[a].total > g_stats[b].total; });
      std::string top;
      for (int i = 0; i < 8 && g_stats[order[i]].total; i++) {
        const Stat& st = g_stats[order[i]];
        top += std::format("{}{} {:.1f} ms ({}, longest {:.1f})", i ? "; " : "", kNames[order[i]],
                           double(st.total) / per_ms, st.count, double(st.longest) / per_ms);
      }
      ITC_LOG_INFO(
          "D3D11 stall: frame {:.1f} ms (usual {:.1f}): in the backend {:.1f} ms, outside "
          "{:.1f} | {}",
          ms, g_usual_ms, double(g_inside) / per_ms, ms - double(g_inside) / per_ms, top);
    }
    g_usual_ms = g_usual_ms > 0 ? g_usual_ms * 0.95 + std::min(ms, 2 * g_usual_ms) * 0.05 : ms;
  }
  for (Stat& st : g_stats) {
    st = {};
  }
  g_inside = 0;
  g_depth = 0;
  g_frame_tsc = tsc;
  g_frame_time = now;
  g_on = on;
}
}  // namespace call_times

void Backend::ForgetBound() {
  bound_.layout = Stale<ID3D11InputLayout>();
  bound_.topology = D3D11_PRIMITIVE_TOPOLOGY(-1);
  bound_.vertex_shader = Stale<ID3D11VertexShader>();
  bound_.pixel_shader = Stale<ID3D11PixelShader>();
  bound_.depth = Stale<ID3D11DepthStencilState>();
  bound_.blend = Stale<ID3D11BlendState>();
  bound_.raster = Stale<ID3D11RasterizerState>();
  bound_.vertex_info = Stale<ID3D11Buffer>();
  viewport_known_ = scissor_known_ = false;
  std::fill(std::begin(bound_.vertex_buffers), std::end(bound_.vertex_buffers),
            Stale<ID3D11Buffer>());
  bound_.index = Stale<ID3D11Buffer>();
  for (int s = 0; s < 2; s++) {
    std::fill(std::begin(bound_.constants[s]), std::end(bound_.constants[s]),
              Stale<ID3D11Buffer>());
    std::fill(std::begin(bound_.views[s]), std::end(bound_.views[s]),
              Stale<ID3D11ShaderResourceView>());
    std::fill(std::begin(bound_.samplers[s]), std::end(bound_.samplers[s]),
              Stale<ID3D11SamplerState>());
    stage_view_counts_[s] = 32;  // every slot set at the next apply
  }
}

// The stages' views unknown (an image bound as a target or UAV is unbound
// by D3D11 wherever it was a texture).
void Backend::ForgetViews() {
  for (int s = 0; s < 2; s++) {
    std::fill(bound_.views[s], bound_.views[s] + stage_view_counts_[s],
              Stale<ID3D11ShaderResourceView>());
  }
}

Backend::~Backend() {
  if (context_) {
    context_->ClearState();
    context_->Flush();
  }
}

// The device and swapchain are made here, on the window's thread (DXGI
// talks to the window's thread while making a swapchain), then used on the
// render thread alone.
std::string Backend::AttachWindow(SDL_Window* window) {
  window_ = window;
  HWND hwnd = static_cast<HWND>(SDL_GetPointerProperty(
      SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
  if (!hwnd) {
    return "D3D11: the window has no HWND";
  }
  if (!CreateDeviceAndSwapchain(hwnd)) {
    return init_error_.empty() ? "D3D11: couldn't create the device" : init_error_;
  }
  return {};
}

bool Backend::CreateDeviceAndSwapchain(HWND hwnd) {
  HMODULE compiler = LoadLibraryA("d3dcompiler_47.dll");
  compile_ = compiler ? reinterpret_cast<CompileFn>(GetProcAddress(compiler, "D3DCompile"))
                      : nullptr;
  if (!compile_) {
    init_error_ = "D3D11: d3dcompiler_47.dll (D3DCompile) not found";
    return false;
  }
  UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
  if (options_.debug) {
    flags |= D3D11_CREATE_DEVICE_DEBUG;
  }
  // Feature level 11_0 (Fermi's) has everything; 10_1 and 10_0 (Direct3D
  // 10-class GPUs) run with less (see backend.h). Without D3D11.1's runtime
  // (Windows 7 without its Platform Update) a list naming 11_1 is refused
  // (E_INVALIDARG): tried again without it. --d3d11_feature_level names one
  // level alone.
  const D3D_FEATURE_LEVEL all_levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0,
                                          D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
  const D3D_FEATURE_LEVEL* levels = all_levels;
  UINT level_count = UINT(std::size(all_levels));
  if (options_.feature_level != D3D_FEATURE_LEVEL(0)) {
    levels = &options_.feature_level;
    level_count = 1;
  }
  const D3D_DRIVER_TYPE driver = options_.warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE;
  D3D_FEATURE_LEVEL level{};
  auto create = [&] {
    HRESULT hr = D3D11CreateDevice(nullptr, driver, nullptr, flags, levels, level_count,
                                   D3D11_SDK_VERSION, &device_, &level, &context_);
    if (hr == E_INVALIDARG && level_count > 1 && levels[0] == D3D_FEATURE_LEVEL_11_1) {
      hr = D3D11CreateDevice(nullptr, driver, nullptr, flags, levels + 1, level_count - 1,
                             D3D11_SDK_VERSION, &device_, &level, &context_);
    }
    return hr;
  };
  HRESULT hr = create();
  if (FAILED(hr) && options_.debug) {
    ITC_LOG_WARN("D3D11: no debug layer; without it");
    flags &= ~D3D11_CREATE_DEVICE_DEBUG;
    hr = create();
  }
  if (FAILED(hr)) {
    init_error_ = std::format("D3D11: D3D11CreateDevice: {:08X}", uint32_t(hr));
    return false;
  }
  level_ = level;
  if (level_ == D3D_FEATURE_LEVEL_10_1) {
    vertex_profile_ = "vs_4_1";
    pixel_profile_ = "ps_4_1";
  } else if (level_ < D3D_FEATURE_LEVEL_10_1) {
    vertex_profile_ = "vs_4_0";
    pixel_profile_ = "ps_4_0";
  }
  // D3D11.1's constant buffer offsets where the driver has them (WDDM 1.2,
  // Windows 8 on); else each block in a buffer of its own.
  D3D11_FEATURE_DATA_D3D11_OPTIONS features{};
  if (!options_.as_windows_7 && SUCCEEDED(context_.As(&context1_)) &&
      SUCCEEDED(device_->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS, &features,
                                             sizeof(features)))) {
    constant_offsets_ = features.ConstantBufferOffsetting &&
                        features.MapNoOverwriteOnDynamicConstantBuffer;
  }
  ComPtr<IDXGIDevice> dxgi_device;
  ComPtr<IDXGIAdapter> adapter;
  ComPtr<IDXGIFactory> factory;
  if (FAILED(device_.As(&dxgi_device)) || FAILED(dxgi_device->GetAdapter(&adapter)) ||
      FAILED(adapter->GetParent(IID_PPV_ARGS(&factory)))) {
    init_error_ = "D3D11: no DXGI factory";
    return false;
  }
  DXGI_ADAPTER_DESC adapter_desc{};
  adapter->GetDesc(&adapter_desc);
  // The driver's memory budget for the log, where DXGI 1.4 is (Windows 10
  // on): left null without it, and the log goes without.
  if (FAILED(adapter.As(&adapter3_))) {
    adapter3_.Reset();
  }
  char name[128] = {};
  WideCharToMultiByte(CP_UTF8, 0, adapter_desc.Description, -1, name, sizeof(name) - 1, nullptr,
                      nullptr);
  ComPtr<IDXGIFactory5> factory5;
  BOOL tearing = FALSE;
  if (!options_.as_windows_7 && SUCCEEDED(factory.As(&factory5)) &&
      SUCCEEDED(factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tearing,
                                              sizeof(tearing)))) {
    tearing_ = tearing;
  }
  int width = 0, height = 0;
  SDL_GetWindowSizeInPixels(window_, &width, &height);
  const UINT swap_width = UINT(std::max(width, 1)), swap_height = UINT(std::max(height, 1));
  // The flip model: FLIP_DISCARD (Windows 10 on), else FLIP_SEQUENTIAL
  // (Windows 8 on); both through IDXGIFactory2. Not on Windows 7: its
  // Platform Update has IDXGIFactory2 and accepted FLIP_SEQUENTIAL there
  // (a GTX 550 Ti, 2026-11-29), but the flip model isn't Windows 7's.
  const char* model = nullptr;
  ComPtr<IDXGIFactory2> factory2;
  if (!options_.as_windows_7 && WindowsAtLeast8() && SUCCEEDED(factory.As(&factory2))) {
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = swap_width;
    desc.Height = swap_height;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    desc.Flags = tearing_ ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;
    ComPtr<IDXGISwapChain1> swapchain;
    hr = factory2->CreateSwapChainForHwnd(device_.Get(), hwnd, &desc, nullptr, nullptr,
                                          &swapchain);
    model = "flip discard";
    if (FAILED(hr)) {
      tearing_ = false;
      desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
      desc.Flags = 0;
      hr = factory2->CreateSwapChainForHwnd(device_.Get(), hwnd, &desc, nullptr, nullptr,
                                            &swapchain);
      model = "flip sequential";
    }
    if (SUCCEEDED(hr)) {
      swapchain_ = swapchain;
    }
  }
  // Windows 7: the bitblt model, as D3D11 first had it.
  if (!swapchain_) {
    tearing_ = false;
    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferDesc.Width = swap_width;
    desc.BufferDesc.Height = swap_height;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 1;
    desc.OutputWindow = hwnd;
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    hr = factory->CreateSwapChain(device_.Get(), &desc, &swapchain_);
    model = "bitblt discard";
    if (FAILED(hr)) {
      init_error_ = std::format("D3D11: CreateSwapChain: {:08X}", uint32_t(hr));
      return false;
    }
  }
  factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);  // SDL handles fullscreen
  if (options_.vsync) {
    tearing_ = false;
  }
  // The frames queued: Present blocks past them, the only wait for the GPU
  // (Backend::WaitFrame's comment). With vsync one frame ahead at most: with
  // a sync interval of 1 and a frame cap a little faster than the screen (60
  // against 59.94 Hz), the queue would otherwise fill and hold every frame
  // three refreshes late. Without, the frames in flight (DXGI's default 3).
  {
    ComPtr<IDXGIDevice1> dxgi_device1;
    if (SUCCEEDED(device_.As(&dxgi_device1))) {
      dxgi_device1->SetMaximumFrameLatency(
          options_.vsync ? 1 : std::clamp<UINT>(UINT(frames_.size()), 1, 16));
    }
  }
  ITC_LOG_INFO("D3D11: {}{} (feature level {}; D3D11.1 {}; constant buffer offsets {}; {} swap "
               "chain{}{})",
               name, options_.warp ? " (WARP)" : "", LevelName(level),
               context1_ ? "there" : "not there",
               constant_offsets_ ? "used" : "not used", model,
               tearing_ ? ", tearing" : "", options_.vsync ? ", vsync" : "");
  output_size_ = {swap_width, swap_height};
  shared_output_size_.store(output_size_);
  return UpdateBackBuffer();
}

bool Backend::UpdateBackBuffer() {
  back_buffer_.Reset();
  ComPtr<ID3D11Texture2D> buffer;
  if (FAILED(swapchain_->GetBuffer(0, IID_PPV_ARGS(&buffer))) ||
      FAILED(device_->CreateRenderTargetView(buffer.Get(), nullptr, &back_buffer_))) {
    ITC_LOG_ERROR("D3D11: the swapchain's image has no target view");
    return false;
  }
  // Its buffers for --log_memory_use: 4 bytes a pixel (R8G8B8A8) each.
  DXGI_SWAP_CHAIN_DESC desc{};
  if (SUCCEEDED(swapchain_->GetDesc(&desc))) {
    if (swapchain_bytes_) {
      native::gpu_memory::Freed(native::gpu_memory::Kind::kSwapchain, swapchain_bytes_);
    }
    swapchain_bytes_ = uint64_t(std::max<UINT>(desc.BufferCount, 1)) * desc.BufferDesc.Width *
                       desc.BufferDesc.Height * 4;
    native::gpu_memory::Allocated(native::gpu_memory::Kind::kSwapchain, swapchain_bytes_);
  }
  return true;
}

std::string Backend::DescribeMemoryBudget() {
  if (!adapter3_) {
    return {};
  }
  // Local: the GPU's own memory; non-local: system memory it reaches. Usage
  // is this process's, the budget what the OS gives it now.
  DXGI_QUERY_VIDEO_MEMORY_INFO local{}, non_local{};
  if (FAILED(adapter3_->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &local)) ||
      FAILED(adapter3_->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL,
                                             &non_local))) {
    return {};
  }
  return std::format("local {:.1f} MB used of {:.1f} MB budget; non-local {:.1f} MB used of "
                     "{:.1f} MB budget (DXGI)",
                     local.CurrentUsage / 1048576.0, local.Budget / 1048576.0,
                     non_local.CurrentUsage / 1048576.0, non_local.Budget / 1048576.0);
}

bool Backend::Init() {
  if (!device_) {
    return false;
  }
  for (Frame& frame : frames_) {
    D3D11_QUERY_DESC query{D3D11_QUERY_EVENT, 0};
    if (FAILED(device_->CreateQuery(&query, &frame.done))) {
      return false;
    }
    if (gpu::LogGpuFrameTime() || gpu::LogFrameCosts()) {
      D3D11_QUERY_DESC disjoint{D3D11_QUERY_TIMESTAMP_DISJOINT, 0};
      D3D11_QUERY_DESC timestamp{D3D11_QUERY_TIMESTAMP, 0};
      if (FAILED(device_->CreateQuery(&disjoint, &frame.disjoint)) ||
          FAILED(device_->CreateQuery(&timestamp, &frame.started)) ||
          FAILED(device_->CreateQuery(&timestamp, &frame.ended))) {
        ITC_LOG_WARN("D3D11: no timestamp queries for --log_gpu_frame_time");
        frame.disjoint.Reset();
      }
    }
  }
  return CreateOwnResources();
}

void Backend::OpenDiskCache(const std::filesystem::path& directory) {
  cache_directory_ = directory / "d3d11_shaders";
  std::error_code error;
  std::filesystem::create_directories(cache_directory_, error);
}

// The compiler's flags, part of each shader's key so blobs compiled with
// other flags (the default level 1, before) aren't taken from the disk cache.
constexpr UINT kCompileFlags = D3DCOMPILE_OPTIMIZATION_LEVEL3;

uint64_t Backend::ShaderKey(const char* hlsl, const char* profile, const Defines& defines) {
  uint64_t key = base::Hash64(hlsl, std::strlen(hlsl));
  key = base::Hash64(profile, std::strlen(profile), key);
  const UINT flags = kCompileFlags;
  key = base::Hash64(&flags, sizeof(flags), key);
  for (const auto& [name, value] : defines) {
    key = base::Hash64(name.data(), name.size(), key);
    key = base::Hash64(value.data(), value.size(), key ^ 0x9E3779B97F4A7C15ull);
  }
  return key;
}

// Shaders: each HLSL with its defines compiled once, kept in memory and on
// disk by the hash of all of it.
std::vector<uint8_t> Backend::Compile(
    const char* hlsl, const char* profile,
    const std::vector<std::pair<std::string, std::string>>& defines, bool* compiled) {
  // The render thread's pipelines and, with the submit thread, its own
  // passes' (the gamma pass, made at its first use).
  std::lock_guard lock(compile_mutex_);
  const uint64_t key = ShaderKey(hlsl, profile, defines);
  if (auto found = compiled_.find(key); found != compiled_.end()) {
    return found->second;
  }
  if (shader_listener_) {
    shader_listener_(hlsl, profile, defines);
  }
  std::filesystem::path file;
  if (!cache_directory_.empty()) {
    file = cache_directory_ / std::format("{:016X}.dxbc", key);
    std::ifstream in(file, std::ios::binary);
    if (in) {
      std::vector<uint8_t> code((std::istreambuf_iterator<char>(in)),
                                std::istreambuf_iterator<char>());
      if (!code.empty()) {
        return compiled_[key] = std::move(code);
      }
    }
  }
  std::vector<D3D_SHADER_MACRO> macros;
  for (const auto& [name, value] : defines) {
    macros.push_back({name.c_str(), value.c_str()});
  }
  macros.push_back({nullptr, nullptr});
  if (compiled) {
    *compiled = true;
  }
  ComPtr<ID3DBlob> code, errors;
  HRESULT hr = compile_(hlsl, std::strlen(hlsl), nullptr, macros.data(), nullptr, "main", profile,
                        kCompileFlags, 0, &code, &errors);
  if (FAILED(hr)) {
    ITC_LOG_ERROR("D3D11: a {} shader didn't compile: {}", profile,
                  errors ? static_cast<const char*>(errors->GetBufferPointer()) : "");
    return {};
  }
  const uint8_t* bytes = static_cast<const uint8_t*>(code->GetBufferPointer());
  std::vector<uint8_t> result(bytes, bytes + code->GetBufferSize());
  if (!file.empty()) {
    std::ofstream out(file, std::ios::binary);
    out.write(reinterpret_cast<const char*>(result.data()), std::streamsize(result.size()));
  }
  return compiled_[key] = std::move(result);
}

bool Backend::MakeOwnPass(OwnPass& pass, const char* hlsl, uint32_t constants_size) {
  std::vector<uint8_t> code = Compile(hlsl, pixel_profile_, {});
  if (code.empty() ||
      FAILED(device_->CreatePixelShader(code.data(), code.size(), nullptr, &pass.pixel))) {
    return false;
  }
  if (constants_size) {
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = (constants_size + 15) & ~15u;
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(device_->CreateBuffer(&desc, nullptr, &pass.constants))) {
      return false;
    }
    pass.constants_size = constants_size;
  }
  return true;
}

bool Backend::CreateOwnResources() {
  std::vector<uint8_t> code = Compile(k_hlsl_resolve_vert, vertex_profile_, {});
  if (code.empty() || FAILED(device_->CreateVertexShader(code.data(), code.size(), nullptr,
                                                         &fullscreen_vertex_))) {
    return false;
  }
  // No multisampled resolve at feature level 10_0, where MSAA is off
  // (MaxSamples).
  if (!MakeOwnPass(resolve_, k_hlsl_resolve_frag, 24) ||
      (level_ >= D3D_FEATURE_LEVEL_10_1 &&
       !MakeOwnPass(resolve_ms_, k_hlsl_resolve_ms_frag, 24)) ||
      !MakeOwnPass(movie_, k_hlsl_movie_frag, 16) || !MakeOwnPass(blit_, k_hlsl_blit_frag, 32) ||
      !MakeOwnPass(swizzle_, k_hlsl_swizzle_frag, 24) ||
      (!context1_ && !MakeOwnPass(clear_, kClearHlsl, 16))) {
    ITC_LOG_ERROR("D3D11: the backend's own shaders couldn't be made");
    return false;
  }
  code = Compile(k_hlsl_id_frag, pixel_profile_, {});
  if (code.empty() ||
      FAILED(device_->CreatePixelShader(code.data(), code.size(), nullptr, &id_pixel_))) {
    return false;
  }
  D3D11_BUFFER_DESC buffer{};
  buffer.ByteWidth = 16;
  buffer.Usage = D3D11_USAGE_DYNAMIC;
  buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
  buffer.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
  if (FAILED(device_->CreateBuffer(&buffer, nullptr, &id_constants_))) {
    return false;
  }
  buffer.Usage = D3D11_USAGE_DEFAULT;
  buffer.CPUAccessFlags = 0;
  const int32_t zero[4] = {};
  D3D11_SUBRESOURCE_DATA initial{zero, 0, 0};
  if (FAILED(device_->CreateBuffer(&buffer, &initial, &vertex_info_buffer_))) {
    return false;
  }
  vertex_info_[0] = vertex_info_[1] = 0;
  // The triangle fans' index buffer is made at the first fan drawn (Draw):
  // no draw uses fans now, so it would only hold 4 MiB of GPU memory.
  D3D11_SAMPLER_DESC sampler{};
  sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
  sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
  sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
  sampler.MaxLOD = 0.0f;
  if (FAILED(device_->CreateSamplerState(&sampler, &point_sampler_))) {
    return false;
  }
  sampler.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
  if (FAILED(device_->CreateSamplerState(&sampler, &linear_sampler_))) {
    return false;
  }
  D3D11_RASTERIZER_DESC raster{};
  raster.FillMode = D3D11_FILL_SOLID;
  raster.CullMode = D3D11_CULL_NONE;
  raster.DepthClipEnable = TRUE;
  raster.ScissorEnable = TRUE;
  if (FAILED(device_->CreateRasterizerState(&raster, &own_rasterizer_))) {
    return false;
  }
  D3D11_DEPTH_STENCIL_DESC depth{};
  if (FAILED(device_->CreateDepthStencilState(&depth, &no_depth_))) {
    return false;
  }
  D3D11_BLEND_DESC blend{};
  blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
  if (FAILED(device_->CreateBlendState(&blend, &no_blend_))) {
    return false;
  }
  return true;
}

// Frames: nothing waits for the GPU at a frame's start. DXGI throttles the
// frames queued (SetMaximumFrameLatency: 1 with vsync, 2 without, the frames
// in flight), Present blocking in the driver; the dynamic buffers discard on
// each frame's first map (the driver renames them while the GPU reads the
// old memory); uploads are UpdateSubresource, copied at the call; D3D11
// keeps a released object until the GPU is done with it; and a readback's
// Map(READ) waits for its copy itself. Only timestamps wait for their frame
// (WaitFrame), to be read when the slot comes round again. (Waited for
// every frame until 2026-12-19: a polling wait whose Sleep(1) took ~15.6 ms
// on Windows 10 and later, docs/less-threads.md.)
void Backend::WaitFrame(Frame& frame) {
  call_times::Scope call_time(call_times::kWaitFrame);
  if (!frame.submitted) {
    return;
  }
  WaitQuery(frame.done.Get());
  frame.submitted = false;
}

void Backend::WaitQuery(ID3D11Query* query) {
  if (!options_.wait_without_flush) {
    while (context_->GetData(query, nullptr, 0, 0) == S_FALSE) {
      std::this_thread::yield();
    }
    return;
  }
  // One flushing poll (the query's commands submitted), then polls that
  // don't flush: each flushing one made the driver submit what was queued.
  // A yield for the first millisecond, then a sleep, rather than keeping a
  // core busy.
  if (context_->GetData(query, nullptr, 0, 0) != S_FALSE) {
    return;
  }
  const auto start = std::chrono::steady_clock::now();
  while (context_->GetData(query, nullptr, 0, D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_FALSE) {
    if (std::chrono::steady_clock::now() - start < std::chrono::milliseconds(1)) {
      std::this_thread::yield();
    } else {
      ::Sleep(1);
    }
  }
}

void Backend::FinishReadbacks(Frame& frame) {
  call_times::Scope call_time(call_times::kReadbacks);
  for (Readback& r : frame.readbacks) {
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context_->Map(r.staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) {
      continue;
    }
    const uint32_t out_bytes = r.depth ? 4 : r.texel_bytes;
    uint8_t* out = r.buffer->memory.get() + r.offset;
    for (uint32_t y = 0; y < r.height; y++) {
      const uint8_t* row = static_cast<const uint8_t*>(mapped.pData) + size_t(y) * mapped.RowPitch;
      if (r.depth) {  // the depth of each texel (the first 4 bytes of its texel_bytes)
        for (uint32_t x = 0; x < r.width; x++) {
          std::memcpy(out + (size_t(y) * r.width + x) * 4, row + size_t(x) * r.texel_bytes, 4);
        }
      } else {
        std::memcpy(out + size_t(y) * r.width * out_bytes, row, size_t(r.width) * out_bytes);
      }
    }
    context_->Unmap(r.staging.Get(), 0);
  }
  frame.readbacks.clear();
}

uint32_t Backend::BeginFrame() {
  call_times::Scope call_time(call_times::kBeginFrame);
  Frame& frame = frames_[frame_index_];
  frame_serial_++;
  if (frame.disjoint) {
    WaitFrame(frame);
  }
  FinishReadbacks(frame);
  if (frame.disjoint) {
    // The slot's last frame is done, so its timestamps are there, or close:
    // read without waiting or flushing.
    if (frame.timed) {
      D3D11_QUERY_DATA_TIMESTAMP_DISJOINT clock{};
      UINT64 started = 0, ended = 0;
      constexpr UINT kNoFlush = D3D11_ASYNC_GETDATA_DONOTFLUSH;
      const HRESULT hr_clock =
          context_->GetData(frame.disjoint.Get(), &clock, sizeof(clock), kNoFlush);
      const HRESULT hr_started =
          context_->GetData(frame.started.Get(), &started, sizeof(started), kNoFlush);
      const HRESULT hr_ended =
          context_->GetData(frame.ended.Get(), &ended, sizeof(ended), kNoFlush);
      if (hr_clock == S_OK && hr_started == S_OK && hr_ended == S_OK && !clock.Disjoint &&
          clock.Frequency && ended >= started) {
        const double ms = double(ended - started) * 1000.0 / double(clock.Frequency);
        gpu_times_.Add(ms);
        gpu::FrameCost_Gpu(frame.serial, ms);
      } else {
        gpu_times_.Missed();
        if (gpu_misses_logged_ < 5) {
          gpu_misses_logged_++;
          ITC_LOG_INFO("D3D11: GPU timestamps not read: disjoint {:08X} (disjoint {}, {} Hz), "
                       "start {:08X}, end {:08X} ({} to {})",
                       uint32_t(hr_clock), int(clock.Disjoint), clock.Frequency,
                       uint32_t(hr_started), uint32_t(hr_ended), started, ended);
        }
      }
    }
    context_->Begin(frame.disjoint.Get());
    context_->End(frame.started.Get());
    frame.timed = true;
    frame.serial = gpu::FrameCost_SubmitSerial();
  }
  // The renderer's constant ring starts over each frame: offsets name new
  // bytes now.
  for (BlockSource& held : block_sources_) {
    held = {};
  }
  // The stream buffer is discarded at the frame's first map: only this
  // slot's bytes go there.
  std::fill(stream_.limit.begin(), stream_.limit.end(), 0);
  if (frame_index_ < stream_.slots) {
    stream_.limit[frame_index_] = kStreamSlotBytes;
  }
  // The sets bound now may be this slot's old ones: unbound with them.
  stage_sets_[0] = stage_sets_[1] = nullptr;
  ApplyStageResources(true);
  ApplyStageResources(false);
  if (!split_) {
    BeginRecording(frame_index_);
  }
  return frame_index_;
}

void Backend::BeginRecording(uint32_t slot) {
  record_frame_ = slot;
  Frame& frame = frames_[slot];
  for (uint32_t i : frame.set_slots_used) {
    frame.set_slots[i] = {};
  }
  frame.set_slots_used.clear();
  frame.sets_used = 0;
}

void Backend::ResizeSwapchain(bool force, Extent2D size) {
  int width = int(size.width), height = int(size.height);
  // Exclusive: the display mode's (the window's size may not have caught up
  // with DXGI's resize of it yet).
  if ((!width || !height) && exclusive_ && exclusive_mode_.Width && exclusive_mode_.Height) {
    width = int(exclusive_mode_.Width);
    height = int(exclusive_mode_.Height);
  }
  if (!width || !height) {
    SDL_GetWindowSizeInPixels(window_, &width, &height);
  }
  if (width <= 0 || height <= 0 ||
      (!force && uint32_t(width) == output_size_.width &&
       uint32_t(height) == output_size_.height)) {
    return;
  }
  context_->OMSetRenderTargets(0, nullptr, nullptr);
  back_buffer_.Reset();
  context_->Flush();
  HRESULT hr = swapchain_->ResizeBuffers(0, UINT(width), UINT(height), DXGI_FORMAT_UNKNOWN,
                                         tearing_ ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0);
  if (FAILED(hr)) {
    ITC_LOG_ERROR("D3D11: ResizeBuffers: {:08X}", uint32_t(hr));
  } else {
    output_size_ = {uint32_t(width), uint32_t(height)};
    shared_output_size_.store(output_size_);
  }
  UpdateBackBuffer();
}

bool Backend::TakeDisplayMode(uint32_t width, uint32_t height, uint32_t refresh_numerator,
                              uint32_t refresh_denominator) {
  if (!options_.exclusive_fullscreen) {
    return false;
  }
  exclusive_mode_.Width = width;
  exclusive_mode_.Height = height;
  exclusive_mode_.RefreshRate = {refresh_numerator, refresh_denominator};
  exclusive_mode_.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  return true;
}

void Backend::RestoreWindowed() {
  struct Restore {
    SDL_Window* window;
    Extent2D size;
  };
  auto* restore = new Restore{window_, options_.windowed_size};
  const auto run = [](void* data) {
    std::unique_ptr<Restore> restore(static_cast<Restore*>(data));
    SDL_Window* window = restore->window;
    // SDL thinks the window has its border: off then on, so it's applied
    // (its frame recomputed).
    SDL_SetWindowBordered(window, false);
    SDL_SetWindowBordered(window, true);
    if (restore->size.width && restore->size.height) {
      const float density = SDL_GetWindowPixelDensity(window);
      const float scale = density > 0.0f ? density : 1.0f;
      SDL_SetWindowSize(window, int(std::lround(restore->size.width / scale)),
                        int(std::lround(restore->size.height / scale)));
    }
    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    SDL_SyncWindow(window);
    HWND hwnd = static_cast<HWND>(SDL_GetPointerProperty(
        SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    int width = 0, height = 0;
    SDL_GetWindowSizeInPixels(window, &width, &height);
    ITC_LOG_INFO("D3D11: window restored after exclusive: style {:08X}, {}x{} pixels",
                 uint32_t(hwnd ? GetWindowLongW(hwnd, GWL_STYLE) : 0), width, height);
  };
  if (!SDL_RunOnMainThread(run, restore, false)) {
    delete restore;
    ITC_LOG_WARN("D3D11: the window couldn't be restored after exclusive: {}", SDL_GetError());
  }
}

// DXGI alone changes the display mode (TakeDisplayMode: SDL keeps the window
// borderless at the desktop's mode, and handles input, focus and the
// toggle_fullscreen hotkey). While SDL has the window fullscreen and
// focused, DXGI's exclusive state is taken at the mode; DXGI leaves it by
// itself when the window loses focus (Alt+Tab), putting the desktop's mode
// back (GetFullscreenState shows that), and it's taken again once the window
// is fullscreen and focused again. Before the window goes windowed or while
// it's minimized, it's left here. The calls send messages to the window,
// answered by the main thread's event loop (which never waits for this
// thread).
void Backend::UpdateExclusive() {
  const SDL_WindowFlags flags = SDL_GetWindowFlags(window_);
  const bool want = (flags & SDL_WINDOW_FULLSCREEN) && (flags & SDL_WINDOW_INPUT_FOCUS) &&
                    !(flags & SDL_WINDOW_MINIMIZED);
  BOOL state = FALSE;
  if (FAILED(swapchain_->GetFullscreenState(&state, nullptr))) {
    state = FALSE;
  }
  if (exclusive_ && !state) {
    ITC_LOG_INFO("D3D11: exclusive fullscreen lost (the window lost focus?)");
    ResizeSwapchain(false);
  }
  exclusive_ = state;
  if (want != exclusive_wanted_) {
    exclusive_wanted_ = want;
    exclusive_retry_at_ = {};
    ITC_LOG_INFO("D3D11: exclusive fullscreen {} (fullscreen {}, focused {}, minimized {}; "
                 "exclusive now {})",
                 want ? "wanted" : "not wanted", bool(flags & SDL_WINDOW_FULLSCREEN),
                 bool(flags & SDL_WINDOW_INPUT_FOCUS), bool(flags & SDL_WINDOW_MINIMIZED),
                 bool(state));
  }
  if (want == exclusive_) {
    return;
  }
  using Clock = std::chrono::steady_clock;
  const auto started = Clock::now();
  const auto ms = [&started] {
    return std::chrono::duration<double, std::milli>(Clock::now() - started).count();
  };
  if (!want) {
    const bool windowed = !(flags & SDL_WINDOW_FULLSCREEN);
    HWND hwnd = static_cast<HWND>(SDL_GetPointerProperty(
        SDL_GetWindowProperties(window_), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    const LONG style_before = hwnd ? GetWindowLongW(hwnd, GWL_STYLE) : 0;
    const HRESULT hr = swapchain_->SetFullscreenState(FALSE, nullptr);
    const LONG style_after = hwnd ? GetWindowLongW(hwnd, GWL_STYLE) : 0;
    exclusive_ = false;
    ResizeSwapchain(true);
    ITC_LOG_INFO("D3D11: exclusive fullscreen left ({}): {:08X} in {:.0f} ms; window style "
                 "{:08X} before, {:08X} after",
                 windowed ? "windowed" : "focus lost", uint32_t(hr), ms(),
                 uint32_t(style_before), uint32_t(style_after));
    if (windowed) {
      RestoreWindowed();
    }
    return;
  }
  if (started < exclusive_retry_at_) {
    return;
  }
  // The mode: TakeDisplayMode's, else the window's size at any refresh rate.
  DXGI_MODE_DESC mode = exclusive_mode_;
  if (!mode.Width || !mode.Height) {
    int width = 0, height = 0;
    SDL_GetWindowSizeInPixels(window_, &width, &height);
    mode = {};
    mode.Width = UINT(width);
    mode.Height = UINT(height);
    mode.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  }
  // The buffers at the mode's size first, so that DXGI enters it at that
  // mode; then ResizeTarget for its refresh rate (left to itself, DXGI may
  // pick another), then the buffers at the window's new size, as DXGI asks
  // after a change of state.
  ResizeSwapchain(true, {mode.Width, mode.Height});
  const HRESULT hr = swapchain_->SetFullscreenState(TRUE, nullptr);
  if (FAILED(hr)) {
    // Tried again half a second later (each try may block a while).
    exclusive_retry_at_ = Clock::now() + std::chrono::milliseconds(500);
    ResizeSwapchain(false);
    ITC_LOG_WARN("D3D11: exclusive fullscreen refused: {:08X} in {:.0f} ms; tried again in "
                 "0.5 s",
                 uint32_t(hr), ms());
    return;
  }
  exclusive_ = true;
  const HRESULT resize_hr = swapchain_->ResizeTarget(&mode);
  ResizeSwapchain(true);
  ITC_LOG_INFO("D3D11: exclusive fullscreen entered: {}x{} at {}/{} Hz (ResizeTarget {:08X}), "
               "buffers {}x{}, in {:.0f} ms",
               mode.Width, mode.Height, mode.RefreshRate.Numerator,
               mode.RefreshRate.Denominator, uint32_t(resize_hr), output_size_.width,
               output_size_.height, ms());
}

bool Backend::EndFrame(Image* shown, Extent2D size) {
  // (Not timed as a whole: it ends the timed frame. Its Present is.)
  Frame& frame = frames_[frame_index_];
  if (options_.exclusive_fullscreen) {
    UpdateExclusive();
  }
  if (window_resized_.exchange(false)) {
    ResizeSwapchain(false);
  }
  bool shown_ok = false;
  ImageObject* const source_object = shown ? &Object(shown) : nullptr;
  if (back_buffer_ && source_object && source_object->srv_2d && size.width && size.height) {
    ImageObject& source = *source_object;
    // The frame keeps its shape: black bars where the window's differs.
    // The frame's draw covers the rest, so only the bars are cleared (the
    // back buffer's contents are undefined after a present).
    const Rect to = Fit(size, output_size_);
    ClearBars(to);
    const float constants[8] = {float(to.x), float(to.y), float(to.width), float(to.height),
                                0.0f, 0.0f, float(size.width) / float(source.desc.width),
                                float(size.height) / float(source.desc.height)};
    BeginOwnPass(back_buffer_.Get(), to, blit_, constants);
    ID3D11ShaderResourceView* view = source.srv_2d.Get();
    ID3D11SamplerState* sampler = linear_sampler_.Get();
    context_->PSSetShaderResources(0, 1, &view);
    context_->PSSetSamplers(0, 1, &sampler);
    context_->Draw(3, 0);
    EndOwnPass();
    context_->OMSetRenderTargets(0, nullptr, nullptr);
    shown_ok = true;
  } else if (back_buffer_) {
    // Nothing to show: black.
    const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    context_->ClearRenderTargetView(back_buffer_.Get(), black);
  }
  LARGE_INTEGER present_start{};
  if (options_.log_present_timing || options_.vsync) {
    QueryPerformanceCounter(&present_start);
  }
  HRESULT hr;
  {
    call_times::Scope present_time(call_times::kPresent);
    hr = options_.vsync ? swapchain_->Present(1, 0)
                        : swapchain_->Present(0, tearing_ && !exclusive_
                                                     ? DXGI_PRESENT_ALLOW_TEARING
                                                     : 0);
  }
  if (FAILED(hr)) {
    ITC_LOG_ERROR("D3D11: Present: {:08X}", uint32_t(hr));
    shown_ok = false;
  }
  if (options_.log_present_timing || options_.vsync) {
    NotePresent(present_start.QuadPart);
  }
  if (frame.timed) {
    context_->End(frame.ended.Get());
    context_->End(frame.disjoint.Get());
  }
  if (frame.disjoint) {
    context_->End(frame.done.Get());
    frame.submitted = true;
  }
  frame_index_ = (frame_index_ + 1) % uint32_t(frames_.size());
  LogCounts();
  call_times::EndOfFrame();
  return shown_ok;
}

// The back buffer outside `to` (the frame's place) black: nothing where the
// frame covers it all, else a draw of black over each bar (D3D11.0 has no
// ClearView), or all of it cleared where the clear pass can't be made.
void Backend::ClearBars(const Rect& to) {
  const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
  const int64_t right = int64_t(to.x) + to.width, bottom = int64_t(to.y) + to.height;
  const int64_t out_width = output_size_.width, out_height = output_size_.height;
  if (to.x <= 0 && to.y <= 0 && right >= out_width && bottom >= out_height) {
    return;
  }
  if (!clear_.pixel) {
    context_->ClearRenderTargetView(back_buffer_.Get(), black);
    return;
  }
  // Left and right of the frame (its full height), above and below it.
  const Rect bars[4] = {
      {0, 0, uint32_t(std::max<int64_t>(to.x, 0)), output_size_.height},
      {int32_t(right), 0, uint32_t(std::max<int64_t>(out_width - right, 0)), output_size_.height},
      {0, 0, output_size_.width, uint32_t(std::max<int64_t>(to.y, 0))},
      {0, int32_t(bottom), output_size_.width, uint32_t(std::max<int64_t>(out_height - bottom, 0))},
  };
  for (const Rect& bar : bars) {
    if (bar.width && bar.height) {
      BeginOwnPass(back_buffer_.Get(), bar, clear_, black);
      context_->Draw(3, 0);
      EndOwnPass();
    }
  }
}

void Backend::NotePresent(int64_t present_start_qpc) {
  PresentTiming& t = present_timing_;
  LARGE_INTEGER now_li, frequency_li;
  QueryPerformanceCounter(&now_li);
  QueryPerformanceFrequency(&frequency_li);
  const int64_t now = now_li.QuadPart;
  const double frequency = double(frequency_li.QuadPart);
  if (t.last_log_qpc == 0) {
    t.last_log_qpc = now;
  }
  t.present_ms_max = std::max(t.present_ms_max, double(now - present_start_qpc) * 1000.0 / frequency);
  // The compositor's timing (Aero): its last refresh, the refresh period and
  // its own counts. Without it (Aero off, or no compositor) nothing to say.
  DWM_TIMING_INFO info{};
  info.cbSize = sizeof(info);
  const HRESULT hr = DwmGetCompositionTimingInfo(nullptr, &info);
  if (FAILED(hr) || info.qpcRefreshPeriod == 0) {
    if (!t.dwm_error_logged) {
      t.dwm_error_logged = true;
      ITC_LOG_INFO("present timing: no compositor timing ({:08X}; Aero off?)", uint32_t(hr));
    }
    return;
  }
  // The refresh the frame is shown at: the first after its present started.
  const int64_t period = int64_t(info.qpcRefreshPeriod);
  const int64_t since = present_start_qpc - int64_t(info.qpcVBlank);
  const int64_t whole = since >= 0 ? since / period : -((-since + period - 1) / period);
  // Wine's compositor timing has no refresh count (0): counted from the
  // refresh's time instead.
  const int64_t vblank_count =
      info.cRefresh ? int64_t(info.cRefresh) : int64_t(info.qpcVBlank) / period;
  const uint64_t refresh = uint64_t(vblank_count + whole + 1);
  {
    // For the frame pacer: that refresh and its time, on steady_clock.
    const int64_t refresh_qpc = int64_t(info.qpcVBlank) + (whole + 1) * period;
    const auto steady_now = std::chrono::steady_clock::now();
    gpu::NoteShownAt(
        {refresh,
         steady_now + std::chrono::nanoseconds(
                          int64_t(double(refresh_qpc - now) * 1e9 / frequency)),
         std::chrono::nanoseconds(int64_t(double(period) * 1e9 / frequency))});
  }
  if (!options_.log_present_timing) {
    return;
  }
  const double phase_ms = double(since - whole * period) * 1000.0 / frequency;
  if (t.last_refresh != 0) {
    if (refresh <= t.last_refresh) {
      t.collisions++;  // the frame before it replaced before the screen took it
    } else {
      t.refreshes_skipped += int(refresh - t.last_refresh - 1);
    }
  }
  t.last_refresh = std::max(t.last_refresh, refresh);
  t.presents++;
  t.phase_min = std::min(t.phase_min, phase_ms);
  t.phase_max = std::max(t.phase_max, phase_ms);
  t.phase_sum += phase_ms;
  if (now - t.last_log_qpc < int64_t(frequency)) {
    return;
  }
  const double hz = info.rateRefresh.uiDenominator
                        ? double(info.rateRefresh.uiNumerator) / info.rateRefresh.uiDenominator
                        : frequency / double(period);
  ITC_LOG_INFO(
      "present timing: {} presents, screen {:.3f} Hz; started {:.1f} to {:.1f} ms after a "
      "refresh (mean {:.1f}); frames never shown {}, refreshes with no new frame {}; present "
      "call up to {:.1f} ms; compositor: {} frames composed, {} missed, {} dropped",
      t.presents, hz, t.phase_min, t.phase_max, t.phase_sum / std::max(t.presents, 1),
      t.collisions, t.refreshes_skipped, t.present_ms_max,
      t.frames_displayed ? info.cFrame - t.frames_displayed : 0,
      t.frames_missed ? info.cFramesMissed - t.frames_missed : 0,
      t.frames_dropped ? info.cFramesDropped - t.frames_dropped : 0);
  t.frames_displayed = info.cFrame;
  t.frames_missed = info.cFramesMissed;
  t.frames_dropped = info.cFramesDropped;
  t.last_log_qpc = now;
  t.presents = t.collisions = t.refreshes_skipped = 0;
  t.phase_min = 1e9;
  t.phase_max = -1e9;
  t.phase_sum = 0;
  t.present_ms_max = 0;
}

void Backend::WaitIdle() {
  if (!context_) {
    return;
  }
  ComPtr<ID3D11Query> query;
  D3D11_QUERY_DESC desc{D3D11_QUERY_EVENT, 0};
  if (SUCCEEDED(device_->CreateQuery(&desc, &query))) {
    context_->End(query.Get());
    WaitQuery(query.Get());
  }
  for (Frame& frame : frames_) {
    frame.submitted = false;
    FinishReadbacks(frame);
  }
}

bool Backend::CanFilter(Format format) const {
  UINT support = 0;
  DXGI_FORMAT dxgi = IsDepth(format) ? DepthSampled(format) : TexelFormat(format);
  return SUCCEEDED(device_->CheckFormatSupport(dxgi, &support)) &&
         (support & D3D11_FORMAT_SUPPORT_SHADER_SAMPLE);
}

uint32_t Backend::MaxSamples(Format format, uint32_t wanted) const {
  // MSAA is off at feature level 10_0: a multisampled depth image is read by
  // a shader (DrawResolve's Texture2DMS.Load), which 10_0 doesn't allow, and
  // a target's color and depth sample counts must match.
  if (level_ < D3D_FEATURE_LEVEL_10_1) {
    return 1;
  }
  const DXGI_FORMAT dxgi = IsDepth(format) ? DepthView(format) : TexelFormat(format);
  uint32_t samples = wanted;
  for (; samples > 1; samples >>= 1) {
    UINT levels = 0;
    if (SUCCEEDED(device_->CheckMultisampleQualityLevels(dxgi, samples, &levels)) && levels > 0) {
      break;
    }
  }
  return samples ? samples : 1;
}

Sampler* Backend::CreateSampler(const SamplerDesc& desc) {
  call_times::Scope call_time(call_times::kCreate);
  D3D11_SAMPLER_DESC info{};
  const bool anisotropic = desc.max_anisotropy >= 1.0f;
  if (anisotropic) {
    info.Filter = D3D11_FILTER_ANISOTROPIC;
    info.MaxAnisotropy = UINT(std::clamp(desc.max_anisotropy, 1.0f, 16.0f));
  } else {
    const bool min = desc.min_filter == Filter::kLinear, mag = desc.mag_filter == Filter::kLinear,
               mip = desc.mip_mode == MipMode::kLinear;
    info.Filter = D3D11_FILTER((min ? 0x10 : 0) | (mag ? 0x4 : 0) | (mip ? 0x1 : 0));
  }
  info.AddressU = Address(desc.address[0]);
  info.AddressV = Address(desc.address[1]);
  info.AddressW = Address(desc.address[2]);
  info.MipLODBias = desc.mip_lod_bias;
  info.ComparisonFunc = D3D11_COMPARISON_NEVER;
  const float border = desc.border == BorderColor::kOpaqueWhite ? 1.0f : 0.0f;
  info.BorderColor[0] = info.BorderColor[1] = info.BorderColor[2] = info.BorderColor[3] = border;
  info.MinLOD = desc.min_lod;
  info.MaxLOD = desc.max_lod >= 1000.0f ? D3D11_FLOAT32_MAX : desc.max_lod;
  ComPtr<ID3D11SamplerState> sampler;
  if (FAILED(device_->CreateSamplerState(&info, &sampler))) {
    return nullptr;
  }
  samplers_.push_back(sampler);
  return reinterpret_cast<Sampler*>(sampler.Get());
}

ID3D11SamplerState* Backend::SamplerFor(Filter filter) {
  return filter == Filter::kLinear ? linear_sampler_.Get() : point_sampler_.Get();
}

// Images.

bool Backend::MakeViews(ImageObject& o) {
  const ImageDesc& desc = o.desc;
  const bool depth = IsDepth(desc.format);
  const bool multisample = desc.samples > 1;
  const UINT bind = [&] {
    D3D11_TEXTURE2D_DESC d{};
    if (desc.type == ImageType::k3D) {
      D3D11_TEXTURE3D_DESC d3{};
      static_cast<ID3D11Texture3D*>(o.resource.Get())->GetDesc(&d3);
      return d3.BindFlags;
    }
    static_cast<ID3D11Texture2D*>(o.resource.Get())->GetDesc(&d);
    return d.BindFlags;
  }();
  if (bind & D3D11_BIND_SHADER_RESOURCE) {
    D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = depth ? DepthSampled(desc.format) : o.format;
    if (desc.type == ImageType::k3D) {
      srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE3D;
      srv.Texture3D.MipLevels = desc.levels;
    } else if (multisample) {
      srv.ViewDimension = desc.layers > 1 ? D3D11_SRV_DIMENSION_TEXTURE2DMSARRAY
                                          : D3D11_SRV_DIMENSION_TEXTURE2DMS;
      srv.Texture2DMSArray.ArraySize = desc.layers;
    } else if (desc.type == ImageType::kCube) {
      srv.ViewDimension = desc.layers > 6 ? D3D11_SRV_DIMENSION_TEXTURECUBEARRAY
                                          : D3D11_SRV_DIMENSION_TEXTURECUBE;
      srv.TextureCubeArray.MipLevels = desc.levels;
      srv.TextureCubeArray.NumCubes = desc.layers / 6;
    } else if (desc.type == ImageType::k2DArray || desc.layers > 1) {
      srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
      srv.Texture2DArray.MipLevels = desc.levels;
      srv.Texture2DArray.ArraySize = desc.layers;
    } else {
      srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
      srv.Texture2D.MipLevels = desc.levels;
    }
    if (HRESULT hr = device_->CreateShaderResourceView(o.resource.Get(), &srv, &o.srv); FAILED(hr)) {
      ITC_LOG_ERROR("D3D11: an image's sampled view couldn't be made: {:08X}", uint32_t(hr));
      return false;
    }
    if (desc.type != ImageType::k3D && desc.layers == 1) {
      if (srv.ViewDimension == D3D11_SRV_DIMENSION_TEXTURE2D ||
          srv.ViewDimension == D3D11_SRV_DIMENSION_TEXTURE2DMS) {
        o.srv_2d = o.srv;
      } else {
        D3D11_SHADER_RESOURCE_VIEW_DESC plain = srv;
        plain.ViewDimension =
            multisample ? D3D11_SRV_DIMENSION_TEXTURE2DMS : D3D11_SRV_DIMENSION_TEXTURE2D;
        plain.Texture2D.MostDetailedMip = 0;
        plain.Texture2D.MipLevels = desc.levels;
        device_->CreateShaderResourceView(o.resource.Get(), &plain, &o.srv_2d);
      }
    }
    if (desc.type != ImageType::k3D && !multisample) {
      D3D11_SHADER_RESOURCE_VIEW_DESC array = srv;
      array.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
      array.Texture2DArray = {0, desc.levels, 0, desc.layers};
      device_->CreateShaderResourceView(o.resource.Get(), &array, &o.srv_array);
    }
  }
  if (bind & D3D11_BIND_RENDER_TARGET) {
    D3D11_RENDER_TARGET_VIEW_DESC rtv{};
    rtv.Format = o.format;
    if (desc.type == ImageType::k3D) {
      rtv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE3D;
      rtv.Texture3D = {0, 0, UINT(-1)};
    } else if (multisample) {
      rtv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DMS;
    } else if (desc.layers > 1) {
      rtv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY;
      rtv.Texture2DArray = {0, 0, 1};
    } else {
      rtv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
    }
    if (HRESULT hr = device_->CreateRenderTargetView(o.resource.Get(), &rtv, &o.rtv); FAILED(hr)) {
      ITC_LOG_ERROR("D3D11: an image's target view couldn't be made: {:08X}", uint32_t(hr));
      return false;
    }
  }
  if (bind & D3D11_BIND_DEPTH_STENCIL) {
    D3D11_DEPTH_STENCIL_VIEW_DESC dsv{};
    dsv.Format = DepthView(desc.format);
    if (multisample) {
      dsv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DMS;
    } else if (desc.layers > 1) {
      dsv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
      dsv.Texture2DArray = {0, 0, 1};
    } else {
      dsv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    }
    if (HRESULT hr = device_->CreateDepthStencilView(o.resource.Get(), &dsv, &o.dsv); FAILED(hr)) {
      ITC_LOG_ERROR("D3D11: an image's depth view couldn't be made: {:08X}", uint32_t(hr));
      return false;
    }
  }
  if (bind & D3D11_BIND_UNORDERED_ACCESS) {
    D3D11_UNORDERED_ACCESS_VIEW_DESC uav{};
    uav.Format = o.format;
    uav.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2D;
    if (HRESULT hr = device_->CreateUnorderedAccessView(o.resource.Get(), &uav, &o.uav); FAILED(hr)) {
      ITC_LOG_ERROR("D3D11: an image's storage view couldn't be made: {:08X}", uint32_t(hr));
      return false;
    }
  }
  return true;
}

Image* Backend::CreateImage(const ImageDesc& desc, const void* initial) {
  call_times::Scope call_time(call_times::kCreateImage);
  auto object = std::make_unique<ImageObject>();
  ImageObject& o = *object;
  o.desc = desc;
  o.format = TexelFormat(desc.format);
  if (o.format == DXGI_FORMAT_UNKNOWN) {
    return nullptr;
  }
  if (IsCompressed(desc.format) && (desc.width % 4 || desc.height % 4)) {
    o.decoded = true;
    o.format = desc.format == Format::kBC5 ? DXGI_FORMAT_R8G8_UNORM : DXGI_FORMAT_R8G8B8A8_UNORM;
  }
  const bool depth = IsDepth(desc.format);
  UINT bind = 0;
  // A copy source may be blitted (BlitImage, the shown frame): a draw
  // sampling it here.
  if ((desc.usage & kImageSampled) ||
      ((desc.usage & kImageCopySource) && !IsInteger(desc.format))) {
    bind |= D3D11_BIND_SHADER_RESOURCE;
  }
  if ((desc.usage & kImageColorTarget) ||
      ((desc.usage & kImageCopyDest) && IsRenderable(desc.format))) {
    bind |= D3D11_BIND_RENDER_TARGET;
  }
  if ((desc.usage & kImageDepthTarget) || depth) bind |= D3D11_BIND_DEPTH_STENCIL;
  if (desc.usage & kImageStorage) {
    // Below 11_0 there are no storage views outside compute shaders, which
    // aren't there either: the image is made without one (ApplyGamma skips).
    if (HasCompute()) {
      bind |= D3D11_BIND_UNORDERED_ACCESS;
    } else if (!warned_storage_) {
      warned_storage_ = true;
      ITC_LOG_WARN("D3D11: feature level {} has no compute shaders: --xbox_gamma is skipped",
                   LevelName(level_));
    }
  }
  HRESULT hr;
  if (desc.type == ImageType::k3D) {
    D3D11_TEXTURE3D_DESC info{};
    info.Width = desc.width;
    info.Height = desc.height;
    info.Depth = desc.depth;
    info.MipLevels = desc.levels;
    info.Format = o.format;
    info.Usage = D3D11_USAGE_DEFAULT;
    info.BindFlags = bind & ~UINT(D3D11_BIND_DEPTH_STENCIL);
    ComPtr<ID3D11Texture3D> texture;
    hr = device_->CreateTexture3D(&info, nullptr, &texture);
    o.resource = texture;
  } else {
    D3D11_TEXTURE2D_DESC info{};
    info.Width = desc.width;
    info.Height = desc.height;
    info.MipLevels = desc.levels;
    info.ArraySize = desc.layers;
    info.Format = o.format;
    info.SampleDesc.Count = desc.samples;
    info.Usage = D3D11_USAGE_DEFAULT;
    info.BindFlags = bind;
    info.MiscFlags = desc.type == ImageType::kCube ? D3D11_RESOURCE_MISC_TEXTURECUBE : 0;
    ComPtr<ID3D11Texture2D> texture;
    hr = device_->CreateTexture2D(&info, nullptr, &texture);
    o.resource = texture;
  }
  if (FAILED(hr) || !MakeViews(o)) {
    ITC_LOG_ERROR("D3D11: an image ({}x{}x{}, format {}, {} levels, {} layers) couldn't be made: "
                  "{:08X}",
                  desc.width, desc.height, desc.depth, int(desc.format), desc.levels, desc.layers,
                  uint32_t(hr));
    return nullptr;
  }
  o.memory_size = ImageBytes(desc, o.decoded);
  if (initial && o.decoded) {
    UINT row_pitch, layer_pitch;
    Pitches(desc.format, desc.width, desc.height, row_pitch, layer_pitch);
    const uint32_t bytes = desc.format == Format::kBC5 ? 2 : 4;
    std::vector<uint8_t> texels(size_t(desc.width) * desc.height * bytes);
    for (uint32_t layer = 0; layer < desc.layers; layer++) {
      DecodeBlocks(desc.format, static_cast<const uint8_t*>(initial) + size_t(layer) * layer_pitch,
                   row_pitch, desc.width, desc.height, texels.data(), desc.width * bytes);
      context_->UpdateSubresource(o.resource.Get(), D3D11CalcSubresource(0, layer, desc.levels),
                                  nullptr, texels.data(), desc.width * bytes, 0);
    }
  } else if (initial) {
    // Every layer's first level, tightly packed one after another.
    UINT row_pitch, layer_pitch;
    Pitches(desc.format, desc.width, desc.height, row_pitch, layer_pitch);
    const uint8_t* bytes = static_cast<const uint8_t*>(initial);
    if (desc.type == ImageType::k3D) {
      context_->UpdateSubresource(o.resource.Get(), 0, nullptr, bytes, row_pitch, layer_pitch);
    } else {
      for (uint32_t layer = 0; layer < desc.layers; layer++) {
        context_->UpdateSubresource(o.resource.Get(),
                                    D3D11CalcSubresource(0, layer, desc.levels), nullptr,
                                    bytes + size_t(layer) * layer_pitch, row_pitch, layer_pitch);
      }
    }
  }
  return reinterpret_cast<Image*>(object.release());
}

void Backend::DestroyImage(Image* image) {
  call_times::Scope call_time(call_times::kDestroy);
  if (!image) {
    return;
  }
  ImageObject* o = &Object(image);
  if (o == color_image_ || o == depth_image_) {
    context_->OMSetRenderTargets(0, nullptr, nullptr);
    color_image_ = depth_image_ = nullptr;
    color_target_ = nullptr;
    depth_target_ = nullptr;
  }
  delete o;
}

// Buffers: the GPU's own are D3D11 buffers; host-visible ones are memory of
// ours, copied into a dynamic buffer where the GPU reads them (constants).
Buffer* Backend::CreateBuffer(const BufferDesc& desc) {
  call_times::Scope call_time(call_times::kCreate);
  auto object = std::make_unique<BufferObject>();
  BufferObject& o = *object;
  o.desc = desc;
  if (desc.host_visible) {
    o.memory.reset(new (std::nothrow) uint8_t[desc.size]);
    if (!o.memory) {
      return nullptr;
    }
  }
  D3D11_BUFFER_DESC info{};
  info.ByteWidth = UINT(desc.size);
  if (desc.host_visible && (desc.usage & kBufferUniform) && !constant_offsets_) {
    // Without constant buffer offsets the blocks are copied from our memory
    // into buffers of their own (BindBlocksWithoutOffsets): no D3D11 buffer
    // here, which couldn't be one anyway: past 64 KB a constant buffer needs
    // a driver with offsets (E_INVALIDARG on a GTX 550 Ti, 2026-11-29; DXVK
    // allows it).
  } else if (desc.host_visible && (desc.usage & kBufferUniform)) {
    info.ByteWidth = UINT((desc.size + 255) & ~uint64_t(255));
    info.Usage = D3D11_USAGE_DYNAMIC;
    info.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    info.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
  } else if (!desc.host_visible) {
    info.Usage = D3D11_USAGE_DEFAULT;
    // Raw views (storage) need feature level 11_0: below it, left out.
    const bool storage = (desc.usage & kBufferStorage) && HasCompute();
    if ((desc.usage & kBufferStorage) && !storage && !warned_storage_) {
      warned_storage_ = true;
      ITC_LOG_WARN("D3D11: feature level {} has no raw buffer views: a storage buffer is made "
                   "without one",
                   LevelName(level_));
    }
    info.BindFlags = ((desc.usage & kBufferVertex) ? D3D11_BIND_VERTEX_BUFFER : 0) |
                     ((desc.usage & kBufferIndex) ? D3D11_BIND_INDEX_BUFFER : 0) |
                     ((desc.usage & kBufferUniform) ? D3D11_BIND_CONSTANT_BUFFER : 0) |
                     (storage ? D3D11_BIND_SHADER_RESOURCE : 0);
    if (storage) {
      info.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
    }
  }
  if (info.BindFlags) {
    HRESULT hr = device_->CreateBuffer(&info, nullptr, &o.buffer);
    if (FAILED(hr)) {
      ITC_LOG_ERROR("D3D11: a buffer of {} bytes couldn't be made: {:08X}", desc.size,
                    uint32_t(hr));
      return nullptr;
    }
  }
  return reinterpret_cast<Buffer*>(object.release());
}

void Backend::DestroyBuffer(Buffer* buffer) {
  call_times::Scope call_time(call_times::kDestroy);
  if (buffer) {
    delete &Object(buffer);
  }
}

// Uploads: copied in place; the submit thread (submit_thread.h, on by default)
// runs a frame's image uploads before its other commands, as the interface asks.
void Backend::UploadImage(Buffer* staging, Image* image, const ImageUpload* regions,
                          uint32_t count) {
  call_times::Scope call_time(call_times::kUploadImage);
  ImageObject& o = Object(image);
  const uint8_t* memory = Object(staging).memory.get();
  for (uint32_t i = 0; i < count; i++) {
    const ImageUpload& r = regions[i];
    UINT row_pitch, layer_pitch;
    // 0: tightly packed (the width and height), as Vulkan's.
    Pitches(o.desc.format, r.row_texels ? r.row_texels : r.width, r.rows ? r.rows : r.height,
            row_pitch, layer_pitch);
    if (o.decoded) {
      const uint32_t bytes = o.desc.format == Format::kBC5 ? 2 : 4;
      std::vector<uint8_t> texels(size_t(r.width) * r.height * bytes);
      DecodeBlocks(o.desc.format, memory + r.offset, row_pitch, r.width, r.height, texels.data(),
                   r.width * bytes);
      D3D11_BOX box{0, 0, 0, r.width, r.height, 1};
      context_->UpdateSubresource(o.resource.Get(),
                                  D3D11CalcSubresource(r.level, r.layer, o.desc.levels), &box,
                                  texels.data(), r.width * bytes, 0);
      continue;
    }
    D3D11_BOX box{0, 0, 0, r.width, r.height, 1};
    if (IsCompressed(o.desc.format)) {  // in whole blocks
      box.right = (box.right + 3) & ~3u;
      box.bottom = (box.bottom + 3) & ~3u;
    }
    const UINT subresource = o.desc.type == ImageType::k3D
                                 ? r.level
                                 : D3D11CalcSubresource(r.level, r.layer, o.desc.levels);
    if (o.desc.type == ImageType::k3D) {
      box.back = std::max<UINT>(o.desc.depth >> r.level, 1);
    }
    context_->UpdateSubresource(o.resource.Get(), subresource, &box, memory + r.offset, row_pitch,
                                layer_pitch);
  }
  Written(o);
}

void Backend::UploadBuffer(Buffer* staging, Buffer* buffer, const BufferUpload& region) {
  call_times::Scope call_time(call_times::kUploadBuffer);
  if (WriteStream(staging, buffer, region)) {
    EndStreamWrites();
    return;
  }
  BufferObject& to = Object(buffer);
  if (!to.buffer) {
    std::memcpy(to.memory.get() + region.dest_offset,
                Object(staging).memory.get() + region.source_offset, region.size);
    return;
  }
  D3D11_BOX box{UINT(region.dest_offset), 0, 0, UINT(region.dest_offset + region.size), 1, 1};
  context_->UpdateSubresource(to.buffer.Get(), 0, &box,
                              Object(staging).memory.get() + region.source_offset, 0, 0);
}

void Backend::SetStreamRegion(Buffer* buffer, uint64_t start, uint64_t slot_bytes,
                              uint32_t slots) {
  stream_ = {};
  if (!buffer || !slot_bytes || !slots) {
    return;
  }
  D3D11_BUFFER_DESC info{};
  info.ByteWidth = UINT(slots * kStreamSlotBytes);
  info.Usage = D3D11_USAGE_DYNAMIC;
  info.BindFlags = D3D11_BIND_VERTEX_BUFFER | D3D11_BIND_INDEX_BUFFER;
  info.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
  HRESULT hr = device_->CreateBuffer(&info, nullptr, &stream_.buffer);
  if (FAILED(hr)) {
    // The arena alone then, as before.
    ITC_LOG_ERROR("D3D11: the stream buffer ({} bytes) couldn't be made: {:08X}", info.ByteWidth,
                  uint32_t(hr));
    stream_ = {};
    return;
  }
  stream_.arena = &Object(buffer);
  stream_.start = start;
  stream_.slot_bytes = slot_bytes;
  stream_.slots = slots;
  stream_.limit.assign(slots, 0);  // nothing there until a slot's frame begins
}

bool Backend::WriteStream(Buffer* staging, Buffer* buffer, const BufferUpload& region) {
  call_times::Scope call_time(call_times::kWriteStream);
  const BufferObject& to = Object(buffer);
  if (&to != stream_.arena || region.dest_offset < stream_.start) {
    return false;
  }
  const uint64_t slot = (region.dest_offset - stream_.start) / stream_.slot_bytes;
  if (slot >= stream_.slots) {
    return false;
  }
  const uint64_t in = (region.dest_offset - stream_.start) % stream_.slot_bytes;
  uint64_t& limit = stream_.limit[slot];
  if (slot != frame_index_ || in >= limit || in + region.size > kStreamSlotBytes) {
    limit = std::min(limit, in);
    counts_.stream_spills++;
    return false;
  }
  if (!stream_.mapped) {
    const D3D11_MAP map = stream_.discarded_frame == frame_serial_
                              ? D3D11_MAP_WRITE_NO_OVERWRITE
                              : D3D11_MAP_WRITE_DISCARD;
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context_->Map(stream_.buffer.Get(), 0, map, 0, &mapped))) {
      limit = std::min(limit, in);
      counts_.stream_spills++;
      return false;
    }
    stream_.mapped = static_cast<uint8_t*>(mapped.pData);
    stream_.discarded_frame = frame_serial_;
    counts_.stream_maps++;
  }
  std::memcpy(stream_.mapped + slot * kStreamSlotBytes + in,
              Object(staging).memory.get() + region.source_offset, region.size);
  counts_.stream_writes++;
  return true;
}

void Backend::EndStreamWrites() {
  call_times::Scope call_time(call_times::kWriteStream);
  if (stream_.mapped) {
    context_->Unmap(stream_.buffer.Get(), 0);
    stream_.mapped = nullptr;
  }
}

Shader* Backend::CreateShader(const ShaderDesc& desc) {
  call_times::Scope call_time(call_times::kCreate);
  if (!desc.hlsl) {
    ITC_LOG_ERROR("D3D11: a shader without HLSL");
    return nullptr;
  }
  const bool vertex = desc.stage == ShaderStage::kVertex;
  bool compiled = false;
  const auto compile_start = std::chrono::steady_clock::now();
  std::vector<uint8_t> code =
      Compile(desc.hlsl, vertex ? vertex_profile_ : pixel_profile_, desc.defines, &compiled);
  if (compiled) {  // the render thread's (Passes::State's), as g_frame_costs
    native::g_frame_costs.compiles++;
    native::g_frame_costs.compile_ns += std::chrono::duration_cast<std::chrono::nanoseconds>(
                                            std::chrono::steady_clock::now() - compile_start)
                                            .count();
  }
  if (code.empty()) {
    return nullptr;
  }
  auto object = std::make_unique<ShaderObject>();
  ShaderObject& o = *object;
  o.stage = desc.stage;
  HRESULT hr = vertex ? device_->CreateVertexShader(code.data(), code.size(), nullptr, &o.vertex)
                      : device_->CreatePixelShader(code.data(), code.size(), nullptr, &o.pixel);
  if (FAILED(hr)) {
    ITC_LOG_ERROR("D3D11: a compiled shader couldn't be made: {:08X}", uint32_t(hr));
    return nullptr;
  }
  o.bytecode = std::move(code);
  o.bindings = desc.bindings;
  o.attributes = desc.attributes;
  o.textures = uint32_t(desc.textures.size());
  o.samplers = desc.samplers;
  o.samplers_at_zero = desc.samplers_at_zero;
  // The HLSL names b4's values only where it reads them (SPIRV-Cross's
  // cbuffer SPIRV_Cross_VertexInfo): today only resolve_vert, the backend's
  // own; none of the renderer's (the billboards' instances come through
  // per-instance inputs, which D3D11 offsets by the first instance itself).
  o.reads_vertex_info = vertex && (std::strstr(desc.hlsl, "SPIRV_Cross_BaseVertex") ||
                                   std::strstr(desc.hlsl, "SPIRV_Cross_BaseInstance"));
  shaders_.push_back(std::move(object));
  return reinterpret_cast<Shader*>(shaders_.back().get());
}

Pipeline* Backend::GetPipeline(const PipelineDesc& desc, bool* made) {
  call_times::Scope call_time(call_times::kGetPipeline);
  auto [it, added] = pipelines_.try_emplace(desc);
  if (!added) {
    return it->second ? reinterpret_cast<Pipeline*>(it->second.get()) : nullptr;
  }
  if (made) {
    *made = true;
  }
  native::ScopedCost cost(native::g_frame_costs.pipeline_ns);
  native::g_frame_costs.pipelines++;
  auto object = std::make_unique<PipelineObject>();
  PipelineObject& o = *object;
  o.desc = desc;
  o.vertex = desc.vertex ? &Object(desc.vertex) : nullptr;
  o.pixel = desc.pixel ? &Object(desc.pixel) : nullptr;
  if (!o.vertex) {
    return nullptr;
  }
  // The vertex input: attribute n's semantic is TEXCOORDn (SPIRV-Cross's).
  std::vector<D3D11_INPUT_ELEMENT_DESC> elements;
  for (const VertexAttribute& a : o.vertex->attributes) {
    bool per_instance = false;
    for (const VertexBinding& b : o.vertex->bindings) {
      if (b.binding == a.binding) {
        per_instance = b.per_instance;
      }
    }
    elements.push_back({"TEXCOORD", a.location, TexelFormat(a.format), a.binding, a.offset,
                        per_instance ? D3D11_INPUT_PER_INSTANCE_DATA : D3D11_INPUT_PER_VERTEX_DATA,
                        per_instance ? 1u : 0u});
  }
  for (const VertexBinding& b : o.vertex->bindings) {
    if (b.binding < 32) {
      o.strides[b.binding] = b.stride;
    }
  }
  if (!elements.empty()) {
    HRESULT hr = device_->CreateInputLayout(elements.data(), UINT(elements.size()),
                                            o.vertex->bytecode.data(), o.vertex->bytecode.size(),
                                            &o.layout);
    if (FAILED(hr)) {
      ITC_LOG_ERROR("D3D11: an input layout couldn't be made: {:08X}", uint32_t(hr));
      return nullptr;
    }
  }
  switch (Topology(desc.topology)) {
    case Topology::kPointList: o.topology = D3D11_PRIMITIVE_TOPOLOGY_POINTLIST; break;
    case Topology::kLineList: o.topology = D3D11_PRIMITIVE_TOPOLOGY_LINELIST; break;
    case Topology::kLineStrip: o.topology = D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP; break;
    case Topology::kTriangleList: o.topology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST; break;
    case Topology::kTriangleStrip: o.topology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP; break;
    case Topology::kTriangleFan:  // as lists of indices made for it
      o.topology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
      o.fan = true;
      break;
  }
  o.culls_all = CullMode(desc.cull_mode) == CullMode::kFrontAndBack;
  D3D11_DEPTH_STENCIL_DESC depth{};
  depth.DepthEnable = desc.depth && desc.z_enable;
  depth.DepthWriteMask = desc.z_write ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
  depth.DepthFunc = D3D11_COMPARISON_FUNC(desc.z_func + 1);  // the GPU's order is D3D's minus one
  if (FAILED(device_->CreateDepthStencilState(&depth, &o.depth))) {
    return nullptr;
  }
  D3D11_BLEND_DESC blend{};
  D3D11_RENDER_TARGET_BLEND_DESC& target = blend.RenderTarget[0];
  target.BlendEnable = desc.blend_enable;
  target.SrcBlend = Blend(BlendFactor(desc.src_color), false);
  target.DestBlend = Blend(BlendFactor(desc.dst_color), false);
  target.BlendOp = BlendOperation(BlendOp(desc.color_op));
  target.SrcBlendAlpha = Blend(BlendFactor(desc.src_alpha), true);
  target.DestBlendAlpha = Blend(BlendFactor(desc.dst_alpha), true);
  target.BlendOpAlpha = BlendOperation(BlendOp(desc.alpha_op));
  target.RenderTargetWriteMask =
      Format(desc.color_format) == Format::kUndefined ? 0 : UINT8(desc.write_mask & 0xF);
  auto alpha_constant = [](uint32_t f) {
    return BlendFactor(f) == BlendFactor::kConstantAlpha ||
           BlendFactor(f) == BlendFactor::kOneMinusConstantAlpha;
  };
  o.constant_alpha = desc.blend_enable && (alpha_constant(desc.src_color) ||
                                           alpha_constant(desc.dst_color));
  if (FAILED(device_->CreateBlendState(&blend, &o.blend))) {
    return nullptr;
  }
  const std::string layout = std::format("t{}s{}/t{}s{}", o.vertex->textures, o.vertex->samplers,
                                         o.pixel ? o.pixel->textures : 0,
                                         o.pixel ? o.pixel->samplers : 0);
  auto& interned = resource_layouts_[layout];
  if (!interned) {
    interned.reset(new char);
  }
  o.resource_layout = interned.get();
  it->second = std::move(object);
  return reinterpret_cast<Pipeline*>(it->second.get());
}

TextureSet* Backend::MakeTextureSet(Shader* shader, ShaderStage stage, View* const* views,
                                    uint32_t view_count, Sampler* const* samplers,
                                    uint32_t sampler_count, bool* found) {
  call_times::Scope call_time(call_times::kTextureSet);
  Frame& frame = frames_[record_frame_];
  if (view_count > TextureSetObject::kMaxViews || sampler_count > TextureSetObject::kMaxSamplers) {
    ITC_LOG_ERROR("D3D11: a texture set of {} views and {} samplers (at most {} and {})",
                  view_count, sampler_count, TextureSetObject::kMaxViews,
                  TextureSetObject::kMaxSamplers);
    view_count = std::min(view_count, TextureSetObject::kMaxViews);
    sampler_count = std::min(sampler_count, TextureSetObject::kMaxSamplers);
  }
  // Keyed by a hash of the stage, views and samplers (no allocation a
  // lookup); sets of the same hash compared in full.
  uint64_t hash = base::Hash64(views, sizeof(void*) * view_count,
                               uint64_t(stage) << 40 ^ uint64_t(view_count) << 20 ^ sampler_count);
  hash = base::Hash64(samplers, sizeof(void*) * sampler_count, hash);
  const bool samplers_at_zero = shader && Object(shader).samplers_at_zero;
  hash ^= uint64_t(samplers_at_zero) << 63;
  Frame::SetSlot& slot = frame.FindSetSlot(hash);
  for (TextureSetObject* held = slot.head; held; held = held->next) {
    if (held->stage == stage && held->view_count == view_count &&
        held->samplers_at_zero == samplers_at_zero &&
        held->sampler_count == sampler_count &&
        (!view_count || !std::memcmp(held->views, views, sizeof(void*) * view_count)) &&
        (!sampler_count || !std::memcmp(held->samplers, samplers, sizeof(void*) * sampler_count))) {
      if (found) {
        *found = true;
      }
      return reinterpret_cast<TextureSet*>(held);
    }
  }
  if (frame.sets_used == frame.sets.size()) {
    frame.sets.push_back(std::make_unique<TextureSetObject>());
  }
  TextureSetObject* set = frame.sets[frame.sets_used++].get();
  set->stage = stage;
  set->swizzled_views = false;
  set->samplers_at_zero = samplers_at_zero;
  set->view_count = uint8_t(view_count);
  set->sampler_count = uint8_t(sampler_count);
  for (uint32_t i = 0; i < view_count; i++) {
    ViewObject* view = reinterpret_cast<ViewObject*>(views[i]);
    set->views[i] = view;
    set->images[i] = view ? view->image : nullptr;
    set->srvs[i] = view && !view->swizzled ? view->srv.Get() : nullptr;
    set->swizzled_views |= view && view->swizzled;
  }
  for (uint32_t i = 0; i < sampler_count; i++) {
    set->samplers[i] = reinterpret_cast<ID3D11SamplerState*>(samplers[i]);
  }
  if (!slot.head) {
    slot.hash = hash;
    frame.set_slots_used.push_back(uint32_t(&slot - frame.set_slots.data()));
  }
  set->next = slot.head;
  slot.head = set;
  return reinterpret_cast<TextureSet*>(set);
}

Backend::Frame::SetSlot& Backend::Frame::FindSetSlot(uint64_t hash) {
  if (2 * (set_slots_used.size() + 1) > set_slots.size()) {
    // Grown (and the frame's slots placed again) before it's half full.
    std::vector<SetSlot> old = std::move(set_slots);
    set_slots.assign(std::max<size_t>(old.size() * 2, 1024), SetSlot{});
    set_slots_used.clear();
    for (const SetSlot& o : old) {
      if (o.head) {
        size_t i = size_t(o.hash) & (set_slots.size() - 1);
        while (set_slots[i].head) {
          i = (i + 1) & (set_slots.size() - 1);
        }
        set_slots[i] = o;
        set_slots_used.push_back(uint32_t(i));
      }
    }
  }
  const size_t mask = set_slots.size() - 1;
  size_t i = size_t(hash) & mask;
  while (set_slots[i].head && set_slots[i].hash != hash) {
    i = (i + 1) & mask;
  }
  return set_slots[i];
}

bool Backend::DescribeConstants(Buffer* buffer, const uint32_t ranges[4]) {
  BufferObject& o = Object(buffer);
  if (!o.memory || (constant_offsets_ && !o.buffer)) {
    return false;
  }
  std::copy(ranges, ranges + 4, o.ranges);
  return true;
}

// A stage's textures as bound (a view that's a target now is left out: D3D11
// would unbind the target for it).
void Backend::ApplyStageResources(bool vertex_stage) {
  call_times::Scope call_time(call_times::kBindResources);
  const int s = vertex_stage ? 0 : 1;
  ID3D11ShaderResourceView* views[32];
  ID3D11SamplerState* const* samplers = nullptr;
  uint32_t count = 0, sampler_count = 0, sampler_base = 0;
  if (TextureSetObject* set = stage_sets_[s]) {
    count = set->view_count;
    for (uint32_t i = 0; i < count; i++) {
      const ImageObject* image = set->images[i];
      if (!image || image == color_image_ || image == depth_image_) {
        views[i] = nullptr;
      } else if (ID3D11ShaderResourceView* srv = set->srvs[i]) {
        views[i] = srv;
      } else {  // swizzled: its copy's, where made
        const ViewObject* view = set->views[i];
        views[i] = view->copy ? view->copy->srv.Get() : view->srv.Get();
      }
    }
    sampler_base = set->samplers_at_zero ? 0 : std::min(count, 16u);
    sampler_count = std::min<uint32_t>(set->sampler_count, 16 - sampler_base);
    samplers = set->samplers;
  }
  // The slots up to the last set's count (none past this set's), set where
  // they differ from what's bound (a view left out as a target is null
  // here, so it's unbound, and bound again once it isn't a target).
  const uint32_t clear = std::max(count, stage_view_counts_[s]);
  std::fill(views + count, views + clear, nullptr);
  ID3D11ShaderResourceView** held_views = bound_.views[s];
  uint32_t first, end;
  ChangedRange(views, held_views, clear, first, end);
  if (first < end) {
    if (vertex_stage) {
      context_->VSSetShaderResources(first, end - first, views + first);
    } else {
      context_->PSSetShaderResources(first, end - first, views + first);
    }
    std::copy(views + first, views + end, held_views + first);
    counts_.views++;
  }
  stage_view_counts_[s] = count;
  if (sampler_count) {  // after the views' slots (or from 0), as the shaders' samplers are numbered
    ID3D11SamplerState** held = bound_.samplers[s] + sampler_base;
    ChangedRange(samplers, held, sampler_count, first, end);
    if (first < end) {
      if (vertex_stage) {
        context_->VSSetSamplers(sampler_base + first, end - first, samplers + first);
      } else {
        context_->PSSetSamplers(sampler_base + first, end - first, samplers + first);
      }
      std::copy(samplers + first, samplers + end, held + first);
      counts_.samplers++;
    }
  }
}

// A stage's (0 vertex, 1 pixel) constant blocks b0-b3 bound where they
// differ from what's bound (first and number: with offsets).
void Backend::SetBlocks(int stage, ID3D11Buffer* const buffers[4], const UINT* first,
                        const UINT* number) {
  call_times::Scope call_time(call_times::kSetBlocks);
  ID3D11Buffer** held = bound_.constants[stage];
  bool same = true;
  for (int i = 0; i < 4; i++) {
    same &= held[i] == buffers[i] &&
            (!first || (bound_.first[stage][i] == first[i] && bound_.number[stage][i] == number[i]));
  }
  if (same) {
    return;
  }
  counts_.block_binds++;
  if (first) {
    if (stage == 0) {
      context1_->VSSetConstantBuffers1(0, 4, buffers, first, number);
    } else {
      context1_->PSSetConstantBuffers1(0, 4, buffers, first, number);
    }
    std::copy(first, first + 4, bound_.first[stage]);
    std::copy(number, number + 4, bound_.number[stage]);
  } else if (stage == 0) {
    context_->VSSetConstantBuffers(0, 4, buffers);
  } else {
    context_->PSSetConstantBuffers(0, 4, buffers);
  }
  std::copy(buffers, buffers + 4, held);
}

// The vertex stage's b4 (base vertex, first instance): nothing else binds it.
void Backend::SetVertexInfo() {
  ID3D11Buffer* info = vertex_info_buffer_.Get();
  if (bound_.vertex_info != info) {
    context_->VSSetConstantBuffers(4, 1, &info);
    bound_.vertex_info = info;
  }
}

void Backend::BindResources(Pipeline* pipeline, TextureSet* vertex, TextureSet* pixel,
                            Buffer* constants, const uint32_t offsets[4],
                            const uint32_t sizes[4], const uint8_t* const sources[4]) {
  call_times::Scope call_time(call_times::kBindResources);
  PipelineObject& p = Object(pipeline);
  // Swizzled views drawn again where their images changed (own passes,
  // before the constants are bound), then the constants and textures.
  RefreshSwizzles(vertex, pixel);
  // The constant blocks: the bytes written at their offsets (`sizes`, else
  // the whole ranges) copied from our memory into the buffer the shaders
  // read: DISCARD at the frame's first bind (the driver renames the buffer;
  // every bind copies all four blocks, so nothing bound needs the old
  // bytes), NO_OVERWRITE after (the frame's ranges are its own). Only what was written
  // is copied: a float block's range is 256 constants, of which a shader is
  // given a few dozen (the rest stale ring bytes no shader reads); the whole
  // range was ~14% of the render thread on an Athlon II (docs/windows.md,
  // round twelve).
  //
  // Each stage is given only the blocks its shaders declare (every game
  // vertex shader b0, b1 and b3; every pixel shader b0, b2 and b3: their
  // HLSL), the other slot null: a block's buffer renamed by a discard (b1
  // nearly every draw) is then bound to one stage only, and a block's offset
  // moving doesn't bind the other stage's again.
  BufferObject& c = Object(constants);
  ID3D11Buffer* buffers[4];
  UINT first[4], number[4];
  D3D11_MAPPED_SUBRESOURCE mapped{};
  const D3D11_MAP map =
      c.discarded_frame == frame_serial_ ? D3D11_MAP_WRITE_NO_OVERWRITE : D3D11_MAP_WRITE_DISCARD;
  bool bound = false;
  if (!constant_offsets_) {
    bound = BindBlocksWithoutOffsets(c, offsets, sources, sizes, buffers);
    std::fill(first, first + 4, 0u);
    std::fill(number, number + 4, 0u);
  } else if (SUCCEEDED(context_->Map(c.buffer.Get(), 0, map, 0, &mapped))) {
    c.discarded_frame = frame_serial_;
    const uint64_t total = (c.desc.size + 255) & ~uint64_t(255);
    for (int i = 0; i < 4; i++) {
      const uint64_t written = sizes ? std::min(sizes[i], c.ranges[i]) : c.ranges[i];
      const uint64_t size = std::min<uint64_t>((written + 15) & ~15u, c.desc.size - offsets[i]);
      std::memcpy(static_cast<uint8_t*>(mapped.pData) + offsets[i], c.memory.get() + offsets[i],
                  size);
      buffers[i] = c.buffer.Get();
      first[i] = offsets[i] / 16;
      // A multiple of 16 constants, within the buffer.
      number[i] = UINT(std::min<uint64_t>((c.ranges[i] + 255) / 256 * 16, total / 16 - first[i]));
      number[i] &= ~15u;
    }
    context_->Unmap(c.buffer.Get(), 0);
    bound = true;
  }
  if (bound) {
    const bool offsets_given = constant_offsets_;
    // Slot 2 (the pixel shaders' floats) left out of the vertex stage, slot
    // 1 (the vertex shaders') out of the pixel stage.
    ID3D11Buffer* const vertex_buffers[4] = {buffers[0], buffers[1], nullptr, buffers[3]};
    const UINT vertex_first[4] = {first[0], first[1], 0, first[3]};
    const UINT vertex_number[4] = {number[0], number[1], 0, number[3]};
    SetBlocks(0, vertex_buffers, offsets_given ? vertex_first : nullptr, vertex_number);
    if (!p.id_pixel) {
      ID3D11Buffer* const pixel_buffers[4] = {buffers[0], nullptr, buffers[2], buffers[3]};
      const UINT pixel_first[4] = {first[0], 0, first[2], first[3]};
      const UINT pixel_number[4] = {number[0], 0, number[2], number[3]};
      SetBlocks(1, pixel_buffers, offsets_given ? pixel_first : nullptr, pixel_number);
      std::copy(pixel_buffers, pixel_buffers + 4, pixel_constants_);
      std::copy(pixel_first, pixel_first + 4, pixel_first_);
      std::copy(pixel_number, pixel_number + 4, pixel_number_);
    }
  }
  BindTextureSets(vertex, pixel);
}

void Backend::RefreshSwizzles(TextureSet* vertex, TextureSet* pixel) {
  for (TextureSet* set : {vertex, pixel}) {
    if (set && reinterpret_cast<TextureSetObject*>(set)->swizzled_views) {
      const TextureSetObject& held = *reinterpret_cast<TextureSetObject*>(set);
      for (ViewObject* view : std::span(held.views, held.view_count)) {
        if (view && view->swizzled && view->copied != view->image->generation) {
          RefreshSwizzle(*view);
        }
      }
    }
  }
}

void Backend::BindTextureSets(TextureSet* vertex, TextureSet* pixel) {
  stage_sets_[0] = reinterpret_cast<TextureSetObject*>(vertex);
  stage_sets_[1] = reinterpret_cast<TextureSetObject*>(pixel);
  ApplyStageResources(true);
  ApplyStageResources(false);
}

namespace {
struct BlockObject {
  ComPtr<ID3D11Buffer> buffer;
  uint32_t size = 0;  // the buffer's (a multiple of 256)
};
}  // namespace

Block* Backend::CreateBlock(uint32_t size, const void* initial, bool /*changes*/) {
  if (!size || size > kMaxBlockSize) {
    return nullptr;
  }
  auto o = std::make_unique<BlockObject>();
  o->size = (size + 255) & ~255u;
  std::vector<uint8_t> bytes(o->size, 0);
  if (initial) {
    std::memcpy(bytes.data(), initial, size);
  }
  D3D11_BUFFER_DESC desc{};
  desc.ByteWidth = o->size;
  desc.Usage = D3D11_USAGE_DEFAULT;
  desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
  D3D11_SUBRESOURCE_DATA data{bytes.data(), 0, 0};
  if (FAILED(device_->CreateBuffer(&desc, &data, o->buffer.GetAddressOf()))) {
    ITC_LOG_ERROR("d3d11: a block of {} bytes wasn't made", size);
    return nullptr;
  }
  return reinterpret_cast<Block*>(o.release());
}

void Backend::UpdateBlock(Block* block, const void* data, uint32_t size) {
  if (!block) {
    return;
  }
  BlockObject& o = *reinterpret_cast<BlockObject*>(block);
  // A constant buffer is updated whole: the bytes past `size` as zeros.
  const void* from = data;
  if (size < o.size) {
    block_scratch_.assign(o.size, 0);
    std::memcpy(block_scratch_.data(), data, size);
    from = block_scratch_.data();
  }
  context_->UpdateSubresource(o.buffer.Get(), 0, nullptr, from, 0, 0);
}

void Backend::DestroyBlock(Block* block) {
  delete reinterpret_cast<BlockObject*>(block);  // D3D11 keeps it while in use
}

void Backend::BindBlocks(Pipeline* pipeline, TextureSet* vertex, TextureSet* pixel,
                         Block* const blocks[4]) {
  call_times::Scope call_time(call_times::kBindResources);
  PipelineObject& p = Object(pipeline);
  RefreshSwizzles(vertex, pixel);
  ID3D11Buffer* buffers[4];
  UINT first[4] = {}, number[4];
  for (int i = 0; i < 4; i++) {
    const BlockObject* o = reinterpret_cast<const BlockObject*>(blocks[i]);
    buffers[i] = o ? o->buffer.Get() : nullptr;
    number[i] = o ? o->size / 16 : 16;
  }
  // Both stages get all four (our shaders may read any block in either).
  SetBlocks(0, buffers, constant_offsets_ ? first : nullptr, number);
  if (!p.id_pixel) {
    SetBlocks(1, buffers, constant_offsets_ ? first : nullptr, number);
    std::copy(buffers, buffers + 4, pixel_constants_);
    std::copy(first, first + 4, pixel_first_);
    std::copy(number, number + 4, pixel_number_);
  }
  BindTextureSets(vertex, pixel);
}

// Without D3D11.1's offsets (Windows 7): each block's range copied into a
// dynamic buffer of its own, discarded and refilled every draw, as D3D11.0
// does it. Sized as the offsets' ranges are (a multiple of 16 constants).
bool Backend::BindBlocksWithoutOffsets(const BufferObject& c, const uint32_t offsets[4],
                                       const uint8_t* const sources[4], const uint32_t sizes[4],
                                       ID3D11Buffer* buffers[4]) {
  call_times::Scope call_time(call_times::kConstants);
  for (int i = 0; i < 4; i++) {
    buffers[i] = nullptr;
    if (!c.ranges[i] || offsets[i] >= c.desc.size) {
      continue;
    }
    const uint32_t written = sizes ? std::min(sizes[i], c.ranges[i]) : c.ranges[i];
    const uint32_t size =
        uint32_t(std::min<uint64_t>((written + 15) & ~15u, c.desc.size - offsets[i]));
    const uint32_t bound = std::min<uint32_t>((c.ranges[i] + 255) & ~255u, 65536);
    if (options_.sized_constant_blocks) {
      // The smallest size class holding what this draw wrote; the shader's
      // reads past it return 0 (D3D11 defines out-of-bounds constant reads
      // as 0), where the bytes were stale before (only what was written is
      // copied).
      const uint32_t want = std::min<uint32_t>(std::max<uint32_t>(std::bit_ceil(size), 256), 65536);
      const int size_class = std::countr_zero(want / 256);
      ComPtr<ID3D11Buffer>& buffer = sized_block_buffers_[i][size_class];
      if (!buffer) {
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = want;
        desc.Usage = D3D11_USAGE_DYNAMIC;
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        HRESULT hr = device_->CreateBuffer(&desc, nullptr, &buffer);
        if (FAILED(hr)) {
          ITC_LOG_ERROR("D3D11: a constant block of {} bytes couldn't be made: {:08X}", want,
                        uint32_t(hr));
          return false;
        }
      }
      const uint8_t* source = sources ? sources[i] : c.memory.get() + offsets[i];
      const uint32_t copied = std::min(size, want);
      BlockSource& held = block_sources_[i];
      // (A null source: the submit thread found it the same buffer, offset
      // and size as the slot's last upload, so in this size class's buffer.)
      if ((held.buffer == &c && held.offset == offsets[i] && held.size == copied &&
           held.size_class == size_class) ||
          !source) {
        buffers[i] = buffer.Get();
        continue;
      }
      held = {&c, offsets[i], copied, size_class};
      counts_.slot_maps[i]++;
      D3D11_MAPPED_SUBRESOURCE mapped{};
      if (FAILED(context_->Map(buffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        held = {};
        return false;
      }
      std::memcpy(mapped.pData, source, copied);
      context_->Unmap(buffer.Get(), 0);
      buffers[i] = buffer.Get();
      counts_.block_maps++;
      counts_.block_bytes += want;
      continue;
    }
    if (block_sizes_[i] < bound) {
      D3D11_BUFFER_DESC desc{};
      desc.ByteWidth = bound;
      desc.Usage = D3D11_USAGE_DYNAMIC;
      desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
      desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
      block_buffers_[i].Reset();
      block_sizes_[i] = 0;
      HRESULT hr = device_->CreateBuffer(&desc, nullptr, &block_buffers_[i]);
      if (FAILED(hr)) {
        ITC_LOG_ERROR("D3D11: a constant block of {} bytes couldn't be made: {:08X}", bound,
                      uint32_t(hr));
        return false;
      }
      block_sizes_[i] = bound;
      block_sources_[i] = {};
    }
    // The same block as its last upload (same buffer and offset this frame):
    // kept. Most draws repeat their blocks, and each upload is a map of the
    // driver's. (Compared by bytes at first: that memcmp cost more than the
    // maps it saved under DXVK, 2026-11-29.)
    // (From the caller's copy where given: the buffer's bytes aren't written
    // then, CopiesConstantsAtBind.)
    // (A null source: the submit thread found it the same as the last, so
    // left it out.)
    const uint8_t* source = sources ? sources[i] : c.memory.get() + offsets[i];
    const uint32_t copied = std::min(size, block_sizes_[i]);
    BlockSource& held = block_sources_[i];
    if ((held.buffer == &c && held.offset == offsets[i] && held.size == copied) || !source) {
      buffers[i] = block_buffers_[i].Get();
      continue;
    }
    held = {&c, offsets[i], copied};
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context_->Map(block_buffers_[i].Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
      held = {};
      return false;
    }
    std::memcpy(mapped.pData, source, copied);
    context_->Unmap(block_buffers_[i].Get(), 0);
    buffers[i] = block_buffers_[i].Get();
    counts_.block_maps++;
    counts_.block_bytes += block_sizes_[i];
  }
  return true;
}

// The backend's counts, every 300 frames (--log_level=info).
void Backend::LogCounts() {
  if (++counts_.frames < 300) {
    return;
  }
  const double frames = counts_.frames;
  ITC_LOG_INFO("D3D11: a frame {:.0f} constant block maps ({:.0f} KB renamed), {:.0f} constant "
               "buffer binds; {:.1f} stream buffer maps for {:.1f} uploads, {:.1f} to the arena",
               counts_.block_maps / frames, counts_.block_bytes / frames / 1024.0,
               counts_.block_binds / frames, counts_.stream_maps / frames,
               counts_.stream_writes / frames, counts_.stream_spills / frames);
  ITC_LOG_INFO("D3D11: a frame {:.0f} draws; {:.0f} viewports ({:.0f} the same as set), {:.0f} "
               "scissors ({:.0f} the same), {:.0f} vertex info updates ({:.0f} skipped, unread); {:.0f} "
               "input layouts, {:.0f} "
               "topologies, {:.0f} vertex and {:.0f} pixel shaders, {:.0f} depth, {:.0f} blend and "
               "{:.0f} raster states; {:.0f} vertex and {:.0f} index buffer binds, {:.0f} view and "
               "{:.0f} sampler binds, {:.0f} fan index maps",
               counts_.draws / frames, counts_.viewports / frames, counts_.viewports_same / frames,
               counts_.scissors / frames, counts_.scissors_same / frames,
               counts_.vertex_info / frames, counts_.vertex_info_unread / frames,
               counts_.layouts / frames, counts_.topologies / frames,
               counts_.vertex_shaders / frames, counts_.pixel_shaders / frames,
               counts_.depth_states / frames, counts_.blend_states / frames,
               counts_.raster_states / frames, counts_.vertex_buffers / frames,
               counts_.index_buffers / frames, counts_.views / frames, counts_.samplers / frames,
               counts_.fan_maps / frames);
  ITC_LOG_INFO("D3D11: a frame's block maps by slot: b0 {:.0f}, b1 {:.0f}, b2 {:.0f}, b3 {:.0f}",
               counts_.slot_maps[0] / frames, counts_.slot_maps[1] / frames,
               counts_.slot_maps[2] / frames, counts_.slot_maps[3] / frames);
  ITC_LOG_INFO("D3D11: a frame {:.1f} swizzled view copies, {:.0f} pixels drawn for them",
               counts_.swizzle_refreshes / frames, counts_.swizzle_pixels / frames);
  counts_ = {};
}

void Backend::ApplyTargets() {
  context_->OMSetRenderTargets(color_target_ ? 1 : 0, &color_target_, depth_target_);
}

void Backend::BeginPass(const PassTarget& color, const PassTarget& depth, const Rect& area) {
  call_times::Scope call_time(call_times::kBeginPass);
  color_image_ = color.image ? &Object(color.image) : nullptr;
  depth_image_ = depth.image ? &Object(depth.image) : nullptr;
  color_target_ = color_image_ ? color_image_->rtv.Get() : nullptr;
  depth_target_ = depth_image_ ? depth_image_->dsv.Get() : nullptr;
  ApplyTargets();
  in_pass_ = true;
  const D3D11_RECT rect{area.x, area.y, LONG(area.x + int32_t(area.width)),
                        LONG(area.y + int32_t(area.height))};
  if (color_image_ && color.load == LoadOp::kClear && color_target_) {
    float value[4];
    ClearFloats(color_image_->desc.format, color.clear_color, value);
    if (CoversWhole(*color_image_, area)) {
      // All of the view: drivers take their fast clear for this, where a
      // rect clear may become a fill.
      context_->ClearRenderTargetView(color_target_, value);
    } else if (context1_) {
      context1_->ClearView(color_target_, value, &rect, 1);  // the pass's area alone, as Vulkan's
    } else {
      ClearPart(*color_image_, color_target_, value, area);
    }
  }
  if (depth_image_ && depth.load == LoadOp::kClear && depth_target_) {
    // D3D11 clears all of a depth view.
    context_->ClearDepthStencilView(
        depth_target_,
        D3D11_CLEAR_DEPTH | (HasStencil(depth_image_->desc.format) ? D3D11_CLEAR_STENCIL : 0),
        depth.clear_depth, UINT8(depth.clear_stencil));
  }
  if (color_image_) Written(*color_image_);
  if (depth_image_) Written(*depth_image_);
  // Binding the targets unbinds them where they were textures: the stages'
  // textures again (the targets left out).
  ApplyStageResources(true);
  ApplyStageResources(false);
}

// Whether a pass's area covers all of the image's view (level 0).
bool Backend::CoversWhole(const ImageObject& image, const Rect& area) {
  return area.x <= 0 && area.y <= 0 &&
         int64_t(area.x) + area.width >= int64_t(image.desc.width) &&
         int64_t(area.y) + area.height >= int64_t(image.desc.height);
}

// A color pass's clear without ClearView (D3D11.0, Windows 7): all of the
// view where the area covers it, else a draw of the color over the area (an
// integer format's cleared whole: a float shader can't write it).
void Backend::ClearPart(ImageObject& image, ID3D11RenderTargetView* target, const float value[4],
                        const Rect& area) {
  const bool whole = CoversWhole(image, area);
  if (whole || IsInteger(image.desc.format) || !clear_.pixel) {
    if (!whole && !warned_clear_) {
      warned_clear_ = true;
      ITC_LOG_WARN("D3D11: a clear of part of an integer target cleared all of it");
    }
    context_->ClearRenderTargetView(target, value);
    return;
  }
  BeginOwnPass(target, area, clear_, value);
  context_->Draw(3, 0);
  EndOwnPass();
}

void Backend::EndPass() {
  call_times::Scope call_time(call_times::kEndPass);
  in_pass_ = false;
  color_image_ = depth_image_ = nullptr;
  color_target_ = nullptr;
  depth_target_ = nullptr;
  context_->OMSetRenderTargets(0, nullptr, nullptr);
}

// Set only where it differs from what the context holds. D3D11 keeps the
// viewport and scissor across target binds (OMSetRenderTargets doesn't
// reset them); the own passes put viewport_ and scissor_ back
// (EndOwnPass), and only ClearState (the destructor's) drops them.
void Backend::SetViewport(const Viewport& v) {
  const D3D11_VIEWPORT next{v.x, v.y, v.width, v.height, v.min_depth, v.max_depth};
  counts_.viewports++;
  if (viewport_known_ && std::memcmp(&next, &viewport_, sizeof(next)) == 0) {
    counts_.viewports_same++;
    return;
  }
  viewport_ = next;
  viewport_known_ = true;
  context_->RSSetViewports(1, &viewport_);
}

void Backend::SetScissor(const Rect& r) {
  const D3D11_RECT next{r.x, r.y, LONG(r.x + int32_t(r.width)), LONG(r.y + int32_t(r.height))};
  counts_.scissors++;
  if (scissor_known_ && std::memcmp(&next, &scissor_, sizeof(next)) == 0) {
    counts_.scissors_same++;
    return;
  }
  scissor_ = next;
  scissor_known_ = true;
  context_->RSSetScissorRects(1, &scissor_);
}

// b4 written where its values differ from what it holds.
void Backend::UpdateVertexInfo(int32_t base_vertex, int32_t first_instance) {
  if (vertex_info_[0] == base_vertex && vertex_info_[1] == first_instance) {
    return;
  }
  vertex_info_[0] = base_vertex;
  vertex_info_[1] = first_instance;
  const int32_t info[4] = {base_vertex, first_instance, 0, 0};
  context_->UpdateSubresource(vertex_info_buffer_.Get(), 0, nullptr, info, 0, 0);
  counts_.vertex_info++;
}

void Backend::SetDepthBias(float constant, float slope) {
  if (constant != bias_constant_ || slope != bias_slope_) {
    bias_constant_ = constant;
    bias_slope_ = slope;
    raster_dirty_ = true;
  }
}

void Backend::SetBlendConstants(const float constants[4]) {
  std::copy(constants, constants + 4, blend_constants_);
  blend_dirty_ = true;
}

void Backend::BindPipeline(Pipeline* pipeline) {
  PipelineObject* p = &Object(pipeline);
  if (p != pipeline_) {
    pipeline_ = p;
    pipeline_dirty_ = raster_dirty_ = blend_dirty_ = vertex_buffers_dirty_ = true;
  }
}

void Backend::BindVertexBuffers(Buffer* buffer, uint32_t count, const uint64_t* offsets) {
  vertex_buffer_ = &Object(buffer);
  vertex_buffer_count_ = std::min<uint32_t>(count, 32);
  std::copy(offsets, offsets + vertex_buffer_count_, vertex_offsets_);
  vertex_buffers_dirty_ = true;
}

void Backend::BindIndexBuffer(Buffer* buffer, uint64_t offset, bool index_32bit) {
  index_buffer_ = &Object(buffer);
  index_offset_ = offset;
  index_32bit_ = index_32bit;
  index_dirty_ = true;
}

// What changed since the last draw, applied.
bool Backend::FlushDraw() {
  call_times::Scope call_time(call_times::kFlushDraw);
  PipelineObject* p = pipeline_;
  if (!p) {
    return false;
  }
  // Each piece set only where it differs from what's bound (pipelines often
  // share shaders and states).
  if (pipeline_dirty_) {
    if (ID3D11InputLayout* layout = p->layout.Get(); bound_.layout != layout) {
      context_->IASetInputLayout(layout);
      counts_.layouts++;
      bound_.layout = layout;
    }
    if (bound_.topology != p->topology) {
      context_->IASetPrimitiveTopology(p->topology);
      counts_.topologies++;
      bound_.topology = p->topology;
    }
    if (ID3D11VertexShader* vertex = p->vertex->vertex.Get(); bound_.vertex_shader != vertex) {
      context_->VSSetShader(vertex, nullptr, 0);
      counts_.vertex_shaders++;
      bound_.vertex_shader = vertex;
    }
    // No pixel shader and not the ID pass's (id_pixel set only by
    // GetIdPipeline): none bound, a depth-only draw.
    if (ID3D11PixelShader* pixel = p->pixel ? p->pixel->pixel.Get() : p->id_pixel.Get();
        bound_.pixel_shader != pixel) {
      context_->PSSetShader(pixel, nullptr, 0);
      counts_.pixel_shaders++;
      bound_.pixel_shader = pixel;
    }
    if (ID3D11DepthStencilState* depth = p->depth.Get(); bound_.depth != depth) {
      context_->OMSetDepthStencilState(depth, 0);
      counts_.depth_states++;
      bound_.depth = depth;
    }
    SetVertexInfo();
    pipeline_dirty_ = false;
  }
  if (blend_dirty_) {
    float factor[4] = {blend_constants_[0], blend_constants_[1], blend_constants_[2],
                       blend_constants_[3]};
    if (p->constant_alpha) {  // the constant's alpha for color too
      factor[0] = factor[1] = factor[2] = factor[3];
    }
    if (bound_.blend != p->blend.Get() ||
        std::memcmp(bound_.blend_factor, factor, sizeof(factor))) {
      context_->OMSetBlendState(p->blend.Get(), factor, 0xFFFFFFFF);
      counts_.blend_states++;
      bound_.blend = p->blend.Get();
      std::copy(factor, factor + 4, bound_.blend_factor);
    }
    blend_dirty_ = false;
  }
  if (raster_dirty_) {
    // Depth bias only with a depth target (as Vulkan's pipelines enable
    // it); D3D's constant is a whole number of the depth format's units.
    const int32_t bias = p->desc.depth ? int32_t(base::LRound(bias_constant_)) : 0;
    const float slope = p->desc.depth ? bias_slope_ : 0.0f;
    const uint64_t key = (uint64_t(uint32_t(bias)) << 32) ^ std::bit_cast<uint32_t>(slope) ^
                         (uint64_t(p->desc.cull_mode & 3) << 61) ^
                         (uint64_t(p->desc.front_clockwise & 1) << 60);
    ComPtr<ID3D11RasterizerState>& state = rasterizers_[key];
    if (!state) {
      D3D11_RASTERIZER_DESC raster{};
      raster.FillMode = D3D11_FILL_SOLID;
      const CullMode cull = CullMode(p->desc.cull_mode);
      raster.CullMode = cull == CullMode::kFront  ? D3D11_CULL_FRONT
                        : cull == CullMode::kBack ? D3D11_CULL_BACK
                                                  : D3D11_CULL_NONE;
      // The frame on screen is the same in both (the vertex shaders' Y
      // flip and D3D's viewport cancel), and both name winding as seen
      // there.
      raster.FrontCounterClockwise = p->desc.front_clockwise ? FALSE : TRUE;
      raster.DepthBias = bias;
      raster.SlopeScaledDepthBias = slope;
      raster.DepthClipEnable = TRUE;
      raster.ScissorEnable = TRUE;
      device_->CreateRasterizerState(&raster, &state);
    }
    if (bound_.raster != state.Get()) {
      context_->RSSetState(state.Get());
      counts_.raster_states++;
      bound_.raster = state.Get();
    }
    raster_dirty_ = false;
  }
  if (vertex_buffers_dirty_ && vertex_buffer_ && vertex_buffer_->buffer) {
    ID3D11Buffer* buffers[32];
    UINT strides[32], offsets[32];
    bool same = true;
    for (uint32_t i = 0; i < vertex_buffer_count_; i++) {
      const uint64_t streamed = StreamOffset(vertex_buffer_, vertex_offsets_[i]);
      const bool in_stream = streamed != UINT64_MAX;
      buffers[i] = in_stream ? stream_.buffer.Get() : vertex_buffer_->buffer.Get();
      strides[i] = p->strides[i];
      offsets[i] = UINT(in_stream ? streamed : vertex_offsets_[i]);
      same &= bound_.vertex_buffers[i] == buffers[i] && bound_.strides[i] == strides[i] &&
              bound_.offsets[i] == offsets[i];
    }
    // (Slots past the count are left as they are either way.)
    if (!same) {
      context_->IASetVertexBuffers(0, vertex_buffer_count_, buffers, strides, offsets);
      counts_.vertex_buffers++;
      std::copy(buffers, buffers + vertex_buffer_count_, bound_.vertex_buffers);
      std::copy(strides, strides + vertex_buffer_count_, bound_.strides);
      std::copy(offsets, offsets + vertex_buffer_count_, bound_.offsets);
    }
    vertex_buffers_dirty_ = false;
  }
  if (index_dirty_ && index_buffer_ && index_buffer_->buffer) {
    const uint64_t streamed = StreamOffset(index_buffer_, index_offset_);
    const bool in_stream = streamed != UINT64_MAX;
    ID3D11Buffer* buffer = in_stream ? stream_.buffer.Get() : index_buffer_->buffer.Get();
    const DXGI_FORMAT format = index_32bit_ ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT;
    const UINT offset = UINT(in_stream ? streamed : index_offset_);
    if (bound_.index != buffer || bound_.index_format != format || bound_.index_offset != offset) {
      context_->IASetIndexBuffer(buffer, format, offset);
      counts_.index_buffers++;
      bound_.index = buffer;
      bound_.index_format = format;
      bound_.index_offset = offset;
    }
    index_dirty_ = false;
  }
  return true;
}

void Backend::Draw(uint32_t vertices, uint32_t instances, uint32_t first_vertex,
                   uint32_t first_instance) {
  call_times::Scope call_time(call_times::kDraw);
  if (!pipeline_ || pipeline_->culls_all || !FlushDraw()) {
    return;
  }
  // D3D's vertex ID counts from the first vertex already; its instance ID
  // doesn't from the first instance.
  // b4 kept up to date only for a vertex shader that reads it (it holds what
  // it was last written; a reader's draw writes it where that differs).
  if (pipeline_->vertex->reads_vertex_info) {
    UpdateVertexInfo(0, int32_t(first_instance));
  } else if (vertex_info_[0] != 0 || vertex_info_[1] != int32_t(first_instance)) {
    counts_.vertex_info_unread++;
  }
  counts_.draws++;
  if (!pipeline_->fan) {
    call_times::Scope driver_time(call_times::kDriverDraw);
    context_->DrawInstanced(vertices, instances, first_vertex, first_instance);
    return;
  }
  if (vertices < 3) {
    return;
  }
  // A fan as a list: (first, first + i, first + i + 1).
  const uint32_t count = 3 * (vertices - 2);
  const UINT bytes = count * 4;
  if (bytes > kFanIndexBytes) {
    return;
  }
  if (!fan_indices_) {
    // Made at the first fan drawn (none are now).
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = kFanIndexBytes;
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = D3D11_BIND_INDEX_BUFFER;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(device_->CreateBuffer(&desc, nullptr, &fan_indices_))) {
      if (!warned_fan_buffer_) {
        warned_fan_buffer_ = true;
        ITC_LOG_ERROR("D3D11: the triangle fans' index buffer wasn't made; fans not drawn");
      }
      return;
    }
    fan_index_at_ = kFanIndexBytes;  // the first use discards
  }
  D3D11_MAP map = D3D11_MAP_WRITE_NO_OVERWRITE;
  if (fan_index_at_ + bytes > kFanIndexBytes) {
    map = D3D11_MAP_WRITE_DISCARD;
    fan_index_at_ = 0;
  }
  D3D11_MAPPED_SUBRESOURCE mapped{};
  counts_.fan_maps++;
  if (FAILED(context_->Map(fan_indices_.Get(), 0, map, 0, &mapped))) {
    return;
  }
  uint32_t* out = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(mapped.pData) + fan_index_at_);
  for (uint32_t i = 1; i + 1 < vertices; i++) {
    *out++ = first_vertex;
    *out++ = first_vertex + i;
    *out++ = first_vertex + i + 1;
  }
  context_->Unmap(fan_indices_.Get(), 0);
  if (bound_.index != fan_indices_.Get() || bound_.index_format != DXGI_FORMAT_R32_UINT ||
      bound_.index_offset != 0) {
    context_->IASetIndexBuffer(fan_indices_.Get(), DXGI_FORMAT_R32_UINT, 0);
    bound_.index = fan_indices_.Get();
    bound_.index_format = DXGI_FORMAT_R32_UINT;
    bound_.index_offset = 0;
  }
  context_->DrawIndexedInstanced(count, instances, fan_index_at_ / 4, 0, first_instance);
  fan_index_at_ += bytes;
  index_dirty_ = true;  // the renderer's index buffer again at the next indexed draw
}

void Backend::DrawIndexed(uint32_t indices, uint32_t instances, uint32_t first_index,
                          int32_t base_vertex, uint32_t first_instance) {
  call_times::Scope call_time(call_times::kDraw);
  if (!pipeline_ || pipeline_->culls_all) {
    return;
  }
  if (pipeline_->fan) {
    if (!warned_indexed_fan_) {
      warned_indexed_fan_ = true;
      ITC_LOG_WARN("D3D11: an indexed triangle fan, not drawn (not done yet)");
    }
    return;
  }
  if (!FlushDraw()) {
    return;
  }
  if (pipeline_->vertex->reads_vertex_info) {  // as Draw's
    UpdateVertexInfo(base_vertex, int32_t(first_instance));
  } else if (vertex_info_[0] != base_vertex || vertex_info_[1] != int32_t(first_instance)) {
    counts_.vertex_info_unread++;
  }
  counts_.draws++;
  call_times::Scope driver_time(call_times::kDriverDraw);
  context_->DrawIndexedInstanced(indices, instances, first_index, base_vertex, first_instance);
}

// Copies and clears in the frame (outside passes).

void Backend::ClearColor(Image* image, const uint32_t bits[4]) {
  call_times::Scope call_time(call_times::kClear);
  ImageObject& o = Object(image);
  if (!o.rtv) {
    return;
  }
  float value[4];
  ClearFloats(o.desc.format, bits, value);
  context_->ClearRenderTargetView(o.rtv.Get(), value);
  Written(o);
}

void Backend::ClearDepthStencil(Image* image, float depth, uint32_t stencil, bool clear_depth,
                                bool clear_stencil) {
  call_times::Scope call_time(call_times::kClear);
  ImageObject& o = Object(image);
  if (!o.dsv) {
    return;
  }
  // A depth-only image's stencil isn't there: only its depth is cleared.
  const UINT flags = (clear_depth ? D3D11_CLEAR_DEPTH : 0) |
                     (clear_stencil && HasStencil(o.desc.format) ? D3D11_CLEAR_STENCIL : 0);
  if (!flags) {
    return;
  }
  context_->ClearDepthStencilView(o.dsv.Get(), flags, depth, UINT8(stencil));
  Written(o);
}

void Backend::CopyImage(Image* source, Image* dest, uint32_t width, uint32_t height) {
  call_times::Scope call_time(call_times::kCopy);
  ImageObject& from = Object(source);
  ImageObject& to = Object(dest);
  // Depth and multisampled images copy whole subresources only.
  const bool whole = IsDepth(from.desc.format) || from.desc.samples > 1;
  if (whole) {
    if (from.desc.width != to.desc.width || from.desc.height != to.desc.height) {
      if (!warned_copy_) {
        warned_copy_ = true;
        ITC_LOG_WARN("D3D11: a depth or multisampled copy between sizes, not made");
      }
      return;
    }
    context_->CopySubresourceRegion(to.resource.Get(), 0, 0, 0, 0, from.resource.Get(), 0,
                                    nullptr);
  } else {
    D3D11_BOX box{0, 0, 0, width, height, 1};
    context_->CopySubresourceRegion(to.resource.Get(), 0, 0, 0, 0, from.resource.Get(), 0, &box);
  }
  Written(to);
}

void Backend::CopyImageLayer(Image* source, uint32_t source_layer, Image* dest,
                             uint32_t dest_layer, uint32_t levels) {
  call_times::Scope call_time(call_times::kCopy);
  ImageObject& from = Object(source);
  ImageObject& to = Object(dest);
  // A copy D3D11 would refuse (a native runtime skips it without a word; DXVK
  // carries some out): logged, the first 64 (the GTX 550 Ti's signs read
  // the merged draws' texture arrays wrong, docs/scenery-batches.md).
  {
    static std::atomic<uint32_t> logged{0};
    D3D11_TEXTURE2D_DESC f{}, t{};
    ComPtr<ID3D11Texture2D> f2d, t2d;
    const bool textures = SUCCEEDED(from.resource.As(&f2d)) && SUCCEEDED(to.resource.As(&t2d));
    if (textures) {
      f2d->GetDesc(&f);
      t2d->GetDesc(&t);
    }
    const bool bad = !textures || f.Format != t.Format || f.Width != t.Width ||
                     f.Height != t.Height || f.SampleDesc.Count != t.SampleDesc.Count ||
                     levels > f.MipLevels || levels > t.MipLevels || source_layer >= f.ArraySize ||
                     dest_layer >= t.ArraySize || from.decoded != to.decoded ||
                     from.desc.format != to.desc.format;
    if (bad && logged.fetch_add(1) < 64) {
      ITC_LOG_ERROR(
          "D3D11: a layer copy that doesn't match: levels {}, source layer {} of {} "
          "({}x{}, {} levels, DXGI {}, format {}, decoded {}, samples {}), dest layer {} of {} "
          "({}x{}, {} levels, DXGI {}, format {}, decoded {}, samples {}){}",
          levels, source_layer, f.ArraySize, f.Width, f.Height, f.MipLevels, uint32_t(f.Format),
          uint32_t(from.desc.format), from.decoded, f.SampleDesc.Count, dest_layer, t.ArraySize,
          t.Width, t.Height, t.MipLevels, uint32_t(t.Format), uint32_t(to.desc.format), to.decoded,
          t.SampleDesc.Count, textures ? "" : " (not both 2D textures)");
    }
  }
  for (uint32_t level = 0; level < levels; level++) {
    context_->CopySubresourceRegion(to.resource.Get(),
                                    D3D11CalcSubresource(level, dest_layer, to.desc.levels), 0, 0,
                                    0, from.resource.Get(),
                                    D3D11CalcSubresource(level, source_layer, from.desc.levels),
                                    nullptr);
  }
  Written(to);
}

void Backend::BlitImage(Image* source, const Rect& from, Image* dest, const Rect& to,
                        Filter filter) {
  call_times::Scope call_time(call_times::kCopy);
  ImageObject& s = Object(source);
  ImageObject& d = Object(dest);
  if (!s.srv_2d || !d.rtv) {
    return;
  }
  const float constants[8] = {float(to.x), float(to.y), float(to.width), float(to.height),
                              float(from.x) / float(s.desc.width),
                              float(from.y) / float(s.desc.height),
                              float(from.width) / float(s.desc.width),
                              float(from.height) / float(s.desc.height)};
  BeginOwnPass(d.rtv.Get(), to, blit_, constants);
  ID3D11ShaderResourceView* view = s.srv_2d.Get();
  ID3D11SamplerState* sampler = SamplerFor(filter);
  context_->PSSetShaderResources(0, 1, &view);
  context_->PSSetSamplers(0, 1, &sampler);
  context_->Draw(3, 0);
  EndOwnPass();
  Written(d);
}

void Backend::ResolveImage(Image* source, Image* dest, uint32_t width, uint32_t height) {
  call_times::Scope call_time(call_times::kResolve);
  ImageObject& from = Object(source);
  ImageObject& to = Object(dest);
  if (from.desc.width == to.desc.width && from.desc.height == to.desc.height) {
    context_->ResolveSubresource(to.resource.Get(), 0, from.resource.Get(), 0, from.format);
  } else {
    // Through an image of the source's size, then the corner copied.
    if (!resolve_temp_ || resolve_temp_->desc.width != from.desc.width ||
        resolve_temp_->desc.height != from.desc.height ||
        resolve_temp_->desc.format != from.desc.format) {
      ImageDesc desc = from.desc;
      desc.samples = 1;
      desc.usage = kImageCopySource | kImageCopyDest;
      resolve_temp_.reset(reinterpret_cast<ImageObject*>(CreateImage(desc)));
      if (!resolve_temp_) {
        return;
      }
    }
    context_->ResolveSubresource(resolve_temp_->resource.Get(), 0, from.resource.Get(), 0,
                                 from.format);
    D3D11_BOX box{0, 0, 0, width, height, 1};
    context_->CopySubresourceRegion(to.resource.Get(), 0, 0, 0, 0, resolve_temp_->resource.Get(),
                                    0, &box);
  }
  Written(to);
}

void Backend::CopyBufferToImage(Buffer* buffer, Image* image, const ImageUpload* regions,
                                uint32_t count) {
  UploadImage(buffer, image, regions, count);
}

void Backend::CopyImageToBuffer(Image* image, Buffer* buffer, uint64_t offset, uint32_t width,
                                uint32_t height) {
  call_times::Scope call_time(call_times::kCopy);
  ImageObject& o = Object(image);
  BufferObject& b = Object(buffer);
  if (!b.memory || o.desc.type == ImageType::k3D || o.desc.samples > 1) {
    return;
  }
  const bool depth = IsDepth(o.desc.format);
  // A depth image's copy is of all of it (D3D11's rule).
  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = depth ? o.desc.width : width;
  desc.Height = depth ? o.desc.height : height;
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = o.format;
  desc.SampleDesc.Count = 1;
  desc.Usage = D3D11_USAGE_STAGING;
  desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  Readback r;
  if (FAILED(device_->CreateTexture2D(&desc, nullptr, &r.staging))) {
    return;
  }
  if (depth) {
    context_->CopySubresourceRegion(r.staging.Get(), 0, 0, 0, 0, o.resource.Get(), 0, nullptr);
  } else {
    D3D11_BOX box{0, 0, 0, width, height, 1};
    context_->CopySubresourceRegion(r.staging.Get(), 0, 0, 0, 0, o.resource.Get(), 0, &box);
  }
  r.buffer = &b;
  r.offset = offset;
  r.width = width;
  r.height = height;
  r.texel_bytes = TexelBytes(o.desc.format);
  r.depth = depth;
  frames_[frame_index_].readbacks.push_back(std::move(r));
}

// Views: D3D11's have no swizzle; a swizzled one is a copy of its image
// through the swizzle (docs/d3d11-backend.md, open question 4), drawn again
// when the image changes.
View* Backend::CreateView(Image* image, const ViewDesc& desc) {
  call_times::Scope call_time(call_times::kCreateView);
  auto object = std::make_unique<ViewObject>();
  ViewObject& v = *object;
  ImageObject& o = Object(image);
  v.image = &o;
  v.desc = desc;
  // The plain view where the swizzle differs only in components the format
  // doesn't have: a copy in the source's format (every uncompressed color
  // format, BC5's RG8) keeps only those too, so they read as D3D11's 0, 0, 1
  // either way. A depth image (one component) handed over to its texture
  // comes with RRRR; its readers (the shadow taps of plshd00 and dlshd00)
  // use only .x, so its plain view too, where before it was copied into
  // RGBA32F every frame (docs/less-gpu.md, "D3D11 backend" 1).
  bool identity = true;
  for (uint32_t i = 0; i < Components(o.desc.format); i++) {
    identity = identity && desc.swizzle[i] == Swizzle(i);
  }
  const bool depth = IsDepth(o.desc.format);
  D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
  srv.Format = depth ? DepthSampled(o.desc.format) : o.format;
  // The layers seen (a 2D array's range, ViewDesc's base_layer and layers;
  // every other kind all of them). Direct3D 10's views take a range too, so
  // this holds at feature levels 10_0 and 10_1.
  const bool layer_range =
      desc.type == ImageType::k2DArray && o.desc.type == ImageType::k2DArray &&
      o.desc.samples <= 1 && (desc.base_layer != 0 || (desc.layers && desc.layers < o.desc.layers));
  const uint32_t base_layer = layer_range ? std::min(desc.base_layer, o.desc.layers - 1) : 0;
  const uint32_t view_layers =
      !layer_range  ? o.desc.layers
      : desc.layers ? std::min(desc.layers, o.desc.layers - base_layer)
                    : o.desc.layers - base_layer;
  auto dimension = [&](const ImageObject& of, D3D11_SHADER_RESOURCE_VIEW_DESC& d,
                       uint32_t first_layer) {
    const uint32_t levels = of.desc.levels, layers = of.desc.layers;
    if (desc.type == ImageType::k3D) {
      d.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE3D;
      d.Texture3D.MipLevels = levels;
    } else if (of.desc.samples > 1) {
      d.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DMSARRAY;
      d.Texture2DMSArray.ArraySize = layers;
    } else if (desc.type == ImageType::kCube) {
      d.ViewDimension =
          layers > 6 ? D3D11_SRV_DIMENSION_TEXTURECUBEARRAY : D3D11_SRV_DIMENSION_TEXTURECUBE;
      d.TextureCubeArray.MipLevels = levels;
      d.TextureCubeArray.NumCubes = layers / 6;
    } else if (desc.type == ImageType::k2DArray || layers > 1) {
      d.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
      d.Texture2DArray.MipLevels = levels;
      d.Texture2DArray.FirstArraySlice = first_layer;
      d.Texture2DArray.ArraySize = layer_range ? view_layers : layers;
    } else {
      d.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
      d.Texture2D.MipLevels = levels;
    }
  };
  dimension(o, srv, base_layer);
  if (FAILED(device_->CreateShaderResourceView(o.resource.Get(), &srv, &v.srv))) {
    return nullptr;
  }
  const bool swizzled = desc.swizzle[0] != Swizzle::kR || desc.swizzle[1] != Swizzle::kG ||
                        desc.swizzle[2] != Swizzle::kB || desc.swizzle[3] != Swizzle::kA;
  if (swizzled &&
      log_swizzles_.insert(uint32_t(o.desc.format) << 24 | uint32_t(desc.swizzle[0]) << 9 |
                           uint32_t(desc.swizzle[1]) << 6 | uint32_t(desc.swizzle[2]) << 3 |
                           uint32_t(desc.swizzle[3])).second) {
    ITC_LOG_INFO("D3D11: swizzled views of format {}: {} {} {} {} ({})", int(o.desc.format),
                 int(desc.swizzle[0]), int(desc.swizzle[1]), int(desc.swizzle[2]),
                 int(desc.swizzle[3]), identity ? "plain view" : "by copy");
  }
  if (!identity) {
    if (IsInteger(o.desc.format) || o.desc.type == ImageType::k3D || o.desc.samples > 1 ||
        !o.srv_array) {
      if (!warned_swizzle_) {
        warned_swizzle_ = true;
        ITC_LOG_WARN("D3D11: a swizzled view of format {} type {}, not swizzled",
                     int(o.desc.format), int(o.desc.type));
      }
    } else {
      // The copy: the same shape (only the layers seen), in a format it can
      // be drawn into.
      ImageDesc copy = o.desc;
      copy.layers = view_layers;
      copy.format = IsCompressed(o.desc.format)  // (a decoded one too)
                        ? (o.desc.format == Format::kBC5 ? Format::kR8G8Unorm
                                                         : Format::kR8G8B8A8Unorm)
                    : depth ? Format::kR32G32B32A32Float  // the depth, wherever the swizzle puts it
                            : o.desc.format;
      copy.usage = kImageSampled | kImageColorTarget;
      Image* made = CreateImage(copy);
      if (made) {
        v.copy.reset(&Object(made));
        D3D11_SHADER_RESOURCE_VIEW_DESC copy_srv{};
        copy_srv.Format = v.copy->format;
        dimension(*v.copy, copy_srv, 0);
        v.copy->srv.Reset();
        device_->CreateShaderResourceView(v.copy->resource.Get(), &copy_srv, &v.copy->srv);
        v.swizzled = true;
        v.base_layer = base_layer;
      }
    }
  }
  return reinterpret_cast<View*>(object.release());
}

void Backend::DestroyView(View* view) {
  call_times::Scope call_time(call_times::kDestroy);
  if (view) {
    delete reinterpret_cast<ViewObject*>(view);
  }
}

void Backend::RefreshSwizzle(ViewObject& v) {
  ImageObject& from = *v.image;
  ImageObject& to = *v.copy;
  const uint32_t levels = to.desc.levels, layers = to.desc.layers;
  if (v.copy_targets.empty()) {
    v.copy_targets.resize(size_t(levels) * layers);
    for (uint32_t level = 0; level < levels; level++) {
      for (uint32_t layer = 0; layer < layers; layer++) {
        D3D11_RENDER_TARGET_VIEW_DESC rtv{};
        rtv.Format = to.format;
        rtv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY;
        rtv.Texture2DArray = {level, layer, 1};
        device_->CreateRenderTargetView(to.resource.Get(), &rtv,
                                        &v.copy_targets[size_t(level) * layers + layer]);
      }
    }
  }
  struct {
    int32_t select[4];
    int32_t level, layer;
  } constants;
  for (int i = 0; i < 4; i++) {
    constants.select[i] = int32_t(v.desc.swizzle[i]);  // kR..kA 0-3, kZero 4, kOne 5
  }
  for (uint32_t level = 0; level < levels; level++) {
    const Rect area{0, 0, std::max(to.desc.width >> level, 1u), std::max(to.desc.height >> level, 1u)};
    for (uint32_t layer = 0; layer < layers; layer++) {
      ID3D11RenderTargetView* target = v.copy_targets[size_t(level) * layers + layer].Get();
      if (!target) {
        continue;
      }
      constants.level = int32_t(level);
      // The source's layer: the copy holds only the view's layers.
      constants.layer = int32_t(v.base_layer + layer);
      counts_.swizzle_pixels += uint64_t(area.width) * area.height;
      BeginOwnPass(target, area, swizzle_, &constants);
      ID3D11ShaderResourceView* view = from.srv_array.Get();
      context_->PSSetShaderResources(0, 1, &view);
      context_->Draw(3, 0);
      EndOwnPass();
    }
  }
  v.copied = from.generation;
  counts_.swizzle_refreshes++;
}

// The backend's own passes: a full-screen triangle into one target, the
// renderer's state put back after.
void Backend::BeginOwnPass(ID3D11RenderTargetView* target, const Rect& area, OwnPass& pass,
                           const void* constants) {
  ID3D11ShaderResourceView* none[3] = {};
  context_->PSSetShaderResources(0, 3, none);
  context_->OMSetRenderTargets(1, &target, nullptr);
  // The target's image is unbound wherever it was a texture, and the pass
  // sets the pixel stage's first views and samplers itself: none of the
  // stages' views known, nor those samplers.
  stage_view_counts_[1] = std::max<uint32_t>(stage_view_counts_[1], 3);
  ForgetViews();
  std::fill(bound_.samplers[1], bound_.samplers[1] + 3, Stale<ID3D11SamplerState>());
  const D3D11_VIEWPORT viewport{float(area.x), float(area.y), float(area.width),
                                float(area.height), 0.0f, 1.0f};
  const D3D11_RECT scissor{area.x, area.y, LONG(area.x + int32_t(area.width)),
                           LONG(area.y + int32_t(area.height))};
  context_->RSSetViewports(1, &viewport);
  context_->RSSetScissorRects(1, &scissor);
  context_->RSSetState(own_rasterizer_.Get());
  context_->OMSetBlendState(no_blend_.Get(), nullptr, 0xFFFFFFFF);
  context_->OMSetDepthStencilState(no_depth_.Get(), 0);
  context_->IASetInputLayout(nullptr);
  context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  context_->VSSetShader(fullscreen_vertex_.Get(), nullptr, 0);
  context_->PSSetShader(pass.pixel.Get(), nullptr, 0);
  bound_.raster = own_rasterizer_.Get();
  bound_.blend = no_blend_.Get();
  std::fill(std::begin(bound_.blend_factor), std::end(bound_.blend_factor), 1.0f);  // null's
  bound_.depth = no_depth_.Get();
  bound_.layout = nullptr;
  bound_.topology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
  bound_.vertex_shader = fullscreen_vertex_.Get();
  bound_.pixel_shader = pass.pixel.Get();
  UpdateVertexInfo(0, 0);  // resolve_vert reads the base vertex
  SetVertexInfo();
  if (pass.constants) {
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(context_->Map(pass.constants.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
      std::memcpy(mapped.pData, constants, pass.constants_size);
      context_->Unmap(pass.constants.Get(), 0);
    }
    ID3D11Buffer* buffer = pass.constants.Get();
    context_->PSSetConstantBuffers(0, 1, &buffer);
    bound_.constants[1][0] = buffer;
    bound_.first[1][0] = bound_.number[1][0] = UINT(-1);  // the whole buffer's
  }
}

void Backend::EndOwnPass() {
  ID3D11ShaderResourceView* none[3] = {};
  context_->PSSetShaderResources(0, 3, none);
  context_->OMSetRenderTargets(0, nullptr, nullptr);
  // The renderer's state again: its targets, viewport and scissor, and what
  // the next draw sets (pipeline, constants, textures).
  if (in_pass_) {
    ApplyTargets();
  }
  context_->RSSetViewports(1, &viewport_);
  context_->RSSetScissorRects(1, &scissor_);
  // (FlushDraw sets again what differs from the pass's.)
  pipeline_dirty_ = raster_dirty_ = blend_dirty_ = true;
  ApplyStageResources(false);  // its views stale since BeginOwnPass: all set
  if (pixel_constants_[0]) {  // the pass's block 0 replaced the draw's
    SetBlocks(1, pixel_constants_, constant_offsets_ ? pixel_first_ : nullptr, pixel_number_);
  }
}

// The renderer's own passes.

bool Backend::DrawResolve(const ResolveDraw& draw) {
  call_times::Scope call_time(call_times::kOwnDraws);
  ImageObject& source = Object(draw.source);
  ImageObject& dest = Object(draw.dest);
  if (!source.srv_2d || !dest.rtv) {
    return false;
  }
  const bool multisample = source.desc.samples > 1;
  const struct {
    int32_t offset[2];
    int32_t samples;
    float scale;
    int32_t swap_red_blue;
    int32_t clamp_unit;
  } constants{{draw.offset[0], draw.offset[1]}, draw.samples, draw.scale,
              draw.swap_red_blue ? 1 : 0, draw.clamp_unit ? 1 : 0};
  OwnPass* pass = multisample ? &resolve_ms_ : &resolve_;
  if (!pass->pixel) {  // no multisampled resolve at feature level 10_0
    return false;
  }
  BeginOwnPass(dest.rtv.Get(), draw.area, *pass, &constants);
  ID3D11ShaderResourceView* view = source.srv_2d.Get();
  ID3D11SamplerState* sampler = point_sampler_.Get();
  context_->PSSetShaderResources(0, 1, &view);
  context_->PSSetSamplers(0, 1, &sampler);
  context_->Draw(3, 0);
  EndOwnPass();
  Written(dest);
  return true;
}

bool Backend::DrawMovie(Image* const planes[3], Image* target_image, const Rect& area) {
  call_times::Scope call_time(call_times::kOwnDraws);
  ImageObject& target = Object(target_image);
  if (!target.rtv) {
    return false;
  }
  const float constants[4] = {float(area.x), float(area.y), float(area.width),
                              float(area.height)};
  BeginOwnPass(target.rtv.Get(), area, movie_, constants);
  ID3D11ShaderResourceView* views[3];
  ID3D11SamplerState* samplers[3];
  for (int i = 0; i < 3; i++) {
    views[i] = Object(planes[i]).srv_2d.Get();
    samplers[i] = linear_sampler_.Get();
  }
  context_->PSSetShaderResources(0, 3, views);
  context_->PSSetSamplers(0, 3, samplers);
  context_->Draw(3, 0);
  EndOwnPass();
  Written(target);
  return true;
}

bool Backend::ApplyGamma(Image* image, Extent2D size, const uint16_t table[256]) {
  call_times::Scope call_time(call_times::kOwnDraws);
  // Below 11_0 (no compute shaders) the pass is skipped: CreateImage said so
  // once, and the shown image has no storage view.
  if (!HasCompute()) {
    return true;
  }
  ImageObject& o = Object(image);
  if (gamma_failed_ || !o.uav) {
    return false;
  }
  if (!gamma_) {
    gamma_failed_ = true;  // until made
    D3D11_FEATURE_DATA_FORMAT_SUPPORT2 support{DXGI_FORMAT_R16G16B16A16_FLOAT, 0};
    if (FAILED(device_->CheckFeatureSupport(D3D11_FEATURE_FORMAT_SUPPORT2, &support,
                                            sizeof(support))) ||
        !(support.OutFormatSupport2 & D3D11_FORMAT_SUPPORT2_UAV_TYPED_LOAD)) {
      ITC_LOG_ERROR("D3D11: --xbox_gamma needs typed UAV loads of RGBA16F, which this GPU lacks");
      return false;
    }
    std::vector<uint8_t> code = Compile(k_hlsl_gamma_comp, "cs_5_0", {});
    if (code.empty() ||
        FAILED(device_->CreateComputeShader(code.data(), code.size(), nullptr, &gamma_))) {
      return false;
    }
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = 256 * 4;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
    if (FAILED(device_->CreateBuffer(&desc, nullptr, &gamma_table_))) {
      return false;
    }
    D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = DXGI_FORMAT_R32_TYPELESS;
    srv.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX;
    srv.BufferEx = {0, 256, D3D11_BUFFEREX_SRV_FLAG_RAW};
    if (FAILED(device_->CreateShaderResourceView(gamma_table_.Get(), &srv, &gamma_table_view_))) {
      return false;
    }
    desc = {};
    desc.ByteWidth = 16;
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(device_->CreateBuffer(&desc, nullptr, &gamma_constants_))) {
      return false;
    }
    gamma_failed_ = false;
  }
  if (!gamma_uploaded_) {  // the table, once
    uint32_t entries[256];
    std::copy(table, table + 256, entries);
    context_->UpdateSubresource(gamma_table_.Get(), 0, nullptr, entries, 0, 0);
    gamma_uploaded_ = true;
  }
  D3D11_MAPPED_SUBRESOURCE mapped{};
  if (SUCCEEDED(context_->Map(gamma_constants_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
    const int32_t extent[4] = {int32_t(size.width), int32_t(size.height), 0, 0};
    std::memcpy(mapped.pData, extent, sizeof(extent));
    context_->Unmap(gamma_constants_.Get(), 0);
  }
  ID3D11UnorderedAccessView* uav = o.uav.Get();
  ID3D11ShaderResourceView* views[2] = {nullptr, gamma_table_view_.Get()};
  ID3D11Buffer* constants = gamma_constants_.Get();
  context_->CSSetShader(gamma_.Get(), nullptr, 0);
  context_->CSSetUnorderedAccessViews(0, 1, &uav, nullptr);
  ForgetViews();  // the image unbound wherever it was a texture
  context_->CSSetShaderResources(0, 2, views);
  context_->CSSetConstantBuffers(0, 1, &constants);
  context_->Dispatch((size.width + 7) / 8, (size.height + 7) / 8, 1);
  ID3D11UnorderedAccessView* no_uav = nullptr;
  ID3D11ShaderResourceView* no_views[2] = {};
  context_->CSSetUnorderedAccessViews(0, 1, &no_uav, nullptr);
  context_->CSSetShaderResources(0, 2, no_views);
  Written(o);
  return true;
}

// The draw ID pass: the draw's vertex side with id.frag.
Pipeline* Backend::GetIdPipeline(const PipelineDesc& desc) {
  call_times::Scope call_time(call_times::kGetPipeline);
  PipelineDesc key = desc;
  key.pixel = nullptr;
  key.blend_enable = key.src_color = key.dst_color = key.color_op = 0;
  key.src_alpha = key.dst_alpha = key.alpha_op = key.write_mask = 0;
  key.color_format = key.samples = 0;
  key.depth = 1;
  auto [it, added] = id_pipelines_.try_emplace(key);
  if (!added) {
    return it->second ? reinterpret_cast<Pipeline*>(it->second.get()) : nullptr;
  }
  PipelineDesc build = key;
  build.write_mask = 0xF;
  build.color_format = uint32_t(Format::kR32Uint);
  build.samples = 1;
  Pipeline* base = GetPipeline(build);  // its vertex input and states
  if (!base) {
    return nullptr;
  }
  auto object = std::make_unique<PipelineObject>(Object(base));
  object->id_pixel = id_pixel_;
  const std::string layout = std::format("id t{}s{}", object->vertex->textures,
                                         object->vertex->samplers);
  auto& interned = resource_layouts_[layout];
  if (!interned) {
    interned.reset(new char);
  }
  object->resource_layout = interned.get();
  it->second = std::move(object);
  return reinterpret_cast<Pipeline*>(it->second.get());
}

void Backend::SetDrawId(uint32_t id) {
  D3D11_MAPPED_SUBRESOURCE mapped{};
  if (SUCCEEDED(context_->Map(id_constants_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
    const uint32_t values[4] = {id, 0, 0, 0};
    std::memcpy(mapped.pData, values, sizeof(values));
    context_->Unmap(id_constants_.Get(), 0);
  }
  ID3D11Buffer* buffer = id_constants_.Get();
  if (bound_.constants[1][0] != buffer) {  // (a bound buffer's new bytes need no binding)
    context_->PSSetConstantBuffers(0, 1, &buffer);
    bound_.constants[1][0] = buffer;
    bound_.first[1][0] = bound_.number[1][0] = UINT(-1);  // the whole buffer's
  }
}

}  // namespace gpu::d3d11
