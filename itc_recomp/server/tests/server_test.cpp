// src/server.h: connecting, logging in and out, addresses that change,
// silence, and the limits. Real handshakes and links, with packets carried
// by hand and a made-up clock.

#include "tests/test.h"

#include <algorithm>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "multiplayer/net/bad_network.h"
#include "multiplayer/net/handshake.h"
#include "multiplayer/net/messages.h"
#include "src/bans.h"
#include "src/commands.h"
#include "src/ranks.h"
#include "src/server.h"

using namespace multiplayer::net;
using server::Limits;
using server::Names;
using server::Server;

namespace {

constexpr Micros kSecond = 1'000'000;
constexpr Micros kStep = 10'000;

Address At(uint32_t ip, uint16_t port = 5000) { return {ip, port}; }
constexpr uint32_t kHome = 0x05060708;   // 5.6.7.8
constexpr uint32_t kAway = 0x090A0B0C;
constexpr uint32_t kLoopback = 0x7F000001;

// The server, its names file and the wires to it.
struct World {
  explicit World(const Limits& limits = {}, const BadNetworkSettings& network = {},
                 uint32_t seed = 1)
      : up(network, seed), down(network, seed + 1) {
    uint8_t name[8];
    RandomBytes(name);
    std::string text = "itc-server-test-";
    for (const uint8_t b : name) {
      text += char('a' + b % 26);
    }
    folder = std::filesystem::temp_directory_path() / text;
    std::filesystem::create_directory(folder);
    names.emplace(*Names::Load(folder / "names.txt"));
    bans.emplace(*server::Bans::Load(folder / "bans.txt"));
    ranks.emplace(*server::Ranks::Load(folder / "ranks.db"));
    server = Server::Start(*names, limits, [this](const Address& to, ByteView packet) {
      sent_bytes[to.ip] += packet.size();
      down.Put({to, Bytes(packet.begin(), packet.end())}, now);
    }, &*bans, &*ranks);
  }
  ~World() {
    server.reset();
    ranks.reset();
    names.reset();
    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
  }

  void ToServer(const Address& from, ByteView packet) {
    received_bytes[from.ip] += packet.size();
    up.Put({from, Bytes(packet.begin(), packet.end())}, now);
  }

  using Packet = std::pair<Address, Bytes>;
  Micros now = 100 * kSecond;
  std::filesystem::path folder;
  std::string Command(const std::string& line) {
    return server::RunCommand(line, *server, *names, *bans, *ranks, now);
  }
  std::optional<Names> names;
  std::optional<server::Bans> bans;
  std::optional<server::Ranks> ranks;
  BadNetwork<Packet> up;
  BadNetwork<Packet> down;
  std::map<uint32_t, size_t> sent_bytes;      // by the server, to each address
  std::map<uint32_t, size_t> received_bytes;  // from each
  std::unique_ptr<Server> server;
};

struct Client {
  Client(World& world, Address address, std::string name,
         std::optional<Identity> key = std::nullopt)
      : world(world), address(address), name(std::move(name)),
        identity(key ? *key : *Identity::Make()), handshake(*ClientHandshake::Start()) {}

  void Receive(const Bytes& packet) {
    if (link) {
      link->Receive(packet, world.now);
      for (Bytes& message : link->TakeMessages()) {
        if (const auto answer = Read<LoginAnswer>(message)) {
          answers.push_back(*answer);
        } else if (const auto pong = Read<Pong>(message)) {
          pongs.push_back(*pong);
        } else {
          inbox.push_back(std::move(message));
        }
      }
      return;
    }
    if (handshake.Receive(packet)) {
      next_hello = 0;
    }
    if (handshake.keys() && !hold_login) {
      Open();
      const Hash& transcript = handshake.keys()->transcript;
      link->Send(Write(Login{identity.public_key(), identity.Sign(LoginText(transcript)), name}),
                 true);
    }
  }
  void Open() {
    link.emplace(handshake.connection(), handshake.keys()->to_server, handshake.keys()->to_client,
                 world.now);
  }
  void Tick() {
    if (silent) {
      return;
    }
    if (!handshake.keys() && handshake.refusal() == Refusal::kNone && world.now >= next_hello) {
      world.ToServer(address, handshake.Hello());
      next_hello = world.now + kSecond / 4;
    }
    if (link) {
      if (pings && world.now >= next_ping) {
        link->Send(Write(Ping{uint64_t(world.now)}), false);
        next_ping = world.now + kSecond;
      }
      link->Flush(world.now, [&](ByteView packet) { world.ToServer(address, packet); });
    }
  }
  template <class M>
  void Say(const M& message, bool reliable = true) {
    link->Send(Write(message), reliable);
  }
  template <class M>
  std::optional<M> Got() {
    for (auto at = inbox.begin(); at != inbox.end(); ++at) {
      if (const auto read = Read<M>(*at)) {
        inbox.erase(at);
        return read;
      }
    }
    return std::nullopt;
  }
  bool online() const { return !answers.empty() && answers.back().result == LoginResult::kOk; }

