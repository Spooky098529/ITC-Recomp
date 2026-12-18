// See cars.h.

#include "draws/cars/cars.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <unordered_map>

#include "base/flags.h"
#include "base/log.h"
#include "command_list/command_list.h"
#include "draws/cars/car.h"
#include "draws/draws.h"
#include "guest.h"
#include "native/shaders.h"
#include "native/state.h"
#include "render/state.h"
#include "scenery_lists/batches.h"
#include "schema/scenery_lists.h"
#include "scenery_lists/scenery_lists.h"

ITC_FLAG_BOOL(scene_cars_draws_black, false, "ITC",
              "A debugging aid for our car draws (docs/shader-rework.md, steps 4 and 5): their "
              "lights and material colors left black (their surfaces show black, to see which "
              "are ours)");

namespace draws::cars {

namespace {

namespace V = draws::cars::vertex;
using Vec4 = std::array<float, 4>;

// The game's vertex shaders that normalize the normal (variants.txt's
// NORMALIZE_NORMAL: vs_04, vs_05, vs_09), by their microcode hashes as
// shaders.json has them (its hash and lookup_hash).
constexpr uint64_t kNormalizing[] = {
    0x5C74FD27B62E9881ull, 0x92D1BAEBC654F09Aull, 0xB4B2C218930C8A30ull,
};

// The keyed values (as course_frame's): the scene block's slots from
// kShadowMatrix to kFlags (VS c14-c17, PS c77, UseProjTex), then sampler
// 7's texture (its words in a vec4's bits: texture, filter).
constexpr uint32_t kKeyedShadowMatrix = 0;  // 4
constexpr uint32_t kKeyedShadowMapSize = 4;
constexpr uint32_t kKeyedFlags = 5;
constexpr uint32_t kKeyedTexture = 6;
constexpr uint32_t kKeyedAll = 7;
static_assert(scene::kShadowMapSize == scene::kShadowMatrix + 4 &&
              scene::kFlags == scene::kShadowMatrix + 5);

struct Keyed {
  Vec4 slots[kKeyedAll] = {};
};
struct Event {
  uint32_t key, index;
  Vec4 value;
};
std::vector<Event> g_events;
Keyed g_end;  // after every chunk of the frames handed over
constexpr size_t kMaxEvents = 4096;

void SortEvents() {
  std::stable_sort(g_events.begin(), g_events.end(),
                   [](const Event& a, const Event& b) { return a.key < b.key; });
}
void Fold() {
  SortEvents();
  for (const Event& e : g_events) {
    g_end.slots[e.index] = e.value;
  }
  g_events.clear();
}
void Push(uint32_t key, uint32_t index, const Vec4& value) {
  if (g_events.size() >= kMaxEvents) [[unlikely]] {
    Fold();  // the hand-over isn't being called (our draws off)
  }
  g_events.push_back({key, index, value});
}
Keyed Resolve(uint32_t key) {
  Keyed k = g_end;
  for (const Event& e : g_events) {
    if (e.key >= key) {
      break;
    }
    k.slots[e.index] = e.value;
  }
  return k;
}

// Blocks reused frame to frame by their place in the frame's order (the
// same runs come in the same order), each sent again only when its bytes
// change.
struct PooledBlock {
  uint32_t block = 0;
  bool sent = false;
  std::vector<float> bytes;
};
struct Pool {
  std::vector<PooledBlock> blocks;
  size_t used = 0;
  // The next block of the frame, given `data` (sent when it differs).
  uint32_t Take(const float* data, size_t floats) {
    if (used == blocks.size()) {
      blocks.emplace_back().block = draws::NewBlock();
    }
    PooledBlock& b = blocks[used++];
    if (!b.sent || b.bytes.size() != floats ||
        std::memcmp(b.bytes.data(), data, floats * 4) != 0) {
      draws::UpdateBlock(b.block, data, uint32_t(floats * 4));
      b.bytes.assign(data, data + floats);
      b.sent = true;
    }
    return b.block;
  }
  // A block to be filled at the hand-over (Fill).
  size_t Reserve() {
    if (used == blocks.size()) {
      blocks.emplace_back().block = draws::NewBlock();
    }
    return used++;
  }
  void Fill(size_t i, const float* data, size_t floats) {
    PooledBlock& b = blocks[i];
    if (!b.sent || b.bytes.size() != floats ||
        std::memcmp(b.bytes.data(), data, floats * 4) != 0) {
      draws::UpdateBlock(b.block, data, uint32_t(floats * 4));
      b.bytes.assign(data, data + floats);
      b.sent = true;
    }
  }
};
Pool g_scene_blocks, g_object_blocks, g_material_blocks;

// This frame's runs whose scene block and shadow map are filled at the
// hand-over.
struct Pending {
  uint32_t list = 0, key = 0;
  size_t scene = 0;  // its index in g_scene_blocks
  std::array<Vec4, scene::kSlots> values{};  // the lights part (0-62) filled
  std::vector<std::pair<uint32_t, uint32_t>> shadow_bindings;  // (draw, binding)
};
std::vector<Pending> g_pending;

struct Counts {
  uint64_t runs = 0, parts = 0, no_program = 0, no_mesh = 0;
} g_counts;
std::vector<uint64_t> g_unknown_logged;
std::vector<uint32_t> g_programs_logged;

float Float(uint32_t bits) {
  float f;
  std::memcpy(&f, &bits, 4);
  return f;
}

// A word of a stream as the 360's vertex fetch sees it (course_meshes'):
// read in the host's order, then swapped by its endian mode.
uint32_t FetchWord(const uint8_t* p, uint32_t endian) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  switch (endian & 3) {
    case 1:
      return (v & 0xFF00FF00u) >> 8 | (v & 0x00FF00FFu) << 8;
    case 2:
      return __builtin_bswap32(v);
    case 3:
      return v >> 16 | v << 16;
    default:
      return v;
  }
}

bool Normalizes(uint64_t vertex_shader) {
  return std::find(std::begin(kNormalizing), std::end(kNormalizing), vertex_shader) !=
         std::end(kNormalizing);
}

// The 360's D3DDECLTYPE values the cars' declarations use (bits 0-5 the
// fetch format, from bit 10 the swizzle), and D3DDECLUSAGE.
constexpr uint32_t kFloat2 = 0x002C23A5;    // 32_32_FLOAT, xy01
constexpr uint32_t kFloat3 = 0x002A23B9;    // 32_32_32_FLOAT, xyz1
constexpr uint32_t kFloat4 = 0x001A23A6;    // 32_32_32_32_FLOAT, xyzw
constexpr uint32_t kFloat16x4 = 0x001A2360; // 16_16_16_16_FLOAT, xyzw
constexpr uint32_t kFloat16x2 = 0x002C235F; // 16_16_FLOAT, xy01
constexpr uint32_t kD3dColor = 0x00182886;  // 8_8_8_8 normalized, swizzle zyxw
constexpr uint8_t kUsagePosition = 0, kUsageNormal = 3, kUsageTexcoord = 5, kUsageTangent = 6,
                  kUsageColor = 10;

uint32_t ElementSize(uint32_t type) {
  switch (type) {
    case kFloat2: return 8;
    case kFloat3: return 12;
    case kFloat4: return 16;
    case kFloat16x4: return 8;
    case kFloat16x2:
    case kD3dColor: return 4;
    default: return 0;
  }
}

float Half(uint32_t h) {
  const uint32_t sign = h >> 15 & 1, exponent = h >> 10 & 31, mantissa = h & 1023;
  float v;
  if (exponent == 0) {
    v = std::ldexp(float(mantissa), -24);
  } else if (exponent == 31) {
    v = mantissa ? std::numeric_limits<float>::quiet_NaN() : std::numeric_limits<float>::infinity();
  } else {
    v = std::ldexp(float(mantissa | 1024), int(exponent) - 25);
  }
  return sign ? -v : v;
}

// A half-float pair's word with x in its low 16 bits, from a fetched word:
// the 8-in-32 swap leaves the pair's first half (x) high (course_meshes').
uint32_t HalfPair(uint32_t fetched, uint32_t endian) {
  return (endian & 3) == 2 ? fetched >> 16 | fetched << 16 : fetched;
}

// An element's components as four floats (those it lacks left as given).
void Decode(const uint8_t* p, uint32_t type, uint32_t endian, float f[4]) {
  switch (type) {
    case kFloat2:
    case kFloat3:
    case kFloat4: {
      const uint32_t n = type == kFloat2 ? 2 : type == kFloat3 ? 3 : 4;
      for (uint32_t c = 0; c < n; c++) {
        f[c] = Float(FetchWord(p + 4 * c, endian));
      }
      if (n == 2) {
        f[2] = 0.0f;
        f[3] = 1.0f;
      } else if (n == 3) {
        f[3] = 1.0f;
      }
      break;
    }
    case kFloat16x4:
    case kFloat16x2: {
      const uint32_t words = type == kFloat16x4 ? 2 : 1;
      for (uint32_t w = 0; w < words; w++) {
        const uint32_t pair = HalfPair(FetchWord(p + 4 * w, endian), endian);
        f[2 * w] = Half(pair & 0xFFFF);
        f[2 * w + 1] = Half(pair >> 16);
      }
      if (words == 1) {
        f[2] = 0.0f;
        f[3] = 1.0f;
      }
      break;
    }
    case kD3dColor: {
      // The fetched word is 0xAARRGGBB; the swizzle zyxw gives r, g, b, a.
      const uint32_t w = FetchWord(p, endian);
      f[0] = float(w >> 16 & 0xFF) / 255.0f;
      f[1] = float(w >> 8 & 0xFF) / 255.0f;
      f[2] = float(w & 0xFF) / 255.0f;
      f[3] = float(w >> 24) / 255.0f;
      break;
    }
    default:
      break;
  }
}

}  // namespace

