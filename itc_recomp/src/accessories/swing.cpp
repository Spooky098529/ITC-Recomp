// The interior accessory's swing on delta time: see swing.h.

#include "accessories/swing.h"

#include "base/fmadds.h"
#include "c_runtime/math.h"
#include "guest.h"
#include "matrix_math/matrix_math.h"
#include "schema/accessories.h"

#include <bit>
#include <cmath>

namespace accessories {

namespace {

// The constants the originals load from .rdata (by address).
constexpr float kOne = 1.0f;                                            // 0x82000A30
constexpr float kZero = 0.0f;                                           // 0x82000A34
constexpr double kAccelBase = std::bit_cast<double>(0x3FF4CCCCC0000000ull);  // 0x82006720, 1.3f
constexpr float kAccelScale = std::bit_cast<float>(0x3FA66666u);        // 0x820029F0, 1.3
constexpr float kHalf = 0.5f;                                           // 0x82001BE4
constexpr float kAngleScale = std::bit_cast<float>(0x3F4CCCCDu);        // 0x82001070, 0.8
constexpr float kAngleUp = std::bit_cast<float>(0x3F99999Au);           // 0x820029D4, 1.2
constexpr float kAngleDown = std::bit_cast<float>(0x3F19999Au);         // 0x82002A14, 0.6
constexpr float kAngleSpeed = std::bit_cast<float>(0x3F2CCCCCu);        // 0x82006718, ~0.675
constexpr float kKeep = std::bit_cast<float>(0x3F666666u);              // 0x82002A2C, 0.9
constexpr float kGravity = std::bit_cast<float>(0x3E4CCCCDu);           // 0x82002208, 0.2
constexpr float kSpring = 3.0f;                                         // 0x820021E4
constexpr float kMove = std::bit_cast<float>(0x3D99999Au);              // 0x82008800, 0.075

// The node file's counts, a node's and a swing entry's fields.
constexpr uint32_t kNodeBytes = 160;
constexpr uint32_t kNodeParent = 128;
constexpr uint32_t kNodeFlags = 132;
constexpr uint32_t kNodeLength = 140;
constexpr uint32_t kSwingsOnNode = 0x100;
constexpr uint32_t kEntryBytes = 64;
constexpr uint32_t kEntryVelocity = 32;
constexpr uint32_t kEntryStarted = 52;
constexpr uint32_t kMatrixBytes = 64;
constexpr uint32_t kRow3 = 48;

float Load(uint32_t address) {
  return guest::LoadFloat(address);
}
void Store(uint32_t address, float value) {
  guest::StoreFloat(address, value);
}

// An amount a tick, for a share `t` of it (exact at t = 1: a float times 1).
float PerTickAmount(float k, double t) {
  return float(double(k) * t);
}
// A factor kept a tick, raised to the share (the constant itself at t = 1).
float PerTickFactor(float k, double t) {
  return t == 1.0 ? k : float(std::pow(double(k), t));
}

// The swing angle's tick, x' = A (x - x*) + x* on x = (angle, speed) with
// x* = (u, (1 - m) u / c) for the input u: angle' = m angle + c speed' and
// speed' = speed + u - angle (m = kKeep, c = kAngleSpeed). A's eigenvalues
// are complex (r e^{+-i theta}, r = sqrt(m)), so A^t is real: r^t (cos(t
// theta) I + sin(t theta) / sin(theta) (A / r - cos(theta) I)).
struct AnglePower {
  double a00, a01, a10, a11;
};
AnglePower AngleMapPower(double t) {
  const double m = kKeep;
  const double c = kAngleSpeed;
  const double r = std::sqrt(m);
  const double cos_theta = (m - c + 1.0) / (2.0 * r);
  const double theta = std::acos(cos_theta);
  const double sin_theta = std::sin(theta);
  const double rt = std::pow(r, t);
  const double ct = std::cos(t * theta);
  const double k = std::sin(t * theta) / sin_theta;
  return {rt * (ct + k * ((m - c) / r - cos_theta)), rt * k * (c / r),
          rt * k * (-1.0 / r), rt * (ct + k * (1.0 / r - cos_theta))};
}

}  // namespace

void SwingNodeStep(uint32_t skeleton, int32_t index, const float swing[3], double t) {
  const schema::AccessorySkeleton s(skeleton);
  const uint32_t file = guest::LoadU32(s.node_file_address());
  const uint32_t first = guest::LoadU32(schema::AccessoryNodeFile(file).swing_first_address());
  const uint32_t node_index = first + uint32_t(index);
  const uint32_t node = guest::LoadU32(s.nodes_address()) + node_index * kNodeBytes;
  if ((guest::LoadU32(node + kNodeFlags) & kSwingsOnNode) == 0) {
    return;
  }
  const uint32_t parent = guest::LoadU32(node + kNodeParent);
  if (int32_t(parent) == -1) {
    return;
  }
  const uint32_t matrices = guest::LoadU32(s.node_matrices_address());
  const uint32_t entry = guest::LoadU32(s.swing_entries_address()) + uint32_t(index) * kEntryBytes;
  const uint32_t matrix = matrices + node_index * kMatrixBytes;
  matrix_math::Copy(matrix, matrices + parent * kMatrixBytes);
  const uint32_t at = matrix + kRow3;
  const uint32_t velocity = entry + kEntryVelocity;
  const float length = Load(node + kNodeLength);

  if (guest::LoadU32(s.stepped_address()) == 0 || guest::LoadU32(s.swinging_address()) == 0) {
    // Hung straight below the parent, at rest.
    const float y = Load(at + 4) - length;
    Store(entry + 4, y);
    Store(entry + 0, Load(at + 0));
    Store(entry + 12, kOne);
    Store(entry + 8, Load(at + 8));
    Store(velocity + 12, kOne);
    Store(velocity + 8, kZero);
    Store(velocity + 4, kZero);
    Store(velocity + 0, kZero);
    Store(at + 4, Load(entry + 4));
    return;
  }

  // The swing vector and gravity: moved off the point by a tick's amount.
  if (guest::LoadU32(entry + kEntryStarted) == 1) {
    Store(entry + 0, Load(entry + 0) - PerTickAmount(swing[0], t));
    Store(entry + 4, Load(entry + 4) - PerTickAmount(swing[1], t));
    const float z = Load(entry + 8) - PerTickAmount(swing[2], t);
    const float y = Load(entry + 4) - PerTickAmount(kGravity, t);
    Store(entry + 8, z);
    Store(entry + 4, y);
  } else {
    guest::StoreU32(entry + kEntryStarted, 1);
  }

  // Moved by the velocity (0.075 of it a tick).
  const float vx = Load(velocity + 0);
  const float vy = Load(velocity + 4);
  const float vz = Load(velocity + 8);
  const double move = PerTickAmount(kMove, t);
  const float px = float(base::Fmadds(vx, move, Load(entry + 0)));
  Store(entry + 0, px);
  const float py = float(base::Fmadds(vy, move, Load(entry + 4)));
  Store(entry + 4, py);
  const float pz = float(base::Fmadds(vz, move, Load(entry + 8)));
  Store(entry + 8, pz);

  // Kept within the node's length of the parent.
  float dy = Load(at + 4) - py;
  float dz = Load(at + 8) - pz;
  float dx = Load(at + 0) - px;
  const float dy2 = dy * dy;
  const double sum = base::Fmadds(dx, dx, base::Fmadds(dz, dz, dy2));
  const float distance = float(std::sqrt(sum));
  if (!(length > distance)) {
    const float scale = length / distance;
    dx = dx * scale;
    dy = dy * scale;
    dz = dz * scale;
    Store(entry + 0, Load(at + 0) - dx);
    Store(entry + 4, Load(at + 4) - dy);
    Store(entry + 8, Load(at + 8) - dz);
  }

  // The spring toward hanging below the parent (3 a tick), then 0.9 of the
  // velocity kept a tick.
  const float spring = PerTickAmount(kSpring, t);
  const float below = dy - length;
  Store(velocity + 0, vx + dx * spring);
  Store(velocity + 4, vy + below * spring);
  Store(velocity + 8, vz + dz * spring);
  const float keep = PerTickFactor(kKeep, t);
  Store(velocity + 0, Load(velocity + 0) * keep);
  Store(velocity + 4, Load(velocity + 4) * keep);
  Store(velocity + 8, Load(velocity + 8) * keep);

  Store(at + 0, Load(entry + 0));
  Store(at + 4, Load(entry + 4));
  Store(at + 8, Load(entry + 8));
}

void SwingStep(uint32_t skeleton, double t) {
  const schema::AccessorySkeleton s(skeleton);
  const bool whole = t == 1.0;
  const double per_tick = whole ? 1.0 : 1.0 / t;

  // The anchor's displacement since the last step, as a tick's, and its
  // change from the last step's (+416, a tick's): a tick's acceleration.
  const float dx = s.matrix_row3_x() - s.last_row3_x();
  const float dy = s.matrix_row3_y() - s.last_row3_y();
  const float dz = s.matrix_row3_z() - s.last_row3_z();
  float ax, ay, az;
  if (whole) {
    ax = dx - s.movement_x();
    ay = dy - s.movement_y();
    az = dz - s.movement_z();
  } else {
    ax = float((double(dx) * per_tick - s.movement_x()) * per_tick);
    ay = float((double(dy) * per_tick - s.movement_y()) * per_tick);
    az = float((double(dz) * per_tick - s.movement_z()) * per_tick);
  }

  // Scaled up more for a rise (1.3 to the power of the rise, when above 1).
  const float rise = float(c_runtime::Pow(kAccelBase, ay));
  const float boost = rise > kOne ? float(c_runtime::Pow(kAccelBase, ay)) : kOne;
  const float scale = boost * kAccelScale;
  const float push[3] = {ax * scale, ay * scale, az * scale};

  // The swing vector: half of itself kept a tick.
  float swing[3];
  const float old[3] = {s.swing_x(), s.swing_y(), s.swing_z()};
  if (whole) {
    for (int i = 0; i < 3; i++) {
      swing[i] = (old[i] + push[i]) * kHalf;
    }
  } else {
    const double keep = std::pow(double(kHalf), t);
    for (int i = 0; i < 3; i++) {
      swing[i] = float(old[i] * keep + push[i] * (1.0 - keep));
    }
  }
  Store(s.swing_x_address(), swing[0]);
  Store(s.swing_y_address(), swing[1]);
  Store(s.swing_z_address(), swing[2]);
  Store(s.swing_w_address(), kOne);

  const uint32_t file = guest::LoadU32(s.node_file_address());
  for (int32_t i = 0;
       i < int32_t(guest::LoadU32(schema::AccessoryNodeFile(file).swing_count_address())); i++) {
    SwingNodeStep(skeleton, i, swing, t);
  }

  if (s.stepped() == 0 || s.swinging() == 0) {
    return;
  }
  // The swing angle: toward the swing's size (signed by its x, scaled by
  // whether it rises), a tick's linear map.
  const float sign = swing[0] < kZero ? -1.0f : 1.0f;
  const float x2 = swing[1] * swing[1];
  const double sum = base::Fmadds(swing[0], swing[0], base::Fmadds(swing[2], swing[2], x2));
  const float size = float(std::sqrt(sum));
  const float target = (size * sign) * kAngleScale;
  const float gain = swing[1] < kZero ? kAngleUp : kAngleDown;
  const float angle = s.angle();
  const float speed = s.angle_speed();
  if (whole) {
    const float pull = float(base::Fmadds(gain, target, -double(angle)));
    const float new_speed = pull + speed;
    Store(s.angle_speed_address(), new_speed);
    Store(s.angle_address(), float(base::Fmadds(angle, kKeep, new_speed * kAngleSpeed)));
  } else {
    const double u = double(gain) * double(target);
    const double rest_speed = (1.0 - double(kKeep)) * u / double(kAngleSpeed);
    const double ea = double(angle) - u;
    const double es = double(speed) - rest_speed;
    const AnglePower p = AngleMapPower(t);
    Store(s.angle_speed_address(), float(rest_speed + p.a10 * ea + p.a11 * es));
    Store(s.angle_address(), float(u + p.a00 * ea + p.a01 * es));
  }

  // The movement (a tick's) and the last matrix, for the next step.
  const float mx = s.matrix_row3_x() - s.last_row3_x();
  const float my = s.matrix_row3_y() - s.last_row3_y();
  const float mz = s.matrix_row3_z() - s.last_row3_z();
  Store(s.movement_x_address(), whole ? mx : float(double(mx) * per_tick));
  Store(s.movement_y_address(), whole ? my : float(double(my) * per_tick));
  Store(s.movement_z_address(), whole ? mz : float(double(mz) * per_tick));
  Store(s.movement_w_address(), kOne);
  matrix_math::Copy(s.last_matrix_address(), s.matrix_address());
}

}  // namespace accessories
