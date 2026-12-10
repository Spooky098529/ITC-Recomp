// What two players' games send each other (docs/multiplayer.md, "The peer
// link"), on the same UDP socket they use for the master server: hole
// punching, the ping quick match sorts by, the game's two channels (a
// reliable ordered stream where the game used TCP port 1006, plain
// datagrams where it used UDP port 1000), and goodbye. The same packets go
// through the master server's relay when the two can't reach each other.

#pragma once

#include <cstddef>
#include <cstdint>

namespace net::peer {

// "ITCP" in the first four bytes.
inline constexpr uint32_t kMagic = 0x50435449;
inline constexpr uint8_t kVersion = 1;

// The most payload a stream segment or datagram carries, so a packet with
// its headers (and the relay's) stays under a common path MTU.
inline constexpr size_t kMaxPayload = 1100;

enum class Type : uint8_t {
  // Hole punching: sent to every address the other player may have until
  // one answers. `session` (u64), `nonce` (u64).
  kPunch = 1,
  kPunchAck = 2,
  // A probe from a quick match search, answered by any host: `nonce` (u64),
  // `sent` (u64, the sender's clock in microseconds).
  kPing = 3,
  kPong = 4,
  // The game's datagram channel (its UDP port 1000): `payload`.
  kDatagram = 5,
  // The game's stream channel (its TCP port 1006): `sequence` (u32, the
  // first byte's offset in the stream), `payload`.
  kStream = 6,
  // `received` (u32): every stream byte before it has arrived.
  kStreamAck = 7,
  // The other player closed the link.
  kBye = 8,
};

// The header: magic (u32), version (u8), type (u8), session (u64): the
// session this link belongs to, so packets from another session's player
// are dropped.
inline constexpr size_t kHeaderSize = 14;

}  // namespace net::peer
