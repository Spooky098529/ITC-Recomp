#include "src/matches.h"

#include <algorithm>
#include <array>
#include <deque>
#include <optional>
#include <random>
#include <unordered_map>
#include <utility>
#include <vector>

#include "src/log.h"
#include "src/race.h"

namespace server {

using net::Type;

namespace {

// Lobby requests one player may make: this many at once, then this many a
// second. Most are passed on, and more could fill the opponent's connection
// until it's taken for dead. Race messages aren't counted here.
constexpr int64_t kRequestsAtOnce = 40;
constexpr int64_t kRequestsPerSecond = 10;
constexpr net::Micros kRequestTime = 1'000'000 / kRequestsPerSecond;

constexpr int kHost = 0;
constexpr int kGuest = 1;

const char* Text(net::LeftWhy why) {
  switch (why) {
    case net::LeftWhy::kLeft: return "left";
    case net::LeftWhy::kLost: return "lost";
    case net::LeftWhy::kServer: return "server closing";
  }
  return "?";
}

struct PlayerState {
  std::string name;
  uint64_t match = 0;           // 0: in none
  net::Player shown;            // as the opponent and searches see them
  std::optional<net::Car> car;  // the last sent, kept from match to match
  // When the requests made so far are used up; behind the time: none are.
  std::optional<net::Micros> requests_until;
};

struct Match {
  uint64_t id = 0;
  std::array<uint64_t, 2> racers{};  // the host, then the guest (0: none)
  net::Rules rules;
  uint64_t waiting = 0;       // since when: lower has waited longer
  bool host_in_lobby = true;  // not from a race's start until back from its results
  bool guest_ready = false;
  std::unique_ptr<Race> race;  // only while it runs

  bool Open() const { return racers[kGuest] == 0 && host_in_lobby && !race; }
};

// What a player says of themselves, with the server's own id and name.
net::Player Shown(net::Player sent, uint64_t id, const std::string& name) {
  sent.id = id;
  sent.name = name;
  return sent;
}

bool Fits(const net::Search& search, const net::Rules& rules) {
  return (search.course == net::kAnyCourse || search.course == rules.course) &&
         (search.wins_needed == 0 || search.wins_needed == rules.wins_needed) &&
         (search.other_cars == 2 || search.other_cars == rules.other_cars);
}

}  // namespace

struct Matches::State {
  struct Outgoing {
    uint64_t player;
    net::Bytes message;
    bool reliable;
  };

  State(Send send_to, uint64_t seed)
      : send(std::move(send_to)), random(seed), next_race(uint32_t(random())) {}

  // Messages wait here until the state is settled: `send` may find the
  // connection dead and call Left at once.
  template <class M>
  void Tell(uint64_t player, const M& message) {
    outbox.push_back({player, net::Write(message), true});
  }
  void Flush() {
    if (flushing) {
      return;
    }
    flushing = true;
    while (!outbox.empty()) {
      const Outgoing next = std::move(outbox.front());
      outbox.pop_front();
      send(next.player, next.message, next.reliable);
    }
    flushing = false;
  }

  Match* MatchOf(const PlayerState& player) {
    const auto found = matches.find(player.match);
    return found == matches.end() ? nullptr : &found->second;
  }
  net::Listing ListingOf(const Match& match) {
    return {match.id, players.at(match.racers[kHost]).shown, match.rules};
  }
  bool MayRequest(PlayerState& player, net::Micros now) {
    const net::Micros until = std::max(player.requests_until.value_or(now), now) + kRequestTime;
    if (until - now > kRequestsAtOnce * kRequestTime) {
      return false;
    }
    player.requests_until = until;
    return true;
  }

  // The host is told, so that both agree whatever crossed on the way.
  void NotReady(Match& match) {
    if (match.guest_ready) {
      match.guest_ready = false;
      Tell(match.racers[kHost], net::Ready{0});
    }
  }
  void EndRaceIfOver(Match& match) {
    if (!match.race || !match.race->over()) {
      return;
    }
    const bool failed = match.race->failed();
    match.race.reset();
    if (failed) {
      // To each side it's as if the other had left: the host keeps the match.
      Log(LogLevel::kInfo, "match %016llx: race failed, guest removed",
          (unsigned long long)match.id);
      Tell(match.racers[kHost], net::OpponentLeft{net::LeftWhy::kServer});
      Tell(match.racers[kGuest], net::OpponentLeft{net::LeftWhy::kServer});
      RemoveGuest(match);
    }
  }
  void RemoveGuest(Match& match) {
    players.at(match.racers[kGuest]).match = 0;
    match.race.reset();
    match.racers[kGuest] = 0;
    match.guest_ready = false;
    match.waiting = next_waiting++;
  }
  void LeaveMatch(uint64_t id, PlayerState& player, net::LeftWhy why);

