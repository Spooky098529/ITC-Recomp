// --parking_area=1 to 6, for testing: the boot goes to a parking area
// (docs/functions/location-screen.md) in place of the title screen. It does
// what the race menu does before one (RaceMenu::StartEvent): Career::SetUpEvent
// for the location, here on the new game the save data starts as, with every
// stage of the career reached so that each location has opponents. No save is
// loaded, and saves::Write writes none with the flag on.
//
// --garage=1 to 72: the same to the career's garage (docs/functions/
// type2-mode.md), with that car in it as CarDealer::Buy puts a first car
// there (without one the garage opens the car dealer).

#include "hooks/start_place.h"

#include "base/flags.h"
#include "base/log.h"
#include "data_tables/data_tables.h"
#include "hooks/guest_call.h"
#include "schema/career.h"
#include "schema/race_setup.h"
#include "schema/title_screen.h"

ITC_FLAG_INT32(parking_area, 0, "ITC",
               "Testing: start in one of the career's parking areas (1 Shiodome, 2 Kyobashi, "
               "3 Tatsumi, 4 Shibaura, 5 Shibuya, 6 Yoyogi) on a new game with every rival "
               "stage reached. Your save isn't loaded, and nothing is saved (0 = off)");
ITC_FLAG_INT32(garage, 0, "ITC",
               "Testing: start in the career's garage on a new game with this car (1 to 72). Your "
               "save isn't loaded, and nothing is saved (0 = off)");

namespace hooks {

namespace {

constexpr uint32_t kSetUpEvent = 0x82114268;    // Career::SetUpEvent
constexpr uint32_t kBootDataLoad = 0x82106618;  // the data load at boot (data-load.md)
constexpr uint32_t kArchiveQueueLength = 0x8209D7B0;
constexpr uint32_t kGarageCarReset = 0x82110448;    // GarageCar::Reset
constexpr uint32_t kSetModelAndClass = 0x821104D8;  // Car::SetModelAndClass
constexpr uint32_t kGarageAdd = 0x82116CE0;         // Garage::Add
constexpr uint32_t kPickFromCar = 0x82115CC0;       // Career::PickFromCar
constexpr uint32_t kGarageMode = 2;
constexpr uint32_t kParkingAreaMode = 5;
constexpr uint32_t kFirstLocation = 14;  // the parking areas are 14 to 19
constexpr uint32_t kAllStages = 0x3F;

bool g_load_started = false;
bool g_entered = false;

// The function `target`, called from the frame `sp`.
uint32_t Call(lifted::Regs& ctx, uint32_t sp, uint32_t target, uint32_t r3 = 0, uint32_t r4 = 0,
              uint32_t r5 = 0) {
  const uint64_t stack = ctx.r1.u64, link = ctx.lr;
  ctx.r1.u64 = sp;
  guest_call::InFrame(ctx, 128, 0, [&](uint32_t) {
    ctx.r3.u64 = r3;
    ctx.r4.u64 = r4;
    ctx.r5.u64 = r5;
    lifted::CallFromContext(ctx, target);
  });
  ctx.r1.u64 = stack;
  ctx.lr = link;
  return ctx.r3.u32;
}

bool GarageAsked() { return ITC_FLAG(garage) >= 1 && ITC_FLAG(garage) <= 72; }

// The car `id` put in the empty garage of `save` and selected, in its first color.
void AddFirstCar(lifted::Regs& ctx, uint32_t sp, uint32_t save, uint32_t id) {
  const uint64_t stack = ctx.r1.u64, link = ctx.lr;
  ctx.r1.u64 = sp;
  guest_call::InFrame(ctx, 2112, 0, [&](uint32_t frame) {
    const schema::Car car(frame + 96);  // 1,968 bytes
    Call(ctx, frame, kGarageCarReset, car.address);
    Call(ctx, frame, kSetModelAndClass, car.address, id);
    if (car.body_class() == 0xFFFF) {
      car.set_body_class(0);
    }
    car.set_paint_2(car.paint_pick());
    car.set_paint_pick(0);
    Call(ctx, frame, kGarageAdd, save, car.address);
    schema::CareerSave(save).set_selected_car(0);
    Call(ctx, frame, kPickFromCar, save);
  });
  ctx.r1.u64 = stack;
  ctx.lr = link;
}

}  // namespace

bool StartPlaceAsked() {
  return GarageAsked() || (ITC_FLAG(parking_area) >= 1 && ITC_FLAG(parking_area) <= 6);
}

uint32_t StartPlaceMode(lifted::Regs& ctx, uint32_t sp, uint32_t type) {
  if (!StartPlaceAsked() || g_entered) {
    return type;
  }
  // The save data and the data tables, which the title screen's load makes
  // while the Genki logo plays (TitleLoad::Start, WaitForArchive).
  if (!g_load_started) {
    g_load_started = true;
    Call(ctx, sp, kBootDataLoad, schema::TitleScreenGlobals::boot_data());
    return 0;
  }
  if (Call(ctx, sp, kArchiveQueueLength) != 0 || data_tables::IsLoading() != 0) {
    return 0;
  }
  const uint32_t save = guest::LoadU32(0x826C5B58);  // SaveData::Of(0)
  if (save == 0) {
    return 0;
  }
  g_entered = true;
  if (GarageAsked()) {
    AddFirstCar(ctx, sp, save, uint32_t(ITC_FLAG(garage)) - 1);
    ITC_LOG_INFO("garage: car {}, on a new game; nothing is saved", ITC_FLAG(garage));
    return kGarageMode;
  }
  schema::CareerSave(save).set_stages(kAllStages);
  Call(ctx, sp, kSetUpEvent, save, 0, kFirstLocation + uint32_t(ITC_FLAG(parking_area)) - 1);
  ITC_LOG_INFO("parking area: {}, on a new game; nothing is saved", ITC_FLAG(parking_area));
  return kParkingAreaMode;
}

}  // namespace hooks
