// The game's texts that name Microsoft's services, in our words: the original
// says "TrueSkill ranking" for the leaderboard and "Xbox Live" for playing
// online. They're replaced in the game's string file as it's loaded, so every
// screen and dialog that asks for one by its number shows ours.

#pragma once

#include <cstdint>
#include <span>
#include <string_view>

namespace multiplayer {

struct OwnText {
  uint32_t string;  // its number in the game's string files
  std::u16string_view text;
};
std::span<const OwnText> OwnTexts();

// Writes `ours` over the UTF-16 text at `address`, when that names one of the
// services (a translation that doesn't is left alone) and has the room.
// Whether it did.
bool ReplaceText(uint32_t address, std::u16string_view ours);

}  // namespace multiplayer
