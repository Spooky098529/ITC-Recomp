// The battle's menu (the type 12 mode's screen 6, movie 38): match type, then
// quick match, custom match, create session or car select, natively in place
// of sub_82265930 to sub_82268720 (docs/networking/menu-and-lobby.md). Quick
// match searches and joins through session.h; the other two open screen 7.
// Ranked matches have a fifth item, the leaderboard (screen 8). The match type
// chosen stays at 0x82816110 for screens 7 and 9.
// Entries: battle_menu_entries.cpp.

#pragma once

#include <cstdint>
#include <string_view>

#include "multiplayer/client.h"
#include "network_mode/network_mode.h"

namespace multiplayer::battle_menu {

// The handlers of the screen's machine. `machine` and `dispatcher` are the
// game's addresses of the two, `sp` the caller's stack: what's below it is
// free for the game's functions called from here.
void Open(uint32_t machine);  // message 12
void Start(uint32_t machine, uint32_t sp, const network_mode::Calls& calls);
void Update(uint32_t machine, uint32_t sp, const network_mode::Calls& calls);
void Draw(uint32_t machine, uint32_t dispatcher, uint32_t sp, const network_mode::Calls& calls);
void DialogClosed(uint32_t machine, uint32_t sp, const network_mode::Calls& calls);  // message 38
void Unload(uint32_t sp, const network_mode::Calls& calls);                          // message 26
void Unloaded(uint32_t machine, uint32_t dispatcher);

// Why there's no connection, for the player. Empty for kNone.
std::u16string_view FailureText(Failure why);

}  // namespace multiplayer::battle_menu
