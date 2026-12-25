#include "mods/api_functions.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <string_view>
#include <type_traits>

#include "base/log.h"
#include "camera_modes/camera_modes.h"
#include "cameras/precise_places.h"
#include "car_physics/vehicle_host.h"
#include "car_specs/car_specs.h"
#include "guest.h"
#include "input/xinput.h"
#include "mods/mod_table.h"
#include "mods/scene.h"
#include "mods/ui.h"
#include "schema/ai_drivers.h"
#include "schema/camera_modes.h"
#include "schema/car_draw.h"
#include "schema/car_physics.h"
#include "schema/career.h"
#include "schema/race_states.h"
#include "schema/scene_models.h"
#include "ui_movies/game.h"
#include "vehicle_accessors/vehicle_accessors.h"

namespace mods {
namespace {

// What mods are built against is what we have.
#include "mods/api_lock.inc"
static_assert(sizeof(ItcVehicle) == sizeof(schema::VehicleData));
static_assert(sizeof(ItcVehicleWheel) == sizeof(schema::VehicleWheelData));
static_assert(sizeof(ItcVehicleAxle) == sizeof(schema::VehicleAxleData));
static_assert(sizeof(ItcCarData) == sizeof(schema::CarDataData));
static_assert(sizeof(ItcCarDataAxle) == sizeof(schema::CarDataAxleData));

// The table's slots by name: the table is nothing but function pointers.
constexpr const char* kNames[] = {
#define ITC_MOD_NAME(returns, name, parameters) #name,
    ITC_MODDABLE_FUNCTIONS(ITC_MOD_NAME)
#undef ITC_MOD_NAME
};
constexpr const char* kSdkNames[] = {
#define ITC_MOD_NAME(returns, name, parameters, arguments) #name,
    ITC_MOD_FUNCTIONS(ITC_MOD_NAME)
#undef ITC_MOD_NAME
};
constexpr bool SameNames() {
  if (std::size(kNames) != std::size(kSdkNames)) {
    return false;
  }
  for (size_t i = 0; i < std::size(kNames); i++) {
    if (std::string_view(kNames[i]) != kSdkNames[i]) {
      return false;
    }
  }
  return true;
}
static_assert(SameNames(), "mod_table.h and mod_sdk/itc_mod.h list different functions");
static_assert(sizeof(Table) == std::size(kNames) * sizeof(ItcAnyFunction));

const std::string& NameOf(const ItcModApi* api) { return reinterpret_cast<const Mod*>(api)->name; }

int Hook(const ItcModApi* api, const char* name, ItcAnyFunction function, ItcAnyFunction* previous) {
  if (!g_hooks_open) {
    ITC_LOG_ERROR("mods: {}: {} not hooked: only ITC_MOD_INIT can hook", NameOf(api), name);
    return 0;
  }
  if (!function || !previous) {
    ITC_LOG_ERROR("mods: {}: {} not hooked: a null pointer", NameOf(api), name);
    return 0;
  }
  for (size_t i = 0; i < std::size(kNames); i++) {
    if (std::strcmp(kNames[i], name) == 0) {
      auto* slot = reinterpret_cast<uint8_t*>(&g_table) + i * sizeof(ItcAnyFunction);
      std::memcpy(previous, slot, sizeof(ItcAnyFunction));
      std::memcpy(slot, &function, sizeof(ItcAnyFunction));
      ITC_LOG_INFO("mods: {}: hooked {}", NameOf(api), name);
      return 1;
    }
  }
  ITC_LOG_ERROR("mods: {}: there's no function {} to hook", NameOf(api), name);
  return 0;
}

void Log(const ItcModApi* api, const char* text) { ITC_LOG_INFO("mod {}: {}", NameOf(api), text); }

int Pad(const ItcModApi*, uint32_t player, ItcPad* pad) {
  input::XInputGamepad read;
  if (!input::XInput_LastRead(player, &read)) {
    *pad = {};
    return 0;
  }
  const auto stick = [](int16_t v) { return v < 0 ? float(v) / 32768.0f : float(v) / 32767.0f; };
  *pad = {read.buttons,
          stick(read.thumb_lx),
          stick(read.thumb_ly),
          stick(read.thumb_rx),
          stick(read.thumb_ry),
          float(read.left_trigger) / 255.0f,
          float(read.right_trigger) / 255.0f};
  return 1;
}

void HideUiMovie(const ItcModApi*, uint32_t number, int hidden) {
  std::erase(g_hidden_ui_movies, number);
  if (hidden) {
    g_hidden_ui_movies.push_back(number);
  }
}

void KeepScene(const ItcModApi* api) {
  if (!g_hooks_open) {
    ITC_LOG_ERROR("mods: {}: keep_scene works only in ITC_MOD_INIT", NameOf(api));
    return;
  }
  scene::g_kept = true;
}

uint32_t GetScene(const ItcModApi*, const float low[3], const float high[3],
                  ItcTriangle* triangles, uint32_t most) {
  static_assert(sizeof(ItcTriangle) == sizeof(scene::Triangle));
  return scene::Near(low, high, reinterpret_cast<scene::Triangle*>(triangles), most);
}

// The car scene's models (its pool 7), whichever mode made them.
uint32_t GetCars(const ItcModApi*, ItcMatrix* cars, uint32_t most) {
  const schema::CarScene scene = schema::CarDrawGlobals::scene();
  if (scene.address == 0) {
    return 0;
  }
  uint32_t found = 0;
  const uint32_t count = scene.scene_models_count();
  for (uint32_t i = 0; i < count && found < most; i++) {
    const uint32_t model = vehicle_accessors::ScenePoolsGetB(scene.address, 7, i);
    if (model == 0) {
      continue;  // not in use
    }
    const uint32_t matrix = schema::SceneModel(model).matrix_address();
    float words[16];
    for (uint32_t k = 0; k < 16; k++) {
      words[k] = guest::LoadFloat(matrix + 4 * k);
    }
    static_assert(sizeof(words) == sizeof(ItcMatrix));
    std::memcpy(&cars[found++], words, sizeof(words));
  }
  return found;
}

constexpr uint32_t kMostMoney = 9999999;

// The career's save is player 0's.
uint32_t GetMoney(const ItcModApi*) {
  return schema::CareerSave(vehicle_accessors::SaveDataOf(0)).money();
}
uint32_t AddMoney(const ItcModApi*, int32_t amount) {
  const schema::CareerSave save(vehicle_accessors::SaveDataOf(0));
  save.set_money(uint32_t(std::clamp<int64_t>(int64_t(save.money()) + amount, 0, kMostMoney)));
  return save.money();
}
uint32_t GetDay(const ItcModApi*) {
  return schema::CareerSave(vehicle_accessors::SaveDataOf(0)).day();
}

constexpr uint32_t kCars = 72;  // the dealer's (CarDealer::BuildLists)

int CarUnlocked(const ItcModApi*, uint32_t save, uint32_t car) {
  if (car >= kCars) {
    return 0;
  }
  const uint32_t word = schema::CareerSave(save).reward_cars_address() + 4 * (car / 32);
  return int((guest::LoadU32(word) >> (car % 32)) & 1);
}
void UnlockCar(const ItcModApi* api, uint32_t save, uint32_t car, int unlocked) {
  if (car >= kCars) {
    ITC_LOG_ERROR("mods: {}: unlock_car: there's no car {}", NameOf(api), car);
    return;
  }
  const uint32_t word = schema::CareerSave(save).reward_cars_address() + 4 * (car / 32);
  const uint32_t bit = 1u << (car % 32);
  const uint32_t bits = guest::LoadU32(word);
  guest::StoreU32(word, unlocked ? bits | bit : bits & ~bit);
}

uint32_t CarSpec(const ItcModApi*, uint32_t car) {
  const uint32_t params = guest::LoadU32(0x826C2E48);  // (made at boot: Params::Init)
  return car < kCars && params ? car_specs::GetCarSpec(car) : 0;
}

// AwardPrize's block: the opponents' +4, the distance's +8, the factor +12, their
// product +16, the first wins' +20, then the further lines, the first at +28 and +160
// more, 8 bytes apart from +36.
uint32_t PrizeExtra(uint32_t block, uint32_t i) { return block + (i == 0 ? 28 : 28 + 8 * i); }

void GetRacePrize(const ItcModApi*, uint32_t block, ItcRacePrize* prize) {
  *prize = {};
  prize->opponents = guest::LoadU32(block + 4);
  prize->distance = guest::LoadU32(block + 8);
  prize->streak_factor = guest::LoadFloat(block + 12);
  prize->first_wins = guest::LoadU32(block + 20);
  prize->extra_count = std::min(1 + guest::LoadU32(block + 160), uint32_t(ITC_MOST_PRIZE_EXTRAS));
  for (uint32_t i = 0; i < prize->extra_count; i++) {
    prize->extras[i] = guest::LoadU32(PrizeExtra(block, i));
  }
}

void SetRacePrize(const ItcModApi*, uint32_t block, const ItcRacePrize* prize) {
  const auto store = [&](uint32_t at, uint32_t value) {
    guest::StoreU32(at, std::min(value, kMostMoney));
  };
  store(block + 4, prize->opponents);
  store(block + 8, prize->distance);
  guest::StoreFloat(block + 12, prize->streak_factor);
  // (As the game: cut to a whole number. One that isn't a number gives 0.)
  const float sum = float(guest::LoadU32(block + 4) + guest::LoadU32(block + 8)) * prize->streak_factor;
  store(block + 16, sum > 0 ? uint32_t(std::min(sum, float(kMostMoney))) : 0);
  store(block + 20, prize->first_wins);
  const uint32_t count = std::min(1 + guest::LoadU32(block + 160), uint32_t(ITC_MOST_PRIZE_EXTRAS));
  for (uint32_t i = 0; i < count; i++) {
    store(PrizeExtra(block, i), prize->extras[i]);
  }
}

void GetCondition(const ItcModApi*, uint32_t condition, ItcCondition* values) {
  values->wanted = int16_t(guest::LoadU16(condition));
  values->kind = int16_t(guest::LoadU16(condition + 2));
  for (uint32_t i = 0; i < 4; i++) {
    values->arguments[i] = int32_t(guest::LoadU32(condition + 4 + 4 * i));
  }
}

void GetRace(const ItcModApi*, uint64_t machine, ItcRace* race) {
  *race = {};
  const schema::RaceData data = schema::RaceStatesGlobals::race_data();
  const uint32_t results = schema::RaceStates(uint32_t(machine)).progress().results_address();
  race->kind = data.kind();
  race->replay = (data.flags() & 0x80) != 0;
  // (The results record: its count, 972-byte entries, the outcome +3920 and finish +3924.)
  if (guest::LoadU32(results + 3920) == 1) {
    race->finish = guest::LoadU32(results + 3924);
  }
  race->racer_count = std::min(guest::LoadU32(results), uint32_t(ITC_MOST_RACERS));
  for (uint32_t i = 0; i < race->racer_count; i++) {
    const uint32_t entry = results + 4 + 972 * i;
    race->racers[i] = {int32_t(guest::LoadU32(entry + 4)),
                       guest::LoadU32(entry + 8),
                       float(guest::LoadU32(entry + 12)) / 30.0f,
                       int32_t(guest::LoadU32(entry + 784)),
                       guest::LoadFloat(entry + 800),
                       guest::LoadU32(entry + 808),
                       guest::LoadU32(entry + 812),
                       guest::LoadFloat(entry + 824)};
  }
}

void GetInput(const ItcModApi*, uint32_t input, ItcInput* values) {
  const schema::CarInput from(input);
  const auto read = [](uint16_t value) { return float(int16_t(value)) / 32767.0f; };
  *values = {read(from.throttle()), read(from.brake()), read(from.steering()),
             read(from.handbrake())};
}

void SetInput(const ItcModApi*, uint32_t input, const ItcInput* values) {
  const schema::CarInput to(input);
  const auto write = [](float value, float least) {
    // (What isn't a number is 0.)
    return uint16_t(value == value ? std::lround(std::clamp(value, least, 1.0f) * 32767.0f) : 0);
  };
  to.set_throttle(write(values->throttle, 0.0f));
  to.set_brake(write(values->brake, 0.0f));
  to.set_steering(write(values->steering, -1.0f));
  to.set_handbrake(write(values->handbrake, 0.0f));
}

void GetCamera(const ItcModApi*, uint32_t camera, ItcCamera* values) {
  const schema::Viewport viewport = schema::ChaseCamera(camera).viewport();
  for (uint32_t i = 0; i < 3; i++) {
    values->eye[i] = guest::LoadFloat(viewport.eye_address() + 4 * i);
    values->target[i] = guest::LoadFloat(viewport.target_address() + 4 * i);
  }
  values->fov = camera_modes::ChaseFov(camera);
}

void SetCamera(const ItcModApi*, uint32_t camera, const ItcCamera* values) {
  const schema::Viewport viewport = schema::ChaseCamera(camera).viewport();
  const auto place = [](uint32_t to, const float (&point)[3]) {
    bool same = true;
    for (uint32_t i = 0; i < 3; i++) {
      same = same && guest::LoadFloat(to + 4 * i) == point[i];
      guest::StoreFloat(to + 4 * i, point[i]);
    }
    if (!same && cameras::precise::Wanted()) {
      namespace precise = cameras::precise;
      precise::Note(to, precise::Rounded(precise::LoadPoint(to)));
    }
  };
  place(viewport.eye_address(), values->eye);
  place(viewport.target_address(), values->target);
  if (values->fov != camera_modes::ChaseFov(camera)) {
    camera_modes::SetChaseFov(camera, values->fov);
  }
}

ItcVehicle* RacerVehicle(const ItcModApi*, uint32_t racer) {
  const uint32_t vehicle = vehicle_accessors::VehicleGet(racer);
  return vehicle ? reinterpret_cast<ItcVehicle*>(car_physics::HVehicle(vehicle)) : nullptr;
}

ItcAiDriver RacerDriver(const ItcModApi*, uint32_t racer) {
  const uint32_t drivers = schema::AiDriversGlobals::drivers().address;
  return drivers && racer < 7 ? drivers + 6160 * racer : 0;
}

void GetAiSkill(const ItcModApi*, ItcAiDriver address, ItcAiSkill* skill) {
  const schema::AiDriver driver(address);
  const schema::AiSkill from(driver.skill_address());
  const uint32_t profile = driver.profile().address;
  *skill = {profile ? int32_t(schema::AiProfile(profile).key()) : -1, int16_t(from.speed()),
            int16_t(from.throttle_cap()), int16_t(from.corner()), int16_t(from.speed_scale())};
}

void SetAiSkill(const ItcModApi*, ItcAiDriver address, const ItcAiSkill* skill) {
  const schema::AiSkill to(schema::AiDriver(address).skill_address());
  const auto halfword = [](int32_t value) { return uint16_t(std::clamp(value, -32768, 32767)); };
  to.set_speed(halfword(skill->top_speed));
  to.set_throttle_cap(halfword(skill->throttle_limit));
  to.set_corner(halfword(skill->cornering));
  to.set_speed_scale(halfword(skill->pace));
}

int AddIfOpen(const ItcModApi* api, const char* label, Option option) {
  if (!g_hooks_open) {
    ITC_LOG_ERROR("mods: {}: options are added only in ITC_MOD_INIT", NameOf(api));
    return 0;
  }
  option.label = label ? label : "";
  // (Every api is its mod's first member, and the mod isn't const.)
  return AddOption(*reinterpret_cast<Mod*>(const_cast<ItcModApi*>(api)), std::move(option));
}

int OptionCheckbox(const ItcModApi* api, const char* label, int32_t* value) {
  Option o{Option::Kind::kCheckbox};
  o.whole = value;
  return AddIfOpen(api, label, std::move(o));
}

int OptionSlider(const ItcModApi* api, const char* label, float* value, float least, float most) {
  Option o{Option::Kind::kSlider};
  o.number = value;
  o.least = least;
  o.most = most;
  return AddIfOpen(api, label, std::move(o));
}

int OptionNumber(const ItcModApi* api, const char* label, int32_t* value, int32_t least,
                 int32_t most) {
  Option o{Option::Kind::kNumber};
  o.whole = value;
  o.least = float(least);
  o.most = float(most);
  return AddIfOpen(api, label, std::move(o));
}

int OptionSliderWhole(const ItcModApi* api, const char* label, int32_t* value, int32_t least,
                      int32_t most) {
  Option o{Option::Kind::kWholeSlider};
  o.whole = value;
  o.least = float(least);
  o.most = float(most);
  return AddIfOpen(api, label, std::move(o));
}

int OptionChoice(const ItcModApi* api, const char* label, int32_t* value, const char* const* names,
                 uint32_t count) {
  Option o{Option::Kind::kChoice};
  o.whole = names && count ? value : nullptr;
  for (uint32_t i = 0; o.whole && i < count; i++) {
    o.choices.emplace_back(names[i] ? names[i] : "");
  }
  o.most = count ? float(count - 1) : 0.0f;
  return AddIfOpen(api, label, std::move(o));
}

int OptionButton(const ItcModApi* api, const char* label, void (*pressed)(void)) {
  Option o{Option::Kind::kButton};
  o.pressed = pressed;
  return AddIfOpen(api, label, std::move(o));
}

constexpr ItcModApi kApi = {
    .version = ITC_MOD_API_VERSION,
    .hook = Hook,
    .log = Log,
    .load_u8 = [](const ItcModApi*, uint32_t a) { return guest::LoadU8(a); },
    .load_u16 = [](const ItcModApi*, uint32_t a) { return guest::LoadU16(a); },
    .load_u32 = [](const ItcModApi*, uint32_t a) { return guest::LoadU32(a); },
    .load_float = [](const ItcModApi*, uint32_t a) { return guest::LoadFloat(a); },
    .store_u8 = [](const ItcModApi*, uint32_t a, uint8_t v) { guest::StoreU8(a, v); },
    .store_u16 = [](const ItcModApi*, uint32_t a, uint16_t v) { guest::StoreU16(a, v); },
    .store_u32 = [](const ItcModApi*, uint32_t a, uint32_t v) { guest::StoreU32(a, v); },
    .store_float = [](const ItcModApi*, uint32_t a, float v) { guest::StoreFloat(a, v); },
    .pad = Pad,
    .hide_ui_movie = HideUiMovie,
    .keep_scene = KeepScene,
    .get_scene = GetScene,
    .get_cars = GetCars,
    .get_money = GetMoney,
    .add_money = AddMoney,
    .get_day = GetDay,
    .car_unlocked = CarUnlocked,
    .unlock_car = UnlockCar,
    .car_spec = CarSpec,
    .get_race_prize = GetRacePrize,
    .set_race_prize = SetRacePrize,
    .get_condition = GetCondition,
    .get_race = GetRace,
    .get_input = GetInput,
    .set_input = SetInput,
    .get_camera = GetCamera,
    .set_camera = SetCamera,
    .racer_vehicle = RacerVehicle,
    .racer_driver = RacerDriver,
    .get_ai_skill = GetAiSkill,
    .set_ai_skill = SetAiSkill,
    .option_checkbox = OptionCheckbox,
    .option_slider = OptionSlider,
    .option_slider_whole = OptionSliderWhole,
    .option_number = OptionNumber,
    .option_choice = OptionChoice,
    .option_button = OptionButton,
};

}  // namespace

const ItcModApi& ApiFunctions() { return kApi; }

bool UiMovieHidden(uint32_t movie) {
  for (const uint32_t number : g_hidden_ui_movies) {
    if (guest::LoadU32(ui_movies::PairsFindKey(ui_movies::kMovieTable, number)) == movie) {
      return true;
    }
  }
  return false;
}

}  // namespace mods
