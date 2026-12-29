// One connection to the multiplayer server, from looking up its address to
// logging out. client.h's functions run it; kept apart from the game's flags
// and log so that server/tests/client_test.cpp can drive it.
//
// A thread of its own looks up the address, then only receives: packets are
// stamped as they come, so the server's clock isn't off by the frame they
// wait for. Everything else happens in Update.

#pragma once

#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "multiplayer/client.h"
#include "multiplayer/net/bad_network.h"
#include "multiplayer/net/clock.h"
#include "multiplayer/net/handshake.h"
#include "multiplayer/net/link.h"

namespace multiplayer {

class Connection {
 public:
  struct Settings {
    std::string server;  // "host" or "host:port"
    uint16_t usual_port = 0;
    std::string name;
    std::filesystem::path key_file;
    net::BadNetworkSettings bad_network;  // both ways
    std::function<void(const std::string&)> log;
  };
  explicit Connection(Settings settings);
  ~Connection();
  Connection(const Connection&) = delete;
  Connection& operator=(const Connection&) = delete;

  void Update();
  Online state() const { return state_; }
  Failure failure() const { return failure_; }
  uint64_t player() const { return state_ == Online::kYes ? player_ : 0; }
  net::Micros ServerNow();
  net::Micros RoundTrip() const;
  std::optional<Event> NextEvent();
  bool SendBytes(const net::Bytes& message, bool reliable);

  // Logs out, leaving any match. Goes on with Update until Left: the server
  // has the message, or a second went by. Nothing else works from then on.
  void Leave();
  bool Left() const { return phase_ == Phase::kOver; }

 private:
  enum class Phase : uint8_t { kFinding, kHello, kLogin, kFirstPong, kOnline, kLeaving, kOver };
  struct Wire;  // shared with the thread

  static void Run(const std::shared_ptr<Wire>& wire, const std::string& server, uint16_t port);
  void Fail(Failure why, const std::string& text);
  void Log(const std::string& text) const;
  void SendPacket(net::ByteView packet);
  void Flush(net::Micros now);
  void SayHello(net::Micros now);
  void TakePacket(net::ByteView packet, net::Micros at);
  void TakeMessage(net::ByteView message, net::Micros at);
  void TakeLoginAnswer(const net::LoginAnswer& answer);
  void TakePong(const net::Pong& pong, net::Micros at);
  void CheckTime(net::Micros now);
  template <class M>
  void Pass(net::ByteView message);

  Settings settings_;
  std::shared_ptr<Wire> wire_;
  Phase phase_ = Phase::kFinding;
  Online state_ = Online::kConnecting;
  Failure failure_ = Failure::kNone;
  net::Micros started_;       // pings carry the time since then, not the PC's uptime
  net::Micros phase_since_;
  std::optional<net::Identity> identity_;
  std::optional<net::ClientHandshake> handshake_;
  std::optional<net::Link> link_;
  net::ServerClock clock_;
  net::Micros last_hello_ = 0;
  net::Micros last_ping_ = 0;
  uint32_t pings_ = 0;
  uint32_t cookies_ = 0;
  uint64_t player_ = 0;
  bool in_race_ = false;
  bool bad_message_logged_ = false;
  bool full_logged_ = false;
  std::deque<Event> events_;
};

}  // namespace multiplayer
