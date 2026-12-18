// The light billboards' recording (docs/functions/sprites.md):
// Billboards::RecordState (sub_8209C1A0), Billboards::Record (sub_8209CC38)
// and Billboards::Draw (sub_8209CDB0), step for step as the translated code
// (built with strict floats, CMakeLists.txt). Each keeps the original's frame
// (its back chain written as stwu does, its temporaries at the original's
// offsets: frame interpolation notes the multiply by the camera pass's
// projection on RecordState's stack) and runs its guest calls from it with
// the original's return addresses. The vertices are built inside frame
// interpolation's camera blend (interpolation::BlendState_BuildBillboardVertices,
// as the vertex builder's adapter does), and Record runs inside the checks its
// diagnostics' wrap puts around the original (src/debug/frame_state_diff.cpp).

#include "sprites/billboards.h"

#include "car_scene_draw/car_scene_draw.h"
#include "car_scene_draw/ops.h"
#include "guest.h"
#include "schema/cameras.h"
#include "schema/sprites.h"

#include "app_start_up/start_up.h"
#include "base/log.h"
#include "command_list/command_list.h"
#include "course_scenery/course_scenery.h"
#include "debug/frame_state_diff.h"
#include "draws/sprites/sprites.h"
#include "gpu/types.h"
#include "render/state.h"
#include "interpolation/blend_state.h"
#include "matrix_math/matrix_math.h"
#include "models/xpr.h"
#include "native/buffers.h"
#include "scenery_lists/scenery_lists.h"
#include "sprites/slot_run.h"

#include <bit>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <optional>
#include <vector>

namespace sprites {

namespace {

using namespace car_scene_draw::ops;

constexpr uint32_t kStateFrame = 368;
constexpr uint32_t kRecordFrame = 160;
constexpr uint32_t kDrawFrame = 96;
constexpr uint32_t kGroupsFrame = 192;
constexpr uint32_t kXprGetTexture = 0x82597118;
constexpr uint32_t kVerticesFrame = 304;  // Billboards::BuildVertices's

using G = schema::SpritesGlobals;
using Material = schema::BillboardMaterial;
using Pass = schema::BillboardPass;

constexpr uint32_t kOpenChunk = 0x8258C9D0;
constexpr uint32_t kAllocateSlots = 0x8258CAA0;
constexpr uint32_t kAllocateBytes = 0x8258CB98;
constexpr uint32_t kMemcpyReturn = 0x8209C53C;
constexpr uint32_t kMultiplyReturn1 = 0x8209C59C;
constexpr uint32_t kMultiplyReturn2 = 0x8209C5AC;

// Flush-to-zero off, as the callees' plain C++ expects at entry: MXCSR
// written only when flushing is on (the same mode either way; the adapters'
// disableFlushMode does the same). Called after each guest call, which may
// leave flushing on. Not after the native callees below (the command list's
// allocations, the native memcpy, the matrix multiply, frame interpolation's
// notes and camera blend, the vertex builder): none leaves the mode other
// than it found it (the multiply's and the builder's flushing is put back
// at their end; the others never write MXCSR), so after one of them flushing
// is still off, and a FlushOff there would only read MXCSR (stmxcsr, slow on
// the Athlon II) to find it off.
void FlushOff() { Fpscr::DisableFlush(); }

class Writer {
 public:
  Writer(const car_scene_draw::SceneDrawCalls& calls, uint32_t f, uint32_t list)
      : calls_(calls), f_(f), list_(list) {}

