// See post.h.

#include "draws/post/post.h"

#include "draws/frame/frame.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "base/flags.h"
#include "command_list/command_list.h"
#include "render/state.h"

ITC_FLAG_STRING(ui_sprite_filter, "bilinear", "ITC",
                "how the 2D elements (the HUD's, the menus', the font) are filtered where "
                "they're filtered: bilinear (the game's), sharp_bilinear (each texel flat, its "
                "edges blended over one screen pixel: close to unfiltered, without the jagged "
                "edges) or bicubic (Catmull-Rom: sharper than bilinear when scaled up)");
// Read by nothing since the replay of 360 commands went (it filtered the
// replay's 2D draws): kept so itc.toml and the launcher, which set it, stay
// valid.
ITC_FLAG_BOOL(filter_ui_sprites, true, "ITC",
              "(no effect: kept for itc.toml) sample the 2D shaders' textures with linear "
              "filtering where the game asks for point");

ITC_FLAG_STRING(scene_post_draws_skip, "", "ITC",
                "A debugging aid: the post effects' draws (draws/post/post.h) of these kinds (numbers of "
                "draws::post::Kind, comma-separated; \"all\") left out, their markers kept, to "
                "see which pixels are ours");

namespace draws::post {

namespace {

// --scene_post_draws_skip: whether `kind` is left out.
bool Skipped(Kind kind) {
  const std::string& list = ITC_FLAG(scene_post_draws_skip);
  if (list.empty()) {
    return false;
  }
  if (list == "all") {
    return true;
  }
  size_t at = 0;
  while (at <= list.size()) {
    const size_t end = std::min(list.find(',', at), list.size());
    if (std::strtoul(list.c_str() + at, nullptr, 10) == kind) {
      return true;
    }
    at = end + 1;
  }
  return false;
}

// A site's constants block: its number, the bytes last given it and the
// packet that last updated it (a block takes one update a frame: a site met
// again in the same packet takes a spare block).
struct Site {
  uint32_t block = 0;
  uint32_t serial = 0;
  Constants last;
};
std::unordered_map<uint64_t, Site> g_sites;
// Spare blocks for sites met twice in a packet, each with its last packet.
struct Spare {
  uint32_t block;
  uint32_t serial;
};
std::vector<Spare> g_spares;

uint32_t BlockFor(uint64_t site, const Constants& constants) {
  const uint32_t serial = PacketSerial();
  auto [it, made] = g_sites.try_emplace(site);
  Site& s = it->second;
  if (made || s.serial != serial) {
    if (made) {
      s.block = NewBlock();
    }
    if (made || std::memcmp(&s.last, &constants, sizeof(constants)) != 0) {
      s.last = constants;
      UpdateBlock(s.block, &constants, sizeof(constants));
    }
    s.serial = serial;
    return s.block;
  }
  for (Spare& spare : g_spares) {
    if (spare.serial != serial) {
      spare.serial = serial;
      UpdateBlock(spare.block, &constants, sizeof(constants));
      return spare.block;
    }
  }
  const uint32_t block = NewBlock();
  g_spares.push_back({block, serial});
  UpdateBlock(block, &constants, sizeof(constants));
  return block;
}

}  // namespace

void HandOver() {}

uint32_t OpenList() { return draws::OpenList(Target::kAny); }

void Add(uint32_t list, uint64_t site, const Quad& quad) {
  if (Skipped(quad.kind)) [[unlikely]] {
    return;
  }
  // The rectangle as a triangle strip: its three corners and the fourth
  // (the second and third less the first, every attribute), as the
  // rectangle list draws it.
  float v[4][10];
  std::memcpy(v, quad.corners, 3 * vertex::kStride);
  for (int i = 0; i < 10; i++) {
    v[3][i] = v[1][i] + v[2][i] - v[0][i];
  }
  Draw d;
  d.program = Program::kPost;
  d.variant = quad.kind;
  d.state = quad.state;
  d.mesh = FrameMesh({reinterpret_cast<const uint8_t*>(v), sizeof(v)}, vertex::kStride);
  d.vertex_count = 4;
  d.topology = uint8_t(gpu::Topology::kTriangleStrip);
  for (uint32_t i = 0; i < quad.texture_count && i < 5; i++) {
    d.textures[i] = quad.textures[i];
  }
  if (quad.constants) {
    d.blocks[kDrawBlock] = BlockFor(site, *quad.constants);
  }
  draws::Add(list, d);
}

void AddVertices(uint32_t list, uint64_t site, const Vertices& vertices) {
  if (Skipped(vertices.kind) || vertices.vertex_count == 0) [[unlikely]] {
    return;
  }
  Draw d;
  d.program = Program::kPost;
  d.variant = vertices.kind;
  d.state = vertices.state;
  d.mesh = FrameMesh({vertices.vertices, size_t(vertices.vertex_count) * vertex::kStride},
                     vertex::kStride);
  d.vertex_count = vertices.vertex_count;
  d.topology = vertices.topology;
  for (uint32_t i = 0; i < vertices.texture_count && i < 5; i++) {
    d.textures[i] = vertices.textures[i];
  }
  if (vertices.constants) {
    d.blocks[kDrawBlock] = BlockFor(site, *vertices.constants);
  }
  draws::Add(list, d);
}

void RecordMarker(uint32_t command_list, uint32_t list) {
  // The ops before the draw first (draws/frame/frame.h's pending chain).
  frame::FlushPending(command_list);
  frame::InlineMarker(command_list, list);
}

RenderState StateFrom(bool blend_enable, uint32_t blend_control) {
  RenderState s;
  // Screen draws: no culling, no depth (render state 40 off at every
  // marker: the chunks' RecordBeginStates or ZOff).
  s.cull = uint8_t(gpu::CullMode::kNone);
  s.z_enable = 0;
  s.z_write = 0;
  s.z_func = uint8_t(gpu::CompareOp::kAlways);
  const uint32_t w = blend_control;
  s.src_color = uint8_t(render::BlendFactor(w & 0x1F));
  s.color_op = uint8_t(render::BlendOp((w >> 5) & 7));
  s.dst_color = uint8_t(render::BlendFactor((w >> 8) & 0x1F));
  s.src_alpha = uint8_t(render::BlendFactor((w >> 16) & 0x1F));
  s.alpha_op = uint8_t(render::BlendOp((w >> 21) & 7));
  s.dst_alpha = uint8_t(render::BlendFactor((w >> 24) & 0x1F));
  // Opaque when off, or when its factors leave the target out (One, Zero).
  const bool opaque = (w & 0x1FFF) == 0x0001 && ((w >> 16) & 0x1FFF) == 0x0001;
  s.blend = blend_enable && !opaque ? 1 : 0;
  s.write_mask = 0xF;
  return s;
}

Kind RectKind() {
  static const Kind kind = [] {
    const std::string& name = ITC_FLAG(ui_sprite_filter);
    return name == "sharp_bilinear" ? kRectSharp : name == "bicubic" ? kRectBicubic : kRect;
  }();
  return kind;
}

Texture GameTexture(uint32_t header, uint32_t min_filter, uint32_t mag_filter,
                    uint32_t mip_filter, uint32_t address_u, uint32_t address_v) {
  Texture t;
  t.kind = TextureKind::kGameTexture;
  t.value = header;
  t.min_filter = min_filter;
  t.mag_filter = mag_filter;
  t.mip_filter = mip_filter;
  t.address_u = address_u;
  t.address_v = address_v;
  t.address_w = 2;
  return t;
}

}  // namespace draws::post
