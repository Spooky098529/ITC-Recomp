// The dx9_ff backend (backend.h; docs/dx9-ff-backend.md).

#include "gpu/dx9_ff/backend.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <format>
#include <fstream>
#include <thread>

#include <intrin.h>

#include "base/flags.h"
#include "base/hash.h"
#include "base/log.h"
#include "debug/slow_frames.h"
#include "native/dx9_ff_shaders/ff_bytecode.h"
#include "native/frame_costs.h"

// The Direct3D 9 backend's flags (gpu/d3d9/backend.cpp), for this one too.
ITC_FLAG_STRING(remix_skip, "", "GPU",
                "With --remix: kinds of draws left out, to find what's in the way (course, cars, "
                "sprites)");
ITC_FLAG_INT32(remix_from, 0, "GPU", "With --remix: the first of a frame's mesh draws kept");
ITC_FLAG_INT32(remix_to, 1000000, "GPU", "With --remix: the last of a frame's mesh draws kept");
ITC_FLAG_STRING(remix_dump, "", "GPU",
                "With --remix: write what's shown into this folder every 150 race frames (BMP)");
ITC_FLAG_DECLARE(int32_t, d3d9_test_reset_every_s);
ITC_FLAG_DECLARE(int32_t, d3d9_test_resize_every_s);
ITC_FLAG_DECLARE(bool, d3d9_share_textures);
ITC_FLAG_DECLARE(int32_t, d3d9_unused_textures_mb);
ITC_FLAG_DECLARE(bool, d3d9_share_meshes);
ITC_FLAG_DECLARE(int32_t, d3d9_unused_meshes_mb);

namespace gpu::dx9_ff {

namespace {

constexpr D3DFORMAT kIntz = D3DFORMAT(MAKEFOURCC('I', 'N', 'T', 'Z'));
constexpr D3DFORMAT kNullTarget = D3DFORMAT(MAKEFOURCC('N', 'U', 'L', 'L'));
// The vertex constants the shaders use (vs_1_1's 96) and the backend's own
// among them (common.hlsl, own.hlsl), and ps_1_1's.
constexpr UINT kVertexConstants = 96, kPixelConstants = 8;
constexpr UINT kPositionFix = 95, kOwnHalfPixel = 92;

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
    case Format::kR8G8B8A8Unorm: 
      // The bytes read as b, g, r, a (the shaders put them right): every
      // GPU has D3DCOLOR, few of this class UBYTE4N.
      type = D3DDECLTYPE_D3DCOLOR;
      return true;
    case Format::kR16G16Float: type = D3DDECLTYPE_FLOAT16_2; return true;
    case Format::kR16G16B16A16Float: type = D3DDECLTYPE_FLOAT16_4; return true;
    case Format::kR16G16Unorm: type = D3DDECLTYPE_USHORT2N; return true;
    case Format::kR16G16B16A16Unorm: type = D3DDECLTYPE_USHORT4N; return true;
    case Format::kR32Uint: type = D3DDECLTYPE_UBYTE4; return true;
    default: return false;
  }
}

// Shader model 1 bytecode: a version token, then instructions and their
// parameters (these have bit 31 set; an instruction's length isn't in it); comments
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
    size_t length = 0;
    if (opcode == 0xFFFE) {
      length = (t >> 16) & 0x7FFF;
    } else if (opcode == 81) {  // def: a register and four floats
      length = 5;
    } else {
      while (at + 1 + length < count && (token(at + 1 + length) >> 31) &&
             token(at + 1 + length) != 0x0000FFFF) {
        length++;
      }
    }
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

// --remix: the light glows keep their vertex shader, whose places Remix captures; it
// knows positions and colors by their usages, and ours are all TEXCOORD<location>.
// (Not normals: Remix 1.6.1 writes invalid SPIR-V for those, on which RADV crashes.)
std::pair<BYTE, BYTE> RemixUsage(Family family, uint32_t location) {
  if (family == Family::kBillboards) {
    return location == 0   ? std::pair{BYTE(D3DDECLUSAGE_POSITION), BYTE(0)}
           : location == 1 ? std::pair{BYTE(D3DDECLUSAGE_COLOR), BYTE(0)}
                           : std::pair{BYTE(D3DDECLUSAGE_TEXCOORD), BYTE(location - 2)};
  }
  return {BYTE(D3DDECLUSAGE_TEXCOORD), BYTE(location)};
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

Family FamilyOf(const char* name) {
  auto in = [name](const auto& table, uint32_t first, uint32_t last) {
    for (const native::dx9_ff::Program& p : table) {
      if (p.key >= first && p.key <= last && std::strcmp(p.vertex, name) == 0) {
        return true;
      }
    }
    return false;
  };
  using namespace native::dx9_ff;
  // (Not the course's last kind, the minimap's map.)
  return in(kCourse, 0, (4u << 16) - 1) ? Family::kCourse
         : in(kCars, 0, ~0u)            ? Family::kCars
         : in(kSprites, 0, 1)           ? Family::kSprites
         : in(kSprites, 2, 2)           ? Family::kBillboards
         : in(kUi, 0, ~0u)              ? Family::kUi
                                        : Family::kOther;
}

D3DMATRIX Multiply(const D3DMATRIX& a, const D3DMATRIX& b) {
  D3DMATRIX out{};
  for (int r = 0; r < 4; r++) {
    for (int c = 0; c < 4; c++) {
      for (int k = 0; k < 4; k++) {
        out.m[r][c] += a.m[r][k] * b.m[k][c];
      }
    }
  }
  return out;
}

// Of a rotation and a move (a view matrix, row vectors).
D3DMATRIX InverseRigid(const D3DMATRIX& a) {
  D3DMATRIX out{};
  for (int r = 0; r < 3; r++) {
    for (int c = 0; c < 3; c++) {
      out.m[r][c] = a.m[c][r];
      out.m[3][r] -= a.m[3][c] * a.m[r][c];
    }
  }
  out.m[3][3] = 1.0f;
  return out;
}

// A perspective view-projection (row vectors) taken apart into its view, a
// rotation and a move, and its projection; false if it isn't one.
bool SplitCamera(const D3DMATRIX& vp, D3DMATRIX& view, D3DMATRIX& projection) {
  // Each column's first three are a view axis, scaled; w's is the depth's.
  float axis[3][4], scale[3];
  const int columns[3] = {0, 1, 3};
  for (int i = 0; i < 3; i++) {
    for (int r = 0; r < 4; r++) {
      axis[i][r] = vp.m[r][columns[i]];
    }
    scale[i] = std::hypot(axis[i][0], axis[i][1], axis[i][2]);
    if (!(scale[i] > 1e-6f)) {
      return false;
    }
    for (float& a : axis[i]) {
      a /= scale[i];
    }
  }
  const float* x = axis[0];
  const float* y = axis[1];
  float* z = axis[2];
  const float handed = (x[1] * y[2] - x[2] * y[1]) * z[0] + (x[2] * y[0] - x[0] * y[2]) * z[1] +
                       (x[0] * y[1] - x[1] * y[0]) * z[2];
  const float side = handed < 0.0f ? -1.0f : 1.0f;  // right-handed: looks along -z
  view = {};
  projection = {};
  for (int r = 0; r < 4; r++) {
    z[r] *= side;
    for (int i = 0; i < 3; i++) {
      view.m[r][i] = axis[i][r];
    }
  }
  view.m[3][3] = 1.0f;
  projection.m[0][0] = scale[0];
  projection.m[1][1] = scale[1];
  projection.m[2][3] = scale[2] * side;
  projection.m[2][2] = vp.m[0][2] * z[0] + vp.m[1][2] * z[1] + vp.m[2][2] * z[2];
  projection.m[3][2] = vp.m[3][2] - projection.m[2][2] * z[3];
  // The game's depth is reversed (1 near, 0 far); Remix is given 0 to 1.
  const float a = projection.m[2][2] * side / scale[2], b = projection.m[3][2] / scale[2];
  if (b > 0.0f) {
    const float near_plane = b / (1.0f - a);
    const float far_plane = std::min(a < 0.0f ? -b / a : 20000.0f, 20000.0f);
    const float range = far_plane / (far_plane - near_plane);
    projection.m[2][2] = range * scale[2] * side;
    projection.m[3][2] = -near_plane * range * scale[2];
  }
  return true;
}

const native::dx9_ff::Shader* FindShader(const char* name) {
  for (const native::dx9_ff::Shader& s : native::dx9_ff::kShaders) {
    if (std::strcmp(s.name, name) == 0) {
      return &s;
    }
  }
  return nullptr;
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
    ITC_LOG_WARN("DX9 FF: {}", message);
  }
}

