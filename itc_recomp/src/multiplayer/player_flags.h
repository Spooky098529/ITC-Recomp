// The flags the game has for beside a player's name, for the player_flag
// setting. Shared with the settings window, so nothing else is included here.

#pragma once

#include <cstdint>

namespace multiplayer {

struct PlayerFlag {
  const char* code;  // the setting's value
  const char* name;
  uint8_t region;    // as an Xbox profile has it; sub_8225FFC8 has its picture
};

inline constexpr PlayerFlag kPlayerFlags[] = {
    {"", "None (a globe)", 0},
    {"AU", "Australia", 6},
    {"AT", "Austria", 5},
    {"BE", "Belgium", 8},
    {"CA", "Canada", 16},
    {"CN", "China", 20},
    {"DK", "Denmark", 25},
    {"FI", "Finland", 32},
    {"FR", "France", 34},
    {"DE", "Germany", 24},
    {"HK", "Hong Kong", 39},
    {"IE", "Ireland", 44},
    {"IT", "Italy", 50},
    {"JP", "Japan", 53},
    {"KR", "South Korea", 56},
    {"MX", "Mexico", 71},
    {"NL", "Netherlands", 74},
    {"NZ", "New Zealand", 76},
    {"NO", "Norway", 75},
    {"SG", "Singapore", 91},
    {"ES", "Spain", 31},
    {"SE", "Sweden", 90},
    {"CH", "Switzerland", 18},
    {"TW", "Taiwan", 101},
    {"GB", "United Kingdom", 35},
    {"US", "United States", 103},
};

}  // namespace multiplayer
