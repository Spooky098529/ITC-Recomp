// The netmgr-b unit's hand ports (docs/multiplayer.md, "The netcode made native").
//
// The network manager's session and message functions (system-services.md):
// plain C++ over the originals' loads and stores in their order. `sp` is the
// caller's stack pointer (an original's frame is reserved below it, its back
// chain written, its register saves not) and `r13` the thread's block, both
// passed on to the guest calls. Functions outside this unit are called by
// address through the dispatch table. Never seen in play.

#include "network/manager_b.h"

#include "base/log.h"
#include "guest.h"
#include "hooks/native_entry.h"
#include "lifted/lifted.h"
#include "lifted/regs.h"

#include <initializer_list>

namespace network {

namespace {

// A guest frame of `bytes` below `sp`, its back chain written.
uint32_t Frame(uint32_t sp, uint32_t bytes) {
  const uint32_t frame = sp - bytes;
  guest::StoreU32(frame, sp);
  return frame;
}

// A call by address through the dispatch table from a frame at `sp`,
// returning to `lr`, with r3 onward and f1.
lifted::Result CallAt(uint32_t address, uint32_t sp, uint64_t r13, uint32_t lr,
                      std::initializer_list<uint64_t> regs = {}, double f1 = 0.0) {
  lifted::Args args;
  args.r1 = sp;
  args.r13 = r13;
  int i = 0;
  for (const uint64_t value : regs) {
    args.r[i++] = value;
  }
  args.f[0] = f1;
  args.lr = lr;
  return lifted::Call(address, args);
}

// A lis/addi constant as the register holds it (sign-extended).
constexpr uint64_t Constant(uint32_t value) { return uint64_t(int64_t(int32_t(value))); }

uint32_t Load(uint32_t address) { return guest::LoadU32(address); }
void Store(uint32_t address, uint32_t value) { guest::StoreU32(address, value); }

}  // namespace


// --- The Live session (SysLiveSession, 144 bytes) ---

namespace {

// The session's words (system_services.toml's SysLiveSession; the names
// are from reading these functions, probably).
constexpr uint32_t kSessionHandle = 0;       // XSessionCreate's handle (-1: none)
constexpr uint32_t kSessionHost = 4;         // nonzero: the host (flags |= 1 at create)
constexpr uint32_t kSessionInfo = 8;         // XSESSION_INFO (60 bytes, XSessionCreate's out)
constexpr uint32_t kSessionNonce = 72;       // the nonce (u64, XSessionCreate's out)
constexpr uint32_t kSessionFlags = 80;       // XSessionCreate's flags (0x10 arbitration)
constexpr uint32_t kSessionUser = 84;        // the creating user's index
constexpr uint32_t kSessionHandler = 88;     // a word set when a step fails (an address)
constexpr uint32_t kSessionOverlapped = 92;  // the pending call's XOVERLAPPED (28 bytes)
constexpr uint32_t kSessionPublic = 120;     // public slots
constexpr uint32_t kSessionPrivate = 124;    // private slots
constexpr uint32_t kSessionPublicUsed = 128;
constexpr uint32_t kSessionPrivateUsed = 132;
constexpr uint32_t kSessionResults = 136;    // the arbitration results (operator new)
constexpr uint32_t kSessionState = 140;      // the step: 1 create, 4 arbitrate, 6 start, ...

// The user table (NetUserTable, 0x826C7670): the count (u8 +12), the XUIDs
// (+144, 8 each), +292 (nonzero: private slots) and +300 (a word per user).
constexpr uint32_t kUsersCount = 12;
constexpr uint32_t kUsersXuids = 144;
constexpr uint32_t kUsersPrivate = 292;
constexpr uint32_t kUsersIndices = 300;

// Imports' wrappers and the C runtime, called by address.
constexpr uint32_t kXSessionCreate = 0x82575E50;
constexpr uint32_t kXSessionModify = 0x82575FE0;
constexpr uint32_t kXSessionDelete = 0x82576080;
constexpr uint32_t kXSessionJoinLocal = 0x82576130;    // probably
constexpr uint32_t kXSessionJoinRemote = 0x825761D8;   // probably
constexpr uint32_t kXSessionLeaveLocal = 0x82576280;   // probably
constexpr uint32_t kXSessionLeaveRemote = 0x82576328;  // probably
constexpr uint32_t kXSessionArbitrationRegister = 0x825763D0;  // probably
constexpr uint32_t kXSessionStart = 0x825764A8;
constexpr uint32_t kXSessionEnd = 0x82576540;
constexpr uint32_t kXSessionWriteStats = 0x825766E0;   // probably
constexpr uint32_t kOverlappedError = 0x82295700;      // XGetOverlappedExtendedError (probably)
constexpr uint32_t kCloseHandle = 0x82294E20;
constexpr uint32_t kOperatorNew = 0x825A6940;
constexpr uint32_t kOperatorDelete = 0x825A71C0;
constexpr uint32_t kMemset = 0x825A71D0;
constexpr uint32_t kMemcpy7410 = 0x825A7410;
constexpr uint32_t kMemcpy7830 = 0x825A7830;
constexpr uint32_t kMemcpyS = 0x825A7270;
constexpr uint32_t kGetTickCount = 0x822956F0;

// The player 0 controller's index word (0x826BABA4).
constexpr uint32_t kControllerIndex = 0x826BABA4;

// The overlapped result's error when the call failed: kOverlappedError(0)
// from `frame`, as the originals call it (its r3 0).
void NoteFailure(uint32_t frame, uint64_t r13, uint32_t lr) {
  CallAt(kOverlappedError, frame, r13, lr, {0});
}

// The used slots after a join or leave of `count` users: the private ones
// (capped at the private slots on a join) when the table's +292 is set,
// else the public ones.
void AddJoined(uint32_t session, uint32_t users) {
  const uint32_t count = guest::LoadU8(users + kUsersCount);
  uint32_t to_public = count;
  if (Load(users + kUsersPrivate) != 0) {
    const uint32_t used = Load(session + kSessionPrivateUsed);
    to_public = 0;
    const uint32_t slots = Load(session + kSessionPrivate);
    const uint32_t sum = used + count;
    Store(session + kSessionPrivateUsed, sum);
    if (sum > slots) {
      Store(session + kSessionPrivateUsed, slots);
    }
  }
  Store(session + kSessionPublicUsed, to_public + Load(session + kSessionPublicUsed));
}

void SubtractLeft(uint32_t session, uint32_t users) {
  const bool to_private = Load(users + kUsersPrivate) != 0;
  const uint32_t count = guest::LoadU8(users + kUsersCount);
  const uint32_t field = to_private ? kSessionPrivateUsed : kSessionPublicUsed;
  Store(session + field, Load(session + field) - count);
}

// One XSESSION_VIEW_PROPERTIES at `frame + 80` (view 0xFFFF0000, 2
// properties at `frame + props`): 0x1000800A = 0 and 0x1000800B = the
// XUID's two halves xor'ed (both XUSER_DATA type 1).
void BuildStatsView(uint32_t frame, uint32_t props, uint64_t xuid) {
  guest::StoreU8(frame + props + 8, 1);
  guest::StoreU8(frame + props + 32, 1);
  Store(frame + props, 0x1000800A);
  Store(frame + props + 16, 0);
  Store(frame + props + 24, 0x1000800B);
  Store(frame + 84, 2);
  Store(frame + 80, 0xFFFF0000);
  Store(frame + 88, frame + props);
  Store(frame + props + 40, uint32_t(xuid >> 32) ^ uint32_t(xuid));
}

}  // namespace

uint64_t LiveSessionCreate(uint32_t session, uint32_t private_slots, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214E6C8 LiveSession::Create");
  const uint32_t frame = Frame(sp, 112);
  uint32_t slots;
  if (private_slots == 0) {
    slots = 1;
    Store(session + kSessionPublic, 1);
  } else {
    slots = 2;
    Store(session + kSessionPublic, 0);
  }
  Store(session + kSessionPrivate, slots);
  const uint32_t host = Load(session + kSessionHost);
  Store(session + kSessionPublicUsed, 0);
  Store(session + kSessionPrivateUsed, 0);
  if (int32_t(host) != 0) {
    Store(session + kSessionFlags, Load(session + kSessionFlags) | 1);
  }
  const uint32_t overlapped = session + kSessionOverlapped;
  CallAt(kMemset, frame, r13, 0x8214E738, {overlapped, 0, 28});
  return CallAt(kXSessionCreate, frame, r13, 0x8214E75C,
                {Load(session + kSessionFlags), Load(session + kSessionUser),
                 Load(session + kSessionPublic), Load(session + kSessionPrivate),
                 session + kSessionNonce, session + kSessionInfo, overlapped, session})
      .r3;
}

void LiveSessionModify(uint32_t session, uint32_t flags, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214E778 LiveSession::Modify");
  const uint32_t frame = Frame(sp, 112);
  const int32_t state = int32_t(Load(session + kSessionState));
  if (state <= 1 || state >= 11) {
    return;
  }
  const uint32_t mixed = (Load(session + kSessionFlags) & ~0x710u) | (flags & 0x710u);
  const uint32_t overlapped = session + kSessionOverlapped;
  Store(session + kSessionFlags, mixed);
  CallAt(kMemset, frame, r13, 0x8214E7CC, {overlapped, 0, 28});
  const uint32_t result = uint32_t(
      CallAt(kXSessionModify, frame, r13, 0x8214E7E4,
             {Load(session + kSessionHandle), Load(session + kSessionFlags),
              Load(session + kSessionPublic), Load(session + kSessionPrivate), overlapped})
          .r3);
  if (result != 997) {
    NoteFailure(frame, r13, 0x8214E7F4);
  }
  Store(session + kSessionState, 10);
}

void LiveSessionJoinLocal(uint32_t session, uint32_t users, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214E850 LiveSession::JoinLocal");
  const uint32_t frame = Frame(sp, 144);
  // One user: player 0's controller, its private slot flag the table's +292.
  Store(frame + 80, Load(kControllerIndex));
  Store(frame + 96, Load(users + kUsersPrivate));
  const uint32_t result = uint32_t(CallAt(kXSessionJoinLocal, frame, r13, 0x8214E898,
                                          {Load(session + kSessionHandle), 1, frame + 80,
                                           frame + 96, 0})
                                       .r3);
  if (result != 0) {
    NoteFailure(frame, r13, 0x8214E8A8);
    return;
  }
  AddJoined(session, users);
}

void LiveSessionJoinRemote(uint32_t session, uint32_t users, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214E908 LiveSession::JoinRemote");
  const uint32_t frame = Frame(sp, 160);
  const uint32_t count = guest::LoadU8(users + kUsersCount);
  if (count != 0) {
    // A private slot flag per user (frame + 80), the XUIDs copied (+96).
    const uint32_t flag = Load(users + kUsersPrivate);
    for (uint32_t i = 0; i < count; i++) {
      Store(frame + 80 + 4 * i, flag);
    }
    CallAt(kMemcpy7830, frame, r13, 0x8214E950, {frame + 96, users + kUsersXuids, count * 8});
  }
  const uint32_t result = uint32_t(CallAt(kXSessionJoinRemote, frame, r13, 0x8214E968,
                                          {Load(session + kSessionHandle), count, frame + 96,
                                           frame + 80, 0})
                                       .r3);
  if (result != 0) {
    NoteFailure(frame, r13, 0x8214E978);
    return;
  }
  AddJoined(session, users);
}

void LiveSessionLeaveLocal(uint32_t session, uint32_t users, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214E9C8 LiveSession::LeaveLocal");
  const uint32_t frame = Frame(sp, 224);
  if (guest::LoadU8(users + kUsersCount) != 0) {
    for (uint32_t i = 0; i < guest::LoadU8(users + kUsersCount); i++) {
      const uint32_t flags = Load(session + kSessionFlags);
      const uint32_t index = Load(users + kUsersIndices + 4 * i);
      Store(frame + 96 + 4 * i, index);
      if ((flags & 0x10) == 0) {
        continue;
      }
      const int32_t state = int32_t(Load(session + kSessionState));
      if (state != 6 && state != 7) {
        continue;
      }
      // The arbitrated session's stats for the user (its index word as
      // the XUID's low half).
      const uint64_t xuid = guest::LoadU64(users + kUsersXuids + 8 * i);
      const uint32_t handle = Load(session + kSessionHandle);
      BuildStatsView(frame, 112, xuid);
      if (uint32_t(CallAt(kXSessionWriteStats, frame, r13, 0x8214EA90,
                          {handle, uint64_t(index), 1, frame + 80, 0})
                       .r3) != 0) {
        NoteFailure(frame, r13, 0x8214EAA0);
      }
    }
  }
  const uint32_t result = uint32_t(
      CallAt(kXSessionLeaveLocal, frame, r13, 0x8214EAD0,
             {Load(session + kSessionHandle), guest::LoadU8(users + kUsersCount), frame + 96, 0})
          .r3);
  if (result != 0) {
    NoteFailure(frame, r13, 0x8214EAE0);
    return;
  }
  SubtractLeft(session, users);
}

void LiveSessionLeaveRemote(uint32_t session, uint32_t users, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214EB28 LiveSession::LeaveRemote");
  const uint32_t frame = Frame(sp, 240);
  if (guest::LoadU8(users + kUsersCount) != 0) {
    for (uint32_t i = 0; i < guest::LoadU8(users + kUsersCount); i++) {
      const uint32_t flags = Load(session + kSessionFlags);
      const uint64_t xuid = guest::LoadU64(users + kUsersXuids + 8 * i);
      guest::StoreU64(frame + 96 + 8 * i, xuid);
      if ((flags & 0x10) == 0) {
        continue;
      }
      const int32_t state = int32_t(Load(session + kSessionState));
      if (state != 6 && state != 7) {
        continue;
      }
      const uint32_t handle = Load(session + kSessionHandle);
      BuildStatsView(frame, 128, guest::LoadU64(users + kUsersXuids + 8 * i));
      if (uint32_t(CallAt(kXSessionWriteStats, frame, r13, 0x8214EBE8,
                          {handle, xuid, 1, frame + 80, 0})
                       .r3) != 0) {
        NoteFailure(frame, r13, 0x8214EBF8);
      }
    }
  }
  const uint32_t result = uint32_t(
      CallAt(kXSessionLeaveRemote, frame, r13, 0x8214EC24,
             {Load(session + kSessionHandle), guest::LoadU8(users + kUsersCount), frame + 96, 0})
          .r3);
  if (result != 0) {
    NoteFailure(frame, r13, 0x8214EC34);
    return;
  }
  SubtractLeft(session, users);
}

void LiveSessionArbitrate(uint32_t session, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214EC80 LiveSession::Arbitrate");
  const uint32_t frame = Frame(sp, 112);
  const uint32_t overlapped = session + kSessionOverlapped;
  Store(frame + 80, 0);
  Store(session + kSessionResults, 0);
  CallAt(kMemset, frame, r13, 0x8214ECB8, {overlapped, 0, 28});
  // The results' size asked first (no buffer, no overlapped), then the
  // buffer allocated and the call made again.
  CallAt(kXSessionArbitrationRegister, frame, r13, 0x8214ECD4,
         {Load(session + kSessionHandle), 0, guest::LoadU64(session + kSessionNonce), frame + 80,
          0, 0});
  const uint32_t results =
      uint32_t(CallAt(kOperatorNew, frame, r13, 0x8214ECDC, {Load(frame + 80)}).r3);
  const uint64_t nonce = guest::LoadU64(session + kSessionNonce);
  const uint32_t handle = Load(session + kSessionHandle);
  Store(session + kSessionResults, results);
  const uint32_t result = uint32_t(CallAt(kXSessionArbitrationRegister, frame, r13, 0x8214ECFC,
                                          {handle, 0, nonce, frame + 80, results, overlapped})
                                       .r3);
  if (result != 997) {
    NoteFailure(frame, r13, 0x8214ED0C);
  }
  Store(session + kSessionState, 4);
}

void LiveSessionSetState(uint32_t session, int32_t state, uint32_t arg, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214ED30 LiveSession::SetState");
  const uint32_t frame = Frame(sp, 112);
  // What the old step leaves.
  const int32_t old = int32_t(Load(session + kSessionState));
  if (old == 5) {
    const uint32_t results = Load(session + kSessionResults);
    if (results != 0) {
      CallAt(kOperatorDelete, frame, r13, 0x8214ED88, {results});
      Store(session + kSessionResults, 0);
    }
  } else if (old == 7 || old == 9) {
    Store(session + kSessionPublicUsed, 0);
    Store(session + kSessionPrivateUsed, 0);
    Store(session + kSessionHandler, 0);
  }
  // What the new one starts.
  const uint32_t overlapped = session + kSessionOverlapped;
  switch (state) {
    case 1:
    case 12:
      LiveSessionCreate(session, arg, frame, r13);
      break;
    case 4:
      LiveSessionArbitrate(session, frame, r13);
      break;
    case 6:
      CallAt(kMemset, frame, r13, 0x8214EE3C, {overlapped, 0, 28});
      CallAt(kXSessionStart, frame, r13, 0x8214EE4C, {Load(session + kSessionHandle), 0, overlapped});
      break;
    case 8:
      CallAt(kMemset, frame, r13, 0x8214EE18, {overlapped, 0, 28});
      CallAt(kXSessionEnd, frame, r13, 0x8214EE24, {Load(session + kSessionHandle), overlapped});
      break;
    case 11: {
      CallAt(kMemset, frame, r13, 0x8214EDEC, {overlapped, 0, 28});
      const uint32_t handle = Load(session + kSessionHandle);
      if (int32_t(handle) != -1) {
        CallAt(kXSessionDelete, frame, r13, 0x8214EE00, {handle, overlapped});
      }
      break;
    }
    default:
      break;
  }
  Store(session + kSessionState, uint32_t(state));
}

namespace {

// The common completion of a pending step: nothing while the overlapped is
// still 997 (pending); when XGetOverlappedExtendedError answers 0 or more,
// the state `ok` and the event `ok_event`; else, when `failed` isn't -1,
// the state `failed`, the event `failed_event` and the handler word set to
// `handler` (when not 0).
void CompleteStep(uint32_t session, int32_t ok, uint32_t ok_event, int32_t failed,
                  uint32_t failed_event, uint32_t handler, uint32_t sp, uint64_t r13,
                  uint32_t lr_error) {
  const uint32_t frame = Frame(sp, 96);
  const uint32_t overlapped = session + kSessionOverlapped;
  if (Load(overlapped) == 997) {
    return;
  }
  const int32_t error =
      int32_t(uint32_t(CallAt(kOverlappedError, frame, r13, lr_error, {overlapped}).r3));
  if (error >= 0) {
    LiveSessionSetState(session, ok, 0, frame, r13);
    NetworkEvent(ok_event, frame, r13);
    return;
  }
  if (failed < 0) {
    return;
  }
  LiveSessionSetState(session, failed, 0, frame, r13);
  NetworkEvent(failed_event, frame, r13);
  if (handler != 0) {
    Store(session + kSessionHandler, handler);
  }
}

}  // namespace

void LiveSessionPollModify(uint32_t session, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214EE60 LiveSession::PollModify");
  CompleteStep(session, 2, 8, -1, 0, 0, sp, r13, 0x8214EE88);
}

void LiveSessionPollCreate(uint32_t session, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214EEC0 LiveSession::PollCreate");
  CompleteStep(session, 2, 0, -1, 0, 0, sp, r13, 0x8214EEE8);
}

void LiveSessionPollArbitrate(uint32_t session, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214EF20 LiveSession::PollArbitrate");
  CompleteStep(session, 5, 1, 2, 2, 0x82009150, sp, r13, 0x8214EF48);
}

void LiveSessionPollStart(uint32_t session, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214EFA0 LiveSession::PollStart");
  CompleteStep(session, 7, 3, 2, 4, 0x82009194, sp, r13, 0x8214EFC8);
}

void LiveSessionPollEnd(uint32_t session, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214F020 LiveSession::PollEnd");
  CompleteStep(session, 9, 5, 7, 6, 0x820091C4, sp, r13, 0x8214F048);
}

void LiveSessionPollDelete(uint32_t session, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214F0A0 LiveSession::PollDelete");
  const uint32_t frame = Frame(sp, 96);
  if (Load(session + kSessionOverlapped) == 997) {
    return;
  }
  CallAt(kCloseHandle, frame, r13, 0x8214F0C8, {Load(session + kSessionHandle)});
  Store(session + kSessionHandle, 0xFFFFFFFF);
  LiveSessionSetState(session, 0, 0, frame, r13);
  NetworkEvent(7, frame, r13);
}

void LiveSessionPollRecreate(uint32_t session, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214F100 LiveSession::PollRecreate");
  CompleteStep(session, 2, 9, -1, 0, 0, sp, r13, 0x8214F128);
}

void LiveSessionPoll(uint32_t session, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214F160 LiveSession::Poll");
  switch (int32_t(Load(session + kSessionState))) {
    case 1:
      LiveSessionPollCreate(session, sp, r13);
      break;
    case 4:
      LiveSessionPollArbitrate(session, sp, r13);
      break;
    case 6:
      LiveSessionPollStart(session, sp, r13);
      break;
    case 8:
      LiveSessionPollEnd(session, sp, r13);
      break;
    case 10:
      LiveSessionPollModify(session, sp, r13);
      break;
    case 11:
      LiveSessionPollDelete(session, sp, r13);
      break;
    case 12:
      LiveSessionPollRecreate(session, sp, r13);
      break;
    default:
      break;
  }
}

// --- The network manager's voice and the event step ---

namespace {

// The globals these functions read (0x826C...; names from reading them,
// probably).
constexpr uint32_t kNetState = 0x826C6AA8;        // the network state (Network::SetLiveState)
constexpr uint32_t kNetManager = 0x826C74A0;      // NetworkManager
constexpr uint32_t kUserTable = 0x826C7670;       // NetUserTable
constexpr uint32_t kSession = 0x826C7820;         // the Live session (SysLiveSession)
constexpr uint32_t kPeer = 0x826C7318;            // the other player's record (+8 its address)
constexpr uint32_t kJoinTicks = 0x826C72EC;       // GetTickCount at the join request
constexpr uint32_t kPickedFlag = 0x826C7304;      // 1: a player picked in [0x826C72F8]
constexpr uint32_t kPickedUser = 0x826C72F8;
constexpr uint32_t kControllerEntries = 0x826BABA4;  // a user per controller

// The voice engine's slots (VoiceEngine, its table at +0).
constexpr uint32_t kVoiceStartRemote = 20;      // probably StartRemoteProcessingModes
constexpr uint32_t kVoiceRegisterRemote = 40;   // RegisterRemoteTalker
constexpr uint32_t kVoiceUnregisterRemote = 44; // UnregisterRemoteTalker
constexpr uint32_t kVoiceGetRemoteTalkers = 48; // GetRemoteTalkers
constexpr uint32_t kVoiceSetPriority = 80;      // SetPlaybackPriority
// The processing modes passed to StartRemoteProcessingModes (0x82067528).
constexpr uint32_t kVoiceModes = 0x82067528;
// XUserMuteListQuery's wrapper (probably).
constexpr uint32_t kMuteListQuery = 0x82576EE0;

// The engine's slot `slot` (a byte offset into its table).
uint32_t VoiceSlot(uint32_t engine, uint32_t slot) {
  return Load(lifted::VtableWord(engine) + slot);
}

}  // namespace

void NetworkCopyAddress(uint32_t source, uint32_t destination) {
  ITC_NATIVE_RUNNING("sub_8214F910 NetworkManager::CopyAddress");
  for (uint32_t i = 0; i < 4; i++) {
    Store(destination + 4 * i, Load(source + 4 + 4 * i));
  }
}

void NetworkUnregisterAllTalkers(uint32_t manager, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214F790 NetworkManager::UnregisterAllTalkers");
  const uint32_t frame = Frame(sp, 192);
  // GetRemoteTalkers(&count, xuids) with room for 8, then each unregistered.
  const uint32_t engine = Load(manager);
  Store(frame + 80, 8);
  CallAt(VoiceSlot(engine, kVoiceGetRemoteTalkers), frame, r13, 0x8214F7C4,
         {engine, frame + 80, frame + 96});
  if (Load(frame + 80) == 0) {
    return;
  }
  for (uint32_t i = 0; i < Load(frame + 80); i++) {
    const uint32_t e = Load(manager);
    CallAt(VoiceSlot(e, kVoiceUnregisterRemote), frame, r13, 0x8214F7F0,
           {e, guest::LoadU64(frame + 96 + 8 * i)});
  }
}

void NetworkRegisterTalkers(uint32_t manager, uint32_t users, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214F938 NetworkManager::RegisterTalkers");
  const uint32_t frame = Frame(sp, 160);
  for (uint32_t user = 0; user < 4; user++) {
    if (int32_t(Load(users + 176 + 4 * user)) == 0) {
      continue;
    }
    const uint32_t xuid_at = users + kUsersXuids + 8 * user;
    uint32_t engine = Load(manager);
    CallAt(VoiceSlot(engine, kVoiceRegisterRemote), frame, r13, 0x8214F98C,
           {engine, guest::LoadU64(xuid_at), 0, 0, 0});
    engine = Load(manager);
    CallAt(VoiceSlot(engine, kVoiceStartRemote), frame, r13, 0x8214F9AC,
           {engine, guest::LoadU64(xuid_at), kVoiceModes, 1});
    // Each local talker (+4, a word per controller): muted or not.
    for (uint32_t local = 0; local < 4; local++) {
      if (int32_t(Load(manager + 4 + 4 * local)) == 0) {
        continue;
      }
      CallAt(kMuteListQuery, frame, r13, 0x8214F9D0, {local, guest::LoadU64(xuid_at), frame + 80});
      const uint64_t priority = Load(frame + 80) == 0 ? 0 : ~uint64_t(0);
      engine = Load(manager);
      CallAt(VoiceSlot(engine, kVoiceSetPriority), frame, r13, 0x8214F9F8,
             {engine, guest::LoadU64(xuid_at), local, priority});
    }
  }
}

void NetworkUnregisterTalkers(uint32_t manager, uint32_t users, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214FA20 NetworkManager::UnregisterTalkers");
  const uint32_t frame = Frame(sp, 128);
  for (uint32_t user = 0; user < 4; user++) {
    if (int32_t(Load(users + 176 + 4 * user)) == 0) {
      continue;
    }
    const uint32_t engine = Load(manager);
    CallAt(VoiceSlot(engine, kVoiceUnregisterRemote), frame, r13, 0x8214FA60,
           {engine, guest::LoadU64(users + kUsersXuids + 8 * user)});
  }
}

void NetworkEvent(uint32_t event, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214C320 Network::OnSessionEvent");
  if (event > 8) {
    return;
  }
  const uint32_t frame = Frame(sp, 2704);
  const int32_t state = int32_t(Load(kNetState));
  int32_t next;
  switch (event) {
    case 0: {
      // The session made.
      if (state == 5) {
        if (int32_t(Load(kSession + kSessionHost)) != 0) {
          Store(kUserTable + kUsersPrivate, 1);
        }
        const uint64_t r3 = CallAt(0x8214B260, frame, r13, 0x8214C394, {kUserTable}).r3;
        CallAt(0x8214A198, frame, r13, 0x8214C398, {r3});
        next = 4096;
        break;
      }
      if (int32_t(Load(kSession + kSessionHost)) != 0) {
        return;
      }
      // A guest: the host's address from its XNADDR, then the join request
      // (message 0 at frame + 96) sent to it.
      if (int32_t(uint32_t(CallAt(0x82459D28, frame, r13, 0x8214C3C4,
                                  {kSession + 16, kSession + 8, kPeer + 8})
                               .r3)) != 0) {
        Store(kSession + kSessionHandler, 0x820090B8);
        next = 4096;
        break;
      }
      guest::StoreU8(frame + 98, 0);
      // The machine id (8 bytes, unaligned at +99), then +107 = 1.
      const uint64_t machine = guest::LoadU64(kUserTable);
      guest::StoreU8(frame + 106, uint8_t(machine));
      guest::StoreU8(frame + 99, uint8_t(machine >> 56));
      Store(frame + 100, uint32_t(machine >> 24));
      guest::StoreU16(frame + 104, uint16_t(machine >> 8));
      guest::StoreU8(frame + 107, 1);
      Store(frame + 288, Load(kUserTable + kUsersPrivate));
      NetworkCopyAddress(kNetManager, frame + 272);
      for (uint32_t i = 0; i < 4; i++) {
        guest::StoreU8(frame + 236 + i, 0);
        Store(frame + 292 + 4 * i, 0);
        Store(frame + 308 + 4 * i, 0);
        Store(frame + 324 + 4 * i, 0);
        Store(frame + 340 + 4 * i, 0);
        guest::StoreU64(frame + 240 + 8 * i, 0);
        guest::StoreU16(frame + 108 + 32 * i, 0);
      }
      uint32_t player = 0;
      if (int32_t(Load(kPickedFlag)) == 1) {
        const uint32_t picked = Load(kPickedUser);
        if (picked != Load(kControllerEntries)) {
          // sub_8209F618 (Controllers::IndexOf, probably): the picked user's
          // slot among the four controller words (kControllerEntries), else 4.
          player = 4;
          for (uint32_t i = 0; i < 4; i++) {
            if (int32_t(Load(kControllerEntries + 4 * i)) == int32_t(picked)) {
              player = i;
              break;
            }
          }
        }
      }
      const uint32_t slot = uint32_t(CallAt(0x8209F658, frame, r13, 0x8214C4B4, {player}).r3);
      const uint32_t user = Load(kControllerEntries + 4 * player);
      CallAt(0x82295268, frame, r13, 0x8214C4CC, {user, frame + 240});  // XUserGetXUID
      CallAt(0x82295020, frame, r13, 0x8214C4DC, {user, frame + 80, 16});  // XUserGetName
      guest::StoreU8(frame + 95, 0);
      CallAt(0x82296648, frame, r13, 0x8214C4FC,  // MultiByteToWideChar
             {0, 0, frame + 80, ~uint64_t(0), frame + 108, 16});
      const uint32_t peer_address = Load(kPeer + 8);
      guest::StoreU8(frame + 236, uint8_t(slot));
      Store(frame + 292, Load(kUserTable + 316 + 4 * slot));
      Store(frame + 308, Load(kUserTable + 332 + 4 * slot));
      Store(frame + 324, Load(kUserTable + 348 + 4 * slot));
      Store(frame + 340, Load(kUserTable + 364 + 4 * slot));
      CallAt(0x8214AA70, frame, r13, 0x8214C540, {frame + 96, peer_address});
      Store(kJoinTicks,
            uint32_t(CallAt(kGetTickCount, frame, r13, 0x8214C544).r3));
      next = 10;
      break;
    }
    case 1:
      if (state != 4100) {
        return;
      }
      if (int32_t(Load(kSession + kSessionHost)) == 0) {
        // The guest: message 6 sent to the host.
        const uint32_t peer_address = Load(kPeer + 8);
        guest::StoreU8(frame + 1378, 6);
        CallAt(0x8214AA70, frame, r13, 0x8214C594, {frame + 1376, peer_address});
      } else {
        CallAt(0x82149FC0, frame, r13, 0x8214C5A0, {event});
      }
      next = 4101;
      break;
    case 2:
      if (state != 4100) {
        return;
      }
      next = 4096;
      break;
    case 3:
      if (state != 4102) {
        return;
      }
      next = 4103;
      break;
    case 4:
      if (state != 4102) {
        return;
      }
      next = 4096;
      break;
    case 5:
      if (state != 4104 && state != 4106) {
        return;
      }
      next = 4107;
      break;
    case 6:
      if (state != 4104 && state != 4106) {
        return;
      }
      next = 4103;
      break;
    case 7:
      if (state != 4108) {
        return;
      }
      next = 3;
      break;
    default: {  // 8
      if (state != 4097) {
        return;
      }
      guest::StoreU64(kSession + kSessionNonce, guest::LoadU64(0x826C6AF0));
      NetworkRegisterTalkers(kNetManager, kPeer, frame, r13);
      CallAt(0x8214B260, frame, r13, 0x8214C674, {kPeer});
      const uint64_t r3 = CallAt(0x8214B260, frame, r13, 0x8214C680, {kUserTable}).r3;
      const uint64_t r3b = CallAt(0x8214A198, frame, r13, 0x8214C684, {r3}).r3;
      Store(0x826C6ADC, 1);
      Store(0x826C6AF8, 0);
      Store(0x826C6AFC, 0);
      Store(0x826C6B00, 0);
      Store(0x826C6B04, 0);
      Store(0x826C6B08, 0);
      Store(0x826C6B14, 0);
      CallAt(0x82148A80, frame, r13, 0x8214C6CC, {r3b});
      const uint32_t peer_address = Load(kPeer + 8);
      Store(0x826C6300, 0);
      Store(0x826C60A0, 0);
      Store(0x826C61B0, 0);
      Store(0x826C6498, 0);
      CallAt(0x82148B18, frame, r13, 0x8214C6F8, {peer_address});
      next = 4096;
      break;
    }
  }
  NetworkSetState(uint32_t(next), frame, r13);
}

// --- Network::SetState ---

namespace {

// The players' vector (0x826C7308: +4 begin, +8 end, 384-byte records, the
// first the other player's at 0x826C7318 being the inline one, probably).
constexpr uint32_t kPlayers = 0x826C7308;
constexpr uint32_t kPlayerBytes = 384;
// The TCP listen socket and the accepted one (0x82618B5C, +4).
constexpr uint32_t kListenSocket = 0x82618B5C;
constexpr uint32_t kAcceptedSocket = 0x82618B60;

// The race's message counters and flags cleared at a session's start (not
// read in detail).
void ClearRaceWords() {
  Store(0x826C6AF8, 0);
  Store(0x826C6AFC, 0);
  Store(0x826C6B00, 0);
  Store(0x826C6B04, 0);
  Store(0x826C6B08, 0);
}

// The search settings (0x826C7278 to 0x826C7284), as states 4, 7 and 9 set
// them.
void SetSearchWords(uint32_t w7284, uint32_t w7280) {
  Store(0x826C7278, 0);
  Store(0x826C727C, 6);
  Store(0x826C7284, w7284);
  Store(0x826C7280, w7280);
}

}  // namespace

void NetworkSetState(uint32_t state, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214B330 Network::SetState");
  const uint32_t frame = Frame(sp, 128);
  const int32_t next = int32_t(state);
  // What the old state leaves.
  uint64_t r3 = state;
  switch (int32_t(Load(kNetState))) {
    case 8: {
      const uint32_t block = Load(0x826C6AB0);
      if (block != 0) {
        r3 = CallAt(kOperatorDelete, frame, r13, 0x8214B3AC, {block}).r3;
        Store(0x826C6AB0, 0);
      }
      break;
    }
    case 11: {
      const uint32_t block = Load(0x826C6AD4);
      if (block != 0) {
        r3 = CallAt(kOperatorDelete, frame, r13, 0x8214B38C, {block}).r3;
        Store(0x826C6AD4, 0);
      }
      break;
    }
    case 4108:
      r3 = CallAt(0x821489D8, frame, r13, 0x8214B368, {r3}).r3;
      Store(0x826C6AA4, 0);
      break;
    default:
      break;
  }
  // What the new one starts.
  switch (next) {
    case 2:
      Store(0x826C6E14, 1);
      Store(kSession + kSessionFlags, 46);
      break;
    case 4:
      SetSearchWords(0, 2);
      Store(0x826C72E8, 0);
      Store(kSession + kSessionHandler, 0);
      break;
    case 5: {
      // Hosting: the players cleared, the session made (host), the race
      // words reset, the TCP socket listening.
      CallAt(kMemset, frame, r13, 0x8214B49C, {kPeer, 0, kPlayerBytes});
      r3 = CallAt(0x8214B2C8, frame, r13, 0x8214B4A8, {kPlayers}).r3;
      CallAt(0x82148B60, frame, r13, 0x8214B4AC, {r3});
      const uint32_t private_slots = Load(0x826C72E8);
      Store(kSession + kSessionHost, 1);
      LiveSessionSetState(kSession, 1, private_slots, frame, r13);
      Store(0x826C6ADC, 1);
      ClearRaceWords();
      CallAt(0x82148A80, frame, r13, 0x8214B508, {kSession});
      const uint32_t socket = Load(kListenSocket);
      Store(kAcceptedSocket, 0xFFFFFFFF);
      CallAt(0x82459C90, frame, r13, 0x8214B524, {socket, 5});  // listen
      Store(0x826C6300, 0);
      Store(0x826C60A0, 0);
      Store(0x826C61B0, 0);
      Store(0x826C6498, 0);
      Store(0x826C6AE8, 0);
      break;
    }
    case 7:
      SetSearchWords(2, 0);
      Store(kSession + kSessionHandler, 0);
      break;
    case 8:
      CallAt(0x82148D00, frame, r13, 0x8214B450, {r3});
      break;
    case 9:
      SetSearchWords(2, 0);
      Store(kSession + kSessionHandler, 0);
      CallAt(0x82148D00, frame, r13, 0x8214B450, {r3});
      break;
    case 10:
      Store(0x826C6AE8, 0);
      CallAt(0x8214B2C8, frame, r13, 0x8214B40C, {kPlayers});
      break;
    case 11:
      Store(0x826C6AE0, 0);
      Store(0x826C6AE4, 0);
      CallAt(0x821495E8, frame, r13, 0x8214B5E0, {1, 0});
      break;
    case 4096:
      Store(0x826C72F0, uint32_t(CallAt(kGetTickCount, frame, r13, 0x8214B858).r3));
      break;
    case 4101: {
      if (int32_t(Load(kSession + kSessionHost)) == 0) {
        break;
      }
      int32_t players = 0;
      const uint32_t begin = Load(kPlayers + 4);
      if (begin != 0) {
        players = (int32_t(Load(kPlayers + 8)) - int32_t(begin)) / int32_t(kPlayerBytes);
      }
      if (players == 0) {
        // No one joined: back to state 4096 with the session's step 2.
        Store(kSession + kSessionHandler, 0x82008FD8);
        Store(kNetState, 4096);
        LiveSessionSetState(kSession, 2, 0, frame, r13);
      } else {
        CallAt(0x8214AFE8, frame, r13, 0x8214B850, {kSession});
      }
      break;
    }
    case 4102: {
      // The race's start: the players' +256 and +264 cleared, the car input
      // cleared, then every player's in the vector.
      guest::StoreU64(kPeer + 256, 0);
      guest::StoreU64(kPeer + 264, 0);
      guest::StoreU64(kUserTable + 256, 0);
      guest::StoreU64(kUserTable + 264, 0);
      Store(0x826C659C, 0xFFFFFFFE);
      for (const uint32_t block : {0x826C62B4u, 0x826C6404u, 0x826C61A4u}) {
        Store(block, 0);
      }
      for (const uint32_t block : {0x826C62B4u, 0x826C6404u, 0x826C61A4u}) {
        Store(block + 4, 0);
      }
      for (const uint32_t block : {0x826C62B4u, 0x826C6404u, 0x826C61A4u}) {
        Store(block + 8, 0);
      }
      Store(0x826C62B4 + 12, 0);
      Store(0x826C609C, 0xFFFFFFFF);
      CallAt(0x820C96E8, frame, r13, 0x8214B754, {0x826C62CC});  // CarInput::Clear
      guest::StoreU8(0x826C6B0C, 255);
      // The vector's walk with its iterator checks (traps, run past).
      uint32_t at = Load(kPlayers + 4);
      uint32_t end = Load(kPlayers + 8);
      if (at > end) {
        lifted::Trap(22);
      }
      uint32_t begin = at;
      for (;;) {
        if (begin > end) {
          lifted::Trap(22);
        }
        if (at == end) {
          break;
        }
        if (at >= end) {
          lifted::Trap(22);
        }
        guest::StoreU64(at + 256, 0);
        guest::StoreU64(at + 264, 0);
        end = Load(kPlayers + 8);
        if (at >= end) {
          lifted::Trap(22);
        }
        begin = Load(kPlayers + 4);
        at += kPlayerBytes;
      }
      LiveSessionSetState(kSession, 6, 0, frame, r13);
      break;
    }
    case 4104:
      if (Load(0x826C6E14) == 1) {
        LiveSessionSetState(kSession, 8, 0, frame, r13);
        break;
      }
      guest::StoreU8(0x826C6B12, 0);
      CallAt(kMemset, frame, r13, 0x8214B6B8, {0x826C6080, 0, 28});
      Store(0x826C6AEC, 0);
      Store(0x826C6AAC, 0);
      break;
    case 4106:
      LiveSessionSetState(kSession, 8, 0, frame, r13);
      break;
    case 4108:
      Store(0x826C6ADC, 0);
      CallAt(kMemset, frame, r13, 0x8214B660, {kPeer, 0, kPlayerBytes});
      CallAt(0x8214B2C8, frame, r13, 0x8214B66C, {kPlayers});
      NetworkUnregisterAllTalkers(kNetManager, frame, r13);
      LiveSessionSetState(kSession, 11, 0, frame, r13);
      break;
    case 4110:
      Store(0x826C72D8, 0);
      Store(0x826C72DC, 0);
      Store(0x826C72E0, 0);
      Store(0x826C72E4, 0);
      break;
    default:
      break;
  }
  Store(kNetState, state);
}

// --- The voice chat data and the mute sets ---

namespace {

// The voice engine's SubmitIncomingChatData slot.
constexpr uint32_t kVoiceSubmitIncoming = 84;
// The chat data's lengths (4 u16s at +436) and buffers (4 of 100 bytes at
// +36), the tick count of the last full copy (+444), the user table (+456).
constexpr uint32_t kManagerChatLengths = 436;
constexpr uint32_t kManagerChatBuffers = 36;
constexpr uint32_t kManagerChatTicks = 444;
constexpr uint32_t kManagerUsers = 456;

}  // namespace

uint32_t NetworkCopyChatData(uint32_t manager, uint32_t out, uint32_t room, uint32_t sp,
                             uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214FB68 NetworkManager::CopyChatData");
  const uint32_t frame = Frame(sp, 160);
  bool all_copied = true;
  uint32_t written = 0;
  for (uint32_t talker = 0; talker < 4; talker++) {
    if ((room & 0xFFFF) == 0) {
      break;
    }
    const uint32_t length_at = manager + kManagerChatLengths + 2 * talker;
    const uint32_t length = guest::LoadU16(length_at);
    if (length == 0) {
      continue;
    }
    if ((room & 0xFFFF) < length + 3) {
      all_copied = false;
      continue;
    }
    // A 3-byte header (the talker, the length) and the data; the output
    // pointer moves past the header only, as the original does.
    guest::StoreU8(out, uint8_t(talker));
    const uint32_t left = (room + 0x10000 - 3) & 0xFFFF;
    guest::StoreU16(out + 1, guest::LoadU16(length_at));
    out += 3;
    CallAt(kMemcpyS, frame, r13, 0x8214FBE0,
           {out, left, manager + kManagerChatBuffers + 100 * talker, guest::LoadU16(length_at)});
    const uint32_t copied = guest::LoadU16(length_at);
    guest::StoreU16(length_at, 0);
    written = (copied + (written & 0xFFFF) + 3) & 0xFFFF;
    room = (left - copied) & 0xFFFF;
  }
  if (all_copied) {
    Store(manager + kManagerChatTicks, uint32_t(CallAt(kGetTickCount, frame, r13, 0x8214FC30).r3));
  }
  return written;
}

void NetworkSubmitChatData(uint32_t manager, uint32_t data, uint32_t bytes, uint32_t users,
                           uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214FC40 NetworkManager::SubmitChatData");
  const uint32_t frame = Frame(sp, 128);
  // Records of a talker byte (the XUID's index in `users`), a u16 length
  // and the data, each submitted to the voice engine.
  while ((bytes & 0xFFFF) != 0) {
    const uint32_t engine = Load(manager);
    Store(frame + 80, guest::LoadU16(data + 1));
    const uint64_t xuid = guest::LoadU64(users + 8 * (guest::LoadU8(data) + 18));
    CallAt(VoiceSlot(engine, kVoiceSubmitIncoming), frame, r13, 0x8214FC98,
           {engine, xuid, data + 3, frame + 80});
    const uint32_t length = guest::LoadU16(data + 1);
    const uint32_t left = ((bytes & 0xFFFF) - length + 0x10000 - 3) & 0xFFFF;
    data = data + length + 3;
    bytes = left;
  }
}

uint32_t XuidSetFind(uint32_t out, uint32_t set, uint32_t key, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214FCC8 XuidSet::Find");
  const uint32_t frame = Frame(sp, 128);
  // The lower bound (an iterator: the set, the node) at frame + 80.
  CallAt(0x8214A950, frame, r13, 0x8214FCE8, {frame + 80, set, key});
  const uint32_t container = Load(frame + 80);
  const uint32_t end = Load(set + 4);
  if (container == 0 || container != set) {
    lifted::Trap(22);
  }
  const uint32_t node = Load(frame + 84);
  uint32_t found = frame + 80;
  if (node == end || guest::LoadU64(key) < guest::LoadU64(node + 16)) {
    // Not there: the end iterator.
    Store(frame + 92, end);
    found = frame + 88;
    Store(frame + 88, set);
  }
  const uint32_t first = Load(found);
  const uint32_t second = Load(found + 4);
  Store(out, first);
  Store(out + 4, second);
  return out;
}

uint32_t XuidSetContains(uint32_t base, uint32_t index, uint64_t xuid, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214FD68 XuidSet::Contains");
  const uint32_t frame = Frame(sp, 112);
  // The set for `index` (12 bytes each from base + 384); the key stored in
  // the caller's parameter area as the original does.
  const uint32_t set = base + (index + 32) * 12;
  guest::StoreU64(frame + 144, xuid);
  const uint32_t end = Load(set + 4);
  const uint32_t it = XuidSetFind(frame + 80, set, frame + 144, frame, r13);
  const uint32_t container = Load(it);
  if (container == 0 || container != set) {
    lifted::Trap(22);
  }
  return Load(it + 4) != end ? 1 : 0;
}

void NetworkWriteTalkers(uint32_t manager, uint32_t packet, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214FDF8 NetworkManager::WriteTalkers");
  const uint32_t frame = Frame(sp, 240);
  uint32_t engine = Load(manager);
  Store(frame + 84, 8);
  CallAt(VoiceSlot(engine, kVoiceGetRemoteTalkers), frame, r13, 0x8214FE30,
         {engine, frame + 84, frame + 96});
  // The packet: +8 the local talkers' count, +9 their XUIDs (8 each), +41 a
  // muted count per talker, +45 the muted XUIDs (8 per talker).
  guest::StoreU8(packet + 8, 0);
  if (guest::LoadU8(Load(manager + kManagerUsers) + kUsersCount) == 0) {
    return;
  }
  for (uint32_t local = 0;
       local < guest::LoadU8(Load(manager + kManagerUsers) + kUsersCount); local++) {
    guest::StoreU8(packet + 41 + local, 0);
    if (int32_t(Load(manager + 4 + 4 * local)) == 0) {
      continue;
    }
    const uint32_t index = guest::LoadU8(packet + 8);
    guest::StoreU64(packet + 9 + 8 * index,
                    guest::LoadU64(Load(manager + kManagerUsers) + kUsersXuids + 8 * local));
    if (Load(frame + 84) != 0) {
      for (uint32_t remote = 0; remote < Load(frame + 84); remote++) {
        const uint32_t xuid_at = frame + 96 + 8 * remote;
        CallAt(kMuteListQuery, frame, r13, 0x8214FEA8, {local, guest::LoadU64(xuid_at), frame + 80});
        if (int32_t(Load(frame + 80)) != 0) {
          const uint32_t talker = guest::LoadU8(packet + 8);
          const uint64_t xuid = guest::LoadU64(xuid_at);
          const uint32_t muted = guest::LoadU8(packet + talker + 41);
          guest::StoreU64(packet + 45 + 8 * (muted + 8 * talker), xuid);
          const uint32_t count_at = packet + guest::LoadU8(packet + 8) + 41;
          guest::StoreU8(count_at, uint8_t(guest::LoadU8(count_at) + 1));
        } else {
          Store(frame + 80, XuidSetContains(Load(manager + kManagerUsers), local,
                                            guest::LoadU64(xuid_at), frame, r13));
        }
        const uint64_t priority = Load(frame + 80) == 0 ? 0 : ~uint64_t(0);
        engine = Load(manager);
        CallAt(VoiceSlot(engine, kVoiceSetPriority), frame, r13, 0x8214FF30,
               {engine, guest::LoadU64(xuid_at), local, priority});
      }
    }
    guest::StoreU8(packet + 8, uint8_t(guest::LoadU8(packet + 8) + 1));
  }
}

void NetworkSetTalkerPriority(uint32_t manager, uint32_t local, uint64_t xuid, uint32_t sp,
                              uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214FF78 NetworkManager::SetTalkerPriority");
  const uint32_t frame = Frame(sp, 128);
  const uint32_t contained =
      XuidSetContains(Load(manager + kManagerUsers), local, xuid, frame, r13);
  Store(frame + 80, contained);
  bool muted = int32_t(contained) != 0;
  if (!muted) {
    CallAt(kMuteListQuery, frame, r13, 0x8214FFB4, {local, xuid, frame + 80});
    muted = int32_t(Load(frame + 80)) != 0;
  }
  const uint32_t engine = Load(manager);
  CallAt(VoiceSlot(engine, kVoiceSetPriority), frame, r13, 0x8214FFE8,
         {engine, xuid, local, muted ? ~uint64_t(0) : 0});
}

// --- Message handlers ---

namespace {

// A big-endian u32 at an unaligned address, built from its bytes as the
// originals do (a byte, a u16, a byte).
uint32_t LoadUnalignedU32(uint32_t address) {
  const uint32_t high = (uint32_t(guest::LoadU8(address)) << 16) | guest::LoadU16(address + 1);
  return ((high << 8) & 0xFFFFFF00u) | guest::LoadU8(address + 3);
}

// Two words as one u64 (the first the high half).
uint64_t LoadWordPair(uint32_t address) {
  const uint32_t low = Load(address + 4);
  const uint32_t high = Load(address);
  return (uint64_t(high) << 32) | low;
}

// The step of the players' vector walks with the iterator checks the
// originals make (traps, run past).
void CheckOrder(uint32_t first, uint32_t second) {
  if (first > second) {
    lifted::Trap(22);
  }
}
void CheckBefore(uint32_t at, uint32_t end) {
  if (at >= end) {
    lifted::Trap(22);
  }
}

}  // namespace

void NetworkOnJoinReply(uint32_t message, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214B870 Network::OnJoinReply");
  const uint32_t frame = Frame(sp, 400);
  if (int32_t(Load(kNetState)) != 10) {
    return;
  }
  // The reply's body (281 bytes) at frame + 80: +80 the result.
  CallAt(kMemcpy7410, frame, r13, 0x8214B8A4, {frame + 80, message + 3, 281});
  const uint32_t result = Load(frame + 80);
  if (result >= 1) {
    if (result >= 3) {
      return;
    }
    // Refused (1 or 2): the reason's handler word, then state 4108.
    Store(kSession + kSessionHandler, result == 1 ? 0x82009048u : 0x82009070u);
    NetworkSetState(4108, frame, r13);
    return;
  }
  // Accepted: the host's record (the other player's at 0x826C7318).
  const uint32_t peer = kPeer;
  const uint32_t count = guest::LoadU8(frame + 112);
  guest::StoreU8(peer + kUsersCount, uint8_t(count));
  CallAt(kMemcpyS, frame, r13, 0x8214B908, {peer + 14, 128, frame + 113, 128});
  CallAt(kMemcpyS, frame, r13, 0x8214B91C, {peer + 144, 32, frame + 241, 32});
  CallAt(kMemcpyS, frame, r13, 0x8214B930, {peer + 176, 16, frame + 273, 16});
  CallAt(kMemcpyS, frame, r13, 0x8214B944, {peer + 316, 16, frame + 297, 16});
  CallAt(kMemcpyS, frame, r13, 0x8214B958, {peer + 332, 16, frame + 313, 16});
  CallAt(kMemcpyS, frame, r13, 0x8214B96C, {peer + 348, 16, frame + 329, 16});
  CallAt(kMemcpyS, frame, r13, 0x8214B980, {peer + 364, 16, frame + 345, 16});
  guest::StoreU64(peer, LoadWordPair(frame + 84));
  Store(0x826C7280, Load(frame + 100));
  Store(0x826C727C, Load(frame + 104));
  Store(0x826C7284, Load(frame + 108));
  // The session's slots from the reply, then its state 10 and flags.
  Store(kSession + kSessionPrivate, 0);
  Store(kSession + kSessionPrivateUsed, 0);
  Store(kSession + kSessionPublic, LoadUnalignedU32(frame + 289));
  Store(kSession + kSessionPublicUsed, 0);
  LiveSessionSetState(kSession, 10, 0, frame, r13);
  LiveSessionModify(kSession, LoadUnalignedU32(frame + 293), frame, r13);
  guest::StoreU64(0x826C6AF0, LoadWordPair(frame + 92));
  NetworkSetState(4097, frame, r13);
}

void NetworkOnPlayerReady(uint32_t message, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214BAF8 Network::OnPlayerReady");
  const uint32_t frame = Frame(sp, 144);
  if (int32_t(Load(kNetState)) != 4103) {
    return;
  }
  // The body (16 bytes): +80 a machine id, +88 a XUID.
  CallAt(kMemcpy7410, frame, r13, 0x8214BB28, {frame + 80, message + 3, 16});
  const uint64_t machine = guest::LoadU64(frame + 80);
  uint32_t end = Load(kPlayers + 8);
  uint32_t begin = Load(kPlayers + 4);
  const bool host = int32_t(Load(kSession + kSessionHost)) != 0;
  // The record the machine id names: the other player's, ours, or one in
  // the players' vector (the last match).
  uint32_t record = 0;
  bool forward = false;
  if (machine == guest::LoadU64(kPeer)) {
    if (host) {
      record = kUserTable;
      forward = true;
    } else {
      record = kPeer;
    }
  } else if (machine == guest::LoadU64(kUserTable)) {
    record = kUserTable;
    forward = true;
  } else {
    CheckOrder(begin, end);
    for (uint32_t at = begin;; at += kPlayerBytes) {
      CheckOrder(begin, end);
      if (at == end) {
        break;
      }
      CheckBefore(at, end);
      if (guest::LoadU64(at) == machine) {
        record = at;
      }
      CheckBefore(at, end);
    }
    if (record == 0) {
      return;
    }
    forward = true;
  }
  if (forward && host) {
    // The host passes the message on to every player.
    CheckOrder(begin, end);
    for (uint32_t at = begin;;) {
      CheckOrder(begin, end);
      if (at == end) {
        break;
      }
      CheckBefore(at, end);
      CallAt(0x8214AA70, frame, r13, 0x8214BCC0, {message, Load(at + 8)});
      end = Load(kPlayers + 8);
      CheckBefore(at, end);
      begin = Load(kPlayers + 4);
      at += kPlayerBytes;
    }
  }
  // The XUID's ready count (+256, a word per user); state 4104 when it
  // reaches [0x826C7280].
  if (guest::LoadU8(record + kUsersCount) == 0) {
    return;
  }
  for (uint32_t i = 0; i < guest::LoadU8(record + kUsersCount); i++) {
    if (guest::LoadU64(record + kUsersXuids + 8 * i) != guest::LoadU64(frame + 88)) {
      continue;
    }
    const uint32_t ready = Load(record + 256 + 4 * i) + 1;
    Store(record + 256 + 4 * i, ready);
    if (ready == Load(0x826C7280)) {
      NetworkSetState(4104, frame, r13);
    }
  }
}

// --- std::set<XUID>'s red-black tree (nodes: +0 left, +4 parent, +8
// right, +16 the XUID, +24 the color (1 black), +25 the head's flag) ---

namespace {

constexpr uint32_t kLeft = 0;
constexpr uint32_t kParent = 4;
constexpr uint32_t kRight = 8;
constexpr uint32_t kValue = 16;
constexpr uint32_t kColor = 24;
constexpr uint32_t kIsNil = 25;
constexpr uint8_t kRed = 0;
constexpr uint8_t kBlack = 1;

// The tree's rotations and node allocation (the other unit's), by address.
constexpr uint32_t kRotateLeft = 0x82149888;
constexpr uint32_t kRotateRight = 0x821498F0;
constexpr uint32_t kBuyNode = 0x82149A30;
constexpr uint32_t kIteratorIncrement = 0x821497A8;

uint8_t Color(uint32_t node) { return guest::LoadU8(node + kColor); }
void SetColor(uint32_t node, uint8_t color) { guest::StoreU8(node + kColor, color); }
bool IsNil(uint32_t node) { return guest::LoadU8(node + kIsNil) != 0; }

// The C++ library's throw of a logic error with the message at `message`
// (std::string, the exception's constructor and vtable 0x82000CE4, the
// throw, the string's destructor), as the originals call it.
void ThrowLogicError(uint32_t frame, uint64_t r13, uint32_t message, uint32_t lr_string,
                     uint32_t lr_error, uint32_t lr_copy, uint32_t lr_throw, uint32_t lr_tidy) {
  CallAt(0x825931D0, frame, r13, lr_string, {frame + 80, message});
  const uint64_t r3 = CallAt(0x820919B8, frame, r13, lr_error, {frame + 112, frame + 80}).r3;
  CallAt(0x82091200, frame, r13, lr_copy, {r3});
  Store(frame + 112, 0x82000CE4);
  CallAt(0x820915F8, frame, r13, lr_throw, {frame + 112});
  CallAt(0x82091328, frame, r13, lr_tidy, {frame + 80, 1, 0});
}

}  // namespace

uint32_t XuidSetInsertAt(uint32_t out, uint32_t tree, uint32_t add_left, uint32_t where,
                         uint32_t key, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214BCE0 XuidSet::InsertAt");
  const uint32_t frame = Frame(sp, 224);
  if (Load(tree + 8) >= 0x1FFFFFFEu) {
    // "set<T> too long"
    ThrowLogicError(frame, r13, 0x82000D18, 0x8214BD24, 0x8214BD30, 0x8214BD34, 0x8214BD48,
                    0x8214BD58);
  }
  const uint32_t head = Load(tree + 4);
  const uint32_t node = uint32_t(CallAt(kBuyNode, frame, r13, 0x8214BD68, {1, 0}).r3);
  if (node != 0) {
    Store(node + kLeft, head);
    Store(node + kParent, where);
    Store(node + kRight, head);
    const uint64_t value = guest::LoadU64(key);
    guest::StoreU8(node + kColor, kRed);
    guest::StoreU8(node + kIsNil, 0);
    guest::StoreU64(node + kValue, value);
  }
  const uint32_t size = Load(tree + 8) + 1;
  const uint32_t head_now = Load(tree + 4);
  Store(tree + 8, size);
  if (where == head_now) {
    // The first node: the root, the leftmost and the rightmost.
    Store(head_now + kParent, node);
    Store(Load(tree + 4) + kLeft, node);
    Store(Load(tree + 4) + kRight, node);
  } else if ((add_left & 0xFF) != 0) {
    Store(where + kLeft, node);
    const uint32_t h = Load(tree + 4);
    if (where == Load(h + kLeft)) {
      Store(h + kLeft, node);
    }
  } else {
    Store(where + kRight, node);
    const uint32_t h = Load(tree + 4);
    if (where == Load(h + kRight)) {
      Store(h + kRight, node);
    }
  }
  // Rebalance up from the new (red) node.
  uint32_t x = node;
  while (Color(Load(x + kParent)) == kRed) {
    const uint32_t parent = Load(x + kParent);
    const uint32_t grand = Load(parent + kParent);
    if (parent == Load(grand + kLeft)) {
      const uint32_t uncle = Load(grand + kRight);
      if (Color(uncle) == kRed) {
        SetColor(Load(x + kParent), kBlack);
        SetColor(uncle, kBlack);
        SetColor(Load(Load(x + kParent) + kParent), kRed);
        x = Load(Load(x + kParent) + kParent);
        continue;
      }
      if (x == Load(parent + kRight)) {
        x = parent;
        CallAt(kRotateLeft, frame, r13, 0x8214BE4C, {tree, x});
      }
      SetColor(Load(x + kParent), kBlack);
      SetColor(Load(Load(x + kParent) + kParent), kRed);
      CallAt(kRotateRight, frame, r13, 0x8214BE70, {tree, Load(Load(x + kParent) + kParent)});
    } else {
      const uint32_t uncle = Load(grand + kLeft);
      if (Color(uncle) == kRed) {
        SetColor(Load(x + kParent), kBlack);
        SetColor(uncle, kBlack);
        SetColor(Load(Load(x + kParent) + kParent), kRed);
        x = Load(Load(x + kParent) + kParent);
        continue;
      }
      if (x == Load(parent + kLeft)) {
        x = parent;
        CallAt(kRotateRight, frame, r13, 0x8214BEC4, {tree, x});
      }
      SetColor(Load(x + kParent), kBlack);
      SetColor(Load(Load(x + kParent) + kParent), kRed);
      CallAt(kRotateLeft, frame, r13, 0x8214BEE8, {tree, Load(Load(x + kParent) + kParent)});
    }
  }
  const uint32_t h = Load(tree + 4);
  Store(out + 4, node);
  Store(out, tree);
  SetColor(Load(h + kParent), kBlack);
  return out;
}

uint32_t XuidSetErase(uint32_t out, uint32_t tree, uint64_t where_iterator, uint32_t sp,
                      uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214BF20 XuidSet::Erase");
  const uint32_t frame = Frame(sp, 224);
  // The iterator (the set, the node) kept in the caller's parameter area
  // (frame + 256) as the original spills it.
  const uint32_t it = frame + 256;
  guest::StoreU64(it, where_iterator);
  if (IsNil(Load(it + 4))) {
    // "invalid set<T> iterator"
    ThrowLogicError(frame, r13, 0x82000CFC, 0x8214BF58, 0x8214BF64, 0x8214BF68, 0x8214BF7C,
                    0x8214BF8C);
  }
  const uint32_t erased = Load(it + 4);
  CallAt(kIteratorIncrement, frame, r13, 0x8214BF98, {it});
  uint32_t fix;         // the node taking the erased one's place
  uint32_t fix_parent;  // its parent
  const uint32_t left = Load(erased + kLeft);
  bool one_child = true;
  uint32_t successor = 0;
  if (IsNil(left)) {
    fix = Load(erased + kRight);
  } else if (IsNil(Load(erased + kRight))) {
    fix = left;
  } else {
    successor = Load(it + 4);
    fix = Load(successor + kRight);
    one_child = successor == erased;
  }
  if (one_child) {
    fix_parent = Load(erased + kParent);
    if (!IsNil(fix)) {
      Store(fix + kParent, fix_parent);
    }
    const uint32_t head = Load(tree + 4);
    if (Load(head + kParent) == erased) {
      Store(head + kParent, fix);
    } else if (Load(fix_parent + kLeft) == erased) {
      Store(fix_parent + kLeft, fix);
    } else {
      Store(fix_parent + kRight, fix);
    }
    const uint32_t head_l = Load(tree + 4);
    if (Load(head_l + kLeft) == erased) {
      uint32_t leftmost;
      if (IsNil(fix)) {
        leftmost = fix_parent;
      } else {
        leftmost = fix;
        for (uint32_t next = Load(fix + kLeft); !IsNil(next); next = Load(leftmost + kLeft)) {
          leftmost = next;
        }
      }
      Store(head_l + kLeft, leftmost);
    }
    const uint32_t head_r = Load(tree + 4);
    if (Load(head_r + kRight) == erased) {
      uint32_t rightmost;
      if (IsNil(fix)) {
        rightmost = fix_parent;
      } else {
        rightmost = fix;
        while (!IsNil(Load(rightmost + kRight))) {
          rightmost = Load(rightmost + kRight);
        }
      }
      Store(head_r + kRight, rightmost);
    }
  } else {
    // Two children: the successor moved into the erased node's place.
    Store(Load(erased + kLeft) + kParent, successor);
    Store(successor + kLeft, Load(erased + kLeft));
    if (successor == Load(erased + kRight)) {
      fix_parent = successor;
    } else {
      fix_parent = Load(successor + kParent);
      if (!IsNil(fix)) {
        Store(fix + kParent, fix_parent);
      }
      Store(fix_parent + kLeft, fix);
      Store(successor + kRight, Load(erased + kRight));
      Store(Load(erased + kRight) + kParent, successor);
    }
    const uint32_t head = Load(tree + 4);
    if (Load(head + kParent) == erased) {
      Store(head + kParent, successor);
    } else {
      const uint32_t up = Load(erased + kParent);
      if (Load(up + kLeft) == erased) {
        Store(up + kLeft, successor);
      } else {
        Store(up + kRight, successor);
      }
    }
    Store(successor + kParent, Load(erased + kParent));
    const uint8_t erased_color = Color(erased);
    const uint8_t successor_color = Color(successor);
    SetColor(successor, erased_color);
    SetColor(erased, successor_color);
  }
  if (Color(erased) == kBlack) {
    // Rebalance up from the fix node.
    if (fix != Load(Load(tree + 4) + kParent)) {
      for (;;) {
        if (Color(fix) != kBlack) {
          break;
        }
        uint32_t w = Load(fix_parent + kLeft);
        bool done = false;
        if (fix == w) {
          w = Load(fix_parent + kRight);
          if (Color(w) == kRed) {
            SetColor(w, kBlack);
            SetColor(fix_parent, kRed);
            CallAt(kRotateLeft, frame, r13, 0x8214C1AC, {tree, fix_parent});
            w = Load(fix_parent + kRight);
          }
          if (!IsNil(w)) {
            if (Color(Load(w + kLeft)) == kBlack && Color(Load(w + kRight)) == kBlack) {
              SetColor(w, kRed);
            } else {
              if (Color(Load(w + kRight)) == kBlack) {
                SetColor(Load(w + kLeft), kBlack);
                SetColor(w, kRed);
                CallAt(kRotateRight, frame, r13, 0x8214C204, {tree, w});
                w = Load(fix_parent + kRight);
              }
              SetColor(w, Color(fix_parent));
              SetColor(fix_parent, kBlack);
              SetColor(Load(w + kRight), kBlack);
              CallAt(kRotateLeft, frame, r13, 0x8214C228, {tree, fix_parent});
              done = true;
            }
          }
        } else {
          if (Color(w) == kRed) {
            SetColor(w, kBlack);
            SetColor(fix_parent, kRed);
            CallAt(kRotateRight, frame, r13, 0x8214C24C, {tree, fix_parent});
            w = Load(fix_parent + kLeft);
          }
          if (!IsNil(w)) {
            if (Color(Load(w + kRight)) == kBlack && Color(Load(w + kLeft)) == kBlack) {
              SetColor(w, kRed);
            } else {
              if (Color(Load(w + kLeft)) == kBlack) {
                SetColor(Load(w + kRight), kBlack);
                SetColor(w, kRed);
                CallAt(kRotateLeft, frame, r13, 0x8214C2C4, {tree, w});
                w = Load(fix_parent + kLeft);
              }
              SetColor(w, Color(fix_parent));
              SetColor(fix_parent, kBlack);
              SetColor(Load(w + kLeft), kBlack);
              CallAt(kRotateRight, frame, r13, 0x8214C2E8, {tree, fix_parent});
              done = true;
            }
          }
        }
        if (done) {
          break;
        }
        const uint32_t head = Load(tree + 4);
        fix = fix_parent;
        fix_parent = Load(fix_parent + kParent);
        if (fix == Load(head + kParent)) {
          break;
        }
      }
    }
    SetColor(fix, kBlack);
  }
  CallAt(0x825A70E8, frame, r13, 0x8214C2F4, {erased});  // the node freed
  const uint32_t size = Load(tree + 8);
  if (size != 0) {
    Store(tree + 8, size - 1);
  }
  guest::StoreU64(out, guest::LoadU64(it));
  return out;
}

namespace {
constexpr uint32_t kIteratorDecrement = 0x821496F8;
constexpr uint32_t kTreeClear = 0x82149C48;
}  // namespace

uint32_t XuidSetInsert(uint32_t out, uint32_t tree, uint32_t key, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214C708 XuidSet::Insert");
  const uint32_t frame = Frame(sp, 144);
  // The place: down from the root, left while the key is smaller.
  bool add_left = true;
  uint32_t where = Load(tree + 4);
  uint32_t node = Load(where + kParent);
  if (!IsNil(node)) {
    const uint64_t value = guest::LoadU64(key);
    do {
      where = node;
      add_left = value < guest::LoadU64(node + kValue);
      node = add_left ? Load(node + kLeft) : Load(node + kRight);
    } while (!IsNil(node));
  }
  // The iterator (the set, the node) at frame + 80.
  Store(frame + 84, where);
  Store(frame + 80, tree);
  auto insert = [&](uint32_t left) {
    const uint32_t it = XuidSetInsertAt(frame + 80, tree, left, where, key, frame, r13);
    guest::StoreU8(out + 8, 1);
    const uint32_t first = Load(it);
    const uint32_t second = Load(it + 4);
    Store(out, first);
    Store(out + 4, second);
    return out;
  };
  if (add_left) {
    if (where == Load(Load(tree + 4) + kLeft)) {
      return insert(1);
    }
    CallAt(kIteratorDecrement, frame, r13, 0x8214C7DC, {frame + 80});
  }
  // Inserted only when the node before is smaller (the key not there).
  if (guest::LoadU64(Load(frame + 84) + kValue) < guest::LoadU64(key)) {
    return insert(add_left ? 1 : 0);
  }
  guest::StoreU64(out, guest::LoadU64(frame + 80));
  guest::StoreU8(out + 8, 0);
  return out;
}

uint32_t XuidSetEraseRange(uint32_t out, uint32_t tree, uint64_t first, uint64_t last,
                           uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214C828 XuidSet::EraseRange");
  const uint32_t frame = Frame(sp, 144);
  // The iterators spilled into the caller's parameter area (frame + 176,
  // + 184) as the original does.
  guest::StoreU64(frame + 176, first);
  uint32_t first_set = Load(frame + 176);
  guest::StoreU64(frame + 184, last);
  const uint32_t head = Load(tree + 4);
  const uint32_t begin = Load(head + kLeft);
  if (first_set == 0 || first_set != tree) {
    lifted::Trap(22);
  }
  const uint32_t last_node = Load(frame + 188);
  const uint32_t last_set = Load(frame + 184);
  if (Load(frame + 180) == begin) {
    if (last_set == 0 || last_set != tree) {
      lifted::Trap(22);
    }
    if (last_node == head) {
      // The whole set: cleared, the result its begin.
      CallAt(kTreeClear, frame, r13, 0x8214C8AC, {tree});
      const uint32_t h = Load(tree + 4);
      Store(out, tree);
      Store(out + 4, Load(h + kLeft));
      return out;
    }
  }
  uint64_t current = first;
  for (;;) {
    if (first_set == 0 || first_set != last_set) {
      lifted::Trap(22);
    }
    if (last_node == Load(frame + 180)) {
      break;
    }
    guest::StoreU64(frame + 80, current);
    CallAt(kIteratorIncrement, frame, r13, 0x8214C8FC, {frame + 176});
    XuidSetErase(frame + 88, tree, guest::LoadU64(frame + 80), frame, r13);
    current = guest::LoadU64(frame + 176);
    first_set = Load(frame + 176);
  }
  guest::StoreU64(out, current);
  return out;
}

// --- std::vector of 384-byte player records (+4 first, +8 last, +12 the
// storage's end) ---

namespace {

constexpr uint32_t kVectorFirst = 4;
constexpr uint32_t kVectorLast = 8;
constexpr uint32_t kVectorEnd = 12;
constexpr uint32_t kVectorMax = 0x00AAAAAA;  // max_size()
constexpr uint32_t kVectorAllocate = 0x821499B8;
constexpr uint32_t kVectorFillN = 0x8214B200;  // uninitialized fill of n copies
constexpr uint32_t kVectorCopyBackward = 0x82149D60;
constexpr uint32_t kVectorTooLong = 0x820A92D0;  // _Xlen

// (to - from) / 384 as the originals divide (signed), 0 for an empty vector.
uint32_t Records(uint32_t from, uint32_t to) {
  return uint32_t((int32_t(to) - int32_t(from)) / int32_t(kPlayerBytes));
}

// One record copied (the C runtime's memcpy, by address).
void CopyRecord(uint32_t frame, uint64_t r13, uint32_t lr, uint32_t to, uint32_t from) {
  CallAt(kMemcpy7410, frame, r13, lr, {to, from, kPlayerBytes});
}

}  // namespace

void PlayersInsertN(uint32_t vector, uint64_t where_iterator, uint32_t count, uint32_t value,
                    uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214C9A0 Players::InsertN");
  const uint32_t frame = Frame(sp, 544);
  // The iterator spilled into the caller's parameter area as the original
  // does; the value copied to frame + 80.
  guest::StoreU64(frame + 568, where_iterator);
  CopyRecord(frame, r13, 0x8214C9C8, frame + 80, value);
  const uint32_t first = Load(vector + kVectorFirst);
  const uint32_t capacity = first == 0 ? 0 : Records(first, Load(vector + kVectorEnd));
  if (count == 0) {
    return;
  }
  auto size = [&]() { return first == 0 ? 0 : Records(first, Load(vector + kVectorLast)); };
  if (kVectorMax - size() < count) {
    CallAt(kVectorTooLong, frame, r13, 0x8214CA28);
    return;
  }
  if (capacity < size() + count) {
    // Reallocated: the capacity grown by half (when it fits), at least to
    // the size needed.
    uint32_t new_capacity = 0;
    const uint32_t half = capacity >> 1;
    if (kVectorMax - half >= capacity) {
      new_capacity = half + capacity;
    }
    if (new_capacity < size() + count) {
      new_capacity = size() + count;
    }
    const uint32_t buffer =
        uint32_t(CallAt(kVectorAllocate, frame, r13, 0x8214CAB8, {new_capacity, 0}).r3);
    const uint32_t where = Load(frame + 572);
    uint32_t from = Load(vector + kVectorFirst);
    uint32_t to = buffer;
    for (; from != where; from += kPlayerBytes, to += kPlayerBytes) {
      if (to != 0) {
        CopyRecord(frame, r13, 0x8214CAE4, to, from);
      }
    }
    uint32_t at = uint32_t(CallAt(kVectorFillN, frame, r13, 0x8214CB08,
                                  {vector, to, count, frame + 80})
                               .r3);
    const uint32_t last = Load(vector + kVectorLast);
    if (where != last) {
      const uint32_t delta = where - at;
      do {
        if (at != 0) {
          CopyRecord(frame, r13, 0x8214CB34, at, delta + at);
        }
        at += kPlayerBytes;
      } while (delta + at != last);
    }
    const uint32_t old = Load(vector + kVectorFirst);
    const uint32_t old_size = old == 0 ? 0 : Records(old, Load(vector + kVectorLast));
    const uint32_t new_size = old_size + count;
    if (old != 0) {
      CallAt(0x825A70E8, frame, r13, 0x8214CB74, {old});  // the old storage freed
    }
    Store(vector + kVectorFirst, buffer);
    Store(vector + kVectorEnd, buffer + new_capacity * kPlayerBytes);
    Store(vector + kVectorLast, buffer + new_size * kPlayerBytes);
    return;
  }
  const uint32_t last = Load(vector + kVectorLast);
  uint32_t where = Load(frame + 572);
  if (Records(where, last) < count) {
    // Fewer records after `where` than inserted: they move past the new
    // ones, the part beyond the old end filled, then the rest.
    const uint32_t bytes = count * kPlayerBytes;
    uint32_t to = bytes + where;
    if (where != last) {
      for (uint32_t from = to - bytes; from != last; from += kPlayerBytes, to += kPlayerBytes) {
        if (to != 0) {
          CopyRecord(frame, r13, 0x8214CBD8, to, from);
        }
      }
    }
    const uint32_t last_now = Load(vector + kVectorLast);
    CallAt(kVectorFillN, frame, r13, 0x8214CC04,
           {vector, last_now, count - Records(where, last_now), frame + 80});
    const uint32_t moved_last = bytes + Load(vector + kVectorLast);
    const uint32_t fill_end = moved_last - bytes;
    Store(vector + kVectorLast, moved_last);
    for (; where != fill_end; where += kPlayerBytes) {
      CopyRecord(frame, r13, 0x8214CC28, where, frame + 80);
    }
    return;
  }
  // Enough records after `where`: the last `count` moved past the end, the
  // others moved back, the gap filled.
  const uint32_t bytes = count * kPlayerBytes;
  uint32_t to = Load(vector + kVectorLast);
  const uint32_t tail = last - bytes;
  for (uint32_t from = tail; from != last; from += kPlayerBytes, to += kPlayerBytes) {
    if (to != 0) {
      CopyRecord(frame, r13, 0x8214CC64, to, from);
    }
  }
  Store(vector + kVectorLast, to);
  CallAt(kVectorCopyBackward, frame, r13, 0x8214CC88, {where, tail, last});
  const uint32_t fill_end = bytes + where;
  for (; where != fill_end; where += kPlayerBytes) {
    CopyRecord(frame, r13, 0x8214CCA0, where, frame + 80);
  }
}

uint32_t PlayersInsert(uint32_t out, uint32_t vector, uint64_t where_iterator, uint32_t value,
                       uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214CD20 Players::Insert");
  const uint32_t frame = Frame(sp, 128);
  guest::StoreU64(frame + 160, where_iterator);
  // The position's index (checked as the original's iterator does).
  uint32_t index = 0;
  const uint32_t first = Load(vector + kVectorFirst);
  if (first != 0) {
    const uint32_t last = Load(vector + kVectorLast);
    if (Records(first, last) != 0) {
      CheckOrder(first, last);
      const uint32_t container = Load(frame + 160);
      if (container == 0 || container != vector) {
        lifted::Trap(22);
      }
      index = Records(first, Load(frame + 164));
    }
  }
  PlayersInsertN(vector, where_iterator, 1, value, frame, r13);
  const uint32_t begin = Load(vector + kVectorFirst);
  CheckOrder(begin, Load(vector + kVectorLast));
  Store(frame + 80, vector);
  Store(frame + 84, begin);
  const uint32_t at = index * kPlayerBytes + begin;
  if (at > Load(vector + kVectorLast) || at < Load(vector + kVectorFirst)) {
    lifted::Trap(22);
  }
  Store(frame + 84, at);
  guest::StoreU64(out, guest::LoadU64(frame + 80));
  return out;
}

void PlayersPushBack(uint32_t vector, uint32_t value, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214CEF0 Players::PushBack");
  const uint32_t frame = Frame(sp, 112);
  const uint32_t first = Load(vector + kVectorFirst);
  const uint32_t size = first == 0 ? 0 : Records(first, Load(vector + kVectorLast));
  if (first != 0 && size < Records(first, Load(vector + kVectorEnd))) {
    const uint32_t last = Load(vector + kVectorLast);
    if (last != 0) {
      CopyRecord(frame, r13, 0x8214CF60, last, value);
    }
    Store(vector + kVectorLast, last + kPlayerBytes);
    return;
  }
  const uint32_t last = Load(vector + kVectorLast);
  CheckOrder(first, last);
  Store(frame + 80, vector);
  Store(frame + 84, last);
  PlayersInsert(frame + 80, vector, guest::LoadU64(frame + 80), value, frame, r13);
}

uint32_t XuidSetEraseKey(uint32_t set, uint32_t key, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214CCB8 XuidSet::EraseKey");
  const uint32_t frame = Frame(sp, 144);
  // The key's range (two iterators at frame + 96), its length counted into
  // frame + 84 (the allocator's byte at frame + 80 passed as the original
  // passes it), then erased. Returns the count.
  CallAt(0x8214A9B0, frame, r13, 0x8214CCD8, {frame + 96, set, key});
  const uint64_t second = guest::LoadU64(frame + 104);
  const uint64_t first = guest::LoadU64(frame + 96);
  const uint32_t dummy = guest::LoadU8(frame + 80);
  Store(frame + 84, 0);
  CallAt(0x82149B68, frame, r13, 0x8214CD00, {first, second, frame + 84, dummy});
  XuidSetEraseRange(frame + 96, set, first, second, frame, r13);
  return Load(frame + 84);
}

void NetworkOnMuteList(uint32_t message, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214CE00 Network::OnMuteList");
  const uint32_t frame = Frame(sp, 496);
  // The body (301 bytes) at frame + 96: +104 the remote talkers' count,
  // +105 their XUIDs (8 each), +137 a muted count per talker, +141 the
  // muted XUIDs (8 per talker, 64 per talker).
  CallAt(kMemcpy7410, frame, r13, 0x8214CE1C, {frame + 96, message + 3, 301});
  for (uint32_t local = 0; local < 4; local++) {
    const uint32_t local_xuid = kUserTable + kUsersXuids + 8 * local;
    const uint32_t local_index = kUserTable + kUsersIndices + 4 * local;
    const uint32_t set = kUserTable + 384 + 12 * local;
    if (guest::LoadU8(frame + 104) == 0) {
      continue;
    }
    for (uint32_t talker = 0; talker < guest::LoadU8(frame + 104); talker++) {
      const uint32_t xuid_at = frame + 105 + 8 * talker;
      // The talker out of the local user's set, back in when it has muted
      // the local user.
      XuidSetEraseKey(set, xuid_at, frame, r13);
      const uint32_t muted_count_at = frame + 137 + talker;
      if (guest::LoadU8(muted_count_at) != 0) {
        for (uint32_t i = 0; i < guest::LoadU8(muted_count_at); i++) {
          if (guest::LoadU64(local_xuid) == guest::LoadU64(frame + 141 + 64 * talker + 8 * i)) {
            XuidSetInsert(frame + 80, set, xuid_at, frame, r13);
          }
        }
      }
      NetworkSetTalkerPriority(kNetManager, Load(local_index), guest::LoadU64(xuid_at), frame,
                               r13);
    }
  }
}

namespace {

// A player record's names and per-user words from a message body at
// `body` (+8 the count, +9 the names, +137 the XUIDs, +169, +185, +201,
// +217 and +233 the 16-byte blocks), as the join reply and the player
// update copy them; `lr` the first memcpy_s's return address (20 apart).
void CopyRecordBody(uint32_t record, uint32_t body, uint32_t frame, uint64_t r13,
                    const uint32_t (&lr)[7]) {
  CallAt(kMemcpyS, frame, r13, lr[0], {record + 14, 128, body + 9, 128});
  CallAt(kMemcpyS, frame, r13, lr[1], {record + 144, 32, body + 137, 32});
  CallAt(kMemcpyS, frame, r13, lr[2], {record + 176, 16, body + 169, 16});
  CallAt(kMemcpyS, frame, r13, lr[3], {record + 316, 16, body + 185, 16});
  CallAt(kMemcpyS, frame, r13, lr[4], {record + 332, 16, body + 201, 16});
  CallAt(kMemcpyS, frame, r13, lr[5], {record + 348, 16, body + 217, 16});
  CallAt(kMemcpyS, frame, r13, lr[6], {record + 364, 16, body + 233, 16});
}

}  // namespace

void NetworkOnPlayerInfo(uint32_t message, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214D560 Network::OnPlayerInfo");
  const uint32_t frame = Frame(sp, 768);
  // The body (249 bytes) at frame + 96: +96 the machine id, +104 the
  // users' count, then the names, XUIDs and per-user words.
  CallAt(kMemcpy7410, frame, r13, 0x8214D57C, {frame + 96, message + 3, 249});
  const uint32_t begin = Load(kPlayers + 4);
  const uint32_t end = Load(kPlayers + 8);
  CheckOrder(begin, end);
  // The player with that machine id (the iterator's checks as the
  // original's; its container is the vector itself).
  Store(frame + 84, begin);
  Store(frame + 80, kPlayers);
  uint32_t at = begin;
  uint32_t record = 0;
  for (;;) {
    CheckOrder(begin, end);
    if (at == end) {
      break;
    }
    CheckBefore(at, Load(kPlayers + 8));
    if (guest::LoadU64(at) == guest::LoadU64(frame + 96)) {
      CheckBefore(at, Load(kPlayers + 8));
      record = at;
      break;
    }
    CheckBefore(at, Load(kPlayers + 8));
    at += kPlayerBytes;
  }
  if (record == 0) {
    // A new player: an empty record pushed and filled.
    if (guest::LoadU8(frame + 104) == 0) {
      CallAt(0x8214A198, frame, r13, 0x8214D794);
      return;
    }
    CallAt(kMemset, frame, r13, 0x8214D660, {frame + 352, 0, kPlayerBytes});
    PlayersPushBack(kPlayers, frame + 352, frame, r13);
    record = uint32_t(CallAt(0x8214A8E0, frame, r13, 0x8214D674, {kPlayers}).r3);
    if (record == 0) {
      CallAt(0x8214A198, frame, r13, 0x8214D794);
      return;
    }
  }
  const uint32_t count = guest::LoadU8(frame + 104);
  if (count != 0) {
    guest::StoreU8(record + kUsersCount, uint8_t(count));
    guest::StoreU64(record, guest::LoadU64(frame + 96));
    CopyRecordBody(record, frame + 96, frame, r13,
                   {0x8214D6A8, 0x8214D6BC, 0x8214D6D0, 0x8214D6E4, 0x8214D6F8, 0x8214D70C,
                    0x8214D720});
    NetworkRegisterTalkers(kNetManager, record, frame, r13);
    CallAt(0x8214B260, frame, r13, 0x8214D738, {record});
  } else {
    // No users left: the player leaves the session and the vector.
    NetworkUnregisterTalkers(kNetManager, record, frame, r13);
    if (record == kUserTable) {
      LiveSessionLeaveLocal(kSession, record, frame, r13);
    } else {
      LiveSessionLeaveRemote(kSession, record, frame, r13);
    }
    CallAt(0x82149B08, frame, r13, 0x8214D784, {at + kPlayerBytes, Load(kPlayers + 8), at});
    Store(kPlayers + 8, Load(kPlayers + 8) - kPlayerBytes);
  }
  CallAt(0x8214A198, frame, r13, 0x8214D794);
}

namespace {

// A u64 and a u32 stored big-endian at unaligned addresses, in the pieces
// the originals store (a byte, a word or half, a byte).
void StoreUnalignedU64(uint32_t address, uint64_t value) {
  guest::StoreU8(address + 7, uint8_t(value));
  guest::StoreU8(address, uint8_t(value >> 56));
  Store(address + 1, uint32_t(value >> 24));
  guest::StoreU16(address + 5, uint16_t(value >> 8));
}
void StoreUnalignedU32(uint32_t address, uint32_t value) {
  guest::StoreU8(address + 3, uint8_t(value));
  guest::StoreU8(address, uint8_t(value >> 24));
  guest::StoreU16(address + 1, uint16_t(value >> 8));
}

// A player's record message (type 2) at `message`: +11 the count, +3 the
// machine id, +12 the names, +140 the XUIDs, +172 to +236 the 16-byte
// blocks, from the record at `record`; `lr` the memcpy_s's return
// addresses.
void BuildPlayerMessage(uint32_t message, uint32_t record, uint32_t frame, uint64_t r13,
                        const uint32_t (&lr)[7]) {
  guest::StoreU8(message + 2, 2);
  guest::StoreU8(message + 11, guest::LoadU8(record + kUsersCount));
  StoreUnalignedU64(message + 3, guest::LoadU64(record));
  CallAt(kMemcpyS, frame, r13, lr[0], {message + 12, 128, record + 14, 128});
  CallAt(kMemcpyS, frame, r13, lr[1], {message + 140, 32, record + 144, 32});
  CallAt(kMemcpyS, frame, r13, lr[2], {message + 172, 16, record + 176, 16});
  CallAt(kMemcpyS, frame, r13, lr[3], {message + 188, 16, record + 316, 16});
  CallAt(kMemcpyS, frame, r13, lr[4], {message + 204, 16, record + 332, 16});
  CallAt(kMemcpyS, frame, r13, lr[5], {message + 220, 16, record + 348, 16});
  CallAt(kMemcpyS, frame, r13, lr[6], {message + 236, 16, record + 364, 16});
}

}  // namespace

void NetworkOnJoinRequest(uint32_t message, uint32_t sender, uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214CFB8 Network::OnJoinRequest");
  (void)guest::LoadU64(sp - 4096);  // the original's stack probe
  const uint32_t frame = Frame(sp, 4384);
  const uint32_t body = message + 3;
  // The reply (message 1) at frame + 464: +467 the result (big-endian,
  // unaligned): 0 accepted, 1 no room, 2 not hosting now.
  const uint32_t reply = frame + 464;
  guest::StoreU8(reply + 2, 1);
  const int32_t state = int32_t(Load(kNetState));
  uint32_t result;
  if ((state == 4107 || uint32_t(state - 4096) <= 7) &&
      int32_t(Load(kSession + kSessionHost)) != 0) {
    const uint32_t room =
        (Load(kSession + kSessionPrivate) - Load(kSession + kSessionPrivateUsed)) *
            Load(body + 189) -
        Load(kSession + kSessionPublicUsed) + Load(kSession + kSessionPublic);
    result = guest::LoadU8(body + 8) > room ? 1 : 0;
  } else {
    result = 2;
  }
  StoreUnalignedU32(reply + 3, result);
  if (result == 0) {
    // The session's and our details: the nonce, the three settings, our
    // first signed-in user (name, XUID, per-user words), the manager's
    // address, the slots, our machine id and the flags without bit 0.
    StoreUnalignedU64(reply + 15, guest::LoadU64(kSession + kSessionNonce));
    StoreUnalignedU32(reply + 23, Load(0x826C7280));
    StoreUnalignedU32(reply + 27, Load(0x826C727C));
    StoreUnalignedU32(reply + 31, Load(0x826C7284));
    const uint32_t slot = uint32_t(CallAt(0x8209F658, frame, r13, 0x8214D10C, {0}).r3);
    CallAt(kMemset, frame, r13, 0x8214D120, {frame + 628, 0, 32});
    CallAt(kMemset, frame, r13, 0x8214D130, {frame + 500, 0, 128});
    CallAt(kMemset, frame, r13, 0x8214D140, {frame + 684, 0, 16});
    CallAt(kMemset, frame, r13, 0x8214D150, {frame + 700, 0, 16});
    CallAt(kMemset, frame, r13, 0x8214D160, {frame + 716, 0, 16});
    CallAt(kMemset, frame, r13, 0x8214D170, {frame + 732, 0, 16});
    guest::StoreU8(frame + 499, 1);
    const uint64_t xuid = guest::LoadU64(kUserTable + kUsersXuids + 8 * slot);
    Store(frame + 632, uint32_t(xuid));
    Store(frame + 628, uint32_t(xuid >> 32));
    CallAt(kMemcpy7830, frame, r13, 0x8214D1AC, {frame + 500, kUserTable + 14 + 32 * slot, 32});
    Store(frame + 684, Load(kUserTable + 316 + 4 * slot));
    Store(frame + 700, Load(kUserTable + 332 + 4 * slot));
    Store(frame + 716, Load(kUserTable + 348 + 4 * slot));
    Store(frame + 732, Load(kUserTable + 364 + 4 * slot));
    NetworkCopyAddress(kNetManager, frame + 660);
    Store(frame + 676, Load(kSession + kSessionPublic) + Load(kSession + kSessionPrivate));
    StoreUnalignedU64(reply + 7, guest::LoadU64(kUserTable));
    Store(frame + 680, Load(kSession + kSessionFlags) & 0xFFFFFFFEu);
  }
  CallAt(0x8214AA70, frame, r13, 0x8214D234, {reply, sender});
  if (LoadUnalignedU32(reply + 3) != 0) {
    return;
  }
  // The new player's record at frame + 80 (its address +8, its count +12,
  // the keepalive ticks +272 and +276 on), then sent to every player and
  // every player sent to it, then added.
  const uint32_t record = frame + 80;
  CallAt(kMemset, frame, r13, 0x8214D268, {record, 0, kPlayerBytes});
  const uint64_t machine = guest::LoadU64(body);
  Store(record + 8, sender);
  guest::StoreU64(record, machine);
  guest::StoreU8(record + kUsersCount, guest::LoadU8(body + 8));
  Store(record + 272, uint32_t(CallAt(kGetTickCount, frame, r13, 0x8214D280).r3));
  for (uint32_t i = 0; i < 4; i++) {
    const uint32_t ticks = uint32_t(CallAt(kGetTickCount, frame, r13, 0x8214D28C).r3);
    Store(record + 276 + 4 * i, ticks - 5000);
  }
  CallAt(kMemcpyS, frame, r13, 0x8214D2C0, {record + 144, 32, body + 141, 32});
  CallAt(kMemcpyS, frame, r13, 0x8214D2D4, {record + 14, 128, body + 9, 128});
  CallAt(kMemcpyS, frame, r13, 0x8214D2E8, {record + 176, 16, body + 173, 16});
  CallAt(kMemcpyS, frame, r13, 0x8214D2FC, {record + 316, 16, body + 193, 16});
  CallAt(kMemcpyS, frame, r13, 0x8214D310, {record + 332, 16, body + 209, 16});
  CallAt(kMemcpyS, frame, r13, 0x8214D324, {record + 348, 16, body + 225, 16});
  CallAt(kMemcpyS, frame, r13, 0x8214D338, {record + 364, 16, body + 241, 16});
  Store(record + kUsersPrivate, Load(body + 189));
  NetworkRegisterTalkers(kNetManager, record, frame, r13);
  CallAt(0x8214B260, frame, r13, 0x8214D354, {record});
  const uint32_t to_others = frame + 3024;
  BuildPlayerMessage(to_others, record, frame, r13,
                     {0x8214D394, 0x8214D3A8, 0x8214D3BC, 0x8214D3D0, 0x8214D3E4, 0x8214D3F8,
                      0x8214D40C});
  uint32_t begin = Load(kPlayers + 4);
  uint32_t end = Load(kPlayers + 8);
  CheckOrder(begin, end);
  for (uint32_t at = begin;;) {
    CheckOrder(begin, end);
    if (at == end) {
      break;
    }
    CheckBefore(at, end);
    const uint32_t to_new = frame + 1744;
    BuildPlayerMessage(to_new, at, frame, r13,
                       {0x8214D49C, 0x8214D4B0, 0x8214D4C4, 0x8214D4D8, 0x8214D4EC, 0x8214D500,
                        0x8214D514});
    CallAt(0x8214AA70, frame, r13, 0x8214D520, {to_new, Load(record + 8)});
    CallAt(0x8214AA70, frame, r13, 0x8214D52C, {to_others, Load(at + 8)});
    end = Load(kPlayers + 8);
    CheckBefore(at, end);
    begin = Load(kPlayers + 4);
    at += kPlayerBytes;
  }
  PlayersPushBack(kPlayers, record, frame, r13);
  CallAt(0x8214A198, frame, r13, 0x8214D558);
}

// --- The receives (sub_8214D7A0) ---

namespace {

// The socket sets (u32 count, 64 sockets): the read set and the write set
// built up, and the copies select() is given.
constexpr uint32_t kReadSet = 0x826C6300;
constexpr uint32_t kReadSetCopy = 0x826C60A0;
constexpr uint32_t kWriteSet = 0x826C61B0;
constexpr uint32_t kWriteSetCopy = 0x826C6498;
constexpr uint32_t kSetBytes = 260;
constexpr uint32_t kUdpSocket = 0x826C6AA0;    // system_link_socket
constexpr uint32_t kSessionActive = 0x826C6ADC;
constexpr uint32_t kConnected = 0x826C6AA4;    // 1 once the TCP socket is writable

constexpr uint32_t kAccept = 0x82459CA0;
constexpr uint32_t kSelect = 0x82459CB8;
constexpr uint32_t kRecvFrom = 0x82459CD8;
constexpr uint32_t kFdIsSet = 0x82459D20;     // __WSAFDIsSet

// FD_SET as the original inlines it: `socket` added when not among the
// first `seen` entries (the count as the caller's register holds it) and
// `seen` is below 64; the count then read again and raised. Returns the
// count the register holds after: the raised count when added, else `seen`.
uint32_t FdSetAdd(uint32_t set, uint32_t socket, uint32_t seen) {
  uint32_t i = 0;
  for (; i < seen; i++) {
    if (Load(set + 4 + 4 * i) == socket) {
      break;
    }
  }
  if (i == seen && seen < 64) {
    Store(set + 4 + 4 * i, socket);
    const uint32_t count = Load(set) + 1;
    Store(set, count);
    return count;
  }
  return seen;
}

// The receive buffer: frame + 80 the sender's sockaddr_in (+82 its port,
// +84 its address), frame + 96 its length, frame + 112 the message (+114
// its type), 1,277 bytes.
constexpr uint32_t kFrom = 80;
constexpr uint32_t kFromLength = 96;
constexpr uint32_t kMessage = 112;

// The message types both channels handle alike (0 to 9, 16, 17, 21, 23 to
// 26); false for the others.
bool HandleCommon(uint32_t type, uint32_t frame, uint64_t r13, const uint32_t (&lr)[5]) {
  const uint32_t message = frame + kMessage;
  const uint32_t sender = Load(frame + kFrom + 4);
  switch (type) {
    case 0:
      NetworkOnJoinRequest(message, sender, frame, r13);
      return true;
    case 1:
      NetworkOnJoinReply(message, frame, r13);
      return true;
    case 2:
      NetworkOnPlayerInfo(message, frame, r13);
      return true;
    case 3:
      return true;
    case 4:
      NetworkSetState(4102, frame, r13);
      return true;
    case 5:
      LiveSessionSetState(Load(frame + 100), 4, 0, frame, r13);
      Store(kNetState, 4100);
      return true;
    case 6:
      CallAt(0x8214A618, frame, r13, lr[0], {message, sender});
      return true;
    case 7:
      NetworkOnPlayerReady(message, frame, r13);
      return true;
    case 8:
      CallAt(0x8214A280, frame, r13, lr[1], {message, sender});
      return true;
    case 9:
      CallAt(0x82149DC0, frame, r13, lr[2], {sender});
      return true;
    case 16:
      Store(0x826C6AE8, 1);
      return true;
    case 17:
      Store(0x826C6AE8, 0);
      return true;
    case 21:
      Store(0x826C6B04, 1);
      return true;
    case 23:
      CallAt(kMemcpy7410, frame, r13, lr[3], {0x826C6B0C, frame + 115, 6});
      return true;
    case 24:
      Store(0x826C6B14, guest::LoadU8(frame + 115));
      return true;
    case 25:
      Store(0x826C727C, guest::LoadU8(frame + 115));
      Store(0x826C7280, guest::LoadU8(frame + 116));
      Store(0x826C7284, guest::LoadU8(frame + 117));
      return true;
    case 26:
      Store(0x826C6630 + 4, LoadUnalignedU32(frame + 115));
      return true;
    default:
      return false;
  }
}

// The TCP channel's messages (port 1006) from `socket` until a receive
// fails or comes from another port: the common types, 18 to 20 to
// sub_82148F88 and 22 setting [0x826C6B08].
void ReceiveTcp(uint32_t socket_at, uint32_t frame, uint64_t r13, uint32_t lr_recv,
                const uint32_t (&lr)[5]) {
  for (;;) {
    const int32_t received = int32_t(uint32_t(
        CallAt(kRecvFrom, frame, r13, lr_recv,
               {Load(socket_at), frame + kMessage, 1277, 0, frame + kFrom, frame + kFromLength})
            .r3));
    if (received == -1 || received <= 0) {
      return;
    }
    if (guest::LoadU16(frame + kFrom + 2) == 1006) {
      const uint32_t type = guest::LoadU8(frame + kMessage + 2);
      if (type <= 26 && !HandleCommon(type, frame, r13, lr)) {
        if (type >= 18 && type <= 20) {
          CallAt(0x82148F88, frame, r13, lr[4],
                 {frame + kMessage, Load(frame + kFrom + 4)});
        } else if (type == 22) {
          Store(0x826C6B08, 1);
        }
      }
    }
    if (guest::LoadU16(frame + kFrom + 2) != 1006) {
      return;
    }
  }
}

}  // namespace

void NetworkReceive(uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8214D7A0 Network::Receive");
  const uint32_t frame = Frame(sp, 1552);
  guest::StoreU8(frame + kMessage + 2, 0);
  // select()'s timeout (0 s, 0 us) at frame + 104.
  Store(frame + 104, 0);
  Store(frame + 108, 0);
  Store(frame + kFromLength, 16);
  // select() is given the sets as they were before this call's additions.
  CallAt(kMemcpy7410, frame, r13, 0x8214D7E4, {kReadSetCopy, kReadSet, kSetBytes});
  CallAt(kMemcpy7410, frame, r13, 0x8214D804, {kWriteSetCopy, kWriteSet, kSetBytes});
  // The counts after the UDP socket's additions, as the original's
  // registers hold them for the TCP socket's.
  uint32_t read_seen = FdSetAdd(kReadSet, Load(kUdpSocket), Load(kReadSet));
  uint32_t write_seen = FdSetAdd(kWriteSet, Load(kUdpSocket), Load(kWriteSet));
  Store(frame + 100, kSession);
  if (int32_t(Load(kSessionActive)) != 0) {
    // The TCP socket: the host's accepted one (accepting while it has
    // none, the listen socket in the sets until then), the guest's
    // connected one. The counts searched are those last loaded, as the
    // original's registers hold them.
    if (int32_t(Load(kSession + kSessionHost)) != 0) {
      uint32_t socket = Load(kAcceptedSocket);
      bool add_accepted = int32_t(socket) != -1;
      if (!add_accepted) {
        socket = uint32_t(CallAt(kAccept, frame, r13, 0x8214D914,
                                 {Load(kListenSocket), frame + kFrom, frame + kFromLength})
                              .r3);
        read_seen = Load(kReadSet);
        Store(kAcceptedSocket, socket);
        if (int32_t(socket) == -1) {
          const uint32_t listen = Load(kListenSocket);
          FdSetAdd(kReadSet, listen, read_seen);
          FdSetAdd(kWriteSet, listen, Load(kWriteSet));
        } else {
          write_seen = Load(kWriteSet);
          add_accepted = true;
        }
      }
      if (add_accepted) {
        FdSetAdd(kReadSet, socket, read_seen);
        FdSetAdd(kWriteSet, socket, write_seen);
      }
    } else {
      const uint32_t socket = Load(kListenSocket);
      if (int32_t(socket) != -1) {
        FdSetAdd(kReadSet, socket, read_seen);
        FdSetAdd(kWriteSet, socket, write_seen);
      }
    }
  }
  if (int32_t(Load(kNetState)) != 4108) {
    CallAt(kSelect, frame, r13, 0x8214D9FC, {0, kReadSetCopy, kWriteSetCopy, 0, frame + 104});
  }
  // The guest's connection made once its socket is writable.
  if (int32_t(Load(kConnected)) == 0) {
    if (int32_t(uint32_t(
            CallAt(kFdIsSet, frame, r13, 0x8214DA18, {Load(kListenSocket), kWriteSetCopy}).r3)) !=
        0) {
      Store(kConnected, 1);
    }
  }
  // The UDP channel's messages (port 1000). The session's address is read
  // back from frame + 100 after them, as the original does.
  uint32_t session = kSession;
  if (int32_t(uint32_t(
          CallAt(kFdIsSet, frame, r13, 0x8214DA34, {Load(kUdpSocket), kReadSetCopy}).r3)) != 0) {
    for (;;) {
      const int32_t received = int32_t(uint32_t(
          CallAt(kRecvFrom, frame, r13, 0x8214DA98,
                 {Load(kUdpSocket), frame + kMessage, 1277, 0, frame + kFrom, frame + kFromLength})
              .r3));
      if (received == -1 || received <= 0) {
        break;
      }
      if (guest::LoadU16(frame + kFrom + 2) == 1000) {
        const uint32_t type = guest::LoadU8(frame + kMessage + 2);
        if (type <= 26 &&
            !HandleCommon(type, frame, r13,
                          {0x8214DCB0, 0x8214DC78, 0x8214DCCC, 0x8214DCF4, 0})) {
          switch (type) {
            case 10: {
              // The message's own length written at its end (+1275, big
              // endian) before it's passed on.
              const uint32_t header =
                  uint32_t(CallAt(0x82148768, frame, r13, 0x8214DD20, {frame + kMessage}).r3);
              const uint32_t length = (uint32_t(received) - (header & 0xFFFF) + 0x10000 - 2) & 0xFFFF;
              guest::StoreU8(frame + 1388, uint8_t(length));
              guest::StoreU8(frame + 1387, uint8_t(length >> 8));
              CallAt(0x8214A3B0, frame, r13, 0x8214DD50,
                     {frame + kMessage, Load(frame + kFrom + 4)});
              break;
            }
            case 11:
              NetworkOnMuteList(frame + kMessage, frame, r13);
              break;
            case 12:
              CallAt(0x8214A488, frame, r13, 0x8214DD70,
                     {frame + kMessage, Load(frame + kFrom + 4)});
              break;
            case 13:
              CallAt(kMemcpy7410, frame, r13, 0x8214DCF4, {0x826C6B18, frame + 131, 764});
              break;
            case 14:
              CallAt(kMemcpy7410, frame, r13, 0x8214DCF4, {0x826C6E18, frame + 131, 480});
              break;
            case 15:
              CallAt(kMemcpy7410, frame, r13, 0x8214DCF4, {0x826C6FF8, frame + 131, 640});
              break;
            default:  // 18 to 20, 22
              break;
          }
        }
      }
      if (guest::LoadU16(frame + kFrom + 2) != 1000) {
        break;
      }
    }
    session = Load(frame + 100);
  }
  // The TCP channel.
  if (int32_t(Load(kSessionActive)) == 0) {
    return;
  }
  if (int32_t(Load(session + kSessionHost)) != 0) {
    const uint32_t socket = Load(kAcceptedSocket);
    if (int32_t(socket) == -1) {
      return;
    }
    if (int32_t(uint32_t(CallAt(kFdIsSet, frame, r13, 0x8214DE14, {socket, kReadSetCopy}).r3)) ==
        0) {
      return;
    }
    ReceiveTcp(kAcceptedSocket, frame, r13, 0x8214DE3C,
               {0x8214DF00, 0x8214DEC8, 0x8214DF1C, 0x8214DF6C, 0x8214DF40});
  } else {
    if (int32_t(uint32_t(
            CallAt(kFdIsSet, frame, r13, 0x8214DFD4, {Load(kListenSocket), kReadSetCopy}).r3)) ==
        0) {
      return;
    }
    ReceiveTcp(kListenSocket, frame, r13, 0x8214DFFC,
               {0x8214E0C0, 0x8214E088, 0x8214E0DC, 0x8214E12C, 0x8214E100});
  }
}

}  // namespace network

