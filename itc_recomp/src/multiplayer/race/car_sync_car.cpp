#include "multiplayer/race/car_sync_car.h"

#include <algorithm>

#include "car_physics/car_physics.h"
#include "car_physics/host_body.h"
#include "car_physics/vehicle_host.h"
#include "schema/ai_drivers.h"
#include "schema/car_physics.h"
#include "vehicle/vehicle.h"

namespace multiplayer::race {

namespace cp = car_physics;
namespace vl = vector_library;

namespace {

// The record's flags for a press (vehicle.cpp's ApplyInput).
constexpr uint32_t kShiftUp = 0x1;
constexpr uint32_t kShiftDown = 0x2;
constexpr uint32_t kNitrous = 0x10000;

// Input byte 18: 0 from a sender that doesn't say; else this plus the gear.
constexpr int kGearSaid = 0x40;
constexpr uint8_t kNitrousOn = 0x1;  // byte 19

// A gear wrong for this long is set, not shifted to: longer than a shift, and
// than an automatic's own choice can differ by.
constexpr double kGearWait = 0.35;

Vec3 VecOf(const vl::Vector& v) { return {v.x, v.y, v.z}; }
vl::Vector VectorOf(const Vec3& v, float w = 0) { return {float(v.x), float(v.y), float(v.z), w}; }

// Big-endian, as the message has the record.
void Put16(uint8_t* to, uint16_t v) {
  to[0] = uint8_t(v >> 8);
  to[1] = uint8_t(v);
}
uint16_t Get16(const uint8_t* from) { return uint16_t(from[0] << 8 | from[1]); }

schema::RigidBodyData* BodyOf(const schema::VehicleData* car) {
  return schema::RigidBody(car->body).direct();
}

}  // namespace

Motion ReadMotion(const schema::VehicleData* car) {
  const schema::RigidBodyData* body = BodyOf(car);
  Motion m;
  m.position = VecOf(cp::BodyVector(body, cp::kBodyCenterOfMass));
  const vl::Vector& q = cp::BodyVector(body, cp::kBodyOrientation);
  m.orientation = {q.x, q.y, q.z, q.w};
  m.velocity = VecOf(cp::BodyVector(body, cp::kBodyVelocity));
  m.spin = VecOf(cp::BodyVector(body, cp::kBodyAngularVelocity));
  return m;
}

void Correct(uint32_t vehicle, schema::VehicleData* car, const Correction& c, uint32_t frame) {
  const uint32_t body = car->body;
  const Motion m = ReadMotion(car);
  const Quat q = Turned(m.orientation, c.turn);
  cp::RigidBodySetOrientation(
      body, vl::Vector{float(q.x), float(q.y), float(q.z), float(q.w)}, frame - 96);
  cp::RigidBodySetCenterOfMassPosition(body, VectorOf(m.position + c.move, 1), frame - 96);
  cp::RigidBodySetVelocity(body, VectorOf(m.velocity + c.velocity), frame - 112);
  cp::RigidBodySetAngularVelocity(body, VectorOf(m.spin + c.spin), frame - 160);
  // The wheels keep the slip they had, or the tires would pull the car back to
  // its old speed.
  const vl::Vector& forward = cp::BodyMatrix(BodyOf(car), cp::kBodyMatrix).r[0];
  const double faster =
      forward.x * c.velocity.x + forward.y * c.velocity.y + forward.z * c.velocity.z;
  schema::CarDataData* const data = cp::HCarData(car->car_data);
  for (uint32_t w = 0; w < 4; w++) {
    const schema::CarDataAxleData* axle =
        w < 2 ? cp::HCarDataFrontAxleOf(data) : cp::HCarDataRearAxleOf(data);
    if (axle->radius > 0) {
      cp::HWheelOf(car, w)->spin += float(faster / axle->radius);
    }
  }
  if (c.snap) {
    // Placed anew: the collision world mustn't sweep the car's box from where
    // it was. A blended correction is a motion like the car's own.
    cp::CollisionObjectResetTransform(car->collision_object, frame - 112);
  }
  // The vehicle's copies, the wheels and the ground under them, as after a step.
  cp::VehicleRefreshFromBody(car, frame - 96);
  vehicle::VehicleUpdateTrackPositions(vehicle, frame - 112);
}

std::array<uint8_t, 20> WriteInput(const schema::CarInputData& input,
                                   const schema::VehicleData* car) {
  std::array<uint8_t, 20> bytes{};
  Put16(&bytes[0], uint16_t(input.flags >> 16));
  Put16(&bytes[2], uint16_t(input.flags));
  Put16(&bytes[4], input.throttle);
  Put16(&bytes[6], input.brake);
  Put16(&bytes[8], input.steering);
  Put16(&bytes[10], input.handbrake);
  Put16(&bytes[12], input.camera);
  bytes[14] = input.throttle_rate;
  bytes[15] = input.brake_rate;
  bytes[16] = input.steering_rate;
  bytes[17] = input.kind;
  bytes[18] = uint8_t(kGearSaid + std::clamp<int>(car->gear, -1, 15));
  bytes[19] = car->nitrous_on != 0 ? kNitrousOn : 0;
  return bytes;
}

void OpponentInput::Apply(const net::CarUpdate* update, double stepped,
                          schema::CarInputData& input, schema::VehicleData* car) {
  if (!update) {
    const uint8_t kind = input.kind;  // how its steering is read stays
    input = {};
    input.kind = kind;
    return;
  }
  const std::array<uint8_t, 20>& bytes = update->input;
  input.flags = (uint32_t(Get16(&bytes[0])) << 16 | Get16(&bytes[2])) &
                ~(kShiftUp | kShiftDown | kNitrous);
  input.throttle = Get16(&bytes[4]);
  input.brake = Get16(&bytes[6]);
  input.steering = Get16(&bytes[8]);
  input.handbrake = Get16(&bytes[10]);
  input.camera = Get16(&bytes[12]);
  input.throttle_rate = bytes[14];
  input.brake_rate = bytes[15];
  input.steering_rate = bytes[16];
  input.kind = std::min<uint8_t>(bytes[17], 3);
  const int gear = bytes[18];
  const uint8_t states = bytes[19];
  if (gear < kGearSaid - 1 || gear > kGearSaid + 15) {
    return;
  }
  MatchGear(gear - kGearSaid, stepped, input, car);
  if (((states & kNitrousOn) != 0) != (car->nitrous_on != 0)) {
    input.flags |= kNitrous;
  }
}

void OpponentInput::MatchGear(int gear, double stepped, schema::CarInputData& input,
                              schema::VehicleData* car) {
  const int highest = int(cp::HCarData(car->car_data)->gear_count);  // the forward gears
  if (car->gear == gear || highest < 1 || gear > highest) {
    wrong_gear_ = 0;
    return;
  }
  wrong_gear_ += stepped;
  if (wrong_gear_ > kGearWait) {
    wrong_gear_ = 0;
    car->gear = gear;
    car->gear_previous = gear;
    car->shift_timer = 0;
    car->clutch = 1;
    cp::VehicleSetGearValues(car);
    return;
  }
  // The car's own shift, with its sound and its time without power. The
  // automatic's record has no such presses: it shifts by its own speed.
  if (car->automatic == 0 && car->gear > 0 && gear > 0 && !(car->shift_timer > 0)) {
    input.flags |= gear > car->gear ? kShiftUp : kShiftDown;
  }
}

}  // namespace multiplayer::race
