// The post effects' records natively (post_effects.h,
// docs/functions/post-effects.md): ColorFilter::Record,
// TargetFilter::Record, MotionBlur::Record and the glow's star streaks
// (Glow::RecordStar and RecordStarPass; their math, the vector unit's
// steps included, as the translated code does it: this file builds with
// -ffp-model=strict and -ffp-contract=off). Step for step as the recompiled functions: their
// frames where the originals' are (with the words handed on there: the
// constants' blocks, the star's colors, offsets, weights and matrices; the
// words only the port reads are host values, E5 step 6), the
// render manager's getters, CameraPasses::RenderTarget (its diagnostics'
// wrap) and the render queue as guest calls with the originals' return
// addresses and the recording helpers as plain C++.
//
// The draws are our renderer's (draws/post/post.h, docs/archived_docs/shader-rework.md
// step 5): the chunks keep only the targets, resolves, clears, sampler
// states, begin and end states and a marker for each draw.

#include "base/float_mode.h"
#include "base/fmadds.h"
#include "post_effects/post_effects.h"

#include "guest.h"

#include "app_start_up/start_up.h"
#include "base/log.h"
#include "c_runtime/math.h"
#include "car_scene_draw/ops.h"
#include "base/unreached.h"
#include "draws/frame/frame.h"
#include "draws/shadows/shadows.h"
#include "frame_pacing/game_messages.h"
#include "frame_pacing/sim_step.h"
#include "frame_pacing/time_step.h"
#include "draws/post/post.h"
#include "matrix_math/matrix_math.h"
#include "models/model.h"
#include "native/passes.h"
#include "scene_target/scene_target.h"
#include "schema/cameras.h"
#include "schema/graphics_resources.h"
#include "schema/post_effects.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <bit>
#include <initializer_list>

#include "base/flags.h"

ITC_FLAG_DECLARE(bool, motion_blur);
ITC_FLAG_DECLARE(bool, light_trails);
ITC_FLAG_DECLARE(bool, light_bloom);

namespace post_effects {

namespace {

using G = schema::PostEffectsGlobals;
using schema::PostEffect;
using schema::RenderTexture;

constexpr uint32_t kRenderTarget = 0x8209F7A8;  // CameraPasses::RenderTarget (wrapped)
constexpr uint32_t kOne = 0x8200882C;           // 1.0
constexpr uint32_t kZero = 0x82000A34;          // 0.0

// A word of the records' frames (360-order guest memory).
void Store(uint32_t address, uint32_t value) {
  guest::StoreU32(address, value);
}
uint32_t Load(uint32_t address) {
  return guest::LoadU32(address);
}
double Lfs(uint32_t address) {
  return double(guest::LoadFloat(address));
}
void Stfs(uint32_t address, double value) {
  guest::StoreFloat(address, float(value));
}
using Fpscr = ::base::FloatMode;

// tan as the original's call gives it: nearest rounding (its _ctrlfp), or
// false where c_runtime::Tan can't stand in.
bool Tangent(double x, double* result) {
  return (Fpscr::getcsr() & Fpscr::RoundMaskVal) == 0 && c_runtime::Tan(x, result);
}

// A render texture's header (its +24), as the commands take it.
uint32_t HeaderOf(const RenderTexture& texture) {
  return texture.header().address;
}

// A record's guest calls, from its frame.
class Recorder {
 public:
  Recorder(const RecordCalls& calls, uint32_t frame)
      : calls_(calls), frame_(frame) {}

  uint64_t Call(uint32_t function, std::initializer_list<uint64_t> regs, uint32_t lr,
                std::initializer_list<double> fregs = {}) {
    return calls_.call(function, regs.begin(), int(regs.size()), fregs.begin(),
                       int(fregs.size()), frame_, lr);
  }
  uint32_t VtableCall(uint32_t object, uint32_t byte, uint32_t lr,
                      std::initializer_list<uint64_t> more = {}, double f1 = 0.0,
                      bool with_f1 = false) {
    uint64_t regs[4] = {object, 0, 0, 0};
    int count = 1;
    for (const uint64_t r : more) {
      regs[count++] = r;
    }
    const uint32_t function = Load(Load(object) + byte);
    return uint32_t(calls_.call(function, regs, count, &f1, with_f1 ? 1 : 0, frame_, lr));
  }
  // The render manager's slot 8, then `byte` of its answer (8: the render
  // queue; the original also fetched the 360 command list at 4, gone).
  // (Slot 8's plain C++ called directly where it's the game's,
  // app_start_up::RenderManagerScene.)
  uint32_t Get(uint32_t byte, uint32_t lr1, uint32_t lr2) {
    const uint32_t manager = G::render_manager().address;
    const auto scene = app_start_up::RenderManagerScene(manager);
    const uint32_t object = scene ? *scene : VtableCall(manager, 32, lr1);
    return VtableCall(object, byte, lr2);
  }
  // The chunk handed to the render queue (its slot 4: r4 = the chunk, r5 =
  // the key, f1); its r3.
  uint32_t Submit(uint32_t chunk, uint64_t key, double f1, uint32_t lr1, uint32_t lr2,
                  uint32_t lr3) {
    const uint32_t queue = Get(8, lr1, lr2);
    return VtableCall(queue, 16, lr3, {chunk, key}, f1, true);
  }

