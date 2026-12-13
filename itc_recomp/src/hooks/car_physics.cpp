// The car physics natively: adapters in front of src/car_physics/
// (docs/functions/car-physics.md). Each passes the original's stack frame
// (its r1 after the stwu) for the temporaries, and leaves r3 (and f1 where
// the original leaves a value there) as the original does: the physics step
// relies on callees leaving r3 as it was (sub_820B6498's row).

#include "guest.h"
#include "hooks/native_entry.h"
#include "lifted/originals.h"

#include "hooks/car_physics.h"

#include "base/flags.h"
#include "c_runtime/strings.h"
#include "car_physics/car_physics.h"
#include "car_physics/vehicle_host.h"
#include "hooks/heap.h"
#include "lifted/sdk.h"

ITC_FLAG_BOOL(native_car_physics, true, "ITC",
              "Run the car physics (docs/functions/car-physics.md: the rigid body, sub_820B6A38 "
              "to sub_820B7928; the vehicle's physics step's helpers, updates and controls, "
              "sub_820AFAE8 to sub_820B6430; the vehicle's state from its body and its "
              "copies, sub_820B13C8, sub_820B0A50, sub_820B0CC0; its reset, gearing and "
              "steering, sub_820B0EE8, sub_820B4AA8, sub_820B3D10, sub_820B5FD8 with "
              "sub_820B0668 and sub_820B3E98; the suspension, sub_820B6328, "
              "sub_820B5588, sub_820B0198; the drivetrain, sub_820B4778, sub_820B31D0; the gearbox, "
              "sub_820B6430, sub_820B4CF0; the collision world's objects, contacts and "
              "surfaces, sub_820B7AE8 to sub_820B7ED0, sub_820BAA78, sub_820BC1F8 to "
              "sub_820BC550; its pairs and reset, sub_820B94B0, sub_820B8A88, sub_820B85E8 with "
              "sub_820B8C20, sub_820BC068, sub_820BBC40, sub_820BBD30, sub_820B9448 with "
              "sub_820B8BA8, sub_820B8AF8, and the collision objects' groups, sub_820B7CC8, "
              "sub_820B7CF0, and their translation, sub_820B7B60; the vehicle's forces applied, sub_820B2CC0; the car data and the "
              "vehicle's constructor, sub_820AEF80 with sub_820AECB8, sub_820AEE98, "
              "sub_820AF018, sub_820AF1C0, sub_820B42C8; the car's settings and tuning, sub_820C05C8, sub_820C0D28; the car loader, sub_820C27E8; the vehicle's physics objects, sub_8259D5A8, sub_820B8798 (no adapter; the ground callback only), sub_820B7998, sub_820B9570 with sub_820B7A00, sub_820B0E70 (these two only while --native_heap routes the game's heap to the allocation layer), the ground probe sub_820B4420, sub_820AFE90, sub_820B62E8; the physics step, sub_820B6498; the physics' set-up and reset, sub_820B5670, sub_820B5B08, and the collision world's set-up, sub_820FF250 with sub_820B8D30 and sub_820B9198 (these only while --native_heap routes the game's heap to the allocation layer); the collision world's update, sub_820B92C8 with sub_820B87B0, sub_820B89F0, sub_820B8548, sub_820B81C8) natively instead of through the translated code "
              "(the same words, bit for bit; checked by --run_harnesses=car_physics)");

// Defines an adapter: `body` uses `ctx` and `base`. Flush-to-zero off for
// the work; VECTOR leaves it on after (the original's last step is the
// vector unit's).
#define ITC_CAR_PHYSICS(address, body)    \
  ITC_NATIVE_ENTRY(address, ITC_FLAG(native_car_physics)) { \
    ctx.fpscr.disableFlushMode();        \
    body;                                \
  }
#define ITC_CAR_PHYSICS_VECTOR(address, body) \
  ITC_NATIVE_ENTRY(address, ITC_FLAG(native_car_physics)) { \
    ctx.fpscr.disableFlushMode();            \
    body;                                    \
    ctx.fpscr.enableFlushMode();             \
  }

using namespace car_physics;

// --- The rigid body: r3 = the body ---

// RigidBody::RigidBody, Reset and SetInertia (sub_820B7928, sub_820B77D0,
// sub_820B7280), and Vehicle::Reset and SetUpGearing (sub_820B0EE8,
// sub_820B4AA8) have no adapters: their callers in play (the vehicle's
// physics set-up and reset, CarData::Derive) are native. Nor have
// CollisionObject::AddGroups and RemoveGroups (sub_820B7CC8, sub_820B7CF0).

// RigidBody::UpdateOrigin, UpdateVelocity, UpdateAngularVelocity and
// UpdateOrientation (sub_820B6E70, sub_820B70C8, sub_820B7478,
// sub_820B6F38) have no adapters: their callers in play are native.

// r4 = the quaternion; r3 comes back as +336 (UpdateOrigin's).
ITC_CAR_PHYSICS(820B71E8,
                RigidBodySetOrientation(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32 - 96);
                ctx.r3.u64 = ctx.r3.u32 + 336)
// RigidBody::SetCenterOfMassPosition (sub_820B71B0) has no adapter: its
// callers in play, Vehicle::Unflip and CollisionWorld::SolvePairs, are
// native.
// r4 = the position; r3 comes back as +16.
ITC_CAR_PHYSICS(820B6710, RigidBodySetPosition(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32 - 192);
                ctx.r3.u64 = ctx.r3.u32 + 16)
