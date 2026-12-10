#include "config_file.h"

#include <cctype>
#include <fstream>
#include <string_view>

namespace launcher {
namespace {

bool IsSpace(char c) {
  return std::isspace(static_cast<unsigned char>(c)) != 0;
}

size_t SkipSpace(const std::string& line, size_t i) {
  while (i < line.size() && IsSpace(line[i])) {
    i++;
  }
  return i;
}

// Where the value starting at `begin` ends: after a string's closing quote,
// or a bare word's last character before a comment.
size_t ValueEnd(const std::string& line, size_t begin) {
  if (begin < line.size() && line[begin] == '"') {
    for (size_t i = begin + 1; i < line.size(); i++) {
      if (line[i] == '\\') {
        i++;
      } else if (line[i] == '"') {
        return i + 1;
      }
    }
    return line.size();
  }
  if (begin < line.size() && line[begin] == '\'') {
    const size_t end = line.find('\'', begin + 1);
    return end == std::string::npos ? line.size() : end + 1;
  }
  size_t end = line.find('#', begin);
  if (end == std::string::npos) {
    end = line.size();
  }
  while (end > begin && IsSpace(line[end - 1])) {
    end--;
  }
  return end;
}

// The text a value stands for, as src/base/flags.cpp's ParseTomlValue reads it.
std::string Unquote(std::string_view text) {
  if (text.starts_with('"')) {
    std::string out;
    for (size_t i = 1; i < text.size() && text[i] != '"'; i++) {
      if (text[i] == '\\' && i + 1 < text.size()) {
        const char e = text[++i];
        switch (e) {
          case 'n': out += '\n'; break;
          case 't': out += '\t'; break;
          case '\\': out += '\\'; break;
          case '"': out += '"'; break;
          default: out += '\\'; out += e; break;
        }
        continue;
      }
      out += text[i];
    }
    return out;
  }
  if (text.starts_with('\'')) {
    text.remove_prefix(1);
    if (text.ends_with('\'')) {
      text.remove_suffix(1);
    }
  }
  return std::string(text);
}

std::string Quote(const std::string& value) {
  std::string out = "\"";
  for (const char c : value) {
    if (c == '"' || c == '\\') {
      out += '\\';
    }
    out += c;
  }
  return out + "\"";
}

// A [table] header's name, or nullopt for other lines.
std::optional<std::string> TableOf(const std::string& line) {
  const size_t i = SkipSpace(line, 0);
  if (i >= line.size() || line[i] != '[') {
    return std::nullopt;
  }
  const size_t end = line.find(']', i);
  return line.substr(i + 1, end == std::string::npos ? 0 : end - i - 1);
}

// A `key = value` line's key, or nullopt for other lines.
std::optional<std::string> KeyOf(const std::string& line, size_t* eq_out) {
  const size_t i = SkipSpace(line, 0);
  if (i >= line.size() || line[i] == '#' || line[i] == '[') {
    return std::nullopt;
  }
  const size_t eq = line.find('=', i);
  if (eq == std::string::npos) {
    return std::nullopt;
  }
  size_t end = eq;
  while (end > i && IsSpace(line[end - 1])) {
    end--;
  }
  *eq_out = eq;
  return line.substr(i, end - i);
}

}  // namespace

bool ConfigFile::Load(const std::filesystem::path& path, std::string* error) {
  lines_.clear();
  std::error_code exists_error;
  if (!std::filesystem::exists(path, exists_error)) {
    return true;
  }
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    *error = "can't open " + path.string();
    return false;
  }
  std::string line;
  bool first = true;
  while (std::getline(file, line)) {
    const bool cr = !line.empty() && line.back() == '\r';
    if (cr) {
      line.pop_back();
    }
    if (first) {
      crlf_ = cr;
      first = false;
    }
    lines_.push_back(line);
  }
  return true;
}