// --- Entries ---

#define NB_SP ctx.r1.u32, ctx.r13.u64
ITC_NATIVE_ENTRY_ALWAYS(8214E6C8) { ctx.r3.u64 = network::LiveSessionCreate(ctx.r3.u32, ctx.r4.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214E778) { network::LiveSessionModify(ctx.r3.u32, ctx.r4.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214E850) { network::LiveSessionJoinLocal(ctx.r3.u32, ctx.r4.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214E908) { network::LiveSessionJoinRemote(ctx.r3.u32, ctx.r4.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214E9C8) { network::LiveSessionLeaveLocal(ctx.r3.u32, ctx.r4.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214EB28) { network::LiveSessionLeaveRemote(ctx.r3.u32, ctx.r4.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214EC80) { network::LiveSessionArbitrate(ctx.r3.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214ED30) { network::LiveSessionSetState(ctx.r3.u32, ctx.r4.s32, ctx.r5.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214EE60) { network::LiveSessionPollModify(ctx.r3.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214EEC0) { network::LiveSessionPollCreate(ctx.r3.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214EF20) { network::LiveSessionPollArbitrate(ctx.r3.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214EFA0) { network::LiveSessionPollStart(ctx.r3.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214F020) { network::LiveSessionPollEnd(ctx.r3.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214F0A0) { network::LiveSessionPollDelete(ctx.r3.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214F100) { network::LiveSessionPollRecreate(ctx.r3.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214F160) { network::LiveSessionPoll(ctx.r3.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214F910) { network::NetworkCopyAddress(ctx.r3.u32, ctx.r4.u32); }
ITC_NATIVE_ENTRY_ALWAYS(8214F790) { network::NetworkUnregisterAllTalkers(ctx.r3.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214F938) { network::NetworkRegisterTalkers(ctx.r3.u32, ctx.r4.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214FA20) { network::NetworkUnregisterTalkers(ctx.r3.u32, ctx.r4.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214C320) { network::NetworkEvent(ctx.r3.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214B330) { network::NetworkSetState(ctx.r3.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214FB68) { ctx.r3.u64 = network::NetworkCopyChatData(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214FC40) { network::NetworkSubmitChatData(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214FCC8) { ctx.r3.u64 = network::XuidSetFind(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214FD68) { ctx.r3.u64 = network::XuidSetContains(ctx.r3.u32, ctx.r4.u32, ctx.r5.u64, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214FDF8) { network::NetworkWriteTalkers(ctx.r3.u32, ctx.r4.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214FF78) { network::NetworkSetTalkerPriority(ctx.r3.u32, ctx.r4.u32, ctx.r5.u64, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214B870) { network::NetworkOnJoinReply(ctx.r3.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214BAF8) { network::NetworkOnPlayerReady(ctx.r3.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214BCE0) { ctx.r3.u64 = network::XuidSetInsertAt(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214BF20) { ctx.r3.u64 = network::XuidSetErase(ctx.r3.u32, ctx.r4.u32, ctx.r5.u64, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214C708) { ctx.r3.u64 = network::XuidSetInsert(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214C828) { ctx.r3.u64 = network::XuidSetEraseRange(ctx.r3.u32, ctx.r4.u32, ctx.r5.u64, ctx.r6.u64, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214C9A0) { network::PlayersInsertN(ctx.r3.u32, ctx.r4.u64, ctx.r5.u32, ctx.r6.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214CD20) { ctx.r3.u64 = network::PlayersInsert(ctx.r3.u32, ctx.r4.u32, ctx.r5.u64, ctx.r6.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214CEF0) { network::PlayersPushBack(ctx.r3.u32, ctx.r4.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214CCB8) { ctx.r3.u64 = network::XuidSetEraseKey(ctx.r3.u32, ctx.r4.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214CE00) { network::NetworkOnMuteList(ctx.r3.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214D560) { network::NetworkOnPlayerInfo(ctx.r3.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214CFB8) { network::NetworkOnJoinRequest(ctx.r3.u32, ctx.r4.u32, NB_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8214D7A0) { network::NetworkReceive(NB_SP); }
//ENTRIES_END
