#include "multiplayer/net/socket.h"

#include <algorithm>
#include <chrono>
#include <charconv>
#include <utility>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>
#endif

namespace multiplayer::net {

namespace {

constexpr size_t kReceiveBytes = 2048;

#ifdef _WIN32
using Handle = SOCKET;
bool Started() {
  static const bool started = [] {
    WSADATA data;
    return WSAStartup(MAKEWORD(2, 2), &data) == 0;
  }();
  return started;
}
void Close(intptr_t handle) { closesocket(Handle(handle)); }
#else
using Handle = int;
bool Started() { return true; }
void Close(intptr_t handle) { close(Handle(handle)); }
#endif

sockaddr_in Native(const Address& address) {
  sockaddr_in native{};
  native.sin_family = AF_INET;
  native.sin_port = htons(address.port);
  native.sin_addr.s_addr = htonl(address.ip);
  return native;
}

}  // namespace

std::array<uint8_t, 6> Address::bytes() const {
  return {uint8_t(ip >> 24), uint8_t(ip >> 16), uint8_t(ip >> 8),
          uint8_t(ip),       uint8_t(port >> 8), uint8_t(port)};
}

std::string Address::text() const {
  return std::to_string(ip >> 24) + "." + std::to_string(ip >> 16 & 255) + "." +
         std::to_string(ip >> 8 & 255) + "." + std::to_string(ip & 255) + ":" +
         std::to_string(port);
}

std::optional<Address> Resolve(const std::string& text, uint16_t default_port) {
  std::string host = text;
  uint16_t port = default_port;
  if (const size_t colon = text.rfind(':'); colon != std::string::npos) {
    host = text.substr(0, colon);
    const char* const from = text.data() + colon + 1;
    const char* const end = text.data() + text.size();
    const auto [stop, error] = std::from_chars(from, end, port);
    if (error != std::errc() || stop != end) {
      return std::nullopt;
    }
  }
  if (host.empty() || port == 0 || !Started()) {
    return std::nullopt;
  }
  addrinfo hints{};
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_DGRAM;
  addrinfo* found = nullptr;
  if (getaddrinfo(host.c_str(), nullptr, &hints, &found) != 0 || found == nullptr) {
    return std::nullopt;
  }
  sockaddr_in native;
  std::memcpy(&native, found->ai_addr, sizeof native);
  freeaddrinfo(found);
  return Address{ntohl(native.sin_addr.s_addr), port};
}

std::optional<Socket> Socket::Open(uint16_t port) {
  if (!Started()) {
    return std::nullopt;
  }
  const Handle handle = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
#ifdef _WIN32
  if (handle == INVALID_SOCKET) {
    return std::nullopt;
  }
  u_long yes = 1;
  bool ok = ioctlsocket(handle, FIONBIO, &yes) == 0;
  // Without this a packet to a closed port makes later receives fail.
  BOOL no = FALSE;
  DWORD unused = 0;
  WSAIoctl(handle, _WSAIOW(IOC_VENDOR, 12) /* SIO_UDP_CONNRESET */, &no, sizeof no, nullptr, 0,
           &unused, nullptr, nullptr);
#else
  if (handle < 0) {
    return std::nullopt;
  }
  bool ok = fcntl(handle, F_SETFL, O_NONBLOCK) == 0 && fcntl(handle, F_SETFD, FD_CLOEXEC) == 0;
#endif
  const sockaddr_in any = Native({0, port});
  ok = ok && bind(handle, reinterpret_cast<const sockaddr*>(&any), sizeof any) == 0;
  if (!ok) {
    Close(intptr_t(handle));
    return std::nullopt;
  }
  return Socket(intptr_t(handle));
}

Socket::Socket(Socket&& other) noexcept : handle_(std::exchange(other.handle_, -1)) {}
Socket& Socket::operator=(Socket&& other) noexcept {
  std::swap(handle_, other.handle_);
  return *this;
}
Socket::~Socket() {
  if (handle_ != -1) {
    Close(handle_);
  }
}

bool Socket::Send(const Address& to, ByteView packet) const {
  const sockaddr_in native = Native(to);
  const auto sent = sendto(Handle(handle_), reinterpret_cast<const char*>(packet.data()),
                           int(packet.size()), 0, reinterpret_cast<const sockaddr*>(&native),
                           sizeof native);
  return sent >= 0 && size_t(sent) == packet.size();
}

std::optional<Address> Socket::Receive(Bytes& packet) const {
  // A failed receive (an ICMP answer, a packet too long) takes one off the
  // queue: go on to the next, a few times.
  for (int tries = 0; tries < 16; tries++) {
    packet.resize(kReceiveBytes);
    sockaddr_in from{};
    socklen_t from_bytes = sizeof from;
    const auto got = recvfrom(Handle(handle_), reinterpret_cast<char*>(packet.data()),
                              int(packet.size()), 0, reinterpret_cast<sockaddr*>(&from),
                              &from_bytes);
    if (got >= 0) {
      packet.resize(size_t(got));
      return Address{ntohl(from.sin_addr.s_addr), ntohs(from.sin_port)};
    }
#ifdef _WIN32
    if (WSAGetLastError() == WSAEWOULDBLOCK) {
      break;
    }
#else
    if (errno == EAGAIN || errno == EWOULDBLOCK) {
      break;
    }
#endif
  }
  packet.clear();
  return std::nullopt;
}

void Socket::Wait(Micros most) const {
  most = std::clamp<Micros>(most, 0, 60'000'000);  // (poll takes a negative time as forever)
#ifdef _WIN32
  fd_set set;
  FD_ZERO(&set);
  FD_SET(Handle(handle_), &set);
  timeval time{long(most / 1'000'000), long(most % 1'000'000)};
  select(0, &set, nullptr, nullptr, &time);
#else
  pollfd wait{Handle(handle_), POLLIN, 0};
  poll(&wait, 1, int((most + 999) / 1000));
#endif
}

uint16_t Socket::port() const {
  sockaddr_in native{};
  socklen_t bytes = sizeof native;
  getsockname(Handle(handle_), reinterpret_cast<sockaddr*>(&native), &bytes);
  return ntohs(native.sin_port);
}

size_t Socket::SetReceiveRoom(size_t bytes) const {
  int room = int(bytes);
  setsockopt(Handle(handle_), SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&room),
             sizeof room);
  socklen_t size = sizeof room;
  if (getsockopt(Handle(handle_), SOL_SOCKET, SO_RCVBUF, reinterpret_cast<char*>(&room), &size) !=
      0) {
    return 0;
  }
#ifdef __linux__
  room /= 2;  // it doubles what was asked for, for its own bookkeeping, and says so
#endif
  return size_t(room);
}

Micros Now() {
  return std::chrono::duration_cast<std::chrono::microseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

}  // namespace multiplayer::net