namespace {

// The segment's vertices in car.h's layout (`out`); false when its
// declaration has an element the layout doesn't take.
bool ConvertSegment(const SegmentStreams& in, std::vector<uint8_t>& out) {
  if (!in.declaration || in.stream_count == 0 || in.stream_count > 3) {
    return false;
  }
  // The declaration's elements (D3DVERTEXELEMENT9 as the library keeps
  // them: +24 the count, +52 12-byte elements: +0 the stream, +2 the
  // offset, +4 the type, +9 the usage, +10 the usage index).
  struct Element {
    bool present = false;
    uint32_t stream = 0, offset = 0, type = 0;
  };
  // By our layout's attribute: position, normal, tangent, color, uv0-2.
  Element elements[7];
  constexpr uint32_t kTo[7] = {V::kPosition, V::kNormal, V::kTangent, V::kColor,
                               V::kUv0, V::kUv1, V::kUv2};
  const uint32_t count = guest::LoadU32(in.declaration + 24);
  if (count > 32) {
    return false;
  }
  for (uint32_t i = 0; i < count; i++) {
    const uint32_t e = in.declaration + 52 + 12 * i;
    const Element el{true, guest::LoadU16(e), guest::LoadU16(e + 2), guest::LoadU32(e + 4)};
    const uint8_t usage = guest::LoadU8(e + 9), index = guest::LoadU8(e + 10);
    if (el.stream == 0xFF) {
      break;  // D3DDECL_END
    }
    int to = -1;
    if (usage == kUsagePosition && index == 0) {
      to = 0;
    } else if (usage == kUsageNormal && index == 0) {
      to = 1;
    } else if ((usage == kUsageNormal && index == 1) || (usage == kUsageTangent && index == 0)) {
      to = 2;
    } else if (usage == kUsageColor && index == 0) {
      to = 3;
    } else if (usage == kUsageTexcoord && index < 3) {
      to = 4 + index;
    }
    const uint32_t size = ElementSize(el.type);
    if (to < 0 || size == 0 || el.stream >= in.stream_count || el.offset % 4 != 0 ||
        el.offset + size > in.strides[el.stream]) {
      static int logged = 0;
      if (logged++ < 10) {
        ITC_LOG_WARN("car draws: declaration {:08X}'s element usage {}.{} (stream {} +{}, type "
                     "{:08X}) not taken: the segment has no mesh",
                     in.declaration, usage, index, el.stream, el.offset, el.type);
      }
      return false;
    }
    elements[to] = el;
  }
  if (!elements[0].present) {
    return false;
  }
  out.assign(size_t(in.vertex_count) * V::kStride, 0);
  const uint32_t e = in.endians[0];
  for (uint32_t v = 0; v < in.vertex_count; v++) {
    uint8_t* o = out.data() + size_t(v) * V::kStride;
    for (uint32_t a = 0; a < 7; a++) {
      float f[4] = {0.0f, 0.0f, 0.0f, a == 3 ? 1.0f : 0.0f};
      if (a == 3) {
        f[0] = f[1] = f[2] = 1.0f;  // no color: white
      }
      if (elements[a].present) {
        const Element& el = elements[a];
        Decode(in.bytes[el.stream] + size_t(v) * in.strides[el.stream] + el.offset, el.type,
               in.endians[el.stream], f);
      }
      if (a == 0) {
        f[3] = elements[0].type == kFloat4 ? f[3] : 1.0f;
      }
      std::memcpy(o + kTo[a], f, 16);
    }
    if (in.words_at == kNoWords) {
      continue;  // a part's own mesh: part 0, layers and offsets 0
    }
    const uint8_t* w = in.bytes[0] + size_t(v) * in.strides[0] + in.words_at;
    const uint32_t part = uint32_t(Float(FetchWord(w, e)));
    const uint32_t layers[2] = {uint32_t(Float(FetchWord(w + 4, e))),
                                uint32_t(Float(FetchWord(w + 8, e)))};
    std::memcpy(o + V::kLayers, layers, 8);
    for (uint32_t i = 0; i < 8; i++) {
      const uint32_t bits = FetchWord(w + 12 + 4 * i, e);
      std::memcpy(o + V::kOffsets01 + 4 * i, &bits, 4);
    }
    std::memcpy(o + V::kPart, &part, 4);
  }
  return true;
}

}  // namespace

