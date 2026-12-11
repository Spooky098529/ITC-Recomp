// The netmgr-a unit's hand ports (docs/multiplayer.md, "The netcode made native").
//
// The network manager's first part (docs/functions/system-services.md):
// the packets' sizes, the sockets' set-up, the session's properties and
// search, the profile and stats reads and writes, the peers' records (a
// std::vector of 384-byte records at 0x826C7308, the local player's own at
// 0x826C7318) and the messages sent to them, and the containers' helpers
// the network code uses (a std::set of 64-bit ids, the record vector's
// iterators, copies and erase). Each port does what the lifted body did:
// the same reads, writes and calls in the same order. Xbox Live, XNet and
// socket calls are made as before (through their addresses); a later step
// answers them from the master server.
//
// Calls by address pass the argument registers the callee reads; the
// registers the lifted bodies passed on untouched (left from the caller)
// are passed as 0: no callee reads them (imports take their own argument
// counts; the others hand them to vtable calls and imports only). The
// containers' checked-iterator tests (_SECURE_SCL) keep their trap 22
// (logged by lifted::Trap) where the original has it.

#include "network/manager_a.h"

#include "base/log.h"
#include "guest.h"
#include "lifted/lifted.h"
#include "lifted/regs.h"
#include "memory/handles.h"
#include "schema/system_services.h"

#include "hooks/native_entry.h"

#include <bit>
#include <initializer_list>

