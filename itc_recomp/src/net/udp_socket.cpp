#include "net/udp_socket.h"

#include <cstdlib>
#include <cstring>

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

namespace net {

namespace {

#ifdef _WIN32
constexpr uintptr_t kNoSocket = ~uintptr_t(0);
SOCKET AsSocket(uintptr_t handle) { return SOCKET(handle); }
#else
constexpr int kNoSocket = -1;
int AsSocket(int handle) { return handle; }
#endif

sockaddr_in ToSockaddr(const Endpoint& e) {
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  std::memcpy(&addr.sin_addr, e.ip, 4);
  addr.sin_port = htons(e.port);
  return addr;
}

Endpoint FromSockaddr(const sockaddr_in& addr) {
  Endpoint e;
  std::memcpy(e.ip, &addr.sin_addr, 4);
  e.port = ntohs(addr.sin_port);
  return e;
}

std::string LastError() {
#ifdef _WIN32
  return "Winsock error " + std::to_string(WSAGetLastError());
#else
  return std::strerror(errno);
#endif
}

}  // namespace

bool StartSockets() {
#ifdef _WIN32
  static const bool started = [] {
    WSADATA data;
    return WSAStartup(MAKEWORD(2, 2), &data) == 0;
  }();
  return started;
#else
  return true;
#endif
}

bool Resolve(const std::string& text, uint16_t default_port, Endpoint* out) {
  if (!StartSockets()) {
    return false;
  }
  std::string host = text;
  uint16_t port = default_port;
  size_t colon = text.rfind(':');
  if (colon != std::string::npos) {
    host = text.substr(0, colon);
    unsigned long value = std::strtoul(text.c_str() + colon + 1, nullptr, 10);
    if (value == 0 || value > 65535) {
      return false;
    }
    port = uint16_t(value);
  }
  addrinfo hints{};
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_DGRAM;
  addrinfo* result = nullptr;
  if (getaddrinfo(host.c_str(), nullptr, &hints, &result) != 0 || !result) {
    return false;
  }
  sockaddr_in addr;
  std::memcpy(&addr, result->ai_addr, sizeof(addr));
  freeaddrinfo(result);
  *out = FromSockaddr(addr);
  out->port = port;
  return true;
}

UdpSocket::~UdpSocket() { Close(); }

bool UdpSocket::IsOpen() const { return handle_ != kNoSocket; }

bool UdpSocket::Open(uint16_t port) {
  Close();
  if (!StartSockets()) {
    error_ = "Winsock didn't start";
    return false;
  }
  auto s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (s == decltype(s)(kNoSocket)) {
    error_ = LastError();
    return false;
  }
#ifdef _WIN32
  handle_ = uintptr_t(s);
  u_long nonblocking = 1;
  ioctlsocket(s, FIONBIO, &nonblocking);
  // A send to a closed port makes Windows fail the next receive with
  // WSAECONNRESET; off, as a peer going away mustn't break the socket.
  BOOL report = FALSE;
  DWORD returned = 0;
  constexpr DWORD kSioUdpConnreset = 0x9800000C;
  WSAIoctl(s, kSioUdpConnreset, &report, sizeof(report), nullptr, 0, &returned, nullptr, nullptr);
#else
  handle_ = s;
  fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
  Endpoint any;
  any.port = port;
  sockaddr_in addr = ToSockaddr(any);
  if (bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
    error_ = LastError();
    Close();
    return false;
  }
  sockaddr_in bound{};
#ifdef _WIN32
  int length = sizeof(bound);
#else
  socklen_t length = sizeof(bound);
#endif
  getsockname(s, reinterpret_cast<sockaddr*>(&bound), &length);
  local_port_ = ntohs(bound.sin_port);
  return true;
}

void UdpSocket::Close() {
  if (handle_ == kNoSocket) {
    return;
  }
#ifdef _WIN32
  closesocket(AsSocket(handle_));
#else
  close(handle_);
#endif
  handle_ = kNoSocket;
  local_port_ = 0;
}

bool UdpSocket::Send(const Endpoint& to, const void* data, size_t size) {
  if (handle_ == kNoSocket) {
    return false;
  }
  sockaddr_in addr = ToSockaddr(to);
  auto sent = sendto(AsSocket(handle_), static_cast<const char*>(data), int(size), 0,
                     reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
  return sent == decltype(sent)(size);
}

size_t UdpSocket::Receive(void* buffer, size_t capacity, Endpoint* from) {
  if (handle_ == kNoSocket) {
    return 0;
  }
  for (;;) {
    sockaddr_in addr{};
#ifdef _WIN32
    int length = sizeof(addr);
#else
    socklen_t length = sizeof(addr);
#endif
    auto got = recvfrom(AsSocket(handle_), static_cast<char*>(buffer), int(capacity), 0,
                        reinterpret_cast<sockaddr*>(&addr), &length);
    if (got > 0) {
      *from = FromSockaddr(addr);
      return size_t(got);
    }
#ifdef _WIN32
    int error = WSAGetLastError();
    if (got < 0 && (error == WSAECONNRESET || error == WSAEMSGSIZE)) {
      continue;
    }
#else
    if (got < 0 && errno == ECONNREFUSED) {
      continue;
    }
#endif
    return 0;
  }
}

void UdpSocket::Wait(int timeout_ms) {
  if (handle_ == kNoSocket) {
    return;
  }
#ifdef _WIN32
  WSAPOLLFD fd{};
  fd.fd = AsSocket(handle_);
  fd.events = POLLRDNORM;
  WSAPoll(&fd, 1, timeout_ms);
#else
  pollfd fd{};
  fd.fd = handle_;
  fd.events = POLLIN;
  poll(&fd, 1, timeout_ms);
#endif
}

Endpoint LanAddress(uint16_t port) {
  Endpoint result;
  if (!StartSockets()) {
    return result;
  }
  // A connected UDP socket sends nothing, but makes the system pick the
  // interface it would use for that address.
  auto s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (s == decltype(s)(kNoSocket)) {
    return result;
  }
  Endpoint target;
  target.ip[0] = 8;
  target.ip[1] = 8;
  target.ip[2] = 8;
  target.ip[3] = 8;
  target.port = 53;
  sockaddr_in addr = ToSockaddr(target);
  if (connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0) {
    sockaddr_in local{};
#ifdef _WIN32
    int length = sizeof(local);
#else
    socklen_t length = sizeof(local);
#endif
    if (getsockname(s, reinterpret_cast<sockaddr*>(&local), &length) == 0) {
      result = FromSockaddr(local);
      result.port = port;
    }
  }
#ifdef _WIN32
  closesocket(s);
#else
  close(s);
#endif
  return result;
}

}  // namespace net