uint32_t MakeSegmentMesh(const SegmentStreams& in, std::span<const uint32_t> indices) {
  std::vector<uint8_t> out;
  if (!ConvertSegment(in, out)) {
    return 0;
  }
  return draws::MakeMesh(out, V::kStride, indices);
}

void DestroySegmentMesh(uint32_t mesh) {
  if (mesh) {
    draws::DestroyMesh(mesh);
  }
}

namespace {

// FramePasses' head 15 (frame_passes/record_part3.cpp) turns Z off at
// buckets 13 and 38 until the next head (7, at buckets 16 and 41): the cars'
// lamps drawn there (the lights' layer, key 14) draw with Z off, as the
// replay drew them (seen: depth control 0x60 at those draws).
bool ZOffKey(uint32_t key) {
  return (key > 13 && key < 16) || (key > 38 && key < 41);
}

// What the frame's heads (frame_passes/record*.cpp, handed to the render
// queue at the buckets in record.cpp's kAdds) leave at a key for what a part
// draw doesn't set itself: the alpha test (render states 96 and 104; group 1
// materials don't set 96) and stages 0-3's filters (sampler states 16, 20,
// 24; no material sets them). A draw at `key` follows the last head at a
// lower bucket; below the first, the frame's last one (bucket 603, head 5)
// is still in force, with head 2's alpha function (bucket 490).
struct KeyState {
  int8_t alpha_test = -1;   // render state 96 (-1: unchanged)
  int8_t alpha_func = -1;   // 104 (gpu::CompareOp)
  int8_t filter = -1;       // stages 0-3's min and mag filter (0 point, 1 linear)
  int8_t mip_filter = -1;   // their mip filter (1 linear, 2 none)
};
struct Head {
  uint16_t bucket;
  KeyState state;
};
// Heads 1 (0, 4; filters 1), 2 (1, 4), 5 and 6 (0; filters 0, mip 2), 7 and
// 10 (1, 6), 16 and 17 (0, 6; filters 1), by bucket.
constexpr KeyState kHead1{0, 4, 1, 1}, kHead2{1, 4, -1, -1}, kHead56{0, -1, 0, 2},
    kHead7_10{1, 6, -1, -1}, kHead16_17{0, 6, 1, 1};
constexpr Head kHeads[] = {
    {4, kHead7_10},    {16, kHead7_10},  {29, kHead7_10},  {41, kHead7_10},  {50, kHead1},
    {52, kHead2},      {56, kHead1},     {58, kHead2},     {62, kHead1},     {64, kHead2},
    {68, kHead1},      {70, kHead2},     {74, kHead1},     {76, kHead2},     {80, kHead1},
    {82, kHead2},      {86, kHead1},     {88, kHead2},     {92, kHead1},     {94, kHead2},
    {98, kHead1},      {100, kHead2},    {103, kHead16_17}, {123, kHead56},  {151, kHead1},
    {153, kHead2},     {155, kHead56},   {157, kHead16_17}, {161, kHead1},   {167, kHead1},
    {269, kHead2},     {372, kHead1},    {374, kHead2},    {376, kHead56},   {378, kHead16_17},
    {382, kHead1},     {388, kHead1},    {490, kHead2},    {597, kHead56},   {603, kHead56},
};
KeyState StateAtKey(uint32_t key) {
  KeyState out{0, 4, 0, 2};  // the frame's end: heads 2 (490) and 5 (597, 603)
  for (const Head& h : kHeads) {
    if (h.bucket >= key) {
      break;
    }
    if (h.state.alpha_test >= 0) out.alpha_test = h.state.alpha_test;
    if (h.state.alpha_func >= 0) out.alpha_func = h.state.alpha_func;
    if (h.state.filter >= 0) out.filter = h.state.filter;
    if (h.state.mip_filter >= 0) out.mip_filter = h.state.mip_filter;
  }
  return out;
}

// One draw of ours: its triangles in a mesh, its program, its material
// (model, record) and what its recording set.
struct OurDraw {
  int32_t group = 0;            // the shape's group (group 1 doesn't set 96)
  uint32_t mesh = 0, first_index = 0, index_count = 0;
  ProgramInfo program;
  uint32_t model = 0, record = 0;
  uint32_t textures[4] = {};
  uint32_t environment = 0;
  uint32_t classes[2] = {};
  uint32_t blend = 0x00010001;  // render state 3's word (one, zero: opaque)
  bool own_offsets = false;     // the material's c9-c12 offsets in its block
  bool depth = false;           // the depth pre-pass's: depth only, the record's cull
};

// The texture sampler 6 holds: the last a material set (a material that
// doesn't set it draws with it, as the replay's did), in the order the game
// records them; before any, the scene's global.
uint32_t g_environment_left = 0;

// A list of `draws` sharing a scene block (the lights, the keyed values at
// `key` filled at the hand-over) and an object block.
uint32_t RecordList(uint32_t key, const float* lights, const std::array<Vec4, object::kSlots>& parts,
                    const std::vector<OurDraw>& draws) {
  const bool black = ITC_FLAG(scene_cars_draws_black);
  Pending pending;
  pending.key = key;
  std::memcpy(pending.values.data(), lights, 63 * 16);
  if (black) {
    for (uint32_t c = 5; c < 63; c++) {
      pending.values[c] = {};
    }
  }
  pending.scene = g_scene_blocks.Reserve();
  const uint32_t object_block = g_object_blocks.Take(parts[0].data(), parts.size() * 4);

  const uint32_t list = draws::OpenList(draws::Target::kAny);
  using G = schema::SceneryListsGlobals;
  const KeyState at_key = StateAtKey(key);
  for (size_t i = 0; i < draws.size(); i++) {
    const OurDraw& g = draws[i];
    const ProgramInfo& program = g.program;
    const scenery_lists::PartMaterialState m =
        scenery_lists::PartMaterialStateOf(g.model, g.record);
    // The material block.
    std::array<Vec4, material::kSlots> mat{};
    auto put = [&](uint32_t slot, const uint32_t* words) {
      for (uint32_t c = 0; c < 4; c++) {
        mat[slot][c] = Float(words[c]);
      }
    };
    put(material::kMatColorVS, m.c13);
    put(material::kBaseColor, m.pixel + 0);
    put(material::kMatParam, m.pixel + 4);
    put(material::kMatAmbientDiffuse, m.pixel + 8);
    put(material::kMatSpecularColor, m.pixel + 12);
    put(material::kModTexAlpha, m.pixel + 16);
    // The alpha test: the material's (group 0) or the frame's at the key
    // (group 1), with the function the frame's heads leave.
    const bool alpha_test = g.group == 0 ? m.alpha_test != 0 : at_key.alpha_test == 1;
    mat[material::kAlphaTest][0] = alpha_test ? float(at_key.alpha_func) : 7.0f;
    mat[material::kAlphaTest][1] = float(m.alpha_ref & 0xFF) * (1.0f / 255.0f);
    if (g.own_offsets) {
      uint32_t offsets[8], thirds[4];
      scenery_lists::PartMaterialOffsets(g.model, g.record, offsets, thirds);
      put(material::kOffsets01, offsets);
      put(material::kOffsets23, offsets + 4);
    }
    if (black) {
      mat[material::kMatColorVS] = {0, 0, 0, 1};
      mat[material::kMatAmbientDiffuse] = {0, 0, 0, 0};
      mat[material::kMatSpecularColor] = {0, 0, 0, 0};
      mat[material::kMatParam][1] = 0;
    }
    const uint32_t material_block = g_material_blocks.Take(mat[0].data(), mat.size() * 4);

    draws::Draw d{};
    d.program = draws::Program::kCars;
    d.variant = program.variant;
    const uint32_t cull = g.depth ? m.record_cull : m.cull;
    d.state.cull = uint8_t(cull & 3);
    d.state.front_clockwise = uint8_t((cull >> 2) & 1);
    d.state.z_enable = 1;
    d.state.z_write = uint8_t(m.z_write != 0);
    d.state.z_func = kZFunc;
    {
      // The blend table's word laid out as a blend control (as the course's).
      const uint32_t b = g.blend;
      d.state.src_color = uint8_t(render::BlendFactor(b & 0x1F));
      d.state.color_op = uint8_t(render::BlendOp(b >> 5 & 7));
      d.state.dst_color = uint8_t(render::BlendFactor(b >> 8 & 0x1F));
      d.state.src_alpha = uint8_t(render::BlendFactor(b >> 16 & 0x1F));
      d.state.alpha_op = uint8_t(render::BlendOp(b >> 21 & 7));
      d.state.dst_alpha = uint8_t(render::BlendFactor(b >> 24 & 0x1F));
      using F = gpu::BlendFactor;
      using O = gpu::BlendOp;
      d.state.blend = !(d.state.src_color == uint8_t(F::kOne) &&
                        d.state.dst_color == uint8_t(F::kZero) &&
                        d.state.color_op == uint8_t(O::kAdd) &&
                        d.state.src_alpha == uint8_t(F::kOne) &&
                        d.state.dst_alpha == uint8_t(F::kZero) &&
                        d.state.alpha_op == uint8_t(O::kAdd));
    }
    d.state.write_mask = 0xF;
    if (g.depth) {
      // The pre-pass (RecordShapeDepth): the depth alone, Z write on (the
      // frame's head before it), no blend.
      d.state.z_write = 1;
      d.state.blend = 0;
      d.state.src_color = d.state.src_alpha = uint8_t(gpu::BlendFactor::kOne);
      d.state.dst_color = d.state.dst_alpha = uint8_t(gpu::BlendFactor::kZero);
      d.state.color_op = d.state.alpha_op = uint8_t(gpu::BlendOp::kAdd);
      d.state.write_mask = 0;
    }
    if (ZOffKey(key)) {
      d.state.z_enable = 0;  // the pass's head turns Z off
      d.state.z_write = 0;
    }
    d.mesh = g.mesh;
    d.first_index = g.first_index;
    d.index_count = g.index_count;
    d.blocks[0] = g_scene_blocks.blocks[pending.scene].block;
    d.blocks[1] = object_block;
    d.blocks[3] = material_block;
    // The environment: the material's own, else the one sampler 6 still
    // holds (the materials that don't set it draw with it).
    if (g.environment && !g.depth) {
      g_environment_left = g.environment;
    }
    const uint32_t environment = g.environment          ? g.environment
                                 : g_environment_left ? g_environment_left
                                                      : G::sampler6_texture();
    for (uint32_t b = 0; b < program.texture_count && b < draws::kMaxTextures; b++) {
      const uint32_t stage = program.stages[b];
      draws::Texture& x = d.textures[b];
      if (stage < 4) {
        // The filters the frame's heads leave at the key (linear with linear
        // mips at the main pass's keys); the material sets its textures'
        // addressing (seen at the replay's draws).
        x.min_filter = x.mag_filter = uint32_t(at_key.filter);
        x.mip_filter = uint32_t(at_key.mip_filter);
        x.address_u = m.address_u[stage];
        x.address_v = m.address_v[stage];
        if (stage >= 2 || !g.classes[stage]) {
          x.kind = draws::TextureKind::kGameTexture;
          x.value = g.textures[stage];
        } else {
          x.kind = draws::TextureKind::kLayerClass;
          x.value = g.classes[stage];
        }
      } else if (stage == 6) {
        // Sampler 6's states as the materials set them: Min/MagFilter 4
        // (anisotropic), MaxAnisotropy 3; MipFilter none and clamped
        // addressing (the pass's).
        x.kind = draws::TextureKind::kGameTexture;
        x.value = environment;
        x.min_filter = x.mag_filter = 4;
        x.max_anisotropy = 3;
        x.mip_filter = 2;
        x.address_u = x.address_v = 2;
      } else if (stage == 7) {
        x.kind = draws::TextureKind::kGameTexture;  // at the hand-over
        pending.shadow_bindings.push_back({uint32_t(i), b});
      }
    }
    draws::Add(list, d);
  }
  pending.list = list;
  g_pending.push_back(std::move(pending));
  return list;
}

// The programs' stages each draw can take (0-3, 6, 7).
bool StagesTaken(const ProgramInfo& p) {
  for (uint32_t b = 0; b < p.texture_count && b < 5; b++) {
    if (p.stages[b] > 7 || p.stages[b] == 4 || p.stages[b] == 5) {
      return false;
    }
  }
  return true;
}

// A shader object's microcode hash (as part_batches.cpp's), kept by the
// object's address and its microcode's address and size.
struct ShaderKey {
  uint32_t object, address, size;
  bool operator==(const ShaderKey&) const = default;
};
struct ShaderKeyHash {
  size_t operator()(const ShaderKey& k) const {
    return size_t(k.object) * 0x9E3779B1u ^ size_t(k.address) * 31u ^ k.size;
  }
};
std::unordered_map<ShaderKey, uint64_t, ShaderKeyHash> g_shader_hashes;
uint64_t ShaderHash(uint32_t object, uint32_t address_at, uint32_t size_at) {
  if (!object) {
    return 0;
  }
  const uint32_t address = guest::LoadU32(object + address_at);
  const uint32_t size = guest::LoadU32(object + size_at);
  const ShaderKey key{object, address, size};
  if (auto it = g_shader_hashes.find(key); it != g_shader_hashes.end()) {
    return it->second;
  }
  const uint32_t physical = native::GpuPhysicalAddress(address);
  uint64_t hash = 0;
  if (size != 0 && size <= native::kPhysicalMemorySize &&
      physical <= native::kPhysicalMemorySize - size) {
    hash = native::MicrocodeHash(native::PhysicalHostAddress(physical), size);
  }
  if (g_shader_hashes.size() > 65536) {
    g_shader_hashes.clear();
  }
  g_shader_hashes.emplace(key, hash);
  return hash;
}

// --- A part's shape as a mesh of ours (step 5) ---

struct PartMaterialMesh {
  uint32_t record = 0, index_buffer = 0, primitive_type = 0, draw_count = 0;
  uint32_t first_index = 0, index_count = 0;
};
struct PartMesh {
  uint32_t mesh = 0;
  uint32_t buffers[3] = {};
  uint32_t words[3][2] = {};  // the streams' headers' +24 and +28
  uint32_t declaration = 0;
  std::vector<PartMaterialMesh> materials;  // both groups', group 0's first
  uint64_t used = 0;
  bool failed = false;
  bool skinned = false;  // `mesh` a frame mesh, made for each draw
};
struct PartKey {
  uint32_t model, shape;
  bool operator==(const PartKey&) const = default;
};
struct PartKeyHash {
  size_t operator()(const PartKey& k) const { return size_t(k.model) * 0x9E3779B1u ^ k.shape; }
};
std::unordered_map<PartKey, PartMesh, PartKeyHash> g_part_meshes;
uint64_t g_part_frame = 0;  // hand-overs so far
constexpr uint64_t kPartMeshUnused = 1800;  // hand-overs a mesh is kept unused

// Whether `mesh` was made from the shape as it is now.
bool PartMeshCurrent(const PartMesh& mesh, const scenery_lists::PartShape& shape,
                     const scenery_lists::PartShape& shape1) {
  if (mesh.declaration != shape.declaration) {
    return false;
  }
  for (uint32_t k = 0; k < shape.streams; k++) {
    if (mesh.buffers[k] != shape.buffers[k] ||
        guest::LoadU32(shape.buffers[k] + 24) != mesh.words[k][0] ||
        guest::LoadU32(shape.buffers[k] + 28) != mesh.words[k][1]) {
      return false;
    }
  }
  const uint32_t count = uint32_t(std::max(shape.count, 0) + std::max(shape1.count, 0));
  if (mesh.materials.size() != count) {
    return false;
  }
  for (uint32_t i = 0; i < count; i++) {
    const bool first = i < uint32_t(std::max(shape.count, 0));
    const uint32_t record = first ? shape.first + 512 * i
                                  : shape1.first + 512 * (i - uint32_t(std::max(shape.count, 0)));
    const PartMaterialMesh& m = mesh.materials[i];
    if (m.record != record || guest::LoadU32(record + 352 + 24) != m.index_buffer) {
      return false;
    }
  }
  return true;
}

// The shape's mesh, made (again) when there's none or the shape changed;
// null where it can't be made (skinned, an element or index buffer it
// doesn't read).
// A skinned shape's streams are the morph's or skin's output (Model::
// MorphShape, Model::SkinShape: blended in place before the draw, written
// anew for each draw), so its vertices are read again for each draw, into a
// frame mesh.
const PartMesh* PartMeshFor(uint32_t model, uint32_t shape_index) {
  const auto shape = scenery_lists::PartShapeInfo(model, shape_index, 0);
  const auto shape1 = scenery_lists::PartShapeInfo(model, shape_index, 1);
  if (!shape || !shape1) {
    return nullptr;
  }
  PartMesh& mesh = g_part_meshes[{model, shape_index}];
  mesh.used = g_part_frame;
  if (!shape->skinned && !mesh.skinned && (mesh.mesh || mesh.failed) &&
      PartMeshCurrent(mesh, *shape, *shape1)) {
    return mesh.mesh ? &mesh : nullptr;
  }
  if (mesh.mesh && !mesh.skinned) {
    DestroySegmentMesh(mesh.mesh);
  }
  mesh = PartMesh{};
  mesh.used = g_part_frame;
  mesh.skinned = shape->skinned;
  mesh.declaration = shape->declaration;
  const uint32_t* buffers = shape->skinned ? shape->skinned_buffers : shape->buffers;
  // Kept as failed (made again only when the shape changes).
  mesh.failed = true;
  SegmentStreams in;
  in.declaration = shape->declaration;
  in.stream_count = shape->streams;
  in.words_at = kNoWords;
  uint32_t vertices = UINT32_MAX;
  for (uint32_t k = 0; k < shape->streams; k++) {
    const uint32_t header = buffers[k];
    mesh.buffers[k] = header;
    if (!header || shape->strides[k] == 0) {
      return nullptr;
    }
    mesh.words[k][0] = guest::LoadU32(header + 24);
    mesh.words[k][1] = guest::LoadU32(header + 28);
    const uint32_t size = (mesh.words[k][1] >> 2 & 0xFFFFFF) * 4;
    in.endians[k] = mesh.words[k][1] & 3;
    in.strides[k] = shape->strides[k];
    in.bytes[k] = guest::PlainRange(mesh.words[k][0] & ~3u, size);
    if (!in.bytes[k]) {
      return nullptr;
    }
    vertices = std::min(vertices, size / shape->strides[k]);
  }
  if (vertices == 0 || vertices == UINT32_MAX) {
    return nullptr;
  }
  in.vertex_count = vertices;
  std::vector<uint32_t> indices;
  const scenery_lists::PartShape* shapes[2] = {&*shape, &*shape1};
  for (const scenery_lists::PartShape* sh : shapes) {
    for (int32_t j = 0; j < sh->count; j++) {
      const uint32_t record = sh->first + 512 * uint32_t(j);
      PartMaterialMesh& m = mesh.materials.emplace_back();
      m.record = record;
      m.index_buffer = guest::LoadU32(record + 352 + 24);
      const uint8_t* r = guest::PlainRange(record, 512);
      std::vector<uint32_t> triangles;
      if (!r || !scenery_batches::ReadTriangles(r, triangles)) {
        return nullptr;
      }
      for (const uint32_t t : triangles) {
        if (t >= vertices) {
          return nullptr;
        }
      }
      m.first_index = uint32_t(indices.size());
      m.index_count = uint32_t(triangles.size());
      indices.insert(indices.end(), triangles.begin(), triangles.end());
    }
  }
  if (indices.empty()) {
    return nullptr;
  }
  if (mesh.skinned) {
    std::vector<uint8_t> vertices;
    if (!ConvertSegment(in, vertices)) {
      return nullptr;
    }
    mesh.mesh = draws::FrameMesh(vertices, V::kStride, indices);
  } else {
    mesh.mesh = MakeSegmentMesh(in, indices);
  }
  if (!mesh.mesh) {
    return nullptr;
  }
  mesh.failed = false;
  return &mesh;
}

std::vector<uint64_t> g_part_unknown_logged;

}  // namespace

