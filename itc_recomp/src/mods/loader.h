// Loads the mods of the mods folder that itc.toml enables, in its order: libraries
// (docs/logic-mods.md), each putting its functions in the table (mod_table.h), and
// folders with a MOD.xml (docs/data-mods.md), whose files are served in place of the
// archives'.

#pragma once

#include <cstdint>
#include <filesystem>

namespace mods {

// Once, after the settings are read and before the game's thread starts.
// Nothing without enable_mods. A mod that can't be loaded is logged and left out.
void Load(const std::filesystem::path& exe_dir);
// Whether Load loaded any (multiplayer isn't offered then).
bool AnyLoaded();

// The replaced files' lines of the archives' index changed to the mods' files. Once, in
// Archive::Init, with the index read and before the loader thread starts.
void ApplyFiles();
// The path (guest memory) of the file served for an archive id, or 0. Any thread.
uint32_t FindLooseFile(uint32_t id);

}  // namespace mods
