#include "mods/options.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>

#include "base/log.h"
#include "mods/api_functions.h"

namespace mods {
namespace {

constexpr char kBetween[] = " = ";

// A label as a TOML key.
std::string Key(const std::string& label) {
  std::string key = "\"";
  for (const char c : label) {
    key += c == '"' || c == '\\' ? std::string("\\") + c : std::string(1, c);
  }
  return key + "\"";
}

// The file's value for a key. (The last " = " divides: a label may have one.)
bool Kept(const std::filesystem::path& path, const std::string& key, float* value) {
  std::ifstream file(path);
  std::string line;
  while (std::getline(file, line)) {
    const size_t at = line.rfind(kBetween);
    if (at == std::string::npos || line.compare(0, at, key) != 0 || at != key.size()) {
      continue;
    }
    const char* text = line.c_str() + at + sizeof(kBetween) - 1;
    char* end = nullptr;
    const float read = std::strtof(text, &end);
    if (end == text || !std::isfinite(read)) {
      return false;
    }
    *value = read;
    return true;
  }
  return false;
}

}  // namespace

float Option::Get() const {
  return number ? *number : whole ? float(*whole) : 0.0f;
}

void Option::Set(float value) {
  value = std::clamp(value, least, most);
  if (number) {
    *number = value;
  } else if (whole) {
    *whole = int32_t(std::floor(value + 0.5f));
  }
}

bool AddOption(Mod& mod, Option option) {
  const auto refuse = [&](const char* why) {
    ITC_LOG_ERROR("mods: {}: option \"{}\" not added: {}", mod.name, option.label, why);
    return false;
  };
  if (option.label.empty() || option.label.find_first_of("\r\n") != std::string::npos) {
    return refuse("its label must be one line of text");
  }
  if (std::any_of(mod.options.begin(), mod.options.end(),
                  [&](const Option& o) { return o.label == option.label; })) {
    return refuse("the mod has one with that label");
  }
  if (option.kind == Option::Kind::kButton) {
    if (!option.pressed) {
      return refuse("a null pointer");
    }
    mod.options.push_back(std::move(option));
    return true;
  }
  if (!option.number && !option.whole) {
    return refuse("a null pointer");
  }
  if (!(option.least < option.most) && option.kind != Option::Kind::kChoice) {
    return refuse("its least isn't below its most");
  }
  // (Values go through floats, which hold every whole number up to this.)
  if (option.kind == Option::Kind::kNumber &&
      (option.least < -16777216.0f || option.most > 16777216.0f)) {
    return refuse("its range goes past 16777216");
  }
  option.fallback = option.Get();
  if (float value; Kept(mod.options_file, Key(option.label), &value)) {
    option.Set(value);
  }
  mod.options.push_back(std::move(option));
  return true;
}

void SaveOptions(const Mod& mod) {
  // Written whole beside it first, so a crash never leaves half a file.
  std::filesystem::path written = mod.options_file;
  written += ".new";
  {
    std::ofstream file(written, std::ios::trunc);
    for (const Option& o : mod.options) {
      if (o.kind == Option::Kind::kButton) {
        continue;
      }
      char value[32];
      std::snprintf(value, sizeof(value), o.number ? "%.6g" : "%.0f", double(o.Get()));
      file << Key(o.label) << kBetween << value << '\n';
    }
    file.flush();
    if (!file) {
      ITC_LOG_ERROR("mods: {}: its options couldn't be saved", mod.name);
      return;
    }
  }
  std::error_code error;
  std::filesystem::rename(written, mod.options_file, error);
  if (error) {
    ITC_LOG_ERROR("mods: {}: its options couldn't be saved: {}", mod.name, error.message());
  }
}

}  // namespace mods