std::optional<uint32_t> RecordRun(const RunDraw& run) {
  if (run.groups.empty() || !run.lights) {
    return std::nullopt;
  }
  // Every group's program first: a run is drawn ours whole, or left whole.
  std::vector<ProgramInfo> programs;
  programs.reserve(run.groups.size());
  for (const GroupDraw& g : run.groups) {
    if (!g.mesh) {
      g_counts.no_mesh++;
      return std::nullopt;
    }
    const auto p = ProgramFor(g.pixel_shader, Normalizes(g.vertex_shader));
    if (!p) {
      g_counts.no_program++;
      if (std::find(g_unknown_logged.begin(), g_unknown_logged.end(), g.pixel_shader) ==
          g_unknown_logged.end()) {
        g_unknown_logged.push_back(g.pixel_shader);
        ITC_LOG_INFO("car draws: pixel shader {:016X} (vertex shader {:016X}) isn't one of ours: "
                     "its runs stay with the replay",
                     g.pixel_shader, g.vertex_shader);
      }
      return std::nullopt;
    }
    programs.push_back(*p);
    if (std::find(g_programs_logged.begin(), g_programs_logged.end(), p->variant) ==
        g_programs_logged.end()) {
      g_programs_logged.push_back(p->variant);
      ITC_LOG_INFO("car draws: pixel shader {:016X} with vertex shader {:016X}: our program "
                   "{:03X}",
                   g.pixel_shader, g.vertex_shader, p->variant);
    }
  }
  std::vector<OurDraw> draws;
  draws.reserve(run.groups.size());
  for (size_t i = 0; i < run.groups.size(); i++) {
    const GroupDraw& g = run.groups[i];
    OurDraw& d = draws.emplace_back();
    d.mesh = g.mesh;
    d.first_index = g.first_index;
    d.index_count = g.index_count;
    d.program = programs[i];
    d.model = g.model;
    d.record = g.record;
    std::copy(std::begin(g.textures), std::end(g.textures), d.textures);
    d.environment = g.environment;
    d.classes[0] = g.classes[0];
    d.classes[1] = g.classes[1];
  }
  // The run's lights as RecordSceneLights recorded them (pixel c0-c62, host
  // order in the slots after the chunk's header) and each part's matrices
  // as RecordObject recorded them (c0-c7 after its header).
  float lights[63 * 4];
  command_list::LoadWords(run.lights + 16, lights, 63 * 4);
  std::array<Vec4, object::kSlots> parts{};
  for (uint32_t p = 0; p < object::kParts; p++) {
    if (run.part_constants[p]) {
      command_list::LoadWords(run.part_constants[p] + 16,
                              parts[p * object::kPartSlots].data(), 8 * 4);
    }
  }
  const uint32_t list = RecordList(run.key, lights, parts, draws);
  if (++g_counts.runs % 20000 == 1) {
    ITC_LOG_INFO("car draws: {} runs ours; refused: {} no program, {} no mesh", g_counts.runs,
                 g_counts.no_program, g_counts.no_mesh);
  }
  return list;
}

