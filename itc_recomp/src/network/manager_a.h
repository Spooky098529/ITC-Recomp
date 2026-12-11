// The netmgr-a unit's hand ports (docs/multiplayer.md, "The netcode made native").
//
// The network manager's first part (docs/functions/system-services.md):
// plain C++ over the game's memory, each with its entry at its address in
// manager_a.cpp. `sp` is the caller's stack pointer (the frames the
// originals make below it hold what the calls by address are handed), `r13`
// the thread's block passed on to them.

#pragma once

#include <cstdint>

namespace lifted {
struct Args;
}  // namespace lifted

namespace network {

// An iterator of the set of ids (std::set<uint64_t>): its set and node.
struct IdSetIter {
  uint32_t container = 0;
  uint32_t node = 0;
};

// equal_range's two iterators.
struct IdSetRange {
  IdSetIter first;
  IdSetIter last;
};

// A record vector's iterator: its vector and the record.
struct RecordIter {
  uint32_t container = 0;
  uint32_t ptr = 0;
};

namespace Packet {
uint32_t BodySize(uint32_t packet);           // sub_82148768
uint32_t SetLength(uint32_t packet);          // sub_82148810
void NoteReadyFlags(uint32_t packet);         // sub_82148F88
}  // namespace Packet

namespace IdSet {
uint32_t LowerBoundNode(uint32_t set, uint32_t key);  // sub_82149830
uint32_t UpperBoundNode(uint32_t set, uint32_t key);  // sub_82149960
void RotateLeft(uint32_t set, uint32_t node);         // sub_82149888
void RotateRight(uint32_t set, uint32_t node);        // sub_821498F0
void Increment(IdSetIter& it);                        // sub_821497A8
void Decrement(IdSetIter& it);                        // sub_821496F8
void Distance(IdSetIter first, IdSetIter last, uint32_t count);  // sub_82149B68
IdSetIter UpperBound(uint32_t set, uint32_t key);     // sub_82149CA0
IdSetIter LowerBound(uint32_t set, uint32_t key);     // sub_8214A950
IdSetRange EqualRange(uint32_t set, uint32_t key);    // sub_8214A9B0
uint32_t AllocateNodes(uint32_t sp, uint64_t r13, uint32_t count);           // sub_82149A30
void EraseSubtree(uint32_t sp, uint64_t r13, uint32_t set, uint32_t node);   // sub_82149AA8
void Clear(uint32_t sp, uint64_t r13, uint32_t set);                         // sub_82149C48
}  // namespace IdSet

namespace Records {
uint32_t Allocate(uint32_t sp, uint64_t r13, uint32_t count);                // sub_821499B8
uint32_t Copy(uint32_t sp, uint64_t r13, uint32_t first, uint32_t last, uint32_t dest);  // sub_82149B08
uint32_t CopyBackward(uint32_t sp, uint64_t r13, uint32_t first, uint32_t last,
                      uint32_t dest_end);                                    // sub_82149D60
uint32_t FillN(uint32_t sp, uint64_t r13, uint32_t dest, uint32_t count, uint32_t value);  // sub_8214B200
RecordIter Minus(RecordIter in, uint32_t n);                                 // sub_82149BF0
uint32_t Back(uint32_t vector);                                              // sub_8214A8E0
uint32_t Erase(uint32_t sp, uint64_t r13, uint32_t out, uint32_t vector, RecordIter first,
               RecordIter last);                                             // sub_8214B188
uint32_t Clear(uint32_t sp, uint64_t r13, uint32_t vector);                  // sub_8214B2C8
}  // namespace Records

namespace Network {
void CloseSockets(uint32_t sp, uint64_t r13);                                // sub_821489D8
uint32_t OpenTcpSocket(uint32_t sp, uint64_t r13);                           // sub_82148A80
uint32_t ConnectTcp(uint32_t sp, uint64_t r13, uint32_t address);            // sub_82148B18
void SetSessionProperties(uint32_t sp, uint64_t r13);                        // sub_82148B60
uint32_t SearchSessions(uint32_t sp, uint64_t r13);                          // sub_82148D00
uint32_t ShowFriendsUI(const lifted::Args& args);                            // sub_82148F80
uint32_t Join(uint32_t sp, uint64_t r13, uint32_t info);                     // sub_82148FD8
uint32_t ReadProfile(uint32_t sp, uint64_t r13, uint32_t user);              // sub_82149178
uint32_t ReadStats(uint32_t sp, uint64_t r13, uint32_t record);              // sub_821492B8
uint32_t WriteStats(uint32_t sp, uint64_t r13, uint32_t record, uint32_t index);  // sub_82149430
uint32_t EnumerateStats(uint32_t sp, uint64_t r13, uint32_t xuids, uint32_t rank);  // sub_821495E8
void DropPeer(uint32_t sp, uint64_t r13, uint32_t address);                  // sub_82149DC0
void DropPeersNotInSession(uint32_t sp, uint64_t r13);                       // sub_82149FC0
void CountSlots();                                                           // sub_8214A198
uint32_t NoteKeepalive(uint32_t sp, uint64_t r13, uint32_t r3, uint32_t address);  // sub_8214A280
uint32_t OnVoice(uint32_t sp, uint64_t r13, uint32_t packet, uint32_t lr);   // sub_8214A3B0
uint32_t OnRaceState(uint32_t sp, uint64_t r13, uint32_t r3);                // sub_8214A488
uint32_t OnPeerReady(uint32_t sp, uint64_t r13, uint32_t address);           // sub_8214A618
uint32_t WriteStatsStep(uint32_t sp, uint64_t r13);                          // sub_8214A728
void SendManagerData(uint32_t sp, uint64_t r13);                             // sub_8214AC68
uint32_t KeepPeerAlive(uint32_t sp, uint64_t r13, uint32_t record);          // sub_8214AD50
void SendKeepalives(uint32_t sp, uint64_t r13);                              // sub_8214ADC0
void SendVoice(uint32_t sp, uint64_t r13);                                   // sub_8214AEA8
void SendType4(uint32_t sp, uint64_t r13);                                   // sub_8214AFE8
void SendType5(uint32_t sp, uint64_t r13);                                   // sub_8214B0A8
void AddPlayer(uint32_t sp, uint64_t r13, uint32_t record);                  // sub_8214B260
}  // namespace Network

}  // namespace network
