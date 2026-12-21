// See course_draws.h.

#include "draws/course_draws.h"

#include <array>
#include <cstring>
#include <unordered_map>
#include <string>
#include <string_view>
#include <vector>

#include "base/flags.h"
#include "base/int_hash.h"
#include "base/log.h"
#include "draws/course.h"
#include "draws/course_frame.h"
#include "draws/course_meshes.h"
#include "draws/draws.h"
#include "render/state.h"
#include "scenery_lists/batches.h"


ITC_FLAG_BOOL(scene_course_no_alpha_test, false, "ITC",
              "A debugging aid for our course draws: their alpha test off");
ITC_FLAG_INT32(scene_course_z_func, -1, "ITC",
               "A debugging aid for our course draws: their depth function (a "
               "gpu::CompareOp; -1 the pass's)");
ITC_FLAG_STRING(scene_course_draws_only, "", "ITC",
                "A debugging aid for our course draws: only programs whose name "
                "(\"<kind> pair <n>\", the kind as draws/course.h's KindName, e.g. "
                "\"lit_projected pair 2008\") contains this text are drawn; the others "
                "aren't drawn at all");

namespace draws::course_draws {

namespace {

namespace material = draws::course::material;
using draws::course::Kind;

std::vector<uint32_t> g_spare_blocks;

}  // namespace

// A lone material's block (by its record; a record's words are the same in
// every pass, and a model loaded again over the address finds its bytes
// differing and sends them).
struct LoneBlock {
  uint32_t block = 0;
  bool sent = false;
  float bytes[material::kSlots * 4] = {};
};

namespace {

// (Never erased: kept draws hold pointers to its entries.)
std::unordered_map<uint32_t, LoneBlock, base::IntHash> g_lone_blocks;

// This frame's draws whose projection textures (samplers 8-11) are filled
// at the hand-over: their list and index, camera pass and first projection
// binding.
struct Pending {
  uint32_t list, index, camera_pass, binding;
};
std::vector<Pending> g_pending;

// Each shared pair's program logged once, with its shader objects.
bool g_pair_logged[64] = {};

Counts g_counts;

// A draw's first binding of samplers 8-11 (UINT32_MAX: none).
uint32_t ProjectionBinding(const draws::Draw& d) {
  const draws::course::TextureStages t = draws::course::TexturesOf(d.course);
  for (uint32_t i = 0; i < t.count && i < draws::kMaxTextures; i++) {
    const uint32_t stage = t.stages[i];
    if (stage >= course_frame::kProjectionSamplerFirst &&
        stage < course_frame::kProjectionSamplerFirst + course_frame::kProjectionSamplers) {
      return i;
    }
  }
  return UINT32_MAX;
}

float Float(uint32_t bits) {
  float f;
  std::memcpy(&f, &bits, 4);
  return f;
}

}  // namespace

HeadState HeadBefore(uint32_t key) {
  // FramePasses::Record's adds of heads 1, 2, 5, 6, 16 and 17 (kAdds in
  // frame_passes/record.cpp): the key and the state the head sets.
  struct Head {
    uint32_t key;
    HeadState state;
  };
  static constexpr HeadState kOne{true, false, false, 4};    // head 1
  static constexpr HeadState kTwo{true, true, true, 4};      // head 2
  static constexpr HeadState kFive{false, true, false, 4};   // heads 5 and 6
  static constexpr HeadState kSixteen{false, false, false, 6};  // heads 16 and 17
  static constexpr Head kHeads[] = {
      {50, kOne},      {52, kTwo},      {56, kOne},      {58, kTwo},  {62, kOne},
      {64, kTwo},      {68, kOne},      {70, kTwo},      {74, kOne},  {76, kTwo},
      {80, kOne},      {82, kTwo},      {86, kOne},      {88, kTwo},  {92, kOne},
      {94, kTwo},      {98, kOne},      {100, kTwo},     {103, kSixteen},
      {123, kFive},    {151, kOne},     {153, kTwo},     {155, kFive}, {157, kSixteen},
      {161, kOne},     {167, kOne},     {269, kTwo},     {372, kOne}, {374, kTwo},
      {376, kFive},    {378, kSixteen}, {382, kOne},     {388, kOne}, {490, kTwo},
      {597, kFive},    {603, kFive},
  };
  HeadState state = kOne;
  for (const Head& h : kHeads) {
    if (h.key > key) {
      break;
    }
    state = h.state;
  }
  return state;
}

bool Enabled() { return true; }

const Counts& CountsSoFar() { return g_counts; }

void ReleaseBlock(uint32_t block) {
  if (block) {
    g_spare_blocks.push_back(block);
  }
}

LoneBlock* LoneBlockOf(uint32_t record) {
  LoneBlock& b = g_lone_blocks[record];
  if (!b.block) {
    b.block = draws::NewBlock();
  }
  return &b;
}

uint32_t SendMaterial(const scenery_batches::Group* group, LoneBlock* lone,
                      const float bytes[kMaterialFloats]) {
  constexpr size_t kBytes = sizeof(float) * kMaterialFloats;
  if (group) {
    const scenery_batches::Group& g = *group;
    if (!g.material_block) {
      if (!g_spare_blocks.empty()) {
        g.material_block = g_spare_blocks.back();
        g_spare_blocks.pop_back();
      } else {
        g.material_block = draws::NewBlock();
      }
      g.material_sent = false;
    }
    static_assert(sizeof(g.material_bytes) == kBytes);
    if (!g.material_sent || std::memcmp(g.material_bytes, bytes, kBytes) != 0) {
      draws::UpdateBlock(g.material_block, bytes, uint32_t(kBytes));
      std::memcpy(g.material_bytes, bytes, kBytes);
      g.material_sent = true;
    }
    return g.material_block;
  }
  LoneBlock& b = *lone;
  static_assert(sizeof(b.bytes) == kBytes);
  if (!b.sent || std::memcmp(b.bytes, bytes, kBytes) != 0) {
    draws::UpdateBlock(b.block, bytes, uint32_t(kBytes));
    std::memcpy(b.bytes, bytes, kBytes);
    b.sent = true;
  }
  return b.block;
}

bool Make(const GroupDraw& in, draws::Draw& d, Refusal* why, float* material_out) {
  auto refuse = [&](Refusal r, uint64_t& count) {
    count++;
    if (why) {
      *why = r;
    }
    return false;
  };
  if (!in.vertex_object || !in.pixel_object) {
    return refuse(Refusal::kNoShaders, g_counts.no_shaders);
  }
  // The program: the kind of shader and its variant, by the shared pair the
  // record sets (a merged group's materials share it: it's in the group's
  // key).
  const draws::course::Program program = draws::course::ProgramOfPair(in.pair);
  if (program.kind == Kind::kNone) {
    return refuse(Refusal::kNoProgram, g_counts.no_program);
  }
  if (in.pair >= 2000 && in.pair < 2000 + std::size(g_pair_logged) &&
      !g_pair_logged[in.pair - 2000]) [[unlikely]] {
    g_pair_logged[in.pair - 2000] = true;
    ITC_LOG_INFO("course_draws: pair {} (objects {:08X} {:08X}): {} variant {:03X}", in.pair,
                 in.vertex_object, in.pixel_object, draws::course::KindName(program.kind),
                 program.variant);
  }
  if (const std::string& only = ITC_FLAG(scene_course_draws_only); !only.empty()) [[unlikely]] {
    const std::string name =
        std::string(draws::course::KindName(program.kind)) + " pair " + std::to_string(in.pair);
    if (name.find(only) == std::string::npos) {
      return refuse(Refusal::kNoProgram, g_counts.no_program);
    }
  }
  if (!in.world_identity && program.kind != Kind::kVertexColor && program.kind != Kind::kFog) {
    return refuse(Refusal::kNoProgram, g_counts.no_program);
  }
  const course_frame::Blocks frame = in.pass_block
                                         ? course_frame::Blocks{in.pass_block, in.lights_block}
                                         : course_frame::Current();
  if (!frame.pass || !frame.lights) {
    return refuse(Refusal::kNoBlocks, g_counts.no_blocks);
  }
  const auto range = in.group ? scenery_batches::GroupMesh(*in.shape, *in.group)
                     : in.copy ? scenery_batches::MaterialMesh(*in.copy, in.record)
                               : std::nullopt;
  if (!range) {
    return refuse(Refusal::kNoMesh, g_counts.no_mesh);
  }

  // The material block (a group's, or a lone material's): made once, sent
  // again only when its bytes change (a material's animated color; a group
  // is remade when its layers or offsets move).
  static_assert(material::kSlots * 4 == kMaterialFloats);
  std::array<float, material::kSlots * 4> m{};
  auto put = [&](uint32_t slot, const uint32_t words[4]) {
    for (uint32_t i = 0; i < 4; i++) {
      m[slot * 4 + i] = Float(words[i]);
    }
  };
  put(material::kMatColorVS, in.c13);
  put(material::kBaseColor, in.pixel + 0);
  put(material::kMatParam, in.pixel + 4);
  put(material::kMatAmbientDiffuse, in.pixel + 8);
  put(material::kMatSpecularColor, in.pixel + 12);
  put(material::kModTexAlpha, in.pixel + 16);
  if (in.has_c76) {
    put(material::kPixelC76, in.c76);
  }
  // The alpha test: on and its reference from the record (render states 96
  // and 100), its function the pass's (course.h's kAlphaFunc).
  const HeadState head = in.key ? HeadBefore(in.key) : HeadState{};
  m[material::kAlphaTest * 4 + 0] = in.alpha_test
                                        ? float(in.key ? head.alpha_func
                                                       : draws::course::kAlphaFunc)
                                        : 7.0f;
  m[material::kAlphaTest * 4 + 1] = float(in.alpha_ref & 0xFF) * (1.0f / 255.0f);
  if (ITC_FLAG(scene_course_no_alpha_test)) [[unlikely]] {
    m[material::kAlphaTest * 4 + 0] = 7.0f;  // always
  }
  // A lone material's own offsets, and the shaders told to read them.
  if (!in.group) {
    put(material::kTexOffsets, in.offsets);
    m[material::kAlone * 4 + 0] = 1.0f;
  }
  if (material_out) {
    std::memcpy(material_out, m.data(), sizeof(m));
  }
  const uint32_t material_block =
      SendMaterial(in.group, in.group ? nullptr : LoneBlockOf(in.record), m.data());

  d.program = draws::Program::kCourse;
  d.course = program;
  // The state: the record's cull and blend, the pass's depth (course.h).
  d.state.cull = uint8_t(in.cull & 3);
  d.state.front_clockwise = uint8_t((in.cull >> 2) & 1);
  d.state.z_enable = 1;
  d.state.z_write = 1;
  d.state.z_func = ITC_FLAG(scene_course_z_func) >= 0 ? uint8_t(ITC_FLAG(scene_course_z_func))
                                                     : draws::course::kZFunc;
  {
    // The blend table's word, laid out as a blend control (render/state.cpp's
    // Decode): the 360's factor and operation numbers, made the renderer's.
    const uint32_t b = in.blend_control;
    d.state.src_color = uint8_t(render::BlendFactor(b & 0x1F));
    d.state.color_op = uint8_t(render::BlendOp(b >> 5 & 7));
    d.state.dst_color = uint8_t(render::BlendFactor(b >> 8 & 0x1F));
    d.state.src_alpha = uint8_t(render::BlendFactor(b >> 16 & 0x1F));
    d.state.alpha_op = uint8_t(render::BlendOp(b >> 21 & 7));
    d.state.dst_alpha = uint8_t(render::BlendFactor(b >> 24 & 0x1F));
    using F = gpu::BlendFactor;
    using O = gpu::BlendOp;
    // Opaque when One, Zero, Add for both halves.
    d.state.blend = !(d.state.src_color == uint8_t(F::kOne) &&
                      d.state.dst_color == uint8_t(F::kZero) &&
                      d.state.color_op == uint8_t(O::kAdd) &&
                      d.state.src_alpha == uint8_t(F::kOne) &&
                      d.state.dst_alpha == uint8_t(F::kZero) &&
                      d.state.alpha_op == uint8_t(O::kAdd));
  }
  if (in.key) {
    // Not a course pass's own: the state head's Z and alpha blend.
    d.state.z_enable = d.state.z_write = head.z;
    if (!head.blend) {
      d.state.blend = 0;
    }
  }
  d.state.write_mask = 0xF;
  d.mesh = range->mesh;
  d.first_index = range->first_index;
  d.index_count = range->index_count;
  d.base_vertex = range->base_vertex;
  d.blocks[0] = frame.pass;
  d.blocks[2] = frame.lights;
  d.blocks[3] = material_block;
  // The textures in the program's binding order (course.h's TexturesOf).
  const draws::course::TextureStages t = draws::course::TexturesOf(program);
  for (uint32_t i = 0; i < t.count && i < draws::kMaxTextures; i++) {
    const uint32_t stage = t.stages[i];
    draws::Texture& x = d.textures[i];
    if (stage < 4) {
      // The record's sampler states (anisotropic Min/MagFilter, MipFilter
      // the model's).
      x.address_u = in.address_u[stage];
      x.address_v = in.address_v[stage];
      x.min_filter = x.mag_filter = in.filter;
      x.mip_filter = in.mip_filter;
      x.max_anisotropy = in.max_anisotropy;
      x.lod_bias = in.lod_bias;
    }
    if (stage < 2 && in.group) {
      x.kind = in.group->classes[stage] ? draws::TextureKind::kLayerClass
                                        : draws::TextureKind::kNone;
      x.value = in.group->classes[stage];
    } else if (stage < 4) {
      // (A lone material's stages 0 and 1 too: its own textures, layer 0.)
      x.kind = draws::TextureKind::kGameTexture;
      x.value = in.textures[stage];
    } else if (stage == 6) {
      // The environment cube the record looks up from the model's texture
      // provider; FramePasses' head 1 sets stage 6's sampler (Min/MagFilter
      // 1, MipFilter 2, AddressU and V 2).
      x.kind = draws::TextureKind::kGameTexture;
      x.value = in.environment;
      x.min_filter = x.mag_filter = 1;
      x.mip_filter = 2;
      x.address_u = x.address_v = 2;
    } else if (stage >= course_frame::kProjectionSamplerFirst &&
               stage < course_frame::kProjectionSamplerFirst + course_frame::kProjectionSamplers) {
      // The projection textures: filled at the hand-over (HandOver), when
      // the queue's chunks at the pass's key are known.
      x.kind = draws::TextureKind::kGameTexture;
    }
  }
  if (++g_counts.drawn % 200000 == 1) {
    ITC_LOG_INFO("course_draws: {} draws ours; refused: {} no shaders, {} no program, {} no "
                 "pass blocks, {} no mesh",
                 g_counts.drawn, g_counts.no_shaders, g_counts.no_program, g_counts.no_blocks,
                 g_counts.no_mesh);
  }
  return true;
}

const char* DrawDifference(const draws::Draw& a, const draws::Draw& b) {
  if (a.program != b.program) return "program";
  if (!(a.course == b.course)) return "course program";
  if (a.variant != b.variant) return "variant";
  if (!(a.state == b.state)) return "state";
  if (a.mesh != b.mesh || a.index_mesh != b.index_mesh) return "mesh";
  if (a.first_index != b.first_index || a.index_count != b.index_count ||
      a.base_vertex != b.base_vertex || a.vertex_count != b.vertex_count)
    return "range";
  if (a.instance_count != b.instance_count || a.first_instance != b.first_instance)
    return "instances";
  if (a.topology != b.topology) return "topology";
  if (!(a.scissor == b.scissor)) return "scissor";
  for (int i = 0; i < 4; i++) {
    if (a.blocks[i] != b.blocks[i]) return i == 3 ? "material block" : "pass blocks";
  }
  if (a.depth_bias.set != b.depth_bias.set ||
      a.depth_bias.constant != b.depth_bias.constant ||
      a.depth_bias.slope != b.depth_bias.slope)
    return "depth bias";
  for (uint32_t i = 0; i < draws::kMaxTextures; i++) {
    const draws::Texture& x = a.textures[i];
    const draws::Texture& y = b.textures[i];
    if (x.kind != y.kind || x.value != y.value) return "texture";
    if (x.min_filter != y.min_filter || x.mag_filter != y.mag_filter ||
        x.mip_filter != y.mip_filter || x.address_u != y.address_u ||
        x.address_v != y.address_v || x.address_w != y.address_w ||
        x.max_anisotropy != y.max_anisotropy || x.lod_bias != y.lod_bias)
      return "sampler";
  }
  return nullptr;
}

uint32_t RecordList(std::span<const draws::Draw> list_draws) {
  const uint32_t list = draws::OpenList(draws::Target::kAny);
  const uint32_t camera_pass = course_frame::CurrentPass();
  // The list was just opened, so the draws are its 0..n-1 (g_pending's
  // indices).
  draws::AddDraws(list, list_draws);
  for (uint32_t i = 0; i < list_draws.size(); i++) {
    if (const uint32_t binding = ProjectionBinding(list_draws[i]); binding != UINT32_MAX) {
      g_pending.push_back({list, i, camera_pass, binding});
    }
  }
  return list;
}

std::optional<uint32_t> Record(const GroupDraw& in) {
  draws::Draw d{};
  if (!Make(in, d)) {
    return std::nullopt;
  }
  return RecordList({&d, 1});
}

void HandOver() {
  for (const Pending& p : g_pending) {
    draws::Draw* d = draws::AddedDraw(p.list, p.index);
    if (!d) {
      continue;
    }
    const draws::course::TextureStages t = draws::course::TexturesOf(d->course);
    const course_frame::ProjectionTexture* textures =
        course_frame::ProjectionTextures(p.camera_pass);
    for (uint32_t i = p.binding; i < t.count && i < draws::kMaxTextures; i++) {
      const uint32_t n = t.stages[i] - course_frame::kProjectionSamplerFirst;
      if (n >= course_frame::kProjectionSamplers) {
        continue;
      }
      draws::Texture& x = d->textures[i];
      x.kind = draws::TextureKind::kGameTexture;
      x.value = textures[n].texture;
      x.min_filter = x.mag_filter = textures[n].filter;
      x.mip_filter = textures[n].mip_filter;
    }
  }
  g_pending.clear();
}

}  // namespace draws::course_draws
