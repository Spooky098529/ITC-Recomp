#include "mods/loader.h"

#include <cstring>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#include "../mod_sdk/itc_mod.h"
#include "base/flags.h"
#include "base/log.h"
#include "guest.h"
#include "input/xinput.h"
#include "mods/mod_names.h"
#include "mods/mod_table.h"
#include "mods/ui.h"
#include "schema/car_physics.h"
#include "ui_movies/game.h"

ITC_FLAG_BOOL(enable_mods, false, "ITC",
              "Load the logic mods the mods setting lists (docs/logic-mods.md)");
ITC_FLAG_STRING(mods, "", "ITC",
                "The logic mods to load, in order: file names in the mods folder without their "
                "extension, separated by commas");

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

// A loaded mod: its api is the first member, so an api is its mod.
struct Mod {
  ItcModApi api;
  std::string name;
};

const std::string& NameOf(const ItcModApi* api) { return reinterpret_cast<const Mod*>(api)->name; }

bool g_loading = false;

int Hook(const ItcModApi* api, const char* name, ItcAnyFunction function, ItcAnyFunction* previous) {
  if (!g_loading) {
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
};

// The library at `path`, else null and why.
void* Open(const std::filesystem::path& path, std::string* error) {
#ifdef _WIN32
  // Its own folder searched for what it needs; no message boxes.
  const UINT mode = SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
  HMODULE library = LoadLibraryExW(path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
  const DWORD code = GetLastError();
  SetErrorMode(mode);
  if (!library) {
    *error = code == ERROR_BAD_EXE_FORMAT
                 ? "it's built for another kind of Windows program (64-bit or 32-bit)"
                 : "Windows error " + std::to_string(code);
  }
  return library;
#else
  void* library = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (!library) {
    const char* text = dlerror();
    *error = text ? text : "dlopen failed";
  }
  return library;
#endif
}

void* Symbol(void* library, const char* name) {
#ifdef _WIN32
  return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(library), name));
#else
  return dlsym(library, name);
#endif
}

void Close(void* library) {
#ifdef _WIN32
  FreeLibrary(static_cast<HMODULE>(library));
#else
  dlclose(library);
#endif
}

bool LoadOne(const std::filesystem::path& folder, const std::string& name) {
  // The mods' apis, kept for good: the mods keep pointers to them.
  static std::vector<std::unique_ptr<Mod>> loaded;
  if (!IsName(name)) {
    ITC_LOG_ERROR("mods: {} not loaded: not a file name", name);
    return false;
  }
  // (The setting is UTF-8.)
  const std::string file = name + kExtension;
  const std::filesystem::path path =
      folder / std::filesystem::path(std::u8string(file.begin(), file.end()));
  std::error_code ignored;
  if (!std::filesystem::exists(path, ignored)) {
    ITC_LOG_ERROR("mods: {} not loaded: there's no {}/{}", name, kFolder, file);
    return false;
  }
  std::string error;
  void* library = Open(path, &error);
  if (!library) {
    ITC_LOG_ERROR("mods: {} not loaded: {}", name, error);
    return false;
  }
  const auto version = reinterpret_cast<uint32_t (*)()>(Symbol(library, "itc_mod_api_version"));
  const auto init = reinterpret_cast<int (*)(const ItcModApi*)>(Symbol(library, "itc_mod_init"));
  if (!version || !init) {
    ITC_LOG_ERROR("mods: {} not loaded: not a mod (no ITC_MOD_INIT)", name);
    Close(library);
    return false;
  }
  if (const uint32_t built_for = version(); built_for != ITC_MOD_API_VERSION) {
    ITC_LOG_ERROR("mods: {} not loaded: built for mod API version {}, this is {}", name, built_for,
                  ITC_MOD_API_VERSION);
    Close(library);
    return false;
  }
  auto mod = std::make_unique<Mod>(Mod{kApi, name});
  const Table before = g_table;
  g_loading = true;
  const bool started = init(&mod->api) != 0;
  g_loading = false;
  if (!started) {
    g_table = before;
    ITC_LOG_ERROR("mods: {} not loaded: it refused to start", name);
    Close(library);
    return false;
  }
  ITC_LOG_INFO("mods: loaded {}", name);
  loaded.push_back(std::move(mod));
  return true;
}

}  // namespace

bool UiMovieHidden(uint32_t movie) {
  for (const uint32_t number : g_hidden_ui_movies) {
    if (guest::LoadU32(ui_movies::PairsFindKey(ui_movies::kMovieTable, number)) == movie) {
      return true;
    }
  }
  return false;
}

void Load(const std::filesystem::path& exe_dir) {
  if (!ITC_FLAG(enable_mods)) {
    return;
  }
  const std::vector<std::string> names = SplitNames(ITC_FLAG(mods));
  size_t loaded = 0;
  for (const std::string& name : names) {
    loaded += LoadOne(exe_dir / kFolder, name);
  }
  ITC_LOG_INFO("mods: {} of {} loaded", loaded, names.size());
}

}  // namespace mods
