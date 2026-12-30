#include "src/server.h"

#include <algorithm>
#include <cinttypes>
#include <map>
#include <set>
#include <unordered_map>
#include <utility>
#include <vector>

#include "multiplayer/net/handshake.h"
#include "multiplayer/net/link.h"
#include "multiplayer/net/messages.h"
#include "src/files.h"
#include "src/log.h"

namespace server {

namespace {

using net::Micros;

// Between looks at every connection: timeouts, resends, acknowledgments with
// nothing else to carry them. New messages don't wait for it.
constexpr Micros kSweepEvery = 20'000;
constexpr Micros kIdleWait = 1'000'000;
// A connection being closed is kept this long, so its last message arrives.
constexpr Micros kClosingTime = 2'000'000;
constexpr Micros kForgetAddressesEvery = 10'000'000;
constexpr Micros kLogRefusalsEvery = 10'000'000;

// An allowance: `burst` at once, `rate` a second in the long run.
struct Allowance {
  double rate;
  double burst;
};
// A game sends about 100 packets a second in a race (updates, pings,
// acknowledgments), and what it saved up after its connection stalled.
constexpr Allowance kPackets{300, 600};
// Only a log-in is to be said: a stranger can't make the server hold much.
constexpr Allowance kPacketsBeforeLogin{5, 30};
// Messages by cost: what a race needs 30 times a second is cheap, the rest
// (searches, and what's passed on to the opponent reliably) isn't.
constexpr Allowance kMessages{200, 600};
constexpr double kCheapMessage = 1;
constexpr double kMessage = 5;
// New connections. Each costs two key agreements, and maybe a name.
constexpr Allowance kConnectionsPerAddress{0.2, 20};
constexpr Allowance kConnectionsInAll{200, 400};

class Bucket {
 public:
  Bucket(const Allowance& allowance, Micros now)
      : allowance_(allowance), left_(allowance.burst), at_(now) {}
  bool Has(double cost, Micros now) {
    left_ = std::min(allowance_.burst,
                     left_ + allowance_.rate * double(std::max<Micros>(0, now - at_)) / 1e6);
    at_ = std::max(at_, now);
    return left_ >= cost;
  }
  bool Take(double cost, Micros now) {
    if (!Has(cost, now)) {
      return false;
    }
    left_ -= cost;
    return true;
  }
  bool Full(Micros now) { return Has(allowance_.burst, now); }

 private:
  Allowance allowance_;
  double left_;
  Micros at_;
};

enum class Phase : uint8_t {
  kLoggingIn,
  kPlaying,
  kClosing,  // only what it was last told is still sent
  kGone,     // removed at the next Reap
};

struct Connection {
  uint32_t number;
  net::Key open;  // the client's, from its Hello
  net::Bytes accept;
  net::Hash transcript;
  net::Link link;
  net::Address address;    // where its newest packet came from
  uint32_t first_ip;       // whose limits it counts against
  uint32_t proven_ip;      // showed it receives there, with a cookie
  size_t credit = 0;       // bytes an unproven address may still be sent
  uint64_t newest = 0;     // the newest packet's number plus 1
  Micros made;
  Phase phase = Phase::kLoggingIn;
  Micros closed_at = 0;
  uint64_t player = 0;
  net::Key key{};  // the player's own, once logged in
  Micros logged_in = 0;
  std::string name;
  Bucket packets;
  Bucket messages;
  bool to_flush = false;
};

struct Caller {  // an address with, or lately with, connections
  size_t open = 0;
  size_t half_open = 0;
  Bucket attempts;
};

bool ThisPc(uint32_t ip) { return ip >> 24 == 127; }

// A packet's number (link.h's layout); only for one the Link has checked.
uint64_t NumberOf(net::ByteView packet) {
  net::Reader in(packet);
  in.U8();
  in.U32();
  return in.U64();
}

uint64_t RandomNumber() {
  std::array<uint8_t, 8> bytes{};
  if (!net::RandomBytes(bytes)) {
    return 0;
  }
  return net::Reader(bytes).U64();
}

}  // namespace

struct Server::State {
  State(Names& names, const Limits& limits, Send send, const net::ServerHandshake& handshake,
        uint64_t seed, const Bans* bans, Ranks* ranks)
      : names(names), bans(bans), ranks(ranks), limits(limits), send(std::move(send)), handshake(handshake),
        matches([this](uint64_t player, const net::Bytes& message,
                       bool reliable) { ToPlayer(player, message, reliable); },
                seed, ranks) {}

