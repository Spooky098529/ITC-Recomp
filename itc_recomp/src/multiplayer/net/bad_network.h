// A made-up bad connection, for testing on one PC: packets put in come out
// late, unevenly, or not at all. The same seed gives the same luck.

#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <random>
#include <utility>

#include "multiplayer/net/link.h"

namespace multiplayer::net {

struct BadNetworkSettings {
  Micros delay = 0;    // one way
  Micros jitter = 0;   // up to this much more
  double loss = 0;     // 0 to 1
  double repeat = 0;   // 0 to 1: sent twice
  bool on() const { return delay != 0 || jitter != 0 || loss != 0 || repeat != 0; }
};

template <class Packet>
class BadNetwork {
 public:
  explicit BadNetwork(const BadNetworkSettings& settings, uint32_t seed = 1)
      : settings_(settings), random_(seed) {}

  void Put(Packet packet, Micros now) {
    if (Chance() < settings_.repeat) {
      Hold(packet, now);
    }
    Hold(std::move(packet), now);
  }
  // The next packet due by `now`.
  std::optional<Packet> Take(Micros now) {
    const auto first = held_.begin();
    if (first == held_.end() || first->first > now) {
      return std::nullopt;
    }
    Packet packet = std::move(first->second);
    held_.erase(first);
    return packet;
  }

 private:
  double Chance() { return double(random_()) / 4294967296.0; }
  void Hold(Packet packet, Micros now) {
    if (Chance() >= settings_.loss) {
      held_.emplace(now + settings_.delay + Micros(Chance() * double(settings_.jitter)),
                    std::move(packet));
    }
  }
  BadNetworkSettings settings_;
  std::mt19937 random_;
  std::multimap<Micros, Packet> held_;
};

}  // namespace multiplayer::net
