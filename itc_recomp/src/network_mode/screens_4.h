// The type12-4 unit's hand ports (docs/multiplayer.md, "The netcode made native").
//
// Type12Screen1's handlers (the machine at the block's +9640, its globals
// [0x8281616C] to [0x82816184]: the network battle's car and lobby pages,
// movies 33 and 34) and Type12Dialog11's (dialog 11: the picked session's
// details, movie 41, [0x82816188] and [0x8281618C]), from
// docs/functions/network-mode.md. Plain C++ over the game's memory by 360
// address (guest.h and the schema's views), the originals' calls by address
// through the dispatch table (lifted::Call). `sp` is the caller's stack
// pointer (the original's frames are made below it as the original's are:
// their words are handed to callees), `r13` the thread's block, passed on.

#pragma once

#include <cstdint>

namespace network_mode {

namespace Type12Screen1 {

void Sub82271C78();
void Sub82271CB0();
void Sub82271D50(uint32_t record, uint32_t car_data);
uint64_t Sub82271E58(uint32_t sp, uint64_t r13, uint32_t record, uint32_t car);
void Sub82272460(uint32_t machine);
void Sub82272490(uint32_t machine);
uint64_t Sub822724C0(uint32_t sp, uint64_t r13, uint32_t record, uint32_t garage_car);
uint64_t Sub82272520(uint32_t sp, uint64_t r13);
uint64_t Sub82272620(uint32_t sp, uint64_t r13, uint32_t machine);
uint64_t Sub822726C8(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher,
                     uint64_t r3_in);
uint64_t Sub82272968(uint32_t sp, uint64_t r13);
uint64_t Sub82272B80(uint32_t sp, uint64_t r13, uint32_t dispatcher);
void Sub82272CE8(uint32_t dispatcher);
uint64_t Sub82272D70(uint32_t sp, uint64_t r13);
uint64_t Sub82272EE8(uint32_t sp, uint64_t r13, uint32_t dispatcher);
uint64_t Sub82273080(uint32_t sp, uint64_t r13);
uint64_t Sub82273128(uint32_t sp, uint64_t r13);
uint64_t Sub82273418(uint32_t sp, uint64_t r13);
uint64_t Sub822735A8(uint32_t sp, uint64_t r13);
uint64_t Sub822738A0(uint32_t sp, uint64_t r13);
uint64_t Sub82273AC0(uint32_t sp, uint64_t r13);
uint64_t Sub82273BF0(uint32_t sp, uint64_t r13, uint32_t index);
uint64_t Sub82273C70(uint32_t sp, uint64_t r13, uint32_t started);
uint64_t Sub82273D80(uint32_t sp, uint64_t r13, uint32_t started);
uint64_t Sub82273E58(uint32_t sp, uint64_t r13, uint32_t started);
uint64_t Sub82274048(uint32_t sp, uint64_t r13, uint32_t started);
uint64_t Sub82274120(uint32_t sp, uint64_t r13, uint32_t started);
uint64_t Sub82274378(uint32_t sp, uint64_t r13, uint32_t started);
uint64_t Sub82274428(uint32_t sp, uint64_t r13, uint32_t started);
uint64_t Sub82274538(uint32_t sp, uint64_t r13, uint32_t index);
uint64_t Sub822745B8(uint32_t sp, uint64_t r13, uint32_t started);
uint64_t Sub822746D8(uint32_t sp, uint64_t r13, uint32_t started);
uint64_t Sub822748E8(uint32_t sp, uint64_t r13, uint32_t started);
uint64_t Sub822749E0(uint32_t sp, uint64_t r13);
uint64_t Sub82274A78(uint32_t sp, uint64_t r13);
uint64_t Sub82274AF8(uint32_t sp, uint64_t r13, uint32_t started);
uint64_t Sub82274B60(uint32_t sp, uint64_t r13);
uint64_t Sub82274C50(uint32_t sp, uint64_t r13, uint32_t value);
uint64_t Sub82274CC0(uint32_t sp, uint64_t r13, uint32_t value);
uint64_t Sub82274D30(uint32_t sp, uint64_t r13, uint32_t value);
uint64_t Sub82274DA8(uint32_t sp, uint64_t r13);
uint64_t Sub82274FF0(uint32_t sp, uint64_t r13, uint32_t car_class);
uint64_t Sub822750A0(uint32_t sp, uint64_t r13, uint64_t r3_in);
uint64_t Sub82275278(uint32_t sp, uint64_t r13);
uint64_t Sub822752F8(uint32_t sp, uint64_t r13, uint32_t dispatcher);
uint64_t Sub822755D8(uint32_t sp, uint64_t r13);
uint64_t Sub82275740(uint32_t sp, uint64_t r13, uint32_t started);
uint64_t Sub822758D8(uint32_t sp, uint64_t r13, uint32_t started);
uint64_t Sub82275B88(uint32_t sp, uint64_t r13, uint32_t started);
uint64_t Sub82275E38(uint32_t sp, uint64_t r13, uint32_t started);
uint64_t Sub82275F58(uint32_t sp, uint64_t r13, uint32_t started);
uint64_t Sub822760C0(uint32_t sp, uint64_t r13, uint32_t started);
uint64_t Sub82276248(uint32_t sp, uint64_t r13, uint64_t r3_in, uint64_t r4_in);
uint64_t Sub82276330(uint32_t sp, uint64_t r13);

}  // namespace Type12Screen1

namespace Type12Dialog11 {

void Sub82276E50(uint32_t machine);
void Sub82277018(uint32_t machine);
uint64_t Sub82277078(uint32_t sp, uint64_t r13);
uint64_t Sub82277178(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher);
uint64_t Sub82277340(uint32_t dispatcher);
uint64_t Sub822773E8(uint32_t sp, uint64_t r13, uint32_t started);
uint64_t Sub82277780(uint32_t sp, uint64_t r13, uint32_t started);
uint64_t Sub82277830(uint32_t sp, uint64_t r13, uint32_t started);
uint64_t Sub822778C0(uint32_t sp, uint64_t r13, uint32_t machine);

}  // namespace Type12Dialog11

}  // namespace network_mode
