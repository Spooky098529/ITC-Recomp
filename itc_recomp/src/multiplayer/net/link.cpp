#include "multiplayer/net/link.h"

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace multiplayer::net {

namespace {

constexpr size_t kHeaderBytes = 1 + 4 + 8;
constexpr size_t kAckBytes = 4 + 4;
constexpr size_t kRoom = kMostPacketBytes - kHeaderBytes - kSealBytes - kAckBytes;
constexpr uint8_t kUnreliable = 1;
constexpr uint8_t kReliable = 2;
constexpr uint32_t kWindow = 64;         // reliable messages under way at once
constexpr size_t kMostWaiting = 1024;
// What one silent client can make the server hold. Both ends keep to it: more
// than this arriving out of order isn't from an honest sender.
constexpr size_t kMostWaitingBytes = 256 * 1024;
constexpr Micros kFirstResend = 200'000;
constexpr Micros kLeastResend = 50'000;
constexpr Micros kMostResend = 1'000'000;

size_t PartsOf(size_t bytes) { return std::max<size_t>(1, (bytes + kPartBytes - 1) / kPartBytes); }

}  // namespace

Link::Link(uint32_t connection, const Key& send_key, const Key& receive_key, Micros now)
    : connection_(connection), send_key_(send_key), receive_key_(receive_key), last_heard_(now) {}

bool Link::Send(ByteView message, bool reliable) {
  if (!reliable) {
    if (message.size() > kMostUnreliableBytes) {
      return false;
    }
    unreliable_.emplace_back(message.begin(), message.end());
    return true;
  }
  if (message.size() > kMostReliableBytes || waiting_.size() >= kMostWaiting ||
      waiting_bytes_ + message.size() > kMostWaitingBytes) {
    return false;
  }
  waiting_bytes_ += message.size();
  waiting_.push_back({next_outgoing_++, Bytes(message.begin(), message.end()),
                      std::vector<Part>(PartsOf(message.size())), -1});
  return true;
}

Micros Link::ResendAfter() const {
  if (round_trip_ == 0) {
    return kFirstResend;
  }
  return std::clamp(round_trip_ + 4 * round_trip_spread_, kLeastResend, kMostResend);
}

void Link::Flush(Micros now, const SendPacket& send) {
  Writer frames;
  std::vector<std::pair<uint32_t, uint8_t>> parts;
  const auto close = [&] {
    Sent& sent = sent_[next_number_ % sent_.size()];
    sent = {next_number_, now, std::move(parts)};
    parts = {};
    Writer plain;
    plain.U32(uint32_t(newest_));
    plain.U32(uint32_t(received_bits_));
    plain.Raw(frames.bytes());
    frames = {};
    Writer header;
    header.U8(kPacketData);
    header.U32(connection_);
    header.U64(next_number_);
    Bytes packet = header.bytes();
    Seal(send_key_, next_number_, header.bytes(), plain.bytes(), packet);
    next_number_++;
    owes_ack_ = false;
    send(packet);
  };
  const auto make_room = [&](size_t bytes) {
    if (frames.bytes().size() + bytes > kRoom) {
      close();
    }
  };
  for (const Bytes& message : unreliable_) {
    make_room(3 + message.size());
    frames.U8(kUnreliable);
    frames.U16(uint16_t(message.size()));
    frames.Raw(message);
  }
  unreliable_.clear();
  for (Outgoing& message : waiting_) {
    if (message.id - waiting_.front().id >= kWindow) {
      break;
    }
    for (size_t i = 0; i < message.parts.size(); i++) {
      Part& part = message.parts[i];
      if (part.arrived || (part.sent >= 0 && now - part.sent < part.wait)) {
        continue;
      }
      const size_t from = i * kPartBytes;
      const size_t count = std::min(kPartBytes, message.bytes.size() - from);
      make_room(9 + count);
      frames.U8(kReliable);
      frames.U32(message.id);
      frames.U8(uint8_t(i));
      frames.U8(uint8_t(message.parts.size()));
      frames.U16(uint16_t(count));
      frames.Raw(ByteView(message.bytes).subspan(from, count));
      parts.emplace_back(message.id, uint8_t(i));
      part.wait = part.sent < 0 ? ResendAfter() : std::min(part.wait * 3 / 2, kMostResend);
      part.sent = now;
      if (message.first_sent < 0) {
        message.first_sent = now;
      }
    }
  }
  if (!frames.bytes().empty() || owes_ack_) {
    close();
  }
}

bool Link::IsNew(uint64_t number) const {
  if (number >= newest_) {
    return true;
  }
  const uint64_t back = newest_ - 1 - number;  // 0 the newest itself
  return back != 0 && back <= 64 && ((received_bits_ >> (back - 1)) & 1) == 0;
}

void Link::NoteReceived(uint64_t number) {
  if (number >= newest_) {
    const uint64_t forward = number + 1 - newest_;
    if (newest_ == 0 || forward > 64) {
      received_bits_ = 0;
    } else {
      received_bits_ = (forward == 64 ? 0 : received_bits_ << forward) | uint64_t(1) << (forward - 1);
    }
    newest_ = number + 1;
  } else {
    received_bits_ |= uint64_t(1) << (newest_ - 2 - number);
  }
}

void Link::Acknowledge(uint64_t number, Micros now) {
  Sent& sent = sent_[number % sent_.size()];
  if (sent.number != number) {
    return;
  }
  const Micros trip = std::max<Micros>(1, now - sent.at);
  if (round_trip_ == 0) {
    round_trip_ = trip;
    round_trip_spread_ = trip / 2;
  } else {
    round_trip_spread_ += (std::abs(trip - round_trip_) - round_trip_spread_) / 4;
    round_trip_ = std::max<Micros>(1, round_trip_ + (trip - round_trip_) / 8);
  }
  for (const auto& [id, part] : sent.parts) {
    if (!waiting_.empty() && id - waiting_.front().id < waiting_.size()) {
      waiting_[id - waiting_.front().id].parts[part].arrived = true;
    }
  }
  sent = {};
  while (!waiting_.empty() && std::ranges::all_of(waiting_.front().parts, &Part::arrived)) {
    waiting_bytes_ -= waiting_.front().bytes.size();
    waiting_.pop_front();
  }
}

bool Link::ReadFrames(Reader& in, std::vector<Bytes>& messages) {
  while (in.left() != 0) {
    const uint8_t kind = in.U8();
    if (kind == kUnreliable) {
      const ByteView bytes = in.View(in.U16());
      if (!in.ok()) {
        return false;
      }
      messages.emplace_back(bytes.begin(), bytes.end());
      continue;
    }
    if (kind != kReliable) {
      return false;
    }
    const uint32_t id = in.U32();
    const uint8_t part = in.U8();
    const uint8_t count = in.U8();
    const ByteView bytes = in.View(in.U16());
    if (!in.ok() || count == 0 || count > kMostReliableBytes / kPartBytes || part >= count ||
        bytes.size() > kPartBytes || (part + 1 < count && bytes.size() != kPartBytes) ||
        (count > 1 && bytes.empty())) {  // (never sent, and it would count again each time)
      return false;
    }
    if (id - next_incoming_ >= kWindow) {
      continue;  // handed over already (or, forged by its own sender, too far ahead)
    }
    Incoming& message = arriving_[id];
    if (message.parts.empty()) {
      message.parts.resize(count);
    }
    if (message.parts.size() != count) {
      return false;
    }
    // A part's first copy counts; an empty message is one empty part.
    if (message.parts[part].empty() && message.got < count) {
      arriving_bytes_ += bytes.size();
      if (arriving_bytes_ > kMostWaitingBytes) {
        return false;
      }
      message.parts[part].assign(bytes.begin(), bytes.end());
      message.got++;
    }
    for (auto next = arriving_.find(next_incoming_);
         next != arriving_.end() && next->second.got == next->second.parts.size();
         next = arriving_.find(next_incoming_)) {
      Bytes whole;
      for (const Bytes& piece : next->second.parts) {
        whole.insert(whole.end(), piece.begin(), piece.end());
      }
      arriving_bytes_ -= whole.size();
      messages.push_back(std::move(whole));
      arriving_.erase(next);
      next_incoming_++;
    }
  }
  return in.ok();
}

bool Link::Receive(ByteView packet, Micros now) {
  Reader header(packet);
  if (header.U8() != kPacketData || header.U32() != connection_) {
    return false;
  }
  const uint64_t number = header.U64();
  if (!header.ok() || number == UINT64_MAX || !IsNew(number)) {
    return false;
  }
  Bytes plain;
  if (!Open(receive_key_, number, packet.first(kHeaderBytes), packet.subspan(kHeaderBytes),
            plain)) {
    return false;
  }
  NoteReceived(number);
  last_heard_ = now;
  Reader in(plain);
  const uint32_t acked = in.U32();
  const uint32_t acked_bits = in.U32();
  if (broken_ || !in.ok()) {
    broken_ = true;
    return false;
  }
  owes_ack_ = owes_ack_ || in.left() != 0;
  // The number's low half is sent: the rest is ours (never ahead of it).
  const uint32_t behind = uint32_t(next_number_) - acked;
  if (acked != 0 && behind < sent_.size()) {
    const uint64_t newest = next_number_ - behind - 1;
    Acknowledge(newest, now);
    for (uint32_t i = 0; i < 32 && newest > i; i++) {
      if ((acked_bits >> i) & 1) {
        Acknowledge(newest - 1 - i, now);
      }
    }
  }
  broken_ = !ReadFrames(in, messages_);
  return !broken_;
}

std::optional<Micros> Link::waiting_since() const {
  if (waiting_.empty() || waiting_.front().first_sent < 0) {
    return std::nullopt;
  }
  return waiting_.front().first_sent;
}

std::vector<Bytes> Link::TakeMessages() { return std::exchange(messages_, {}); }

}  // namespace multiplayer::net
