// itc-server, the master server (docs/multiplayer.md, "The master server"):
// keeps the list of hosted sessions, answers searches, introduces a guest to
// its host so the two can reach each other directly, and relays between them
// when they can't. One thread, one UDP socket, everything in memory.

#pragma once

#include <chrono>
#include <cstdint>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#include "net/master_protocol.h"
#include "net/udp_socket.h"

namespace server {

struct Config {
  uint16_t port = net::master::kDefaultPort;
  std::string name = "itc-server";
  bool relay = true;
  // Relayed bytes a second, each way, in one session.
  int relay_bytes_per_second = 64 * 1024;
  int max_sessions = 1024;
  int max_sessions_per_address = 4;
  // Requests a second from one address (relayed packets not counted).
  int requests_per_second = 50;
};

class Server {
 public:
  explicit Server(Config config);

  // Opens the socket; false (with the reason logged) when it can't.
  bool Start();
  // Waits up to `timeout_ms` for messages, handles every one waiting, and
  // drops what timed out.
  void Poll(int timeout_ms);

  uint16_t port() const { return socket_.LocalPort(); }
  size_t session_count() const { return sessions_.size(); }

 private:
  using Clock = std::chrono::steady_clock;

  struct Player {
    uint64_t id = 0;
    std::string name;
    Clock::time_point last_seen;
  };

  struct Guest {
    net::Endpoint address;
    net::Endpoint lan;
    uint64_t player_id = 0;
    uint64_t token = 0;
    Clock::time_point joined;
  };

  // A relay's allowance in one direction.
  struct Allowance {
    double bytes = 0;
    Clock::time_point updated;
  };

  struct Session {
    uint64_t id = 0;
    uint64_t token = 0;
    net::Endpoint host;
    net::Endpoint host_lan;
    uint64_t host_player_id = 0;
    std::string host_name;
    net::master::SessionSettings settings;
    uint8_t filled = 0;
    // Joins not yet confirmed by the host's keepalive.
    std::vector<Clock::time_point> reservations;
    bool has_guest = false;
    Guest guest;
    Clock::time_point created;
    Clock::time_point last_keepalive;
    Allowance to_guest;
    Allowance to_host;
  };

  // An address's request allowance.
  struct Bucket {
    double tokens = 0;
    Clock::time_point updated;
  };

  void Handle(const net::Endpoint& from, const uint8_t* data, size_t size);
  void OnHello(const net::Endpoint& from, net::Reader& r);
  void OnHost(const net::Endpoint& from, net::Reader& r);
  void OnHostUpdate(const net::Endpoint& from, net::Reader& r);
  void OnHostKeepalive(const net::Endpoint& from, net::Reader& r);
  void OnHostClose(const net::Endpoint& from, net::Reader& r);
  void OnSearch(const net::Endpoint& from, net::Reader& r);
  void OnJoin(const net::Endpoint& from, net::Reader& r);
  void OnLeave(const net::Endpoint& from, net::Reader& r);
  void OnRelay(const net::Endpoint& from, net::Reader& r);
  void Expire();

  void Send(const net::Endpoint& to, const std::vector<uint8_t>& bytes);
  void SendError(const net::Endpoint& to, uint32_t request, net::master::Type refused,
                 net::master::ErrorCode code);
  bool AllowRequest(const net::Endpoint& from);
  // Open slots: the session's total less the host, the players who arrived
  // and the joins still on their way.
  int OpenSlots(const Session& s) const;
  // The player who sent Hello from this address, or null.
  Player* Known(const net::Endpoint& from);
  // The session when `token` is its host's, else null.
  Session* OwnedSession(uint64_t session, uint64_t token);
  uint64_t NewId();

  Config config_;
  net::UdpSocket socket_;
  std::mt19937_64 random_;
  std::unordered_map<uint64_t, Player> players_;     // by Endpoint::Key()
  std::unordered_map<uint64_t, Session> sessions_;   // by id
  std::unordered_map<uint32_t, Bucket> buckets_;     // by Endpoint::AddressKey()
  Clock::time_point last_expire_;
};

}  // namespace server