  World& world;
  Address address;
  std::string name;
  Identity identity;
  ClientHandshake handshake;
  std::optional<Link> link;
  std::vector<LoginAnswer> answers;
  std::vector<Pong> pongs;
  std::vector<Bytes> inbox;
  Micros next_hello = 0;
  Micros next_ping = 0;
  bool pings = true;
  bool silent = false;
  bool hold_login = false;
};

using Clients = std::vector<Client*>;

void Deliver(World& world, const Clients& clients) {
  while (const auto packet = world.up.Take(world.now)) {
    world.server->Receive(packet->first, packet->second, world.now);
  }
  world.server->Tick(world.now);
  while (const auto packet = world.down.Take(world.now)) {
    for (Client* client : clients) {
      if (client->address == packet->first && !client->silent) {
        client->Receive(packet->second);
      }
    }
  }
}

// Until `done`, or `most` went by: whether it was.
bool Run(World& world, const Clients& clients, Micros most,
         const std::function<bool()>& done = [] { return false; }) {
  for (const Micros end = world.now + most; world.now < end; world.now += kStep) {
    for (Client* client : clients) {
      client->Tick();
    }
    Deliver(world, clients);
    if (done()) {
      return true;
    }
  }
  return false;
}

bool GoOnline(World& world, const Clients& clients, Micros most = 5 * kSecond) {
  return Run(world, clients, most, [&] {
    return std::ranges::all_of(clients, [](const Client* c) { return c->online(); });
  });
}

// The two in one match, the second its guest.
bool Meet(World& world, Client& host, Client& guest, const Clients& clients,
          uint8_t ranked = 0) {
  host.Say(CreateMatch{{0, "x"}, {2, 1, 0, ranked}});
  std::optional<MatchCreated> made;
  if (!Run(world, clients, 5 * kSecond, [&] { return bool(made = host.Got<MatchCreated>()); })) {
    return false;
  }
  guest.Say(Join{made->match, {0, "x"}});
  std::optional<JoinAnswer> joined;
  std::optional<OpponentJoined> told;
  return Run(world, clients, 5 * kSecond,
             [&] {
               joined = joined ? joined : guest.Got<JoinAnswer>();
               told = told ? told : host.Got<OpponentJoined>();
               return joined && told;
             }) &&
         joined->result == JoinResult::kOk && told->guest.name == guest.name;
}

// These two in a ranked race, its first round started.
bool Race(World& world, Client& host, Client& guest, const Clients& clients) {
  if (!Meet(world, host, guest, clients, 1)) {
    return false;
  }
  host.Say(Car{});
  guest.Say(Car{});
  Run(world, clients, kSecond / 2);
  guest.Say(Ready{1});
  if (!Run(world, clients, kSecond, [&] { return bool(host.Got<Ready>()); })) {
    return false;
  }
  host.Say(Start{});
  std::optional<RaceSetup> setup;
  if (!Run(world, clients, kSecond, [&] { return bool(setup = host.Got<RaceSetup>()); })) {
    return false;
  }
  host.Say(Loaded{setup->race, 0});
  guest.Say(Loaded{setup->race, 0});
  return Run(world, clients, 2 * kSecond, [&] { return bool(host.Got<RoundStart>()); });
}

// A Hello with the cookie for its address.
Bytes ProvenHello(World& world, ClientHandshake& handshake, const Address& from) {
  world.server->Receive(from, handshake.Hello(), world.now);
  while (const auto packet = world.down.Take(world.now)) {
    if (packet->first == from) {
      handshake.Receive(packet->second);
    }
  }
  return handshake.Hello();
}

}  // namespace

