// src/multiplayer/net/: the handshake, the link over a bad network, the
// messages, the clock, the key file and the sockets.

#include "tests/test.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <random>

#include "multiplayer/net/bad_network.h"
#include "multiplayer/net/clock.h"
#include "multiplayer/net/handshake.h"
#include "multiplayer/net/messages.h"
#include "multiplayer/net/ranking.h"
#include "multiplayer/net/socket.h"

using namespace multiplayer::net;

namespace {

const Bytes kHome = {127, 0, 0, 1, 1, 2};

struct Pair {
  Link game;
  Link server;
};
Pair Connected() {
  Key up{};
  Key down{};
  up[0] = 1;
  down[0] = 2;
  return {Link(7, up, down, 0), Link(7, down, up, 0)};
}

Bytes Numbered(uint32_t number, size_t bytes) {
  Writer out;
  out.U32(number);
  Bytes message = out.Take();
  message.resize(std::max(bytes, message.size()), uint8_t(number));
  return message;
}

// `count` reliable messages from the game over a bad network, at the times
// given: true when all come, once, in order and whole.
bool AllArrive(const BadNetworkSettings& settings, uint32_t seed, uint32_t count) {
  Pair pair = Connected();
  BadNetwork<Bytes> up(settings, seed);
  BadNetwork<Bytes> down(settings, seed + 1000);
  uint32_t sent = 0;
  uint32_t got = 0;
  for (Micros now = 0; now < 120'000'000; now += 10'000) {
    if (sent < count) {
      pair.game.Send(Numbered(sent, sent % 7 == 0 ? 5000 : sent % 40), true);
      sent++;
    }
    while (const auto packet = up.Take(now)) {
      pair.server.Receive(*packet, now);
    }
    while (const auto packet = down.Take(now)) {
      pair.game.Receive(*packet, now);
    }
    for (const Bytes& message : pair.server.TakeMessages()) {
      if (message != Numbered(got, got % 7 == 0 ? 5000 : got % 40)) {
        return false;
      }
      got++;
    }
    pair.game.Flush(now, [&](ByteView p) { up.Put(Bytes(p.begin(), p.end()), now); });
    pair.server.Flush(now, [&](ByteView p) { down.Put(Bytes(p.begin(), p.end()), now); });
    if (got == count && pair.game.Settled()) {
      return true;
    }
  }
  return false;
}

template <class M>
bool ComesBack(const M& message) {
  const Bytes bytes = Write(message);
  const auto read = Read<M>(bytes);
  if (!read || Write(*read) != bytes) {
    return false;
  }
  for (size_t cut = 0; cut < bytes.size(); cut++) {
    if (Read<M>(ByteView(bytes).first(cut))) {
      return false;
    }
  }
  Bytes longer = bytes;
  longer.push_back(0);
  return !Read<M>(longer);
}

}  // namespace

TEST(handshake_connects) {
  auto client = ClientHandshake::Start();
  const auto server = ServerHandshake::Start();
  CHECK(client && server);
  const auto first = server->Hello(client->Hello(), kHome, 0);
  CHECK(!first.caller && !first.packet.empty());
  CHECK(first.packet.size() <= client->Hello().size());
  CHECK(client->Receive(first.packet));
  const auto second = server->Hello(client->Hello(), kHome, 5'000'000);
  CHECK(second.caller.has_value());
  const auto accepted = ServerHandshake::Accept(*second.caller, 42);
  CHECK(accepted.has_value());
  Bytes wrong = accepted->packet;
  wrong.back() ^= 1;
  CHECK(!client->Receive(wrong));
  CHECK(client->Receive(accepted->packet));
  CHECK(client->connection() == 42);
  CHECK(client->keys()->to_server == accepted->keys.to_server);
  CHECK(client->keys()->to_client == accepted->keys.to_client);
  CHECK(client->keys()->to_server != client->keys()->to_client);
  CHECK(client->keys()->transcript == accepted->keys.transcript);
}

TEST(handshake_cookie_is_the_callers_own) {
  auto client = ClientHandshake::Start();
  const auto server = ServerHandshake::Start();
  client->Receive(server->Hello(client->Hello(), kHome, 0).packet);
  const Bytes other = {127, 0, 0, 1, 1, 3};
  CHECK(!server->Hello(client->Hello(), other, 0).caller);
  CHECK(!server->Hello(client->Hello(), kHome, 60'000'000).caller);
  Bytes shorter = client->Hello();
  shorter.pop_back();
  CHECK(server->Hello(shorter, kHome, 0).packet.empty());
}

TEST(handshake_refuses_other_versions) {
  auto client = ClientHandshake::Start();
  const auto server = ServerHandshake::Start();
  Bytes hello = client->Hello();
  hello[5] ^= 0x80;
  const auto answer = server->Hello(hello, kHome, 0);
  CHECK(client->Receive(answer.packet));
  CHECK(client->refusal() == Refusal::kVersion);
}

