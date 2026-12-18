// ScreenObject::Record (sub_82130978, docs/functions/screen-objects.md): the
// nitrous's radial blur, through our renderer (docs/shader-rework.md, step 5;
// docs/shader-rework-step5-frame.md). Written by hand from lift.py's
// translation of generated/ (the version before 2026-12-18 in history).
//
// The original recorded one chunk of the scene's command list: the camera
// pass's viewport, the frame resolved into the object's texture, render
// states, blend control 0x10706, vertex c0 (the view's corner), the shared
// shader pair 8, the vertex declaration, the texture and its sampler states,
// the rings' and the fan's inline draws, the render states back and the end.
// Now the state is pass lists of ours (draws/frame/frame.h), the draws ours
// (draws::post's textured color program: pair 8 is the post's pair 7 pixel
// shader, tx0 times the vertex color with its alpha, over a vertex shader
// that adds c0 to the position, done here on the CPU), and only the marker
// chunk goes to the render queue in the chunk's place, with the same key.
// The game logic between (the fade's counter, the texture coordinates'
// updates, the settings handed to the objects at +88 and +92) is the
// original's, call for call.

#include "screen_objects/screen_objects.h"

#include "lifted/functions.h"
#include "lifted/sdk.h"

#include "base/log.h"
#include "draws/frame/frame.h"
#include "draws/post/post.h"
#include "guest.h"
#include "render/state.h"

#include <bit>
#include <cstring>
#include <vector>

