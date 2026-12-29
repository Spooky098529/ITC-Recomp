// What Xbox Live answered, as fixed values (src/multiplayer/live_answers.cpp,
// docs/networking/live-services.md), on the game's own globals.

#include "unit_tests/framework.h"

#include "guest.h"
#include "memory/c_runtime_heap.h"
#include "multiplayer/live_answers.h"

#include <bit>
#include <cstdint>
#include <string>
#include <vector>

namespace unit_tests {
namespace {

namespace live = multiplayer::live;
using live::SessionEvent;
using live::SessionState;

constexpr uint32_t kUserTable = 0x826C7670;
constexpr uint32_t kRecordBytes = 384;
constexpr uint32_t kSessionBytes = 144;
constexpr uint32_t kFirstUser = 0x82618B84;
constexpr uint32_t kLiveMask = 0x826C795C;
constexpr uint32_t kWatchName = 0x826BAB1C;
constexpr uint32_t kBoard = 0x826C6AD4;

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
      {0x82816120, 12},   {kFirstUser, 4}};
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

TEST(live_board_is_empty_and_the_record_kept) {
  KeepGlobals keep;
  guest::StoreU32(0x826C6080, 5);  // an old error
  live::ReadBoard();
  live::ReadBoard();  // frees the first
  const uint32_t results = guest::LoadU32(kBoard);
  CHECK(results != 0, "there are results");
  CHECK_EQ(guest::LoadU32(0x826C6080), 0, "the read is done");
  CHECK_EQ(guest::LoadU32(guest::LoadU32(results + 4) + 8), 0, "no rows");
  guest::StoreU32(kUserTable + 332, 900);  // points
  guest::StoreU32(kUserTable + 348, 4);    // battles
  guest::StoreU32(0x82816120, 7);
  live::TakeOwnRow();
  CHECK_EQ(guest::LoadU32(kUserTable + 332), 900, "the points kept");
  CHECK_EQ(guest::LoadU32(0x82816120), 0, "no rank");
  CHECK_EQ(guest::LoadU32(0x82816124), 225, "the average");
  guest::StoreU32(kUserTable + 348, 0);
  live::TakeOwnRow();
  CHECK_EQ(guest::LoadU32(0x82816124), 0, "no battles, no average");
  CHECK(memory::crt::OperatorDeleteArray(results), "the game can free them");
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
