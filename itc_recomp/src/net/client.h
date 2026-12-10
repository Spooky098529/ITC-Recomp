// The game's side of multiplayer (docs/multiplayer.md, "The client"): one
// UDP socket and a thread of its own that talk to the master server
// (itc-server) and to the other player. The game's network code (its Xbox
// Live session calls and its sockets, answered in src/hooks/) asks it to
// host, search and join, and sends and receives through the peer link it
// makes: directly after hole punching, or through the server's relay.
//
// Every call is from the game's threads and returns at once; the work is
// done on the client's thread, and its outcome read back with the *Status
// calls.

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "net/master_protocol.h"

namespace net {

struct ClientConfig {
  // "host" or "host:port" (itc.toml's master_server).
  std::string master_server;
  std::string player_name;
  // The player's stable id (the game's stand-in XUID).
  uint64_t player_id = 0;
  std::string build;
  // Skip hole punching and use the server's relay (a diagnostic, and the
  // relay's check).
  bool force_relay = false;
};

enum class Status {
  kIdle,     // Nothing asked.
  kPending,  // Asked, no answer yet.
  kDone,
  kFailed,   // Refused (error()) or no answer.
};

enum class LinkState {
  kNone,      // No other player.
  kPunching,  // Trying to reach the other player.
  kDirect,    // Packets go straight to the other player.
  kRelayed,   // Packets go through the master server.
  kClosed,    // The other player left or went quiet.
};

class Client {
 public:
  // The one client (made on first use).
  static Client& Get();

  // Resolves the master server, opens the socket and starts the thread.
  // False when the server's name doesn't resolve or the socket won't open.
  bool Start(const ClientConfig& config);
  void Stop();
  bool Started() const;
  // Whether the master server answered our hello.
  bool Connected() const;
  // Our address as the master server sees it.
  Endpoint PublicAddress() const;

  // Hosting: one session at a time.
  void Host(const master::SessionSettings& settings);
  Status HostStatus(uint64_t* session = nullptr) const;
  void UpdateHost(const master::SessionSettings& settings);
  // Players who arrived (the host not counted), for the server's keepalive.
  void SetFilled(uint8_t filled);
  void CloseHost();

  // Searching. With `probe`, the answer waits a moment while each host is
  // pinged, then lists those that answered nearest first.
  void Search(const master::Search& search);
  Status SearchStatus(std::vector<master::SearchResult>* results = nullptr) const;

  // Joining a session found by a search; the peer link starts.
  void Join(uint64_t session);
  Status JoinStatus(master::Joined* joined = nullptr) const;
  void Leave();

  // The last refusal's reason.
  master::ErrorCode error() const;

  // The peer link (the game is one against one: one other player).
  LinkState Link() const;
  Endpoint PeerAddress() const;
  // The game's datagram channel: one datagram each.
  bool SendDatagram(const void* data, size_t size);
  size_t ReceiveDatagram(void* buffer, size_t capacity);
  // The game's stream channel: bytes, in order, none lost.
  bool SendStream(const void* data, size_t size);
  size_t ReceiveStream(void* buffer, size_t capacity);
  size_t StreamAvailable() const;
  // Ends the link (sends goodbye).
  void CloseLink();

  // The game uses Get(); tests make their own.
  Client();
  ~Client();

 private:
  struct State;
  std::unique_ptr<State> state_;
};

}  // namespace net
