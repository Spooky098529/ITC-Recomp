// See course_draws.h.

#include "draws/course_draws.h"

#include <array>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include "base/flags.h"
#include "base/log.h"
#include "draws/course.h"
#include "draws/course_frame.h"
#include "draws/course_meshes.h"
#include "draws/draws.h"
#include "render/state.h"
#include "scenery_lists/batches.h"

ITC_FLAG_BOOL(scene_course_draws, false, "ITC",
              "docs/shader-rework.md, step 3: the course's merged groups drawn by our own "
              "programs and blocks instead of the 360 command list's replay (needs "
              "--merge_draws)");

ITC_FLAG_BOOL(scene_course_no_alpha_test, false, "ITC",
              "A debugging aid for --scene_course_draws: our draws' alpha test off");
ITC_FLAG_INT32(scene_course_z_func, -1, "ITC",
               "A debugging aid for --scene_course_draws: our draws' depth function (a "
               "gpu::CompareOp; -1 the pass's)");
ITC_FLAG_STRING(scene_course_draws_only, "", "ITC",
                "A debugging aid for --scene_course_draws: only programs whose name "
                "(\"<kind> pair <n>\", the kind as draws/course.h's KindName, e.g. "
                "\"lit_projected pair 2008\") contains this text are drawn by ours; the "
                "others stay with the replay");

namespace draws::course_draws {

namespace {

namespace material = draws::course::material;
using draws::course::Kind;

std::vector<uint32_t> g_spare_blocks;

// This frame's draws whose projection textures (samplers 8-11) are filled
// at the hand-over: their list, camera pass and first projection binding.
struct Pending {
  uint32_t list, camera_pass, binding;
};
std::vector<Pending> g_pending;

// Each shared pair's program logged once, with its shader objects.
bool g_pair_logged[64] = {};

struct Counts {
  uint64_t drawn = 0, no_program = 0, no_blocks = 0, no_mesh = 0;
} g_counts;

float Float(uint32_t bits) {
  float f;
  std::memcpy(&f, &bits, 4);
  return f;
}

}  // namespace

bool Enabled() { return ITC_FLAG(scene_course_draws); }

void ReleaseBlock(uint32_t block) {
  if (block) {
    g_spare_blocks.push_back(block);
  }
}

std::optional<uint32_t> Record(const GroupDraw& in) {
  if (!in.vertex_object || !in.pixel_object) {
    return std::nullopt;
  }
  // The program: the kind of shader and its variant, by the shared pair the
  // record sets (a merged group's materials share it: it's in the group's
  // key).
  const draws::course::Program program = draws::course::ProgramOfPair(in.pair);
  if (program.kind == Kind::kNone) {
    g_counts.no_program++;
    return std::nullopt;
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
      return std::nullopt;
    }
  }
  const course_frame::Blocks frame = course_frame::Current();
  if (!frame.pass || !frame.lights) {
    g_counts.no_blocks++;
    return std::nullopt;
  }
  const auto range = scenery_batches::GroupMesh(*in.shape, *in.group);
  if (!range) {
    g_counts.no_mesh++;
    return std::nullopt;
  }

  // The group's material block: made once, sent again only when its bytes
  // change (a material's animated color; the group is remade when its
  // layers or offsets move).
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
  m[material::kAlphaTest * 4 + 0] = in.alpha_test
                                        ? float(draws::course::kAlphaFunc)
                                        : 7.0f;
  m[material::kAlphaTest * 4 + 1] = float(in.alpha_ref & 0xFF) * (1.0f / 255.0f);
  if (ITC_FLAG(scene_course_no_alpha_test)) [[unlikely]] {
    m[material::kAlphaTest * 4 + 0] = 7.0f;  // always
  }
  const scenery_batches::Group& g = *in.group;
  if (!g.material_block) {
    if (!g_spare_blocks.empty()) {
      g.material_block = g_spare_blocks.back();
      g_spare_blocks.pop_back();
    } else {
      g.material_block = draws::NewBlock();
    }
    g.material_sent = false;
  }
  static_assert(sizeof(g.material_bytes) == sizeof(m));
  if (!g.material_sent || std::memcmp(g.material_bytes, m.data(), sizeof(m)) != 0) {
    draws::UpdateBlock(g.material_block, m.data(), uint32_t(sizeof(m)));
    std::memcpy(g.material_bytes, m.data(), sizeof(m));
    g.material_sent = true;
  }

  draws::Draw d{};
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
  d.state.write_mask = 0xF;
  d.mesh = range->mesh;
  d.first_index = range->first_index;
  d.index_count = range->index_count;
  d.base_vertex = range->base_vertex;
  d.blocks[0] = frame.pass;
  d.blocks[2] = frame.lights;
  d.blocks[3] = g.material_block;
  // The textures in the program's binding order (course.h's TexturesOf).
  const draws::course::TextureStages t = draws::course::TexturesOf(program);
  uint32_t projections = UINT32_MAX;  // the first binding of samplers 8-11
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
    if (stage < 2) {
      x.kind = g.classes[stage] ? draws::TextureKind::kLayerClass : draws::TextureKind::kNone;
      x.value = g.classes[stage];
    } else if (stage < 4) {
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
      if (projections == UINT32_MAX) {
        projections = i;
      }
    }
  }
  const uint32_t list = draws::OpenList(draws::Target::kAny);
  draws::Add(list, d);
  if (projections != UINT32_MAX) {
    g_pending.push_back({list, course_frame::CurrentPass(), projections});
  }
  if (++g_counts.drawn % 200000 == 1) {
    ITC_LOG_INFO("course_draws: {} group draws ours; refused: {} no program, {} no pass "
                 "blocks, {} no mesh",
                 g_counts.drawn, g_counts.no_program, g_counts.no_blocks, g_counts.no_mesh);
  }
  return list;
}

void HandOver() {
  for (const Pending& p : g_pending) {
    draws::Draw* d = draws::AddedDraw(p.list, 0);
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
