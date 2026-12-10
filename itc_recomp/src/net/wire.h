// Byte writing and reading for our network messages (docs/multiplayer.md):
// the master server's protocol and the peer transport. Little-endian,
// bounds-checked: a reader that runs past the end stays failed and returns
// zeros, so a message is decoded field by field and checked once at the end.

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace net {

// An IPv4 address and port. `ip` holds the four bytes in network order as
// they'd be written (a.b.c.d is {a, b, c, d}); `port` is the host's number.
struct Endpoint {
  uint8_t ip[4] = {};
  uint16_t port = 0;

  bool IsZero() const { return port == 0 && ip[0] == 0 && ip[1] == 0 && ip[2] == 0 && ip[3] == 0; }
  bool operator==(const Endpoint& other) const {
    return port == other.port && std::memcmp(ip, other.ip, 4) == 0;
  }
  std::string ToString() const {
    return std::format("{}.{}.{}.{}:{}", ip[0], ip[1], ip[2], ip[3], port);
  }
  // A key for maps: the address in the high bits, the port in the low ones.
  uint64_t Key() const {
    return (uint64_t(ip[0]) << 40) | (uint64_t(ip[1]) << 32) | (uint64_t(ip[2]) << 24) |
           (uint64_t(ip[3]) << 16) | port;
  }
  uint32_t AddressKey() const {
    return (uint32_t(ip[0]) << 24) | (uint32_t(ip[1]) << 16) | (uint32_t(ip[2]) << 8) | ip[3];
  }
};

class Writer {
 public:
  void U8(uint8_t v) { bytes_.push_back(v); }
  void U16(uint16_t v) {
    U8(uint8_t(v));
    U8(uint8_t(v >> 8));
  }
  void U32(uint32_t v) {
    U16(uint16_t(v));
    U16(uint16_t(v >> 16));
  }
  void U64(uint64_t v) {
    U32(uint32_t(v));
    U32(uint32_t(v >> 32));
  }
  void Bytes(const void* data, size_t size) {
    const auto* p = static_cast<const uint8_t*>(data);
    bytes_.insert(bytes_.end(), p, p + size);
  }
  // A string of at most 255 bytes: its length, then its bytes (cut if longer).
  void String(std::string_view s) {
    size_t size = s.size() > 255 ? 255 : s.size();
    U8(uint8_t(size));
    Bytes(s.data(), size);
  }
  void Address(const Endpoint& e) {
    Bytes(e.ip, 4);
    U16(e.port);
  }

  const std::vector<uint8_t>& bytes() const { return bytes_; }
  size_t size() const { return bytes_.size(); }

 private:
  std::vector<uint8_t> bytes_;
};

class Reader {
 public:
  Reader(const void* data, size_t size) : p_(static_cast<const uint8_t*>(data)), left_(size) {}

  uint8_t U8() {
    if (!Need(1)) return 0;
    uint8_t v = p_[0];
    Skip(1);
    return v;
  }
  uint16_t U16() {
    if (!Need(2)) return 0;
    uint16_t v = uint16_t(p_[0] | (p_[1] << 8));
    Skip(2);
    return v;
  }
  uint32_t U32() {
    uint32_t lo = U16();
    uint32_t hi = U16();
    return lo | (hi << 16);
  }
  uint64_t U64() {
    uint64_t lo = U32();
    uint64_t hi = U32();
    return lo | (hi << 32);
  }
  bool Bytes(void* out, size_t size) {
    if (!Need(size)) {
      std::memset(out, 0, size);
      return false;
    }
    std::memcpy(out, p_, size);
    Skip(size);
    return true;
  }
  std::string String() {
    size_t size = U8();
    if (!Need(size)) return {};
    std::string s(reinterpret_cast<const char*>(p_), size);
    Skip(size);
    return s;
  }
  Endpoint Address() {
    Endpoint e;
    Bytes(e.ip, 4);
    e.port = U16();
    return e;
  }
  // The rest of the message, unread.
  const uint8_t* Rest(size_t* size) const {
    *size = ok_ ? left_ : 0;
    return p_;
  }

  bool ok() const { return ok_; }
  size_t left() const { return ok_ ? left_ : 0; }

 private:
  bool Need(size_t size) {
    if (!ok_ || left_ < size) {
      ok_ = false;
      return false;
    }
    return true;
  }
  void Skip(size_t size) {
    p_ += size;
    left_ -= size;
  }

  const uint8_t* p_;
  size_t left_;
  bool ok_ = true;
};

}  // namespace net
