// One nonblocking IPv4 UDP socket (docs/multiplayer.md), on POSIX sockets
// or Winsock: the master server's, and the game's one socket for the master
// server, its peer and the relay.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "net/wire.h"

namespace net {

// Starts Winsock once (nothing elsewhere); false when it can't.
bool StartSockets();

// Looks up "host" or "host:port" (IPv4 only); the port is `default_port`
// when none is given. False when the name doesn't resolve.
bool Resolve(const std::string& text, uint16_t default_port, Endpoint* out);

class UdpSocket {
 public:
  UdpSocket() = default;
  ~UdpSocket();
  UdpSocket(const UdpSocket&) = delete;
  UdpSocket& operator=(const UdpSocket&) = delete;

  // Binds to `port` on every interface (0: any free port). False on failure,
  // with the reason in error().
  bool Open(uint16_t port);
  void Close();
  bool IsOpen() const;

  // Sends one datagram; false when the system refused it.
  bool Send(const Endpoint& to, const void* data, size_t size);
  // Receives one waiting datagram into `buffer`: its size, 0 when none waits
  // (or on an error, which a nonblocking UDP socket only reports for things
  // like an ICMP "port unreachable" from an earlier send: skipped).
  size_t Receive(void* buffer, size_t capacity, Endpoint* from);
  // Waits until a datagram is waiting or `timeout_ms` passes.
  void Wait(int timeout_ms);

  // The port it's bound to.
  uint16_t LocalPort() const { return local_port_; }
  const std::string& error() const { return error_; }

 private:
#ifdef _WIN32
  uintptr_t handle_ = ~uintptr_t(0);
#else
  int handle_ = -1;
#endif
  uint16_t local_port_ = 0;
  std::string error_;
};

// The address of this machine on its LAN (the interface a packet to the
// internet would leave by), for players behind the same router; zero when
// it can't be told.
Endpoint LanAddress(uint16_t port);

}  // namespace net
