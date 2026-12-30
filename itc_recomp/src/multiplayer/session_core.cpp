#include "multiplayer/session_core.h"

#include <algorithm>
#include <cmath>
#include <format>

#include "multiplayer/net/ranking.h"

namespace multiplayer {

using net::Micros;

namespace {

// A race asked for that the server didn't start: asked again no sooner.
constexpr Micros kAskAgain = 2'000'000;

// Records are drawn, and divided: the game's own screens have room for no more.
net::Record Drawable(net::Record record) {
  record.points = std::min(record.points, net::kMostPoints);
  record.wins = std::min(record.wins, net::kMostBattles);
  record.battles = std::min(record.battles, net::kMostBattles);
  return record;
}
net::Player Drawable(net::Player player) {
  player.record = Drawable(player.record);
  return player;
}

Trouble From(net::LeftWhy why) {
  switch (why) {
    case net::LeftWhy::kLeft: return Trouble::kOpponentLeft;
    case net::LeftWhy::kLost: return Trouble::kOpponentLost;
    case net::LeftWhy::kServer: return Trouble::kServer;
  }
  return Trouble::kServer;
}

const char* Text(Trouble why) {
  switch (why) {
    case Trouble::kNone: return "nothing";
    case Trouble::kOffline: return "not connected to the server";
    case Trouble::kNoAnswer: return "no answer from the server";
    case Trouble::kRefused: return "refused by the server";
    case Trouble::kFull: return "the match is full";
    case Trouble::kGone: return "the match is gone";
    case Trouble::kOpponentLeft: return "the opponent left";
    case Trouble::kOpponentLost: return "the opponent's connection was lost";
    case Trouble::kServer: return "ended by the server";
  }
  return "?";
}

template <size_t N>
bool Finite(const std::array<float, N>& values) {
  return std::all_of(values.begin(), values.end(), [](float f) { return std::isfinite(f); });
}

}  // namespace

template <class M>
bool SessionCore::Send(const M& message) {
  return outside_.send(net::Write(message), M::kType != net::Type::kCarUpdate);
}

void SessionCore::SetWord(uint32_t word) {
  word_ = word;
  changes_ |= kWord;
}

// --- Time ---

void SessionCore::Tick(Online online, Micros now) {
  now_ = now;
  online_ = online;
  // The states the original waited in for Live's answers.
  if (word_ == state_word::kLeaving) {
    SetWord(state_word::kNone);
  } else if (word_ == state_word::kRaceOver || word_ == state_word::kStatsWritten) {
    SetWord(state_word::kBackInLobby);
  }
  if (online != Online::kYes) {
    sent_car_.reset();
    if (in_session_) {
      End(Trouble::kOffline);
    }
    // An answer can't come any more, whatever the next connection does.
    if (online != Online::kConnecting || search_sent_) {
      FailSearch(Trouble::kOffline);
    }
    if (online != Online::kConnecting || wait_sent_) {
      FailJoin(Trouble::kOffline);
    }
    if (online != Online::kConnecting || board_sent_) {
      FailBoard(Trouble::kOffline);
    }
    return;
  }
  TrySend();
  if (search_sent_ && now - search_since_ > kAnswerTime) {
    FailSearch(Trouble::kNoAnswer);
  }
  if (wait_sent_ && now - wait_since_ > kAnswerTime) {
    Send(net::Leave{});  // it may still be made, or joined
    FailJoin(Trouble::kNoAnswer);
  }
  if (board_sent_ && now - board_since_ > kAnswerTime) {
    FailBoard(Trouble::kNoAnswer);
  }
}

// What was asked for while still connecting.
void SessionCore::TrySend() {
  if (online_ != Online::kYes) {
    return;
  }
  if (search_progress_ == Progress::kBusy && !search_sent_ && Send(search_)) {
    search_sent_ = true;
    search_since_ = now_;
  }
  if (wait_ != Wait::kNothing && !wait_sent_) {
    SendOwnCar();  // first: the server has it for whoever joins
    wait_sent_ = wait_ == Wait::kHosting ? Send(net::CreateMatch{own_, rules_})
                                         : Send(net::Join{match_, own_});
    wait_since_ = now_;
  }
  if (board_progress_ == Progress::kBusy && !board_sent_ && Send(board_asked_)) {
    board_sent_ = true;
    board_since_ = now_;
  }
}

// --- Searching ---

void SessionCore::SearchStart(net::Search search) {
  if (in_session_ || wait_ != Wait::kNothing) {
    Leave();
  }
  search.request = search_.request + 1;
  search_ = search;
  search_sent_ = false;
  search_progress_ = Progress::kBusy;
  results_.clear();
  ranked_result_.reset();
  trouble_ = Trouble::kNone;
  ended_ = false;
  changes_ |= kSearch | kError;
  SetWord(state_word::kSearching);
  TrySend();
}

void SessionCore::FailSearch(Trouble why) {
  if (search_progress_ != Progress::kBusy) {
    return;
  }
  Log(std::format("session: search failed: {}", Text(why)));
  search_sent_ = false;
  search_progress_ = Progress::kFailed;
  trouble_ = why;
  changes_ |= kSearch;
}

void SessionCore::On(const net::Listings& listings) {
  if (search_progress_ != Progress::kBusy || !search_sent_ ||
      listings.request != search_.request) {
    return;  // an earlier search's
  }
  search_sent_ = false;
  search_progress_ = Progress::kDone;
  results_ = listings.matches;
  for (net::Listing& listing : results_) {
    listing.host = Drawable(listing.host);
  }
  Log(std::format("session: search found {}", results_.size()));
  changes_ |= kSearch;
}

// --- Hosting and joining ---

void SessionCore::Begin(Wait wait) {
  wait_ = wait;
  wait_sent_ = false;
  join_progress_ = Progress::kBusy;
  trouble_ = Trouble::kNone;
  ended_ = false;
  host_ = wait == Wait::kHosting;
  // A search still running isn't wanted any more.
  if (search_progress_ == Progress::kBusy) {
    search_progress_ = Progress::kNone;
    search_sent_ = false;
    changes_ |= kSearch;
  }
  ForgetOpponent();
  ClearRace();
  rules_crossed_start_ = false;
  changes_ |= kStarted | kError;
  SetWord(host_ ? state_word::kHosting : state_word::kJoining);
  TrySend();
}

void SessionCore::HostStart(const net::Player& own, const net::Rules& rules) {
  if (in_session_ || wait_ != Wait::kNothing) {
    Leave();
  }
  own_ = own;
  rules_ = rules;
  match_ = 0;
  changes_ |= kRules;
  Log(std::format("session: hosting{}, course {}, wins {}", rules.ranked ? " a ranked match" : "",
                  rules.course, rules.wins_needed));
  Begin(Wait::kHosting);
}

void SessionCore::JoinStart(const net::Player& own, uint64_t match) {
  if (in_session_ || wait_ != Wait::kNothing) {
    Leave();
  }
  own_ = own;
  match_ = match;
  // The answer has the rules; what the match counts as is shown before it.
  const auto listing = std::find_if(results_.begin(), results_.end(),
                                    [&](const net::Listing& l) { return l.match == match; });
  rules_.ranked = listing != results_.end() ? listing->rules.ranked : 0;
  Log(std::format("session: joining match {:016x}", match));
  Begin(Wait::kJoining);
}

void SessionCore::FailJoin(Trouble why) {
  if (wait_ == Wait::kNothing) {
    return;
  }
  Log(std::format("session: {} failed: {}", host_ ? "hosting" : "joining", Text(why)));
  wait_ = Wait::kNothing;
  wait_sent_ = false;
  join_progress_ = Progress::kFailed;
  trouble_ = why;
  ended_ = true;  // the error text, as the original's refusals set it
  changes_ |= kError;
  SetWord(state_word::kNone);
}

void SessionCore::EnterLobby() {
  wait_ = Wait::kNothing;
  wait_sent_ = false;
  join_progress_ = Progress::kDone;
  in_session_ = true;
  SetWord(state_word::kLobby);
}

void SessionCore::On(const net::MatchCreated& created) {
  if (wait_ != Wait::kHosting || !wait_sent_) {
    // Hosting, left and hosting again at once: the second answer counts.
    if (in_session_ && host_ && created.match != 0) {
      match_ = created.match;
    }
    return;
  }
  if (created.match == 0) {
    FailJoin(Trouble::kRefused);
    return;
  }
  match_ = created.match;
  Log(std::format("session: in the lobby of match {:016x}, as the host", match_));
  EnterLobby();
}

void SessionCore::On(const net::JoinAnswer& answer) {
  if (wait_ != Wait::kJoining || !wait_sent_) {
    return;
  }
  if (answer.result != net::JoinResult::kOk) {
    FailJoin(answer.result == net::JoinResult::kFull ? Trouble::kFull : Trouble::kGone);
    return;
  }
  if (answer.match.match != match_) {
    return;  // one given up on
  }
  rules_ = answer.match.rules;
  changes_ |= kRules;
  Log(std::format("session: in the lobby of match {:016x}, as the guest", match_));
  EnterLobby();
  SetOpponent(answer.match.host);
}

void SessionCore::Leave() {
  if (in_session_ || (wait_ != Wait::kNothing && wait_sent_)) {
    Send(net::Leave{});
    Log("session: left");
  }
  wait_ = Wait::kNothing;
  wait_sent_ = false;
  in_session_ = false;
  ended_ = false;
  join_progress_ = Progress::kNone;
  trouble_ = Trouble::kNone;
  ForgetOpponent();
  ClearRace();
  changes_ |= kError;
  SetWord(state_word::kLeaving);
}

// Not by the player: the words the screens and the race read stay as they
// are, with the error text, until Leave.
void SessionCore::End(Trouble why) {
  Log(std::format("session: ended: {}", Text(why)));
  in_session_ = false;
  ended_ = true;
  trouble_ = why;
  join_progress_ = Progress::kFailed;
  start_asked_.reset();
  SetReadyWord(false);
  changes_ |= kError | kOpponent;
}

// --- The lobby ---

void SessionCore::SetOpponent(const net::Player& player) {
  opponent_ = Drawable(player);
  opponent_here_ = true;
  changes_ |= kOpponent;
  Log(std::format("session: the opponent is {}", opponent_.name));
}

void SessionCore::ForgetOpponent() {
  opponent_ = {};
  opponent_here_ = false;
  opponents_car_ = false;
  start_asked_.reset();
  start_sent_ = false;
  outside_.forget_car();
  SetReadyWord(false);
  changes_ |= kOpponent;
}

void SessionCore::SetReadyWord(bool ready) {
  ready_ = ready;
  changes_ |= kReady;
}

// New rules or a new car. When the guest's Ready crossed them on the way the
// server still has the guest ready: it's told, so all three agree.
void SessionCore::ClearReady() {
  if (ready_ && !host_) {
    Send(net::Ready{0});
  }
  start_asked_.reset();
  SetReadyWord(false);
}

void SessionCore::On(const net::OpponentJoined& joined) {
  if (!in_session_ || !host_) {
    return;
  }
  ForgetOpponent();
  trouble_ = Trouble::kNone;
  SetOpponent(joined.guest);
}

void SessionCore::On(const net::OpponentLeft& left) {
  if (!in_session_) {
    return;
  }
  const Trouble why = From(left.why);
  // A ranked race that had started ends its match for both. One who won by it
  // was told so first (RankedResult): this one is held to have left.
  const bool match_over = rules_.ranked != 0 && setup_.race != 0 && starts_[0];
  if (host_ && match_over) {
    Send(net::Leave{});
  }
  if (host_ && !match_over) {  // keeps the match, whatever the reason
    Log(std::format("session: {}; still hosting", Text(why)));
    ForgetOpponent();
    trouble_ = why;
    return;
  }
  End(why);
}

void SessionCore::ChangeRules(net::Rules rules) {
  rules.ranked = rules_.ranked;  // stays as the match was made
  if (!in_session_ || !host_ || rules == rules_) {
    return;
  }
  if (setup_.race != 0) {
    Log("session: the rules can't change during a race");  // the server ignores it
    return;
  }
  rules_crossed_start_ = rules_crossed_start_ || start_sent_;
  rules_ = rules;
  changes_ |= kRules;
  Send(net::ChangeRules{rules});
  ClearReady();
}

void SessionCore::On(const net::RulesChanged& changed) {
  if (!in_session_ || host_) {
    return;
  }
  rules_ = changed.rules;
  changes_ |= kRules;
  ClearReady();
}

void SessionCore::SendOwnCar() {
  if (online_ != Online::kYes) {
    return;  // hosting and joining send it once connected
  }
  const std::optional<CarData> car = outside_.own_car();
  if (!car || car == sent_car_) {
    return;
  }
  net::Car message;
  message.bytes = *car;
  if (Send(message)) {
    sent_car_ = car;
    if (in_session_) {
      start_asked_.reset();
      SetReadyWord(false);  // the server does the same
    }
  }
}

void SessionCore::On(const net::Car& car) {
  if (!in_session_ || !opponent_here_) {
    return;
  }
  ClearReady();
  opponents_car_ = outside_.take_car(car.bytes);
}

void SessionCore::SetReady(bool ready) {
  if (!in_session_ || host_ || ready == ready_ || setup_.race != 0) {
    return;
  }
  if (ready && !opponents_car_) {
    Log("session: not ready: the opponent's car isn't here, or can't be used");
    return;
  }
  if (Send(net::Ready{uint8_t(ready)})) {
    SetReadyWord(ready);
  }
}

void SessionCore::On(const net::Ready& ready) {
  if (!in_session_ || !host_ || !opponent_here_) {
    return;
  }
  start_asked_.reset();
  SetReadyWord(ready.ready != 0);
}

void SessionCore::StartRace() {
  if (!in_session_ || !host_ || setup_.race != 0 ||
      (start_asked_ && now_ - *start_asked_ < kAskAgain)) {
    return;
  }
  if (!opponent_here() || !ready_ || !opponents_car_ || !sent_car_) {
    Log(std::format("session: no start: the guest {}, their car {}, ours {}",
                    ready_ ? "ready" : "not ready", opponents_car_ ? "here" : "missing",
                    sent_car_ ? "sent" : "not sent"));
    start_asked_ = now_;
    return;
  }
  start_sent_ = Send(net::Start{});
  start_asked_ = now_;
}

// --- The race ---

void SessionCore::ClearRace() {
  setup_ = {};
  round_ = 0;
  race_over_ = false;
  loaded_sent_ = report_sent_ = false;
  updates_sent_ = last_update_ = 0;
  starts_.fill({});
  results_of_.fill({});
  updates_.clear();
  ranked_result_.reset();
  refusal_logged_ = false;
}

void SessionCore::On(const net::RaceSetup& setup) {
  if (!in_session_ || !opponent_here_ || setup.race == 0) {
    return;
  }
  ClearRace();
  setup_ = setup;
  start_asked_.reset();
  start_sent_ = false;
  SetReadyWord(false);
  changes_ |= kRace;
  SetWord(state_word::kStarting);
  Log(std::format("session: race {}, course {}, wins {}", setup.race, setup.course,
                  setup.wins_needed));
  if (!opponents_car_) {
    // The server has a car we couldn't take: a race can't be built.
    Send(net::Leave{});
    End(Trouble::kServer);
  }
}

bool SessionCore::InRace(uint32_t race, uint8_t round) const {
  return in_session_ && setup_.race != 0 && race == setup_.race && round < kMostRounds;
}

void SessionCore::On(const net::RoundStart& start) {
  if (!InRace(start.race, start.round) || start.round != round_ || race_over_ ||
      start.at > uint64_t(INT64_MAX)) {
    return;
  }
  starts_[start.round] = Micros(start.at);
}

std::optional<Micros> SessionCore::StartOf(uint8_t round) const {
  return round < kMostRounds ? starts_[round] : std::nullopt;
}

std::optional<net::RoundResult> SessionCore::ResultOf(uint8_t round) const {
  return round < kMostRounds ? results_of_[round] : std::nullopt;
}

void SessionCore::On(const net::RoundResult& result) {
  if (!InRace(result.race, result.round) || result.round != round_ || race_over_) {
    return;
  }
  results_of_[result.round] = result;
  Log(std::format("session: round {}: {}, {} to {}{}", result.round,
                  result.winner == net::Winner::kDraw    ? "a draw"
                  : result.winner == net::Winner::kHost ? "the host's"
                                                         : "the guest's",
                  result.host_wins, result.guest_wins, result.race_over ? ", over" : ""));
  race_over_ = result.race_over != 0;
  if (!race_over_) {
    round_++;
    loaded_sent_ = report_sent_ = false;
    updates_sent_ = last_update_ = 0;
  }
}

void SessionCore::SendLoaded(uint8_t round) {
  if (!InRace(setup_.race, round) || race_over_ || (round == round_ && loaded_sent_) ||
      round < round_) {
    return;
  }
  if (round > round_) {
    if (!std::exchange(refusal_logged_, true)) {
      Log(std::format("session: round {} loaded during round {}: not sent", round, round_));
    }
    return;
  }
  if (Send(net::Loaded{setup_.race, round})) {
    loaded_sent_ = true;
    if (word_ == state_word::kStarting) {
      SetWord(state_word::kRacing);
    }
  }
}

void SessionCore::SendCarUpdate(net::CarUpdate update) {
  if (!InRace(setup_.race, update.round) || race_over_ || update.round != round_ ||
      !starts_[round_]) {
    return;
  }
  if (!Finite(update.position) || !Finite(update.orientation) || !Finite(update.velocity) ||
      !Finite(update.spin)) {
    if (!std::exchange(refusal_logged_, true)) {
      Log("session: the own car's position isn't a number: not sent");
    }
    return;
  }
  update.race = setup_.race;
  update.number = ++updates_sent_;
  update.sp = std::min(update.sp, net::kFullSp);
  Send(update);
}

void SessionCore::On(const net::CarUpdate& update) {
  if (!InRace(update.race, update.round) || update.round != round_ || race_over_ ||
      update.number <= last_update_) {
    return;
  }
  last_update_ = update.number;
  if (updates_.size() == kMostUpdates) {
    updates_.pop_front();  // nobody is reading
  }
  updates_.push_back(update);
}

std::optional<net::CarUpdate> SessionCore::NextOpponentUpdate(uint8_t round) {
  while (!updates_.empty() && updates_.front().round < round) {
    updates_.pop_front();
  }
  if (updates_.empty() || updates_.front().round != round) {
    return std::nullopt;
  }
  const net::CarUpdate next = updates_.front();
  updates_.pop_front();
  return next;
}

void SessionCore::SendRoundReport(uint8_t round, net::Winner winner, uint32_t own_sp,
                                  uint32_t route_position, Micros server_now) {
  if (!InRace(setup_.race, round) || race_over_ || (round == round_ && report_sent_) ||
      round < round_) {
    return;
  }
  if (round > round_ || !starts_[round] || server_now < *starts_[round]) {
    if (!std::exchange(refusal_logged_, true)) {
      Log(std::format("session: round {} reported before its start: not sent", round));
    }
    return;
  }
  report_sent_ = Send(net::RoundReport{setup_.race, round, winner,
                                       std::min(own_sp, net::kFullSp), route_position});
}

void SessionCore::BackToLobby() {
  if (!in_session_ || setup_.race == 0) {
    return;
  }
  if (!race_over_ && opponent_here_) {
    if (!std::exchange(refusal_logged_, true)) {
      Log("session: back to the lobby asked for during the race: not done");
    }
    return;
  }
  Send(net::BackToLobby{});
  ClearRace();
  changes_ |= kReady | kRules;  // the guest may be back, and ready, already
  if (host_ && std::exchange(rules_crossed_start_, false)) {
    Send(net::ChangeRules{rules_});
    ClearReady();
  }
  SetWord(state_word::kBackInLobby);
}

// --- Ranked matches ---

void SessionCore::On(const net::OwnRecord& own) {
  own_record_ = Drawable(own.record);
  changes_ |= kOwnRecord;
  Log(std::format("session: own record: rank {}, {} points, {} wins in {} battles",
                  own_record_.rank, own_record_.points, own_record_.wins, own_record_.battles));
}

// The match is over with it, on the server too: nothing to leave. What the
// result screens read stays until Leave.
void SessionCore::On(const net::RankedResult& result) {
  if (!in_session_ || rules_.ranked == 0 || setup_.race == 0 || result.race != setup_.race) {
    return;
  }
  ranked_result_ = result;
  for (uint32_t& points : ranked_result_->points) {
    points = std::min(points, net::kMostPoints);
  }
  Log(std::format("session: ranked match over: {}{}, {} and {} points earned",
                  result.winner == net::Winner::kDraw   ? "a draw"
                  : result.winner == net::Winner::kHost ? "the host's"
                                                        : "the guest's",
                  result.forfeit ? ", the other left" : "", ranked_result_->points[0],
                  ranked_result_->points[1]));
  race_over_ = true;
  in_session_ = false;
  ended_ = true;
  trouble_ = Trouble::kNone;
  start_asked_.reset();
  changes_ |= kError | kOpponent;
}

// The same asked again while waiting: once is enough, the server limits them.
void SessionCore::BoardStart(uint32_t first, uint32_t count) {
  net::ReadBoard ask;
  ask.request = board_asked_.request + 1;
  ask.first = std::max(first, 1u);
  ask.count = uint8_t(std::clamp(count, 1u, uint32_t(net::kMostBoardRows)));
  if (board_progress_ == Progress::kBusy && ask.first == board_asked_.first &&
      ask.count == board_asked_.count) {
    return;
  }
  board_asked_ = ask;
  board_sent_ = false;
  board_progress_ = Progress::kBusy;
  TrySend();
}

void SessionCore::FailBoard(Trouble why) {
  if (board_progress_ != Progress::kBusy) {
    return;
  }
  Log(std::format("session: reading the leaderboard failed: {}", Text(why)));
  board_sent_ = false;
  board_progress_ = Progress::kFailed;
}

void SessionCore::On(const net::Board& board) {
  if (board_progress_ != Progress::kBusy || !board_sent_ ||
      board.request != board_asked_.request) {
    return;  // an earlier one's
  }
  board_sent_ = false;
  board_progress_ = Progress::kDone;
  board_ = board;
  if (board_.rows.size() > board_asked_.count) {
    board_.rows.resize(board_asked_.count);
  }
  for (net::Player& row : board_.rows) {
    row = Drawable(row);
  }
  Log(std::format("session: leaderboard: {} rows from rank {}, of {}", board_.rows.size(),
                  board_asked_.first, board_.total));
}

void SessionCore::Take(const Event& event) {
  std::visit([this](const auto& message) { On(message); }, event);
}

}  // namespace multiplayer
