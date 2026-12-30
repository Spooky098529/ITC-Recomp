#include "multiplayer/session.h"

#include <algorithm>
#include <bit>

#include "base/log.h"
#include "guest.h"
#include "helpers/clock.h"
#include "memory/c_runtime_heap.h"
#include "multiplayer/car_data.h"
#include "multiplayer/live_answers.h"
#include "multiplayer/net/ranking.h"
#include "multiplayer/net/socket.h"
#include "multiplayer/session_calls.h"
#include "multiplayer/session_core.h"

namespace multiplayer {

namespace {

using guest::LoadU32;
using guest::LoadU64;
using guest::StoreU16;
using guest::StoreU32;
using guest::StoreU64;
using guest::StoreU8;

// The original's globals (docs/networking/transport.md, "Globals").
constexpr uint32_t kWord = 0x826C6AA8;
constexpr uint32_t kSearchResults = 0x826C6AB0;
constexpr uint32_t kSearchRequest = 0x826C6080;  // an XOVERLAPPED
constexpr uint32_t kBoardRead = 0x826C6AE0;      // and the word after it
constexpr uint32_t kBoardResults = 0x826C6AD4;
constexpr uint32_t kGuestIsReady = 0x826C6AE8;
constexpr uint32_t kCarAskedAgain = 0x826C6AF8;  // 3 words
constexpr uint32_t kPeerLoaded = 0x826C6B04;     // and the word after it
constexpr uint32_t kPeerResult = 0x826C6B0C;
constexpr uint32_t kRaceCourse = 0x826C6B14;
constexpr uint32_t kMatchType = 0x826C6E14;
constexpr uint32_t kRankedMatch = 0;
constexpr uint32_t kPlayerMatch = 1;
constexpr uint32_t kSessionFlags = 0x826C7870;
constexpr uint32_t kPlayerFlags = 0x2E;  // presence, stats, matchmaking, peer network
constexpr uint32_t kRankedFlag = 0x10;   // arbitration
constexpr uint32_t kHostFlag = 1;
constexpr uint32_t kLevel = 0x826C728C;  // a ranked search's
constexpr uint32_t kCourse = 0x826C727C;
constexpr uint32_t kWinsNeeded = 0x826C7280;
constexpr uint32_t kOtherCars = 0x826C7284;
constexpr uint32_t kAskedAt = 0x826C72EC;
constexpr uint32_t kPeersBegin = 0x826C730C;
constexpr uint32_t kPeersEnd = 0x826C7310;
constexpr uint32_t kPeersCapacity = 0x826C7314;
constexpr uint32_t kHostRecord = 0x826C7318;
constexpr uint32_t kOwnRecord = 0x826C7670;  // the user table, one user in its first slot
constexpr uint32_t kOwnRank = 0x82816120;
constexpr uint32_t kOwnAverage = 0x82816124;
constexpr uint32_t kIsHost = 0x826C7824;
constexpr uint32_t kMatchToJoin = 0x826C7828;
constexpr uint32_t kErrorText = 0x826C7878;

// The race's words the original cleared as it started (state 0x1006).
constexpr uint32_t kPeerClock = 0x826C609C;
constexpr uint32_t kPeerPosition = 0x826C61A4;
constexpr uint32_t kPeerOrientation = 0x826C62B4;
constexpr uint32_t kPeerInput = 0x826C62CC;
constexpr uint32_t kPeerSp = 0x826C659C;
constexpr uint32_t kPeerVector = 0x826C6404;
constexpr uint32_t kRaceCounts[] = {0x826C6300, 0x826C60A0, 0x826C61B0, 0x826C6498};

// A player record.
constexpr uint32_t kRecordBytes = 384;
constexpr uint32_t kRecordAddress = 8;
constexpr uint32_t kRecordCount = 12;
constexpr uint32_t kRecordName = 14;
constexpr uint32_t kRecordXuid = 144;
constexpr uint32_t kRecordScores = 256;
constexpr uint32_t kRecordMaker = 316;
constexpr uint32_t kRecordPoints = 332;
constexpr uint32_t kRecordBattles = 348;
constexpr uint32_t kRecordWins = 364;

// The original's error texts (UTF-16).
constexpr uint32_t kTextHostLeft = 0x82008F94;
constexpr uint32_t kTextFull = 0x82009048;
constexpr uint32_t kTextGone = 0x82009070;
constexpr uint32_t kTextNoAddress = 0x820090B8;

// The states of others with work of their own (docs/networking/transport.md).
constexpr uint32_t kModeEntered = 2;  // a player match until the menu says otherwise
constexpr uint32_t kReadingBoard = 0xB;
constexpr uint32_t kTimeAttackCleared = 0x100E;
constexpr uint32_t kTimeAttackWords = 0x826C72D8;  // 4

constexpr uint32_t kPending = 997;
constexpr uint32_t kRequestError = 24;  // an XOVERLAPPED's extended error
constexpr uint32_t kFailed = 0x80004005;

void Clear(uint32_t address, uint32_t bytes) {
  for (uint32_t i = 0; i < bytes; i++) {
    StoreU8(address + i, 0);
  }
}

// A block kept for good: the original freed and made these again.
uint32_t Block(uint32_t bytes) {
  const uint32_t block = memory::crt::OperatorNewArray(bytes).value_or(0);
  if (block != 0) {
    Clear(block, bytes);
  } else {
    ITC_LOG_ERROR("multiplayer: no memory for {} bytes", bytes);
  }
  return block;
}

SessionCore& Core() {
  static SessionCore core({
      .send = [](const net::Bytes& message, bool reliable) { return SendBytes(message, reliable); },
      .own_car = [] { return OwnCar(); },
      .take_car = [](const CarBytes& car) { return TakeOpponentsCar(car); },
      .forget_car = [] { ClearOpponentsCar(); },
      .log = [](const std::string& text) { ITC_LOG_INFO("multiplayer: {}", text); },
  });
  return core;
}

// --- The search's results, as XSessionSearch gave them ---

constexpr uint32_t kEntryBytes = 92;
constexpr uint32_t kEntryPropertyCount = 76;
constexpr uint32_t kEntryContextCount = 80;
constexpr uint32_t kEntryProperties = 84;
constexpr uint32_t kEntryContexts = 88;
constexpr uint32_t kPropertyBytes = 24;
constexpr uint32_t kPropertyType = 8;
constexpr uint32_t kPropertyValue = 16;
constexpr uint8_t kInt32 = 1;
constexpr uint8_t kInt64 = 2;
constexpr uint32_t kProperties = 9;
constexpr uint32_t kCourseContext = 2;
constexpr uint32_t kOneResult = kEntryBytes + kProperties * kPropertyBytes + 8;
constexpr uint32_t kHeader = 8;  // the count, the entries' address

// Characters `first` to `first` + 7, packed as the original's property.
uint64_t NamePart(const std::string& name, size_t first) {
  uint64_t packed = 0;
  for (size_t i = first; i < first + 8; i++) {
    packed = packed << 8 | (i < name.size() ? uint8_t(name[i]) : 0);
  }
  return packed;
}

void WriteResult(uint32_t entry, uint32_t properties, const net::Listing& listing) {
  Clear(entry, kEntryBytes);
  StoreU64(entry, listing.match);  // the session's id: BeginJoin finds it at kMatchToJoin
  StoreU32(entry + kEntryPropertyCount, kProperties);
  StoreU32(entry + kEntryContextCount, 1);
  StoreU32(entry + kEntryProperties, properties);
  const uint32_t context = properties + kProperties * kPropertyBytes;
  StoreU32(entry + kEntryContexts, context);
  StoreU32(context, kCourseContext);
  StoreU32(context + 4, listing.rules.course);

  uint32_t at = properties;
  const auto add32 = [&](uint32_t id, uint32_t value) {
    Clear(at, kPropertyBytes);
    StoreU32(at, id);
    StoreU8(at + kPropertyType, kInt32);
    StoreU32(at + kPropertyValue, value);
    at += kPropertyBytes;
  };
  const auto add64 = [&](uint32_t id, uint64_t value) {
    Clear(at, kPropertyBytes);
    StoreU32(at, id);
    StoreU8(at + kPropertyType, kInt64);
    StoreU64(at + kPropertyValue, value);
    at += kPropertyBytes;
  };
  add32(0x1000000A, listing.rules.wins_needed);
  add32(0x10000007, listing.rules.other_cars);
  add32(0x10000002, listing.host.car_maker);
  add64(0x20000008, listing.host.record.points);
  add64(0x20000005, listing.host.record.battles);
  add64(0x20000004, listing.host.record.wins);
  add64(0x20000010, NamePart(listing.host.name, 0));
  add64(0x20000011, NamePart(listing.host.name, 8));
  add64(0x20000012, listing.host.id);
}

void WriteResults(const std::vector<net::Listing>& listings) {
  static const uint32_t block = Block(kHeader + uint32_t(net::kMostListings) * kOneResult);
  if (block == 0) {
    return;
  }
  const uint32_t entries = block + kHeader;
  const uint32_t properties = entries + uint32_t(net::kMostListings) * kEntryBytes;
  const uint32_t count = uint32_t(std::min(listings.size(), net::kMostListings));
  for (uint32_t i = 0; i < count; i++) {
    WriteResult(entries + i * kEntryBytes, properties + i * (kOneResult - kEntryBytes),
                listings[i]);
  }
  StoreU32(block, count);
  StoreU32(block + 4, entries);
  StoreU32(kSearchResults, block);
}

// --- The players ---

void WriteRecord(uint32_t record, const net::Player& player) {
  Clear(record, kRecordBytes);
  StoreU64(record, player.id);
  StoreU32(record + kRecordAddress, 1);  // not an address: only tested for 0
  StoreU8(record + kRecordCount, 1);
  for (uint32_t i = 0; i < player.name.size() && i < net::kMostNameBytes; i++) {
    StoreU16(record + kRecordName + 2 * i, uint8_t(player.name[i]));
  }
  StoreU64(record + kRecordXuid, player.id);
  StoreU32(record + kRecordMaker, player.car_maker);
  StoreU32(record + kRecordPoints, player.record.points);
  StoreU32(record + kRecordBattles, player.record.battles);
  StoreU32(record + kRecordWins, player.record.wins);
}

net::Player OwnPlayer() {
  net::Player own;
  own.name = PlayerName();
  own.car_maker = uint8_t(std::min(LoadU32(kOwnRecord + kRecordMaker), 255u));
  own.record = Core().own_record();  // the server has its own word for it
  return own;
}

void WriteOwnRecord(const net::Record& record) {
  StoreU32(kOwnRecord + kRecordPoints, record.points);
  StoreU32(kOwnRecord + kRecordBattles, record.battles);
  StoreU32(kOwnRecord + kRecordWins, record.wins);
  StoreU32(kOwnRank, record.rank);
  StoreU32(kOwnAverage, net::AveragePoints(record));
}

void WriteMatchType(bool ranked, bool host) {
  StoreU32(kMatchType, ranked ? kRankedMatch : kPlayerMatch);
  StoreU32(kSessionFlags,
           kPlayerFlags | (ranked ? kRankedFlag : 0) | (host ? kHostFlag : 0));
}

// The host's list of peers holds one; the guest has the host's record.
void WriteOpponent(const SessionCore& core) {
  static const uint32_t peer = Block(kRecordBytes);
  // A ranked race's result screens still read them once the match is over.
  const bool here = core.opponent_here() || core.ranked_result().has_value();
  const bool peer_here = here && core.host() && peer != 0;
  if (peer_here) {
    WriteRecord(peer, core.opponent());
  }
  StoreU32(kPeersBegin, peer);
  StoreU32(kPeersEnd, peer_here ? peer + kRecordBytes : peer);
  StoreU32(kPeersCapacity, peer + (peer != 0 ? kRecordBytes : 0));
  if (here && !core.host()) {
    WriteRecord(kHostRecord, core.opponent());
  } else if (!core.ended()) {
    Clear(kHostRecord, kRecordBytes);
  }
}

// --- What changed, into the globals ---

void WriteStarted(const SessionCore& core) {
  StoreU32(kIsHost, core.host());
  WriteMatchType(core.ranked(), core.host());
  StoreU32(kAskedAt, helpers::TickCount());
  Clear(kCarAskedAgain, 12);
  Clear(kPeerLoaded, 8);
  Clear(kPeerResult, 6);
  StoreU32(kRaceCourse, 0);
  for (const uint32_t count : kRaceCounts) {
    StoreU32(count, 0);
  }
}

void WriteRules(const net::Rules& rules) {
  StoreU32(kCourse, rules.course);
  StoreU32(kWinsNeeded, rules.wins_needed);
  StoreU32(kOtherCars, rules.other_cars);
}

void WriteRace(const SessionCore& core) {
  StoreU32(kRaceCourse, core.setup().course);
  StoreU32(kWinsNeeded, core.setup().wins_needed);
  Clear(kHostRecord + kRecordScores, 16);
  Clear(kOwnRecord + kRecordScores, 16);
  if (const uint32_t peer = LoadU32(kPeersBegin); peer != LoadU32(kPeersEnd)) {
    Clear(peer + kRecordScores, 16);
  }
  StoreU32(kPeerSp, uint32_t(-2));
  StoreU32(kPeerClock, uint32_t(-1));
  Clear(kPeerPosition, 12);
  Clear(kPeerOrientation, 16);
  Clear(kPeerVector, 12);
  Clear(kPeerInput, 20);
  StoreU32(kPeerLoaded, 0);
  StoreU8(kPeerResult, 0xFF);
}

uint32_t ErrorText(const SessionCore& core) {
  if (!core.ended()) {
    return 0;
  }
  switch (core.trouble()) {
    case Trouble::kNone: return 0;  // a ranked match that's over
    case Trouble::kFull: return kTextFull;
    case Trouble::kGone: return kTextGone;
    case Trouble::kOffline:
    case Trouble::kNoAnswer:
    case Trouble::kRefused: return kTextNoAddress;
    default: return kTextHostLeft;
  }
}

void WriteSearch(const SessionCore& core) {
  WriteResults(core.results());
  const Progress progress = core.search_progress();
  StoreU32(kSearchRequest + kRequestError, progress == Progress::kFailed ? kFailed : 0);
  StoreU32(kSearchRequest, progress == Progress::kBusy ? kPending : 0);
}

void Publish() {
  SessionCore& core = Core();
  const uint32_t changes = core.Changes();
  if (changes == 0) {
    return;
  }
  if (changes & SessionCore::kStarted) {
    WriteStarted(core);
  }
  if (changes & SessionCore::kSearch) {
    WriteSearch(core);
  }
  if (changes & SessionCore::kOpponent) {
    WriteOpponent(core);
  }
  if (changes & SessionCore::kRules) {
    WriteRules(core.rules());
    WriteMatchType(core.ranked(), core.host());
  }
  if (changes & SessionCore::kReady) {
    StoreU32(kGuestIsReady, core.ready());
  }
  if (changes & SessionCore::kRace) {
    WriteRace(core);
  }
  if (changes & SessionCore::kOwnRecord) {
    WriteOwnRecord(core.own_record());
  }
  if (changes & SessionCore::kError) {
    StoreU32(kErrorText, ErrorText(core));
  }
  if (changes & SessionCore::kWord) {
    StoreU32(kWord, core.word());
  }
}

void Connect() {
  if (State() != Online::kYes) {
    GoOnline();
  }
  Core().Tick(State(), net::Now());
}

net::Rules RulesFromGlobals() {
  net::Rules rules;
  rules.course = uint8_t(std::min<uint32_t>(LoadU32(kCourse), net::kAnyCourse));
  rules.wins_needed =
      uint8_t(std::clamp<uint32_t>(LoadU32(kWinsNeeded), 1, net::kMostWinsNeeded));
  rules.ranked = LoadU32(kMatchType) == kRankedMatch;
  return rules;
}

// For any course and rules; a ranked match only when that's what was chosen.
net::Search SearchForAny() {
  net::Search search;
  search.ranked = LoadU32(kMatchType) == kRankedMatch;
  return search;
}

net::Search SearchFromGlobals() {
  net::Search search;
  search.course = uint8_t(std::min<uint32_t>(LoadU32(kCourse), net::kAnyCourse));
  search.wins_needed = uint8_t(std::min<uint32_t>(LoadU32(kWinsNeeded), net::kMostWinsNeeded));
  search.other_cars = uint8_t(std::min<uint32_t>(LoadU32(kOtherCars), 2));
  search.ranked = LoadU32(kMatchType) == kRankedMatch;
  if (search.ranked != 0) {
    search.level = net::Level(std::min(LoadU32(kLevel), uint32_t(net::Level::kLower)));
  }
  return search;
}

}  // namespace

void SessionTick() {
  SessionCore& core = Core();
  while (const std::optional<Event> event = NextEvent()) {
    core.Take(*event);
  }
  core.Tick(State(), net::Now());
  Publish();
}

Trouble WhatWentWrong() { return Core().trouble(); }

void SearchStart(const net::Search& search) {
  Connect();
  Core().SearchStart(search);
  WriteMatchType(search.ranked != 0, false);
  Publish();
}

Progress SearchProgress() { return Core().search_progress(); }

void HostStart(const net::Rules& rules) {
  Connect();
  Core().HostStart(OwnPlayer(), rules);
  Publish();
}

void JoinStart(uint32_t result) {
  const std::vector<net::Listing>& results = Core().results();
  // An index past the end: a match there never is, so it fails as one gone.
  const uint64_t match = result < results.size() ? results[result].match : 0;
  Connect();
  Core().JoinStart(OwnPlayer(), match);
  Publish();
}

Progress HostOrJoinProgress() { return Core().join_progress(); }

void ChangeRules(const net::Rules& rules) {
  Core().ChangeRules(rules);
  Publish();
}

void SendOwnCar() {
  Core().SendOwnCar();
  Publish();
}

void SetReady(bool ready) {
  Core().SetReady(ready);
  Publish();
}

void StartRace() { Core().StartRace(); }

bool RaceIsSet() { return Core().in_session() && Core().setup().race != 0; }

void LeaveSession() {
  Core().Leave();
  Publish();
}

bool InSession() { return Core().in_session(); }
bool IsHost() { return Core().host(); }
bool OpponentIsHere() { return Core().opponent_here(); }
bool OpponentIsReady() { return Core().opponent_here() && Core().ready(); }
bool OpponentsCarIsHere() { return Core().opponent_here() && Core().opponents_car(); }
const net::Player& Opponent() { return Core().opponent(); }

uint32_t Race() { return Core().setup().race; }
const net::RaceSetup& Setup() { return Core().setup(); }

void SendLoaded(uint8_t round) {
  Core().SendLoaded(round);
  Publish();
}

std::optional<net::Micros> RoundStartsAt(uint8_t round) { return Core().StartOf(round); }

void SendCarUpdate(net::CarUpdate update) { Core().SendCarUpdate(update); }

std::optional<net::CarUpdate> NextOpponentUpdate(uint8_t round) {
  return Core().NextOpponentUpdate(round);
}

void SendRoundReport(uint8_t round, net::Winner winner, uint32_t own_sp,
                     uint32_t route_position) {
  Core().SendRoundReport(round, winner, own_sp, route_position, ServerNow());
}

std::optional<net::RoundResult> ResultOf(uint8_t round) { return Core().ResultOf(round); }

bool IsRanked() { return Core().ranked(); }
const net::Record& OwnRecord() { return Core().own_record(); }
std::optional<net::RankedResult> RankedOutcome() { return Core().ranked_result(); }

void BoardStart(uint32_t first, uint32_t count) {
  Connect();
  Core().BoardStart(first, count);
}

Progress BoardProgress() { return Core().board_progress(); }
const net::Board& Board() { return Core().board(); }

void BackToLobby() {
  Core().BackToLobby();
  Publish();
}

namespace calls {

void SetState(uint32_t state) {
  if (LoadU32(kWord) == kReadingBoard) {
    if (const uint32_t results = LoadU32(kBoardResults)) {
      memory::crt::OperatorDeleteArray(results);
      StoreU32(kBoardResults, 0);
    }
  }
  switch (state) {
    case state_word::kNone:
      Core().Leave();
      break;
    case kModeEntered:
      WriteMatchType(false, false);
      break;
    case state_word::kHosting:
      HostStart(RulesFromGlobals());
      return;
    case state_word::kSearchingAny:
      SearchStart(SearchForAny());
      return;
    case state_word::kSearching:
      SearchStart(SearchFromGlobals());
      return;
    case state_word::kLeaving:
      LeaveSession();
      return;
    case kReadingBoard:
      Clear(kBoardRead, 8);
      live::ReadBoard();
      break;
    case kTimeAttackCleared:
      Clear(kTimeAttackWords, 16);
      break;
    default:
      break;
  }
  Core().SetWord(state);
  Publish();
}

void BeginJoin() {
  const uint64_t match = LoadU64(kMatchToJoin);
  Connect();
  Core().JoinStart(OwnPlayer(), match);
  Publish();
}

void PublishRules() { ChangeRules(RulesFromGlobals()); }

void Receive() {
  Update();
  SessionTick();
}

}  // namespace calls

}  // namespace multiplayer
