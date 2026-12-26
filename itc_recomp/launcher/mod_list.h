// The Mods tab's list, for both launchers: the mods in the mods folder and the `mods`
// setting (docs/logic-mods.md, docs/data-mods.md). It never loads one, which would run its
// code before the player enabled it: what's shown comes from its MOD.xml.

#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace launcher {

struct ModEntry {
  std::string name;  // its folder's: the setting's
  bool enabled = false;
  bool missing = false;  // enabled, but its folder or MOD.xml is gone
  // From MOD.xml; the title is the name without one.
  std::string title, version, author, description;
  bool code = false;
  bool unknown_game = false;  // it has files, and doesn't say for which game
  std::string problems;  // why it won't load, or what won't
};

// The enabled ones first, in load order (`setting`: the mods setting's text), then the
// folder's others by name. `folder`: the launcher's own.
std::vector<ModEntry> ListMods(const std::filesystem::path& folder, const std::string& setting);
// The enabled ones, in order, as the setting's text.
std::string ModsSetting(const std::vector<ModEntry>& mods);
// Where they go, made if it isn't there.
std::filesystem::path ModsFolder(const std::filesystem::path& folder);
// Its folder, as the list shows it, and whether it has code.
std::string ModFile(const ModEntry& mod);
// The lines under the list for one of them.
std::string ModDetails(const ModEntry& mod);

inline constexpr char kModsNone[] = "There are no mods here yet.";

}  // namespace launcher
