// The table of the functions logic mods can replace (docs/logic-mods.md): a
// typed pointer for each, ours until the loader (loader.h) puts a mod's there.
// Every call to one goes through it: its name is a forwarder to the table, and
// our own body is <name>_Original. The table is written only before the game's
// thread starts. Built without ITC_MODDING_ENABLED (the compat and 32-bit builds)
// there's no table, and the names call our own bodies.
//
// To make another function moddable: add it to ITC_MODDABLE_FUNCTIONS and to
// ITC_MOD_FUNCTIONS (mod_sdk/itc_mod.h, with its version raised), rename its
// body to <name>_Original, and make its name a forwarder (ITC_MODDABLE(<name>)(...)).

#pragma once

#if !defined(ITC_MODDING_ENABLED)
#define ITC_MODDABLE(name) name##_Original
#else
#define ITC_MODDABLE(name) ::mods::g_table.name

#include <cstdint>

namespace schema {
struct VehicleData;
}  // namespace schema

namespace ai_drivers {
struct DriveCall;
}  // namespace ai_drivers
namespace camera_modes {
struct ChaseCall;
}  // namespace camera_modes
namespace car_dealer {
struct OpenCall;
}  // namespace car_dealer
namespace car_physics {
struct StepCall;
}  // namespace car_physics
namespace career {
struct NextDayCall;
}  // namespace career
namespace location_screen {
struct PageInput;
}  // namespace location_screen
namespace race_event {
struct Guest;
}  // namespace race_event
namespace race_setup {
struct CoursePlaces;
}  // namespace race_setup
namespace race_states {
struct RaceEndCall;
}  // namespace race_states

// X(returns, name, (parameters)). In the order of ITC_MOD_FUNCTIONS.
#define ITC_MODDABLE_FUNCTIONS(X)                                    \
  X(double, VehicleEngineTorque, (schema::VehicleData*, double))     \
  X(double, VehicleSetThrottle, (schema::VehicleData*, double))      \
  X(double, VehicleSetBrake, (schema::VehicleData*, double))         \
  X(double, VehicleSetHandbrake, (schema::VehicleData*, double))     \
  X(void, VehicleSetGearValues, (schema::VehicleData*))              \
  X(uint32_t, VehicleSuspensionTorques, (schema::VehicleData*))      \
  X(void, VehicleAntiLock, (schema::VehicleData*))                   \
  X(void, VehicleBrakeTorques, (schema::VehicleData*))               \
  X(void, VehicleAccumulateTireForces, (schema::VehicleData*))       \
  X(void, VehicleRollingResistance, (schema::VehicleData*))          \
  X(void, ParkingAreaInput, (const location_screen::PageInput*))     \
  X(uint32_t, OpponentPrize, (uint32_t))                             \
  X(uint32_t, OpponentBonus, (uint32_t))                             \
  X(void, RacePrize, (uint32_t, uint32_t))                           \
  X(uint32_t, OpponentAvailable, (uint32_t, const race_event::Guest*)) \
  X(uint32_t, ConditionMet, (uint32_t, uint32_t, const race_event::Guest*)) \
  X(uint32_t, CarPrice, (uint32_t, uint32_t))                        \
  X(uint32_t, CareerNextDay, (uint32_t, const career::NextDayCall*)) \
  X(void, RaceGo, (uint32_t, uint32_t))                              \
  X(uint64_t, RaceEnd, (uint64_t, const race_states::RaceEndCall*))  \
  X(void, AiLoadSkill, (uint32_t))                                   \
  X(void, AiDriveCar, (uint32_t, uint32_t, uint32_t, const ai_drivers::DriveCall*)) \
  X(void, ChaseCameraUpdate, (uint32_t, const camera_modes::ChaseCall*)) \
  X(uint32_t, CareerNewGame, (uint32_t))                             \
  X(void, CareerRestart, (uint32_t))                                 \
  X(uint64_t, CarDealerOpen, (const car_dealer::OpenCall*))          \
  X(uint32_t, SalePrice, (uint32_t, uint32_t)) \
  X(void, VehicleUpdateTireGrip, (schema::VehicleData*)) \
  X(uint32_t, VehicleUpdateSteering, (schema::VehicleData*, uint32_t)) \
  X(uint32_t, VehicleUpdateTireForces, (schema::VehicleData*, uint32_t)) \
  X(uint32_t, VehicleUpdateAero, (schema::VehicleData*)) \
  X(uint32_t, VehicleApplyForces, (schema::VehicleData*, uint32_t)) \
  X(double, VehicleSetSteering, (schema::VehicleData*, double)) \
  X(uint32_t, VehicleSteerTowards, (schema::VehicleData*, double, double, double, uint32_t, uint32_t, double*)) \
  X(double, VehicleSuspensionSpring, (schema::VehicleData*, uint32_t, double, float*)) \
  X(void, VehicleUpdateDrivetrain, (schema::VehicleData*, uint32_t)) \
  X(uint32_t, VehiclePhysicsStep, (schema::VehicleData*, double, const car_physics::StepCall*)) \
  X(void, CourseRoute, (uint32_t, race_setup::CoursePlaces*))

namespace mods {

struct Table {
#define ITC_MOD_SLOT(returns, name, parameters) returns(*name) parameters;
  ITC_MODDABLE_FUNCTIONS(ITC_MOD_SLOT)
#undef ITC_MOD_SLOT
};

extern Table g_table;

}  // namespace mods

#endif  // ITC_MODDING_ENABLED
