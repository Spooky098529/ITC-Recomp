// The world-space sprites' recorders as plain C++ (sprites/world_sprites.h).

#include "sprites/world_sprites.h"

#include "guest.h"
#include "cameras/precise_places.h"
#include "schema/cameras.h"
#include "schema/device_shaders.h"
#include "schema/race_overlays.h"
#include "schema/sprites.h"

#include "base/log.h"
#include "draws/sprites/sprites.h"
#include "gpu/types.h"
#include "render/state.h"
#include "hooks/lifted_call.h"
#include "matrix_math/matrix_math.h"

#include <bit>
#include <initializer_list>
#include <span>
#include <vector>

namespace sprites {

namespace {

using G = schema::SpritesGlobals;

constexpr uint32_t kListCount = 0x109F0;
constexpr uint32_t kListState = 0x109F4;
constexpr uint32_t kMaxSprites = 500;

// A corner's color packed from its four words' low bytes: the fourth on
// top, then the first, second and third.
uint32_t Pack(uint32_t words) {
  uint32_t w[4];
  guest::LoadWords(words, 4, w);  // translated once
  return (w[3] << 24) | ((w[0] & 0xFF) << 16) | ((w[1] & 0xFF) << 8) | (w[2] & 0xFF);
}

// The recording's calls, from the recorder's frame.
class Recorder {
 public:
  Recorder(uint32_t frame, uint64_t r13) : frame_(frame), r13_(r13) {}

  // RenderQueue::Add's call by address (the queue's slot 4): straight from
  // the registers where lifted::TryDirect answers it as the entry would,
  // else through the dispatch table.
  uint64_t Submit(uint32_t function, uint32_t queue, uint32_t chunk, uint32_t layer,
                  double key) const {
    lifted::Regs regs;
    regs.r1.u64 = frame_;
    regs.r13.u64 = r13_;
    regs.r3.u64 = queue;
    regs.r4.u64 = chunk;
    regs.r5.u64 = layer;
    regs.f1.f64 = key;
    if (lifted::TryDirect(regs, function)) {
      return regs.r3.u64;
    }
    return lifted_call::Call(function, frame_, r13_, {queue, chunk, layer}, key).r3;
  }

