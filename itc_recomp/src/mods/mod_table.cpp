#include "mods/mod_table.h"

#include "ai_drivers/ai_drivers.h"
#include "car_physics/car_physics.h"
#include "location_screen/location_screen.h"
#include "race_hud_machine/race_hud_machine.h"

namespace mods {

using namespace car_physics;
using ai_drivers::AiLoadSkill_Original;
using location_screen::ParkingAreaInput_Original;
using race_hud_machine::OpponentBonus_Original;
using race_hud_machine::OpponentPrize_Original;

constinit Table g_table = {
#define ITC_MOD_ORIGINAL(returns, name, parameters) name##_Original,
    ITC_MODDABLE_FUNCTIONS(ITC_MOD_ORIGINAL)
#undef ITC_MOD_ORIGINAL
};

}  // namespace mods