// r4 = the velocity.
ITC_CAR_PHYSICS(820B7238, ctx.r3.u64 = RigidBodySetVelocity(ctx.r3.u32, ctx.r4.u32,
                                                            ctx.r1.u32 - 112))
// r4 = the angular velocity; r3 comes back as +96.
ITC_CAR_PHYSICS(820B7500,
                ctx.f1.f64 = RigidBodySetAngularVelocity(ctx.r3.u32, ctx.r4.u32,
                                                         ctx.r1.u32 - 160);
                ctx.r3.u64 = ctx.r3.u32 + 96)
// RigidBody::ApplyImpulses (sub_820B75B8) has no adapter: its callers in
// play, CollisionObject::Respond and CollisionWorld::Update, are native.
// f1 = dt; r3 comes back as the body when it's fixed, else +336.
ITC_CAR_PHYSICS(820B7658, ctx.r3.u64 = RigidBodyIntegrate(ctx.r3.u32, ctx.f1.f64,
                                                          ctx.r1.u32 - 208))
// RigidBody::EffectiveMassAt (sub_820B6A38) has no adapter: its only
// caller, CarData::Derive, is native.
// RigidBody::ContactImpulse and FrictionImpulse (sub_820B6C78,
// sub_820B6D48) have no adapters: their caller in play,
// CollisionObject::Respond, is native.
// r3 = body a, r4 = the point, r5 = the normal, r6 = body b; f1 = the
// impulse (a fixed body's term from its stack's leftovers, as the
// original's).
ITC_NATIVE_ENTRY(820B72C8, ITC_FLAG(native_car_physics)) {
  ctx.fpscr.disableFlushMode();
  double f1 = 0.0;
  uint32_t r3 = 0;
  RigidBodyContactImpulseWith(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32,
                              ctx.r1.u32 - 272, &f1, &r3);
  ctx.f1.f64 = f1;
  ctx.r3.u64 = r3;
}

// --- The vehicle's physics step: r3 = the vehicle ---

// The step's helpers and updates called only from Vehicle::PhysicsStep
// (native) have no adapters: Vehicle::BeginStep, WheelLoads,
// AccumulateTireForces, RollingResistance, TurnWheels, BrakeTorques,
// AntiLock, SuspensionTorques, TractionControl, UpdateTireGrip,
// UpdateEngineTorque, UpdateBrakeHeat, UpdateBackfire, UpdateTireWear,
// UpdateSteering, UpdateTorqueSplit, UpdateTurbo, UpdateTireForces,
// UpdateAtRest, UpdateAero, ApplyForces, UpdateSuspension, UpdateDrivetrain,
// ShiftGears and Unflip (sub_820AFAE8, sub_820AFD30, sub_820B0908,
// sub_820B2748, sub_820AFDA8, sub_820B0838, sub_820B0718, sub_820AFBD8,
// sub_820B1790, sub_820B1FB8, sub_820B22D8, sub_820B35C8, sub_820B3788,
// sub_820B39C8, sub_820B18B8, sub_820B2100, sub_820B24A8, sub_820B3F80,
// sub_820B2808, sub_820B2A48, sub_820B2CC0, sub_820B6328, sub_820B4778,
// sub_820B6430, sub_820AFE90), and UpdateWheelAxes (sub_820B1B00, also from
// RefreshFromBody). The step runs UpdateSteering's and UpdateTorqueSplit's
// originals where they refuse; Vehicle::SurfaceValue to SurfaceValue16
// (sub_820B0508 to sub_820B0610), UpdateGearbox (sub_820B4CF0) and the
// pairs' HasPair, LinkPair, UnlinkPair, MovePair and AddPairs (sub_820B8C20,
// sub_820BC068, sub_820BBC40, sub_820BBD30, sub_820B94B0) likewise have
// none: their callers in play are native.

// f1 = x; f1 = the torque. The original passes the curve's index through
// its r1 - 16.
ITC_CAR_PHYSICS(820B00C8,
                ctx.f1.f64 = VehicleEngineTorque(HVehicle(ctx.r3.u32), ctx.f1.f64, ctx.r1.u32))
// Tire::MagicFormula (sub_820B09C8) has no adapter: its callers in play
// are native.
// Vehicle::SetGearValues, AxleReactionTorque and UpdateFreeAxle
// (sub_820B3C90, sub_820B3130, sub_820B3010) have no adapters: their
// callers in play are native.
// f1 = the value; f1 comes back clamped.
ITC_CAR_PHYSICS(820B3E08, ctx.f1.f64 = VehicleSetBrake(HVehicle(ctx.r3.u32), ctx.f1.f64))
ITC_CAR_PHYSICS(820B3E38, ctx.f1.f64 = VehicleSetHandbrake(HVehicle(ctx.r3.u32), ctx.f1.f64))
ITC_CAR_PHYSICS(820B3E68, ctx.f1.f64 = VehicleSetThrottle(HVehicle(ctx.r3.u32), ctx.f1.f64))
// r4 = the byte, f1 = time.
ITC_CAR_PHYSICS(820B0478,
                VehicleRampReverseThrottle(HVehicle(ctx.r3.u32), ctx.r4.u32, ctx.f1.f64))