  // --- Sending ---

  void Queue(Connection& c, const net::Bytes& message, bool reliable) {
    if (c.phase == Phase::kGone) {
      return;
    }
    if (!c.link.Send(message, reliable)) {
      Drop(c, net::LeftWhy::kLost, "too much sent to it isn't acknowledged");
      return;
    }
    if (!c.to_flush) {
      c.to_flush = true;
      to_flush.push_back(c.number);
    }
  }

  void ToPlayer(uint64_t player, const net::Bytes& message, bool reliable) {
    if (stopping != 0 && player != stopping) {
      told_while_stopping = message;
    }
    if (const auto at = players.find(player); at != players.end()) {
      Queue(*at->second, message, reliable);
    }
  }

  void Flush(Connection& c, Micros now) {
    c.to_flush = false;
    c.link.Flush(now, [&](net::ByteView packet) {
      // A player's packets with someone else's return address must not turn
      // the server on them. What's held back counts as lost on the way.
      if (c.address.ip != c.proven_ip) {
        if (packet.size() > c.credit) {
          return;
        }
        c.credit -= packet.size();
      }
      send(c.address, packet);
    });
  }

  // --- Closing ---

  // Out of its phase's counts. Matches hears of it in Reap: this can run
  // inside one of its calls.
  void Leave(Connection& c, net::LeftWhy why) {
    if (c.phase == Phase::kPlaying) {
      players.erase(c.player);
      left.emplace_back(c.player, why);
    } else if (c.phase == Phase::kLoggingIn) {
      half_open--;
      callers.at(c.first_ip).half_open--;
    }
  }

  void Drop(Connection& c, net::LeftWhy why, const char* reason) {
    if (c.phase == Phase::kGone) {
      return;
    }
    if (c.phase == Phase::kPlaying) {
      Log(LogLevel::kInfo, "%s (%016" PRIx64 ") is gone: %s", c.name.c_str(), c.player, reason);
    } else {
      Log(LogLevel::kDebug, "connection %08x from %s dropped: %s", c.number,
          c.address.text().c_str(), reason);
    }
    Leave(c, why);
    c.phase = Phase::kGone;
    gone.push_back(c.number);
  }

  // Lets what it was last told arrive, then drops it.
  void Close(Connection& c, net::LeftWhy why, Micros now) {
    if (c.phase == Phase::kClosing || c.phase == Phase::kGone) {
      return;
    }
    Leave(c, why);
    c.phase = Phase::kClosing;
    c.closed_at = now;
  }

  void TellMatches() {
    while (!left.empty()) {
      const auto [player, why] = left.back();
      left.pop_back();
      matches.Left(player, why);
    }
  }

  void Reap() {
    TellMatches();
    for (const uint32_t number : gone) {
      const auto at = connections.find(number);
      by_open.erase(at->second->open);
      callers.at(at->second->first_ip).open--;
      connections.erase(at);
    }
    gone.clear();
  }

  // --- Connecting ---

  void NoteRefused(const net::Address& to, const char* reason, Micros now) {
    refused++;
    if (!refusal_logged_at || now - *refusal_logged_at >= kLogRefusalsEvery) {
      Log(LogLevel::kInfo, "%zu refused a connection, the last one: %s", refused, reason);
      Log(LogLevel::kDebug, "the last one refused was %s", to.text().c_str());
      refusal_logged_at = now;
      refused = 0;
    }
  }

  void Refuse(const net::Address& to, const char* reason, Micros now) {
    NoteRefused(to, reason, now);
    send(to, net::ServerHandshake::Refuse(net::Refusal::kFull));
  }

  bool BannedIp(uint32_t ip) const { return bans != nullptr && !ThisPc(ip) && bans->HasIp(ip); }

