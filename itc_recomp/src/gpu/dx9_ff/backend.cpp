// The Direct3D 9 backend (backend.h; docs/d3d9-backend.md).

#include "gpu/dx9_ff/backend.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <format>
#include <fstream>
#include <thread>

#include <d3dcompiler.h>
#include <intrin.h>

#include "base/flags.h"
#include "base/hash.h"
#include "base/log.h"
#include "debug/slow_frames.h"
#include "native/d3d9_shaders/sm3_blit_frag.h"
#include "native/d3d9_shaders/sm3_bytecode.h"
#include "native/d3d9_shaders/sm3_gamma_frag.h"
#include "native/d3d9_shaders/sm3_id_frag.h"
#include "native/d3d9_shaders/sm3_movie_frag.h"
#include "native/d3d9_shaders/sm3_resolve_frag.h"
#include "native/d3d9_shaders/sm3_resolve_vert.h"
#include "native/d3d9_shaders/sm3_swizzle_frag.h"
#include "native/frame_costs.h"

// Test aids for the device reset (docs/d3d9-backend.md, "Device lost and
// reset"): the window can't be resized or the device lost by hand in a test.
ITC_FLAG_INT32(d3d9_test_reset_every_s, 0, "ITC",
               "On D3D9, release everything in the default pool and Reset the device every "
               "this many seconds, as after a lost device (a debugging aid; 0 off)");
ITC_FLAG_INT32(d3d9_test_resize_every_s, 0, "ITC",
               "On D3D9, every this many seconds, reset the back buffer to 960x540 and back to "
               "the window's size, as a window resize does (a debugging aid; 0 off)");

ITC_FLAG_BOOL(d3d9_share_textures, true, "ITC",
              "On D3D9, textures with the same contents (known with --asset_cache) are one D3D9 "
              "texture");
ITC_FLAG_INT32(d3d9_unused_textures_mb, 96, "ITC",
               "On D3D9, how much of the shared textures nothing uses now is kept, in MB");
ITC_FLAG_BOOL(d3d9_share_meshes, true, "ITC",
              "On D3D9, car meshes with the same contents (known with --asset_cache) share their "
              "buffers");
ITC_FLAG_INT32(d3d9_unused_meshes_mb, 32, "ITC",
               "On D3D9, how much of the shared meshes nothing uses now is kept, in MB");

namespace gpu::dx9_ff {

namespace {

constexpr D3DFORMAT kIntz = D3DFORMAT(MAKEFOURCC('I', 'N', 'T', 'Z'));
constexpr D3DFORMAT kNullTarget = D3DFORMAT(MAKEFOURCC('N', 'U', 'L', 'L'));
// Indices fed to the billboards (vs_3_0 has no vertex id): 0 to this - 1.
constexpr uint32_t kCornerIndices = 64;

bool IsDepth(Format format) {
  return format == Format::kD32Float || format == Format::kD32FloatS8Uint;
}
bool IsCompressed(Format format) {
  return format == Format::kBC1 || format == Format::kBC2 || format == Format::kBC3 ||
         format == Format::kBC5;
}
bool IsInteger(Format format) {
  return format == Format::kR32Uint || format == Format::kR32G32Uint ||
         format == Format::kR32G32B32Uint || format == Format::kR32G32B32A32Uint;
}
// Components a format's views give (as the D3D11 backend counts them).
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

// Bytes a texel (a 4x4 block for the compressed formats) in the renderer's
// layout.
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

// A D3D9 format's bytes a texel (a block for DXT); 0 for formats not kept
// in memory of ours.
uint32_t D3dTexelBytes(D3DFORMAT format) {
  switch (format) {
    case D3DFMT_L8: return 1;
    case D3DFMT_L16: case D3DFMT_R16F: return 2;
    case D3DFMT_A8R8G8B8: case D3DFMT_X8R8G8B8: case D3DFMT_A2B10G10R10: case D3DFMT_G16R16:
    case D3DFMT_G16R16F: case D3DFMT_R32F: return 4;
    case D3DFMT_A16B16G16R16: case D3DFMT_A16B16G16R16F: case D3DFMT_G32R32F:
    case D3DFMT_DXT1: return 8;
    case D3DFMT_A32B32G32R32F: case D3DFMT_DXT3: case D3DFMT_DXT5: return 16;
    default: return 0;
  }
}
bool IsDxt(D3DFORMAT format) {
  return format == D3DFMT_DXT1 || format == D3DFMT_DXT3 || format == D3DFMT_DXT5;
}

// A row's and a layer's bytes in an upload (in 4x4 blocks for compressed).
void Pitches(Format format, uint32_t row_texels, uint32_t rows, uint32_t& row_pitch,
             uint32_t& layer_pitch) {
  if (IsCompressed(format)) {
    row_pitch = (row_texels + 3) / 4 * TexelBytes(format);
    layer_pitch = (rows + 3) / 4 * row_pitch;
  } else {
    row_pitch = row_texels * TexelBytes(format);
    layer_pitch = rows * row_pitch;
  }
}

// BC blocks decoded (as the D3D11 backend's): a block's 16 texels as RGBA8.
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

// Rows of blocks into BGRA8 texels (D3D9's A8R8G8B8), `width` x `height`;
// BC5's two channels as red and green (blue 0, alpha 1).
void DecodeBlocksToBgra(Format format, const uint8_t* in, uint32_t row_pitch, uint32_t width,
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
          texels[t][2] = 0;
          texels[t][3] = 255;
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
      for (uint32_t t = 0; t < 16; t++) {
        const uint32_t x = bx * 4 + t % 4, y = by * 4 + t / 4;
        if (x < width && y < height) {
          uint8_t* o = out + size_t(y) * out_pitch + size_t(x) * 4;
          o[0] = texels[t][2];
          o[1] = texels[t][1];
          o[2] = texels[t][0];
          o[3] = texels[t][3];
        }
      }
    }
  }
}

// Where a frame of `source`'s shape goes in `target`: as large as fits,
// centered.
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

D3DBLEND Blend(BlendFactor factor, bool alpha) {
  using F = BlendFactor;
  switch (factor) {
    case F::kZero: return D3DBLEND_ZERO;
    case F::kOne: return D3DBLEND_ONE;
    case F::kSrcColor: return alpha ? D3DBLEND_SRCALPHA : D3DBLEND_SRCCOLOR;
    case F::kOneMinusSrcColor: return alpha ? D3DBLEND_INVSRCALPHA : D3DBLEND_INVSRCCOLOR;
    case F::kSrcAlpha: return D3DBLEND_SRCALPHA;
    case F::kOneMinusSrcAlpha: return D3DBLEND_INVSRCALPHA;
    case F::kDstColor: return alpha ? D3DBLEND_DESTALPHA : D3DBLEND_DESTCOLOR;
    case F::kOneMinusDstColor: return alpha ? D3DBLEND_INVDESTALPHA : D3DBLEND_INVDESTCOLOR;
    case F::kDstAlpha: return D3DBLEND_DESTALPHA;
    case F::kOneMinusDstAlpha: return D3DBLEND_INVDESTALPHA;
    // One factor for all four, as D3D11's (the constant's alpha for color is
    // given by setting the factor's color to its alpha).
    case F::kConstantColor: case F::kConstantAlpha: return D3DBLEND_BLENDFACTOR;
    case F::kOneMinusConstantColor: case F::kOneMinusConstantAlpha: return D3DBLEND_INVBLENDFACTOR;
    case F::kSrcAlphaSaturate: return D3DBLEND_SRCALPHASAT;
  }
  return D3DBLEND_ONE;
}

D3DBLENDOP BlendOperation(BlendOp op) {
  switch (op) {
    case BlendOp::kAdd: return D3DBLENDOP_ADD;
    case BlendOp::kSubtract: return D3DBLENDOP_SUBTRACT;
    case BlendOp::kReverseSubtract: return D3DBLENDOP_REVSUBTRACT;
    case BlendOp::kMin: return D3DBLENDOP_MIN;
    case BlendOp::kMax: return D3DBLENDOP_MAX;
  }
  return D3DBLENDOP_ADD;
}

DWORD Address(AddressMode mode) {
  switch (mode) {
    case AddressMode::kRepeat: return D3DTADDRESS_WRAP;
    case AddressMode::kMirroredRepeat: return D3DTADDRESS_MIRROR;
    case AddressMode::kClampToEdge: return D3DTADDRESS_CLAMP;
    case AddressMode::kClampToBorder: return D3DTADDRESS_BORDER;
    case AddressMode::kMirrorClampToEdge: return D3DTADDRESS_MIRRORONCE;
  }
  return D3DTADDRESS_WRAP;
}

DWORD FloatBits(float value) { return std::bit_cast<DWORD>(value); }

// A D3DCOLOR of four floats (clamped).
D3DCOLOR ToColor(const float v[4]) {
  auto c = [](float f) { return DWORD(std::lround(std::clamp(f, 0.0f, 1.0f) * 255.0f)); };
  return D3DCOLOR_ARGB(c(v[3]), c(v[0]), c(v[1]), c(v[2]));
}

// The draw constants' vertex attribute formats, as D3D9's declaration types
// (no integer types: a uint is read as UBYTE4, its low byte; uint words
// holding float bits as floats).
bool DeclType(Format format, BYTE& type) {
  switch (format) {
    case Format::kR32Float: type = D3DDECLTYPE_FLOAT1; return true;
    case Format::kR32G32Float: case Format::kR32G32Uint: type = D3DDECLTYPE_FLOAT2; return true;
    case Format::kR32G32B32Uint: type = D3DDECLTYPE_FLOAT3; return true;
    case Format::kR32G32B32A32Float: case Format::kR32G32B32A32Uint:
      type = D3DDECLTYPE_FLOAT4;
      return true;
    case Format::kR8G8B8A8Unorm: type = D3DDECLTYPE_UBYTE4N; return true;
    case Format::kR16G16Float: type = D3DDECLTYPE_FLOAT16_2; return true;
    case Format::kR16G16B16A16Float: type = D3DDECLTYPE_FLOAT16_4; return true;
    case Format::kR16G16Unorm: type = D3DDECLTYPE_USHORT2N; return true;
    case Format::kR16G16B16A16Unorm: type = D3DDECLTYPE_USHORT4N; return true;
    case Format::kR32Uint: type = D3DDECLTYPE_UBYTE4; return true;
    default: return false;
  }
}

// A shader constant array's block, by its name in the SM3 HLSL (SPIRV-Cross's
// "_<n>_" prefix left off): docs/d3d9-shaders.md's layouts. -1: none known.
int BlockOfName(std::string_view name) {
  static const std::pair<const char*, int> kNames[] = {
      {"pass_slots", 0},          {"pass_block_slots", 0}, {"scene_pass", 0},
      {"car_scene", 0},           {"screen_slots", 0},     {"frame_offset", 0},
      {"car_object", 1},          {"object_slots", 1},     {"billboard_slots", 1},
      {"slots", 1},               {"lights_block_slots", 2}, {"light_slots", 2},
      {"scene_lights", 2},        {"velocity_slots", 2},   {"texture_scales", 2},
      {"material_block_slots", 3}, {"material_slots", 3},  {"scene_material", 3},
      {"car_material", 3},        {"material_color", 3},
  };
  for (const auto& [n, block] : kNames) {
    if (name == n) {
      return block;
    }
  }
  return -1;
}

// Shader model 3 bytecode: a version token, then instructions; comments
// (0xFFFE, their length in tokens above it) can come before them, one of them
// the constant table (CTAB), which names the registers the shader reads.
template <typename Visit>  // visit(opcode, its tokens, their count)
void ForEachInstruction(const std::vector<uint8_t>& code, const Visit& visit) {
  const size_t count = code.size() / 4;
  auto token = [&](size_t i) {
    uint32_t v;
    std::memcpy(&v, code.data() + 4 * i, 4);
    return v;
  };
  for (size_t at = 1; at < count;) {
    const uint32_t t = token(at), opcode = t & 0xFFFF;
    if (opcode == 0xFFFF) {
      return;  // the end
    }
    const size_t length = opcode == 0xFFFE ? (t >> 16) & 0x7FFF : (t >> 24) & 0xF;
    if (at + 1 + length > count) {
      return;
    }
    visit(opcode, code.data() + 4 * (at + 1), length);
    at += 1 + length;
  }
}

struct ShaderConstant {
  std::string_view name;  // in the code
  int32_t base;           // its first c register
  uint32_t count;
};
std::vector<ShaderConstant> ConstantsOf(const std::vector<uint8_t>& code) {
  std::vector<ShaderConstant> out;
  ForEachInstruction(code, [&](uint32_t opcode, const uint8_t* tokens, size_t length) {
    if (opcode != 0xFFFE || length < 8 || std::memcmp(tokens, "CTAB", 4) != 0) {
      return;
    }
    // D3DXSHADER_CONSTANTTABLE, then a D3DXSHADER_CONSTANTINFO each; offsets
    // from the table's start.
    const uint8_t* table = tokens + 4;
    const size_t bytes = 4 * (length - 1);
    auto u32 = [&](size_t at) {
      uint32_t v;
      std::memcpy(&v, table + at, 4);
      return v;
    };
    const uint32_t constants = u32(12), infos = u32(16);
    for (uint32_t i = 0; i < constants && infos + 20 * (size_t(i) + 1) <= bytes; i++) {
      const size_t info = infos + 20 * size_t(i);
      const uint32_t name = u32(info), registers = u32(info + 4);
      if ((registers & 0xFFFF) != 2 || name >= bytes) {
        continue;  // not float registers (D3DXRS_FLOAT4)
      }
      const char* text = reinterpret_cast<const char*>(table) + name;
      out.push_back({std::string_view(text, strnlen(text, bytes - name)),
                     int32_t(registers >> 16), u32(info + 8) & 0xFFFF});
    }
  });
  return out;
}

// The TEXCOORD<n> inputs a vertex shader declares (dcl_texcoord<n> v<i>).
std::vector<uint32_t> TexcoordInputs(const std::vector<uint8_t>& code) {
  std::vector<uint32_t> out;
  ForEachInstruction(code, [&](uint32_t opcode, const uint8_t* tokens, size_t length) {
    if (opcode != 31 || length != 2) {
      return;
    }
    uint32_t declared, reg;
    std::memcpy(&declared, tokens, 4);
    std::memcpy(&reg, tokens + 4, 4);
    const uint32_t file = ((reg >> 28) & 7) | ((reg >> 8) & 0x18);
    if (file == 1 && (declared & 0x1F) == 5) {  // an input, D3DDECLUSAGE_TEXCOORD
      out.push_back((declared >> 16) & 0xF);
    }
  });
  return out;
}

// The SM3 HLSL's first line, for logs.
std::string FirstLine(const char* hlsl) {
  const char* end = std::strchr(hlsl, '\n');
  std::string line(hlsl, end ? size_t(end - hlsl) : std::strlen(hlsl));
  return line.size() > 80 ? line.substr(0, 80) : line;
}

}  // namespace

size_t Backend::DescHash::operator()(const PipelineDesc& desc) const {
  return size_t(base::Hash64(&desc, sizeof(desc)));
}

Backend::Backend(const Options& options) : options_(options) {
  frames_ = std::vector<Frame>(std::max<uint32_t>(options.frames_in_flight, 1));
  ForgetState();
}

Backend::~Backend() = default;

void Backend::WarnOnce(const std::string& message) {
  if (warned_.insert(message).second) {
    ITC_LOG_WARN("D3D9: {}", message);
  }
}

// The device is made here, on the window's thread, then used on the render
// thread, but for Reset and TestCooperativeLevel (OnWindowThread).
std::string Backend::AttachWindow(SDL_Window* window) {
  window_ = window;
  hwnd_ = static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                                   SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
  if (!hwnd_) {
    return "D3D9: the window has no HWND";
  }
  window_thread_ = GetCurrentThreadId();
  if (!CreateDevice(hwnd_)) {
    return init_error_.empty() ? "D3D9: couldn't create the device" : init_error_;
  }
  return {};
}

// The HLSL compiler, loaded only for a shader the embedded set
// (sm3_bytecode.h) lacks: one edited since tools/d3d9_bytecode.py last ran.
bool Backend::LoadCompiler() {
  if (compile_) {
    return true;
  }
  if (compiler_missing_) {
    return false;
  }
#if defined(ITC_WIN_X86)
  // Windows XP: d3dcompiler_47 doesn't run there; the DirectX End-User
  // Runtime's (June 2010) d3dcompiler_43 compiles shader model 3 the same.
  const char* name = "d3dcompiler_43.dll";
#else
  const char* name = "d3dcompiler_47.dll";
#endif
  HMODULE compiler = LoadLibraryA(name);
  compile_ = compiler ? reinterpret_cast<void*>(GetProcAddress(compiler, "D3DCompile")) : nullptr;
  if (!compile_) {
    compiler_missing_ = true;
    ITC_LOG_ERROR("D3D9: {} (D3DCompile) not found, for a shader not in the embedded set", name);
    return false;
  }
  return true;
}

bool Backend::TakeDisplayMode(uint32_t width, uint32_t height, uint32_t refresh_numerator,
                              uint32_t refresh_denominator) {
  exclusive_mode_.Width = width;
  exclusive_mode_.Height = height;
  exclusive_mode_.RefreshRate =
      refresh_denominator ? (refresh_numerator + refresh_denominator / 2) / refresh_denominator
                          : 0;
  exclusive_mode_.Format = D3DFMT_X8R8G8B8;
  return true;
}

// present_ set for exclusive fullscreen in TakeDisplayMode's mode. False if
// D3D9 can't take it: the window stays borderless.
bool Backend::PresentExclusive(HWND hwnd) {
  if (!exclusive_mode_.Width || !exclusive_mode_.Height) {
    return false;
  }
  if (MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST) !=
      d3d_->GetAdapterMonitor(D3DADAPTER_DEFAULT)) {
    ITC_LOG_WARN("D3D9: the window isn't on the primary screen: borderless, not exclusive");
    return false;
  }
  // D3D9 takes only the modes it lists, their rates whole (59.94 Hz may be
  // 59 or 60): the nearest.
  UINT rate = 0;
  bool found = false;
  const UINT count = d3d_->GetAdapterModeCount(D3DADAPTER_DEFAULT, exclusive_mode_.Format);
  const auto away = [this](UINT hz) {
    return std::abs(int(hz) - int(exclusive_mode_.RefreshRate));
  };
  for (UINT i = 0; i < count; i++) {
    D3DDISPLAYMODE mode{};
    if (SUCCEEDED(d3d_->EnumAdapterModes(D3DADAPTER_DEFAULT, exclusive_mode_.Format, i, &mode)) &&
        mode.Width == exclusive_mode_.Width && mode.Height == exclusive_mode_.Height &&
        (!found || away(mode.RefreshRate) < away(rate))) {
      rate = mode.RefreshRate;
      found = true;
    }
  }
  if (!found) {
    ITC_LOG_WARN("D3D9: no display mode {}x{}: borderless, not exclusive", exclusive_mode_.Width,
                 exclusive_mode_.Height);
    return false;
  }
  present_.Windowed = FALSE;
  present_.BackBufferWidth = exclusive_mode_.Width;
  present_.BackBufferHeight = exclusive_mode_.Height;
  present_.BackBufferFormat = exclusive_mode_.Format;
  present_.FullScreen_RefreshRateInHz = rate;
  return true;
}