TEST(login_signature) {
  const auto me = Identity::Make();
  const auto other = Identity::Make();
  const Bytes text = LoginText(Hash{1, 2, 3});
  const Signature signature = me->Sign(text);
  CHECK(SignatureHolds(signature, me->public_key(), text));
  CHECK(!SignatureHolds(signature, other->public_key(), text));
  CHECK(!SignatureHolds(signature, me->public_key(), LoginText(Hash{1, 2, 4})));
  CHECK(PlayerId(me->public_key()) != PlayerId(other->public_key()));
}

TEST(key_file) {
  uint8_t name[8];
  CHECK(RandomBytes(name));
  std::string text = "itc-key-test-";
  for (const uint8_t b : name) {
    text += char('a' + b % 26);
  }
  const auto file = std::filesystem::temp_directory_path() / text;
  const auto made = Identity::LoadOrMake(file);
  const auto loaded = Identity::LoadOrMake(file);
  CHECK(made && loaded && made->public_key() == loaded->public_key());
#ifndef _WIN32
  CHECK((std::filesystem::status(file).permissions() & std::filesystem::perms::all) ==
        (std::filesystem::perms::owner_read | std::filesystem::perms::owner_write));
#endif
  { std::ofstream(file, std::ios::binary) << "not a key"; }
  CHECK(!Identity::LoadOrMake(file));
  CHECK(std::filesystem::file_size(file) == 9);
  std::filesystem::remove(file);
}

TEST(link_good_network) { CHECK(AllArrive({}, 1, 500)); }

TEST(link_bad_networks) {
  for (uint32_t seed = 1; seed <= 8; seed++) {
    CHECK(AllArrive({40'000, 30'000, 0.05, 0.02}, seed, 300));
    CHECK(AllArrive({150'000, 100'000, 0.3, 0.1}, seed, 200));
  }
}

TEST(link_unreliable_never_repeats) {
  Pair pair = Connected();
  BadNetwork<Bytes> up({20'000, 60'000, 0.1, 0.5}, 3);
  std::vector<int> got(400);
  for (uint32_t i = 0; i < 500; i++) {
    const Micros now = Micros(i) * 33'333;
    if (i < got.size()) {
      pair.game.Send(Numbered(i, 90), false);
    }
    pair.game.Flush(now, [&](ByteView p) { up.Put(Bytes(p.begin(), p.end()), now); });
    while (const auto packet = up.Take(now)) {
      pair.server.Receive(*packet, now);
    }
    for (const Bytes& message : pair.server.TakeMessages()) {
      got[Reader(message).U32()]++;
    }
  }
  CHECK(std::ranges::max(got) == 1);
  CHECK(std::ranges::count(got, 1) > 320);
}

TEST(link_refuses_forged_and_repeated) {
  Pair pair = Connected();
  Bytes packet;
  pair.game.Send(Bytes{1, 2, 3}, true);
  pair.game.Flush(0, [&](ByteView p) { packet.assign(p.begin(), p.end()); });
  for (size_t i = 0; i < packet.size(); i++) {
    Bytes forged = packet;
    forged[i] ^= 1;
    CHECK(!pair.server.Receive(forged, 0));
  }
  CHECK(!pair.server.Receive(ByteView(packet).first(10), 0));
  CHECK(!pair.game.Receive(packet, 0));  // sent back at its sender
  CHECK(pair.server.Receive(packet, 0));
  CHECK(!pair.server.Receive(packet, 0));
  CHECK(pair.server.TakeMessages().size() == 1);
}

