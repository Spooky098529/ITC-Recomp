// A mod's MOD.xml, and the little XML it and BUILD.xml need, shared by the
// loader and itcconfig (docs/data-mods.md). The format is SBX PC's, with our <Code>.
// Plain C++, nothing of the game's.

#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "mods/mod_names.h"

namespace mods {

inline constexpr char kManifestFile[] = "MOD.xml";

// Paths as UTF-8, whatever Windows' code page is.
inline std::filesystem::path FromUtf8(std::string_view text) {
  return std::filesystem::path(std::u8string(text.begin(), text.end()));
}
inline std::string ToUtf8(const std::filesystem::path& path) {
  const std::u8string text = path.u8string();
  return std::string(text.begin(), text.end());
}

inline std::string Upper(std::string text) {
  for (char& c : text) {
    c = char(std::toupper(static_cast<unsigned char>(c)));
  }
  return text;
}

// `relative` (either slash) under `dir`, each part matched whatever its case; empty when it
// isn't there or would leave `dir`.
inline std::filesystem::path Resolve(const std::filesystem::path& dir, std::string relative) {
  std::replace(relative.begin(), relative.end(), '\\', '/');
  if (relative.empty() || relative.front() == '/' || relative.find(':') != std::string::npos) {
    return {};
  }
  std::filesystem::path path = dir;
  for (size_t start = 0; start < relative.size();) {
    const size_t end = std::min(relative.find('/', start), relative.size());
    const std::string part = relative.substr(start, end - start);
    start = end + 1;
    if (part.empty() || part == ".") {
      continue;
    }
    if (part == "..") {
      return {};
    }
    std::error_code error;
    if (std::filesystem::exists(path / FromUtf8(part), error)) {
      path /= FromUtf8(part);
      continue;
    }
    std::filesystem::path found;
    for (std::filesystem::directory_iterator it(path, error), stop; !error && it != stop;
         it.increment(error)) {
      if (Upper(ToUtf8(it->path().filename())) == Upper(part)) {
        found = it->path();
        break;
      }
    }
    if (found.empty()) {
      return {};
    }
    path = found;
  }
  return path;
}

// The same, only a file.
inline std::filesystem::path FileIn(const std::filesystem::path& dir, const std::string& relative) {
  const std::filesystem::path path = Resolve(dir, relative);
  std::error_code error;
  return !path.empty() && std::filesystem::is_regular_file(path, error) ? path
                                                                        : std::filesystem::path();
}

namespace xml {

// A file's text without its comments; false if it can't be read.
inline bool ReadFile(const std::filesystem::path& file, std::string* text) {
  std::ifstream in(file, std::ios::binary);
  if (!in) {
    return false;
  }
  text->assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  for (size_t start; (start = text->find("<!--")) != std::string::npos;) {
    const size_t end = text->find("-->", start);
    text->erase(start, end == std::string::npos ? std::string::npos : end + 3 - start);
  }
  return true;
}

inline std::string Unescape(std::string_view text) {
  constexpr std::pair<std::string_view, char> kEscapes[] = {
      {"&quot;", '"'}, {"&apos;", '\''}, {"&lt;", '<'}, {"&gt;", '>'}, {"&amp;", '&'}};
  std::string out;
  while (!text.empty()) {
    size_t used = 1;
    char c = text.front();
    for (const auto& [code, character] : kEscapes) {
      if (text.starts_with(code)) {
        used = code.size();
        c = character;
        break;
      }
    }
    out += c;
    text.remove_prefix(used);
  }
  return out;
}

// `head`: the opening tag, from < to >. `body`: up to the closing one.
struct Element {
  std::string head, body;
};

// The elements called `tag`; ones inside another of the same name stay in its body.
inline std::vector<Element> Elements(const std::string& text, const std::string& tag) {
  std::vector<Element> found;
  for (size_t at = 0; (at = text.find("<" + tag, at)) != std::string::npos;) {
    const size_t after = at + 1 + tag.size();
    const char next = after < text.size() ? text[after] : '\0';
    if (!std::isspace(static_cast<unsigned char>(next)) && next != '>' && next != '/') {
      at = after;  // a longer name
      continue;
    }
    const size_t close = text.find('>', after);
    if (close == std::string::npos) {
      break;
    }
    Element element;
    element.head = text.substr(at, close + 1 - at);
    at = close + 1;
    if (text[close - 1] != '/') {
      const std::string closing = "</" + tag + ">";
      const size_t end = std::min(text.find(closing, at), text.size());
      element.body = text.substr(at, end - at);
      at = std::min(end + closing.size(), text.size());
    }
    found.push_back(std::move(element));
  }
  return found;
}

// An attribute of an element's head; empty without it.
inline std::string Attribute(const std::string& head, const std::string& name) {
  const std::string start = name + "=\"";
  for (size_t at = 0; (at = head.find(start, at)) != std::string::npos; at += start.size()) {
    if (at == 0 || !std::isspace(static_cast<unsigned char>(head[at - 1]))) {
      continue;  // the end of a longer name
    }
    const size_t value = at + start.size(), end = head.find('"', value);
    return end == std::string::npos ? std::string()
                                    : Unescape(std::string_view(head).substr(value, end - value));
  }
  return {};
}

}  // namespace xml

struct Manifest {
  std::string id, name, version, author, description;
  std::string game;  // empty: it doesn't say, and loads with a warning
  std::vector<std::string> needs, after, conflicts;  // <Requires>, <After>, <Conflicts>
  std::string build, build_crs;                      // <Build>'s and <BuildCrs>'s folders
  bool code = false;                                 // it has a <Code>
  std::string library;                               // this system's in it, from the mod's folder
  std::vector<std::string> unsupported;              // what it has that this version doesn't load