bool PartReady(uint32_t model, uint32_t shape, const PartGroup* groups, uint32_t count) {
  const PartMesh* mesh = PartMeshFor(model, shape);
  if (!mesh) {
    g_counts.no_mesh++;
    return false;
  }
  for (uint32_t gi = 0; gi < count; gi++) {
    for (const scenery_lists::PartMaterialDraw& m : groups[gi].materials) {
      const uint64_t ps = ShaderHash(m.info.pixel_shader, 24, 64);
      const uint64_t vs = ShaderHash(m.info.vertex_shader, 48, 600);
      const auto p = ProgramFor(ps, Normalizes(vs));
      if (!p || !StagesTaken(*p) ||
          (m.info.primitive_type != 4 && m.info.primitive_type != 6)) {
        g_counts.no_program++;
        if (std::find(g_part_unknown_logged.begin(), g_part_unknown_logged.end(), ps) ==
            g_part_unknown_logged.end()) {
          g_part_unknown_logged.push_back(ps);
          ITC_LOG_INFO("car draws: a part's pixel shader {:016X} (vertex shader {:016X}, "
                       "primitive {}, blend {:08X}, {} textures) has no program of ours: the "
                       "part stays with the replay",
                       ps, vs, m.info.primitive_type, m.info.blend, m.texture_count);
        }
        return false;
      }
    }
  }
  return true;
}