TEST(link_measures_and_limits) {
  Pair pair = Connected();
  CHECK(!pair.game.Send(Bytes(kMostUnreliableBytes + 1), false));
  CHECK(!pair.game.Send(Bytes(kMostReliableBytes + 1), true));
  CHECK(pair.game.Send(Bytes(kMostReliableBytes, 9), true));
  CHECK(pair.game.Send(Bytes{}, true));
  std::vector<Bytes> packets;
  const auto keep = [&](ByteView p) { packets.emplace_back(p.begin(), p.end()); };
  pair.game.Flush(0, keep);
  CHECK(std::ranges::all_of(packets, [](const Bytes& p) { return p.size() <= kMostPacketBytes; }));
  for (const Bytes& p : packets) {
    pair.server.Receive(p, 30'000);
  }
  const auto messages = pair.server.TakeMessages();
  CHECK(messages.size() == 2 && messages[0].size() == kMostReliableBytes && messages[1].empty());
  packets.clear();
  pair.server.Flush(30'000, keep);
  for (const Bytes& p : packets) {
    pair.game.Receive(p, 60'000);
  }
  CHECK(pair.game.Settled());
  CHECK(pair.game.round_trip() == 60'000);
  // An acknowledgment alone isn't acknowledged: the two fall silent.
  packets.clear();
  pair.game.Flush(5'000'000, keep);
  CHECK(packets.empty());
}

TEST(link_survives_noise) {
  Pair pair = Connected();
  std::mt19937 random(5);
  bool taken = false;
  for (int i = 0; i < 20'000; i++) {
    Bytes noise(random() % 80);
    for (uint8_t& b : noise) {
      b = uint8_t(random());
    }
    if (noise.size() > 5 && i % 2 == 0) {
      noise[0] = kPacketData;
      noise[1] = 7;
      noise[2] = noise[3] = noise[4] = 0;
    }
    taken = taken || pair.server.Receive(noise, 0);
  }
  CHECK(!taken);
}

TEST(messages_come_back) {
  const Player player{0x1122334455667788, "Player One", 3, {7, 1200, 4, 9}};
  const Rules rules{2, 3, 0, 1};
  CHECK(ComesBack(Login{Key{1}, Signature{2}, "Name"}));
  CHECK(ComesBack(LoginAnswer{LoginResult::kNameTaken, 5}));
  CHECK(ComesBack(Ping{77}));
  CHECK(ComesBack(Pong{77, 1234567}));
  CHECK(ComesBack(CreateMatch{player, rules}));
  CHECK(ComesBack(MatchCreated{9}));
  CHECK(ComesBack(ChangeRules{rules}));
  CHECK(ComesBack(RulesChanged{rules}));
  CHECK(ComesBack(Search{4, 6, 0, 2, 1, Level::kLower}));
  CHECK(ComesBack(OwnRecord{{3, 1200, 4, 9}}));
  CHECK(ComesBack(RankedResult{7, Winner::kGuest, 1, {0, 400}}));
  CHECK(ComesBack(ReadBoard{5, 101, 50}));
  const Board board{5, 900, std::vector<Player>(kMostBoardRows, Player{1, "Fifteen letters", 3})};
  CHECK(ComesBack(board) && Write(board).size() < 4'500);
  CHECK(ComesBack(Listings{4, std::vector<Listing>(kMostListings, Listing{1, player, rules})}));
  CHECK(ComesBack(Join{9, player}));
  CHECK(ComesBack(JoinAnswer{JoinResult::kOk, {9, player, rules}}));
  CHECK(ComesBack(JoinAnswer{JoinResult::kFull, {}}));
  CHECK(ComesBack(OpponentJoined{player}));
  CHECK(ComesBack(Leave{}));
  CHECK(ComesBack(OpponentLeft{LeftWhy::kLost}));
  CHECK(ComesBack(Ready{1}));
  CHECK(ComesBack(Start{}));
  CHECK(ComesBack(RaceSetup{1, 5, 2}));
  CHECK(ComesBack(Loaded{1, 0}));
  CHECK(ComesBack(RoundStart{1, 0, 99}));
  CHECK(ComesBack(CarUpdate{1, 0, 3, 99, {1}, 17000, {1, 2, 3}, {0, 0, 0, 1}, {4, 5, 6}, {7, 8, 9}}));
  CHECK(ComesBack(RoundReport{1, 0, Winner::kGuest, 0, 0x00120034}));
  CHECK(ComesBack(RoundResult{1, 0, Winner::kGuest, 0x00120034, 1, 0, 2}));
  CHECK(ComesBack(BackToLobby{}));
  CHECK(ComesBack(Hit{1, 0, 1, 99, {}}));
  Car car;
  car.bytes[1883] = 7;
  CHECK(Read<Car>(Write(car))->bytes == car.bytes);
  CHECK(Write(Listings{4, std::vector<Listing>(kMostListings, Listing{1, player, rules})}).size() <=
        kPartBytes);
}

TEST(messages_refuse_bad_values) {
  CarUpdate update;
  update.velocity[1] = std::numeric_limits<float>::quiet_NaN();
  CHECK(!Read<CarUpdate>(Write(update)));
  update.velocity[1] = std::numeric_limits<float>::infinity();
  CHECK(!Read<CarUpdate>(Write(update)));
  update.velocity[1] = 1;
  update.sp = kFullSp + 1;
  CHECK(!Read<CarUpdate>(Write(update)));
  CHECK(!Read<ChangeRules>(Write(ChangeRules{{7, 1, 0}})));
  CHECK(!Read<ChangeRules>(Write(ChangeRules{{0, 0, 0}})));
  CHECK(!Read<Ping>(Write(Start{})));
  CHECK(!Read<Ping>({}));
  for (const char* name : {"", " a", "a ", "sixteen letters!", "tab\there", "caf\xC3\xA9"}) {
    CHECK(!GoodName(name));
    CHECK(!Read<Login>(Write(Login{{}, {}, name})));
  }
  CHECK(GoodName("fifteen letters"));
}

TEST(messages_ranked) {
  // The biggest board there is fits one message.
  Board board{5, 50'000, {}};
  for (uint32_t i = 0; i < kMostBoardRows; i++) {
    board.rows.push_back({UINT64_MAX - i, "fifteen letters", 255,
                          {i + 1, kMostPoints, kMostBattles, kMostBattles}});
  }
  const Bytes whole = Write(board);
  CHECK(whole.size() <= kMostReliableBytes);
  const auto read = Read<Board>(whole);
  CHECK(read && read->rows == board.rows && read->total == board.total);
  board.rows.push_back(board.rows[0]);  // one too many: never sent
  CHECK(Read<Board>(Write(board))->rows.size() == kMostBoardRows);

  CHECK(!Read<ReadBoard>(Write(ReadBoard{1, 0, 100})));
  CHECK(!Read<ReadBoard>(Write(ReadBoard{1, 1, 0})));
  CHECK(!Read<ReadBoard>(Write(ReadBoard{1, 1, 101})));
  CHECK(Read<ReadBoard>(Write(ReadBoard{1, UINT32_MAX, 100})).has_value());
  CHECK(!Read<CreateMatch>(Write(CreateMatch{{1, "Name"}, {0, 1, 0, 2}})));
  CHECK(!Read<Search>(Write(Search{1, 0, 0, 2, 2})));
  CHECK(!Read<Search>(Write(Search{1, 0, 0, 2, 1, Level(4)})));
  CHECK(!Read<RankedResult>(Write(RankedResult{1, Winner::kHost, 2, {1, 2}})));
}

TEST(ranking_formula) {
  // Rounds, won, lost, SP left; the points before. Worked out by hand.
  CHECK(PointsEarned({}, 0, 0) == 0);
  CHECK(PointsEarned({1, 1, 0, 18000}, 0, 0) == 520);    // 400 x 1.3
  CHECK(PointsEarned({1, 1, 0, 12000}, 0, 0) == 600);    // exactly 100%
  CHECK(PointsEarned({1, 1, 0, 1}, 0, 0) == 400);
  CHECK(PointsEarned({1, 0, 1, 0}, 0, 0) == 0);
  CHECK(PointsEarned({3, 1, 2, 3 * 7200}, 0, 0) == 110);  // a round won, the match lost
  CHECK(PointsEarned({9, 1, 1, 9 * 9600}, 0, 0) == 130);  // drawn
  CHECK(PointsEarned({1, 1, 0, 1}, 0, kMostPoints) == 800);
  CHECK(PointsEarned({1, 1, 0, 1}, kMostPoints, 0) == 280);
  CHECK(PointsEarned({1, 1, 0, 1}, 1000, 0) == 380);
  CHECK(PointsEarned({1, 1, 0, 1}, 0, 1000) == 440);
  // The most a race can give, which nothing overflows.
  CHECK(PointsEarned({3, 3, 0, 36000}, 0, UINT32_MAX) == 1800);
  CHECK(AveragePoints({}) == 0);
  CHECK(AveragePoints({1, 1999, 1, 2}) == 999);
}

TEST(clock_follows_the_server) {
  constexpr Micros kAhead = 987'654'321;
  std::mt19937 random(9);
  ServerClock clock;
  Micros last = 0;
  Micros worst = 0;
  bool backward = false;
  for (Micros now = 0; now < 60'000'000; now += 16'000) {
    if (now % 256'000 == 0) {
      const Micros there = 30'000 + Micros(random() % 20'000);
      const Micros back = 30'000 + Micros(random() % 20'000);
      clock.Note(now - there - back, now, now - back + kAhead);
    }
    const Micros server = clock.ServerNow(now);
    backward = backward || server < last;
    last = server;
    if (now > 5'000'000) {
      worst = std::max(worst, std::abs(server - (now + kAhead)));
    }
  }
  CHECK(!backward);
  CHECK(worst < 8'000);
}

TEST(sockets_carry_packets) {
  const auto a = Socket::Open(0);
  const auto b = Socket::Open(0);
  CHECK(a && b && a->port() != 0 && a->port() != b->port());
  const auto to = Resolve("127.0.0.1:" + std::to_string(b->port()), 1);
  CHECK(to && to->port == b->port());
  Bytes packet;
  CHECK(!b->Receive(packet));
  CHECK(a->Send(*to, Bytes{5, 6, 7}));
  b->Wait(1'000'000);
  const auto from = b->Receive(packet);
  CHECK(from && from->port == a->port() && packet == (Bytes{5, 6, 7}));
  CHECK(Resolve("127.0.0.1", 99)->port == 99);
  CHECK(!Resolve("127.0.0.1:x", 99));
  CHECK(!Resolve("127.0.0.1:70000", 99));
  CHECK(!Resolve("", 99));
}
