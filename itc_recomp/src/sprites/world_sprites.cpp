// The world-space sprites' recorders as plain C++ (sprites/world_sprites.h).

#include "sprites/world_sprites.h"

#include "guest.h"
#include "schema/cameras.h"
#include "schema/device_shaders.h"
#include "schema/race_overlays.h"
#include "schema/sprites.h"

#include "base/flags.h"
#include "base/log.h"
#include "command_list/command_list.h"
#include "draws/sprites/sprites.h"
#include "gpu/types.h"
#include "render/state.h"
#include "hooks/lifted_call.h"
#include "interpolation/blend_state.h"
#include "lifted/originals.h"
#include "matrix_math/matrix_math.h"
#include "sprites/slot_run.h"

#include <bit>
#include <cstring>
#include <initializer_list>
#include <optional>
#include <span>
#include <vector>

// AllocateSlots' entry's (src/interpolation/blend_state.cpp): its native
// allocation and its diagnostics.
ITC_FLAG_DECLARE(bool, native_allocate_slots);
ITC_FLAG_DECLARE(bool, log_overlay_uploads);
ITC_FLAG_DECLARE(bool, log_slot_callers);
ITC_FLAG_DECLARE(bool, log_recording_by_pass);
// The command list's and the matrix multiply's entries' (src/hooks/
// command_list.cpp, src/interpolation/blend_state.cpp): called directly
// below with their entries' checks.
ITC_FLAG_DECLARE(bool, native_command_list);
ITC_FLAG_DECLARE(bool, native_matrix_math);

ITC_FLAG_DECLARE(bool, merge_draws);

ITC_FLAG_BOOL(merged_light_trails, true, "ITC",
              "Record a sprite list (the light trails) as one draw, a triangle list of six "
              "vertices a sprite, instead of a strip draw a sprite (fewer draws; the same "
              "triangles; docs/scenery-batches.md); with --merge_draws only");

namespace sprites {

namespace {

using G = schema::SpritesGlobals;
constexpr uint32_t kAllocateSlots = 0x8258CAA0;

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
  Recorder(uint32_t frame, uint64_t r13)
      : frame_(frame),
        r13_(r13),
        // Runs of slots are taken at once only where AllocateSlots' entry
        // would allocate natively with no diagnostics to see each call.
        runs_(ITC_FLAG(native_allocate_slots) && !ITC_FLAG(log_overlay_uploads) &&
              !ITC_FLAG(log_slot_callers) && !ITC_FLAG(log_recording_by_pass)) {}

  uint32_t List() const { return G::command_list(); }
  uint64_t Call(uint32_t function, std::initializer_list<uint64_t> args, double f1 = 0.0) const {
    return lifted_call::Call(function, frame_, r13_, args, f1).r3;
  }

