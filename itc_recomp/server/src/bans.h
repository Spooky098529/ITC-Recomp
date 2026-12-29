// Who can't connect to this server: by key and by IP address. Kept in one
// text file, written at each change.

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "multiplayer/net/crypto.h"

namespace server {

namespace net = multiplayer::net;

struct Ban {
  net::Key key{};
  std::optional<uint32_t> ip;  // none: banned while offline, or on the server's own PC
  std::string name;            // the one they had
};

class Bans {
 public:
  // An empty list when there's no file. nullopt when it's damaged or can't be
  // read: nobody banned gets in because of that.
  static std::optional<Bans> Load(const std::filesystem::path& file);

  bool Has(const net::Key& key) const;
  bool HasIp(uint32_t ip) const;
  // One a key: a second adds its address or replaces it. False when it
  // couldn't be saved: it still counts until the server stops.
  bool Add(const Ban& ban);
  // Everyone banned under this name, compared without case.
  std::vector<Ban> WithName(const std::string& name) const;
  bool Remove(const std::string& name);  // the same ones; false: not saved
  const std::vector<Ban>& all() const { return bans_; }

 private:
  bool Save() const;
  std::filesystem::path file_;
  std::vector<Ban> bans_;  // the first banned first
};

std::string IpText(uint32_t ip);

}  // namespace server