uint32_t RecordPartGroup(uint32_t model, uint32_t shape, const PartGroup& group,
                         const float* object, const float* lights) {
  const PartMesh& mesh = g_part_meshes[{model, shape}];  // PartReady made it
  std::array<Vec4, object::kSlots> parts{};
  std::memcpy(parts[0].data(), object, 8 * 16);
  // The group's materials' place in the mesh: group 1's after group 0's.
  size_t first = 0;
  if (group.group == 1) {
    const auto shape0 = scenery_lists::PartShapeInfo(model, shape, 0);
    first = shape0 ? size_t(std::max(shape0->count, 0)) : 0;
  }
  std::vector<OurDraw> draws;
  draws.reserve(group.materials.size());
  for (size_t i = 0; i < group.materials.size(); i++) {
    const scenery_lists::PartMaterialDraw& m = group.materials[i];
    const PartMaterialMesh& range = mesh.materials[first + i];
    if (range.index_count == 0) {
      continue;
    }
    OurDraw& d = draws.emplace_back();
    d.mesh = mesh.mesh;
    d.first_index = range.first_index;
    d.index_count = range.index_count;
    d.program = *ProgramFor(ShaderHash(m.info.pixel_shader, 24, 64),
                            Normalizes(ShaderHash(m.info.vertex_shader, 48, 600)));
    d.model = model;
    d.record = m.record;
    std::copy(std::begin(m.textures), std::end(m.textures), d.textures);
    d.environment = m.environment;
    d.blend = m.info.blend;
    d.own_offsets = true;
    d.group = group.group;
  }
  const uint32_t list = RecordList(group.key, lights, parts, draws);
  if (++g_counts.parts % 50000 == 1) {
    ITC_LOG_INFO("car draws: {} part groups ours; refused: {} no program, {} no mesh",
                 g_counts.parts, g_counts.no_program, g_counts.no_mesh);
  }
  return list;
}

