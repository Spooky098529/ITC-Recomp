// The Mods tab's list, for both launchers: the logic mods in the mods folder and the
// `mods` setting (docs/logic-mods.md). It never loads one, which would run its code
// before the player enabled it: what's shown comes from the text file beside it.

#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace launcher {

struct ModEntry {
  std::string name;  // its file's, without the extension: the setting's
  bool enabled = false;
  bool missing = false;  // enabled, but its file is gone
  // From <name>.toml; the title is the name without one.
  std::string title, version, author, description;
};

// The enabled ones first, in load order (`setting`: the mods setting's text), then the
// folder's others by name. `folder`: the launcher's own.
std::vector<ModEntry> ListMods(const std::filesystem::path& folder, const std::string& setting);
// The enabled ones, in order, as the setting's text.
std::string ModsSetting(const std::vector<ModEntry>& mods);
// Where they go, made if it isn't there.
std::filesystem::path ModsFolder(const std::filesystem::path& folder);
// The lines under the list for one of them.
std::string ModDetails(const ModEntry& mod);

inline constexpr char kModsTrust[] =
    "Mods are programs, and can do anything on this PC that you can. Only use ones you trust.";
inline constexpr char kModsOrder[] =
    "Mods load from top to bottom. Where two change the same thing, the lower one has the last word.";
inline constexpr char kModsNone[] =
    "There are no mods here yet. Put them in the mods folder, then press Refresh.";

}  // namespace launcher
