#include "multiplayer/live_answers.h"

#include <algorithm>
#include <bit>
#include <optional>

#include "base/log.h"
#include "guest.h"
#include "memory/c_runtime_heap.h"
#include "schema/mode_tick.h"
#include "schema/system_services.h"

namespace multiplayer::live {

namespace {

using guest::LoadU32;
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
constexpr uint32_t kMostUsers = 4;

constexpr uint32_t kSharedOverlapped = 0x826C6080;
constexpr uint32_t kBoardResults = 0x826C6AD4;
constexpr uint32_t kBoardWasRead = 0x826C6AE4;
constexpr uint32_t kBattleBoard = 18;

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

void ReadBoard() {
  if (const uint32_t old = LoadU32(kBoardResults)) {
    memory::crt::OperatorDeleteArray(old);
    StoreU32(kBoardResults, 0);
  }
  Clear(kSharedOverlapped, kOverlappedBytes);  // done, without an error
  // The results: a count of views and their address; the view: its id, the
  // board's rows in all, the rows here and their address.
  const std::optional<uint32_t> results = memory::crt::OperatorNewArray(24);
  if (!results) {
    ITC_LOG_ERROR("multiplayer: no memory for the empty leaderboard");
    return;
  }
  const uint32_t view = *results + 8;
  StoreU32(*results, 1);
  StoreU32(*results + 4, view);
  StoreU32(view, kBattleBoard);
  StoreU32(view + 4, 0);
  StoreU32(view + 8, 0);
  StoreU32(view + 12, 0);
  StoreU32(kBoardResults, *results);
  StoreU32(kBoardWasRead, 1);
}

void TakeOwnRow() {
  const uint32_t own = G::user_table_address();  // one user, in the first slot
  const uint32_t battles = LoadU32(own + kBattles);
  StoreU32(kOwnAverage, battles != 0 ? LoadU32(own + kPoints) / battles : 0);
  StoreU32(kOwnRank, 0);
  StoreU32(kOwnMaker, 0);
}

}  // namespace multiplayer::live
