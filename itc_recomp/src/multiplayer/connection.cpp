#include "multiplayer/connection.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <system_error>
#include <thread>
#include <utility>

#include "multiplayer/net/socket.h"

namespace multiplayer {

namespace {

using net::Micros;

constexpr Micros kMostFinding = 15'000'000;  // the resolver's own limit can be far longer
constexpr Micros kMostAnswering = 8'000'000;  // the handshake, then the log-in
constexpr Micros kMostSilence = 10'000'000;   // as the server's
constexpr Micros kMostLeaving = 1'000'000;
constexpr Micros kHelloEvery = 500'000;
constexpr Micros kPingEvery = 1'000'000;
constexpr Micros kPingOften = 250'000;        // in a race, and until the clock is good
constexpr uint32_t kFirstPings = 8;
constexpr uint32_t kMostCookies = 8;          // answered at once; more wait for the next Hello
constexpr size_t kMostPacketsWaiting = 1024;
constexpr size_t kMostEvents = 1024;

}  // namespace

struct Connection::Wire {
  explicit Wire(const net::BadNetworkSettings& bad)
      : fake(bad.on()), bad_in(bad, 1), bad_out(bad, 2) {}

  struct Packet {
    net::Bytes bytes;
    Micros at;
  };
  // Set by the thread before `ready`, then never changed.
  net::Address server;
  std::optional<net::Socket> socket;
  std::atomic<bool> ready{false};
  std::atomic<bool> failed{false};
  std::atomic<bool> stop{false};

  const bool fake;
  std::mutex mutex;  // over the rest
  std::deque<Packet> received;
  net::BadNetwork<net::Bytes> bad_in;
  net::BadNetwork<net::Bytes> bad_out;

