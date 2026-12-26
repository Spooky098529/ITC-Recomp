// The `mods` setting's text and the mods' names, shared by the loader and
// itcconfig (docs/logic-mods.md). Plain C++, nothing of the game's.

#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace mods {

inline constexpr char kFolder[] = "mods";  // next to the executable
#ifdef _WIN32
inline constexpr char kSystem[] = "Windows";  // its library, in MOD.xml's <Code>
#else
inline constexpr char kSystem[] = "Linux";
#endif

// "a, b" as {"a", "b"}: empty names and repeats left out.
inline std::vector<std::string> SplitNames(std::string_view text) {
  std::vector<std::string> names;
  while (!text.empty()) {
    const size_t comma = text.find(',');
    std::string_view name = text.substr(0, comma);
    text.remove_prefix(comma == std::string_view::npos ? text.size() : comma + 1);
    const size_t first = name.find_first_not_of(" \t");
    if (first == std::string_view::npos) {
      continue;
    }
    name = name.substr(first, name.find_last_not_of(" \t") - first + 1);
    bool repeated = false;
    for (const std::string& other : names) {
      repeated |= other == name;
    }
    if (!repeated) {
      names.emplace_back(name);
    }
  }
  return names;
}

inline std::string JoinNames(const std::vector<std::string>& names) {
  std::string text;
  for (const std::string& name : names) {
    text += (text.empty() ? "" : ", ") + name;
  }
  return text;
}

// A folder's name alone, never a path out of the folder, and one the setting can hold.
inline bool IsName(std::string_view name) {
  return !name.empty() && name != "." && name != ".." &&
         name.find_first_of("/\\:,\"") == std::string_view::npos && name.front() != ' ' &&
         name.back() != ' ';
}

}  // namespace mods