namespace network {

namespace {

using Globals = schema::SystemServicesGlobals;

// --- The globals (the image's words the network code uses) ---

// The overlapped every Live call here passes (XOVERLAPPED, 28 bytes): 997
// while a call is pending.
constexpr uint32_t kOverlapped = Globals::profile_overlapped_address();  // 0x826C6080
// The profile read's results (a blob since E5).
constexpr uint32_t kProfileResults = Globals::profile_results_address();  // 0x826C6AD0
// The profile read's results size (XUserReadProfileSettings' pcbResults).
constexpr uint32_t kProfileResultsSize = 0x826C6ACC;
// The profile settings' 26 buffers: 40-byte entries from +32 (+0 the size,
// +4 the buffer).
constexpr uint32_t kProfileSettings = 0x826C6690;
// The profile settings' ids (26 words in the image).
constexpr uint32_t kProfileSettingIds = 0x82008EA0;
// The stats read's or enumeration's buffer (operator new[]).
constexpr uint32_t kStatsBuffer = 0x826C6AD4;
// The stats spec (XUSER_STATS_SPEC: +0 the view, +4 the column count, +8
// the column ids as halfwords).
constexpr uint32_t kStatsSpec = 0x826C6410;
// 1 once a stats enumeration has started.
constexpr uint32_t kStatsEnumerating = 0x826C6AE4;
// Picks the stats spec's columns (63, 64, 62 when set; 1, 2, 3 when not).
constexpr uint32_t kStatsColumnsKind = 0x826C6AE0;
// The stats write's views: the first view's two properties, the second's
// four, the view list (two XSESSION_VIEW_PROPERTIES, 12 bytes each).
constexpr uint32_t kWriteProperties = 0x826C6600;
constexpr uint32_t kWriteProperties2 = 0x826C65A0;
constexpr uint32_t kWriteViews = 0x826C6638;
// The stats writes' running slot (a byte), an index into the two word
// tables below.
constexpr uint32_t kWriteSlot = 0x826C6B12;
constexpr uint32_t kWriteSlotWins = 0x826C62C4;   // compared with 1
constexpr uint32_t kWriteSlotValues = 0x826C6630;
// The stats write machine's state (0 to 3) and its peer iterator.
constexpr uint32_t kWriteState = 0x826C6AAC;
constexpr uint32_t kWriteIterator = 0x826C7498;
// The session state (network_mode.h's session_state: 4099 to 4103 in a
// session).
constexpr uint32_t kSessionState = 0x826C6AA8;
// Cleared with the TCP socket (probably "connected").
constexpr uint32_t kTcpConnected = 0x826C6AA4;
// The tick count of the last type 5 message.
constexpr uint32_t kType5Tick = 0x826C6AD8;
// The tick count of the last keepalive round.
constexpr uint32_t kKeepaliveTick = 0x826C72F0;
// The search's results buffer (operator new[]).
constexpr uint32_t kSearchResults = 0x826C6AB0;
// The search's properties (24 bytes each: +0 the id, +8 the type byte,
// +16 the value) and contexts (8 bytes each: id, value).
constexpr uint32_t kSearchProperties = 0x826C78D8;
constexpr uint32_t kSearchContexts = 0x826C78B8;
// The ready flags types 18, 19 and 20 set.
constexpr uint32_t kReady18 = 0x826C6AF8;
constexpr uint32_t kReady19 = 0x826C6AFC;
constexpr uint32_t kReady20 = 0x826C6B00;
// The game type context's value (X_CONTEXT_GAME_TYPE, 0x800A: 0 ranked,
// 1 standard).
constexpr uint32_t kGameType = 0x826C6E14;
// The session's other settings (docs/multiplayer.md, "The session's
// properties"): the 0x800B context, the game mode context (2), and the
// properties' values.
constexpr uint32_t kContext800B = 0x826C7278;
constexpr uint32_t kGameMode = 0x826C727C;
constexpr uint32_t kProperty1000000A = 0x826C7280;
constexpr uint32_t kProperty10000007 = 0x826C7284;
constexpr uint32_t kProperty10000002 = 0x826C7288;
constexpr uint32_t kSearchKind = 0x826C728C;  // picks the search's procedure
constexpr uint32_t kProperty20000005 = 0x826C7290;
constexpr uint32_t kProperty20000004 = 0x826C7298;
constexpr uint32_t kProperty20000008 = 0x826C72A0;
constexpr uint32_t kProperty20000010 = 0x826C72A8;
constexpr uint32_t kProperty20000011 = 0x826C72B0;
constexpr uint32_t kProperty20000012 = 0x826C72B8;
constexpr uint32_t kProperty2000000D = 0x826C72C0;  // ranked only; also 0x2000000E's search value
constexpr uint32_t kSearchValue2000000F = 0x826C72C8;
constexpr uint32_t kSearchValue2000000E = 0x826C72D0;
// The peers' records (a std::vector: +4 first, +8 last, +12 end; 384-byte
// records) and the local player's own record.
constexpr uint32_t kPeers = 0x826C7308;
constexpr uint32_t kLocalRecord = 0x826C7318;
// The network manager (NetworkManager; its voice engine at +52).
constexpr uint32_t kManager = 0x826C74A0;
// The user table (NetUserTable): +0 the local XUID, +292 the joined
// session's info (probably).
constexpr uint32_t kUserTable = Globals::user_table_address();  // 0x826C7670
// The session object: +0 the session handle, +4 nonzero when hosting
// (probably: then the peers' vector is used, else only the host's record),
// +80 the session flags, +84 the user index, +88 a message (probably the
// drop reason), +124 the slots, +128 and +132 the open and filled slots,
// +136 the members' list (+0 the count, +4 24-byte entries, a XUID first).
constexpr uint32_t kSession = 0x826C7820;
// The two TCP sockets (the listening or connecting one, and the accepted
// one).
constexpr uint32_t kTcpSocket = 0x82618B5C;
constexpr uint32_t kAcceptedSocket = 0x82618B60;
// Image words: the address messages go to after the peers (probably the
// broadcast address) and the drop message.
constexpr uint32_t kBroadcastAddress = 0x82008E9C;
constexpr uint32_t kDropMessage = 0x82008F94;

constexpr uint32_t kInvalidSocket = 0xFFFFFFFFu;
constexpr uint32_t kRecordBytes = 384;
constexpr uint32_t kPacketBytes = 1392;  // the senders' frames (the packet at +80)
constexpr uint32_t kEFail = 0x80004005u;

// --- The functions called by address ---

constexpr uint32_t kOperatorNew = 0x825A6880;
constexpr uint32_t kOperatorNewArray = 0x825A6940;
constexpr uint32_t kOperatorDelete = 0x825A70E8;
constexpr uint32_t kOperatorDeleteArray = 0x825A71C0;
constexpr uint32_t kMemset = 0x825A71D0;
constexpr uint32_t kMemcpy = 0x825A7410;
constexpr uint32_t kMemcpy7830 = 0x825A7830;
constexpr uint32_t kBadAllocCopy = 0x82091200;
constexpr uint32_t kGetTickCount = 0x822956F0;
constexpr uint32_t kSocket = 0x82459C20;
constexpr uint32_t kCloseSocket = 0x82459C38;
constexpr uint32_t kIoctlSocket = 0x82459C48;
constexpr uint32_t kBind = 0x82459C60;
constexpr uint32_t kConnect = 0x82459C78;
constexpr uint32_t kXUserSetContextEx = 0x82294F70;
constexpr uint32_t kXUserSetProperty = 0x82295018;
constexpr uint32_t kXUserReadStats = 0x822950C0;
constexpr uint32_t kCreateStatsEnumeratorA = 0x822951A8;
constexpr uint32_t kCreateStatsEnumeratorB = 0x82295208;
constexpr uint32_t kXShowFriendsUI = 0x822952C8;
constexpr uint32_t kXEnumerate = 0x82295D30;
constexpr uint32_t kXSessionSearchEx = 0x825765F0;
constexpr uint32_t kXSessionWriteStats = 0x825766E0;
constexpr uint32_t kXUserReadProfileSettings = 0x82576E78;
constexpr uint32_t kSignedInSlot = 0x8209F658;
// Other units' (the swarm's set).
constexpr uint32_t kSendUdp = 0x8214AA70;
constexpr uint32_t kSendTcp = 0x8214AB48;
constexpr uint32_t kSessionJoinLocal = 0x8214E850;
constexpr uint32_t kSessionJoinRemote = 0x8214E908;
constexpr uint32_t kSessionStep = 0x8214ED30;
constexpr uint32_t kVoiceOutgoing = 0x8214FB68;
constexpr uint32_t kVoiceIncoming = 0x8214FC40;
constexpr uint32_t kManagerFill = 0x8214FDF8;

// Calls the function at `function` through the dispatch table: r1 = `sp`,
// r3 onward from `args`, f1, the return address the original's call sets.
lifted::Result CallAt(uint32_t function, uint32_t sp, uint64_t r13, uint32_t lr,
                      std::initializer_list<uint64_t> args, double f1 = 0.0) {
  lifted::Args a;
  a.r1 = sp;
  a.r13 = r13;
  size_t i = 0;
  for (const uint64_t value : args) {
    a.r[i++] = value;
  }
  a.f[0] = f1;
  a.lr = lr;
  return lifted::Call(function, a);
}

// The original's frame below `sp`, its back chain written.
uint32_t Frame(uint32_t sp, uint32_t bytes) {
  const uint32_t frame = sp - bytes;
  guest::StoreU32(frame, sp);
  return frame;
}

// A checked iterator's test (_SECURE_SCL): trap 22 when it fails.
void Check(bool ok) {
  if (!ok) {
    lifted::Trap(22);
  }
}

// --- A peer's record (384 bytes) ---

// The peer's XUID (probably).
uint64_t PeerId(uint32_t record) { return guest::LoadU64(record + 0); }
// The peer's IPv4 address (an IN_ADDR: messages are sent to it).
uint32_t PeerAddress(uint32_t record) { return guest::LoadU32(record + 8); }
// The players on the peer's console (probably).
uint8_t PeerPlayers(uint32_t record) { return schema::SysLinkRecord(record).unknown_12(); }
// The tick count of the peer's last keepalive.
constexpr uint32_t kPeerHeard = 272;
// Nonzero when the peer counts in the open slots (probably joined).
constexpr uint32_t kPeerJoined = 292;
// The peer's ready flag (types 5 and the session's member check).
constexpr uint32_t kPeerReady = 296;

uint32_t PeersFirst() { return schema::SysLinkVector(kPeers).first(); }
uint32_t PeersLast() { return schema::SysLinkVector(kPeers).last(); }

// --- The set of ids' nodes (a std::set<uint64_t>: the head at +4, its
// parent the root; nodes +0 left, +4 parent, +8 right, +16 the id, +25 nil) ---

using Node = schema::SysLinkIdSetNode;

uint32_t Left(uint32_t node) { return guest::LoadU32(Node(node).left_address()); }
uint32_t Parent(uint32_t node) { return guest::LoadU32(Node(node).parent_address()); }
uint32_t Right(uint32_t node) { return guest::LoadU32(Node(node).right_address()); }
bool IsNil(uint32_t node) { return Node(node).is_nil() != 0; }
uint64_t NodeId(uint32_t node) { return Node(node).id(); }
void SetLeft(uint32_t node, uint32_t value) { guest::StoreU32(Node(node).left_address(), value); }
void SetParent(uint32_t node, uint32_t value) { guest::StoreU32(Node(node).parent_address(), value); }
void SetRight(uint32_t node, uint32_t value) { guest::StoreU32(Node(node).right_address(), value); }
uint32_t Head(uint32_t set) { return guest::LoadU32(schema::SysLinkIdSet(set).head_address()); }

// An id stored big-endian at an unaligned address (the messages' ids, a
// byte, a word, a halfword and a byte as the original stores them).
void StoreUnalignedId(uint32_t at, uint64_t id) {
  guest::StoreU8(at + 7, uint8_t(id));
  guest::StoreU8(at + 0, uint8_t(id >> 56));
  guest::StoreU32(at + 1, uint32_t(id >> 24));
  guest::StoreU16(at + 5, uint16_t(id >> 8));
}

}  // namespace

// ============================================================================
// The packets
// ============================================================================

// sub_82148768: a message's body size by its type (the byte at +2).
uint32_t Packet::BodySize(uint32_t packet) {
  switch (schema::SysLinkPacket(packet).unknown_2()) {
    case 0: return 258;
    case 1: return 282;
    case 2: return 250;
    case 3: return 17;
    case 7: return 17;
    case 10: return 9;
    case 11: return 302;
    case 12: return 73;
    case 13: return 781;
    case 14: return 497;
    case 15: return 657;
    case 23: return 7;
    case 24: return 2;
    case 25: return 4;
    case 26: return 5;
    default: return 1;  // 4 to 6, 8, 9, 16 to 22 and above 26
  }
}

// sub_82148810: the body size stored at +0 (a halfword); returns the
// message's whole length (2 more, and for voice, type 10, the voice
// bytes' count at +1275).
uint32_t Packet::SetLength(uint32_t packet) {
  const uint32_t body = BodySize(packet);
  const uint8_t type = schema::SysLinkPacket(packet).unknown_2();
  guest::StoreU16(packet + 0, uint16_t(body));
  uint32_t length = ((body & 0xFFFF) + 2) & 0xFFFF;
  if (type == 10) {
    length = (schema::SysLinkPacket(packet).unknown_1275() + length) & 0xFFFF;
  }
  return length;
}

// sub_82148F88: types 18, 19 and 20 set their ready flags.
void Packet::NoteReadyFlags(uint32_t packet) {
  const schema::SysLinkPacket p(packet);
  if (p.unknown_2() == 18) {
    guest::StoreU32(kReady18, 1);
  }
  if (p.unknown_2() == 19) {
    guest::StoreU32(kReady19, 1);
  }
  if (p.unknown_2() == 20) {
    guest::StoreU32(kReady20, 1);
  }
}

// ============================================================================
// The set of ids
// ============================================================================

// sub_82149830: lower_bound's node: the first node whose id isn't below
// the id at `key` (the head when none).
uint32_t IdSet::LowerBoundNode(uint32_t set, uint32_t key) {
  uint32_t result = Head(set);
  uint32_t node = Parent(result);
  if (!IsNil(node)) {
    const uint64_t id = schema::SysLinkId(key).id();
    do {
      if (NodeId(node) < id) {
        node = Right(node);
      } else {
        result = node;
        node = Left(node);
      }
    } while (!IsNil(node));
  }
  return result;
}

// sub_82149960: upper_bound's node: the first node whose id is above the
// id at `key` (the head when none).
uint32_t IdSet::UpperBoundNode(uint32_t set, uint32_t key) {
  uint32_t result = Head(set);
  uint32_t node = Parent(result);
  if (!IsNil(node)) {
    const uint64_t id = schema::SysLinkId(key).id();
    do {
      if (id < NodeId(node)) {
        result = node;
        node = Left(node);
      } else {
        node = Right(node);
      }
    } while (!IsNil(node));
  }
  return result;
}

// sub_82149888: the tree's left rotation about `node`.
void IdSet::RotateLeft(uint32_t set, uint32_t node) {
  const uint32_t pivot = Right(node);
  SetRight(node, Left(pivot));
  const uint32_t moved = Left(pivot);
  if (!IsNil(moved)) {
    SetParent(moved, node);
  }
  SetParent(pivot, Parent(node));
  const uint32_t head = Head(set);
  if (node == Parent(head)) {
    SetParent(head, pivot);
  } else {
    const uint32_t parent = Parent(node);
    if (node == Left(parent)) {
      SetLeft(parent, pivot);
    } else {
      SetRight(parent, pivot);
    }
  }
  SetLeft(pivot, node);
  SetParent(node, pivot);
}

// sub_821498F0: the tree's right rotation about `node`.
void IdSet::RotateRight(uint32_t set, uint32_t node) {
  const uint32_t pivot = Left(node);
  SetLeft(node, Right(pivot));
  if (!IsNil(Right(pivot))) {
    SetParent(Right(pivot), node);
  }
  SetParent(pivot, Parent(node));
  const uint32_t head = Head(set);
  if (node == Parent(head)) {
    SetParent(head, pivot);
  } else {
    const uint32_t parent = Parent(node);
    if (node == Right(parent)) {
      SetRight(parent, pivot);
    } else {
      SetLeft(parent, pivot);
    }
  }
  SetRight(pivot, node);
  SetParent(node, pivot);
}

// sub_821497A8: ++iterator.
void IdSet::Increment(IdSetIter& it) {
  Check(it.container != 0);
  const uint32_t node = it.node;
  if (IsNil(node)) {
    lifted::Trap(22);
    return;
  }
  uint32_t next = Right(node);
  if (IsNil(next)) {
    // Up while coming from the right.
    next = Parent(node);
    while (!IsNil(next)) {
      if (it.node != Right(next)) {
        break;
      }
      it.node = next;
      next = Parent(next);
    }
  } else {
    // The right subtree's leftmost.
    while (!IsNil(Left(next))) {
      next = Left(next);
    }
  }
  it.node = next;
}

// sub_821496F8: --iterator.
void IdSet::Decrement(IdSetIter& it) {
  Check(it.container != 0);
  const uint32_t node = it.node;
  if (IsNil(node)) {
    // end(): the rightmost.
    it.node = Right(node);
    if (!IsNil(it.node)) {
      return;
    }
    lifted::Trap(22);
    return;
  }
  uint32_t next = Left(node);
  if (IsNil(next)) {
    // Up while coming from the left.
    next = Parent(node);
    while (!IsNil(next)) {
      if (it.node != Left(next)) {
        break;
      }
      it.node = next;
      next = Parent(next);
    }
    if (IsNil(it.node)) {
      lifted::Trap(22);
      return;
    }
    it.node = next;
    return;
  }
  // The left subtree's rightmost.
  while (!IsNil(Right(next))) {
    next = Right(next);
  }
  it.node = next;
}

// sub_82149B68: std::distance's step: adds the nodes from `first` to
// `last` to the word at `count`.
void IdSet::Distance(IdSetIter first, IdSetIter last, uint32_t count) {
  for (;;) {
    if (first.container == 0 || first.container != last.container) {
      lifted::Trap(22);
    }
    if (last.node == first.node) {
      return;
    }
    const schema::SysOutWord out(count);
    guest::StoreU32(out.value_address(), guest::LoadU32(out.value_address()) + 1);
    Increment(first);
  }
}

// sub_82149CA0: upper_bound as an iterator.
IdSetIter IdSet::UpperBound(uint32_t set, uint32_t key) {
  const uint32_t node = UpperBoundNode(set, key);
  if (set == 0) {
    lifted::Trap(22);
  }
  return {set, node};
}

// sub_8214A950: lower_bound as an iterator.
IdSetIter IdSet::LowerBound(uint32_t set, uint32_t key) {
  const uint32_t node = LowerBoundNode(set, key);
  if (set == 0) {
    lifted::Trap(22);
  }
  return {set, node};
}

// sub_8214A9B0: equal_range: lower_bound and upper_bound.
IdSetRange IdSet::EqualRange(uint32_t set, uint32_t key) {
  const IdSetIter upper = UpperBound(set, key);
  const IdSetIter lower = LowerBound(set, key);
  return {lower, upper};
}

// sub_82149A30: the nodes' allocator: `count` 32-byte nodes from operator
// new, a std::bad_alloc built on the stack first when the size overflows
// (never, as the original never throws it).
uint32_t IdSet::AllocateNodes(uint32_t sp, uint64_t r13, uint32_t count) {
  const uint32_t frame = Frame(sp, 112);
  if (count != 0 && 0xFFFFFFFFu / count < 32) {
    guest::StoreU32(frame + 84, 0);
    guest::StoreU32(frame + 80, 0x82000CCC);  // std::exception's vtable
    CallAt(kBadAllocCopy, frame, r13, 0x82149A7C, {frame + 80});
    guest::StoreU32(frame + 80, 0x82000CC0);  // std::bad_alloc's
  }
  return uint32_t(CallAt(kOperatorNew, frame, r13, 0x82149A90, {uint32_t(count << 5)}).r3);
}

// sub_82149AA8: _Erase: frees the subtree under `node` (right first, then
// down the left), each node with operator delete.
void IdSet::EraseSubtree(uint32_t sp, uint64_t r13, uint32_t set, uint32_t node) {
  const uint32_t frame = Frame(sp, 112);
  while (!IsNil(node)) {
    EraseSubtree(frame, r13, set, Right(node));
    const uint32_t erased = node;
    node = Left(node);
    CallAt(kOperatorDelete, frame, r13, 0x82149AE0, {erased});
  }
}

// sub_82149C48: clear(): the tree freed, the head linked to itself, the
// size 0.
void IdSet::Clear(uint32_t sp, uint64_t r13, uint32_t set) {
  const uint32_t frame = Frame(sp, 96);
  EraseSubtree(frame, r13, set, Parent(Head(set)));
  const uint32_t head = Head(set);
  SetParent(head, head);
  const uint32_t head2 = Head(set);
  schema::SysLinkIdSet(set).set_size(0);
  SetLeft(head2, head2);
  const uint32_t head3 = Head(set);
  SetRight(head3, head3);
}

// ============================================================================
// The records' vector
// ============================================================================

// sub_821499B8: the records' allocator: `count` 384-byte records from
// operator new, a std::bad_alloc built on the stack first when the size
// overflows (never thrown, as the original).
uint32_t Records::Allocate(uint32_t sp, uint64_t r13, uint32_t count) {
  const uint32_t frame = Frame(sp, 112);
  if (count != 0 && 0xFFFFFFFFu / count < kRecordBytes) {
    guest::StoreU32(frame + 84, 0);
    guest::StoreU32(frame + 80, 0x82000CCC);  // std::exception's vtable
    CallAt(kBadAllocCopy, frame, r13, 0x82149A04, {frame + 80});
    guest::StoreU32(frame + 80, 0x82000CC0);  // std::bad_alloc's
  }
  return uint32_t(
      CallAt(kOperatorNew, frame, r13, 0x82149A18, {uint64_t(count) * kRecordBytes}).r3);
}

// sub_82149B08: std::copy of the records [first, last) to `dest`
// (memcpy each); returns the end of what was written.
uint32_t Records::Copy(uint32_t sp, uint64_t r13, uint32_t first, uint32_t last, uint32_t dest) {
  const uint32_t frame = Frame(sp, 128);
  const uint32_t count = uint32_t(int32_t(last - first) / int32_t(kRecordBytes));
  const uint32_t end = dest + count * kRecordBytes;
  if (first != last) {
    const uint32_t offset = dest - first;
    uint32_t record = first;
    do {
      CallAt(kMemcpy, frame, r13, 0x82149B4C, {record + offset, record, kRecordBytes});
      record += kRecordBytes;
    } while (record != last);
  }
  return end;
}

// sub_82149D60: std::copy_backward of the records [first, last) to end at
// `dest_end`; returns the start of what was written.
uint32_t Records::CopyBackward(uint32_t sp, uint64_t r13, uint32_t first, uint32_t last,
                               uint32_t dest_end) {
  const uint32_t frame = Frame(sp, 128);
  const uint32_t count = uint32_t(int32_t(last - first) / int32_t(kRecordBytes));
  const uint32_t start = dest_end - count * kRecordBytes;
  if (first != last) {
    const uint32_t offset = dest_end - last;
    uint32_t record = last;
    do {
      record -= kRecordBytes;
      CallAt(kMemcpy, frame, r13, 0x82149DA8, {offset + record, record, kRecordBytes});
    } while (record != first);
  }
  return start;
}

// sub_8214B200: uninitialized_fill_n: `count` copies of the record at
// `value` from `dest` (null slots skipped); returns the end.
uint32_t Records::FillN(uint32_t sp, uint64_t r13, uint32_t dest, uint32_t count,
                        uint32_t value) {
  const uint32_t frame = Frame(sp, 128);
  uint32_t left = count;
  uint32_t record = dest;
  if (count != 0) {
    do {
      if (record != 0) {
        CallAt(kMemcpy, frame, r13, 0x8214B240, {record, value, kRecordBytes});
      }
      left--;
      record += kRecordBytes;
    } while (int32_t(left) != 0);
  }
  return count * kRecordBytes + dest;
}

// sub_82149BF0: a record iterator minus `n` (checked against its vector's
// first and last).
RecordIter Records::Minus(RecordIter in, uint32_t n) {
  if (in.container == 0) {
    lifted::Trap(22);
  }
  const uint32_t ptr = uint32_t(uint64_t(-int64_t(n)) * kRecordBytes + in.ptr);
  if (ptr > guest::LoadU32(in.container + 8) || ptr < guest::LoadU32(in.container + 4)) {
    lifted::Trap(22);
  }
  return {in.container, ptr};
}

// sub_8214A8E0: back(): the last record.
uint32_t Records::Back(uint32_t vector) {
  const uint32_t last = guest::LoadU32(vector + 8);
  const uint32_t first = guest::LoadU32(vector + 4);
  if (first > last) {
    lifted::Trap(22);
  }
  const RecordIter it = Minus({vector, last}, 1);
  if (it.container == 0) {
    lifted::Trap(22);
  }
  if (it.ptr >= guest::LoadU32(it.container + 8)) {
    lifted::Trap(22);
  }
  return it.ptr;
}

// sub_8214B188: erase(first, last): the records after `last` copied down
// over `first`, the vector's last moved; `first` stored at `out`, which
// is returned.
uint32_t Records::Erase(uint32_t sp, uint64_t r13, uint32_t out, uint32_t vector,
                        RecordIter first, RecordIter last) {
  const uint32_t frame = Frame(sp, 112);
  if (first.container == 0 || first.container != last.container) {
    lifted::Trap(22);
  }
  if (last.ptr != first.ptr) {
    const uint32_t end = Copy(frame, r13, last.ptr, guest::LoadU32(vector + 8), first.ptr);
    guest::StoreU32(vector + 8, end);
  }
  guest::StoreU64(out, (uint64_t(first.container) << 32) | first.ptr);
  return out;
}

// sub_8214B2C8: clear(): erase(begin(), end()), its result iterator in
// the frame (whose address is returned, as the original's).
uint32_t Records::Clear(uint32_t sp, uint64_t r13, uint32_t vector) {
  const uint32_t frame = Frame(sp, 96);
  const uint32_t last = guest::LoadU32(vector + 8);
  const uint32_t first = guest::LoadU32(vector + 4);
  if (first > last) {
    lifted::Trap(22);
  }
  guest::StoreU32(frame + 80, vector);
  guest::StoreU32(frame + 84, last);
  if (first > last) {
    lifted::Trap(22);
  }
  guest::StoreU32(frame + 80, vector);
  guest::StoreU32(frame + 84, first);
  return Erase(frame, r13, frame + 80, vector, {vector, first}, {vector, last});
}

// ============================================================================
// The sockets
// ============================================================================

// sub_821489D8: closes the TCP sockets: when hosting the accepted one and
// the listening one, else the connecting one; each set to INVALID_SOCKET;
// then "connected" cleared.
void Network::CloseSockets(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 112);
  if (int32_t(guest::LoadU32(kSession + 4)) != 0) {
    const uint32_t accepted = guest::LoadU32(kAcceptedSocket);
    if (accepted != kInvalidSocket) {
      CallAt(kCloseSocket, frame, r13, 0x82148A18, {accepted});
      guest::StoreU32(kAcceptedSocket, kInvalidSocket);
    }
    const uint32_t tcp = guest::LoadU32(kTcpSocket);
    if (tcp != kInvalidSocket) {
      CallAt(kCloseSocket, frame, r13, 0x82148A34, {tcp});
      guest::StoreU32(kTcpSocket, kInvalidSocket);
    }
  } else {
    const uint32_t tcp = guest::LoadU32(kTcpSocket);
    if (tcp != kInvalidSocket) {
      CallAt(kCloseSocket, frame, r13, 0x82148A50, {tcp});
      guest::StoreU32(kTcpSocket, kInvalidSocket);
    }
  }
  guest::StoreU32(kTcpConnected, 0);
}