  // The calls below by their constant addresses, done as their entries do
  // them, without the call's registers (lifted::Args, the dispatch table,
  // the entry's lifted::Regs): the same checks, the originals (on the
  // registers the call by address passed: no return address) where the
  // entries run them.
  //
  // CommandList::OpenChunk (sub_8258C9D0's entry, src/hooks/command_list.cpp):
  // the original with --native_command_list off or for a nested chunk.
  void OpenChunk(uint32_t list) const {
    if (!ITC_FLAG(native_command_list) ||
        command_list::OpenChunk(list) == command_list::OpenResult::kNested) {
      lifted::original::e8258C9D0(lifted_call::Args(frame_, r13_, {list}));
    }
  }
  // CommandList::AllocateBytes (sub_8258CB98) with no header: the original
  // with --native_command_list off or a full list (0).
  uint32_t AllocateBytes(uint32_t list, uint32_t bytes) const {
    uint32_t first = 0;
    if (ITC_FLAG(native_command_list)) {
      first = command_list::AllocateBytes(list, bytes, false);
    }
    if (first == 0) {
      return uint32_t(
          lifted::original::e8258CB98(lifted_call::Args(frame_, r13_, {list, bytes, 0})).r3);
    }
    return first;
  }
  // CommandList::AllocateVertices (sub_8258CB08) with no header: as
  // AllocateBytes.
  uint32_t AllocateVertices(uint32_t list, uint32_t count) const {
    uint32_t first = 0;
    if (ITC_FLAG(native_command_list)) {
      first = command_list::AllocateVertices(list, count, false);
    }
    if (first == 0) {
      return uint32_t(
          lifted::original::e8258CB08(lifted_call::Args(frame_, r13_, {list, count, 0})).r3);
    }
    return first;
  }
  // CommandList::CloseChunk (sub_8258CA50): its entry runs the plain C++
  // whatever the flag (an entry's flag isn't read since the rewiring's
  // stage 4).
  static void CloseChunk(uint32_t list) { command_list::CloseChunk(list); }
  // Matrix::Multiply (sub_8209BD50's entry, src/interpolation/
  // blend_state.cpp): natively with --native_matrix_math, leaving
  // flush-to-zero on as the entry does (the vertices' float conversions
  // after it run in that mode), else the original; then noted for frame
  // interpolation with the return address the entry saw (0: a call by
  // address passes none).
  // `out` is a slot of the command list (host order): MultiplyIntoList, noted
  // with the matrices' values. The original stores the 360's order there, so
  // the program stops instead.
  void Multiply(uint32_t out, uint32_t a, uint32_t b) const {
    if (!ITC_FLAG(native_matrix_math)) [[unlikely]] {
      command_list::HostOrderStop("Matrix::Multiply's original (sub_8209BD50) into a slot");
    }
    const matrix_math::ListWords w = matrix_math::MultiplyIntoList(out, a, b);
    lifted::VectorFloatMode();
    interpolation::BlendState_OnMultiply(
        interpolation::NotedMatrix(out, reinterpret_cast<const float*>(w.product)),
        interpolation::NotedMatrix(a, reinterpret_cast<const float*>(w.a)),
        interpolation::NotedMatrix(b, reinterpret_cast<const float*>(w.b)), 0);
  }
  // RenderQueue::Add's call by address (the queue's slot 4): straight from
  // the registers where lifted::TryDirect answers it as the entry would,
  // else through the dispatch table as before.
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
    return Call(function, {queue, chunk, layer}, key);
  }
  // The next `count` Slot calls' slots taken at once where AllocateSlots'
  // entry would have given each natively (else one by one, as before).
  // Nothing else may allocate on the list until they're used.
  void Reserve(uint32_t count) {
    if (runs_) {
      run_ = SlotRun(ReserveSlots(List(), count), count);
    }
  }
  bool Reserved() const { return !run_.empty(); }
  // CommandList::AllocateSlots(list, 1), through its wrap (or from the run
  // reserved); its bytes in *bytes when known to be plain, else nullptr.
  uint32_t Slot(uint8_t** bytes) {
    if (!run_.empty()) [[likely]] {
      return run_.Take(bytes);
    }
    *bytes = nullptr;
    return uint32_t(Call(kAllocateSlots, {List(), 1}));
  }
  uint32_t Slot() {
    uint8_t* unused;
    return Slot(&unused);
  }
  void Put(uint32_t w0, uint32_t w4) { Put({w0, w4}); }
  void Put(uint32_t w0, uint32_t w4, uint32_t w8) { Put({w0, w4, w8}); }

 private:
  void Put(std::initializer_list<uint32_t> words) {
    uint8_t* p;
    uint32_t slot = Slot(&p);
    // The slots are host order (command_list.h).
    if (p != nullptr) [[likely]] {
      for (const uint32_t w : words) {
        command_list::StoreAt(p, w);
        p += 4;
      }
      return;
    }
    for (const uint32_t w : words) {
      command_list::Store(slot, w);
      slot += 4;
    }
  }

  uint32_t frame_;
  uint64_t r13_;
  bool runs_;
  SlotRun run_;
};

struct Opened {
  uint32_t header;     // the chunk's first slot (handed to the queue)
  uint32_t constants;  // c0 to c3: the object's matrix times the view-projection
};

