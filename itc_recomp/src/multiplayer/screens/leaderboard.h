// The leaderboard (the type 12 mode's screen 8, movie 42), natively in place
// of sub_822609F0 to sub_82262F20 (docs/networking/ranked.md). It holds 100
// rows at a time and reads others when the cursor nears their end; the rows,
// the own record and how a read goes come from session.h. The original's
// gamer cards (A and X) are left out. Entries: leaderboard_entries.cpp.

#pragma once

#include <cstdint>

#include "network_mode/network_mode.h"

namespace multiplayer::leaderboard {

// The handlers of the screen's machine. `machine` and `dispatcher` are the
// game's addresses of the two, `sp` the caller's stack: what's below it is
// free for the game's functions called from here.
void Open(uint32_t machine);  // message 14
void Start(uint32_t machine, uint32_t sp, const network_mode::Calls& calls);
void Update(uint32_t sp, const network_mode::Calls& calls);
void Draw(uint32_t machine, uint32_t dispatcher, uint32_t sp, const network_mode::Calls& calls);
void DialogClosed(uint32_t machine);  // message 38
void Resume(uint32_t machine);        // message 44: leaves
void Unload(uint32_t sp, const network_mode::Calls& calls);  // message 28
void Unloaded(uint32_t machine, uint32_t dispatcher);

}  // namespace multiplayer::leaderboard
