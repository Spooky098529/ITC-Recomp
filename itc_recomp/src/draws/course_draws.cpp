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
#include "native/scene_programs.h"
#include "scenery_lists/batches.h"

ITC_FLAG_BOOL(scene_course_draws, false, "ITC",
              "docs/shader-rework.md, step 3: the course's merged groups drawn by our own "
              "programs and blocks instead of the 360 command list's replay (needs "
              "--merge_draws)");

ITC_FLAG_STRING(scene_course_draws_only, "", "ITC",
                "A debugging aid for --scene_course_draws: only programs whose name (as "
                "compile_scene.py --list gives them, \"vs_<hash> + ps_<hash>\") contains "
                "this text are drawn by ours; the others stay with the replay");

ITC_FLAG_BOOL(scene_course_no_alpha_test, false, "ITC",
              "An experiment for --scene_course_draws: no alpha test in our course draws");

namespace draws::course_draws {

namespace {

namespace material = draws::course::material;

std::vector<uint32_t> g_spare_blocks;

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
  const draws::Program program = native::scene_programs::Learned(in.vertex_object, in.pixel_object);
  if (program == draws::Program::kCount) {
    g_counts.no_program++;
    return std::nullopt;
  }
  if (const std::string& only = ITC_FLAG(scene_course_draws_only); !only.empty()) [[unlikely]] {
    const char* name = native::scene_programs::Name(program);
    if (!name || std::string_view(name).find(only) == std::string_view::npos) {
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
  // The alpha test: the function isn't set by the shape; the replay has
  // "greater" (4) at every course marker seen (scene_draws logs it).
  m[material::kAlphaTest * 4 + 0] =
      in.alpha_test && !ITC_FLAG(scene_course_no_alpha_test) ? 4.0f : 7.0f;
  m[material::kAlphaTest * 4 + 1] = float(in.alpha_ref & 0xFF) * (1.0f / 255.0f);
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
  d.program = program;
  d.state.from_replay = true;
  d.mesh = range->mesh;
  d.first_index = range->first_index;
  d.index_count = range->index_count;
  d.base_vertex = range->base_vertex;
  d.blocks[0] = frame.pass;
  d.blocks[2] = frame.lights;
  d.blocks[3] = g.material_block;
  const native::scene_programs::Textures t = native::scene_programs::TexturesOf(program);
  for (uint32_t i = 0; i < t.count && i < draws::kMaxTextures; i++) {
    const uint32_t stage = t.stages[i];
    draws::Texture& x = d.textures[i];
    if (stage < 4) {
      x.address_u = in.address_u[stage];
      x.address_v = in.address_v[stage];
      x.min_filter = x.mag_filter = in.filter;
      x.mip_filter = in.mip_filter;
    }
    if (stage < 2) {
      x.kind = g.classes[stage] ? draws::TextureKind::kLayerClass : draws::TextureKind::kNone;
      x.value = g.classes[stage];
    } else if (stage < 4) {
      x.kind = draws::TextureKind::kGameTexture;
      x.value = in.textures[stage];
    } else if (stage == 6) {
      // The environment cube: the shape sets it at stage 6 before the
      // marker (when its flags ask), its sampler left as the stage had it.
      x.kind = draws::TextureKind::kReplayStage;
      x.value = stage;
    } else {
      // The projector and shadow images (8-11): the cameras' chunks set
      // them, outside the shape (the bridge).
      x.kind = draws::TextureKind::kReplayStage;
      x.value = stage;
    }
  }
  const uint32_t list = draws::OpenList(draws::Target::kAny);
  draws::Add(list, d);
  if (++g_counts.drawn % 200000 == 1) {
    ITC_LOG_INFO("course_draws: {} group draws ours; refused: {} no program yet, {} no pass "
                 "blocks, {} no mesh",
                 g_counts.drawn, g_counts.no_program, g_counts.no_blocks, g_counts.no_mesh);
  }
  return list;
}

}  // namespace draws::course_draws
