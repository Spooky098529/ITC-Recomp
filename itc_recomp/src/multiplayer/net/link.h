// An open connection's packets: numbered, encrypted, acknowledged. Carries
// two sorts of message: unreliable (sent once; a late or repeated one is
// dropped) and reliable (resent until acknowledged, split when long, handed
// over once and in the order sent). No sockets and no clock of its own: the
// caller passes packets and times (microseconds, from any start) in.
//
// A packet: u8 kPacketData, u32 connection, u64 number (all of it checked,
// sent in the clear), then sealed: u32 the newest number received plus 1 (0
// for none), u32 the 32 before it as bits, then frames:
//   u8 1, u16 length, bytes                                    unreliable
//   u8 2, u32 message, u8 part, u8 parts, u16 length, bytes    reliable

#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <vector>

#include "multiplayer/net/crypto.h"

namespace multiplayer::net {

constexpr uint8_t kPacketData = 0x20;
constexpr size_t kMostPacketBytes = 1200;      // fits every usual path
constexpr size_t kMostUnreliableBytes = 1000;
constexpr size_t kPartBytes = 1000;
constexpr size_t kMostReliableBytes = 16 * kPartBytes;

class Link {
 public:
  using SendPacket = std::function<void(ByteView)>;

  Link(uint32_t connection, const Key& send_key, const Key& receive_key, Micros now);
  // Never copied: two of them would encrypt different packets under one number.
  Link(const Link&) = delete;
  Link& operator=(const Link&) = delete;
  Link(Link&&) = default;
  Link& operator=(Link&&) = default;

  // Queued until Flush. False when it's too long, or too much waits to be
  // acknowledged already (the other end is as good as gone).
  bool Send(ByteView message, bool reliable);
  // Sends what's queued, what's due again and what's owed (acknowledgments).
  void Flush(Micros now, const SendPacket& send);
  // A packet for this connection: false when it's forged or repeated (nothing
  // changes then: ignore it, anyone can send one), or its sender made it wrong
  // (broken() is true from then on: close the connection).
  bool Receive(ByteView packet, Micros now);
  // The messages received, in order; taken once.
  std::vector<Bytes> TakeMessages();

  uint32_t connection() const { return connection_; }
  bool broken() const { return broken_; }
  // When the oldest reliable message still not acknowledged was first sent;
  // nullopt for none. One old for seconds while packets still come: the other
  // end isn't playing along.
  std::optional<Micros> waiting_since() const;
  Micros last_heard() const { return last_heard_; }
  Micros round_trip() const { return round_trip_; }  // 0 until measured
  // Every reliable message sent has arrived.
  bool Settled() const { return waiting_.empty(); }

 private:
  struct Part {
    Micros sent = -1;     // last time, -1 never
    Micros wait = 0;      // before it's sent again
    bool arrived = false;
  };
  struct Outgoing {
    uint32_t id;
    Bytes bytes;
    std::vector<Part> parts;
    Micros first_sent = -1;
  };
  struct Incoming {
    std::vector<Bytes> parts;
    size_t got = 0;
  };
  struct Sent {  // what a packet carried
    uint64_t number = UINT64_MAX;
    Micros at = 0;
    std::vector<std::pair<uint32_t, uint8_t>> parts;
  };

  void Acknowledge(uint64_t number, Micros now);
  Micros ResendAfter() const;
  bool ReadFrames(Reader& in, std::vector<Bytes>& messages);
  bool IsNew(uint64_t number) const;
  void NoteReceived(uint64_t number);

  uint32_t connection_;
  Key send_key_;
  Key receive_key_;
  uint64_t next_number_ = 0;
  uint64_t newest_ = 0;       // newest number received plus 1
  uint64_t received_bits_ = 0;  // the 64 before the newest
  bool owes_ack_ = false;
  bool broken_ = false;
  Micros last_heard_;
  Micros round_trip_ = 0;
  Micros round_trip_spread_ = 0;
  uint32_t next_outgoing_ = 0;
  uint32_t next_incoming_ = 0;
  std::deque<Outgoing> waiting_;
  size_t waiting_bytes_ = 0;
  std::map<uint32_t, Incoming> arriving_;
  size_t arriving_bytes_ = 0;
  std::vector<Bytes> unreliable_;
  std::vector<Bytes> messages_;
  std::array<Sent, 256> sent_;
};

}  // namespace multiplayer::net
