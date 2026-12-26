// The functions mods call (ItcModApi, mod_sdk/itc_mod.h): all of them are in
// api_functions.cpp. To add one: declare it at the end of ItcModApi, write it there,
// put it in kApi and run tools/mod_api_lock.py.

#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "../mod_sdk/itc_mod.h"
#include "mods/options.h"

namespace mods {

// The oldest version of the API whose mods still work: raised only when something a mod
// built for it relies on is gone (docs/logic-mods.md, "Keeping old mods working").
inline constexpr uint32_t kOldestApiVersion = 2;
static_assert(kOldestApiVersion <= ITC_MOD_API_VERSION);

// A mod: its api is the first member, so the api a mod passes back is its Mod.
struct Mod {
  ItcModApi api;
  std::string name;
  std::filesystem::path options_file;  // mods/<name>.toml
  std::vector<Option> options;
};

// What a new mod's api is.
const ItcModApi& ApiFunctions();

// Set while a mod's ITC_MOD_INIT runs: the only time hook works.
inline bool g_hooks_open = false;

}  // namespace mods