  void Hello(const net::Address& from, net::ByteView packet, Micros now) {
    if (BannedIp(from.ip)) {  // no answer: to them the server isn't there
      return NoteRefused(from, "its address is banned", now);
    }
    const auto answer = handshake.Hello(packet, from.bytes(), now);
    if (!answer.packet.empty()) {
      send(from, answer.packet);
      return;
    }
    if (!answer.caller) {
      return;
    }
    if (const auto at = by_open.find(*answer.caller); at != by_open.end()) {
      // Accept got lost, or the player shows it's at its new address. Whoever
      // copied the key can get here too: the connection doesn't move for it.
      Connection& c = *at->second;
      if (c.address.ip == from.ip) {
        c.proven_ip = from.ip;
      }
      send(from, c.accept);
      return;
    }
    if (players.size() >= limits.players) {
      return Refuse(from, "the server is full", now);
    }
    if (half_open >= limits.half_open) {
      return Refuse(from, "too many are logging in", now);
    }
    Caller& caller =
        callers.try_emplace(from.ip, Caller{0, 0, Bucket(kConnectionsPerAddress, now)})
            .first->second;
    if (!ThisPc(from.ip)) {
      if (caller.open >= limits.open_per_address ||
          caller.half_open >= limits.half_open_per_address) {
        return Refuse(from, "too many connections from one address", now);
      }
      if (!caller.attempts.Take(1, now)) {
        return Refuse(from, "connecting too often from one address", now);
      }
    }
    if (!attempts) {
      attempts.emplace(kConnectionsInAll, now);
    }
    if (!attempts->Take(1, now)) {
      return Refuse(from, "too many are connecting", now);
    }
    uint32_t number = 0;
    while (number == 0 || connections.contains(number)) {
      number = uint32_t(RandomNumber());
      if (number == 0 && ++no_random > 16) {
        Log(LogLevel::kError, "the system gives no random bytes: nobody can connect");
        no_random = 0;
        return;
      }
    }
    no_random = 0;
    auto accepted = net::ServerHandshake::Accept(*answer.caller, number);
    if (!accepted) {
      return;
    }
    auto made = std::make_unique<Connection>(Connection{
        .number = number,
        .open = *answer.caller,
        .accept = std::move(accepted->packet),
        .transcript = accepted->keys.transcript,
        .link = net::Link(number, accepted->keys.to_client, accepted->keys.to_server, now),
        .address = from,
        .first_ip = from.ip,
        .proven_ip = from.ip,
        .made = now,
        .name = {},
        .packets = Bucket(kPacketsBeforeLogin, now),
        .messages = Bucket(kMessages, now),
    });
    Connection& c = *made;
    by_open.emplace(c.open, &c);
    connections.emplace(number, std::move(made));
    caller.open++;
    caller.half_open++;
    half_open++;
    Log(LogLevel::kDebug, "connection %08x from %s", number, from.text().c_str());
    send(from, c.accept);
  }

  // --- Logging in ---

  void Answer(Connection& c, net::LoginResult result, Micros now) {
    const uint64_t player = result == net::LoginResult::kOk ? c.player : 0;
    Queue(c, net::Write(net::LoginAnswer{result, player}), true);
    if (result != net::LoginResult::kOk) {
      Close(c, net::LeftWhy::kLeft, now);
    }
  }

  void Login(Connection& c, net::ByteView message, Micros now) {
    if (net::TypeOf(message) != net::Type::kLogin) {
      return Drop(c, net::LeftWhy::kLost, "its first message isn't a log-in");
    }
    const auto login = net::Read<net::Login>(message);
    if (!login) {  // the rest of it can't be wrong in an honest game
      Log(LogLevel::kInfo, "a log-in refused: not a name");
      return Answer(c, net::LoginResult::kBadName, now);
    }
    // Before the name, so nobody takes one for a key that isn't theirs.
    if (!net::SignatureHolds(login->signature, login->public_key, net::LoginText(c.transcript))) {
      return Drop(c, net::LeftWhy::kLost, "its log-in isn't signed by its key");
    }
    const uint64_t player = net::PlayerId(login->public_key);
    if (bans != nullptr && bans->Has(login->public_key)) {
      Log(LogLevel::kInfo, "%s (%016" PRIx64 ") refused: banned", login->name.c_str(), player);
      return Drop(c, net::LeftWhy::kLost, "banned");
    }
    const auto older = players.find(player);
    if (older == players.end() && players.size() >= limits.players) {
      return Drop(c, net::LeftWhy::kLost, "the server filled up while it logged in");
    }
    switch (names.Take(login->name, login->public_key)) {
      case Names::Claim::kOk:
        break;
      case Names::Claim::kTaken:
        Log(LogLevel::kInfo, "a log-in refused: the name %s is taken", login->name.c_str());
        return Answer(c, net::LoginResult::kNameTaken, now);
      case Names::Claim::kBad:
        Log(LogLevel::kInfo, "a log-in refused: not a name");
        return Answer(c, net::LoginResult::kBadName, now);
    }
    if (older != players.end()) {
      Log(LogLevel::kInfo, "%s (%016" PRIx64 ") logged in again: the older connection is closed",
          login->name.c_str(), player);
      Answer(*older->second, net::LoginResult::kElsewhere, now);
      TellMatches();  // the older one leaves before the new one comes
    }
    Leave(c, net::LeftWhy::kLeft);  // the half-open ones
    c.phase = Phase::kPlaying;
    c.player = player;
    c.key = login->public_key;
    c.logged_in = now;
    c.name = login->name;
    c.packets = Bucket(kPackets, now);
    players.emplace(player, &c);
    Log(LogLevel::kInfo, "%s (%016" PRIx64 ") logged in, %zu online", c.name.c_str(), player,
        players.size());
    Answer(c, net::LoginResult::kOk, now);
    matches.Joined(player, c.name, c.key);
  }

