// The interior accessory's swing on delta time (src/accessories/swing.h,
// docs/archived_docs/delta-time.md, "The interior accessory's swing"): a skeleton made from
// scratch (a root node at the anchor and a chain of three swinging nodes
// below it), its anchor moved along a path, stepped once a tick (1/30 s) the
// original's way and in shorter steps delta time's way.
//
// - accessory_swing_whole_tick: SwingStep at t = 1 against a transcription
//   of the originals (sub_820F0120, sub_820EFD70 in generated/, op for op):
//   the same bits after every tick.
// - accessory_swing_angle_map: the swing angle with a constant input (the
//   anchor at rest): any cut of a tick lands on the tick's angle (A^t).
// - accessory_swing_splits: a second of a swerving, braking path, each tick
//   cut into 2 x 1/60, 4 x 1/120 and uneven steps, against whole ticks.

#include "unit_tests/framework.h"

#include "accessories/swing.h"
#include "base/fmadds.h"
#include "c_runtime/math.h"
#include "guest.h"
#include "matrix_math/matrix_math.h"
#include "memory/heap.h"
#include "schema/accessories.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

namespace unit_tests {
namespace {

constexpr int kSwings = 3;
constexpr float kLength = 0.1f;

float Get(uint32_t a) {
  return guest::LoadFloat(a);
}
void Put(uint32_t a, float v) {
  guest::StoreFloat(a, v);
}

// The skeleton's blocks: the skeleton (448 bytes), its node file, nodes
// (160 bytes each), node matrices (64) and swing entries (64).
struct Skeleton {
  uint32_t skeleton = 0, file = 0, nodes = 0, matrices = 0, entries = 0;

  Skeleton() {
    skeleton = memory::Alloc(448, memory::kHeapZeroMemory);
    file = memory::Alloc(16, memory::kHeapZeroMemory);
    nodes = memory::Alloc(160 * (kSwings + 1), memory::kHeapZeroMemory);
    matrices = memory::Alloc(64 * (kSwings + 1), memory::kHeapZeroMemory);
    entries = memory::Alloc(64 * kSwings, memory::kHeapZeroMemory);
    guest::StoreU32(file + 4, kSwings + 1);
    guest::StoreU32(file + 8, kSwings);
    guest::StoreU32(file + 12, 1);
    for (int i = 0; i <= kSwings; i++) {
      const uint32_t n = nodes + 160 * i;
      guest::StoreU32(n + 128, uint32_t(i - 1));  // the root's -1
      guest::StoreU32(n + 132, i == 0 ? 0 : 0x100);
      Put(n + 140, kLength);
      Identity(matrices + 64 * i);
    }
    guest::StoreU32(skeleton + 80, file);
    guest::StoreU32(skeleton + 84, nodes);
    guest::StoreU32(skeleton + 144, entries);
    guest::StoreU32(skeleton + 148, matrices);
    guest::StoreU32(skeleton + 264, 1);  // swinging
    Identity(skeleton + 288);
    Identity(skeleton + 352);
  }
  ~Skeleton() {
    for (uint32_t b : {skeleton, file, nodes, matrices, entries}) {
      memory::Free(b);
    }
  }
  static void Identity(uint32_t m) {
    for (int i = 0; i < 16; i++) {
      Put(m + 4 * i, i % 5 == 0 ? 1.0f : 0.0f);
    }
  }
  // AccessorySkeleton::Move's part (+288 = the anchor; before the first
  // step, +352 too, +416 to +424 = 0, +428 = 1) and the root node's matrix
  // as Skeleton::UpdateNodeMatrices leaves it from the anchor (here just its
  // position).
  void Move(const float p[3]) {
    for (int i = 0; i < 3; i++) {
      Put(skeleton + 336 + 4 * i, p[i]);
      Put(matrices + 48 + 4 * i, p[i]);
    }
    if (guest::LoadU32(skeleton + 152) == 0) {
      matrix_math::Copy(skeleton + 352, skeleton + 288);
      Put(skeleton + 416, 0.0f);
      Put(skeleton + 420, 0.0f);
      Put(skeleton + 424, 0.0f);
      Put(skeleton + 428, 1.0f);
    }
  }
  void Stepped() { guest::StoreU32(skeleton + 152, 1); }

