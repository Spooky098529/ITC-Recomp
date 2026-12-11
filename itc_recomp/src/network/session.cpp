// The session unit's hand ports (docs/multiplayer.md, "The netcode made native").
//
// See session.h. Every function here was lifted register-level code until
// the multiplayer netcode swarm (2026-12-10); none ever ran in the port.
// Calls outside this unit go through the dispatch table by address
// (lifted::Call) with the arguments the original sets for them (the
// leftover registers its calls also pass reach only the imports' thunks
// behind the Live wrappers, which read their arguments only; the network
// manager's state setter sub_8214B330 gets its state only, its other
// registers reaching only closesocket's thunk, as
// race_screens/kind6_pages.cpp calls it). The debug
// prints through the empty sub_82106540 are left out (only the r3 the last
// one leaves is kept), as the other ports leave them out.

#include "network/session.h"

#include <cstring>
#include <initializer_list>

#include "base/fmadds.h"
#include "base/log.h"
#include "guest.h"
#include "hooks/native_entry.h"
#include "lifted/lifted.h"
#include "lifted/regs.h"
#include "schema/network_mode.h"
#include "schema/race_states.h"
#include "schema/race_world.h"
#include "schema/car_physics.h"
#include "schema/vehicle_accessors.h"

namespace network::session {

namespace {

using G = schema::NetworkModeGlobals;

// --- Guest addresses ---

// The Live request's XOVERLAPPED (28 bytes; +0 997 while pending).
constexpr uint32_t kOverlapped = 0x826C6080;
// The Live session's handle (-1 when none).
constexpr uint32_t kSessionHandle = 0x826C6ABC;
// XSessionCreate's nonce and session info outputs (probably).
constexpr uint32_t kSessionNonce = 0x826C6AC0;
constexpr uint32_t kSessionInfo = 0x826C6650;
// The members' XUIDs (8 bytes each) and their count.
constexpr uint32_t kMemberXuids = 0x826C62E0;
constexpr uint32_t kMemberCount = 0x826C6AC8;
// The stats spec Leaderboard::SetUpSpec fills (an XUSER_STATS_SPEC).
constexpr uint32_t kStatsSpec = 0x826C6410;
// The view id the leaderboard reads and writes use.
constexpr uint32_t kViewId = 0x826C72F4;
// The user table: +14 the names (32 bytes each), +144 the XUIDs.
constexpr uint32_t kUsers = 0x826C7670;
// The car the session's +220 starts from (the 0x10000002 property).
constexpr uint32_t kCarWord = 0x826C7288;
// A block whose +4 picks the race sync's send and +88 a debug line.
constexpr uint32_t kNetFlags = 0x826C7820;
// The signed-in users' mask, and the Live users' (G::live_mask).
constexpr uint32_t kSignedInMask = 0x826C7954;
// The frame counter Update checks against the two limits (probably).
constexpr uint32_t kUpdateCount = 0x826C7958;
constexpr uint32_t kUpdateLow = 0x826C7944;
constexpr uint32_t kUpdateHigh = 0x82618B7C;
// The controllers' input objects (8 bytes each: +0 the object, +4 its kind).
constexpr uint32_t kControllers = 0x826BAB80;
// The replay the upload sends and its copy.
constexpr uint32_t kReplay = 0x826C5B50;
constexpr uint32_t kReplayCopy = 0x82816E50;
// The upload's stats specs (four).
constexpr uint32_t kUploadSpecs = 0x82638148;
// A float 1.0 (probably) the shape helpers store as w, and 2.0.
constexpr uint32_t kOne = 0x82000A34;
constexpr uint32_t kTwo = 0x820021E8;

// The session's words past its named fields (schema Session).
constexpr uint32_t kLiveFlag = 0x13CD30;   // the leaderboard read around the XUID (probably)
constexpr uint32_t kLiveState = 0x13CD38;  // the Live step: 0 join .. 11 done
constexpr uint32_t kLiveValue = 0x13CD3C;  // the race time written to the stats (probably)
constexpr uint32_t kLiveIndex = 0x13CD40;  // the member the stats write is at

// The replay buffer's size (0x13C8F0, known-data.md's 0x826C5B50).
constexpr uint32_t kReplaySize = 0x13C8F0;
constexpr uint32_t kPending = 997;      // ERROR_IO_PENDING
constexpr uint32_t kMoreData = 122;     // ERROR_INSUFFICIENT_BUFFER
constexpr uint32_t kNone = 0xFFFFFFFFu;

// --- Functions called by address ---

constexpr uint32_t kSetNetState = 0x8214B330;    // the network manager's state machine
constexpr uint32_t kSignedInSlot = 0x8209F658;   // Players::SignedInSlot
constexpr uint32_t kWideToMulti = 0x82296720;    // WideCharToMultiByte
constexpr uint32_t kMemset = 0x825A71D0;
constexpr uint32_t kMemcpy = 0x825A7410;
constexpr uint32_t kOperatorNew = 0x825A6940;
constexpr uint32_t kOperatorDelete = 0x825A71C0;
constexpr uint32_t kCloseHandle = 0x82294E20;
constexpr uint32_t kSetContextEx = 0x82294F70;   // XUserSetContextEx
constexpr uint32_t kSessionCreate = 0x82575E50;  // XSessionCreate
constexpr uint32_t kJoinRemote = 0x825761D8;     // XMsg FB B0012 (probably join remote)
constexpr uint32_t kSessionStart = 0x825764A8;   // XSessionStart
constexpr uint32_t kSessionEnd = 0x82576540;     // XSessionEnd
constexpr uint32_t kLeaveRemote = 0x82576328;    // XMsg FB B0013 (probably leave remote)
constexpr uint32_t kSessionDelete = 0x82576080;  // XSessionDelete
constexpr uint32_t kWriteStats = 0x825766E0;     // XMsg FB B0025 (probably XSessionWriteStats)
constexpr uint32_t kOverlappedResult = 0x82295700;  // the overlapped's result (probably)
constexpr uint32_t kReadStats = 0x822950C0;      // XMsg FB B0021 (probably XUserReadStats)
constexpr uint32_t kCreateEnumerator = 0x82295208;  // XamUserCreateStatsEnumerator
constexpr uint32_t kEnumerate = 0x82295D30;      // XEnumerate
constexpr uint32_t kSetUpSpec = 0x82292648;      // Leaderboard::SetUpSpec
constexpr uint32_t kLeaderboardRead = 0x82292CC0;  // Leaderboard::Read
constexpr uint32_t kShowGamerCard = 0x822952D0;  // XShowGamerCardUI
constexpr uint32_t kFC58035 = 0x82576FE8;        // XMsg FC 58035 (a stats size query, probably)
constexpr uint32_t kFC58035b = 0x82576F30;       // XMsg FC 58035, the upload's
constexpr uint32_t kLiveRequest = 0x82576900;    // an XLiveBase request with buffers
constexpr uint32_t kLiveUpload = 0x82576BE0;     // an XLiveBase request with buffers (the upload)
constexpr uint32_t kReplayCopyFrom = 0x821A66A8;  // Replay::CopyFrom
constexpr uint32_t kVec4Scaled = 0x82294430;     // Vec4::Scaled
constexpr uint32_t kVec3Sum = 0x822942A0;        // Vec3::Sum

uint32_t Load(uint32_t at) { return guest::LoadU32(at); }
void Store(uint32_t at, uint32_t value) { guest::StoreU32(at, value); }

// The original's frame below the caller's, its back chain written.
Stack Frame(const Stack& caller, uint32_t bytes) {
  const uint32_t sp = caller.sp - bytes;
  Store(sp, caller.sp);
  return {sp, caller.r13};
}

// A call by address through the dispatch table from the frame `stack`: r3
// up from `regs`, f1 when given, `lr` the original's return address (0
// where the original's call passed none).
lifted::Result Call(const Stack& stack, uint32_t address, uint32_t lr,
                    std::initializer_list<uint64_t> regs, double f1 = 0.0) {
  lifted::Args args;
  args.r1 = stack.sp;
  args.r13 = stack.r13;
  int i = 0;
  for (const uint64_t value : regs) {
    args.r[i++] = value;
  }
  args.f[0] = f1;
  args.lr = lr;
  return lifted::Call(address, args);
}

uint64_t SetNetState(const Stack& frame, uint32_t state) {
  return Call(frame, kSetNetState, 0, {state}).r3;
}

uint64_t ClearOverlapped(const Stack& frame, uint32_t lr) {
  return Call(frame, kMemset, lr, {kOverlapped, 0, 28}).r3;
}

bool Pending() { return Load(kOverlapped) == kPending; }

// The overlapped's result (sub_82295700, r3 the overlapped): r3 as it comes
// back (the callers test its low word as signed).
uint64_t OverlappedResult(const Stack& frame, uint32_t lr) {
  return Call(frame, kOverlappedResult, lr, {kOverlapped}).r3;
}

bool Failed(uint64_t result) { return int32_t(uint32_t(result)) < 0; }

// 1 << the player's controller as slw does it (0 from 32 up).
uint32_t ControllerBit() {
  const uint32_t controller = G::player_controller();
  return (controller & 0x20) ? 0 : (1u << (controller & 0x1F));
}

uint32_t LiveState(uint32_t session) { return Load(session + kLiveState); }
void SetLiveState(uint32_t session, uint32_t state) { Store(session + kLiveState, state); }

// The leaderboard results [0x826C6AD4]: its view (+4), whose +8 is the row
// count and +12 the 48-byte rows (+0 the XUID, +8 the rank, +24 the gamertag,
// +40 a word, +44 the columns).
uint32_t ResultsView() { return Load(G::leaderboard_results().address + 4); }

// operator new's size for a count of 2-byte units: twice it, or -1 when it
// doesn't fit (the originals' rlwinm and its compare against 0x7FFFFFFF).
uint64_t DoubledSize(uint32_t size) {
  return size > 0x7FFFFFFFu ? ~uint64_t(0) : uint64_t(uint32_t(size << 1));
}

}  // namespace

// --- sub_82291478 ---

// The session's +220 (the car logo property 0x10000002, probably), set from
// [0x826C7288] the first time (-1 from Init).
uint32_t CarProperty() {
  ITC_NATIVE_RUNNING("sub_82291478 Session::CarProperty");
  schema::Session session = G::session();
  if (int32_t(session.unknown_220()) == -1) {
    session.set_unknown_220(Load(kCarWord));
    session = G::session();
  }
  return session.unknown_220();
}

// --- sub_82291520 ---

// The session's XUID and gamertag from player 1's signed-in user, and its
// car property; returns 1.
uint64_t SetPlayer(const Stack& stack) {
  ITC_NATIVE_RUNNING("sub_82291520 Session::SetPlayer");
  const Stack frame = Frame(stack, 112);
  const uint32_t slot = uint32_t(Call(frame, kSignedInSlot, 0x8229153C, {0}).r3);
  const uint64_t xuid = guest::LoadU64(kUsers + 144 + (slot << 3));
  G::session().set_xuid(xuid);
  const uint32_t name = kUsers + 14 + (slot << 5);
  Call(frame, kWideToMulti, 0x82291590,
       {0, 0, name, ~uint64_t(0), G::session().cleared_address(), 256, 0, 0});
  G::session().set_unknown_220(Load(kCarWord));
  return 1;
}

// --- The debug displays (their prints left out) ---

// sub_822916D0: state 0's lines; the last print's r3 (500).
uint64_t DebugIdle(uint32_t session) {
  ITC_NATIVE_RUNNING("sub_822916D0 Session::DebugIdle");
  (void)session;
  return 500;
}

// sub_82291C48: state 4109's lines.
uint64_t DebugState4109(uint32_t session) {
  ITC_NATIVE_RUNNING("sub_82291C48 Session::DebugState4109");
  (void)session;
  return 500;
}

// sub_82291D28: state 4110's lines (strings picked by [0x826C72D8] to
// [0x826C72E4]).
uint64_t DebugState4110(uint32_t session) {
  ITC_NATIVE_RUNNING("sub_82291D28 Session::DebugState4110");
  (void)session;
  return 500;
}

// sub_82291F20: state 4111's lines: the Live step's name, or in step 5 the
// race time as hours, minutes and seconds. Steps above 3 but 5 print
// nothing and leave r3 the session.
uint64_t DebugState4111(uint32_t session) {
  ITC_NATIVE_RUNNING("sub_82291F20 Session::DebugState4111");
  const uint32_t state = LiveState(session);
  if (int32_t(state) == 5 || state <= 3) {
    return 500;
  }
  return session;
}

// --- sub_82292020 ---

// State 4112's poll of the leaderboard read: the session's +180 to 1 while
// pending, 4 on an error, 3 with no rows, else 2 with its +208 the best time
// of its own row (the row's columns +16). Returns 0.
uint64_t PollLeaderboardRead(const Stack& stack, uint32_t session) {
  ITC_NATIVE_RUNNING("sub_82292020 Session::PollLeaderboardRead");
  const Stack frame = Frame(stack, 160);
  const schema::Session s(session);
  uint32_t state;
  if (Pending()) {
    state = 1;
  } else if (Failed(OverlappedResult(frame, 0x82292080))) {
    state = 4;
  } else {
    uint32_t results = G::leaderboard_results().address;
    uint32_t view = Load(results + 4);
    if (Load(view + 8) == 0) {
      state = 3;
    } else {
      const uint64_t xuid = s.xuid();
      for (uint32_t i = 0; i < Load(view + 8); i++) {
        const uint32_t row = Load(view + 12) + 48 * i;
        if (xuid == guest::LoadU64(row)) {
          s.set_best_time(guest::LoadU64(Load(row + 44) + 16));
          results = G::leaderboard_results().address;
        }
        view = Load(results + 4);
      }
      // The rows' lines (printed only).
      state = 2;
    }
  }
  s.set_read_state(state);
  return 0;
}

// --- sub_82291760 ---

// State 4113's handler: with the session's +160 at 0, the Live step 11 and
// the state 4109; +160 = -1.
uint64_t OnState4113(const Stack& stack, uint32_t session) {
  ITC_NATIVE_RUNNING("sub_82291760 Session::OnState4113");
  const Stack frame = Frame(stack, 96);
  const schema::Session s(session);
  uint64_t r3 = session;
  if (s.unknown_160() == 0) {
    SetLiveState(session, 11);
    r3 = SetNetState(frame, 4109);
  }
  s.set_unknown_160(kNone);
  return r3;
}

// --- sub_822917B8 ---

// The session made on Live: the overlapped cleared, the game type context
// 0x800A set to 1 for player 1's controller, XSessionCreate(4, controller,
// 1, 0, nonce, info, overlapped, handle); not pending: the state 4109. The
// Live step 0.
uint64_t Create(const Stack& stack, uint32_t session) {
  ITC_NATIVE_RUNNING("sub_822917B8 Session::Create");
  const Stack frame = Frame(stack, 112);
  const uint32_t controller = G::player_controller();
  ClearOverlapped(frame, 0x822917E8);
  Call(frame, kSetContextEx, 0x822917FC, {controller, 0x800A, 1});
  uint64_t r3 = Call(frame, kSessionCreate, 0,
                     {4, controller, 1, 0, kSessionNonce, kSessionInfo, kOverlapped,
                      kSessionHandle})
                    .r3;
  if (uint32_t(r3) != kPending) {
    r3 = SetNetState(frame, 4109);
  }
  SetLiveState(session, 0);
  return r3;
}

// --- sub_82291858 ---

// Player 1 joins the session: the member list made of its XUID (count 1),
// the session's +16..+28 cleared, then the join (sub_825761D8: handle, 1,
// the XUIDs, session + 16, overlapped); not pending: the state 4109. The
// Live step 1.
uint64_t Join(const Stack& stack, uint32_t session) {
  ITC_NATIVE_RUNNING("sub_82291858 Session::Join");
  const Stack frame = Frame(stack, 128);
  const uint32_t privates = session + 16;  // 4 words (probably the private slots' flags)
  Store(kMemberCount, 0);
  Store(privates + 0, 0);
  Store(privates + 4, 0);
  Store(privates + 8, 0);
  Store(privates + 12, 0);
  const uint32_t slot = uint32_t(Call(frame, kSignedInSlot, 0x82291890, {0}).r3);
  const uint64_t xuid = guest::LoadU64(kUsers + 144 + (slot << 3));
  const uint32_t index = Load(kMemberCount);
  Store(kMemberCount, 1);
  guest::StoreU64(kMemberXuids + (index << 3), xuid);
  ClearOverlapped(frame, 0x822918DC);
  uint64_t r3 = Call(frame, kJoinRemote, 0,
                     {Load(kSessionHandle), 1, kMemberXuids, privates, kOverlapped})
                    .r3;
  if (uint32_t(r3) != kPending) {
    r3 = SetNetState(frame, 4109);
  }
  SetLiveState(session, 1);
  return r3;
}

// --- sub_82291920 ---

// XSessionStart(handle, 0, overlapped); not pending: the state 4109. The
// Live step 2.
uint64_t Start(const Stack& stack, uint32_t session) {
  ITC_NATIVE_RUNNING("sub_82291920 Session::Start");
  const Stack frame = Frame(stack, 112);
  ClearOverlapped(frame, 0x82291950);
  uint64_t r3 = Call(frame, kSessionStart, 0, {Load(kSessionHandle), 0, kOverlapped}).r3;
  if (uint32_t(r3) != kPending) {
    r3 = SetNetState(frame, 4109);
  }
  SetLiveState(session, 2);
  return r3;
}

// --- sub_822919A0 ---

// The leaderboard results freed; with no handle the Live step 11, else step
// 6 and XSessionEnd(handle, overlapped) (not pending: step 11).
uint64_t End(const Stack& stack, uint32_t session) {
  ITC_NATIVE_RUNNING("sub_822919A0 Session::End");
  const Stack frame = Frame(stack, 112);
  uint64_t r3 = G::leaderboard_results().address;
  if (uint32_t(r3) != 0) {
    r3 = Call(frame, kOperatorDelete, 0x822919C4, {r3}).r3;
    G::set_leaderboard_results(0u);
  }
  if (int32_t(Load(kSessionHandle)) == -1) {
    SetLiveState(session, 11);
    return r3;
  }
  SetLiveState(session, 6);
  ClearOverlapped(frame, 0x82291A18);
  r3 = Call(frame, kSessionEnd, 0, {Load(kSessionHandle), kOverlapped}).r3;
  if (uint32_t(r3) != kPending) {
    SetLiveState(session, 11);
  }
  return r3;
}

// --- sub_82291A40 ---

// With no handle the Live step 11 (r3 the session); else step 7 and the
// members' leave (sub_82576328: handle, count, the XUIDs, overlapped; not
// pending: step 11).
uint64_t Leave(const Stack& stack, uint32_t session) {
  ITC_NATIVE_RUNNING("sub_82291A40 Session::Leave");
  const Stack frame = Frame(stack, 112);
  if (int32_t(Load(kSessionHandle)) == -1) {
    SetLiveState(session, 11);
    return session;
  }
  SetLiveState(session, 7);
  ClearOverlapped(frame, 0x82291A98);
  const uint64_t r3 =
      Call(frame, kLeaveRemote, 0,
           {Load(kSessionHandle), Load(kMemberCount), kMemberXuids, kOverlapped}).r3;
  if (uint32_t(r3) != kPending) {
    SetLiveState(session, 11);
  }
  return r3;
}

// --- sub_82291AD0 ---

// With no handle the Live step 11; else step 8 and XSessionDelete(handle,
// overlapped) (not pending: step 11).
uint64_t Delete(const Stack& stack, uint32_t session) {
  ITC_NATIVE_RUNNING("sub_82291AD0 Session::Delete");
  const Stack frame = Frame(stack, 112);
  if (int32_t(Load(kSessionHandle)) == -1) {
    SetLiveState(session, 11);
    return session;
  }
  SetLiveState(session, 8);
  ClearOverlapped(frame, 0x82291B28);
  const uint64_t r3 =
      Call(frame, kSessionDelete, 0, {Load(kSessionHandle), kOverlapped}).r3;
  if (uint32_t(r3) != kPending) {
    SetLiveState(session, 11);
  }
  return r3;
}

// --- sub_82291B50 ---

// State 4112's handler. While the request is pending: 0. With a read started
// (+144): its result (negative: +180 = 4 and the result back); else +184 =
// the row whose rank (+8) is +148, or with +148 0 whose XUID is +152 (0 when
// none), and +144 cleared; 0. With no read: +160 at 0 gives the state 4109;
// +160 = -1; 0.
uint64_t OnState4112(const Stack& stack, uint32_t session) {
  ITC_NATIVE_RUNNING("sub_82291B50 Session::OnState4112");
  const Stack frame = Frame(stack, 96);
  const schema::Session s(session);
  if (Pending()) {
    return 0;
  }
  if (int32_t(s.read_started()) != 0) {
    const uint64_t result = OverlappedResult(frame, 0x82291B88);
    if (Failed(result)) {
      s.set_read_state(4);
      return result;
    }
    Store(session + 184, 0);  // the row found (probably)
    const uint32_t view = ResultsView();
    const uint32_t count = Load(view + 8);
    if (count != 0) {
      const uint32_t rank = Load(session + 148);  // the rank looked for (0: by XUID)
      for (uint32_t i = 0; i < count; i++) {
        const uint32_t row = Load(view + 12) + 48 * i;
        const bool found = rank != 0 ? rank == Load(row + 8)
                                     : guest::LoadU64(session + 152) == guest::LoadU64(row);
        if (found) {
          Store(session + 184, i);
          break;
        }
      }
    }
    s.set_read_started(0);
    return 0;
  }
  if (s.unknown_160() == 0) {
    SetNetState(frame, 4109);
  }
  s.set_unknown_160(kNone);
  return 0;
}

// --- sub_82292338 ---

// 1 when the request is done without error and the object's +556 (the
// size read back, probably) is the replay's size; else 0.
uint64_t UploadDone(const Stack& stack, uint32_t object) {
  ITC_NATIVE_RUNNING("sub_82292338 Session::UploadDone");
  const Stack frame = Frame(stack, 96);
  if (Pending()) {
    return 0;
  }
  if (Failed(OverlappedResult(frame, 0x82292380))) {
    return 0;
  }
  return Load(object + 556) == kReplaySize ? 1 : 0;
}

// --- sub_822923B8 ---

// 1 when the request isn't pending.
uint32_t RequestDone() {
  ITC_NATIVE_RUNNING("sub_822923B8 Session::RequestDone");
  return Load(kOverlapped) != kPending ? 1 : 0;
}

// --- sub_822923D8 and sub_82292518 ---

namespace {

// Their shared start: the buffer at the object's +0x13CD34 made again from
// the size query (sub_82576FE8 with the view id, twice the size), +556..+572
// cleared and the overlapped cleared. False when the query failed.
bool SetUpRead(const Stack& frame, uint32_t object, uint32_t user, uint32_t lr_delete,
               uint32_t lr_new, uint32_t lr_memset) {
  const schema::Session s(object);
  const uint32_t size_at = frame.sp + 80;
  const uint32_t view_at = frame.sp + 84;
  Store(view_at, Load(kViewId));
  if (s.rows() != 0) {
    Call(frame, kOperatorDelete, lr_delete, {s.rows()});
  }
  s.set_rows(0);
  if (uint32_t(Call(frame, kFC58035, 0, {user, 1, view_at, 4, 0, 0, size_at}).r3) != 0) {
    return false;
  }
  const uint32_t buffer = uint32_t(Call(frame, kOperatorNew, lr_new,
                                        {DoubledSize(Load(size_at))}).r3);
  s.set_rows(buffer);
  Call(frame, kFC58035, 0, {user, 1, view_at, 4, 0, buffer, size_at});
  const uint32_t out = object + 556;  // 5 words the request fills (probably)
  for (uint32_t i = 0; i < 5; i++) {
    Store(out + 4 * i, 0);
  }
  ClearOverlapped(frame, lr_memset);
  return true;
}

}  // namespace

// The stats read into the object's buffer (sub_82576900: controller, the
// buffer, 4, object + 504 (52 bytes cleared), 20, object + 556, overlapped):
// 1 when pending; 0 while another request is pending or the query failed.
uint64_t ReadStats(const Stack& stack, uint32_t object, uint32_t user) {
  ITC_NATIVE_RUNNING("sub_822923D8 Session::ReadStats");
  const Stack frame = Frame(stack, 144);
  if (Pending()) {
    return 0;
  }
  if (!SetUpRead(frame, object, user, 0x8229242C, 0x8229247C, 0x822924C8)) {
    return 0;
  }
  Call(frame, kMemset, 0x822924DC, {object + 504, 0, 52});
  const uint32_t r3 = uint32_t(Call(frame, kLiveRequest, 0,
                                    {G::player_controller(), schema::Session(object).rows(), 4,
                                     object + 504, 20, object + 556, kOverlapped})
                                   .r3);
  return r3 == kPending ? 1 : 0;
}

// The same read of a replay (0x13C8F0 bytes into object + 1088).
uint64_t ReadReplay(const Stack& stack, uint32_t object, uint32_t user) {
  ITC_NATIVE_RUNNING("sub_82292518 Session::ReadReplay");
  const Stack frame = Frame(stack, 144);
  if (Pending()) {
    return 0;
  }
  if (!SetUpRead(frame, object, user, 0x8229256C, 0x822925BC, 0x82292608)) {
    return 0;
  }
  const uint32_t r3 = uint32_t(Call(frame, kLiveRequest, 0,
                                    {G::player_controller(), schema::Session(object).rows(),
                                     kReplaySize, object + 1088, 20, object + 556, kOverlapped})
                                   .r3);
  return r3 == kPending ? 1 : 0;
}

// --- sub_82292768 ---

// With player 1's controller on Live: XShowGamerCardUI(controller, the XUID
// of the leaderboard row `row`) (a tail call: the caller's return address).
uint64_t ShowGamerCard(const Stack& stack, uint32_t row, uint32_t lr) {
  ITC_NATIVE_RUNNING("sub_82292768 Session::ShowGamerCard");
  const uint32_t controller = G::player_controller();
  const uint32_t bit = (controller & 0x20) ? 0 : (1u << (controller & 0x1F));
  if ((bit & G::live_mask()) == 0) {
    return row;
  }
  const uint32_t offset = row * 48;
  const uint32_t view = ResultsView();
  const uint64_t xuid = guest::LoadU64(Load(view + 12) + offset);
  return Call(stack, kShowGamerCard, lr, {controller, xuid}).r3;
}

// --- sub_82292828 ---

// The session's debug display by the network state ([0x826C6AA8]): 0, 4109,
// 4110, 4111 their displays, 4112 the leaderboard read's poll (with its
// lines), 4113 a line. Other states: r3 the last line's (600 with
// [0x826C7878] set, else 100).
uint64_t DebugDraw(const Stack& stack, uint32_t session) {
  ITC_NATIVE_RUNNING("sub_82292828 Session::DebugDraw");
  const Stack frame = Frame(stack, 96);
  uint64_t r3 = Load(kNetFlags + 88) != 0 ? 600 : 100;
  switch (int32_t(G::session_state())) {
    case 0: return DebugIdle(session);
    case 4109: return DebugState4109(session);
    case 4110: return DebugState4110(session);
    case 4111: return DebugState4111(session);
    case 4112: return PollLeaderboardRead(frame, session);
    case 4113: return 500;
    default: return r3;
  }
}

// --- sub_82292938 ---

// State 0's handler: when player 1's input object (its kind not 1) answers
// its +40 slot with 158 nonzero and neither system UI word is set, the
// second set to 1; then the state 4113, SetPlayer, +160 = -1. Returns 1.
uint64_t OnIdle(const Stack& stack, uint32_t session) {
  ITC_NATIVE_RUNNING("sub_82292938 Session::OnIdle");
  const Stack frame = Frame(stack, 96);
  const uint32_t entry = kControllers + (G::player_controller() << 3);
  if (int32_t(Load(entry + 4)) != 1) {
    const uint32_t object = Load(entry);
    const uint32_t slot = Load(lifted::VtableWord(object) + 40);
    const uint64_t answer = Call(frame, slot, 0x82292988, {object, 158}).r3;
    if ((answer & 0xFF) != 0 && G::system_ui0() == 0 && G::system_ui1() == 0) {
      G::set_system_ui1(1);
    }
  }
  SetNetState(frame, 4113);
  const uint64_t r3 = SetPlayer(frame);
  schema::Session(session).set_unknown_160(kNone);
  return r3;
}

// --- sub_822929E8 ---

// State 4110's handler by the session's +160: 0 the state 4111 and Create;
// 1 the state 4109. +160 = -1.
uint64_t OnState4110(const Stack& stack, uint32_t session) {
  ITC_NATIVE_RUNNING("sub_822929E8 Session::OnState4110");
  const Stack frame = Frame(stack, 96);
  const schema::Session s(session);
  uint64_t r3 = session;
  const uint32_t pick = s.unknown_160();
  if (pick == 0) {
    SetNetState(frame, 4111);
    r3 = Create(frame, session);
  } else if (pick == 1) {
    r3 = SetNetState(frame, 4109);
  }
  s.set_unknown_160(kNone);
  return r3;
}

// --- sub_82292A48 ---

// The members' stats read: the spec set up, the size asked (sub_822950C0:
// 0, count, the XUIDs, 1, the spec, &size, 0, 0; not 122: the state 4109),
// the results made that size, then read (not pending: 4109). The Live step 3.
uint64_t ReadMemberStats(const Stack& stack, uint32_t session) {
  ITC_NATIVE_RUNNING("sub_82292A48 Session::ReadMemberStats");
  const Stack frame = Frame(stack, 144);
  Call(frame, kSetUpSpec, 0x82292A5C, {session});
  const uint32_t size_at = frame.sp + 80;
  Store(size_at, 0);
  uint64_t r3 = Call(frame, kReadStats, 0,
                     {0, Load(kMemberCount), kMemberXuids, 1, kStatsSpec, size_at, 0, 0})
                    .r3;
  if (uint32_t(r3) != kMoreData) {
    return SetNetState(frame, 4109);
  }
  const uint32_t results = uint32_t(Call(frame, kOperatorNew, 0x82292AB8, {Load(size_at)}).r3);
  G::set_leaderboard_results(results);
  ClearOverlapped(frame, 0x82292ADC);
  r3 = Call(frame, kReadStats, 0,
            {0, Load(kMemberCount), kMemberXuids, 1, kStatsSpec, size_at, results, kOverlapped})
           .r3;
  if (uint32_t(r3) != kPending) {
    r3 = SetNetState(frame, 4109);
  }
  SetLiveState(session, 3);
  return r3;
}

// --- sub_82292B28 ---

// The stats write. `first` nonzero: the view's properties set up in the
// session (+32: the view id, 4 properties at +48: 0x20000006 the race time
// (+0x13CD3C, an int64), 0x20000009 3,600,000 less it, 0x1000000B the car
// (+220), 0x1000000C the time attack car word (+216)), the member index
// cleared, the Live step 4. Else for the next member, XSessionWriteStats
// (sub_825766E0: handle, its XUID, 1, session + 32, overlapped; not pending:
// the state 4109 and +232 = 1) and the index on; past the last, the state
// 4109, End and +224 = 1.
uint64_t WriteStats(const Stack& stack, uint32_t session, uint32_t first) {
  ITC_NATIVE_RUNNING("sub_82292B28 Session::WriteStats");
  const Stack frame = Frame(stack, 112);
  const schema::Session s(session);
  if (int32_t(first) != 0) {
    s.set_unknown_224(0);
    s.set_unknown_232(0);
    ClearOverlapped(frame, 0x82292B60);
    const uint32_t car = s.unknown_220();
    const uint32_t ta_word = s.ta_car_word();
    Store(session + kLiveIndex, 0);
    const uint32_t properties = session + 48;
    const uint32_t value = Load(session + kLiveValue);
    const uint32_t view_id = Load(kViewId);
    Store(session + 112, car);
    Store(session + 136, ta_word);
    Store(properties, 0x20000006);
    Store(session + 40, properties);
    Store(session + 32, view_id);
    Store(session + 36, 4);
    guest::StoreU8(session + 56, 2);
    guest::StoreU8(session + 80, 2);
    Store(session + 96, 0x1000000B);
    guest::StoreU8(session + 104, 1);
    Store(session + 72, 0x20000009);
    SetLiveState(session, 4);
    Store(session + 120, 0x1000000C);
    guest::StoreU8(session + 128, 1);
    guest::StoreU64(session + 64, value);
    guest::StoreU64(session + 88, uint32_t(3600000u - value));
    return 0x20000006;  // the r3 the first property's id left
  }
  const uint32_t index_at = session + kLiveIndex;
  if (Load(index_at) < Load(kMemberCount)) {
    ClearOverlapped(frame, 0x82292C48);
    const uint32_t index = Load(index_at);
    const uint64_t xuid = guest::LoadU64(kMemberXuids + (index << 3));
    uint64_t r3 = Call(frame, kWriteStats, 0,
                       {Load(kSessionHandle), xuid, 1, session + 32, kOverlapped})
                      .r3;
    if (uint32_t(r3) != kPending) {
      r3 = SetNetState(frame, 4109);
      s.set_unknown_232(1);
    }
    Store(index_at, Load(index_at) + 1);
    return r3;
  }
  SetNetState(frame, 4109);
  const uint64_t r3 = End(frame, session);
  s.set_unknown_224(1);
  return r3;
}

// --- sub_82292DB8 ---

// The leaderboard enumeration around player 1: the results freed, the spec
// set up, an enumerator made (sub_82295208: 0, the XUID, 100, 1, the spec,
// &size, &handle; failed: +180 = 4), the results made that size and
// XEnumerate(handle, results, size, 0, overlapped) (not pending: the state
// 4109). The Live step 9.
uint64_t EnumerateStats(const Stack& stack, uint32_t session) {
  ITC_NATIVE_RUNNING("sub_82292DB8 Session::EnumerateStats");
  const Stack frame = Frame(stack, 128);
  const schema::Session s(session);
  if (G::leaderboard_results().address != 0) {
    Call(frame, kOperatorDelete, 0x82292DDC, {G::leaderboard_results().address});
    G::set_leaderboard_results(0u);
  }
  Call(frame, kSetUpSpec, 0x82292DEC, {session});
  const uint32_t size_at = frame.sp + 80;
  const uint32_t handle_at = frame.sp + 84;
  Store(size_at, 0);
  uint64_t r3 = Call(frame, kCreateEnumerator, 0,
                     {0, s.xuid(), 100, 1, kStatsSpec, size_at, handle_at})
                    .r3;
  if (uint32_t(r3) != 0) {
    s.set_read_state(4);
    return r3;
  }
  const uint32_t results = uint32_t(Call(frame, kOperatorNew, 0x82292E34, {Load(size_at)}).r3);
  G::set_leaderboard_results(results);
  ClearOverlapped(frame, 0x82292E54);
  r3 = Call(frame, kEnumerate, 0x82292E6C,
            {Load(handle_at), results, Load(size_at), 0, kOverlapped})
           .r3;
  if (uint32_t(r3) != kPending) {
    r3 = SetNetState(frame, 4109);
  }
  SetLiveState(session, 9);
  return r3;
}

namespace {

// The session deleted and its handle closed after a failed request. r3 back:
// CloseHandle's, or the handle (-1) when there was none.
uint64_t DropHandle(const Stack& frame, uint32_t lr_close) {
  const uint32_t handle = Load(kSessionHandle);
  if (int32_t(handle) == -1) {
    return handle;
  }
  Call(frame, kSessionDelete, 0, {handle, 0});
  const uint64_t r3 = Call(frame, kCloseHandle, lr_close, {Load(kSessionHandle)}).r3;
  Store(kSessionHandle, kNone);
  return r3;
}

}  // namespace

// --- sub_82292E98 ---

// State 4111's steps before the race (when the last request is done): step
// 0 Join, 1 Start, 2 ReadMemberStats, 3 step 5 (the race) with the time 0,
// 4 WriteStats. A failed request: 0x80159002 gives step 5 and the time 0;
// else the session deleted and closed, the state 4109.
uint64_t StepRace(const Stack& stack, uint32_t session) {
  ITC_NATIVE_RUNNING("sub_82292E98 Session::StepRace");
  const Stack frame = Frame(stack, 96);
  if (Pending()) {
    return kOverlapped;
  }
  const uint64_t result = OverlappedResult(frame, 0x82292EC4);
  if (!Failed(result)) {
    switch (LiveState(session)) {
      case 0: return Join(frame, session);
      case 1: return Start(frame, session);
      case 2: return ReadMemberStats(frame, session);
      case 3:
        SetLiveState(session, 5);
        Store(session + kLiveValue, 0);
        return result;
      case 4: return WriteStats(frame, session, 0);
      default: return result;
    }
  }
  if (uint32_t(result) == 0x80159002u) {
    SetLiveState(session, 5);
    Store(session + kLiveValue, 0);
    return result;
  }
  DropHandle(frame, 0x82292F8C);
  return SetNetState(frame, 4109);
}

// --- sub_82292FB0 ---

// State 4111's handler: in step 5 (the race), with +160 at 1 the race time
// (+200's low word) kept at +0x13CD3C and WriteStats' set-up, +160 = -1;
// else StepRace. Returns 0.
uint64_t OnState4111(const Stack& stack, uint32_t session) {
  ITC_NATIVE_RUNNING("sub_82292FB0 Session::OnState4111");
  const Stack frame = Frame(stack, 96);
  const schema::Session s(session);
  if (int32_t(LiveState(session)) != 5) {
    StepRace(frame, session);
    return 0;
  }
  if (s.unknown_160() == 1) {
    Store(session + kLiveValue, uint32_t(s.race_time()));
    WriteStats(frame, session, 1);
  }
  s.set_unknown_160(kNone);
  return 0;
}

// --- sub_82293028 ---

// The replay's upload by the session's +236: 0 set to 1 (0 back); 1: 0; 3:
// 0 and the Live step 10. Else the buffer at +0x13CD34 made again from the
// size query (sub_82576F30 with the view id and the four specs at
// 0x82638148; failed: 0), the replay copied to 0x82816E50 and the upload
// (sub_82576BE0: controller, the buffer, 0x13C8F0, the copy, overlapped):
// 1 when pending, else 0; the Live step 10.
uint64_t Upload(const Stack& stack, uint32_t session) {
  ITC_NATIVE_RUNNING("sub_82293028 Session::Upload");
  const Stack frame = Frame(stack, 144);
  const schema::Session s(session);
  const int32_t upload = int32_t(s.upload_state());
  if (upload == 0) {
    s.set_upload_state(1);
    return 0;
  }
  if (upload == 1) {
    return 0;
  }
  uint64_t r3 = 0;
  if (upload != 3) {
    const uint32_t size_at = frame.sp + 80;
    const uint32_t view_at = frame.sp + 84;
    Store(view_at, Load(kViewId));
    if (s.rows() != 0) {
      Call(frame, kOperatorDelete, 0x82293098, {s.rows()});
    }
    s.set_rows(0);
    const uint32_t controller = G::player_controller();
    if (uint32_t(Call(frame, kFC58035b, 0,
                      {controller, 1, view_at, 4, kUploadSpecs, 0, size_at}).r3) != 0) {
      return 0;
    }
    const uint32_t buffer = uint32_t(Call(frame, kOperatorNew, 0x822930F8,
                                          {DoubledSize(Load(size_at))}).r3);
    s.set_rows(buffer);
    Call(frame, kFC58035b, 0, {controller, 1, view_at, 4, kUploadSpecs, buffer, size_at});
    ClearOverlapped(frame, 0x82293134);
    Call(frame, kReplayCopyFrom, 0x8229314C, {kReplayCopy, Load(kReplay)});
    const uint32_t answer = uint32_t(Call(frame, kLiveUpload, 0,
                                          {controller, s.rows(), kReplaySize, kReplayCopy,
                                           kOverlapped})
                                         .r3);
    r3 = answer == kPending ? 1 : 0;
  }
  SetLiveState(session, 10);
  return r3;
}

// --- sub_82293190 ---

// State 4109's steps after the race (when the last request is done): step 6
// EnumerateStats, 7 Delete, 8 the handle closed and step 11, 9 Upload, 10
// Leave. A failed request: the session deleted and closed, step 11.
uint64_t StepEnd(const Stack& stack, uint32_t session) {
  ITC_NATIVE_RUNNING("sub_82293190 Session::StepEnd");
  const Stack frame = Frame(stack, 112);
  if (Pending()) {
    return kOverlapped;
  }
  const uint64_t result = OverlappedResult(frame, 0x822931B8);
  if (Failed(result)) {
    const uint64_t r3 = DropHandle(frame, 0x82293264);
    SetLiveState(session, 11);
    return r3;
  }
  switch (int32_t(LiveState(session))) {
    case 6: return EnumerateStats(frame, session);
    case 7: return Delete(frame, session);
    case 8: {
      const uint64_t r3 = Call(frame, kCloseHandle, 0x82293218, {Load(kSessionHandle)}).r3;
      Store(kSessionHandle, kNone);
      SetLiveState(session, 11);
      return r3;
    }
    case 9: return Upload(frame, session);
    case 10: return Leave(frame, session);
    default: return result;
  }
}

// --- sub_82293288 ---

// State 4109's handler: before step 11, StepEnd. In step 11, +236 cleared
// and by +160: 0 the state 4110; 1 4113; 2 the state 4112 and the
// leaderboard read (the view id from +188; with +0x13CD30 around the XUID,
// else from the rank +192); 3 the state 0. +160 = -1.
uint64_t OnState4109(const Stack& stack, uint32_t session) {
  ITC_NATIVE_RUNNING("sub_82293288 Session::OnState4109");
  const Stack frame = Frame(stack, 96);
  const schema::Session s(session);
  if (int32_t(LiveState(session)) != 11) {
    return StepEnd(frame, session);
  }
  s.set_upload_state(0);
  uint64_t r3 = session;
  const uint32_t pick = s.unknown_160();
  if (pick == 0) {
    r3 = SetNetState(frame, 4110);
  } else if (pick == 1) {
    r3 = SetNetState(frame, 4113);
  } else if (pick == 2) {
    SetNetState(frame, 4112);
    Store(kViewId, s.view_id());
    if (int32_t(Load(session + kLiveFlag)) != 0) {
      r3 = Call(frame, kLeaderboardRead, 0x82293328, {session, 0, s.xuid()}).r3;
    } else {
      r3 = Call(frame, kLeaderboardRead, 0x82293328, {session, s.unknown_192(), 0}).r3;
    }
  } else if (pick == 3) {
    r3 = SetNetState(frame, 0);
  }
  s.set_unknown_160(kNone);
  return r3;
}

// --- sub_82293358 ---

// The session's update: 0 when the counter [0x826C7958] is outside
// [0x826C7944]..[0x82618B7C] or player 1's controller isn't signed in and
// on Live; else the network state's handler (0 OnIdle, 4109, 4110, 4111,
// 4112 (negative: 0), 4113) and 1.
uint64_t Update(const Stack& stack, uint32_t session) {
  ITC_NATIVE_RUNNING("sub_82293358 Session::Update");
  const Stack frame = Frame(stack, 96);
  const uint32_t count = Load(kUpdateCount);
  if (count < Load(kUpdateLow) || count > Load(kUpdateHigh)) {
    return 0;
  }
  const uint32_t bit = ControllerBit();
  if ((bit & Load(kSignedInMask)) == 0 || (bit & G::live_mask()) == 0) {
    return 0;
  }
  switch (int32_t(G::session_state())) {
    case 0: OnIdle(frame, session); break;
    case 4109: OnState4109(frame, session); break;
    case 4110: OnState4110(frame, session); break;
    case 4111: OnState4111(frame, session); break;
    case 4112:
      if (int32_t(uint32_t(OnState4112(frame, session))) < 0) {
        return 0;
      }
      break;
    case 4113: OnState4113(frame, session); break;
    default: break;
  }
  return 1;
}

// --- sub_82293CD8 ---

// out = the vector rotated by the quaternion (2(q.v)q + (w² - q.q)v +
// 2w(q × v), probably), w the constant at 0x82000A34. Returns the f1 its
// last product leaves.
double QuaternionRotate(uint32_t out, uint32_t quaternion, uint32_t vector) {
  ITC_NATIVE_RUNNING("sub_82293CD8 Quaternion::Rotate");
  lifted::ScalarFloatMode();
  const schema::VectorLibVector q(quaternion);
  const schema::VectorLibVector v(vector);
  const schema::VectorLibVector o(out);
  const double qx = double(q.x());
  const double qx2 = double(float(qx * qx));
  const double qw = double(q.w());
  const double qy = double(q.y());
  const double vy = double(v.y());
  double vy_qy = double(float(vy * qy));
  const double qz = double(q.z());
  const double vz = double(v.z());
  double vy_qz = double(float(vy * qz));
  const double vx = double(v.x());
  double vz_qx = double(float(vz * qx));
  double vx_qy = double(float(vx * qy));
  const double w = double(guest::LoadFloat(kOne));
  double scale = base::Fmadds(qw, qw, -qx2);
  double two = double(guest::LoadFloat(kTwo));
  const double dot_yz = base::Fmadds(vz, qz, vy_qy);
  const double two_w = double(float(qw * two));
  const double cross_y = base::Fmadds(vx, qz, -vz_qx);
  const double cross_x = base::Fmadds(vz, qy, -vy_qz);
  const double cross_z = base::Fmadds(vy, qx, -vx_qy);
  scale = base::FmaddsNegated(qy, qy, -scale);
  const double dot = base::Fmadds(vx, qx, dot_yz);
  scale = base::FmaddsNegated(qz, qz, -scale);
  two = double(float(dot * two));
  double x = double(float(vx * scale));
  double y = double(float(vy * scale));
  double z = double(float(vz * scale));
  x = base::Fmadds(cross_x, two_w, x);
  y = base::Fmadds(cross_y, two_w, y);
  z = base::Fmadds(cross_z, two_w, z);
  o.set_x(float(base::Fmadds(qx, two, x)));
  o.set_y(float(base::Fmadds(qy, two, y)));
  o.set_z(float(base::Fmadds(qz, two, z)));
  o.set_w(float(w));
  return cross_z;
}

// --- sub_82293F68 ---

// out = the shape's rotation (its quaternion at +0) of the vector scaled by
// its +32, plus its +16.
Result ShapeToWorld(const Stack& stack, uint32_t out, uint32_t shape, uint32_t vector) {
  ITC_NATIVE_RUNNING("sub_82293F68 Shape::ToWorld");
  const Stack frame = Frame(stack, 144);
  lifted::ScalarFloatMode();
  const double scale = double(schema::Sub820B9680Shape(shape).unknown_32());
  const uint32_t scaled =
      uint32_t(Call(frame, kVec4Scaled, 0x82293F94, {frame.sp + 80, vector}, scale).r3);
  const uint32_t rotated = frame.sp + 96;
  const double f1 = QuaternionRotate(rotated, shape, scaled);
  const lifted::Result sum =
      Call(frame, kVec3Sum, 0x82293FB4, {out, rotated, shape + 16}, f1);
  return {out, sum.f1};
}

// --- sub_82293FD0 ---

// out = the shape's rotation of the vector scaled by its +32.
Result ShapeRotate(const Stack& stack, uint32_t out, uint32_t shape, uint32_t vector) {
  ITC_NATIVE_RUNNING("sub_82293FD0 Shape::Rotate");
  const Stack frame = Frame(stack, 128);
  lifted::ScalarFloatMode();
  const double scale = double(schema::Sub820B9680Shape(shape).unknown_32());
  const uint32_t scaled =
      uint32_t(Call(frame, kVec4Scaled, 0x82293FFC, {frame.sp + 80, vector}, scale).r3);
  const double f1 = QuaternionRotate(out, shape, scaled);
  return {out, f1};
}

// --- sub_821743A8 ---

namespace {

using RW = schema::RaceWorldGlobals;

// RaceSync's frame (1,808 bytes) and its locals.
constexpr uint32_t kSyncFrame = 1808;
constexpr uint32_t kScratch = 80;      // a float's word on its way through the FPU
constexpr uint32_t kIndex = 84;        // the racer index
constexpr uint32_t kOrientation = 96;  // the car's orientation (4 floats)
constexpr uint32_t kPosition = 112;    // the car's position (4 floats, w at +124)
constexpr uint32_t kCars = 140;        // the race data's cars (+48, 3,936 bytes each)
constexpr uint32_t kOldest = 148;      // the ring's oldest entry
constexpr uint32_t kInputsSource = 164;  // 0x826C62CC
constexpr uint32_t kRecord = 176;      // a 72-byte record (+16 its time key)
constexpr uint32_t kApplied = 256;     // the record applied (+16 its key, +40 a word, +44 the
                                       // orientation, +60 the position)
constexpr uint32_t kInputs = 336;      // 5 words of inputs
constexpr uint32_t kPacket = 368;      // the 75-byte packet sent (type 12 at +2)

// The ring of received records in the race world: 30 of 72 bytes at +9684
// (+16 each record's time key, -1 when free), their count +11844, the last
// key kept +11848, the record applied +9612 (its key +9628, its inputs +9632).
constexpr uint32_t kRing = 9684;
constexpr uint32_t kRingKeys = 9700;
constexpr uint32_t kRingCount = 30;
constexpr uint32_t kRecordSize = 72;
constexpr uint32_t kCurrent = 9612;

// Globals the sync reads.
constexpr uint32_t kReceivedKey = 0x826C609C;   // the last received record's key (-1 none)
constexpr uint32_t kReceivedWord = 0x826C659C;  // a word of the received record
constexpr uint32_t kReceivedQuat = 0x826C62B4;  // its orientation (4 floats)
constexpr uint32_t kReceivedPos = 0x826C61A4;   // its position (3 floats)
constexpr uint32_t kReceivedInputs = 0x826C62CC;  // its 20 bytes of inputs
constexpr uint32_t kRacerInputs = 0x826C5B30;   // per racer id, a pointer to its inputs
constexpr uint32_t kPeers = 0x826C7308;         // the peers (a vector of 384-byte entries)
constexpr uint32_t kHostPeer = 0x826C7318;      // the host's peer (+8 its address)
constexpr uint32_t kRaceDataFlags = 0x59AE4;    // the race data's flags (0x20: received)
constexpr uint32_t kFloatOne = 0x82000A34;
constexpr uint32_t kFloatW = 0x82000A30;

// Functions RaceSync calls.
constexpr uint32_t kVehicleGet = 0x820C0468;
constexpr uint32_t kBodyPosition = 0x820B67D8;
constexpr uint32_t kVec4Copy = 0x822940E0;
constexpr uint32_t kBodyOrientation = 0x820B6880;
constexpr uint32_t kFromTicks = 0x82101760;    // RaceTime::FromTicks
constexpr uint32_t kSetPosition = 0x820B6710;  // RigidBody::SetPosition
constexpr uint32_t kSyncFromBody = 0x820B13C8;  // Vehicle::SyncFromBody
constexpr uint32_t kResetTransform = 0x820B7998;  // CollisionObject::ResetTransform
constexpr uint32_t kSetOrientation = 0x820B71E8;  // RigidBody::SetOrientation
constexpr uint32_t kSendPacket = 0x8214AA70;   // the UDP send to a peer

// A float word through the FPU (lfs, then stfs), as the original copies it.
uint32_t ThroughFloat(uint32_t word) {
  lifted::Temp temp{};
  temp.u32 = word;
  const double value = double(temp.f32);
  temp.f32 = float(value);
  return temp.u32;
}

// A word and a doubleword stored big-endian at an unaligned address, in the
// original's pieces (a byte, a halfword or word, a byte).
void StoreBytes32(uint32_t at, uint32_t value) {
  guest::StoreU8(at + 3, uint8_t(value));
  guest::StoreU8(at, uint8_t(value >> 24));
  guest::StoreU16(at + 1, uint16_t(value >> 8));
}
void StoreBytes64(uint32_t at, uint64_t value) {
  guest::StoreU8(at + 7, uint8_t(value));
  guest::StoreU8(at, uint8_t(value >> 56));
  guest::StoreU32(at + 1, uint32_t(value >> 24));
  guest::StoreU16(at + 5, uint16_t(value >> 8));
}

// A RaceTime (sign bit, minutes at bit 16, seconds at bit 10, milliseconds)
// as signed milliseconds, the word the ring's keys hold.
uint32_t TimeKey(uint32_t time) {
  const uint64_t minutes = (time >> 16) & 0x7FFF;
  const uint64_t seconds = (time >> 10) & 0x3F;
  const uint64_t millis = (minutes * 60 + seconds) * 1000 + (time & 0x3FF);
  const int64_t sign = (time & 0x80000000u) != 0 ? -1 : 1;
  return uint32_t(int64_t(int32_t(uint32_t(millis))) * sign);
}

uint32_t RingKey(uint32_t race_world, uint32_t i) {
  return Load(race_world + kRingKeys + kRecordSize * i);
}
uint32_t RingRecord(uint32_t race_world, uint32_t i) {
  return race_world + kRing + kRecordSize * i;
}

// The inputs pointer of the racer at the manager's +offset.
uint32_t RacerInputs(uint32_t offset) {
  const uint32_t racer = Load(RW::racers_manager().address + offset);
  return Load(kRacerInputs + ((Load(racer + 20) << 2) & 0x3FC));
}

}  // namespace

// Once a tick from RaceWorld::Tick in a network race: for each racer, a
// remote car (its car's flags 0x400) takes the records received from the
// other console: a new one (by its key, the race time it was sent at) kept
// in the ring, then the record of the local race time (or the latest before
// it, if newer than the one applied) applied: its inputs given to the racer,
// its position and orientation set on the car's body. The local car (not
// flags 4, with a signed-in user) fills the type 12 packet: the user table's
// first doubleword and the signed-in user's XUID, the race time in
// milliseconds, its 20 bytes of inputs, a word of its progress, its
// orientation and position. Then the packet is sent to each peer (a host)
// or to the host. r3 back: the last call's.
uint64_t RaceSync(const Stack& stack, uint32_t race_world) {
  ITC_NATIVE_RUNNING("sub_821743A8 RaceSync::Tick");
  lifted::ScalarFloatMode();
  const Stack frame = Frame(stack, kSyncFrame);
  const uint32_t f = frame.sp;
  const schema::RaceWorld rw(race_world);
  uint64_t r3 = race_world;
  auto call = [&](uint32_t address, uint32_t lr, std::initializer_list<uint64_t> regs) {
    r3 = Call(frame, address, lr, regs).r3;
    return r3;
  };

  guest::StoreU8(f + kPacket + 2, 12);
  Store(f + kCars, RW::race_data() + 48);
  Store(f + kPosition + 12, ThroughFloat(Load(kFloatOne)));
  Store(f + kIndex, 0);
  if (int32_t(schema::RaceManager(RW::racers_manager().address).racer_count()) > 0) {
    const uint32_t w_word = Load(kFloatW);
    Store(f + kInputsSource, kReceivedInputs);
    uint32_t offset = 2308;  // the manager's racers (4 bytes each)
    do {
      const uint32_t racer = Load(RW::racers_manager().address + offset);
      const uint32_t car = Load(racer + 24) * 3936 + Load(f + kCars);
      const uint32_t vehicle = uint32_t(call(kVehicleGet, 0x8217445C, {Load(racer + 20)}));
      const schema::Vehicle v(vehicle);
      const uint32_t position = uint32_t(call(kBodyPosition, 0x82174468, {Load(v.body_address())}));
      call(kVec4Copy, 0x82174474, {f + kPosition, position});
      const uint32_t orientation =
          uint32_t(call(kBodyOrientation, 0x8217447C, {Load(v.body_address())}));
      guest::StoreU64(f + kOrientation, guest::LoadU64(orientation));
      guest::StoreU64(f + kOrientation + 8, guest::LoadU64(orientation + 8));
      const uint32_t flags = Load(car + 3888);
      if (((flags >> 10) & 1) != 0) {
        // A remote car.
        if (((Load(RW::race_data() + kRaceDataFlags) >> 5) & 1) == 0) {
          // Nothing received: the ring emptied.
          Store(kReceivedKey, kNone);
          rw.set_unknown_9628(kNone);
          for (uint32_t i = 0; i < kRingCount; i++) {
            Store(race_world + kRingKeys + kRecordSize * i, kNone);
          }
          rw.set_unknown_11848(kNone);
          rw.set_unknown_11844(0);
        } else if (int32_t(Load(kReceivedKey)) != -1) {
          const uint32_t progress = RW::race_progress();
          const uint32_t time = uint32_t(
              call(kFromTicks, 0x821744D0, {schema::RaceProgressPart(progress).unknown_6116()}));
          const uint32_t applied = rw.unknown_9628();
          uint32_t received = Load(kReceivedKey);
          if ((int32_t(applied) == -1 || received > applied) && received != rw.unknown_11848()) {
            // The received record kept in the ring: in a free entry, or over
            // the oldest when it holds 31 (probably never).
            Store(f + kRecord + 16, received);
            call(kMemcpy, 0x8217450C, {f + kRecord + 20, Load(f + kInputsSource), 20});
            lifted::ScalarFloatMode();
            Store(f + kRecord + 40, Load(kReceivedWord));
            const uint32_t floats[7] = {kReceivedQuat,     kReceivedQuat + 4, kReceivedQuat + 8,
                                        kReceivedQuat + 12, kReceivedPos,     kReceivedPos + 4,
                                        kReceivedPos + 8};
            for (uint32_t k = 0; k < 7; k++) {
              Store(f + kScratch, ThroughFloat(Load(floats[k])));
              Store(f + kRecord + 44 + 4 * k, Load(f + kScratch));
            }
            uint32_t oldest_key = kNone;
            for (uint32_t i = 0; i < kRingCount; i++) {
              const uint32_t key = RingKey(race_world, i);
              if (int32_t(key) == -1) {
                call(kMemcpy, 0x821745DC, {RingRecord(race_world, i), f + kRecord, kRecordSize});
                rw.set_unknown_11844(rw.unknown_11844() + 1);
                received = Load(kReceivedKey);
                break;
              }
              if (key < oldest_key) {
                oldest_key = key;
                Store(f + kOldest, i);
              }
            }
            if (rw.unknown_11844() - 1 == kRingCount) {
              call(kMemcpy, 0x82174618,
                   {RingRecord(race_world, Load(f + kOldest)), f + kRecord, kRecordSize});
              received = Load(kReceivedKey);
            }
            rw.set_unknown_11848(received);
          }
          // The record of the local race time, else the latest before it.
          Store(f + kApplied + 16, kNone);
          const uint32_t now = TimeKey(time);
          bool apply = false;
          bool exact = false;
          for (uint32_t i = 0; i < kRingCount; i++) {
            if (now == RingKey(race_world, i)) {
              call(kMemcpy, 0x8217469C, {f + kApplied, RingRecord(race_world, i), kRecordSize});
              exact = int32_t(Load(f + kApplied + 16)) != -1;
              apply = exact;
              break;
            }
          }
          if (!exact) {
            uint32_t best = 0;
            bool found = false;
            Store(f + kRecord + 16, 0);
            for (uint32_t i = 0; i < kRingCount; i++) {
              const uint32_t key = RingKey(race_world, i);
              if (int32_t(key) != -1 && key < now && best < key) {
                call(kMemcpy, 0x821746EC,
                     {f + kRecord, RingRecord(race_world, i), kRecordSize});
                found = true;
                best = Load(f + kRecord + 16);
              }
            }
            if (found) {
              const uint32_t current = rw.unknown_9628();
              if (int32_t(current) == -1 || best > current) {
                call(kMemcpy, 0x82174728, {f + kApplied, f + kRecord, kRecordSize});
                apply = int32_t(best) != -1;
              }
            }
          }
          if (apply) {
            call(kMemcpy, 0x82174740, {race_world + kCurrent, f + kApplied, kRecordSize});
          }
          if (int32_t(rw.unknown_9628()) != -1) {
            // The applied record's inputs to the racer.
            for (uint32_t k = 0; k < 5; k++) {
              Store(f + kInputs + 4 * k, Load(race_world + 9632 + 4 * k));
            }
            const uint32_t inputs = RacerInputs(offset);
            for (uint32_t k = 0; k < 5; k++) {
              Store(inputs + 4 * k, Load(f + kInputs + 4 * k));
            }
            if (int32_t(Load(f + kApplied + 16)) != -1) {
              // Its position and orientation on the car's body.
              lifted::ScalarFloatMode();
              Store(f + kPosition + 12, ThroughFloat(w_word));
              const uint32_t progress_now = RW::race_progress();
              Store(f + 136, Load(f + kApplied + 60));
              Store(f + 160, Load(f + kApplied + 64));
              Store(f + 144, Load(f + kApplied + 68));
              Store(f + kPosition, ThroughFloat(Load(f + 136)));
              Store(f + kPosition + 4, ThroughFloat(Load(f + 160)));
              Store(f + kPosition + 8, ThroughFloat(Load(f + 144)));
              call(kSetPosition, 0x821747F4, {Load(v.body_address()), f + kPosition});
              call(kSyncFromBody, 0x821747FC, {vehicle});
              call(kResetTransform, 0x82174804, {Load(v.collision_object_address())});
              Store(f + 128, Load(f + kApplied + 44));
              Store(f + 152, Load(f + kApplied + 48));
              Store(f + 156, Load(f + kApplied + 52));
              Store(f + 132, Load(f + kApplied + 56));
              lifted::ScalarFloatMode();
              Store(f + kOrientation, ThroughFloat(Load(f + 128)));
              Store(f + kOrientation + 4, ThroughFloat(Load(f + 152)));
              Store(f + kOrientation + 8, ThroughFloat(Load(f + 156)));
              Store(f + kOrientation + 12, ThroughFloat(Load(f + 132)));
              call(kSetOrientation, 0x82174850, {Load(v.body_address()), f + kOrientation});
              call(kSyncFromBody, 0x82174858, {vehicle});
              call(kResetTransform, 0x82174860, {Load(v.collision_object_address())});
              Store(progress_now + Load(racer + 24) * 972 + 2972, Load(f + kApplied + 40));
            }
          }
          // The ring's records up to the applied one dropped.
          if (rw.unknown_11844() != 0 && int32_t(rw.unknown_9628()) != -1) {
            for (uint32_t i = 0; i < kRingCount; i++) {
              if (RingKey(race_world, i) <= rw.unknown_9628()) {
                Store(race_world + kRingKeys + kRecordSize * i, kNone);
                rw.set_unknown_11844(rw.unknown_11844() - 1);
              }
            }
          }
        }
      } else if (((flags >> 2) & 1) == 0) {
        // The local car, with a signed-in user: the packet filled.
        const uint32_t signed_in = Load(kSignedInMask);
        uint32_t user = 0;
        while (user < 4 && ((1u << user) & signed_in) == 0) {
          user++;
        }
        if (user < 4) {
          lifted::ScalarFloatMode();
          const uint32_t progress = RW::race_progress();
          const uint32_t p = f + kPacket;
          Store(f + kScratch, ThroughFloat(Load(f + kPosition)));
          uint32_t word = Load(f + kScratch);
          Store(f + kScratch, ThroughFloat(Load(f + kPosition + 4)));
          StoreBytes32(p + 63, word);
          word = Load(f + kScratch);
          Store(f + kScratch, ThroughFloat(Load(f + kPosition + 8)));
          StoreBytes32(p + 67, word);
          word = Load(f + kScratch);
          Store(f + kScratch, ThroughFloat(Load(f + kOrientation)));
          StoreBytes32(p + 71, word);
          StoreBytes64(p + 3, guest::LoadU64(kUsers));
          word = Load(f + kScratch);
          Store(f + kScratch, ThroughFloat(Load(f + kOrientation + 4)));
          StoreBytes32(p + 47, word);
          StoreBytes64(p + 11, guest::LoadU64(kUsers + 144 + (user << 3)));
          word = Load(f + kScratch);
          Store(f + kScratch, ThroughFloat(Load(f + kOrientation + 8)));
          StoreBytes32(p + 51, word);
          word = Load(f + kScratch);
          Store(f + kScratch, ThroughFloat(Load(f + kOrientation + 12)));
          StoreBytes32(p + 55, word);
          StoreBytes32(p + 59, Load(f + kScratch));
          StoreBytes32(p + 43, Load(progress + Load(racer + 24) * 972 + 2972));
          call(kMemcpy, 0x82174A9C, {p + 23, RacerInputs(offset), 20});
          const schema::RaceProgressPart part(progress);
          call(kFromTicks, 0x82174AA4, {part.unknown_6116()});
          const uint32_t time = uint32_t(call(kFromTicks, 0x82174AAC, {part.unknown_6116()}));
          StoreBytes32(p + 19, TimeKey(time));
        }
      }
      Store(f + kIndex, Load(f + kIndex) + 1);
      offset += 4;
    } while (int32_t(Load(f + kIndex)) <
             int32_t(schema::RaceManager(RW::racers_manager().address).racer_count()));
  }

  if (Load(kNetFlags + 4) != 0) {
    // To each peer (the asserts on the vector's bounds as the original's).
    uint32_t begin = Load(kPeers + 4);
    uint32_t end = Load(kPeers + 8);
    if (begin > end) lifted::Trap(22);
    uint32_t peer = begin;
    while (true) {
      if (begin > end) lifted::Trap(22);
      if (peer == end) break;
      if (!(peer < end)) lifted::Trap(22);
      call(kSendPacket, 0x82174B84, {f + kPacket, Load(peer + 8)});
      end = Load(kPeers + 8);
      if (!(peer < end)) lifted::Trap(22);
      begin = Load(kPeers + 4);
      peer += 384;
    }
  } else {
    call(kSendPacket, 0x82174BB4, {f + kPacket, Load(kHostPeer + 8)});
  }
  lifted::ScalarFloatMode();
  return r3;
}

void RaceSyncRegs(lifted::Regs& ctx) {
  ctx.r3.u64 = RaceSync({ctx.r1.u32, ctx.r13.u64}, ctx.r3.u32);
}

}  // namespace network::session

