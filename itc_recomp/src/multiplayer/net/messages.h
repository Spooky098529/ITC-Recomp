// Every message between a game and the server (docs/networking.md). Both
// ends build from this file; change kProtocolVersion (handshake.h) with it.
//
// A message is its Type byte, then its fields in the order Fields lists
// them. Reading checks lengths, enums and ranges, and that floats are
// finite: a message that fails is dropped whole. What only the server can
// judge (whose turn it is, whether a car could have moved that far) it checks
// itself.

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "multiplayer/net/bytes.h"
#include "multiplayer/net/crypto.h"

namespace multiplayer::net {

constexpr size_t kMostNameBytes = 15;  // the game's own limit
constexpr size_t kCarBytes = 1884;     // the car as the original sent it, big-endian
constexpr size_t kMostListings = 10;   // what the game asks a search for
constexpr size_t kMostBoardRows = 100;  // what its leaderboard asks for
constexpr uint8_t kCourses = 6;        // 0 to 5
constexpr uint8_t kAnyCourse = 6;      // random when hosting, any when searching
constexpr uint8_t kMostWinsNeeded = 3;
constexpr uint32_t kFullSp = 18000;
constexpr uint32_t kUpdatesPerSecond = 30;

enum class Type : uint8_t {
  // To the server.
  kLogin = 1,
  kPing = 2,
  kCreateMatch = 3,
  kChangeRules = 4,
  kSearch = 5,
  kJoin = 6,
  kLeave = 7,
  kCar = 8,           // both ways
  kReady = 9,         // both ways
  kStart = 10,
  kLoaded = 11,
  kCarUpdate = 12,    // both ways, unreliable
  kRoundReport = 13,
  kBackToLobby = 14,
  kReadBoard = 15,
  // To the game.
  kLoginAnswer = 64,
  kPong = 65,
  kMatchCreated = 66,
  kListings = 67,
  kJoinAnswer = 68,
  kOpponentJoined = 69,
  kOpponentLeft = 70,
  kRules = 71,
  kRaceSetup = 72,
  kRoundStart = 73,
  kRoundResult = 74,
  kHit = 75,          // step 2 of the hits' plan: not sent yet
  kOwnRecord = 76,
  kBoard = 77,
  kRankedResult = 78,
};

// --- Parts ---

struct Rules {
  uint8_t course = kAnyCourse;
  uint8_t wins_needed = 1;  // 1 to 3: at most 2 x this + 3 rounds
  uint8_t other_cars = 0;   // the original's value: hosting always gives 0
  uint8_t ranked = 0;       // a match stays what it was made as: ChangeRules can't change it
  bool operator==(const Rules&) const = default;
  template <class A>
  void Fields(A& a) {
    a.Number(course, 0, kAnyCourse);
    a.Number(wins_needed, 1, kMostWinsNeeded);
    a.Number(other_cars, 0, 1);
    a.Number(ranked, 0, 1);
  }
};

// A player's ranked matches, always the server's word.
struct Record {
  uint32_t rank = 0;  // from 1; 0: not on the board
  uint32_t points = 0;
  uint32_t wins = 0;
  uint32_t battles = 0;
  bool operator==(const Record&) const = default;
  template <class A>
  void Fields(A& a) {
    a.Number(rank);
    a.Number(points);
    a.Number(wins);
    a.Number(battles);
  }
};

// A player as others see them. Only `region` is the player's own word: the
// server fills in the rest, whatever was sent.
struct Player {
  uint64_t id = 0;
  std::string name;
  uint8_t region = 0;  // the flag beside the name; 0: a globe
  Record record{};
  bool operator==(const Player&) const = default;
  template <class A>
  void Fields(A& a) {
    a.Number(id);
    a.Name(name);
    a.Number(region);
    a.Part(record);
  }
};

struct Listing {
  uint64_t match = 0;
  Player host;
  Rules rules;
  bool operator==(const Listing&) const = default;
  template <class A>
  void Fields(A& a) {
    a.Number(match);
    a.Part(host);
    a.Part(rules);
  }
};

// --- Logging in, and the clock ---

// The first message. `signature`: LoginText(the handshake's transcript).
struct Login {
  static constexpr Type kType = Type::kLogin;
  Key public_key{};
  Signature signature{};
  std::string name;
  template <class A>
  void Fields(A& a) {
    a.Array(public_key);
    a.Array(signature);
    a.Name(name);
  }
};
inline Bytes LoginText(const Hash& transcript) {
  constexpr char kUse[] = "itc log in 1";
  Bytes text(kUse, kUse + sizeof kUse - 1);
  text.insert(text.end(), transcript.begin(), transcript.end());
  return text;
}

enum class LoginResult : uint8_t { kOk = 0, kBadName = 1, kNameTaken = 2, kElsewhere = 3 };
struct LoginAnswer {  // kElsewhere also comes later: the same key logged in again
  static constexpr Type kType = Type::kLoginAnswer;
  LoginResult result = LoginResult::kOk;
  uint64_t player = 0;
  template <class A>
  void Fields(A& a) {
    a.Enum(result, LoginResult::kElsewhere);
    a.Number(player);
  }
};

// Unreliable, both. Once a second, and four times a second in a race.
struct Ping {
  static constexpr Type kType = Type::kPing;
  uint64_t sent = 0;  // the game's clock, given back as it is
  template <class A>
  void Fields(A& a) {
    a.Number(sent);
  }
};
struct Pong {
  static constexpr Type kType = Type::kPong;
  uint64_t sent = 0;
  uint64_t server_time = 0;  // microseconds
  template <class A>
  void Fields(A& a) {
    a.Number(sent);
    a.Number(server_time);
  }
};

// --- Matches ---

struct CreateMatch {
  static constexpr Type kType = Type::kCreateMatch;
  Player host;  // its id is ignored
  Rules rules;
  template <class A>
  void Fields(A& a) {
    a.Part(host);
    a.Part(rules);
  }
};
struct MatchCreated {
  static constexpr Type kType = Type::kMatchCreated;
  uint64_t match = 0;  // 0: refused
  template <class A>
  void Fields(A& a) {
    a.Number(match);
  }
};
// The host's, in the lobby. The guest gets RulesChanged, and is no longer ready.
struct ChangeRules {
  static constexpr Type kType = Type::kChangeRules;
  Rules rules;
  template <class A>
  void Fields(A& a) {
    a.Part(rules);
  }
};
struct RulesChanged {
  static constexpr Type kType = Type::kRules;
  Rules rules;
  template <class A>
  void Fields(A& a) {
    a.Part(rules);
  }
};

// Exact values, or any: kAnyCourse, 0 wins, 2 other cars. A search for a
// course doesn't find a host set to kAnyCourse. Longest waiting first. Ranked
// and player matches never find each other.
enum class Level : uint8_t {  // the host's average points a battle, against the searcher's
  kAny = 0,
  kClose = 1,   // within a fifth
  kHigher = 2,  // at least the same
  kLower = 3,   // at most the same
};
struct Search {
  static constexpr Type kType = Type::kSearch;
  uint32_t request = 0;  // given back, so an old answer isn't taken for a new one
  uint8_t course = kAnyCourse;
  uint8_t wins_needed = 0;
  uint8_t other_cars = 2;
  uint8_t ranked = 0;
  Level level = Level::kAny;  // ranked only
  template <class A>
  void Fields(A& a) {
    a.Number(request);
    a.Number(course, 0, kAnyCourse);
    a.Number(wins_needed, 0, kMostWinsNeeded);
    a.Number(other_cars, 0, 2);
    a.Number(ranked, 0, 1);
    a.Enum(level, Level::kLower);
  }
};
struct Listings {
  static constexpr Type kType = Type::kListings;
  uint32_t request = 0;
  std::vector<Listing> matches;
  template <class A>
  void Fields(A& a) {
    a.Number(request);
    a.List(matches, kMostListings);
  }
};

struct Join {
  static constexpr Type kType = Type::kJoin;
  uint64_t match = 0;
  Player guest;  // its id is ignored
  template <class A>
  void Fields(A& a) {
    a.Number(match);
    a.Part(guest);
  }
};
enum class JoinResult : uint8_t { kOk = 0, kFull = 1, kGone = 2 };  // the original's codes
struct JoinAnswer {
  static constexpr Type kType = Type::kJoinAnswer;
  JoinResult result = JoinResult::kOk;
  Listing match;  // zeros unless kOk
  template <class A>
  void Fields(A& a) {
    a.Enum(result, JoinResult::kGone);
    if (result == JoinResult::kOk) {
      a.Part(match);
    }
  }
};
struct OpponentJoined {  // to the host
  static constexpr Type kType = Type::kOpponentJoined;
  Player guest;
  template <class A>
  void Fields(A& a) {
    a.Part(guest);
  }
};
struct Leave {  // the host's ends the match; also cancels a race
  static constexpr Type kType = Type::kLeave;
  template <class A>
  void Fields(A&) {}
};
enum class LeftWhy : uint8_t { kLeft = 0, kLost = 1, kServer = 2 };
struct OpponentLeft {  // to a guest: the match is over
  static constexpr Type kType = Type::kOpponentLeft;
  LeftWhy why = LeftWhy::kLeft;
  template <class A>
  void Fields(A& a) {
    a.Enum(why, LeftWhy::kServer);
  }
};

// --- The lobby ---

// The server keeps the last and gives it to whoever joins; a new one makes
// the guest not ready. The receiver checks the car itself before using it.
struct Car {
  static constexpr Type kType = Type::kCar;
  std::array<uint8_t, kCarBytes> bytes{};
  template <class A>
  void Fields(A& a) {
    a.Array(bytes);
  }
};
struct Ready {  // the guest's, passed on to the host
  static constexpr Type kType = Type::kReady;
  uint8_t ready = 0;
  template <class A>
  void Fields(A& a) {
    a.Number(ready, 0, 1);
  }
};
struct Start {  // the host's: taken with a ready guest and both cars
  static constexpr Type kType = Type::kStart;
  template <class A>
  void Fields(A&) {}
};

// --- The race. Racer 0 is the host's car, racer 1 the guest's, on both sides. ---

struct RaceSetup {  // to both: go and load
  static constexpr Type kType = Type::kRaceSetup;
  uint32_t race = 0;      // numbers this race: later messages carry it
  uint8_t course = 0;     // drawn by the server when the rules say random
  uint8_t wins_needed = 1;
  template <class A>
  void Fields(A& a) {
    a.Number(race);
    a.Number(course, 0, kCourses - 1);
    a.Number(wins_needed, 1, kMostWinsNeeded);
  }
};
struct Loaded {  // standing at the start of the round, ready to count down
  static constexpr Type kType = Type::kLoaded;
  uint32_t race = 0;
  uint8_t round = 0;
  template <class A>
  void Fields(A& a) {
    a.Number(race);
    a.Number(round);
  }
};
// When both have loaded: the countdown starts at `at`, the server's clock.
struct RoundStart {
  static constexpr Type kType = Type::kRoundStart;
  uint32_t race = 0;
  uint8_t round = 0;
  uint64_t at = 0;
  template <class A>
  void Fields(A& a) {
    a.Number(race);
    a.Number(round);
    a.Number(at);
  }
};

// Unreliable, kUpdatesPerSecond in real time. World space, meters and
// seconds, as the car's rigid body has them.
struct CarUpdate {
  static constexpr Type kType = Type::kCarUpdate;
  uint32_t race = 0;
  uint8_t round = 0;
  uint32_t number = 0;       // of the round: an older one than the last is dropped
  uint64_t at = 0;           // the server's clock
  // The game's CarInput, big-endian, then byte 18 the gear (0x40 + it, 0 for
  // not said) and byte 19 nitrous (bit 0).
  std::array<uint8_t, 20> input{};
  uint32_t sp = 0;
  std::array<float, 3> position{};     // of the body's center of mass
  std::array<float, 4> orientation{};  // a quaternion, as the body's
  std::array<float, 3> velocity{};
  std::array<float, 3> spin{};         // radians a second
  template <class A>
  void Fields(A& a) {
    a.Number(race);
    a.Number(round);
    a.Number(number);
    a.Number(at);
    a.Array(input);
    a.Number(sp, 0, kFullSp);
    a.Floats(position);
    a.Floats(orientation);
    a.Floats(velocity);
    a.Floats(spin);
  }
};

enum class Winner : uint8_t { kHost = 0, kGuest = 1, kDraw = 2 };
// A round's end as one side saw it. The server settles it when both are in,
// or soon after the first: a car whose owner says it has no SP lost.
struct RoundReport {
  static constexpr Type kType = Type::kRoundReport;
  uint32_t race = 0;
  uint8_t round = 0;
  Winner winner = Winner::kDraw;
  uint32_t own_sp = 0;
  uint32_t route_position = 0;  // where the next round starts, as the game packs it
  template <class A>
  void Fields(A& a) {
    a.Number(race);
    a.Number(round);
    a.Enum(winner, Winner::kDraw);
    a.Number(own_sp, 0, kFullSp);
    a.Number(route_position);
  }
};
struct RoundResult {
  static constexpr Type kType = Type::kRoundResult;
  uint32_t race = 0;
  uint8_t round = 0;
  Winner winner = Winner::kDraw;
  uint32_t route_position = 0;
  uint8_t race_over = 0;
  uint8_t host_wins = 0;
  uint8_t guest_wins = 0;
  template <class A>
  void Fields(A& a) {
    a.Number(race);
    a.Number(round);
    a.Enum(winner, Winner::kDraw);
    a.Number(route_position);
    a.Number(race_over, 0, 1);
    a.Number(host_wins);
    a.Number(guest_wins);
  }
};
// From the results screen, for a rematch in the same match.
struct BackToLobby {
  static constexpr Type kType = Type::kBackToLobby;
  template <class A>
  void Fields(A&) {}
};

// --- Ranked matches and their leaderboard ---

// To a player: after logging in, and whenever a ranked match changed it.
struct OwnRecord {
  static constexpr Type kType = Type::kOwnRecord;
  Record record;
  template <class A>
  void Fields(A& a) {
    a.Part(record);
  }
};

// To both once a ranked race is over, after its last RoundResult: the match
// is over with it (no rematch, and no OpponentLeft follows). When one left or
// was lost after the race's first RoundStart, only the other gets it, before
// OpponentLeft: they won. Not sent when nobody is to blame (the server
// stopping, or neither loaded). Each gets OwnRecord too.
struct RankedResult {
  static constexpr Type kType = Type::kRankedResult;
  uint32_t race = 0;
  Winner winner = Winner::kDraw;
  uint8_t forfeit = 0;  // the loser left
  std::array<uint32_t, 2> points{};  // earned, by racer
  template <class A>
  void Fields(A& a) {
    a.Number(race);
    a.Enum(winner, Winner::kDraw);
    a.Number(forfeit, 0, 1);
    a.Number(points[0]);
    a.Number(points[1]);
  }
};

struct ReadBoard {
  static constexpr Type kType = Type::kReadBoard;
  uint32_t request = 0;  // given back
  uint32_t first = 1;    // the first rank wanted
  uint8_t count = uint8_t(kMostBoardRows);
  template <class A>
  void Fields(A& a) {
    a.Number(request);
    a.Number(first, 1);
    a.Number(count, 1, kMostBoardRows);
  }
};
struct Board {
  static constexpr Type kType = Type::kBoard;
  uint32_t request = 0;
  uint32_t total = 0;         // players on the board
  std::vector<Player> rows;   // by rank, from the one asked for; fewer at the end
  template <class A>
  void Fields(A& a) {
    a.Number(request);
    a.Number(total);
    a.List(rows, kMostBoardRows);
  }
};

// A hit between the cars, as the server decided it. `number` counts from 1.
struct Hit {
  static constexpr Type kType = Type::kHit;
  uint32_t race = 0;
  uint8_t round = 0;
  uint32_t number = 0;
  uint64_t at = 0;
  struct Side {
    std::array<float, 3> velocity_change{};
    std::array<float, 3> spin_change{};
    uint32_t sp_lost = 0;
    template <class A>
    void Fields(A& a) {
      a.Floats(velocity_change);
      a.Floats(spin_change);
      a.Number(sp_lost, 0, kFullSp);
    }
  };
  std::array<Side, 2> racers{};
  template <class A>
  void Fields(A& a) {
    a.Number(race);
    a.Number(round);
    a.Number(number);
    a.Number(at);
    a.Part(racers[0]);
    a.Part(racers[1]);
  }
};

// --- Writing and reading ---

// 1 to kMostNameBytes printable ASCII characters, no space at either end.
inline bool GoodName(std::string_view name) {
  if (name.empty() || name.size() > kMostNameBytes || name.front() == ' ' || name.back() == ' ') {
    return false;
  }
  for (const char c : name) {
    if (c < ' ' || c > '~') {
      return false;
    }
  }
  return true;
}

class MessageWriter {
 public:
  template <class T>
  void Number(T& v, uint64_t = 0, uint64_t = 0) {
    if constexpr (sizeof(T) == 1) {
      out.U8(uint8_t(v));
    } else if constexpr (sizeof(T) == 2) {
      out.U16(uint16_t(v));
    } else if constexpr (sizeof(T) == 4) {
      out.U32(uint32_t(v));
    } else {
      out.U64(uint64_t(v));
    }
  }
  template <class T>
  void Enum(T& v, T) {
    out.U8(uint8_t(v));
  }
  void Name(std::string& v) { out.Text(v); }
  template <size_t N>
  void Array(std::array<uint8_t, N>& v) {
    out.Raw(v);
  }
  template <size_t N>
  void Floats(std::array<float, N>& v) {
    for (const float f : v) {
      out.F32(f);
    }
  }
  template <class T>
  void Part(T& v) {
    v.Fields(*this);
  }
  template <class T>
  void List(std::vector<T>& v, size_t most) {
    const size_t count = std::min(v.size(), most);
    out.U8(uint8_t(count));
    for (size_t i = 0; i < count; i++) {
      v[i].Fields(*this);
    }
  }
  Writer out;
};

class MessageReader {
 public:
  explicit MessageReader(ByteView bytes) : in(bytes) {}
  template <class T>
  void Number(T& v, uint64_t least = 0, uint64_t most = UINT64_MAX) {
    uint64_t read;
    if constexpr (sizeof(T) == 1) {
      read = in.U8();
    } else if constexpr (sizeof(T) == 2) {
      read = in.U16();
    } else if constexpr (sizeof(T) == 4) {
      read = in.U32();
    } else {
      read = in.U64();
    }
    good = good && read >= least && read <= most;
    v = T(read);
  }
  template <class T>
  void Enum(T& v, T last) {
    const uint8_t read = in.U8();
    good = good && read <= uint8_t(last);
    v = T(read);
  }
  void Name(std::string& v) {
    v = in.Text(kMostNameBytes);
    good = good && GoodName(v);
  }
  template <size_t N>
  void Array(std::array<uint8_t, N>& v) {
    in.Raw(v);
  }
  template <size_t N>
  void Floats(std::array<float, N>& v) {
    for (float& f : v) {
      f = in.F32();
      good = good && std::isfinite(f);
    }
  }
  template <class T>
  void Part(T& v) {
    v.Fields(*this);
  }
  template <class T>
  void List(std::vector<T>& v, size_t most) {
    const size_t count = in.U8();
    good = good && count <= most;
    v.clear();
    for (size_t i = 0; good && in.ok() && i < count; i++) {
      v.emplace_back().Fields(*this);
    }
  }
  Reader in;
  bool good = true;
};

template <class M>
Bytes Write(M message) {
  MessageWriter writer;
  writer.out.U8(uint8_t(M::kType));
  message.Fields(writer);
  return writer.out.Take();
}

inline std::optional<Type> TypeOf(ByteView message) {
  return message.empty() ? std::nullopt : std::optional(Type(message[0]));
}

// nullopt unless it's a whole, valid M.
template <class M>
std::optional<M> Read(ByteView message) {
  if (TypeOf(message) != M::kType) {
    return std::nullopt;
  }
  MessageReader reader(message.subspan(1));
  M read;
  read.Fields(reader);
  if (!reader.good || !reader.in.done()) {
    return std::nullopt;
  }
  return read;
}

}  // namespace multiplayer::net