// sub_82148A80: the TCP socket made again (the old one closed, not
// cleared): socket(AF_INET, SOCK_STREAM, IPPROTO_TCP), bound to port 1006
// on any address, then non-blocking (FIONBIO); returns ioctlsocket's
// answer.
uint32_t Network::OpenTcpSocket(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 128);
  const uint32_t old = guest::LoadU32(kTcpSocket);
  if (old != kInvalidSocket) {
    CallAt(kCloseSocket, frame, r13, 0x82148AA4, {old});
  }
  guest::StoreU32(kTcpConnected, 0);
  const uint32_t tcp = uint32_t(CallAt(kSocket, frame, r13, 0x82148AC0, {2, 1, 6}).r3);
  guest::StoreU32(kTcpSocket, tcp);
  // The sockaddr_in at +96: AF_INET, INADDR_ANY, port 1006.
  const uint32_t address = frame + 96;
  guest::StoreU16(address + 0, 2);
  guest::StoreU32(address + 4, 0);
  guest::StoreU16(address + 2, 1006);
  CallAt(kBind, frame, r13, 0x82148AE8, {tcp, address, 16});
  guest::StoreU32(frame + 80, 1);
  return uint32_t(CallAt(kIoctlSocket, frame, r13, 0x82148B04,
                         {guest::LoadU32(kTcpSocket), 0x8004667Eu, frame + 80})
                      .r3);
}

// sub_82148B18: connect()s the TCP socket to `address` (an IN_ADDR), port
// 1006; returns connect's answer.
uint32_t Network::ConnectTcp(uint32_t sp, uint64_t r13, uint32_t address) {
  const uint32_t frame = Frame(sp, 112);
  const uint32_t sockaddr = frame + 80;
  guest::StoreU32(sockaddr + 4, address);
  const uint32_t tcp = guest::LoadU32(kTcpSocket);
  guest::StoreU16(sockaddr + 2, 1006);
  guest::StoreU16(sockaddr + 0, 2);
  return uint32_t(CallAt(kConnect, frame, r13, 0x82148B50, {tcp, sockaddr, 16}).r3);
}

// ============================================================================
// The session
// ============================================================================

