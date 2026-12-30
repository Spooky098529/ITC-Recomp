// The shared network code against a hostile other end: one that knows its own
// connection's keys and sends whatever it likes, and strangers who don't.
// Short here; ITC_HOSTILE_ROUNDS=<n> multiplies the random tests' length.

#include "tests/test.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <iterator>
#include <limits>
#include <random>
#include <set>
#include <utility>

#include "multiplayer/net/clock.h"
#include "multiplayer/net/handshake.h"
#include "multiplayer/net/link.h"
#include "multiplayer/net/messages.h"
#include "multiplayer/net/socket.h"
#include "src/names.h"
#include "src/server.h"

using namespace multiplayer::net;

namespace {

const Bytes kCaller = {10, 0, 0, 1, 4, 5};
constexpr uint32_t kConnection = 7;

int Rounds(int usual) {
  const char* const text = std::getenv("ITC_HOSTILE_ROUNDS");
  return usual * std::max(1, text != nullptr ? std::atoi(text) : 1);
}

Key UpKey() { return Key{1}; }
Key DownKey() { return Key{2}; }
Link ServerEnd() { return Link(kConnection, DownKey(), UpKey(), 0); }

// A packet its sender sealed properly, holding anything.
Bytes Sealed(uint64_t number, uint32_t acked, uint32_t acked_bits, ByteView frames) {
  Writer header;
  header.U8(kPacketData);
  header.U32(kConnection);
  header.U64(number);
  Writer plain;
  plain.U32(acked);
  plain.U32(acked_bits);
  plain.Raw(frames);
  Bytes packet = header.bytes();
  Seal(UpKey(), number, header.bytes(), plain.bytes(), packet);
  return packet;
}

void ReliableFrame(Writer& out, uint32_t id, uint8_t part, uint8_t parts, ByteView bytes) {
  out.U8(2);
  out.U32(id);
  out.U8(part);
  out.U8(parts);
  out.U16(uint16_t(bytes.size()));
  out.Raw(bytes);
}

Bytes Noise(std::mt19937& random, size_t most) {
  Bytes noise(random() % (most + 1));
  for (uint8_t& b : noise) {
    b = uint8_t(random());
  }
  return noise;
}

// A changed copy: bits flipped, cut short, made longer, or edge values put in.
Bytes Changed(Bytes bytes, std::mt19937& random) {
  for (uint32_t i = 0, count = 1 + random() % 4; i < count && !bytes.empty(); i++) {
    uint8_t& at = bytes[random() % bytes.size()];
    switch (random() % 4) {
      case 0: at ^= uint8_t(1u << (random() % 8)); break;
      case 1: at = random() % 2 ? 0xFF : 0; break;
      case 2: at = uint8_t(random()); break;
      default: bytes.resize(random() % 4 == 0 ? random() % (bytes.size() + 8) : bytes.size());
    }
  }
  return bytes;
}

// Reads as M; what's taken must write back to the very same bytes.
template <class M>
bool ReadsWell(ByteView bytes) {
  const auto read = Read<M>(bytes);
  return !read || std::ranges::equal(Write(*read), bytes);
}
template <class... M>
bool AllReadWell(ByteView bytes) {
  return (ReadsWell<M>(bytes) && ...);
}
bool EveryTypeReadsWell(ByteView bytes) {
  return AllReadWell<Login, LoginAnswer, Ping, Pong, CreateMatch, MatchCreated, ChangeRules,
                     RulesChanged, Search, Listings, Join, JoinAnswer, OpponentJoined, Leave,
                     OpponentLeft, Car, Ready, Start, RaceSetup, Loaded, RoundStart, CarUpdate,
                     RoundReport, RoundResult, BackToLobby, Hit, OwnRecord,
                     RankedResult, ReadBoard, Board>(bytes);
}

}  // namespace