  const RecordCalls& calls_;
  uint32_t frame_;
};

// --- The chunks: our lists (draws/draws.h) ---

// A chunk's start: a new chunk of ours, open (its number for the render
// queue).
uint32_t Header() { return draws::OpenChunk(); }
// What the chunks set besides draws (targets, resolves, clears, render and
// sampler states, shaders) are ops of the open chunk's pending chain
// (draws/frame/frame.h), its marker put in before the chunk's next draw and
// at its end (End).
draws::frame::Chain& Ops() { return draws::frame::Pending(); }
// The chunk's end: the pending ops' list, then the chunk closed.
void End() {
  draws::frame::FlushPending();
  draws::CloseChunk();
}
// Sampler 0's three states (20 = 0, 16 = 0, 24 = 2).
void SamplerStates() {
  Ops().SamplerState(0, 20, 0);
  Ops().SamplerState(0, 16, 0);
  Ops().SamplerState(0, 24, 2);
}
// --- Our draws (draws/post/post.h) ---
// A record keeps what isn't a draw (its targets, resolves, clears, the
// sampler states the replay's later draws inherit, and the begin and end
// states around them) and puts a marker where each draw was: the draw's
// shader pair, textures, constants and quad are given to our renderer. The
// render states and blend controls the game set only for its own draws
// between RecordBeginStates and RecordEndStates (alpha blend, 308-320, the
// blend control) aren't recorded: RecordEndStates puts the same values back
// before the chunk ends, and our draws carry their own state.

namespace post = draws::post;

// The site of a draw in an effect's record (its constants' block).
uint64_t Site(uint32_t effect, uint32_t place) { return uint64_t(effect) << 16 | place; }

// c32 as RecordTexelSize gives it, from the size as it's handed (the
// integers rounded to single).
void TexelSizeInto(post::Constants& c, double width, double height) {
  const double one = Lfs(kOne);
  float* slot = c.slots[post::slots::kTexelSize];
  slot[0] = float(one / width);
  slot[1] = float(one / height);
  slot[2] = float(Lfs(kZero));
  slot[3] = float(Lfs(kZero));
}
void EffectTexelSizeInto(post::Constants& c, uint32_t effect) {
  const PostEffect e(effect);
  TexelSizeInto(c, double(float(double(int64_t(e.width())))),
                double(float(double(int64_t(e.height())))));
}
// A vec4 slot from four floats of the record's frame (360 order), as
// RecordPixelConstants copies them.
void SlotFrom(post::Constants& c, uint32_t slot, uint32_t address) {
  for (uint32_t i = 0; i < 4; i++) {
    c.slots[slot][i] = guest::LoadFloat(address + 4 * i);
  }
}

// The draw: its rectangle from PostEffect::AddQuad (its vertices written in
// the effect's buffer as the game's), in a list of its own with its marker
// in the open chunk.
void OurQuad(uint64_t site, post::Quad& quad, uint32_t corners) {
  quad.corners = guest::Pointer(corners);
  const uint32_t ours = post::OpenList();
  post::Add(ours, site, quad);
  post::RecordMarker(ours);
}
uint32_t FullQuad(uint32_t effect, double value, bool at_view) {
  const PostEffect e(effect);
  return AddQuad(effect, e.width(), e.height(), value, at_view);
}
uint32_t QuarterQuadVertices(uint32_t effect, double value) {
  const PostEffect e(effect);
  return AddQuad(effect, e.width() >> 2, e.height() >> 2, value, false);
}

}  // namespace

uint32_t ColorFilterRecord(uint32_t stack, uint32_t filter, const RecordCalls& calls) {
  const uint32_t frame = stack - 224;
  Store(frame, stack);  // the back chain, as stwu
  Recorder r(calls, frame);
  ITC_NATIVE_RUNNING("sub_821351F0 ColorFilter::Record");
  const schema::ColorFilter f(filter);
  post::Constants constants;
  const uint32_t header = Header();
  RecordResolve(filter, HeaderOf(f.frame_texture()), 0, 0, true);
  RecordBeginStates();
  SamplerStates();
  // The strength (+8112) clamped to the two constants (a NaN stays), times
  // tan(the constant at 0x82002CD8).
  double strength = double(f.strength());
  const double high = Lfs(0x82002A30);
  const double low = Lfs(0x82008898);
  if (strength > high) {
    strength = high;
  } else if (strength < low) {
    strength = low;
  }
  const double angle = std::bit_cast<double>(uint64_t(Load(0x82002CD8)) << 32 |
                                             Load(0x82002CDC));
  double tangent;
  if (!Tangent(angle, &tangent)) {
    tangent = calls.tan(angle, frame, 0x821353B8);
  }
  const double scale = double(float(tangent));
  const uint32_t c = frame + 96;
  EffectTexelSizeInto(constants, filter);
  const double one = Lfs(kOne);
  const double zero = Lfs(kZero);
  // c37: the inverses of +8080 to +8088.
  Stfs(c + 0, double(float(one / double(f.color0_r()))));
  Stfs(c + 4, double(float(one / double(f.color0_g()))));
  Stfs(c + 8, double(float(one / double(f.color0_b()))));
  Stfs(c + 12, zero);
  SlotFrom(constants, post::slots::kGamma, c);
  // c38: +8120, (strength + 1) times the tangent, +8116, 0.
  const double sum = double(float(strength + one));
  Stfs(c + 0, double(f.c38_x()));
  Stfs(c + 8, double(f.c38_z()));
  Stfs(c + 12, zero);
  Stfs(c + 4, double(float(sum * scale)));
  SlotFrom(constants, post::slots::kCalibrate, c);
  // c39: +8096 to +8104, 0.
  Stfs(c + 0, double(f.color1_r()));
  Stfs(c + 4, double(f.color1_g()));
  Stfs(c + 8, double(f.color1_b()));
  Stfs(c + 12, zero);
  SlotFrom(constants, post::slots::kHsvScale, c);
  // b0 and b1: their low bits (USE_GAMMA, USE_HSV_SCALE).
  constants.slots[post::slots::kFlags][0] = float(f.bool_0() & 1);
  constants.slots[post::slots::kFlags][1] = float(f.bool_1() & 1);
  // Pair 31 over the view (alpha blend off, blend control 0x10001), the
  // frame copy point-sampled.
  post::Quad q;
  q.kind = post::kFinalColor;
  q.state = post::StateFrom(false, 0x10001);
  q.texture_count = 1;
  q.textures[0] = post::GameTexture(HeaderOf(f.frame_texture()), 0, 0, 2);
  q.constants = &constants;
  OurQuad(Site(filter, 0), q, FullQuad(filter, one, true));
  RecordEndStates();
  End();
  const uint32_t r3 = r.Submit(header, f.sort_key(), zero, 0x82135670, 0x82135680, 0x8213569C);
  f.set_reset(0);
  return r3;
}

uint32_t TargetFilterRecord(uint32_t stack, uint32_t filter, const RecordCalls& calls) {
  const uint32_t frame = stack - 224;
  Store(frame, stack);  // the back chain, as stwu
  const schema::TargetFilter f(filter);
  const uint32_t flags = f.flags();
  uint32_t id;
  if ((flags & 1) != 0) {
    if (schema::CameraPass(G::camera_passes_address() + 12 * schema::CameraPass::kSize)
            .enabled() == 0) {
      return filter;
    }
    id = 4;
  } else if ((flags & 2) != 0) {
    if (schema::CameraPass(G::camera_passes_address() + 11 * schema::CameraPass::kSize)
            .enabled() == 0) {
      return filter;
    }
    id = 3;
  } else {
    return filter;
  }
  Recorder r(calls, frame);
  const uint32_t target = uint32_t(r.Call(kRenderTarget, {id}, 0x82135BB0));
  if (target == 0) {
    return 0;
  }
  ITC_NATIVE_RUNNING("sub_82135B50 TargetFilter::Record");
  const bool second = (flags & 2) != 0;
  const uint32_t header = Header();
  RecordBeginStates();
  SamplerStates();
  const double one = Lfs(kOne);
  // Drawn into +8064 and resolved into the target, twice (pairs 28 and 29
  // for bit 1, 24 and 25 for bit 0).
  for (uint32_t pass = 0; pass < 2; pass++) {
    RecordTargets(f.surface().address, 0);
    // The blur along y, then x (5 taps for bit 1, 9 for bit 0), the target
    // point-sampled.
    post::Constants constants;
    EffectTexelSizeInto(constants, filter);
    post::Quad q;
    q.kind = second ? (pass == 0 ? post::kGaussian5V : post::kGaussian5H)
                    : (pass == 0 ? post::kGaussian9V : post::kGaussian9H);
    q.state = post::StateFrom(false, 0x10001);
    q.texture_count = 1;
    q.textures[0] = post::GameTexture(target, 0, 0, 2);
    q.constants = &constants;
    OurQuad(Site(filter, pass), q, FullQuad(filter, one, false));
    // (Ours: the surface's next use is the next blur's draw over all of it,
    // opaque, so a hand-over leaves nothing to copy back.)
    RecordResolve(filter, target, native::kResolveDiscardSource, 0, false);
  }
  RecordEndStates();
  End();
  const uint32_t r3 =
      r.Submit(header, f.sort_key(), Lfs(kZero), 0x821360EC, 0x821360FC, 0x8213611C);
  f.set_reset(0);
  return r3;
}

uint32_t MotionBlurRecord(uint32_t stack, uint32_t blur, const RecordCalls& calls) {
  const uint32_t frame = stack - 288;
  Store(frame, stack);  // the back chain, as stwu
  Recorder r(calls, frame);
  ITC_NATIVE_RUNNING("sub_821363F0 MotionBlur::Record");
  const schema::MotionBlur mb(blur);
  // The previous view-projection: this tick's on a logic pass (+48 set) with
  // history (+44 clear), else the previous tick's.
  const bool logic = mb.updated() != 0 && mb.no_history() == 0;
  // Read only by the velocity draws: their block (draws/shadows/shadows.h)
  // instead of vertex c100.
  {
    const uint32_t source =
        logic ? mb.view_projection_address() : mb.previous_view_projection_address();
    uint32_t words[16];
    for (uint32_t i = 0; i < 16; i++) {
      words[i] = Load(source + 4 * i);
    }
    // Delta time (docs/archived_docs/delta-time.md, step 3b): on a render-only pass that
    // stepped, the camera is part of a tick past the logic pass, so the
    // previous tick's matrix gives a blur up to two ticks long. The matrix a
    // tick back is taken between the pair instead (the previous tick's at 0,
    // the tick's at 1), keeping the 30 fps blur's length.
    if (!logic && mb.no_history() == 0 && frame_pacing::DeltaTimeOn() &&
        frame_pacing::SimStep_CurrentCameraPasses() != 0) {
      const float t = float(frame_pacing::SimStep_TickFraction());
      const uint32_t tick = mb.view_projection_address();
      for (uint32_t i = 0; i < 16; i++) {
        const float before = std::bit_cast<float>(words[i]);
        const float now = std::bit_cast<float>(Load(tick + 4 * i));
        words[i] = std::bit_cast<uint32_t>(before + (now - before) * t);
      }
    }
    draws::shadows::SetOldViewProjection(words);
  }
  // On a logic pass with its camera pass active: the pair moved on (+8144 =
  // +8080, +8080 = the pass's view-projection at +144).
  if (logic) {
    const schema::CameraPass pass(G::camera_passes_address() + mb.camera_pass() * schema::CameraPass::kSize);
    if (pass.enabled() != 0) {
      const uint32_t current = mb.view_projection_address();
      const uint32_t previous = mb.previous_view_projection_address();
      matrix_math::Copy(previous, current);
      matrix_math::Copy(current, pass.view_projection_address());
    }
  }
  // --- The blur's chunk ---
  // With --motion_blur off nothing draws or reads the velocities (the
  // velocity draws are skipped in draws/shadows/shadows.cpp, the quad
  // below), so their surfaces aren't bound, cleared or resolved: the
  // renderer never makes their images (the 640x360 velocity target, its
  // depth and the velocity texture). The render states stay, as later draws
  // inherit them.
#if defined(ITC_ENHANCED_RENDERING)
  // The renderer's own blur has its own motion: the quad below isn't drawn then
  // (Passes::DrawSceneList).
  const bool object_blur = ITC_FLAG(motion_blur) && draws::WantObjectBlur();
  if (object_blur) {
    draws::MarkObjectBlur(float(frame_pacing::SimStep_PassDelta()));
  }
  const bool blur_on = ITC_FLAG(motion_blur) && !object_blur;
#else
  const bool blur_on = ITC_FLAG(motion_blur);
#endif
  const uint32_t draw = Header();
  // The velocities drawn into +8072 (with +8076's depth); the velocity draws
  // (Scenery::DrawArea's, ours: draws/shadows/shadows.h) carry their own
  // program, so shader pair 32 isn't set.
  if (blur_on) {
    RecordTargets(mb.velocity_surface().address, mb.depth_surface().address);
  }
  // Z enable, Z write on, Z function 6; the clear (render target 0, Z and
  // stencil: gray, 0.0, 0).
  Ops().RenderStates({{40, 1}, {48, 1}, {44, 6}});
  const double zero = Lfs(kZero);
  if (blur_on) {
    Ops().Clear(49, 0x80808000, float(zero), 0);
  }
  End();
  // Resolved into +8064's texture; the frame into +8068's.
  const uint32_t velocities = Header();
  if (blur_on) {
    RecordResolve(blur, HeaderOf(mb.velocity_texture()), 0, 0, false);
  }
  End();
  const uint32_t scene = Header();
  RecordResolve(blur, HeaderOf(mb.frame_texture()), 0, 0xFFFFFFFDu, true);
  // The blur over the view: shader pair 33 with the two textures.
  post::Constants constants;
  RecordBeginStates();
  Ops().SamplerState(0, 0, 2);
  Ops().SamplerState(0, 4, 2);
  for (uint32_t sampler = 0; sampler < 2; sampler++) {
    Ops().SamplerState(sampler, 20, 1);
    Ops().SamplerState(sampler, 16, 1);
    Ops().SamplerState(sampler, 24, 2);
  }
  // c40: +8208 to +8216 and the constant at 0x82008828.
  const uint32_t c = frame + 80;
  Stfs(c + 12, Lfs(0x82008828));
  Stfs(c + 0, double(mb.c40_x()));
  Stfs(c + 4, double(mb.c40_y()));
  Stfs(c + 8, double(mb.c40_z()));
  SlotFrom(constants, post::slots::kPostBlur, c);
  // c41: ((1 / width)^2 x +8220) x +8220, 0, 0, 0.
  const double scale = double(mb.scale());
  const uint32_t width = mb.width();
  Stfs(frame + 100, zero);
  Stfs(frame + 104, zero);
  Stfs(frame + 108, zero);
  const double one = Lfs(kOne);
  const double w = double(float(double(int64_t(width))));
  const double a = double(float(one / w));
  const double b = double(float(one / w));
  double v = double(float(a * b));
  v = double(float(v * scale));
  v = double(float(v * scale));
  Stfs(frame + 96, v);
  SlotFrom(constants, post::slots::kPostBlur2, frame + 96);
  // The texel size. (The original converts the height and width through
  // its frame's +80, and the width above: not written, E5 step 6.)
  const uint32_t height = mb.height();
  TexelSizeInto(constants, double(float(double(int64_t(width)))),
                double(float(double(int64_t(height)))));
  // Pair 33 over the view, blended by its alpha (render state 60 on, blend
  // control 0x10706).
  post::Quad q;
  q.kind = post::kMotionBlur;
  q.state = post::StateFrom(true, 0x10706);
  q.texture_count = 2;
  q.textures[0] = post::GameTexture(HeaderOf(mb.frame_texture()), 1, 1, 2);
  q.textures[1] = post::GameTexture(HeaderOf(mb.velocity_texture()), 1, 1, 2);
  q.constants = &constants;
  if (ITC_FLAG(motion_blur)) {
    OurQuad(Site(blur, 0), q, FullQuad(blur, one, true));
  }
  RecordEndStates();
  End();
  // The chunks to the render queue: the velocities with the key +12 - 2,
  // their resolve with +12, the blur with +8 (the upload chunk is gone:
  // above).
  // (+12 - 2 as the original's 64-bit subtraction from the word.)
  r.Submit(draw, uint64_t(mb.second_sort_key()) - 2, zero, 0x82136D04, 0x82136D14, 0x82136D34);
  r.Submit(velocities, mb.second_sort_key(), zero, 0x82136D48, 0x82136D58, 0x82136D74);
  const uint32_t r3 = r.Submit(scene, mb.sort_key(), zero, 0x82136D88, 0x82136D98, 0x82136DB4);
  mb.set_reset(0);
  return r3;
}

// --- The glow's star streaks ---

namespace {

namespace ops = car_scene_draw::ops;

constexpr uint32_t kStarLines = 64;  // the scan's bound (the game's star: 4)

double Fmuls(double a, double b) { return double(float(a * b)); }
double Fadds(double a, double b) { return double(float(a + b)); }
double Fsubs(double a, double b) { return double(float(a - b)); }
double Fdivs(double a, double b) { return double(float(a / b)); }
double Fmadds(double a, double b, double c) { return double(float(base::Fma(a, b, c))); }
double Frsp(double a) { return double(float(a)); }
double Fabs(double a) {
  return std::bit_cast<double>(std::bit_cast<uint64_t>(a) & ~0x8000000000000000ull);
}
// fcfid of a zero-extended word, rounded to single.
double WordToSingle(uint32_t value) { return Frsp(double(int64_t(value))); }
double Lfd(uint32_t address) {
  return std::bit_cast<double>(uint64_t(Load(address)) << 32 | Load(address + 4));
}

}  // namespace

uint32_t GlowRecordStarPass(uint32_t stack, uint32_t glow, uint32_t texture,
                            uint32_t samples, double attenuation, double step, double dx,
                            double dy, uint32_t colors, uint32_t pass, uint32_t dest,
                            const RecordCalls& calls) {
  ITC_NATIVE_RUNNING("sub_82134060 Glow::RecordStarPass");
  const uint32_t frame = stack - 768;
  Store(frame, stack);  // the back chain, as stwu
  Recorder r(calls, frame);
  // The two blocks' w words 1.0: the offsets at +112, the weights at +368.
  const double one = Lfs(kOne);
  for (uint32_t i = 0; i < 16; i++) {
    Stfs(frame + 124 + 16 * i, one);
  }
  for (uint32_t i = 0; i < 16; i++) {
    Stfs(frame + 380 + 16 * i, one);
  }
  if (samples != 0) {
    const double scale = Lfs(0x82008834);
    const double zero = Lfs(kZero);
    const double limit = Lfs(0x82002A2C);
    const double passes = Fadds(WordToSingle(pass), one);
    for (uint32_t i = 0; i < samples; i++) {
      const double index = WordToSingle(i);
      const double weight = Frsp(c_runtime::Pow(attenuation, Fmuls(index, step)));
      const schema::GlowStarColor color(colors + 16 * i);
      const double cr = double(color.r());
      const double cg = double(color.g());
      const double x = Fmuls(index, dx);
      const double cb = double(color.b());
      const double y = Fmuls(index, dy);
      const uint32_t offset = frame + 112 + 16 * i;
      const uint32_t at = frame + 368 + 16 * i;
      Stfs(offset + 0, x);
      double wr = Fmuls(cr, weight);
      Stfs(offset + 4, y);
      double wg = Fmuls(cg, weight);
      double wb = Fmuls(cb, weight);
      wr = Fmuls(wr, passes);
      wg = Fmuls(wg, passes);
      wb = Fmuls(wb, passes);
      // The weight (with +12's 1.0) straight into the block: the original
      // builds it at its frame's +96 and copies it (E5 step 6).
      Stfs(at + 0, Fmuls(wr, scale));
      Stfs(at + 4, Fmuls(wg, scale));
      Stfs(at + 8, Fmuls(wb, scale));
      Stfs(at + 12, one);
      // Past the limit: the sample's offset and weight zeroed (times 0.0).
      if (!(Fabs(x) < limit) || !(Fabs(y) < limit)) {
        Stfs(at + 0, Fmuls(Lfs(at + 0), zero));
        Stfs(offset + 0, zero);
        Stfs(offset + 4, zero);
        Stfs(at + 8, Fmuls(Lfs(at + 8), zero));
        Stfs(at + 4, Fmuls(Lfs(at + 4), zero));
      }
    }
  }
  // c0 and c16 (pixel floats, 16 registers each), copied from the frame
  // (360 order), as the original's memcpy (sub_825A7410) copied them.
  {
    // Pair 17 into the quarter surface: the 8 taps the shader reads (c0-c7,
    // c16-c23 of the 16 built).
    post::Constants constants;
    for (uint32_t k = 0; k < 8; k++) {
      SlotFrom(constants, post::slots::kOffsets + k, frame + 112 + 16 * k);
      SlotFrom(constants, post::slots::kWeights + k, frame + 368 + 16 * k);
    }
    post::Quad q;
    q.kind = post::kWeightedBlur;
    q.state = post::StateFrom(false, 0x10001);
    q.texture_count = 1;
    q.textures[0] = post::GameTexture(texture, 1, 1, 2);
    q.constants = &constants;
    OurQuad(uint64_t(dest) << 32 | uint64_t(pass) << 8 | 0x17, q,
            QuarterQuadVertices(glow, Lfs(0x82008828)));
  }
  RecordResolve(glow, dest, 256, 0xFFFFFFFDu, false);
  return 0;  // (the original's r3, the 360 command list's last slot: no caller reads it)
}

namespace {

// Whether Glow::RecordStar takes the star: false where it would leave it to
// the original (more than kStarLines lines, a line of more than 2 passes:
// the original reads its colors past the 16 it builds).
bool StarFits(uint32_t glow) {
  const schema::Glow g(glow);
  const uint32_t lines = g.star_line_count();
  if (lines > kStarLines) {
    return false;
  }
  for (uint32_t d = 0; d < lines; d++) {
    if (schema::StarLine(g.star_lines_address() + 16 * d).passes() > 2) {
      return false;
    }
  }
  return true;
}

}  // namespace

namespace {

// What the merge (pair 18) and the add (pair 21) read of the bright pass's
// constants: c33 as its second draw records it, c34.
void StarMergeConstants(uint32_t glow, post::Constants& c) {
  const schema::Glow g(glow);
  float* c33 = c.slots[post::slots::kParam0];
  c33[0] = float(double(g.c33_x_second()));
  c33[1] = float(double(g.strength()));
  c33[2] = float(double(g.c33_z()));
  c33[3] = float(double(g.c33_w()));
  float* c34 = c.slots[post::slots::kParam1];
  c34[0] = float(double(g.c34_x()));
  c34[1] = float(double(g.c34_y()));
  c34[2] = float(Lfs(kZero));
  c34[3] = float(Lfs(kZero));
}

}  // namespace

std::optional<uint32_t> GlowRecordStar(uint32_t stack, uint32_t glow,
                                       const RecordCalls& calls) {
  const uint32_t frame = stack - 672;
  Store(frame, stack);  // the back chain, as stwu
  Recorder r(calls, frame);
  if (!StarFits(glow)) {
    return std::nullopt;
  }
  const schema::Glow g(glow);
  const uint32_t lines = g.star_line_count();
  ITC_NATIVE_RUNNING("sub_82136FA8 Glow::RecordStar");
  // (Alpha blend off first: Glow::Record's chunk has it off already.) The
  // clear: render target 0, black.
  const double zero = Lfs(kZero);
  Ops().Clear(1, 0xFF000000u, float(zero), 0);
  const double turn = Frsp(c_runtime::Atan(Lfd(0x82008920)));
  const double one = Lfs(kOne);
  // --- The 16 colors at +208: two passes of the star's eight ---
  for (uint32_t i = 0; i < 16; i++) {
    Stfs(frame + 220 + 16 * i, one);
  }
  const uint32_t width = g.width();
  const double aberration = double(g.glare_chromatic_aberration());
  const uint32_t height = g.height();
  const double fraction = Lfs(0x82008834);
  const double w = WordToSingle(width);
  const double toward = Lfs(0x82008918);
  const double h = WordToSingle(height);
  uint32_t at = frame + 216;
  for (uint32_t p = 1; p <= 2; p++) {
    const double t = Fmuls(WordToSingle(p), fraction);
    for (uint32_t k = 0; k < 8; k++) {
      Stfs(at + 4, one);
      // The star color read in place (the original copies it to its
      // frame's +112 and writes the blend back there, read by nothing: E5
      // step 6).
      const uint32_t color = g.star_colors_address() + 16 * k;
      double cr = Lfs(color);
      double cg = Lfs(color + 4);
      const double dr = Fsubs(toward, cr);
      double cb = Lfs(color + 8);
      const double dg = Fsubs(toward, cg);
      const double db = Fsubs(toward, cb);
      cr = Fmadds(dr, t, cr);
      cg = Fmadds(dg, t, cg);
      cb = Fmadds(db, t, cb);
      cr = Fsubs(cr, toward);
      cg = Fsubs(cg, toward);
      cb = Fsubs(cb, toward);
      Stfs(at - 8, Fmadds(cr, aberration, toward));
      Stfs(at - 4, Fmadds(cg, aberration, toward));
      Stfs(at + 0, Fmadds(cb, aberration, toward));
      at += 16;
    }
  }
  // --- The turn: the view's z axis (the camera pass's inverse view times
  // (0, 0, 1, 0)) with y 0, normalized, its angle to x by acos (from 2 pi
  // when its z is negative) ---
  const schema::CameraPass camera(G::camera_passes_address() + g.camera_pass() * schema::CameraPass::kSize);
  double angle = zero;
  if (camera.enabled() != 0) {
    Stfs(frame + 156, one);
    Stfs(frame + 172, one);
    Stfs(frame + 188, one);
    Stfs(frame + 204, one);
    Stfs(frame + 128, zero);
    Stfs(frame + 132, zero);
    Stfs(frame + 136, one);
    Stfs(frame + 140, zero);
    matrix_math::Inverse(frame + 144, camera.view_address());
    matrix_math::Vec4Transform(frame + 128, frame + 144, frame + 128);
    Stfs(frame + 132, zero);
    const simde__m128 v = ops::Lvx(frame + 128);
    // The two axes, the normalized vector and the two dot products as
    // host vectors (the original builds and stores them in its frame's
    // +96, +112 and +128 for itself: E5 step 6), the words as stfs makes
    // them.
    const uint32_t one_bits = std::bit_cast<uint32_t>(float(one));
    const uint32_t zero_bits = std::bit_cast<uint32_t>(float(zero));
    const simde__m128 x_axis = ops::VectorOf(one_bits, zero_bits, zero_bits, zero_bits);
    const simde__m128 z_axis = ops::VectorOf(zero_bits, zero_bits, one_bits, zero_bits);
    simde__m128 x;
    simde__m128 z_dot;
    {
      ops::FlushToZero ftz;
      const simde__m128 dot = ops::Dot3(v, v);
      const simde__m128 n = ops::Normalized(v, dot);
      x = ops::Dot3(n, x_axis);
      z_dot = ops::Dot3(n, z_axis);
    }
    const double cosine = double(std::bit_cast<float>(ops::WordOf(x, 0)));
    const double arc = c_runtime::Acos(cosine);
    const double z = double(std::bit_cast<float>(ops::WordOf(z_dot, 0)));
    angle = Frsp(arc);
    if (z < zero) {
      angle = Fsubs(Lfs(0x82001FA8), angle);
    }
  }
  // --- The lines' passes ---
  const double rotation =
      Fadds(Fadds(double(g.glare_star_inclination()), double(g.star_inclination())), angle);
  if (g.star_line_count() > 0) {
    const double size = Fadds(h, w);
    const double texel_x = Fdivs(one, w);
    const double texel_y = Fdivs(one, h);
    const double first_step =
        Fmuls(Fdivs(Fmuls(Fadds(turn, Lfs(0x82001FBC)), Lfs(0x82008914)), size),
              Lfs(0x820029D4));
    uint32_t line = g.star_lines_address();
    uint32_t target = g.line_texture_0_address();
    for (uint32_t d = 0; d < g.star_line_count(); d++, line += 16, target += 4) {
      // The line's words read in place (the original copies its 16 bytes
      // to its frame's +96 first: E5 step 6).
      const double length = double(g.star_step());
      const double attenuation = double(g.star_attenuation());
      const double a = Fadds(Lfs(line + 12), rotation);
      double dx = Fmuls(Fmuls(Frsp(c_runtime::Sin(a)), texel_x), length);
      const double cosine = c_runtime::Cos(a);
      const uint32_t passes = Load(line);
      double step = first_step;
      double dy = Fmuls(Fmuls(Frsp(cosine), texel_y), length);
      for (uint32_t p = 0; p < passes; p++) {
        const uint32_t source = p == 0 ? g.history().address : Load(target);
        const uint32_t texture = HeaderOf(RenderTexture(source));
        const uint32_t dest = HeaderOf(RenderTexture(Load(target)));
        GlowRecordStarPass(frame, glow, texture, 8, attenuation, step, dx, dy,
                           frame + 208 + ((passes - p - 1) << 7), p, dest, calls);
        const double k = Lfs(0x82008828);
        dx = Fmuls(dx, k);
        dy = Fmuls(dy, k);
        step = Fmuls(step, k);
      }
    }
  }
  // --- The lines merged: shader pair 18 over the four line textures into
  // +8384's, then pairs 23 and 22 over it ---
  for (uint32_t s = 0; s < 5; s++) {
    Ops().SamplerState(s, 16, 1);
  }
  {
    // Pair 18: the four lines (samplers 0 and 1 linear from the bright pass,
    // 2 and 3 point-minified: their min filter as the frame passes leave
    // it; magnified linear), with c33 as the bright pass left it (its
    // second draw's) and c34.
    post::Constants constants;
    StarMergeConstants(glow, constants);
    post::Quad q;
    q.kind = post::kGlowCombine;
    q.state = post::StateFrom(false, 0x10001);
    q.texture_count = 4;
    for (uint32_t s = 0; s < 4; s++) {
      q.textures[s] = post::GameTexture(
          HeaderOf(RenderTexture(Load(g.line_texture_0_address() + 4 * s))), s < 2 ? 1 : 0, 1, 2);
    }
    q.constants = &constants;
    OurQuad(Site(glow, 50), q, QuarterQuadVertices(glow, Lfs(0x82008828)));
  }
  // (Ours, here and below: the quarter surface's next use is a draw over
  // all of it, opaque (the blurs, then the next frame's bright pass), so a
  // hand-over leaves nothing to copy back.)
  RecordResolve(glow, HeaderOf(g.star_texture()), native::kResolveDiscardSource, 0, false);
  Ops().SamplerState(0, 20, 1);
  Ops().SamplerState(0, 16, 1);
  Ops().SamplerState(0, 24, 2);
  const uint32_t quarter_h = g.height() >> 2;
  const uint32_t quarter_w = g.width() >> 2;
  // Pairs 23 and 22 over the star texture: along x, then y.
  post::Constants constants;
  TexelSizeInto(constants, WordToSingle(quarter_w), WordToSingle(quarter_h));
  for (uint32_t step = 0; step < 2; step++) {
    post::Quad q;
    q.kind = step == 0 ? post::kGaussian5H : post::kGaussian5V;
    q.state = post::StateFrom(false, 0x10001);
    q.texture_count = 1;
    q.textures[0] = post::GameTexture(HeaderOf(g.star_texture()), 1, 1, 2);
    q.constants = &constants;
    OurQuad(Site(glow, 51 + step), q, QuarterQuadVertices(glow, one));
    RecordResolve(glow, HeaderOf(g.star_texture()), native::kResolveDiscardSource, 0, false);
  }
  // (Then alpha blend on and blend control 0x10101 for Glow::Record's add:
  // its chunk puts both back at its end.)
  return 0;  // (the original's r3, the 360 command list's last slot: no caller reads it)
}

std::optional<uint32_t> GlowRecord(uint32_t stack, uint32_t glow,
                                   const RecordCalls& calls) {
  const uint32_t frame = stack - 272;
  Store(frame, stack);  // the back chain, as stwu
  Recorder r(calls, frame);
  if (!StarFits(glow)) {
    return std::nullopt;
  }
  ITC_NATIVE_RUNNING("sub_821379D8 Glow::Record");
  const schema::Glow g(glow);
  const uint32_t header = Header();
  RecordBeginStates();
  // --light_bloom off: no glow at all (no halo, no star streaks, no
  // afterimage), its chunk submitted empty. The motion blur and the color
  // filter copy the frame themselves.
  bool bloom = ITC_FLAG(light_bloom);
#if defined(ITC_ENHANCED_RENDERING)
  bloom = bloom && draws::WantBloom();
#endif
  if (!bloom) {
    RecordEndStates();
    End();
    const uint32_t r3 =
        r.Submit(header, g.sort_key(), Lfs(kZero), 0x821384E0, 0x821384F0, 0x8213850C);
    g.set_reset(0);
    return r3;
  }
  // The frame resolved into +8352's texture (by the view).
  RecordResolve(glow, HeaderOf(g.frame_texture()), 0, 0xFFFFFFFDu, true);
  // (c34, +8444, +8448, 0, 0, is read by the star's merge only: its draw
  // takes it, StarMergeConstants.)
  const double zero = Lfs(kZero);
  const uint32_t c = frame + 96;
  // Drawn into +8412 with shader pair 10 twice, c33 from +8440, then
  // +8436, with +8452, +8456 and +8476.
  RecordTargets(g.quarter_surface().address, 0);
  for (uint32_t sampler = 0; sampler < 2; sampler++) {
    Ops().SamplerState(sampler, 20, 1);
    Ops().SamplerState(sampler, 16, 1);
    Ops().SamplerState(sampler, 24, 2);
  }
  const double quarter = Lfs(0x82008828);
  for (uint32_t pass = 0; pass < 2; pass++) {
    Stfs(c + 0, double(pass == 0 ? g.c33_x_first() : g.c33_x_second()));
    Stfs(c + 4, double(g.strength()));
    Stfs(c + 8, double(g.c33_z()));
    Stfs(c + 12, double(g.c33_w()));
    // Pair 10 over the frame copy, linear, into the quarter surface (alpha
    // blend off, blend control 0x10001).
    post::Constants constants;
    EffectTexelSizeInto(constants, glow);
    SlotFrom(constants, post::slots::kParam0, c);
    post::Quad q;
    q.kind = post::kBrightPass;
    q.state = post::StateFrom(false, 0x10001);
    q.texture_count = 1;
    q.textures[0] = post::GameTexture(HeaderOf(g.frame_texture()), 1, 1, 2);
    q.constants = &constants;
    OurQuad(Site(glow, pass), q, QuarterQuadVertices(glow, quarter));
  }
  // The history (+8408) blended over it with shader pair 7, weighted by
  // +8460 (or 1 - 0 when +40, the reset, is set).
  const uint32_t vertices =
      AddQuad(glow, g.width() >> 2, g.height() >> 2, Lfs(kOne), false);
  const bool reset = g.reset() != 0;
  // The quad's floats (PostEffectQuad's offsets: 40 bytes a vertex, its
  // color at +16 to +28) in the host's order, as AddQuad writes them: their
  // only reader is the renderer's inline draw.
  uint8_t* const quad = guest::Pointer(vertices);
  const auto set = [quad](uint32_t offset, double value) {
    const float f = float(value);
    std::memcpy(quad + offset, &f, 4);
  };
  set(16, quarter);  // v0 r, g, b
  set(20, quarter);
  set(24, quarter);
  set(56, quarter);  // v1 r, g, b
  set(60, quarter);
  set(64, quarter);
  // The history is written back when +48 is set (the logic pass's update)
  // and +44 isn't. Its weight w is a tick's: history = w * history + (1 - w)
  // * current. On a render-only pass that stepped (delta time), the history
  // is written too, with w raised to the pass's share of a tick, so it fades
  // as fast in time as at 30 fps and moves every frame. At 30 fps every pass
  // is a logic pass, as the original.
  double weight = double(g.history_weight());
  bool write_history = g.updated() != 0 && g.no_history() == 0;
  if (frame_pacing::GameMessages_IsRenderOnlyPass() && g.no_history() == 0) {
    const double share = std::clamp(
        frame_pacing::SimStep_PassDelta() * double(frame_pacing::kTicksPerSecond), 0.0, 1.0);
    if (share > 0.0) {
      write_history = true;
      if (weight > 0.0 && weight < 1.0) {
        weight = std::pow(weight, share);
      }
    }
  }
  // --light_trails off: no afterimage. The history's blend isn't drawn, and
  // the history is only this frame's glow copied, as the star streaks start
  // from it.
  const bool trails = ITC_FLAG(light_trails);
  if (!trails) {
    write_history = g.no_history() == 0;
  }
  // The alphas: the history's weight, read for each.
  set(28, reset ? zero : weight);   // v0 a
  set(68, reset ? zero : weight);   // v1 a
  set(108, reset ? zero : weight);  // v2 a
  set(104, quarter);  // v2 b, g, r
  set(100, quarter);
  set(96, quarter);
  if (trails) {
    // Pair 7: the history blended over the bright pass by the quad's alpha
    // (render states 60 and 308-320 on, blend control 0x10706, then off and
    // 0x10001 again).
    post::Quad q;
    q.kind = post::kTexturedColor;
    q.state = post::StateFrom(true, 0x10706);
    q.texture_count = 1;
    q.textures[0] = post::GameTexture(HeaderOf(g.history()), 1, 1, 2);
    OurQuad(Site(glow, 2), q, vertices);
  }
  // The history resolved when +48 is set and +44 isn't, or on a render-only
  // pass that stepped (above).
  if (write_history) {
    RecordResolve(glow, HeaderOf(g.history()), 0, 0xFFFFFFFDu, false);
  }
  // The star streaks (checked above), then the scene target's surfaces
  // bound again. (Its original recorded into the 360 command list, gone:
  // the program stops. Not reached: the star was checked above.)
  if (!GlowRecordStar(frame, glow, calls)) {
    base::Unreached("sub_82136FA8's original (Glow::RecordStar, from Glow::Record)");
  }
  scene_target::RecordBoundTargets();
  Ops().SamplerState(2, 16, 1);
  // Shader pair 21 over the frame with +8352's, +8404's and +8384's
  // textures (blend control 0x10001): its shader reads stages 0 and 2 (the
  // frame copy, linear; the star, point-minified, magnified linear) and
  // c33.w as the bright pass left it.
  {
    post::Constants constants;
    StarMergeConstants(glow, constants);
    post::Quad q;
    q.kind = post::kGlowAdd;
    q.state = post::StateFrom(false, 0x10001);
    q.texture_count = 2;
    q.textures[0] = post::GameTexture(HeaderOf(g.frame_texture()), 1, 1, 2);
    q.textures[1] = post::GameTexture(HeaderOf(g.star_texture()), 0, 1, 2);
    q.constants = &constants;
    OurQuad(Site(glow, 53), q, FullQuad(glow, quarter, true));
  }
  RecordEndStates();
  End();
  const uint32_t r3 = r.Submit(header, g.sort_key(), zero, 0x821384E0, 0x821384F0, 0x8213850C);
  g.set_reset(0);
  return r3;
}

}  // namespace post_effects
