// One race of a match: loading, the rounds' starts, the cars' updates passed
// between the two, and each round's result. Matches makes one on Start and
// passes it the racers' Loaded, CarUpdate and RoundReport messages.
//
// Rounds count from 0, in every message. The race is an SP battle of at most
// 2 x wins needed + 3 rounds: first to the wins needed, draws not counted.

#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>

#include "multiplayer/net/messages.h"
#include "multiplayer/net/ranking.h"

namespace server {

namespace net = multiplayer::net;

class Race {
 public:
  // To racer 0 (the host) or 1 (the guest), reliably or not.
  using Send = std::function<void(int racer, const net::Bytes& message, bool reliable)>;

  // Sends RaceSetup to both. `race`: never 0. `course`: 0 to 5, already drawn
  // when the rules say random.
  Race(uint32_t race, const net::Rules& rules, uint8_t course, Send send);

  // False when it's malformed or makes no sense from anyone: the connection is
  // closed. Late messages, and updates no car could have made, are only
  // ignored: true.
  bool Message(int racer, net::ByteView message, net::Micros now);
  // Often: the limits on loading and on waiting for the second report.
  void Tick(net::Micros now);
  // One of the racers is leaving: a round only one has reported is settled
  // now, as when the other's report never comes.
  void SettleReported();

  // Nothing more comes from this race. Either the last RoundResult was sent
  // (race_over), and the match waits for BackToLobby, or it failed.
  bool over() const { return phase_ == Phase::kOver; }
  // Over with no result, because a racer never finished loading. The racers
  // haven't been told: Matches does that.
  bool failed() const { return failed_; }
  // After failed(): the only one who hadn't loaded. nullopt when neither had.
  std::optional<int> stalled() const;

  // A RoundStart was sent: from here a ranked match counts.
  bool started() const { return started_; }
  // A racer's part of the rounds settled so far, for the points.
  net::Tally tally(int racer) const { return racers_[size_t(racer)].tally; }

 private:
  enum class Phase : uint8_t { kLoading, kRacing, kOver };
  struct Racer {
    bool loaded = false;
    std::optional<net::RoundReport> report;
    std::optional<net::CarUpdate> last;  // the last one passed on
    std::optional<uint32_t> sp;          // the lowest its owner said since the start
    net::Tally tally;
    // For the limit on updates: how many it may still send right now.
    double allowed = 0;
    std::optional<net::Micros> allowed_at;
    bool refused = false;  // logged already
  };

  bool OnLoaded(int racer, const net::Loaded& loaded, net::Micros now);
  void OnCarUpdate(int racer, const net::CarUpdate& update, net::ByteView message, net::Micros now);
  bool OnReport(int racer, const net::RoundReport& report, net::Micros now);
  const char* WhyImpossible(const Racer& from, const net::CarUpdate& update, net::Micros now) const;
  void Settle();
  static uint32_t SpLeft(const Racer& racer, uint32_t unknown);
  net::Winner Decide() const;
  void SendBoth(const net::Bytes& message);

  const uint32_t race_;
  const uint8_t wins_needed_;
  const Send send_;
  Phase phase_ = Phase::kLoading;
  bool failed_ = false;
  bool started_ = false;
  uint8_t round_ = 0;
  std::array<Racer, 2> racers_;
  std::optional<net::Micros> loading_since_;
  net::Micros starts_at_ = 0;
  net::Micros first_report_at_ = 0;
};

}  // namespace server
