// The rigid body's updates and setters (docs/functions/car-physics.md):
// see car_physics.h.
//
// A body in host memory (all of them in play: Vehicle::SetUpPhysics makes
// them with schema::RigidBody::New) goes the host way (the host-order plan's
// wave A2 and its last pass): its vectors and matrices read in place
// (host_body.h's BodyVector and BodyMatrix, every one in the host's order),
// the original's stack temporaries host locals, through the vector library's
// and the matrix math's host-order overloads, the same steps in the same
// order. The frames the callers pass aren't written on that way (nothing
// reads them after: each function reads only the slots it wrote). A body in
// guest memory, or an argument inside the body where the original's order
// of loads and stores could matter, goes the address way, as before.

#include "car_physics/car_physics.h"

#include "car_physics/float_ops.h"
#include "car_physics/host_body.h"

#include "base/log.h"
#include "matrix_math/matrix_math.h"
#include "memory/host_copy.h"
#include "schema/car_physics.h"
#include "vehicle_accessors/vectors.h"
#include "vehicle_accessors/vehicle_accessors.h"

#include <bit>
#include <cstring>

namespace car_physics {

using namespace ops;
namespace vl = vector_library;
namespace mm = matrix_math;
namespace va = vehicle_accessors;

namespace {

using Data = schema::RigidBodyData;
using vl::Mat4;
using vl::Vector;

// FrictionImpulse's minimum, the image's .rdata float at 0x8200222C (0.01;
// .rdata, 0x82000600 to 0x82077400, which nothing writes) as a host value
// with the same bits. 1.0 and 0.0 are float_ops.h's kOneFloat and
// kZeroFloat.
constexpr float kFrictionMinimum = std::bit_cast<float>(0x3C23D70Au);

// The body's host struct, or nullptr for a body in guest memory.
Data* Host(uint32_t body) {
  return schema::RigidBody(body).direct();
}

// Whether `address` is outside the body's 528 bytes (an argument that can't
// be one of its fields).
bool Apart(uint32_t address, uint32_t body) {
  return address - body >= schema::RigidBody::kSize;
}

// The "native running" lines, one site each for both ways.
void RunUpdateOrigin() { ITC_NATIVE_RUNNING("sub_820B6E70 RigidBody::UpdateOrigin"); }
void RunUpdateVelocity() { ITC_NATIVE_RUNNING("sub_820B70C8 RigidBody::UpdateVelocity"); }
void RunUpdateAngularVelocity() {
  ITC_NATIVE_RUNNING("sub_820B7478 RigidBody::UpdateAngularVelocity");
}
void RunUpdateOrientation() { ITC_NATIVE_RUNNING("sub_820B6F38 RigidBody::UpdateOrientation"); }
void RunSetOrientation() { ITC_NATIVE_RUNNING("sub_820B71E8 RigidBody::SetOrientation"); }
void RunContactImpulse() { ITC_NATIVE_RUNNING("sub_820B6C78 RigidBody::ContactImpulse"); }
void RunSetCenterOfMassPosition() {
  ITC_NATIVE_RUNNING("sub_820B71B0 RigidBody::SetCenterOfMassPosition");
}
void RunSetVelocity() { ITC_NATIVE_RUNNING("sub_820B7238 RigidBody::SetVelocity"); }
void RunSetAngularVelocity() {
  ITC_NATIVE_RUNNING("sub_820B7500 RigidBody::SetAngularVelocity");
}

// --- The host way ---

// UpdateOrigin: +16 = +224's fourth row, w 0.0; +208 = +16 - +192 rotated
// by +224; +288's fourth row = +208, w 1.0.
void UpdateOriginHost(Data* d) {
  RunUpdateOrigin();
  const Mat4& orientation = BodyMatrix(d, kBodyOrientationMatrix);
  Vector& center = BodyVector(d, kBodyCenterOfMass);
  center = {orientation.r[3].x, orientation.r[3].y, orientation.r[3].z, kZeroFloat};
  Vector rotated;
  vl::MatrixRotate(rotated, orientation, BodyVector(d, kBodyCenterOfMassOffset));
  Vector origin;
  vl::Vec3Difference(origin, center, rotated);
  BodyVector(d, kBodyOrigin) = origin;
  BodyMatrix(d, kBodyMatrix).r[3] = {origin.x, origin.y, origin.z, kOneFloat};
}

// UpdateVelocity: returns what the original leaves in r3.
uint32_t UpdateVelocityHost(Data* d, uint32_t body) {
  RunUpdateVelocity();
  Vector& velocity = BodyVector(d, kBodyVelocity);
  // +32 = the momentum x the inverse mass.
  Vector scaled;
  vl::Vec4Scaled(scaled, BodyVector(d, kBodyMomentum), double(d->inverse_mass));
  velocity = scaled;
  const double speed = double(vl::Vec3Length(velocity));
  d->speed = float(speed);
  // +144 = the direction, (1, 0, 0, 0) when still.
  Vector direction;
  if (speed == double(kZeroFloat)) {
    direction = {kOneFloat, kZeroFloat, kZeroFloat, kZeroFloat};
  } else {
    vl::Vec4Scaled(direction, velocity, Fdivs(double(kOneFloat), speed));
  }
  BodyVector(d, kBodyVelocityDirection) = direction;
  // Above the speed cap: the velocity and momentum scaled down to it.
  const double cap = double(d->speed_cap);
  if (!(double(d->speed) > cap)) {
    return body + kBodyVelocityDirection;
  }
  vl::Vec4ScaledFrom(scaled, BodyVector(d, kBodyVelocityDirection), cap);
  velocity = scaled;
  vl::Vec4Scaled(scaled, velocity, double(d->mass));
  BodyVector(d, kBodyMomentum) = scaled;
  d->speed = d->speed_cap;
  return body + kBodyMomentum;
}

double UpdateAngularVelocityHost(Data* d) {
  RunUpdateAngularVelocity();
  Vector rotated;
  vl::MatrixRotate(rotated, BodyMatrix(d, kBodyWorldInverseInertia),
                   BodyVector(d, kBodyAngularMomentum));
  Vector& spin_vector = BodyVector(d, kBodyAngularVelocity);
  vl::Vec4Copy(spin_vector, rotated);
  const double spin2 = double(vl::Vec3Dot(spin_vector, spin_vector));
  const double cap = double(d->spin_cap);
  if (!(spin2 > Fmuls(cap, cap))) {
    return spin2;
  }
  const double spin = double(vl::Sqrtf(spin2));
  const double scale = Fdivs(double(d->spin_cap), spin);
  Vector momentum = BodyVector(d, kBodyAngularMomentum);
  vl::Vec4ScaleBy(momentum, scale);
  BodyVector(d, kBodyAngularMomentum) = momentum;
  vl::Vec4ScaleBy(spin_vector, scale);
  return scale;
}

// UpdateOrientation: +224's turn from the quaternion, copied into +288's
// first three rows; +416 = R^T (diag(+368) R), R +224's turn with the
// fourth row and column the identity's.
void UpdateOrientationHost(Data* d) {
  RunUpdateOrientation();
  Mat4& orientation = BodyMatrix(d, kBodyOrientationMatrix);
  mm::FromQuaternion(orientation, BodyVector(d, kBodyOrientation));
  Mat4& matrix = BodyMatrix(d, kBodyMatrix);
  matrix.r[0] = orientation.r[0];
  matrix.r[1] = orientation.r[1];
  matrix.r[2] = orientation.r[2];
  const float m00 = orientation.r[0].x, m01 = orientation.r[0].y, m02 = orientation.r[0].z;
  const float m10 = orientation.r[1].x, m11 = orientation.r[1].y, m12 = orientation.r[1].z;
  const float m20 = orientation.r[2].x, m21 = orientation.r[2].y, m22 = orientation.r[2].z;
  const Vector& inverse = BodyVector(d, kBodyInverseInertia);
  const float z = kZeroFloat, one = kOneFloat;
  const Mat4 r = {{{m00, m01, m02, z}, {m10, m11, m12, z}, {m20, m21, m22, z}, {z, z, z, one}}};
  const Mat4 diagonal = {
      {{inverse.x, z, z, z}, {z, inverse.y, z, z}, {z, z, inverse.z, z}, {z, z, z, one}}};
  const Mat4 r_t = {{{m00, m10, m20, z}, {m01, m11, m21, z}, {m02, m12, m22, z}, {z, z, z, one}}};
  Mat4& world = BodyMatrix(d, kBodyWorldInverseInertia);
  mm::MultiplyReversed(world, r, diagonal);
  mm::MultiplyReversed(world, world, r_t);
}

// SetOrientation with the quaternion held on the host.
void SetOrientationHost(Data* d, const Vector& quaternion) {
  RunSetOrientation();
  Vector& orientation = BodyVector(d, kBodyOrientation);
  orientation = quaternion;
  mm::QuaternionNormalizeSelf(orientation);
  UpdateOrientationHost(d);
  UpdateOriginHost(d);
}

// ContactImpulse's value with the normal held on the host; `*separating`
// set where it returns at once (the point's velocity along the normal
// below 0.0).
double ContactImpulseHost(Data* d, uint32_t body, uint32_t point, const Vector& normal,
                          bool* separating) {
  Vector velocity;
  va::RigidBodyPointVelocity(velocity, body, point);
  const double vn = Fneg(double(vl::Vec3DotOf(velocity, normal)));
  const double zero = double(kZeroFloat);
  if (vn < zero) {
    *separating = true;
    return zero;
  }
  *separating = false;
  Vector r;
  vl::Vec3Difference(r, vl::LoadVector(point), BodyVector(d, kBodyCenterOfMass));
  Vector cross;
  vl::Vec3Cross(cross, r, normal);
  Vector rotated;
  vl::MatrixRotate(rotated, BodyMatrix(d, kBodyWorldInverseInertia), cross);
  vl::Vec4Copy(cross, rotated);
  Vector term;
  vl::Vec3Cross(term, cross, r);
  const double angular = double(vl::Vec3DotOf(term, normal));
  const double inverse_mass = double(d->inverse_mass);
  const double sum = Fadds(inverse_mass, angular);
  const double k = Fdivs(double(kOneFloat), sum);
  d->effective_mass = float(k);
  return Fmuls(k, vn);
}

// ContactImpulseWith's angular term for one body, (I^-1 (r x n)) x r, r =
// point - its center of mass.
Vector AngularTerm(const Data* d, const Vector& point, const Vector& normal) {
  Vector r;
  vl::Vec3Difference(r, point, BodyVector(d, kBodyCenterOfMass));
  Vector temporary;
  vl::Vec3Cross(temporary, r, normal);
  Vector term;
  vl::Vec4Copy(term, temporary);
  vl::MatrixRotate(temporary, BodyMatrix(d, kBodyWorldInverseInertia), term);
  vl::Vec4Copy(term, temporary);
  vl::Vec3Cross(temporary, term, r);
  vl::Vec4Copy(term, temporary);
  return term;
}

}  // namespace

void RigidBodyUpdateOrigin(uint32_t body, uint32_t frame) {
  if (Data* d = Host(body)) {
    UpdateOriginHost(d);
    return;
  }
  RunUpdateOrigin();
  const uint32_t f = frame;
  const BodyWords words(body);
  // +16 = the fourth row of +224, w 0.0.
  StoreBits(f + 92, kZeroBits);
  guest::StoreU32(f + 80, words.Load(kBodyOrientationMatrix + 48));
  guest::StoreU32(f + 84, words.Load(kBodyOrientationMatrix + 52));
  guest::StoreU32(f + 88, words.Load(kBodyOrientationMatrix + 56));
  words.CopyIn(kBodyCenterOfMass, f + 80);
  // +208 = +16 - +192 rotated by +224.
  vl::MatrixRotate(f + 112, schema::RigidBody(body).orientation_matrix_address(), schema::RigidBody(body).center_of_mass_offset_address());
  vl::Vec3Difference(f + 128, schema::RigidBody(body).center_of_mass_address(), f + 112);
  words.CopyIn(kBodyOrigin, f + 128);
  // The body matrix's fourth row = +208, w 1.0.
  StoreBits(f + 108, kOneBits);
  guest::StoreU32(f + 96, words.Load(kBodyOrigin));
  guest::StoreU32(f + 100, words.Load(kBodyOrigin + 4));
  guest::StoreU32(f + 104, words.Load(kBodyOrigin + 8));
  words.CopyIn(kBodyMatrix + 48, f + 96);
}

uint32_t RigidBodyUpdateVelocity(uint32_t body, uint32_t frame) {
  if (Data* d = Host(body)) {
    return UpdateVelocityHost(d, body);
  }
  RunUpdateVelocity();
  const uint32_t f = frame;
  const BodyWords words(body);
  // +32 = the momentum x the inverse mass.
  vl::Vec4Scaled(f + 96, schema::RigidBody(body).momentum_address(), double(schema::RigidBody(body).inverse_mass()));
  words.CopyIn(kBodyVelocity, f + 96);
  const double speed = double(vl::Vec3Length(schema::RigidBody(body).velocity_address()));
  schema::RigidBody(body).set_speed(float(speed));
  // +144 = the direction, (1, 0, 0, 0) when still.
  uint32_t direction;
  if (speed == kZeroValue) {
    StoreBits(f + 80, kOneBits);
    StoreBits(f + 84, kZeroBits);
    StoreBits(f + 88, kZeroBits);
    StoreBits(f + 92, kZeroBits);
    direction = f + 80;
  } else {
    const double one = kOneValue;
    vl::Vec4Scaled(f + 96, schema::RigidBody(body).velocity_address(), Fdivs(one, speed));
    direction = f + 96;
  }
  words.CopyIn(kBodyVelocityDirection, direction);
  // Above the speed cap: the velocity and momentum scaled down to it.
  const double cap = double(schema::RigidBody(body).speed_cap());
  if (!(double(schema::RigidBody(body).speed()) > cap)) {
    return schema::RigidBody(body).velocity_direction_address();
  }
  vl::Vec4ScaledFrom(f + 96, schema::RigidBody(body).velocity_direction_address(), cap);
  words.CopyIn(kBodyVelocity, f + 96);
  vl::Vec4Scaled(f + 96, schema::RigidBody(body).velocity_address(), double(schema::RigidBody(body).mass()));
  words.CopyIn(kBodyMomentum, f + 96);
  schema::RigidBody(body).set_speed_bits(schema::RigidBody(body).speed_cap_bits());
  return schema::RigidBody(body).momentum_address();
}

double RigidBodyUpdateAngularVelocity(uint32_t body, uint32_t frame) {
  if (Data* d = Host(body)) {
    return UpdateAngularVelocityHost(d);
  }
  RunUpdateAngularVelocity();
  const uint32_t f = frame;
  vl::MatrixRotate(f + 80, schema::RigidBody(body).world_inverse_inertia_address(), schema::RigidBody(body).angular_momentum_address());
  vl::Vec4Copy(schema::RigidBody(body).angular_velocity_address(), f + 80);
  const double spin2 = double(vl::Vec3Dot(schema::RigidBody(body).angular_velocity_address(), schema::RigidBody(body).angular_velocity_address()));
  const double cap = double(schema::RigidBody(body).spin_cap());
  if (!(spin2 > Fmuls(cap, cap))) {
    return spin2;
  }
  const double spin = double(vl::Sqrtf(spin2));
  const double scale = Fdivs(double(schema::RigidBody(body).spin_cap()), spin);
  vl::Vec4ScaleBy(schema::RigidBody(body).angular_momentum_address(), scale);
  vl::Vec4ScaleBy(schema::RigidBody(body).angular_velocity_address(), scale);
  return scale;
}

void RigidBodyUpdateOrientation(uint32_t body, uint32_t frame) {
  if (Data* d = Host(body)) {
    UpdateOrientationHost(d);
    return;
  }
  RunUpdateOrientation();
  const uint32_t f = frame;
  const BodyWords words(body);
  // Three matrices on the stack: R at f + 80, the inertia's diagonal at
  // f + 144, R^T at f + 208.
  mm::SetIdentity(f + 80);
  mm::SetIdentity(f + 208);
  mm::SetIdentity(f + 144);
  mm::FromQuaternion(schema::RigidBody(body).orientation_matrix_address(), schema::RigidBody(body).orientation_address());
  words.CopyWithin(kBodyMatrix, kBodyOrientationMatrix);
  words.CopyWithin(kBodyMatrix + 16, kBodyOrientationMatrix + 16);
  words.CopyWithin(kBodyMatrix + 32, kBodyOrientationMatrix + 32);
  guest::StoreU32(f + 144, words.Load(kBodyInverseInertia));
  guest::StoreU32(f + 164, words.Load(kBodyInverseInertia + 4));
  const uint32_t m00 = words.Load(kBodyOrientationMatrix);
  const uint32_t m01 = words.Load(kBodyOrientationMatrix + 4);
  const uint32_t m02 = words.Load(kBodyOrientationMatrix + 8);
  const uint32_t m11 = words.Load(kBodyOrientationMatrix + 20);
  const uint32_t m12 = words.Load(kBodyOrientationMatrix + 24);
  const uint32_t m21 = words.Load(kBodyOrientationMatrix + 36);
  const uint32_t m22 = words.Load(kBodyOrientationMatrix + 40);
  const uint32_t i2 = words.Load(kBodyInverseInertia + 8);
  const uint32_t m10 = words.Load(kBodyOrientationMatrix + 16);
  const uint32_t m20 = words.Load(kBodyOrientationMatrix + 32);
  const uint32_t zero = kZeroBits;
  const uint32_t one = kOneBits;
  for (uint32_t at : {92u, 108u, 124u, 128u, 132u, 136u}) {
    guest::StoreU32(f + at, zero);
  }
  guest::StoreU32(f + 140, one);
  for (uint32_t at : {220u, 236u, 252u}) {
    guest::StoreU32(f + at, zero);
  }
  guest::StoreU32(f + 184, i2);
  for (uint32_t at : {256u, 260u, 264u}) {
    guest::StoreU32(f + at, zero);
  }
  guest::StoreU32(f + 268, one);
  for (uint32_t at : {148u, 152u, 156u, 160u, 168u, 172u, 176u, 180u, 188u, 192u, 196u, 200u}) {
    guest::StoreU32(f + at, zero);
  }
  guest::StoreU32(f + 204, one);
  // R's upper 3x3.
  guest::StoreU32(f + 80, m00);
  guest::StoreU32(f + 84, m01);
  guest::StoreU32(f + 88, m02);
  guest::StoreU32(f + 96, m10);
  guest::StoreU32(f + 100, m11);
  guest::StoreU32(f + 104, m12);
  guest::StoreU32(f + 112, m20);
  guest::StoreU32(f + 116, m21);
  guest::StoreU32(f + 120, m22);
  // R^T's.
  guest::StoreU32(f + 208, m00);
  guest::StoreU32(f + 212, m10);
  guest::StoreU32(f + 216, m20);
  guest::StoreU32(f + 224, m01);
  guest::StoreU32(f + 228, m11);
  guest::StoreU32(f + 232, m21);
  guest::StoreU32(f + 240, m02);
  guest::StoreU32(f + 244, m12);
  guest::StoreU32(f + 248, m22);
  // +416 = R^T (diag R).
  mm::MultiplyReversed(schema::RigidBody(body).world_inverse_inertia_address(), f + 80, f + 144);
  mm::MultiplyReversed(schema::RigidBody(body).world_inverse_inertia_address(), schema::RigidBody(body).world_inverse_inertia_address(), f + 208);
}

void RigidBodySetOrientation(uint32_t body, uint32_t quaternion, uint32_t frame) {
  Data* d = Host(body);
  if (d && Apart(quaternion, body)) {
    SetOrientationHost(d, vl::LoadVector(quaternion));
    return;
  }
  RunSetOrientation();
  // ld and std of the two doublewords, written in place in a host body.
  const BodyWords words(body);
  for (uint32_t at : {0u, 8u}) {
    const uint32_t hi = guest::LoadU32(quaternion + at);
    const uint32_t lo = guest::LoadU32(quaternion + at + 4);
    words.Store(kBodyOrientation + at, hi);
    words.Store(kBodyOrientation + 4 + at, lo);
  }
  mm::QuaternionNormalizeSelf(schema::RigidBody(body).orientation_address());
  RigidBodyUpdateOrientation(body, frame - 320);
  RigidBodyUpdateOrigin(body, frame - 176);
}

void RigidBodySetCenterOfMassPosition(uint32_t body, uint32_t point,
                                      uint32_t frame) {
  RunSetCenterOfMassPosition();
  Data* d = Host(body);
  if (d && Apart(point, body)) {
    vl::MatrixSetTranslation(BodyMatrix(d, kBodyOrientationMatrix), vl::LoadVector(point));
    UpdateOriginHost(d);
    return;
  }
  vl::MatrixSetTranslation(schema::RigidBody(body).orientation_matrix_address(), point);
  RigidBodyUpdateOrigin(body, frame - 176);
}

// SetOrientation and SetCenterOfMassPosition with the quaternion or the
// point held on the host (a caller's vector, not the body's own words). A
// body in guest memory (none in play reach these) gets the vector at
// `frame` + 80 (a slot the address way's steps don't use) and goes the
// address way.
void RigidBodySetOrientation(uint32_t body, const Vector& quaternion, uint32_t frame) {
  if (Data* d = Host(body)) {
    SetOrientationHost(d, quaternion);
    return;
  }
  vl::StoreVector(frame + 80, quaternion);
  RigidBodySetOrientation(body, frame + 80, frame);
}

void RigidBodySetCenterOfMassPosition(uint32_t body, const Vector& point, uint32_t frame) {
  if (Data* d = Host(body)) {
    RunSetCenterOfMassPosition();
    vl::MatrixSetTranslation(BodyMatrix(d, kBodyOrientationMatrix), point);
    UpdateOriginHost(d);
    return;
  }
  vl::StoreVector(frame + 80, point);
  RigidBodySetCenterOfMassPosition(body, frame + 80, frame);
}

void RigidBodySetPosition(uint32_t body, uint32_t position, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B6710 RigidBody::SetPosition");
  // Set-up (a vehicle placed): the address way for every body.
  const uint32_t f = frame;
  const uint32_t zero = kZeroBits;
  guest::StoreU32(f + 124, zero);
  vl::MatrixSetTranslation(schema::RigidBody(body).matrix_address(), position);
  // +208 = the body matrix's translation, w 0.0.
  CopyWord(schema::RigidBody(body).matrix_address() + 48, f + 80);
  CopyWord(schema::RigidBody(body).matrix_address() + 52, f + 84);
  const uint32_t z = guest::LoadU32(schema::RigidBody(body).matrix_address() + 56);
  guest::StoreU32(f + 92, zero);
  guest::StoreU32(f + 88, z);
  vl::Vec4Copy(schema::RigidBody(body).origin_address(), f + 80);
  // +224's fourth row = the position + the offset rotated by +224.
  vl::MatrixRotate(f + 128, schema::RigidBody(body).orientation_matrix_address(), schema::RigidBody(body).center_of_mass_offset_address());
  vl::Vec4Copy(f + 112, f + 128);
  vl::Vec3Sum(f + 128, position, f + 112);
  vl::MatrixSetTranslation(schema::RigidBody(body).orientation_matrix_address(), f + 128);
  // +16 = that, w 0.0.
  CopyWord(schema::RigidBody(body).orientation_matrix_address() + 48, f + 96);
  CopyWord(schema::RigidBody(body).orientation_matrix_address() + 52, f + 100);
  const uint32_t z2 = guest::LoadU32(schema::RigidBody(body).orientation_matrix_address() + 56);
  guest::StoreU32(f + 108, zero);
  guest::StoreU32(f + 104, z2);
  vl::Vec4Copy(schema::RigidBody(body).center_of_mass_address(), f + 96);
}

uint32_t RigidBodySetVelocity(uint32_t body, uint32_t velocity, uint32_t frame) {
  RunSetVelocity();
  if (Host(body)) {
    // The velocity read whole before the momentum is written, as the
    // original's scaled copy on its stack.
    return RigidBodySetVelocity(body, vl::LoadVector(velocity), frame);
  }
  vl::Vec4Scaled(frame + 80, velocity, double(schema::RigidBody(body).mass()));
  vl::Vec4Copy(schema::RigidBody(body).momentum_address(), frame + 80);
  return RigidBodyUpdateVelocity(body, frame - 160);
}

double RigidBodySetAngularVelocity(uint32_t body, uint32_t velocity,
                                   uint32_t frame) {
  RunSetAngularVelocity();
  if (Host(body)) {
    // The velocity read whole before the body is written (its only store
    // is the angular momentum's, last).
    return RigidBodySetAngularVelocity(body, vl::LoadVector(velocity), frame);
  }
  const uint32_t f = frame;
  const uint32_t zero = kZeroBits;
  guest::StoreU32(f + 92, zero);
  guest::StoreU32(f + 108, zero);
  // The velocity in the body's axes, times the inertia, back to the world.
  mm::InverseRotate(f + 112, schema::RigidBody(body).orientation_matrix_address(), velocity);
  vl::Vec4Copy(f + 80, f + 112);
  {
    const double i0 = Lfs(schema::RigidBody(body).inertia_address());
    const double v0 = Lfs(f + 80);
    Stfs(f + 96, Fmuls(i0, v0));
  }
  {
    const double i1 = Lfs(schema::RigidBody(body).inertia_address() + 4);
    const double v1 = Lfs(f + 84);
    Stfs(f + 100, Fmuls(i1, v1));
  }
  {
    const double i2 = Lfs(schema::RigidBody(body).inertia_address() + 8);
    const double v2 = Lfs(f + 88);
    Stfs(f + 104, Fmuls(i2, v2));
  }
  vl::MatrixRotate(f + 112, schema::RigidBody(body).orientation_matrix_address(), f + 96);
  vl::Vec4Copy(schema::RigidBody(body).angular_momentum_address(), f + 112);
  return RigidBodyUpdateAngularVelocity(body, f - 144);
}

// SetVelocity and SetAngularVelocity with the velocity held on the host
// (the callers' host vectors, never the body's own words). A body in guest
// memory (none in play reach these) gets the vector in a slot of `frame` the
// address way's steps don't use (+96 of 112 bytes, +128 of 160) and goes
// the address way.
uint32_t RigidBodySetVelocity(uint32_t body, const Vector& velocity, uint32_t frame) {
  if (Data* d = Host(body)) {
    RunSetVelocity();
    Vector scaled;
    vl::Vec4Scaled(scaled, velocity, double(d->mass));
    vl::Vec4Copy(BodyVector(d, kBodyMomentum), scaled);
    return UpdateVelocityHost(d, body);
  }
  vl::StoreVector(frame + 96, velocity);
  return RigidBodySetVelocity(body, frame + 96, frame);
}

double RigidBodySetAngularVelocity(uint32_t body, const Vector& velocity, uint32_t frame) {
  if (Data* d = Host(body)) {
    RunSetAngularVelocity();
    const Mat4& orientation = BodyMatrix(d, kBodyOrientationMatrix);
    Vector local;
    mm::InverseRotate(local, orientation, velocity);
    Vector axes;
    vl::Vec4Copy(axes, local);
    const Vector inertia = BodyVector(d, kBodyInertia);
    const Vector scaled = {float(Fmuls(double(inertia.x), double(axes.x))),
                           float(Fmuls(double(inertia.y), double(axes.y))),
                           float(Fmuls(double(inertia.z), double(axes.z))), kZeroFloat};
    Vector world;
    vl::MatrixRotate(world, orientation, scaled);
    vl::RunningVec4Copy();
    BodyVector(d, kBodyAngularMomentum) = world;
    return UpdateAngularVelocityHost(d);
  }
  vl::StoreVector(frame + 128, velocity);
  return RigidBodySetAngularVelocity(body, frame + 128, frame);
}

void RigidBodySetInertia(uint32_t body, uint32_t inertia, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B7280 RigidBody::SetInertia");
  CopyWord(schema::PhysicsVector(inertia).x_address(), schema::RigidBody(body).inertia_address());
  CopyWord(schema::PhysicsVector(inertia).y_address(), schema::RigidBody(body).inertia_address() + 4);
  CopyWord(schema::PhysicsVector(inertia).z_address(), schema::RigidBody(body).inertia_address() + 8);
  const double one = kOneValue;
  const double x = Lfs(schema::RigidBody(body).inertia_address());
  const double y = Lfs(schema::RigidBody(body).inertia_address() + 4);
  const double rx = Fdivs(one, x);
  const double z = Lfs(schema::RigidBody(body).inertia_address() + 8);
  const double ry = Fdivs(one, y);
  const double rz = Fdivs(one, z);
  Stfs(schema::RigidBody(body).inverse_inertia_address(), rx);
  Stfs(schema::RigidBody(body).inverse_inertia_address() + 4, ry);
  Stfs(schema::RigidBody(body).inverse_inertia_address() + 8, rz);
  RigidBodyUpdateOrientation(body, frame);
}

uint32_t RigidBodyApplyImpulses(uint32_t body, double dt, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B75B8 RigidBody::ApplyImpulses");
  if (schema::RigidBody(body).fixed() != 0) {
    return body;
  }
  if (Data* d = Host(body)) {
    Vector scaled;
    vl::Vec4Scaled(scaled, BodyVector(d, kBodyTorque), dt);
    Vector momentum = BodyVector(d, kBodyAngularMomentum);
    vl::Vec3AddTo(momentum, scaled);
    BodyVector(d, kBodyAngularMomentum) = momentum;
    vl::RunningVec4Copy();
    BodyVector(d, kBodyTorque) = vl::LoadVector(kZeroVector);
    UpdateAngularVelocityHost(d);
    vl::Vec4Scaled(scaled, BodyVector(d, kBodyForce), dt);
    vl::Vec3AddTo(BodyVector(d, kBodyMomentum), scaled);
    BodyVector(d, kBodyForce) = vl::LoadVector(kZeroVector);
    return UpdateVelocityHost(d, body);
  }
  const uint32_t f = frame;
  vl::Vec4Scaled(f + 80, schema::RigidBody(body).torque_address(), dt);
  vl::Vec3AddTo(schema::RigidBody(body).angular_momentum_address(), f + 80);
  vl::Vec4Copy(schema::RigidBody(body).torque_address(), kZeroVector);
  RigidBodyUpdateAngularVelocity(body, f - 144);
  vl::Vec4Scaled(f + 80, schema::RigidBody(body).force_address(), dt);
  vl::Vec3AddTo(schema::RigidBody(body).momentum_address(), f + 80);
  vl::Vec4Copy(schema::RigidBody(body).force_address(), kZeroVector);
  return RigidBodyUpdateVelocity(body, f - 160);
}

uint32_t RigidBodyIntegrate(uint32_t body, double dt, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B7658 RigidBody::Integrate");
  if (schema::RigidBody(body).fixed() != 0) {
    return body;
  }
  if (Data* d = Host(body)) {
    const double zero = double(kZeroFloat);
    const double one = double(kOneFloat);
    // The torque into the angular momentum, damped.
    Vector scaled;
    vl::Vec4Scaled(scaled, BodyVector(d, kBodyTorque), dt);
    Vector momentum = BodyVector(d, kBodyAngularMomentum);
    vl::Vec3AddTo(momentum, scaled);
    const double angular_damping = double(d->angular_damping);
    if (angular_damping > zero) {
      vl::Vec4ScaleBy(momentum, Fnmsubs(angular_damping, dt, one));
    }
    BodyVector(d, kBodyAngularMomentum) = momentum;
    vl::RunningVec4Copy();
    BodyVector(d, kBodyTorque) = vl::LoadVector(kZeroVector);
    UpdateAngularVelocityHost(d);
    // The orientation turned by the spin over dt.
    const Vector& spin_vector = BodyVector(d, kBodyAngularVelocity);
    const double spin = double(vl::Vec3Length(spin_vector));
    if (spin > zero) {
      Vector axis;
      vl::Vec4Scaled(axis, spin_vector, Fdivs(one, spin));
      Vector turn;
      mm::QuaternionFromAxisAngle(turn, axis, Fmuls(spin, dt));
      Vector turned;
      mm::QuaternionMultiply(turned, turn, BodyVector(d, kBodyOrientation));
      SetOrientationHost(d, turned);
      UpdateOrientationHost(d);
    }
    // Gravity into the force, the force into the momentum, damped. (The
    // force's sum isn't stored: the force is zeroed below, and nothing reads
    // it between.)
    Vector force = BodyVector(d, kBodyForce);
    vl::Vec3AddTo(force, BodyVector(d, kBodyWeight));
    vl::Vec4Scaled(scaled, force, dt);
    Vector& linear = BodyVector(d, kBodyMomentum);
    vl::Vec3AddTo(linear, scaled);
    const double damping = double(d->linear_damping);
    if (damping > zero) {
      vl::Vec4ScaleBy(linear, Fnmsubs(damping, dt, one));
    }
    BodyVector(d, kBodyForce) = vl::LoadVector(kZeroVector);
    UpdateVelocityHost(d, body);
    // The center of mass moved by the velocity.
    vl::Vec4Scaled(scaled, BodyVector(d, kBodyVelocity), dt);
    vl::Vec3AddTo(BodyMatrix(d, kBodyOrientationMatrix).r[3], scaled);
    UpdateOriginHost(d);
    return body + kBodyMatrix + 48;
  }
  const uint32_t f = frame;
  // The torque into the angular momentum, damped.
  vl::Vec4Scaled(f + 80, schema::RigidBody(body).torque_address(), dt);
  vl::Vec3AddTo(schema::RigidBody(body).angular_momentum_address(), f + 80);
  const double angular_damping = double(schema::RigidBody(body).angular_damping());
  const double zero = kZeroValue;
  const double one = kOneValue;
  if (angular_damping > zero) {
    vl::Vec4ScaleBy(schema::RigidBody(body).angular_momentum_address(), Fnmsubs(angular_damping, dt, one));
  }
  vl::Vec4Copy(schema::RigidBody(body).torque_address(), kZeroVector);
  RigidBodyUpdateAngularVelocity(body, f - 144);
  // The orientation turned by the spin over dt.
  const double spin = double(vl::Vec3Length(schema::RigidBody(body).angular_velocity_address()));
  if (spin > zero) {
    vl::Vec4Scaled(f + 80, schema::RigidBody(body).angular_velocity_address(), Fdivs(one, spin));
    mm::QuaternionFromAxisAngle(f + 96, f + 80, Fmuls(spin, dt), f - 32);
    mm::QuaternionMultiply(f + 112, f + 96, schema::RigidBody(body).orientation_address());
    RigidBodySetOrientation(body, f + 112, f - 96);
    RigidBodyUpdateOrientation(body, f - 320);
  }
  // Gravity into the force, the force into the momentum, damped.
  vl::Vec3AddTo(schema::RigidBody(body).force_address(), schema::RigidBody(body).weight_address());
  vl::Vec4Scaled(f + 112, schema::RigidBody(body).force_address(), dt);
  vl::Vec3AddTo(schema::RigidBody(body).momentum_address(), f + 112);
  const double damping = double(schema::RigidBody(body).linear_damping());
  if (damping > zero) {
    vl::Vec4ScaleBy(schema::RigidBody(body).momentum_address(), Fnmsubs(damping, dt, one));
  }
  vl::Vec4Copy(schema::RigidBody(body).force_address(), kZeroVector);
  RigidBodyUpdateVelocity(body, f - 160);
  // The center of mass moved by the velocity.
  vl::Vec4Scaled(f + 112, schema::RigidBody(body).velocity_address(), dt);
  vl::Vec3AddTo(schema::RigidBody(body).orientation_matrix_address() + 48, f + 112);
  RigidBodyUpdateOrigin(body, f - 176);
  return schema::RigidBody(body).matrix_address() + 48;
}

void RigidBodyReset(uint32_t body, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B77D0 RigidBody::Reset");
  // Set-up: the address way for every body (its callees take the host way
  // for a host body).
  const uint32_t f = frame;
  // memset (sub_825A71D0), as its adapter does it (a host body through its
  // handle, E5 step 4).
  if (!memory::FillWithHandles(body, 0, 528)) {
    guest::ForEachHostPart(body, 528, [](uint8_t* host, uint32_t, uint32_t bytes) {
      std::memset(host, 0, bytes);
    });
  }
  schema::RigidBody(body).set_fixed(uint8_t(0));
  // The image's .rdata words (bits): the caps at 0x82002A90 (FLT_MAX), the
  // gravity at 0x82002A8C (-9.8), the inertia at 0x82002A10 (0.4). The
  // identity quaternion is .data: read by address.
  constexpr uint32_t kCapBits = 0x7F7FFFFFu;
  constexpr uint32_t kGravityBits = 0xC11CCCCDu;
  constexpr uint32_t kInertiaBits = 0x3ECCCCCDu;
  constexpr uint32_t kIdentityQuaternion = 0x826381B0;
  const uint32_t cap = kCapBits;
  guest::StoreU32(schema::RigidBody(body).speed_cap_address(), cap);
  vl::Vec4Copy(schema::RigidBody(body).force_address(), kZeroVector);
  const uint32_t zero = kZeroBits;
  guest::StoreU32(schema::RigidBody(body).linear_damping_address(), zero);
  guest::StoreU32(schema::RigidBody(body).speed_address(), zero);
  vl::Vec4Copy(schema::RigidBody(body).momentum_address(), kZeroVector);
  va::RigidBodySetMass(body, kOneValue);
  guest::StoreU32(f + 80, zero);
  guest::StoreU32(f + 88, zero);
  guest::StoreU32(f + 92, zero);
  StoreBits(f + 84, kGravityBits);
  va::RigidBodySetGravity(body, f + 80);
  RigidBodySetVelocity(body, kZeroVector, f - 112);
  guest::StoreU32(schema::RigidBody(body).spin_cap_address(), cap);
  vl::Vec4Copy(schema::RigidBody(body).torque_address(), kZeroVector);
  guest::StoreU32(schema::RigidBody(body).angular_damping_address(), zero);
  vl::Vec4Copy(schema::RigidBody(body).center_of_mass_offset_address(), kZeroVector);
  vl::Vec4Copy(schema::RigidBody(body).angular_momentum_address(), kZeroVector);
  mm::SetIdentity(schema::RigidBody(body).orientation_matrix_address());
  guest::StoreU32(f + 108, zero);
  const uint32_t inertia = kInertiaBits;
  guest::StoreU32(f + 96, inertia);
  guest::StoreU32(f + 100, inertia);
  guest::StoreU32(f + 104, inertia);
  // SetInertia has no frame of its own: its tail call's is below this one.
  RigidBodySetInertia(body, f + 96, f - 320);
  RigidBodySetOrientation(body, kIdentityQuaternion, f - 96);
  va::RigidBodySetCenterOfMass(body, kZeroVector);
  vl::MatrixSetTranslation(schema::RigidBody(body).orientation_matrix_address(), kZeroVector);
  RigidBodyUpdateOrigin(body, f - 176);
  RigidBodySetAngularVelocity(body, kZeroVector, f - 160);
  schema::RigidBody(body).set_vehicle_matrix(uint32_t(0));
  schema::RigidBody(body).set_flags(uint32_t(0));
}

void RigidBodyConstruct(uint32_t body, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B7928 RigidBody::RigidBody");
  const uint32_t zero = kZeroBits;
  // The vectors' w words, in the original's order.
  const schema::RigidBody rb(body);
  guest::StoreU32(rb.center_of_mass_address() + 12, zero);
  guest::StoreU32(rb.velocity_address() + 12, zero);
  guest::StoreU32(rb.force_address() + 12, zero);
  guest::StoreU32(rb.angular_velocity_address() + 12, zero);
  guest::StoreU32(rb.torque_address() + 12, zero);
  guest::StoreU32(rb.velocity_direction_address() + 12, zero);
  guest::StoreU32(rb.momentum_address() + 12, zero);
  guest::StoreU32(rb.center_of_mass_offset_address() + 12, zero);
  guest::StoreU32(rb.origin_address() + 12, zero);
  guest::StoreU32(rb.inertia_address() + 12, zero);
  guest::StoreU32(rb.inverse_inertia_address() + 12, zero);
  guest::StoreU32(rb.angular_momentum_address() + 12, zero);
  guest::StoreU32(rb.gravity_address() + 12, zero);
  guest::StoreU32(rb.weight_address() + 12, zero);
  RigidBodyReset(body, frame - 176);
}

namespace {

// EffectiveMassAt's term for one axis: (r x e) scaled by the inverse
// inertia's diagonal at `cross` (the original's order of loads and
// multiplies: `first` puts the cross product's word first in x's).
void ScaleByInverseInertia(uint32_t body, uint32_t cross, bool first) {
  if (first) {
    const double x = Lfs(cross + 0);
    const double ix = Lfs(schema::RigidBody(body).inverse_inertia_address());
    const double sx = Fmuls(x, ix);
    const double y = Lfs(cross + 4);
    const double iy = Lfs(schema::RigidBody(body).inverse_inertia_address() + 4);
    const double sy = Fmuls(y, iy);
    Stfs(cross + 0, sx);
    Stfs(cross + 4, sy);
    const double z = Lfs(cross + 8);
    const double iz = Lfs(schema::RigidBody(body).inverse_inertia_address() + 8);
    Stfs(cross + 8, Fmuls(z, iz));
    return;
  }
  {
    const double x = Lfs(cross + 0);
    const double ix = Lfs(schema::RigidBody(body).inverse_inertia_address());
    Stfs(cross + 0, Fmuls(x, ix));
  }
  {
    const double y = Lfs(cross + 4);
    const double iy = Lfs(schema::RigidBody(body).inverse_inertia_address() + 4);
    Stfs(cross + 4, Fmuls(y, iy));
  }
  const double z = Lfs(cross + 8);
  const double iz = Lfs(schema::RigidBody(body).inverse_inertia_address() + 8);
  Stfs(cross + 8, Fmuls(z, iz));
}

}  // namespace

double RigidBodyEffectiveMassAt(uint32_t body, uint32_t out, uint32_t point,
                                uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B6A38 RigidBody::EffectiveMassAt");
  // Set-up (the car data's axles): the address way for every body.
  const uint32_t f = frame;
  // The world axes: x at f + 176, y at f + 128, z at f + 144.
  const uint32_t one = kOneBits;
  guest::StoreU32(f + 176, one);
  guest::StoreU32(f + 132, one);
  guest::StoreU32(f + 152, one);
  const uint32_t zero = kZeroBits;
  for (uint32_t at : {180u, 184u, 188u, 128u, 136u, 140u, 144u, 148u, 156u}) {
    guest::StoreU32(f + at, zero);
  }
  const double unit = kOneValue;
  // r = point - the center of mass, at f + 160.
  vl::Vec3Difference(f + 160, point, schema::RigidBody(body).center_of_mass_address());
  struct Axis {
    uint32_t axis, cross, scaled, sum, out;
  };
  // Each axis: the axis x the inverse mass, plus ((r x e) I^-1) x r, dotted
  // with e (the temporaries move between the original's slots).
  const Axis axes[] = {{f + 176, f + 96, f + 192, f + 208, out + 0},
                       {f + 128, f + 80, f + 208, f + 192, out + 4},
                       {f + 144, f + 112, f + 208, f + 192, out + 8}};
  double dot = 0.0;
  for (int i = 0; i < 3; i++) {
    const Axis& a = axes[i];
    vl::Vec4Scaled(a.scaled, a.axis, double(schema::RigidBody(body).inverse_mass()));
    vl::Vec3Cross(a.cross, f + 160, a.axis);
    ScaleByInverseInertia(body, a.cross, i == 0);
    vl::Vec3Cross(f + 224, a.cross, f + 160);
    vl::Vec4Copy(a.cross, f + 224);
    vl::Vec3Sum(a.sum, a.scaled, a.cross);
    dot = double(vl::Vec3DotOf(a.sum, a.axis));
    Stfs(a.out, Fdivs(unit, dot));
  }
  return dot;
}

double RigidBodyContactImpulse(uint32_t body, uint32_t point, uint32_t normal,
                               uint32_t frame, uint32_t* r3) {
  RunContactImpulse();
  const uint32_t f = frame;
  if (Data* d = Host(body)) {
    bool separating = false;
    const double impulse =
        ContactImpulseHost(d, body, point, vl::LoadVector(normal), &separating);
    if (r3) {
      *r3 = separating ? f + 112 : f + 128;
    }
    return impulse;
  }
  va::RigidBodyPointVelocity(f + 112, body, point);
  const double vn = Fneg(double(vl::Vec3DotOf(f + 112, normal)));
  const double zero = kZeroValue;
  if (vn < zero) {
    if (r3) {
      *r3 = f + 112;
    }
    return zero;
  }
  if (r3) {
    *r3 = f + 128;
  }
  vl::Vec3Difference(f + 96, point, schema::RigidBody(body).center_of_mass_address());
  vl::Vec3Cross(f + 80, f + 96, normal);
  vl::MatrixRotate(f + 144, schema::RigidBody(body).world_inverse_inertia_address(), f + 80);
  vl::Vec4Copy(f + 80, f + 144);
  vl::Vec3Cross(f + 128, f + 80, f + 96);
  const double angular = double(vl::Vec3DotOf(f + 128, normal));
  const double inverse_mass = double(schema::RigidBody(body).inverse_mass());
  const double sum = Fadds(inverse_mass, angular);
  const double one = kOneValue;
  const double k = Fdivs(one, sum);
  schema::RigidBody(body).set_effective_mass(float(k));
  return Fmuls(k, vn);
}

void RigidBodyFrictionImpulse(uint32_t out, uint32_t body, uint32_t point,
                              uint32_t normal, double f1, double f2, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B6D48 RigidBody::FrictionImpulse");
  const uint32_t f = frame;
  // ld and std of the zero vector's two doublewords.
  auto zero_out = [&] {
    for (uint32_t at : {0u, 8u}) {
      const uint32_t hi = guest::LoadU32(kZeroVector + at);
      const uint32_t lo = guest::LoadU32(kZeroVector + at + 4);
      guest::StoreU32(out + at, hi);
      guest::StoreU32(out + at + 4, lo);
    }
  };
  if (Data* d = Host(body)) {
    // `out` is written only at the end (or zeroed and left), after every
    // read of the point and the normal, as in the original.
    Vector velocity;
    va::RigidBodyPointVelocity(velocity, body, point);
    if (double(vl::Vec3Dot(velocity, velocity)) == double(kZeroFloat)) {
      zero_out();
      return;
    }
    // The velocity's part across the normal: n x (n x v).
    const Vector normal_vector = vl::LoadVector(normal);
    Vector across;
    vl::Vec3Cross(across, normal_vector, velocity);
    Vector twice;
    vl::Vec3Cross(twice, normal_vector, across);
    vl::Vec4Copy(across, twice);
    if (!(double(vl::Vec3Dot(across, across)) > double(kFrictionMinimum))) {
      zero_out();
      return;
    }
    vl::Vec3NormalizeSelf(across);
    double limit = Fmuls(f1, f2);
    RunContactImpulse();
    bool separating = false;
    const double impulse = ContactImpulseHost(d, body, point, across, &separating);
    if (limit > impulse) {
      limit = impulse;
    }
    Vector result;
    vl::Vec4Scaled(result, across, limit);
    vl::StoreVector(out, result);
    return;
  }
  va::RigidBodyPointVelocity(f + 96, body, point);
  if (double(vl::Vec3Dot(f + 96, f + 96)) == kZeroValue) {
    zero_out();
    return;
  }
  // The velocity's part across the normal: n x (n x v).
  vl::Vec3Cross(f + 80, normal, f + 96);
  vl::Vec3Cross(f + 112, normal, f + 80);
  vl::Vec4Copy(f + 80, f + 112);
  if (!(double(vl::Vec3Dot(f + 80, f + 80)) > double(kFrictionMinimum))) {
    zero_out();
    return;
  }
  vl::Vec3NormalizeSelf(f + 80);
  double limit = Fmuls(f1, f2);
  const double impulse = RigidBodyContactImpulse(body, point, f + 80, f - 208, nullptr);
  if (limit > impulse) {
    limit = impulse;
  }
  vl::Vec4Scaled(out, f + 80, limit);
}

bool RigidBodyContactImpulseWith(uint32_t a, uint32_t point, uint32_t normal,
                                 uint32_t b, uint32_t frame, double* f1, uint32_t* r3) {
  ITC_NATIVE_RUNNING("sub_820B72C8 RigidBody::ContactImpulseWith");
  const uint32_t f = frame;
  Data* da = Host(a);
  Data* db = Host(b);
  if (da && db) {
    // The bodies are written only at the end (a's effective mass), after
    // every read of the point and the normal.
    Vector velocity_a, velocity_b;
    va::RigidBodyPointVelocity(velocity_a, a, point);
    va::RigidBodyPointVelocity(velocity_b, b, point);
    Vector relative;
    vl::Vec3Difference(relative, velocity_a, velocity_b);
    const Vector normal_vector = vl::LoadVector(normal);
    const double vn = Fneg(double(vl::Vec3DotOf(relative, normal_vector)));
    const double zero = double(kZeroFloat);
    if (!(vn > zero)) {
      *f1 = zero;
      *r3 = f + 160;
      return true;
    }
    const Vector point_vector = vl::LoadVector(point);
    Vector term, term_b;
    if (da->fixed == 1 || db->fixed == 1) {
      // A fixed body's term isn't worked out: the original's +80 (a's) or
      // +96 (b's) keeps the words its frame held (read here from the guest
      // stack), their w 0.0 (+92 and +108, stored as the original does).
      const uint32_t zero_word = kZeroBits;
      auto leftover = [&](uint32_t at) {
        const Vector v = vl::LoadVector(at);
        return Vector{v.x, v.y, v.z, std::bit_cast<float>(zero_word)};
      };
      guest::StoreU32(f + 92, zero_word);
      term = da->fixed == 1 ? leftover(f + 80) : AngularTerm(da, point_vector, normal_vector);
      guest::StoreU32(f + 108, zero_word);
      term_b = db->fixed == 1 ? leftover(f + 96) : AngularTerm(db, point_vector, normal_vector);
    } else {
      term = AngularTerm(da, point_vector, normal_vector);
      term_b = AngularTerm(db, point_vector, normal_vector);
    }
    vl::Vec3AddTo(term, term_b);
    const double angular = double(vl::Vec3DotOf(term, normal_vector));
    const double masses = Fadds(double(db->inverse_mass), double(da->inverse_mass));
    const double sum = Fadds(masses, angular);
    const double k = Fdivs(double(kOneFloat), sum);
    da->effective_mass = float(k);
    *f1 = Fmuls(k, vn);
    *r3 = f + 80;
    return true;
  }
  va::RigidBodyPointVelocity(f + 144, a, point);
  va::RigidBodyPointVelocity(f + 128, b, point);
  vl::Vec3Difference(f + 160, f + 144, f + 128);
  const double vn = Fneg(double(vl::Vec3DotOf(f + 160, normal)));
  const double zero = kZeroValue;
  if (!(vn > zero)) {
    *f1 = zero;
    *r3 = f + 160;
    return true;
  }
  // Each body's angular term, (I^-1 (r x n)) x r: a's at f + 80, b's at
  // f + 96 (w 0.0 first); a fixed body's not worked out (the frame's words
  // as they were).
  const uint32_t zero_word = kZeroBits;
  guest::StoreU32(f + 92, zero_word);
  if (schema::RigidBody(a).fixed() != 1) {
    vl::Vec3Difference(f + 112, point, a + 16);
    vl::Vec3Cross(f + 192, f + 112, normal);
    vl::Vec4Copy(f + 80, f + 192);
    vl::MatrixRotate(f + 192, a + 416, f + 80);
    vl::Vec4Copy(f + 80, f + 192);
    vl::Vec3Cross(f + 192, f + 80, f + 112);
    vl::Vec4Copy(f + 80, f + 192);
  }
  guest::StoreU32(f + 108, zero_word);
  if (schema::RigidBody(b).fixed() != 1) {
    vl::Vec3Difference(f + 112, point, b + 16);
    vl::Vec3Cross(f + 192, f + 112, normal);
    vl::Vec4Copy(f + 96, f + 192);
    vl::MatrixRotate(f + 176, b + 416, f + 96);
    vl::Vec4Copy(f + 96, f + 176);
    vl::Vec3Cross(f + 192, f + 96, f + 112);
    vl::Vec4Copy(f + 96, f + 192);
  }
  vl::Vec3AddTo(f + 80, f + 96);
  const double angular = double(vl::Vec3DotOf(f + 80, normal));
  const double masses = Fadds(Lfs(b + 8), Lfs(a + 8));
  const double sum = Fadds(masses, angular);
  const double k = Fdivs(kOneValue, sum);
  Stfs(a + 512, k);
  *f1 = Fmuls(k, vn);
  *r3 = f + 80;
  return true;
}

}  // namespace car_physics
