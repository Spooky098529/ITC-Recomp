// Multiplayer's session in the game's own globals (multiplayer/session.cpp):
// what the original's screens and race read, after each of the server's
// messages. The session's rules themselves are tested without the game
// (server/tests/session_test.cpp).

#include <deque>
#include <string>

#include "guest.h"
#include "multiplayer/car_data.h"
#include "multiplayer/client.h"
#include "multiplayer/net/socket.h"
#include "unit_tests/framework.h"

// Only this test has them: the connection is the test's.
#include "multiplayer/session.cpp"
#include "multiplayer/session_core.cpp"

namespace {
std::deque<multiplayer::Event> g_events;
multiplayer::net::Bytes g_sent;
multiplayer::net::Micros g_now = 1'000'000;
bool g_have_car = false;
}  // namespace

namespace helpers {
uint32_t TickCount() { return uint32_t(g_now / 1000); }
}  // namespace helpers

namespace multiplayer {
Online State() { return Online::kYes; }
void GoOnline() {}
void Update() {}
const std::string& PlayerName() {
  static const std::string name = "Own";
  return name;
}
net::Micros ServerNow() { return g_now; }
std::optional<Event> NextEvent() {
  if (g_events.empty()) {
    return std::nullopt;
  }
  Event next = g_events.front();
  g_events.pop_front();
  return next;
}
bool SendBytes(const net::Bytes& message, bool) {
  g_sent = message;
  return true;
}
std::optional<CarBytes> OwnCar() { return CarBytes{}; }
bool TakeOpponentsCar(const CarBytes&) { return g_have_car = true; }
void ClearOpponentsCar() { g_have_car = false; }
namespace net {
Micros Now() { return g_now; }
}  // namespace net
}  // namespace multiplayer

namespace {

using namespace multiplayer;
using guest::LoadU16;
using guest::LoadU32;
using guest::LoadU64;

void Tick(std::initializer_list<Event> events = {}) {
  g_events.assign(events);
  g_now += 33'333;
  SessionTick();
}

// As sub_8225FD18 and its like find a result's property.
uint32_t PropertyOf(uint32_t result, uint32_t id) {
  const uint32_t entry = LoadU32(LoadU32(0x826C6AB0) + 4) + 92 * result;
  uint32_t at = LoadU32(entry + 84);
  for (uint32_t i = 0; i < LoadU32(entry + 76); i++, at += 24) {
    if (LoadU32(at) == id) {
      return at + 16;
    }
  }
  return 0;
}

net::Player Named(uint64_t id, const char* name) {
  net::Player player;
  player.id = id;
  player.name = name;
  player.car_maker = 103;
  player.record.points = 5000;
  player.record.wins = 3;
  player.record.battles = 7;
  return player;
}

}  // namespace