  // CommandList::AllocateSlots (one slot), the original where the list is
  // full (it prints its message and returns 0).
  uint32_t Slot(uint32_t lr) {
    if (!run_.empty()) {
      uint8_t* unused;
      return run_.Take(&unused);
    }
    const uint32_t first = command_list::AllocateSlots(list_, 1);
    if (first != 0) {
      return first;
    }
    return uint32_t(Call(kAllocateSlots, {list_, 1}, lr));
  }
  // A slot's words +0, +4 (and +8 for three). Inlined: ~25 a billboard
  // draw, each a call with its words spilled before; the run's case is a
  // few stores, the rest out of line.
  [[gnu::always_inline]] uint32_t Slot(uint32_t lr, std::initializer_list<uint32_t> words) {
    if (!run_.empty()) [[likely]] {
      uint8_t* p;
      const uint32_t slot = run_.Take(&p);  // the run's bytes, translated once
      if (p != nullptr) [[likely]] {
        for (const uint32_t w : words) {
          command_list::StoreAt(p, w);  // the slots are host order
          p += 4;
        }
        return slot;
      }
      return StoreSlot(slot, words.begin(), uint32_t(words.size()));
    }
    return StoreSlot(Slot(lr), words.begin(), uint32_t(words.size()));
  }
  // The next `count` Slot calls' slots taken at once, where the singles
  // would all have succeeded natively (else they're taken one by one, as
  // before). Nothing else may allocate on the list until they're used.
  void Reserve(uint32_t count) { run_ = SlotRun(ReserveSlots(list_, count), count); }
  uint64_t Call(uint32_t function, std::initializer_list<uint64_t> regs, uint32_t lr,
                std::initializer_list<double> fregs = {}) {
    const uint64_t r3 = calls_.call(function, regs.begin(), int(regs.size()), fregs.begin(),
                                    int(fregs.size()), f_, lr);
    FlushOff();
    return r3;
  }
  uint32_t list() const { return list_; }

 private:
  // A slot's words, in host order (the command list's slots,
  // command_list.h).
  [[gnu::noinline]] static uint32_t StoreSlot(uint32_t slot, const uint32_t* words,
                                              uint32_t count) {
    command_list::StoreWords(slot, words, count);
    return slot;
  }