TEST(server_login_and_ping) {
  World world;
  Client one(world, At(kHome), "Player One");
  CHECK(world.server->MostWait() >= kSecond / 2);
  CHECK(GoOnline(world, {&one}));
  CHECK(one.answers[0].player == PlayerId(one.identity.public_key()));
  CHECK(world.server->players() == 1 && world.server->connections() == 1);
  CHECK(world.server->MostWait() <= 50'000);
  Run(world, {&one}, 3 * kSecond);
  CHECK(one.pongs.size() >= 3);
  CHECK(std::ranges::all_of(one.pongs, [](const Pong& p) { return p.server_time == p.sent; }));
  // Quiet but for the pings: it stays.
  Run(world, {&one}, 60 * kSecond);
  CHECK(world.server->players() == 1);
}

TEST(server_bad_networks) {
  for (uint32_t seed = 1; seed <= 10; seed++) {
    World world({}, {80'000, 60'000, 0.2, 0.1}, seed);
    Client one(world, At(kHome), "One");
    Client two(world, At(kAway), "Two");
    CHECK(GoOnline(world, {&one, &two}, 9 * kSecond));
    CHECK(world.server->connections() == 2);  // a repeated Hello makes no second one
    CHECK(Meet(world, one, two, {&one, &two}));
  }
}

TEST(server_accept_sent_again) {
  World world;
  auto handshake = *ClientHandshake::Start();
  const Bytes hello = ProvenHello(world, handshake, At(kHome));
  world.server->Receive(At(kHome), hello, world.now);
  const auto first = world.down.Take(world.now);
  world.server->Receive(At(kHome), hello, world.now + kSecond);
  const auto second = world.down.Take(world.now);
  CHECK(first && second && first->second == second->second);
  CHECK(world.server->connections() == 1);
  CHECK(handshake.Receive(second->second) && handshake.keys());
}

TEST(server_messages_reach_matches) {
  World world;
  Client one(world, At(kHome), "One");
  Client two(world, At(kAway), "Two");
  CHECK(GoOnline(world, {&one, &two}));
  CHECK(Meet(world, one, two, {&one, &two}));
  CHECK(world.server->matches().match_count() == 1);
  two.Say(Leave{});
  CHECK(Run(world, {&one, &two}, kSecond, [&] { return bool(one.Got<OpponentLeft>()); }));
}

TEST(server_ban_online) {
  World world;
  Client bad(world, At(kHome), "Bad One");
  Client good(world, At(kAway), "Good");
  CHECK(GoOnline(world, {&bad, &good}));
  CHECK(Meet(world, bad, good, {&bad, &good}));
  CHECK(world.Command("ban bad one").starts_with("Bad One is banned, by key and IP address."));
  CHECK(world.server->players() == 1);
  // The opponent hears of it, and stays.
  CHECK(Run(world, {&good}, kSecond, [&] { return bool(good.Got<OpponentLeft>()); }));
  CHECK(good.online());

  // The same key and address, a new key, and the key from somewhere else
  // under another name.
  Client again(world, At(kHome, 2), "Bad One", bad.identity);
  Client new_key(world, At(kHome, 3), "Someone");
  Client moved(world, At(0x0B0C0D0E), "Someone Else", bad.identity);
  Run(world, {&good, &again, &new_key, &moved}, 8 * kSecond);
  CHECK(!again.online() && !again.handshake.keys());
  CHECK(!new_key.online() && !new_key.handshake.keys());
  CHECK(!moved.online());
  CHECK(world.server->players() == 1);
  CHECK(!world.names->OwnerOf("Someone Else"));

  CHECK(world.Command("unban BAD ONE").starts_with("Bad One isn't banned"));
  Client back(world, At(kHome, 4), "Bad One", bad.identity);
  CHECK(GoOnline(world, {&good, &back}));
}

TEST(server_ban_takes_the_address_along) {
  World world;
  Client bad(world, At(kHome), "Bad");
  Client second(world, At(kHome, 2), "Second");
  Client other(world, At(kAway), "Other");
  CHECK(GoOnline(world, {&bad, &second, &other}));
  CHECK(world.Command("ban Bad").find("1 more at that address") != std::string::npos);
  CHECK(world.server->players() == 1 && world.server->Find("other"));
}

TEST(server_ban_offline_and_this_pc) {
  World world;
  Client bad(world, At(kHome), "Bad");
  Client local(world, At(kLoopback), "Local");
  Client neighbor(world, At(kLoopback, 2), "Neighbor");
  CHECK(GoOnline(world, {&bad, &local, &neighbor}));
  bad.link->Send({}, true);  // logs out
  CHECK(Run(world, {&bad, &local, &neighbor}, 5 * kSecond,
            [&] { return world.server->connections() == 2; }));
  CHECK(world.Command("ban bad").find("offline") != std::string::npos);
  CHECK(world.bans->all().size() == 1 && !world.bans->all()[0].ip);
  Client again(world, At(kHome, 2), "Bad", bad.identity);
  Client housemate(world, At(kHome, 3), "Housemate");
  Run(world, {&local, &neighbor, &again, &housemate}, 5 * kSecond);
  CHECK(!again.online() && housemate.online());
  // Behind a tunnel everyone has this PC's address: only the key.
  world.Command("ban local");
  CHECK(!world.server->Find("Local") && world.server->Find("Neighbor"));
  CHECK(!world.bans->HasIp(kLoopback));
}

TEST(server_commands) {
  World world;
  CHECK(world.Command("list") == "0 players online\n");
  Client one(world, At(kHome), "One");
  Client two(world, At(kAway), "Two");
  Client three(world, At(kAway, 2), "Three");
  CHECK(GoOnline(world, {&one, &two, &three}));
  CHECK(Meet(world, one, two, {&one, &two, &three}));
  const std::string list = world.Command("  list ");
  CHECK(list.starts_with("3 players online\n"));
  CHECK(list.find("in a lobby with Two") != std::string::npos);
  CHECK(list.find("in a lobby with One") != std::string::npos);
  CHECK(list.find("in the menus") != std::string::npos);
  CHECK(list.find("  -  ") != std::string::npos && list.find("points") == std::string::npos);
  CHECK(world.Command("ban Nobody").starts_with("Nobody called Nobody"));
  CHECK(world.Command("unban One").starts_with("Nobody called One is banned"));
  CHECK(world.bans->all().empty() && world.server->players() == 3);
  for (const char* wrong : {"", "ban", "ban  ", "unban", "what", "list all", "banOne"}) {
    CHECK(world.Command(wrong).find("ban NAME") != std::string::npos);
  }
  world.Command("ban two");
  CHECK(world.Command("bans").find("9.10.11.12") != std::string::npos);
  CHECK(world.Command("list").starts_with("1 player online\n"));  // Three was at Two's address
}

TEST(server_ranked_commands) {
  World world;
  CHECK(world.Command("top") == "0 players on the leaderboard\n");
  CHECK(world.Command("matches") == "No ranked matches.\n");
  Client one(world, At(kHome), "One");
  Client two(world, At(kAway), "Two");
  const Clients both{&one, &two};
  CHECK(GoOnline(world, both));
  std::optional<OwnRecord> own;
  CHECK(Run(world, both, kSecond, [&] { return bool(own = one.Got<OwnRecord>()); }));
  CHECK(own && own->record == Record{});
  CHECK(Race(world, one, two, both));
  two.link->Send({}, true);  // logs out
  std::optional<RankedResult> result;
  CHECK(Run(world, both, kSecond, [&] { return bool(result = one.Got<RankedResult>()); }));
  CHECK(result && result->forfeit == 1 && result->winner == Winner::kHost);
  CHECK(result && result->points[0] == 300 && result->points[1] == 0);

  const std::string list = world.Command("list");
  CHECK(list.starts_with("1 player online\n") && list.find("  #1, 300 points ") != std::string::npos);
  const std::string top = world.Command("top");
  CHECK(top.starts_with("2 players on the leaderboard\n"));
  CHECK(top.find("300 points  1 of 1 won") != std::string::npos);
  CHECK(top.find("0 points  0 of 1 won") != std::string::npos);
  for (const char* line : {"matches", "matches two", "matches ONE"}) {
    CHECK(world.Command(line).find("One +300, Two +0: One won, the other left\n") !=
          std::string::npos);
  }
  CHECK(world.Command("matches Three") == "No ranked matches by Three.\n");
  for (const char* wrong : {"undo x", "undo 1x", "undo -1", "undo 1 1", "undo 99999999999999999999"}) {
    CHECK(world.Command(wrong).find("isn't a match's number") != std::string::npos);
  }
  CHECK(world.Command("undo").find("undo NUMBER") != std::string::npos);
  CHECK(world.Command("undo 2").starts_with("There's no match 2"));
  CHECK(world.Command("undo 1").starts_with("Match 1 is undone"));
  CHECK(world.Command("undo 1").starts_with("There's no match 1"));
  CHECK(world.Command("matches").find("(undone)") != std::string::npos);
  CHECK(world.ranks->Of(one.identity.public_key()).points == 0);
}

// Only the match's own players hear of an undone one.
TEST(server_undo_tells_who_is_online) {
  World world;
  Client one(world, At(kHome), "One");
  Client two(world, At(kAway), "Two");
  Client other(world, At(kAway, 2), "Other");
  const Clients all{&one, &two, &other};
  CHECK(GoOnline(world, all));
  CHECK(Race(world, one, two, all));
  two.Say(Leave{});
  Run(world, all, kSecond);
  std::optional<OwnRecord> last;
  for (Client* client : all) {
    while (const auto own = client->Got<OwnRecord>()) {
      last = own;
    }
    CHECK(last && last->record.battles == (client == &other ? 0 : 1));
  }
  CHECK(world.Command("undo 1").starts_with("Match 1 is undone"));
  Run(world, all, kSecond);
  for (Client* client : {&one, &two}) {
    const auto own = client->Got<OwnRecord>();
    CHECK(own && own->record == Record{} && !client->Got<OwnRecord>());
  }
  CHECK(!other.Got<OwnRecord>());
  // With one of them offline.
  CHECK(Race(world, one, two, all));
  two.link->Send({}, true);
  Run(world, all, kSecond);
  while (one.Got<OwnRecord>()) {
  }
  CHECK(world.Command("undo 2").starts_with("Match 2 is undone"));
  Run(world, all, kSecond);
  CHECK(one.Got<OwnRecord>().has_value() && !other.Got<OwnRecord>());
}

// A ranked race whose players both go silent counts for neither, unless one
// was still there well after the other.
TEST(server_ranked_silence) {
  struct Case {
    Micros apart;  // the second one's silence after the first's; never when below 0
    bool counts;
  };
  for (const Case& c : {Case{0, false}, {kSecond, false}, {5 * kSecond, true}, {-1, true}}) {
    for (const bool host_first : {true, false}) {
      World world;
      Client host(world, At(kHome), "Host");
      Client guest(world, At(kAway), "Guest");
      const Clients both{&host, &guest};
      CHECK(GoOnline(world, both));
      CHECK(Race(world, host, guest, both));
      for (Client* client : both) {
        client->next_ping = 0;
        while (client->Got<OwnRecord>()) {
        }
      }
      Run(world, both, kStep);  // both heard just now
      Client& first = host_first ? host : guest;
      Client& second = host_first ? guest : host;
      first.silent = true;
      if (c.apart >= 0) {
        Run(world, both, c.apart);
        second.silent = true;
      }
      CHECK(Run(world, both, 12 * kSecond, [&] { return world.server->players() < 2; }));
      // The second is back in time to hear of it, when it's still known.
      const bool back = world.server->players() == 1;
      CHECK(back == (c.apart != 0));
      second.silent = false;
      Run(world, both, 3 * kSecond);
      const auto result = second.Got<RankedResult>();
      CHECK(result.has_value() == c.counts);
      CHECK(second.Got<OwnRecord>().has_value() == c.counts);
      if (back) {
        const auto told = second.Got<OpponentLeft>();
        CHECK(told && told->why == (c.counts ? LeftWhy::kLost : LeftWhy::kServer));
      }
      const Record loser = world.ranks->Of(first.identity.public_key());
      const Record winner = world.ranks->Of(second.identity.public_key());
      CHECK(loser.battles == (c.counts ? 1 : 0) && loser.wins == 0);
      CHECK(winner.battles == (c.counts ? 1 : 0) && winner.wins == winner.battles);
      CHECK(world.ranks->Matches("", 10).size() == (c.counts ? 1u : 0u));
    }
  }
}

// Banned in a ranked race: it counts as leaving, and they're off the board
// until the ban is lifted.
TEST(server_ban_and_the_board) {
  World world;
  Client bad(world, At(kHome), "Bad");
  Client good(world, At(kAway), "Good");
  const Clients both{&bad, &good};
  // Ahead of the other, so that hiding them moves the other up.
  server::RankedMatch before;
  before.racers[0] = {bad.identity.public_key(), "Bad", 0, {5, 5, 0, 0}};
  before.racers[1] = {Identity::Make()->public_key(), "Someone", 0, {5, 0, 5, 0}};
  before.winner = Winner::kHost;
  world.ranks->Add(before, 1);
  CHECK(GoOnline(world, both));
  CHECK(Race(world, bad, good, both));
  world.Command("ban Bad");
  std::optional<RankedResult> result;
  CHECK(Run(world, {&good}, kSecond, [&] { return bool(result = good.Got<RankedResult>()); }));
  CHECK(result && result->winner == Winner::kGuest && result->forfeit == 1);
  CHECK(world.ranks->size() == 2);
  Run(world, {&good}, kSecond);
  std::optional<OwnRecord> last;
  while (const auto own = good.Got<OwnRecord>()) {
    last = own;
  }
  CHECK(last && last->record.rank == 1 && last->record == world.ranks->Of(good.identity.public_key()));
  CHECK(world.ranks->Of(good.identity.public_key()).rank == 1);
  CHECK(world.Command("top").find("Bad") == std::string::npos);

  // Hidden from the start too.
  world.server.reset();
  world.ranks.reset();
  world.ranks.emplace(*server::Ranks::Load(world.folder / "ranks.db"));
  CHECK(world.ranks->size() == 3);
  world.server = Server::Start(*world.names, {}, [](const Address&, ByteView) {}, &*world.bans,
                               &*world.ranks);
  CHECK(world.ranks->size() == 2);
  world.Command("unban Bad");
  CHECK(world.ranks->size() == 3);
  const Record back = world.ranks->Of(bad.identity.public_key());
  CHECK(back.rank == 1 && back.battles == 2 && back.wins == 1);
}

// Banned with the deciding round won and reported, the other's report still on
// its way: the match was over.
TEST(server_ban_after_the_deciding_round) {
  World world;
  Client bad(world, At(kHome), "Bad");
  Client good(world, At(kAway), "Good");
  const Clients both{&bad, &good};
  CHECK(GoOnline(world, both));
  CHECK(Race(world, bad, good, both));
  Run(world, both, 2 * kSecond);
  const auto start = good.Got<RoundStart>();
  CHECK(start.has_value());
  bad.Say(RoundReport{start->race, 0, Winner::kHost, 100, 0});
  Run(world, both, kSecond);
  CHECK(!good.Got<RoundResult>());
  world.Command("ban Bad");
  Run(world, {&good}, kSecond);
  const auto result = good.Got<RankedResult>();
  CHECK(result && result->forfeit == 0 && result->winner == Winner::kHost);
  CHECK(!good.Got<OpponentLeft>());
  CHECK(world.ranks->Of(bad.identity.public_key()).wins == 1);
  CHECK(world.ranks->Of(good.identity.public_key()).rank == 1);
}

// Giving up on an opponent who has gone silent isn't leaving: the silent one
// did. A ban and a log-in elsewhere stay the player's own loss.
TEST(server_ranked_leaving_a_silent_opponent) {
  enum Way { kLeave, kLogOut, kBan, kElsewhere, kWays };
  for (int way = 0; way < kWays; way++) {
    for (const Micros silence : {2 * kSecond, 6 * kSecond}) {
      World world;
      Client waiting(world, At(kHome), "Waiting");
      Client quiet(world, At(kAway), "Quiet");
      Client again(world, At(kHome, 2), "Waiting", waiting.identity);
      again.silent = true;
      const Clients all{&waiting, &quiet, &again};
      CHECK(GoOnline(world, {&waiting, &quiet}));
      CHECK(Race(world, waiting, quiet, all));
      quiet.next_ping = 0;
      Run(world, all, kStep);
      while (waiting.Got<OwnRecord>() || quiet.Got<OwnRecord>()) {
      }
      quiet.silent = true;
      Run(world, all, silence);
      switch (way) {
        case kLeave: waiting.Say(Leave{}); break;
        case kLogOut: waiting.link->Send({}, true); break;
        case kBan: world.Command("ban Waiting"); break;
        default: again.silent = false; break;
      }
      Run(world, all, kSecond);
      const bool blamed = way <= kLogOut && silence > 3 * kSecond;
      const Record left = world.ranks->Of(waiting.identity.public_key());
      const Record stayed = world.ranks->Of(quiet.identity.public_key());
      CHECK(left.battles == 1 && stayed.battles == 1);
      CHECK(left.wins == (blamed ? 1 : 0) && stayed.wins == (blamed ? 0 : 1));
      CHECK(left.points == (blamed ? 300 : 0) && stayed.points == (blamed ? 0 : 300));
      if (way == kLeave) {
        CHECK(waiting.Got<RankedResult>().has_value() == blamed);
      }
      // Back in time to hear that it's over.
      quiet.silent = false;
      Run(world, all, 2 * kSecond);
      CHECK(quiet.Got<RankedResult>().has_value() == !blamed);
      const auto own = quiet.Got<OwnRecord>();
      CHECK(own && own->record.battles == 1);
      CHECK(quiet.Got<OpponentLeft>().has_value());
      CHECK(world.server->matches().match_count() == 0);
      CHECK(world.ranks->Matches("", 9).size() == 1);
    }
  }
}

// The same key from elsewhere in a ranked race: the older one left, and the
// new one is told so in its record.
TEST(server_ranked_same_key_twice) {
  World world;
  Client one(world, At(kHome), "One");
  Client two(world, At(kAway), "Two");
  CHECK(GoOnline(world, {&one, &two}));
  CHECK(Race(world, one, two, {&one, &two}));
  Client again(world, At(kHome, 2), "New Name", two.identity);
  const Clients all{&one, &two, &again};
  CHECK(Run(world, all, 5 * kSecond, [&] { return again.online(); }));
  std::optional<OwnRecord> own;
  CHECK(Run(world, all, kSecond, [&] { return bool(own = again.Got<OwnRecord>()); }));
  CHECK(own && own->record.battles == 1 && own->record.points == 0);
  const std::string top = world.Command("top");
  CHECK(top.find("New Name") != std::string::npos && top.find("Two") == std::string::npos);
  CHECK(world.Command("matches").find("Two +0") != std::string::npos);
  CHECK(world.ranks->Of(one.identity.public_key()).wins == 1);
}

// Stopping in a ranked race: nobody is to blame.
TEST(server_stops_in_a_ranked_race) {
  World world;
  Client one(world, At(kHome), "One");
  Client two(world, At(kAway), "Two");
  const Clients both{&one, &two};
  CHECK(GoOnline(world, both));
  CHECK(Race(world, one, two, both));
  world.server->Stop(world.now);
  Deliver(world, both);
  for (Client* client : both) {
    const auto told = client->Got<OpponentLeft>();
    CHECK(told && told->why == LeftWhy::kServer);
    CHECK(!client->Got<RankedResult>());
  }
  CHECK(world.ranks->size() == 0 && world.ranks->Matches("", 10).empty());
}

TEST(server_bad_logins) {
  World world;
  Client owner(world, At(kHome), "Taken");
  CHECK(GoOnline(world, {&owner}));
  // Another key with that name, in other letters.
  Client thief(world, At(kAway), "tAKEN");
  CHECK(Run(world, {&owner, &thief}, kSecond, [&] { return !thief.answers.empty(); }));
  CHECK(thief.answers[0].result == LoginResult::kNameTaken && thief.answers[0].player == 0);
  Client nameless(world, At(kAway, 2), "caf\xC3\xA9");
  CHECK(Run(world, {&owner, &nameless}, kSecond, [&] { return !nameless.answers.empty(); }));
  CHECK(nameless.answers[0].result == LoginResult::kBadName);
  // The owner's public key without its signature: no answer, and nobody is thrown out.
  Client liar(world, At(kAway, 3), "Liar");
  liar.hold_login = true;
  Run(world, {&owner, &liar}, kSecond, [&] { return liar.handshake.keys().has_value(); });
  liar.Open();
  liar.Say(Login{owner.identity.public_key(),
                 liar.identity.Sign(LoginText(liar.handshake.keys()->transcript)), "Taken"});
  Run(world, {&owner, &liar}, 3 * kSecond);
  CHECK(liar.answers.empty());
  CHECK(owner.answers.size() == 1);
  // All three are forgotten, and none of them ever counted as online.
  CHECK(world.server->players() == 1 && world.server->connections() == 1);
  // A signature for another handshake is worth nothing here.
  Client replay(world, At(kAway, 4), "Taken");
  replay.hold_login = true;
  Run(world, {&owner, &replay}, kSecond, [&] { return replay.handshake.keys().has_value(); });
  replay.Open();
  replay.Say(Login{owner.identity.public_key(),
                   owner.identity.Sign(LoginText(owner.handshake.keys()->transcript)), "Taken"});
  Run(world, {&owner, &replay}, kSecond);
  CHECK(replay.answers.empty() && owner.answers.size() == 1 && world.server->players() == 1);
}

TEST(server_messages_before_login) {
  World world;
  Client one(world, At(kHome), "One");
  one.hold_login = true;
  Run(world, {&one}, kSecond, [&] { return one.handshake.keys().has_value(); });
  one.Open();
  Run(world, {&one}, kSecond);  // its pings are answered: a log-in can get lost
  CHECK(!one.pongs.empty());
  one.Say(CreateMatch{{0, "One"}, {}});
  Run(world, {&one}, kSecond / 10);
  CHECK(world.server->connections() == 0 && world.server->matches().match_count() == 0);
}

TEST(server_same_key_twice) {
  World world;
  Client host(world, At(kHome), "Host");
  Client guest(world, At(kAway), "Guest");
  CHECK(GoOnline(world, {&host, &guest}));
  CHECK(Meet(world, host, guest, {&host, &guest}));
  Client again(world, At(kAway, 77), "Guest", guest.identity);
  const Clients all{&host, &guest, &again};
  CHECK(Run(world, all, kSecond, [&] { return again.online() && guest.answers.size() == 2; }));
  CHECK(guest.answers[1].result == LoginResult::kElsewhere);
  CHECK(Run(world, all, kSecond, [&] { return bool(host.Got<OpponentLeft>()); }));
  // What the older one still says does nothing; the new one is a full player.
  guest.Say(CreateMatch{{0, "Guest"}, {}});
  Run(world, all, 3 * kSecond);
  CHECK(world.server->players() == 2 && world.server->connections() == 2);
  CHECK(world.server->matches().match_count() == 1);
  CHECK(!guest.Got<MatchCreated>());
  again.Say(CreateMatch{{0, "Guest"}, {}});
  CHECK(Run(world, all, kSecond, [&] { return bool(again.Got<MatchCreated>()); }));
}

TEST(server_silence) {
  World world;
  Client host(world, At(kHome), "Host");
  Client guest(world, At(kAway), "Guest");
  CHECK(GoOnline(world, {&host, &guest}));
  CHECK(Meet(world, host, guest, {&host, &guest}));
  guest.silent = true;
  const Micros since = world.now;
  std::optional<OpponentLeft> told;
  CHECK(Run(world, {&host, &guest}, 20 * kSecond,
            [&] { return bool(told = host.Got<OpponentLeft>()); }));
  CHECK(told->why == LeftWhy::kLost);
  CHECK(world.now - since > 8 * kSecond && world.now - since < 11 * kSecond);
  CHECK(world.server->players() == 1 && world.server->connections() == 1);
  // Its packets come too late: it has to log in again.
  guest.silent = false;
  Run(world, {&host, &guest}, 2 * kSecond);
  CHECK(world.server->players() == 1);
}

TEST(server_logout) {
  World world;
  Client host(world, At(kHome), "Host");
  Client guest(world, At(kAway), "Guest");
  CHECK(GoOnline(world, {&host, &guest}));
  CHECK(Meet(world, host, guest, {&host, &guest}));
  guest.link->Send({}, true);
  std::optional<OpponentLeft> told;
  CHECK(Run(world, {&host, &guest}, kSecond,
            [&] { return bool(told = host.Got<OpponentLeft>()); }));
  CHECK(told->why == LeftWhy::kLeft);
  CHECK(world.server->players() == 1);
  Run(world, {&host, &guest}, kSecond / 10);
  CHECK(guest.link->Settled());  // it knows the server knows
  Run(world, {&host, &guest}, 3 * kSecond);
  CHECK(world.server->connections() == 1);
}

TEST(server_never_logs_in) {
  World world;
  Client one(world, At(kHome), "One");
  one.hold_login = true;
  Run(world, {&one}, kSecond, [&] { return one.handshake.keys().has_value(); });
  one.Open();
  Run(world, {&one}, 8 * kSecond);
  CHECK(world.server->connections() == 1);
  Run(world, {&one}, 4 * kSecond);  // however much it pings
  CHECK(world.server->connections() == 0);
}

TEST(server_follows_a_new_port) {
  World world;
  Client host(world, At(kHome), "Host");
  Client guest(world, At(kAway), "Guest");
  CHECK(GoOnline(world, {&host, &guest}));
  CHECK(Meet(world, host, guest, {&host, &guest}));
  // One of its packets is held up on the way...
  Bytes held;
  guest.Say(Ping{1}, false);
  guest.link->Flush(world.now, [&](ByteView p) { held.assign(p.begin(), p.end()); });
  // ...while its router gives it a new port.
  const Address old = guest.address;
  guest.address.port = 6000;
  const size_t pongs = guest.pongs.size();
  Run(world, {&host, &guest}, 3 * kSecond);
  CHECK(guest.pongs.size() >= pongs + 2);
  world.server->Receive(old, held, world.now);
  host.Say(ChangeRules{{3, 2, 0}});
  CHECK(Run(world, {&host, &guest}, kSecond / 5, [&] { return bool(guest.Got<RulesChanged>()); }));
  CHECK(world.server->players() == 2);
}

TEST(server_ignores_strangers_packets) {
  World world;
  Client one(world, At(kHome), "One");
  CHECK(GoOnline(world, {&one}));
  one.pings = false;
  Run(world, {&one}, kSecond);
  Bytes real;
  one.Say(Ping{5}, false);
  one.link->Flush(world.now, [&](ByteView p) { real.assign(p.begin(), p.end()); });
  // Forged from another address, far more than a player may send: the player
  // neither moves nor loses its allowance.
  for (int i = 0; i < 5000; i++) {
    Bytes forged = real;
    forged[13 + size_t(i) % (real.size() - 13)] ^= 0x40;
    world.server->Receive(At(kAway), forged, world.now);
  }
  CHECK(world.sent_bytes[kAway] == 0);
  const size_t pongs = one.pongs.size();
  world.server->Receive(one.address, real, world.now);
  // The same packet copied from elsewhere: too late.
  world.server->Receive(At(kAway), real, world.now);
  Run(world, {&one}, kSecond / 10);
  CHECK(one.pongs.size() == pongs + 1);
  CHECK(world.sent_bytes[kAway] == 0 && world.server->players() == 1);
}

// A player puts someone else's address on its packets: the server may not
// send that one more than the player did.
TEST(server_moved_address_gets_no_more_than_it_sent) {
  World world;
  Client one(world, At(kHome), "One");
  CHECK(GoOnline(world, {&one}));
  const Address victim = At(kAway);
  one.address = victim;
  one.pings = false;
  bool over = false;
  for (int i = 0; i < 40; i++) {
    one.Say(Search{uint32_t(i)});
    one.Say(CreateMatch{{0, "One"}, {}});
    one.link->Flush(world.now, [&](ByteView p) { world.ToServer(victim, p); });
    for (int step = 0; step < 20; step++, world.now += kStep) {
      while (const auto packet = world.up.Take(world.now)) {
        world.server->Receive(packet->first, packet->second, world.now);
      }
      world.server->Tick(world.now);
      over = over || world.sent_bytes[kAway] > world.received_bytes[kAway];
    }
  }
  CHECK(!over);
  CHECK(world.sent_bytes[kAway] > 0);
}

// The player really is there: with a cookie for the new address it's as good
// as before.
TEST(server_moved_address_proven) {
  World world;
  Client one(world, At(kHome), "One");
  CHECK(GoOnline(world, {&one}));
  const Bytes accept_hello = one.handshake.Hello();
  one.address = At(kAway);
  Run(world, {&one}, 2 * kSecond);
  CHECK(world.sent_bytes[kAway] <= world.received_bytes[kAway]);
  // The cookie for the old address doesn't do.
  const size_t before = world.sent_bytes[kAway];
  world.server->Receive(one.address, accept_hello, world.now);
  const auto answer = world.down.Take(world.now);
  CHECK(answer && world.sent_bytes[kAway] - before < 60);  // a cookie, no Accept
  // The client's own Hello with the new cookie put in (the layout in
  // handshake.cpp: 7 bytes and the key come before it, and 7 in the answer).
  Bytes hello = accept_hello;
  std::copy(answer->second.begin() + 7, answer->second.end(), hello.begin() + 7 + 32);
  world.server->Receive(one.address, hello, world.now);
  while (world.down.Take(world.now)) {
  }
  world.received_bytes[kAway] = world.sent_bytes[kAway] = 0;
  for (int i = 0; i < 30; i++) {
    one.Say(CreateMatch{{0, "One"}, {}});
    one.Say(Ping{1}, false);
    Run(world, {&one}, kSecond / 2);
  }
  CHECK(one.pongs.size() >= 30);
  CHECK(world.server->players() == 1);
}

TEST(server_never_answers_strangers_with_more) {
  World world;
  std::mt19937 random(3);
  auto handshake = *ClientHandshake::Start();
  bool over = false;
  for (int i = 0; i < 20'000; i++) {
    Bytes packet = handshake.Hello();
    const int kind = int(random() % 4);
    if (kind == 0) {
      packet[random() % 80] ^= uint8_t(1 + random() % 255);
    } else if (kind == 1) {
      packet.resize(random() % 1400);
    } else if (kind == 2) {
      packet.resize(random() % 100);
      for (uint8_t& b : packet) {
        b = uint8_t(random());
      }
      if (!packet.empty()) {
        packet[0] = kPacketData;
      }
    }
    const uint32_t ip = uint32_t(random());
    const size_t before = world.sent_bytes[ip];
    world.server->Receive(At(ip), packet, world.now);
    over = over || world.sent_bytes[ip] - before > packet.size();
  }
  world.server->Tick(world.now);
  CHECK(!over);
  CHECK(world.server->connections() == 0);
}

TEST(server_limits_on_connecting) {
  const auto connect = [](World& world, const Address& from) {
    auto handshake = *ClientHandshake::Start();
    const Bytes hello = ProvenHello(world, handshake, from);
    world.server->Receive(from, hello, world.now);
    while (const auto packet = world.down.Take(world.now)) {
      handshake.Receive(packet->second);
    }
    return handshake.keys() ? 1 : handshake.refusal() == Refusal::kFull ? 0 : -1000;
  };
  Limits limits;
  limits.half_open = 50;
  limits.half_open_per_address = 5;
  World world(limits);
  int open = 0;
  for (uint16_t i = 0; i < 20; i++) {
    open += connect(world, At(kHome, i));
  }
  CHECK(open == 5);
  CHECK(connect(world, At(kAway)) == 1);  // others aren't kept out
  for (uint32_t i = 0; i < 100; i++) {
    open += connect(world, At(0x0B000000 + i));
  }
  CHECK(open == 49 && world.server->connections() == 50);
  // They never log in: gone in time, and there's room again.
  Run(world, {}, 11 * kSecond);
  CHECK(world.server->connections() == 0);
  CHECK(connect(world, At(kAway)) == 1);

  // Over and over from one address: refused at some point, forgiven later.
  World patient;
  open = 0;
  for (int i = 0; i < 60; i++) {
    open += connect(patient, At(kHome));
    Run(patient, {}, 2 * kSecond);
  }
  CHECK(open >= 20 && open < 50);
  Run(patient, {}, 60 * kSecond);
  CHECK(connect(patient, At(kHome)) == 1);

  // This PC's own address is a tunnel's too: only the total counts.
  World local(limits);
  open = 0;
  for (uint16_t i = 0; i < 60; i++) {
    open += connect(local, At(kLoopback, i));
  }
  CHECK(open == 50);
}

TEST(server_full) {
  Limits limits;
  limits.players = 2;
  World world(limits);
  Client one(world, At(kHome), "One");
  Client two(world, At(kAway), "Two");
  // Three in before any logs in: the third finds it full at its log-in.
  Client three(world, At(kAway, 3), "Three");
  three.hold_login = true;
  Run(world, {&three}, kSecond, [&] { return three.handshake.keys().has_value(); });
  CHECK(GoOnline(world, {&one, &two}));
  three.Open();
  three.Say(Login{three.identity.public_key(),
                  three.identity.Sign(LoginText(three.handshake.keys()->transcript)), "Three"});
  Run(world, {&one, &two, &three}, kSecond);
  CHECK(!three.online() && world.server->players() == 2);
  Client four(world, At(kAway, 4), "Four");
  Run(world, {&one, &two, &four}, kSecond);
  CHECK(four.handshake.refusal() == Refusal::kFull);
  one.link->Send({}, true);
  Run(world, {&one, &two}, kSecond);
  Client five(world, At(kAway, 5), "Five");
  CHECK(GoOnline(world, {&two, &five}));
}

TEST(server_floods) {
  World world;
  Client calm(world, At(kHome), "Calm");
  Client loud(world, At(kAway), "Loud");
  CHECK(GoOnline(world, {&calm, &loud}));
  // A race's worth of small messages is fine for as long as it lasts.
  Micros next = world.now;
  for (int i = 0; i < 3000; i++) {
    if (world.now >= next) {
      calm.Say(Ping{1}, false);
      calm.Say(CarUpdate{}, false);
      next += kSecond / 30;
    }
    Run(world, {&calm, &loud}, kStep);
  }
  CHECK(world.server->players() == 2);
  for (int i = 0; i < 300; i++) {
    loud.Say(Search{uint32_t(i)});
  }
  Run(world, {&calm, &loud}, kSecond);
  CHECK(world.server->players() == 1);
  CHECK(calm.link->round_trip() < kSecond);
}

// It takes everything and acknowledges nothing: it doesn't pile up for good.
TEST(server_drops_who_never_acknowledges) {
  World world;
  Client one(world, At(kHome), "One");
  CHECK(GoOnline(world, {&one}));
  one.Say(CreateMatch{{0, "One"}, {}});
  one.link->Flush(world.now, [&](ByteView p) { world.ToServer(one.address, p); });
  for (int i = 0; i < 12; i++) {
    // Heard, but none of what's sent to it reaches its link.
    one.Say(Ping{1}, false);
    one.link->Flush(world.now, [&](ByteView p) { world.ToServer(one.address, p); });
    Run(world, {}, kSecond);
  }
  CHECK(world.server->players() == 0);
}

TEST(server_stops) {
  World world;
  Client host(world, At(kHome), "Host");
  Client guest(world, At(kAway), "Guest");
  Client alone(world, At(kAway, 9), "Alone");
  const Clients all{&host, &guest, &alone};
  CHECK(GoOnline(world, all));
  CHECK(Meet(world, host, guest, all));
  world.server->Stop(world.now);
  CHECK(world.server->players() == 0 && world.server->connections() == 0);
  CHECK(world.server->matches().match_count() == 0);
  Deliver(world, all);
  const auto host_told = host.Got<OpponentLeft>();
  const auto guest_told = guest.Got<OpponentLeft>();
  CHECK(host_told && host_told->why == LeftWhy::kServer);
  CHECK(guest_told && guest_told->why == LeftWhy::kServer);
  CHECK(!alone.Got<OpponentLeft>());
}

// Many players coming, meeting, breaking off and coming back over a bad
// network: the counts stay right and everything is let go of at the end.
TEST(server_random) {
  std::mt19937 random(21);
  World world({}, {30'000, 40'000, 0.05, 0.05}, 4);
  std::vector<Identity> keys;
  for (int i = 0; i < 20; i++) {
    keys.push_back(*Identity::Make());
  }
  std::vector<std::unique_ptr<Client>> clients;
  size_t most = 0;
  int logins = 0;
  uint16_t port = 1;
  for (int round = 0; round < 600; round++) {
    const size_t who = random() % keys.size();
    if (clients.size() < 15 || random() % 8 == 0) {
      clients.push_back(std::make_unique<Client>(world, At(kLoopback, port++),
                                                 "Player " + std::to_string(who), keys[who]));
    }
    Client& client = *clients[random() % clients.size()];
    if (client.online()) {
      switch (random() % 8) {
        case 0: client.silent = true; break;
        case 1: client.link->Send({}, true); break;
        case 2: client.address.port = port++; break;
        case 3: client.link->Send(Bytes{uint8_t(random()), 1, 2}, true); break;
        case 4: client.Say(CreateMatch{{0, "x"}, {}}); break;
        case 5: client.Say(Search{}); break;
        default:
          if (const auto found = client.Got<Listings>(); found && !found->matches.empty()) {
            client.Say(Join{found->matches[0].match, {0, "x"}});
          }
      }
    }
    Clients running;
    for (const auto& c : clients) {
      running.push_back(c.get());
    }
    Run(world, running, kSecond / 4);
    most = std::max(most, world.server->players());
    std::erase_if(clients, [&](const auto& c) {
      const bool gone = c->link && world.now - c->link->last_heard() > 12 * kSecond;
      logins += gone && !c->answers.empty() ? 1 : 0;
      return gone;
    });
    if (world.server->players() > keys.size() ||
        world.server->players() > world.server->connections() ||
        world.server->matches().match_count() > world.server->players()) {
      CHECK(!"the counts are wrong");
      return;
    }
  }
  CHECK(most >= 5);
  CHECK(logins >= 40);
  Run(world, {}, 25 * kSecond);
  CHECK(world.server->players() == 0 && world.server->connections() == 0);
  CHECK(world.server->matches().match_count() == 0);
}
