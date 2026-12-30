#include "fake_player/player.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <utility>

namespace fake_player {
namespace {

using net::Winner;

constexpr Micros kHelloAgain = kSecond / 2;
constexpr Micros kNoServer = 10 * kSecond;       // without an answer to Hello
constexpr Micros kServerSilence = 10 * kSecond;  // as the game takes it
constexpr Micros kFindAgain = kSecond;
constexpr Micros kStartAgain = 3 * kSecond;
constexpr Micros kNoCar = 3 * kSecond;  // then a made-up one goes instead of the opponent's
constexpr Micros kUpdateEvery = kSecond / net::kUpdatesPerSecond;
constexpr Micros kMostBehind = kSecond / 10;  // updates further behind are left out
constexpr Micros kSettle = kSecond / 5;  // from an SP of 0 to the report: both may reach it
constexpr Micros kNothingToMirror = 2 * kSecond;
constexpr Micros kKeepSeen = 5 * kSecond;
constexpr Micros kCoast = kSecond / 4;  // past the newest update, as the game does
constexpr Micros kMostLeaving = 2 * kSecond;
constexpr Micros kMostCounting = 5 * kSecond;  // until a ranked match is in our record
constexpr Micros kBoardEvery = kSecond / 8;  // the server takes 10 requests a second

constexpr char kDriveMagic[8] = {'I', 'T', 'C', 'D', 'R', 'I', 'V', '1'};

__attribute__((format(printf, 1, 2))) std::string Text(const char* format, ...) {
  char text[400];
  va_list arguments;
  va_start(arguments, format);
  std::vsnprintf(text, sizeof text, format, arguments);
  va_end(arguments);
  return text;
}

const char* NameOf(Winner winner) {
  return winner == Winner::kHost ? "host" : winner == Winner::kGuest ? "guest" : "draw";
}

std::string TextOf(const net::Record& record) {
  return Text("rank %u, %u points, %u wins of %u", record.rank, record.points, record.wins,
              record.battles);
}

// Whether a search for this level may find this host.
bool OfLevel(net::Level level, const net::Record& own, const net::Record& host) {
  const uint64_t ours = net::AveragePoints(own), theirs = net::AveragePoints(host);
  switch (level) {
    case net::Level::kAny: return true;
    case net::Level::kClose:
      return ours == 0 ? theirs <= 100 : theirs * 10 >= ours * 8 && theirs * 10 <= ours * 12;
    case net::Level::kHigher: return theirs >= ours;
    case net::Level::kLower: return theirs <= ours;
  }
  return false;
}

bool WriteFile(const std::filesystem::path& file, net::ByteView bytes) {
  std::ofstream stream(file, std::ios::binary | std::ios::trunc);
  stream.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
  stream.close();
  return bool(stream);
}

template <size_t N>
std::array<float, N> Mix(const std::array<float, N>& a, const std::array<float, N>& b, float t) {
  std::array<float, N> out;
  for (size_t i = 0; i < N; i++) {
    out[i] = a[i] + (b[i] - a[i]) * t;
  }
  return out;
}

// Quaternions the short way round, one long (the server refuses others).
std::array<float, 4> MixTurns(const std::array<float, 4>& a, std::array<float, 4> b, float t) {
  float dot = 0;
  for (size_t i = 0; i < 4; i++) {
    dot += a[i] * b[i];
  }
  if (dot < 0) {
    for (float& f : b) {
      f = -f;
    }
  }
  std::array<float, 4> out = Mix(a, b, t);
  float length = 0;
  for (const float f : out) {
    length += f * f;
  }
  length = std::sqrt(length);
  if (!(length > 0.01f)) {
    return a;
  }
  for (float& f : out) {
    f /= length;
  }
  return out;
}

}  // namespace

const char* NameOf(Stage stage) {
  switch (stage) {
    case Stage::kConnecting: return "connecting";
    case Stage::kLoggingIn: return "logging in";
    case Stage::kWaiting: return "waiting";
    case Stage::kLobby: return "lobby";
    case Stage::kLoading: return "loading";
    case Stage::kRacing: return "race";
    case Stage::kReported: return "result";
    case Stage::kResults: return "results";
    case Stage::kLeaving: return "leaving";
    case Stage::kDone: return "done";
  }
  return "?";
}

// --- Drives: the magic, the course, then each update as its message with a
// length in front, so reading one checks it as the network's are. ---

std::optional<Drive> Drive::Load(const std::filesystem::path& file) {
  std::ifstream stream(file, std::ios::binary);
  if (!stream) {
    return std::nullopt;
  }
  const net::Bytes bytes{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
  net::Reader in(bytes);
  const net::ByteView magic = in.View(sizeof kDriveMagic);
  Drive drive;
  drive.course = in.U8();
  if (!in.ok() || !std::equal(magic.begin(), magic.end(), std::begin(kDriveMagic))) {
    return std::nullopt;
  }
  while (in.left() != 0) {
    const auto update = net::Read<net::CarUpdate>(in.View(in.U16()));
    if (!in.ok() || !update) {
      return std::nullopt;
    }
    drive.updates.push_back(*update);
  }
  if (!in.ok() || drive.updates.empty()) {
    return std::nullopt;
  }
  // Played searches it by round, then time.
  std::ranges::stable_sort(drive.updates, {}, [](const net::CarUpdate& update) {
    return std::pair(update.round, update.at);
  });
  return drive;
}

bool Drive::Save(const std::filesystem::path& file) const {
  net::Writer out;
  out.Raw(net::ByteView(reinterpret_cast<const uint8_t*>(kDriveMagic), sizeof kDriveMagic));
  out.U8(course);
  for (const net::CarUpdate& update : updates) {
    const net::Bytes message = net::Write(update);
    out.U16(uint16_t(message.size()));
    out.Raw(message);
  }
  return WriteFile(file, out.bytes());
}

// --- The player ---

Player::Player(Options options, const net::Identity& identity, SendPacket send, Log log)
    : options_(std::move(options)),
      identity_(identity),
      send_(std::move(send)),
      log_(std::move(log)),
      out_(options_.network, options_.seed * 2),
      in_(options_.network, options_.seed * 2 + 1) {}

void Player::Enter(Stage stage) {
  stage_ = stage;
  stage_since_ = now_;
  progress_ = now_;
}

void Player::Fail(const std::string& why) {
  if (!trouble_.empty() || stage_ >= Stage::kLeaving) {
    return;
  }
  trouble_ = why + " (" + NameOf(stage_) + ")";
  Say("TROUBLE: " + trouble_);
  Finish();
}

bool Player::At(const Point& point) const {
  return stage_ == point.stage && now_ - stage_since_ >= point.after &&
         (stage_ < Stage::kLoading || int(round_) == options_.at_round);
}

template <class M>
void Player::Send(const M& message, bool reliable) {
  if (link_ && !link_->Send(net::Write(message), reliable)) {
    Fail("the server acknowledges nothing");
  }
}

void Player::Finish() {
  if (stage_ >= Stage::kLeaving) {
    return;
  }
  SaveRecording();
  if (options_.opponent_leaves && !opponent_left_ && trouble_.empty()) {
    trouble_ = "the opponent was meant to leave and didn't";
    Say("TROUBLE: " + trouble_);
  }
  if (!link_) {
    Enter(Stage::kDone);
    return;
  }
  // Past Send, which may be why we're here.
  if (in_match_) {
    link_->Send(net::Write(net::Leave{}), true);
    if (options_.rules.ranked && began_ && !result_in_ && stage_ >= Stage::kLoading &&
        stage_ <= Stage::kReported) {
      Say("leaves a ranked race: a loss");
      Expect(1, 0, 0);
    }
  }
  in_match_ = false;
  Enter(Stage::kLeaving);
  LeavingTick();  // with trouble it logs out at once
}

void Player::LeavingTick() {
  if (logged_out_) {
    if (link_->Settled() || now_ - stage_since_ >= kMostLeaving) {
      Enter(Stage::kDone);
    }
    return;
  }
  const auto fail = [&](const char* why) {
    trouble_ = why;
    Say("TROUBLE: " + trouble_);
  };
  if (trouble_.empty() && !Counted()) {
    if (now_ - stage_since_ < kMostCounting) {
      return;
    }
    fail("the last ranked match isn't in our record");
  }
  if (trouble_.empty() && options_.board != 0 && !board_done_) {
    if (board_asked_ == 0 && now_ < next_board_) {
      return;
    }
    if (board_asked_ == 0) {
      next_board_ = now_ + kBoardEvery;
      board_asked_ = ++request_;
      link_->Send(net::Write(net::ReadBoard{board_asked_, uint32_t(board_.size() + 1)}), true);
      stage_since_ = now_;
      return;
    }
    if (now_ - stage_since_ < kMostCounting) {
      return;
    }
    fail("no answer to reading the leaderboard");
  }
  link_->Send({}, true);  // logs out (the server's server.h)
  logged_out_ = true;
  Enter(Stage::kLeaving);
}

void Player::Leave(Micros now) {
  now_ = std::max(now_, now);
  options_.opponent_leaves = false;
  Finish();
}

void Player::Receive(net::ByteView packet, Micros now) {
  if (!done() && now >= silent_until_) {
    in_.Put(net::Bytes(packet.begin(), packet.end()), now);
  }
}

void Player::Tick(Micros now) {
  now_ = std::max(now_, now);
  if (!started_) {
    started_ = true;
    Enter(Stage::kConnecting);
    handshake_ = net::ClientHandshake::Start();
    if (!handshake_) {
      Fail("no random bytes from the system");
    }
  }
  if (done() || now_ < silent_until_) {
    return;
  }
  if (silent_until_ != 0) {
    silent_until_ = 0;
    progress_ = now_;
    Say("sends again");
  }
  // Before what has come: that can end a stage as soon as it began.
  if (!silent_used_ && stage_ < Stage::kLeaving && At(options_.silent)) {
    silent_used_ = true;
    Say("goes silent");
    if (options_.silent_for == 0) {
      SaveRecording();
      Enter(Stage::kDone);
    } else {
      silent_until_ = now_ + options_.silent_for;
    }
    return;
  }
  if (stage_ < Stage::kLeaving && At(options_.leave)) {
    Say("leaves on purpose");
    Finish();
  }
  while (const auto packet = in_.Take(now_)) {
    TakePacket(*packet);
  }

  switch (stage_) {
    case Stage::kConnecting:
      if (now_ - stage_since_ >= kNoServer) {
        Fail("no answer from the server");
      } else if (handshake_ && now_ >= next_hello_) {
        out_.Put(handshake_->Hello(), now_);
        next_hello_ = now_ + kHelloAgain;
      }
      break;
    case Stage::kWaiting:
      if (options_.no_match) {
        Finish();
      } else if (now_ >= next_find_ && !asked_) {
        Find();
      }
      break;
    case Stage::kLobby: LobbyTick(); break;
    case Stage::kLoading: {
      // A later round comes after the last one's result.
      const Micros wait = round_ == 0 ? options_.loading_time : options_.results_time;
      if (!said_loaded_ && now_ - stage_since_ >= wait) {
        said_loaded_ = true;
        Send(net::Loaded{race_, round_});
      }
      break;
    }
    case Stage::kRacing:
    case Stage::kReported: RaceTick(); break;
    case Stage::kResults:
      if (now_ - stage_since_ < options_.results_time) {
        break;
      }
      if (options_.rules.ranked && !(result_in_ && Counted())) {
        if (now_ - stage_since_ >= options_.results_time + kMostCounting) {
          Fail(result_in_ ? "the ranked match isn't in our record" : "no ranked result");
        }
        break;
      }
      if (options_.races != 0 && counts_.races >= options_.races) {
        Finish();
        break;
      }
      if (options_.rules.ranked) {  // no rematch: another match
        next_find_ = now_;
        Enter(Stage::kWaiting);
        break;
      }
      Send(net::BackToLobby{});
      Say("back to the lobby");
      lobby_changed_ = now_;
      Enter(Stage::kLobby);
      break;
    case Stage::kLeaving: LeavingTick(); break;
    default: break;
  }

  if (link_) {
    if (now_ - link_->last_heard() >= kServerSilence) {
      Fail("nothing heard from the server");
    } else if (options_.patience != 0 && now_ - progress_ >= options_.patience) {
      Fail("waited too long");
    }
    if (stage_ < Stage::kLeaving && now_ >= next_ping_) {
      next_ping_ = now_ + (stage_ >= Stage::kLoading ? kSecond / 4 : kSecond);
      Send(net::Ping{uint64_t(now_)}, false);
    }
    link_->Flush(now_, [&](net::ByteView packet) {
      out_.Put(net::Bytes(packet.begin(), packet.end()), now_);
    });
  }
  while (const auto packet = out_.Take(now_)) {
    send_(*packet);
  }
}

void Player::TakePacket(net::ByteView packet) {
  if (done()) {
    return;
  }
  if (!link_) {
    if (!handshake_ || !handshake_->Receive(packet)) {
      return;
    }
    if (handshake_->refusal() != net::Refusal::kNone) {
      Fail(handshake_->refusal() == net::Refusal::kFull ? "refused: the server is full"
                                                        : "refused: the server's version differs");
    } else if (const auto& keys = handshake_->keys()) {
      link_.emplace(handshake_->connection(), keys->to_server, keys->to_client, now_);
      net::Login login;
      login.public_key = identity_.public_key();
      login.signature = identity_.Sign(net::LoginText(keys->transcript));
      login.name = options_.name;
      Enter(Stage::kLoggingIn);
      Send(login);
    } else {
      next_hello_ = now_;  // the cookie: answer at once
    }
    return;
  }
  // False also for a packet the network repeated, so it isn't trouble.
  link_->Receive(packet, now_);
  if (link_->broken()) {
    Fail("a malformed packet from the server");
    return;
  }
  for (const net::Bytes& message : link_->TakeMessages()) {
    if (stage_ >= Stage::kLeaving) {
      // Only what LeavingTick waits for.
      const auto type = net::TypeOf(message);
      if (logged_out_ || (type != net::Type::kOwnRecord && type != net::Type::kRankedResult &&
                          type != net::Type::kBoard)) {
        continue;
      }
    }
    TakeMessage(message);
  }
}

template <class M, class F>
void Player::On(net::ByteView message, F take) {
  if (const auto read = net::Read<M>(message)) {
    take(*read);
  } else {
    Fail(Text("a malformed message of type %u from the server", unsigned(M::kType)));
  }
}

void Player::TakeMessage(net::ByteView message) {
  using net::Type;
  const auto type = net::TypeOf(message);
  if (!type) {
    Fail("an empty message from the server");
    return;
  }
  if (stage_ == Stage::kLoggingIn && type != Type::kLoginAnswer && type != Type::kPong) {
    Fail("a message before the log-in's answer");
    return;
  }
  switch (*type) {
    case Type::kLoginAnswer:
      On<net::LoginAnswer>(message, [&](const net::LoginAnswer& answer) {
        switch (answer.result) {
          case net::LoginResult::kBadName: Fail("the server doesn't take this name"); return;
          case net::LoginResult::kNameTaken: Fail("the name is another key's"); return;
          case net::LoginResult::kElsewhere: Fail("this key logged in somewhere else"); return;
          case net::LoginResult::kOk: break;
        }
        if (stage_ != Stage::kLoggingIn) {
          Fail("logged in twice");
          return;
        }
        if (answer.player != net::PlayerId(identity_.public_key())) {
          Fail("the server gave another player's id");
          return;
        }
        Say(Text("logged in, player %016llx", static_cast<unsigned long long>(answer.player)));
        if (options_.car) {
          SendCar(*options_.car);
        }
        Enter(Stage::kWaiting);
      });
      break;
    case Type::kPong:
      On<net::Pong>(message, [&](const net::Pong& pong) {
        if (pong.sent <= uint64_t(now_) && pong.server_time <= uint64_t(INT64_MAX)) {
          clock_.Note(Micros(pong.sent), now_, Micros(pong.server_time));
        }
      });
      break;
    case Type::kMatchCreated:
      On<net::MatchCreated>(message, [&](const net::MatchCreated& created) {
        asked_ = false;
        if (created.match == 0) {
          Fail("the server refused to make a match");
          return;
        }
        in_match_ = true;
        progress_ = now_;
        Say(Text("hosts match %016llx", static_cast<unsigned long long>(created.match)));
      });
      break;
    case Type::kListings:
      On<net::Listings>(message, [&](const net::Listings& listings) { OnListings(listings); });
      break;
    case Type::kJoinAnswer:
      On<net::JoinAnswer>(message, [&](const net::JoinAnswer& answer) {
        asked_ = false;
        if (answer.result != net::JoinResult::kOk) {
          Say(answer.result == net::JoinResult::kFull ? "the match is full" : "the match is gone");
          next_find_ = now_ + kFindAgain / 4;
          return;
        }
        options_.rules = answer.match.rules;
        MeetOpponent(answer.match.host);
      });
      break;
    case Type::kOpponentJoined:
      On<net::OpponentJoined>(message, [&](const net::OpponentJoined& joined) {
        if (!options_.host || stage_ != Stage::kWaiting) {
          Fail("an opponent joined out of turn");
          return;
        }
        MeetOpponent(joined.guest);
      });
      break;
    case Type::kOpponentLeft:
      On<net::OpponentLeft>(message, [&](const net::OpponentLeft& left) { OnOpponentLeft(left.why); });
      break;
    case Type::kRules:
      On<net::RulesChanged>(message, [&](const net::RulesChanged& changed) {
        options_.rules = changed.rules;
        said_ready_ = false;
        lobby_changed_ = now_;
        Say(Text("the rules are now course %u, %u wins", changed.rules.course,
                 changed.rules.wins_needed));
      });
      break;
    case Type::kCar:
      On<net::Car>(message, [&](const net::Car& car) { OnCar(car); });
      break;
    case Type::kReady:
      On<net::Ready>(message, [&](const net::Ready& ready) {
        opponent_ready_ = ready.ready != 0;
        lobby_changed_ = now_;
        next_start_ = 0;
        Say(opponent_ready_ ? "the guest is ready" : "the guest isn't ready any more");
      });
      break;
    case Type::kRaceSetup:
      On<net::RaceSetup>(message, [&](const net::RaceSetup& setup) {
        if (stage_ != Stage::kLobby) {
          Fail("a race out of turn");
          return;
        }
        if (setup.wins_needed != options_.rules.wins_needed ||
            (options_.rules.course != net::kAnyCourse && setup.course != options_.rules.course)) {
          Fail("the race isn't by the match's rules");
          return;
        }
        race_ = setup.race;
        course_ = setup.course;
        wins_needed_ = setup.wins_needed;
        round_ = 0;
        wins_ = {};
        said_loaded_ = said_ready_ = opponent_ready_ = false;
        began_ = result_in_ = false;
        tally_sure_ = true;
        tally_ = {};
        before_ = record_.value_or(net::Record{});
        expected_.reset();
        seen_.clear();
        first_seen_.reset();
        last_number_.reset();
        recording_ = {};
        recording_.course = course_;
        Say(Text("race %u: course %u, %u wins", race_, course_, wins_needed_));
        if (options_.driving == Driving::kPlay && options_.play.course != course_) {
          Say(Text("the drive to play is for course %u", options_.play.course));
        }
        Enter(Stage::kLoading);
      });
      break;
    case Type::kRoundStart:
      On<net::RoundStart>(message, [&](const net::RoundStart& start) { OnRoundStart(start); });
      break;
    case Type::kCarUpdate:
      On<net::CarUpdate>(message, [&](const net::CarUpdate& update) { OnUpdate(update); });
      break;
    case Type::kRoundResult:
      On<net::RoundResult>(message, [&](const net::RoundResult& result) { OnResult(result); });
      break;
    case Type::kOwnRecord:
      On<net::OwnRecord>(message, [&](const net::OwnRecord& own) { OnRecord(own.record); });
      break;
    case Type::kRankedResult:
      On<net::RankedResult>(message,
                            [&](const net::RankedResult& result) { OnRankedResult(result); });
      break;
    case Type::kBoard:
      On<net::Board>(message, [&](const net::Board& board) { OnBoard(board); });
      break;
    case Type::kHit:  // nothing here to push
      On<net::Hit>(message, [](const net::Hit&) {});
      break;
    default: Fail(Text("a message of unknown type %u from the server", unsigned(*type)));
  }
}

// --- Finding an opponent, and the lobby ---

net::Player Player::Self() const {
  net::Player self;
  self.name = options_.name;
  self.car_maker = 1;
  return self;
}

void Player::Find() {
  next_find_ = now_ + kFindAgain;
  if (options_.host) {
    if (!in_match_) {
      asked_ = true;
      Send(net::CreateMatch{Self(), options_.rules});
    }
    return;
  }
  net::Search search = options_.search;
  search.request = ++request_;
  Send(search);
}

void Player::OnListings(const net::Listings& listings) {
  if (listings.request != request_ || stage_ != Stage::kWaiting || asked_ || options_.host) {
    return;
  }
  const net::Search& search = options_.search;
  std::vector<const net::Listing*> fitting;
  for (const net::Listing& listing : listings.matches) {
    if ((search.course != net::kAnyCourse && listing.rules.course != search.course) ||
        (search.wins_needed != 0 && listing.rules.wins_needed != search.wins_needed) ||
        (search.other_cars != 2 && listing.rules.other_cars != search.other_cars) ||
        listing.rules.ranked != search.ranked) {
      Fail("the search found a match that doesn't fit it");
      return;
    }
    if (search.ranked && record_ && !OfLevel(search.level, *record_, listing.host.record)) {
      Fail(Text("the search found a host of another level: %u points a battle, ours %u",
                net::AveragePoints(listing.host.record), net::AveragePoints(*record_)));
      return;
    }
    if (options_.opponent.empty() || listing.host.name == options_.opponent) {
      fitting.push_back(&listing);
    }
  }
  if (fitting.empty()) {
    return;
  }
  // Many searching at once would all want the first.
  const net::Listing& chosen = *fitting[(options_.seed + request_) % fitting.size()];
  Say(Text("found %zu, joins %s", listings.matches.size(), chosen.host.name.c_str()));
  asked_ = true;
  Send(net::Join{chosen.match, Self()});
}

void Player::MeetOpponent(const net::Player& opponent) {
  in_match_ = true;
  opponent_ = opponent;
  opponent_car_.reset();
  opponent_ready_ = said_ready_ = false;
  lobby_changed_ = now_;
  Say(Text("meets %s: %s", opponent.name.c_str(), TextOf(opponent.record).c_str()));
  Enter(Stage::kLobby);
}

void Player::SendCar(const net::Car& car) {
  own_car_ = car;
  said_ready_ = opponent_ready_ = false;  // the server takes it so
  lobby_changed_ = now_;
  Send(car);
}

void Player::OnCar(const net::Car& car) {
  opponent_car_ = car;
  said_ready_ = false;
  lobby_changed_ = now_;
  Say("got the opponent's car");
  if (!options_.save_car.empty() && !WriteFile(options_.save_car, car.bytes)) {
    Fail("couldn't save the opponent's car");
    return;
  }
  // Two of us would send one back and forth: only what's new goes out.
  if (!options_.car && (!own_car_ || own_car_->bytes != car.bytes)) {
    SendCar(car);
  }
}

void Player::LobbyTick() {
  if (!own_car_ && now_ - stage_since_ >= kNoCar) {
    Say("no car to send back: sends zeros, which a real game refuses");
    SendCar({});
  }
  if (!own_car_ || !opponent_car_ || now_ - lobby_changed_ < options_.lobby_time) {
    return;
  }
  if (!options_.host) {
    if (!said_ready_) {
      said_ready_ = true;
      Send(net::Ready{1});
    }
  } else if (opponent_ready_ && now_ >= next_start_) {
    next_start_ = now_ + kStartAgain;
    Send(net::Start{});
  }
}

void Player::OnOpponentLeft(net::LeftWhy why) {
  Say(why == net::LeftWhy::kLeft   ? "the opponent left"
      : why == net::LeftWhy::kLost ? "the opponent was lost"
                                   : "the server ended the match");
  const bool racing = stage_ >= Stage::kLoading && stage_ <= Stage::kReported;
  const bool finished = options_.races != 0 && counts_.races >= options_.races && !racing;
  if (options_.rules.ranked && racing && began_ && !result_in_ && why != net::LeftWhy::kServer) {
    Fail("the opponent left a ranked race, and we weren't given the win");
    return;
  }
  opponent_left_ = true;
  opponent_car_.reset();
  opponent_ready_ = said_ready_ = false;
  // A host's match lasts, whatever the reason.
  if (!options_.host) {
    in_match_ = false;
  }
  if (options_.opponent_leaves || finished) {
    Finish();
  } else if (!options_.stay) {
    Fail("the opponent left early");
  } else {
    SaveRecording();
    if (in_match_) {
      Send(net::BackToLobby{});  // from the results it isn't listed until this
    }
    asked_ = false;
    next_find_ = now_ + kFindAgain;
    Enter(Stage::kWaiting);
  }
}

// --- The race ---

void Player::OnRoundStart(const net::RoundStart& start) {
  if (start.race != race_ || stage_ != Stage::kLoading || start.round != round_ || !said_loaded_ ||
      start.at > uint64_t(INT64_MAX)) {
    Fail("a round's start out of turn");
    return;
  }
  if (!clock_.ready()) {
    Fail("a round's start before any pong");
    return;
  }
  began_ = true;
  round_at_ = Micros(start.at);
  number_ = 0;
  next_update_ = 0;
  zero_since_.reset();
  own_sp_ = opponent_sp_ = net::kFullSp;
  made_up_ = options_.driving == Driving::kStraight;
  Say(Text("round %u starts in %.0f ms", round_, double(round_at_ - clock_.ServerNow(now_)) / 1000));
  Enter(Stage::kRacing);
}

void Player::OnUpdate(const net::CarUpdate& update) {
  if (update.race != race_ || update.round != round_ || stage_ < Stage::kLoading ||
      stage_ > Stage::kReported || update.at > uint64_t(INT64_MAX)) {
    counts_.updates_late++;
    return;
  }
  progress_ = now_;
  if (last_number_ && update.number <= *last_number_) {
    counts_.updates_late++;
    counts_.updates_missed -= counts_.updates_missed != 0 ? 1 : 0;
    return;
  }
  counts_.updates_missed += last_number_ ? update.number - *last_number_ - 1 : 0;
  counts_.updates_received++;
  last_number_ = update.number;
  const Micros at = Micros(update.at);
  if (clock_.ready()) {
    const Micros age = clock_.ServerNow(now_) - at;
    counts_.age_total += age;
    counts_.age_most = std::max(counts_.age_most, age);
    const auto last = Micros(counts_.ages.size() - 1);
    counts_.ages[size_t(std::clamp<Micros>(age / 1000, 0, last))]++;
  }
  seen_[at] = update;
  while (seen_.rbegin()->first - seen_.begin()->first > kKeepSeen) {
    seen_.erase(seen_.begin());
  }
  if (!first_seen_) {
    first_seen_ = update;
  }
  // Unreliable ones can overtake the round's start.
  const bool started = stage_ != Stage::kLoading;
  if (started && at >= round_at_) {
    opponent_sp_ = update.sp;
  }
  if (!options_.record.empty()) {
    net::CarUpdate kept = update;
    kept.race = 0;
    kept.at = started && at > round_at_ ? uint64_t(at - round_at_) : 0;
    recording_.updates.push_back(kept);
  }
}

Plan Player::PlanOf(uint8_t round) const {
  const Plan plan = options_.winners.empty() ? Plan::kOpponent
                                             : options_.winners[round % options_.winners.size()];
  if (plan == Plan::kMe) {
    return options_.host ? Plan::kHost : Plan::kGuest;
  }
  if (plan == Plan::kOpponent) {
    return options_.host ? Plan::kGuest : Plan::kHost;
  }
  return plan;
}

// The one that loses runs out at the round's length; the other keeps some.
uint32_t Player::SpAt(Micros server) const {
  const double length = double(std::max<Micros>(1, options_.round_length));
  const double part = std::clamp(double(server - round_at_) / length, 0.0, 1.0);
  const bool survives = PlanOf(round_) == (options_.host ? Plan::kHost : Plan::kGuest);
  return uint32_t(double(net::kFullSp) * (1 - part * (survives ? 1 - options_.sp_left : 1)));
}

void Player::RaceTick() {
  const Micros server = clock_.ServerNow(now_);
  if (stage_ == Stage::kRacing) {  // what was reported stays
    own_sp_ = SpAt(server);
  }
  // Through the countdown and past the report too: the server passes them on
  // until the result.
  if (next_update_ == 0 || now_ - next_update_ > kMostBehind) {
    next_update_ = now_;
  }
  if (now_ >= next_update_) {
    next_update_ += kUpdateEvery;
    SendUpdate(server);
  }
  // A report before the start would close the connection.
  if (stage_ != Stage::kRacing || server < round_at_ || (own_sp_ != 0 && opponent_sp_ != 0)) {
    return;
  }
  if (!zero_since_) {
    zero_since_ = now_;
  }
  if (now_ - *zero_since_ < kSettle) {
    return;
  }
  const Winner mine = options_.host ? Winner::kHost : Winner::kGuest;
  const Winner theirs = options_.host ? Winner::kGuest : Winner::kHost;
  net::RoundReport report;
  report.race = race_;
  report.round = round_;
  report.own_sp = own_sp_;
  report.winner = own_sp_ != 0 ? mine : opponent_sp_ != 0 ? theirs : Winner::kDraw;
  report.route_position = options_.route_position;
  Say(Text("round %u: reports %s, own SP %u, opponent's %u", round_, NameOf(report.winner), own_sp_,
           opponent_sp_));
  Send(report);
  Enter(Stage::kReported);
}

void Player::SendUpdate(Micros server) {
  const auto pose = PoseAt(server);
  if (!pose) {
    return;
  }
  net::CarUpdate update;
  update.race = race_;
  update.round = round_;
  update.number = number_++;
  update.at = uint64_t(server);
  update.input = pose->input;
  update.sp = own_sp_;
  update.position = pose->position;
  update.orientation = pose->orientation;
  update.velocity = pose->velocity;
  update.spin = pose->spin;
  counts_.updates_sent++;
  Send(update, false);
}

std::optional<Player::Pose> Player::PoseAt(Micros server) {
  if (options_.driving == Driving::kPlay) {
    if (const auto pose = Played(server)) {
      return pose;
    }
  }
  if (!made_up_ && !first_seen_) {
    // Two that mirror each other: the host gives in first.
    if (server - round_at_ < (options_.host ? 1 : 2) * kNothingToMirror) {
      return std::nullopt;
    }
    Say("nothing to mirror: drives a made-up straight line");
    made_up_ = true;  // for the round: going over to the opponent later would be a jump
  }
  if (!made_up_ && options_.driving == Driving::kStill) {
    Pose pose{first_seen_->position, first_seen_->orientation, {}, {}, {}};
    MoveAside(pose);
    return pose;
  }
  if (!made_up_) {
    return Mirrored(server);
  }
  constexpr double kSpeed = 50;  // meters a second
  constexpr double kPull = 10;
  constexpr double kFull = kSpeed / kPull;  // seconds until at speed
  const double time = std::max(0.0, double(server - round_at_) / double(kSecond));
  Pose pose;
  pose.position[0] = float(racer()) * options_.mirror_side;
  if (options_.driving != Driving::kStill) {
    pose.velocity[2] = float(std::min(time, kFull) * kPull);
    pose.position[2] =
        float(time < kFull ? kPull * time * time / 2 : kSpeed * (time - kFull / 2));
  }
  return pose;
}

// A drive's round, or its last when it has fewer; at its end the car stands.
std::optional<Player::Pose> Player::Played(Micros server) const {
  const auto& updates = options_.play.updates;
  if (updates.empty()) {
    return std::nullopt;
  }
  const uint8_t round = std::min(round_, updates.back().round);
  const uint64_t at = uint64_t(std::max<Micros>(0, server - round_at_));
  const auto key = [](const net::CarUpdate& update) { return std::pair(update.round, update.at); };
  const auto next = std::ranges::upper_bound(updates, std::pair(round, at), {}, key);
  const bool before = next == updates.begin() || std::prev(next)->round != round;
  const net::CarUpdate& update = before ? *next : *std::prev(next);
  if (update.round != round) {
    return std::nullopt;  // a gap in the drive's rounds
  }
  Pose pose{update.position, update.orientation, update.velocity, update.spin, update.input};
  if (!before && (next == updates.end() || next->round != round)) {
    pose.velocity = pose.spin = {};
    pose.input = {};
  }
  return pose;
}

// The opponent as it was `mirror_delay` ago, to the side. Updates come already
// as old as the network makes them: past the newest the car coasts.
Player::Pose Player::Mirrored(Micros server) {
  const Micros at = server - options_.mirror_delay;
  const auto next = seen_.upper_bound(at);
  const net::CarUpdate& from = next == seen_.begin() ? next->second : std::prev(next)->second;
  Pose pose{from.position, from.orientation, from.velocity, from.spin, from.input};
  if (next == seen_.begin()) {
    pose.velocity = pose.spin = {};  // not that far back yet: it stands
  } else if (next == seen_.end()) {
    const Micros past = at - Micros(from.at);
    const float seconds = float(std::min(past, kCoast)) / float(kSecond);
    for (size_t i = 0; i < 3; i++) {
      pose.position[i] += pose.velocity[i] * seconds;
    }
    if (past > kCoast) {
      pose.velocity = pose.spin = {};
      pose.input = {};
    }
  } else {
    const net::CarUpdate& to = next->second;
    const float part = float(at - Micros(from.at)) / float(to.at - from.at);
    pose.position = Mix(from.position, to.position, part);
    pose.orientation = MixTurns(from.orientation, to.orientation, part);
    pose.velocity = Mix(from.velocity, to.velocity, part);
    pose.spin = Mix(from.spin, to.spin, part);
  }
  MoveAside(pose);
  return pose;
}

// Along the car's own x axis, kept level.
void Player::MoveAside(Pose& pose) {
  const auto& [x, y, z, w] = pose.orientation;
  const float across = 1 - 2 * (y * y + z * z);
  const float along = 2 * (x * z - w * y);
  const float length = std::hypot(across, along);
  if (length > 0.3f) {  // else it stands on its side: the last one stays
    side_ = {across / length, along / length};
  }
  pose.position[0] += side_[0] * options_.mirror_side;
  pose.position[2] += side_[1] * options_.mirror_side;
}

void Player::OnResult(const net::RoundResult& result) {
  if (result.race != race_ || result.round != round_ ||
      (stage_ != Stage::kRacing && stage_ != Stage::kReported)) {
    Fail("a round's result out of turn");
    return;
  }
  Say(Text("round %u: %s, %u to %u%s", round_, NameOf(result.winner), result.host_wins,
           result.guest_wins, result.race_over ? ", race over" : ""));
  const Winner mine = options_.host ? Winner::kHost : Winner::kGuest;
  if (result.winner != Winner::kDraw) {
    wins_[size_t(result.winner)]++;
  }
  counts_.rounds++;
  tally_sure_ = tally_sure_ && stage_ == Stage::kReported;
  tally_.rounds++;
  tally_.own_wins = uint32_t(wins_[size_t(racer())]);
  tally_.opponent_wins = uint32_t(wins_[size_t(1 - racer())]);
  tally_.own_sp += own_sp_;
  const bool over = std::max(wins_[0], wins_[1]) >= int(wins_needed_) ||
                    round_ + 1 >= 2 * wins_needed_ + 3;
  if (result.host_wins != wins_[0] || result.guest_wins != wins_[1]) {
    Fail("the wins don't add up");
  } else if ((result.winner == mine && own_sp_ == 0) ||
             (result.winner != mine && own_sp_ != 0 && opponent_sp_ == 0)) {
    Fail("the winner had no SP left");
  } else if (result.winner == mine && stage_ == Stage::kReported &&
             !options_.opponent_leaves &&  // then it may be settled by their report alone
             result.route_position != options_.route_position) {
    Fail("the next round doesn't start where the winner was");
  } else if (options_.sure_winners && uint8_t(result.winner) != uint8_t(PlanOf(round_))) {
    Fail("not the round's planned winner");
  } else if (over != (result.race_over != 0)) {
    Fail(over ? "the race should be over" : "the race is over too soon");
  }
  if (stage_ >= Stage::kLeaving) {
    return;
  }
  if (over) {
    counts_.races++;
    counts_.wins += wins_[size_t(racer())] > wins_[size_t(1 - racer())] ? 1 : 0;
    SaveRecording();
    Enter(Stage::kResults);
    return;
  }
  round_++;
  said_loaded_ = false;
  seen_.clear();
  first_seen_.reset();
  last_number_.reset();
  Enter(Stage::kLoading);
}

// --- Ranked matches ---

void Player::OnRecord(const net::Record& record) {
  record_ = record;
  Say("our record: " + TextOf(record));
}

void Player::Expect(uint32_t battles, uint32_t wins, uint32_t points) {
  expected_ = before_;
  expected_->battles = std::min(net::kMostBattles, expected_->battles + battles);
  expected_->wins = std::min(net::kMostBattles, expected_->wins + wins);
  expected_->points = std::min(net::kMostPoints, expected_->points + points);
}

bool Player::Counted() const {
  return !expected_ || (record_ && record_->battles == expected_->battles &&
                        record_->wins == expected_->wins && record_->points == expected_->points);
}

uint32_t Player::Earned(bool forfeit) const {
  net::Tally tally = tally_;
  if (forfeit) {
    // The win's 300 whatever the rounds so far: as three more rounds won, and
    // none for having won more. Without a finished round the SP rate is 100%.
    tally.own_wins += 3;
    tally.opponent_wins = tally.own_wins;
    tally.rounds = std::max(1u, tally.rounds);
  }
  return net::PointsEarned(tally, before_.points, opponent_.record.points);
}

void Player::OnRankedResult(const net::RankedResult& result) {
  const bool leaving = stage_ == Stage::kLeaving;  // it crossed our Leave
  if (!options_.rules.ranked || result.race != race_ || result_in_ || !began_ ||
      (!leaving && result.forfeit ? stage_ < Stage::kLoading || stage_ > Stage::kReported
                                  : !leaving && stage_ != Stage::kResults)) {
    Fail("a ranked result out of turn");
    return;
  }
  result_in_ = true;
  in_match_ = false;
  const uint32_t earned = result.points[size_t(racer())];
  const Winner mine = options_.host ? Winner::kHost : Winner::kGuest;
  Say(Text("ranked result: %s%s, points %u and %u", NameOf(result.winner),
           result.forfeit ? ", the other left" : "", result.points[0], result.points[1]));
  const Winner by_rounds = wins_[0] == wins_[1]  ? Winner::kDraw
                           : wins_[0] > wins_[1] ? Winner::kHost
                                                 : Winner::kGuest;
  if (!leaving && result.winner != (result.forfeit ? mine : by_rounds)) {
    Fail("the ranked result has the wrong winner");
    return;
  }
  if (result.forfeit && result.points[size_t(1 - racer())] != 0) {
    Fail("the one who left earned points");
    return;
  }
  if (!leaving && tally_sure_ && earned != Earned(result.forfeit != 0)) {
    Fail(Text("%u points earned, by our count %u", earned, Earned(result.forfeit != 0)));
    return;
  }
  Expect(1, result.winner == mine ? 1 : 0, earned);
  counts_.ranked++;
  counts_.points += earned;
}

void Player::OnBoard(const net::Board& board) {
  if (board_asked_ == 0 || board.request != board_asked_) {
    Fail("a leaderboard nobody asked for");
    return;
  }
  board_asked_ = 0;
  for (size_t i = 0; i < board.rows.size(); i++) {
    const net::Record& record = board.rows[i].record;
    if (record.rank != board_.size() + 1 || record.rank > board.total ||
        (i != 0 && record.points > board.rows[i - 1].record.points)) {
      trouble_ = "the leaderboard is out of order";
      Say("TROUBLE: " + trouble_);
      return;
    }
    board_.push_back(board.rows[i]);
  }
  if (board.rows.size() == net::kMostBoardRows && board_.size() < std::min<size_t>(board.total, options_.board)) {
    return;  // LeavingTick asks for more
  }
  board_.resize(std::min(board_.size(), options_.board));
  board_done_ = true;
  Say(Text("the leaderboard has %u players", board.total));
  for (const net::Player& player : board_) {
    Say(Text("%6u. %-15s %s", player.record.rank, player.name.c_str(),
             TextOf(player.record).c_str()));
  }
}

void Player::SaveRecording() {
  if (options_.record.empty() || recording_.updates.empty()) {
    return;
  }
  const size_t count = recording_.updates.size();
  const bool saved = recording_.Save(options_.record);
  recording_.updates.clear();
  if (saved) {
    Say(Text("saved %zu updates of the opponent's drive", count));
  } else if (trouble_.empty()) {
    trouble_ = "couldn't save the drive";
    Say("TROUBLE: " + trouble_);
  }
}

}  // namespace fake_player