  void Create(uint64_t id, PlayerState& player, const net::CreateMatch& create);
  void Change(uint64_t id, PlayerState& player, const net::ChangeRules& change);
  void Find(uint64_t id, const net::Search& search);
  void JoinMatch(uint64_t id, PlayerState& player, const net::Join& join);
  void TakeCar(uint64_t id, PlayerState& player, const net::Car& car);
  void SetReady(uint64_t id, PlayerState& player, const net::Ready& ready);
  void StartRace(uint64_t id, PlayerState& player);
  void Return(uint64_t id, PlayerState& player);
  bool Request(uint64_t id, PlayerState& player, net::ByteView message);
  bool RaceMessage(uint64_t id, PlayerState& player, net::ByteView message, net::Micros now);

  Send send;
  std::mt19937_64 random;
  uint32_t next_race;
  uint64_t next_waiting = 1;
  std::unordered_map<uint64_t, PlayerState> players;
  std::unordered_map<uint64_t, Match> matches;
  std::deque<Outgoing> outbox;
  bool flushing = false;
};

void Matches::State::LeaveMatch(uint64_t id, PlayerState& player, net::LeftWhy why) {
  Match* match = MatchOf(player);
  player.match = 0;
  if (match == nullptr) {
    return;
  }
  const uint64_t match_id = match->id;
  const bool was_host = match->racers[kHost] == id;
  const uint64_t other = match->racers[was_host ? kGuest : kHost];
  Log(LogLevel::kInfo, "match %016llx: %s %s (%s)%s", (unsigned long long)match_id,
      was_host ? "host" : "guest", player.name.c_str(), Text(why),
      match->race ? ", race canceled" : "");
  if (other != 0) {
    Tell(other, net::OpponentLeft{why});
  }
  if (was_host) {
    if (other != 0) {
      players.at(other).match = 0;
    }
    matches.erase(match_id);
    return;
  }
  RemoveGuest(*match);
}

void Matches::State::Create(uint64_t id, PlayerState& player, const net::CreateMatch& create) {
  if (player.match != 0) {
    Log(LogLevel::kInfo, "%s: create refused, in a match already", player.name.c_str());
    Tell(id, net::MatchCreated{0});
    return;
  }
  uint64_t match_id;
  do {
    match_id = random();
  } while (match_id == 0 || matches.contains(match_id));
  player.shown = Shown(create.host, id, player.name);
  player.match = match_id;
  Match& match = matches[match_id];
  match.id = match_id;
  match.racers[kHost] = id;
  match.rules = create.rules;
  match.waiting = next_waiting++;
  Log(LogLevel::kInfo, "match %016llx: made by %s, course %d, wins %d",
      (unsigned long long)match_id, player.name.c_str(), match.rules.course,
      match.rules.wins_needed);
  Tell(id, net::MatchCreated{match_id});
}

void Matches::State::Change(uint64_t id, PlayerState& player, const net::ChangeRules& change) {
  Match* match = MatchOf(player);
  if (match == nullptr || match->racers[kHost] != id || match->race) {
    Log(LogLevel::kInfo, "%s: rules ignored, not a host in the lobby", player.name.c_str());
    return;
  }
  match->host_in_lobby = true;
  match->rules = change.rules;
  NotReady(*match);
  if (match->racers[kGuest] != 0) {
    Tell(match->racers[kGuest], net::RulesChanged{change.rules});
  }
}

void Matches::State::Find(uint64_t id, const net::Search& search) {
  std::vector<const Match*> found;
  for (const auto& [match_id, match] : matches) {
    if (match.Open() && match.racers[kHost] != id && Fits(search, match.rules)) {
      found.push_back(&match);
    }
  }
  const size_t count = std::min(found.size(), net::kMostListings);
  std::partial_sort(found.begin(), found.begin() + std::ptrdiff_t(count), found.end(),
                    [](const Match* a, const Match* b) { return a->waiting < b->waiting; });
  net::Listings listings;
  listings.request = search.request;
  for (size_t i = 0; i < count; i++) {
    listings.matches.push_back(ListingOf(*found[i]));
  }
  Tell(id, listings);
}

void Matches::State::JoinMatch(uint64_t id, PlayerState& player, const net::Join& join) {
  const auto found = matches.find(join.match);
  net::JoinAnswer answer;
  if (player.match != 0 || found == matches.end()) {
    answer.result = net::JoinResult::kGone;
  } else if (!found->second.Open()) {
    answer.result = net::JoinResult::kFull;
  }
  if (answer.result != net::JoinResult::kOk) {
    Log(LogLevel::kInfo, "%s: join refused, %s", player.name.c_str(),
        player.match != 0                                ? "in a match already"
        : answer.result == net::JoinResult::kFull ? "full"
                                                         : "gone");
    Tell(id, answer);
    return;
  }
  Match& match = found->second;
  const uint64_t host_id = match.racers[kHost];
  const PlayerState& host = players.at(host_id);
  player.shown = Shown(join.guest, id, player.name);
  player.match = match.id;
  match.racers[kGuest] = id;
  match.guest_ready = false;
  Log(LogLevel::kInfo, "match %016llx: %s joined %s", (unsigned long long)match.id,
      player.name.c_str(), host.name.c_str());
  answer.match = ListingOf(match);
  Tell(id, answer);
  Tell(host_id, net::OpponentJoined{player.shown});
  if (host.car) {
    Tell(id, *host.car);
  }
  if (player.car) {
    Tell(host_id, *player.car);
  }
}

void Matches::State::TakeCar(uint64_t id, PlayerState& player, const net::Car& car) {
  player.car = car;
  Match* match = MatchOf(player);
  if (match == nullptr) {
    return;
  }
  // Passed on in a race too: one that crossed the start is still the last.
  NotReady(*match);
  const uint64_t other = match->racers[match->racers[kHost] == id ? kGuest : kHost];
  if (other != 0) {
    Tell(other, car);
  }
}

void Matches::State::SetReady(uint64_t id, PlayerState& player, const net::Ready& ready) {
  Match* match = MatchOf(player);
  // No match: the host left while this was on its way.
  if (match == nullptr || match->racers[kGuest] != id || match->race ||
      match->guest_ready == (ready.ready != 0)) {
    return;
  }
  match->guest_ready = ready.ready != 0;
  Tell(match->racers[kHost], ready);
}

void Matches::State::StartRace(uint64_t id, PlayerState& player) {
  Match* match = MatchOf(player);
  if (match == nullptr || match->racers[kHost] != id || match->race) {
    Log(LogLevel::kInfo, "%s: start ignored, not a host in the lobby", player.name.c_str());
    return;
  }
  match->host_in_lobby = true;
  const uint64_t guest = match->racers[kGuest];
  if (guest == 0) {
    return;  // OpponentLeft is on its way
  }
  if (!match->guest_ready) {
    Log(LogLevel::kInfo, "match %016llx: start refused, guest not ready",
        (unsigned long long)match->id);
    Tell(id, net::Ready{0});
    return;
  }
  if (!player.car || !players.at(guest).car) {
    Log(LogLevel::kInfo, "match %016llx: start refused, no car from the %s",
        (unsigned long long)match->id, player.car ? "guest" : "host");
    return;
  }
  const uint8_t course = match->rules.course == net::kAnyCourse
                             ? uint8_t(random() % net::kCourses)
                             : match->rules.course;
  if (++next_race == 0) {
    next_race = 1;
  }
  match->guest_ready = false;
  match->host_in_lobby = false;
  Log(LogLevel::kInfo, "match %016llx: race %u starts, course %d", (unsigned long long)match->id,
      next_race, course);
  match->race = std::make_unique<Race>(
      next_race, match->rules, course,
      [this, racers = match->racers](int racer, const net::Bytes& message, bool reliable) {
        outbox.push_back({racers[size_t(racer)], message, reliable});
      });
  EndRaceIfOver(*match);
}

void Matches::State::Return(uint64_t id, PlayerState& player) {
  Match* match = MatchOf(player);
  if (match == nullptr) {
    return;  // the host left while this was on its way
  }
  if (match->race) {
    Log(LogLevel::kInfo, "%s: back to lobby ignored, the race runs", player.name.c_str());
    return;
  }
  // The guest's needs nothing: being ready says they're back.
  if (match->racers[kHost] == id) {
    match->host_in_lobby = true;
  }
}

bool Matches::State::RaceMessage(uint64_t id, PlayerState& player, net::ByteView message,
                                 net::Micros now) {
  Match* match = MatchOf(player);
  if (match != nullptr && match->race) {
    const bool good = match->race->Message(match->racers[kHost] == id ? 0 : 1, message, now);
    EndRaceIfOver(*match);
    return good;
  }
  switch (Type(message[0])) {  // late, but still has to be whole
    case Type::kLoaded: return net::Read<net::Loaded>(message).has_value();
    case Type::kCarUpdate: return net::Read<net::CarUpdate>(message).has_value();
    default: return net::Read<net::RoundReport>(message).has_value();
  }
}

bool Matches::State::Request(uint64_t id, PlayerState& player, net::ByteView message) {
  const auto with = [&]<class M>(std::optional<M> read, auto&& take) {
    if (read) {
      take(*read);
    }
    return read.has_value();
  };
  switch (Type(message[0])) {
    case Type::kCreateMatch:
      return with(net::Read<net::CreateMatch>(message),
                  [&](const auto& m) { Create(id, player, m); });
    case Type::kChangeRules:
      return with(net::Read<net::ChangeRules>(message),
                  [&](const auto& m) { Change(id, player, m); });
    case Type::kSearch:
      return with(net::Read<net::Search>(message), [&](const auto& m) { Find(id, m); });
    case Type::kJoin:
      return with(net::Read<net::Join>(message), [&](const auto& m) { JoinMatch(id, player, m); });
    case Type::kLeave:
      return with(net::Read<net::Leave>(message),
                  [&](const auto&) { LeaveMatch(id, player, net::LeftWhy::kLeft); });
    case Type::kCar:
      return with(net::Read<net::Car>(message), [&](const auto& m) { TakeCar(id, player, m); });
    case Type::kReady:
      return with(net::Read<net::Ready>(message), [&](const auto& m) { SetReady(id, player, m); });
    case Type::kStart:
      return with(net::Read<net::Start>(message), [&](const auto&) { StartRace(id, player); });
    case Type::kBackToLobby:
      return with(net::Read<net::BackToLobby>(message), [&](const auto&) { Return(id, player); });
    default:
      return false;  // the server's own, or none at all
  }
}

Matches::Matches(Send send, uint64_t seed)
    : state_(std::make_unique<State>(std::move(send), seed)) {}
Matches::~Matches() = default;

void Matches::Joined(uint64_t player, const std::string& name) {
  Left(player, net::LeftWhy::kLost);  // normally does nothing: one login a player
  state_->players[player].name = name;
}

void Matches::Left(uint64_t player, net::LeftWhy why) {
  const auto found = state_->players.find(player);
  if (found == state_->players.end()) {
    return;
  }
  state_->LeaveMatch(player, found->second, why);
  state_->players.erase(found);
  std::erase_if(state_->outbox, [&](const auto& waiting) { return waiting.player == player; });
  state_->Flush();
}

bool Matches::Message(uint64_t player, net::ByteView message, net::Micros now) {
  const auto found = state_->players.find(player);
  if (found == state_->players.end() || message.empty()) {
    return false;
  }
  const Type type = Type(message[0]);
  bool good;
  if (type == Type::kLoaded || type == Type::kCarUpdate || type == Type::kRoundReport) {
    good = state_->RaceMessage(player, found->second, message, now);
  } else if (!state_->MayRequest(found->second, now)) {
    Log(LogLevel::kInfo, "%s: too many requests", found->second.name.c_str());
    good = false;
  } else {
    good = state_->Request(player, found->second, message);
  }
  state_->Flush();
  return good;
}

void Matches::Tick(net::Micros now) {
  for (auto& [id, match] : state_->matches) {
    if (match.race) {
      match.race->Tick(now);
      state_->EndRaceIfOver(match);
    }
  }
  state_->Flush();
}

std::string Matches::Doing(uint64_t player) const {
  const auto found = state_->players.find(player);
  if (found == state_->players.end()) {
    return "";
  }
  const Match* const match = state_->MatchOf(found->second);
  if (match == nullptr) {
    return "in the menus";
  }
  const uint64_t other = match->racers[match->racers[kHost] == player ? kGuest : kHost];
  const auto opponent = state_->players.find(other);
  if (opponent == state_->players.end()) {
    return "waiting for an opponent";
  }
  return (match->race ? "racing " : "in a lobby with ") + opponent->second.name;
}

size_t Matches::match_count() const { return state_->matches.size(); }

size_t Matches::race_count() const {
  return size_t(std::count_if(state_->matches.begin(), state_->matches.end(),
                              [](const auto& entry) { return entry.second.race != nullptr; }));
}

}  // namespace server
