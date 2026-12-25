// The functions mods call (ItcModApi, mod_sdk/itc_mod.h): all of them are in
// api_functions.cpp. To add one: declare it in ItcModApi, write it there and put
// it in kApi.

#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "../mod_sdk/itc_mod.h"
#include "mods/options.h"

namespace mods {

// A mod: its api is the first member, so the api a mod passes back is its Mod.
struct Mod {
  ItcModApi api;
  std::string name;
  std::filesystem::path options_file;  // mods/<name>.cfg
  std::vector<Option> options;
};

// What a new mod's api is.
const ItcModApi& ApiFunctions();

// Set while a mod's ITC_MOD_INIT runs: the only time hook works.
inline bool g_hooks_open = false;

}  // namespace mods