uint32_t RecordPartDepth(uint32_t model, uint32_t shape, const PartGroup& group,
                         const float* object, const float* lights) {
  const PartMesh& mesh = g_part_meshes[{model, shape}];  // PartReady made it
  std::array<Vec4, object::kSlots> parts{};
  std::memcpy(parts[0].data(), object, 8 * 16);
  std::vector<OurDraw> draws;
  for (size_t i = 0; i < group.materials.size(); i++) {
    const scenery_lists::PartMaterialDraw& m = group.materials[i];
    const PartMaterialMesh& range = mesh.materials[i];  // group 0's come first
    // RecordShapeDepth's materials (mask 0, none flagged): those without
    // the alpha test.
    if (range.index_count == 0 || m.info.render_state_96 != 0) {
      continue;
    }
    OurDraw& d = draws.emplace_back();
    d.mesh = mesh.mesh;
    d.first_index = range.first_index;
    d.index_count = range.index_count;
    d.program = *ProgramFor(ShaderHash(m.info.pixel_shader, 24, 64),
                            Normalizes(ShaderHash(m.info.vertex_shader, 48, 600)));
    d.model = model;
    d.record = m.record;
    std::copy(std::begin(m.textures), std::end(m.textures), d.textures);
    d.environment = m.environment;
    d.own_offsets = true;
    d.depth = true;
  }
  return RecordList(group.key, lights, parts, draws);
}

