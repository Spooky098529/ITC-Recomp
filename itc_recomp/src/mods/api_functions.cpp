#include "mods/api_functions.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <string_view>

#include "base/log.h"
#include "guest.h"
#include "input/xinput.h"
#include "mods/mod_table.h"
#include "mods/scene.h"
#include "mods/ui.h"
#include "schema/ai_drivers.h"
#include "schema/car_draw.h"
#include "schema/car_physics.h"
#include "schema/scene_models.h"
#include "ui_movies/game.h"
#include "vehicle_accessors/vehicle_accessors.h"

namespace mods {
namespace {

// What mods are built against is what we have.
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
    .get_ai_skill = GetAiSkill,
    .set_ai_skill = SetAiSkill,
    .option_checkbox = OptionCheckbox,
    .option_slider = OptionSlider,
    .option_slider_whole = OptionSliderWhole,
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