  // --- Messages ---

  void Message(Connection& c, net::ByteView message, Micros now) {
    const auto type = net::TypeOf(message);
    const bool cheap = type == net::Type::kPing || type == net::Type::kCarUpdate;
    if (!c.messages.Take(cheap ? kCheapMessage : kMessage, now)) {
      return Drop(c, net::LeftWhy::kLost, "too many messages");
    }
    if (type == net::Type::kPing) {  // before the log-in too: a lost log-in lets one pass it
      const auto ping = net::Read<net::Ping>(message);
      if (!ping) {
        return Drop(c, net::LeftWhy::kLost, "a malformed ping");
      }
      return Queue(c, net::Write(net::Pong{ping->sent, uint64_t(now)}), false);
    }
    if (!type) {  // server.h: logging out
      if (c.phase == Phase::kPlaying) {
        Log(LogLevel::kInfo, "%s (%016" PRIx64 ") logged out", c.name.c_str(), c.player);
        BlameSilentOpponent(c, now);
      }
      return Close(c, net::LeftWhy::kLeft, now);
    }
    if (c.phase == Phase::kLoggingIn) {
      return Login(c, message, now);
    }
    if (net::Read<net::Leave>(message)) {
      BlameSilentOpponent(c, now);
    }
    if (type == net::Type::kLogin || !matches.Message(c.player, message, now)) {
      Log(LogLevel::kInfo, "%s sent a bad message of type %d, %zu bytes", c.name.c_str(),
          int(*type), message.size());
      Drop(c, net::LeftWhy::kLost, "a message that makes no sense");
    }
  }

  void Data(const net::Address& from, net::ByteView packet, uint32_t number, Micros now) {
    const auto at = connections.find(number);
    if (at == connections.end()) {
      return;
    }
    Connection& c = *at->second;
    // Only packets that prove to be its own are counted, or a stranger could
    // use up a player's allowance. One over it counts as lost on the way.
    if (!c.packets.Has(1, now)) {
      return;
    }
    const bool good = c.link.Receive(packet, now);
    if (c.link.broken()) {
      return Drop(c, net::LeftWhy::kLost, "a malformed packet");
    }
    if (!good) {
      return;
    }
    c.packets.Take(1, now);
    // Follow the player to a new address, unless this packet is an old one
    // that was long on its way from the last.
    if (const uint64_t sent = NumberOf(packet); sent >= c.newest) {
      c.newest = sent + 1;
      if (c.address != from) {
        Log(LogLevel::kDebug, "connection %08x moved from %s to %s", c.number,
            c.address.text().c_str(), from.text().c_str());
        if (c.address.ip != from.ip) {
          c.credit = 0;
        }
        c.address = from;
        if (BannedIp(from.ip)) {
          return Drop(c, net::LeftWhy::kLost, "banned");
        }
      }
    }
    if (from.ip == c.address.ip && c.address.ip != c.proven_ip) {
      c.credit += packet.size();
    }
    for (const net::Bytes& message : c.link.TakeMessages()) {
      if (c.phase != Phase::kLoggingIn && c.phase != Phase::kPlaying) {
        break;
      }
      Message(c, message, now);
    }
  }

  // --- Bans ---