void OnProjectionChunk(uint32_t key, uint32_t reg, const float* matrix, uint32_t pixel_reg,
                       const float* pixel, uint32_t sampler, uint32_t filter, uint32_t texture) {
  if (matrix && reg <= 17 && reg + 4 > 14) {
    const float* m = matrix;
    for (uint32_t i = 0; i < 4; i++) {
      const uint32_t c = reg + i;
      if (c >= 14 && c <= 17) {
        Vec4 v;
        std::memcpy(v.data(), m + 4 * i, 16);
        Push(key, kKeyedShadowMatrix + c - 14, v);
      }
    }
  }
  if (pixel && pixel_reg == 77) {
    Vec4 v;
    std::memcpy(v.data(), pixel, 16);
    Push(key, kKeyedShadowMapSize, v);
  }
  if (sampler == 7) {
    const uint32_t words[4] = {texture, filter, 0, 0};
    Vec4 v;
    std::memcpy(v.data(), words, 16);
    Push(key, kKeyedTexture, v);
  }
}

void OnUseProjTex(uint32_t key, bool on) {
  Push(key, kKeyedFlags, Vec4{on ? 1.0f : 0.0f, 0, 0, 0});
}

void HandOver() {
  SortEvents();
  for (Pending& p : g_pending) {
    const Keyed k = Resolve(p.key);
    for (uint32_t i = 0; i < 6; i++) {
      p.values[scene::kShadowMatrix + i] = k.slots[i];
    }
    g_scene_blocks.Fill(p.scene, p.values[0].data(), p.values.size() * 4);
    uint32_t words[4];
    std::memcpy(words, k.slots[kKeyedTexture].data(), 16);
    for (const auto& [draw, binding] : p.shadow_bindings) {
      if (draws::Draw* d = draws::AddedDraw(p.list, draw)) {
        draws::Texture& x = d->textures[binding];
        x.kind = draws::TextureKind::kGameTexture;
        x.value = words[0];
        x.min_filter = x.mag_filter = words[1];
        x.mip_filter = 2;
      }
    }
  }
  g_pending.clear();
  Fold();
  g_scene_blocks.used = g_object_blocks.used = g_material_blocks.used = 0;
  // The parts' meshes not drawn for a while (their car gone) freed.
  if (++g_part_frame % 600 == 0) {
    for (auto it = g_part_meshes.begin(); it != g_part_meshes.end();) {
      if (it->second.used + kPartMeshUnused < g_part_frame) {
        if (!it->second.skinned) {
          DestroySegmentMesh(it->second.mesh);  // (a frame mesh went with its packet)
        }
        it = g_part_meshes.erase(it);
      } else {
        ++it;
      }
    }
  }
}

}  // namespace draws::cars
