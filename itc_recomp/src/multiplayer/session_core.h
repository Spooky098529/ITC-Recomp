// The battle's session without the game: what the player asked for, what the
// server answered, and which of the original's states that is. session.cpp
// feeds it client.h's events and writes what changed to the game's own
// globals; server/tests/session_test.cpp drives it alone.

#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "multiplayer/client.h"
#include "multiplayer/session.h"

namespace multiplayer {

// The original's state word (0x826C6AA8), those this keeps
// (docs/networking/transport.md). Others are the time attack's.
namespace state_word {
constexpr uint32_t kNone = 3;
constexpr uint32_t kHosting = 5;
constexpr uint32_t kSearching = 8;
constexpr uint32_t kSearchingAny = 9;
constexpr uint32_t kJoining = 0xA;
constexpr uint32_t kLobby = 0x1000;
constexpr uint32_t kStarting = 0x1006;  // held until SendLoaded
constexpr uint32_t kRacing = 0x1007;
constexpr uint32_t kRaceOver = 0x1008;
constexpr uint32_t kStatsWritten = 0x100A;
constexpr uint32_t kBackInLobby = 0x100B;
constexpr uint32_t kLeaving = 0x100C;
}  // namespace state_word

class SessionCore {
 public:
  using CarData = std::array<uint8_t, net::kCarBytes>;
  static constexpr net::Micros kAnswerTime = 10'000'000;  // the original's
  static constexpr size_t kMostRounds = 2 * net::kMostWinsNeeded + 3;
  static constexpr size_t kMostUpdates = 64;  // about 2 s of them

  struct Outside {
    std::function<bool(const net::Bytes&, bool reliable)> send;
    std::function<std::optional<CarData>()> own_car;
    std::function<bool(const CarData&)> take_car;  // false: it can't be used
    std::function<void()> forget_car;
    std::function<void(const std::string&)> log;
  };
  explicit SessionCore(Outside outside) : outside_(std::move(outside)) {}

  // What the game's globals no longer say: Changes gives and clears it.
  enum Change : uint32_t {
    kWord = 1,
    kSearch = 2,     // busy, done or failed, and the results
    kStarted = 4,    // hosting or joining began: the last session's words go
    kOpponent = 8,
    kReady = 16,
    kRules = 32,
    kError = 64,     // Ended: the error text
    kRace = 128,     // RaceSetup came
    kOwnRecord = 256,
  };
  uint32_t Changes() { return std::exchange(changes_, 0u); }

  // Once a tick, the events first. `now` is this PC's clock.
  void Tick(Online online, net::Micros now);
  void Take(const Event& event);

  void SearchStart(net::Search search);
  void HostStart(const net::Player& own, const net::Rules& rules);
  void JoinStart(const net::Player& own, uint64_t match);
  void ChangeRules(net::Rules rules);  // its `ranked` is ignored
  void SendOwnCar();
  void SetReady(bool ready);
  void StartRace();
  void Leave();
  void SendLoaded(uint8_t round);
  void SendCarUpdate(net::CarUpdate update);
  std::optional<net::CarUpdate> NextOpponentUpdate(uint8_t round);
  void SendRoundReport(uint8_t round, net::Winner winner, uint32_t own_sp,
                       uint32_t route_position, net::Micros server_now);
  void BackToLobby();
  void BoardStart(uint32_t first, uint32_t count);
  // The state word set by code of the game's that isn't the session's.
  void SetWord(uint32_t word);