TEST(session_search_results_and_joining) {
  guest::StoreU32(0x826C727C, 6);
  guest::StoreU32(0x826C7280, 0);
  calls::SetState(2);
  calls::SetState(9);
  CHECK_EQ(LoadU32(0x826C6AA8), 8u,
      "LoadU32(0x826C6AA8), 8u");
  CHECK_EQ(LoadU32(0x826C6080), 997u,
      "LoadU32(0x826C6080), 997u");
  const auto search = net::Read<net::Search>(g_sent);
  CHECK(search && search->course == 6 && search->wins_needed == 0 && search->ranked == 0,
      "search && search->course == 6 && search->wins_needed == 0 && search->ranked == 0");

  net::Listings listings;
  listings.request = search->request;
  listings.matches = {{0x1122334455667788, Named(5, "First"), {1, 2, 0}},
                      {0x99, Named(6, "FifteenLetters!"), {4, 3, 0}}};
  Tick({listings});
  CHECK_EQ(LoadU32(0x826C6080), 0u,
      "LoadU32(0x826C6080), 0u");
  CHECK_EQ(LoadU32(0x826C6080 + 24), 0u,
      "LoadU32(0x826C6080 + 24), 0u");
  CHECK_EQ(LoadU32(LoadU32(0x826C6AB0)), 2u,
      "LoadU32(LoadU32(0x826C6AB0)), 2u");
  CHECK_EQ(LoadU32(PropertyOf(1, 0x1000000A)), 3u,
      "LoadU32(PropertyOf(1, 0x1000000A)), 3u");
  CHECK_EQ(LoadU32(PropertyOf(1, 0x10000007)), 0u,
      "LoadU32(PropertyOf(1, 0x10000007)), 0u");
  CHECK_EQ(LoadU32(PropertyOf(0, 0x10000002)), 103u,
      "LoadU32(PropertyOf(0, 0x10000002)), 103u");
  CHECK_EQ(LoadU64(PropertyOf(0, 0x20000008)), 5000u,
      "LoadU64(PropertyOf(0, 0x20000008)), 5000u");
  CHECK_EQ(LoadU64(PropertyOf(0, 0x20000005)), 7u,
      "LoadU64(PropertyOf(0, 0x20000005)), 7u");
  CHECK_EQ(LoadU64(PropertyOf(0, 0x20000004)), 3u,
      "LoadU64(PropertyOf(0, 0x20000004)), 3u");
  CHECK_EQ(LoadU64(PropertyOf(1, 0x20000012)), 6u,
      "LoadU64(PropertyOf(1, 0x20000012)), 6u");
  CHECK_EQ(LoadU64(PropertyOf(1, 0x20000010)), 0x4669667465656E4Cu,
      "LoadU64(PropertyOf(1, 0x20000010)), 0x4669667465656E4Cu");  // "FifteenL"
  CHECK_EQ(LoadU64(PropertyOf(1, 0x20000011)), 0x6574746572732100u,
      "LoadU64(PropertyOf(1, 0x20000011)), 0x6574746572732100u");  // "etters!"
  const uint32_t second = LoadU32(LoadU32(0x826C6AB0) + 4) + 92;
  CHECK_EQ(LoadU32(LoadU32(second + 88)), 2u,
      "LoadU32(LoadU32(second + 88)), 2u");
  CHECK_EQ(LoadU32(LoadU32(second + 88) + 4), 4u,
      "LoadU32(LoadU32(second + 88) + 4), 4u");

  // As sub_822662F0: the result's session copied, then joined.
  for (uint32_t i = 0; i < 60; i += 4) {
    guest::StoreU32(0x826C7828 + i, LoadU32(LoadU32(LoadU32(0x826C6AB0) + 4) + i));
  }
  calls::BeginJoin();
  CHECK_EQ(LoadU32(0x826C6AA8), 0xAu,
      "LoadU32(0x826C6AA8), 0xAu");
  CHECK_EQ(LoadU32(0x826C7824), 0u,
      "LoadU32(0x826C7824), 0u");
  const auto join = net::Read<net::Join>(g_sent);
  CHECK(join && join->match == 0x1122334455667788 && join->guest.name == "Own",
      "join && join->match == 0x1122334455667788 && join->guest.name == 'Own'");
  net::JoinAnswer answer;
  answer.match = listings.matches[0];
  Tick({answer});
  CHECK_EQ(LoadU32(0x826C6AA8), 0x1000u,
      "LoadU32(0x826C6AA8), 0x1000u");
  CHECK_EQ(LoadU64(0x826C7318), 5u,
      "LoadU64(0x826C7318), 5u");
  CHECK_EQ(LoadU64(0x826C73A8), 5u,
      "LoadU64(0x826C73A8), 5u");
  CHECK_EQ(LoadU16(0x826C7326), uint16_t('F'),
      "LoadU16(0x826C7326), uint16_t('F')");
  CHECK_EQ(LoadU32(0x826C7464), 5000u,
      "LoadU32(0x826C7464), 5000u");
  CHECK_EQ(LoadU32(0x826C7474), 7u,
      "LoadU32(0x826C7474), 7u");
  CHECK_EQ(LoadU32(0x826C7484), 3u,
      "LoadU32(0x826C7484), 3u");
  CHECK_EQ(LoadU32(0x826C727C), 1u,
      "LoadU32(0x826C727C), 1u");
  CHECK_EQ(LoadU32(0x826C7280), 2u,
      "LoadU32(0x826C7280), 2u");

  // The race, and the host leaving during it.
  Tick({net::Car{}, net::RaceSetup{9, 3, 1}});
  CHECK_EQ(LoadU32(0x826C6AA8), 0x1006u,
      "LoadU32(0x826C6AA8), 0x1006u");
  CHECK_EQ(LoadU32(0x826C6B14), 3u,
      "LoadU32(0x826C6B14), 3u");
  CHECK_EQ(LoadU32(0x826C659C), uint32_t(-2),
      "LoadU32(0x826C659C), uint32_t(-2)");
  SendLoaded(0);
  CHECK_EQ(LoadU32(0x826C6AA8), 0x1007u,
      "LoadU32(0x826C6AA8), 0x1007u");
  Tick({net::OpponentLeft{}});
  CHECK_EQ(LoadU32(0x826C7878), 0x82008F94u,
      "LoadU32(0x826C7878), 0x82008F94u");
  CHECK_EQ(LoadU64(0x826C73A8), 5u,
      "LoadU64(0x826C73A8), 5u");
  LeaveSession();
  CHECK_EQ(LoadU32(0x826C6AA8), 0x100Cu,
      "LoadU32(0x826C6AA8), 0x100Cu");
  CHECK_EQ(LoadU32(0x826C7878), 0u,
      "LoadU32(0x826C7878), 0u");
  CHECK_EQ(LoadU64(0x826C73A8), 0u,
      "LoadU64(0x826C73A8), 0u");
  Tick();
  CHECK_EQ(LoadU32(0x826C6AA8), 3u,
      "LoadU32(0x826C6AA8), 3u");
}

