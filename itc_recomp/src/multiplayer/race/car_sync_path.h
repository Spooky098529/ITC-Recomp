// The opponent's car between updates (docs/networking.md, "The race"), as plain
// math: no game state, no clock of its own. The car runs the game's physics on
// its last input; each update is moved forward to now and compared with it,
// and Step says how much to correct the car by.

#pragma once

#include <cstdint>
#include <optional>

#include "multiplayer/net/link.h"
#include "multiplayer/net/messages.h"

namespace multiplayer::race {

using net::Micros;

// --- To tune. unit_tests/test_car_sync.cpp prints what a change does. ---

// An error is blended out over about 100 ms: these are the times it takes to
// shrink to 37 percent. The velocity first, or the position's error grows
// again while it's being taken out.
constexpr double kBlendPosition = 0.045;
constexpr double kBlendVelocity = 0.030;
// Larger errors aren't blended.
constexpr double kSnapDistance = 4.0;  // meters
constexpr double kSnapAngle = 0.8;     // radians
// Without an update for this long, the car coasts: no pedals, wheels straight.
constexpr Micros kCoastAfter = 250'000;
// An update is moved forward this far at most, however late it is.
constexpr Micros kMostForward = 500'000;
// The car's acceleration comes from two updates at most this far apart; a
// larger one than this (a crash) isn't carried on.
constexpr Micros kMostBetween = 120'000;
constexpr double kMostAcceleration = 25.0;  // m/s2
// Once the cars touch here, the opponent's updates from before their own game
// can have felt it say nothing about it: they're left out, or they'd pull the
// car back into ours. At most kMostHitWait after the first touch, so cars
// leaning on each other are still corrected.
constexpr Micros kHitSettles = 50'000;
constexpr Micros kMostHitWait = 350'000;
// The car's clock is kept this close to the server's (PoseClock).
constexpr Micros kMostClockOff = 15'000;
constexpr double kClockShare = 0.1;  // of what's off, a frame

// --- Vectors ---

struct Vec3 {
  double x = 0, y = 0, z = 0;
};
inline Vec3 operator+(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(const Vec3& a, double s) { return {a.x * s, a.y * s, a.z * s}; }
double Length(const Vec3& v);

struct Quat {
  double x = 0, y = 0, z = 0, w = 1;
};
// The turn `v` (its axis times its angle, world axes) after `q`, normalized.
Quat Turned(const Quat& q, const Vec3& v);
// The turn that takes `from` to `to`, the short way round: Turned(from, it) is `to`.
Vec3 TurnBetween(const Quat& from, const Quat& to);

// A rigid body's motion, as CarUpdate has it: the position is its center of
// mass, which the velocity moves in a straight line whatever the spin.
struct Motion {
  Vec3 position;
  Quat orientation;
  Vec3 velocity;
  Vec3 spin;
};

// `motion` after `seconds` (or before: negative) with this acceleration, which
// turns with the car.
Motion MovedForward(const Motion& motion, const Vec3& acceleration, double seconds);

Motion MotionOf(const net::CarUpdate& update);
void SetMotion(net::CarUpdate& update, const Motion& motion);
// Whether a received update could be a car's: message reading has checked only
// that its numbers are finite.
bool GoodMotion(const net::CarUpdate& update);

// --- The time the cars are at ---

// The simulation steps by its own amounts, while the server's clock is read
// when a frame starts: a few ms apart, unevenly, and at 80 m/s that's up to half
// a meter of noise. This clock moves by the steps and drifts to the server's.
// Both the sent and the received car's times come from it.
class PoseClock {
 public:
  void Reset() { set_ = false; }
  // After a frame's steps, `stepped` seconds in all. Never goes back.
  Micros Advance(double stepped, Micros server_now);
  Micros now() const { return Micros(now_); }

 private:
  bool set_ = false;
  double now_ = 0;
};

// --- When to send ---

// kUpdatesPerSecond in real time: true when the frame at `now` should send one.
// Below 30 frames a second, every frame.
class SendTimer {
 public:
  void Reset() { next_.reset(); }
  bool Due(Micros now);

 private:
  std::optional<Micros> next_;
};

// --- The opponent's path ---

struct Correction {
  Vec3 move, turn, velocity, spin;  // to add (turn: Turned)
  bool snap = false;                // the whole error at once: place the car anew
};

class OpponentPath {
 public:
  void Reset() { *this = OpponentPath(); }

  // An update that came, in order, `now` the server's clock. False when it's no
  // car's, and left out.
  bool Receive(const net::CarUpdate& update, Micros now);
  // Our car and theirs touch, at `pose_now`.
  void NoteTouch(Micros pose_now);

  // After the frame's steps: what to correct `car` by. `pose_now`: PoseClock's.
  // Nothing before the first update.
  std::optional<Correction> Step(const Motion& car, Micros pose_now, double stepped);

  bool heard() const { return last_.has_value(); }
  bool fresh() const { return fresh_; }  // an update not compared with the car yet
  // Its input shouldn't be used any more.
  bool Coasting(Micros now) const { return !heard() || now - heard_at_ > kCoastAfter; }
  const net::CarUpdate* last() const { return last_ ? &*last_ : nullptr; }

  // The last update's error, before correcting it: for the log and the tests.
  double last_error() const { return last_error_; }
  uint32_t snaps() const { return snaps_; }

 private:
  bool BeforeHit(Micros at) const;

  std::optional<net::CarUpdate> last_;
  Vec3 acceleration_;
  Micros heard_at_ = 0;
  bool fresh_ = false;  // last_ not compared with the car yet
  Correction left_;     // of the error found then, what's still to blend out
  std::optional<Micros> touched_at_;  // the first touch of this hit
  Micros last_touch_ = 0;
  double last_error_ = 0;
  uint32_t snaps_ = 0;
};

}  // namespace multiplayer::race
