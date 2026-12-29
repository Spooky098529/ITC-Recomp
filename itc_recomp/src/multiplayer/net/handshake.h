// Opening a connection. Nothing is kept for a caller until it has shown it
// receives at its address (the cookie), and the server never answers with
// more bytes than it was sent, so it can't be turned on someone else.
//
//   client  Hello   its open key, no cookie, padded
//   server  Cookie  made from the address and the key
//   client  Hello   again, with the cookie
//   server  Accept  its open key, the connection's number, proof it has the keys
//
// Then both have a Link. The log-in (messages.h) is its first message: it
// signs the handshake's transcript with the player's lasting key. The
// server's own identity isn't checked.

#pragma once

#include <cstdint>
#include <optional>

#include "multiplayer/net/crypto.h"
#include "multiplayer/net/link.h"

namespace multiplayer::net {

// Changes with anything on the wire: only equal versions connect.
constexpr uint16_t kProtocolVersion = 1;

enum class Refusal : uint8_t { kNone = 0, kVersion = 1, kFull = 2 };

// The client's side.
class ClientHandshake {
 public:
  static std::optional<ClientHandshake> Start();

  // The packet to send now, sent again until there's an answer.
  Bytes Hello() const;
  // An answer. True when it changed something: send Hello again after a
  // cookie, or look at keys() and refusal().
  bool Receive(ByteView packet);

  const std::optional<SessionKeys>& keys() const { return keys_; }
  uint32_t connection() const { return connection_; }
  Refusal refusal() const { return refusal_; }

 private:
  explicit ClientHandshake(const Exchange& exchange) : exchange_(exchange) {}
  Exchange exchange_;
  Hash cookie_{};
  std::optional<SessionKeys> keys_;
  uint32_t connection_ = 0;
  Refusal refusal_ = Refusal::kNone;
};

// The server's side: what to do with a Hello.
class ServerHandshake {
 public:
  static std::optional<ServerHandshake> Start();

  struct Answer {
    Bytes packet;                // to send back; empty for none
    std::optional<Key> caller;   // a caller shown to be there: accept or refuse it
  };
  // `address`: the caller's address and port as bytes.
  Answer Hello(ByteView packet, ByteView address, Micros now) const;

  struct Accepted {
    Bytes packet;  // keep it: sent again for each repeat of the same key
    SessionKeys keys;
  };
  static std::optional<Accepted> Accept(const Key& client_open, uint32_t connection);
  static Bytes Refuse(Refusal why);

 private:
  explicit ServerHandshake(const Key& secret) : secret_(secret) {}
  Hash Cookie(ByteView address, const Key& client_open, int64_t period) const;
  Key secret_;
};

bool IsHello(ByteView packet);
// A data packet's connection number.
std::optional<uint32_t> ConnectionOf(ByteView packet);

}  // namespace multiplayer::net