// --- Entries ---

namespace {

namespace ns = network::session;

ns::Stack StackOf(const lifted::Regs& ctx) { return {ctx.r1.u32, ctx.r13.u64}; }

}  // namespace

ITC_NATIVE_ENTRY_ALWAYS(82291478) { ctx.r3.u64 = ns::CarProperty(); }
ITC_NATIVE_ENTRY_ALWAYS(82291520) { ctx.r3.u64 = ns::SetPlayer(StackOf(ctx)); }
ITC_NATIVE_ENTRY_ALWAYS(822916D0) { ctx.r3.u64 = ns::DebugIdle(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82291760) { ctx.r3.u64 = ns::OnState4113(StackOf(ctx), ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(822917B8) { ctx.r3.u64 = ns::Create(StackOf(ctx), ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82291858) { ctx.r3.u64 = ns::Join(StackOf(ctx), ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82291920) { ctx.r3.u64 = ns::Start(StackOf(ctx), ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(822919A0) { ctx.r3.u64 = ns::End(StackOf(ctx), ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82291A40) { ctx.r3.u64 = ns::Leave(StackOf(ctx), ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82291AD0) { ctx.r3.u64 = ns::Delete(StackOf(ctx), ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82291B50) { ctx.r3.u64 = ns::OnState4112(StackOf(ctx), ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82291C48) { ctx.r3.u64 = ns::DebugState4109(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82291D28) { ctx.r3.u64 = ns::DebugState4110(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82291F20) { ctx.r3.u64 = ns::DebugState4111(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82292020) { ctx.r3.u64 = ns::PollLeaderboardRead(StackOf(ctx), ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82292338) { ctx.r3.u64 = ns::UploadDone(StackOf(ctx), ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(822923B8) { ctx.r3.u64 = ns::RequestDone(); }
ITC_NATIVE_ENTRY_ALWAYS(822923D8) {
  ctx.r3.u64 = ns::ReadStats(StackOf(ctx), ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82292518) {
  ctx.r3.u64 = ns::ReadReplay(StackOf(ctx), ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82292768) {
  ctx.r3.u64 = ns::ShowGamerCard(StackOf(ctx), ctx.r3.u32, uint32_t(ctx.lr));
}
ITC_NATIVE_ENTRY_ALWAYS(82292828) { ctx.r3.u64 = ns::DebugDraw(StackOf(ctx), ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82292938) { ctx.r3.u64 = ns::OnIdle(StackOf(ctx), ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(822929E8) { ctx.r3.u64 = ns::OnState4110(StackOf(ctx), ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82292A48) { ctx.r3.u64 = ns::ReadMemberStats(StackOf(ctx), ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82292B28) {
  ctx.r3.u64 = ns::WriteStats(StackOf(ctx), ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82292DB8) { ctx.r3.u64 = ns::EnumerateStats(StackOf(ctx), ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82292E98) { ctx.r3.u64 = ns::StepRace(StackOf(ctx), ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82292FB0) { ctx.r3.u64 = ns::OnState4111(StackOf(ctx), ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82293028) { ctx.r3.u64 = ns::Upload(StackOf(ctx), ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82293190) { ctx.r3.u64 = ns::StepEnd(StackOf(ctx), ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82293288) { ctx.r3.u64 = ns::OnState4109(StackOf(ctx), ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82293358) { ctx.r3.u64 = ns::Update(StackOf(ctx), ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82293CD8) {
  ctx.f1.f64 = ns::QuaternionRotate(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82293F68) {
  const ns::Result result = ns::ShapeToWorld(StackOf(ctx), ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
  ctx.r3.u64 = result.r3;
  ctx.f1.f64 = result.f1;
}
ITC_NATIVE_ENTRY_ALWAYS(82293FD0) {
  const ns::Result result = ns::ShapeRotate(StackOf(ctx), ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
  ctx.r3.u64 = result.r3;
  ctx.f1.f64 = result.f1;
}
