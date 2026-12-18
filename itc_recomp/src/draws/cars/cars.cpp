// See cars.h.

#include "draws/cars/cars.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>

#include "base/flags.h"
#include "base/log.h"
#include "command_list/command_list.h"
#include "draws/cars/car.h"
#include "draws/draws.h"
#include "guest.h"
#include "schema/scenery_lists.h"
#include "scenery_lists/scenery_lists.h"

ITC_FLAG_BOOL(scene_cars_draws, false, "ITC",
              "docs/shader-rework.md, step 4: the cars' merged parts drawn by our own programs "
              "and blocks instead of the 360 command list's replay (needs --merge_draws)");
ITC_FLAG_BOOL(scene_cars_draws_black, false, "ITC",
              "A debugging aid for --scene_cars_draws: our car draws' lights and material "
              "colors left black (their surfaces show black, to see which are ours)");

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
  uint64_t runs = 0, no_program = 0, no_mesh = 0, no_environment = 0;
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

bool Enabled() { return ITC_FLAG(scene_cars_draws); }

uint32_t MakeSegmentMesh(const SegmentStreams& in, std::span<const uint32_t> indices) {
  if (!in.declaration || in.stream_count == 0 || in.stream_count > 3) {
    return 0;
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
    return 0;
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
      return 0;
    }
    elements[to] = el;
  }
  if (!elements[0].present) {
    return 0;
  }
  std::vector<uint8_t> out(size_t(in.vertex_count) * V::kStride, 0);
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
  return draws::MakeMesh(out, V::kStride, indices);
}

void DestroySegmentMesh(uint32_t mesh) {
  if (mesh) {
    draws::DestroyMesh(mesh);
  }
}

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
    // A material sampling stage 6 without setting it draws with whatever the
    // render thread's stage 6 holds then (the mirrors' reflection, a render
    // target): not known here, so its run stays with the replay.
    if (!g.environment) {
      bool samples_6 = false;
      for (uint32_t t = 0; t < p->texture_count && t < draws::kMaxTextures; t++) {
        samples_6 |= p->stages[t] == 6;
      }
      if (samples_6) {
        g_counts.no_environment++;
        return std::nullopt;
      }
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
  const bool black = ITC_FLAG(scene_cars_draws_black);

  // The scene block: the run's lights as RecordSceneLights recorded them
  // (pixel c0-c62, host order in the slots after the chunk's header); the
  // keyed part at the hand-over.
  Pending pending;
  pending.key = run.key;
  command_list::LoadWords(run.lights + 16, pending.values.data(), 63 * 4);
  if (black) {
    for (uint32_t c = 5; c < 63; c++) {
      pending.values[c] = {};
    }
  }
  pending.scene = g_scene_blocks.Reserve();

  // The object block: each part's matrices as RecordObject recorded them
  // (c0-c7 after the chunk's header).
  std::array<Vec4, object::kSlots> parts{};
  for (uint32_t p = 0; p < object::kParts; p++) {
    if (run.part_constants[p]) {
      command_list::LoadWords(run.part_constants[p] + 16,
                              parts[p * object::kPartSlots].data(), 8 * 4);
    }
  }
  const uint32_t object_block = g_object_blocks.Take(parts[0].data(), parts.size() * 4);

  const uint32_t list = draws::OpenList(draws::Target::kAny);
  using G = schema::SceneryListsGlobals;
  for (size_t i = 0; i < run.groups.size(); i++) {
    const GroupDraw& g = run.groups[i];
    const ProgramInfo& program = programs[i];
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
    mat[material::kAlphaTest][0] = m.alpha_test ? float(kAlphaFunc) : 7.0f;
    mat[material::kAlphaTest][1] = float(m.alpha_ref & 0xFF) * (1.0f / 255.0f);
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
    d.state.cull = uint8_t(m.cull & 3);
    d.state.front_clockwise = uint8_t((m.cull >> 2) & 1);
    d.state.z_enable = 1;
    d.state.z_write = uint8_t(m.z_write != 0);
    d.state.z_func = kZFunc;
    d.state.blend = 0;  // the merged materials are opaque
    d.state.write_mask = 0xF;
    d.mesh = g.mesh;
    d.first_index = g.first_index;
    d.index_count = g.index_count;
    d.blocks[0] = 0;  // filled below (the scene block's number)
    d.blocks[1] = object_block;
    d.blocks[3] = material_block;
    d.blocks[0] = g_scene_blocks.blocks[pending.scene].block;
    // The environment: the group's own, else the one the scene leaves at
    // sampler 6 (the materials that don't set it draw with it).
    const uint32_t environment = g.environment;  // set (RecordRun refuses otherwise)
    for (uint32_t b = 0; b < program.texture_count && b < draws::kMaxTextures; b++) {
      const uint32_t stage = program.stages[b];
      draws::Texture& x = d.textures[b];
      if (stage < 3) {
        // FramePasses' head leaves stages 0-3 linear with linear mips; the
        // material sets its textures' addressing (seen at the replay's draws).
        x.min_filter = x.mag_filter = 1;
        x.mip_filter = 1;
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
  if (++g_counts.runs % 20000 == 1) {
    ITC_LOG_INFO("car draws: {} runs ours; refused: {} no program, {} no mesh, {} sampling "
                 "stage 6 unset",
                 g_counts.runs, g_counts.no_program, g_counts.no_mesh, g_counts.no_environment);
  }
  return list;
}

void OnProjectionChunk(uint32_t key, uint32_t reg, uint32_t matrix_slots, uint32_t pixel_reg,
                       uint32_t pixel_slot, uint32_t sampler, uint32_t filter, uint32_t texture) {
  if (!Enabled()) {
    return;
  }
  if (matrix_slots != 0 && reg <= 17 && reg + 4 > 14) {
    float m[16];
    command_list::LoadWords(matrix_slots, m, 16);
    for (uint32_t i = 0; i < 4; i++) {
      const uint32_t c = reg + i;
      if (c >= 14 && c <= 17) {
        Vec4 v;
        std::memcpy(v.data(), m + 4 * i, 16);
        Push(key, kKeyedShadowMatrix + c - 14, v);
      }
    }
  }
  if (pixel_slot != 0 && pixel_reg == 77) {
    Vec4 v;
    command_list::LoadWords(pixel_slot, v.data(), 4);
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
  if (!Enabled()) {
    return;
  }
  Push(key, kKeyedFlags, Vec4{on ? 1.0f : 0.0f, 0, 0, 0});
}

void HandOver() {
  if (!Enabled()) {
    return;
  }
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
}

}  // namespace draws::cars
