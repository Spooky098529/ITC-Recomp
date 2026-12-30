// A player without the game, for testing the server and a real game alone on
// one PC: it logs in, hosts or joins, sends a car, readies or starts, loads,
// drives, reports the rounds, comes back for a rematch and leaves. No sockets
// and no clock of its own: main.cpp or a test passes packets and times in.

#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "multiplayer/net/bad_network.h"
#include "multiplayer/net/clock.h"
#include "multiplayer/net/crypto.h"
#include "multiplayer/net/handshake.h"
#include "multiplayer/net/link.h"
#include "multiplayer/net/messages.h"
#include "multiplayer/net/ranking.h"

namespace fake_player {

namespace net = multiplayer::net;
using net::Micros;
constexpr Micros kSecond = 1'000'000;

enum class Stage : uint8_t {
  kConnecting,
  kLoggingIn,
  kWaiting,   // hosting without a guest, or searching
  kLobby,
  kLoading,   // until the round's start is known
  kRacing,    // from then until the report
  kReported,  // until the round's result
  kResults,   // the race is over
  kLeaving,
  kDone,
};
const char* NameOf(Stage stage);

// Who a round is meant to be won by. Each player only decides its own SP.
enum class Plan : uint8_t { kHost, kGuest, kDraw, kMe, kOpponent };

enum class Driving : uint8_t {
  kMirror,    // the opponent's own updates, a little later and to the side
  kStraight,  // a made-up straight line from the map's origin
  kStill,     // where it first saw the opponent
  kPlay,      // a recorded drive
};

// A drive as recorded: each update's `at` is since the round's start.
struct Drive {
  uint8_t course = 0;
  std::vector<net::CarUpdate> updates;

  static std::optional<Drive> Load(const std::filesystem::path& file);
  bool Save(const std::filesystem::path& file) const;
};

// A place in the match at which to do something: this long into the stage.
struct Point {
  Stage stage = Stage::kDone;  // kDone: never
  Micros after = 0;
};

struct Options {
  bool host = false;
  std::string name;
  std::string opponent;  // join only this host; empty for any
  net::Rules rules;      // hosting
  net::Search search;    // joining; `request` is ignored
  int races = 1;         // then it leaves; 0: goes on. Ranked ones have no
                         // rematch: each is a match of its own.
  bool no_match = false;  // only logs in (for `board`)
  size_t board = 0;      // reads this many of the leaderboard before logging out
  bool stay = false;     // an opponent who leaves is no trouble: waits for another

  std::optional<net::Car> car;  // without one the opponent's own is sent back
  std::filesystem::path save_car;  // the opponent's

  std::vector<Plan> winners{Plan::kOpponent};  // a round each, again from the first
  bool sure_winners = false;  // the opponent has the same plan: other results are trouble
  Micros round_length = 60 * kSecond;
  double sp_left = 0.4;       // of the full SP, when it wins a round
  uint32_t route_position = 0;  // reported after a round it won

  Driving driving = Driving::kMirror;
  Drive play;
  std::filesystem::path record;  // the opponent's drive
  Micros mirror_delay = kSecond / 4;
  float mirror_side = 4;  // meters

  Micros lobby_time = kSecond / 2;    // before Ready or Start
  Micros loading_time = kSecond;
  Micros results_time = kSecond;      // before the next round, or the lobby

  Point leave;    // says so
  Point silent;   // stops sending and receiving...
  Micros silent_for = 0;  // ...for this long; 0 for good
  int at_round = 0;       // the round for the two above
  bool opponent_leaves = false;  // expected: anything else is trouble

  // With nothing new; 0 for no limit. The server gives a slow loader 90 s.
  Micros patience = 120 * kSecond;
  net::BadNetworkSettings network;  // both ways
  uint32_t seed = 1;
};

struct Counts {
  int races = 0;
  int rounds = 0;
  int wins = 0;
  uint64_t updates_sent = 0;
  uint64_t updates_received = 0;
  uint64_t updates_missed = 0;  // numbers never seen
  uint64_t updates_late = 0;    // of an earlier round, or out of order
  Micros age_total = 0;         // of the received: the server's clock less `at`
  Micros age_most = 0;
  std::array<uint64_t, 500> ages{};  // how many of each millisecond; the last: and more
  int ranked = 0;                 // matches the server counted for us
  uint64_t points = 0;            // and what they earned
};

class Player {
 public:
  using SendPacket = std::function<void(net::ByteView)>;
  using Log = std::function<void(const std::string&)>;

  Player(Options options, const net::Identity& identity, SendPacket send, Log log);

  void Receive(net::ByteView packet, Micros now);
  void Tick(Micros now);  // often: 100 times a second or more
  void Leave(Micros now);  // early, on purpose

  Stage stage() const { return stage_; }
  bool done() const { return stage_ == Stage::kDone; }
  // What went wrong; empty when nothing did.
  const std::string& trouble() const { return trouble_; }
  const Counts& counts() const { return counts_; }
  // As the server last said it; nullopt before it did.
  const std::optional<net::Record>& record() const { return record_; }
  // With Options::board, once done.
  const std::vector<net::Player>& board() const { return board_; }
  Micros round_trip() const { return link_ ? link_->round_trip() : 0; }

