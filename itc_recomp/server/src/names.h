// Who owns which name on this server: the first key that used it, until
// it takes too many others (docs/networking.md, "Players' identity"). Kept in one text file, saved by
// writing a new one beside it and renaming.

#pragma once

#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

#include "multiplayer/net/crypto.h"
#include "src/bans.h"

namespace server {

namespace net = multiplayer::net;

// With this many, new names are refused. The file is about 80 bytes a name.
constexpr size_t kMostNames = 50'000;
// One more, and the key's oldest is free again.
constexpr size_t kMostNamesAKey = 3;

class Names {
 public:
  // An empty list when there's no file. nullopt when the file is damaged or
  // can't be read (it's left as it is), or when it can't be written.
  static std::optional<Names> Load(const std::filesystem::path& file);

  Names(Names&&) noexcept;
  Names& operator=(Names&&) noexcept;
  ~Names();  // saves what isn't yet

  enum class Claim {
    kOk,     // it's this key's, from before or from now on
    kTaken,  // another key's, or the list is full
    kBad,    // not a name (net::GoodName)
  };
  // Compared without case. Never waits for the disk: a thread saves.
  Claim Take(const std::string& name, const net::Key& key);

  // Whose name it is, to ban them. Compared without case.
  std::optional<Ban> OwnerOf(const std::string& name) const;

  size_t size() const;

 private:
  struct State;
  explicit Names(std::unique_ptr<State> state);
  std::unique_ptr<State> state_;
};

}  // namespace server