TEST(hostile_messages) {
  std::mt19937 random(11);
  const Player player{5, "Player One", 3, {7, 1200, 4, 9}};
  const Rules rules{2, 3, 0, 1};
  const std::vector<Bytes> good = {
      Write(Login{Key{1}, Signature{2}, "Name"}), Write(LoginAnswer{LoginResult::kNameTaken, 5}),
      Write(Pong{1, 2}), Write(CreateMatch{player, rules}), Write(ChangeRules{rules}),
      Write(Search{4, 6, 0, 2}), Write(Listings{4, std::vector<Listing>(3, {1, player, rules})}),
      Write(Join{9, player}), Write(JoinAnswer{JoinResult::kOk, {9, player, rules}}),
      Write(JoinAnswer{JoinResult::kGone, {}}), Write(Ready{1}), Write(RaceSetup{1, 5, 2}),
      Write(CarUpdate{}), Write(RoundReport{}), Write(RoundResult{}), Write(Hit{}),
      Write(OwnRecord{{3, 1200, 4, 9}}), Write(RankedResult{1, Winner::kHost, 1, {400, 0}}),
      Write(ReadBoard{2, 101, 50}), Write(Board{2, 9, std::vector<Player>(3, player)})};
  bool well = true;
  for (int i = 0; i < Rounds(20'000); i++) {
    well = well && EveryTypeReadsWell(Changed(good[random() % good.size()], random));
    Bytes noise = Noise(random, 100);
    if (!noise.empty()) {
      noise[0] = uint8_t(random() % 80);
    }
    well = well && EveryTypeReadsWell(noise);
  }
  CHECK(well);
  // A list that says it's longer than it is, or than one may be.
  Bytes list = Write(Listings{4, {}});
  list.back() = 255;
  CHECK(!Read<Listings>(list));
  list.back() = 10;
  CHECK(!Read<Listings>(list));
}

TEST(hostile_handshake) {
  std::mt19937 random(12);
  const auto server = ServerHandshake::Start();
  auto client = ClientHandshake::Start();
  CHECK(server && client);
  const Bytes plain = client->Hello();
  const Bytes cookie = server->Hello(plain, kCaller, 0).packet;
  client->Receive(cookie);
  const Bytes proven = client->Hello();
  CHECK(server->Hello(proven, kCaller, 0).caller);
  const auto accepted = ServerHandshake::Accept(*server->Hello(proven, kCaller, 0).caller, 1);
  CHECK(accepted.has_value());
  bool small = true;
  bool fooled = false;
  for (int i = 0; i < Rounds(5'000); i++) {
    // The key and the cookie are bytes 7 to 70: nothing changed there passes.
    Bytes hello = proven;
    hello[7 + random() % 64] ^= uint8_t(1 + random() % 255);
    const auto answer = server->Hello(hello, kCaller, 0);
    fooled = fooled || answer.caller;
    small = small && answer.packet.size() <= hello.size();
    const Bytes noise = Changed(random() % 2 ? plain : Noise(random, 1300), random);
    const auto other = server->Hello(noise, kCaller, 0);
    fooled = fooled || other.caller;
    small = small && other.packet.size() <= noise.size();

    auto victim = *client;
    victim.Receive(Changed(random() % 2 ? accepted->packet : cookie, random));
    fooled = fooled || (victim.keys() && (victim.keys()->to_server != accepted->keys.to_server ||
                                          victim.connection() != 1));
  }
  CHECK(small);
  CHECK(!fooled);
  // Open keys that give everyone the same secret.
  CHECK(!ServerHandshake::Accept(Key{}, 1));
  CHECK(!ServerHandshake::Accept(Key{1}, 1));
}

TEST(hostile_link_frames) {
  std::mt19937 random(13);
  size_t most_messages = 0;
  bool consistent = true;
  for (int run = 0; run < Rounds(300); run++) {
    Link server = ServerEnd();
    for (int i = 0; i < 6; i++) {
      server.Send(Bytes(size_t(i) * 700), true);
    }
    uint64_t number = random() % 3 == 0 ? UINT64_MAX - random() % 70 : random() % 5;
    for (int i = 0; i < 60; i++) {
      Writer frames;
      for (uint32_t f = 0, count = random() % 5; f < count; f++) {
        const uint8_t parts = uint8_t(random() % 4 == 0 ? random() : 1 + random() % 3);
        ReliableFrame(frames, random() % 5 == 0 ? random() : random() % 70,
                      uint8_t(random() % 3), parts, Bytes(random() % 3 ? kPartBytes : random() % 1200));
      }
      const Bytes bytes = random() % 4 == 0 ? Changed(frames.Take(), random) : frames.Take();
      const bool was_broken = server.broken();
      const bool taken = server.Receive(
          Sealed(number, random() % 2 ? uint32_t(random()) : random() % 20, uint32_t(random()), bytes), i);
      consistent = consistent && !(taken && server.broken()) && (!was_broken || !taken);
      number += random() % 4 == 0 ? random() % 100 : 1;
      server.Flush(i * 100'000, [](ByteView) {});
      most_messages = std::max(most_messages, server.TakeMessages().size());
    }
  }
  CHECK(consistent);
  CHECK(most_messages < 100);
}

// A message in two parts whose last is empty, sent twice: it was handed over
// without its first part.
TEST(hostile_link_empty_part) {
  Link server = ServerEnd();
  Writer frames;
  ReliableFrame(frames, 0, 1, 2, {});
  ReliableFrame(frames, 0, 1, 2, {});
  CHECK(!server.Receive(Sealed(0, 0, 0, frames.bytes()), 0));
  CHECK(server.broken());
  CHECK(server.TakeMessages().empty());
}

// Only the connection's own sender can break it.
TEST(hostile_link_strangers_dont_break_it) {
  Link server = ServerEnd();
  Bytes packet = Sealed(0, 0, 0, Bytes{9});
  Bytes forged = packet;
  forged.back() ^= 1;
  CHECK(!server.Receive(forged, 5));
  CHECK(!server.broken() && server.last_heard() == 0);
  CHECK(!server.Receive(packet, 5));  // no such frame
  CHECK(server.broken());
  CHECK(!server.Receive(Sealed(1, 0, 0, {}), 5));
}

// Acknowledgments of packets never sent, or sent long ago.
TEST(hostile_link_acknowledgments) {
  Link server = ServerEnd();
  server.Send(Bytes{1}, true);
  uint64_t number = 0;
  for (const uint32_t acked : {0u, 1u, 2u, 200u, 255u, 256u, 0x7FFFFFFFu, 0x80000000u, 0xFFFFFFFFu,
                               0xFFFFFF80u}) {
    CHECK(server.Receive(Sealed(number++, acked, 0xFFFFFFFF, {}), 1));
    CHECK(!server.Settled() && server.round_trip() == 0);
  }
  server.Flush(10, [](ByteView) {});
  CHECK(server.waiting_since() == 10);
  CHECK(server.Receive(Sealed(number++, 0xFFFFFF80, 0xFFFFFFFF, {}), 20));
  CHECK(!server.Settled());
  CHECK(server.Receive(Sealed(number++, 1, 0xFFFFFFFF, {}), 30));
  CHECK(server.Settled() && server.round_trip() == 20 && !server.waiting_since());
}

// A client that never acknowledges can't make the server hold much, and shows.
TEST(hostile_link_never_acknowledges) {
  Link server = ServerEnd();
  size_t held = 0;
  while (server.Send(Bytes(1885), true)) {
    held += 1885;
  }
  CHECK(held <= 256 * 1024);
  CHECK(!server.waiting_since());
  size_t sent = 0;
  for (Micros now = 0; now < 10'000'000; now += 10'000) {
    server.Receive(Sealed(uint64_t(now / 10'000), 0, 0, {}), now);
    server.Flush(now, [&](ByteView p) { sent += p.size(); });
  }
  CHECK(server.waiting_since() == 0);
  CHECK(sent < 3'000'000);
}

// Messages after one that never comes: held, but not without end.
TEST(hostile_link_gap) {
  Link server = ServerEnd();
  size_t held = 0;
  uint64_t number = 0;
  for (uint32_t id = 1; id < 64 && !server.broken(); id++) {
    for (uint8_t part = 0; part < 16 && !server.broken(); part++) {
      Writer frames;
      ReliableFrame(frames, id, part, 16, Bytes(kPartBytes));
      held += server.Receive(Sealed(number++, 0, 0, frames.bytes()), 0) ? kPartBytes : 0;
    }
  }
  CHECK(server.broken());
  CHECK(held <= 256 * 1024);
  CHECK(server.TakeMessages().empty());
}

// The most an honest sender may have waiting, the first of it lost.
TEST(hostile_link_gap_honest) {
  Link game(kConnection, UpKey(), DownKey(), 0);
  Link server = ServerEnd();
  size_t sent = 0;
  while (game.Send(Bytes(kMostReliableBytes, 3), true)) {
    sent++;
  }
  size_t got = 0;
  for (Micros now = 0; now < 20'000'000 && !game.Settled(); now += 20'000) {
    bool first = now == 0;
    game.Flush(now, [&](ByteView p) {
      if (!std::exchange(first, false)) {
        server.Receive(p, now);
      }
    });
    got += server.TakeMessages().size();
    server.Flush(now, [&](ByteView p) { game.Receive(p, now); });
  }
  CHECK(!server.broken());
  CHECK(sent > 10 && got == sent && game.Settled());
}

// The last packet number there is, then more.
TEST(hostile_link_last_number) {
  Link server = ServerEnd();
  CHECK(server.Receive(Sealed(UINT64_MAX - 1, 0, 0, {}), 0));
  CHECK(!server.Receive(Sealed(UINT64_MAX - 1, 0, 0, {}), 0));
  CHECK(!server.Receive(Sealed(UINT64_MAX, 0, 0, {}), 0));
  CHECK(server.Receive(Sealed(UINT64_MAX - 65, 0, 0, {}), 0));
  CHECK(!server.Receive(Sealed(UINT64_MAX - 66, 0, 0, {}), 0));
  CHECK(!server.Receive(Sealed(0, 0, 0, {}), 0));
}

// Every number once, whatever the order.
TEST(hostile_link_replays) {
  std::mt19937 random(14);
  Link server = ServerEnd();
  std::set<uint64_t> taken;
  bool repeated = false;
  bool missed = false;
  uint64_t newest = 0;
  for (int i = 0; i < Rounds(5'000); i++) {
    const uint64_t number = newest + 5 - std::min<uint64_t>(newest + 5, random() % 80);
    const bool fresh = !taken.contains(number) && number + 64 >= newest;
    const bool took = server.Receive(Sealed(number, 0, 0, {}), 0);
    repeated = repeated || (took && taken.contains(number));
    missed = missed || took != fresh;
    if (took) {
      taken.insert(number);
      newest = std::max(newest, number);
    }
  }
  CHECK(!repeated);
  CHECK(!missed);
}

TEST(hostile_clock) {
  constexpr Micros kLeast = std::numeric_limits<Micros>::min();
  constexpr Micros kMost = std::numeric_limits<Micros>::max();
  ServerClock clock;
  clock.Note(kLeast, 5, 0);
  clock.Note(0, 5, kLeast);
  clock.Note(0, 5, kMost);
  CHECK(!clock.ready());
  clock.Note(0, 10, 1005);
  CHECK(clock.ready() && clock.ServerNow(10) == 1010);
}

// A time already past must not wait forever (poll takes it so).
TEST(hostile_socket_wait) {
  const auto socket = Socket::Open(0);
  CHECK(socket.has_value());
  const Micros before = Now();
  socket->Wait(-5'000'000);
  CHECK(Now() - before < 1'000'000);
}

// --- The server, with clients that hold real keys and misbehave ---

namespace {

struct World {
  World() {
    std::array<uint8_t, 4> random{};
    RandomBytes(random);
    folder = std::filesystem::temp_directory_path() /
             ("itc-hostile-" + std::to_string(Reader(random).U32()));
    std::filesystem::create_directories(folder);
    names.emplace(*server::Names::Load(folder / "names.txt"));
    server = server::Server::Start(*names, limits, [this](const Address& to, ByteView packet) {
      sent += packet.size();
      if (on_packet) {
        on_packet(to, packet);
      }
    });
  }
  ~World() {
    server.reset();
    names.reset();
    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
  }
  std::filesystem::path folder;
  server::Limits limits;
  std::optional<server::Names> names;
  std::function<void(const Address&, ByteView)> on_packet;
  std::unique_ptr<server::Server> server;
  size_t sent = 0;
  Micros now = 1'000'000;
};

struct Client {
  Address address;
  Identity identity = *Identity::Make();
  std::optional<SessionKeys> keys{};
  uint32_t connection = 0;
  std::optional<Link> link{};
  std::vector<Bytes> got{};

  // Through the handshake: false when the server wouldn't.
  bool Connect(World& world) {
    auto handshake = ClientHandshake::Start();
    world.on_packet = [&](const Address& to, ByteView packet) {
      if (to == address) {
        handshake->Receive(packet);
      }
    };
    world.server->Receive(address, handshake->Hello(), world.now);
    world.server->Receive(address, handshake->Hello(), world.now);
    world.on_packet = nullptr;
    keys = handshake->keys();
    connection = handshake->connection();
    if (keys) {
      link.emplace(connection, keys->to_server, keys->to_client, world.now);
    }
    return keys.has_value();
  }
  void Say(ByteView message, bool reliable = true) { link->Send(message, reliable); }
  void Step(World& world) {
    link->Flush(world.now, [&](ByteView p) { world.server->Receive(address, p, world.now); });
    world.on_packet = [&](const Address& to, ByteView packet) {
      if (to == address) {
        link->Receive(packet, world.now);
      }
    };
    world.server->Tick(world.now);
    world.on_packet = nullptr;
    for (Bytes& message : link->TakeMessages()) {
      got.push_back(std::move(message));
    }
  }
  bool LogIn(World& world, const std::string& name) {
    if (!Connect(world)) {
      return false;
    }
    Say(Write(Login{identity.public_key(), identity.Sign(LoginText(keys->transcript)), name}));
    for (int i = 0; i < 3; i++) {
      Step(world);
      world.now += 20'000;
    }
    for (const Bytes& message : got) {
      if (const auto answer = Read<LoginAnswer>(message)) {
        return answer->result == LoginResult::kOk;
      }
    }
    return false;
  }
};

Player Someone(const char* name) { return {0, name, 1, 2, 3, 4}; }

}  // namespace

// A log-in copied from another connection, or for a key that isn't one's own.
TEST(hostile_server_login) {
  World world;
  Client honest{.address = {0x0A000001, 1000}};
  CHECK(honest.LogIn(world, "Honest"));
  Client thief{.address = {0x0A000002, 1000}};
  CHECK(thief.Connect(world));
  thief.Say(Write(Login{honest.identity.public_key(),
                        honest.identity.Sign(LoginText(honest.keys->transcript)), "Honest"}));
  thief.Step(world);
  CHECK(thief.got.empty());
  CHECK(world.server->players() == 1 && world.server->connections() == 1);
}

// A player's packets with a victim's return address: the victim is never sent
// more than the player sent.
TEST(hostile_server_not_turned_on_others) {
  World world;
  Client player{.address = {0x0A000001, 1000}};
  CHECK(player.LogIn(world, "Player"));
  const Address victim{0x0B000001, 53};
  size_t in = 0;
  size_t out = 0;
  world.on_packet = [&](const Address& to, ByteView packet) {
    out += to == victim ? packet.size() : 0;
  };
  for (int i = 0; i < 400; i++) {
    player.link->Send(Write(Search{uint32_t(i)}), i % 20 == 0);
    player.link->Flush(world.now, [&](ByteView p) {
      in += p.size();
      world.server->Receive(victim, p, world.now);
    });
    world.server->Tick(world.now);
    world.now += 100'000;
  }
  CHECK(in > 1000);
  CHECK(out <= in);
}

// Random and near-valid messages from many players at once, some leaving
// without a word: nothing breaks, and nobody stays in the server's books.
TEST(hostile_server_random_players) {
  std::mt19937 random(21);
  for (int run = 0; run < Rounds(4); run++) {
    World world;
    std::vector<std::unique_ptr<Client>> clients;
    for (uint32_t i = 0; i < 12; i++) {
      clients.push_back(std::make_unique<Client>(Client{.address = {0x0A000001 + i, 1000}}));
      clients.back()->LogIn(world, "Player " + std::to_string(i));
    }
    CHECK(world.server->players() == clients.size());
    world.on_packet = nullptr;
    std::vector<uint64_t> matches{1};
    uint32_t race = 0;
    int races = 0;
    for (int step = 0; step < 3'000; step++) {
      const size_t who = random() % clients.size();
      Client& client = *clients[who];
      if (!client.link) {
        continue;
      }
      const Rules rules{uint8_t(random() % 7), uint8_t(1 + random() % 3), 0};
      const uint8_t round = uint8_t(random() % 3);
      CarUpdate update{.race = race, .round = round, .number = uint32_t(step),
                       .at = uint64_t(world.now), .orientation = {0, 0, 0, 1}};
      const std::vector<Bytes> sayings = {
          Write(CreateMatch{Someone("x"), rules}), Write(ChangeRules{rules}),
          Write(Search{1}), Write(Join{matches[random() % matches.size()], Someone("x")}),
          Write(Leave{}), Write(Car{}), Write(Ready{1}), Write(Start{}), Write(Loaded{race, round}),
          Write(update), Write(RoundReport{race, round, Winner(random() % 3), 0, 0}),
          Write(BackToLobby{}), Write(Ping{1})};
      // Half the time what a race needs, so that some get that far.
      constexpr size_t kUseful[] = {0, 3, 3, 5, 6, 6, 7, 7, 8, 8, 9, 10};
      Bytes saying = sayings[random() % 2 ? kUseful[random() % std::size(kUseful)]
                                          : random() % sayings.size()];
      if (random() % 200 == 0) {
        saying = Changed(saying, random);
      }
      client.Say(saying, random() % 8 != 0);
      client.link->Flush(world.now, [&](ByteView p) {
        world.server->Receive(client.address, p, world.now);
      });
      world.on_packet = [&](const Address& to, ByteView packet) {
        Client& other = *clients.at(to.ip - 0x0A000001);
        if (other.link) {
          other.link->Receive(packet, world.now);
        }
      };
      world.server->Tick(world.now);
      world.on_packet = nullptr;
      if (random() % 500 == 0) {
        client.link.reset();  // gone without a word
        continue;
      }
      client.got = client.link->TakeMessages();
      for (const Bytes& message : client.got) {
        if (const auto made = Read<MatchCreated>(message); made && made->match != 0) {
          matches = {made->match, matches.front()};
        } else if (const auto setup = Read<RaceSetup>(message)) {
          races += setup->race != race ? 1 : 0;
          race = setup->race;
        }
      }
      client.got.clear();
      world.now += random() % 20'000;
    }
    CHECK(races > 0);
    CHECK(world.server->players() <= clients.size());
    CHECK(world.server->matches().match_count() <= world.server->players());
    for (int i = 0; i < 700; i++) {
      world.now += 20'000;
      world.server->Tick(world.now);
    }
    CHECK(world.server->connections() == 0 && world.server->players() == 0);
    CHECK(world.server->matches().match_count() == 0);
  }
}

// Strangers can't use up a player's place: each address has its own limits.
TEST(hostile_server_half_open) {
  World world;
  size_t in = 0;
  for (uint16_t port = 1; port <= 60; port++) {
    Client stranger{.address = {0x0C000001, port}};
    in += stranger.Connect(world) ? 1 : 0;
  }
  CHECK(in == world.limits.half_open_per_address);
  Client honest{.address = {0x0A000001, 1000}};
  CHECK(honest.LogIn(world, "Honest"));
  world.now += 11'000'000;
  honest.Step(world);
  world.server->Tick(world.now);
  CHECK(world.server->connections() <= 1);
}