bool Backend::CreateDevice(HWND hwnd) {
  d3d_.Attach(Direct3DCreate9(D3D_SDK_VERSION));
  if (!d3d_) {
    init_error_ = "D3D9: Direct3DCreate9 failed (no Direct3D 9 runtime)";
    return false;
  }
  if (FAILED(d3d_->GetDeviceCaps(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, &caps_))) {
    init_error_ = "D3D9: no hardware device (GetDeviceCaps failed)";
    return false;
  }
  if (caps_.VertexShaderVersion < D3DVS_VERSION(3, 0) ||
      caps_.PixelShaderVersion < D3DPS_VERSION(3, 0)) {
    init_error_ = std::format(
        "D3D9: the GPU has vertex shaders {}.{} and pixel shaders {}.{}; shader model 3.0 is "
        "needed",
        D3DSHADER_VERSION_MAJOR(caps_.VertexShaderVersion),
        D3DSHADER_VERSION_MINOR(caps_.VertexShaderVersion),
        D3DSHADER_VERSION_MAJOR(caps_.PixelShaderVersion),
        D3DSHADER_VERSION_MINOR(caps_.PixelShaderVersion));
    return false;
  }
  D3DDISPLAYMODE mode{};
  if (SUCCEEDED(d3d_->GetAdapterDisplayMode(D3DADAPTER_DEFAULT, &mode))) {
    adapter_format_ = mode.Format;
  }
  int width = 0, height = 0;
  SDL_GetWindowSizeInPixels(window_, &width, &height);
  present_ = {};
  present_.BackBufferWidth = UINT(std::max(width, 1));
  present_.BackBufferHeight = UINT(std::max(height, 1));
  present_.BackBufferFormat = D3DFMT_X8R8G8B8;
  present_.BackBufferCount = 1;
  present_.SwapEffect = D3DSWAPEFFECT_DISCARD;
  present_.hDeviceWindow = hwnd;
  present_.Windowed = TRUE;
  present_.PresentationInterval =
      options_.vsync ? D3DPRESENT_INTERVAL_ONE : D3DPRESENT_INTERVAL_IMMEDIATE;
  const D3DPRESENT_PARAMETERS windowed = present_;
  // FPU_PRESERVE: D3D9 would otherwise set the x87 unit to single precision.
  const auto create = [&] {
    return d3d_->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, hwnd,
                              D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_FPU_PRESERVE,
                              &present_, &device_);
  };
  HRESULT hr = E_FAIL;
  if (PresentExclusive(hwnd)) {
    hr = create();
    if (SUCCEEDED(hr)) {
      adapter_format_ = exclusive_mode_.Format;
      ITC_LOG_INFO("D3D9: exclusive fullscreen: {}x{} at {} Hz{}", present_.BackBufferWidth,
                   present_.BackBufferHeight, present_.FullScreen_RefreshRateInHz,
                   options_.vsync ? ", vsync" : "");
    } else {
      ITC_LOG_WARN("D3D9: exclusive fullscreen refused: {:08X}; borderless instead",
                   uint32_t(hr));
      device_.Reset();
    }
  }
  if (FAILED(hr)) {
    present_ = windowed;
    hr = create();
  }
  if (FAILED(hr)) {
    init_error_ = std::format("D3D9: CreateDevice: {:08X}", uint32_t(hr));
    return false;
  }
  output_size_ = {present_.BackBufferWidth, present_.BackBufferHeight};
  shared_output_size_ = output_size_;
  if (FAILED(device_->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back_buffer_))) {
    init_error_ = "D3D9: no back buffer";
    return false;
  }
  LogCaps();
  return true;
}

Backend::FormatSupport Backend::Support(D3DFORMAT format) const {
  auto [it, added] = format_support_.try_emplace(uint32_t(format));
  if (added) {
    FormatSupport& s = it->second;
    s.texture = SUCCEEDED(d3d_->CheckDeviceFormat(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL,
                                                  adapter_format_, 0, D3DRTYPE_TEXTURE, format));
    s.target = SUCCEEDED(d3d_->CheckDeviceFormat(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL,
                                                 adapter_format_, D3DUSAGE_RENDERTARGET,
                                                 D3DRTYPE_TEXTURE, format));
    s.filter = SUCCEEDED(d3d_->CheckDeviceFormat(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL,
                                                 adapter_format_, D3DUSAGE_QUERY_FILTER,
                                                 D3DRTYPE_TEXTURE, format));
  }
  return it->second;
}

// What the GPU has of what the renderer uses, once at start: what's missing
// is named (and what's done without it), never dropped silently.
void Backend::LogCaps() {
  D3DADAPTER_IDENTIFIER9 id{};
  d3d_->GetAdapterIdentifier(D3DADAPTER_DEFAULT, 0, &id);
  intz_ = SUCCEEDED(d3d_->CheckDeviceFormat(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, adapter_format_,
                                            D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_TEXTURE, kIntz));
  if (SUCCEEDED(d3d_->CheckDeviceFormat(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, adapter_format_,
                                        D3DUSAGE_RENDERTARGET, D3DRTYPE_SURFACE, kNullTarget))) {
    null_format_ = kNullTarget;
  }
  ubyte4_ = caps_.DeclTypes & D3DDTCAPS_UBYTE4;
  ubyte4n_ = caps_.DeclTypes & D3DDTCAPS_UBYTE4N;
  float16_ = (caps_.DeclTypes & D3DDTCAPS_FLOAT16_2) && (caps_.DeclTypes & D3DDTCAPS_FLOAT16_4);
  std::string missing;
  auto lack = [&](bool has, const char* what) {
    if (!has) {
      missing += missing.empty() ? "" : "; ";
      missing += what;
    }
  };
  lack(intz_, "INTZ depth textures (shadows and depth resolves read nothing)");
  lack(ubyte4_, "UBYTE4 attributes (the cars' part index)");
  lack(ubyte4n_, "UBYTE4N attributes (vertex colors)");
  lack(float16_, "half-float attributes");
  lack(caps_.DevCaps2 & D3DDEVCAPS2_STREAMOFFSET, "stream offsets");
  lack(caps_.MaxVertexIndex > 0xFFFF, "32-bit indices");
  lack(caps_.PrimitiveMiscCaps & D3DPMISCCAPS_SEPARATEALPHABLEND,
       "separate alpha blending (alpha blended as color)");
  lack(caps_.SrcBlendCaps & D3DPBLENDCAPS_BLENDFACTOR, "a blend factor");
  lack(caps_.PrimitiveMiscCaps & D3DPMISCCAPS_BLENDOP, "blend operations");
  lack(caps_.TextureAddressCaps & D3DPTADDRESSCAPS_MIRRORONCE, "mirror-once addressing");
  lack(caps_.TextureAddressCaps & D3DPTADDRESSCAPS_BORDER, "border addressing");
  lack(caps_.RasterCaps & D3DPRASTERCAPS_SCISSORTEST, "scissor tests");
  lack(caps_.RasterCaps & D3DPRASTERCAPS_DEPTHBIAS, "depth bias");
  lack(Support(D3DFMT_A16B16G16R16F).target, "RGBA16F targets");
  lack(Support(D3DFMT_A16B16G16R16F).filter, "RGBA16F filtering");
  lack(Support(D3DFMT_R32F).target, "R32F targets (the draw id pass)");
  lack(Support(D3DFMT_R32F).texture, "R32F textures (the gamma table)");
  lack(Support(D3DFMT_G16R16F).target, "RG16F targets (kept as RGBA16F)");
  lack(Support(D3DFMT_R16F).target, "R16F targets (kept wider)");
  lack(Support(D3DFMT_A2B10G10R10).target, "A2B10G10R10 targets (kept as RGBA16F)");
  lack(Support(D3DFMT_DXT1).texture && Support(D3DFMT_DXT5).texture, "DXT textures");
  ITC_LOG_INFO("D3D9: {} (vendor {:04X}, device {:04X}, driver {}.{}.{}.{}), vs {}.{} ps {}.{}, "
               "{}x{} textures at most, {} vertex constants, anisotropy {}x, depth targets {}, "
               "depth-only passes target {}",
               id.Description, id.VendorId, id.DeviceId, HIWORD(id.DriverVersion.HighPart),
               LOWORD(id.DriverVersion.HighPart), HIWORD(id.DriverVersion.LowPart),
               LOWORD(id.DriverVersion.LowPart), D3DSHADER_VERSION_MAJOR(caps_.VertexShaderVersion),
               D3DSHADER_VERSION_MINOR(caps_.VertexShaderVersion),
               D3DSHADER_VERSION_MAJOR(caps_.PixelShaderVersion),
               D3DSHADER_VERSION_MINOR(caps_.PixelShaderVersion), caps_.MaxTextureWidth,
               caps_.MaxTextureHeight, caps_.MaxVertexShaderConst, caps_.MaxAnisotropy,
               intz_ ? "INTZ (sampled)" : "D24S8 (not sampled)",
               null_format_ == kNullTarget ? "NULL" : "X8R8G8B8");
  if (!missing.empty()) {
    ITC_LOG_WARN("D3D9: the GPU lacks: {}", missing);
  }
  ITC_LOG_INFO("D3D9: no texture arrays: arrays have one layer, so materials sharing no "
               "texture draw alone; MSAA at most {}x in RGBA8, {}x in RGBA16F (HDR), {}x in "
               "depth",
               SamplesOf(D3DFMT_A8R8G8B8, 8), SamplesOf(D3DFMT_A16B16G16R16F, 8),
               SamplesOf(D3DFMT_D24S8, 8));
}

bool Backend::Init() {
  if (!device_) {
    return false;
  }
  for (Frame& frame : frames_) {
    device_->CreateQuery(D3DQUERYTYPE_EVENT, &frame.done);  // (null if not there)
  }
  return CreateOwnResources();
}

void Backend::OpenDiskCache(const std::filesystem::path& directory) {
  cache_directory_ = directory / "d3d9_shaders";
  std::error_code error;
  std::filesystem::create_directories(cache_directory_, error);
}

constexpr UINT kCompileFlags = D3DCOMPILE_OPTIMIZATION_LEVEL3;

namespace {

// tools/d3d9_bytecode.py's key for a shader's HLSL (FNV-1a, 64 bits).
uint64_t SourceHash(const char* text) {
  uint64_t value = 0xCBF29CE484222325ull;
  for (const char* c = text; *c; ++c) {
    value = (value ^ uint8_t(*c)) * 0x100000001B3ull;
  }
  return value;
}

}  // namespace

// The shaders' bytecode: from the embedded set (sm3_bytecode.h), else
// compiled once and kept in memory and on disk by its hash.
std::vector<uint8_t> Backend::Compile(const char* hlsl, const char* profile, bool* compiled) {
  std::lock_guard lock(compile_mutex_);
  const uint64_t source_hash = SourceHash(hlsl);
  const bool pixel = profile[0] == 'p';
  for (const native::d3d9::Sm3Bytecode& entry : native::d3d9::kSm3Bytecode) {
    if (entry.source_hash == source_hash && entry.pixel == pixel) {
      const uint8_t* bytes = reinterpret_cast<const uint8_t*>(entry.tokens);
      return std::vector<uint8_t>(bytes, bytes + entry.token_count * 4);
    }
  }
  uint64_t key = base::Hash64(hlsl, std::strlen(hlsl));
  key = base::Hash64(profile, std::strlen(profile), key);
  const UINT flags = kCompileFlags;
  key = base::Hash64(&flags, sizeof(flags), key);
  if (auto found = compiled_.find(key); found != compiled_.end()) {
    return found->second;
  }
  ITC_LOG_WARN("D3D9: a {} shader not in the embedded set (sm3_bytecode.h is stale: run "
               "tools/d3d9_bytecode.py), from the disk cache or compiled: {}",
               profile, FirstLine(hlsl));
  std::filesystem::path file;
  if (!cache_directory_.empty()) {
    file = cache_directory_ / std::format("{:016X}.bin", key);
    std::ifstream in(file, std::ios::binary);
    if (in) {
      std::vector<uint8_t> code((std::istreambuf_iterator<char>(in)),
                                std::istreambuf_iterator<char>());
      if (!code.empty()) {
        return compiled_[key] = std::move(code);
      }
    }
  }
  if (compiled) {
    *compiled = true;
  }
  if (!LoadCompiler()) {
    return {};
  }
  using CompileFn = HRESULT(WINAPI*)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*,
                                     ID3DInclude*, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob**,
                                     ID3DBlob**);
  ComPtr<ID3DBlob> code, errors;
  HRESULT hr = reinterpret_cast<CompileFn>(compile_)(hlsl, std::strlen(hlsl), nullptr, nullptr,
                                                     nullptr, "main", profile, kCompileFlags, 0,
                                                     &code, &errors);
  if (FAILED(hr)) {
    ITC_LOG_ERROR("D3D9: a {} shader didn't compile ({}): {}", profile, FirstLine(hlsl),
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

bool Backend::MakePixelShader(const char* hlsl, ComPtr<IDirect3DPixelShader9>& out) {
  std::vector<uint8_t> code = Compile(hlsl, "ps_3_0");
  return !code.empty() &&
         SUCCEEDED(device_->CreatePixelShader(reinterpret_cast<const DWORD*>(code.data()), &out));
}

// A part of a target cleared by a draw (a value D3DCOLOR can't hold).
constexpr char kClearHlsl[] = R"hlsl(float4 color : register(c0);
float4 main() : COLOR0 { return color; }
)hlsl";

bool Backend::CreateOwnResources() {
  std::vector<uint8_t> code = Compile(native::d3d9::k_sm3_resolve_vert, "vs_3_0");
  if (code.empty() || FAILED(device_->CreateVertexShader(
                          reinterpret_cast<const DWORD*>(code.data()), &fullscreen_vertex_))) {
    ITC_LOG_ERROR("D3D9: the full-screen vertex shader couldn't be made");
    return false;
  }
  if (!MakePixelShader(native::d3d9::k_sm3_resolve_frag, resolve_.pixel) ||
      !MakePixelShader(native::d3d9::k_sm3_movie_frag, movie_.pixel) ||
      !MakePixelShader(native::d3d9::k_sm3_blit_frag, blit_.pixel) ||
      !MakePixelShader(native::d3d9::k_sm3_swizzle_frag, swizzle_.pixel) ||
      !MakePixelShader(native::d3d9::k_sm3_gamma_frag, gamma_.pixel) ||
      !MakePixelShader(native::d3d9::k_sm3_id_frag, id_pixel_) ||
      !MakePixelShader(kClearHlsl, clear_.pixel)) {
    ITC_LOG_ERROR("D3D9: the backend's own shaders couldn't be made");
    return false;
  }
  // The full-screen triangle's indices and the billboards' corners: floats
  // 0, 1, 2... (vs_3_0 has no vertex id).
  const D3DVERTEXELEMENT9 elements[] = {
      {0, 0, D3DDECLTYPE_FLOAT1, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0}, D3DDECL_END()};
  if (FAILED(device_->CreateVertexDeclaration(elements, &fullscreen_declaration_))) {
    return false;
  }
  auto make_indices = [&](uint32_t count, ComPtr<IDirect3DVertexBuffer9>& out) {
    if (FAILED(device_->CreateVertexBuffer(count * 4, D3DUSAGE_WRITEONLY, 0, D3DPOOL_MANAGED, &out,
                                           nullptr))) {
      return false;
    }
    float* p = nullptr;
    if (FAILED(out->Lock(0, 0, reinterpret_cast<void**>(&p), 0))) {
      return false;
    }
    for (uint32_t i = 0; i < count; i++) {
      p[i] = float(i);
    }
    out->Unlock();
    return true;
  };
  if (!make_indices(3, fullscreen_indices_) || !make_indices(kCornerIndices, corner_indices_)) {
    return false;
  }
  if (FAILED(device_->CreateIndexBuffer(kCornerIndices * 2, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16,
                                        D3DPOOL_MANAGED, &corner_index_buffer_, nullptr))) {
    return false;
  }
  uint16_t* indices = nullptr;
  if (FAILED(corner_index_buffer_->Lock(0, 0, reinterpret_cast<void**>(&indices), 0))) {
    return false;
  }
  for (uint32_t i = 0; i < kCornerIndices; i++) {
    indices[i] = uint16_t(i);
  }
  corner_index_buffer_->Unlock();
  ForgetState();
  return true;
}

// States: each set only where it differs from what the device holds.

void Backend::ForgetState() {
  std::fill(&render_states_[0], &render_states_[0] + 256, kUnknown);
  std::fill(&sampler_states_[0][0], &sampler_states_[0][0] + 16 * 14, kUnknown);
  std::fill(std::begin(textures_), std::end(textures_),
            reinterpret_cast<IDirect3DBaseTexture9*>(~uintptr_t(0)));
  bound_vertex_shader_ = nullptr;
  bound_pixel_shader_ = nullptr;
  bound_declaration_ = nullptr;
  bound_color_ = bound_depth_ = reinterpret_cast<IDirect3DSurface9*>(~uintptr_t(0));
  for (StreamBinding& b : bound_streams_) {
    b = {reinterpret_cast<IDirect3DVertexBuffer9*>(~uintptr_t(0)), 0, 0};
  }
  bound_indices_ = reinterpret_cast<IDirect3DIndexBuffer9*>(~uintptr_t(0));
  viewport_known_ = scissor_known_ = false;
  pipeline_dirty_ = streams_dirty_ = textures_dirty_ = true;
  if (device_) {
    // What nothing changes: the fixed function's leftovers off.
    SetState(D3DRS_LIGHTING, FALSE);
    SetState(D3DRS_ALPHATESTENABLE, FALSE);
    SetState(D3DRS_FOGENABLE, FALSE);
    SetState(D3DRS_STENCILENABLE, FALSE);
    SetState(D3DRS_SCISSORTESTENABLE, TRUE);
    SetState(D3DRS_FILLMODE, D3DFILL_SOLID);
    SetState(D3DRS_CLIPPING, TRUE);
    SetState(D3DRS_SRGBWRITEENABLE, FALSE);
    SetState(D3DRS_SEPARATEALPHABLENDENABLE,
             (caps_.PrimitiveMiscCaps & D3DPMISCCAPS_SEPARATEALPHABLEND) ? TRUE : FALSE);
    // The constants zeroed, on the device and in the shadows, so uploads
    // can be compared with the shadows (UploadConstants). ps_3_0 has 224.
    std::memset(vertex_constants_, 0, sizeof(vertex_constants_));
    std::memset(pixel_constants_, 0, sizeof(pixel_constants_));
    // The shadow shaders' dx9_shadow_taps (c223): nothing else sets it.
    pixel_constants_[223][0] = options_.eight_shadow_taps ? 0.0f : 1.0f;
    device_->SetVertexShaderConstantF(0, vertex_constants_[0], 256);
    device_->SetPixelShaderConstantF(0, pixel_constants_[0], 224);
  }
}

void Backend::SetState(D3DRENDERSTATETYPE state, DWORD value) {
  if (uint32_t(state) < 256 && render_states_[state] == value) {
    return;
  }
  if (uint32_t(state) < 256) {
    render_states_[state] = value;
  }
  device_->SetRenderState(state, value);
}

void Backend::SetSamplerState(DWORD stage, D3DSAMPLERSTATETYPE state, DWORD value) {
  if (stage < 16 && uint32_t(state) < 14) {
    if (sampler_states_[stage][state] == value) {
      return;
    }
    sampler_states_[stage][state] = value;
  }
  device_->SetSamplerState(stage, state, value);
}

void Backend::SetTexture(DWORD stage, IDirect3DBaseTexture9* texture) {
  if (stage < 16 && textures_[stage] == texture) {
    return;
  }
  if (stage < 16) {
    textures_[stage] = texture;
  }
  device_->SetTexture(stage, texture);
}

void Backend::SetStream(UINT stream, IDirect3DVertexBuffer9* buffer, UINT offset, UINT stride) {
  if (stream < 16) {
    StreamBinding& b = bound_streams_[stream];
    if (b.buffer == buffer && b.offset == offset && b.stride == stride) {
      return;
    }
    b = {buffer, offset, stride};
  }
  device_->SetStreamSource(stream, buffer, offset, stride);
}

void Backend::SetIndexBuffer(IDirect3DIndexBuffer9* buffer) {
  if (bound_indices_ == buffer) {
    return;
  }
  bound_indices_ = buffer;
  device_->SetIndices(buffer);
}

void Backend::SetDeviceViewport(const D3DVIEWPORT9& viewport) {
  if (viewport_known_ && std::memcmp(&bound_viewport_, &viewport, sizeof(viewport)) == 0) {
    return;
  }
  bound_viewport_ = viewport;
  viewport_known_ = true;
  device_->SetViewport(&viewport);
}

void Backend::SetDeviceScissor(const RECT& scissor) {
  if (scissor_known_ && std::memcmp(&bound_scissor_, &scissor, sizeof(scissor)) == 0) {
    return;
  }
  bound_scissor_ = scissor;
  scissor_known_ = true;
  device_->SetScissorRect(&scissor);
}

void Backend::SetColorTarget(IDirect3DSurface9* surface) {
  device_->SetRenderTarget(0, surface);
  bound_color_ = surface;
  viewport_known_ = scissor_known_ = false;
}

void Backend::EnterScene() {
  if (!in_scene_) {
    device_->BeginScene();
    in_scene_ = true;
  }
}

void Backend::LeaveScene() {
  if (in_scene_) {
    device_->EndScene();
    in_scene_ = false;
  }
}

// Frames.

uint32_t Backend::BeginFrame() {
  Frame& frame = frames_[frame_index_];
  frame.sets_used = 0;
  frame.set_index.clear();
  stage_sets_[0] = stage_sets_[1] = nullptr;
  textures_dirty_ = true;
  {
    native::ScopedCost cost(native::g_frame_costs.destroy_ns);
    DropUnusedTextures();
    DropUnusedBuffers();
  }
  EnterScene();
  return frame_index_;
}

bool Backend::EndFrame(Image* shown, Extent2D size) {
  Frame& frame = frames_[frame_index_];
  in_pass_ = false;
  if (device_lost_) {
    // Lost: nothing drawn or presented until the device can be reset.
    LeaveScene();
    const HRESULT state = OnWindowThread([this] { return device_->TestCooperativeLevel(); });
    if (state == D3D_OK) {
      device_lost_ = false;
    } else if (state == D3DERR_DEVICENOTRESET) {
      ResetDevice("the device was lost");
    } else {
      color_image_ = depth_image_ = nullptr;
      frame_index_ = (frame_index_ + 1) % uint32_t(frames_.size());
      // Not a busy loop while the window is away (alt-tabbed out).
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
      return false;
    }
  }
  color_image_ = depth_image_ = nullptr;
  bool shown_ok = false;
  ImageObject* source = shown ? &Object(shown) : nullptr;
  EnterScene();
  // The back buffer black, then the frame fitted into it.
  if (bound_color_ != back_buffer_.Get()) {
    SetColorTarget(back_buffer_.Get());
  }
  if (bound_depth_ != nullptr) {
    device_->SetDepthStencilSurface(nullptr);
    bound_depth_ = nullptr;
  }
  SetState(D3DRS_SCISSORTESTENABLE, FALSE);
  device_->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, 0, 0, 0), 1.0f, 0);
  SetState(D3DRS_SCISSORTESTENABLE, TRUE);
  if (source && source->texture && size.width && size.height) {
    const Rect to = Fit(size, output_size_);
    shown_ok = DrawCopy(*source, {0, 0, size.width, size.height}, back_buffer_.Get(),
                        output_size_, to, true);
  }
  LeaveScene();
  HRESULT hr = device_->Present(nullptr, nullptr, nullptr, nullptr);
  if (hr == D3DERR_DEVICELOST || hr == D3DERR_DEVICENOTRESET) {
    ITC_LOG_INFO("D3D9: the device was lost: nothing drawn until it can be reset");
    device_lost_ = true;
    shown_ok = false;
  } else if (FAILED(hr)) {
    ITC_LOG_ERROR("D3D9: Present: {:08X}", uint32_t(hr));
    shown_ok = false;
  }
  if (frame.done && !device_lost_) {
    frame.done->Issue(D3DISSUE_END);
    frame.submitted = true;
  }
  frame_index_ = (frame_index_ + 1) % uint32_t(frames_.size());
  LogCounts();
  // A resize or a test reset, after the frame is shown (the next frame draws
  // into the new targets). A lost device is reset at the next EndFrame.
  TestResets();
  // Exclusive, the back buffer is the display mode's size whatever the
  // window's is (the desktop's, as D3D9 leaves and enters the mode).
  if (!device_lost_ && window_resized_.exchange(false) && present_.Windowed) {
    int width = 0, height = 0;
    SDL_GetWindowSizeInPixels(window_, &width, &height);
    if (test_resized_) {
      width = 960;
      height = 540;
    }
    if (width > 0 && height > 0 &&
        (UINT(width) != present_.BackBufferWidth || UINT(height) != present_.BackBufferHeight)) {
      present_.BackBufferWidth = UINT(width);
      present_.BackBufferHeight = UINT(height);
      ResetDevice(ITC_FLAG(d3d9_test_resize_every_s) > 0
                      ? "a test resize (--d3d9_test_resize_every_s)"
                      : "the window was resized");
    }
  }
  if (!device_lost_ && reset_wanted_) {
    reset_wanted_ = false;
    ResetDevice("a test reset (--d3d9_test_reset_every_s)");
  }
  return shown_ok;
}

