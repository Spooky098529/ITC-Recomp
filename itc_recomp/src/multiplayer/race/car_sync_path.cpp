#include "multiplayer/race/car_sync_path.h"

#include <algorithm>
#include <cmath>

namespace multiplayer::race {

namespace {

constexpr double kMicros = 1e6;

// What no car does: a received update past these is left out. As generous as
// the server's own limits.
constexpr double kFarthest = 50'000;
constexpr double kFastest = 250;
constexpr double kFastestSpin = 100;

// A car this long untouched has left the hit behind; the next is a new one.
constexpr Micros kHitOver = 300'000;

Quat Multiply(const Quat& a, const Quat& b) {
  return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
          a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
          a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
          a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}

Quat Normalized(const Quat& q) {
  const double length = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
  if (!(length > 0)) {
    return {};
  }
  return {q.x / length, q.y / length, q.z / length, q.w / length};
}

Quat TurnOf(const Vec3& v) {
  const double angle = Length(v);
  const double s = angle > 1e-9 ? std::sin(angle / 2) / angle : 0.5;
  return {v.x * s, v.y * s, v.z * s, std::cos(angle / 2)};
}

Vec3 Rotated(const Vec3& p, const Vec3& turn) {
  const Quat q = TurnOf(turn);
  const Quat r = Multiply(Multiply(q, {p.x, p.y, p.z, 0}), {-q.x, -q.y, -q.z, q.w});
  return {r.x, r.y, r.z};
}

Vec3 VecOf(const std::array<float, 3>& v) { return {v[0], v[1], v[2]}; }
std::array<float, 3> FloatsOf(const Vec3& v) { return {float(v.x), float(v.y), float(v.z)}; }

}  // namespace

double Length(const Vec3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

Quat Turned(const Quat& q, const Vec3& v) { return Normalized(Multiply(TurnOf(v), q)); }

Vec3 TurnBetween(const Quat& from, const Quat& to) {
  Quat q = Multiply(to, {-from.x, -from.y, -from.z, from.w});
  if (q.w < 0) {
    q = {-q.x, -q.y, -q.z, -q.w};
  }
  const Vec3 axis{q.x, q.y, q.z};
  const double s = Length(axis);
  return axis * (s > 1e-9 ? 2 * std::atan2(s, q.w) / s : 2.0);
}

Motion MovedForward(const Motion& motion, const Vec3& acceleration, double seconds) {
  // The acceleration's mean direction over the time: turned half the way.
  const Vec3 mean = Rotated(acceleration, motion.spin * (seconds / 2));
  Motion m = motion;
  m.position = m.position + motion.velocity * seconds + mean * (seconds * seconds / 2);
  m.velocity = m.velocity + mean * seconds;
  m.orientation = Turned(motion.orientation, motion.spin * seconds);
  return m;
}

Motion MotionOf(const net::CarUpdate& update) {
  Motion m;
  m.position = VecOf(update.position);
  m.orientation = Normalized({update.orientation[0], update.orientation[1], update.orientation[2],
                              update.orientation[3]});
  m.velocity = VecOf(update.velocity);
  m.spin = VecOf(update.spin);
  return m;
}

void SetMotion(net::CarUpdate& update, const Motion& motion) {
  update.position = FloatsOf(motion.position);
  update.orientation = {float(motion.orientation.x), float(motion.orientation.y),
                        float(motion.orientation.z), float(motion.orientation.w)};
  update.velocity = FloatsOf(motion.velocity);
  update.spin = FloatsOf(motion.spin);
}

bool GoodMotion(const net::CarUpdate& update) {
  double quaternion = 0;
  for (const float f : update.orientation) {
    quaternion += double(f) * double(f);
  }
  const Vec3 p = VecOf(update.position);
  // Each written so that a NaN fails.
  return std::abs(p.x) <= kFarthest && std::abs(p.y) <= kFarthest && std::abs(p.z) <= kFarthest &&
         Length(VecOf(update.velocity)) <= kFastest && Length(VecOf(update.spin)) <= kFastestSpin &&
         quaternion >= 0.8 && quaternion <= 1.2;
}

Micros PoseClock::Advance(double stepped, Micros server_now) {
  const double before = now_;
  if (!set_) {
    set_ = true;
    now_ = double(server_now);
    return now();
  }
  now_ += stepped * kMicros;
  now_ += (double(server_now) - now_) * kClockShare;
  // In slow motion (under 30 frames a second) the steps fall behind for good.
  now_ = std::clamp(now_, double(server_now - kMostClockOff), double(server_now + kMostClockOff));
  now_ = std::max(now_, before);
  return now();
}

bool SendTimer::Due(Micros now) {
  constexpr Micros kEvery = Micros(1'000'000) / net::kUpdatesPerSecond;
  // A frame a little early sends too: at 30 frames a second one just before
  // its time would otherwise skip to the next.
  constexpr Micros kEarly = kEvery / 4;
  if (next_ && now + kEarly < *next_) {
    return false;
  }
  // A step from the last time, so they average the right number; from now after
  // a stall, so they don't come in a burst.
  next_ = next_ && now - *next_ < kEvery ? *next_ + kEvery : now + kEvery;
  return true;
}

bool OpponentPath::BeforeHit(Micros at) const {
  return touched_at_ && at < *touched_at_ + kHitSettles;
}

bool OpponentPath::Receive(const net::CarUpdate& update, Micros now) {
  if (!GoodMotion(update) || (last_ && update.at <= last_->at)) {
    return false;
  }
  Vec3 acceleration;
  if (last_ && Micros(update.at - last_->at) <= kMostBetween) {
    const double seconds = double(update.at - last_->at) / kMicros;
    acceleration = (VecOf(update.velocity) - VecOf(last_->velocity)) * (1 / seconds);
    if (Length(acceleration) > kMostAcceleration) {
      acceleration = {};
    }
  }
  acceleration_ = acceleration;
  last_ = update;
  heard_at_ = now;
  fresh_ = true;
  return true;
}

void OpponentPath::NoteTouch(Micros pose_now) {
  if (!touched_at_ || pose_now - last_touch_ > kHitOver) {
    touched_at_ = pose_now;
    left_ = {};  // from before the hit too
  }
  last_touch_ = pose_now;
}

std::optional<Correction> OpponentPath::Step(const Motion& car, Micros pose_now, double stepped) {
  if (!last_) {
    return std::nullopt;
  }
  if (touched_at_ && pose_now - *touched_at_ > kMostHitWait && pose_now - last_touch_ > kHitOver) {
    touched_at_.reset();
  }
  const bool wait = BeforeHit(Micros(last_->at)) && pose_now - *touched_at_ < kMostHitWait;
  if (fresh_ && !wait) {
    fresh_ = false;
    const Micros age = std::clamp(pose_now - Micros(last_->at), -kMostForward, kMostForward);
    const Motion now = MovedForward(MotionOf(*last_), acceleration_, double(age) / kMicros);
    left_.move = now.position - car.position;
    left_.turn = TurnBetween(car.orientation, now.orientation);
    left_.velocity = now.velocity - car.velocity;
    left_.spin = now.spin - car.spin;
    last_error_ = Length(left_.move);
    if (last_error_ > kSnapDistance || Length(left_.turn) > kSnapAngle) {
      Correction all = left_;
      all.snap = true;
      left_ = {};
      snaps_++;
      return all;
    }
  }
  const double position = 1 - std::exp(-stepped / kBlendPosition);
  const double velocity = 1 - std::exp(-stepped / kBlendVelocity);
  Correction c;
  c.move = left_.move * position;
  c.turn = left_.turn * position;
  c.velocity = left_.velocity * velocity;
  c.spin = left_.spin * velocity;
  left_.move = left_.move - c.move;
  left_.turn = left_.turn - c.turn;
  left_.velocity = left_.velocity - c.velocity;
  left_.spin = left_.spin - c.spin;
  return c;
}

}  // namespace multiplayer::race
