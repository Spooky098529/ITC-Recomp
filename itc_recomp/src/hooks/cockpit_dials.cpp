// The cockpit dials posed natively (--native_cockpit_dials): the tachometer
// and speedometer (sub_820E42E8) and the dash's other needles, the turbo gauge
// among them (sub_820E45A8). See docs/cockpit-dial-interpolation.md.
//
// Both are called from Draw's per-car update (sub_820DAC68), on every pass.
// Each needle's world matrix is (B * RotZ(angle)) * A * the car's world
// matrix (car + 16), A and B the needle's two local matrices, and its angle a
// stateless map of one of the car's gauge values (car + 696 speed, + 700 revs,
// + 704 boost, + 712, + 716, + 720). Render-only passes see the tick's car
// world, but the rest of the car is drawn blended between ticks, and the old
// way (the needle's whole matrix blended between ticks) cut across the dial on
// fast swings. So here:
//
// - the gauge values are the logic pass's, read on it and kept, so the
//   needles step once a tick as on the 360 (car + 704 also drifts on
//   render-only passes: sub_820DAC68 lowers it every call);
// - the car's world matrix is blended between its last two ticks by the
//   frame's amount, as the car's parts are (blend_state.cpp's PlanProduct and
//   BlendProduct);
// - the needle is drawn with its tick pose, as the original draws it (the
//   game culls it with the tick's camera: posed on the blended car, it was
//   culled on logic passes at speed, behind the cockpit camera), and its
//   pose on the blended car goes to the replay beside it
//   (BlendState_SetLivePose), which gives it the frame's camera.
//
// So the needle's turn (B * RotZ(angle) * A, the needle on the dash) is the
// tick's, never blended, and only the car under it is: the needle stays on
// its spindle while the dial moves with the car.
//
// Possible improvement: needles that sweep instead of stepping at 30 Hz. In
// InputsFor, blend the kept gauge values between the last two ticks by the
// frame's amount (keeping the previous tick's as the world matrix's are) and
// work the angle out from them for the frame pose; the tick pose handed to the
// game stays on the tick's values. The turn would still be RotZ about the
// spindle, so the needle wouldn't cut across the dial as the old matrix blend
// did: that blended the finished matrix, not the angle.
//
// The angle maps (sub_820D3688, sub_820D3740) use the game's operations in its
// order; the rotation's sine and cosine come from the C library rather than
// the game's polynomial. --check_native_cockpit_dials compares the angles
// and poses with the translated code's on logic passes.

#include "frame_pacing/game_messages.h"
#include "base/fmadds.h"
#include "lifted/names.h"
#include "lifted/entries.h"
#include "hooks/native_entry.h"
#include "lifted/originals.h"
#include "guest.h"
#include "interpolation/blend_state.h"
#include "native/renderer.h"
#include "interpolation/transform.h"

#include "base/flags.h"
#include "base/log.h"

#if defined(__aarch64__)
#include "base/neon_sse.h"
#else
#include <simde/x86/sse4.1.h>  // dpps where SSE4.1 is, else SSE2 (itc-compat)
#endif

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <format>
#include <string>
#include <unordered_map>
#include "lifted/sdk.h"

ITC_FLAG_BOOL(native_cockpit_dials, true, "ITC",
              "Pose the cockpit dials natively (sub_820E42E8, sub_820E45A8) from the "
              "tick's gauge values and the car's blended world matrix, instead of "
              "through the translated code with the needles' matrices blended");
ITC_FLAG_BOOL(lift_pod_needles, true, "ITC",
              "--native_cockpit_dials: draw the gauge pod's three needles (sub_820E45A8's "
              "slots 4 to 6) 0.3 mm off their dials, along their spin axis: the game's "
              "needle model grazes the dial at the shaft's root, and they flicker there "
              "(the 360 too)");
ITC_FLAG_BOOL(log_cockpit_needles, false, "ITC",
              "--native_cockpit_dials: log every 2 s each dash needle drawn by "
              "sub_820E45A8 (its slot, angle, local matrices A and B, its pose on the dash "
              "and the car's world matrix), to find where the needles sit (a debugging aid)");