// The device is made here, on the window's thread, then used on the render
// thread, but for Reset and TestCooperativeLevel (OnWindowThread).
std::string Backend::AttachWindow(SDL_Window* window) {
  window_ = window;
  hwnd_ = static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                                   SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
  if (!hwnd_) {
    return "DX9 FF: the window has no HWND";
  }
  window_thread_ = GetCurrentThreadId();
  if (!CreateDevice(hwnd_)) {
    return init_error_.empty() ? "DX9 FF: couldn't create the device" : init_error_;
  }
  return {};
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
    ITC_LOG_WARN("DX9 FF: the window isn't on the primary screen: borderless, not exclusive");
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
    ITC_LOG_WARN("DX9 FF: no display mode {}x{}: borderless, not exclusive", exclusive_mode_.Width,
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
    init_error_ = "DX9 FF: Direct3DCreate9 failed (no Direct3D 9 runtime)";
    return false;
  }
  if (FAILED(d3d_->GetDeviceCaps(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, &caps_))) {
    init_error_ = "DX9 FF: no hardware device (GetDeviceCaps failed)";
    return false;
  }
  if (caps_.PixelShaderVersion < D3DPS_VERSION(1, 1)) {
    init_error_ = std::format("DX9 FF: the GPU has pixel shaders {}.{}; 1.1 is needed",
                              D3DSHADER_VERSION_MAJOR(caps_.PixelShaderVersion),
                              D3DSHADER_VERSION_MINOR(caps_.PixelShaderVersion));
    return false;
  }
  // Without vertex shaders in the GPU (some of this class) they run on the CPU.
  const bool hardware_vertices = caps_.VertexShaderVersion >= D3DVS_VERSION(1, 1) &&
                                 (caps_.DevCaps & D3DDEVCAPS_HWTRANSFORMANDLIGHT);
  if (!hardware_vertices) {
    ITC_LOG_WARN("DX9 FF: no vertex shaders in the GPU: run on the CPU");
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
                              (hardware_vertices ? D3DCREATE_HARDWARE_VERTEXPROCESSING
                                                 : D3DCREATE_SOFTWARE_VERTEXPROCESSING) |
                                  D3DCREATE_FPU_PRESERVE,
                              &present_, &device_);
  };
  HRESULT hr = E_FAIL;
  if (PresentExclusive(hwnd)) {
    hr = create();
    if (SUCCEEDED(hr)) {
      adapter_format_ = exclusive_mode_.Format;
      ITC_LOG_INFO("DX9 FF: exclusive fullscreen: {}x{} at {} Hz{}", present_.BackBufferWidth,
                   present_.BackBufferHeight, present_.FullScreen_RefreshRateInHz,
                   options_.vsync ? ", vsync" : "");
    } else {
      ITC_LOG_WARN("DX9 FF: exclusive fullscreen refused: {:08X}; borderless instead",
                   uint32_t(hr));
      device_.Reset();
    }
  }
  if (FAILED(hr)) {
    present_ = windowed;
    hr = create();
  }
  if (FAILED(hr)) {
    init_error_ = std::format("DX9 FF: CreateDevice: {:08X}", uint32_t(hr));
    return false;
  }
  output_size_ = {present_.BackBufferWidth, present_.BackBufferHeight};
  shared_output_size_ = output_size_;
  if (FAILED(device_->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back_buffer_))) {
    init_error_ = "DX9 FF: no back buffer";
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
  float16_ = (caps_.DeclTypes & D3DDTCAPS_FLOAT16_2) && (caps_.DeclTypes & D3DDTCAPS_FLOAT16_4);
  std::string missing;
  auto lack = [&](bool has, const char* what) {
    if (!has) {
      missing += missing.empty() ? "" : "; ";
      missing += what;
    }
  };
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
  lack(Support(D3DFMT_DXT1).texture && Support(D3DFMT_DXT5).texture, "DXT textures");
  lack(!(caps_.TextureCaps & D3DPTEXTURECAPS_POW2), "textures of any size without conditions");
  ITC_LOG_INFO("DX9 FF: {} (vendor {:04X}, device {:04X}, driver {}.{}.{}.{}), vs {}.{} ps {}.{}, "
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
    ITC_LOG_WARN("DX9 FF: the GPU lacks: {}", missing);
  }
  ITC_LOG_INFO("DX9 FF: no texture arrays: arrays have one layer, so materials sharing no "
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

void Backend::OpenDiskCache(const std::filesystem::path&) {}  // nothing is compiled

bool Backend::MakePixelShader(const char* name, ComPtr<IDirect3DPixelShader9>& out) {
  const native::dx9_ff::Shader* s = FindShader(name);
  const HRESULT hr =
      s ? device_->CreatePixelShader(reinterpret_cast<const DWORD*>(s->tokens), &out) : E_FAIL;
  if (FAILED(hr)) {
    ITC_LOG_ERROR("DX9 FF: the pixel shader {} couldn't be made: {:08X}", name, uint32_t(hr));
  }
  return SUCCEEDED(hr);
}

bool Backend::CreateOwnResources() {
  const native::dx9_ff::Shader* vertex = FindShader("own_fullscreen");
  if (!vertex || FAILED(device_->CreateVertexShader(reinterpret_cast<const DWORD*>(vertex->tokens),
                                                    &fullscreen_vertex_))) {
    ITC_LOG_ERROR("DX9 FF: the full-screen vertex shader couldn't be made");
    return false;
  }
  if (!MakePixelShader("own_copy", copy_) || !MakePixelShader("own_matrix", matrix_) ||
      !MakePixelShader("own_channel", channel_) ||
      !MakePixelShader("own_from_alpha", from_alpha_) || !MakePixelShader("own_movie", movie_) ||
      !MakePixelShader("own_clear", clear_)) {
    return false;
  }
  // The full-screen triangle's corners, 0-1 over the target.
  const D3DVERTEXELEMENT9 elements[] = {
      {0, 0, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0}, D3DDECL_END()};
  static constexpr float kCorners[6] = {0.0f, 0.0f, 2.0f, 0.0f, 0.0f, 2.0f};
  void* p = nullptr;
  if (FAILED(device_->CreateVertexDeclaration(elements, &fullscreen_declaration_)) ||
      FAILED(device_->CreateVertexBuffer(sizeof(kCorners), D3DUSAGE_WRITEONLY, 0, D3DPOOL_MANAGED,
                                         &fullscreen_corners_, nullptr)) ||
      FAILED(fullscreen_corners_->Lock(0, 0, &p, 0))) {
    return false;
  }
  std::memcpy(p, kCorners, sizeof(kCorners));
  fullscreen_corners_->Unlock();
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
    for (uint32_t stage = 0; stage < 4; stage++) {
      projected_[stage] = true;
      SetProjected(stage, false);
    }
    // The constants zeroed, on the device and in the shadows, so uploads
    // can be compared with the shadows (UploadConstants).
    std::memset(vertex_constants_, 0, sizeof(vertex_constants_));
    std::memset(pixel_constants_, 0, sizeof(pixel_constants_));
    device_->SetVertexShaderConstantF(0, vertex_constants_[0], kVertexConstants);
    device_->SetPixelShaderConstantF(0, pixel_constants_[0], kPixelConstants);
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
  redirected_ = false;
  // --remix: a race's frame is in the back buffer already.
  const bool drawn = remix_world_drawn_;
  remix_world_drawn_ = false;
  if (drawn && !remix_ui_begun_) {
    EndRemixScene();
  }
  remix_ui_begun_ = false;
  remix_draw_ = 0;
  if (drawn && ++remix_frames_ % 300 == 1) {
    ITC_LOG_INFO("DX9 FF: remix: frame {} in the back buffer; draws since the last such line: "
                 "course {}, cars {}, sprites {}, light glows {}, UI {}",
                 remix_frames_, remix_draws_[1], remix_draws_[2], remix_draws_[3], remix_draws_[4],
                 remix_draws_[5]);
    const D3DMATRIX world = InverseRigid(remix_view_);
    ITC_LOG_INFO("DX9 FF: remix: the eye at {} {} {}, looking along {} {} {}; the headlights at "
                 "{} {} {}; depth {} {}",
                 world.m[3][0], world.m[3][1], world.m[3][2],
                 world.m[2][0] * remix_projection_.m[2][3], world.m[2][1] * remix_projection_.m[2][3],
                 world.m[2][2] * remix_projection_.m[2][3], remix_light_[0][0], remix_light_[0][1],
                 remix_light_[0][2], remix_projection_.m[2][2], remix_projection_.m[3][2]);
    ITC_LOG_INFO("DX9 FF: remix: {} meshes made, {} vertices (their index ranges: {})",
                 remix_meshes_.size(), remix_mesh_vertices_, remix_range_vertices_);
    std::fill(std::begin(remix_draws_), std::end(remix_draws_), 0u);
  }
  // The back buffer black, then the frame fitted into it.
  if (bound_color_ != back_buffer_.Get()) {
    SetColorTarget(back_buffer_.Get());
  }
  if (bound_depth_ != nullptr) {
    device_->SetDepthStencilSurface(nullptr);
    bound_depth_ = nullptr;
  }
  SetState(D3DRS_SCISSORTESTENABLE, FALSE);
  if (!drawn) {
    device_->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, 0, 0, 0), 1.0f, 0);
  }
  SetState(D3DRS_SCISSORTESTENABLE, TRUE);
  shown_ok = drawn;
  if (!drawn && source && source->texture && size.width && size.height) {
    const Rect to = Fit(size, output_size_);
    shown_ok = DrawCopy(*source, {0, 0, size.width, size.height}, back_buffer_.Get(),
                        output_size_, to, true);
  }
  LeaveScene();
  if (drawn && !ITC_FLAG(remix_dump).empty() && remix_frames_ % 150 == 0) {
    DumpBackBuffer(ITC_FLAG(remix_dump) + "/frame" + std::to_string(remix_frames_) + ".bmp");
  }
  HRESULT hr = device_->Present(nullptr, nullptr, nullptr, nullptr);
  if (options_.remix) {
    // Remix shows and ray traces nothing while the window has no area, and doesn't say so.
    RECT client{};
    GetClientRect(present_.hDeviceWindow, &client);
    const std::string state = std::format(
        "{}x{}{}{}, Present {:08X}", client.right, client.bottom,
        IsIconic(present_.hDeviceWindow) ? ", minimized" : "",
        IsWindowVisible(present_.hDeviceWindow) ? "" : ", hidden", uint32_t(hr));
    if (state != remix_window_) {
      ITC_LOG_INFO("DX9 FF: remix: the window: {}", state);
      remix_window_ = state;
    }
  }
  if (hr == D3DERR_DEVICELOST || hr == D3DERR_DEVICENOTRESET) {
    ITC_LOG_INFO("DX9 FF: the device was lost: nothing drawn until it can be reset");
    device_lost_ = true;
    shown_ok = false;
  } else if (FAILED(hr)) {
    ITC_LOG_ERROR("DX9 FF: Present: {:08X}", uint32_t(hr));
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
    WarnOnce(std::format("DX9 FF: SDL_RunOnMainThread: {}", SDL_GetError()));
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
  remix_depth_.Reset();
  redirected_ = false;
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
      ITC_LOG_ERROR("DX9 FF: Reset ({}) failed: {:08X}, on thread {} (the device's: {}); {} target "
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
  ITC_LOG_INFO("DX9 FF: device reset #{} ({}) on thread {} (the device's: {}): back buffer {}x{}, "
               "{} target images remade{}",
               resets_, reason, uint32_t(thread), uint32_t(window_thread_), output_size_.width,
               output_size_.height, remade,
               failed ? std::format(", {} couldn't be (logged above)", failed) : std::string());
  if (resets_ == 1) {
    ITC_LOG_INFO("DX9 FF: the targets' contents are lost on a reset: the renderer draws them "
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
  ITC_LOG_INFO("DX9 FF: {} frames: {} draws, {} own draws, {} constant uploads ({} registers), "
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
      ITC_LOG_ERROR("DX9 FF: a 2D image of {} layers asked for (no texture arrays): its first "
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
    ITC_LOG_ERROR("DX9 FF: an image ({}x{}x{}, format {} as {:08X}, {} levels, {} layers, usage "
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
  if (o == beam_mask_) {
    beam_mask_ = nullptr;
    beams_[1].Reset();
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
  if (options_.remix) {
    std::erase_if(remix_meshes_, [b](const auto& mesh) {
      return std::get<0>(mesh.first) == b || std::get<3>(mesh.first) == b;
    });
  }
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
  ITC_LOG_ERROR("DX9 FF: a buffer of {} bytes has nothing to fill a new D3D9 buffer from",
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
      ITC_LOG_ERROR("DX9 FF: a vertex buffer of {} bytes couldn't be made", b.desc.size);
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
      ITC_LOG_ERROR("DX9 FF: an index buffer of {} bytes couldn't be made", b.desc.size);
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
  to.expanded.Reset();
  to.uploads++;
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

// Shaders: ShaderDesc::hlsl holds the name of one in the embedded set
// (native/dx9_ff_shaders/ff_bytecode.h). Its constant arrays are named
// b<block>_<first slot>.

Shader* Backend::CreateShader(const ShaderDesc& desc) {
  const native::dx9_ff::Shader* found = desc.hlsl ? FindShader(desc.hlsl) : nullptr;
  const bool vertex = desc.stage == ShaderStage::kVertex;
  if (!found || found->pixel == vertex) {
    ITC_LOG_ERROR("DX9 FF: no {} shader '{}'", vertex ? "vertex" : "pixel",
                  desc.hlsl ? std::string(desc.hlsl).substr(0, 40) : "");
    return nullptr;
  }
  native::ScopedCost cost(native::g_frame_costs.shader_ns);
  native::g_frame_costs.shaders++;
  auto object = std::make_unique<ShaderObject>();
  ShaderObject& o = *object;
  o.stage = desc.stage;
  o.name = found->name;
  o.family = vertex ? FamilyOf(found->name) : Family::kOther;
  std::copy(std::begin(found->stages), std::end(found->stages), std::begin(o.stages));
  o.alpha_test_slot = found->alpha_test_slot;
  o.factors_as_one = found->factors_as_one;
  o.first_uv = found->first_uv;
  o.all_attributes.assign(desc.attributes.begin(), desc.attributes.end());
  const DWORD* words = reinterpret_cast<const DWORD*>(found->tokens);
  std::vector<uint32_t> relabeled;
  if (options_.remix && vertex && o.family == Family::kBillboards) {
    relabeled.assign(found->tokens, found->tokens + found->token_count);
    // (dcl: the opcode alone, then the usage's token and the register's.)
    for (size_t t = 1; t + 2 < relabeled.size(); t++) {
      if ((relabeled[t] & 0xFFFF) == 0xFFFE) {
        t += (relabeled[t] >> 16) & 0x7FFF;
      } else if ((relabeled[t] & 0x8000FFFF) == 31) {
        const auto [usage, index] = RemixUsage(o.family, (relabeled[t + 1] >> 16) & 0xF);
        relabeled[t + 1] = 0x80000000u | uint32_t(index) << 16 | usage;
        t += 2;
      }
    }
    words = reinterpret_cast<const DWORD*>(relabeled.data());
  }
  HRESULT hr = S_OK;
  if (vertex) {
    ComPtr<IDirect3DVertexShader9>& made = vertex_shaders_[found->name];
    hr = made ? S_OK : device_->CreateVertexShader(words, &made);
    o.vertex = made;
  } else {
    ComPtr<IDirect3DPixelShader9>& made = pixel_shaders_[found->name];
    hr = made ? S_OK : device_->CreatePixelShader(words, &made);
    o.pixel = made;
  }
  if (FAILED(hr)) {
    ITC_LOG_ERROR("DX9 FF: the shader {} couldn't be made: {:08X}", o.name, uint32_t(hr));
    return nullptr;
  }
  o.bindings = desc.bindings;
  o.textures = uint32_t(desc.textures.size());
  o.samplers = desc.samplers;
  const uint8_t* bytes = reinterpret_cast<const uint8_t*>(found->tokens);
  const std::vector<uint8_t> code(bytes, bytes + size_t(found->token_count) * 4);
  for (const ShaderConstant& constant : ConstantsOf(code)) {
    const std::string name(constant.name);
    unsigned block = 0, first = 0;
    if (std::sscanf(name.c_str(), "b%u_%u", &block, &first) == 2 && block < 4) {
      o.constants.push_back({uint8_t(block), first, uint32_t(constant.base), constant.count});
    } else if (constant.base < int32_t(kOwnHalfPixel)) {
      ITC_LOG_ERROR("DX9 FF: {}'s constants '{}' belong to no block", o.name, name);
    }
  }
  if (vertex) {
    // Only what the shader reads is declared.
    const std::vector<uint32_t> inputs = TexcoordInputs(code);
    for (const VertexAttribute& a : desc.attributes) {
      if (std::find(inputs.begin(), inputs.end(), a.location) != inputs.end()) {
        o.attributes.push_back(a);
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
  // The vertex declaration: attribute n is TEXCOORDn. An instanced draw's one
  // stream is its instances repeated for each vertex (Expanded), the corner
  // after them.
  std::vector<D3DVERTEXELEMENT9> elements;
  if (o.instanced) {
    const auto [usage, index] = options_.remix ? RemixUsage(o.vertex->family, 3)
                                               : std::pair{BYTE(D3DDECLUSAGE_TEXCOORD), BYTE(3)};
    elements.push_back({0, WORD(o.strides[0]), D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, usage,
                        index});
  }
  for (const VertexAttribute& a : o.vertex->attributes) {
    BYTE type;
    if (!DeclType(a.format, type)) {
      ITC_LOG_ERROR("DX9 FF: vertex attribute format {} has no D3D9 type", int(a.format));
      return nullptr;
    }
    if (((type == D3DDECLTYPE_FLOAT16_2 || type == D3DDECLTYPE_FLOAT16_4) && !float16_)) {
      WarnOnce(std::format("vertex attribute type {} isn't there: the pipeline isn't made",
                           int(type)));
      return nullptr;
    }
    const auto [usage, index] =
        options_.remix ? RemixUsage(o.vertex->family, a.location)
                       : std::pair{BYTE(D3DDECLUSAGE_TEXCOORD), BYTE(a.location)};
    elements.push_back({WORD(a.binding), WORD(a.offset), type, D3DDECLMETHOD_DEFAULT, usage,
                        index});
  }
  elements.push_back(D3DDECL_END());
  if (FAILED(device_->CreateVertexDeclaration(elements.data(), &o.declaration))) {
    ITC_LOG_ERROR("DX9 FF: a vertex declaration couldn't be made ({})", o.vertex->name);
    return nullptr;
  }
  const Family family = o.vertex->family;
  if (options_.remix && (family == Family::kCourse || family == Family::kCars ||
                         family == Family::kSprites)) {
    const bool sprite = family == Family::kSprites;
    elements.clear();
    for (const VertexAttribute& a : o.vertex->all_attributes) {
      BYTE type;
      if (!DeclType(a.format, type)) {
        continue;
      }
      if (a.location == 0) {
        elements.push_back({WORD(a.binding), WORD(a.offset), type, D3DDECLMETHOD_DEFAULT,
                            D3DDECLUSAGE_POSITION, 0});
      } else if (a.location == 1) {
        elements.push_back({WORD(a.binding), WORD(a.offset), type, D3DDECLMETHOD_DEFAULT,
                            BYTE(sprite ? D3DDECLUSAGE_COLOR : D3DDECLUSAGE_NORMAL), 0});
      } else if (a.location == uint32_t(sprite ? 2 : 4 + o.vertex->first_uv)) {
        // (Two components, for the texture matrix's move.)
        elements.push_back({WORD(a.binding), WORD(a.offset),
                            BYTE(type == D3DDECLTYPE_FLOAT4 ? D3DDECLTYPE_FLOAT2 : type),
                            D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0});
      }
    }
    std::sort(elements.begin(), elements.end(), [](const auto& x, const auto& y) {
      return x.Stream != y.Stream ? x.Stream < y.Stream : x.Offset < y.Offset;
    });
    elements.push_back(D3DDECL_END());
    if (FAILED(device_->CreateVertexDeclaration(elements.data(), &o.fixed_declaration))) {
      ITC_LOG_ERROR("DX9 FF: remix: no fixed-function declaration for {}", o.vertex->name);
    }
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
    ITC_LOG_ERROR("DX9 FF: a texture set of {} views and {} samplers (at most 16)", view_count,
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

// A block's bytes into the constants the stage's shader reads them at.
void Backend::UploadConstants(const ShaderObject* shader, int slot, const uint8_t* data,
                              uint32_t bytes) {
  if (!shader || !data) {
    return;
  }
  for (const ConstantRange& r : shader->constants) {
    if (r.block == slot && bytes > r.first * 16) {
      UploadRange(shader->stage, r.base, r.count, data + r.first * 16, bytes - r.first * 16);
    }
  }
  if (shader->factors_as_one && slot == 3 && bytes >= 6 * 16) {
    float factors[2];  // draws/course.h's kModTexAlpha
    std::memcpy(factors, data + 5 * 16, sizeof(factors));
    if (factors[0] != 1.0f || factors[1] != 1.0f) {
      WarnOnce(std::format("{}: textures' factors {} and {} taken as 1", shader->name, factors[0],
                           factors[1]));
    }
  }
  // The alpha test, a render state here (FlushDraw).
  if (shader->alpha_test_slot >= 0 && slot == 3 &&
      bytes >= uint32_t(shader->alpha_test_slot + 1) * 16) {
    float test[2];
    std::memcpy(test, data + shader->alpha_test_slot * 16, sizeof(test));
    alpha_function_ = uint32_t(test[0]) & 7;
    alpha_reference_ = test[1];
  }
}

void Backend::UploadRange(ShaderStage stage, uint32_t base, uint32_t registers,
                          const uint8_t* data, uint32_t bytes) {
  const uint32_t count = std::min(registers, (bytes + 15) / 16);
  if (!count) {
    return;
  }
  float(*shadow)[4] = stage == ShaderStage::kVertex ? vertex_constants_ : pixel_constants_;
  // Only the registers from the first to the last that differ from what the
  // device holds (the shadow); none differing, no call. Most uploads repeat
  // the last one's bytes, so the whole block is compared first. Past the
  // bytes written, zeros (a partial last register).
  const uint32_t whole = std::min(bytes / 16, count);
  const uint32_t tail = whole < count ? std::min<uint32_t>(bytes - whole * 16, 16) : 0;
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
  if (stage == ShaderStage::kVertex) {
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
    NoteBlock(p, i, data, bytes);
    UploadConstants(p.pixel, i, data, bytes);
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
    NoteBlock(p, i, o->bytes.data(), uint32_t(o->bytes.size()));
    if (i == 2 && o->bytes.size() >= 74 * 16 && p.pixel && p.pixel->UsesBeam()) {
      ReadBeam(reinterpret_cast<const float(*)[4]>(o->bytes.data()));
    }
    UploadConstants(p.pixel, i, o->bytes.data(), uint32_t(o->bytes.size()));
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
    ITC_LOG_ERROR("DX9 FF: a {}x{} target for a depth-only pass couldn't be made", width, height);
    return nullptr;
  }
  return held.Get();
}

void Backend::ApplyTargets() {
  pipeline_dirty_ = pipeline_dirty_ || redirected_;
  redirected_ = false;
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
// A car's paint: its color with a texture's laid over by its alpha. The color
// alone is given to Remix.
static bool PaintOnly(const ShaderObject* pixel) {
  return pixel && std::any_of(pixel->constants.begin(), pixel->constants.end(),
                              [](const ConstantRange& r) { return r.block == 3 && r.first == 1; });
}

// --remix: a world draw without shaders: Remix reads its geometry and texture
// straight from the device's state. One texture, times a color; no lighting.
void Backend::BindFixedFunction(const PipelineObject& p) {
  if (!white_) {
    white_ = MakeTexture(4, 4, std::vector<uint32_t>(16, 0xFFFFFFFFu));
  }
  if (bound_vertex_shader_ || bound_pixel_shader_ || pipeline_dirty_) {
    device_->SetVertexShader(nullptr);
    device_->SetPixelShader(nullptr);
    bound_vertex_shader_ = nullptr;
    bound_pixel_shader_ = nullptr;
  }
  if (bound_declaration_ != p.fixed_declaration.Get()) {
    device_->SetVertexDeclaration(p.fixed_declaration.Get());
    bound_declaration_ = p.fixed_declaration.Get();
  }
  for (const auto& [state, value] : p.states) {
    // The projection's depth is 0 near and 1 far (SplitCamera), the game's reversed.
    DWORD given = value;
    if (state == D3DRS_ZFUNC) {
      given = value == D3DCMP_GREATER        ? D3DCMP_LESS
              : value == D3DCMP_GREATEREQUAL ? D3DCMP_LESSEQUAL
              : value == D3DCMP_LESS         ? D3DCMP_GREATER
              : value == D3DCMP_LESSEQUAL    ? D3DCMP_GREATEREQUAL
                                             : value;
    }
    SetState(state, given);
  }
  const Family family = p.vertex->family;
  const DWORD by = family == Family::kSprites ? D3DTA_DIFFUSE : D3DTA_TFACTOR;
  for (const auto& [state, value] : {std::pair{D3DTSS_COLOROP, DWORD(D3DTOP_MODULATE)},
                                     std::pair{D3DTSS_COLORARG1, DWORD(D3DTA_TEXTURE)},
                                     std::pair{D3DTSS_COLORARG2, by},
                                     std::pair{D3DTSS_ALPHAOP, DWORD(D3DTOP_MODULATE)},
                                     std::pair{D3DTSS_ALPHAARG1, DWORD(D3DTA_TEXTURE)},
                                     std::pair{D3DTSS_ALPHAARG2, by},
                                     std::pair{D3DTSS_TEXCOORDINDEX, DWORD(0)},
                                     std::pair{D3DTSS_TEXTURETRANSFORMFLAGS,
                                               DWORD(D3DTTFF_COUNT2)}}) {
    device_->SetTextureStageState(0, state, value);
  }
  D3DMATRIX move = {{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}}};
  float color[4] = {1.0f, 1.0f, 1.0f, 1.0f};
  if (family != Family::kSprites) {
    const float* offset = remix_offset_[std::min<int>(p.vertex->first_uv, 1)];
    move.m[2][0] = offset[0];
    move.m[2][1] = offset[1];
  }
  if (family == Family::kCars) {
    std::copy_n(remix_color_[PaintOnly(p.pixel) ? 1 : 0], 4, color);
  }
  device_->SetTransform(D3DTS_TEXTURE0, &move);
  for (float& c : color) {
    c = std::clamp(c, 0.0f, 1.0f);
  }
  SetState(D3DRS_TEXTUREFACTOR, ToColor(color));
  pipeline_dirty_ = false;
}

// --remix: the camera, the object's matrix and the headlights, out of the
// blocks as they're bound (draws/course.h, draws/cars/car.h).
void Backend::NoteBlock(const PipelineObject& p, int slot, const uint8_t* data, uint32_t bytes) {
  if (!options_.remix || !p.vertex) {
    return;
  }
  const Family family = p.vertex->family;
  if (slot == 0 && family == Family::kCourse && bytes >= 64) {
    D3DMATRIX view_projection;
    std::memcpy(&view_projection, data, 64);
    if (!SplitCamera(view_projection, remix_view_, remix_projection_)) {
      return;  // (a pass block not filled yet)
    }
    if (!remix_camera_) {
      for (const auto& [name, m] : {std::pair{"view", &remix_view_},
                                    std::pair{"projection", &remix_projection_}}) {
        for (int r = 0; r < 4; r++) {
          ITC_LOG_INFO("DX9 FF: remix: {} row {}: {} {} {} {}", name, r, m->m[r][0], m->m[r][1],
                       m->m[r][2], m->m[r][3]);
        }
      }
    }
    remix_camera_ = true;
  } else if (slot == 0 && (family == Family::kSprites || family == Family::kBillboards) &&
             bytes >= 64) {
    if (family == Family::kBillboards && remix_camera_) {
      // Remix takes the shader's places back through the matrices it's given.
      const D3DMATRIX given = Multiply(remix_view_, remix_projection_);
      UploadConstants(p.vertex, 0, reinterpret_cast<const uint8_t*>(&given), 64);
    }
  } else if (slot == 1 && family == Family::kCars && bytes >= 8 * 16) {
    std::memcpy(&remix_world_, data + 64, 64);
  } else if (slot == 3 && (family == Family::kCourse || family == Family::kCars) &&
             bytes >= 9 * 16) {
    std::memcpy(remix_offset_, data + (family == Family::kCars ? 7 : 8) * 16, 16);
    std::memcpy(remix_color_, data, 32);  // kMatColorVS, kBaseColor
  } else if (slot == 2 && family == Family::kCourse && bytes >= 43 * 16) {
    int i = 0;
    for (const int from : {3, 11, 19, 42}) {
      std::memcpy(remix_light_[i++], data + from * 16, 16);
    }
  }
}

// --remix: whether the draw goes into the back buffer; its targets, matrices and
// light are set if so. The 3D view is the pass as large as the screen's picture.
bool Backend::Redirect(const PipelineObject& p) {
  const Family family = p.vertex->family;
  const bool world = family != Family::kOther && family != Family::kUi && remix_camera_;
  if (!in_pass_ || !color_image_ || color_image_->desc.width < 1280 ||
      color_image_->desc.width * 9 != color_image_->desc.height * 16 ||
      !(world || (family == Family::kUi && remix_world_drawn_)) ||
      // A frame starts with the course: a menu's car alone stays as it is.
      (!remix_world_drawn_ && family != Family::kCourse)) {
    if (redirected_) {
      ApplyTargets();
    }
    return false;
  }
  if (!redirected_) {
    if (!remix_depth_ &&
        FAILED(device_->CreateDepthStencilSurface(output_size_.width, output_size_.height,
                                                  D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0, FALSE,
                                                  &remix_depth_, nullptr))) {
      WarnOnce("remix: no depth surface for the back buffer");
      return false;
    }
    if (bound_color_ != back_buffer_.Get()) {
      SetColorTarget(back_buffer_.Get());
    }
    if (bound_depth_ != remix_depth_.Get()) {
      device_->SetDepthStencilSurface(remix_depth_.Get());
      bound_depth_ = remix_depth_.Get();
    }
    redirected_ = pipeline_dirty_ = textures_dirty_ = true;
    ApplyViewportAndScissor();
  }
  if (!remix_world_drawn_) {
    remix_world_drawn_ = true;
    device_->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL,
                   D3DCOLOR_ARGB(255, 0, 0, 0), 1.0f, 0);
    // The headlights, a spot light: the game's direction points at the light.
    D3DLIGHT9 light{};
    light.Type = D3DLIGHT_SPOT;
    light.Diffuse = {remix_light_[3][0], remix_light_[3][1], remix_light_[3][2], 1.0f};
    light.Position = {remix_light_[0][0], remix_light_[0][1], remix_light_[0][2]};
    light.Direction = {-remix_light_[2][0], -remix_light_[2][1], -remix_light_[2][2]};
    light.Range = 150.0f;
    light.Falloff = 1.0f;
    light.Attenuation0 = remix_light_[1][2];
    light.Attenuation1 = remix_light_[1][1];
    light.Attenuation2 = remix_light_[1][0];
    light.Theta = 0.35f;
    light.Phi = 1.2f;
    device_->SetLight(0, &light);
    device_->LightEnable(0, light.Diffuse.r > 0.0f);
  }
  if (family == Family::kUi && !remix_ui_begun_) {
    EndRemixScene();
  }
  remix_draws_[int(family)]++;
  SetRemixTransforms(family);
  SetState(D3DRS_LIGHTING, world);
  return true;
}

// Remix ray traces what's drawn so far, and rasterizes what comes after, at the
// first orthographic draw without a vertex shader or depth writes: a triangle of
// no size.
void Backend::EndRemixScene() {
  remix_ui_begun_ = true;
  SetRemixTransforms(Family::kUi);
  SetState(D3DRS_LIGHTING, FALSE);
  SetState(D3DRS_ZWRITEENABLE, FALSE);
  SetState(D3DRS_ZENABLE, D3DZB_FALSE);
  SetState(D3DRS_ALPHATESTENABLE, FALSE);
  SetState(D3DRS_COLORWRITEENABLE, 0xF);
  device_->SetVertexShader(nullptr);
  device_->SetPixelShader(nullptr);
  device_->SetFVF(D3DFVF_XYZ | D3DFVF_DIFFUSE);
  struct Vertex {
    float x, y, z;
    DWORD color;
  };
  const Vertex none[3] = {};
  device_->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, none, sizeof(Vertex));
  // (DrawPrimitiveUP leaves stream 0 unset.)
  bound_streams_[0] = {reinterpret_cast<IDirect3DVertexBuffer9*>(~uintptr_t(0)), 0, 0};
  bound_vertex_shader_ = nullptr;
  bound_pixel_shader_ = nullptr;
  bound_declaration_ = nullptr;
  pipeline_dirty_ = streams_dirty_ = textures_dirty_ = true;
}

void Backend::SetRemixTransforms(Family family) {
  static constexpr D3DMATRIX kIdentity = {{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}}};
  const bool ui = family == Family::kUi;
  // (The UI's: an orthographic projection, what Remix knows a UI by.)
  device_->SetTransform(D3DTS_WORLD, family == Family::kCars ? &remix_world_ : &kIdentity);
  device_->SetTransform(D3DTS_VIEW, ui ? &kIdentity : &remix_view_);
  device_->SetTransform(D3DTS_PROJECTION, ui ? &kIdentity : &remix_projection_);
}

void Backend::ApplyViewportAndScissor() {
  if (redirected_) {
    // All of the back buffer, and no half pixel: Remix takes the vertices'
    // places back out of the shader's.
    SetDeviceViewport({0, 0, output_size_.width, output_size_.height, 0.0f, 1.0f});
    SetDeviceScissor({0, 0, LONG(output_size_.width), LONG(output_size_.height)});
    const float fix[4] = {1.0f, 1.0f, 0.0f, 0.0f};
    if (std::memcmp(fix, position_fix_, sizeof(fix)) != 0) {
      std::memcpy(position_fix_, fix, sizeof(fix));
      device_->SetVertexShaderConstantF(kPositionFix, position_fix_, 1);
    }
    return;
  }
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
    device_->SetVertexShaderConstantF(kPositionFix, position_fix_, 1);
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
    ITC_LOG_ERROR("DX9 FF: a pass into an image that isn't a target");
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
      BeginOwnPass(color_image_->surface.Get(), area, clear_.Get(), value, 1);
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
// The headlights' shape, from the light block (draws/course.h's lights: light 0's
// falloff, cone and projection). The textures made for another are dropped.
void Backend::ReadBeam(const float (*lights)[4]) {
  BeamShape shape;
  std::copy_n(lights[11], 3, shape.falloff);
  shape.cone[0] = lights[27][1];
  shape.cone[1] = lights[27][2];
  // The projection's columns: x and y are the view's axes over the half extents.
  for (int i = 0; i < 2; i++) {
    const float length = std::hypot(lights[70][i], lights[71][i], lights[72][i]);
    if (!(length > 0.0f)) {
      return;  // no projection: the vertex shader's w is 0, and no light
    }
    // Rounded: the axes' lengths differ in the last digits from frame to frame.
    shape.half_extent[i] = std::round(1000.0f / length) / 1000.0f;
  }
  if (shape != beam_shape_) {
    beam_shape_ = shape;
    beams_[0].Reset();
    beams_[1].Reset();
    reach_.Reset();
    textures_dirty_ = true;
  }
}

ComPtr<IDirect3DTexture9> Backend::MakeTexture(uint32_t width, uint32_t height,
                                               const std::vector<uint32_t>& texels) {
  ComPtr<IDirect3DTexture9> made;
  D3DLOCKED_RECT to{};
  if (FAILED(device_->CreateTexture(width, height, 1, 0, D3DFMT_X8R8G8B8, D3DPOOL_MANAGED, &made,
                                    nullptr)) ||
      FAILED(made->LockRect(0, &to, nullptr, 0))) {
    WarnOnce("the headlights' textures couldn't be made: none on the course");
    return nullptr;
  }
  for (uint32_t y = 0; y < height; y++) {
    std::memcpy(static_cast<uint8_t*>(to.pBits) + size_t(y) * to.Pitch, &texels[size_t(y) * width],
                width * 4);
  }
  made->UnlockRect(0);
  return made;
}

namespace {
uint32_t Gray(float value) {
  return uint32_t(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f)) * 0x010101u;
}
}  // namespace

// The beam (dx9_ff_shaders/course.hlsl): sqrt(mask * cone * c) over the
// projection. Its edge is black, for what is past it (the sampler clamps).
void Backend::MakeBeam(int which, const ViewObject* mask) {
  const ImageObject* image = mask ? mask->image : nullptr;
  if (beams_[which] && (which == 0 || image == beam_mask_)) {
    return;
  }
  constexpr uint32_t kSize = 256;
  D3DLOCKED_RECT from{};
  const bool read = image && image->texture && image->format == D3DFMT_A8R8G8B8 &&
                    !image->target &&
                    SUCCEEDED(image->texture->LockRect(0, &from, nullptr, D3DLOCK_READONLY));
  if (which == 1 && !read) {
    WarnOnce("the headlights' mask can't be read: the cone alone");
  }
  // The byte of the mask's x: the view's first component.
  static constexpr int kByte[4] = {2, 1, 0, 3};
  const int component = mask ? int(mask->desc.swizzle[0]) : 0;
  const int byte = component < 4 ? kByte[component] : 2;
  std::vector<uint32_t> texels(kSize * kSize);
  for (uint32_t y = 1; y + 1 < kSize; y++) {
    for (uint32_t x = 1; x + 1 < kSize; x++) {
      const float u = (float(x) + 0.5f) / kSize, v = (float(y) + 0.5f) / kSize;
      const float c = 1.0f / std::hypot(1.0f, (2.0f * u - 1.0f) * beam_shape_.half_extent[0],
                                        (1.0f - 2.0f * v) * beam_shape_.half_extent[1]);
      float light = std::clamp((c - beam_shape_.cone[0]) * beam_shape_.cone[1], 0.0f, 1.0f) * c;
      if (read) {
        const uint32_t row = uint32_t(v * float(image->desc.height));
        const uint32_t column = uint32_t(u * float(image->desc.width));
        light *= static_cast<const uint8_t*>(from.pBits)[row * from.Pitch + column * 4 + byte] /
                 255.0f;
      }
      texels[y * kSize + x] = Gray(std::sqrt(light));
    }
  }
  if (read) {
    image->texture->UnlockRect(0);
  }
  beams_[which] = MakeTexture(kSize, kSize, texels);
  if (which == 1) {
    beam_mask_ = image;
  }
}

// The reach: sqrt(h / w / 1.6 * falloff), w to 150 units across, h / (h + 4)
// down. Black behind the light (w = 0) and at its far end.
void Backend::MakeReach() {
  if (reach_) {
    return;
  }
  constexpr uint32_t kWidth = 512, kHeight = 64;
  std::vector<uint32_t> texels(kWidth * kHeight);
  for (uint32_t y = 0; y < kHeight; y++) {
    const float v = (float(y) + 0.5f) / kHeight;
    const float h = std::max(4.0f * v / (1.0f - v) - 4.0f * 0.5f / kHeight, 0.0f);
    for (uint32_t x = 1; x < kWidth; x++) {
      const float u = (float(x) + 0.5f) / kWidth, w = u * 150.0f;
      const float* f = beam_shape_.falloff;
      const float fade = std::clamp((1.0f - u) * 5.0f, 0.0f, 1.0f);
      const float light =
          std::min(h / w / 1.6f, 1.0f) / std::max(f[0] * w * w + f[1] * w + f[2], 1e-3f) * fade;
      texels[y * kWidth + x] = Gray(std::sqrt(light));
    }
  }
  reach_ = MakeTexture(kWidth, kHeight, texels);
}

// A stage's texture coordinates divided by their w (ps_1_1 has no
// instruction for it).
void Backend::SetProjected(uint32_t stage, bool projected) {
  if (projected_[stage] != projected) {
    projected_[stage] = projected;
    device_->SetTextureStageState(
        stage, D3DTSS_TEXTURETRANSFORMFLAGS,
        projected ? DWORD(D3DTTFF_COUNT4) | D3DTTFF_PROJECTED : DWORD(D3DTTFF_DISABLE));
  }
}

void Backend::ApplyTextureSet(const TextureSetObject* set, bool vertex_stage,
                              const ShaderObject* shader) {
  if (vertex_stage) {
    if (set && set->view_count) {
      WarnOnce("a vertex shader's textures (no vertex texture fetch): not bound");
    }
    return;
  }
  const uint32_t count = set ? set->view_count : 0;
  // The four stages, each the binding the shader's table gives it.
  for (uint32_t stage = 0; stage < 4; stage++) {
    IDirect3DBaseTexture9* texture = nullptr;
    const uint32_t i = shader && shader->stages[stage] >= 0 ? shader->stages[stage] : ~0u;
    if (redirected_ && stage == 0 && pipeline_->fixed_declaration &&
        (i == ~0u || PaintOnly(shader))) {
      SetOwnSampler(0, white_.Get(), true);
      continue;
    }
    if (redirected_ && stage > 0) {
      // Remix takes the first texture as the surface's color.
      SetProjected(stage, false);
      SetTexture(stage, nullptr);
      continue;
    }
    SetProjected(stage, i == kBeam || i == kBeamMasked);
    if (i >= kBeam && i <= kReach) {
      if (i == kReach) {
        MakeReach();
        texture = reach_.Get();
      } else {
        MakeBeam(i - kBeam, i == kBeamMasked && count ? set->views[count - 1] : nullptr);
        texture = beams_[i - kBeam].Get();
      }
      SetOwnSampler(stage, texture, true);
      continue;
    }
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
          SetSamplerState(stage, D3DSAMPLERSTATETYPE(s), value);
        }
      }
    } else if (textures_[stage] == nullptr) {
      continue;
    }
    SetTexture(stage, texture);
  }
}

bool Backend::FlushDraw() {
  PipelineObject* p = pipeline_;
  if (!p) {
    return false;
  }
  if (options_.remix) {
    Redirect(*p);
    if (redirected_ && p->vertex->family == Family::kBillboards) {
      // The light glows, left out: some 200 draws that change every frame, each a new
      // mesh to Remix, which runs out of its buffer slots and drops what comes after.
      return false;
    }
    if (redirected_ && p->vertex->family == Family::kCourse && !p->desc.z_enable) {
      // The sky, drawn first without a depth test: a shell around the camera. Given
      // to Remix, rays miss what's drawn after it, and light from outside is shut out.
      return false;
    }
    if (redirected_ && !ITC_FLAG(remix_skip).empty()) {
      static const std::string skip = ITC_FLAG(remix_skip);
      const Family f = p->vertex->family;
      const char* name = f == Family::kCourse    ? "course"
                         : f == Family::kCars    ? "cars"
                         : f == Family::kSprites ? "sprites"
                                                 : nullptr;
      if (name && skip.find(name) != std::string::npos) {
        return false;
      }
    }
  }
  const bool timed = debug::SlowFrames_On();
  const bool fixed = redirected_ && p->fixed_declaration;
  if (fixed) {
    BindFixedFunction(*p);
  } else if (pipeline_dirty_) {
    const uint64_t start = timed ? __rdtsc() : 0;
    IDirect3DVertexShader9* vs = p->vertex->vertex.Get();
    if (bound_vertex_shader_ != vs) {
      device_->SetVertexShader(vs);
      bound_vertex_shader_ = vs;
    }
    IDirect3DPixelShader9* ps = p->pixel ? p->pixel->pixel.Get()
                                         : clear_.Get();  // depth only: no color written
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
  if (!p->pixel && !fixed) {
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
  // (Reversed with the depth of --remix's fixed-function draws, BindFixedFunction.)
  const float side = redirected_ && pipeline_ && pipeline_->fixed_declaration ? -1.0f : 1.0f;
  SetState(D3DRS_DEPTHBIAS, FloatBits(side * bias_constant_ / 16777216.0f));
  SetState(D3DRS_SLOPESCALEDEPTHBIAS, FloatBits(side * bias_slope_));
  // The alpha test: passed where alpha compares so with the reference.
  const bool test = p->pixel && p->pixel->alpha_test_slot >= 0 && alpha_function_ != 7;
  SetState(D3DRS_ALPHATESTENABLE, test ? TRUE : FALSE);
  if (test) {
    SetState(D3DRS_ALPHAFUNC, alpha_function_ + 1);
    SetState(D3DRS_ALPHAREF,
             DWORD(std::lround(std::clamp(alpha_reference_, 0.0f, 1.0f) * 255.0f)));
  }
  if (streams_dirty_ && !p->instanced) {
    const uint64_t start = timed ? __rdtsc() : 0;
    for (uint32_t b = 0; b < vertex_buffer_count_ && vertex_buffer_; b++) {
      IDirect3DVertexBuffer9* buffer = VertexBufferOf(*vertex_buffer_);
      if (!buffer) {
        return false;
      }
      SetStream(b, buffer, UINT(vertex_offsets_[b]), p->strides[b]);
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
  IDirect3DVertexBuffer9* expanded =
      vertex_buffer_ ? Expanded(*vertex_buffer_, uint32_t(vertex_offsets_[0]),
                                pipeline_->strides[0], first_instance + instances)
                     : nullptr;
  if (!expanded || vertices != 6) {
    WarnOnce("an instanced draw that couldn't be expanded: not drawn");
    return;
  }
  SetStream(0, expanded, 0, pipeline_->strides[0] + 8);
  device_->DrawPrimitive(D3DPT_TRIANGLELIST, first_instance * 6, instances * 2);
  streams_dirty_ = true;
}

// --remix_dump: how each draw of a frame is given to Remix, for finding the ones it drops.
void Backend::LogRemixDraw(const RemixMesh& mesh, UINT primitives) {
  auto state = [this](D3DRENDERSTATETYPE s) {
    DWORD value = 0;
    device_->GetRenderState(s, &value);
    return value;
  };
  ComPtr<IDirect3DBaseTexture9> base;
  ComPtr<IDirect3DTexture9> texture;
  D3DSURFACE_DESC desc{};
  device_->GetTexture(0, &base);
  if (base && SUCCEEDED(base.As(&texture))) {
    texture->GetLevelDesc(0, &desc);
  }
  ITC_LOG_INFO("DX9 FF: remix draw: {} {} at {} {} {} size {} topology {} blend {} {}/{} alpha test {} func {} ref {} z {} "
               "write {} func {} cull {} mask {:X} factor {:08X} texture {:08X} {}x{} levels {} "
               "usage {:X} pool {} vertices {} primitives {}",
               remix_draw_, pipeline_->vertex->name, mesh.center[0], mesh.center[1], mesh.center[2],
               mesh.radius, int(pipeline_->primitive), state(D3DRS_ALPHABLENDENABLE),
               state(D3DRS_SRCBLEND), state(D3DRS_DESTBLEND), state(D3DRS_ALPHATESTENABLE),
               state(D3DRS_ALPHAFUNC), state(D3DRS_ALPHAREF), state(D3DRS_ZENABLE),
               state(D3DRS_ZWRITEENABLE), state(D3DRS_ZFUNC), state(D3DRS_CULLMODE),
               state(D3DRS_COLORWRITEENABLE), state(D3DRS_TEXTUREFACTOR), uint32_t(desc.Format),
               desc.Width, desc.Height, base ? base->GetLevelCount() : 0, desc.Usage,
               int(desc.Pool), mesh.vertex_count, primitives);
}

namespace {
float HalfToFloat(uint16_t h) {
  const uint32_t exponent = (h >> 10) & 31, mantissa = h & 1023;
  const float value = exponent == 0 ? std::ldexp(float(mantissa), -24)
                                    : std::ldexp(float(mantissa | 1024), int(exponent) - 25);
  return h & 0x8000 ? -value : value;
}
}  // namespace

const Backend::RemixMesh* Backend::RemixMeshOf(UINT start, UINT count, int32_t base_vertex) {
  const ShaderObject& shader = *pipeline_->vertex;
  const uint32_t stride = pipeline_->strides[0];
  BufferObject& vertices = *vertex_buffer_;
  BufferObject& indices = *index_buffer_;
  const RemixMeshKey key{&vertices, vertices.uploads, vertex_offsets_[0], &indices,
                         indices.uploads, start, count, base_vertex, &shader};
  if (auto it = remix_meshes_.find(key); it != remix_meshes_.end()) {
    return it->second.vertices ? &it->second : nullptr;
  }
  RemixMesh& mesh = remix_meshes_[key];  // (empty if it fails: not tried again)
  if (!remix_mesh_declaration_) {
    const D3DVERTEXELEMENT9 elements[] = {
        {0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0},
        {0, 12, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_NORMAL, 0},
        {0, 24, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0},
        D3DDECL_END()};
    device_->CreateVertexDeclaration(elements, &remix_mesh_declaration_);
  }
  const VertexAttribute* position = nullptr;
  const VertexAttribute* normal = nullptr;
  const VertexAttribute* uv = nullptr;
  for (const VertexAttribute& a : shader.all_attributes) {
    if (a.binding == 0) {
      position = a.location == 0 ? &a : position;
      normal = a.location == 1 ? &a : normal;
      uv = a.location == uint32_t(4 + shader.first_uv) ? &a : uv;
    }
  }
  IDirect3DVertexBuffer9* from_vertices = VertexBufferOf(vertices);
  IDirect3DIndexBuffer9* from_indices = IndexBufferOf(indices, index_32bit_);
  void* in_indices = nullptr;
  uint8_t* in_vertices = nullptr;
  if (!position || !from_vertices || !from_indices ||
      FAILED(from_indices->Lock(0, 0, &in_indices, D3DLOCK_READONLY))) {
    return nullptr;
  }
  std::vector<uint32_t> from(count);
  for (UINT i = 0; i < count; i++) {
    from[i] = uint32_t(base_vertex) + (index_32bit_
                                           ? static_cast<const uint32_t*>(in_indices)[start + i]
                                           : static_cast<const uint16_t*>(in_indices)[start + i]);
  }
  from_indices->Unlock();
  const uint64_t limit = (vertices.desc.size - vertex_offsets_[0]) / stride;
  std::vector<uint32_t> used = from;
  std::sort(used.begin(), used.end());
  used.erase(std::unique(used.begin(), used.end()), used.end());
  if (used.empty() || used.back() >= limit ||
      FAILED(from_vertices->Lock(0, 0, reinterpret_cast<void**>(&in_vertices), D3DLOCK_READONLY))) {
    return nullptr;
  }
  std::vector<std::array<float, 8>> out(used.size());
  auto read = [&](const VertexAttribute* a, const uint8_t* vertex, float* to, int components) {
    const uint8_t* at = vertex + a->offset;
    const bool half = a->format == Format::kR16G16Float || a->format == Format::kR16G16B16A16Float;
    for (int c = 0; c < components; c++) {
      if (half) {
        uint16_t h;
        std::memcpy(&h, at + c * 2, 2);
        to[c] = HalfToFloat(h);
      } else {
        std::memcpy(&to[c], at + c * 4, 4);
      }
    }
  };
  for (size_t i = 0; i < used.size(); i++) {
    const uint8_t* vertex = in_vertices + vertex_offsets_[0] + size_t(used[i]) * stride;
    read(position, vertex, &out[i][0], 3);
    if (normal) {
      read(normal, vertex, &out[i][3], 3);
    }
    if (uv) {
      read(uv, vertex, &out[i][6], 2);
    }
  }
  from_vertices->Unlock();
  remix_mesh_vertices_ += used.size();
  remix_range_vertices_ += used.back() - used.front() + 1;
  std::vector<uint32_t> to(count);
  for (UINT i = 0; i < count; i++) {
    to[i] = uint32_t(std::lower_bound(used.begin(), used.end(), from[i]) - used.begin());
  }
  if (!normal) {
    // The triangles', summed at each vertex.
    const bool strip = pipeline_->primitive == D3DPT_TRIANGLESTRIP;
    for (UINT i = 0; i + 2 < count; i += strip ? 1 : 3) {
      auto& a = out[to[i]];
      auto& b = out[to[i + 1]];
      auto& c = out[to[i + 2]];
      const float side = strip && (i & 1) ? -1.0f : 1.0f;
      const float u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
      const float v[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
      const float n[3] = {(u[1] * v[2] - u[2] * v[1]) * side, (u[2] * v[0] - u[0] * v[2]) * side,
                          (u[0] * v[1] - u[1] * v[0]) * side};
      for (int k = 0; k < 3; k++) {
        a[3 + k] += n[k];
        b[3 + k] += n[k];
        c[3 + k] += n[k];
      }
    }
  }
  for (auto& vertex : out) {
    const float length = std::hypot(vertex[3], vertex[4], vertex[5]);
    if (length > 0.0f) {
      for (int k = 3; k < 6; k++) {
        vertex[k] /= length;
      }
    } else {
      vertex[4] = 1.0f;
    }
  }
  const bool wide = used.size() > 0xFFFF;
  void* p = nullptr;
  ComPtr<IDirect3DVertexBuffer9> made;
  if (FAILED(device_->CreateVertexBuffer(UINT(out.size() * 32), D3DUSAGE_WRITEONLY, 0,
                                         D3DPOOL_MANAGED, &made, nullptr)) ||
      FAILED(made->Lock(0, 0, &p, 0))) {
    return nullptr;
  }
  std::memcpy(p, out.data(), out.size() * 32);
  made->Unlock();
  if (FAILED(device_->CreateIndexBuffer(count * (wide ? 4 : 2), D3DUSAGE_WRITEONLY,
                                        wide ? D3DFMT_INDEX32 : D3DFMT_INDEX16, D3DPOOL_MANAGED,
                                        &mesh.indices, nullptr)) ||
      FAILED(mesh.indices->Lock(0, 0, &p, 0))) {
    return nullptr;
  }
  for (UINT i = 0; i < count; i++) {
    if (wide) {
      static_cast<uint32_t*>(p)[i] = to[i];
    } else {
      static_cast<uint16_t*>(p)[i] = uint16_t(to[i]);
    }
  }
  mesh.indices->Unlock();
  float low[3], high[3];
  for (int k = 0; k < 3; k++) {
    low[k] = high[k] = out[0][k];
    for (const auto& vertex : out) {
      low[k] = std::min(low[k], vertex[k]);
      high[k] = std::max(high[k], vertex[k]);
    }
    mesh.center[k] = (low[k] + high[k]) / 2;
  }
  mesh.radius = std::hypot(high[0] - low[0], high[1] - low[1], high[2] - low[2]) / 2;
  mesh.vertices = made;
  mesh.vertex_count = UINT(out.size());
  return &mesh;
}

// The instances at `offset` of a buffer, each repeated for its quad's six
// vertices with the corner's signs after it: made once, again when the buffer
// changes or more are drawn.
IDirect3DVertexBuffer9* Backend::Expanded(BufferObject& b, uint32_t offset, uint32_t stride,
                                          uint32_t instances) {
  if (b.expanded && b.expanded_offset == offset && b.expanded_count >= instances) {
    return b.expanded.Get();
  }
  const uint32_t count = uint32_t((b.desc.size - offset) / stride);
  std::vector<uint8_t> copy;
  const uint8_t* from = b.memory.get();
  if (!from) {
    copy.resize(b.desc.size);
    if (!FillFrom(b, copy.data())) {
      return nullptr;
    }
    from = copy.data();
  }
  if (count < instances || !count) {
    return nullptr;
  }
  b.expanded.Reset();
  uint8_t* out = nullptr;
  if (FAILED(device_->CreateVertexBuffer(count * 6 * (stride + 8), D3DUSAGE_WRITEONLY, 0,
                                         D3DPOOL_MANAGED, &b.expanded, nullptr)) ||
      FAILED(b.expanded->Lock(0, 0, reinterpret_cast<void**>(&out), 0))) {
    b.expanded.Reset();
    return nullptr;
  }
  // Two triangles of the corners +right +up, -right +up, -right -up, +right -up.
  static constexpr float kCorners[6][2] = {{1, 1}, {-1, 1}, {-1, -1}, {1, 1}, {-1, -1}, {1, -1}};
  for (uint32_t i = 0; i < count; i++) {
    for (const float(&corner)[2] : kCorners) {
      std::memcpy(out, from + offset + size_t(i) * stride, stride);
      std::memcpy(out + stride, corner, 8);
      out += stride + 8;
    }
  }
  b.expanded->Unlock();
  b.expanded_offset = offset;
  b.expanded_count = count;
  return b.expanded.Get();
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
  if (redirected_ && pipeline_->fixed_declaration && pipeline_->vertex->family != Family::kSprites) {
    const RemixMesh* mesh = RemixMeshOf(start, indices, base_vertex);
    remix_draw_++;
    if (mesh && remix_draw_ >= uint32_t(ITC_FLAG(remix_from)) &&
        remix_draw_ <= uint32_t(ITC_FLAG(remix_to))) {
      if (bound_declaration_ != remix_mesh_declaration_.Get()) {
        device_->SetVertexDeclaration(remix_mesh_declaration_.Get());
        bound_declaration_ = remix_mesh_declaration_.Get();
      }
      SetStream(0, mesh->vertices.Get(), 0, 32);
      SetIndexBuffer(mesh->indices.Get());
      device_->DrawIndexedPrimitive(pipeline_->primitive, 0, 0, mesh->vertex_count, 0, primitives);
      counts_.draws++;
      if (!ITC_FLAG(remix_dump).empty() && remix_frames_ == 599) {
        LogRemixDraw(*mesh, primitives);
      }
      streams_dirty_ = pipeline_dirty_ = true;
    }
    return;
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
  BeginOwnPass(o.surface.Get(), all, clear_.Get(), value, 1);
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

// --remix_dump: the back buffer as it's about to be shown, as a 32-bit BMP.
void Backend::DumpBackBuffer(const std::string& path) {
  D3DSURFACE_DESC desc{};
  ComPtr<IDirect3DSurface9> staging;
  D3DLOCKED_RECT locked{};
  back_buffer_->GetDesc(&desc);
  if (FAILED(device_->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format,
                                                  D3DPOOL_SYSTEMMEM, &staging, nullptr)) ||
      FAILED(device_->GetRenderTargetData(back_buffer_.Get(), staging.Get())) ||
      FAILED(staging->LockRect(&locked, nullptr, D3DLOCK_READONLY))) {
    WarnOnce("remix_dump: the back buffer couldn't be read");
    return;
  }
  BITMAPFILEHEADER file{};
  BITMAPINFOHEADER info{};
  info.biSize = sizeof(info);
  info.biWidth = LONG(desc.Width);
  info.biHeight = -LONG(desc.Height);
  info.biPlanes = 1;
  info.biBitCount = 32;
  file.bfType = 0x4D42;
  file.bfOffBits = sizeof(file) + sizeof(info);
  file.bfSize = file.bfOffBits + desc.Width * desc.Height * 4;
  std::ofstream out(path, std::ios::binary);
  out.write(reinterpret_cast<const char*>(&file), sizeof(file));
  out.write(reinterpret_cast<const char*>(&info), sizeof(info));
  for (UINT y = 0; y < desc.Height; y++) {
    out.write(static_cast<const char*>(locked.pBits) + size_t(y) * locked.Pitch, desc.Width * 4);
  }
  staging->UnlockRect();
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
  // Which of the own shaders gives the swizzle (own.hlsl). A component of the
  // view reads `select`: 0-3 the image's, 4 zero, 5 one.
  float constants[20] = {};
  IDirect3DPixelShader9* pixel = matrix_.Get();
  int select[4];
  int channel = -1;  // the one component every other reads, if there's one
  bool one_channel = true;
  for (int i = 0; i < 4; i++) {
    select[i] = int(v.desc.swizzle[i]);
    if (select[i] < 4) {
      one_channel = one_channel && (channel < 0 || channel == select[i]);
      channel = select[i];
    }
  }
  if (one_channel && channel >= 0) {
    pixel = channel == 3 ? from_alpha_.Get() : channel_.Get();
    if (channel < 3) {
      constants[channel] = 1.0f;
    }
    for (int i = 0; i < 4; i++) {
      constants[4 + i] = select[i] < 4 ? 1.0f : 0.0f;
      constants[8 + i] = select[i] == 5 ? 1.0f : 0.0f;
    }
  } else {
    for (int i = 0; i < 3; i++) {
      if (select[i] < 3) {
        constants[i * 4 + select[i]] = 1.0f;
      } else if (select[i] == 3) {
        WarnOnce("a view with alpha as one of several colors: that color 0");
      }
      constants[12 + i] = select[i] == 5 ? 1.0f : 0.0f;
    }
    constants[15] = select[3] == 5 ? 1.0f : 0.0f;
    constants[19] = select[3] == 3 ? 1.0f : 0.0f;
    if (select[3] < 3) {
      WarnOnce("a view with a color as its alpha besides others: the alpha 0");
    }
  }
  for (uint32_t level = 0; level < std::max(to.desc.levels, 1u); level++) {
    ComPtr<IDirect3DSurface9> hold;
    IDirect3DSurface9* target = LevelSurface(to, level, hold);
    if (!target) {
      continue;
    }
    const uint32_t width = std::max(to.desc.width >> level, 1u);
    const uint32_t height = std::max(to.desc.height >> level, 1u);
    BeginOwnPass(target, {0, 0, width, height}, pixel, constants, 5);
    SetOwnSampler(0, from.base, false);
    // The level read alone.
    SetSamplerState(0, D3DSAMP_MAXMIPLEVEL, level);
    DrawOwnTriangle();
    EndOwnPass();
  }
  v.copied = from.generation;
  Written(to);
  counts_.swizzle_refreshes++;
}

// The backend's own passes.

void Backend::BeginOwnPass(IDirect3DSurface9* target, const Rect& area,
                           IDirect3DPixelShader9* pixel, const float* constants, uint32_t count,
                           const float* source) {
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
  SetState(D3DRS_ALPHATESTENABLE, FALSE);
  for (uint32_t stage = 0; stage < 4; stage++) {
    SetProjected(stage, false);
  }
  SetStream(0, fullscreen_corners_.Get(), 0, 8);
  static constexpr float kWhole[4] = {0.0f, 0.0f, 1.0f, 1.0f};
  float own[8] = {-1.0f / float(std::max(area.width, 1u)), 1.0f / float(std::max(area.height, 1u))};
  std::copy_n(source ? source : kWhole, 4, own + 4);
  device_->SetVertexShaderConstantF(kOwnHalfPixel, own, 2);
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
  const float at[4] = {float(from.x) / float(source.desc.width),
                       float(from.y) / float(source.desc.height),
                       float(from.width) / float(source.desc.width),
                       float(from.height) / float(source.desc.height)};
  BeginOwnPass(dest, to, copy_.Get(), nullptr, 0, at);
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
  const float at[4] = {float(draw.area.x + draw.offset[0]) / float(source.desc.width),
                       float(draw.area.y + draw.offset[1]) / float(source.desc.height),
                       float(draw.area.width) / float(source.desc.width),
                       float(draw.area.height) / float(source.desc.height)};
  if (draw.scale == 1.0f && !draw.swap_red_blue) {
    BeginOwnPass(dest.surface.Get(), draw.area, copy_.Get(), nullptr, 0, at);
  } else {
    if (draw.scale > 1.0f) {
      WarnOnce(std::format("a resolve scaled by {} (ps_1_1's constants end at 1): by 1",
                           draw.scale));
    }
    float constants[20] = {};
    const float scale = std::min(draw.scale, 1.0f);
    constants[draw.swap_red_blue ? 2 : 0] = scale;
    constants[4 + 1] = scale;
    constants[8 + (draw.swap_red_blue ? 0 : 2)] = scale;
    constants[19] = scale;
    BeginOwnPass(dest.surface.Get(), draw.area, matrix_.Get(), constants, 5, at);
  }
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
  // The red, green and blue of v, u, an offset and y, halved (own.hlsl).
  static constexpr float kWeights[16] = {
      0.8963f, -0.2665f, 0.0f, 0.0f, 0.0f, -0.1066f, 1.0f, 0.0f,
      -0.0364f, -0.0364f, -0.0364f, 0.0f, 0.5822f, 0.5822f, 0.5822f, 1.0f};
  BeginOwnPass(target.surface.Get(), area, movie_.Get(), kWeights, 4);
  for (DWORD i = 0; i < 3; i++) {
    SetOwnSampler(i, Object(planes[i]).base, true);
  }
  DrawOwnTriangle();
  EndOwnPass();
  Written(target);
  return true;
}

bool Backend::ApplyGamma(Image*, Extent2D, const uint16_t*) {
  WarnOnce("--xbox_gamma isn't done by this renderer");
  return false;
}

// The draw ID pass (a debugging aid) needs integer or float targets.
Pipeline* Backend::GetIdPipeline(const PipelineDesc&) { return nullptr; }
void Backend::SetDrawId(uint32_t) {}

}  // namespace gpu::dx9_ff
