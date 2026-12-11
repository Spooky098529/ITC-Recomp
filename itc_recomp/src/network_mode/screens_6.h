// The type12-6 unit's hand ports (docs/multiplayer.md, "The netcode made native"):
// the type 12 mode's time attack ranking (NetRanking::, the machine at +28920,
// movie 36) and dialog 10's handlers (Type12Dialog10::, the machine at
// +77232, movie 40), from their lifted bodies. Each is plain C++ over the
// caller's stack pointer and r13 (for the guest calls it makes), with an
// entry at its address in screens_6.cpp. Not seen in play.

#pragma once

#include <cstdint>

#include "lifted/lifted.h"

namespace network_mode::screens6 {

// What a port's guest calls need: the stack pointer its frame goes below,
// the thread's block and the float register the calls pass on and leave.
struct Guest {
  uint32_t sp;
  uint64_t r13;
  double f1;
};

}  // namespace network_mode::screens6

namespace network_mode::NetRanking {

using screens6::Guest;

void Sub822826E8(uint32_t dispatcher);
uint64_t Sub82282788(Guest& g, uint32_t machine);
void Sub822827F0(uint32_t machine, uint32_t dispatcher);
uint64_t Sub822828F8(Guest& g, uint32_t dispatcher);
void Sub82282B78(uint32_t dispatcher);
uint64_t Sub82282BC8(Guest& g, uint32_t live_context, uint32_t user_word, uint32_t post, uint32_t dispatcher);
uint64_t Sub82282CF8(Guest& g, uint64_t r3);
uint64_t Sub82282DE8(Guest& g);
uint64_t Sub82282F10(Guest& g);
uint64_t Sub82282F98(Guest& g);
uint64_t Sub82283048(Guest& g);
lifted::Result Sub822830D8(Guest& g);
lifted::Result Sub82283468(Guest& g);
lifted::Result Sub82283630(Guest& g);
lifted::Result Sub822838B8(Guest& g);
lifted::Result Sub82283B08(Guest& g);
lifted::Result Sub82284108(Guest& g, uint32_t step);
lifted::Result Sub822841B8(Guest& g, uint32_t step);
lifted::Result Sub82284258(Guest& g, uint32_t step);
lifted::Result Sub822843B8(Guest& g);
lifted::Result Sub82284668(Guest& g);
lifted::Result Sub82284700(Guest& g, uint32_t step);
lifted::Result Sub82284790(Guest& g, uint32_t step);
lifted::Result Sub822849A0(Guest& g, uint32_t step);
lifted::Result Sub82284CB8(Guest& g, uint32_t step);
lifted::Result Sub82284E10(Guest& g, uint32_t step);
lifted::Result Sub82284F18(Guest& g, uint32_t step);
lifted::Result Sub822850B0(Guest& g, uint32_t step);
lifted::Result Sub822851A8(Guest& g, uint32_t step);
uint64_t Sub822852D8(Guest& g, uint32_t value);
uint64_t Sub82285348(Guest& g, uint32_t mode);
uint64_t Sub822853E8(Guest& g, uint32_t shown);
lifted::Result Sub82285490(Guest& g);
lifted::Result Sub82285630(Guest& g, uint32_t dispatcher);
lifted::Result Sub822858D8(Guest& g, uint64_t r3, uint32_t dispatcher);
lifted::Result Sub822859E8(Guest& g, uint32_t dispatcher);
lifted::Result Sub82285B98(Guest& g);
lifted::Result Sub82285C90(Guest& g, uint32_t dispatcher);
uint64_t Sub82285DC8(Guest& g, uint32_t dispatcher);
lifted::Result Sub82285F58(Guest& g, uint32_t dispatcher);
lifted::Result Sub822860D8(Guest& g, uint32_t dispatcher);
uint64_t Sub82286640(Guest& g, uint32_t dispatcher);
lifted::Result Sub822866C8(Guest& g, uint32_t step);
lifted::Result Sub822868B0(Guest& g, uint32_t step);
lifted::Result Sub82286A88(Guest& g, uint32_t step);
lifted::Result Sub82286D00(Guest& g, uint32_t step);
lifted::Result Sub82286E08(Guest& g, uint32_t step);
lifted::Result Sub82286FF0(Guest& g);
lifted::Result Sub82287220(Guest& g, uint32_t machine);
lifted::Result Sub822872A8(Guest& g, uint32_t machine, uint32_t dispatcher);

}  // namespace network_mode::NetRanking

namespace network_mode::Type12Dialog10 {

using screens6::Guest;

lifted::Result Sub82287CE0(Guest& g, uint64_t r3, uint32_t machine);
lifted::Result Sub82287D70(Guest& g, uint64_t r3, uint32_t machine);
void Sub82287F98(uint32_t machine);
lifted::Result Sub82287FE8(Guest& g);
uint64_t Sub822880E8(Guest& g);
uint64_t Sub82288138(uint32_t dispatcher);
lifted::Result Sub822881E0(Guest& g, uint32_t step);
lifted::Result Sub822882E0(Guest& g, uint32_t step);
lifted::Result Sub82288378(Guest& g, uint32_t step);
lifted::Result Sub82288408(Guest& g, uint64_t r3, uint32_t machine, uint32_t dispatcher);
lifted::Result Sub82288438(Guest& g);
lifted::Result Sub82288550(Guest& g, uint32_t machine);

}  // namespace network_mode::Type12Dialog10