ITC_FLAG_BOOL(check_native_cockpit_dials, false, "ITC",
              "--native_cockpit_dials: compare its angles and poses with the translated "
              "code's on logic passes, logged every 2 s");

namespace {

using interpolation::Matrix4;

constexpr uint32_t kConstants = 0x82000000;  // lis r11,-32256
constexpr uint32_t kZero = 2612, kOne = 2608, kAngleScale = 10568;
constexpr uint32_t kCarWorld = 16;
// The gauge values the angle maps read, in the order kept.
constexpr std::array<uint32_t, 6> kGaugeOffsets = {696, 700, 704, 712, 716, 720};
enum Gauge { kSpeed, kRevs, kBoost, k712, k716, k720 };
// blend_state.cpp's kCutDistance: a car world moving further in a tick is
// taken as the newer tick's.
constexpr float kCutDistance = 8.0f;

float Constant(uint32_t offset) {
  return guest::LoadFloat(kConstants + offset);
}
double ConstantDouble(uint32_t offset) {
  uint64_t bits = (uint64_t(guest::LoadU32(kConstants + offset)) << 32) |
                  guest::LoadU32(kConstants + offset + 4);
  return std::bit_cast<double>(bits);
}

// The 16 words translated once (guest::LoadWords and StoreWords: each as
// LoadFloat's and StoreFloat's bits): the car's world and the needles' local
// matrices are host objects' (E5 step 4), each word otherwise looked up
// through its handle on its own.
Matrix4 LoadMatrix(uint32_t address) {
  uint32_t w[16];
  guest::LoadWords(address, 16, w);
  Matrix4 m;
  for (int i = 0; i < 16; i++) {
    m[i] = std::bit_cast<float>(w[i]);
  }
  return m;
}
void StoreMatrix(uint32_t address, const Matrix4& m) {
  uint32_t w[16];
  for (int i = 0; i < 16; i++) {
    w[i] = std::bit_cast<uint32_t>(m[i]);
  }
  guest::StoreWords(address, 16, w);
}

// sub_8209BD50: a * b, each element a row of a dotted with a column of b
// (vmsum4fp128, which the translation does with dpps).
Matrix4 Multiply(const Matrix4& a, const Matrix4& b) {
#if defined(__aarch64__)
  float32x4_t columns[4];
  for (int j = 0; j < 4; j++) {
    columns[j] = float32x4_t{b[j], b[4 + j], b[8 + j], b[12 + j]};
  }
  Matrix4 out;
  for (int i = 0; i < 4; i++) {
    const float32x4_t row = vld1q_f32(&a[4 * i]);
    for (int j = 0; j < 4; j++) {
      out[4 * i + j] = vgetq_lane_f32(base::neon::DotPs<0xFF>(row, columns[j]), 0);
    }
  }
  return out;
#else
  __m128 columns[4];
  for (int j = 0; j < 4; j++) {
    columns[j] = _mm_setr_ps(b[j], b[4 + j], b[8 + j], b[12 + j]);
  }
  Matrix4 out;
  for (int i = 0; i < 4; i++) {
    __m128 row = _mm_loadu_ps(&a[4 * i]);
    for (int j = 0; j < 4; j++) {
      out[4 * i + j] = _mm_cvtss_f32(simde_mm_dp_ps(row, columns[j], 0xFF));
    }
  }
  return out;
#endif
}

// sub_820A2D30 turning the identity: a turn by `angle` about z.
Matrix4 RotationZ(float angle) {
  float c = float(std::cos(double(angle))), s = float(std::sin(double(angle)));
  return {c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
}

// A needle on the dash: (B * RotZ(angle)) * A. Its pose is this times the
// car's world matrix.
Matrix4 OnDash(uint32_t locals, float angle) {
  Matrix4 a = LoadMatrix(locals), b = LoadMatrix(locals + 64);
  return Multiply(Multiply(b, RotationZ(angle)), a);
}

// sub_820D3688: a dial's angle from gauge `kind` (0-3: car + 704, 712, 716,
// 720) mapped from [range + 0, + 4] to [range + 8, + 12], clamped. Its middle
// piece doesn't add range + 8 back (the game's own).
float DialAngle(uint32_t range, uint32_t kind, const std::array<float, 6>& gauges) {
  float zero = Constant(kZero);
  if (range == 0) {
    return zero;
  }
  float value = kind < 1    ? gauges[kBoost]
                : kind == 1 ? gauges[k712]
                : kind < 3  ? gauges[k716]
                : kind == 3 ? gauges[k720]
                            : zero;
  float from = guest::LoadFloat(range), to = guest::LoadFloat(range + 4);
  float angle_from = guest::LoadFloat(range + 8);
  float angle_to = guest::LoadFloat(range + 12);
  float angle;
  if (from > value) {
    angle = angle_from;
  } else if (to < value) {
    angle = angle_to;
  } else {
    angle = ((value - from) / (to - from)) * (angle_to - angle_from);
  }
  return angle * Constant(kAngleScale);
}

// sub_820D3740: the tachometer dash's two angles. `a` from the speed: 0
// below the constant at 2612; up to from (table + 0, or + 8 when
// `alternate`) value / from * table[16]; then linear to table[20] at to
// (table + 4 or + 12); above, table[20]. `b` from the revs: table[28]
// below table[24], linear over table[24..36] then table[32..44], clamped at
// table[44].
std::array<float, 2> TachAngles(uint32_t table, bool alternate,
                                const std::array<float, 6>& gauges) {
  auto at = [&](uint32_t offset) { return guest::LoadFloat(table + offset); };
  auto fused = [](float x, float y, float z) {  // fmadds
    return float(base::Fma(double(x), double(y), double(z)));
  };
  float speed = gauges[kSpeed], revs = gauges[kRevs];
  float from = at(alternate ? 8 : 0), to = at(alternate ? 12 : 4);
  float angle_from = at(16), angle_to = at(20);
  float zero = Constant(kZero);
  float a;
  if (speed < zero) {
    a = zero;
  } else if (to < speed) {
    a = angle_to;
  } else if (speed < from) {
    a = speed / from * angle_from;
  } else {
    a = fused((speed - from) / (to - from), angle_to - angle_from, angle_from);
  }
  float low = at(24), low_angle = at(28), mid = at(32), mid_angle = at(36);
  float high = at(40), high_angle = at(44);
  float b;
  if (low > revs) {
    b = low_angle;
  } else if (high < revs) {
    b = high_angle;
  } else if (mid > revs) {
    b = fused((revs - low) / (mid - low), mid_angle - low_angle, low_angle);
  } else {
    b = fused((revs - mid) / (high - mid), high_angle - mid_angle, mid_angle);
  }
  return {a, b};
}

// sub_820E45A8's mode-5 angle for its second needle (the turbo gauge): from
// the boost, clamped.
float BoostAngle(float boost) {
  if (boost > Constant(kZero)) {
    return boost > Constant(kOne) ? Constant(25312) : boost * Constant(25312);
  }
  if (double(boost) < ConstantDouble(25304)) {
    return Constant(25296);
  }
  return boost * Constant(25292) * Constant(25296);
}

// What a car's dials are posed from: the gauge values and world matrix of its
// last two logic passes.
struct CarDials {
  uint64_t tick = 0;  // the logic pass count they were read at (0: never)
  std::array<float, 6> gauges{};
  Matrix4 world_before{}, world_now{};
  bool has_before = false;
};
std::unordered_map<uint32_t, CarDials> g_cars;

struct PoseInputs {
  std::array<float, 6> gauges;
  Matrix4 world;    // the car's, blended for the frame being drawn
  Matrix4 tick;     // the car's at the tick (car + 16 now)
  Matrix4 before;   // the car's at the tick before, if has_before
  bool has_before = false;
};

// Main thread, from a dial function: on a logic pass the gauges as they are
// now (and the car's world on its first call this pass, the earlier one kept),
// on a render-only pass the logic pass's; the car's world blended by the
// frame's amount.
PoseInputs InputsFor(uint32_t car) {
  uint64_t logic_passes = 0, render_only_passes = 0;
  frame_pacing::GameMessages_PassCounts(logic_passes, render_only_passes);
  CarDials& dials = g_cars[car];
  if (!frame_pacing::GameMessages_IsRenderOnlyPass() || dials.tick == 0) {
    // +696 to +720 read at once (one lookup of the car's host object), each
    // gauge's word taken from there.
    uint32_t w[(kGaugeOffsets.back() - kGaugeOffsets.front()) / 4 + 1];
    guest::LoadWords(car + kGaugeOffsets.front(), uint32_t(std::size(w)), w);
    for (size_t i = 0; i < kGaugeOffsets.size(); i++) {
      dials.gauges[i] = std::bit_cast<float>(w[(kGaugeOffsets[i] - kGaugeOffsets.front()) / 4]);
    }
    if (dials.tick != logic_passes) {
      Matrix4 world = LoadMatrix(car + kCarWorld);
      dials.has_before = dials.tick != 0 && dials.tick + 1 == logic_passes;
      dials.world_before = dials.world_now;
      dials.world_now = world;
      dials.tick = logic_passes;
    }
  }
  PoseInputs inputs{dials.gauges, dials.world_now, dials.world_now, dials.world_before,
                    dials.has_before};
  float amount = interpolation::BlendState_Amount();
  if (dials.has_before && amount < 1.0f) {
    auto a = interpolation::ScaledTransformFromWorldMatrix(dials.world_before);
    auto b = interpolation::ScaledTransformFromWorldMatrix(dials.world_now);
    if (a && b && interpolation::Distance(a->transform.position, b->transform.position) <=
                      kCutDistance) {
      inputs.world =
          interpolation::WorldMatrixFromScaledTransform(interpolation::Blend(*a, *b, amount));
    }
  }
  return inputs;
}

// --check_native_cockpit_dials: the translated code's results for the same
// inputs, on logic passes (when the gauges kept are memory's). Scratch space
// and the callees' frames are below `frame`, our stand-in for the original's.
struct Check {
  uint64_t angles = 0, poses = 0;
  float angle_error = 0, pose_error = 0;
  std::chrono::steady_clock::time_point logged = std::chrono::steady_clock::now();

  bool Wanted() const {
    return ITC_FLAG(check_native_cockpit_dials) &&
           !frame_pacing::GameMessages_IsRenderOnlyPass();
  }
  void Angle(float native, float game) {
    angles++;
    angle_error = std::max(angle_error, std::fabs(native - game));
  }
  void Pose(lifted::Regs& ctx, uint32_t frame, uint32_t locals, float angle,
            const Matrix4& car_world, const Matrix4& native) {
    uint32_t r1 = ctx.r1.u32;
    uint32_t scratch = frame - 0x200;  // four matrices and the angle
    uint32_t m0 = scratch, m1 = scratch + 64, m2 = scratch + 128, angle_at = scratch + 192;
    ctx.r1.u32 = frame - 0x280;
    StoreMatrix(m1, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1});
    guest::StoreFloat(angle_at, angle);
    ctx.r3.u32 = m0, ctx.r4.u32 = m1, ctx.r5.u32 = angle_at;
    lifted::original::c820A2D30(ctx);  // m0 = RotZ
    ctx.r3.u32 = m1, ctx.r4.u32 = locals + 64, ctx.r5.u32 = m0;
    lifted::original::c8209BD50(ctx);  // m1 = B * R
    ctx.r3.u32 = m2, ctx.r4.u32 = m1, ctx.r5.u32 = locals;
    lifted::original::c8209BD50(ctx);  // m2 = (B * R) * A
    StoreMatrix(m1, car_world);
    ctx.r3.u32 = m0, ctx.r4.u32 = m2, ctx.r5.u32 = m1;
    lifted::original::c8209BD50(ctx);  // m0 = ... * car
    Matrix4 game = LoadMatrix(m0);
    ctx.r1.u32 = r1;
    poses++;
    for (int i = 0; i < 16; i++) {
      pose_error = std::max(pose_error, std::fabs(native[i] - game[i]));
    }
  }
  float GameDialAngle(lifted::Regs& ctx, uint32_t frame, uint32_t range,
                      uint32_t kind, uint32_t car) {
    uint32_t r1 = ctx.r1.u32;
    ctx.r1.u32 = frame - 0x280;
    ctx.r3.u32 = range, ctx.r4.u32 = kind, ctx.r5.u32 = car;
    lifted::original::c820D3688(ctx);
    ctx.r1.u32 = r1;
    return float(ctx.f1.f64);
  }
  std::array<float, 2> GameTachAngles(lifted::Regs& ctx, uint32_t frame,
                                      uint32_t table, uint32_t car, uint32_t dash_type) {
    uint32_t r1 = ctx.r1.u32;
    uint32_t out = frame - 0x200;
    ctx.r1.u32 = frame - 0x280;
    ctx.r3.u32 = table, ctx.r4.u32 = car, ctx.r5.u32 = dash_type;
    ctx.r6.u32 = out, ctx.r7.u32 = out + 4;
    lifted::original::c820D3740(ctx);
    ctx.r1.u32 = r1;
    return {guest::LoadFloat(out), guest::LoadFloat(out + 4)};
  }
  void MaybeLog() {
    auto now = std::chrono::steady_clock::now();
    if (now - logged >= std::chrono::seconds(2)) {
      logged = now;
      ITC_LOG_INFO("cockpit dials check: {} angles (max error {:.7f}), {} poses (max error {:.7f})",
                   angles, angle_error, poses, pose_error);
      angles = poses = 0;
      angle_error = pose_error = 0;
    }
  }
};
Check g_check;

// Draws a needle as the original's sub_820D06F0 calls do: its tick pose
// `drawn` (on the tick's car, as the original's: the game culls it with the
// tick's camera, and products pair across passes by it) at the original's
// frame + 160, `lr` the original's return address (for diagnostics keyed by
// caller); `world`, its pose for the frame, goes to the replay.
void DrawNeedle(lifted::Regs& ctx, uint32_t frame, uint32_t part, uint32_t camera,
                const Matrix4& drawn, const Matrix4& world, uint32_t lr,
                const Matrix4& on_dash, const PoseInputs& inputs) {
  uint32_t r1 = ctx.r1.u32;
  uint32_t world_at = frame + 160;
  StoreMatrix(world_at, drawn);
  ctx.r1.u32 = frame;
  ctx.r3.u32 = part, ctx.r4.u32 = camera, ctx.r5.u32 = world_at;
  ctx.r6.u64 = 0, ctx.r7.u64 = 0;
  ctx.lr = lr;
  interpolation::BlendState_SetLivePose(world.data());
  // --tick_replay=on: the kept frame poses it again for its in-between frames.
  const bool on_car = inputs.has_before && native::Renderer_TickReplayOn();
  if (on_car) {
    interpolation::BlendState_SetLiveCar(on_dash.data(), inputs.before.data(), inputs.tick.data());
  }
  lifted::Enter(ctx, game::CarPart::Draw);
  if (on_car) {
    interpolation::BlendState_SetLiveCar(nullptr, nullptr, nullptr);
  }
  interpolation::BlendState_SetLivePose(nullptr);
  ctx.r1.u32 = r1;
}

// The original's stack frame, below the caller's: the same addresses for the
// world matrix as the original's, so draws pair across passes as before.
uint32_t MakeFrame(uint32_t r1, uint32_t size) {
  uint32_t frame = r1 - size;
  guest::StoreU32(frame, r1);  // the back chain, as stwu leaves it
  return frame;
}

// sub_820E45A8's needles: whether it's drawn ([[dash] + enable] and
// [dash + model]), what's stored into the model + 48 first, its angle's
// range (sub_820D3688's r3, [dash + range]) and gauge ([[dash] + kind]), its
// local matrices (dash + locals, + 64), the part drawn (dash + part) and the
// original's return address from drawing it.
struct Needle {
  uint32_t enable, kind, range, model_value, model, locals, part, lr;
};
constexpr std::array<Needle, 7> kNeedles = {{
    {8, 12, 5328, 5296, 1700, 32, 2176, 0x820E4734},
    {20, 24, 5332, 5300, 1940, 272, 2416, 0x820E4914},  // mode 5: the turbo gauge
    {32, 36, 5336, 5304, 2660, 512, 3136, 0x820E4A6C},
    {44, 48, 5340, 5308, 2900, 752, 3376, 0x820E4BC4},
    {56, 60, 5344, 5312, 3620, 992, 4336, 0x820E4D1C},
    {68, 72, 5348, 5316, 3860, 1232, 4576, 0x820E4E74},
    {80, 84, 5352, 5320, 4100, 1472, 4816, 0x820E4FCC},
}};
constexpr uint32_t kDialsFrame = 1680, kTachFrame = 736;
constexpr uint32_t kCameraOffset = 144;  // into the camera passes (r5)
constexpr uint32_t kMode = 4, kMode5Value = 5324;
constexpr uint32_t kTachTable = 2896;
constexpr std::array<std::array<uint32_t, 3>, 2> kTachNeedles = {{
    {32, 496, 0x820E4474},   // a: the speedometer (locals, part, return address)
    {272, 736, 0x820E4594},  // b: the tachometer
}};

}  // namespace