  // With a copy of the keys: Ranks may ask later, and for each of its players.
  void HideBanned() {
    if (ranks == nullptr) {
      return;
    }
    std::set<net::Key> banned;
    if (bans != nullptr) {
      for (const Ban& ban : bans->all()) {
        banned.insert(ban.key);
      }
    }
    ranks->Hide([banned = std::move(banned)](const net::Key& key) { return banned.contains(key); });
  }

  // --- Time ---

  // In a started ranked race, and the opponent was lost at the same time.
  bool LostTogether(const Connection& c, Micros now) const {
    const auto opponent = players.find(matches.WinnerWithout(c.player));
    if (opponent == players.end()) {
      return false;
    }
    // One dropped for not acknowledging may still be heard: not lost.
    const Micros heard = opponent->second->link.last_heard();
    return now - heard >= kUnheard && now - c.link.last_heard() >= kUnheard &&
           heard - c.link.last_heard() <= kUnheard;
  }

  // This player is leaving, by their own choice.
  void BlameSilentOpponent(const Connection& c, Micros now) {
    matches.SettleReported(c.player);
    const auto opponent = players.find(matches.WinnerWithout(c.player));
    if (opponent != players.end() && now - opponent->second->link.last_heard() >= kUnheard) {
      Log(LogLevel::kInfo, "%s leaves a ranked race whose other player has gone silent: %s left it",
          c.name.c_str(), opponent->second->name.c_str());
      matches.HoldAsLeft(opponent->first);
    }
  }

  void DropSilent(Connection& c, const char* reason, Micros now) {
    matches.SettleReported(c.player);  // a race that decides counts, whoever is lost
    const bool together = LostTogether(c, now);
    if (together) {
      Log(LogLevel::kInfo, "%s's ranked race doesn't count: the opponent's connection was lost too",
          c.name.c_str());
    }
    Drop(c, together ? net::LeftWhy::kServer : net::LeftWhy::kLost, reason);
    // Now, not in Reap: the opponent may be next, and has nothing to lose by then.
    TellMatches();
  }

  void Sweep(Micros now) {
    for (const auto& [number, connection] : connections) {
      Connection& c = *connection;
      if (c.phase == Phase::kLoggingIn && now - c.made >= kTimeToLogIn) {
        Drop(c, net::LeftWhy::kLost, "it didn't log in");
      } else if (c.phase == Phase::kPlaying && now - c.link.last_heard() >= kSilence) {
        DropSilent(c, "silent for too long", now);
      } else if (c.phase == Phase::kPlaying &&
                 now - c.link.waiting_since().value_or(now) >= kSilence) {
        DropSilent(c, "it doesn't acknowledge what it's sent", now);
      } else if (c.phase == Phase::kClosing && now - c.closed_at >= kClosingTime) {
        Drop(c, net::LeftWhy::kLeft, "closed");
      }
    }
    if (now - forgot_at >= kForgetAddressesEvery) {
      forgot_at = now;
      std::erase_if(callers, [&](auto& entry) {
        return entry.second.open == 0 && entry.second.attempts.Full(now);
      });
    }
  }

  void Tick(Micros now) {
    const bool sweep = !swept_at || now - *swept_at >= kSweepEvery;
    if (sweep) {
      swept_at = now;
      Sweep(now);
      Reap();
    }
    matches.Tick(now);
    Reap();
    if (sweep) {
      for (const auto& [number, connection] : connections) {
        Flush(*connection, now);
      }
    } else {
      for (const uint32_t number : to_flush) {
        if (const auto at = connections.find(number); at != connections.end()) {
          Flush(*at->second, now);
        }
      }
    }
    to_flush.clear();
  }

  void Stop(Micros now) {
    std::vector<uint64_t> online;
    for (const auto& [player, connection] : players) {
      online.push_back(player);
    }
    for (const uint64_t player : online) {
      // Matches tells only the other one: give the same news to this one.
      stopping = player;
      told_while_stopping.clear();
      matches.Left(player, net::LeftWhy::kServer);
      stopping = 0;
      const auto at = players.find(player);
      if (at == players.end()) {
        continue;
      }
      Connection& c = *at->second;
      if (!told_while_stopping.empty()) {
        Queue(c, told_while_stopping, true);
      }
      Flush(c, now);
      players.erase(player);
      // Matches knows already: out without another Left.
      if (c.phase == Phase::kPlaying) {
        c.phase = Phase::kGone;
        gone.push_back(c.number);
      }
    }
    for (const auto& [number, connection] : connections) {
      Drop(*connection, net::LeftWhy::kServer, "the server is stopping");
    }
    Reap();
    to_flush.clear();
  }

