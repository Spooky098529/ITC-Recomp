// Loads logic mods (docs/logic-mods.md): the libraries of the mods folder that
// itc.toml enables, in its order, each putting its functions in the table
// (mod_table.h).

#pragma once

#include <filesystem>

namespace mods {

// Once, after the settings are read and before the game's thread starts.
// Nothing without enable_mods. A mod that can't be loaded is logged and left out.
void Load(const std::filesystem::path& exe_dir);

}  // namespace mods