  void Received(net::Bytes packet, Micros now) {
    if (received.size() < kMostPacketsWaiting) {
      received.push_back({std::move(packet), now});
    }
  }
};

// Its own copy of everything: a look-up can outlast the connection.
void Connection::Run(const std::shared_ptr<Wire>& wire, const std::string& server,
                     uint16_t port) {
  const auto address = net::Resolve(server, port);
  if (wire->stop) {
    return;
  }
  if (address) {
    wire->socket = net::Socket::Open(0);
  }
  if (!address || !wire->socket) {
    wire->failed = true;
    return;
  }
  wire->server = *address;
  wire->ready = true;
  net::Bytes packet;
  while (!wire->stop) {
    const Micros before = net::Now();
    wire->socket->Wait(wire->fake ? 1'000 : 100'000);
    bool any = false;
    while (!wire->stop) {
      const auto from = wire->socket->Receive(packet);
      if (!from) {
        break;
      }
      any = true;
      if (*from != wire->server) {
        continue;
      }
      const Micros now = net::Now();
      const std::lock_guard lock(wire->mutex);
      if (wire->fake) {
        wire->bad_in.Put(packet, now);
      } else {
        wire->Received(packet, now);
      }
    }
    if (wire->fake) {
      const Micros now = net::Now();
      const std::lock_guard lock(wire->mutex);
      while (auto due = wire->bad_in.Take(now)) {
        wire->Received(std::move(*due), now);
      }
      while (const auto due = wire->bad_out.Take(now)) {
        wire->socket->Send(wire->server, *due);
      }
    } else if (!any && net::Now() - before < 1'000) {
      // A wait that ends at once with nothing to read (a socket gone bad)
      // mustn't take a whole core.
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  }
}

Connection::Connection(Settings settings)
    : settings_(std::move(settings)),
      wire_(std::make_shared<Wire>(settings_.bad_network)),
      started_(net::Now()),
      phase_since_(started_) {
  if (!net::GoodName(settings_.name)) {
    Fail(Failure::kBadName, "player_name isn't a name the server takes");
    return;
  }
  identity_ = net::Identity::LoadOrMake(settings_.key_file);
  if (!identity_) {
    Fail(Failure::kKeyFile, "multiplayer.key can't be read or made");
    return;
  }
  handshake_ = net::ClientHandshake::Start();
  if (!handshake_) {
    Fail(Failure::kKeyFile, "no random bytes for the connection's key");
    return;
  }
  try {
    std::thread(Run, wire_, settings_.server, settings_.usual_port).detach();
  } catch (const std::system_error&) {
    Fail(Failure::kNoServer, "the connection's thread can't be started");
    return;
  }
  Log("connecting to " + settings_.server);
}

Connection::~Connection() { wire_->stop = true; }

void Connection::Log(const std::string& text) const {
  if (settings_.log) {
    settings_.log(text);
  }
}

void Connection::Fail(Failure why, const std::string& text) {
  wire_->stop = true;
  link_.reset();
  events_.clear();
  phase_ = Phase::kOver;
  state_ = Online::kFailed;
  failure_ = why;
  Log("failed: " + text);
}

void Connection::SendPacket(net::ByteView packet) {
  if (wire_->fake) {
    const std::lock_guard lock(wire_->mutex);
    wire_->bad_out.Put(net::Bytes(packet.begin(), packet.end()), net::Now());
  } else {
    wire_->socket->Send(wire_->server, packet);
  }
}

void Connection::Flush(Micros now) {
  link_->Flush(now, [this](net::ByteView packet) { SendPacket(packet); });
}

void Connection::SayHello(Micros now) {
  last_hello_ = now;
  SendPacket(handshake_->Hello());
}

void Connection::Update() {
  if (phase_ == Phase::kOver) {
    return;
  }
  if (phase_ == Phase::kFinding) {
    const Micros now = net::Now();
    if (wire_->ready) {
      phase_ = Phase::kHello;
      phase_since_ = now;
      SayHello(now);
    } else if (wire_->failed) {
      Fail(Failure::kNoServer, "no address found for " + settings_.server);
    } else if (now - phase_since_ > kMostFinding) {
      Fail(Failure::kNoServer, "looking up " + settings_.server + " takes too long");
    }
    return;
  }
  std::deque<Wire::Packet> packets;
  {
    const std::lock_guard lock(wire_->mutex);
    packets.swap(wire_->received);
  }
  for (const Wire::Packet& packet : packets) {
    TakePacket(packet.bytes, packet.at);
    if (phase_ == Phase::kOver) {
      return;
    }
  }
  CheckTime(net::Now());
}

void Connection::TakePacket(net::ByteView packet, Micros at) {
  if (phase_ == Phase::kHello) {
    if (!handshake_->Receive(packet)) {
      return;
    }
    if (handshake_->refusal() == net::Refusal::kVersion) {
      Fail(Failure::kVersion, "the server speaks another version");
    } else if (handshake_->refusal() == net::Refusal::kFull) {
      Fail(Failure::kFull, "the server is full");
    } else if (const auto& keys = handshake_->keys()) {
      link_.emplace(handshake_->connection(), keys->to_server, keys->to_client, at);
      phase_ = Phase::kLogin;
      phase_since_ = net::Now();
      net::Login login;
      login.public_key = identity_->public_key();
      login.signature = identity_->Sign(net::LoginText(keys->transcript));
      login.name = settings_.name;
      link_->Send(net::Write(login), true);
      Flush(phase_since_);
    } else if (cookies_++ < kMostCookies) {
      SayHello(net::Now());
    }
    return;
  }
  if (!link_->Receive(packet, at)) {
    // Forged or repeated ones are ignored: anyone can send them.
    if (link_->broken()) {
      Fail(phase_ == Phase::kOnline ? Failure::kLost : Failure::kNoServer,
           "the server's packets don't make sense");
    }
    return;
  }
  for (const net::Bytes& message : link_->TakeMessages()) {
    TakeMessage(message, at);
    if (phase_ == Phase::kOver) {
      return;
    }
  }
}

template <class M>
void Connection::Pass(net::ByteView message) {
  auto read = net::Read<M>(message);
  if (!read) {
    if (!std::exchange(bad_message_logged_, true)) {
      Log("a message of type " + std::to_string(message[0]) + " dropped: malformed");
    }
    return;
  }
  if constexpr (M::kType == net::Type::kRaceSetup) {
    in_race_ = true;
  } else if constexpr (M::kType == net::Type::kRoundResult) {
    in_race_ = in_race_ && read->race_over == 0;
  } else if constexpr (M::kType == net::Type::kOpponentLeft ||
                       M::kType == net::Type::kRankedResult) {
    in_race_ = false;
  }
  if (events_.size() >= kMostEvents) {
    // Nobody takes them. An update can go; anything else can't be missed.
    if constexpr (M::kType == net::Type::kCarUpdate) {
      if (!std::exchange(full_logged_, true)) {
        Log("the opponent's updates aren't being taken: dropped");
      }
    } else {
      Fail(Failure::kLost, "too many events waiting for the game");
    }
    return;
  }
  events_.push_back(std::move(*read));
}

void Connection::TakeMessage(net::ByteView message, Micros at) {
  if (phase_ == Phase::kLeaving) {
    return;  // only its acknowledgments matter now
  }
  const auto type = net::TypeOf(message);
  if (type == net::Type::kLoginAnswer) {
    if (const auto answer = net::Read<net::LoginAnswer>(message)) {
      TakeLoginAnswer(*answer);
    }
    return;
  }
  if (phase_ == Phase::kLogin) {
    return;  // nothing else before the answer
  }
  if (type == net::Type::kPong) {
    if (const auto pong = net::Read<net::Pong>(message)) {
      TakePong(*pong, at);
    }
    return;
  }
  switch (type.value_or(net::Type{})) {
    case net::Type::kMatchCreated: return Pass<net::MatchCreated>(message);
    case net::Type::kListings: return Pass<net::Listings>(message);
    case net::Type::kJoinAnswer: return Pass<net::JoinAnswer>(message);
    case net::Type::kOpponentJoined: return Pass<net::OpponentJoined>(message);
    case net::Type::kOpponentLeft: return Pass<net::OpponentLeft>(message);
    case net::Type::kRules: return Pass<net::RulesChanged>(message);
    case net::Type::kCar: return Pass<net::Car>(message);
    case net::Type::kReady: return Pass<net::Ready>(message);
    case net::Type::kRaceSetup: return Pass<net::RaceSetup>(message);
    case net::Type::kRoundStart: return Pass<net::RoundStart>(message);
    case net::Type::kCarUpdate: return Pass<net::CarUpdate>(message);
    case net::Type::kRoundResult: return Pass<net::RoundResult>(message);
    case net::Type::kHit: return Pass<net::Hit>(message);
    case net::Type::kOwnRecord: return Pass<net::OwnRecord>(message);
    case net::Type::kRankedResult: return Pass<net::RankedResult>(message);
    case net::Type::kBoard: return Pass<net::Board>(message);
    default:
      if (!std::exchange(bad_message_logged_, true)) {
        Log("a message dropped: not one for a game");
      }
  }
}

void Connection::TakeLoginAnswer(const net::LoginAnswer& answer) {
  switch (answer.result) {
    case net::LoginResult::kElsewhere:
      return Fail(Failure::kElsewhere, "this multiplayer.key logged in somewhere else");
    case net::LoginResult::kBadName:
      return Fail(Failure::kBadName, "the server doesn't take the name");
    case net::LoginResult::kNameTaken:
      return Fail(Failure::kNameTaken, "the name is another player's on this server");
    case net::LoginResult::kOk:
      break;
  }
  if (phase_ == Phase::kLogin && answer.player != 0) {
    player_ = answer.player;
    phase_ = Phase::kFirstPong;  // online once the clock is known
    phase_since_ = net::Now();
  }
}

void Connection::TakePong(const net::Pong& pong, Micros at) {
  // One of ours, and lately: a wrong one would spoil the clock.
  const Micros now = at - started_;
  if (now < 0 || pong.sent > uint64_t(now) || uint64_t(now) - pong.sent > uint64_t(kMostSilence) ||
      pong.server_time > uint64_t(INT64_MAX / 4)) {
    return;
  }
  clock_.Note(started_ + Micros(pong.sent), at, Micros(pong.server_time));
  if (phase_ == Phase::kFirstPong) {
    phase_ = Phase::kOnline;
    state_ = Online::kYes;
    Log("online as " + settings_.name + ", round trip " +
        std::to_string(clock_.best_round_trip() / 1000) + " ms");
  }
}

void Connection::CheckTime(Micros now) {
  const Micros passed = now - phase_since_;
  switch (phase_) {
    case Phase::kHello:
      if (passed > kMostAnswering) {
        Fail(Failure::kNoServer, "no answer from " + settings_.server);
      } else if (now - last_hello_ >= kHelloEvery) {
        SayHello(now);
      }
      return;
    case Phase::kLogin:
      if (passed > kMostAnswering) {
        return Fail(Failure::kNoServer, "no answer to the log-in");
      }
      break;
    case Phase::kFirstPong:
      if (passed > kMostAnswering) {
        return Fail(Failure::kNoServer, "no answer to the pings");
      }
      break;
    case Phase::kOnline:
      if (now - link_->last_heard() > kMostSilence) {
        return Fail(Failure::kLost, "nothing heard from the server for 10 seconds");
      }
      break;
    case Phase::kLeaving:
      if (link_->Settled() || passed > kMostLeaving) {
        phase_ = Phase::kOver;
        wire_->stop = true;
        return;
      }
      break;
    default:
      return;
  }
  if (phase_ == Phase::kFirstPong || phase_ == Phase::kOnline) {
    const bool often = in_race_ || pings_ < kFirstPings;
    if (pings_ == 0 || now - last_ping_ >= (often ? kPingOften : kPingEvery)) {
      last_ping_ = now;
      pings_++;
      link_->Send(net::Write(net::Ping{uint64_t(now - started_)}), false);
    }
  }
  Flush(now);
}

Micros Connection::ServerNow() {
  return state_ == Online::kYes ? clock_.ServerNow(net::Now()) : 0;
}

Micros Connection::RoundTrip() const { return link_ ? link_->round_trip() : 0; }

std::optional<Event> Connection::NextEvent() {
  if (events_.empty()) {
    return std::nullopt;
  }
  std::optional<Event> event(std::move(events_.front()));
  events_.pop_front();
  return event;
}

bool Connection::SendBytes(const net::Bytes& message, bool reliable) {
  if (state_ != Online::kYes) {
    return false;
  }
  if (message.empty() ||
      message.size() > (reliable ? net::kMostReliableBytes : net::kMostUnreliableBytes)) {
    Log("a message to the server left out: " + std::to_string(message.size()) + " bytes");
    return false;
  }
  if (!link_->Send(message, reliable)) {
    Fail(Failure::kLost, "too much waits to reach the server");
    return false;
  }
  switch (net::Type(message[0])) {
    case net::Type::kCreateMatch:
    case net::Type::kJoin:
    case net::Type::kLeave:
    case net::Type::kBackToLobby:
      in_race_ = false;
      break;
    default:
      break;
  }
  // At once: the next Update is a frame away.
  Flush(net::Now());
  return true;
}

void Connection::Leave() {
  if (phase_ == Phase::kOver || phase_ == Phase::kLeaving) {
    return;
  }
  // An empty message logs out (server/src/server.h); any match goes with it.
  const bool tell = link_ && link_->Send({}, true);
  events_.clear();
  state_ = Online::kOff;
  if (!tell) {
    phase_ = Phase::kOver;
    wire_->stop = true;
    return;
  }
  phase_ = Phase::kLeaving;
  phase_since_ = net::Now();
  Flush(phase_since_);
}

}  // namespace multiplayer