// The chunk opened and the states both recorders write: the header slot,
// the render states by the object's +72 and +68, `state` (its +224 or the
// list's +0x109F4) in the third slot, and c0 to c3.
Opened OpenAndRecordStates(Recorder& r, uint32_t object, uint32_t state,
                           uint32_t camera) {
  r.OpenChunk(r.List());
  // The object (a sprite or a sprite list) is laid out as race-overlays'
  // OverlaySprite up to its corners.
  const schema::OverlaySprite o(object);
  {
    // The slots up to the constants' allocation, taken at once (the object
    // isn't in the command list: the slots' stores don't change it).
    const uint32_t mode = o.blend_mode();
    r.Reserve(1 + 6 + (o.address_mode() < 3 ? 1 : 0) + (mode == 0 ? 4 : 2) + 4);
  }
  const uint32_t header = r.Slot();
  command_list::StoreU16(header + 2, 5);
  command_list::Store(header + 4, 0);
  r.Put(4, 1, 0);
  r.Put(0, state);
  r.Put(1, 6, 0);
  r.Put(96, 0);
  r.Put(60, 1);
  r.Put(48, 0);
  const uint32_t blend = o.address_mode();
  if (blend < 3) {
    r.Put(56, blend == 0 ? 0 : blend == 1 ? 2 : 6);
  }
  switch (o.blend_mode()) {
    case 0:
      r.Put(72, 1);
      r.Put(76, 0);
      r.Put(72, 6);
      r.Put(76, 7);
      break;
    case 1:
    case 3:
      r.Put(72, 6);
      r.Put(76, 7);
      break;
    case 4:
      r.Put(72, 1);
      r.Put(76, 1);
      break;
    default:  // 2, 5 and above
      r.Put(72, 6);
      r.Put(76, 1);
      break;
  }
  r.Put(2, 2, 0);
  r.Put(0, 20, 1);
  r.Put(0, 16, 1);
  r.Put(7, 4, 0x10004);
  const uint32_t constants = r.AllocateBytes(r.List(), 64);
  r.Multiply(constants, object, schema::CameraPass(camera).view_projection_address());
  return {header, constants};
}

// A quad's states before its four vertices; returns the vertices.
uint32_t QuadStates(Recorder& r) {
  if (!r.Reserved()) {
    r.Reserve(3);  // else the previous QuadDraw took them
  }
  r.Put(13, 1, 0);
  r.Put(6, 0, 2);
  r.Put(5, 4, 0);
  return r.AllocateVertices(r.List(), 4);
}

// A quad's draw after its vertices (and a slot left unwritten, as the
// original allocates it). Its two slots are taken at once with the next
// three: a quad's states (QuadStates) or the chunk's end (CloseAndSubmit)
// come next either way, with nothing allocated between.
void QuadDraw(Recorder& r) {
  r.Reserve(2 + 3);
  r.Put(15, 1, 0);
  r.Slot();
}

// A sprite list's states before its vertices as one drawer draw (not the
// original's: SpriteList::Record merged, docs/scenery-batches.md): command
// 13 with a triangle list (type 4) instead of a strip, and command 5 with
// six vertices a sprite. Returns the vertices, or 0 with nothing recorded
// when the list hasn't the room (then the sprites one draw each, as the
// original records them).
uint32_t ListStates(Recorder& r, uint32_t sprites) {
  const uint32_t list = r.List();
  const uint32_t vertex_count = 6 * sprites;
  const uint32_t vertex_slots = (vertex_count * 24 + 15) >> 4;
  // The three slots below, the vertices' and the draw's two with margin.
  const uint32_t capacity = guest::LoadU32(list + 8);
  const uint32_t used = guest::LoadU32(list + 12);
  if (uint64_t(used) + 3 + vertex_slots + 8 >= capacity) {
    return 0;
  }
  if (!r.Reserved()) {
    r.Reserve(3);
  }
  r.Put(13, 1, 0);
  r.Put(4, 0, 2);
  r.Put(5, vertex_count, 0);
  return r.AllocateVertices(list, vertex_count);
}

// The chunk closed and handed to the render queue (its slot 4) with the
// header, the layer and the depth key (minus c3's z).
uint64_t CloseAndSubmit(Recorder& r, const Opened& opened, uint32_t layer) {
  if (!r.Reserved()) {
    r.Reserve(3);  // else the last QuadDraw took them
  }
  r.Put(36, 0, 0);
  r.Put(1, 1, 0);
  r.Put(48, 1);
  r.CloseChunk(r.List());
  const uint32_t queue = G::render_queue();
  const uint32_t submit = schema::RenderQueue(queue).vtable().add();
  const double key = -double(command_list::LoadFloat(opened.constants + 56));
  return r.Submit(submit, queue, opened.header, layer, key);
}