 private:
  uint32_t frame_;
  uint64_t r13_;
};

// The list's texture coordinates by its two choice words (`across` at
// +66080 + 4i, `down` at +64080 + 4i): f0, f11, f12 and f13 of the
// original, each 0, 1 or the end coordinate.
struct Coordinates {
  double f0, f11, f12, f13;
};
Coordinates ListCoordinates(uint32_t across, uint32_t down, double one, double end, double zero) {
  const Coordinates fallback{zero, one, zero, one};
  if (across >= 3 || down >= 4) {
    return fallback;
  }
  static constexpr char kTable[3][4][5] = {
      // across 0
      {"ZBZB", "BBZZ", "ZZBB", "BZBZ"},
      // across 1
      {"BBZA", "ABZB", "BZBA", "AZBB"},
      // across 2
      {"ZABB", "BABZ", "ZBAB", "BBAZ"},
  };
  auto value = [&](char c) { return c == 'A' ? one : c == 'B' ? end : zero; };
  const char* row = kTable[across][down];
  return {value(row[0]), value(row[1]), value(row[2]), value(row[3])};
}

// What the overlays' chunks leave to the pass (the states in effect where
// the render queue replays them, the same at every overlay chunk; read from
// the replay's state at their draws, docs/archived_docs/shader-rework-step4-sprites.md).
constexpr uint8_t kOverlayZFunc = 6;      // gpu::CompareOp: greater or equal
constexpr uint32_t kOverlayCull = 0;      // render state 56 when +72 is 3 or above
constexpr uint32_t kOverlayMipFilter = 1;  // sampler state 24
constexpr uint32_t kOverlayAddress = 0;    // sampler states 0, 4, 8

// The sprite or list drawn by our renderer (docs/archived_docs/shader-rework-step4-sprites.md).
// The object's states as the original's recording set them (its +72 the cull
// mode, its +68 the blend), the states the recording left to the pass as they
// were where its chunk was replayed (z test on, greater or equal; the blend's
// operation add; the sampler's mip filter and addressing: see the notes), the
// transform its object's matrix times the camera pass's view-projection, and
// a chunk holding only the list's marker handed to the render queue at the
// layer and key (minus the transform's c3.z) the chunk had.
uint64_t SubmitOurs(Recorder& r, uint32_t object, uint32_t texture, uint32_t camera,
                    uint32_t layer, std::span<const draws::sprites::Vertex> vertices) {
  const schema::OverlaySprite o(object);
  uint32_t a[16], b[16], product[16];
  guest::LoadWords(object, 16, a);
  guest::LoadWords(schema::CameraPass(camera).view_projection_address(), 16, b);
  matrix_math::MultiplyWords(product, a, b);
  // (The order among the layer's other draws stays the world matrix's.)
  const double key = -double(std::bit_cast<float>(product[14]));
  if (draws::camera_relative::PreciseVertices()) {
    // OurVertex's places are measured from the main camera then.
    guest::LoadWords(cameras::precise::ActiveViewProjection(camera), 16, b);
    matrix_math::MultiplyWords(product, a, b);
  }
  lifted::VectorFloatMode();
  draws::sprites::Sprite sprite;
  sprite.transform = reinterpret_cast<const float*>(product);
  draws::RenderState& st = sprite.state;
  st.z_enable = 1;
  st.z_write = 0;
  st.z_func = kOverlayZFunc;
  // Render state 56 by +72: none, 2 or 6 (the 360's cull numbers: bits 0-1
  // the faces culled, bit 2 the front clockwise); 3 and above leave it.
  const uint32_t cull_mode = o.address_mode();
  const uint32_t cull = cull_mode == 0 ? 0 : cull_mode == 1 ? 2 : cull_mode == 2 ? 6 : kOverlayCull;
  st.cull = uint8_t(cull & 3);
  st.front_clockwise = (cull & 4) != 0;
  // Render states 72 and 76 by +68 (the 360's blend factor numbers).
  uint32_t src = 6, dst = 1;
  switch (o.blend_mode()) {
    case 0: case 1: case 3: src = 6; dst = 7; break;
    case 4: src = 1; dst = 1; break;
    default: break;
  }
  st.blend = 1;
  st.src_color = st.src_alpha = uint8_t(render::BlendFactor(src));
  st.dst_color = st.dst_alpha = uint8_t(render::BlendFactor(dst));
  st.color_op = st.alpha_op = uint8_t(gpu::BlendOp::kAdd);
  sprite.texture.kind = draws::TextureKind::kGameTexture;
  sprite.texture.value = texture;
  sprite.texture.min_filter = sprite.texture.mag_filter = 1;  // sampler states 20, 16
  sprite.texture.mip_filter = kOverlayMipFilter;
  sprite.texture.address_u = sprite.texture.address_v = sprite.texture.address_w =
      kOverlayAddress;
  const uint32_t list = draws::sprites::Add(sprite, vertices);
  const uint32_t header = draws::sprites::RecordMarker(list);
  const uint32_t queue = G::render_queue();
  const uint32_t submit = schema::RenderQueue(queue).vtable().add();
  return r.Submit(submit, queue, header, layer, key);
}

// A vertex for our draws: x, y, z from `position` (360 order), the packed
// color, u and v (as Vertex moves them). The effects keep their places in the
// world; for a renderer that supports precise vertices the vertex is measured
// from the main camera (the object's own matrix is always the identity).
draws::sprites::Vertex OurVertex(uint32_t position, uint32_t color, double u, double v) {
  uint32_t p[3];
  guest::LoadWords(position, 3, p);
  if (draws::camera_relative::PreciseVertices()) {
    const float world[3] = {std::bit_cast<float>(p[0]), std::bit_cast<float>(p[1]),
                            std::bit_cast<float>(p[2])};
    const auto at = draws::camera_relative::Relative(world, cameras::precise::Main());
    return {at[0], at[1], at[2], color, float(u), float(v)};
  }
  auto moved = [](uint32_t bits) { return float(double(std::bit_cast<float>(bits))); };
  return {moved(p[0]), moved(p[1]), moved(p[2]), color, float(u), float(v)};
}

}  // namespace

uint64_t SpriteRecord(uint32_t sp, uint64_t r13, uint32_t sprite, uint32_t camera,
                      uint32_t layer) {
  ITC_NATIVE_RUNNING("sub_821281A8 Sprite::Record");
  const uint32_t frame = lifted_call::PushFrame(sp, 272);
  Recorder r(frame, r13);
  // The quad as two triangles in its strip's order and winding (0, 1, 2 and
  // 2, 1, 3).
  const uint32_t corners = schema::OverlaySprite(sprite).corners_address();
  const double u0 = double(guest::LoadFloat(sprite + 208));
  const double v0 = double(guest::LoadFloat(sprite + 212));
  const double u1 = double(guest::LoadFloat(sprite + 216));
  const double v1 = double(guest::LoadFloat(sprite + 220));
  const draws::sprites::Vertex q[4] = {
      OurVertex(corners, Pack(sprite + 144), u0, v0),
      OurVertex(corners + 16, Pack(sprite + 160), u1, v0),
      OurVertex(corners + 32, Pack(sprite + 176), u0, v1),
      OurVertex(corners + 48, Pack(sprite + 192), u1, v1)};
  const draws::sprites::Vertex tri[6] = {q[0], q[1], q[2], q[2], q[1], q[3]};
  return SubmitOurs(r, sprite, guest::LoadU32(sprite + 224), camera, layer, tri);
}

uint64_t SpriteListRecord(uint32_t sp, uint64_t r13, uint32_t list,
                          uint32_t camera, uint32_t layer) {
  ITC_NATIVE_RUNNING("sub_82128750 SpriteList::Record");
  const uint32_t frame = lifted_call::PushFrame(sp, 368);
  uint32_t count = guest::LoadU32(list + kListCount);
  if (count > kMaxSprites) {
    count = kMaxSprites;
  }
  Recorder r(frame, r13);
  const double end = double(G::size_scale());
  const double zero = double(G::zero());
  const double one = double(G::one());
  // Each sprite's quad as two triangles in its strip's order and winding (an
  // empty list draws nothing, as the original's chunk with no draw).
  if (count == 0) {
    return 0;
  }
  static std::vector<draws::sprites::Vertex> vertices;
  vertices.clear();
  for (uint32_t i = 0; i < count; i++) {
    const uint32_t corners = schema::OverlaySprite(list).corners_address() + 64 * i;
    const Coordinates c =
        ListCoordinates(guest::LoadU32(list + 66080 + 4 * i),
                        guest::LoadU32(list + 64080 + 4 * i), one, end, zero);
    const draws::sprites::Vertex q[4] = {
        OurVertex(corners, Pack(corners + 32000), c.f0, c.f12),
        OurVertex(corners + 16, Pack(corners + 32016), c.f13, c.f12),
        OurVertex(corners + 32, Pack(corners + 32032), c.f0, c.f11),
        OurVertex(corners + 48, Pack(corners + 32048), c.f13, c.f11)};
    vertices.insert(vertices.end(), {q[0], q[1], q[2], q[2], q[1], q[3]});
  }
  return SubmitOurs(r, list, guest::LoadU32(list + kListState), camera, layer, vertices);
}

}  // namespace sprites