  Names& names;
  const Bans* const bans;  // may be nullptr
  Ranks* const ranks;      // the same
  const Limits limits;
  const Send send;
  const net::ServerHandshake handshake;
  std::unordered_map<uint32_t, std::unique_ptr<Connection>> connections;
  std::map<net::Key, Connection*> by_open;
  std::unordered_map<uint64_t, Connection*> players;  // logged in
  std::unordered_map<uint32_t, Caller> callers;       // by IP address
  size_t half_open = 0;
  std::optional<Bucket> attempts;
  std::vector<uint32_t> to_flush;
  std::vector<uint32_t> gone;
  std::vector<std::pair<uint64_t, net::LeftWhy>> left;  // to tell Matches
  std::optional<Micros> swept_at;
  Micros forgot_at = 0;
  std::optional<Micros> refusal_logged_at;
  size_t refused = 0;
  int no_random = 0;
  uint64_t stopping = 0;
  net::Bytes told_while_stopping;
  Matches matches;  // last: it calls back into the rest
};

std::unique_ptr<Server> Server::Start(Names& names, const Limits& limits, Send send,
                                      const Bans* bans, Ranks* ranks) {
  const auto handshake = net::ServerHandshake::Start();
  const uint64_t seed = RandomNumber();
  if (!handshake || seed == 0) {
    return nullptr;
  }
  auto state = std::make_unique<State>(names, limits, std::move(send), *handshake, seed, bans, ranks);
  state->HideBanned();
  return std::unique_ptr<Server>(new Server(std::move(state)));
}

Server::Server(std::unique_ptr<State> state) : state_(std::move(state)) {}
Server::~Server() = default;

void Server::Receive(const net::Address& from, net::ByteView packet, net::Micros now) {
  if (packet.size() > net::kMostPacketBytes) {
    return;
  }
  if (net::IsHello(packet)) {
    state_->Hello(from, packet, now);
  } else if (const auto number = net::ConnectionOf(packet)) {
    state_->Data(from, packet, *number, now);
  }
  state_->Reap();
}

void Server::Tick(net::Micros now) { state_->Tick(now); }

net::Micros Server::MostWait() const {
  return state_->connections.empty() ? kIdleWait : kSweepEvery;
}

void Server::Stop(net::Micros now) { state_->Stop(now); }

std::vector<Server::Online> Server::online() const {
  std::vector<Online> all;
  for (const auto& [player, c] : state_->players) {
    all.push_back({c->name, player, c->key, c->logged_in, state_->matches.Doing(player)});
  }
  std::sort(all.begin(), all.end(),
            [](const Online& a, const Online& b) { return Lower(a.name) < Lower(b.name); });
  return all;
}

std::optional<Ban> Server::Find(const std::string& name) const {
  for (const auto& [player, c] : state_->players) {
    if (Lower(c->name) == Lower(name)) {
      // The address it showed it's at, not one a packet only claims.
      return Ban{c->key, ThisPc(c->proven_ip) ? std::nullopt : std::optional(c->proven_ip), c->name};
    }
  }
  return std::nullopt;
}

size_t Server::BansChanged() {
  size_t dropped = 0;
  std::vector<uint64_t> winners;  // of the ranked races this ends
  for (const auto& [number, connection] : state_->connections) {
    Connection& c = *connection;
    const bool playing = c.phase == Phase::kPlaying;
    if (state_->BannedIp(c.proven_ip) || state_->BannedIp(c.address.ip) ||
        (playing && state_->bans != nullptr && state_->bans->Has(c.key))) {
      dropped += playing;
      if (playing) {
        winners.push_back(state_->matches.WinnerWithout(c.player));
      }
      state_->Drop(c, net::LeftWhy::kLost, "banned");
    }
  }
  state_->Reap();
  state_->HideBanned();  // after a ranked race they were in counted
  for (const uint64_t winner : winners) {
    state_->matches.TellRecord(winner);  // the rank it was told counted the banned one
  }
  return dropped;
}

bool Server::Undo(uint64_t match) { return state_->matches.Undo(match); }

size_t Server::players() const { return state_->players.size(); }
size_t Server::connections() const { return state_->connections.size(); }
const Matches& Server::matches() const { return state_->matches; }

}  // namespace server
