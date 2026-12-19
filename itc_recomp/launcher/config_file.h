// itc.toml as lines of text, for itcconfig (docs/archived_docs/launcher.md): settings
// read and written in place, so the file's comments, order and spacing stay.
// Only the subset itc.toml uses (src/base/flags.cpp, LoadConfig): `key =
// value` lines, top-level or in a [table], with a basic or literal string or
// a bare word (a boolean or a number), and # comments.

#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace launcher {

class ConfigFile {
 public:
  // Reads the file; a missing file is an empty one (Save makes it).
  bool Load(const std::filesystem::path& path, std::string* error);
  bool Save(const std::filesystem::path& path, std::string* error) const;

  // A setting's value as the game reads it (a string's text without its
  // quotes, a bare word as written); table "" is the top level.
  std::optional<std::string> Get(const std::string& table, const std::string& key) const;

  void SetString(const std::string& table, const std::string& key, const std::string& value);
  void SetBool(const std::string& table, const std::string& key, bool value);
  void SetInt(const std::string& table, const std::string& key, int value);

 private:
  struct Found {
    size_t line;
    size_t value_begin;  // in the line
    size_t value_end;
  };
  std::optional<Found> Find(const std::string& table, const std::string& key) const;
  // `value` as TOML text (quoted when a string).
  void Set(const std::string& table, const std::string& key, const std::string& value);

  std::vector<std::string> lines_;
  // The file's line endings, kept (the Windows zip's itc.toml has CRLF, so
  // older Notepads show its lines); a new file gets the system's.
#ifdef _WIN32
  bool crlf_ = true;
#else
  bool crlf_ = false;
#endif
};

}  // namespace launcher
