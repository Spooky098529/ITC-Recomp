#include "multiplayer/screens/car_select.h"

#include <algorithm>

#include "base/log.h"
#include "career/career.h"
#include "guest.h"
#include "multiplayer/car_data.h"
#include "network_mode/internal.h"
#include "schema/car_makers.h"
#include "schema/career.h"
#include "schema/menu_helpers.h"
#include "schema/network_mode.h"
#include "vehicle_accessors/vehicle_accessors.h"

namespace multiplayer::car_select {

namespace {

using network_mode::Load;
using network_mode::Store;
using G = schema::NetworkModeGlobals;

constexpr uint32_t kGarageCarReset = 0x82110448;
constexpr uint32_t kGarageCarBytes = 1968;

// The type menu's items.
enum List : uint32_t { kNormalCars, kCustomCars, kOwnCars };

// The screen's data.
constexpr uint32_t kFromMenu = 8;        // two words: left by page 8, not by a pick
constexpr uint32_t kList = 800;          // -> the list shown: 64 spec copies and their count
constexpr uint32_t kPurpose = 804;       // Purpose
constexpr uint32_t kCar = 832;           // the garage car picked
constexpr uint32_t kDecided = 2816;
constexpr uint32_t kListCount = 256;
constexpr uint32_t kSpecCopyId = 8432;   // after the spec's bytes: the car's id

enum Purpose : uint32_t { kBattle, kTimeAttack, kBackOut };

// What the time attack reads: its car, and the menu's state.
constexpr uint32_t kTimeAttackCar = 0x82816688;
constexpr uint32_t kTimeAttackData = 0x82816E3C;
constexpr uint32_t kTimeAttackOwnCar = 0x82816E40;

// The messages that open the mode's other screens, and the movies' unload.
constexpr uint32_t kOpenModeSelect = 5, kOpenTimeAttack = 9, kOpenBattleMenu = 12,
                   kOpenLobby = 13, kUnload = 21;

constexpr uint32_t kSessionState = 0x826C6AA8;  // 4096 to 4108 while in a session
constexpr uint32_t kUnloadedState = 9;

// The garage's car `index` steps along its list, or 0 when the list is
// shorter than that.
uint32_t GarageCar(uint32_t save, uint32_t index) {
  const schema::CareerGarageList garage(schema::CareerSave(save).garage_address());
  if (index >= garage.count()) {
    return 0;
  }
  uint32_t node = garage.head();
  for (uint32_t i = 0; i < index && node < 50; i++) {
    node = guest::LoadU16(garage.address + 4 * node);
  }
  const uint32_t slot = node < 50 ? guest::LoadU16(garage.address + 4 * node + 2) : 50;
  return slot < 50 ? garage.cars_address() + kGarageCarBytes * slot : 0;
}

}  // namespace

void Commit(uint32_t dispatcher, uint32_t sp, const network_mode::Calls& calls) {
  ITC_NATIVE_RUNNING("sub_82272B80 CarSelect::PageCommit");
  const uint32_t frame = network_mode::Frame(sp, 144);
  const uint32_t data = G::screen1_data().address, car = data + kCar;
  const uint32_t save = vehicle_accessors::SaveDataOf(0);
  const uint32_t list = Load(data + kList);
  const uint32_t from = G::screen1_menu0().cursor(), row = G::screen1_menu1().cursor();
  const uint32_t owned = from >= kOwnCars ? GarageCar(save, row) : 0;
  if (from >= kOwnCars ? owned == 0 : row >= Load(list + kListCount)) {
    ITC_LOG_ERROR("multiplayer: car select: no car {} in list {}; the last pick stays", row, from);
  } else {
    calls.Call(kGarageCarReset, frame, 0, car);
    if (from >= kOwnCars) {
      schema::CareerSave(save).set_selected_car(row);
      std::copy_n(guest::Pointer(owned), kGarageCarBytes, guest::Pointer(car));
    } else {
      career::CarSetModelAndClass(car, Load(Load(list + 4 * row) + kSpecCopyId), frame);
      const uint16_t color = uint16_t(G::screen1_menu3().cursor());
      const schema::CarMakersCar c(car);
      if (c.body_class() == 0xFFFF) {
        c.set_body_class(color);
      }
      guest::StoreU16(car + 2, guest::LoadU16(car));
      guest::StoreU16(car, color);
    }
    // Refused here is refused by the opponent: said once, at the pick.
    if (OwnCar()) {
      ITC_LOG_INFO("multiplayer: car select: car {} picked from list {}", Load(car + 12), from);
    }
  }
  Store(data + kFromMenu, 0);
  Store(data + kFromMenu + 4, 0);
  network_mode::PostRing(dispatcher, kUnload);
}

void Unloaded(uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_822726C8 CarSelect::Unloaded");
  const uint32_t data = G::screen1_data().address;
  switch (Load(data + kPurpose)) {
    case kBattle:
      network_mode::PostRing(dispatcher,
                             Load(kSessionState) - 4096 <= 12 ? kOpenLobby : kOpenBattleMenu);
      break;
    case kTimeAttack:
      if (Load(data + kDecided) != 0) {
        Store(kTimeAttackOwnCar, G::screen1_menu0().cursor() == kOwnCars ? 1 : 0);
        std::copy_n(guest::Pointer(data + kCar), kGarageCarBytes, guest::Pointer(kTimeAttackCar));
        Store(Load(kTimeAttackData) + 216, Load(data + kCar + 12));
      }
      Store(Load(kTimeAttackData) + 160, 0);
      network_mode::PostRing(dispatcher, kOpenTimeAttack);
      break;
    case kBackOut:
      network_mode::PostRing(dispatcher, kOpenModeSelect);
      break;
    default:
      break;
  }
  schema::NetMachine(machine).set_state(kUnloadedState);
}

}  // namespace multiplayer::car_select