// --log_cockpit_needles: a matrix's 16 numbers.
std::string MatrixText(const Matrix4& m) {
  std::string text;
  for (int i = 0; i < 16; i++) {
    text += std::format("{}{:.9g}", i ? " " : "", m[i]);
  }
  return text;
}

// --lift_pod_needles: the gauge pod's needles (slots 4 to 6) and how far
// they're lifted. Each needle turns about its A's z axis (on dash = A^-1 *
// RotZ * A: B is A's inverse), which is square to its dial and points at the
// driver; the needle model's shaft rises from 0 at its root (where it meets
// the dial, beside the cap) to 0.3 mm at its tip, so the root grazes the dial
// and flickers as the needle jitters at idle (measured from frame dumps,
// 2026-12-12; the original game's own model, seen in 360 footage too).
constexpr size_t kFirstPodNeedle = 4, kLastPodNeedle = 6;
constexpr float kPodNeedleLift = 0.0003f;  // car space: meters

// `on_dash` moved `distance` along the needle's spin axis (its local
// matrix A's z row), toward the driver.
Matrix4 LiftedAlongAxis(const Matrix4& on_dash, uint32_t locals, float distance) {
  Matrix4 a = LoadMatrix(locals);
  float x = a[8], y = a[9], z = a[10];
  float length = std::sqrt(x * x + y * y + z * z);
  if (!(length > 0.0f)) {
    return on_dash;
  }
  Matrix4 lifted = on_dash;
  lifted[12] += distance * x / length;
  lifted[13] += distance * y / length;
  lifted[14] += distance * z / length;
  return lifted;
}

