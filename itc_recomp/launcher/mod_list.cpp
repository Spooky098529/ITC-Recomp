#include "mod_list.h"

#include <algorithm>
#include <system_error>

#include "mods/mod_names.h"
#include "config_file.h"

namespace launcher {
namespace {

std::filesystem::path FromUtf8(const std::string& text) {
  return std::filesystem::path(std::u8string(text.begin(), text.end()));
}
std::string ToUtf8(const std::filesystem::path& path) {
  const std::u8string text = path.u8string();
  return std::string(text.begin(), text.end());
}

std::string Lower(std::string text) {
  for (char& c : text) {
    if (c >= 'A' && c <= 'Z') {
      c = char(c - 'A' + 'a');
    }
  }
  return text;
}

bool IsLibrary(const std::filesystem::path& path) {
#ifdef _WIN32
  return Lower(ToUtf8(path.extension())) == mods::kExtension;
#else
  return path.extension() == mods::kExtension;
#endif
}

ModEntry Describe(const std::filesystem::path& mods_folder, const std::string& name) {
  ModEntry mod;
  mod.name = name;
  ConfigFile text;
  std::string ignored;
  text.Load(mods_folder / FromUtf8(name + ".toml"), &ignored);
  mod.title = text.Get("", "name").value_or("");
  if (mod.title.empty()) {
    mod.title = name;
  }
  mod.version = text.Get("", "version").value_or("");
  mod.author = text.Get("", "author").value_or("");
  mod.description = text.Get("", "description").value_or("");
  return mod;
}

}  // namespace

std::vector<ModEntry> ListMods(const std::filesystem::path& folder, const std::string& setting) {
  const std::filesystem::path mods_folder = folder / mods::kFolder;
  std::vector<std::string> found;
  std::error_code error;
  for (std::filesystem::directory_iterator it(mods_folder, error), end; !error && it != end;
       it.increment(error)) {
    std::error_code ignored;
    const std::string name = ToUtf8(it->path().stem());
    // (A name the setting can't hold can't be enabled.)
    if (IsLibrary(it->path()) && it->is_regular_file(ignored) && mods::IsName(name)) {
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
    } else {
      std::error_code ignored;  // (Windows: a file whose name's case differs is still it)
      mod.missing = !mods::IsName(name) ||
                    !std::filesystem::exists(mods_folder / FromUtf8(name + mods::kExtension), ignored);
      if (!mod.missing) {
        std::erase_if(found, [&](const std::string& other) { return Lower(other) == Lower(name); });
      }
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

std::string ModDetails(const ModEntry& mod) {
  const std::string file = std::string(mods::kFolder) + "/" + mod.name + mods::kExtension;
  if (mod.missing) {
    return "Its file, " + file + ", is missing. Uncheck it, or put the file back.";
  }
  return (mod.description.empty() ? "" : mod.description + "\n") + "File: " + file;
}

}  // namespace launcher