TEST(session_hosting) {
  guest::StoreU32(0x826C727C, 2);
  guest::StoreU32(0x826C7280, 3);
  calls::SetState(5);
  CHECK_EQ(LoadU32(0x826C6AA8), 5u,
      "LoadU32(0x826C6AA8), 5u");
  CHECK_EQ(LoadU32(0x826C7824), 1u,
      "LoadU32(0x826C7824), 1u");
  const auto create = net::Read<net::CreateMatch>(g_sent);
  CHECK(create && create->rules.course == 2 && create->rules.wins_needed == 3,
      "create && create->rules.course == 2 && create->rules.wins_needed == 3");
  Tick({net::MatchCreated{77}});
  CHECK_EQ(LoadU32(0x826C6AA8), 0x1000u,
      "LoadU32(0x826C6AA8), 0x1000u");
  CHECK_EQ(LoadU32(0x826C730C), LoadU32(0x826C7310),
      "LoadU32(0x826C730C), LoadU32(0x826C7310)");  // nobody yet
  Tick({net::OpponentJoined{Named(8, "Guest")}, net::Car{}, net::Ready{1}});
  const uint32_t peer = LoadU32(0x826C730C);
  CHECK_EQ(LoadU32(0x826C7310), peer + 384,
      "LoadU32(0x826C7310), peer + 384");
  CHECK_EQ(LoadU64(peer + 144), 8u,
      "LoadU64(peer + 144), 8u");
  CHECK_EQ(LoadU16(peer + 14 + 2 * 4), uint16_t('t'),
      "LoadU16(peer + 14 + 2 * 4), uint16_t('t')");
  CHECK_EQ(LoadU32(0x826C6AE8), 1u,
      "LoadU32(0x826C6AE8), 1u");
  CHECK(OpponentsCarIsHere() && OpponentIsReady(),
      "OpponentsCarIsHere() && OpponentIsReady()");
  Tick({net::OpponentLeft{net::LeftWhy::kServer}});
  CHECK_EQ(LoadU32(0x826C7310), LoadU32(0x826C730C),
      "LoadU32(0x826C7310), LoadU32(0x826C730C)");
  CHECK_EQ(LoadU32(0x826C6AE8), 0u,
      "LoadU32(0x826C6AE8), 0u");
  CHECK_EQ(LoadU32(0x826C7878), 0u,
      "LoadU32(0x826C7878), 0u");
  CHECK(InSession() && !OpponentIsHere() && !g_have_car,
      "InSession() && !OpponentIsHere() && !g_have_car");
  calls::SetState(3);
  CHECK_EQ(LoadU32(0x826C6AA8), 3u,
      "LoadU32(0x826C6AA8), 3u");
  CHECK(net::Read<net::Leave>(g_sent).has_value(),
      "net::Read<net::Leave>(g_sent).has_value()");
  // The time attack's are only stored.
  calls::SetState(4111);
  Tick();
  CHECK_EQ(LoadU32(0x826C6AA8), 4111u,
      "LoadU32(0x826C6AA8), 4111u");
}

