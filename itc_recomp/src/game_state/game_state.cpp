#include "game_state/game_state.h"

#include "base/log.h"
#include "guest.h"
#include "schema/career.h"
#include "schema/scene_target.h"
#include "schema/vehicle_accessors.h"

namespace game_state {

void Enter(uint32_t type) {
  const Mode mode = Mode(type);
  uint32_t area = 0;
  if (mode == Mode::kParkingArea) {
    // The save's location: 14 to 19.
    const uint32_t location =
        schema::CareerSave(schema::VehicleAccessorsGlobals::save_data()).location();
    area = location >= 14 && location <= 19 ? location - 13 : 0;
  }
  // The scene target's pair in use, by the way of drawing the game has just set for the mode
  // (Modes::SetSceneTargetMode): the race's 1, the menus' tiled one 4.
  uint32_t color = 0, depth = 0;
  const schema::SceneTarget target = schema::SceneTargetGlobals::scene_target();
  if (target.address) {
    const uint32_t way = target.mode();
    if (way == 1) {
      color = target.color<schema::View>().address;
      depth = target.depth<schema::View>().address;
    } else if (way == 4) {
      color = target.tile_color<schema::View>().address;
      depth = target.tile_depth<schema::View>().address;
    }
  }
  g_state.parking_area = area;
  g_state.view_color = color;
  g_state.view_depth = depth;
  g_state.mode = mode;
  ITC_LOG_INFO("game state: mode {}, parking area {}, 3D view {:08X} {:08X}", type, area, color,
               depth);
}

}  // namespace game_state