  const car_scene_draw::SceneDrawCalls& calls_;
  uint32_t f_;
  uint32_t list_;
  SlotRun run_;
};

// The XPR's host-order table (models/xpr.h) for `xpr`, found once per thread
// and address: a table is kept at its address for the process (never freed
// or moved), so the pointer stays good; only its answers (Entries()) come
// and go with the XPR's life, and are read again at each use. Saves
// XprTableFor's lock on every LightGroups::Draw (per area, per pass).
const models::XprTable* XprTableCached(uint32_t xpr) {
  struct Entry {
    uint32_t xpr = 0;
    const models::XprTable* table = nullptr;
  };
  constexpr uint32_t kEntries = 16;
  thread_local Entry cache[kEntries];
  thread_local uint32_t next = 0;
  for (const Entry& e : cache) {
    if (e.table != nullptr && e.xpr == xpr) {
      return e.table;
    }
  }
  const models::XprTable* const table = models::XprTableFor(xpr);
  cache[next] = {xpr, table};
  next = (next + 1) % kEntries;
  return table;
}


// What the billboards' chunks leave to the pass (the states in effect where
// the render queue replays them, the same at every billboard chunk; read
// from the replay's state at their draws, docs/shader-rework-step4-sprites.md).
constexpr uint8_t kBillboardZFunc = 6;         // gpu::CompareOp: greater or equal
constexpr uint32_t kBillboardAlphaFunc = 4;    // the alpha test's (blend mode 2): greater
constexpr uint32_t kBillboardMinFilter = 1;    // sampler states 20, 16, 24
constexpr uint32_t kBillboardMagFilter = 1;
constexpr uint32_t kBillboardMipFilter = 1;
constexpr uint32_t kBillboardAddress = 0;      // sampler states 0, 4, 8
// Blend mode 2 sets no blend: the pass's (blending on, source alpha and its
// inverse, add).
constexpr uint32_t kBillboardMode2Src = 6, kBillboardMode2Dst = 7;
constexpr bool kBillboardMode2Blend = true;

// --scene_sprites_draws (docs/shader-rework-step4-sprites.md): the
// billboards' quads, built into the game's vertex ring as before (inside
// frame interpolation's camera blend, its commands in a chunk that's never
// handed over), drawn by our renderer: the states RecordState would record
// by the material's alpha and blend modes, the transform its identity times
// the camera pass's view times its projection, and a chunk holding only the
// list's marker handed to the render queue as the original's (layer `set` +
// 4, depth 0.0). Only the quad lists' alpha modes (the only ones the light
// groups give); false for the others, recorded as before.
bool RecordOurBillboards(const car_scene_draw::SceneDrawCalls& calls, uint32_t f,
                         uint32_t set, uint32_t material, uint32_t list, Writer& w,
                         const std::function<uint64_t(uint32_t, uint32_t, uint32_t,
                                                      std::initializer_list<uint64_t>,
                                                      std::initializer_list<double>)>& vtable_call,
                         const std::function<uint32_t(uint32_t)>& scene_of, uint64_t& r3) {
  const Material m(material);
  const int32_t alpha = int32_t(m.alpha_mode());
  switch (alpha) {
    case 2: case 4: case 8: case 16: case 32: case 64:
    case 256: case 512: case 1024: case 2048:
      break;
    default:
      return false;
  }
  if (command_list::OpenChunk(list) == command_list::OpenResult::kNested) {
    w.Call(kOpenChunk, {list}, 0x8209CC80);
  }
  const uint32_t first_vertex =
      ((G::ring_half() << 12) + G::ring_count()) * 28 + G::ring_vertices_address();
  Store(f - kVerticesFrame, f);
  struct Slots {
    Writer* w;
    uint32_t list;
  } user{&w, list};
  const SlotAllocator slots{
      [](void* u, uint32_t count, uint32_t return_address) -> uint32_t {
        auto& s = *static_cast<Slots*>(u);
        const uint32_t first = command_list::AllocateSlots(s.list, count);
        if (first != 0) {
          return first;
        }
        return uint32_t(s.w->Call(kAllocateSlots, {s.list, count}, return_address));
      },
      &user, list};
  const uint32_t counted = interpolation::BlendState_BuildBillboardVertices(set, material, slots);
  command_list::CloseChunk(list);
  r3 = list;
  if (counted == 0) {
    return true;
  }
  // The ring's vertices (28 bytes, host order: x, y, z, 1.0, the color, u,
  // v), each quad as two triangles (0, 1, 2 and 0, 2, 3, the quad list's).
  static std::vector<draws::sprites::Vertex> vertices;
  vertices.clear();
  const uint32_t quads = counted / 4;
  const uint8_t* ring = guest::PlainRange(first_vertex, counted * 28);
  auto vertex_at = [&](uint32_t i) {
    uint32_t words[7];
    if (ring) {
      std::memcpy(words, ring + 28 * i, 28);
    } else {
      for (uint32_t k = 0; k < 7; k++) {
        std::memcpy(&words[k], guest::Pointer(first_vertex + 28 * i + 4 * k), 4);
      }
    }
    return draws::sprites::Vertex{std::bit_cast<float>(words[0]), std::bit_cast<float>(words[1]),
                                  std::bit_cast<float>(words[2]), words[4],
                                  std::bit_cast<float>(words[5]), std::bit_cast<float>(words[6])};
  };
  for (uint32_t q = 0; q < quads; q++) {
    const draws::sprites::Vertex v[4] = {vertex_at(4 * q), vertex_at(4 * q + 1),
                                         vertex_at(4 * q + 2), vertex_at(4 * q + 3)};
    vertices.insert(vertices.end(), {v[0], v[1], v[2], v[0], v[2], v[3]});
  }
  // The transform: the identity times (the view times the projection), as
  // RecordState's two multiplies.
  uint32_t view[16], projection[16], view_projection[16], product[16];
  guest::LoadWords(Pass(set).camera_pass().view_address(), 16, view);
  guest::LoadWords(Pass(set).camera_pass().projection_address(), 16, projection);
  matrix_math::MultiplyWords(view_projection, view, projection);
  uint32_t identity[16] = {};
  for (uint32_t i = 0; i < 4; i++) {
    identity[5 * i] = 0x3F800000u;
  }
  matrix_math::MultiplyWords(product, identity, view_projection);
  FlushOff();
  draws::sprites::Sprite sprite;
  sprite.transform = reinterpret_cast<const float*>(product);
  draws::RenderState& st = sprite.state;
  st.cull = 0;  // render state 56 = 0
  if (alpha == 1024) {
    // Render state 208 (DepthBias) = the alpha reference global, put back to
    // 0 after the draw; the slope left as the pass has it (0).
    st.own_depth_bias = 1;
    st.depth_bias_constant = G::alpha_ref();
    st.depth_bias_slope = 0.0f;
  }
  st.z_enable = 1;
  st.z_write = 0;
  st.z_func = kBillboardZFunc;
  switch (int32_t(m.blend_mode())) {
    case 2:
      sprite.alpha_func = kBillboardAlphaFunc;
      sprite.alpha_ref = float(double(64)) * (1.0f / 255.0f);  // render state 100 = 64
      st.blend = kBillboardMode2Blend ? 1 : 0;
      st.src_color = st.src_alpha = uint8_t(render::BlendFactor(kBillboardMode2Src));
      st.dst_color = st.dst_alpha = uint8_t(render::BlendFactor(kBillboardMode2Dst));
      break;
    case 4:
      st.blend = 1;
      st.src_color = st.src_alpha = uint8_t(render::BlendFactor(1));
      st.dst_color = st.dst_alpha = uint8_t(render::BlendFactor(1));
      break;
    default: {
      static bool logged = false;
      if (!logged) {
        logged = true;
        ITC_LOG_WARN("our sprite draws: a billboard group with blend mode {} (drawn opaque)",
                     m.blend_mode());
      }
      break;
    }
  }
  st.color_op = st.alpha_op = uint8_t(gpu::BlendOp::kAdd);
  // Stage 0: the material's texture (none: the replay's white placeholder,
  // as for a stage set to nothing).
  sprite.texture.kind = draws::TextureKind::kGameTexture;
  sprite.texture.value = m.texture();
  sprite.texture.min_filter = kBillboardMinFilter;
  sprite.texture.mag_filter = kBillboardMagFilter;
  sprite.texture.mip_filter = kBillboardMipFilter;
  sprite.texture.address_u = sprite.texture.address_v = sprite.texture.address_w =
      kBillboardAddress;
  const uint32_t our_list = draws::sprites::Add(sprite, vertices);
  // The render states RecordState and Record record, left to the chunks
  // after it.
  using Slot = draws::sprites::Slot;
  Slot before[16], after[3];
  uint32_t n = 0;
  if (alpha == 1024) {
    before[n++] = {1, 2, 0, 0};
    before[n++] = {56, 0, 0, 0};
    before[n++] = {208, std::bit_cast<uint32_t>(G::alpha_ref()), 0, 0};
  } else if (alpha == 16 || alpha == 32 || alpha == 64 || alpha == 256) {
    before[n++] = {1, 1, 0, 0};
    before[n++] = {56, 0, 0, 0};
  }
  switch (int32_t(m.blend_mode())) {
    case 1:
      before[n++] = {1, 1, 0, 0};
      before[n++] = {96, 0, 0, 0};
      break;
    case 2:
      before[n++] = {1, 2, 0, 0};
      before[n++] = {96, 1, 0, 0};
      before[n++] = {100, 64, 0, 0};
      break;
    case 4:
      before[n++] = {1, 4, 0, 0};
      before[n++] = {60, 1, 0, 0};
      before[n++] = {80, 0, 0, 0};
      before[n++] = {76, 1, 0, 0};
      before[n++] = {72, 1, 0, 0};
      break;
    case 8:
      before[n++] = {1, 2, 0, 0};
      before[n++] = {76, 4, 0, 0};
      before[n++] = {72, 0, 0, 0};
      break;
    case 16:
      before[n++] = {1, 3, 0, 0};
      before[n++] = {80, 4, 0, 0};
      before[n++] = {76, 1, 0, 0};
      before[n++] = {72, 6, 0, 0};
      break;
    default:
      break;
  }
  before[n++] = {1, 2, 0, 0};
  before[n++] = {48, 0, 0, 0};
  before[n++] = {40, 1, 0, 0};
  after[0] = {1, 2, 0, 0};
  after[1] = {208, std::bit_cast<uint32_t>(G::zero()), 0, 0};
  after[2] = {48, 1, 0, 0};
  const std::optional<uint32_t> header = draws::sprites::RecordMarker(
      list, our_list, std::span<const Slot>(before, n), std::span<const Slot>(after, 3));
  if (!header) {
    return true;
  }
  const double zero = double(G::zero());
  const uint32_t object2 = scene_of(0x8209CD70);
  const uint32_t queue = uint32_t(vtable_call(object2, 2, 0x8209CD80, {}, {}));
  r3 = vtable_call(queue, 4, 0x8209CD9C, {*header, Pass(set).layer()}, {zero});
  return true;
}

}  // namespace

uint32_t RecordBillboardState(const car_scene_draw::SceneDrawCalls& calls,
                              uint32_t stack, uint32_t set, uint32_t list, uint32_t material) {
  ITC_NATIVE_RUNNING("sub_8209C1A0 Billboards::RecordState");
  const uint32_t f = stack - kStateFrame;
  Store(f, stack);  // the back chain, as stwu
  Writer w(calls, f, list);

  // The alpha mode's render states.
  const Material m(material);
  const int32_t alpha = int32_t(m.alpha_mode());
  {
    // The render states' slots up to the memcpy, taken at once (the
    // material isn't in the command list: the slots' stores don't change it).
    uint32_t count = 3;
    if (alpha == 16 || alpha == 32 || alpha == 64 || alpha == 256) {
      count += 2;
    } else if (alpha == 1024) {
      count += 3;
    }
    switch (int32_t(m.blend_mode())) {
      case 1: count += 2; break;
      case 2: count += 3; break;
      case 4: count += 5; break;
      case 8: count += 3; break;
      case 16: count += 4; break;
      default: break;
    }
    w.Reserve(count);
  }
  if (alpha == 16 || alpha == 32 || alpha == 64 || alpha == 256) {
    w.Slot(0x8209C260, {1, 1, 0});
    w.Slot(0x8209C27C, {56, 0});
  } else if (alpha == 1024) {
    Stfs(f + 80, double(G::alpha_ref()));
    w.Slot(0x8209C20C, {1, 2, 0});
    w.Slot(0x8209C228, {56, 0});
    w.Slot(0x8209C244, {208, Load(f + 80)});
  }

  // The blend mode's.
  switch (int32_t(m.blend_mode())) {
    case 1:
      w.Slot(0x8209C45C, {1, 1, 0});
      w.Slot(0x8209C478, {96, 0});
      break;
    case 2:
      w.Slot(0x8209C40C, {1, 2, 0});
      w.Slot(0x8209C428, {96, 1});
      w.Slot(0x8209C444, {100, 64});
      break;
    case 4:
      w.Slot(0x8209C384, {1, 4, 0});
      w.Slot(0x8209C3A0, {60, 1});
      w.Slot(0x8209C3BC, {80, 0});
      w.Slot(0x8209C3D8, {76, 1});
      w.Slot(0x8209C3F4, {72, 1});
      break;
    case 8:
      w.Slot(0x8209C338, {1, 2, 0});
      w.Slot(0x8209C354, {76, 4});
      w.Slot(0x8209C370, {72, 0});
      break;
    case 16:
      w.Slot(0x8209C2C8, {1, 3, 0});
      w.Slot(0x8209C2E4, {80, 4});
      w.Slot(0x8209C300, {76, 1});
      w.Slot(0x8209C31C, {72, 6});
      break;
    default:
      break;
  }
  w.Slot(0x8209C490, {1, 2, 0});
  w.Slot(0x8209C4AC, {48, 0});
  w.Slot(0x8209C4C8, {40, 1});

  // The identity at +96 (its w column's 1.0 stores overwritten by the
  // vector stores, as the original's), the camera pass's view at +224.
  const double one = double(G::one());
  // The frame's +96 to +224 (the identity, then the 1.0 stores before the
  // product) translated once: it's the calling thread's stack.
  uint8_t* const frame96 = guest::PlainRange(f + 96, 128);
  const uint32_t one_bits = std::bit_cast<uint32_t>(float(one));  // as Stfs
  if (frame96) [[likely]] {
    for (uint32_t at : {108u, 124u, 140u, 156u}) {
      guest::StoreU32At(frame96 + (at - 96), one_bits);
    }
    for (uint32_t row = 0; row < 4; row++) {
      for (uint32_t col = 0; col < 4; col++) {
        guest::StoreU32At(frame96 + 16 * row + 4 * col, row == col ? 0x3F800000u : 0u);
      }
    }
  } else {
    for (uint32_t at : {108u, 124u, 140u, 156u}) {
      Stfs(f + at, one);
    }
    for (uint32_t row = 0; row < 4; row++) {
      for (uint32_t col = 0; col < 4; col++) {
        Store(f + 96 + 16 * row + 4 * col, row == col ? 0x3F800000u : 0u);
      }
    }
  }
  const uint32_t view = Pass(set).camera_pass().view_address();
  // Flushing is off here (see FlushOff): put back only after the guest's
  // memcpy.
  if (!native::Buffers_Memcpy(f + 224, view, 64, kMemcpyReturn)) {
    calls.memcpy(f + 224, view, 64, f, kMemcpyReturn);
    FlushOff();
  }

  // Command 7, vertex c0 x4: the identity x (the view x the pass's
  // projection at +80), both multiplies noted for frame interpolation.
  w.Slot(0x8209C548, {7, 4, 0x10004});
  uint32_t matrix = command_list::AllocateBytes(list, 64, false);
  if (matrix == 0) {
    matrix = uint32_t(w.Call(kAllocateBytes, {list, 64, 0}, 0x8209C574));
  }
  for (uint32_t at : {172u, 188u, 204u, 220u}) {
    if (frame96) [[likely]] {
      guest::StoreU32At(frame96 + (at - 96), one_bits);
    } else {
      Stfs(f + at, one);
    }
  }
  const uint32_t projection =
      Pass(set).camera_pass().projection_address();  // read again, as the original
  matrix_math::Multiply(f + 160, f + 224, projection, {f + 160, f + 224, projection},
                        kMultiplyReturn1);
  // Into the slot (host order): MultiplyIntoList.
  matrix_math::MultiplyIntoList(matrix, f + 96, f + 160, {matrix, f + 96, f + 160},
                                kMultiplyReturn2);
  // Flushing still off (see FlushOff).

  // The shaders and the texture (or none in stages 0 to 3): their slots
  // taken at once.
  w.Reserve(m.texture() != 0 ? 6 : 9);
  w.Slot(0x8209C5B8, {8, 1, 0});
  w.Slot(0x8209C5D8, {G::vertex_shader()});
  w.Slot(0x8209C5F4, {9, 1, 0});
  w.Slot(0x8209C614, {G::pixel_shader()});
  if (m.texture() != 0) {
    w.Slot(0x8209C638, {4, 1, 0});
    return w.Slot(0x8209C654, {0, m.texture()});
  }
  w.Slot(0x8209C668, {4, 4, 0});
  w.Slot(0x8209C684, {0, 0});
  w.Slot(0x8209C69C, {1, 0});
  w.Slot(0x8209C6B4, {2, 0});
  return w.Slot(0x8209C6CC, {3, 0});
}

uint64_t RecordBillboards(const car_scene_draw::SceneDrawCalls& calls,
                          uint32_t stack, uint32_t set, uint32_t material) {
  ITC_NATIVE_RUNNING("sub_8209CC38 Billboards::Record");
  const uint32_t f = stack - kRecordFrame;
  Store(f, stack);  // the back chain, as stwu
  auto vtable_call = [&](uint32_t object, uint32_t slot, uint32_t lr,
                         std::initializer_list<uint64_t> more = {},
                         std::initializer_list<double> fregs = {}) {
    uint64_t regs[4] = {object, 0, 0, 0};
    int count = 1;
    for (const uint64_t r : more) {
      regs[count++] = r;
    }
    const uint32_t function = Load(Load(object) + 4 * slot);
    const uint64_t r3 =
        calls.call(function, regs, count, fregs.begin(), int(fregs.size()), f, lr);
    FlushOff();
    return r3;
  };
  // The render manager's slot 8 (its plain C++ called directly where it's
  // the game's, app_start_up::RenderManagerScene).
  auto scene_of = [&](uint32_t lr) {
    const uint32_t manager = G::render_manager();
    const auto scene = app_start_up::RenderManagerScene(manager);
    return scene ? *scene : uint32_t(vtable_call(manager, 8, lr));
  };
  // The render manager's command list (its slot 8, then slot 1).
  const uint32_t object = scene_of(0x8209CC68);
  const uint32_t list = uint32_t(vtable_call(object, 1, 0x8209CC78));
  Writer w(calls, f, list);
  if (draws::sprites::Enabled()) {
    uint64_t r3 = 0;
    if (RecordOurBillboards(
            calls, f, set, material, list, w,
            [&](uint32_t o, uint32_t slot, uint32_t lr, std::initializer_list<uint64_t> more,
                std::initializer_list<double> fregs) {
              return vtable_call(o, slot, lr, more, fregs);
            },
            scene_of, r3)) {
      return r3;
    }
  }
  if (command_list::OpenChunk(list) == command_list::OpenResult::kNested) {
    w.Call(kOpenChunk, {list}, 0x8209CC80);
  }
  const uint32_t chunk = w.Slot(0x8209CC8C);
  command_list::StoreU16(chunk + 2, 5);
  command_list::Store(chunk + 4, 0);

  // Flushing off at its end as at its start (see FlushOff).
  RecordBillboardState(calls, f, set, list, material);
  // BuildVertices' frame's back chain, as its adapter makes it (its slots'
  // calls run from it).
  Store(f - kVerticesFrame, f);
  struct Slots {
    Writer* w;
    uint32_t list;
  } user{&w, list};
  const SlotAllocator slots{
      [](void* u, uint32_t count, uint32_t return_address) -> uint32_t {
        auto& s = *static_cast<Slots*>(u);
        const uint32_t first = command_list::AllocateSlots(s.list, count);
        if (first != 0) {
          return first;
        }
        return uint32_t(s.w->Call(kAllocateSlots, {s.list, count}, return_address));
      },
      &user, list};  // its plain allocation is command_list's: runs may be reserved
  // Flushing off after it as before (see FlushOff): its slots' guest calls
  // are followed by FlushOff, its own flushing put back at its end.
  const uint32_t counted =
      interpolation::BlendState_BuildBillboardVertices(set, material, slots);

  // Three render states (alpha reference 0.0, alpha test off) and command
  // 36.
  const double zero = double(G::zero());
  Stfs(f + 80, zero);
  w.Reserve(4);
  w.Slot(0x8209CCDC, {1, 2, 0});
  w.Slot(0x8209CD00, {208, Load(f + 80)});
  w.Slot(0x8209CD20, {48, 1});
  w.Slot(0x8209CD3C, {36, 0, 0});
  command_list::CloseChunk(list);
  if (counted == 0) {
    return list;  // CloseChunk's r3
  }
  // Handed to the render queue (slot 8, its slot 2, then slot 4: the chunk,
  // the set's layer, depth 0.0).
  const uint32_t object2 = scene_of(0x8209CD70);
  const uint32_t queue = uint32_t(vtable_call(object2, 2, 0x8209CD80));
  return vtable_call(queue, 4, 0x8209CD9C, {chunk, Pass(set).layer()}, {zero});
}

uint64_t DrawBillboards(const car_scene_draw::SceneDrawCalls& calls,
                        uint32_t stack, uint32_t set, uint32_t material) {
  ITC_NATIVE_RUNNING("sub_8209CDB0 Billboards::Draw");
  const uint32_t f = stack - kDrawFrame;
  Store(f, stack);  // the back chain, as stwu
  if (Material(material).light_count() == 0) {
    return 0;
  }
  // Record inside its wrap's checks (--debug_hide, --watch_lights,
  // --find_per_frame_state).
  if (!debug::IsHidden(0x8209CC38)) {
    debug::WatchLights(material);
    debug::FrameStateDiff_Before();
    FlushOff();
    // Flushing off at its end as at its start (see FlushOff).
    RecordBillboards(calls, f, set, material);
    debug::FrameStateDiff_After("draw step part", 0x8209CC38);
  }
  return 1;
}

uint64_t DrawLightGroups(const car_scene_draw::SceneDrawCalls& calls,
                         uint32_t stack, uint32_t set, uint32_t groups, uint32_t xpr,
                         uint32_t animations) {
  ITC_NATIVE_RUNNING("sub_82148658 LightGroups::Draw");
  const uint32_t f = stack - kGroupsFrame;
  Store(f, stack);  // the back chain, as stwu
  const uint32_t material = f + 80;
  uint64_t r3 = set;
  const schema::LightGroups list(groups);
  const Material m(material);
  uint32_t group = list.first_group_address();  // the original's r31
  // A word of the light file (host order since its parse,
  // course_scenery::LightFileToHostOrder) read through a host pointer
  // translated once, else translated here: read again each time, as the
  // original does.
  auto file_word = [](const uint8_t* bytes, uint32_t offset, uint32_t address) {
    uint32_t v;
    std::memcpy(&v, bytes != nullptr ? bytes + offset : guest::Pointer(address + offset), 4);
    return v;
  };
  // The group count (the file's first word), translated once.
  const uint8_t* const list_bytes = guest::PlainRange(groups, 4);
  if (file_word(list_bytes, 0, groups) == 0) {
    return r3;
  }
  // A group's flags (+0), texture id (+4) and light count (+44).
  constexpr uint32_t kGroupReadBytes = 48;
  // The XPR's table, found once per draw (no lock after the first); its
  // answers read per group, as anything between (DrawBillboards' guest
  // calls) may drop them.
  const models::XprTable* const xpr_table = xpr != 0 ? XprTableCached(xpr) : nullptr;
  for (uint32_t i = 0;;) {
    const uint32_t count_at = group + 44;  // r29: the group's light count
    const uint32_t lights = count_at + 16;  // r27
    // The material (this frame's) and the group's flags, texture id and
    // light count (file data) each translated once, where both are plain
    // and apart (the material's stores then can't change the words read):
    // the same stores in the same order as InitBillboardMaterial's and the
    // setters', then the same reads. Else field by field, as before.
    uint8_t* const material_bytes = guest::PlainRange(material, Material::kSize);
    const uint8_t* const group_bytes = guest::PlainRange(group, kGroupReadBytes);
    const bool apart = uint64_t(material) + Material::kSize <= group ||
                       uint64_t(group) + kGroupReadBytes <= material;
    // The group's words read through `group_bytes` where the fast path
    // below takes it (each read again, as the original does), else through
    // the view.
    const uint8_t* const group_read =
        material_bytes != nullptr && group_bytes != nullptr && apart ? group_bytes : nullptr;
    uint32_t texture_id = 0;
    if (group_read != nullptr) [[likely]] {
      auto word = [&](uint32_t offset) {
        uint32_t v;
        std::memcpy(&v, group_bytes + offset, 4);
        return v;
      };
      // InitBillboardMaterial's stores.
      guest::StoreU32At(material_bytes + 8, 0);
      guest::StoreU32At(material_bytes + 0, 1);
      guest::StoreU32At(material_bytes + 4, 1);
      guest::StoreU32At(material_bytes + 12, 0);
      guest::StoreU32At(material_bytes + 16, 0);
      guest::StoreU32At(material_bytes + 32, 0);
      guest::StoreU32At(material_bytes + 36, 0);
      const uint32_t flags = word(0);
      guest::StoreU32At(material_bytes + 0, (flags & 0x200) ? 1024u : (flags & 0x10) ? 64u : 32u);
      guest::StoreU32At(material_bytes + 4, (word(0) & 0x40) ? 2u : 4u);
      if (xpr != 0) {
        texture_id = word(4);
      }
    } else {
      InitBillboardMaterial(material);
      const uint32_t flags = file_word(nullptr, 0, group);
      m.set_alpha_mode((flags & 0x200) ? 1024u : (flags & 0x10) ? 64u : 32u);
      m.set_blend_mode((file_word(nullptr, 0, group) & 0x40) ? 2u : 4u);
      if (xpr != 0) {
        texture_id = file_word(nullptr, 4, group);
      }
    }
    if (xpr != 0) {
      uint32_t texture = texture_id;
      if (animations != 0) {
        const uint64_t index = course_scenery::FindAnimationByTexture(animations, texture);
        if (int32_t(index) >= 0) {
          // The frame entry's texture id (+4, host order).
          texture = scenery_lists::AnimationWord(
              scenery_lists::AnimationCurrentFrame(animations, uint32_t(index)) + 4);
        }
      }
      // XPR::GetTexture inside its wrap's checks (r3 left as the XPR when
      // --debug_hide names it).
      uint64_t got = xpr;
      if (!debug::IsHidden(kXprGetTexture)) {
        debug::FrameStateDiff_Before();
        // The table's answer while it holds one (XPR::GetTexture's sum,
        // swapped once at XPR::Create), else the XPR's words.
        const models::XprEntries* const entries =
            xpr_table != nullptr ? xpr_table->Entries() : nullptr;
        got = entries != nullptr ? entries->Texture(texture)
                                 : models::XprGetTexture(xpr, texture);
        debug::FrameStateDiff_After("draw step part", kXprGetTexture);
      }
      m.set_texture(uint32_t(got));
    }
    SetBillboardLights(material, file_word(group_read, 44, group), lights);
    r3 = DrawBillboards(calls, f, set, material);
    i++;
    group = file_word(group_read, 44, group) * 48 + lights;
    if (i >= file_word(list_bytes, 0, groups)) {
      break;
    }
  }
  return r3;
}

}  // namespace sprites
