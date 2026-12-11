// The netmgr-b unit's hand ports (docs/multiplayer.md, "The netcode made native"):
// the network manager's session and message functions, plain C++ (see
// manager_b.cpp). `sp` is the caller's stack pointer, `r13` the thread's block.

#pragma once

#include <cstdint>

namespace network {

// --- The Live session (SysLiveSession at 0x826C7820, 144 bytes) ---

// sub_8214E6C8 LiveSession::Create (probably): the slots (`private_slots`
// 0: one public and one private, else two private), the used counts 0, the
// flags' bit 0 for the host, the XOVERLAPPED cleared, then XSessionCreate.
// Returns XSessionCreate's r3.
uint64_t LiveSessionCreate(uint32_t session, uint32_t private_slots, uint32_t sp, uint64_t r13);
// sub_8214E778 LiveSession::Modify (probably): in states 2 to 10, the flags'
// 0x710 bits from `flags`, XSessionModify, the state 10.
void LiveSessionModify(uint32_t session, uint32_t flags, uint32_t sp, uint64_t r13);
// sub_8214E850 LiveSession::JoinLocal (probably): player 0's controller
// joined (XSessionJoinLocal), the used slots counted.
void LiveSessionJoinLocal(uint32_t session, uint32_t users, uint32_t sp, uint64_t r13);
// sub_8214E908 LiveSession::JoinRemote (probably): the table's XUIDs joined
// (XSessionJoinRemote), the used slots counted.
void LiveSessionJoinRemote(uint32_t session, uint32_t users, uint32_t sp, uint64_t r13);
// sub_8214E9C8 LiveSession::LeaveLocal (probably): stats written for each
// user of an arbitrated session in states 6 and 7, then XSessionLeaveLocal.
void LiveSessionLeaveLocal(uint32_t session, uint32_t users, uint32_t sp, uint64_t r13);
// sub_8214EB28 LiveSession::LeaveRemote (probably): the same by XUID, then
// XSessionLeaveRemote.
void LiveSessionLeaveRemote(uint32_t session, uint32_t users, uint32_t sp, uint64_t r13);
// sub_8214EC80 LiveSession::Arbitrate (probably): XSessionArbitrationRegister
// twice (the size, then the results into an operator new block), state 4.
void LiveSessionArbitrate(uint32_t session, uint32_t sp, uint64_t r13);
// sub_8214ED30 LiveSession::SetState (probably): the old state's leftovers
// freed or cleared, the new one's call made (1 and 12 create, 4 arbitrate,
// 6 start, 8 end, 11 delete), +140 = `state`.
void LiveSessionSetState(uint32_t session, int32_t state, uint32_t arg, uint32_t sp, uint64_t r13);
// sub_8214EE60, EEC0, EF20, EFA0, F020, F0A0, F100: the pending step's
// completion for the states 10, 1, 4, 6, 8, 11 and 12 (see manager_b.cpp).
void LiveSessionPollModify(uint32_t session, uint32_t sp, uint64_t r13);
void LiveSessionPollCreate(uint32_t session, uint32_t sp, uint64_t r13);
void LiveSessionPollArbitrate(uint32_t session, uint32_t sp, uint64_t r13);
void LiveSessionPollStart(uint32_t session, uint32_t sp, uint64_t r13);
void LiveSessionPollEnd(uint32_t session, uint32_t sp, uint64_t r13);
void LiveSessionPollDelete(uint32_t session, uint32_t sp, uint64_t r13);
void LiveSessionPollRecreate(uint32_t session, uint32_t sp, uint64_t r13);
// sub_8214F160 LiveSession::Poll (probably): the poll for the state (+140).
void LiveSessionPoll(uint32_t session, uint32_t sp, uint64_t r13);

// --- The network manager ---

// sub_8214F910: `source`'s +4 to +19 copied to `destination`.
void NetworkCopyAddress(uint32_t source, uint32_t destination);
// sub_8214F790: the voice engine's remote talkers (up to 8) unregistered.
void NetworkUnregisterAllTalkers(uint32_t manager, uint32_t sp, uint64_t r13);
// sub_8214F938: each of the table's 4 users with +176 set registered as a
// remote talker, its processing started and its priority set per local
// talker from the mute list.
void NetworkRegisterTalkers(uint32_t manager, uint32_t users, uint32_t sp, uint64_t r13);
// sub_8214FA20: each of the table's users with +176 set unregistered.
void NetworkUnregisterTalkers(uint32_t manager, uint32_t users, uint32_t sp, uint64_t r13);
// sub_8214C320 Network::OnSessionEvent (probably): a session event (0 to 8)
// moving the network state (Network::SetState) by the current one.
void NetworkEvent(uint32_t event, uint32_t sp, uint64_t r13);
// sub_8214B330 Network::SetState: the old state's leftovers, the new
// state's set-up, [0x826C6AA8] = `state`.
void NetworkSetState(uint32_t state, uint32_t sp, uint64_t r13);

// sub_8214FB68: the local chat data (4 talkers' buffers) copied into `out`
// as records (talker, u16 length, data) while `room` holds them; the tick
// count noted when all fit. Returns the bytes written.
uint32_t NetworkCopyChatData(uint32_t manager, uint32_t out, uint32_t room, uint32_t sp,
                             uint64_t r13);
// sub_8214FC40: the records in `data` (`bytes` long) submitted to the voice
// engine, each talker's XUID from `users` (+144).
void NetworkSubmitChatData(uint32_t manager, uint32_t data, uint32_t bytes, uint32_t users,
                           uint32_t sp, uint64_t r13);
// sub_8214FCC8: std::set<XUID>::find: the iterator (set, node) at `out`, the
// end one when `key` (a u64's address) isn't there. Returns `out`.
uint32_t XuidSetFind(uint32_t out, uint32_t set, uint32_t key, uint32_t sp, uint64_t r13);
// sub_8214FD68: 1 when `xuid` is in the set at base + 384 + 12 * `index`.
uint32_t XuidSetContains(uint32_t base, uint32_t index, uint64_t xuid, uint32_t sp, uint64_t r13);
// sub_8214FDF8: the local talkers and whom each has muted written into the
// packet, each remote talker's priority set.
void NetworkWriteTalkers(uint32_t manager, uint32_t packet, uint32_t sp, uint64_t r13);
// sub_8214FF78: a remote talker's priority for a local one: muted (-1) when
// in the local one's set or its mute list, else 0.
void NetworkSetTalkerPriority(uint32_t manager, uint32_t local, uint64_t xuid, uint32_t sp,
                              uint64_t r13);

// --- Message handlers (`message`: a u16 length, a type byte, the body) ---

// sub_8214B870: the join reply in state 10: refused (1, 2) the handler word
// and state 4108; accepted (0) the host's record, the session's slots and
// flags from it, the nonce, state 4097.
void NetworkOnJoinReply(uint32_t message, uint32_t sp, uint64_t r13);
// sub_8214BAF8: in state 4103, a player's ready message (machine id, XUID):
// passed on by the host to every player, the XUID's count raised, state
// 4104 when it reaches [0x826C7280].
void NetworkOnPlayerReady(uint32_t message, uint32_t sp, uint64_t r13);

// --- std::set<XUID> (the mute sets after the user table) ---

// sub_8214BCE0: std::set's _Insert: a node with the XUID at `key` added
// under `where` (left when `add_left`), the tree rebalanced (its length
// check throws "set<T> too long"). The iterator (set, node) at `out`;
// returns `out`.
uint32_t XuidSetInsertAt(uint32_t out, uint32_t tree, uint32_t add_left, uint32_t where,
                         uint32_t key, uint32_t sp, uint64_t r13);
// sub_8214BF20: std::set's erase(iterator) (`where_iterator`: the set in the
// high word, the node in the low): the node unlinked and freed, the tree
// rebalanced, the size lowered. The next iterator at `out`; returns `out`.
uint32_t XuidSetErase(uint32_t out, uint32_t tree, uint64_t where_iterator, uint32_t sp,
                      uint64_t r13);
// sub_8214C708: std::set's insert(key): pair<iterator, bool> at `out` (the
// iterator, +8 1 when inserted). Returns `out`.
uint32_t XuidSetInsert(uint32_t out, uint32_t tree, uint32_t key, uint32_t sp, uint64_t r13);
// sub_8214C828: std::set's erase(first, last) (iterators as u64s): the
// whole set cleared when they span it, else each erased. The next iterator
// at `out`; returns `out`.
uint32_t XuidSetEraseRange(uint32_t out, uint32_t tree, uint64_t first, uint64_t last,
                           uint32_t sp, uint64_t r13);

// --- The players' vector (std::vector of 384-byte records) ---

// sub_8214C9A0: std::vector's _Insert_n: `count` copies of the record at
// `value` inserted before `where_iterator` (its low word the position),
// reallocating when the capacity is short (too long: _Xlen).
void PlayersInsertN(uint32_t vector, uint64_t where_iterator, uint32_t count, uint32_t value,
                    uint32_t sp, uint64_t r13);
// sub_8214CD20: std::vector's insert(where, value): one copy inserted, the
// iterator to it at `out`. Returns `out`.
uint32_t PlayersInsert(uint32_t out, uint32_t vector, uint64_t where_iterator, uint32_t value,
                       uint32_t sp, uint64_t r13);
// sub_8214CEF0: std::vector's push_back(value).
void PlayersPushBack(uint32_t vector, uint32_t value, uint32_t sp, uint64_t r13);
// sub_8214CCB8: std::set's erase(key) (`key` a u64's address): the key's
// range erased. Returns the count erased.
uint32_t XuidSetEraseKey(uint32_t set, uint32_t key, uint32_t sp, uint64_t r13);
// sub_8214CE00: the other side's mute list: for each local user, each
// remote talker out of its set and back in when it has muted that user,
// then the talker's priority set.
void NetworkOnMuteList(uint32_t message, uint32_t sp, uint64_t r13);
// sub_8214D560: a player's update (machine id, users): the player found by
// machine id (or added), its record filled and its talkers registered; with
// no users, its talkers unregistered, it leaves the session and the vector.
// Then sub_8214A198.
void NetworkOnPlayerInfo(uint32_t message, uint32_t sp, uint64_t r13);
// sub_8214CFB8: the host's answer to a join request from `sender`: the
// reply (0 accepted with the session's details, 1 no room, 2 not hosting)
// sent; when accepted the new player's record made, sent to every player,
// every player's sent to it, the record added. Then sub_8214A198.
void NetworkOnJoinRequest(uint32_t message, uint32_t sender, uint32_t sp, uint64_t r13);

// sub_8214D7A0 Network::Receive (probably): the socket sets copied for
// select() and the UDP, accepted or listen socket added; select() (unless
// in state 4108); the guest's connection noted when writable; then every
// UDP message (port 1000) and every TCP message (port 1006) handled by
// type (27 types).
void NetworkReceive(uint32_t sp, uint64_t r13);

}  // namespace network