// A vertex: x, y, z from `position` (the frame's, 360 order), the packed
// color, u and v, stored in the list in host order.
void Vertex(uint32_t vertex, uint32_t position, uint32_t color, double u,
            double v) {
  // The position read and the vertex written each through one translation
  // (the frame and the list's vertices don't overlap), the floats moved as
  // the original's lfs and stfs (through a double).
  uint32_t p[3];
  guest::LoadWords(position, 3, p);
  auto moved = [](uint32_t bits) {
    return std::bit_cast<uint32_t>(float(double(std::bit_cast<float>(bits))));
  };
  const uint32_t words[6] = {moved(p[0]), moved(p[1]), moved(p[2]), color,
                             std::bit_cast<uint32_t>(float(u)),
                             std::bit_cast<uint32_t>(float(v))};
  command_list::StoreWords(vertex, words, 6);
}

// Vertex with the position's and the vertex's bytes already translated.
void VertexAt(uint8_t* vertex, const uint8_t* position, uint32_t color, double u, double v) {
  auto moved = [position](uint32_t offset) {
    uint32_t bits;
    std::memcpy(&bits, position + offset, 4);
    return std::bit_cast<uint32_t>(
        float(double(std::bit_cast<float>(__builtin_bswap32(bits)))));
  };
  const uint32_t words[6] = {moved(0), moved(4), moved(8), color,
                             std::bit_cast<uint32_t>(float(u)),
                             std::bit_cast<uint32_t>(float(v))};
  command_list::StoreWordsAt(vertex, words, 6);  // the list's: host order
}

// Pack from bytes already translated.
uint32_t PackAt(const uint8_t* words) {
  uint32_t w[4];
  std::memcpy(w, words, 16);
  for (uint32_t& x : w) {
    x = __builtin_bswap32(x);
  }
  return (w[3] << 24) | ((w[0] & 0xFF) << 16) | ((w[1] & 0xFF) << 8) | (w[2] & 0xFF);
}

uint32_t LoadAt(const uint8_t* p) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  return __builtin_bswap32(v);
}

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

// Copies 64 bytes in doublewords (the original's ld and std).
void Copy64(uint32_t to, uint32_t from) {
  // Each side translated once (the frame never overlaps the source).
  uint32_t words[16];
  guest::LoadWords(from, 16, words);
  guest::StoreWords(to, 16, words);
}


// What the overlays' chunks leave to the pass (the states in effect where
// the render queue replays them, the same at every overlay chunk; read from
// the replay's state at their draws, docs/shader-rework-step4-sprites.md).
constexpr uint8_t kOverlayZFunc = 6;      // gpu::CompareOp: greater or equal
constexpr uint32_t kOverlayCull = 0;      // render state 56 when +72 is 3 or above
constexpr uint32_t kOverlayMipFilter = 1;  // sampler state 24
constexpr uint32_t kOverlayAddress = 0;    // sampler states 0, 4, 8

// --scene_sprites_draws (docs/shader-rework-step4-sprites.md): the sprite or
// list drawn by our renderer. The object's states as OpenAndRecordStates
// records them (its +72 the cull mode, its +68 the blend), the states the
// recording leaves to the pass as they are where its chunk is replayed
// (z test on, greater or equal; the blend's operation add; the sampler's
// mip filter and addressing: see the notes), the transform its object's
// matrix times the camera pass's view-projection (as OpenAndRecordStates'
// Multiply), and a chunk holding only the list's marker handed to the render
// queue at the layer and key (minus the transform's c3.z) the chunk had.
uint64_t SubmitOurs(Recorder& r, uint32_t object, uint32_t texture, uint32_t camera,
                    uint32_t layer, std::span<const draws::sprites::Vertex> vertices) {
  const schema::OverlaySprite o(object);
  uint32_t a[16], b[16], product[16];
  guest::LoadWords(object, 16, a);
  guest::LoadWords(schema::CameraPass(camera).view_projection_address(), 16, b);
  matrix_math::MultiplyWords(product, a, b);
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
  // The render and sampler states OpenAndRecordStates records, left to the
  // chunks after it (its end states come after command 36: never run).
  using Slot = draws::sprites::Slot;
  Slot before[16];
  uint32_t n = 0;
  const uint32_t blend_mode = o.blend_mode();
  const uint32_t pairs = 3 + (cull_mode < 3 ? 1 : 0) + (blend_mode == 0 ? 4 : 2);
  before[n++] = {1, pairs, 0, 0};
  before[n++] = {96, 0, 0, 0};
  before[n++] = {60, 1, 0, 0};
  before[n++] = {48, 0, 0, 0};
  if (cull_mode < 3) {
    before[n++] = {56, cull, 0, 0};
  }
  if (blend_mode == 0) {
    before[n++] = {72, 1, 0, 0};
    before[n++] = {76, 0, 0, 0};
  }
  before[n++] = {72, src, 0, 0};
  before[n++] = {76, dst, 0, 0};
  before[n++] = {2, 2, 0, 0};
  before[n++] = {0, 20, 1, 0};
  before[n++] = {0, 16, 1, 0};
  const std::optional<uint32_t> header =
      draws::sprites::RecordMarker(r.List(), list, std::span<const Slot>(before, n));
  if (!header) {
    return 0;
  }
  const uint32_t queue = G::render_queue();
  const uint32_t submit = schema::RenderQueue(queue).vtable().add();
  return r.Submit(submit, queue, *header, layer, -double(std::bit_cast<float>(product[14])));
}

