#include "mod_list.h"

#include <algorithm>
#include <system_error>

#include "mods/mod_names.h"
#include "mods/mod_xml.h"

namespace launcher {
namespace {

using mods::FromUtf8;
using mods::ToUtf8;

std::string Lower(std::string text) {
  for (char& c : text) {
    if (c >= 'A' && c <= 'Z') {
      c = char(c - 'A' + 'a');
    }
  }
  return text;
}

bool IsMod(const std::filesystem::path& mods_folder, const std::string& name) {
  return mods::IsName(name) &&
         !mods::FileIn(mods_folder / FromUtf8(name), mods::kManifestFile).empty();
}

ModEntry Describe(const std::filesystem::path& mods_folder, const std::string& name) {
  ModEntry mod;
  mod.name = mod.title = name;
  if (!IsMod(mods_folder, name)) {
    mod.missing = true;
    return mod;
  }
  const std::filesystem::path folder = mods_folder / FromUtf8(name);
  std::string text;
  std::vector<std::string> errors;
  mods::xml::ReadFile(mods::FileIn(folder, mods::kManifestFile), &text);
  const mods::Manifest manifest = mods::ParseManifest(text, &errors);
  if (!manifest.name.empty()) {
    mod.title = manifest.name;
  }
  mod.version = manifest.version;
  mod.author = manifest.author;
  mod.description = manifest.description;
  mod.code = manifest.code;
  mod.unknown_game = manifest.UnknownGame();
  if (!manifest.library.empty() && mods::FileIn(folder, manifest.library).empty()) {
    errors.push_back("its code, " + manifest.library + ", isn't there");
  }
  if (!errors.empty()) {
    mod.problems = "Won't load: " + mods::List(errors) + ".";
  } else if (!manifest.unsupported.empty()) {
    mod.problems = "This version doesn't load its " + mods::List(manifest.unsupported) + ".";
  }
  if (mod.unknown_game) {
    mod.problems += std::string(mod.problems.empty() ? "" : " ") +
                    "Unknown game: if it was made for Shutokou Battle X, it may replace the wrong files.";
  }
  return mod;
}

}  // namespace

std::vector<ModEntry> ListMods(const std::filesystem::path& folder, const std::string& setting) {
  const std::filesystem::path mods_folder = folder / mods::kFolder;
  std::vector<std::string> found;
  std::error_code error;
  for (std::filesystem::directory_iterator it(mods_folder, error), end; !error && it != end;
       it.increment(error)) {
    // (A name the setting can't hold can't be enabled.)
    if (const std::string name = ToUtf8(it->path().filename()); IsMod(mods_folder, name)) {
      found.push_back(name);
    }
  }
  std::sort(found.begin(), found.end(), [](const std::string& a, const std::string& b) {
    const std::string x = Lower(a), y = Lower(b);
    return x != y ? x < y : a < b;
  });
  std::vector<ModEntry> list;
  for (const std::string& name : mods::SplitNames(setting)) {
    ModEntry mod = Describe(mods_folder, name);
    mod.enabled = true;
    const auto at = std::find(found.begin(), found.end(), name);
    if (at != found.end()) {
      found.erase(at);
    } else if (!mod.missing) {
      // (Windows: a folder whose name's case differs is still it)
      std::erase_if(found, [&](const std::string& other) { return Lower(other) == Lower(name); });
    }
    list.push_back(std::move(mod));
  }
  for (const std::string& name : found) {
    list.push_back(Describe(mods_folder, name));
  }
  return list;
}

std::string ModsSetting(const std::vector<ModEntry>& list) {
  std::vector<std::string> names;
  for (const ModEntry& mod : list) {
    if (mod.enabled) {
      names.push_back(mod.name);
    }
  }
  return mods::JoinNames(names);
}

std::filesystem::path ModsFolder(const std::filesystem::path& folder) {
  const std::filesystem::path path = folder / mods::kFolder;
  std::error_code ignored;
  std::filesystem::create_directories(path, ignored);
  return path;
}

std::string ModFile(const ModEntry& mod) {
  return std::string(mods::kFolder) + "/" + mod.name + "/" + (mod.code ? " (has code)" : "");
}

std::string ModDetails(const ModEntry& mod) {
  if (mod.missing) {
    return "Its folder, " + ModFile(mod) + ", is missing or has no MOD.xml. Uncheck it, or put it back.";
  }
  return mod.problems + (mod.problems.empty() || mod.description.empty() ? "" : " ") +
         mod.description;
}

}  // namespace launcher