// The match type and flags, the own record in the user table, and what the
// result screens still read once the match is over.
TEST(session_ranked) {
  LeaveSession();
  Tick({net::OwnRecord{{12, 7000, 4, 10}}});
  CHECK_EQ(LoadU32(0x826C77BC), 7000u, "points");
  CHECK_EQ(LoadU32(0x826C77CC), 10u, "battles");
  CHECK_EQ(LoadU32(0x826C77DC), 4u, "wins");
  CHECK_EQ(LoadU32(0x82816120), 12u, "rank");
  CHECK_EQ(LoadU32(0x82816124), 700u, "average");

  guest::StoreU32(0x826C6E14, 0);  // as the battle menu sets it
  guest::StoreU32(0x826C727C, 2);
  guest::StoreU32(0x826C7280, 1);
  guest::StoreU32(0x826C7284, 2);
  guest::StoreU32(0x826C728C, 1);
  calls::SetState(8);
  const auto search = net::Read<net::Search>(g_sent);
  CHECK(search && search->ranked == 1 && search->level == net::Level::kClose,
        "a ranked search, by level");
  CHECK_EQ(LoadU32(0x826C6E14), 0u, "still ranked");
  CHECK_EQ(LoadU32(0x826C7870), 0x3Eu, "a ranked session's flags");

  calls::SetState(5);
  const auto create = net::Read<net::CreateMatch>(g_sent);
  CHECK(create && create->rules.ranked == 1 && create->host.record.points == 7000,
        "a ranked match made");
  CHECK_EQ(LoadU32(0x826C7870), 0x3Fu, "the host's flags");
  Tick({net::MatchCreated{78}, net::OpponentJoined{Named(8, "Guest")}, net::Car{}, net::Ready{1},
        net::RaceSetup{9, 3, 1}});
  Tick({net::RoundStart{9, 0, 5}, net::RoundResult{9, 0, net::Winner::kHost, 0, 1, 1, 0},
        net::RankedResult{9, net::Winner::kHost, 0, {400, 0}},
        net::OwnRecord{{11, 7400, 5, 11}}});
  CHECK(!InSession() && IsRanked() && WhatWentWrong() == Trouble::kNone, "over, without trouble");
  CHECK(RankedOutcome() && RankedOutcome()->points[0] == 400, "the outcome");
  CHECK_EQ(LoadU32(0x826C7878), 0u, "no error text");
  CHECK_EQ(LoadU32(0x826C77BC), 7400u, "points after it");
  const uint32_t peer = LoadU32(0x826C730C);
  CHECK_EQ(LoadU32(0x826C7310), peer + 384, "the opponent is still there to read");
  CHECK_EQ(LoadU32(peer + 332), 5000u, "with their points");
  CHECK_EQ(LoadU32(0x826C6E14), 0u, "still a ranked match's results");
  LeaveSession();
  CHECK(!RankedOutcome() && !IsRanked(), "gone");
  CHECK_EQ(LoadU32(0x826C7310), LoadU32(0x826C730C), "the opponent too");

  HostStart({});
  CHECK_EQ(LoadU32(0x826C6E14), 1u, "a player match");
  CHECK_EQ(LoadU32(0x826C7870), 0x2Fu, "a player match's flags");
  LeaveSession();
  Tick();
}