// A vertex for our draws: x, y, z from `position` (360 order), the packed
// color, u and v (as Vertex moves them).
draws::sprites::Vertex OurVertex(uint32_t position, uint32_t color, double u, double v) {
  uint32_t p[3];
  guest::LoadWords(position, 3, p);
  auto moved = [](uint32_t bits) { return float(double(std::bit_cast<float>(bits))); };
  return {moved(p[0]), moved(p[1]), moved(p[2]), color, float(u), float(v)};
}

}  // namespace

uint64_t SpriteRecord(uint32_t sp, uint64_t r13, uint32_t sprite, uint32_t camera,
                      uint32_t layer) {
  ITC_NATIVE_RUNNING("sub_821281A8 Sprite::Record");
  const uint32_t frame = lifted_call::PushFrame(sp, 272);
  Recorder r(frame, r13);
  if (draws::sprites::Enabled()) {
    // The quad as two triangles in its strip's order and winding (0, 1, 2
    // and 2, 1, 3), as the merged lists draw theirs.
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
  const Opened opened =
      OpenAndRecordStates(r, sprite, guest::LoadU32(sprite + 224), camera);
  const uint32_t vertices = QuadStates(r);
  // The corners copied to the frame's +80, then read from there.
  Copy64(frame + 80, schema::OverlaySprite(sprite).corners_address());
  const double u0 = double(guest::LoadFloat(sprite + 208));
  const double v0 = double(guest::LoadFloat(sprite + 212));
  const double u1 = double(guest::LoadFloat(sprite + 216));
  const double v1 = double(guest::LoadFloat(sprite + 220));
  Vertex(vertices, frame + 80, Pack(sprite + 144), u0, v0);
  Vertex(vertices + 24, frame + 96, Pack(sprite + 160), u1, v0);
  Vertex(vertices + 48, frame + 112, Pack(sprite + 176), u0, v1);
  Vertex(vertices + 72, frame + 128, Pack(sprite + 192), u1, v1);
  QuadDraw(r);
  return CloseAndSubmit(r, opened, layer);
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
  if (draws::sprites::Enabled()) {
    // Each sprite's quad as two triangles in its strip's order and winding,
    // as the merged lists draw them (an empty list draws nothing, as the
    // original's chunk with no draw).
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
  const Opened opened =
      OpenAndRecordStates(r, list, guest::LoadU32(list + kListState), camera);
  // The list (on its overlay's stack, up to its count word) and the frame's
  // +80 to +208 translated once, not word by word for each sprite; nullptr
  // where not plain (then as before). The frame never overlaps the list.
  const uint8_t* const list_bytes = guest::PlainRange(list, kListCount);
  uint8_t* const frame_bytes = guest::PlainRange(frame + 80, 128);
  // The list as one draw: each sprite's four corners as the two triangles
  // its strip made, in the strip's order and winding (0, 1, 2 and 2, 1, 3).
  const uint32_t merged =
      ITC_FLAG(merge_draws) && ITC_FLAG(merged_light_trails) && count != 0 ? ListStates(r, count) : 0;
  if (merged != 0) {
    uint8_t* const block = list_bytes != nullptr && frame_bytes != nullptr
                               ? guest::PlainRange(merged, 144 * count)
                               : nullptr;
    for (uint32_t i = 0; i < count; i++) {
      const uint32_t corners = schema::OverlaySprite(list).corners_address() + 64 * i;
      const uint32_t at = merged + 144 * i;
      if (block != nullptr) [[likely]] {
        uint8_t* const v = block + 144 * i;
        const uint8_t* const sprite = list_bytes + (corners - list);
        std::memcpy(frame_bytes + 0, sprite + 32000, 64);  // the frame's +80
        std::memcpy(frame_bytes + 64, sprite, 64);         // its +144
        const Coordinates c = ListCoordinates(LoadAt(list_bytes + 66080 + 4 * i),
                                              LoadAt(list_bytes + 64080 + 4 * i), one, end, zero);
        VertexAt(v, frame_bytes + 64, PackAt(frame_bytes + 0), c.f0, c.f12);
        VertexAt(v + 24, frame_bytes + 80, PackAt(frame_bytes + 16), c.f13, c.f12);
        VertexAt(v + 48, frame_bytes + 96, PackAt(frame_bytes + 32), c.f0, c.f11);
        VertexAt(v + 120, frame_bytes + 112, PackAt(frame_bytes + 48), c.f13, c.f11);
        std::memcpy(v + 72, v + 48, 24);
        std::memcpy(v + 96, v + 24, 24);
        continue;
      }
      Copy64(frame + 80, corners + 32000);
      Copy64(frame + 144, corners);
      const Coordinates c =
          ListCoordinates(guest::LoadU32(list + 66080 + 4 * i),
                          guest::LoadU32(list + 64080 + 4 * i), one, end, zero);
      const uint32_t v0 = Pack(frame + 80), v1 = Pack(frame + 96);
      const uint32_t v2 = Pack(frame + 112), v3 = Pack(frame + 128);
      Vertex(at, frame + 144, v0, c.f0, c.f12);
      Vertex(at + 24, frame + 160, v1, c.f13, c.f12);
      Vertex(at + 48, frame + 176, v2, c.f0, c.f11);
      Vertex(at + 72, frame + 176, v2, c.f0, c.f11);
      Vertex(at + 96, frame + 160, v1, c.f13, c.f12);
      Vertex(at + 120, frame + 192, v3, c.f13, c.f11);
    }
    QuadDraw(r);
    return CloseAndSubmit(r, opened, layer);
  }
  for (uint32_t i = 0; i < count; i++) {
    const uint32_t corners = schema::OverlaySprite(list).corners_address() + 64 * i;
    const uint32_t vertices = QuadStates(r);
    uint8_t* const vertex_bytes =
        list_bytes != nullptr && frame_bytes != nullptr ? guest::PlainRange(vertices, 96)
                                                        : nullptr;
    if (vertex_bytes != nullptr) [[likely]] {
      // The same copies, loads and stores, through the bytes.
      const uint8_t* const sprite = list_bytes + (corners - list);
      std::memcpy(frame_bytes + 0, sprite + 32000, 64);  // the frame's +80
      std::memcpy(frame_bytes + 64, sprite, 64);         // its +144
      const Coordinates c = ListCoordinates(LoadAt(list_bytes + 66080 + 4 * i),
                                            LoadAt(list_bytes + 64080 + 4 * i), one, end, zero);
      VertexAt(vertex_bytes, frame_bytes + 64, PackAt(frame_bytes + 0), c.f0, c.f12);
      VertexAt(vertex_bytes + 24, frame_bytes + 80, PackAt(frame_bytes + 16), c.f13, c.f12);
      VertexAt(vertex_bytes + 48, frame_bytes + 96, PackAt(frame_bytes + 32), c.f0, c.f11);
      VertexAt(vertex_bytes + 72, frame_bytes + 112, PackAt(frame_bytes + 48), c.f13, c.f11);
      QuadDraw(r);
      continue;
    }
    // The colors to the frame's +80, the corners to its +144.
    Copy64(frame + 80, corners + 32000);
    Copy64(frame + 144, corners);
    const Coordinates c =
        ListCoordinates(guest::LoadU32(list + 66080 + 4 * i),
                        guest::LoadU32(list + 64080 + 4 * i), one, end, zero);
    Vertex(vertices, frame + 144, Pack(frame + 80), c.f0, c.f12);
    Vertex(vertices + 24, frame + 160, Pack(frame + 96), c.f13, c.f12);
    Vertex(vertices + 48, frame + 176, Pack(frame + 112), c.f0, c.f11);
    Vertex(vertices + 72, frame + 192, Pack(frame + 128), c.f13, c.f11);
    QuadDraw(r);
  }
  return CloseAndSubmit(r, opened, layer);
}

}  // namespace sprites