// The dash's needles: r3 = the dash, r4 = the car, r5 = the camera passes.
// In mode 5 ([dash + 4]) the second needle is the turbo gauge, from car + 704.
ITC_NATIVE_ENTRY(820E45A8, ITC_FLAG(native_cockpit_dials)) {
  uint32_t dash = ctx.r3.u32, car = ctx.r4.u32, camera = ctx.r5.u32 + kCameraOffset;
  uint32_t type = guest::LoadU32(dash);
  uint32_t frame = MakeFrame(ctx.r1.u32, kDialsFrame);
  PoseInputs inputs = InputsFor(car);
  bool check = g_check.Wanted();
  static std::chrono::steady_clock::time_point last_needle_log;
  bool log_needles = false;
  if (ITC_FLAG(log_cockpit_needles)) [[unlikely]] {
    auto now = std::chrono::steady_clock::now();
    if (now - last_needle_log >= std::chrono::seconds(2)) {
      last_needle_log = now;
      log_needles = true;
      ITC_LOG_INFO("cockpit needles: dash {:08X} mode {} car world {}", dash,
                   guest::LoadU32(dash + kMode), MatrixText(inputs.tick));
    }
  }
  for (size_t k = 0; k < kNeedles.size(); k++) {
    const Needle& needle = kNeedles[k];
    uint32_t model = guest::LoadU32(dash + needle.model);
    if (guest::LoadU32(type + needle.enable) == 0 || model == 0) {
      continue;
    }
    bool boost = k == 1 && guest::LoadU32(dash + kMode) == 5;
    guest::StoreU32(model + 48,
                    guest::LoadU32(dash + (boost ? kMode5Value : needle.model_value)));
    float angle;
    if (boost) {
      angle = BoostAngle(inputs.gauges[kBoost]);
    } else {
      uint32_t range = guest::LoadU32(dash + needle.range);
      uint32_t kind = guest::LoadU32(type + needle.kind);
      angle = DialAngle(range, kind, inputs.gauges);
      if (check) {
        g_check.Angle(angle, g_check.GameDialAngle(ctx, frame, range, kind, car));
      }
    }
    Matrix4 on_dash = OnDash(dash + needle.locals, angle);
    Matrix4 drawn = Multiply(on_dash, inputs.tick);
    Matrix4 world = Multiply(on_dash, inputs.world);
    if (log_needles) [[unlikely]] {
      ITC_LOG_INFO("cockpit needles: slot {} angle {:.9g} A {} B {} on dash {} drawn {}", k,
                   angle, MatrixText(LoadMatrix(dash + needle.locals)),
                   MatrixText(LoadMatrix(dash + needle.locals + 64)), MatrixText(on_dash),
                   MatrixText(drawn));
    }
    if (check) {
      g_check.Pose(ctx, frame, dash + needle.locals, angle, inputs.tick, drawn);
    }
    if (k >= kFirstPodNeedle && k <= kLastPodNeedle && ITC_FLAG(lift_pod_needles)) {
      // After the check, which compares the game's own pose.
      on_dash = LiftedAlongAxis(on_dash, dash + needle.locals, kPodNeedleLift);
      drawn = Multiply(on_dash, inputs.tick);
      world = Multiply(on_dash, inputs.world);
    }
    DrawNeedle(ctx, frame, dash + needle.part, camera, drawn, world, needle.lr, on_dash, inputs);
  }
  if (check) {
    g_check.MaybeLog();
  }
}

