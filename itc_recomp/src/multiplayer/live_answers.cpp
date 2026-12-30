#include "multiplayer/live_answers.h"

#include <algorithm>
#include <bit>
#include <optional>
#include <vector>

#include "base/log.h"
#include "guest.h"
#include "memory/c_runtime_heap.h"
#include "multiplayer/net/ranking.h"
#include "multiplayer/net/socket.h"
#include "schema/mode_tick.h"
#include "schema/system_services.h"

namespace multiplayer::live {

namespace {

using guest::LoadU32;
using guest::LoadU64;
using guest::LoadU8;
using guest::StoreU16;
using guest::StoreU32;
using guest::StoreU64;

using G = schema::SystemServicesGlobals;

constexpr uint32_t kNameCharacters = 15;
constexpr uint32_t kNameBytes = 32;

// The session object.
constexpr uint32_t kHandle = 0;
constexpr uint32_t kIsHost = 4;
constexpr uint32_t kFlags = 80;
constexpr uint32_t kErrorText = 88;
constexpr uint32_t kOverlapped = 92;
constexpr uint32_t kOverlappedBytes = 28;
constexpr uint32_t kPublicSlots = 120;
constexpr uint32_t kPrivateSlots = 124;
constexpr uint32_t kPublicUsed = 128;
constexpr uint32_t kPrivateUsed = 132;
constexpr uint32_t kArbitrationResults = 136;
constexpr uint32_t kState = 140;

// Always: with a handle, the session's destructor at exit would ask Live.
constexpr uint32_t kNoHandle = 0xFFFFFFFF;
constexpr uint32_t kHostFlag = 1;
// The flags a change may set: arbitration, and who may join.
constexpr uint32_t kChangeableFlags = 0x710;

// A player record (the user table's layout).
constexpr uint32_t kUserCount = 12;
constexpr uint32_t kSkillMean = 192;
constexpr uint32_t kSkillDeviation = 224;
constexpr uint32_t kInvited = 292;
constexpr uint32_t kPoints = 332;
constexpr uint32_t kBattles = 348;
constexpr uint32_t kWins = 364;
constexpr uint32_t kMostUsers = 4;

constexpr uint32_t kSharedOverlapped = 0x826C6080;
constexpr uint32_t kBoardResults = 0x826C6AD4;
constexpr uint32_t kBoardWasRead = 0x826C6AE4;
constexpr uint32_t kBattleBoard = 18;

constexpr uint32_t kPending = 997;
constexpr uint32_t kRequestError = 24;  // the overlapped's extended error
constexpr uint32_t kFailed = 0x80004005;

// XUSER_STATS_READ_RESULTS: a count of views and their address; a view: its
// id, the board's rows in all, the rows here and their address; the rows, each
// with three columns.
constexpr uint32_t kResultsBytes = 8;
constexpr uint32_t kViewBytes = 16;
constexpr uint32_t kRowBytes = 48;
constexpr uint32_t kRowRank = 8;
constexpr uint32_t kRowPoints = 16;  // 64-bit
constexpr uint32_t kRowName = 24;    // 16 bytes
constexpr uint32_t kRowNameBytes = 16;
constexpr uint32_t kRowColumnCount = 40;
constexpr uint32_t kRowColumns = 44;
constexpr uint32_t kColumns = 3;  // wins, battles, the car's maker
constexpr uint32_t kColumnBytes = 24;
constexpr uint32_t kColumnType = 8;
constexpr uint32_t kColumnValue = 16;
constexpr uint8_t kInt32 = 1;
constexpr uint8_t kInt64 = 2;

// Longer than the session's own limits: only for a read it forgot.
constexpr net::Micros kLongestRead = 30'000'000;
constexpr uint32_t kRowsAbove = 49;  // of the own one, in ReadOwnRow

constexpr uint32_t kOwnRank = 0x82816120;
constexpr uint32_t kOwnAverage = 0x82816124;
constexpr uint32_t kOwnMaker = 0x82816128;

void Clear(uint32_t address, uint32_t bytes) {
  for (uint32_t i = 0; i < bytes; i++) {
    guest::StoreU8(address + i, 0);
  }
}

void StoreDouble(uint32_t address, double value) {
  StoreU64(address, std::bit_cast<uint64_t>(value));
}

void StoreName(uint32_t address, std::string_view name) {
  Clear(address, kNameBytes);
  const uint32_t characters = std::min(uint32_t(name.size()), kNameCharacters);
  for (uint32_t i = 0; i < characters; i++) {
    StoreU16(address + 2 * i, uint8_t(name[i]));
  }
}

uint32_t Users(uint32_t player_record) {
  return std::min<uint32_t>(LoadU8(player_record + kUserCount), kMostUsers);
}

// The last read.
struct Read {
  Progress progress = Progress::kNone;
  uint32_t first = 1;
  net::Micros since = 0;
  net::Record own;  // once done
  uint32_t own_maker = 0;
};
Read g_read;

void WriteColumn(uint32_t column, uint32_t id, uint8_t type, uint32_t value) {
  StoreU16(column, uint16_t(id));
  guest::StoreU8(column + kColumnType, type);
  if (type == kInt64) {
    StoreU64(column + kColumnValue, value);
  } else {
    StoreU32(column + kColumnValue, value);
  }
}

// The results at [0x826C6AD4], in place of the last ones. False without memory:
// then there are none.
bool WriteResults(uint32_t total, uint32_t first, const std::vector<net::Player>& rows) {
  if (const uint32_t old = LoadU32(kBoardResults)) {
    memory::crt::OperatorDeleteArray(old);
    StoreU32(kBoardResults, 0);
  }
  const uint32_t count = std::min(uint32_t(rows.size()), uint32_t(net::kMostBoardRows));
  const uint32_t bytes =
      kResultsBytes + kViewBytes + count * (kRowBytes + kColumns * kColumnBytes);
  const std::optional<uint32_t> results = memory::crt::OperatorNewArray(bytes);
  if (!results) {
    ITC_LOG_ERROR("multiplayer: no memory for the leaderboard's {} rows", count);
    return false;
  }
  Clear(*results, bytes);
  const uint32_t view = *results + kResultsBytes;
  const uint32_t first_row = view + kViewBytes;
  const uint32_t first_column = first_row + count * kRowBytes;
  StoreU32(*results, 1);
  StoreU32(*results + 4, view);
  StoreU32(view, kBattleBoard);
  StoreU32(view + 4, total);
  StoreU32(view + 8, count);
  StoreU32(view + 12, count != 0 ? first_row : 0);
  for (uint32_t i = 0; i < count; i++) {
    const net::Player& player = rows[i];
    const uint32_t row = first_row + i * kRowBytes;
    const uint32_t columns = first_column + i * kColumns * kColumnBytes;
    StoreU64(row, player.id);
    StoreU32(row + kRowRank, first + i);
    StoreU64(row + kRowPoints, player.record.points);
    const uint32_t characters = std::min(uint32_t(player.name.size()), kRowNameBytes - 1);
    for (uint32_t c = 0; c < characters; c++) {
      guest::StoreU8(row + kRowName + c, uint8_t(player.name[c]));
    }
    StoreU32(row + kRowColumnCount, kColumns);
    StoreU32(row + kRowColumns, columns);
    WriteColumn(columns, 1, kInt64, player.record.wins);
    WriteColumn(columns + kColumnBytes, 2, kInt64, player.record.battles);
    WriteColumn(columns + 2 * kColumnBytes, 3, kInt32, player.region);
  }
  StoreU32(kBoardResults, *results);
  return true;
}

void BeginRead(uint32_t first) {
  g_read = {.progress = Progress::kBusy, .first = std::max(first, 1u), .since = net::Now()};
  Clear(kSharedOverlapped, kOverlappedBytes);
  StoreU32(kSharedOverlapped, kPending);
  StoreU32(kBoardWasRead, 1);
  WriteResults(0, g_read.first, {});  // for a screen that draws meanwhile
  BoardStart(g_read.first, uint32_t(net::kMostBoardRows));
}

void FailRead() {
  g_read.progress = Progress::kFailed;
  StoreU32(kSharedOverlapped + kRequestError, kFailed);
  StoreU32(kSharedOverlapped, kFailed);
}

void SetState(uint32_t session, SessionState state) {
  StoreU32(session + kState, uint32_t(state));
}

}  // namespace

void SignInAs(const Identity& identity) {
  const schema::NetUserTable table(G::user_table_address());
  StoreU64(table.address, identity.machine_id);
  StoreName(table.names_address(), identity.name);
  StoreU64(table.xuids_address(), identity.xuid);
  StoreName(schema::ModeTickGlobals::last_name_address(), identity.name);
  G::set_live_mask(identity.on_live ? 1u << G::first_user() : 0);
}

SessionEvent RequestSessionState(uint32_t session, SessionState state, bool invited) {
  // What the state being left kept.
  switch (SessionState(LoadU32(session + kState))) {
    case SessionState::kRacing:
    case SessionState::kEnded:
      StoreU32(session + kPublicUsed, 0);
      StoreU32(session + kPrivateUsed, 0);
      StoreU32(session + kErrorText, 0);
      break;
    case SessionState::kArbitrated:
      if (const uint32_t results = LoadU32(session + kArbitrationResults)) {
        memory::crt::OperatorDeleteArray(results);
        StoreU32(session + kArbitrationResults, 0);
      }
      break;
    default:
      break;
  }
  Clear(session + kOverlapped, kOverlappedBytes);  // nothing is under way
  switch (state) {
    case SessionState::kCreating:
      StoreU32(session + kPublicSlots, invited ? 0 : 1);
      StoreU32(session + kPrivateSlots, invited ? 2 : 1);
      StoreU32(session + kPublicUsed, 0);
      StoreU32(session + kPrivateUsed, 0);
      StoreU32(session + kHandle, kNoHandle);
      if (LoadU32(session + kIsHost) != 0) {
        StoreU32(session + kFlags, LoadU32(session + kFlags) | kHostFlag);
      }
      SetState(session, SessionState::kIdle);
      return SessionEvent::kCreated;
    case SessionState::kArbitrating:
      SetState(session, SessionState::kArbitrated);
      return SessionEvent::kArbitrated;
    case SessionState::kStarting:
      SetState(session, SessionState::kRacing);
      return SessionEvent::kStarted;
    case SessionState::kEnding:
      SetState(session, SessionState::kEnded);
      return SessionEvent::kEnded;
    case SessionState::kDeleting:
      StoreU32(session + kHandle, kNoHandle);
      SetState(session, SessionState::kNone);
      return SessionEvent::kDeleted;
    default:
      SetState(session, state);
      return SessionEvent::kNone;
  }
}

SessionEvent ModifySession(uint32_t session, uint32_t flags) {
  const uint32_t state = LoadU32(session + kState);
  if (state < uint32_t(SessionState::kIdle) || state > uint32_t(SessionState::kModifying)) {
    return SessionEvent::kNone;
  }
  StoreU32(session + kFlags,
           (LoadU32(session + kFlags) & ~kChangeableFlags) | (flags & kChangeableFlags));
  SetState(session, SessionState::kIdle);
  return SessionEvent::kModified;
}

void JoinSession(uint32_t session, uint32_t player_record) {
  const uint32_t users = LoadU8(player_record + kUserCount);
  if (LoadU32(player_record + kInvited) == 0) {
    StoreU32(session + kPublicUsed, LoadU32(session + kPublicUsed) + users);
    return;
  }
  StoreU32(session + kPrivateUsed, std::min(LoadU32(session + kPrivateUsed) + users,
                                            LoadU32(session + kPrivateSlots)));
}

void LeaveSession(uint32_t session, uint32_t player_record) {
  const uint32_t users = LoadU8(player_record + kUserCount);
  const uint32_t used =
      session + (LoadU32(player_record + kInvited) != 0 ? kPrivateUsed : kPublicUsed);
  // The original could go below 0 here.
  StoreU32(used, LoadU32(used) - std::min(users, LoadU32(used)));
}

void ReadSkill(uint32_t player_record) {
  for (uint32_t i = 0; i < Users(player_record); i++) {
    StoreDouble(player_record + kSkillMean + 8 * i, 3.0);
    StoreDouble(player_record + kSkillDeviation + 8 * i, 1.0);
  }
}

void ReadBoard(uint32_t first) { BeginRead(first); }

void ReadOwnRow() {
  // Offline still, the rank isn't known: then the record that comes with
  // logging in, before the rows, is as new as they are.
  const uint32_t rank = OwnRecord().rank;
  BeginRead(rank > kRowsAbove ? rank - kRowsAbove : 1);
}

Progress BoardRead() { return g_read.progress; }

void ReadTick() {
  if (g_read.progress == Progress::kBusy) {
    EndRead({BoardProgress(), Board(), OwnRecord(), net::Now()});
  }
}

void EndRead(const ReadNews& news) {
  if (g_read.progress != Progress::kBusy) {
    return;
  }
  if (news.progress == Progress::kBusy && news.now - g_read.since < kLongestRead) {
    // The session's search uses the same request, and may have written it.
    StoreU32(kSharedOverlapped, kPending);
    return;
  }
  if (news.progress != Progress::kDone) {
    ITC_LOG_WARN("multiplayer: the leaderboard couldn't be read{}",
                 news.progress == Progress::kBusy ? ": no answer" : "");
    FailRead();
    return;
  }
  const std::vector<net::Player>& rows = news.board.rows;
  const uint32_t total = std::max(
      news.board.total, rows.empty() ? 0 : g_read.first - 1 + uint32_t(rows.size()));
  if (!WriteResults(total, g_read.first, rows)) {
    FailRead();
    return;
  }
  // The own row, or for one the rows don't have the server's word on it. The
  // row is newer: others' matches move the own rank.
  g_read.own = news.own;
  g_read.own.rank = std::min(news.own.rank, total);
  g_read.own_maker = 0;
  const uint64_t own_id =
      LoadU64(schema::NetUserTable(G::user_table_address()).xuids_address());
  for (size_t i = 0; i < rows.size(); i++) {
    if (rows[i].id == own_id) {
      g_read.own = rows[i].record;
      g_read.own.rank = g_read.first + uint32_t(i);
      g_read.own_maker = rows[i].region;
      break;
    }
  }
  g_read.progress = Progress::kDone;
  StoreU32(kSharedOverlapped + kRequestError, 0);
  StoreU32(kSharedOverlapped, 0);
}

void TakeOwnRow() {
  const bool read = g_read.progress == Progress::kDone;
  const net::Record& record = read ? g_read.own : OwnRecord();
  const uint32_t own = G::user_table_address();  // one user, in the first slot
  StoreU32(own + kPoints, record.points);
  StoreU32(own + kBattles, record.battles);
  StoreU32(own + kWins, record.wins);
  StoreU32(kOwnRank, record.rank);
  StoreU32(kOwnAverage, net::AveragePoints(record));
  StoreU32(kOwnMaker, read ? g_read.own_maker : 0);
}

}  // namespace multiplayer::live
