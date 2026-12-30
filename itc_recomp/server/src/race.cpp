#include "src/race.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "src/log.h"

namespace server {
namespace {

using net::Micros;
using net::Winner;

constexpr Micros kSecond = 1'000'000;

// From both having loaded to the countdown's start: long enough for
// RoundStart to be lost and sent again.
constexpr Micros kStartMargin = 1 * kSecond;
// For a round to be loaded by both, from RaceSetup or the last round's result
// (whose screen takes 7 s of it). Generous: slow PCs with hard disks.
constexpr Micros kMostLoading = 90 * kSecond;
// From the first report of a round to settling it without the other.
constexpr Micros kReportWait = 3 * kSecond;

// What no car's update can pass. Generous: they keep out nonsense, not skill.
constexpr float kFarthest = 50'000;   // meters from the map's origin, an axis: it reaches about 10,000
constexpr float kFastest = 250;       // meters a second
constexpr float kFastestSpin = 100;   // radians a second
constexpr float kMostJump = 100;      // meters further than kFastest explains: a car put back on the road
constexpr float kLeastQuaternion = 0.9f;  // its length
constexpr float kMostQuaternion = 1.1f;
constexpr Micros kOldest = 2 * kSecond;   // an update's time against now
constexpr Micros kClockError = kSecond / 2;  // a game's idea of the server's clock
// Updates passed on, a second and at once: twice what a game sends, and what
// piles up in a stall of two seconds.
constexpr double kMostUpdatesPerSecond = 2 * net::kUpdatesPerSecond;
constexpr double kMostUpdatesAtOnce = 2 * net::kUpdatesPerSecond;

template <size_t N>
float Length(const std::array<float, N>& v) {
  double sum = 0;  // floats near the largest would overflow a float's sum
  for (const float f : v) {
    sum += double(f) * double(f);
  }
  return float(std::sqrt(sum));
}

const char* NameOf(int racer) { return racer == 0 ? "host" : "guest"; }
const char* NameOf(Winner winner) {
  return winner == Winner::kHost ? "host" : winner == Winner::kGuest ? "guest" : "draw";
}

}  // namespace

Race::Race(uint32_t race, const net::Rules& rules, uint8_t course, Send send)
    : race_(race), wins_needed_(rules.wins_needed), send_(std::move(send)) {
  SendBoth(net::Write(net::RaceSetup{race_, course, wins_needed_}));
  Log(LogLevel::kInfo, "race %u: set up, course %u, %u wins needed", race_, course, wins_needed_);
}

void Race::SendBoth(const net::Bytes& message) {
  send_(0, message, true);
  send_(1, message, true);
}

bool Race::Message(int racer, net::ByteView message, Micros now) {
  if (racer != 0 && racer != 1) {
    return false;
  }
  if (!loading_since_) {
    loading_since_ = now;
  }
  const auto type = net::TypeOf(message);
  if (type == net::Type::kLoaded) {
    const auto loaded = net::Read<net::Loaded>(message);
    return loaded && OnLoaded(racer, *loaded, now);
  }
  if (type == net::Type::kCarUpdate) {
    const auto update = net::Read<net::CarUpdate>(message);
    if (update) {
      OnCarUpdate(racer, *update, message, now);
    }
    return update.has_value();
  }
  if (type == net::Type::kRoundReport) {
    const auto report = net::Read<net::RoundReport>(message);
    return report && OnReport(racer, *report, now);
  }
  return false;
}

bool Race::OnLoaded(int racer, const net::Loaded& loaded, Micros now) {
  if (loaded.race != race_ || over() || loaded.round < round_) {
    return true;  // late
  }
  if (loaded.round > round_) {
    Log(LogLevel::kInfo, "race %u: the %s loaded round %u during round %u", race_, NameOf(racer),
        loaded.round, round_);
    return false;
  }
  if (phase_ != Phase::kLoading) {
    return true;  // said twice
  }
  racers_[size_t(racer)].loaded = true;
  if (racers_[0].loaded && racers_[1].loaded) {
    phase_ = Phase::kRacing;
    started_ = true;
    starts_at_ = now + kStartMargin;
    SendBoth(net::Write(net::RoundStart{race_, round_, uint64_t(starts_at_)}));
    Log(LogLevel::kInfo, "race %u: round %u starts", race_, round_);
  }
  return true;
}

const char* Race::WhyImpossible(const Racer& from, const net::CarUpdate& update, Micros now) const {
  if (update.at > uint64_t(now + kClockError) || update.at + uint64_t(kOldest) < uint64_t(now)) {
    return "its time is far off";
  }
  for (const float f : update.position) {
    if (std::abs(f) > kFarthest) {
      return "it's off the map";
    }
  }
  if (Length(update.velocity) > kFastest) {
    return "it's too fast";
  }
  if (Length(update.spin) > kFastestSpin) {
    return "it spins too fast";
  }
  const float quaternion = Length(update.orientation);
  if (quaternion < kLeastQuaternion || quaternion > kMostQuaternion) {
    return "its orientation isn't one";
  }
  // Nothing in a battle gives SP back. Before the start it may be the last round's.
  if (update.at >= uint64_t(starts_at_) && from.sp && update.sp > *from.sp) {
    return "its SP rose";
  }
  if (from.last) {
    if (update.at < from.last->at) {
      return "its time went back";
    }
    // Against the last one passed on, so a car that did move is let through
    // once enough time has passed.
    std::array<float, 3> moved;
    for (size_t i = 0; i < 3; i++) {
      moved[i] = update.position[i] - from.last->position[i];
    }
    const float seconds = float(update.at - from.last->at) / float(kSecond);
    if (Length(moved) > kFastest * seconds + kMostJump) {
      return "it jumped";
    }
  }
  return nullptr;
}

void Race::OnCarUpdate(int racer, const net::CarUpdate& update, net::ByteView message, Micros now) {
  if (update.race != race_ || update.round != round_ || phase_ != Phase::kRacing) {
    return;
  }
  Racer& from = racers_[size_t(racer)];
  if (from.last && update.number <= from.last->number) {
    return;
  }
  const auto refuse = [&](const char* why) {
    if (!from.refused) {
      from.refused = true;
      Log(LogLevel::kInfo, "race %u: an update of the %s's car refused: %s (said once a race)",
          race_, NameOf(racer), why);
    }
  };
  const double passed = from.allowed_at ? double(std::max<Micros>(0, now - *from.allowed_at)) / double(kSecond)
                                        : kMostUpdatesAtOnce;
  from.allowed = std::min(kMostUpdatesAtOnce, from.allowed + passed * kMostUpdatesPerSecond);
  from.allowed_at = now;
  if (from.allowed < 1) {
    refuse("too many of them");
    return;
  }
  from.allowed -= 1;
  if (const char* why = WhyImpossible(from, update, now)) {
    refuse(why);
    return;
  }
  from.last = update;
  if (update.at >= uint64_t(starts_at_)) {
    from.sp = update.sp;
  }
  send_(1 - racer, net::Bytes(message.begin(), message.end()), false);
}

bool Race::OnReport(int racer, const net::RoundReport& report, Micros now) {
  if (report.race != race_ || over() || report.round < round_) {
    return true;  // late
  }
  if (report.round > round_ || phase_ != Phase::kRacing || now + kClockError < starts_at_) {
    Log(LogLevel::kInfo, "race %u: the %s reported round %u before it started", race_,
        NameOf(racer), report.round);
    return false;
  }
  if (racers_[size_t(racer)].report) {
    return true;  // the first counts
  }
  racers_[size_t(racer)].report = report;
  if (racers_[size_t(1 - racer)].report) {
    Settle();
    loading_since_ = now;
  } else {
    first_report_at_ = now;
  }
  return true;
}

// The least of what the owner reported and what its updates said.
uint32_t Race::SpLeft(const Racer& racer, uint32_t unknown) {
  if (!racer.report && !racer.sp) {
    return unknown;
  }
  return std::min(racer.report ? racer.report->own_sp : net::kFullSp,
                  racer.sp.value_or(net::kFullSp));
}

std::optional<int> Race::stalled() const {
  if (!failed_ || racers_[0].loaded == racers_[1].loaded) {
    return std::nullopt;
  }
  return racers_[0].loaded ? 1 : 0;
}

// Each owner's word on its SP comes first, then what the two agree on. Where
// they don't, the car with more SP won: the same for host and guest, unlike
// the original, which took the host's word. A lone report is taken as it is.
Winner Race::Decide() const {
  const std::array<uint32_t, 2> sp = {SpLeft(racers_[0], net::kFullSp),
                                      SpLeft(racers_[1], net::kFullSp)};
  const auto& host = racers_[0].report;
  const auto& guest = racers_[1].report;
  if (sp[0] == 0 && sp[1] == 0) {
    return host && guest && host->winner == guest->winner ? host->winner : Winner::kDraw;
  }
  if (sp[0] == 0 || sp[1] == 0) {
    return sp[0] == 0 ? Winner::kGuest : Winner::kHost;
  }
  if (!host || !guest) {
    return host ? host->winner : guest->winner;
  }
  if (host->winner == guest->winner) {
    return host->winner;
  }
  return sp[0] == sp[1] ? Winner::kDraw : sp[0] > sp[1] ? Winner::kHost : Winner::kGuest;
}

void Race::Settle() {
  const Winner winner = Decide();
  const auto& host = racers_[0].report;
  const auto& guest = racers_[1].report;
  if (!host || !guest) {
    Log(LogLevel::kInfo, "race %u: round %u settled without the %s's report", race_, round_,
        NameOf(host ? 1 : 0));
  }
  if ((host && host->winner != winner) || (guest && guest->winner != winner)) {
    Log(LogLevel::kInfo,
        "race %u: round %u reports differ: host says %s with %u SP, guest says %s with %u SP; "
        "settled as %s",
        race_, round_, host ? NameOf(host->winner) : "nothing", host ? host->own_sp : 0,
        guest ? NameOf(guest->winner) : "nothing", guest ? guest->own_sp : 0, NameOf(winner));
  }
  // The next round starts where the winner was: its own word, when it's in.
  const auto& best = winner == Winner::kGuest ? (guest ? guest : host) : (host ? host : guest);
  for (size_t i = 0; i < 2; i++) {
    net::Tally& tally = racers_[i].tally;
    tally.rounds++;
    tally.own_wins += winner == Winner(i) ? 1 : 0;
    tally.opponent_wins += winner == Winner(1 - i) ? 1 : 0;
    tally.own_sp += SpLeft(racers_[i], 0);  // one never heard from earns nothing for its SP
  }
  const uint8_t host_wins = uint8_t(racers_[0].tally.own_wins);
  const uint8_t guest_wins = uint8_t(racers_[1].tally.own_wins);
  const int most_rounds = 2 * wins_needed_ + 3;
  const bool race_over =
      std::max(host_wins, guest_wins) >= wins_needed_ || round_ + 1 >= most_rounds;
  SendBoth(net::Write(net::RoundResult{race_, round_, winner, best->route_position,
                                       uint8_t(race_over), host_wins, guest_wins}));
  Log(LogLevel::kInfo, "race %u: round %u: %s, %u to %u%s", race_, round_, NameOf(winner),
      host_wins, guest_wins, race_over ? ", over" : "");
  phase_ = race_over ? Phase::kOver : Phase::kLoading;
  round_ += race_over ? 0 : 1;
  for (Racer& racer : racers_) {
    racer.loaded = false;
    racer.report.reset();
    racer.last.reset();
    racer.sp.reset();
  }
}

void Race::SettleReported() {
  if (phase_ == Phase::kRacing && (racers_[0].report || racers_[1].report)) {
    Settle();
    loading_since_.reset();  // from the next Tick
  }
}

void Race::Tick(Micros now) {
  if (!loading_since_) {
    loading_since_ = now;
  }
  if (phase_ == Phase::kLoading && now - *loading_since_ >= kMostLoading) {
    Log(LogLevel::kInfo, "race %u: given up, round %u never loaded by the %s", race_, round_,
        racers_[0].loaded ? "guest" : racers_[1].loaded ? "host" : "two of them");
    failed_ = true;
    phase_ = Phase::kOver;
  } else if (phase_ == Phase::kRacing && (racers_[0].report || racers_[1].report) &&
             now - first_report_at_ >= kReportWait) {
    Settle();
    loading_since_ = now;
  }
}

}  // namespace server