bool ConfigFile::Save(const std::filesystem::path& path, std::string* error) const {
  // Written beside it and moved over it, so a failed write leaves the old file.
  std::filesystem::path temp = path;
  temp += ".new";
  {
    std::ofstream file(temp, std::ios::binary | std::ios::trunc);
    if (!file) {
      *error = "can't write " + temp.string();
      return false;
    }
    for (const std::string& line : lines_) {
      file << line << (crlf_ ? "\r\n" : "\n");
    }
    if (!file.flush()) {
      *error = "can't write " + temp.string();
      return false;
    }
  }
  std::error_code rename_error;
  std::filesystem::rename(temp, path, rename_error);
  if (rename_error) {
    *error = "can't replace " + path.string() + ": " + rename_error.message();
    return false;
  }
  return true;
}

std::optional<ConfigFile::Found> ConfigFile::Find(const std::string& table,
                                                  const std::string& key) const {
  std::string current;
  for (size_t n = 0; n < lines_.size(); n++) {
    const std::string& line = lines_[n];
    if (auto header = TableOf(line)) {
      current = *header;
      continue;
    }
    size_t eq = 0;
    auto name = KeyOf(line, &eq);
    if (!name || current != table || *name != key) {
      continue;
    }
    const size_t begin = SkipSpace(line, eq + 1);
    return Found{n, begin, ValueEnd(line, begin)};
  }
  return std::nullopt;
}

std::optional<std::string> ConfigFile::Get(const std::string& table,
                                           const std::string& key) const {
  const auto found = Find(table, key);
  if (!found) {
    return std::nullopt;
  }
  const std::string& line = lines_[found->line];
  return Unquote(std::string_view(line).substr(found->value_begin,
                                               found->value_end - found->value_begin));
}

void ConfigFile::Set(const std::string& table, const std::string& key, const std::string& value) {
  if (const auto found = Find(table, key)) {
    std::string& line = lines_[found->line];
    std::string rest = line.substr(found->value_end);
    // A comment after the value keeps its column when there's room.
    const size_t comment = rest.find('#');
    if (comment != std::string::npos) {
      const long old_width = long(found->value_end - found->value_begin) + long(comment);
      const long pad = old_width - long(value.size());
      rest = std::string(size_t(pad > 1 ? pad : 1), ' ') + rest.substr(comment);
    }
    line = line.substr(0, found->value_begin) + value + rest;
    return;
  }
  // A new setting: after its table's last setting (the top level's go before
  // the first table), or in a new table at the end.
  const std::string text = key + " = " + value;
  std::string current;
  std::optional<size_t> table_header;
  std::optional<size_t> last_key;
  std::optional<size_t> first_table;
  for (size_t n = 0; n < lines_.size(); n++) {
    if (auto header = TableOf(lines_[n])) {
      current = *header;
      if (!first_table) {
        first_table = n;
      }
      if (current == table) {
        table_header = n;
      }
      continue;
    }
    size_t eq = 0;
    if (current == table && KeyOf(lines_[n], &eq)) {
      last_key = n;
    }
  }
  if (last_key) {
    lines_.insert(lines_.begin() + long(*last_key) + 1, text);
  } else if (table_header) {
    lines_.insert(lines_.begin() + long(*table_header) + 1, text);
  } else if (table.empty()) {
    const size_t at = first_table.value_or(lines_.size());
    lines_.insert(lines_.begin() + long(at), {text, ""});
  } else {
    if (!lines_.empty() && !lines_.back().empty()) {
      lines_.push_back("");
    }
    lines_.push_back("[" + table + "]");
    lines_.push_back(text);
  }
}

void ConfigFile::SetString(const std::string& table, const std::string& key,
                           const std::string& value) {
  Set(table, key, Quote(value));
}

void ConfigFile::SetBool(const std::string& table, const std::string& key, bool value) {
  Set(table, key, value ? "true" : "false");
}

void ConfigFile::SetInt(const std::string& table, const std::string& key, int value) {
  Set(table, key, std::to_string(value));
}

}  // namespace launcher
