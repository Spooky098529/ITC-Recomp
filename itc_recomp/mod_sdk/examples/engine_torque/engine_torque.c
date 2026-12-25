/* An example logic mod (docs/logic-mods.md): every car's engine has twice the
 * torque, the opponents' too. */

#include "itc_mod.h"

#define TORQUE_SCALE 2.0

static ItcFn_VehicleEngineTorque previous;

static double EngineTorque(ItcVehicle* vehicle, double x) {
  return previous(vehicle, x) * TORQUE_SCALE;
}

ITC_MOD_INIT(api) {
  return ITC_HOOK(api, VehicleEngineTorque, EngineTorque, &previous);
}
