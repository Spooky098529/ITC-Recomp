// The type12-3 unit's hand ports (docs/multiplayer.md, "The netcode made native").
//
// Screen 7 of the Xbox Live mode (Type12Screen7::, UI movie 39: the custom
// match's search and host settings, the session list and the host's and
// joining player's pages, with their update and step runner) and screen 1's
// small handlers and network sends (Type12Screen1::), in
// src/network_mode/screens_3.cpp. Each function is plain C++ over the
// game's memory (by 360 address, guest.h and the schema's views), with an
// entry at its address in the dispatch table. `sp` is the caller's stack
// pointer (the original's frame is made below it, for the words it hands
// its callees by address), `r13` the thread's block.

#pragma once

#include <cstdint>

namespace network_mode::Type12Screen7 {

uint64_t Sub8226AFD8(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started);
uint64_t Sub8226B120(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started);
uint64_t Sub8226B1A8(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started);
uint64_t Sub8226B2F0(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started);
uint64_t Sub8226B4D0(uint32_t sp, uint64_t r13, uint32_t started);
uint64_t Sub8226B620(uint32_t sp, uint64_t r13, uint32_t started);
uint64_t Sub8226B780(uint32_t sp, uint64_t r13, uint32_t started);
uint64_t Sub8226B830(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t first);
uint64_t Sub8226B940(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t result);
uint64_t Sub8226BBB8(uint32_t sp, uint64_t r13, uint32_t machine);
uint64_t Sub8226BCB8(uint32_t sp, uint64_t r13, uint32_t local, uint32_t show);
uint64_t Sub8226C230(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t row, uint32_t right,
                     uint32_t left);
uint64_t Sub8226C3B0(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t row, uint32_t right,
                     uint32_t left);
uint64_t Sub8226C500(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t item);
uint64_t Sub8226C618(uint32_t sp, uint64_t r13, uint32_t item);
uint64_t Sub8226C6E0(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t row);
uint64_t Sub8226C798(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t row, uint32_t ready);
uint64_t Sub8226C898(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started, uint32_t down);
uint64_t Sub8226C9E0(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started, uint32_t down);
uint64_t Sub8226CB40(uint32_t sp, uint64_t r13, uint32_t machine);
uint64_t Sub8226D0A0(uint32_t sp, uint64_t r13, uint32_t machine);
uint64_t Sub8226D7B0(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started);
uint64_t Sub8226DAD8(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started);
uint64_t Sub8226DC18(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started);
uint64_t Sub8226DDA0(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started);
uint64_t Sub8226E000(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started);
uint64_t Sub8226E1C8(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started);
uint64_t Sub8226E3C0(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started);
uint64_t Sub8226E4D8(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started);
uint64_t Sub8226E620(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started);
uint64_t Sub8226E8B8(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started);
uint64_t Sub8226EA88(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started);
uint64_t Sub8226EEC8(uint32_t sp, uint64_t r13, uint32_t local, uint32_t show);
uint64_t Sub8226F470(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher);
uint64_t Sub8226F708(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher);
uint64_t Sub8226FE68(uint32_t sp, uint64_t r13, uint32_t machine);
uint64_t Sub82270118(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started);
uint64_t Sub82270200(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started);
uint64_t Sub822702C0(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher);
uint64_t Sub82270528(uint32_t sp, uint64_t r13, uint32_t machine);
int64_t Sub82270790(uint64_t count, uint64_t first, uint64_t index);
int64_t Sub822707A8(uint64_t count, uint64_t first, uint64_t index);
uint64_t Sub822707C0(uint64_t value);
uint32_t Sub822707C8(uint32_t sp, uint32_t setting, uint32_t choice);
uint32_t Sub82270828(uint32_t sp, uint32_t choice);
uint64_t Sub82270848(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t with_row);
uint64_t Sub822708C0(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t lock);
uint64_t Sub82270A20(uint32_t sp, uint64_t r13);
uint64_t Sub82270A80(uint32_t sp, uint64_t r13);
uint64_t Sub82270B28(uint32_t sp, uint64_t r13);
uint64_t Sub82270BF8(uint32_t sp, uint64_t r13);
uint64_t Sub82270CC8(uint32_t sp, uint64_t r13);
uint64_t Sub82270DC0(uint32_t sp, uint64_t r13, uint32_t machine);
uint64_t Sub82270F40(uint32_t sp, uint64_t r13, uint32_t machine);

}  // namespace network_mode::Type12Screen7

namespace network_mode::Type12Screen1 {

uint64_t Sub822710C0(uint32_t sp, uint64_t r13);
uint64_t Sub822712B8(uint32_t sp, uint64_t r13);
uint64_t Sub82271460(uint32_t sp, uint64_t r13);
uint64_t Sub82271630(uint32_t sp, uint64_t r13, uint64_t r3);
uint64_t Sub82271718(uint32_t sp, uint64_t r13, uint64_t r3);
uint64_t Sub822717D0(uint32_t sp, uint64_t r13);
uint64_t Sub822718C0(uint32_t sp, uint64_t r13, uint32_t machine);
uint64_t Sub82271B30(uint32_t sp, uint64_t r13, uint64_t r3);
uint64_t Sub82271BC0(uint32_t sp, uint64_t r13, uint64_t r3);

}  // namespace network_mode::Type12Screen1