ITC_CAR_PHYSICS(820B04C0, VehicleRampHandbrake(HVehicle(ctx.r3.u32), ctx.r4.u32, ctx.f1.f64))
// The digital brake's and throttle's ramps and the shift requests (the
// host-order plan's wave C: their lifted copies retired; only
// Vehicle::ApplyInput calls them, natively). r3 left as it is.
ITC_CAR_PHYSICS(820B03E0, VehicleRampBrake(HVehicle(ctx.r3.u32), ctx.r4.u32, ctx.f1.f64))
ITC_CAR_PHYSICS(820B0428, VehicleRampThrottle(HVehicle(ctx.r3.u32), ctx.r4.u32, ctx.f1.f64))
ITC_CAR_PHYSICS(820B0098, VehicleRequestShiftUp(HVehicle(ctx.r3.u32)))
ITC_CAR_PHYSICS(820B00A8, VehicleRequestShiftDown(HVehicle(ctx.r3.u32)))
ITC_CAR_PHYSICS(820B00B8, VehicleRequest2286(HVehicle(ctx.r3.u32)))
// f1 = the speed; f1 the share (r3 left as it is: a leaf; its stack word at
// r1 - 16 isn't written). No caller left but this table's.
ITC_CAR_PHYSICS(820B0340, ctx.f1.f64 = VehicleAxleTableShare(HVehicle(ctx.r3.u32), ctx.f1.f64))
// f1 = the value, r4 = the byte.
ITC_CAR_PHYSICS(820B3C20, VehicleSetValue2388(HVehicle(ctx.r3.u32), ctx.f1.f64, ctx.r4.u32))

// --- The physics step's updates ---

// r3 = out, r4 = the matrix; r3 comes back as out.
ITC_CAR_PHYSICS(820AFB78, MatrixCopyRows(ctx.r3.u32, ctx.r4.u32))
// r3 = out, r4 = the matrix, r5 = the vector; Matrix::Multiply leaves
// flush-to-zero on.
ITC_CAR_PHYSICS_VECTOR(820B0D68, MatrixMultiplyTranslation(ctx.r3.u32, ctx.r4.u32,
                                                           ctx.r5.u32, ctx.r1.u32 - 192))

// --- The vehicle's state from its body, its copies ---

// f1 comes back as 0.5 (the midpoints' scale), r3 as +2016.
ITC_CAR_PHYSICS(820B13C8,
                ctx.f1.f64 = VehicleSyncFromBody(HVehicle(ctx.r3.u32), ctx.r1.u32 - 368);
                ctx.r3.u64 = ctx.r3.u32 + 2016)
// r3 = out, r4 = the record; r3 comes back as out.
ITC_CAR_PHYSICS(820B0A50, WheelCopy(ctx.r3.u32, ctx.r4.u32))
ITC_CAR_PHYSICS(820B0CC0, WheelRecord2Copy(ctx.r3.u32, ctx.r4.u32))