namespace screen_objects {

namespace {

constexpr uint32_t kRenderManager = 0x826BABA0;  // [..]: the render manager
constexpr uint32_t kCameraPasses = 0x826BAC00;   // 592 bytes a camera pass
constexpr uint32_t kZero = 0x82000A34;           // 0.0f
constexpr uint32_t kOne = 0x82000A30;            // 1.0f
constexpr uint32_t kEndThreshold = 0x82002A14;
constexpr uint32_t kFadeScale = 0x820087DC;
constexpr uint32_t kStrengthScale = 0x82001BE4;

// The object's fields (schema::ScreenObject's offsets).
constexpr uint32_t kTexture = 4, kWidth = 8, kHeight = 12, kX = 16, kY = 20;
constexpr uint32_t kRunning = 24, kHidden = 25, kStopping = 26, kSpeedSet = 27;
constexpr uint32_t kStrength = 76, kCameraPass = 80, kKey = 84, kGlow = 88, kSecond = 92;
constexpr uint32_t kFanVertices = 96, kFanCount = 60096;
constexpr uint32_t kFadeFlag = 76108, kFadeWord = 76112, kFade0 = 76116, kFade1 = 76120;
constexpr uint32_t kRingVertices = 76136, kRingCount = 127976;
constexpr uint32_t kEnd0 = 127980, kEnd1 = 127996;

// The game's vertex: 20 bytes, host order (vertex_arrays.cpp): x, y, the
// color (D3DCOLOR), u, v.
constexpr uint32_t kVertexStride = 20;

float LoadF(uint32_t address) { return guest::LoadFloat(address); }

// A word of the fan's or rings' vertices (host order, vertex_arrays.cpp).
uint32_t LoadVertexWord(uint32_t address) {
  uint32_t v;
  std::memcpy(&v, guest::Pointer(address), 4);
  return v;
}

// The caller's registers, passed on to the calls by address as the
// original's calls passed every argument register.
struct Regs {
  uint64_t r1, r13, r4, r5, r6, r7, r8, r9, r10;
};

lifted::Result CallAt(const Regs& regs, uint32_t function, uint64_t r3, double f1 = 0.0,
                      double f2 = 0.0, double f3 = 0.0, uint64_t r4 = 0, uint64_t r5 = 0,
                      bool own_r4_r5 = false) {
  lifted::Args a{regs.r1, regs.r13,
                 {r3, own_r4_r5 ? r4 : regs.r4, own_r4_r5 ? r5 : regs.r5, regs.r6, regs.r7,
                  regs.r8, regs.r9, regs.r10},
                 {f1, f2, f3}};
  return lifted::Call(function, a);
}

uint32_t Slot(uint32_t object, uint32_t byte) {
  return guest::LoadU32(lifted::VtableWord(object) + byte);
}

// The render manager's slot 8, then `byte` of its answer: the command list
// (4) or the render queue (8).
uint32_t Get(const Regs& regs, uint32_t byte) {
  const uint32_t manager = guest::LoadU32(kRenderManager);
  const uint32_t scene = uint32_t(CallAt(regs, Slot(manager, 32), manager).r3);
  return uint32_t(CallAt(regs, Slot(scene, byte), scene).r3);
}

// The game's vertices from `at` as draws::post's (40 bytes: the position in
// the target's pixels moved by c0, the view's corner, as the pair's vertex
// shader moves it; the color as D3DCOLOR's red, green, blue, alpha; u, v).
std::vector<uint8_t> PostVertices(uint32_t at, uint32_t count, float x, float y) {
  std::vector<uint8_t> out(size_t(count) * draws::post::vertex::kStride);
  for (uint32_t i = 0; i < count; i++) {
    const uint32_t v = at + i * kVertexStride;
    const uint32_t color = LoadVertexWord(v + 8);
    const float values[10] = {
        std::bit_cast<float>(LoadVertexWord(v + 0)) + x,
        std::bit_cast<float>(LoadVertexWord(v + 4)) + y,
        0.0f,
        1.0f,
        float((color >> 16) & 0xFF) / 255.0f,
        float((color >> 8) & 0xFF) / 255.0f,
        float(color & 0xFF) / 255.0f,
        float(color >> 24) / 255.0f,
        std::bit_cast<float>(LoadVertexWord(v + 12)),
        std::bit_cast<float>(LoadVertexWord(v + 16)),
    };
    std::memcpy(out.data() + size_t(i) * draws::post::vertex::kStride, values, sizeof(values));
  }
  return out;
}

}  // namespace

lifted::Result Record(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4,
                      uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9,
                      uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_82130978 ScreenObject::Record");
  const uint32_t object = uint32_t(r3);
  if (guest::LoadU8(object + kRunning) == 0) {
    guest::StoreU8(object + kSpeedSet, 0);
    return {r3, f1};
  }
  // The original's 288-byte frame (its callees' frames go below it).
  const uint32_t sp = uint32_t(r1) - 288;
  guest::StoreU32(sp, uint32_t(r1));
  const Regs regs{(r1 & 0xFFFFFFFF00000000ull) | sp, r13, r4, r5, r6, r7, r8, r9, r10};

  const float zero = LoadF(kZero), one = LoadF(kOne);
  const uint32_t pass = kCameraPasses + 592 * guest::LoadU32(object + kCameraPass);
  const uint32_t texture = guest::LoadU32(object + kTexture);
  const uint32_t list = Get(regs, 4);
  const bool fits = draws::frame::MarkersFit(list, 1);

  // --- The state before the draws (the original's commands 30, 25, 1, 3,
  // 7, 8, 9, 2; its 10 and 4, the declaration and texture, are our draws'
  // own) ---
  draws::frame::Chain before;
  // The camera pass's viewport (halfwords), Z 0.0 to 1.0.
  before.Viewport(uint16_t(guest::LoadU32(pass + 496)), uint16_t(guest::LoadU32(pass + 500)),
                  uint16_t(guest::LoadU32(pass + 504)), uint16_t(guest::LoadU32(pass + 508)),
                  zero, one);
  // The frame resolved into the texture: by the screen's rectangle when it
  // isn't at the corner, else whole; no clear.
  {
    const float no_color[4] = {};
    const uint32_t x = guest::LoadU32(object + kX), y = guest::LoadU32(object + kY);
    if (x != 0 || y != 0) {
      const int32_t rect[4] = {int32_t(x), int32_t(y),
                               int32_t(guest::LoadU32(object + kWidth) + x),
                               int32_t(guest::LoadU32(object + kHeight) + y)};
      before.ResolveRect(0, rect, texture, false, no_color, zero, 0);
    } else {
      before.Resolve(0, texture, false, no_color, zero, 0);
    }
  }
  // Alpha blend on, Z off, the viewport transform off, no culling.
  before.RenderStates({{60, 1}, {40, 0}, {304, 0}, {56, 0}});
  before.BlendControl(0, 0x10706);
  // Vertex c0: the view's corner (the pass's x and y as floats).
  const float view_x = float(double(int32_t(guest::LoadU32(pass + 496))));
  const float view_y = float(double(int32_t(guest::LoadU32(pass + 500))));
  {
    const uint32_t c0[4] = {std::bit_cast<uint32_t>(view_x), std::bit_cast<uint32_t>(view_y),
                            std::bit_cast<uint32_t>(zero), std::bit_cast<uint32_t>(zero)};
    before.Constants(0, 1, 0, 1, c0);
  }
  // The shared pair 8 (the replay's later draws inherit the shaders).
  before.VertexShader(uint32_t(CallAt(regs, 0x825896D8, 8).r3));
  before.PixelShader(uint32_t(CallAt(regs, 0x82589700, 8).r3));
  // Sampler 0: clamped, linear, mip filter 2.
  before.SamplerState(0, 0, 2);
  before.SamplerState(0, 4, 2);
  before.SamplerState(0, 20, 1);
  before.SamplerState(0, 16, 1);
  before.SamplerState(0, 24, 2);

  // --- The draws: pair 8 over the texture, blended by its alpha ---
  const uint32_t ours = draws::post::OpenList();
  auto draw = [&](uint32_t vertices, uint32_t count, gpu::Topology topology, uint64_t site) {
    const std::vector<uint8_t> v = PostVertices(vertices, count, view_x, view_y);
    draws::post::Vertices d;
    d.kind = draws::post::kTexturedColor;
    d.vertices = v.data();
    d.vertex_count = count;
    d.topology = uint8_t(topology);
    d.state = draws::post::StateFrom(true, 0x10706);
    d.texture_count = 1;
    d.textures[0] = draws::post::GameTexture(texture, 1, 1, 2, 2, 2);
    draws::post::AddVertices(ours, (uint64_t(object) << 8) | site, d);
  };

  // The rings (a triangle strip), until the fade's flag is set: their
  // coordinates moved first while the speed was set and the object shown,
  // the flag set when that answers 0.
  const bool shown = guest::LoadU8(object + kSpeedSet) != 0 && guest::LoadU8(object + kHidden) == 0;
  if (guest::LoadU8(object + kFadeFlag) == 0) {
    if (shown) {
      const lifted::Result o = UpdateRingCoordinates(regs.r1, r13, object);
      guest::StoreU8(object + kFadeFlag, uint8_t(o.r3) == 0 ? 1 : 0);
    }
    if (const uint32_t count = guest::LoadU32(object + kRingCount)) {
      draw(object + kRingVertices, count, gpu::Topology::kTriangleStrip, 0);
    }
  }
  lifted::f8212F600(regs.r1, r13, object, r4, r5, r6, r7, r8, r9, r10, f1);

  if (LoadF(object + kEnd1) > LoadF(kEndThreshold) || guest::LoadU8(object + kFadeFlag) != 0) {
    // The settings handed to the objects at +88 (slots 2, 10, 11) and +92
    // (slot 4).
    const uint32_t glow = guest::LoadU32(object + kGlow);
    CallAt(regs, Slot(glow, 8), glow, LoadF(object + 40));
    CallAt(regs, Slot(glow, 40), glow, LoadF(object + 44));
    CallAt(regs, Slot(glow, 44), glow, LoadF(object + 48));
    if (const uint32_t second = guest::LoadU32(object + kSecond)) {
      CallAt(regs, Slot(second, 16), second, LoadF(object + 64), LoadF(object + 68),
             LoadF(object + 72));
    }
    // The strength: faded in by the counter while it's below its end and not
    // stopping; the object's while not stopping; else faded out.
    const uint32_t counter_address = object + kFadeWord;
    const float fade_scale = LoadF(kFadeScale);
    const float end = float(double(LoadF(object + kFade0)) * double(fade_scale));
    const float counter = float(double(guest::LoadU32(counter_address)));
    const bool stopping = guest::LoadU8(object + kStopping) != 0;
    bool full = false;
    float strength;
    if (counter < end && !stopping) {
      const float t = float(double(counter) / double(end));
      strength = float(double(float(double(float(double(t) + double(one))) *
                                    double(LoadF(object + kStrength)))) *
                       double(LoadF(kStrengthScale)));
    } else if (!stopping) {
      strength = LoadF(object + kStrength);
      full = true;
    } else {
      const float out = float(double(LoadF(object + kFade1)) * double(fade_scale));
      strength = float(double(float(double(counter) / double(out))) *
                       double(LoadF(object + kStrength)));
    }
    if (shown) {
      UpdateFanCoordinates(regs.r1, r13, object, r4, r5, r6, r7, r8, strength);
      const uint32_t count = guest::LoadU32(counter_address);
      const bool stopping_now = guest::LoadU8(object + kStopping) != 0;
      if (!full && !stopping_now) {
        guest::StoreU32(counter_address, count + 1);
      } else if (!full && stopping_now && count != 0) {
        guest::StoreU32(counter_address, count - 1);
      }
    }
    // The fan (a triangle list).
    if (const uint32_t count = guest::LoadU32(object + kFanCount)) {
      draw(object + kFanVertices, count, gpu::Topology::kTriangleList, 1);
    }
    if (guest::LoadU8(object + kStopping) != 0) {
      lifted::f8212F778(regs.r1, r13, object, r4, r5, r6, r7, r8, r9, r10, strength);
    }
    if (guest::LoadU32(counter_address) == 0) {
      // Done: stopped.
      guest::StoreFloat(object + kEnd1, zero);
      guest::StoreU8(object + kRunning, 0);
      guest::StoreU8(object + kFadeFlag, 0);
      guest::StoreU32(counter_address, 0);
      guest::StoreU8(object + kStopping, 0);
      guest::StoreFloat(object + kEnd0, zero);
    }
  }

  // --- The state after: alpha blend on, Z on, the viewport transform on,
  // culling 6 ---
  draws::frame::Chain after;
  after.RenderStates({{60, 1}, {40, 1}, {304, 1}, {56, 6}});

  // The marker chunk to the render queue (its slot 4: the chunk, the key,
  // f1 = 0.0) in the original chunk's place; nothing where the list hadn't
  // the room.
  uint64_t out_r3 = r3;
  double out_f1 = f1;
  if (fits) {
    if (const std::optional<uint32_t> chunk =
            draws::frame::Markers(list, {before.list(), ours, after.list()})) {
      const uint32_t queue = Get(regs, 8);
      const lifted::Result o = CallAt(regs, Slot(queue, 16), queue, zero, 0.0, 0.0, *chunk,
                                      guest::LoadU32(object + kKey), true);
      out_r3 = o.r3;
      out_f1 = o.f1;
    }
  }
  guest::StoreU8(object + kSpeedSet, 0);
  return {out_r3, out_f1};
}

}  // namespace screen_objects