void Backend::TestResets() {
  const int32_t reset_every = ITC_FLAG(d3d9_test_reset_every_s);
  const int32_t resize_every = ITC_FLAG(d3d9_test_resize_every_s);
  if (reset_every <= 0 && resize_every <= 0) {
    return;
  }
  const double now = std::chrono::duration<double>(
                         std::chrono::steady_clock::now().time_since_epoch()).count();
  if (reset_every > 0) {
    if (next_test_reset_ == 0.0) {
      next_test_reset_ = now + reset_every;
    } else if (now >= next_test_reset_) {
      next_test_reset_ = now + reset_every;
      reset_wanted_ = true;
    }
  }
  if (resize_every > 0) {
    if (next_test_resize_ == 0.0) {
      next_test_resize_ = now + resize_every;
    } else if (now >= next_test_resize_) {
      // As if the window had been resized: 960x540, then the window's own
      // size again (the window itself isn't touched: under Wine it may be
      // minimized, where SDL doesn't resize it).
      next_test_resize_ = now + resize_every;
      test_resized_ = !test_resized_;
      window_resized_ = true;
    }
  }
}

HRESULT Backend::OnWindowThread(const std::function<HRESULT()>& call) {
  struct Call {
    const std::function<HRESULT()>& run;
    HRESULT result;
  } data{call, E_FAIL};
  const auto run = [](void* p) {
    Call& c = *static_cast<Call*>(p);
    c.result = c.run();
  };
  if (!SDL_RunOnMainThread(run, &data, true)) {
    WarnOnce(std::format("D3D9: SDL_RunOnMainThread: {}", SDL_GetError()));
  }
  return data.result;
}