// f1 = the input; f1 comes back as the second sin's.
ITC_CAR_PHYSICS(820B3D10, ctx.f1.f64 = VehicleSetSteering(HVehicle(ctx.r3.u32), ctx.f1.f64))
// SteerRecord::Fill and SteerRecord::Curve (sub_820B0668, sub_820B3E98) have
// no adapters: their caller in play, SteerTowards, is native.
// f1 = the target, f2 = dt, f3, r4 and r5 = the bytes; f1 comes back as the
// curve. Where tan would fail, the original. r3 isn't kept (tan's _ctrlfp
// leaves it; its caller sets it again).
ITC_NATIVE_ENTRY_ALWAYS(820B5FD8) {
  
  if (!ITC_FLAG(native_car_physics)) {
    lifted::original::c820B5FD8(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  double f1 = 0.0;
  if (!VehicleSteerTowards(HVehicle(ctx.r3.u32), ctx.f1.f64, ctx.f2.f64, ctx.f3.f64, ctx.r4.u32,
                           ctx.r5.u32, &f1)) {
    lifted::original::c820B5FD8(ctx);
    return;
  }
  ctx.f1.f64 = f1;
}
// sub_820B6170 (the name ours: Vehicle::SteerWheel, a steering wheel's
// steering): f1 = the target, f2 = dt, f3; the same steps as SteerTowards
// with neither byte set (the host-order plan's wave C: its lifted copy
// retired). Where tan would fail, SteerTowards' original with r4 = r5 = 0
// (the same work). f1 comes back as the curve; r3 isn't kept.
ITC_NATIVE_ENTRY(820B6170, ITC_FLAG(native_car_physics)) {
  ctx.fpscr.disableFlushMode();
  double f1 = 0.0;
  if (!VehicleSteerTowards(HVehicle(ctx.r3.u32), ctx.f1.f64, ctx.f2.f64, ctx.f3.f64, 0, 0, &f1)) {
    ctx.r4.u64 = 0;
    ctx.r5.u64 = 0;
    lifted::original::c820B5FD8(ctx);
    return;
  }
  ctx.f1.f64 = f1;
}

// --- The suspension ---

// Vehicle::UpdateWheelSuspension and SuspensionSpring (sub_820B5588,
// sub_820B0198) have no adapters: their callers in play are native.

// --- The drivetrain ---

// Vehicle::UpdateDrivenAxle (sub_820B31D0) has no adapter: its caller in
// play is native.

// --- The collision world ---

// r3 = the flags; f1 = the value.
// The getters CollisionSurface::A to D (sub_820BC1F8, sub_820BC240,
// sub_820BC288, sub_820BC2D0) have no adapters: their callers in play, the
// wrappers below, are native.
// Their wrappers CollisionSurface::OfA to OfD (sub_820BC540, sub_820BC548,
// sub_820BC530, sub_820BC538) have no adapters either: their caller in
// play, CollisionObject::Respond, is native.
// The surface setters A to D (sub_820BC318, sub_820BC360, sub_820BC3A8,
// sub_820BC3F0), CollisionWorld::ResetSurfaces (sub_820BC550, with
// CollisionSurfaces::Reset, sub_820BC438) and CollisionObject::CollisionObject
// (sub_820B7AE8, with CollisionShape::Init, sub_820BAA78) have no adapters:
// their callers in play, CollisionWorld::Setup and Create, are native.
// r4 = the point, r5 = the force; r3 comes back as +176.
ITC_CAR_PHYSICS(820B7DF8, ctx.r3.u64 = CollisionObjectAccumulateForce(ctx.r3.u32,
                                                                      ctx.r4.u32, ctx.r5.u32,
                                                                      ctx.r1.u32 - 160))
// CollisionObject::Translate (sub_820B7B60) has no adapter: its caller in
// play, CollisionObject::Respond, is native.
// r3 comes back as the contact, or 0.
ITC_CAR_PHYSICS(820B7C50, ctx.r3.u64 = CollisionObjectAddContact(ctx.r3.u32))
// CollisionRecords::Merge (sub_820B7ED0) has no adapter: its caller in
// play, CollisionObject::Respond, is native.
// CollisionWorld::RemovePair (sub_820B8A88) has no adapter: its callers in
// play, RemovePairsOf and RemovePairsByGroups, are native.
// r3 comes back as 0x826C2E30 (ResetSurfaces').
ITC_CAR_PHYSICS(820B85E8, ctx.r3.u64 = CollisionWorldReset())
// CollisionWorld::RemovePairsOf and RemovePairsByGroups (sub_820B8BA8,
// sub_820B8AF8) have no adapters: their only callers, RemoveObject and
// CollisionObject::RemoveGroups, are native. Where a pair's removal can't be
// native, the rest of the removals by the original (from the start: the
// same as it would have done).
// r3 = the object.
ITC_NATIVE_ENTRY(820B9448, ITC_FLAG(native_car_physics)) {
  const uint32_t object = ctx.r3.u32;
  uint32_t r3 = 0;
  if (!CollisionWorldRemoveObject(object, &r3)) {
    ctx.r3.u64 = object;
    ctx.r1.u64 = ctx.r1.u32 - 112;
    lifted::original::c820B8BA8(ctx);
    ctx.r1.u64 = ctx.r1.u32 + 112;
    return;
  }
  ctx.r3.u64 = r3;
}

// --- The car data and the vehicle's constructor ---

// CarData::SetDefaults (sub_820AECB8) has no adapter: its caller in play,
// CarData::CarData, is native.
// r3 = the car data (left as it is).
ITC_CAR_PHYSICS(820AEF80, CarDataConstruct(ctx.r3.u32, ctx.r1.u32 - 96))
// CarData::FillAxle, ConvertUnits and Derive, sub_820C05C8
// (CarData::ApplySettings) and Vehicle::ApplyTuning (sub_820AEE98,
// sub_820AF018, sub_820AF1C0, sub_820C05C8, sub_820C0D28) have no adapters:
// their only caller, Vehicle::SetupFromCar, is native.
// r3 = the car data, r4 = the car object; f1 comes back as CarData::Derive's,
// r3 as its temporary body (r1 - 368 - 1008 + 352). Where ApplyTuning's
// memcpy wouldn't be copied natively, the original.
ITC_NATIVE_ENTRY_ALWAYS(820C27E8) {
  
  const uint32_t frame = ctx.r1.u32 - 368;
  if (!ITC_FLAG(native_car_physics)) {
    lifted::original::c820C27E8(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  double f1 = 0.0;
  if (!VehicleSetupFromCar(ctx.r3.u32, ctx.r4.u32, frame, &f1)) {
    lifted::original::c820C27E8(ctx);
    return;
  }
  ctx.f1.f64 = f1;
  ctx.r3.u64 = frame - 1008 + 352;
}
// r3 = the vehicle (left as it is); f1 comes back as Vehicle::Reset's.
ITC_NATIVE_ENTRY(820B42C8, ITC_FLAG(native_car_physics)) {
  ctx.fpscr.disableFlushMode();
  double f1 = 0.0;
  VehicleConstruct(ctx.r3.u32, ctx.r1.u32 - 112, &f1);
  ctx.f1.f64 = f1;
}

// --- The vehicle's physics objects (src/car_physics/vehicle_physics.cpp) ---

// RigidBody::SetFloat48, CollisionWorld::AddObject (with
// CollisionObject::Init) and Vehicle::ProbeGround (sub_8259D5A8,
// sub_820B9570, sub_820B7A00, sub_820B4420) have no adapters: their callers
// in play, the physics' set-up, reset, step and RefreshFromBody, are native.

namespace {

// The ones allocating or freeing guest memory: only while the game's heap
// is the allocation layer's.
bool NativeLifetime() {
  return ITC_FLAG(native_car_physics) && hooks::NativeHeapActive();
}

}  // namespace

// CollisionWorld::Callback (sub_820B8798) has no adapter: its callers in
// play, Vehicle::ProbeGround and Unflip, are native.
// r3 = the collision object; r3 comes back as its shape record (+32).
ITC_NATIVE_ENTRY_ALWAYS(820B7998) {
  
  if (!ITC_FLAG(native_car_physics)) {
    lifted::original::c820B7998(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  const uint32_t object = ctx.r3.u32;
  if (!CollisionObjectResetTransform(object, ctx.r1.u32 - 112)) {
    lifted::original::c820B7998(ctx);
    return;
  }
  ctx.r3.u64 = object + 32;
}
// r3 = the vehicle.
ITC_NATIVE_ENTRY_ALWAYS(820B0E70) {
  
  if (!NativeLifetime()) {
    lifted::original::c820B0E70(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  uint32_t r3 = 0;
  if (!VehicleDestroyPhysics(ctx.r3.u32, &r3)) {
    lifted::original::c820B0E70(ctx);
    return;
  }
  ctx.r3.u64 = r3;
}
// r3 = the vehicle; r3 comes back as UpdateWheelAxes'.
ITC_NATIVE_ENTRY_ALWAYS(820B62E8) {
  
  if (!ITC_FLAG(native_car_physics) || !CollisionWorldCallbackKnown()) {
    lifted::original::c820B62E8(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = VehicleR3(ctx.r3.u32, VehicleRefreshFromBody(HVehicle(ctx.r3.u32), ctx.r1.u32 - 96));
}
// r3 = the vehicle, f1 = dt; r3 comes back as Unflip's. A callback other
// than the ground's: the original. Where UpdateSteering or
// UpdateTorqueSplit refuse, their originals from here (r3 the vehicle, r1
// the step's frame), as the recompiled step's calls to their adapters.
ITC_NATIVE_ENTRY_ALWAYS(820B6498) {
  
  if (!ITC_FLAG(native_car_physics) || !CollisionWorldCallbackKnown()) {
    lifted::original::c820B6498(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  const uint32_t vehicle = ctx.r3.u32;
  const uint32_t frame = ctx.r1.u32 - 112;
  auto original = [&](uint32_t address) {
    const uint64_t r1 = ctx.r1.u64;
    ctx.r1.u64 = frame;
    ctx.r3.u64 = vehicle;
    if (address == 0x820B18B8) {
      ctx.lr = 0x820B6514;
      lifted::original::c820B18B8(ctx);
    } else {
      ctx.lr = 0x820B6538;
      lifted::original::c820B2100(ctx);
    }
    ctx.r1.u64 = r1;
    ctx.fpscr.disableFlushMode();
  };
  ctx.r3.u64 = VehicleR3(vehicle, VehiclePhysicsStep(HVehicle(vehicle), ctx.f1.f64, frame, original));
}
// r3 = the vehicle, r4 = the car data, r5 = the byte, r6 = the groups; f1
// and r3 come back as ProbeGround's. Where a step wouldn't be native, the
// original.
ITC_NATIVE_ENTRY_ALWAYS(820B5670) {
  
  if (!NativeLifetime()) {
    lifted::original::c820B5670(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  double f1 = 0.0;
  uint32_t r3 = 0;
  if (!VehicleSetUpPhysics(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32,
                           ctx.r1.u32 - 208, &f1, &r3)) {
    lifted::original::c820B5670(ctx);
    return;
  }
  ctx.f1.f64 = f1;
  ctx.r3.u64 = r3;
}
// r3 = the vehicle, r4 = the car data, r5 = the groups; as SetUpPhysics.
ITC_NATIVE_ENTRY_ALWAYS(820B5B08) {
  
  if (!NativeLifetime()) {
    lifted::original::c820B5B08(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  double f1 = 0.0;
  uint32_t r3 = 0;
  if (!VehicleResetPhysics(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r1.u32 - 208, &f1,
                           &r3)) {
    lifted::original::c820B5B08(ctx);
    return;
  }
  ctx.f1.f64 = f1;
  ctx.r3.u64 = r3;
}
// CollisionWorld::Create and SetQueryCapacity (sub_820B8D30, sub_820B9198)
// have no adapters: their only caller, CollisionWorld::Setup, is native.
// No arguments; r3 comes back as the query block (SetQueryCapacity's).
ITC_NATIVE_ENTRY_ALWAYS(820FF250) {
  
  if (!NativeLifetime()) {
    lifted::original::c820FF250(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  uint32_t r3 = 0;
  if (!CollisionWorldSetup(&r3)) {
    lifted::original::c820FF250(ctx);
    return;
  }
  ctx.r3.u64 = r3;
}
// CollisionWorld::SolvePairs, CollideAll, CollisionObject::Collide and
// Respond (sub_820B87B0, sub_820B89F0, sub_820B8548, sub_820B81C8) have no
// adapters: their only callers are the update's.
// f1 = the time step; r3 comes back as the original leaves it. The guest
// calls: the originals where a native callee refuses (Place, Solve), the
// queries' targets other than WallHits and GroundHits, and the slots of
// shapes that aren't boxes.
namespace hooks {

car_physics::CollisionGuestCall CollisionWorldUpdateCalls(lifted::Regs& ctx) {
  return [&ctx](uint32_t address, uint32_t r3, uint32_t r4, uint32_t r5, uint32_t r6,
                      uint32_t r1, uint32_t lr) -> uint32_t {
    const uint64_t stack = ctx.r1.u64;
    ctx.r3.u64 = r3;
    ctx.r4.u64 = r4;
    ctx.r5.u64 = r5;
    ctx.r6.u64 = r6;
    ctx.r1.u64 = r1;
    ctx.lr = lr;
    switch (address) {
      case 0x820BB758:
        lifted::original::c820BB758(ctx);
        break;
      case 0x820BBE30:
        lifted::original::c820BBE30(ctx);
        break;
      default:
        lifted::CallFromContext(ctx, address);
        break;
    }
    ctx.r1.u64 = stack;
    ctx.fpscr.disableFlushMode();
    return ctx.r3.u32;
  };
}

}  // namespace hooks

ITC_NATIVE_ENTRY(820B92C8, ITC_FLAG(native_car_physics)) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = CollisionWorldUpdate(ctx.f1.f64, ctx.r1.u32 - 176, ctx.r3.u32,
                                    hooks::CollisionWorldUpdateCalls(ctx));
}

// For the fallback originals (docs/missing-functions.md): ports with no
// adapter that lifted/originals.cpp calls by address. Flush-to-zero off for
// the work (VECTOR leaves it on after), r3 and f1 left as the originals
// leave them, as the adapters above.
#define ITC_CAR_PHYSICS_DIRECT(address, body) \
  ITC_DIRECT_ENTRY(address) {                 \
    ctx.fpscr.disableFlushMode();             \
    body;                                     \
  }
#define ITC_CAR_PHYSICS_DIRECT_VECTOR(address, body) \
  ITC_DIRECT_ENTRY(address) {                        \
    ctx.fpscr.disableFlushMode();                    \
    body;                                            \
    ctx.fpscr.enableFlushMode();                     \
  }

// r4 = the wheel; f1 = the value (r3 left as it is: leaves).
ITC_CAR_PHYSICS_DIRECT(820B0508, ctx.f1.f64 = VehicleSurfaceValue(HVehicle(ctx.r3.u32), ctx.r4.u32))
ITC_CAR_PHYSICS_DIRECT(820B0560, ctx.f1.f64 = VehicleSurfaceValue20(HVehicle(ctx.r3.u32), ctx.r4.u32))
ITC_CAR_PHYSICS_DIRECT(820B05B8, ctx.f1.f64 = VehicleSurfaceValue12(HVehicle(ctx.r3.u32), ctx.r4.u32))
ITC_CAR_PHYSICS_DIRECT(820B0610, ctx.f1.f64 = VehicleSurfaceValue16(HVehicle(ctx.r3.u32), ctx.r4.u32))
// r4 = the coefficients, f1 = x; f1 = the force.
ITC_CAR_PHYSICS_DIRECT(820B09C8, ctx.f1.f64 = TireMagicFormula(ctx.r4.u32, ctx.f1.f64))
// r4 = the axle's first wheel (r3 left as it is).
ITC_CAR_PHYSICS_DIRECT(820B3010, VehicleUpdateFreeAxle(HVehicle(ctx.r3.u32), ctx.r4.u32))
// r4 = the axle's first wheel; f1 = the sum.
ITC_CAR_PHYSICS_DIRECT(820B3130,
                       ctx.f1.f64 = VehicleAxleReactionTorque(HVehicle(ctx.r3.u32), ctx.r4.u32))
// r4 = the axle's first wheel, f1 = the drive term; its temporaries below
// r1 (r3 left as it is).
ITC_CAR_PHYSICS_DIRECT(820B31D0, VehicleUpdateDrivenAxle(HVehicle(ctx.r3.u32), ctx.r4.u32, ctx.f1.f64,
                                                         ctx.r1.u32))
ITC_CAR_PHYSICS_DIRECT(820B3C90, VehicleSetGearValues(HVehicle(ctx.r3.u32)))
// r4 = the byte; r3 left as it is (the physics step relies on it).
ITC_CAR_PHYSICS_DIRECT(820B4CF0,
                       VehicleUpdateGearbox(HVehicle(ctx.r3.u32), ctx.r4.u32, ctx.r1.u32 - 112))
// r4 = the wheel; f1 = SuspensionSpring's.
ITC_CAR_PHYSICS_DIRECT(820B5588, ctx.f1.f64 = VehicleUpdateWheelSuspension(
                                     HVehicle(ctx.r3.u32), ctx.r4.u32, ctx.r1.u32 - 176))
// r4 = out (3 floats), r5 = the point; f1 = the last dot product, r3 its
// temporary (the frame's +192).
ITC_CAR_PHYSICS_DIRECT(820B6A38,
                       ctx.f1.f64 = RigidBodyEffectiveMassAt(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32,
                                                             ctx.r1.u32 - 272);
                       ctx.r3.u64 = ctx.r1.u32 - 272 + 192)
// r3 comes back as the body matrix's fourth row (the last copy's).
ITC_CAR_PHYSICS_DIRECT(820B6E70, RigidBodyUpdateOrigin(ctx.r3.u32, ctx.r1.u32 - 176);
                       ctx.r3.u64 = ctx.r3.u32 + 336)
// r3 comes back as +416 (Matrix::MultiplyReversed's out).
ITC_CAR_PHYSICS_DIRECT_VECTOR(820B6F38, RigidBodyUpdateOrientation(ctx.r3.u32, ctx.r1.u32 - 320);
                              ctx.r3.u64 = ctx.r3.u32 + 416)
ITC_CAR_PHYSICS_DIRECT(820B70C8,
                       ctx.r3.u64 = RigidBodyUpdateVelocity(ctx.r3.u32, ctx.r1.u32 - 160))
// r4 = the point; r3 comes back as +336.
ITC_CAR_PHYSICS_DIRECT(820B71B0,
                       RigidBodySetCenterOfMassPosition(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32 - 96);
                       ctx.r3.u64 = ctx.r3.u32 + 336)
// r3 comes back as +96.
ITC_CAR_PHYSICS_DIRECT(820B7478,
                       ctx.f1.f64 = RigidBodyUpdateAngularVelocity(ctx.r3.u32, ctx.r1.u32 - 144);
                       ctx.r3.u64 = ctx.r3.u32 + 96)
// r3 = the object, r4 = the body, r5 = the shape, r6 = the groups, r7 =
// the world's +0; r3 comes back as +304 (the last Vec4::Copy's). Where it
// can't be native (CollisionObjectInitFits), the original.
ITC_DIRECT_ENTRY(820B7A00) {
  if (!CollisionObjectInitFits(ctx.r3.u32, ctx.r5.u32, ctx.r7.u32)) {
    lifted::original::c820B7A00(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  CollisionObjectInit(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32,
                      ctx.r1.u32 - 112);
  ctx.r3.u64 = ctx.r3.u32 + 304;
}
// r3 = the object (left as it is).
ITC_CAR_PHYSICS_DIRECT(820B7AE8, CollisionObjectConstruct(ctx.r3.u32))
// r3 = the result, r4 = the point, r5 = the position; r3 = what the
// callback returns. For any callback but the ground's, the original.
ITC_DIRECT_ENTRY(820B8798) {
  ctx.fpscr.disableFlushMode();
  uint32_t r3 = 0;
  if (!CollisionWorldCallback(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r1.u32, &r3)) {
    lifted::original::c820B8798(ctx);
    return;
  }
  ctx.r3.u64 = r3;
}
// r3 = the object, r4 = the groups. Where a pair's removal can't be native,
// the original from the start (it does the same with the pairs before).
ITC_DIRECT_ENTRY(820B8AF8) {
  ctx.fpscr.disableFlushMode();
  uint32_t r3 = 0;
  if (!CollisionWorldRemovePairsByGroups(ctx.r3.u32, ctx.r4.u32, &r3)) {
    lifted::original::c820B8AF8(ctx);
    return;
  }
  ctx.r3.u64 = r3;
}
// r3 = the object, r4 = the groups.
ITC_CAR_PHYSICS_DIRECT(820B94B0, ctx.r3.u64 = CollisionWorldAddPairs(ctx.r3.u32, ctx.r4.u32))
ITC_CAR_PHYSICS_DIRECT(820BBC40, ctx.r3.u64 = CollisionWorldUnlinkPair(ctx.r3.u32))
// r3 = the pair, r4 = its new slot; r3 comes back as memcpy's (the slot).
// Its memcpy natively only where RemovePair's check allows it (outside the
// physical views, the two ranges not sharing memory); else the original.
ITC_DIRECT_ENTRY(820BBD30) {
  const uint32_t pair = ctx.r3.u32;
  const uint32_t slot = ctx.r4.u32;
  if (!(slot < 0xA0000000u && pair < 0xA0000000u && c_runtime::InOneView(slot, 32) &&
        c_runtime::InOneView(pair, 32) && !c_runtime::MayShare(slot, 32, pair, 32))) {
    lifted::original::c820BBD30(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  CollisionWorldMovePair(pair, slot);
  ctx.r3.u64 = slot;
}
// r3 = the flags; f1 = the surface's value (r3 left as it is: leaves).
ITC_CAR_PHYSICS_DIRECT(820BC1F8, ctx.f1.f64 = CollisionSurfaceA(ctx.r3.u32))
ITC_CAR_PHYSICS_DIRECT(820BC240, ctx.f1.f64 = CollisionSurfaceB(ctx.r3.u32))
ITC_CAR_PHYSICS_DIRECT(820BC288, ctx.f1.f64 = CollisionSurfaceC(ctx.r3.u32))
ITC_CAR_PHYSICS_DIRECT(820BC2D0, ctx.f1.f64 = CollisionSurfaceD(ctx.r3.u32))
// r3 comes back as 0x826C2E30.
ITC_CAR_PHYSICS_DIRECT(820BC550, CollisionWorldResetSurfaces(); ctx.r3.u64 = 0x826C2E30)

// For the fallback originals (docs/missing-functions.md): the stale
// originals' round (lifted code calling these by address ran the stale
// originals). Mapped as their deleted adapters did.
// The car data: r3 = the car data, r4 = the source, r5 = the byte.
ITC_CAR_PHYSICS_DIRECT(820AEE98, CarDataFillAxle(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32))
// f1 comes back as +812's new value.
ITC_CAR_PHYSICS_DIRECT(820AF018, ctx.f1.f64 = CarDataConvertUnits(ctx.r3.u32))
// f1 comes back as the second sqrtf, r3 as the temporary body (the frame's
// +352).
ITC_CAR_PHYSICS_DIRECT(820AF1C0, ctx.f1.f64 = CarDataDerive(ctx.r3.u32, ctx.r1.u32 - 1008);
                       ctx.r3.u64 = ctx.r1.u32 - 1008 + 352)
// The physics step's callees: r3 = the vehicle, left as it is where the
// port returns nothing (the physics step relies on it). f1 = dt (left as
// it is).
// BeginStep: r3 comes back as +2608 (the last accumulator).
ITC_CAR_PHYSICS_DIRECT(820AFAE8, VehicleBeginStep(HVehicle(ctx.r3.u32), ctx.f1.f64);
                       ctx.r3.u64 = ctx.r3.u32 + 2608)
ITC_CAR_PHYSICS_DIRECT(820AFBD8,
                       ctx.r3.u64 = VehicleR3(ctx.r3.u32, VehicleSuspensionTorques(
                                                          HVehicle(ctx.r3.u32), ctx.r1.u32 - 256)))
ITC_CAR_PHYSICS_DIRECT(820AFD30, VehicleWheelLoads(HVehicle(ctx.r3.u32)))
ITC_CAR_PHYSICS_DIRECT(820AFDA8, VehicleTurnWheels(HVehicle(ctx.r3.u32), ctx.r1.u32))
// r3 comes back as the original leaves it. Where the callback isn't the
// ground's, the original.
ITC_DIRECT_ENTRY(820AFE90) {
  ctx.fpscr.disableFlushMode();
  uint32_t r3 = 0;
  if (!VehicleUnflip(HVehicle(ctx.r3.u32), ctx.r1.u32 - 384, &r3)) {
    lifted::original::c820AFE90(ctx);
    return;
  }
  ctx.r3.u64 = VehicleR3(ctx.r3.u32, r3);
}
ITC_CAR_PHYSICS_DIRECT(820B0718, VehicleAntiLock(HVehicle(ctx.r3.u32)))
ITC_CAR_PHYSICS_DIRECT(820B0838, VehicleBrakeTorques(HVehicle(ctx.r3.u32)))
ITC_CAR_PHYSICS_DIRECT(820B0908,
                       VehicleAccumulateTireForces(HVehicle(ctx.r3.u32), ctx.r1.u32 - 192);
                       ctx.r3.u64 = ctx.r3.u32 + 2592)
// Vehicle::Reset: f1 comes back as the last FromAxisAngle's, r3 as +3312.
ITC_DIRECT_ENTRY(820B0EE8) {
  ctx.fpscr.disableFlushMode();
  double f1 = 0.0;
  VehicleReset(ctx.r3.u32, ctx.r1.u32 - 240, &f1);
  ctx.f1.f64 = f1;
  ctx.r3.u64 = ctx.r3.u32 + 3312;
}
ITC_CAR_PHYSICS_DIRECT(820B1790, VehicleTractionControl(HVehicle(ctx.r3.u32), ctx.r1.u32))
// Where tan would take its _except1 path (an infinite or NaN steering), the
// original. r3 isn't kept: the step sets it again after this call.
ITC_DIRECT_ENTRY(820B18B8) {
  ctx.fpscr.disableFlushMode();
  if (!VehicleUpdateSteering(HVehicle(ctx.r3.u32), ctx.r1.u32 - 160)) {
    lifted::original::c820B18B8(ctx);
  }
}
ITC_CAR_PHYSICS_DIRECT(820B1B00,
                       ctx.r3.u64 = VehicleR3(ctx.r3.u32, VehicleUpdateWheelAxes(
                                                          HVehicle(ctx.r3.u32), ctx.r1.u32 - 256)))
ITC_CAR_PHYSICS_DIRECT(820B1FB8, VehicleUpdateTireGrip(HVehicle(ctx.r3.u32)))
// Mode 2 in a forward gear through sub_820B0340 natively too; the original
// kept for a refusal (none since).
ITC_DIRECT_ENTRY(820B2100) {
  ctx.fpscr.disableFlushMode();
  if (!VehicleUpdateTorqueSplit(HVehicle(ctx.r3.u32), ctx.r1.u32)) {
    lifted::original::c820B2100(ctx);
  }
}
ITC_CAR_PHYSICS_DIRECT(820B22D8, VehicleUpdateEngineTorque(HVehicle(ctx.r3.u32), ctx.r1.u32 - 96))
ITC_CAR_PHYSICS_DIRECT(820B24A8, VehicleUpdateTurbo(HVehicle(ctx.r3.u32)))
ITC_CAR_PHYSICS_DIRECT(820B2748, VehicleRollingResistance(HVehicle(ctx.r3.u32)))
ITC_CAR_PHYSICS_DIRECT(820B2808,
                       ctx.r3.u64 = VehicleR3(ctx.r3.u32, VehicleUpdateAtRest(
                                                          HVehicle(ctx.r3.u32), ctx.r1.u32 - 192)))
ITC_CAR_PHYSICS_DIRECT(820B2A48, ctx.r3.u64 = VehicleR3(ctx.r3.u32, VehicleUpdateAero(
                                                          HVehicle(ctx.r3.u32), ctx.r1.u32 - 240)))
ITC_CAR_PHYSICS_DIRECT(820B2CC0,
                       ctx.r3.u64 = VehicleApplyForces(HVehicle(ctx.r3.u32), ctx.r1.u32 - 352))
ITC_CAR_PHYSICS_DIRECT(820B35C8, VehicleUpdateBrakeHeat(HVehicle(ctx.r3.u32)))
ITC_CAR_PHYSICS_DIRECT(820B3788, VehicleUpdateBackfire(HVehicle(ctx.r3.u32), ctx.r1.u32))
ITC_CAR_PHYSICS_DIRECT(820B39C8, VehicleUpdateTireWear(HVehicle(ctx.r3.u32), ctx.r1.u32 - 112))
ITC_CAR_PHYSICS_DIRECT(820B3F80,
                       ctx.r3.u64 = VehicleR3(ctx.r3.u32, VehicleUpdateTireForces(
                                                          HVehicle(ctx.r3.u32), ctx.r1.u32 - 272)))
// r3 comes back as `frame` + 160, f1 as the last dot product. Where the
// callback isn't the ground's, the original.
ITC_DIRECT_ENTRY(820B4420) {
  if (!CollisionWorldCallbackKnown()) {
    lifted::original::c820B4420(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  double f1 = 0.0;
  ctx.r3.u64 = VehicleProbeGround(HVehicle(ctx.r3.u32), ctx.r1.u32 - 304, &f1);
  ctx.f1.f64 = f1;
}
ITC_CAR_PHYSICS_DIRECT(820B4778, VehicleUpdateDrivetrain(HVehicle(ctx.r3.u32), ctx.r1.u32 - 176))