// sub_82148B60: the host's session properties (XUserSetPropertyEx, through
// sub_82295018) and contexts (XUserSetContextEx): 0x2000000D when ranked,
// then nine properties, then the 0x800B, game mode (2) and game type
// (0x800A) contexts.
void Network::SetSessionProperties(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 112);
  const auto user = [] { return guest::LoadU32(kSession + 84); };
  const auto set_property = [&](uint32_t id, uint32_t bytes, uint32_t value, uint32_t lr) {
    CallAt(kXUserSetProperty, frame, r13, lr, {user(), id, bytes, value});
  };
  const uint32_t game_type = guest::LoadU32(kGameType);
  if (game_type == 0) {
    set_property(0x2000000D, 8, kProperty2000000D, 0x82148BA8);
  }
  set_property(0x10000007, 4, kProperty10000007, 0x82148BC4);
  set_property(0x1000000A, 4, kProperty1000000A, 0x82148BE0);
  set_property(0x10000002, 4, kProperty10000002, 0x82148BFC);
  set_property(0x20000008, 8, kProperty20000008, 0x82148C18);
  set_property(0x20000005, 8, kProperty20000005, 0x82148C34);
  set_property(0x20000004, 8, kProperty20000004, 0x82148C50);
  set_property(0x20000010, 8, kProperty20000010, 0x82148C6C);
  set_property(0x20000011, 8, kProperty20000011, 0x82148C88);
  set_property(0x20000012, 8, kProperty20000012, 0x82148CA4);
  {
    const uint32_t u = user();
    CallAt(kXUserSetContextEx, frame, r13, 0x82148CBC, {u, 0x800B, guest::LoadU32(kContext800B)});
  }
  {
    const uint32_t u = user();
    CallAt(kXUserSetContextEx, frame, r13, 0x82148CD0, {u, 2, guest::LoadU32(kGameMode)});
  }
  {
    const uint32_t value = guest::LoadU32(kGameType);
    CallAt(kXUserSetContextEx, frame, r13, 0x82148CE4, {user(), 0x800A, value});
  }
}

// sub_82148D00: the session search: the procedure (0 when not ranked,
// else by the search kind: 0 and 3 give 3, 1 gives 1, 2 gives 2, others
// 0), the overlapped cleared, XSessionSearchEx asked the results' size (10
// results), the buffer made (operator new[], kept at 0x826C6AB0), then the
// search with its properties (0x1000000A and 0x10000007 when set, 0x2000000E
// and 0x2000000F by the search kind when not ranked) and contexts (game
// type, 0x800B, the game mode unless 6). Returns the search's answer.
uint32_t Network::SearchSessions(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 192);
  const uint32_t size = frame + 112;  // pcbResultsBuffer
  guest::StoreU32(size, 0);
  uint32_t procedure;
  if (guest::LoadU32(kGameType) != 0) {
    procedure = 0;
  } else {
    const uint32_t kind = guest::LoadU32(kSearchKind);
    if (kind == 0 || kind == 3) {
      procedure = 3;
    } else if (kind == 1) {
      procedure = 1;
    } else if (kind == 2) {
      procedure = 2;
    } else {
      procedure = guest::LoadU32(size);  // the 0 just stored
    }
  }
  CallAt(kMemset, frame, r13, 0x82148D84, {kOverlapped, 0, 28});
  // The size query: no properties, contexts or buffer. The arguments past
  // r10 in the frame: +84 the size's address, +92 the buffer, +100 the
  // overlapped.
  guest::StoreU32(frame + 92, 0);
  guest::StoreU32(frame + 100, kOverlapped);
  guest::StoreU32(frame + 84, size);
  CallAt(kXSessionSearchEx, frame, r13, 0x82148DC0,
         {procedure, guest::LoadU32(kSession + 84), 10, 1, 0, 0, 0, 0});
  const uint32_t results = uint32_t(
      CallAt(kOperatorNewArray, frame, r13, 0x82148DC8, {guest::LoadU32(size)}).r3);
  guest::StoreU32(kSearchResults, results);
  // The properties (24 bytes each: +0 the id, +8 the type byte, +16 the
  // value).
  const auto property = [](uint32_t index) { return kSearchProperties + index * 24; };
  uint32_t count = 0;
  const uint32_t property_a = guest::LoadU32(kProperty1000000A);
  if (property_a != 0) {
    guest::StoreU32(property(0) + 0, 0x1000000A);
    guest::StoreU32(property(0) + 16, property_a);
    guest::StoreU8(property(0) + 8, 1);
    count = 1;
  }
  const uint32_t property_7 = guest::LoadU32(kProperty10000007);
  if (property_7 != 2) {
    const uint32_t at = property(count & 0xFFFF);
    guest::StoreU32(at + 0, 0x10000007);
    count = ((count & 0xFFFF) + 1) & 0xFFFF;
    guest::StoreU32(at + 16, property_7);
    guest::StoreU8(at + 8, 1);
  }
  const uint32_t game_type = guest::LoadU32(kGameType);
  if (game_type == 0) {
    const uint32_t kind = guest::LoadU32(kSearchKind);
    if (int32_t(kind) == 1) {
      uint32_t at = property(count & 0xFFFF);
      const uint32_t next = (count & 0xFFFF) + 1;
      const uint64_t value_f = guest::LoadU64(kSearchValue2000000F);
      guest::StoreU32(at + 0, 0x2000000F);
      guest::StoreU64(at + 16, value_f);
      guest::StoreU8(at + 8, 2);
      const uint32_t second = next & 0xFFFF;
      at = property(second);
      const uint64_t value_e = guest::LoadU64(kSearchValue2000000E);
      guest::StoreU32(at + 0, 0x2000000E);
      guest::StoreU64(at + 16, value_e);
      guest::StoreU8(at + 8, 2);
      count = (second + 1) & 0xFFFF;
    } else if (kind - 2 <= 1) {
      const uint32_t index = count & 0xFFFF;
      const uint32_t at = property(index);
      const uint64_t value = guest::LoadU64(kProperty2000000D);
      guest::StoreU32(at + 0, 0x2000000E);
      guest::StoreU64(at + 16, value);
      guest::StoreU8(at + 8, 2);
      count = (index + 1) & 0xFFFF;
    }
  }
  // The contexts (8 bytes each).
  uint32_t contexts = 2;
  guest::StoreU32(kSearchContexts + 0, 0x800A);
  guest::StoreU32(kSearchContexts + 4, game_type);
  guest::StoreU32(kSearchContexts + 8, 0x800B);
  guest::StoreU32(kSearchContexts + 12, guest::LoadU32(kContext800B));
  const uint32_t game_mode = guest::LoadU32(kGameMode);
  if (game_mode != 6) {
    guest::StoreU32(kSearchContexts + 16, 2);
    contexts = 3;
    guest::StoreU32(kSearchContexts + 20, game_mode);
  }
  guest::StoreU32(frame + 92, results);
  const uint32_t user = guest::LoadU32(kSession + 84);
  guest::StoreU32(frame + 100, kOverlapped);
  guest::StoreU32(frame + 84, size);
  return uint32_t(CallAt(kXSessionSearchEx, frame, r13, 0x82148F74,
                         {procedure, user, 10, 1, count, contexts, kSearchProperties,
                          kSearchContexts})
                      .r3);
}

// sub_82148F80: XShowFriendsUI (a tail call: every register passed on).
uint32_t Network::ShowFriendsUI(const lifted::Args& args) {
  return uint32_t(lifted::Call(kXShowFriendsUI, args).r3);
}

// sub_82148FD8: joins a session: `info` (probably the session info picked
// from the search) kept at the user table's +292, not hosting, the game
// type and 0x800B contexts set, the session's flags (46, or 62 when
// ranked), then the session's step 1 (sub_8214ED30). Returns its answer.
uint32_t Network::Join(uint32_t sp, uint64_t r13, uint32_t info) {
  const uint32_t frame = Frame(sp, 112);
  const uint32_t user = guest::LoadU32(kSession + 84);
  const uint32_t game_type = guest::LoadU32(kGameType);
  guest::StoreU32(kUserTable + 292, info);
  guest::StoreU32(kSession + 4, 0);
  CallAt(kXUserSetContextEx, frame, r13, 0x82149024, {user, 0x800A, game_type});
  CallAt(kXUserSetContextEx, frame, r13, 0x8214903C,
         {guest::LoadU32(kSession + 84), 0x800B, guest::LoadU32(kContext800B)});
  guest::StoreU32(kSession + 80, 46);
  if (guest::LoadU32(kGameType) == 0) {
    guest::StoreU32(kSession + 80, 62);
  }
  return uint32_t(CallAt(kSessionStep, frame, r13, 0x82149068, {kSession, 1, 0}).r3);
}

// ============================================================================
// The profile and the stats
// ============================================================================

// sub_82149178: reads `user`'s profile settings: the overlapped cleared,
// the last results and the 26 settings' buffers freed (operator delete[]),
// XUserReadProfileSettings asked the results' size, the results made (a
// blob since E5, at 0x826C6AD0) and cleared, the settings' buffers made
// again (512 bytes holding 256 for the first 23, 1,000 cleared for the
// last three), then the read itself (overlapped). Returns its answer.
uint32_t Network::ReadProfile(uint32_t sp, uint64_t r13, uint32_t user) {
  const uint32_t frame = Frame(sp, 160);
  CallAt(kMemset, frame, r13, 0x821491A0, {kOverlapped, 0, 28});
  const uint32_t old_results = guest::LoadU32(kProfileResults);
  if (old_results != 0) {
    CallAt(kOperatorDeleteArray, frame, r13, 0x821491BC, {old_results});
    uint32_t buffer = kProfileSettings + 36;
    for (uint32_t i = 0; i < 26; i++) {
      CallAt(kOperatorDeleteArray, frame, r13, 0x821491D4, {guest::LoadU32(buffer)});
      buffer += 40;
    }
  }
  guest::StoreU32(kProfileResultsSize, 0);
  CallAt(kXUserReadProfileSettings, frame, r13, 0x8214921C,
         {0, 0, 26, kProfileSettingIds, kProfileResultsSize, 0, 0});
  const uint32_t results = memory::NewBlob(guest::LoadU32(kProfileResultsSize), "SysProfileResults");
  const uint32_t results_size = guest::LoadU32(kProfileResultsSize);
  guest::StoreU32(kProfileResults, results);
  CallAt(kMemset, frame, r13, 0x82149234, {results, 0, results_size});
  uint32_t setting = kProfileSettings + 32;
  for (uint32_t i = 0; i < 26; i++) {
    if (i < 23) {
      const uint32_t buffer =
          uint32_t(CallAt(kOperatorNewArray, frame, r13, 0x82149274, {512}).r3);
      guest::StoreU32(setting + 4, buffer);
      guest::StoreU32(setting + 0, 256);
    } else {
      const uint32_t buffer =
          uint32_t(CallAt(kOperatorNewArray, frame, r13, 0x82149250, {1000}).r3);
      guest::StoreU32(setting + 4, buffer);
      guest::StoreU32(setting + 0, 1000);
      CallAt(kMemset, frame, r13, 0x82149268, {buffer, 0, 1000});
    }
    setting += 40;
  }
  return uint32_t(CallAt(kXUserReadProfileSettings, frame, r13, 0x821492B0,
                         {0, user, 26, kProfileSettingIds, kProfileResultsSize,
                          guest::LoadU32(kProfileResults), kOverlapped})
                      .r3);
}

