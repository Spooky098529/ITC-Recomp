// What Xbox Live answered (src/multiplayer/live_answers.cpp,
// docs/networking/live-services.md), on the game's own globals.

#include "unit_tests/framework.h"

#include "guest.h"
#include "memory/c_runtime_heap.h"
#include "multiplayer/live_answers.h"
#include "multiplayer/net/socket.h"

#include <bit>
#include <cstdint>
#include <string>
#include <vector>

namespace unit_tests {
namespace {

namespace live = multiplayer::live;
namespace net = multiplayer::net;
using multiplayer::Progress;
using live::SessionEvent;
using live::SessionState;

constexpr uint32_t kUserTable = 0x826C7670;
constexpr uint32_t kRecordBytes = 384;
constexpr uint32_t kSessionBytes = 144;
constexpr uint32_t kFirstUser = 0x82618B84;
constexpr uint32_t kLiveMask = 0x826C795C;
constexpr uint32_t kWatchName = 0x826BAB1C;
constexpr uint32_t kBoard = 0x826C6AD4;
constexpr uint32_t kRequest = 0x826C6080;
constexpr uint32_t kPending = 997;
constexpr uint32_t kOwnRank = 0x82816120;
constexpr uint32_t kOwnAverage = 0x82816124;
constexpr uint64_t kOwnId = 1000;

// The globals the answers write, put back after a test.
class KeepGlobals {
 public:
  KeepGlobals() {
    for (const Range& range : kRanges) {
      for (uint32_t i = 0; i < range.bytes; i++) {
        old_.push_back(guest::LoadU8(range.address + i));
        guest::StoreU8(range.address + i, 0);
      }
    }
  }
  ~KeepGlobals() {
    size_t at = 0;
    for (const Range& range : kRanges) {
      for (uint32_t i = 0; i < range.bytes; i++) {
        guest::StoreU8(range.address + i, old_[at++]);
      }
    }
  }

