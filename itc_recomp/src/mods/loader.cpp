#include "mods/loader.h"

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

#include "base/flags.h"
#include "base/log.h"
#include "mods/api_functions.h"
#include "mods/mod_names.h"
#include "mods/mod_table.h"
#include "mods/overlay.h"

ITC_FLAG_BOOL(enable_mods, false, "ITC",
              "Load the logic mods the mods setting lists (docs/logic-mods.md)");
ITC_FLAG_STRING(mods, "", "ITC",
                "The logic mods to load, in order: file names in the mods folder without their "
                "extension, separated by commas");

namespace mods {
namespace {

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
  if (const uint32_t built_for = version();
      built_for < kOldestApiVersion || built_for > ITC_MOD_API_VERSION) {
    ITC_LOG_ERROR("mods: {} not loaded: built for mod API version {}, {} (this has {}, and takes {} on)",
                  name, built_for,
                  built_for > ITC_MOD_API_VERSION ? "it needs a newer version of the game"
                                                  : "too old: it needs an update from its author",
                  ITC_MOD_API_VERSION, kOldestApiVersion);
    Close(library);
    return false;
  }
  auto mod = std::make_unique<Mod>(Mod{ApiFunctions(), name, folder / std::filesystem::path(std::u8string(name.begin(), name.end()) + u8".cfg"), {}});
  const Table before = g_table;
  g_hooks_open = true;
  const bool started = init(&mod->api) != 0;
  g_hooks_open = false;
  if (!started) {
    g_table = before;
    ITC_LOG_ERROR("mods: {} not loaded: it refused to start", name);
    Close(library);
    return false;
  }
  ITC_LOG_INFO("mods: loaded {}", name);
  overlay::AddMod(mod.get());
  loaded.push_back(std::move(mod));
  return true;
}

}  // namespace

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