// sub_821492B8: reads the stats of a record's players (their XUIDs at
// +144, the count the byte at +12) from view 0xFFFF0000 (columns 63 and
// 64, XUserReadStats through sub_822950C0): asked the size, the buffer
// made (operator new[], at 0x826C6AD4), read; then each player's two
// values (doubles) into +192 and +224, both the defaults from the image
// when both read as the image's "none". Returns the reads' answer.
uint32_t Network::ReadStats(uint32_t sp, uint64_t r13, uint32_t record) {
  const uint32_t frame = Frame(sp, 160);
  const schema::SysLinkRecord rec(record);
  const uint32_t old = guest::LoadU32(kStatsBuffer);
  if (old != 0) {
    CallAt(kOperatorDeleteArray, frame, r13, 0x821492DC, {old});
    guest::StoreU32(kStatsBuffer, 0);
  }
  const uint32_t xuids = frame + 96;
  const uint8_t players = rec.unknown_12();
  if (players != 0) {
    CallAt(kMemcpy7830, frame, r13, 0x82149300, {xuids, record + 144, uint32_t(players) << 3});
  }
  const uint32_t size = frame + 80;
  guest::StoreU32(kStatsSpec + 0, 0xFFFF0000u);
  guest::StoreU32(kStatsSpec + 4, 2);
  guest::StoreU16(kStatsSpec + 8, 63);
  guest::StoreU16(kStatsSpec + 10, 64);
  const uint8_t count = rec.unknown_12();
  guest::StoreU32(size, 0);
  uint32_t result = uint32_t(
      CallAt(kXUserReadStats, frame, r13, 0x82149354, {0, count, xuids, 1, kStatsSpec, size, 0, 0})
          .r3);
  if (result != 122) {  // ERROR_INSUFFICIENT_BUFFER
    return result;
  }
  const uint32_t buffer =
      uint32_t(CallAt(kOperatorNewArray, frame, r13, 0x82149364, {guest::LoadU32(size)}).r3);
  guest::StoreU32(kStatsBuffer, buffer);
  result = uint32_t(CallAt(kXUserReadStats, frame, r13, 0x8214938C,
                           {0, rec.unknown_12(), xuids, 1, kStatsSpec, size, buffer, 0})
                        .r3);
  if (result != 0) {
    return result;
  }
  if (rec.unknown_12() == 0) {
    return result;
  }
  // The results' view (XUSER_STATS_READ_RESULTS' +4): its rows at +12, 48
  // bytes each, each row's columns at +44 (+16 and +40 the two values).
  const uint32_t view = guest::LoadU32(guest::LoadU32(kStatsBuffer) + 4);
  lifted::ScalarFloatMode();
  const double default_second = std::bit_cast<double>(guest::LoadU64(0x82002250));
  const double default_first = std::bit_cast<double>(guest::LoadU64(0x82008648));
  const double none = std::bit_cast<double>(guest::LoadU64(0x82002258));
  uint32_t row = 0;
  uint32_t out = record + 192;
  for (uint32_t i = 0;;) {
    const uint32_t columns = guest::LoadU32(guest::LoadU32(view + 12) + row + 44);
    lifted::ScalarFloatMode();
    const double first = std::bit_cast<double>(guest::LoadU64(columns + 16));
    guest::StoreU64(out, std::bit_cast<uint64_t>(first));
    const bool first_none = first == none;
    const uint32_t columns2 = guest::LoadU32(guest::LoadU32(view + 12) + row + 44);
    const double second = std::bit_cast<double>(guest::LoadU64(columns2 + 40));
    guest::StoreU64(out + 32, std::bit_cast<uint64_t>(second));
    if (first_none && second == none) {
      guest::StoreU64(out, std::bit_cast<uint64_t>(default_first));
      guest::StoreU64(out + 32, std::bit_cast<uint64_t>(default_second));
    }
    i++;
    out += 8;
    row += 48;
    if (i >= rec.unknown_12()) {
      break;
    }
  }
  return result;
}

// sub_82149430: writes a record's stats for its player `index`
// (XSessionWriteStats through sub_825766E0, overlapped): view 0xFFFF0000
// with the game type and 0x800B properties (the player's word at +256 +
// 4 × index, and the XUID's halves xored), and when ranked or for the user
// table a second view, 18, with four more (0x20000005 = 1, 0x20000004 = 1
// when the slot's word is 1, 0x20000008 the slot's value, 0x1000000B the
// player's word at +316); the slot (0x826C6B12) counted on. Returns the
// write's answer.
uint32_t Network::WriteStats(uint32_t sp, uint64_t r13, uint32_t record, uint32_t index) {
  const uint32_t frame = Frame(sp, 144);
  const uint32_t xuid_at = (index + 18) << 3;  // the player's XUID
  const uint32_t word_at = (index + 64) << 2;
  const uint32_t p = kWriteProperties;  // XUSER_PROPERTY: +0 id, +8 type, +16 value
  guest::StoreU32(p + 0, 0x1000800A);
  guest::StoreU32(p + 16, guest::LoadU32(record + word_at));
  guest::StoreU8(p + 8, 1);
  guest::StoreU32(p + 24, 0x1000800B);
  const uint32_t game_type = guest::LoadU32(kGameType);
  const uint64_t xuid = guest::LoadU64(record + xuid_at);
  guest::StoreU8(p + 32, 1);
  const uint32_t views = kWriteViews;  // XSESSION_VIEW_PROPERTIES: +0 view, +4 count, +8 list
  guest::StoreU32(views + 4, 2);
  guest::StoreU32(views + 0, 0xFFFF0000u);
  guest::StoreU32(views + 8, p);
  guest::StoreU32(p + 40, uint32_t(xuid >> 32) ^ uint32_t(xuid));
  uint32_t view_count = 1;
  if (game_type == 0 || record == kUserTable) {
    const uint32_t slot = uint32_t(guest::LoadU8(kWriteSlot)) << 2;
    const uint32_t q = kWriteProperties2;
    const uint32_t wins = guest::LoadU32(kWriteSlotWins + slot);
    guest::StoreU32(q + 0, 0x20000005);
    guest::StoreU64(q + 16, 1);
    guest::StoreU8(q + 8, 2);
    guest::StoreU32(q + 24, 0x20000004);
    guest::StoreU64(q + 40, int32_t(wins) == 1 ? 1 : 0);
    guest::StoreU8(q + 32, 2);
    const uint32_t value = guest::LoadU32(kWriteSlotValues + slot);
    guest::StoreU32(q + 48, 0x20000008);
    guest::StoreU64(q + 64, value);
    guest::StoreU8(q + 56, 2);
    guest::StoreU32(q + 72, 0x1000000B);
    guest::StoreU32(q + 88, guest::LoadU32(record + ((index + 79) << 2)));
    guest::StoreU8(q + 80, 1);
    guest::StoreU32(views + 16, 4);
    guest::StoreU32(views + 12, 18);
    guest::StoreU32(views + 20, q);
    view_count = 2;
  }
  CallAt(kMemset, frame, r13, 0x821495B8, {kOverlapped, 0, 28});
  const uint32_t result =
      uint32_t(CallAt(kXSessionWriteStats, frame, r13, 0x821495D4,
                      {guest::LoadU32(kSession), guest::LoadU64(record + xuid_at), view_count,
                       views, kOverlapped})
                   .r3);
  guest::StoreU8(kWriteSlot, uint8_t(guest::LoadU8(kWriteSlot) + 1));
  return result;
}

// sub_821495E8: starts a stats enumeration of view 18 (columns 63, 64 and
// 62, or 1, 2 and 3; 100 rows): around the XUIDs at `xuids` when it isn't
// 0 (sub_822951A8), else around rank `rank` (sub_82295208, probably); the
// buffer made (operator new[], at 0x826C6AD4), then XEnumerate
// (overlapped); 0x826C6AE4 = 1. Returns XEnumerate's answer.
uint32_t Network::EnumerateStats(uint32_t sp, uint64_t r13, uint32_t xuids, uint32_t rank) {
  const uint32_t frame = Frame(sp, 128);
  const uint32_t old = guest::LoadU32(kStatsBuffer);
  if (old != 0) {
    CallAt(kOperatorDeleteArray, frame, r13, 0x82149610, {old});
    guest::StoreU32(kStatsBuffer, 0);
  }
  const uint32_t kind = guest::LoadU32(kStatsColumnsKind);
  guest::StoreU32(kStatsSpec + 0, 18);
  guest::StoreU32(kStatsSpec + 4, 3);
  uint16_t third;
  if (int32_t(kind) != 0) {
    guest::StoreU16(kStatsSpec + 8, 63);
    guest::StoreU16(kStatsSpec + 10, 64);
    third = 62;
  } else {
    guest::StoreU16(kStatsSpec + 8, 1);
    guest::StoreU16(kStatsSpec + 10, 2);
    third = 3;
  }
  guest::StoreU16(kStatsSpec + 12, third);
  const uint32_t size = frame + 80;
  const uint32_t handle = frame + 84;
  if (int32_t(xuids) != 0) {
    CallAt(kCreateStatsEnumeratorA, frame, r13, 0x82149694,
           {0, xuids, 100, 1, kStatsSpec, size, handle});
  } else {
    CallAt(kCreateStatsEnumeratorB, frame, r13, 0x821496A0,
           {0, rank, 100, 1, kStatsSpec, size, handle});
  }
  const uint32_t buffer =
      uint32_t(CallAt(kOperatorNewArray, frame, r13, 0x821496A8, {guest::LoadU32(size)}).r3);
  guest::StoreU32(kStatsBuffer, buffer);
  CallAt(kMemset, frame, r13, 0x821496C8, {kOverlapped, 0, 28});
  const uint32_t result =
      uint32_t(CallAt(kXEnumerate, frame, r13, 0x821496E0,
                      {guest::LoadU32(handle), buffer, guest::LoadU32(size), 0, kOverlapped})
                   .r3);
  guest::StoreU32(kStatsEnumerating, 1);
  return result;
}

// ============================================================================
// The peers
// ============================================================================

// sub_82149DC0: a peer at `address` (an IN_ADDR) dropped. A guest only
// notes the drop message in the session (+88). The host forgets the
// accepted socket (INVALID_SOCKET, not closed), finds the peer's XUID (the
// last record at the address), and when it has one sends type 2 (the
// XUID at +83) by UDP to every other peer, then to the broadcast address.
void Network::DropPeer(uint32_t sp, uint64_t r13, uint32_t address) {
  const uint32_t frame = Frame(sp, kPacketBytes);
  if (int32_t(guest::LoadU32(kSession + 4)) == 0) {
    guest::StoreU32(kSession + 88, kDropMessage);
    return;
  }
  guest::StoreU32(kAcceptedSocket, kInvalidSocket);
  uint32_t first = PeersFirst();
  uint32_t last = PeersLast();
  uint64_t dropped = 0;
  Check(first <= last);
  for (uint32_t record = first;;) {
    Check(first <= last);
    if (last == record) {
      break;
    }
    Check(record < last);
    if (PeerAddress(record) == address) {
      Check(record < last);
      dropped = PeerId(record);
    }
    Check(record < last);
    record += kRecordBytes;
  }
  if (dropped == 0) {
    return;
  }
  const uint32_t packet = frame + 80;
  guest::StoreU8(packet + 10, uint8_t(dropped));
  guest::StoreU8(packet + 2, 2);
  guest::StoreU8(packet + 3, uint8_t(dropped >> 56));
  guest::StoreU32(packet + 4, uint32_t(dropped >> 24));
  guest::StoreU16(packet + 8, uint16_t(dropped >> 8));
  guest::StoreU8(packet + 11, 0);
  Check(first <= last);
  for (uint32_t record = first;;) {
    Check(first <= last);
    if (last == record) {
      break;
    }
    Check(record < last);
    if (PeerAddress(record) != address) {
      Check(record < last);
      CallAt(kSendUdp, frame, r13, 0x82149F78, {packet, PeerAddress(record)});
      last = PeersLast();
      first = PeersFirst();
    }
    Check(record < last);
    record += kRecordBytes;
  }
  CallAt(kSendUdp, frame, r13, 0x82149FA4, {packet, guest::LoadU32(kBroadcastAddress)});
}