 private:
  struct Range {
    uint32_t address, bytes;
  };
  static constexpr Range kRanges[] = {
      {kUserTable, kRecordBytes}, {live::kSession, kSessionBytes}, {0x826C795C, 4},
      {kWatchName, 32},           {0x826C6080, 28},                {kBoard, 20},
      {0x82816120, 12},           {kFirstUser, 4}};
  std::vector<uint8_t> old_;
};

std::string NameAt(uint32_t address) {
  std::string name;
  for (uint32_t i = 0; i < 16; i++) {
    const uint16_t c = guest::LoadU16(address + 2 * i);
    if (c == 0) {
      return name;
    }
    name += char(c);
  }
  return name + " (no end)";
}

uint32_t Session(uint32_t offset) { return guest::LoadU32(live::kSession + offset); }

SessionEvent Request(SessionState state) {
  return live::RequestSessionState(live::kSession, state, false);
}

}  // namespace

TEST(live_sign_in_and_out) {
  KeepGlobals keep;
  live::SignInAs({"Racer", 0x0123456789ABCDEFull, 0x0123456789ABCDEFull, true});
  CHECK(NameAt(kUserTable + 14) == "Racer", "the user table's name");
  CHECK(NameAt(kWatchName) == "Racer", "the sign-in watch's name");
  CHECK_EQ(guest::LoadU64(kUserTable + 144), 0x0123456789ABCDEFull, "the XUID");
  CHECK_EQ(guest::LoadU64(kUserTable), 0x0123456789ABCDEFull, "the machine id");
  CHECK_EQ(guest::LoadU32(kLiveMask), 1, "on Live");
  // A name too long keeps its end, and doesn't reach the next user's.
  live::SignInAs({"ABCDEFGHIJKLMNOPQRSTUVWXYZ", 5, 0, false});
  CHECK(NameAt(kUserTable + 14) == "ABCDEFGHIJKLMNO", "15 characters at most");
  CHECK_EQ(guest::LoadU16(kUserTable + 14 + 32), 0, "the second user's name");
  CHECK_EQ(guest::LoadU32(kLiveMask), 0, "off Live");
  // A shorter one leaves nothing of the longer.
  live::SignInAs({"X", 5, 0, false});
  CHECK_EQ(guest::LoadU16(kUserTable + 14 + 4), 0, "the old name cleared");
}

TEST(live_session_through_a_match) {
  KeepGlobals keep;
  guest::StoreU32(live::kSession + 4, 1);  // the host
  guest::StoreU32(live::kSession + 80, 0x2E);
  CHECK(Request(SessionState::kCreating) == SessionEvent::kCreated, "created");
  CHECK_EQ(Session(140), uint32_t(SessionState::kIdle), "idle");
  CHECK_EQ(Session(80), 0x2F, "the host's flag");
  CHECK_EQ(Session(120), 1, "public slots");
  CHECK_EQ(Session(124), 1, "private slots");

  // The host in the private slot, the guest in the public one.
  guest::StoreU8(kUserTable + 12, 1);
  guest::StoreU32(kUserTable + 292, 1);
  live::JoinSession(live::kSession, kUserTable);
  guest::StoreU32(kUserTable + 292, 0);
  live::JoinSession(live::kSession, kUserTable);
  CHECK_EQ(Session(128), 1, "public slots used");
  CHECK_EQ(Session(132), 1, "private slots used");
  live::LeaveSession(live::kSession, kUserTable);
  live::LeaveSession(live::kSession, kUserTable);
  CHECK_EQ(Session(128), 0, "never below none");

  CHECK(live::ModifySession(live::kSession, 0x710) == SessionEvent::kModified, "modified");
  CHECK_EQ(Session(80), 0x73F, "the flags that can change");
  CHECK(Request(SessionState::kStarting) == SessionEvent::kStarted, "started");
  CHECK_EQ(Session(140), uint32_t(SessionState::kRacing), "racing");
  CHECK(Request(SessionState::kEnding) == SessionEvent::kEnded, "ended");
  CHECK_EQ(Session(132), 0, "the slots empty after a race");
  CHECK(Request(SessionState::kDeleting) == SessionEvent::kDeleted, "deleted");
  CHECK_EQ(Session(140), uint32_t(SessionState::kNone), "none");
  CHECK_EQ(Session(0), 0xFFFFFFFF, "no handle");
  CHECK(live::ModifySession(live::kSession, 0) == SessionEvent::kNone, "nothing to modify");
}

namespace {

net::Player Racer(uint64_t id, uint32_t points, uint32_t wins, uint32_t battles) {
  net::Player player;
  player.id = id;
  player.name = "Racer" + std::to_string(id);
  player.region = uint8_t(id % 10);
  player.record = {uint32_t(id), points, wins, battles};
  return player;
}

void End(Progress progress, const net::Board& board = {}, const net::Record& own = {},
         net::Micros later = 0) {
  live::EndRead({progress, board, own, net::Now() + later});
}

uint32_t View() { return guest::LoadU32(guest::LoadU32(kBoard) + 4); }
uint32_t Row(uint32_t i) { return guest::LoadU32(View() + 12) + 48 * i; }
// As sub_82295700 answers: negative for a failed request.
int32_t RequestError() { return int32_t(guest::LoadU32(kRequest + 24)); }

void FreeBoard() {
  CHECK(memory::crt::OperatorDeleteArray(guest::LoadU32(kBoard)), "the game can free them");
}

}  // namespace

TEST(live_board_rows_as_the_screens_read_them) {
  KeepGlobals keep;
  live::ReadBoard(101);
  CHECK_EQ(guest::LoadU32(kRequest), kPending, "under way");
  CHECK_EQ(guest::LoadU32(View() + 8), 0, "no rows meanwhile");
  End(Progress::kBusy);
  CHECK(live::BoardRead() == Progress::kBusy, "waits");
  net::Board board;
  board.total = 5000;
  for (uint32_t i = 0; i < 100; i++) {
    board.rows.push_back(Racer(101 + i, 9'000'000 - i, 40, 50));
  }
  board.rows[99].name = "ABCDEFGHIJKLMNO";  // the longest
  End(Progress::kDone, board);
  CHECK(live::BoardRead() == Progress::kDone, "done");
  CHECK_EQ(guest::LoadU32(kRequest), 0, "the request is done");
  CHECK_EQ(RequestError(), 0, "without an error");
  CHECK_EQ(guest::LoadU32(guest::LoadU32(kBoard)), 1, "one view");
  CHECK_EQ(guest::LoadU32(View()), 18, "the battle's");
  CHECK_EQ(guest::LoadU32(View() + 4), 5000, "all the board's rows");
  CHECK_EQ(guest::LoadU32(View() + 8), 100, "the rows here");
  for (const uint32_t i : {0u, 99u}) {
    const uint32_t row = Row(i);
    const uint32_t columns = guest::LoadU32(row + 44);
    CHECK_EQ(guest::LoadU64(row), 101 + i, "the id");
    CHECK_EQ(guest::LoadU32(row + 8), 101 + i, "the rank");
    CHECK_EQ(guest::LoadU64(row + 16), 9'000'000 - i, "the points");
    CHECK_EQ(guest::LoadU64(columns + 16), 40, "the wins");
    CHECK_EQ(guest::LoadU64(columns + 40), 50, "the battles");
    CHECK_EQ(guest::LoadU32(columns + 64), (101 + i) % 10, "the maker");
  }
  std::string name;
  for (uint32_t c = 0; c < 16 && guest::LoadU8(Row(99) + 24 + c) != 0; c++) {
    name += char(guest::LoadU8(Row(99) + 24 + c));
  }
  CHECK(name == "ABCDEFGHIJKLMNO", "the name, with its end");
  FreeBoard();
}

TEST(live_own_row_from_the_board_or_the_server) {
  KeepGlobals keep;
  live::SignInAs({"Own", kOwnId, kOwnId, true});
  net::Board board;
  board.total = 3;
  board.rows = {Racer(1, 500, 2, 2), Racer(kOwnId, 450, 1, 4), Racer(3, 100, 1, 1)};
  // In the rows: they're newer than the last own record.
  live::ReadOwnRow();
  End(Progress::kDone, board, {1, 450, 1, 4});
  live::TakeOwnRow();
  CHECK_EQ(guest::LoadU32(kUserTable + 332), 450, "points");
  CHECK_EQ(guest::LoadU32(kUserTable + 348), 4, "battles");
  CHECK_EQ(guest::LoadU32(kUserTable + 364), 1, "wins");
  CHECK_EQ(guest::LoadU32(kOwnRank), 2, "the rank it has now");
  CHECK_EQ(guest::LoadU32(kOwnAverage), 112, "the average");
  // Not in them: the server's word for it.
  board.rows.erase(board.rows.begin() + 1);
  live::ReadOwnRow();
  End(Progress::kDone, board, {3, 90, 0, 3});
  live::TakeOwnRow();
  CHECK_EQ(guest::LoadU32(kUserTable + 332), 90, "the own record's points");
  CHECK_EQ(guest::LoadU32(kOwnRank), 3, "and rank");
  // Never played, and an empty board.
  live::ReadOwnRow();
  End(Progress::kDone);
  live::TakeOwnRow();
  CHECK_EQ(guest::LoadU32(kUserTable + 348), 0, "no battles");
  CHECK_EQ(guest::LoadU32(kOwnRank), 0, "no rank");
  CHECK_EQ(guest::LoadU32(kOwnAverage), 0, "no average");
  CHECK_EQ(guest::LoadU32(View() + 8), 0, "no rows");
  FreeBoard();
}

TEST(live_board_reads_that_fail_end) {
  KeepGlobals keep;
  live::ReadBoard();
  End(Progress::kFailed);
  CHECK(live::BoardRead() == Progress::kFailed, "the server's failure");
  CHECK(guest::LoadU32(kRequest) != kPending, "the wait ends");
  CHECK(RequestError() < 0, "with an error");
  CHECK_EQ(guest::LoadU32(View() + 8), 0, "no rows, but results");
  net::Board late;
  late.rows = {Racer(1, 1, 1, 1)};
  End(Progress::kDone, late);
  CHECK(live::BoardRead() == Progress::kFailed, "an answer after it isn't taken");

  live::ReadOwnRow();  // again
  CHECK_EQ(guest::LoadU32(kRequest), kPending, "under way again");
  CHECK_EQ(RequestError(), 0, "the old error is gone");
  guest::StoreU32(kRequest, 0);  // the session's search wrote it
  End(Progress::kBusy, {}, {}, 29'000'000);
  CHECK_EQ(guest::LoadU32(kRequest), kPending, "still under way");
  End(Progress::kBusy, {}, {}, 31'000'000);
  CHECK(live::BoardRead() == Progress::kFailed, "no answer");
  live::ReadBoard();
  End(Progress::kNone);
  CHECK(live::BoardRead() == Progress::kFailed, "a read the session doesn't know");
  FreeBoard();
}

TEST(live_skill) {
  KeepGlobals keep;
  guest::StoreU8(kUserTable + 12, 200);  // more than a record holds
  live::ReadSkill(kUserTable);
  CHECK_NEAR(std::bit_cast<double>(guest::LoadU64(kUserTable + 192 + 24)), 3.0, 0, "the mean");
  CHECK_NEAR(std::bit_cast<double>(guest::LoadU64(kUserTable + 224 + 24)), 1.0, 0, "the deviation");
  CHECK_EQ(guest::LoadU32(kUserTable + 256), 0, "nothing past the skills");
}

}  // namespace unit_tests