  uint32_t word() const { return word_; }
  Progress search_progress() const { return search_progress_; }
  const std::vector<net::Listing>& results() const { return results_; }
  Progress join_progress() const { return join_progress_; }
  Trouble trouble() const { return trouble_; }
  bool in_session() const { return in_session_; }
  bool ended() const { return ended_; }  // by itself, and not left yet
  bool host() const { return host_; }
  bool opponent_here() const { return in_session_ && opponent_here_; }
  bool ready() const { return ready_; }
  bool opponents_car() const { return opponents_car_; }
  const net::Player& opponent() const { return opponent_; }
  const net::Rules& rules() const { return rules_; }
  uint64_t match() const { return match_; }
  const net::RaceSetup& setup() const { return setup_; }
  bool race_over() const { return race_over_; }
  // This session, until Leave.
  bool ranked() const {
    return (in_session_ || ended_ || wait_ != Wait::kNothing) && rules_.ranked != 0;
  }
  const net::Record& own_record() const { return own_record_; }
  const std::optional<net::RankedResult>& ranked_result() const { return ranked_result_; }
  Progress board_progress() const { return board_progress_; }
  const net::Board& board() const { return board_; }
  std::optional<net::Micros> StartOf(uint8_t round) const;
  std::optional<net::RoundResult> ResultOf(uint8_t round) const;

 private:
  enum class Wait : uint8_t { kNothing, kHosting, kJoining };

  void On(const net::MatchCreated& created);
  void On(const net::Listings& listings);
  void On(const net::JoinAnswer& answer);
  void On(const net::OpponentJoined& joined);
  void On(const net::OpponentLeft& left);
  void On(const net::RulesChanged& changed);
  void On(const net::Car& car);
  void On(const net::Ready& ready);
  void On(const net::RaceSetup& setup);
  void On(const net::RoundStart& start);
  void On(const net::CarUpdate& update);
  void On(const net::RoundResult& result);
  void On(const net::Hit&) {}  // step 2 of the hits' plan
  void On(const net::OwnRecord& own);
  void On(const net::RankedResult& result);
  void On(const net::Board& board);

  template <class M>
  bool Send(const M& message);
  void Log(const std::string& text) const { outside_.log(text); }
  void Begin(Wait wait);
  void TrySend();
  void FailSearch(Trouble why);
  void FailJoin(Trouble why);
  void FailBoard(Trouble why);
  void EnterLobby();
  void End(Trouble why);
  void SetOpponent(const net::Player& player);
  void ForgetOpponent();
  void ClearReady();
  void ClearRace();
  void SetReadyWord(bool ready);
  bool InRace(uint32_t race, uint8_t round) const;

  Outside outside_;
  uint32_t changes_ = 0;
  uint32_t word_ = 0;
  Online online_ = Online::kOff;
  net::Micros now_ = 0;
  Trouble trouble_ = Trouble::kNone;

  Progress search_progress_ = Progress::kNone;
  net::Search search_;
  bool search_sent_ = false;
  net::Micros search_since_ = 0;
  std::vector<net::Listing> results_;

  net::Record own_record_;  // kept offline too
  Progress board_progress_ = Progress::kNone;
  net::ReadBoard board_asked_;
  bool board_sent_ = false;
  net::Micros board_since_ = 0;
  net::Board board_;

  Progress join_progress_ = Progress::kNone;
  Wait wait_ = Wait::kNothing;
  bool wait_sent_ = false;
  net::Micros wait_since_ = 0;
  net::Player own_;

  bool in_session_ = false;
  bool ended_ = false;
  bool host_ = false;
  uint64_t match_ = 0;
  net::Rules rules_;
  net::Player opponent_;
  bool opponent_here_ = false;
  bool opponents_car_ = false;
  bool ready_ = false;  // the guest is
  std::optional<net::Micros> start_asked_;
  // Rules changed after a Start: when it did start the race, the server never
  // took them, and they're sent again back in the lobby.
  bool start_sent_ = false;
  bool rules_crossed_start_ = false;
  std::optional<CarData> sent_car_;  // on this connection: the server keeps it

  net::RaceSetup setup_;  // race 0: none
  uint8_t round_ = 0;     // being loaded or raced
  bool race_over_ = false;
  bool loaded_sent_ = false;  // this round's
  bool report_sent_ = false;
  uint32_t updates_sent_ = 0;
  uint32_t last_update_ = 0;
  std::array<std::optional<net::Micros>, kMostRounds> starts_;
  std::array<std::optional<net::RoundResult>, kMostRounds> results_of_;
  std::deque<net::CarUpdate> updates_;
  std::optional<net::RankedResult> ranked_result_;
  bool refusal_logged_ = false;  // once a race
};

}  // namespace multiplayer
