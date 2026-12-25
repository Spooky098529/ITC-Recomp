// The cockpit's needles: the speedometer's and tachometer's
// (DrawTachometerNeedles, once Dash::PoseTachometer sub_820E42E8) and the
// dash's seven small gauges' (DrawGaugeNeedles, once Dash::PoseDials
// sub_820E45A8), drawn with the rest of the interior (interior.cpp).
//
// A needle turns on the dash by an angle worked out from one of the car's
// gauges, then goes where the car is drawn: its scene model's active matrix.

#include "car_draw/car_draw.h"
#include "cameras/precise_places.h"

#include "base/flags.h"
#include "base/fmadds.h"
#include "base/log.h"
#include "guest.h"
#include "matrix_math/matrix_math.h"
#include "memory/handles.h"
#include "schema/car_draw.h"
#include "schema/models.h"

#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <format>
#include <string>

ITC_FLAG_BOOL(lift_pod_needles, true, "ITC",
              "Draw the gauge pod's three needles (the dash's gauges 4 to 6) 0.3 mm off "
              "their dials, along their spin axis: the game's needle model grazes the dial "
              "at the shaft's root, and they flicker there (the 360 too)");
ITC_FLAG_BOOL(log_cockpit_needles, false, "ITC",
              "Log every 2 s each of the dash's needles drawn (its gauge, angle, pose on the "
              "dash and the matrix it's drawn with), to find where the needles sit (a "
              "debugging aid)");

namespace car_draw {

namespace {

using Matrix = std::array<float, 16>;

// The block's gauges.
constexpr uint32_t kSpeed = 696, kRevs = 700, kBoost = 704;
constexpr uint32_t kGauge1 = 712, kGauge2 = 716, kGauge3 = 720;

constexpr float kRadians = 0x1.1df46ap-6f;   // a degree: pi / 180
constexpr float kBoostTurn = 0x1.11eb86p+1f;  // the turbo needle's turn at full boost: 2.14

Matrix Load(uint32_t address) {
  std::array<uint32_t, 16> words;
  guest::LoadWords(address, 16, words.data());
  return std::bit_cast<Matrix>(words);
}

Matrix Multiply(const Matrix& a, const Matrix& b) {
  const auto x = std::bit_cast<std::array<uint32_t, 16>>(a);
  const auto y = std::bit_cast<std::array<uint32_t, 16>>(b);
  std::array<uint32_t, 16> out;
  matrix_math::MultiplyWords(out.data(), x.data(), y.data());
  return std::bit_cast<Matrix>(out);
}

// A needle's two matrices on the dash: where it sits, and that undone.
struct Place {
  Matrix on_dash, back;
  explicit Place(uint32_t address) : on_dash(Load(address)), back(Load(address + 64)) {}