// sub_82149FC0: the peers not among the session's members dropped: every
// record's ready flag (+296) cleared, set again for each record whose XUID
// is a member's (the session's +136 list), then DropPeer for each record
// still clear.
void Network::DropPeersNotInSession(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 112);
  uint32_t first = PeersFirst();
  uint32_t last = PeersLast();
  Check(first <= last);
  for (uint32_t record = first;;) {
    Check(first <= last);
    if (last == record) {
      break;
    }
    Check(record < last);
    guest::StoreU32(record + kPeerReady, 0);
    last = PeersLast();
    Check(record < last);
    first = PeersFirst();
    record += kRecordBytes;
  }
  uint32_t members = guest::LoadU32(kSession + 136);
  if (guest::LoadU32(members + 0) > 0) {
    uint32_t member = 0;
    uint32_t member_at = 0;
    do {
      Check(first <= last);
      for (uint32_t record = first;;) {
        Check(first <= last);
        if (last == record) {
          break;
        }
        Check(record < last);
        const uint64_t id = PeerId(record);
        if (id == guest::LoadU64(guest::LoadU32(members + 4) + member_at)) {
          Check(record < last);
          guest::StoreU32(record + kPeerReady, 1);
          last = PeersLast();
          first = PeersFirst();
          members = guest::LoadU32(kSession + 136);
        }
        Check(record < last);
        record += kRecordBytes;
      }
      member++;
      member_at += 24;
    } while (member < guest::LoadU32(members + 0));
  }
  Check(first <= last);
  for (uint32_t record = first;;) {
    Check(first <= last);
    if (last == record) {
      break;
    }
    Check(record < last);
    if (int32_t(guest::LoadU32(record + kPeerReady)) == 0) {
      Check(record < last);
      DropPeer(frame, r13, PeerAddress(record));
      last = PeersLast();
      first = PeersFirst();
    }
    Check(record < last);
    record += kRecordBytes;
  }
}

// sub_8214A198: the session's slot counts: all the players (the host's
// count and one more for a guest, one for the host; then every peer's)
// and the joined ones (the host's count for a guest, one for the host;
// then each joined peer's, capped at the session's +124 slots): +132 the
// joined, +128 the others.
void Network::CountSlots() {
  uint32_t total = 1;
  uint32_t joined;
  if (int32_t(guest::LoadU32(kSession + 4)) == 0) {
    joined = PeerPlayers(kLocalRecord);
    total = joined + 1;
  } else {
    joined = 1;
  }
  const uint32_t first = PeersFirst();
  const uint32_t last = PeersLast();
  Check(first <= last);
  for (uint32_t record = first;;) {
    Check(first <= last);
    if (last == record) {
      break;
    }
    Check(record < last);
    const uint32_t players = PeerPlayers(record);
    Check(record < last);
    total += players;
    if (int32_t(guest::LoadU32(record + kPeerJoined)) != 0) {
      Check(record < last);
      joined += players;
    }
    Check(record < last);
    record += kRecordBytes;
  }
  const uint32_t slots = guest::LoadU32(kSession + 124);
  if (joined > slots) {
    joined = slots;
  }
  guest::StoreU32(kSession + 132, joined);
  guest::StoreU32(kSession + 128, total - joined);
}

// sub_8214A280: a keepalive heard from `address`: the tick count noted
// (+272) in the host's record for a guest (when it's the host's address),
// in each peer's at the address for the host. Returns the last tick count
// read, else r3 as given (the original leaves it so).
uint32_t Network::NoteKeepalive(uint32_t sp, uint64_t r13, uint32_t r3, uint32_t address) {
  const uint32_t frame = Frame(sp, 112);
  uint32_t result = r3;
  if (int32_t(guest::LoadU32(kSession + 4)) == 0) {
    if (address == PeerAddress(kLocalRecord)) {
      result = uint32_t(CallAt(kGetTickCount, frame, r13, 0x8214A2EC, {}).r3);
      guest::StoreU32(kLocalRecord + kPeerHeard, result);
    }
    return result;
  }
  uint32_t first = PeersFirst();
  uint32_t last = PeersLast();
  Check(first <= last);
  for (uint32_t record = first;;) {
    Check(first <= last);
    if (last == record) {
      break;
    }
    Check(record < last);
    if (PeerAddress(record) == address) {
      result = uint32_t(CallAt(kGetTickCount, frame, r13, 0x8214A390, {}).r3);
      guest::StoreU32(record + kPeerHeard, result);
      last = PeersLast();
      first = PeersFirst();
    }
    Check(record < last);
    record += kRecordBytes;
  }
  return result;
}

// sub_8214A3B0: a voice message (type 10): from the host for a guest, or
// the first peer with the sender's XUID (+3), its voice data (+11, the
// byte count at +1275) handed to the voice engine's incoming chat data
// (sub_8214FC40, a tail call). Returns its answer, else the packet.
uint32_t Network::OnVoice(uint32_t sp, uint64_t r13, uint32_t packet, uint32_t lr) {
  const schema::SysLinkPacket p(packet);
  uint32_t sender = 0;
  if (int32_t(guest::LoadU32(kSession + 4)) == 0 && p.sender_id() == PeerId(kLocalRecord)) {
    sender = kLocalRecord;
  } else {
    const uint32_t first = PeersFirst();
    const uint32_t last = PeersLast();
    Check(first <= last);
    for (uint32_t record = first;;) {
      Check(first <= last);
      if (last == record) {
        return packet;
      }
      Check(record < last);
      if (PeerId(record) == p.sender_id()) {
        Check(record < last);
        if (record == 0) {
          return packet;
        }
        sender = record;
        break;
      }
      Check(record < last);
      record += kRecordBytes;
    }
  }
  const uint16_t bytes = p.unknown_1275();
  return uint32_t(CallAt(kVoiceIncoming, sp, r13, lr, {kManager, packet + 11, bytes, sender}).r3);
}

// sub_8214A488: the race state message (type 12) in the race (session
// state 4103): its 72 bytes after the header copied into the frame; when
// it's from the local player, the user table's player or a peer (by
// XUID), its values into the race's globals: the floats +60 to +68 into
// 0x826C61A4, +44 to +56 into 0x826C62B4, the words +40 into 0x826C659C and
// +16 into 0x826C609C, and +20's 20 bytes (the pad inputs, probably) into
// 0x826C62CC. Returns the last memcpy's answer, else r3 as given.
uint32_t Network::OnRaceState(uint32_t sp, uint64_t r13, uint32_t r3) {
  const uint32_t frame = Frame(sp, 176);
  if (int32_t(guest::LoadU32(kSessionState)) != 4103) {
    return r3;
  }
  const uint32_t body = frame + 96;
  uint32_t result = uint32_t(CallAt(kMemcpy, frame, r13, 0x8214A4B4, {body, r3 + 3, 72}).r3);
  const uint64_t sender = guest::LoadU64(body + 0);
  if (sender != PeerId(kLocalRecord) && sender != PeerId(kUserTable)) {
    uint32_t found = 0;
    const uint32_t first = PeersFirst();
    const uint32_t last = PeersLast();
    Check(first <= last);
    for (uint32_t record = first;;) {
      Check(first <= last);
      if (last == record) {
        break;
      }
      Check(record < last);
      if (PeerId(record) == sender) {
        found = record;
      }
      Check(record < last);
      record += kRecordBytes;
    }
    if (found == 0) {
      return result;
    }
  }
  const uint32_t position = 0x826C61A4;
  const uint32_t orientation = 0x826C62B4;
  const auto copy_float = [](uint32_t to, uint32_t from) {
    guest::StoreFloat(to, float(double(guest::LoadFloat(from))));
  };
  lifted::ScalarFloatMode();  // as the original, before its float loads
  copy_float(position + 0, body + 60);
  copy_float(position + 4, body + 64);
  copy_float(position + 8, body + 68);
  copy_float(orientation + 0, body + 44);
  guest::StoreU32(0x826C659C, guest::LoadU32(body + 40));
  copy_float(orientation + 4, body + 48);
  copy_float(orientation + 8, body + 52);
  copy_float(orientation + 12, body + 56);
  guest::StoreU32(0x826C609C, guest::LoadU32(body + 16));
  result = uint32_t(CallAt(kMemcpy, frame, r13, 0x8214A604, {0x826C62CC, body + 20, 20}).r3);
  return result;
}

// sub_8214A618: a peer at `address` is ready (type 5's answer, probably):
// its ready flag (+296) set; when every peer is ready the session's step 4
// (sub_8214ED30) and the session state 4100. Returns the step's answer,
// else 0 or 1 (all ready).
uint32_t Network::OnPeerReady(uint32_t sp, uint64_t r13, uint32_t address) {
  const uint32_t frame = Frame(sp, 96);
  uint32_t ready = 1;
  uint32_t first = PeersFirst();
  uint32_t last = PeersLast();
  Check(first <= last);
  for (uint32_t record = first;;) {
    Check(first <= last);
    if (last == record) {
      break;
    }
    Check(record < last);
    if (PeerAddress(record) == address) {
      guest::StoreU32(record + kPeerReady, 1);
      last = PeersLast();
      first = PeersFirst();
    }
    if (int32_t(guest::LoadU32(record + kPeerReady)) == 0) {
      ready = 0;
    }
    Check(record < last);
    record += kRecordBytes;
  }
  if ((ready & 0xFF) == 0) {
    return ready;
  }
  const uint32_t result =
      uint32_t(CallAt(kSessionStep, frame, r13, 0x8214A704, {kSession, 4, 0}).r3);
  guest::StoreU32(kSessionState, 4100);
  return result;
}