// The tachometer's dash (one caller, sub_820E51D0): r3 = the dash, r4 = the
// car, r5 = the camera passes. Its two angles from sub_820D3740: the
// speedometer's and the tachometer's.
ITC_NATIVE_ENTRY(820E42E8, ITC_FLAG(native_cockpit_dials)) {
  uint32_t dash = ctx.r3.u32, car = ctx.r4.u32, camera = ctx.r5.u32 + kCameraOffset;
  uint32_t type = guest::LoadU32(dash);
  uint32_t table = guest::LoadU32(dash + kTachTable);
  uint32_t frame = MakeFrame(ctx.r1.u32, kTachFrame);
  PoseInputs inputs = InputsFor(car);
  std::array<float, 2> angles = TachAngles(table, guest::LoadU32(type) != 0,
                                           inputs.gauges);
  bool check = g_check.Wanted();
  if (check) {
    std::array<float, 2> game = g_check.GameTachAngles(ctx, frame, table, car, type);
    g_check.Angle(angles[0], game[0]);
    g_check.Angle(angles[1], game[1]);
  }
  for (size_t i = 0; i < kTachNeedles.size(); i++) {
    auto [locals, part, lr] = kTachNeedles[i];
    Matrix4 on_dash = OnDash(dash + locals, angles[i]);
    Matrix4 drawn = Multiply(on_dash, inputs.tick);
    Matrix4 world = Multiply(on_dash, inputs.world);
    if (check) {
      g_check.Pose(ctx, frame, dash + locals, angles[i], inputs.tick, drawn);
    }
    DrawNeedle(ctx, frame, dash + part, camera, drawn, world, lr, on_dash, inputs);
  }
  if (check) {
    g_check.MaybeLog();
  }
}
