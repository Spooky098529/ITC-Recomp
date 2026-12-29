// The players' keys and the connections' encryption, over Monocypher
// (docs/networking.md, "Players' identity").

#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>

#include "multiplayer/net/bytes.h"

namespace multiplayer::net {

using Key = std::array<uint8_t, 32>;
using Signature = std::array<uint8_t, 64>;
using Hash = std::array<uint8_t, 32>;

// Bytes from the system's random generator. False when it can't give any
// (never go on with a key made from them then).
bool RandomBytes(std::span<uint8_t> out);

// BLAKE2b of the parts one after another, with an optional key.
Hash HashOf(std::initializer_list<ByteView> parts, ByteView key = {});

// Compares without giving the time away.
bool Same(const Hash& a, const Hash& b);

// A player's lasting key.
class Identity {
 public:
  // From the file, or a new one saved there when there isn't one. nullopt
  // when a file is there but isn't a key (it's left alone), when one can't
  // be saved, or without random bytes.
  static std::optional<Identity> LoadOrMake(const std::filesystem::path& file);
  // A new one, kept nowhere (tests, the fake player).
  static std::optional<Identity> Make();

  const Key& public_key() const { return public_; }
  Signature Sign(ByteView message) const;

 private:
  explicit Identity(const Key& seed);
  std::array<uint8_t, 64> secret_;
  Key public_;
};

bool SignatureHolds(const Signature& signature, const Key& public_key, ByteView message);
// The player's id: from the public key, never 0.
uint64_t PlayerId(const Key& public_key);

// A connection's own key pair, for one handshake.
struct Exchange {
  Key secret;
  Key open;
  static std::optional<Exchange> Make();
};

// What both ends work out from the two open keys.
struct SessionKeys {
  Key to_server;
  Key to_client;
  Hash transcript;  // names this handshake: what the log-in signs
};
// nullopt for an open key that gives no secret.
std::optional<SessionKeys> Agree(const Exchange& mine, const Key& client_open,
                                 const Key& server_open, bool server);

constexpr size_t kSealBytes = 16;
// `plain` encrypted, with its 16-byte tag first. Never use a number twice
// with one key. `clear` is checked but sent as it is.
void Seal(const Key& key, uint64_t number, ByteView clear, ByteView plain, Bytes& out);
bool Open(const Key& key, uint64_t number, ByteView clear, ByteView sealed, Bytes& plain);

}  // namespace multiplayer::net