  // The needle on the dash, turned by `angle` about its own z axis.
  Matrix Turned(float angle) const {
    const float c = float(std::cos(double(angle))), s = float(std::sin(double(angle)));
    const Matrix turn = {c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    return Multiply(Multiply(back, turn), on_dash);
  }
};

// A small gauge's angle: the value `kind` picks, from the range's first two
// words onto its last two (degrees), clamped. (Between them the first angle
// isn't added back: the game's own.)
float GaugeAngle(uint32_t range, uint32_t kind, uint32_t block) {
  if (range == 0) {
    return 0.0f;
  }
  constexpr std::array<uint32_t, 4> kValues = {kBoost, kGauge1, kGauge2, kGauge3};
  const float value = kind < kValues.size() ? BlockFloat(block, kValues[kind]) : 0.0f;
  const float from = guest::LoadFloat(range), to = guest::LoadFloat(range + 4);
  const float angle_from = guest::LoadFloat(range + 8), angle_to = guest::LoadFloat(range + 12);
  float angle;
  if (from > value) {
    angle = angle_from;
  } else if (to < value) {
    angle = angle_to;
  } else {
    angle = ((value - from) / (to - from)) * (angle_to - angle_from);
  }
  return angle * kRadians;
}

// The turbo gauge's, from the boost: its full turn either way, at 1 and -0.7.
float TurboAngle(float boost) {
  if (boost > 0.0f) {
    return boost > 1.0f ? kBoostTurn : boost * kBoostTurn;
  }
  if (double(boost) < -0.7) {
    return -kBoostTurn;
  }
  return boost * (-1.0f / 0.7f) * -kBoostTurn;
}

// A value from one range onto another, rounded once.
float Between(float value, float from, float to, float out_from, float out_to) {
  return float(base::Fma(double((value - from) / (to - from)), double(out_to - out_from),
                         double(out_from)));
}

// The speedometer's needle, from the car's kind of tachometer dash (a
// 48-byte record): two speeds (another two with `alternate`) and their angles.
float SpeedometerAngle(uint32_t record, bool alternate, float speed) {
  const float from = guest::LoadFloat(record + (alternate ? 8 : 0));
  const float to = guest::LoadFloat(record + (alternate ? 12 : 4));
  const float angle_from = guest::LoadFloat(record + 16), angle_to = guest::LoadFloat(record + 20);
  if (speed < 0.0f) {
    return 0.0f;
  }
  if (to < speed) {
    return angle_to;
  }
  if (speed < from) {
    return speed / from * angle_from;
  }
  return Between(speed, from, to, angle_from, angle_to);
}

// The tachometer's: three revs and their angles.
float TachometerAngle(uint32_t record, float revs) {
  const float low = guest::LoadFloat(record + 24), low_angle = guest::LoadFloat(record + 28);
  const float mid = guest::LoadFloat(record + 32), mid_angle = guest::LoadFloat(record + 36);
  const float high = guest::LoadFloat(record + 40), high_angle = guest::LoadFloat(record + 44);
  if (low > revs) {
    return low_angle;
  }
  if (high < revs) {
    return high_angle;
  }
  return mid > revs ? Between(revs, low, mid, low_angle, mid_angle)
                    : Between(revs, mid, high, mid_angle, high_angle);
}

// `on_dash` moved `distance` along the needle's spin axis (its place's z
// row), toward the driver.
Matrix Lifted(Matrix on_dash, const Place& place, float distance) {
  const float x = place.on_dash[8], y = place.on_dash[9], z = place.on_dash[10];
  const float length = std::sqrt(x * x + y * y + z * z);
  if (length > 0.0f) {
    on_dash[12] += distance * x / length;
    on_dash[13] += distance * y / length;
    on_dash[14] += distance * z / length;
  }
  return on_dash;
}

// The needle's part drawn where the car puts it. (The part draws take a
// matrix by address, read before they return: one place for all of them.)
Left DrawNeedle(const Calls& calls, uint32_t frame, uint32_t part, uint32_t view_projection,
                const Matrix& world) {
  static const uint32_t at = memory::NewBlob(64, "a needle's matrix");
  guest::StoreWords(at, 16, std::bit_cast<std::array<uint32_t, 16>>(world).data());
  return PartsDrawRecord(calls, frame, part, view_projection, at, 0, 0, 0, 0);
}

std::string Text(const Matrix& m) {
  std::string text;
  for (float v : m) {
    text += std::format("{}{:.9g}", text.empty() ? "" : " ", v);
  }
  return text;
}

bool LogNow() {
  if (!ITC_FLAG(log_cockpit_needles)) [[likely]] {
    return false;
  }
  static std::chrono::steady_clock::time_point last;
  const auto now = std::chrono::steady_clock::now();
  if (now - last < std::chrono::seconds(2)) {
    return false;
  }
  last = now;
  return true;
}

// The interior's point records and the needles' places, 240 bytes apart.
constexpr uint32_t Record(uint32_t index) { return 16 + 240 * index; }
constexpr uint32_t PlaceAt(uint32_t index) { return 32 + 240 * index; }

}  // namespace

Left DrawTachometerNeedles(const Calls& calls, uint32_t frame, uint32_t group,
                           uint32_t block, uint32_t pass) {
  ITC_NATIVE_RUNNING("sub_820E42E8 Dash::PoseTachometer");
  const schema::InteriorDials dials(group);
  const uint32_t record = dials.gauge_record();
  const Matrix car = Load(ActiveMatrix(block));
  const uint32_t vp = cameras::precise::ActiveViewProjection(pass);
  const bool alternate = guest::LoadU32(dials.record().address) != 0;
  const float speedometer = SpeedometerAngle(record, alternate, BlockFloat(block, kSpeed));
  const float tachometer = TachometerAngle(record, BlockFloat(block, kRevs));
  DrawNeedle(calls, frame, group + Record(2), vp,
       Multiply(Place(group + PlaceAt(0)).Turned(speedometer), car));
  return DrawNeedle(calls, frame, group + Record(3), vp,
                    Multiply(Place(group + PlaceAt(1)).Turned(tachometer), car));
}

void DrawGaugeNeedles(const Calls& calls, uint32_t frame, uint32_t group, uint32_t block,
                      uint32_t pass) {
  ITC_NATIVE_RUNNING("sub_820E45A8 Dash::PoseDials");
  // Each gauge's face (whose model says it's there) and needle records. The
  // last three are the gauge pod's.
  constexpr std::array<uint32_t, 7> kFaces = {7, 8, 11, 12, 15, 16, 17};
  constexpr std::array<uint32_t, 7> kNeedles = {9, 10, 13, 14, 18, 19, 20};
  constexpr uint32_t kFirstPodGauge = 4, kTurboGauge = 1, kTurboMode = 5;
  constexpr float kPodLift = 0.0003f;  // meters

  const schema::Dash dash(group);
  const Matrix car = Load(ActiveMatrix(block));
  const uint32_t vp = cameras::precise::ActiveViewProjection(pass);
  const bool log = LogNow();
  for (uint32_t i = 0; i < kFaces.size(); i++) {
    // The interior record's entry for the gauge: whether it's there, and its kind.
    const uint32_t entry = dash.record().address + 8 + 12 * i;
    const uint32_t model = guest::LoadU32(group + Record(kFaces[i]) + 4);
    if (guest::LoadU32(entry) == 0 || model == 0) {
      continue;
    }
    const bool turbo = i == kTurboGauge && dash.mode() == kTurboMode;
    schema::Model(model).set_texture_provider(
        turbo ? dash.turbo_provider() : guest::LoadU32(dash.gauge0_provider_address() + 4 * i));
    const float angle =
        turbo ? TurboAngle(BlockFloat(block, kBoost))
              : GaugeAngle(guest::LoadU32(dash.gauge0_angle_address() + 4 * i),
                           guest::LoadU32(entry + 4), block);
    const Place place(group + PlaceAt(i));
    Matrix on_dash = place.Turned(angle);
    // The pod's needle model rises from 0 at its root to 0.3 mm at its tip:
    // the root grazes the dial and flickers as the needle jitters at idle.
    if (i >= kFirstPodGauge && ITC_FLAG(lift_pod_needles)) {
      on_dash = Lifted(on_dash, place, kPodLift);
    }
    const Matrix world = Multiply(on_dash, car);
    if (log) [[unlikely]] {
      ITC_LOG_INFO("cockpit needles: gauge {} angle {:.9g} on dash {} drawn {}", i, angle,
                   Text(on_dash), Text(world));
    }
    DrawNeedle(calls, frame, group + Record(kNeedles[i]), vp, world);
  }
}

}  // namespace car_draw
