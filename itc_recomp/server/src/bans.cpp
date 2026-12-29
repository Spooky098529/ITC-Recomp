#include "src/bans.h"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <iterator>
#include <string_view>
#include <utility>

#include "multiplayer/net/messages.h"
#include "src/files.h"
#include "src/log.h"

// The file:
//   itc-server bans 1
//   <the public key, 64 hex digits> <the IP address, or -> <the name>
//   end
// Without the last line it was cut short. It can be edited by hand while the
// server is stopped.

namespace server {

namespace {

constexpr std::string_view kFirstLine = "itc-server bans 1";
constexpr std::string_view kLastLine = "end";

std::optional<uint32_t> ReadIp(std::string_view text) {
  uint32_t ip = 0;
  for (int part = 0; part < 4; part++) {
    uint32_t value = 0;
    const auto [stop, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc() || value > 255) {
      return std::nullopt;
    }
    ip = ip << 8 | value;
    text.remove_prefix(size_t(stop - text.data()));
    if (part < 3) {
      if (text.empty() || text[0] != '.') {
        return std::nullopt;
      }
      text.remove_prefix(1);
    }
  }
  return text.empty() ? std::optional(ip) : std::nullopt;
}

std::optional<Ban> ReadLine(std::string_view line) {
  const size_t key_end = line.find(' ');
  const size_t ip_end = key_end == std::string_view::npos ? key_end : line.find(' ', key_end + 1);
  if (ip_end == std::string_view::npos) {
    return std::nullopt;
  }
  const auto key = ReadKey(line.substr(0, key_end));
  const std::string_view address = line.substr(key_end + 1, ip_end - key_end - 1);
  Ban ban{{}, ReadIp(address), std::string(line.substr(ip_end + 1))};
  if (!key || (!ban.ip && address != "-") || !net::GoodName(ban.name)) {
    return std::nullopt;
  }
  ban.key = *key;
  return ban;
}

}  // namespace

std::string IpText(uint32_t ip) {
  return std::to_string(ip >> 24) + '.' + std::to_string(ip >> 16 & 255) + '.' +
         std::to_string(ip >> 8 & 255) + '.' + std::to_string(ip & 255);
}

std::optional<Bans> Bans::Load(const std::filesystem::path& file) {
  const std::string shown = file.filename().string();
  Bans bans;
  bans.file_ = file;
  std::error_code error;
  if (!std::filesystem::exists(file, error)) {
    if (error) {
      Log(LogLevel::kError, "bans: can't look for %s: %s", shown.c_str(), error.message().c_str());
      return std::nullopt;
    }
    return bans;
  }
  std::ifstream in(file, std::ios::binary);
  std::string line;
  size_t number = 0;
  bool ended = false;
  while (std::getline(in, line)) {
    number++;
    if (number == 1 ? line == kFirstLine : ended && line.empty()) {
      continue;
    }
    if (number > 1 && !ended && line == kLastLine) {
      ended = true;
      continue;
    }
    auto ban = number > 1 && !ended ? ReadLine(line) : std::nullopt;
    if (!ban) {
      Log(LogLevel::kError, "bans: %s is damaged at line %zu; it was left as it is", shown.c_str(),
          number);
      return std::nullopt;
    }
    bans.bans_.push_back(std::move(*ban));
  }
  if (!ended) {
    Log(LogLevel::kError, "bans: %s can't be read, or was cut short; it was left as it is",
        shown.c_str());
    return std::nullopt;
  }
  return bans;
}

bool Bans::Has(const net::Key& key) const {
  return std::any_of(bans_.begin(), bans_.end(), [&](const Ban& ban) { return ban.key == key; });
}

bool Bans::HasIp(uint32_t ip) const {
  return std::any_of(bans_.begin(), bans_.end(), [&](const Ban& ban) { return ban.ip == ip; });
}

bool Bans::Add(const Ban& ban) {
  const auto at = std::find_if(bans_.begin(), bans_.end(),
                               [&](const Ban& other) { return other.key == ban.key; });
  if (at == bans_.end()) {
    bans_.push_back(ban);
  } else {
    at->name = ban.name;
    if (ban.ip) {
      at->ip = ban.ip;
    }
  }
  return Save();
}

std::vector<Ban> Bans::WithName(const std::string& name) const {
  std::vector<Ban> found;
  std::copy_if(bans_.begin(), bans_.end(), std::back_inserter(found),
               [&](const Ban& ban) { return Lower(ban.name) == Lower(name); });
  return found;
}

bool Bans::Remove(const std::string& name) {
  std::erase_if(bans_, [&](const Ban& ban) { return Lower(ban.name) == Lower(name); });
  return Save();
}

bool Bans::Save() const {
  std::string text(kFirstLine);
  text += '\n';
  for (const Ban& ban : bans_) {
    text += KeyText(ban.key) + ' ' + (ban.ip ? IpText(*ban.ip) : "-") + ' ' + ban.name + '\n';
  }
  text += kLastLine;
  text += '\n';
  return ReplaceFile(file_, text);
}

}  // namespace server