// sub_8214A728: the stats writes' machine, a step a call (nothing while
// the overlapped is pending): state 0 writes the user table's (the
// signed-in slot's player) and, when hosting, goes on to the peers; 1
// writes the local record's player 0 and goes on to the peers; 2 writes
// each peer's player 0 in turn (the iterator at 0x826C7498), 3 when done.
// Returns 0 in state 3, else 1.
uint32_t Network::WriteStatsStep(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 128);
  if (guest::LoadU32(kOverlapped) == 997) {
    return 1;
  }
  const uint32_t state = guest::LoadU32(kWriteState);
  if (int32_t(state) == 3) {
    return 0;
  }
  // Starts the peers' writes: state 2, the iterator at the first peer.
  const auto start_peers = [&] {
    guest::StoreU32(kWriteState, 2);
    const uint32_t first = PeersFirst();
    const uint32_t last = PeersLast();
    Check(first <= last);
    guest::StoreU32(frame + 84, first);
    guest::StoreU32(frame + 80, kPeers);
    guest::StoreU64(kWriteIterator, guest::LoadU64(frame + 80));
  };
  if (state == 0) {
    const uint32_t slot = uint32_t(CallAt(kSignedInSlot, frame, r13, 0x8214A86C, {0}).r3);
    WriteStats(frame, r13, kUserTable, slot);
    if (int32_t(guest::LoadU32(kSession + 4)) == 0) {
      guest::StoreU32(kWriteState, 1);
      return 1;
    }
    start_peers();
    return 1;
  }
  if (state == 1) {
    WriteStats(frame, r13, kLocalRecord, 0);
    start_peers();
    return 1;
  }
  if (state >= 3) {
    return 1;
  }
  // State 2: the iterator's peer.
  const uint32_t first = PeersFirst();
  const uint32_t last = PeersLast();
  Check(first <= last);
  const uint32_t container = guest::LoadU32(kWriteIterator + 0);
  if (container == 0 || container != kPeers) {
    lifted::Trap(22);
  }
  const uint32_t record = guest::LoadU32(kWriteIterator + 4);
  if (last != record) {
    Check(container != 0);
    Check(record < guest::LoadU32(container + 8));
    WriteStats(frame, r13, record, 0);
    const uint32_t vector = guest::LoadU32(kWriteIterator + 0);
    Check(vector != 0);
    const uint32_t vector_last = guest::LoadU32(vector + 8);
    uint32_t next = guest::LoadU32(kWriteIterator + 4);
    Check(next < vector_last);
    next += kRecordBytes;
    const uint32_t peers_first = PeersFirst();
    const uint32_t peers_last = PeersLast();
    guest::StoreU32(kWriteIterator + 4, next);
    Check(peers_first <= peers_last);
    Check(vector == kPeers);
    if (peers_last != next) {
      return 1;
    }
  }
  guest::StoreU32(kWriteState, 3);
  return 1;
}

// ============================================================================
// The messages
// ============================================================================

// sub_8214AC68: type 11, the network manager's data (sub_8214FDF8 fills
// it from +83), sent by UDP to the host for a guest, to every peer for the
// host.
void Network::SendManagerData(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, kPacketBytes);
  const uint32_t packet = frame + 80;
  guest::StoreU8(packet + 2, 11);
  CallAt(kManagerFill, frame, r13, 0x8214AC94, {kManager, packet + 3});
  if (int32_t(guest::LoadU32(kSession + 4)) == 0) {
    CallAt(kSendUdp, frame, r13, 0x8214ACBC, {packet, PeerAddress(kLocalRecord)});
    return;
  }
  uint32_t first = PeersFirst();
  uint32_t last = PeersLast();
  Check(first <= last);
  for (uint32_t record = first;;) {
    Check(first <= last);
    if (last == record) {
      return;
    }
    Check(record < last);
    CallAt(kSendUdp, frame, r13, 0x8214AD30, {packet, PeerAddress(record)});
    last = PeersLast();
    Check(record < last);
    first = PeersFirst();
    record += kRecordBytes;
  }
}

// sub_8214AD50: type 8, the keepalive, sent by UDP to a peer's record;
// the peer dropped (DropPeer) when unheard for over 20 s. Returns E_FAIL
// when dropped, else 0.
uint32_t Network::KeepPeerAlive(uint32_t sp, uint64_t r13, uint32_t record) {
  const uint32_t frame = Frame(sp, 1376);
  const uint32_t packet = frame + 80;
  guest::StoreU8(packet + 2, 8);
  CallAt(kSendUdp, frame, r13, 0x8214AD78, {packet, PeerAddress(record)});
  const uint32_t now = uint32_t(CallAt(kGetTickCount, frame, r13, 0x8214AD7C, {}).r3);
  if (now - guest::LoadU32(record + kPeerHeard) > 20000) {
    DropPeer(frame, r13, PeerAddress(record));
    return kEFail;
  }
  return 0;
}

// sub_8214ADC0: the keepalives, once a second (0x826C72F0 the last
// round's tick count): to the host's record for a guest, to each peer for
// the host (stopping at the first dropped).
void Network::SendKeepalives(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 112);
  const uint32_t now = uint32_t(CallAt(kGetTickCount, frame, r13, 0x8214ADD8, {}).r3);
  if (now - guest::LoadU32(kKeepaliveTick) < 1000) {
    return;
  }
  guest::StoreU32(kKeepaliveTick, now);
  if (int32_t(guest::LoadU32(kSession + 4)) == 0) {
    KeepPeerAlive(frame, r13, kLocalRecord);
    return;
  }
  uint32_t first = PeersFirst();
  uint32_t last = PeersLast();
  Check(first <= last);
  for (uint32_t record = first;;) {
    Check(first <= last);
    if (last == record) {
      return;
    }
    Check(record < last);
    if (int32_t(KeepPeerAlive(frame, r13, record)) < 0) {
      return;
    }
    last = PeersLast();
    Check(record < last);
    first = PeersFirst();
    record += kRecordBytes;
  }
}

// sub_8214AEA8: type 10, the local player's voice (the user table's XUID
// at +83, the voice engine's outgoing data from +91 through sub_8214FB68,
// its byte count at +1275), sent by UDP to the host for a guest, then to
// every peer.
void Network::SendVoice(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, kPacketBytes);
  const uint32_t packet = frame + 80;
  guest::StoreU8(packet + 2, 10);
  StoreUnalignedId(packet + 3, PeerId(kUserTable));
  guest::StoreU8(packet + 1276, 0);
  guest::StoreU8(packet + 1275, 0);
  const uint32_t length = Packet::SetLength(packet);
  const uint32_t bytes = uint32_t(CallAt(kVoiceOutgoing, frame, r13, 0x8214AF20,
                                         {kManager, packet + 91, (1264 - (length & 0xFFFF)) & 0xFFFF})
                                      .r3);
  guest::StoreU8(packet + 1276, uint8_t(bytes));
  guest::StoreU8(packet + 1275, uint8_t(bytes >> 8));
  if (int32_t(guest::LoadU32(kSession + 4)) == 0) {
    CallAt(kSendUdp, frame, r13, 0x8214AF54, {packet, PeerAddress(kLocalRecord)});
  }
  uint32_t first = PeersFirst();
  uint32_t last = PeersLast();
  Check(first <= last);
  for (uint32_t record = first;;) {
    Check(first <= last);
    if (last == record) {
      return;
    }
    Check(record < last);
    CallAt(kSendUdp, frame, r13, 0x8214AFB0, {packet, PeerAddress(record)});
    last = PeersLast();
    Check(record < last);
    first = PeersFirst();
    record += kRecordBytes;
  }
}

// sub_8214AFE8: type 4 sent by TCP to every peer, then to the broadcast
// address.
void Network::SendType4(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, kPacketBytes);
  const uint32_t packet = frame + 80;
  guest::StoreU8(packet + 2, 4);
  uint32_t first = PeersFirst();
  uint32_t last = PeersLast();
  Check(first <= last);
  for (uint32_t record = first;;) {
    Check(first <= last);
    if (last == record) {
      break;
    }
    Check(record < last);
    CallAt(kSendTcp, frame, r13, 0x8214B060, {packet, PeerAddress(record)});
    last = PeersLast();
    Check(record < last);
    first = PeersFirst();
    record += kRecordBytes;
  }
  CallAt(kSendTcp, frame, r13, 0x8214B08C, {packet, guest::LoadU32(kBroadcastAddress)});
}

// sub_8214B0A8: type 5 (probably "ready?"): its tick count noted, the
// session state 4099, every peer's ready flag cleared and the message
// sent by UDP to each.
void Network::SendType5(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, kPacketBytes);
  const uint32_t now = uint32_t(CallAt(kGetTickCount, frame, r13, 0x8214B0C0, {}).r3);
  guest::StoreU32(kType5Tick, now);
  guest::StoreU32(kSessionState, 4099);
  const uint32_t packet = frame + 80;
  guest::StoreU8(packet + 2, 5);
  uint32_t first = PeersFirst();
  uint32_t last = PeersLast();
  Check(first <= last);
  for (uint32_t record = first;;) {
    Check(first <= last);
    if (last == record) {
      return;
    }
    Check(record < last);
    guest::StoreU32(record + kPeerReady, 0);
    Check(record < PeersLast());
    CallAt(kSendUdp, frame, r13, 0x8214B150, {packet, PeerAddress(record)});
    last = PeersLast();
    Check(record < last);
    first = PeersFirst();
    record += kRecordBytes;
  }
}

// sub_8214B260: a player added to the session: their stats read when
// ranked, the Live session joined (sub_8214E850 for the user table's
// player, sub_8214E908 for another record), then type 11 sent.
void Network::AddPlayer(uint32_t sp, uint64_t r13, uint32_t record) {
  const uint32_t frame = Frame(sp, 96);
  if (guest::LoadU32(kGameType) == 0) {
    ReadStats(frame, r13, record);
  }
  if (record == kUserTable) {
    CallAt(kSessionJoinLocal, frame, r13, 0x8214B2A8, {kSession, record});
  } else {
    CallAt(kSessionJoinRemote, frame, r13, 0x8214B2B0, {kSession, record});
  }
  SendManagerData(frame, r13);
}

}  // namespace network

// ============================================================================
// The entries (the dispatch table's, by address)
// ============================================================================

namespace {

namespace net = network;

net::IdSetIter LoadIdSetIter(uint32_t at) {
  return {guest::LoadU32(at + 0), guest::LoadU32(at + 4)};
}
void StoreIdSetIter(uint32_t at, const net::IdSetIter& it) {
  guest::StoreU32(at + 4, it.node);
  guest::StoreU32(at + 0, it.container);
}
// An iterator passed by value in a 64-bit register (the container high).
net::IdSetIter IdSetIterOf(uint64_t value) { return {uint32_t(value >> 32), uint32_t(value)}; }
net::RecordIter RecordIterOf(uint64_t value) { return {uint32_t(value >> 32), uint32_t(value)}; }

}  // namespace

