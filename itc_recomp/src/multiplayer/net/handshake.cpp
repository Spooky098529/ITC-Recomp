#include "multiplayer/net/handshake.h"

namespace multiplayer::net {

namespace {

constexpr uint32_t kMagic = 0x4D435449;  // "ITCM"
constexpr uint8_t kHello = 0x10;
constexpr uint8_t kCookie = 0x11;
constexpr uint8_t kAccept = 0x12;
constexpr uint8_t kRefuse = 0x13;
constexpr size_t kHelloBytes = kMostPacketBytes;
constexpr Micros kCookiePeriod = 10'000'000;  // good for one to two of these

Writer Start(uint8_t kind) {
  Writer out;
  out.U32(kMagic);
  out.U8(kind);
  out.U16(kProtocolVersion);
  return out;
}

Hash Proof(const SessionKeys& keys, uint32_t connection) {
  Writer number;
  number.U32(connection);
  return HashOf({keys.transcript, number.bytes()}, keys.to_client);
}

}  // namespace

bool IsHello(ByteView packet) {
  Reader in(packet);
  return in.U32() == kMagic && in.U8() == kHello && in.ok();
}

std::optional<uint32_t> ConnectionOf(ByteView packet) {
  Reader in(packet);
  const uint8_t kind = in.U8();
  const uint32_t connection = in.U32();
  if (kind != kPacketData || !in.ok()) {
    return std::nullopt;
  }
  return connection;
}

std::optional<ClientHandshake> ClientHandshake::Start() {
  const auto exchange = Exchange::Make();
  if (!exchange) {
    return std::nullopt;
  }
  return ClientHandshake(*exchange);
}

Bytes ClientHandshake::Hello() const {
  Writer out = net::Start(kHello);
  out.Raw(exchange_.open);
  out.Raw(cookie_);
  Bytes packet = out.Take();
  packet.resize(kHelloBytes);
  return packet;
}

bool ClientHandshake::Receive(ByteView packet) {
  if (keys_ || refusal_ != Refusal::kNone) {
    return false;
  }
  Reader in(packet);
  if (in.U32() != kMagic) {
    return false;
  }
  const uint8_t kind = in.U8();
  const uint16_t version = in.U16();
  if (!in.ok()) {
    return false;
  }
  if (kind == kRefuse) {
    const uint8_t why = in.U8();
    if (!in.done() || why == 0 || why > uint8_t(Refusal::kFull)) {
      return false;
    }
    refusal_ = Refusal(why);
    return true;
  }
  if (version != kProtocolVersion) {
    return false;
  }
  if (kind == kCookie) {
    Hash cookie;
    if (!in.Raw(cookie) || !in.done() || Same(cookie, cookie_)) {
      return false;
    }
    cookie_ = cookie;
    return true;
  }
  if (kind != kAccept) {
    return false;
  }
  Key server_open;
  in.Raw(server_open);
  const uint32_t connection = in.U32();
  Hash proof;
  in.Raw(proof);
  if (!in.done()) {
    return false;
  }
  const auto keys = Agree(exchange_, exchange_.open, server_open, false);
  if (!keys || !Same(proof, Proof(*keys, connection))) {
    return false;
  }
  keys_ = keys;
  connection_ = connection;
  return true;
}

std::optional<ServerHandshake> ServerHandshake::Start() {
  Key secret;
  if (!RandomBytes(secret)) {
    return std::nullopt;
  }
  return ServerHandshake(secret);
}

Hash ServerHandshake::Cookie(ByteView address, const Key& client_open, int64_t period) const {
  Writer time;
  time.U64(uint64_t(period));
  return HashOf({time.bytes(), client_open, address}, secret_);
}

ServerHandshake::Answer ServerHandshake::Hello(ByteView packet, ByteView address,
                                               Micros now) const {
  if (packet.size() != kHelloBytes || !IsHello(packet)) {
    return {};
  }
  Reader in(packet.subspan(5));
  if (in.U16() != kProtocolVersion) {
    return {Refuse(Refusal::kVersion), std::nullopt};
  }
  Key open;
  Hash cookie;
  in.Raw(open);
  in.Raw(cookie);
  const int64_t period = now / kCookiePeriod;
  if (Same(cookie, Cookie(address, open, period)) ||
      Same(cookie, Cookie(address, open, period - 1))) {
    return {{}, open};
  }
  Writer out = net::Start(kCookie);
  out.Raw(Cookie(address, open, period));
  return {out.Take(), std::nullopt};
}

std::optional<ServerHandshake::Accepted> ServerHandshake::Accept(const Key& client_open,
                                                                 uint32_t connection) {
  const auto exchange = Exchange::Make();
  if (!exchange) {
    return std::nullopt;
  }
  const auto keys = Agree(*exchange, client_open, exchange->open, true);
  if (!keys) {
    return std::nullopt;
  }
  Writer out = net::Start(kAccept);
  out.Raw(exchange->open);
  out.U32(connection);
  out.Raw(Proof(*keys, connection));
  return Accepted{out.Take(), *keys};
}

Bytes ServerHandshake::Refuse(Refusal why) {
  Writer out = net::Start(kRefuse);
  out.U8(uint8_t(why));
  return out.Take();
}

}  // namespace multiplayer::net