 private:
  struct Pose {
    std::array<float, 3> position{};
    std::array<float, 4> orientation{0, 0, 0, 1};  // x, y, z, w
    std::array<float, 3> velocity{};
    std::array<float, 3> spin{};
    std::array<uint8_t, 20> input{};
  };

  void Say(const std::string& text) { log_(text); }
  void Fail(const std::string& why);
  void Enter(Stage stage);
  bool At(const Point& point) const;
  int racer() const { return options_.host ? 0 : 1; }
  template <class M>
  void Send(const M& message, bool reliable = true);

  void TakePacket(net::ByteView packet);
  void TakeMessage(net::ByteView message);
  template <class M, class F>
  void On(net::ByteView message, F take);
  void OnListings(const net::Listings& listings);
  void OnOpponentLeft(net::LeftWhy why);
  void OnCar(const net::Car& car);
  void OnRoundStart(const net::RoundStart& start);
  void OnUpdate(const net::CarUpdate& update);
  void OnResult(const net::RoundResult& result);
  void OnRecord(const net::Record& record);
  void OnRankedResult(const net::RankedResult& result);
  void OnBoard(const net::Board& board);

  void Finish();       // leaves the match, then LeavingTick logs out
  void LeavingTick();
  bool Counted() const;  // the record is what the last match made it
  void Expect(uint32_t battles, uint32_t wins, uint32_t points);
  uint32_t Earned(bool forfeit) const;  // by our own count
  net::Player Self() const;
  void Find();         // creates a match or searches
  void MeetOpponent(const net::Player& opponent);
  void SendCar(const net::Car& car);
  void LobbyTick();
  void RaceTick();
  void SendUpdate(Micros server);
  std::optional<Pose> PoseAt(Micros server);
  std::optional<Pose> Played(Micros server) const;
  Pose Mirrored(Micros server);
  void MoveAside(Pose& pose);
  Plan PlanOf(uint8_t round) const;  // kHost, kGuest or kDraw
  uint32_t SpAt(Micros server) const;
  void SaveRecording();

  Options options_;
  net::Identity identity_;
  SendPacket send_;
  Log log_;
  net::BadNetwork<net::Bytes> out_;
  net::BadNetwork<net::Bytes> in_;

  Stage stage_ = Stage::kConnecting;
  Micros stage_since_ = 0;
  Micros progress_ = 0;  // when something last happened
  Micros now_ = 0;       // as last passed in
  bool started_ = false;
  bool silent_used_ = false;
  Micros silent_until_ = 0;
  std::string trouble_;
  Counts counts_;

  std::optional<net::ClientHandshake> handshake_;
  Micros next_hello_ = 0;
  std::optional<net::Link> link_;
  net::ServerClock clock_;
  Micros next_ping_ = 0;

  // The match.
  Micros next_find_ = 0;
  uint32_t request_ = 0;
  bool asked_ = false;     // a Create or Join waits for its answer
  bool in_match_ = false;  // as the server sees it: a host's lasts between guests
  net::Player opponent_;
  std::optional<net::Car> own_car_;
  std::optional<net::Car> opponent_car_;
  bool opponent_ready_ = false;
  bool said_ready_ = false;
  Micros lobby_changed_ = 0;
  Micros next_start_ = 0;

  // The race.
  uint32_t race_ = 0;
  uint8_t course_ = 0;
  uint8_t wins_needed_ = 1;
  uint8_t round_ = 0;
  bool said_loaded_ = false;
  bool opponent_left_ = false;
  Micros round_at_ = 0;  // the server's clock
  std::array<int, 2> wins_{};
  Micros next_update_ = 0;
  uint32_t number_ = 0;
  std::optional<Micros> zero_since_;  // a car's SP first seen at 0
  uint32_t own_sp_ = 0;
  uint32_t opponent_sp_ = 0;
  std::optional<uint32_t> last_number_;
  std::map<Micros, net::CarUpdate> seen_;  // the opponent's lately, by `at`
  std::optional<net::CarUpdate> first_seen_;
  std::array<float, 2> side_{1, 0};  // across the mirrored car, x and z
  bool made_up_ = false;  // nothing to mirror this round
  Drive recording_;

  // Ranked matches.
  std::optional<net::Record> record_;
  net::Record before_;  // ours at the race's start
  std::optional<net::Record> expected_;  // after the last match; its rank isn't known
  bool began_ = false;       // the race's first RoundStart came: leaving is losing
  bool result_in_ = false;   // its RankedResult came
  bool tally_sure_ = true;   // every round had our report
  net::Tally tally_;
  std::vector<net::Player> board_;
  uint32_t board_asked_ = 0;  // the request waited for; 0 for none
  Micros next_board_ = 0;
  bool board_done_ = false;
  bool logged_out_ = false;
};

}  // namespace fake_player
