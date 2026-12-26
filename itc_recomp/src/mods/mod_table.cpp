#include "mods/mod_table.h"

#include "ai_drivers/ai_drivers.h"
#include "camera_modes/camera_modes.h"
#include "car_dealer/car_dealer.h"
#include "car_physics/car_physics.h"
#include "career/career.h"
#include "location_screen/location_screen.h"
#include "garage_screen/garage_screen.h"
#include "race_event/race_event.h"
#include "race_hud_machine/race_hud_machine.h"
#include "race_setup/race_setup.h"
#include "race_states/race_states.h"
#include "save_data/save_data.h"

namespace mods {

using namespace car_physics;
using ai_drivers::AiDriveCar_Original;
using ai_drivers::AiLoadSkill_Original;
using camera_modes::ChaseCameraUpdate_Original;
using car_dealer::CarPrice_Original;
using career::CareerNextDay_Original;
using location_screen::ParkingAreaInput_Original;
using race_event::ConditionMet_Original;
using race_event::OpponentAvailable_Original;
using race_hud_machine::OpponentBonus_Original;
using race_hud_machine::OpponentPrize_Original;
using race_hud_machine::RacePrize_Original;
using race_setup::CourseRoute_Original;
using race_states::RaceEnd_Original;
using race_states::RaceGo_Original;
using save_data::CareerNewGame_Original;
using save_data::CareerRestart_Original;
using car_dealer::CarDealerOpen_Original;
using garage_screen::SalePrice_Original;

constinit Table g_table = {
#define ITC_MOD_ORIGINAL(returns, name, parameters) name##_Original,
    ITC_MODDABLE_FUNCTIONS(ITC_MOD_ORIGINAL)
#undef ITC_MOD_ORIGINAL
};

}  // namespace mods
