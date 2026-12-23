// --parking_area=1 to 6, for testing: the boot goes to a parking area
// (docs/functions/location-screen.md) in place of the title screen. It does
// what the race menu does before one (RaceMenu::StartEvent): Career::SetUpEvent
// for the location, here on the new game the save data starts as, with every
// stage of the career reached so that each location has opponents. No save is
// loaded, and saves::Write writes none with the flag on.
//
// --garage: the same to the career's garage (docs/functions/type2-mode.md),
// but with the player's save loaded; without one, on a new game with a car in
// it, put there as CarDealer::Buy does a first one (with an empty garage the
// mode opens the car dealer). --car_stand=6 or 7: the same to Time Attack's
// and Free Run's menus (docs/functions/type6-type7-modes.md).
//
// --attract_race: straight to an attract race, set up as the title screen does after its idle
// wait (TitleScreen::SetUpAttractRace), with --attract_seed's seed when it's given.

#include "hooks/start_place.h"

#include <chrono>

#include "base/flags.h"
#include "base/log.h"
#include "data_tables/data_tables.h"
#include "hooks/guest_call.h"
#include "saves/saves.h"
#include "schema/career.h"
#include "schema/race_overlays.h"
#include "schema/race_setup.h"
#include "schema/title_screen.h"

ITC_FLAG_INT32(parking_area, 0, "ITC",
               "Testing: start in one of the career's parking areas (1 Shiodome, 2 Kyobashi, "
               "3 Tatsumi, 4 Shibaura, 5 Shibuya, 6 Yoyogi) on a new game with every rival "
               "stage reached. Your save isn't loaded, and nothing is saved (0 = off)");
ITC_FLAG_BOOL(garage, false, "ITC",
              "Testing: start in the career's garage with your save loaded (a new game with a car "
              "if there's none). Nothing is saved");

ITC_FLAG_INT32(car_stand, 0, "ITC",
               "Testing: start in the menu of Time Attack (6) or Free Run (7), the game's modes of those "
               "numbers, with your save loaded as with --garage (0 = off)");

ITC_FLAG_BOOL(attract_race, false, "ITC",
              "Testing: start in an attract race (AI cars, no input), without the logos and the "
              "title screen; --attract_seed picks the same one every run");

ITC_FLAG_DECLARE(int32_t, attract_seed);

namespace hooks {

namespace {

constexpr uint32_t kProgressClear = 0x82113BD8;        // Progress::Clear
constexpr uint32_t kProgressSetDefaults = 0x82113E60;  // Progress::SetDefaults
constexpr uint32_t kPlayTimeMark = 0x82111628;         // PlayTime::Mark
constexpr uint32_t kSetUpEvent = 0x82114268;    // Career::SetUpEvent
constexpr uint32_t kBootDataLoad = 0x82106618;  // the data load at boot (data-load.md)
constexpr uint32_t kArchiveQueueLength = 0x8209D7B0;
constexpr uint32_t kGarageCarReset = 0x82110448;    // GarageCar::Reset
constexpr uint32_t kSetModelAndClass = 0x821104D8;  // Car::SetModelAndClass
constexpr uint32_t kGarageAdd = 0x82116CE0;         // Garage::Add
constexpr uint32_t kPickFromCar = 0x82115CC0;       // Career::PickFromCar
constexpr uint32_t kSetUpAttractRace = 0x82222038;  // TitleScreen::SetUpAttractRace
constexpr uint32_t kRaceMode = 1;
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

bool StandAsked() { return ITC_FLAG(car_stand) == 6 || ITC_FLAG(car_stand) == 7; }
bool GarageAsked() { return ITC_FLAG(garage) || StandAsked(); }
// The mode the garage's flags ask for: 2, or --car_stand's.
uint32_t GarageMode() { return StandAsked() ? uint32_t(ITC_FLAG(car_stand)) : kGarageMode; }

// The player's save into the save data, as the game's own load leaves it. False if there's none,
// or it has no car (the game takes none of those either: LoadPage::Wait).
bool LoadSave(uint32_t save) {
  constexpr uint32_t kBytes = 129400;
  const auto bytes = saves::Read("TXR_DATA_1", kBytes);
  if (!bytes || bytes->size() != kBytes) {
    return false;
  }
  const uint32_t cars = schema::CareerSave(save).garage_count_address() - save;
  if ((*bytes)[cars] == 0 && (*bytes)[cars + 1] == 0) {
    return false;
  }
  for (uint32_t i = 0; i < kBytes; i++) {
    guest::StoreU8(save + i, (*bytes)[i]);
  }
  return true;
}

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
  return ITC_FLAG(attract_race) || GarageAsked() ||
         (ITC_FLAG(parking_area) >= 1 && ITC_FLAG(parking_area) <= 6);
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
  if (ITC_FLAG(attract_race)) {
    // The boot takes the same steps every run, so without a seed the clock's: the title's wait
    // no longer varies the pick.
    const int32_t asked = ITC_FLAG(attract_seed);
    const uint32_t seed =
        asked >= 0 ? uint32_t(asked)
                   : uint32_t(std::chrono::system_clock::now().time_since_epoch().count() / 1000);
    schema::RaceOverlaysGlobals::set_rand_seed(seed);
    Call(ctx, sp, kSetUpAttractRace);
    ITC_LOG_INFO("attract race: set up at boot, random seed {}", seed);
    return kRaceMode;
  }
  if (GarageAsked() && LoadSave(save)) {
    Call(ctx, sp, kPlayTimeMark, save);
    ITC_LOG_INFO("garage: your save loaded; nothing is saved");
    return GarageMode();
  }
  // As the title's career menu starts a new game: the save data was made before the tables of
  // what's unlocked at the start (its stickers: with none the sticker page never ends its search).
  Call(ctx, sp, kProgressClear, save);
  Call(ctx, sp, kProgressSetDefaults, save);
  if (GarageAsked()) {
    AddFirstCar(ctx, sp, save, 0);
    ITC_LOG_INFO("garage: no save with a car: a new game with one; nothing is saved");
    return GarageMode();
  }
  schema::CareerSave(save).set_stages(kAllStages);
  Call(ctx, sp, kSetUpEvent, save, 0, kFirstLocation + uint32_t(ITC_FLAG(parking_area)) - 1);
  ITC_LOG_INFO("parking area: {}, on a new game; nothing is saved", ITC_FLAG(parking_area));
  return kParkingAreaMode;
}

}  // namespace hooks