void Backend::ResetDevice(const char* reason) {
  LeaveScene();
  // Nothing of the default pool bound (the device holds references).
  for (DWORD stage = 0; stage < 16; stage++) {
    device_->SetTexture(stage, nullptr);
  }
  device_->SetDepthStencilSurface(nullptr);
  device_->SetRenderTarget(0, back_buffer_.Get());
  for (Frame& frame : frames_) {
    frame.done.Reset();
    frame.submitted = false;
  }
  dummy_targets_.clear();
  uint32_t released = 0;
  for (ImageObject* o : images_) {
    if (o->target) {
      o->texture.Reset();
      o->surface.Reset();
      o->resolved.Reset();
      o->resolved_surface.Reset();
      o->base = nullptr;
      released++;
    }
  }
  back_buffer_.Reset();
  // Until it succeeds: after a failed Reset, D3D9 allows only Reset,
  // TestCooperativeLevel and releases, so the render thread stays here.
  HRESULT last_error = D3D_OK;
  DWORD thread = 0;
  for (uint32_t tries = 1;; tries++) {
    const HRESULT hr = OnWindowThread([this, tries, &thread] {
      thread = GetCurrentThreadId();
      // Lost again since (the window left once more): not yet.
      if (tries > 1 && device_->TestCooperativeLevel() == D3DERR_DEVICELOST) {
        return HRESULT(D3DERR_DEVICELOST);
      }
      const HRESULT reset = device_->Reset(&present_);
      return FAILED(reset) ? reset
                           : device_->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back_buffer_);
    });
    if (SUCCEEDED(hr)) {
      break;
    }
    // D3DERR_DEVICELOST: still away. D3DERR_INVALIDCALL: a default-pool
    // object wasn't released, or the wrong thread.
    if (hr != last_error) {
      last_error = hr;
      ITC_LOG_ERROR("D3D9: Reset ({}) failed: {:08X}, on thread {} (the device's: {}); {} target "
                    "images released, tried again until it succeeds",
                    reason, uint32_t(hr), uint32_t(thread), uint32_t(window_thread_), released);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  // Nothing the device held is known any longer.
  ForgetState();
  std::memset(position_fix_, 0, sizeof(position_fix_));
  own_constants_used_ = 0;
  uint32_t remade = 0, failed = 0;
  for (ImageObject* o : images_) {
    // Every image's swizzled copies drawn again (theirs are targets, lost).
    o->generation++;
    if (o->target) {
      if (MakeImage(*o)) {
        remade++;
      } else {
        failed++;
      }
    }
  }
  for (Frame& frame : frames_) {
    device_->CreateQuery(D3DQUERYTYPE_EVENT, &frame.done);
  }
  device_lost_ = false;
  output_size_ = {present_.BackBufferWidth, present_.BackBufferHeight};
  shared_output_size_ = output_size_;
  resets_++;
  ITC_LOG_INFO("D3D9: device reset #{} ({}) on thread {} (the device's: {}): back buffer {}x{}, "
               "{} target images remade{}",
               resets_, reason, uint32_t(thread), uint32_t(window_thread_), output_size_.width,
               output_size_.height, remade,
               failed ? std::format(", {} couldn't be (logged above)", failed) : std::string());
  if (resets_ == 1) {
    ITC_LOG_INFO("D3D9: the targets' contents are lost on a reset: the renderer draws them "
                 "again");
  }
}

void Backend::WaitIdle() {
  if (!device_) {
    return;
  }
  ComPtr<IDirect3DQuery9> query;
  if (SUCCEEDED(device_->CreateQuery(D3DQUERYTYPE_EVENT, &query))) {
    query->Issue(D3DISSUE_END);
    while (query->GetData(nullptr, 0, D3DGETDATA_FLUSH) == S_FALSE) {
      std::this_thread::yield();
    }
  }
}

void Backend::LogCounts() {
  if (++counts_.frames < 300) {
    return;
  }
  ITC_LOG_INFO("D3D9: {} frames: {} draws, {} own draws, {} constant uploads ({} registers), "
               "{} texture sets, {} swizzled copies",
               counts_.frames, counts_.draws, counts_.own_draws, counts_.constant_uploads,
               counts_.constant_registers, counts_.texture_sets, counts_.swizzle_refreshes);
  counts_ = {};
}

bool Backend::CanFilter(Format format) const {
  if (IsDepth(format)) {
    return intz_ && const_cast<Backend*>(this)->Support(kIntz).filter;
  }
  ImageDesc desc;
  desc.format = format;
  desc.width = desc.height = 4;
  D3DFORMAT d3d;
  Convert convert;
  if (!const_cast<Backend*>(this)->ChooseFormat(desc, false, d3d, convert)) {
    return false;
  }
  return Support(d3d).filter;
}

uint32_t Backend::SamplesOf(D3DFORMAT format, uint32_t wanted) const {
  for (; wanted > 1; wanted >>= 1) {
    if (SUCCEEDED(d3d_->CheckDeviceMultiSampleType(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, format,
                                                   TRUE, D3DMULTISAMPLE_TYPE(wanted), nullptr))) {
      return wanted;
    }
  }
  return 1;
}

uint32_t Backend::MaxSamples(Format format, uint32_t wanted) const {
  if (IsDepth(format)) {
    return SamplesOf(D3DFMT_D24S8, wanted);  // (INTZ can't be multisampled)
  }
  ImageDesc desc;
  desc.format = format;
  desc.width = desc.height = 4;
  D3DFORMAT d3d;
  Convert convert;
  if (!const_cast<Backend*>(this)->ChooseFormat(desc, true, d3d, convert)) {
    return 1;
  }
  return SamplesOf(d3d, wanted);
}

uint32_t Backend::MaxImageSize() const {
  return std::max<uint32_t>(std::min(caps_.MaxTextureWidth, caps_.MaxTextureHeight), 2048);
}

Sampler* Backend::CreateSampler(const SamplerDesc& desc) {
  auto object = std::make_unique<SamplerObject>();
  SamplerObject& s = *object;
  s.desc = desc;
  const bool anisotropic = desc.max_anisotropy >= 1.0f &&
                           (caps_.TextureFilterCaps & D3DPTFILTERCAPS_MINFANISOTROPIC);
  auto filter = [](Filter f) { return f == Filter::kLinear ? D3DTEXF_LINEAR : D3DTEXF_POINT; };
  s.states[D3DSAMP_ADDRESSU] = Address(desc.address[0]);
  s.states[D3DSAMP_ADDRESSV] = Address(desc.address[1]);
  s.states[D3DSAMP_ADDRESSW] = Address(desc.address[2]);
  s.states[D3DSAMP_BORDERCOLOR] =
      desc.border == BorderColor::kOpaqueWhite ? 0xFFFFFFFF : 0x00000000;
  s.states[D3DSAMP_MAGFILTER] = filter(desc.mag_filter);
  s.states[D3DSAMP_MINFILTER] = anisotropic ? D3DTEXF_ANISOTROPIC : filter(desc.min_filter);
  // No max level of detail in D3D9: one that keeps to the first level has
  // no mips sampled.
  s.states[D3DSAMP_MIPFILTER] = desc.max_lod < 0.5f && desc.min_lod <= 0.0f ? D3DTEXF_NONE
                                : desc.mip_mode == MipMode::kLinear        ? D3DTEXF_LINEAR
                                                                           : D3DTEXF_POINT;
  s.states[D3DSAMP_MIPMAPLODBIAS] = FloatBits(desc.mip_lod_bias);
  s.states[D3DSAMP_MAXMIPLEVEL] = DWORD(std::max(desc.min_lod, 0.0f));
  s.states[D3DSAMP_MAXANISOTROPY] =
      anisotropic ? DWORD(std::clamp<float>(desc.max_anisotropy, 1.0f, float(caps_.MaxAnisotropy)))
                  : 1;
  samplers_.push_back(std::move(object));
  return reinterpret_cast<Sampler*>(samplers_.back().get());
}

// Images.

bool Backend::ChooseFormat(const ImageDesc& desc, bool target, D3DFORMAT& out, Convert& convert) {
  struct Candidate {
    D3DFORMAT format;
    Convert convert;
  };
  std::vector<Candidate> c;
  const bool small_bc = desc.width % 4 || desc.height % 4;
  switch (desc.format) {
    case Format::kR8Unorm:
      c = {{D3DFMT_L8, Convert::kNone}, {D3DFMT_A8R8G8B8, Convert::kR8ToBgra}};
      break;
    case Format::kR8G8Unorm: c = {{D3DFMT_A8R8G8B8, Convert::kRgToBgra}}; break;
    case Format::kR8G8B8A8Unorm: c = {{D3DFMT_A8R8G8B8, Convert::kRgbaToBgra}}; break;
    case Format::kA2B10G10R10Unorm:
      c = {{D3DFMT_A2B10G10R10, Convert::kNone},
           {target ? D3DFMT_A16B16G16R16F : D3DFMT_A8R8G8B8,
            target ? Convert::kWidened : Convert::kA2b10ToBgra}};
      break;
    case Format::kR16Unorm:
      c = {{D3DFMT_L16, Convert::kNone},
           {D3DFMT_G16R16, Convert::kWidened},
           {D3DFMT_A16B16G16R16, Convert::kWidened}};
      break;
    case Format::kR16G16Unorm:
      c = {{D3DFMT_G16R16, Convert::kNone}, {D3DFMT_A16B16G16R16, Convert::kWidened}};
      break;
    case Format::kR16G16B16A16Unorm: c = {{D3DFMT_A16B16G16R16, Convert::kNone}}; break;
    case Format::kR16Float:
      c = {{D3DFMT_R16F, Convert::kNone},
           {D3DFMT_G16R16F, Convert::kWidened},
           {D3DFMT_A16B16G16R16F, Convert::kWidened}};
      break;
    case Format::kR16G16Float:
      c = {{D3DFMT_G16R16F, Convert::kNone}, {D3DFMT_A16B16G16R16F, Convert::kWidened}};
      break;
    case Format::kR16G16B16A16Float: c = {{D3DFMT_A16B16G16R16F, Convert::kNone}}; break;
    case Format::kR32Float:
      c = {{D3DFMT_R32F, Convert::kNone},
           {D3DFMT_G32R32F, Convert::kWidened},
           {D3DFMT_A32B32G32R32F, Convert::kWidened}};
      break;
    case Format::kR32G32Float:
      c = {{D3DFMT_G32R32F, Convert::kNone}, {D3DFMT_A32B32G32R32F, Convert::kWidened}};
      break;
    case Format::kR32G32B32A32Float: c = {{D3DFMT_A32B32G32R32F, Convert::kNone}}; break;
    case Format::kR32Uint: c = {{D3DFMT_R32F, Convert::kUintToFloat}}; break;
    case Format::kBC1:
    case Format::kBC2:
    case Format::kBC3: {
      const D3DFORMAT dxt = desc.format == Format::kBC1   ? D3DFMT_DXT1
                            : desc.format == Format::kBC2 ? D3DFMT_DXT3
                                                          : D3DFMT_DXT5;
      if (!small_bc && !target) {
        c.push_back({dxt, Convert::kNone});
      }
      c.push_back({D3DFMT_A8R8G8B8, Convert::kDecodeBc});
      break;
    }
    case Format::kBC5: c = {{D3DFMT_A8R8G8B8, Convert::kDecodeBc}}; break;
    default: break;
  }
  for (const Candidate& candidate : c) {
    const FormatSupport s = Support(candidate.format);
    if (target ? s.target : s.texture) {
      out = candidate.format;
      convert = candidate.convert;
      return true;
    }
  }
  return false;
}

IDirect3DSurface9* Backend::LevelSurface(ImageObject& o, uint32_t level,
                                         ComPtr<IDirect3DSurface9>& hold) {
  if (level == 0 && o.surface) {
    return o.surface.Get();
  }
  if (o.texture && SUCCEEDED(o.texture->GetSurfaceLevel(level, &hold))) {
    return hold.Get();
  }
  return nullptr;
}

static D3DMULTISAMPLE_TYPE SampleType(const ImageDesc& desc) {
  return desc.samples > 1 ? D3DMULTISAMPLE_TYPE(desc.samples) : D3DMULTISAMPLE_NONE;
}

IDirect3DBaseTexture9* Backend::Readable(ImageObject& o) {
  if (o.desc.samples <= 1 || o.depth || !o.surface) {
    return o.base;
  }
  if (!o.resolved) {
    const HRESULT hr =
        device_->CreateTexture(o.desc.width, o.desc.height, 1, D3DUSAGE_RENDERTARGET, o.format,
                               D3DPOOL_DEFAULT, &o.resolved, nullptr);
    if (FAILED(hr) || FAILED(o.resolved->GetSurfaceLevel(0, &o.resolved_surface))) {
      o.resolved.Reset();
      WarnOnce(std::format("a {}x{} multisampled target's one-sample copy couldn't be made: "
                           "{:08X}",
                           o.desc.width, o.desc.height, uint32_t(hr)));
      return nullptr;
    }
  }
  LeaveScene();
  const HRESULT hr = device_->StretchRect(o.surface.Get(), nullptr, o.resolved_surface.Get(),
                                          nullptr, D3DTEXF_NONE);
  if (FAILED(hr) && !device_lost_) {
    WarnOnce(std::format("a multisampled target (format {:08X}, {} samples) couldn't be resolved: "
                         "{:08X}",
                         uint32_t(o.format), o.desc.samples, uint32_t(hr)));
  }
  return o.resolved.Get();
}

bool Backend::MakeImage(ImageObject& o) {
  const ImageDesc& desc = o.desc;
  HRESULT hr = E_FAIL;
  const UINT levels = std::max(desc.levels, 1u);
  if (IsDepth(desc.format)) {
    o.depth = o.target = true;
    // Multisampled: never read (the game resolves only its color, and D3D9
    // can't resolve depth).
    if (desc.samples <= 1 && intz_ && (desc.usage & (kImageSampled | kImageCopySource))) {
      o.format = kIntz;
      hr = device_->CreateTexture(desc.width, desc.height, 1, D3DUSAGE_DEPTHSTENCIL, kIntz,
                                  D3DPOOL_DEFAULT, &o.texture, nullptr);
      if (SUCCEEDED(hr)) {
        o.texture->GetSurfaceLevel(0, &o.surface);
      }
    } else {
      o.format = D3DFMT_D24S8;
      hr = device_->CreateDepthStencilSurface(desc.width, desc.height, D3DFMT_D24S8,
                                              SampleType(desc), 0, FALSE, &o.surface, nullptr);
      if (desc.samples <= 1 && (desc.usage & kImageSampled)) {
        WarnOnce("depth images can't be sampled without INTZ: shadows and depth resolves read "
                 "nothing");
      }
    }
  } else if (desc.type == ImageType::k3D) {
    if (!ChooseFormat(desc, false, o.format, o.convert)) {
      return false;
    }
    hr = device_->CreateVolumeTexture(desc.width, desc.height, desc.depth, levels, 0, o.format,
                                      D3DPOOL_MANAGED, &o.volume, nullptr);
  } else if (desc.type == ImageType::kCube) {
    if (desc.layers > 6) {
      WarnOnce("a cube array (no such thing in D3D9): its first cube only");
    }
    if (!ChooseFormat(desc, false, o.format, o.convert)) {
      return false;
    }
    hr = device_->CreateCubeTexture(desc.width, levels, 0, o.format, D3DPOOL_MANAGED, &o.cube,
                                    nullptr);
  } else {
    if (desc.layers > 1) {
      // MaxArrayLayers is 1: this shouldn't come. Its first layer only.
      ITC_LOG_ERROR("D3D9: a 2D image of {} layers asked for (no texture arrays): its first "
                    "layer only",
                    desc.layers);
    }
    // Drawn into (or the shown image, copied and drawn into): a render
    // target texture in the default pool; else a managed texture.
    o.target = (desc.usage & (kImageColorTarget | kImageStorage)) ||
               ((desc.usage & kImageCopyDest) && !(desc.usage & kImageSampled));
    if (!ChooseFormat(desc, o.target, o.format, o.convert)) {
      return false;
    }
    if (o.convert == Convert::kWidened) {
      WarnOnce(std::format("format {} kept as D3D9's {:08X} (wider)", int(desc.format),
                           uint32_t(o.format)));
    }
    if (o.target && desc.samples > 1) {
      hr = device_->CreateRenderTarget(desc.width, desc.height, o.format, SampleType(desc), 0,
                                       FALSE, &o.surface, nullptr);
    } else if (o.target) {
      hr = device_->CreateTexture(desc.width, desc.height, levels, D3DUSAGE_RENDERTARGET,
                                  o.format, D3DPOOL_DEFAULT, &o.texture, nullptr);
      if (SUCCEEDED(hr)) {
        o.texture->GetSurfaceLevel(0, &o.surface);
      }
    } else {
      hr = device_->CreateTexture(desc.width, desc.height, levels, 0, o.format, D3DPOOL_MANAGED,
                                  &o.texture, nullptr);
    }
  }
  if (FAILED(hr)) {
    ITC_LOG_ERROR("D3D9: an image ({}x{}x{}, format {} as {:08X}, {} levels, {} layers, usage "
                  "{:X}) couldn't be made: {:08X}",
                  desc.width, desc.height, desc.depth, int(desc.format), uint32_t(o.format),
                  desc.levels, desc.layers, desc.usage, uint32_t(hr));
    return false;
  }
  o.base = o.texture ? static_cast<IDirect3DBaseTexture9*>(o.texture.Get())
           : o.cube  ? static_cast<IDirect3DBaseTexture9*>(o.cube.Get())
                     : static_cast<IDirect3DBaseTexture9*>(o.volume.Get());
  o.filterable = Support(o.format).filter;
  // The data's size: each level, every face or slice.
  const uint32_t bytes = std::max(D3dTexelBytes(o.format), 4u);
  uint64_t total = 0;
  for (uint32_t level = 0; level < levels; level++) {
    uint64_t w = std::max(desc.width >> level, 1u), h = std::max(desc.height >> level, 1u);
    if (IsDxt(o.format)) {
      w = (w + 3) / 4;
      h = (h + 3) / 4;
    }
    const uint64_t slices = desc.type == ImageType::k3D ? std::max(desc.depth >> level, 1u)
                            : desc.type == ImageType::kCube ? 6
                                                            : 1;
    total += w * h * bytes * slices;
  }
  o.memory_size = total * std::max(desc.samples, 1u);
  return true;
}

bool Backend::MakeSharedImage(ImageObject& o) {
  const ImageDesc& d = o.desc;
  const ContentsKey key = {d.contents,
                           uint64_t(d.width) | uint64_t(d.height) << 16 | uint64_t(d.layers) << 32,
                           uint64_t(d.levels) | uint64_t(d.type) << 8 | uint64_t(d.format) << 16};
  if (auto held = shared_.find(key); held != shared_.end()) {
    SharedTexture& s = held->second;
    if (s.left) {
      return MakeImage(o);  // another's, still being uploaded: one of its own
    }
    if (s.users++ == 0) {
      unused_bytes_ -= s.memory_size;
    }
    o.shared = &s;
    o.texture = s.texture;
    o.cube = s.cube;
    o.base = s.texture ? static_cast<IDirect3DBaseTexture9*>(s.texture.Get())
                       : static_cast<IDirect3DBaseTexture9*>(s.cube.Get());
    o.format = s.format;
    o.convert = s.convert;
    o.filterable = Support(o.format).filter;
    return true;  // (memory_size 0: the memory is the first one's)
  }
  if (!MakeImage(o)) {
    return false;
  }
  if (o.target || (!o.texture && !o.cube)) {
    return true;
  }
  SharedTexture& s = shared_[key];
  s.key = key;
  s.texture = o.texture;
  s.cube = o.cube;
  s.format = o.format;
  s.convert = o.convert;
  s.memory_size = o.memory_size;
  s.users = 1;
  s.left = std::max(d.levels, 1u) * (o.cube ? 6 : 1);
  s.uploaded.assign(s.left, false);
  o.shared = &s;
  return true;
}

void Backend::LeaveShared(SharedTexture& s) {
  if (--s.users) {
    return;
  }
  if (s.left) {
    shared_.erase(shared_.find(s.key));  // part of its contents only
    return;
  }
  s.unused_since = ++unused_count_;
  unused_.push_back({s.unused_since, s.key});
  unused_bytes_ += s.memory_size;
}

void Backend::ForgetContents(Image* image) {
  ImageObject& o = Object(image);
  if (!o.shared) {
    return;
  }
  LeaveShared(*o.shared);
  o.shared = nullptr;
  o.desc.contents = 0;
  o.texture.Reset();
  o.cube.Reset();
  o.base = nullptr;
  MakeImage(o);
  textures_dirty_ = true;
}

void Backend::DropUnusedTextures() {
  const uint64_t most = uint64_t(std::max(ITC_FLAG(d3d9_unused_textures_mb), 0)) << 20;
  // Two a frame: destroying one takes a slow PC about 0.1 ms.
  for (uint32_t dropped = 0; dropped < 2 && unused_bytes_ > most && !unused_.empty();) {
    const auto [since, key] = unused_.front();
    unused_.pop_front();
    auto it = shared_.find(key);
    if (it == shared_.end() || it->second.users || it->second.unused_since != since) {
      continue;  // used again since
    }
    const SharedTexture& s = it->second;
    for (DWORD stage = 0; stage < 16; stage++) {
      if (textures_[stage] && (textures_[stage] == s.texture.Get() ||
                               textures_[stage] == s.cube.Get())) {
        SetTexture(stage, nullptr);
      }
    }
    unused_bytes_ -= s.memory_size;
    shared_.erase(it);
    dropped++;
  }
}

Image* Backend::CreateImage(const ImageDesc& desc, const void* initial) {
  auto object = std::make_unique<ImageObject>();
  ImageObject& o = *object;
  o.desc = desc;
  // While the device is lost a target may not be made: kept empty, made at
  // the reset.
  const bool share = desc.contents && !initial && desc.samples <= 1 && ITC_FLAG(d3d9_share_textures);
  if (!(share ? MakeSharedImage(o) : MakeImage(o)) && !(device_lost_ && o.target)) {
    return nullptr;
  }
  images_.insert(&o);
  if (initial && !o.depth && o.base) {
    // Every layer's first level, tightly packed one after another.
    uint32_t row_pitch, layer_pitch;
    Pitches(desc.format, desc.width, desc.height, row_pitch, layer_pitch);
    const uint8_t* bytes = static_cast<const uint8_t*>(initial);
    const uint32_t layers = desc.type == ImageType::kCube ? std::min(desc.layers, 6u)
                            : desc.type == ImageType::k3D ? 1
                                                          : 1;
    for (uint32_t layer = 0; layer < layers; layer++) {
      WriteLevel(o, 0, layer, bytes + size_t(layer) * layer_pitch, row_pitch, layer_pitch, 0, 0,
                 desc.width, desc.height);
    }
  }
  return reinterpret_cast<Image*>(object.release());
}

void Backend::DestroyImage(Image* image) {
  if (!image) {
    return;
  }
  ImageObject* o = &Object(image);
  images_.erase(o);
  if (o == color_image_ || o == depth_image_) {
    color_image_ = color_image_ == o ? nullptr : color_image_;
    depth_image_ = depth_image_ == o ? nullptr : depth_image_;
  }
  if (o->shared) {
    LeaveShared(*o->shared);
  }
  // Unbound wherever the device holds it (D3D9 keeps a reference).
  for (DWORD stage = 0; stage < 16; stage++) {
    if (textures_[stage] == o->base && o->base) {
      SetTexture(stage, nullptr);
    }
  }
  if (bound_color_ == o->surface.Get() && o->surface) {
    SetColorTarget(back_buffer_.Get());
  }
  if (bound_depth_ == o->surface.Get() && o->surface) {
    device_->SetDepthStencilSurface(nullptr);
    bound_depth_ = nullptr;
  }
  delete o;
}

void Backend::ConvertTexels(const ImageObject& o, const uint8_t* in, uint32_t row_pitch,
                            uint32_t width, uint32_t height, uint8_t* out, uint32_t out_pitch) {
  const Format format = o.desc.format;
  switch (o.convert) {
    case Convert::kNone:
    case Convert::kWidened: {
      if (o.convert == Convert::kWidened) {
        WarnOnce(std::format("texels uploaded into a widened image (format {}): not converted",
                             int(format)));
        return;
      }
      const bool blocks = IsCompressed(format);
      const uint32_t rows = blocks ? (height + 3) / 4 : height;
      const uint32_t bytes = blocks ? (width + 3) / 4 * TexelBytes(format) : width * TexelBytes(format);
      for (uint32_t y = 0; y < rows; y++) {
        std::memcpy(out + size_t(y) * out_pitch, in + size_t(y) * row_pitch, bytes);
      }
      return;
    }
    case Convert::kDecodeBc:
      DecodeBlocksToBgra(format, in, row_pitch, width, height, out, out_pitch);
      return;
    default:
      break;
  }
  for (uint32_t y = 0; y < height; y++) {
    const uint8_t* s = in + size_t(y) * row_pitch;
    uint8_t* d = out + size_t(y) * out_pitch;
    for (uint32_t x = 0; x < width; x++) {
      switch (o.convert) {
        case Convert::kRgbaToBgra:
          d[4 * x + 0] = s[4 * x + 2];
          d[4 * x + 1] = s[4 * x + 1];
          d[4 * x + 2] = s[4 * x + 0];
          d[4 * x + 3] = s[4 * x + 3];
          break;
        case Convert::kRgToBgra:
          d[4 * x + 0] = 0;
          d[4 * x + 1] = s[2 * x + 1];
          d[4 * x + 2] = s[2 * x + 0];
          d[4 * x + 3] = 255;
          break;
        case Convert::kR8ToBgra:
          d[4 * x + 0] = 0;
          d[4 * x + 1] = 0;
          d[4 * x + 2] = s[x];
          d[4 * x + 3] = 255;
          break;
        case Convert::kA2b10ToBgra: {
          uint32_t v;
          std::memcpy(&v, s + 4 * x, 4);
          d[4 * x + 0] = uint8_t(((v >> 20) & 1023) >> 2);
          d[4 * x + 1] = uint8_t(((v >> 10) & 1023) >> 2);
          d[4 * x + 2] = uint8_t((v & 1023) >> 2);
          d[4 * x + 3] = uint8_t((v >> 30) * 85);
          break;
        }
        case Convert::kUintToFloat: {
          uint32_t v;
          std::memcpy(&v, s + 4 * x, 4);
          const float f = float(v);
          std::memcpy(d + 4 * x, &f, 4);
          break;
        }
        default:
          break;
      }
    }
  }
}

void Backend::WriteLevel(ImageObject& o, uint32_t level, uint32_t layer, const uint8_t* texels,
                         uint32_t row_pitch, uint32_t layer_pitch, uint32_t x, uint32_t y,
                         uint32_t width, uint32_t height) {
  if (o.depth) {
    WarnOnce("texels uploaded into a depth image: not done");
    return;
  }
  const uint32_t level_width = std::max(o.desc.width >> level, 1u);
  const uint32_t level_height = std::max(o.desc.height >> level, 1u);
  // DXT locks in whole blocks.
  RECT rect{LONG(x), LONG(y), LONG(x + width), LONG(y + height)};
  if (IsDxt(o.format)) {
    rect.left &= ~3;
    rect.top &= ~3;
    rect.right = std::min<LONG>((rect.right + 3) & ~3, LONG((level_width + 3) & ~3u));
    rect.bottom = std::min<LONG>((rect.bottom + 3) & ~3, LONG((level_height + 3) & ~3u));
  }
  const bool whole = x == 0 && y == 0 && width >= level_width && height >= level_height;
  if (o.volume) {
    const uint32_t depth = std::max(o.desc.depth >> level, 1u);
    D3DLOCKED_BOX box{};
    if (FAILED(o.volume->LockBox(level, &box, nullptr, 0))) {
      return;
    }
    for (uint32_t z = 0; z < depth; z++) {
      ConvertTexels(o, texels + size_t(z) * layer_pitch, row_pitch, width, height,
                    static_cast<uint8_t*>(box.pBits) + size_t(z) * box.SlicePitch,
                    uint32_t(box.RowPitch));
    }
    o.volume->UnlockBox(level);
  } else if (o.cube) {
    if (layer >= 6) {
      return;
    }
    D3DLOCKED_RECT locked{};
    if (FAILED(o.cube->LockRect(D3DCUBEMAP_FACES(layer), level, &locked, whole ? nullptr : &rect,
                                0))) {
      return;
    }
    ConvertTexels(o, texels, row_pitch, width, height, static_cast<uint8_t*>(locked.pBits),
                  uint32_t(locked.Pitch));
    o.cube->UnlockRect(D3DCUBEMAP_FACES(layer), level);
  } else if (layer > 0) {
    WarnOnce("texels uploaded into an array layer past the first (no texture arrays): not done");
    return;
  } else if (!o.target) {
    D3DLOCKED_RECT locked{};
    if (FAILED(o.texture->LockRect(level, &locked, whole ? nullptr : &rect, 0))) {
      return;
    }
    ConvertTexels(o, texels, row_pitch, width, height, static_cast<uint8_t*>(locked.pBits),
                  uint32_t(locked.Pitch));
    o.texture->UnlockRect(level);
  } else {
    // A render target: through a system memory surface (UpdateSurface).
    ComPtr<IDirect3DSurface9> staging, hold;
    IDirect3DSurface9* dest = LevelSurface(o, level, hold);
    if (!dest || FAILED(device_->CreateOffscreenPlainSurface(width, height, o.format,
                                                              D3DPOOL_SYSTEMMEM, &staging,
                                                              nullptr))) {
      WarnOnce("an upload into a render target failed");
      return;
    }
    D3DLOCKED_RECT locked{};
    if (FAILED(staging->LockRect(&locked, nullptr, 0))) {
      return;
    }
    ConvertTexels(o, texels, row_pitch, width, height, static_cast<uint8_t*>(locked.pBits),
                  uint32_t(locked.Pitch));
    staging->UnlockRect();
    const POINT at{LONG(x), LONG(y)};
    LeaveScene();
    device_->UpdateSurface(staging.Get(), nullptr, dest, &at);
  }
  Written(o);
}

// Buffers: our memory always; a GPU buffer's D3D9 buffers made at first use.

Buffer* Backend::CreateBuffer(const BufferDesc& desc) {
  const bool share = desc.contents && !desc.host_visible && ITC_FLAG(d3d9_share_meshes);
  if (share) {
    if (auto held = shared_buffers_.find(KeyOf(desc)); held != shared_buffers_.end()) {
      BufferObject* b = held->second;
      if (b->users++ == 0) {
        unused_buffers_.remove(b);
        unused_buffer_bytes_ -= desc.size;
      }
      native::g_frame_costs.shared_buffers++;
      return reinterpret_cast<Buffer*>(b);
    }
  }
  auto object = std::make_unique<BufferObject>();
  object->desc = desc;
  object->memory.reset(new (std::nothrow) uint8_t[std::max<uint64_t>(desc.size, 1)]);
  if (!object->memory) {
    return nullptr;
  }
  memory_.buffers++;
  memory_.buffer_bytes += desc.size;
  memory_.host_visible_bytes += desc.host_visible ? desc.size : 0;
  if (share) {
    object->users = 1;
    shared_buffers_[KeyOf(desc)] = object.get();
  }
  return reinterpret_cast<Buffer*>(object.release());
}

void Backend::DestroyBuffer(Buffer* buffer) {
  if (!buffer) {
    return;
  }
  BufferObject* b = &Object(buffer);
  if (b->users) {
    if (--b->users) {
      return;
    }
    if (b->filled) {
      unused_buffers_.push_back(b);
      unused_buffer_bytes_ += b->desc.size;
      return;
    }
    shared_buffers_.erase(KeyOf(b->desc));
  }
  DeleteBuffer(b);
}

void Backend::DropUnusedBuffers() {
  const uint64_t most = uint64_t(std::max(ITC_FLAG(d3d9_unused_meshes_mb), 0)) << 20;
  for (uint32_t dropped = 0; dropped < 2 && unused_buffer_bytes_ > most; dropped++) {
    BufferObject* b = unused_buffers_.front();
    unused_buffers_.pop_front();
    unused_buffer_bytes_ -= b->desc.size;
    shared_buffers_.erase(KeyOf(b->desc));
    DeleteBuffer(b);
  }
}

void Backend::DeleteBuffer(BufferObject* b) {
  if (b == vertex_buffer_) {
    vertex_buffer_ = nullptr;
  }
  if (b == index_buffer_) {
    index_buffer_ = nullptr;
  }
  // Unbound from the device (it holds a reference; streams set again at the
  // next draw).
  for (UINT stream = 0; stream < 16; stream++) {
    SetStream(stream, nullptr, 0, 0);
  }
  SetIndexBuffer(nullptr);
  streams_dirty_ = true;
  if (b->memory) {
    memory_.buffers--;
    memory_.buffer_bytes -= b->desc.size;
  }
  memory_.host_visible_bytes -= b->desc.host_visible ? b->desc.size : 0;
  if (b->vertices) {
    memory_.vertex_buffers--;
    memory_.vertex_bytes -= b->desc.size;
  }
  for (const bool held : {bool(b->indices16), bool(b->indices32)}) {
    if (held) {
      memory_.index_buffers--;
      memory_.index_bytes -= b->desc.size;
    }
  }
  delete b;
}

std::string Backend::DescribeMemoryBudget() {
  // Managed images: D3D9 keeps a system memory copy of each beside the
  // GPU's. Targets (the default pool) are on the GPU only.
  uint64_t managed[3] = {}, managed_bytes[3] = {}, targets = 0, target_bytes = 0;
  for (const ImageObject* o : images_) {
    if (o->target) {
      targets++;
      target_bytes += o->memory_size;
    } else if (!o->shared) {
      const int kind = o->cube ? 1 : o->volume ? 2 : 0;
      managed[kind]++;
      managed_bytes[kind] += o->memory_size;
    }
  }
  for (const auto& [key, s] : shared_) {
    managed[s.cube ? 1 : 0]++;
    managed_bytes[s.cube ? 1 : 0] += s.memory_size;
  }
  constexpr double kMB = 1048576.0;
  const MemoryCounts& m = memory_;
  return std::format(
      "D3D9 managed textures (a system memory copy each): {} 2D {:.1f} MB, {} cube {:.1f} MB, "
      "{} 3D {:.1f} MB; targets (GPU only) {} {:.1f} MB; buffers' own copies {} {:.1f} MB "
      "({:.1f} MB host-visible); managed vertex buffers {} {:.1f} MB, index buffers {} {:.1f} "
      "MB; available texture memory {} MB",
      managed[0], managed_bytes[0] / kMB, managed[1], managed_bytes[1] / kMB, managed[2],
      managed_bytes[2] / kMB, targets, target_bytes / kMB, m.buffers, m.buffer_bytes / kMB,
      m.host_visible_bytes / kMB, m.vertex_buffers, m.vertex_bytes / kMB, m.index_buffers,
      m.index_bytes / kMB, device_ ? device_->GetAvailableTextureMem() >> 20 : 0);
}

uint8_t* Backend::Mapped(Buffer* buffer) {
  BufferObject& b = Object(buffer);
  return b.desc.host_visible ? b.memory.get() : nullptr;
}

// A GPU buffer's bytes are D3D9's once its first D3D9 buffer is made (a
// managed buffer: the runtime keeps them in system memory): ours are freed
// then. Host-visible buffers (Mapped) and constant buffers (BindResources
// reads them) keep theirs.
bool Backend::KeepsOwnCopy(const BufferObject& b) {
  return b.desc.host_visible || b.ranges[0] || b.ranges[1] || b.ranges[2] || b.ranges[3];
}

void Backend::DropOwnCopy(BufferObject& b) {
  if (!b.memory || KeepsOwnCopy(b)) {
    return;
  }
  b.memory.reset();
  memory_.buffers--;
  memory_.buffer_bytes -= b.desc.size;
}

// A new D3D9 buffer's bytes: ours, else read from one of its D3D9 buffers
// made before (made without D3DUSAGE_WRITEONLY so they can be read).
bool Backend::FillFrom(BufferObject& b, void* out) {
  if (b.memory) {
    std::memcpy(out, b.memory.get(), b.desc.size);
    return true;
  }
  auto read = [&](auto* d3d) {
    void* p = nullptr;
    if (!d3d || FAILED(d3d->Lock(0, 0, &p, D3DLOCK_READONLY))) {
      return false;
    }
    std::memcpy(out, p, b.desc.size);
    d3d->Unlock();
    return true;
  };
  if (read(b.vertices.Get()) || read(b.indices16.Get()) || read(b.indices32.Get())) {
    return true;
  }
  ITC_LOG_ERROR("D3D9: a buffer of {} bytes has nothing to fill a new D3D9 buffer from",
                b.desc.size);
  return false;
}

IDirect3DVertexBuffer9* Backend::VertexBufferOf(BufferObject& b, const uint8_t* bytes) {
  if (!b.vertices) {
    native::ScopedCost cost(native::g_frame_costs.buffer_ns);
    native::g_frame_costs.buffers++;
    native::g_frame_costs.buffer_bytes += b.desc.size;
    const DWORD usage = KeepsOwnCopy(b) ? D3DUSAGE_WRITEONLY : 0;
    if (FAILED(device_->CreateVertexBuffer(UINT(b.desc.size), usage, 0, D3DPOOL_MANAGED,
                                           &b.vertices, nullptr))) {
      ITC_LOG_ERROR("D3D9: a vertex buffer of {} bytes couldn't be made", b.desc.size);
      return nullptr;
    }
    memory_.vertex_buffers++;
    memory_.vertex_bytes += b.desc.size;
    void* p = nullptr;
    if (SUCCEEDED(b.vertices->Lock(0, 0, &p, 0))) {
      if (bytes) {
        std::memcpy(p, bytes, b.desc.size);
      } else {
        FillFrom(b, p);
      }
      b.vertices->Unlock();
      if (bytes) {
        b.vertices->PreLoad();  // made ahead of its draws: sent now
      }
    }
    DropOwnCopy(b);
  }
  return b.vertices.Get();
}

IDirect3DIndexBuffer9* Backend::IndexBufferOf(BufferObject& b, bool index_32bit) {
  ComPtr<IDirect3DIndexBuffer9>& held = index_32bit ? b.indices32 : b.indices16;
  if (!held) {
    native::ScopedCost cost(native::g_frame_costs.buffer_ns);
    native::g_frame_costs.buffers++;
    native::g_frame_costs.buffer_bytes += b.desc.size;
    const DWORD usage = KeepsOwnCopy(b) ? D3DUSAGE_WRITEONLY : 0;
    if (FAILED(device_->CreateIndexBuffer(UINT(b.desc.size), usage,
                                          index_32bit ? D3DFMT_INDEX32 : D3DFMT_INDEX16,
                                          D3DPOOL_MANAGED, &held, nullptr))) {
      ITC_LOG_ERROR("D3D9: an index buffer of {} bytes couldn't be made", b.desc.size);
      return nullptr;
    }
    memory_.index_buffers++;
    memory_.index_bytes += b.desc.size;
    void* p = nullptr;
    if (SUCCEEDED(held->Lock(0, 0, &p, 0))) {
      FillFrom(b, p);
      held->Unlock();
    }
    DropOwnCopy(b);
  }
  return held.Get();
}

void Backend::UploadImage(Buffer* staging, Image* image, const ImageUpload* regions,
                          uint32_t count) {
  ImageObject& o = Object(image);
  const uint8_t* memory = Object(staging).memory.get();
  if (!memory) {
    WarnOnce("an image upload from a buffer that isn't host-visible: not made");
    return;
  }
  for (uint32_t i = 0; i < count; i++) {
    const ImageUpload& r = regions[i];
    uint32_t row_pitch, layer_pitch;
    Pitches(o.desc.format, r.row_texels ? r.row_texels : r.width, r.rows ? r.rows : r.height,
            row_pitch, layer_pitch);
    WriteLevel(o, r.level, r.layer, memory + r.offset, row_pitch, layer_pitch, 0, 0, r.width,
               r.height);
    if (SharedTexture* s = o.shared; s && s->left) {
      const size_t at = size_t(r.level) * (o.cube ? 6 : 1) + r.layer;
      if (at < s->uploaded.size() && !s->uploaded[at]) {
        s->uploaded[at] = true;
        s->left--;
      }
    }
  }
}

void Backend::UploadBuffer(Buffer* staging, Buffer* buffer, const BufferUpload& region) {
  BufferObject& to = Object(buffer);
  const uint8_t* staged = Object(staging).memory.get();
  if (!staged) {
    WarnOnce("a buffer upload from a buffer that isn't host-visible: not made");
    return;
  }
  const uint8_t* from = staged + region.source_offset;
  if (region.dest_offset + region.size > to.desc.size) {
    return;
  }
  // (An index buffer's size is rounded up to whole words.)
  to.filled = to.filled || (region.dest_offset == 0 && region.size + 3 >= to.desc.size);
  // A vertex buffer filled whole: straight into its D3D9 buffer, not into our
  // copy first.
  if (to.desc.usage == (kBufferVertex | kBufferCopyDest) && !to.vertices && !KeepsOwnCopy(to) &&
      region.dest_offset == 0 && region.size == to.desc.size && VertexBufferOf(to, from)) {
    return;
  }
  // Ours if it has them still, and its D3D9 buffers.
  if (to.memory) {
    std::memcpy(to.memory.get() + region.dest_offset, from, region.size);
  }
  auto write = [&](auto* d3d) {
    void* p = nullptr;
    if (d3d && SUCCEEDED(d3d->Lock(UINT(region.dest_offset), UINT(region.size), &p, 0))) {
      std::memcpy(p, from, region.size);
      d3d->Unlock();
    }
  };
  write(to.vertices.Get());
  write(to.indices16.Get());
  write(to.indices32.Get());
}

// Shaders: the SM3 HLSL the renderer hands over (scene_programs'
// SetShaderModel3), its constant blocks found by their arrays' names.

Shader* Backend::CreateShader(const ShaderDesc& desc) {
  if (!desc.hlsl) {
    ITC_LOG_ERROR("D3D9: a shader without HLSL");
    return nullptr;
  }
  if (!desc.defines.empty()) {
    WarnOnce("a shader with defines (the SM3 set has none): left out");
  }
  native::ScopedCost cost(native::g_frame_costs.shader_ns);
  native::g_frame_costs.shaders++;
  const bool vertex = desc.stage == ShaderStage::kVertex;
  std::vector<uint8_t> code = Compile(desc.hlsl, vertex ? "vs_3_0" : "ps_3_0");
  if (code.empty()) {
    return nullptr;
  }
  auto object = std::make_unique<ShaderObject>();
  ShaderObject& o = *object;
  o.stage = desc.stage;
  o.name = desc.hlsl;
  const DWORD* words = reinterpret_cast<const DWORD*>(code.data());
  HRESULT hr = S_OK;
  if (vertex) {
    ComPtr<IDirect3DVertexShader9>& made = vertex_shaders_[desc.hlsl];
    hr = made ? S_OK : device_->CreateVertexShader(words, &made);
    o.vertex = made;
  } else {
    ComPtr<IDirect3DPixelShader9>& made = pixel_shaders_[desc.hlsl];
    hr = made ? S_OK : device_->CreatePixelShader(words, &made);
    o.pixel = made;
  }
  if (FAILED(hr)) {
    ITC_LOG_ERROR("D3D9: a compiled shader couldn't be made: {:08X} ({})", uint32_t(hr),
                  FirstLine(desc.hlsl));
    return nullptr;
  }
  o.bindings = desc.bindings;
  o.attributes = desc.attributes;
  o.textures = uint32_t(desc.textures.size());
  o.samplers = desc.samplers;
  native::ScopedCost parse_cost(native::g_frame_costs.shader_parse_ns);
  // Where its constant arrays are, and a vertex shader's vertex index input,
  // from the bytecode.
  for (const ShaderConstant& constant : ConstantsOf(code)) {
    std::string_view name = constant.name;
    // SPIRV-Cross's "_<id>_" prefix.
    if (const size_t digits = name.find_first_not_of("0123456789", 1);
        name.starts_with('_') && digits != std::string_view::npos && digits > 1 &&
        name[digits] == '_') {
      name.remove_prefix(digits + 1);
    }
    if (name == "dx9_position_fix" || name == "dx9_shadow_taps") {
      continue;  // the backend's own (vertex c255, pixel c223)
    }
    if (name == "texture_sizes") {
      o.constants.texture_sizes = constant.base;
      o.constants.texture_size_count = constant.count;
      continue;
    }
    const int block = BlockOfName(name);
    if (block < 0) {
      ITC_LOG_ERROR("D3D9: a shader's constants '{}' (c{}) belong to no known block ({})", name,
                    constant.base, FirstLine(desc.hlsl));
      continue;
    }
    o.constants.base[block] = constant.base;
    o.constants.count[block] = constant.count;
  }
  if (vertex) {
    // The TEXCOORD input none of its attributes feeds.
    for (const uint32_t semantic : TexcoordInputs(code)) {
      if (std::none_of(o.attributes.begin(), o.attributes.end(),
                       [&](const VertexAttribute& a) { return a.location == semantic; })) {
        o.vertex_id_semantic = int32_t(semantic);
      }
    }
  }
  shaders_.push_back(std::move(object));
  return reinterpret_cast<Shader*>(shaders_.back().get());
}

void Backend::SendImage(Image* image) {
  if (!image || !Object(image).base || device_lost_) {
    return;
  }
  ImageObject& o = Object(image);
  if (o.shared && std::exchange(o.shared->sent, true)) {
    return;
  }
  o.base->PreLoad();
}

void Backend::WarmShaders(Shader* vertex, Shader* pixel) {
  PipelineDesc desc;
  std::memset(&desc, 0, sizeof(desc));  // compared and hashed as bytes
  desc.vertex = vertex;
  desc.pixel = pixel;
  desc.topology = uint32_t(Topology::kTriangleList);
  desc.src_color = desc.src_alpha = uint32_t(BlendFactor::kOne);
  desc.write_mask = 0xF;
  desc.color_format = uint32_t(Format::kR8G8B8A8Unorm);
  desc.samples = 1;
  Pipeline* pipeline = GetPipeline(desc);
  if (!pipeline || device_lost_) {
    return;
  }
  const PipelineObject& p = Object(pipeline);
  EnterScene();
  ApplyTargets();
  device_->SetVertexShader(p.vertex->vertex.Get());
  device_->SetPixelShader(p.pixel->pixel.Get());
  device_->SetVertexDeclaration(p.declaration.Get());
  bound_vertex_shader_ = p.vertex->vertex.Get();
  bound_pixel_shader_ = p.pixel->pixel.Get();
  bound_declaration_ = p.declaration.Get();
  for (const auto& [state, value] : p.states) {
    SetState(state, value);
  }
  if (!p.instanced) {  // (its vertices are in two streams; the shaders are set)
    // Three vertices of zeros: a triangle with no area.
    static constexpr uint8_t kZeros[3 * 256] = {};
    const UINT stride = p.strides[0];
    if (stride && stride <= 256) {
      device_->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, kZeros, stride);
    }
  }
  // It leaves stream 0 unset.
  bound_streams_[0] = {reinterpret_cast<IDirect3DVertexBuffer9*>(~uintptr_t(0)), 0, 0};
  pipeline_dirty_ = streams_dirty_ = textures_dirty_ = true;
}

