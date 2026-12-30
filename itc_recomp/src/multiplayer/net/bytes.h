// Reading and writing the network messages' bytes: little-endian, whatever
// the host's order, and never past the end. A Reader that runs out gives
// zeros and stays failed: check ok() once, at the end.

#pragma once

#include <bit>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace multiplayer::net {

using Bytes = std::vector<uint8_t>;
using ByteView = std::span<const uint8_t>;
// A time or a length of time in microseconds.
using Micros = int64_t;

class Writer {
 public:
  void U8(uint8_t v) { bytes_.push_back(v); }
  void U16(uint16_t v) { Integer(v, 2); }
  void U32(uint32_t v) { Integer(v, 4); }
  void U64(uint64_t v) { Integer(v, 8); }
  void F32(float v) { U32(std::bit_cast<uint32_t>(v)); }
  void Raw(ByteView v) { bytes_.insert(bytes_.end(), v.begin(), v.end()); }
  // A length byte, then the characters (255 at most).
  void Text(std::string_view v) {
    v = v.substr(0, 255);
    U8(uint8_t(v.size()));
    bytes_.insert(bytes_.end(), v.begin(), v.end());
  }
  const Bytes& bytes() const { return bytes_; }
  Bytes Take() { return std::move(bytes_); }

 private:
  void Integer(uint64_t v, int count) {
    for (int i = 0; i < count; i++) {
      bytes_.push_back(uint8_t(v >> (8 * i)));
    }
  }
  Bytes bytes_;
};

class Reader {
 public:
  explicit Reader(ByteView bytes) : bytes_(bytes) {}

  uint8_t U8() { return uint8_t(Integer(1)); }
  uint16_t U16() { return uint16_t(Integer(2)); }
  uint32_t U32() { return uint32_t(Integer(4)); }
  uint64_t U64() { return Integer(8); }
  float F32() { return std::bit_cast<float>(U32()); }
  bool Raw(std::span<uint8_t> out) {
    if (!Has(out.size())) {
      std::memset(out.data(), 0, out.size());
      return false;
    }
    std::memcpy(out.data(), bytes_.data() + at_, out.size());
    at_ += out.size();
    return true;
  }
  ByteView View(size_t count) {
    if (!Has(count)) {
      return {};
    }
    const ByteView view = bytes_.subspan(at_, count);
    at_ += count;
    return view;
  }
  std::string Text(size_t most) {
    const size_t count = U8();
    if (count > most) {
      ok_ = false;
      return {};
    }
    const ByteView view = View(count);
    return std::string(view.begin(), view.end());
  }
  size_t left() const { return ok_ ? bytes_.size() - at_ : 0; }
  bool ok() const { return ok_; }
  // Everything read, with nothing over.
  bool done() const { return ok_ && at_ == bytes_.size(); }

 private:
  bool Has(size_t count) {
    if (!ok_ || bytes_.size() - at_ < count) {
      ok_ = false;
    }
    return ok_;
  }
  uint64_t Integer(int count) {
    if (!Has(size_t(count))) {
      return 0;
    }
    uint64_t v = 0;
    for (int i = 0; i < count; i++) {
      v |= uint64_t(bytes_[at_ + size_t(i)]) << (8 * i);
    }
    at_ += size_t(count);
    return v;
  }
  ByteView bytes_;
  size_t at_ = 0;
  bool ok_ = true;
};

}  // namespace multiplayer::net
