// The light billboards' recording (docs/functions/sprites.md):
// Billboards::Record (sub_8209CC38) and Billboards::Draw (sub_8209CDB0), and
// the light groups' draw above them. Each keeps the original's frame (its
// back chain written as stwu does) and runs its guest calls from it with the
// original's return addresses. The lights are drawn through our renderer as
// one instanced draw a material (draws/sprites/sprites.h, kProgramBillboard),
// their quads built in the vertex shader; Record runs inside the checks its diagnostics'
// wrap puts around the original (src/debug/frame_state_diff.cpp).

#include "sprites/billboards.h"

#include "car_scene_draw/car_scene_draw.h"
#include "car_scene_draw/ops.h"
#include "cameras/precise_places.h"
#include "guest.h"
#include "schema/cameras.h"
#include "schema/sprites.h"

#include "app_start_up/start_up.h"
#include "base/log.h"
#include "course_scenery/course_scenery.h"
#include "debug/frame_state_diff.h"
#include "draws/sprites/sprites.h"
#include "gpu/types.h"
#include "render/state.h"
#include "models/xpr.h"
#include "scenery_lists/scenery_lists.h"

#include <bit>
#include <cmath>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <optional>
#include <vector>

namespace sprites {

namespace {

using namespace car_scene_draw::ops;

constexpr uint32_t kRecordFrame = 160;
constexpr uint32_t kDrawFrame = 96;
constexpr uint32_t kGroupsFrame = 192;
constexpr uint32_t kXprGetTexture = 0x82597118;

using G = schema::SpritesGlobals;
using Material = schema::BillboardMaterial;
using Pass = schema::BillboardPass;


// Flush-to-zero off, as the callees' plain C++ expects at entry: MXCSR
// written only when flushing is on (the same mode either way; the adapters'
// disableFlushMode does the same). Called after each guest call, which may
// leave flushing on. Not after the native callees below (the command list's
// allocations, the native memcpy, the matrix multiply, the vertex builder): none leaves the mode other
// than it found it (the multiply's and the builder's flushing is put back
// at their end; the others never write MXCSR), so after one of them flushing
// is still off, and a FlushOff there would only read MXCSR (stmxcsr, slow on
// the Athlon II) to find it off.
void FlushOff() { Fpscr::DisableFlush(); }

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
// from the replay's state at their draws, docs/archived_docs/shader-rework-step4-sprites.md).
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

// The light billboards' values for a camera pass: the same for every group
// drawn in it, worked out once a pass and frame (BillboardPassBlocks).
namespace billboard = draws::sprites::billboard;
struct PassValues {
  float transform[16];
  float camera[4 * billboard::kSlots];
};

void ComputePassValues(const schema::CameraPass& camera_pass, PassValues& out) {
  uint32_t product_words[16];
  float* const camera = out.camera;
  // The transform: the camera pass's view times its projection, as the pass
  // stores it (+144; the original's RecordState multiplied the view by the
  // projection, and the identity by that).
  guest::LoadWords(camera_pass.view_projection_address(), 16, product_words);
  uint32_t view[16];
  guest::LoadWords(camera_pass.view_address(), 16, view);
  // What BuildVertices read of the pass and the globals, for every light
  // (draws/sprites/sprites.h, block 1): the view's columns (right, up, and
  // forward times the forward scale), the eye and the size scale, the look
  // direction flattened in y and normalized, the draw distance (+548,
  // capped) squared.
  const uint32_t pass_address = camera_pass.address;
  auto pass_float = [&](uint32_t offset) { return guest::LoadFloat(pass_address + offset); };
  auto view_float = [&](uint32_t i) { return std::bit_cast<float>(view[i]); };
  const float forward_scale = G::forward_scale();
  const float eye_x = pass_float(400), eye_y = pass_float(404), eye_z = pass_float(408);
  float look_x = pass_float(416) - eye_x, look_z = pass_float(424) - eye_z;
  const float look_squared = look_x * look_x + look_z * look_z;
  if (look_squared != 0.0f) {
    const float inverse = 1.0f / std::sqrt(look_squared);
    look_x *= inverse;
    look_z *= inverse;
  } else {
    look_x = look_z = 0.0f;
  }
  float distance = pass_float(548);
  if (!(distance < G::farthest())) {
    distance = G::farthest();
  }
  auto slot = [&](uint32_t s, float x, float y, float z, float w) {
    camera[4 * s] = x;
    camera[4 * s + 1] = y;
    camera[4 * s + 2] = z;
    camera[4 * s + 3] = w;
  };
  slot(billboard::kRight, view_float(0), view_float(4), view_float(8), 0.0f);
  slot(billboard::kUp, view_float(1), view_float(5), view_float(9), 0.0f);
  slot(billboard::kForward, view_float(2) * forward_scale, view_float(6) * forward_scale,
       view_float(10) * forward_scale, 0.0f);
  slot(billboard::kEye, eye_x, eye_y, eye_z, G::size_scale());
  slot(billboard::kLook, look_x, distance * distance, look_z, 0.0f);
  std::memcpy(out.transform, product_words, sizeof(out.transform));
  if (draws::camera_relative::PreciseVertices()) {
    // The lights are in the world: the shader takes the main camera's place off, as floats (in the
    // directions' w), so the rest here is measured from that rounded place.
    namespace precise = cameras::precise;
    const auto place = draws::camera_relative::Split(precise::Main());
    draws::camera_relative::Matrix transform;
    guest::LoadWords(precise::ActiveViewProjection(pass_address), 16,
                     reinterpret_cast<uint32_t*>(transform.data()));
    transform = precise::MovedTo(
        transform, {-double(place.rest[0]), -double(place.rest[1]), -double(place.rest[2])});
    std::memcpy(out.transform, transform.data(), sizeof(out.transform));
    const precise::Double3 eye = precise::ActiveEye(pass_address);
    for (uint32_t i = 0; i < 3; i++) {
      camera[4 * i + 3] = place.coarse[i];
      camera[4 * billboard::kEye + i] = float(eye[i] + double(place.rest[i]));
    }
  }
  FlushOff();
}

// The camera pass's blocks this frame: the values worked out and their blocks
// looked up at the pass's first group in a frame, kept for the rest (a few
// passes a frame: the light groups of a pass are drawn one after another).
// Keyed by the pass's address and the sprites' frame: a temporary check
// found a pass's values never changing between its groups in a
// frame (1.7 million hits over an attract race, none differing), and the
// stored view-projection always equal, bit for bit, to the view times the
// projection.
draws::sprites::BillboardPassBlocks BillboardPassBlocks(uint32_t set) {
  struct Entry {
    uint32_t pass = 0;
    uint64_t frame = UINT64_MAX;
    draws::sprites::BillboardPassBlocks blocks;
  };
  constexpr uint32_t kEntries = 8;
  static Entry cache[kEntries];
  static uint32_t next = 0;
  const auto camera_pass = Pass(set).camera_pass();
  const uint64_t frame = draws::sprites::FrameNumber();
  for (const Entry& e : cache) {
    if (e.frame == frame && e.pass == camera_pass.address) {
      return e.blocks;
    }
  }
  Entry& e = cache[next];
  next = (next + 1) % kEntries;
  e.pass = camera_pass.address;
  e.frame = frame;
  PassValues values;
  ComputePassValues(camera_pass, values);
  e.blocks = draws::sprites::BillboardBlocks(values.transform, values.camera);
  return e.blocks;
}

// The billboards drawn by our renderer (docs/archived_docs/shader-rework-step4-sprites.md):
// the material's lights as one instanced draw (their quads built in the
// vertex shader; no commands recorded), the states the original's
// RecordState recorded by the material's alpha and blend modes, the
// transform the camera pass's view times its projection, and a chunk holding only the list's marker handed to
// the render queue as the original's chunk (layer `set` + 4, depth 0.0).
// Only the quad lists' alpha modes (the only ones the light groups give):
// the others draw nothing (warned once). r3 0 where nothing is queued (the
// original left the 360 command list's address there, which its callers
// don't read).
uint64_t RecordOurBillboards(uint32_t set, uint32_t material,
                             const std::function<uint64_t(uint32_t, uint32_t, uint32_t,
                                                          std::initializer_list<uint64_t>,
                                                          std::initializer_list<double>)>& vtable_call,
                             const std::function<uint32_t(uint32_t)>& scene_of) {
  const Material m(material);
  const int32_t alpha = int32_t(m.alpha_mode());
  switch (alpha) {
    case 2: case 4: case 8: case 16: case 32: case 64:
    case 256: case 512: case 1024: case 2048:
      break;
    default: {
      static bool logged = false;
      if (!logged) {
        logged = true;
        ITC_LOG_WARN("our sprite draws: billboards with alpha mode {} (points: not drawn)",
                     alpha);
      }
      return 0;
    }
  }
  // The lights (+32 count, +36 the first; 48 bytes each, host order since
  // the light file's parse), handed over whole: the vertex shader builds
  // each one's quad and drops the ones BuildVertices skipped
  // (draws/sprites/sprites.h, kProgramBillboard). The ring isn't used.
  const uint32_t light_count = m.light_count();
  if (light_count == 0 || light_count > (1u << 20)) {
    return 0;
  }
  constexpr uint32_t kLightBytes = draws::sprites::instance::kStride;
  const uint32_t lights = m.lights().address;
  const uint8_t* light_bytes = guest::PlainRange(lights, light_count * kLightBytes);
  static std::vector<uint8_t> gathered;
  if (light_bytes == nullptr) [[unlikely]] {
    gathered.resize(size_t(light_count) * kLightBytes);
    for (uint32_t i = 0; i < light_count * kLightBytes; i += 4) {
      std::memcpy(gathered.data() + i, guest::Pointer(lights + i), 4);
    }
    light_bytes = gathered.data();
  }
  const draws::sprites::BillboardPassBlocks blocks = BillboardPassBlocks(set);
  draws::sprites::Sprite sprite;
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
  const uint32_t our_list =
      draws::sprites::AddBillboards(sprite, blocks, light_bytes, light_count);
  const uint32_t header = draws::sprites::RecordMarker(our_list);
  const double zero = double(G::zero());
  const uint32_t object2 = scene_of(0x8209CD70);
  const uint32_t queue = uint32_t(vtable_call(object2, 2, 0x8209CD80, {}, {}));
  return vtable_call(queue, 4, 0x8209CD9C, {header, Pass(set).layer()}, {zero});
}

}  // namespace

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
  // (The original first fetched the 360 command list, the render manager's
  // slot 8 then slot 1: gone with the list.)
  return RecordOurBillboards(
      set, material,
      [&](uint32_t o, uint32_t slot, uint32_t lr, std::initializer_list<uint64_t> more,
          std::initializer_list<double> fregs) { return vtable_call(o, slot, lr, more, fregs); },
      scene_of);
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