Pipeline* Backend::GetPipeline(const PipelineDesc& desc, bool* made) {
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
  for (const VertexBinding& b : o.vertex->bindings) {
    if (b.binding < 15) {
      o.strides[b.binding] = b.stride;
      o.per_instance[b.binding] = b.per_instance;
      o.instanced |= b.per_instance;
    }
  }
  // The vertex declaration: attribute n is TEXCOORDn; an instanced
  // pipeline's binding n is stream n + 1, after the backend's indices.
  const BYTE shift = o.instanced ? 1 : 0;
  std::vector<D3DVERTEXELEMENT9> elements;
  if (o.instanced) {
    if (o.vertex->vertex_id_semantic < 0) {
      ITC_LOG_ERROR("D3D9: an instanced vertex shader without a vertex_id input ({})",
                    FirstLine(o.vertex->name));
      return nullptr;
    }
    elements.push_back({0, 0, D3DDECLTYPE_FLOAT1, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD,
                        BYTE(o.vertex->vertex_id_semantic)});
  } else if (o.vertex->vertex_id_semantic >= 0) {
    WarnOnce("a vertex shader reading vertex_id in a draw that isn't instanced: reads 0");
  }
  for (const VertexAttribute& a : o.vertex->attributes) {
    BYTE type;
    if (!DeclType(a.format, type)) {
      ITC_LOG_ERROR("D3D9: vertex attribute format {} has no D3D9 type", int(a.format));
      return nullptr;
    }
    if ((type == D3DDECLTYPE_UBYTE4 && !ubyte4_) || (type == D3DDECLTYPE_UBYTE4N && !ubyte4n_) ||
        ((type == D3DDECLTYPE_FLOAT16_2 || type == D3DDECLTYPE_FLOAT16_4) && !float16_)) {
      WarnOnce(std::format("vertex attribute type {} isn't there: the pipeline isn't made",
                           int(type)));
      return nullptr;
    }
    elements.push_back({WORD(a.binding + shift), WORD(a.offset), type, D3DDECLMETHOD_DEFAULT,
                        D3DDECLUSAGE_TEXCOORD, BYTE(a.location)});
  }
  elements.push_back(D3DDECL_END());
  if (FAILED(device_->CreateVertexDeclaration(elements.data(), &o.declaration))) {
    ITC_LOG_ERROR("D3D9: a vertex declaration couldn't be made ({})", FirstLine(o.vertex->name));
    return nullptr;
  }
  switch (Topology(desc.topology)) {
    case Topology::kPointList: o.primitive = D3DPT_POINTLIST; break;
    case Topology::kLineList: o.primitive = D3DPT_LINELIST; break;
    case Topology::kLineStrip: o.primitive = D3DPT_LINESTRIP; break;
    case Topology::kTriangleList: o.primitive = D3DPT_TRIANGLELIST; break;
    case Topology::kTriangleStrip: o.primitive = D3DPT_TRIANGLESTRIP; break;
    case Topology::kTriangleFan: o.primitive = D3DPT_TRIANGLEFAN; break;
  }
  if (desc.primitive_restart && (o.primitive == D3DPT_TRIANGLESTRIP ||
                                 o.primitive == D3DPT_LINESTRIP)) {
    WarnOnce("a strip with primitive restart (D3D9 has none): drawn as one strip");
  }
  const CullMode cull = CullMode(desc.cull_mode);
  o.culls_all = cull == CullMode::kFrontAndBack;
  // D3D9 culls by screen winding: CW culls clockwise faces.
  const DWORD cull_front = desc.front_clockwise ? D3DCULL_CW : D3DCULL_CCW;
  const DWORD cull_back = desc.front_clockwise ? D3DCULL_CCW : D3DCULL_CW;
  const bool z = desc.depth && desc.z_enable;
  const bool color = Format(desc.color_format) != Format::kUndefined;
  o.states = {
      {D3DRS_ZENABLE, z ? D3DZB_TRUE : D3DZB_FALSE},
      {D3DRS_ZWRITEENABLE, z && desc.z_write ? TRUE : FALSE},
      {D3DRS_ZFUNC, DWORD(desc.z_func + 1)},  // the GPU's order is D3D's minus one
      {D3DRS_CULLMODE, cull == CullMode::kBack    ? cull_back
                       : cull == CullMode::kFront ? cull_front
                                                  : DWORD(D3DCULL_NONE)},
      {D3DRS_ALPHABLENDENABLE, desc.blend_enable ? TRUE : FALSE},
      {D3DRS_SRCBLEND, DWORD(Blend(BlendFactor(desc.src_color), false))},
      {D3DRS_DESTBLEND, DWORD(Blend(BlendFactor(desc.dst_color), false))},
      {D3DRS_BLENDOP, DWORD(BlendOperation(BlendOp(desc.color_op)))},
      {D3DRS_SRCBLENDALPHA, DWORD(Blend(BlendFactor(desc.src_alpha), true))},
      {D3DRS_DESTBLENDALPHA, DWORD(Blend(BlendFactor(desc.dst_alpha), true))},
      {D3DRS_BLENDOPALPHA, DWORD(BlendOperation(BlendOp(desc.alpha_op)))},
      {D3DRS_COLORWRITEENABLE, color ? DWORD(desc.write_mask & 0xF) : 0},
  };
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
  Frame& frame = frames_[frame_index_];
  if (view_count > TextureSetObject::kMaxViews || sampler_count > TextureSetObject::kMaxViews) {
    ITC_LOG_ERROR("D3D9: a texture set of {} views and {} samplers (at most 16)", view_count,
                  sampler_count);
    view_count = std::min(view_count, TextureSetObject::kMaxViews);
    sampler_count = std::min(sampler_count, TextureSetObject::kMaxViews);
  }
  uint64_t hash = base::Hash64(views, sizeof(void*) * view_count,
                               uint64_t(stage) << 40 ^ uint64_t(view_count) << 20 ^ sampler_count);
  hash = base::Hash64(samplers, sizeof(void*) * sampler_count, hash);
  std::vector<TextureSetObject*>& same = frame.set_index[hash];
  for (TextureSetObject* held : same) {
    bool equal = held->stage == stage && held->view_count == view_count &&
                 held->sampler_count == sampler_count;
    for (uint32_t i = 0; equal && i < view_count; i++) {
      equal = held->views[i] == reinterpret_cast<ViewObject*>(views[i]);
    }
    for (uint32_t i = 0; equal && i < sampler_count; i++) {
      equal = held->samplers[i] == reinterpret_cast<SamplerObject*>(samplers[i]);
    }
    if (equal) {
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
  *set = {};
  set->stage = stage;
  set->view_count = uint8_t(view_count);
  set->sampler_count = uint8_t(sampler_count);
  for (uint32_t i = 0; i < view_count; i++) {
    set->views[i] = reinterpret_cast<ViewObject*>(views[i]);
    set->swizzled_views |= set->views[i] && set->views[i]->swizzled;
  }
  for (uint32_t i = 0; i < sampler_count; i++) {
    set->samplers[i] = reinterpret_cast<SamplerObject*>(samplers[i]);
  }
  same.push_back(set);
  counts_.texture_sets++;
  return reinterpret_cast<TextureSet*>(set);
}

bool Backend::DescribeConstants(Buffer* buffer, const uint32_t ranges[4]) {
  BufferObject& o = Object(buffer);
  if (!o.memory) {
    return false;
  }
  std::copy(ranges, ranges + 4, o.ranges);
  return true;
}

// A block's bytes into the stage's registers the shader reads it at.
void Backend::UploadConstants(const ShaderObject* shader, int slot, const uint8_t* data,
                              uint32_t bytes) {
  if (!shader || !data) {
    return;
  }
  const int32_t base = shader->constants.base[slot];
  if (base < 0 || base >= 256) {
    return;
  }
  const uint32_t count = std::min({shader->constants.count[slot], (bytes + 15) / 16,
                                   uint32_t(256 - base)});
  if (!count) {
    return;
  }
  float(*shadow)[4] = shader->stage == ShaderStage::kVertex ? vertex_constants_ : pixel_constants_;
  // Only the registers from the first to the last that differ from what the
  // device holds (the shadow); none differing, no call. Most uploads repeat
  // the last one's bytes, so the whole block is compared first. Past the
  // bytes written, zeros (a partial last register).
  const uint32_t whole = std::min(bytes / 16, count);
  const uint32_t tail = std::min<uint32_t>(bytes - whole * 16, 16);
  float last_register[4] = {};
  if (whole < count) {
    std::memcpy(last_register, data + whole * 16, tail);
  }
  const auto source = [&](uint32_t r) -> const void* {
    return r < whole ? static_cast<const void*>(data + r * 16) : last_register;
  };
  if (std::memcmp(data, shadow[base], size_t(whole) * 16) == 0 &&
      (whole == count || std::memcmp(last_register, shadow[base + whole], 16) == 0)) {
    return;
  }
  uint32_t first = 0;
  while (std::memcmp(source(first), shadow[base + first], 16) == 0) {
    first++;
  }
  uint32_t last = count - 1;
  while (std::memcmp(source(last), shadow[base + last], 16) == 0) {
    last--;
  }
  const uint32_t changed = last - first + 1;
  for (uint32_t r = first; r <= last; r++) {
    std::memcpy(shadow[base + r], source(r), 16);
  }
  if (shader->stage == ShaderStage::kVertex) {
    device_->SetVertexShaderConstantF(UINT(base + first), shadow[base + first], changed);
  } else {
    device_->SetPixelShaderConstantF(UINT(base + first), shadow[base + first], changed);
  }
  counts_.constant_uploads++;
  counts_.constant_registers += changed;
}

void Backend::BindResources(Pipeline* pipeline, TextureSet* vertex, TextureSet* pixel,
                            Buffer* constants, const uint32_t offsets[4], const uint32_t sizes[4],
                            const uint8_t* const sources[4]) {
  PipelineObject& p = Object(pipeline);
  // Swizzled views drawn again where their images changed (own passes,
  // before the constants are set).
  RefreshSwizzles(vertex, pixel);
  BufferObject& c = Object(constants);
  for (int i = 0; i < 4; i++) {
    if (!c.ranges[i] || offsets[i] >= c.desc.size) {
      continue;
    }
    if (!(sources && sources[i]) && !c.memory) {
      continue;
    }
    const uint8_t* data = sources && sources[i] ? sources[i] : c.memory.get() + offsets[i];
    uint32_t bytes = sizes ? std::min(sizes[i], c.ranges[i]) : c.ranges[i];
    if (!(sources && sources[i])) {
      bytes = uint32_t(std::min<uint64_t>(bytes, c.desc.size - offsets[i]));
    }
    UploadConstants(p.vertex, i, data, bytes);
    if (!p.id_pixel) {
      UploadConstants(p.pixel, i, data, bytes);
    }
  }
  stage_sets_[0] = reinterpret_cast<const TextureSetObject*>(vertex);
  stage_sets_[1] = reinterpret_cast<const TextureSetObject*>(pixel);
  textures_dirty_ = true;
}

namespace {
struct BlockObject {
  std::vector<uint8_t> bytes;
};
}  // namespace

Block* Backend::CreateBlock(uint32_t size, const void* initial, bool) {
  if (!size || size > kMaxBlockSize) {
    return nullptr;
  }
  auto o = std::make_unique<BlockObject>();
  o->bytes.assign((size + 15) & ~15u, 0);
  if (initial) {
    std::memcpy(o->bytes.data(), initial, size);
  }
  return reinterpret_cast<Block*>(o.release());
}

void Backend::UpdateBlock(Block* block, const void* data, uint32_t size) {
  if (!block) {
    return;
  }
  BlockObject& o = *reinterpret_cast<BlockObject*>(block);
  std::fill(o.bytes.begin(), o.bytes.end(), 0);
  std::memcpy(o.bytes.data(), data, std::min<size_t>(size, o.bytes.size()));
}

void Backend::DestroyBlock(Block* block) { delete reinterpret_cast<BlockObject*>(block); }

void Backend::BindBlocks(Pipeline* pipeline, TextureSet* vertex, TextureSet* pixel,
                         Block* const blocks[4]) {
  PipelineObject& p = Object(pipeline);
  RefreshSwizzles(vertex, pixel);
  for (int i = 0; i < 4; i++) {
    const BlockObject* o = reinterpret_cast<const BlockObject*>(blocks[i]);
    if (!o) {
      continue;
    }
    UploadConstants(p.vertex, i, o->bytes.data(), uint32_t(o->bytes.size()));
    if (!p.id_pixel) {
      UploadConstants(p.pixel, i, o->bytes.data(), uint32_t(o->bytes.size()));
    }
  }
  stage_sets_[0] = reinterpret_cast<const TextureSetObject*>(vertex);
  stage_sets_[1] = reinterpret_cast<const TextureSetObject*>(pixel);
  textures_dirty_ = true;
}

// Passes.

IDirect3DSurface9* Backend::DummyTarget(const ImageObject& depth) {
  // The depth's size and samples (they must match).
  const uint32_t width = depth.desc.width, height = depth.desc.height;
  const uint32_t samples = std::max(depth.desc.samples, 1u);
  const uint64_t key = uint64_t(samples) << 48 | uint64_t(width) << 24 | height;
  ComPtr<IDirect3DSurface9>& held = dummy_targets_[key];
  if (!held && FAILED(device_->CreateRenderTarget(
                   width, height,
                   SamplesOf(null_format_, samples) == samples ? null_format_ : D3DFMT_X8R8G8B8,
                   SampleType(depth.desc), 0, FALSE, &held, nullptr))) {
    ITC_LOG_ERROR("D3D9: a {}x{} target for a depth-only pass couldn't be made", width, height);
    return nullptr;
  }
  return held.Get();
}

void Backend::ApplyTargets() {
  IDirect3DSurface9* color = back_buffer_.Get();
  IDirect3DSurface9* depth = nullptr;
  if (in_pass_) {
    depth = depth_image_ ? depth_image_->surface.Get() : nullptr;
    if (color_image_) {
      color = color_image_->surface.Get();
    } else if (depth_image_) {
      color = DummyTarget(*depth_image_);
    }
  }
  if (color && bound_color_ != color) {
    SetColorTarget(color);
  }
  if (color) {
    D3DSURFACE_DESC target{};
    color->GetDesc(&target);
    target_size_ = {target.Width, target.Height};
  }
  if (bound_depth_ != depth) {
    device_->SetDepthStencilSurface(depth);
    bound_depth_ = depth;
  }
  // SetRenderTarget puts the viewport and scissor at the whole target.
  ApplyViewportAndScissor();
}

// The wanted viewport within the target (D3D9 refuses one past it), and the
// position fix that maps the wanted one onto it with D3D9's pixel centers
// half a pixel off D3D10's: clip x' = x * (W / w) + (2 (X - x0) + W) / w - 1
// - 1 / w (times clip w), y alike with its sign flipped, for the wanted X, W
// and the given x0, w.
void Backend::ApplyViewportAndScissor() {
  const Viewport& d = wanted_viewport_;
  const float limit_x = target_size_.width ? float(target_size_.width) : d.x + d.width;
  const float limit_y = target_size_.height ? float(target_size_.height) : d.y + d.height;
  const float x0 = std::clamp(std::floor(d.x), 0.0f, std::max(limit_x - 1.0f, 0.0f));
  const float y0 = std::clamp(std::floor(d.y), 0.0f, std::max(limit_y - 1.0f, 0.0f));
  const float x1 = std::clamp(std::ceil(d.x + d.width), x0 + 1.0f, std::max(limit_x, x0 + 1.0f));
  const float y1 = std::clamp(std::ceil(d.y + d.height), y0 + 1.0f, std::max(limit_y, y0 + 1.0f));
  const float w = x1 - x0, h = y1 - y0;
  viewport_ = {DWORD(x0), DWORD(y0), DWORD(w), DWORD(h), d.min_depth, d.max_depth};
  SetDeviceViewport(viewport_);
  const float width = d.width > 0.0f ? d.width : w, height = d.height > 0.0f ? d.height : h;
  const float fix[4] = {width / w, height / h, (2.0f * (d.x - x0) + width) / w - 1.0f - 1.0f / w,
                        1.0f - (2.0f * (d.y - y0) + height) / h + 1.0f / h};
  if (std::memcmp(fix, position_fix_, sizeof(fix)) != 0) {
    std::memcpy(position_fix_, fix, sizeof(fix));
    device_->SetVertexShaderConstantF(255, position_fix_, 1);
  }
  RECT scissor = scissor_;
  if (target_size_.width) {
    scissor.left = std::clamp<LONG>(scissor.left, 0, LONG(target_size_.width));
    scissor.right = std::clamp<LONG>(scissor.right, scissor.left, LONG(target_size_.width));
    scissor.top = std::clamp<LONG>(scissor.top, 0, LONG(target_size_.height));
    scissor.bottom = std::clamp<LONG>(scissor.bottom, scissor.top, LONG(target_size_.height));
  }
  SetDeviceScissor(scissor);
}

void Backend::BeginPass(const PassTarget& color, const PassTarget& depth, const Rect& area) {
  EnterScene();
  color_image_ = color.image ? &Object(color.image) : nullptr;
  depth_image_ = depth.image ? &Object(depth.image) : nullptr;
  if (color_image_ && !color_image_->surface) {
    ITC_LOG_ERROR("D3D9: a pass into an image that isn't a target");
    color_image_ = nullptr;
  }
  in_pass_ = true;
  // The area's viewport and scissor until the renderer sets its own.
  wanted_viewport_ = {float(area.x), float(area.y), float(area.width), float(area.height), 0.0f,
                      1.0f};
  scissor_ = {area.x, area.y, LONG(area.x + int32_t(area.width)),
              LONG(area.y + int32_t(area.height))};
  ApplyTargets();
  if (color_image_ && color.load == LoadOp::kClear) {
    float value[4];
    for (int i = 0; i < 4; i++) {
      value[i] = color_image_->convert == Convert::kUintToFloat
                     ? float(color.clear_color[i])
                     : std::bit_cast<float>(color.clear_color[i]);
    }
    // D3DCOLOR holds 8 bits a channel: other values are drawn.
    bool exact = true;
    for (float v : value) {
      exact = exact && v >= 0.0f && v <= 1.0f && std::fabs(v * 255.0f - std::round(v * 255.0f)) < 1e-4f;
    }
    if (exact) {
      const D3DRECT rect{area.x, area.y, LONG(area.x + int32_t(area.width)),
                         LONG(area.y + int32_t(area.height))};
      device_->Clear(1, &rect, D3DCLEAR_TARGET, ToColor(value), 1.0f, 0);
    } else {
      BeginOwnPass(color_image_->surface.Get(), area, clear_.pixel.Get(), value, 1);
      DrawOwnTriangle();
      EndOwnPass();
    }
  }
  if (depth_image_ && depth.load == LoadOp::kClear && depth_image_->surface) {
    // All of the depth image, as D3D11's (the viewport limits a clear: the
    // whole target's for it).
    const D3DVIEWPORT9 whole{0, 0, depth_image_->desc.width, depth_image_->desc.height, 0.0f,
                             1.0f};
    SetDeviceViewport(whole);
    SetState(D3DRS_SCISSORTESTENABLE, FALSE);
    device_->Clear(0, nullptr, D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, 0, depth.clear_depth,
                   depth.clear_stencil);
    SetState(D3DRS_SCISSORTESTENABLE, TRUE);
    ApplyViewportAndScissor();
  }
  if (color_image_) Written(*color_image_);
  if (depth_image_) Written(*depth_image_);
  textures_dirty_ = true;
}

void Backend::EndPass() {
  in_pass_ = false;
  color_image_ = depth_image_ = nullptr;
  // Unbound, so they can be sampled.
  ApplyTargets();
  textures_dirty_ = true;
}

void Backend::SetViewport(const Viewport& v) {
  wanted_viewport_ = v;
  ApplyViewportAndScissor();
}

void Backend::SetScissor(const Rect& r) {
  scissor_ = {r.x, r.y, LONG(r.x + int32_t(r.width)), LONG(r.y + int32_t(r.height))};
  ApplyViewportAndScissor();
}

void Backend::SetDepthBias(float constant, float slope) {
  bias_constant_ = constant;
  bias_slope_ = slope;
}

void Backend::SetBlendConstants(const float constants[4]) {
  std::copy(constants, constants + 4, blend_constants_);
}

void Backend::BindPipeline(Pipeline* pipeline) {
  PipelineObject* p = &Object(pipeline);
  if (p != pipeline_) {
    pipeline_ = p;
    pipeline_dirty_ = streams_dirty_ = textures_dirty_ = true;
  }
}

void Backend::BindVertexBuffers(Buffer* buffer, uint32_t count, const uint64_t* offsets) {
  vertex_buffer_ = &Object(buffer);
  vertex_buffer_count_ = std::min<uint32_t>(count, 15);
  std::copy(offsets, offsets + vertex_buffer_count_, vertex_offsets_);
  streams_dirty_ = true;
}

void Backend::BindIndexBuffer(Buffer* buffer, uint64_t offset, bool index_32bit) {
  index_buffer_ = &Object(buffer);
  index_offset_ = offset;
  index_32bit_ = index_32bit;
}

// The pixel stage's textures: each view's image (its swizzled copy) on the
// stage of its binding, with its sampler's states.
void Backend::ApplyTextureSet(const TextureSetObject* set, bool vertex_stage,
                              const ShaderObject* shader) {
  if (vertex_stage) {
    if (set && set->view_count) {
      WarnOnce("a vertex shader's textures (no vertex texture fetch): not bound");
    }
    return;
  }
  const uint32_t count = set ? set->view_count : 0;
  for (uint32_t i = 0; i < 16; i++) {
    IDirect3DBaseTexture9* texture = nullptr;
    if (i < count && set->views[i]) {
      ImageObject* image = set->views[i]->Bound();
      // An image drawn into now isn't sampled (undefined in D3D9).
      const bool target = image->surface && (image->surface.Get() == bound_color_ ||
                                             image->surface.Get() == bound_depth_);
      texture = target ? nullptr : image->base;
      if (bool& drawn = image->shared ? image->shared->drawn : image->drawn; !drawn) {
        drawn = true;
        native::g_frame_costs.images_first_drawn++;
      }
      if (!texture && !target && !device_lost_) {
        WarnOnce(std::format("an image of format {} can't be sampled", int(image->desc.format)));
      }
      const SamplerObject* sampler = i < set->sampler_count ? set->samplers[i] : nullptr;
      if (sampler) {
        for (DWORD s = D3DSAMP_ADDRESSU; s <= D3DSAMP_MAXANISOTROPY; s++) {
          DWORD value = sampler->states[s];
          // Formats the GPU can't filter (FP32 on SM3 parts, INTZ): point.
          if ((s == D3DSAMP_MAGFILTER || s == D3DSAMP_MINFILTER || s == D3DSAMP_MIPFILTER) &&
              value != D3DTEXF_NONE && value != D3DTEXF_POINT && !image->filterable) {
            value = D3DTEXF_POINT;
          }
          SetSamplerState(i, D3DSAMPLERSTATETYPE(s), value);
        }
      }
    } else if (i >= count && textures_[i] == nullptr) {
      continue;
    }
    SetTexture(i, texture);
  }
  SetTextureSizes(shader, set);
}

// Post's and the UI's texture_sizes[]: each bound texture's width and height.
void Backend::SetTextureSizes(const ShaderObject* shader, const TextureSetObject* set) {
  if (!shader || shader->constants.texture_sizes < 0 || !set) {
    return;
  }
  const uint32_t count = std::min<uint32_t>(shader->constants.texture_size_count, 16);
  float sizes[16][4] = {};
  for (uint32_t i = 0; i < count; i++) {
    sizes[i][0] = sizes[i][1] = 1.0f;
    if (i < set->view_count && set->views[i]) {
      const ImageObject* image = set->views[i]->Bound();
      sizes[i][0] = float(image->desc.width);
      sizes[i][1] = float(image->desc.height);
    }
  }
  const uint32_t base = uint32_t(shader->constants.texture_sizes);
  if (!count || std::memcmp(pixel_constants_[base], sizes, size_t(count) * 16) == 0) {
    return;
  }
  std::memcpy(pixel_constants_[base], sizes, size_t(count) * 16);
  device_->SetPixelShaderConstantF(base, &sizes[0][0], count);
}

bool Backend::FlushDraw() {
  PipelineObject* p = pipeline_;
  if (!p) {
    return false;
  }
  const bool timed = debug::SlowFrames_On();
  if (pipeline_dirty_) {
    const uint64_t start = timed ? __rdtsc() : 0;
    IDirect3DVertexShader9* vs = p->vertex->vertex.Get();
    if (bound_vertex_shader_ != vs) {
      device_->SetVertexShader(vs);
      bound_vertex_shader_ = vs;
    }
    IDirect3DPixelShader9* ps = p->id_pixel ? p->id_pixel.Get()
                                : p->pixel  ? p->pixel->pixel.Get()
                                            : clear_.pixel.Get();  // depth only: no color written
    if (bound_pixel_shader_ != ps) {
      device_->SetPixelShader(ps);
      bound_pixel_shader_ = ps;
    }
    if (bound_declaration_ != p->declaration.Get()) {
      device_->SetVertexDeclaration(p->declaration.Get());
      bound_declaration_ = p->declaration.Get();
    }
    for (const auto& [state, value] : p->states) {
      SetState(state, value);
    }
    pipeline_dirty_ = false;
    if (timed) {
      native::FrameCosts& c = native::g_frame_costs;
      const uint64_t ticks = __rdtsc() - start;
      c.bind_ticks += ticks;
      c.worst_bind_ticks = std::max(c.worst_bind_ticks, ticks);
    }
  }
  if (!p->pixel && !p->id_pixel) {
    SetState(D3DRS_COLORWRITEENABLE, 0);
  }
  // The blend factor (its color the constant's alpha where a color factor
  // reads the constant's alpha, as D3D11's) and depth bias, per draw.
  if (p->desc.blend_enable) {
    float factor[4] = {blend_constants_[0], blend_constants_[1], blend_constants_[2],
                       blend_constants_[3]};
    auto alpha_constant = [](uint32_t f) {
      return BlendFactor(f) == BlendFactor::kConstantAlpha ||
             BlendFactor(f) == BlendFactor::kOneMinusConstantAlpha;
    };
    if (alpha_constant(p->desc.src_color) || alpha_constant(p->desc.dst_color)) {
      factor[0] = factor[1] = factor[2] = factor[3];
    }
    SetState(D3DRS_BLENDFACTOR, ToColor(factor));
  }
  // D3D9's bias is in depth units (D3D11's in the format's least step:
  // 1/2^24 for D24).
  SetState(D3DRS_DEPTHBIAS, FloatBits(bias_constant_ / 16777216.0f));
  SetState(D3DRS_SLOPESCALEDEPTHBIAS, FloatBits(bias_slope_));
  if (p->id_pixel) {
    SetDrawIdConstant();
  }
  if (streams_dirty_) {
    const uint64_t start = timed ? __rdtsc() : 0;
    const UINT shift = p->instanced ? 1 : 0;
    if (p->instanced) {
      SetStream(0, corner_indices_.Get(), 0, 4);
    }
    for (uint32_t b = 0; b < vertex_buffer_count_ && vertex_buffer_; b++) {
      IDirect3DVertexBuffer9* buffer = VertexBufferOf(*vertex_buffer_);
      if (!buffer) {
        return false;
      }
      SetStream(b + shift, buffer, UINT(vertex_offsets_[b]), p->strides[b]);
    }
    streams_dirty_ = false;
    if (timed) {
      native::g_frame_costs.stream_ticks += __rdtsc() - start;
    }
  }
  if (textures_dirty_) {
    const uint64_t start = timed ? __rdtsc() : 0;
    ApplyTextureSet(stage_sets_[0], true, p->vertex);
    ApplyTextureSet(stage_sets_[1], false, p->pixel);
    textures_dirty_ = false;
    if (timed) {
      native::g_frame_costs.texture_set_ticks += __rdtsc() - start;
    }
  }
  return true;
}

namespace {
UINT Primitives(D3DPRIMITIVETYPE type, uint32_t vertices) {
  switch (type) {
    case D3DPT_POINTLIST: return vertices;
    case D3DPT_LINELIST: return vertices / 2;
    case D3DPT_LINESTRIP: return vertices > 0 ? vertices - 1 : 0;
    case D3DPT_TRIANGLELIST: return vertices / 3;
    case D3DPT_TRIANGLESTRIP: case D3DPT_TRIANGLEFAN: return vertices > 2 ? vertices - 2 : 0;
    default: return 0;
  }
}
}  // namespace

void Backend::Draw(uint32_t vertices, uint32_t instances, uint32_t first_vertex,
                   uint32_t first_instance) {
  if (!pipeline_ || pipeline_->culls_all || !FlushDraw()) {
    return;
  }
  const UINT primitives = Primitives(pipeline_->primitive, vertices);
  if (!primitives || !instances) {
    return;
  }
  counts_.draws++;
  if (!pipeline_->instanced) {
    if (instances > 1) {
      WarnOnce("instances without per-instance data: drawn once");
    }
    device_->DrawPrimitive(pipeline_->primitive, first_vertex, primitives);
    return;
  }
  // Instanced: indexed (D3D9 instances only those), the corner indices
  // stream 0, the per-instance bindings from their first instance.
  if (first_vertex + vertices > kCornerIndices) {
    WarnOnce("an instanced draw of more vertices than the backend's indices: not drawn");
    return;
  }
  for (uint32_t b = 0; b < vertex_buffer_count_ && vertex_buffer_; b++) {
    if (pipeline_->per_instance[b]) {
      SetStream(b + 1, VertexBufferOf(*vertex_buffer_),
                               UINT(vertex_offsets_[b] + uint64_t(first_instance) *
                                                             pipeline_->strides[b]),
                               pipeline_->strides[b]);
      device_->SetStreamSourceFreq(b + 1, D3DSTREAMSOURCE_INSTANCEDATA | 1u);
    }
  }
  device_->SetStreamSourceFreq(0, D3DSTREAMSOURCE_INDEXEDDATA | instances);
  SetIndexBuffer(corner_index_buffer_.Get());
  device_->DrawIndexedPrimitive(pipeline_->primitive, 0, 0, kCornerIndices, first_vertex,
                                primitives);
  for (UINT s = 0; s <= vertex_buffer_count_; s++) {
    device_->SetStreamSourceFreq(s, 1);
  }
  streams_dirty_ = true;
}

// --log_slow_frames: a draw call's time (frame_costs.h).
void Backend::CountDraw(uint64_t ticks) {
  native::FrameCosts& c = native::g_frame_costs;
  c.draws++;
  c.draw_ticks += ticks;
  bool first = false;
  for (ShaderObject* shader : {pipeline_->vertex, pipeline_->pixel}) {
    if (shader && !shader->drawn) {
      shader->drawn = first = true;
    }
  }
  if (first) {
    c.new_shader_draws++;
    c.new_shader_ticks += ticks;
  } else {
    c.worst_draw_ticks = std::max(c.worst_draw_ticks, ticks);
  }
}

void Backend::DrawIndexed(uint32_t indices, uint32_t instances, uint32_t first_index,
                          int32_t base_vertex, uint32_t first_instance) {
  if (!pipeline_ || pipeline_->culls_all || !index_buffer_ || !FlushDraw()) {
    return;
  }
  const UINT primitives = Primitives(pipeline_->primitive, indices);
  if (!primitives) {
    return;
  }
  if (instances > 1 || pipeline_->instanced) {
    WarnOnce("an instanced indexed draw (none expected): drawn once, not instanced");
  }
  IDirect3DIndexBuffer9* buffer = IndexBufferOf(*index_buffer_, index_32bit_);
  if (!buffer) {
    return;
  }
  SetIndexBuffer(buffer);
  // No index buffer offset in D3D9: it's in the first index.
  const UINT start = UINT(first_index + index_offset_ / (index_32bit_ ? 4 : 2));
  // The vertices the indices may reach (the stream's, from the base vertex).
  UINT vertices = 1;
  if (vertex_buffer_ && pipeline_->strides[0]) {
    const int64_t count = int64_t((vertex_buffer_->desc.size - vertex_offsets_[0]) /
                                  pipeline_->strides[0]) -
                          base_vertex;
    vertices = UINT(std::max<int64_t>(count, 1));
  }
  counts_.draws++;
  const uint64_t began = debug::SlowFrames_On() ? __rdtsc() : 0;
  device_->DrawIndexedPrimitive(pipeline_->primitive, base_vertex, 0, vertices, start, primitives);
  if (began) {
    CountDraw(__rdtsc() - began);
  }
}

// Clears and copies in the frame (outside passes).

void Backend::ClearColor(Image* image, const uint32_t bits[4]) {
  ImageObject& o = Object(image);
  if (!o.surface || o.depth) {
    WarnOnce("a color clear of an image that isn't a color target: not done");
    return;
  }
  float value[4];
  for (int i = 0; i < 4; i++) {
    value[i] = o.convert == Convert::kUintToFloat ? float(bits[i]) : std::bit_cast<float>(bits[i]);
  }
  const Rect all{0, 0, o.desc.width, o.desc.height};
  EnterScene();
  BeginOwnPass(o.surface.Get(), all, clear_.pixel.Get(), value, 1);
  DrawOwnTriangle();
  EndOwnPass();
  Written(o);
}

void Backend::ClearDepthStencil(Image* image, float depth, uint32_t stencil, bool clear_depth,
                                bool clear_stencil) {
  ImageObject& o = Object(image);
  if (!o.depth || !o.surface || !(clear_depth || clear_stencil)) {
    return;
  }
  IDirect3DSurface9* color = DummyTarget(o);
  if (!color) {
    return;
  }
  SetColorTarget(color);
  device_->SetDepthStencilSurface(o.surface.Get());
  bound_depth_ = o.surface.Get();
  SetState(D3DRS_SCISSORTESTENABLE, FALSE);
  device_->Clear(0, nullptr, (clear_depth ? D3DCLEAR_ZBUFFER : 0) |
                                 (clear_stencil ? D3DCLEAR_STENCIL : 0),
                 0, depth, stencil);
  SetState(D3DRS_SCISSORTESTENABLE, TRUE);
  ApplyTargets();
  Written(o);
}

// A level's texels copied on the CPU between managed images of the same D3D9
// format (the layer arrays' copies from the texture cache's images).
bool Backend::CpuCopyLevel(ImageObject& from, uint32_t, ImageObject& to, uint32_t, uint32_t level,
                           uint32_t width, uint32_t height) {
  if (!from.texture || !to.texture || from.target || to.target || from.format != to.format) {
    return false;
  }
  D3DLOCKED_RECT in{}, out{};
  if (FAILED(from.texture->LockRect(level, &in, nullptr, D3DLOCK_READONLY))) {
    return false;
  }
  if (FAILED(to.texture->LockRect(level, &out, nullptr, 0))) {
    from.texture->UnlockRect(level);
    return false;
  }
  const uint32_t bytes = D3dTexelBytes(from.format);
  const uint32_t rows = IsDxt(from.format) ? (height + 3) / 4 : height;
  const uint32_t row_bytes = IsDxt(from.format) ? (width + 3) / 4 * bytes : width * bytes;
  for (uint32_t y = 0; y < rows; y++) {
    std::memcpy(static_cast<uint8_t*>(out.pBits) + size_t(y) * out.Pitch,
                static_cast<const uint8_t*>(in.pBits) + size_t(y) * in.Pitch, row_bytes);
  }
  to.texture->UnlockRect(level);
  from.texture->UnlockRect(level);
  return true;
}

void Backend::CopyImage(Image* source, Image* dest, uint32_t width, uint32_t height) {
  ImageObject& from = Object(source);
  ImageObject& to = Object(dest);
  if (from.depth || to.depth) {
    WarnOnce("a depth image copy (D3D9 can't copy depth): not done");
    return;
  }
  const RECT rect{0, 0, LONG(width), LONG(height)};
  // (StretchRect averages a multisampled source's samples; it doesn't write
  // into a multisampled dest from one with other samples.)
  if (from.surface && to.surface && from.format == to.format &&
      (to.desc.samples <= 1 || to.desc.samples == from.desc.samples)) {
    LeaveScene();
    device_->StretchRect(from.surface.Get(), &rect, to.surface.Get(), &rect, D3DTEXF_NONE);
  } else if (to.surface && (from.texture || from.desc.samples > 1)) {
    DrawCopy(from, {0, 0, width, height}, to.surface.Get(), {to.desc.width, to.desc.height},
             {0, 0, width, height}, false);
  } else if (!CpuCopyLevel(from, 0, to, 0, 0, width, height)) {
    WarnOnce(std::format("a copy between images of formats {:08X} and {:08X} (target {} and {}): "
                         "not done",
                         uint32_t(from.format), uint32_t(to.format), from.target, to.target));
    return;
  }
  Written(to);
}

void Backend::CopyImageLayer(Image* source, uint32_t source_layer, Image* dest,
                             uint32_t dest_layer, uint32_t levels) {
  ImageObject& from = Object(source);
  ImageObject& to = Object(dest);
  if (source_layer > 0 || dest_layer > 0) {
    WarnOnce("a copy of an array layer past the first (no texture arrays): not done");
    return;
  }
  for (uint32_t level = 0; level < levels; level++) {
    const uint32_t width = std::max(from.desc.width >> level, 1u);
    const uint32_t height = std::max(from.desc.height >> level, 1u);
    if (CpuCopyLevel(from, 0, to, 0, level, width, height)) {
      continue;
    }
    ComPtr<IDirect3DSurface9> hold_from, hold_to;
    IDirect3DSurface9* f = from.target ? LevelSurface(from, level, hold_from) : nullptr;
    IDirect3DSurface9* t = to.target ? LevelSurface(to, level, hold_to) : nullptr;
    if (f && t && from.format == to.format) {
      LeaveScene();
      device_->StretchRect(f, nullptr, t, nullptr, D3DTEXF_NONE);
    } else if (t && level == 0 && from.texture) {
      DrawCopy(from, {0, 0, width, height}, t, {width, height}, {0, 0, width, height}, false);
    } else {
      WarnOnce(std::format("a layer copy between {:08X} and {:08X} (target {} and {}): not done",
                           uint32_t(from.format), uint32_t(to.format), from.target, to.target));
      return;
    }
  }
  Written(to);
}

void Backend::BlitImage(Image* source, const Rect& from, Image* dest, const Rect& to,
                        Filter filter) {
  ImageObject& s = Object(source);
  ImageObject& d = Object(dest);
  if (!d.surface || !(s.texture || s.desc.samples > 1)) {
    WarnOnce("a blit from an image that can't be sampled or into one that isn't a target");
    return;
  }
  DrawCopy(s, from, d.surface.Get(), {d.desc.width, d.desc.height}, to,
           filter == Filter::kLinear);
  Written(d);
}

void Backend::ResolveImage(Image* source, Image* dest, uint32_t width, uint32_t height) {
  // A StretchRect, which averages the samples.
  CopyImage(source, dest, width, height);
}

void Backend::CopyBufferToImage(Buffer* buffer, Image* image, const ImageUpload* regions,
                                uint32_t count) {
  UploadImage(buffer, image, regions, count);
}

// Read back at once (GetRenderTargetData waits for the GPU): the frame dump.
void Backend::CopyImageToBuffer(Image* image, Buffer* buffer, uint64_t offset, uint32_t width,
                                uint32_t height) {
  ImageObject& o = Object(image);
  BufferObject& b = Object(buffer);
  if (!b.memory || o.desc.type != ImageType::k2D) {
    return;
  }
  // A depth image through a draw of its depth into R32F (made and freed
  // as any image, so images_ doesn't keep it after).
  auto destroy = [this](ImageObject* copy) { DestroyImage(reinterpret_cast<Image*>(copy)); };
  std::unique_ptr<ImageObject, decltype(destroy)> depth_copy(nullptr, destroy);
  ImageObject* read = &o;
  if (o.depth) {
    if (!o.texture) {
      WarnOnce("a depth image read back without INTZ: not done");
      return;
    }
    ImageDesc desc;
    desc.format = Format::kR32Float;
    desc.width = o.desc.width;
    desc.height = o.desc.height;
    desc.usage = kImageColorTarget;
    depth_copy.reset(reinterpret_cast<ImageObject*>(CreateImage(desc)));
    if (!depth_copy) {
      return;
    }
    ResolveDraw draw;
    draw.source = image;
    draw.dest = reinterpret_cast<Image*>(depth_copy.get());
    draw.area = {0, 0, width, height};
    DrawResolve(draw);
    read = depth_copy.get();
  }
  ComPtr<IDirect3DSurface9> staging;
  D3DLOCKED_RECT locked{};
  ComPtr<IDirect3DSurface9> level0;
  if (read->desc.samples > 1 && !Readable(*read)) {
    return;
  }
  IDirect3DSurface9* const surface =
      read->desc.samples > 1 ? read->resolved_surface.Get() : read->surface.Get();
  if (surface) {
    LeaveScene();
    if (FAILED(device_->CreateOffscreenPlainSurface(read->desc.width, read->desc.height,
                                                    read->format, D3DPOOL_SYSTEMMEM, &staging,
                                                    nullptr)) ||
        FAILED(device_->GetRenderTargetData(surface, staging.Get())) ||
        FAILED(staging->LockRect(&locked, nullptr, D3DLOCK_READONLY))) {
      WarnOnce(std::format("a read back of format {:08X} failed", uint32_t(read->format)));
      return;
    }
  } else if (read->texture && SUCCEEDED(read->texture->GetSurfaceLevel(0, &level0)) &&
             SUCCEEDED(level0->LockRect(&locked, nullptr, D3DLOCK_READONLY))) {
    staging = level0;
  } else {
    return;
  }
  const Format format = o.depth ? Format::kR32Float : o.desc.format;
  const uint32_t out_bytes = TexelBytes(format);
  uint8_t* out = b.memory.get() + offset;
  const Convert convert = read->convert;
  for (uint32_t y = 0; y < height; y++) {
    const uint8_t* row = static_cast<const uint8_t*>(locked.pBits) + size_t(y) * locked.Pitch;
    uint8_t* to = out + size_t(y) * width * out_bytes;
    if (convert == Convert::kNone) {
      std::memcpy(to, row, size_t(width) * out_bytes);
      continue;
    }
    for (uint32_t x = 0; x < width; x++) {
      if (convert == Convert::kRgbaToBgra) {
        to[4 * x + 0] = row[4 * x + 2];
        to[4 * x + 1] = row[4 * x + 1];
        to[4 * x + 2] = row[4 * x + 0];
        to[4 * x + 3] = row[4 * x + 3];
      } else if (convert == Convert::kUintToFloat) {
        float f;
        std::memcpy(&f, row + 4 * x, 4);
        const uint32_t v = uint32_t(std::max(f, 0.0f));
        std::memcpy(to + 4 * x, &v, 4);
      } else {
        WarnOnce(std::format("a read back of format {} kept converted ({}): not converted back",
                             int(o.desc.format), int(convert)));
        staging->UnlockRect();
        return;
      }
    }
  }
  staging->UnlockRect();
}

// Views: D3D9's have no swizzle; a swizzled one is a copy of its image
// through it (as D3D11's), drawn again when the image changes.
View* Backend::CreateView(Image* image, const ViewDesc& desc) {
  auto object = std::make_unique<ViewObject>();
  ViewObject& v = *object;
  ImageObject& o = Object(image);
  v.image = &o;
  v.desc = desc;
  // The plain view where the swizzle differs only in components the format
  // doesn't have (the D3D11 backend's rule).
  bool identity = true;
  for (uint32_t i = 0; i < Components(o.desc.format); i++) {
    identity = identity && desc.swizzle[i] == Swizzle(i);
  }
  if (!identity) {
    if (o.desc.type != ImageType::k2D && o.desc.type != ImageType::k2DArray) {
      WarnOnce(std::format("a swizzled view of a type {} image: not swizzled", int(o.desc.type)));
    } else if (!o.texture) {
      WarnOnce("a swizzled view of an image that can't be sampled: not swizzled");
    } else {
      ImageDesc copy = o.desc;
      copy.type = ImageType::k2D;
      copy.layers = 1;
      copy.samples = 1;
      copy.format = o.depth ? Format::kR32G32B32A32Float
                    : (IsCompressed(o.desc.format) || o.format == D3DFMT_A8R8G8B8)
                        ? Format::kR8G8B8A8Unorm
                        : o.desc.format;
      copy.usage = kImageSampled | kImageColorTarget;
      Image* made = CreateImage(copy);
      if (made) {
        v.copy.reset(&Object(made));
        v.swizzled = true;
      }
    }
  }
  return reinterpret_cast<View*>(object.release());
}

void Backend::DestroyView(View* view) {
  if (view) {
    ViewObject* v = reinterpret_cast<ViewObject*>(view);
    if (v->copy) {
      DestroyImage(reinterpret_cast<Image*>(v->copy.release()));
    }
    delete v;
  }
}

void Backend::RefreshSwizzles(TextureSet* vertex, TextureSet* pixel) {
  for (TextureSet* set : {vertex, pixel}) {
    const TextureSetObject* held = reinterpret_cast<const TextureSetObject*>(set);
    if (!held || !held->swizzled_views) {
      continue;
    }
    for (uint32_t i = 0; i < held->view_count; i++) {
      ViewObject* view = held->views[i];
      if (view && view->swizzled && view->copied != view->image->generation) {
        RefreshSwizzle(*view);
      }
    }
  }
}

void Backend::RefreshSwizzle(ViewObject& v) {
  native::ScopedCost cost(native::g_frame_costs.swizzle_ns);
  native::g_frame_costs.swizzles++;
  ImageObject& from = *v.image;
  ImageObject& to = *v.copy;
  float constants[8] = {};
  for (int i = 0; i < 4; i++) {
    constants[i] = float(int(v.desc.swizzle[i]));  // kR..kA 0-3, kZero 4, kOne 5
  }
  for (uint32_t level = 0; level < std::max(to.desc.levels, 1u); level++) {
    ComPtr<IDirect3DSurface9> hold;
    IDirect3DSurface9* target = LevelSurface(to, level, hold);
    if (!target) {
      continue;
    }
    const uint32_t width = std::max(to.desc.width >> level, 1u);
    const uint32_t height = std::max(to.desc.height >> level, 1u);
    constants[4] = float(level);
    constants[6] = float(width);
    constants[7] = float(height);
    BeginOwnPass(target, {0, 0, width, height}, swizzle_.pixel.Get(), constants, 2);
    SetOwnSampler(0, from.base, false);
    SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_POINT);
    SetSamplerState(0, D3DSAMP_MAXMIPLEVEL, 0);
    DrawOwnTriangle();
    EndOwnPass();
  }
  v.copied = from.generation;
  Written(to);
  counts_.swizzle_refreshes++;
}

// The backend's own passes.

void Backend::BeginOwnPass(IDirect3DSurface9* target, const Rect& area,
                           IDirect3DPixelShader9* pixel, const float* constants, uint32_t count) {
  EnterScene();
  if (bound_color_ != target) {
    SetColorTarget(target);
  }
  if (bound_depth_ != nullptr) {
    device_->SetDepthStencilSurface(nullptr);
    bound_depth_ = nullptr;
  }
  const D3DVIEWPORT9 viewport{DWORD(std::max(area.x, 0)), DWORD(std::max(area.y, 0)),
                              DWORD(area.width), DWORD(area.height), 0.0f, 1.0f};
  const RECT scissor{area.x, area.y, LONG(area.x + int32_t(area.width)),
                     LONG(area.y + int32_t(area.height))};
  SetDeviceViewport(viewport);
  SetDeviceScissor(scissor);
  SetState(D3DRS_ZENABLE, D3DZB_FALSE);
  SetState(D3DRS_ZWRITEENABLE, FALSE);
  SetState(D3DRS_ALPHABLENDENABLE, FALSE);
  SetState(D3DRS_CULLMODE, D3DCULL_NONE);
  SetState(D3DRS_COLORWRITEENABLE, 0xF);
  SetState(D3DRS_DEPTHBIAS, 0);
  SetState(D3DRS_SLOPESCALEDEPTHBIAS, 0);
  if (bound_vertex_shader_ != fullscreen_vertex_.Get()) {
    device_->SetVertexShader(fullscreen_vertex_.Get());
    bound_vertex_shader_ = fullscreen_vertex_.Get();
  }
  if (bound_pixel_shader_ != pixel) {
    device_->SetPixelShader(pixel);
    bound_pixel_shader_ = pixel;
  }
  if (bound_declaration_ != fullscreen_declaration_.Get()) {
    device_->SetVertexDeclaration(fullscreen_declaration_.Get());
    bound_declaration_ = fullscreen_declaration_.Get();
  }
  SetStream(0, fullscreen_indices_.Get(), 0, 4);
  device_->SetStreamSourceFreq(0, 1);
  if (count) {
    device_->SetPixelShaderConstantF(0, constants, count);
    own_constants_used_ = std::max(own_constants_used_, count);
  }
  pipeline_dirty_ = streams_dirty_ = textures_dirty_ = true;
}

void Backend::DrawOwnTriangle() {
  device_->DrawPrimitive(D3DPT_TRIANGLELIST, 0, 1);
  counts_.own_draws++;
}

void Backend::EndOwnPass() {
  // The renderer's targets, viewport and constants again.
  ApplyTargets();
  if (own_constants_used_) {
    device_->SetPixelShaderConstantF(0, pixel_constants_[0], own_constants_used_);
    own_constants_used_ = 0;
  }
  pipeline_dirty_ = streams_dirty_ = textures_dirty_ = true;
}

void Backend::SetOwnSampler(DWORD stage, IDirect3DBaseTexture9* texture, bool linear) {
  SetTexture(stage, texture);
  const DWORD filter = linear ? D3DTEXF_LINEAR : D3DTEXF_POINT;
  SetSamplerState(stage, D3DSAMP_MAGFILTER, filter);
  SetSamplerState(stage, D3DSAMP_MINFILTER, filter);
  SetSamplerState(stage, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
  SetSamplerState(stage, D3DSAMP_MAXMIPLEVEL, 0);
  SetSamplerState(stage, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
  SetSamplerState(stage, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
  SetSamplerState(stage, D3DSAMP_MIPMAPLODBIAS, 0);
}

bool Backend::DrawCopy(ImageObject& source, const Rect& from, IDirect3DSurface9* dest,
                       Extent2D dest_size, const Rect& to, bool linear) {
  IDirect3DBaseTexture9* const texture = dest ? Readable(source) : nullptr;
  if (!texture) {
    return false;
  }
  (void)dest_size;
  const float constants[8] = {float(to.x), float(to.y), float(to.width), float(to.height),
                              float(from.x) / float(source.desc.width),
                              float(from.y) / float(source.desc.height),
                              float(from.width) / float(source.desc.width),
                              float(from.height) / float(source.desc.height)};
  BeginOwnPass(dest, to, blit_.pixel.Get(), constants, 2);
  SetOwnSampler(0, texture, linear && source.filterable);
  DrawOwnTriangle();
  EndOwnPass();
  return true;
}

bool Backend::DrawResolve(const ResolveDraw& draw) {
  ImageObject& source = Object(draw.source);
  ImageObject& dest = Object(draw.dest);
  // A multisampled target copied as it is: straight into the destination.
  if (source.desc.samples > 1 && !source.depth && source.surface && dest.surface &&
      dest.desc.samples <= 1 && source.format == dest.format && source.convert == dest.convert &&
      draw.scale == 1.0f && !draw.swap_red_blue && !draw.clamp_unit) {
    const Rect& a = draw.area;
    const RECT to{a.x, a.y, LONG(a.x + int32_t(a.width)), LONG(a.y + int32_t(a.height))};
    const RECT from{to.left + draw.offset[0], to.top + draw.offset[1], to.right + draw.offset[0],
                    to.bottom + draw.offset[1]};
    LeaveScene();
    if (SUCCEEDED(device_->StretchRect(source.surface.Get(), &from, dest.surface.Get(), &to,
                                       D3DTEXF_NONE))) {
      Written(dest);
      return true;
    }
  }
  IDirect3DBaseTexture9* const texture = dest.surface && !dest.depth ? Readable(source) : nullptr;
  if (!texture) {
    WarnOnce(std::format("a resolve from format {} (sampled: {}) into format {}: not drawn",
                         int(source.desc.format), texture != nullptr, int(dest.desc.format)));
    return false;
  }
  const float constants[8] = {float(draw.offset[0]),
                              float(draw.offset[1]),
                              1.0f,  // (averaged already)
                              draw.scale,
                              draw.swap_red_blue ? 1.0f : 0.0f,
                              draw.clamp_unit ? 1.0f : 0.0f,
                              float(source.desc.width),
                              float(source.desc.height)};
  BeginOwnPass(dest.surface.Get(), draw.area, resolve_.pixel.Get(), constants, 2);
  SetOwnSampler(0, texture, false);
  DrawOwnTriangle();
  EndOwnPass();
  Written(dest);
  return true;
}

bool Backend::DrawMovie(Image* const planes[3], Image* target_image, const Rect& area) {
  ImageObject& target = Object(target_image);
  if (!target.surface) {
    return false;
  }
  const float constants[4] = {float(area.x), float(area.y), float(area.width),
                              float(area.height)};
  BeginOwnPass(target.surface.Get(), area, movie_.pixel.Get(), constants, 1);
  for (DWORD i = 0; i < 3; i++) {
    SetOwnSampler(i, Object(planes[i]).base, true);
  }
  DrawOwnTriangle();
  EndOwnPass();
  Written(target);
  return true;
}

// The gamma pass: the frame copied aside (StretchRect), then drawn back
// through the table (D3D9 has no compute shaders to do it in place).
bool Backend::ApplyGamma(Image* image, Extent2D size, const uint16_t table[256]) {
  ImageObject& o = Object(image);
  if (!o.surface) {
    return false;
  }
  if (!gamma_table_) {
    if (!Support(D3DFMT_R32F).texture ||
        FAILED(device_->CreateTexture(256, 1, 1, 0, D3DFMT_R32F, D3DPOOL_MANAGED, &gamma_table_,
                                      nullptr))) {
      ITC_LOG_ERROR("D3D9: --xbox_gamma needs R32F textures, which this GPU lacks");
      return false;
    }
    D3DLOCKED_RECT locked{};
    if (FAILED(gamma_table_->LockRect(0, &locked, nullptr, 0))) {
      return false;
    }
    float* values = static_cast<float*>(locked.pBits);
    for (int i = 0; i < 256; i++) {
      values[i] = float(table[i]);
    }
    gamma_table_->UnlockRect(0);
  }
  if (!gamma_source_ || gamma_source_->desc.width != o.desc.width ||
      gamma_source_->desc.height != o.desc.height || gamma_source_->format != o.format) {
    ImageDesc desc = o.desc;
    desc.usage = kImageSampled | kImageColorTarget;
    DestroyImage(reinterpret_cast<Image*>(gamma_source_.release()));
    gamma_source_.reset(reinterpret_cast<ImageObject*>(CreateImage(desc)));
    if (!gamma_source_) {
      return false;
    }
  }
  const RECT rect{0, 0, LONG(size.width), LONG(size.height)};
  LeaveScene();
  device_->StretchRect(o.surface.Get(), &rect, gamma_source_->surface.Get(), &rect, D3DTEXF_NONE);
  const float constants[4] = {float(o.desc.width), float(o.desc.height), 0.0f, 0.0f};
  BeginOwnPass(o.surface.Get(), {0, 0, size.width, size.height}, gamma_.pixel.Get(), constants,
               1);
  SetOwnSampler(0, gamma_source_->base, false);
  SetOwnSampler(1, gamma_table_.Get(), false);
  DrawOwnTriangle();
  EndOwnPass();
  Written(o);
  return true;
}

// The draw ID pass: the draw's vertex side with id_frag writing the id as a
// float into R32F.
Pipeline* Backend::GetIdPipeline(const PipelineDesc& desc) {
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
  Pipeline* base = GetPipeline(build);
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
  draw_id_ = float(id);
  if (pipeline_ && pipeline_->id_pixel) {
    SetDrawIdConstant();
  }
}

// The id pixel shader's c0 (the draw's id), kept in the shadow like every
// other constant.
void Backend::SetDrawIdConstant() {
  const float values[4] = {draw_id_, 0.0f, 0.0f, 0.0f};
  if (std::memcmp(pixel_constants_[0], values, 16) != 0) {
    std::memcpy(pixel_constants_[0], values, 16);
    device_->SetPixelShaderConstantF(0, values, 1);
  }
}

}  // namespace gpu::dx9_ff