  // The state the swing keeps, by name.
  void Record(std::vector<std::pair<std::string, float>>& out) const {
    const schema::AccessorySkeleton s(skeleton);
    out.push_back({"angle", s.angle()});
    out.push_back({"angle_speed", s.angle_speed()});
    out.push_back({"swing.x", s.swing_x()});
    out.push_back({"swing.y", s.swing_y()});
    out.push_back({"swing.z", s.swing_z()});
    out.push_back({"movement.x", s.movement_x()});
    out.push_back({"movement.y", s.movement_y()});
    out.push_back({"movement.z", s.movement_z()});
    for (int i = 0; i < kSwings; i++) {
      const uint32_t e = entries + 64 * i;
      const std::string n = "node" + std::to_string(i);
      for (int k = 0; k < 3; k++) {
        out.push_back({n + ".pos" + "xyz"[k], Get(e + 4 * k)});
        out.push_back({n + ".vel" + "xyz"[k], Get(e + 32 + 4 * k)});
      }
    }
  }
  std::vector<uint32_t> Words() const {
    std::vector<uint32_t> w;
    for (uint32_t a = skeleton + 152; a < skeleton + 448; a += 4) {
      w.push_back(guest::LoadU32(a));
    }
    for (uint32_t a = entries; a < entries + 64 * kSwings; a += 4) {
      w.push_back(guest::LoadU32(a));
    }
    for (uint32_t a = matrices; a < matrices + 64 * (kSwings + 1); a += 4) {
      w.push_back(guest::LoadU32(a));
    }
    return w;
  }
};

// --- The originals, op for op from generated/ (registers as doubles) ---

double R(uint32_t a) {
  return double(guest::LoadFloat(a));
}
void W(uint32_t a, double v) {
  guest::StoreFloat(a, float(v));
}
double S(double v) {
  return double(float(v));
}

// sub_820EFD70.
void OriginalSwingNode(uint32_t r29, uint32_t r4, uint32_t r27) {
  const uint32_t file = guest::LoadU32(r29 + 80);
  const uint32_t idx = guest::LoadU32(file + 12) + r4;
  const uint32_t r28 = guest::LoadU32(r29 + 84) + idx * 160;
  if ((guest::LoadU32(r28 + 132) & 0x100) == 0) return;
  const uint32_t parent = guest::LoadU32(r28 + 128);
  if (int32_t(parent) == -1) return;
  const uint32_t r31 = guest::LoadU32(r29 + 144) + (r4 << 6);
  const uint32_t r11m = guest::LoadU32(r29 + 148);
  const uint32_t r30 = idx * 64 + r11m;
  matrix_math::Copy(r30, parent * 64 + r11m);
  if (guest::LoadU32(r29 + 152) != 0 && guest::LoadU32(r29 + 264) != 0) {
    double f0, f13, f12, f11, f10, f9, f8, f7, f6;
    if (guest::LoadU32(r31 + 52) == 1) {
      f0 = R(r27 + 0); f13 = R(r31 + 0); f0 = S(f13 - f0); W(r31 + 0, f0);
      f0 = R(r27 + 4); f13 = R(r31 + 4); f0 = S(f13 - f0); W(r31 + 4, f0);
      f0 = R(r27 + 8); f13 = R(r31 + 8); f13 = S(f13 - f0);
      f12 = R(r31 + 4); f0 = R(0x82002208); f0 = S(f12 - f0);
      W(r31 + 8, f13); W(r31 + 4, f0);
    } else {
      guest::StoreU32(r31 + 52, 1);
    }
    const uint32_t r11 = r31 + 32;
    f13 = R(r31 + 0); f12 = R(r31 + 4); f9 = R(r31 + 36); f7 = R(r31 + 8); f8 = R(r31 + 40);
    f10 = R(r11); f0 = R(0x82008800);
    f11 = base::Fmadds(f10, f0, f13); W(r31 + 0, f11);
    f13 = base::Fmadds(f9, f0, f12); W(r31 + 4, f13);
    f0 = base::Fmadds(f8, f0, f7); W(r31 + 8, f0);
    f12 = R(r30 + 52); f7 = R(r30 + 56);
    f13 = S(f12 - f13); f12 = S(f7 - f0);
    f0 = R(r30 + 48); f0 = S(f0 - f11);
    f7 = R(r28 + 140);
    f6 = S(f13 * f13);
    f11 = base::Fmadds(f12, f12, f6);
    f11 = base::Fmadds(f0, f0, f11);
    f11 = S(std::sqrt(f11));
    if (!(f7 > f11)) {
      f11 = S(f7 / f11);
      f7 = R(r30 + 48);
      f0 = S(f0 * f11); f13 = S(f13 * f11); f12 = S(f12 * f11);
      W(r31 + 0, S(f7 - f0));
      W(r31 + 4, S(R(r30 + 52) - f13));
      W(r31 + 8, S(R(r30 + 56) - f12));
    }
    f11 = R(r28 + 140); f11 = S(f13 - f11); f13 = R(0x820021E4);
    f0 = S(f0 * f13); f11 = S(f11 * f13); f13 = S(f12 * f13);
    W(r11, S(f10 + f0)); W(r31 + 36, S(f9 + f11)); W(r31 + 40, S(f8 + f13));
    f0 = R(0x82002A2C);
    W(r11 + 0, S(R(r11 + 0) * f0));
    W(r11 + 4, S(R(r11 + 4) * f0));
    W(r11 + 8, S(R(r11 + 8) * f0));
    W(r30 + 48, R(r31 + 0)); W(r30 + 52, R(r31 + 4)); W(r30 + 56, R(r31 + 8));
  } else {
    double f11 = R(r28 + 140), f9 = R(r30 + 52), f12 = R(r30 + 56);
    f11 = S(f9 - f11);
    const double f10 = R(r30 + 48);
    W(r31 + 4, f11);
    const double f13 = R(0x82000A30);
    W(r31 + 0, f10); W(r31 + 12, f13); W(r31 + 8, f12); W(r31 + 44, f13);
    const double f0 = R(0x82000A34);
    W(r31 + 40, f0); W(r31 + 36, f0); W(r31 + 32, f0);
    W(r30 + 52, R(r31 + 4));
  }
}

// sub_820F0120 up to sub_8259A400 (as SwingStep).
void OriginalSwing(uint32_t r31) {
  double f0, f10, f11, f12, f13, f28, f29, f30, f31;
  f13 = R(r31 + 336); f0 = R(r31 + 400); f0 = S(f13 - f0);
  f12 = R(r31 + 340); f13 = R(r31 + 404); f13 = S(f12 - f13);
  f11 = R(r31 + 344); f12 = R(r31 + 408);
  f31 = R(0x82000A30);
  f12 = S(f11 - f12);
  f10 = R(r31 + 416); f11 = R(r31 + 420);
  f30 = std::bit_cast<double>(guest::LoadU64(0x82006720));
  f28 = S(f0 - f10);
  f0 = R(r31 + 424);
  f29 = S(f13 - f11);
  f0 = S(f12 - f0);
  const double t84 = f29, t88 = f0;  // the frame's +84, +88 (the copy)
  f0 = S(c_runtime::Pow(f30, f29));
  if (f0 > f31) {
    f13 = S(c_runtime::Pow(f30, f29));
  } else {
    f13 = f31;
  }
  f12 = t84; f11 = t88;
  f10 = R(r31 + 436);
  f0 = R(0x820029F0);
  f0 = S(f13 * f0);
  f13 = S(f28 * f0);
  f12 = S(f12 * f0);
  f0 = S(f11 * f0);
  f11 = R(r31 + 432);
  f13 = S(f11 + f13);
  f11 = R(r31 + 440);
  f12 = S(f10 + f12);
  f11 = S(f11 + f0);
  f0 = R(0x82001BE4);
  f29 = S(f13 * f0); f30 = S(f12 * f0); f28 = S(f11 * f0);
  W(r31 + 432, f29); W(r31 + 436, f30); W(r31 + 440, f28); W(r31 + 444, f31);
  const uint32_t frame = memory::Alloc(16, memory::kHeapZeroMemory);
  W(frame + 0, f29); W(frame + 4, f30); W(frame + 8, f28); W(frame + 12, f31);
  const uint32_t file = guest::LoadU32(r31 + 80);
  for (uint32_t i = 0; int32_t(i) < int32_t(guest::LoadU32(file + 8)); i++) {
    OriginalSwingNode(r31, i, frame);
  }
  memory::Free(frame);
  if (guest::LoadU32(r31 + 152) == 0 || guest::LoadU32(r31 + 264) == 0) return;
  f0 = R(0x82000A34);
  const double sign = f29 < f0 ? -1.0 : 1.0;
  f13 = S(f30 * f30);
  f0 = base::Fmadds(f28, f28, f13);
  f13 = sign;
  f0 = base::Fmadds(f29, f29, f0);
  f13 = S(f13);
  f0 = S(std::sqrt(f0));
  f13 = S(f0 * f13);
  f0 = R(0x82001070);
  f13 = S(f13 * f0);
  f11 = f30 < R(0x82000A34) ? R(0x820029D4) : R(0x82002A14);
  f0 = R(r31 + 268);
  f13 = base::Fmadds(f11, f13, -f0);
  f10 = R(r31 + 272);
  f11 = R(0x82006718);
  f12 = R(0x82002A2C);
  f13 = S(f13 + f10);
  W(r31 + 272, f13);
  f11 = S(f13 * f11);
  f0 = base::Fmadds(f0, f12, f11);
  W(r31 + 268, f0);
  W(r31 + 416, S(R(r31 + 336) - R(r31 + 400)));
  W(r31 + 420, S(R(r31 + 340) - R(r31 + 404)));
  W(r31 + 424, S(R(r31 + 344) - R(r31 + 408)));
  W(r31 + 428, f31);
  matrix_math::Copy(r31 + 352, r31 + 288);
}

// --- The path ---

// The anchor at time `s` seconds, from rest (so the first steps' movement,
// 0 before the first step, matches): accelerating forward at 15 m/s^2,
// swerving side to side (1.5 Hz, 0.4 m) and over bumps (2 Hz, 5 cm).
void Path(double s, float p[3]) {
  const double forward = 7.5 * s * s;
  p[0] = float(0.4 * (1.0 - std::cos(2.0 * M_PI * 1.5 * s)));
  p[1] = float(0.05 * (1.0 - std::cos(2.0 * M_PI * 2.0 * s)));
  p[2] = float(forward);
}

// One run: a first step at rest (the original's set-up step), then `ticks`
// ticks each cut into `shares` (summing to 1), each step's anchor at its end.
std::vector<std::pair<std::string, float>> Run(int ticks, const std::vector<double>& shares) {
  Skeleton k;
  float p[3];
  Path(0.0, p);
  k.Move(p);
  accessories::SwingStep(k.skeleton, 1.0);
  k.Stepped();
  double s = 0.0;
  float peak_angle = 0.0f, peak_swing = 0.0f;
  for (int i = 0; i < ticks; i++) {
    for (double share : shares) {
      s += share / 30.0;
      Path(s, p);
      k.Move(p);
      accessories::SwingStep(k.skeleton, share);
      k.Stepped();
    }
    peak_angle = std::max(peak_angle, std::fabs(Get(k.skeleton + 268)));
    peak_swing = std::max(peak_swing, std::fabs(Get(k.skeleton + 432)));
  }
  std::vector<std::pair<std::string, float>> out;
  k.Record(out);
  // The largest swing angle and swing x over the run's ticks.
  out.push_back({"peak.angle", peak_angle});
  out.push_back({"peak.swing", peak_swing});
  return out;
}

TEST(accessory_swing_whole_tick) {
  Skeleton a, b;
  float p[3];
  for (int i = 0; i <= 45; i++) {
    Path(i / 30.0, p);
    a.Move(p);
    b.Move(p);
    accessories::SwingStep(a.skeleton, 1.0);
    OriginalSwing(b.skeleton);
    a.Stepped();
    b.Stepped();
    const auto wa = a.Words();
    const auto wb = b.Words();
    size_t differ = 0;
    for (size_t w = 0; w < wa.size(); w++) {
      differ += wa[w] != wb[w];
    }
    CHECK_EQ(differ, 0, "words differing from the original after tick " + std::to_string(i));
  }
  CHECK(Get(a.skeleton + 268) != 0.0f, "the angle moved (the path reached the swing)");
}

TEST(accessory_swing_angle_map) {
  // At rest with no swing the input is 0: the angle and its speed follow the
  // tick's map alone, so any cut of the tick lands on it (to float
  // rounding between the steps).
  const std::vector<std::vector<double>> splits = {
      {0.5, 0.5}, {0.25, 0.25, 0.25, 0.25}, {0.21, 0.79}, {0.1, 0.3, 0.6}};
  for (const auto& shares : splits) {
    Skeleton whole, cut;
    const float p[3] = {1.0f, 2.0f, 3.0f};
    for (Skeleton* k : {&whole, &cut}) {
      k->Move(p);
      accessories::SwingStep(k->skeleton, 1.0);
      k->Stepped();
      Put(k->skeleton + 268, 0.3f);
      Put(k->skeleton + 272, -0.1f);
    }
    for (int tick = 0; tick < 10; tick++) {
      whole.Move(p);
      accessories::SwingStep(whole.skeleton, 1.0);
      for (double share : shares) {
        cut.Move(p);
        accessories::SwingStep(cut.skeleton, share);
      }
    }
    const std::string label = std::to_string(shares.size()) + " steps";
    CHECK_NEAR(Get(cut.skeleton + 268), Get(whole.skeleton + 268), 2e-6, "angle [" + label + "]");
    CHECK_NEAR(Get(cut.skeleton + 272), Get(whole.skeleton + 272), 2e-6,
               "angle_speed [" + label + "]");
  }
}

TEST(accessory_swing_splits) {
  const int ticks = 30;
  const auto old = Run(ticks, {1.0});
  struct Split {
    std::string label;
    std::vector<double> shares;
  };
  const std::vector<Split> splits = {
      {"2 x 1/60", {0.5, 0.5}},
      {"4 x 1/120", {0.25, 0.25, 0.25, 0.25}},
      {"7 ms + rest", {0.21, 0.79}},
      {"uneven 3", {0.1, 0.3, 0.6}},
  };
  // Tolerances (abs, rel to the quantity's range over the run): the swing
  // is the anchor's acceleration smoothed (half a tick kept), the angle a
  // damped oscillator driven by it, the chain a spring pendulum: the cuts
  // integrate them in smaller steps, so they differ by the step's
  // integration error, not rounding.
  struct Tol {
    std::string prefix;
    double abs;
    std::string why;
  };
  // (Matched by substring, the last match winning.)
  const std::vector<Tol> tolerances = {
      {"movement", 2e-2,
       "the last step's displacement as a tick's: the path's speed at the tick's end, not its "
       "mean over the tick (the swerve's 35 m/s^2 over half a tick: up to ~0.02)"},
      {"swing", 7e-3,
       "the acceleration from shorter steps' differences: less lag than the tick's second "
       "difference (centered a tick back), smoothed by pow(0.5, t) (peak ~0.05)"},
      {"angle", 1e-2, "driven by the swing, so it leads by up to half a tick (peak ~0.075)"},
      {"angle_speed", 4e-2,
       "the tick map's second state: exact at whole ticks for a constant input (angle_map), "
       "but between them not a rate, so the input's timing moves it most"},
      {".pos", 1.5e-2, "the chain's points: semi-implicit steps (move, spring, damping) at a "
                       "finer step, driven by the swing"},
      {".vel", 6e-2, "the chain's velocities (~1.8, dragged forward): as the points, ~3%"},
      {"peak.", 1e-2, "as the angle and the swing: the peaks over the run's ticks"},
  };
  for (const Split& split : splits) {
    const auto delta = Run(ticks, split.shares);
    for (size_t i = 0; i < old.size(); i++) {
      const std::string& name = old[i].first;
      const Tol* tol = nullptr;
      for (const Tol& t : tolerances) {
        if (name.find(t.prefix) != std::string::npos) tol = &t;
      }
      CHECK(tol != nullptr, "a tolerance for " + name);
      if (tol == nullptr) continue;
      CHECK_NEAR(delta[i].second, old[i].second, tol->abs,
                 name + " [" + split.label + "] (" + tol->why + ")");
      Note(name + " [" + split.label + "] old " + std::to_string(old[i].second) + " delta " +
           std::to_string(delta[i].second));
    }
  }
}

}  // namespace
}  // namespace unit_tests