  // Its files may be numbered for another game. (Code alone has no numbers.)
  bool UnknownGame() const { return game.empty() && !(build.empty() && build_crs.empty()); }
};

// SBX PC's rule for a mod's Id.
inline bool IsId(const std::string& id) {
  return !id.empty() && id.size() <= 64 && std::all_of(id.begin(), id.end(), [](unsigned char c) {
    return std::isalnum(c) || c == '_' || c == '-' || c == '.';
  });
}

// MOD.xml's text (without comments). With any error, the mod doesn't load.
inline Manifest ParseManifest(const std::string& text, std::vector<std::string>* errors) {
  Manifest m;
  const std::vector<xml::Element> root = xml::Elements(text, "Mod");
  if (root.empty() || (!root[0].head.ends_with("/>") && text.find("</Mod>") == std::string::npos)) {
    errors->push_back("MOD.xml has no whole <Mod> element");
    return m;
  }
  const std::string& head = root[0].head;
  const std::string& body = root[0].body;
  m.id = xml::Attribute(head, "Id");
  m.name = xml::Attribute(head, "Name");
  m.version = xml::Attribute(head, "Version");
  m.author = xml::Attribute(head, "Author");
  m.description = xml::Attribute(head, "Description");
  if (const auto description = xml::Elements(body, "Description"); !description.empty()) {
    m.description = xml::Unescape(description[0].body);
    const size_t first = m.description.find_first_not_of(" \t\r\n");
    m.description = first == std::string::npos
                        ? std::string()
                        : m.description.substr(
                              first, m.description.find_last_not_of(" \t\r\n") + 1 - first);
  }
  if (!IsId(m.id)) {
    errors->push_back("MOD.xml's Id \"" + m.id +
                      "\" isn't one (1 to 64 letters, digits, '_', '-' or '.')");
  }
  // The two games number their files differently.
  m.game = xml::Attribute(head, "Game");
  if (!m.game.empty() && m.game != "itc") {
    errors->push_back("it's for another game (Game=\"" + m.game + "\")");
  }
  const auto ids = [&](const char* tag, std::vector<std::string>* out) {
    for (const xml::Element& element : xml::Elements(body, tag)) {
      const std::string id = xml::Attribute(element.head, "Id");
      if (!IsId(id) || id == m.id) {
        errors->push_back(std::string("MOD.xml has a <") + tag + "> without another mod's Id");
      } else {
        out->push_back(id);
      }
    }
  };
  ids("Requires", &m.needs);
  ids("After", &m.after);
  ids("Conflicts", &m.conflicts);
  const auto folder = [&](const char* tag, std::string* out) {
    for (const xml::Element& element : xml::Elements(body, tag)) {
      if (!xml::Attribute(element.head, "If").empty()) {
        m.unsupported.push_back(std::string("<") + tag + " If>");
        continue;
      }
      const std::string path = xml::Attribute(element.head, "Path");
      if (path.empty()) {
        errors->push_back(std::string("MOD.xml has a <") + tag + "> without a Path");
      } else if (out->empty()) {
        *out = path;
      }
    }
  };
  folder("Build", &m.build);
  folder("BuildCrs", &m.build_crs);
  if (const auto code = xml::Elements(body, "Code"); !code.empty()) {
    m.code = true;
    m.library = xml::Attribute(code[0].head, kSystem);
    if (m.library.empty()) {
      errors->push_back(std::string("its code isn't built for ") + kSystem);
    }
  }
  for (const char* tag : {"Tables", "Asset", "Assets", "Strings", "Car", "Parts", "Wheels",
                          "Course", "Materials", "Menus"}) {
    if (!xml::Elements(body, tag).empty()) {
      m.unsupported.push_back(std::string("<") + tag + ">");
    }
  }
  return m;
}

// "a, b"
inline std::string List(const std::vector<std::string>& texts) {
  std::string list;
  for (const std::string& text : texts) {
    list += (list.empty() ? "" : ", ") + text;
  }
  return list;
}

}  // namespace mods