ITC_NATIVE_ENTRY_ALWAYS(82148768) {
  ITC_NATIVE_RUNNING("sub_82148768 Packet::BodySize");
  ctx.r3.u64 = net::Packet::BodySize(ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82148810) {
  ITC_NATIVE_RUNNING("sub_82148810 Packet::SetLength");
  ctx.r3.u64 = net::Packet::SetLength(ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(821489D8) {
  ITC_NATIVE_RUNNING("sub_821489D8 Network::CloseSockets");
  net::Network::CloseSockets(ctx.r1.u32, ctx.r13.u64);
}

ITC_NATIVE_ENTRY_ALWAYS(82148A80) {
  ITC_NATIVE_RUNNING("sub_82148A80 Network::OpenTcpSocket");
  ctx.r3.u64 = net::Network::OpenTcpSocket(ctx.r1.u32, ctx.r13.u64);
}

ITC_NATIVE_ENTRY_ALWAYS(82148B18) {
  ITC_NATIVE_RUNNING("sub_82148B18 Network::ConnectTcp");
  ctx.r3.u64 = net::Network::ConnectTcp(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82148B60) {
  ITC_NATIVE_RUNNING("sub_82148B60 Network::SetSessionProperties");
  net::Network::SetSessionProperties(ctx.r1.u32, ctx.r13.u64);
}

ITC_NATIVE_ENTRY_ALWAYS(82148D00) {
  ITC_NATIVE_RUNNING("sub_82148D00 Network::SearchSessions");
  ctx.r3.u64 = net::Network::SearchSessions(ctx.r1.u32, ctx.r13.u64);
}

ITC_NATIVE_ENTRY_ALWAYS(82148F80) {
  ITC_NATIVE_RUNNING("sub_82148F80 Network::ShowFriendsUI");
  ctx.r3.u64 = net::Network::ShowFriendsUI(ctx.ToArgs());
}

ITC_NATIVE_ENTRY_ALWAYS(82148F88) {
  ITC_NATIVE_RUNNING("sub_82148F88 Packet::NoteReadyFlags");
  net::Packet::NoteReadyFlags(ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82148FD8) {
  ITC_NATIVE_RUNNING("sub_82148FD8 Network::Join");
  ctx.r3.u64 = net::Network::Join(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82149178) {
  ITC_NATIVE_RUNNING("sub_82149178 Network::ReadProfile");
  ctx.r3.u64 = net::Network::ReadProfile(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(821492B8) {
  ITC_NATIVE_RUNNING("sub_821492B8 Network::ReadStats");
  ctx.r3.u64 = net::Network::ReadStats(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82149430) {
  ITC_NATIVE_RUNNING("sub_82149430 Network::WriteStats");
  ctx.r3.u64 = net::Network::WriteStats(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(821495E8) {
  ITC_NATIVE_RUNNING("sub_821495E8 Network::EnumerateStats");
  ctx.r3.u64 = net::Network::EnumerateStats(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(821496F8) {
  ITC_NATIVE_RUNNING("sub_821496F8 IdSet::Decrement");
  net::IdSetIter it = LoadIdSetIter(ctx.r3.u32);
  net::IdSet::Decrement(it);
  guest::StoreU32(ctx.r3.u32 + 4, it.node);
}

ITC_NATIVE_ENTRY_ALWAYS(821497A8) {
  ITC_NATIVE_RUNNING("sub_821497A8 IdSet::Increment");
  net::IdSetIter it = LoadIdSetIter(ctx.r3.u32);
  net::IdSet::Increment(it);
  guest::StoreU32(ctx.r3.u32 + 4, it.node);
}

ITC_NATIVE_ENTRY_ALWAYS(82149830) {
  ITC_NATIVE_RUNNING("sub_82149830 IdSet::LowerBoundNode");
  ctx.r3.u64 = net::IdSet::LowerBoundNode(ctx.r3.u32, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82149888) {
  ITC_NATIVE_RUNNING("sub_82149888 IdSet::RotateLeft");
  net::IdSet::RotateLeft(ctx.r3.u32, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(821498F0) {
  ITC_NATIVE_RUNNING("sub_821498F0 IdSet::RotateRight");
  net::IdSet::RotateRight(ctx.r3.u32, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82149960) {
  ITC_NATIVE_RUNNING("sub_82149960 IdSet::UpperBoundNode");
  ctx.r3.u64 = net::IdSet::UpperBoundNode(ctx.r3.u32, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(821499B8) {
  ITC_NATIVE_RUNNING("sub_821499B8 Records::Allocate");
  ctx.r3.u64 = net::Records::Allocate(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82149A30) {
  ITC_NATIVE_RUNNING("sub_82149A30 IdSet::AllocateNodes");
  ctx.r3.u64 = net::IdSet::AllocateNodes(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82149AA8) {
  ITC_NATIVE_RUNNING("sub_82149AA8 IdSet::EraseSubtree");
  net::IdSet::EraseSubtree(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82149B08) {
  ITC_NATIVE_RUNNING("sub_82149B08 Records::Copy");
  ctx.r3.u64 =
      net::Records::Copy(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82149B68) {
  ITC_NATIVE_RUNNING("sub_82149B68 IdSet::Distance");
  net::IdSet::Distance(IdSetIterOf(ctx.r3.u64), IdSetIterOf(ctx.r4.u64), ctx.r5.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82149BF0) {
  ITC_NATIVE_RUNNING("sub_82149BF0 Records::Minus");
  const net::RecordIter in = RecordIterOf(guest::LoadU64(ctx.r4.u32));
  const net::RecordIter out = net::Records::Minus(in, ctx.r5.u32);
  guest::StoreU64(ctx.r3.u32, (uint64_t(out.container) << 32) | out.ptr);
}

ITC_NATIVE_ENTRY_ALWAYS(82149C48) {
  ITC_NATIVE_RUNNING("sub_82149C48 IdSet::Clear");
  net::IdSet::Clear(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82149CA0) {
  ITC_NATIVE_RUNNING("sub_82149CA0 IdSet::UpperBound");
  StoreIdSetIter(ctx.r3.u32, net::IdSet::UpperBound(ctx.r4.u32, ctx.r5.u32));
}

ITC_NATIVE_ENTRY_ALWAYS(82149D60) {
  ITC_NATIVE_RUNNING("sub_82149D60 Records::CopyBackward");
  ctx.r3.u64 =
      net::Records::CopyBackward(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82149DC0) {
  ITC_NATIVE_RUNNING("sub_82149DC0 Network::DropPeer");
  net::Network::DropPeer(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82149FC0) {
  ITC_NATIVE_RUNNING("sub_82149FC0 Network::DropPeersNotInSession");
  net::Network::DropPeersNotInSession(ctx.r1.u32, ctx.r13.u64);
}

ITC_NATIVE_ENTRY_ALWAYS(8214A198) {
  ITC_NATIVE_RUNNING("sub_8214A198 Network::CountSlots");
  net::Network::CountSlots();
}

ITC_NATIVE_ENTRY_ALWAYS(8214A280) {
  ITC_NATIVE_RUNNING("sub_8214A280 Network::NoteKeepalive");
  ctx.r3.u64 = net::Network::NoteKeepalive(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8214A3B0) {
  ITC_NATIVE_RUNNING("sub_8214A3B0 Network::OnVoice");
  ctx.r3.u64 = net::Network::OnVoice(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, uint32_t(ctx.lr));
}

ITC_NATIVE_ENTRY_ALWAYS(8214A488) {
  ITC_NATIVE_RUNNING("sub_8214A488 Network::OnRaceState");
  ctx.r3.u64 = net::Network::OnRaceState(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8214A618) {
  ITC_NATIVE_RUNNING("sub_8214A618 Network::OnPeerReady");
  ctx.r3.u64 = net::Network::OnPeerReady(ctx.r1.u32, ctx.r13.u64, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8214A728) {
  ITC_NATIVE_RUNNING("sub_8214A728 Network::WriteStatsStep");
  ctx.r3.u64 = net::Network::WriteStatsStep(ctx.r1.u32, ctx.r13.u64);
}

ITC_NATIVE_ENTRY_ALWAYS(8214A8E0) {
  ITC_NATIVE_RUNNING("sub_8214A8E0 Records::Back");
  ctx.r3.u64 = net::Records::Back(ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8214A950) {
  ITC_NATIVE_RUNNING("sub_8214A950 IdSet::LowerBound");
  StoreIdSetIter(ctx.r3.u32, net::IdSet::LowerBound(ctx.r4.u32, ctx.r5.u32));
}

ITC_NATIVE_ENTRY_ALWAYS(8214A9B0) {
  ITC_NATIVE_RUNNING("sub_8214A9B0 IdSet::EqualRange");
  const net::IdSetRange range = net::IdSet::EqualRange(ctx.r4.u32, ctx.r5.u32);
  const uint32_t out = ctx.r3.u32;
  guest::StoreU32(out + 8, range.last.container);
  guest::StoreU32(out + 12, range.last.node);
  guest::StoreU32(out + 0, range.first.container);
  guest::StoreU32(out + 4, range.first.node);
}

ITC_NATIVE_ENTRY_ALWAYS(8214AC68) {
  ITC_NATIVE_RUNNING("sub_8214AC68 Network::SendManagerData");
  net::Network::SendManagerData(ctx.r1.u32, ctx.r13.u64);
}

ITC_NATIVE_ENTRY_ALWAYS(8214AD50) {
  ITC_NATIVE_RUNNING("sub_8214AD50 Network::KeepPeerAlive");
  ctx.r3.u64 = net::Network::KeepPeerAlive(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8214ADC0) {
  ITC_NATIVE_RUNNING("sub_8214ADC0 Network::SendKeepalives");
  net::Network::SendKeepalives(ctx.r1.u32, ctx.r13.u64);
}

ITC_NATIVE_ENTRY_ALWAYS(8214AEA8) {
  ITC_NATIVE_RUNNING("sub_8214AEA8 Network::SendVoice");
  net::Network::SendVoice(ctx.r1.u32, ctx.r13.u64);
}

ITC_NATIVE_ENTRY_ALWAYS(8214AFE8) {
  ITC_NATIVE_RUNNING("sub_8214AFE8 Network::SendType4");
  net::Network::SendType4(ctx.r1.u32, ctx.r13.u64);
}

ITC_NATIVE_ENTRY_ALWAYS(8214B0A8) {
  ITC_NATIVE_RUNNING("sub_8214B0A8 Network::SendType5");
  net::Network::SendType5(ctx.r1.u32, ctx.r13.u64);
}

ITC_NATIVE_ENTRY_ALWAYS(8214B188) {
  ITC_NATIVE_RUNNING("sub_8214B188 Records::Erase");
  ctx.r3.u64 = net::Records::Erase(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32,
                                   RecordIterOf(ctx.r5.u64), RecordIterOf(ctx.r6.u64));
}

ITC_NATIVE_ENTRY_ALWAYS(8214B200) {
  ITC_NATIVE_RUNNING("sub_8214B200 Records::FillN");
  ctx.r3.u64 =
      net::Records::FillN(ctx.r1.u32, ctx.r13.u64, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8214B260) {
  ITC_NATIVE_RUNNING("sub_8214B260 Network::AddPlayer");
  net::Network::AddPlayer(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8214B2C8) {
  ITC_NATIVE_RUNNING("sub_8214B2C8 Records::Clear");
  ctx.r3.u64 = net::Records::Clear(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}

