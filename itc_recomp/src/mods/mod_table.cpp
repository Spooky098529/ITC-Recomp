#include "mods/mod_table.h"

#include "car_physics/car_physics.h"
#include "location_screen/location_screen.h"

namespace mods {

using namespace car_physics;
using location_screen::ParkingAreaInput_Original;

constinit Table g_table = {
#define ITC_MOD_ORIGINAL(returns, name, parameters) name##_Original,
    ITC_MODDABLE_FUNCTIONS(ITC_MOD_ORIGINAL)
#undef ITC_MOD_ORIGINAL
};

}  // namespace mods
