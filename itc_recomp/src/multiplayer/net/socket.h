// A UDP socket that never waits, IPv4, on Linux and Windows (XP too).

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include "multiplayer/net/bytes.h"
#include "multiplayer/net/link.h"

namespace multiplayer::net {

struct Address {
  uint32_t ip = 0;    // host order
  uint16_t port = 0;
  bool operator==(const Address&) const = default;
  std::array<uint8_t, 6> bytes() const;
  std::string text() const;
};

// "host:port", or a host alone with `default_port`. Asks the system's
// resolver, which can wait for seconds: not on the game's thread.
std::optional<Address> Resolve(const std::string& text, uint16_t default_port);

class Socket {
 public:
  // Port 0: any free one.
  static std::optional<Socket> Open(uint16_t port);
  Socket(Socket&& other) noexcept;
  Socket& operator=(Socket&& other) noexcept;
  ~Socket();

  // False when it couldn't be sent. A lost packet either way: don't stop for it.
  bool Send(const Address& to, ByteView packet) const;
  // The next packet waiting into `packet` (its size set); nullopt for none.
  std::optional<Address> Receive(Bytes& packet) const;
  // Waits for a packet, `most` at the longest (the server's idle loop).
  void Wait(Micros most) const;
  uint16_t port() const;
  // Room for packets that wait to be received: asks for this many bytes and
  // returns how many it has then. The system may give less, without an error.
  size_t SetReceiveRoom(size_t bytes) const;

 private:
  explicit Socket(intptr_t handle) : handle_(handle) {}
  intptr_t handle_;
};

// This machine's steady clock.
Micros Now();

}  // namespace multiplayer::net
