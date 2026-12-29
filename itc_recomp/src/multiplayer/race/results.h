// A battle's results: each round reported to the server and settled by its
// answer, and the player's points, wins and battles, kept from battle to
// battle. Main thread only.

#pragma once

#include <cstdint>
#include <optional>

#include "multiplayer/race/results_rules.h"

namespace multiplayer::race {

// The round's result screen opened: nothing reported or settled yet.
void ResultScreenOpened();

// Each pass until it answers. The first reports the round as this game saw
// it; once the server's result is in, the race's record and the next round's
// start take it, and this side's outcome is returned.
std::optional<Outcome> SettleRound();

// SettleRound has waited too long for the server, in real time.
bool SettlingTookTooLong();

// The last battle's points, for the results screen. 0 when it was cut short.
uint32_t LastPointsEarned();

// The player's record, read from its file the first time.
const Record& OwnRecord();
// Writes it where the game's screens read it: the user table's words of the
// player's slot. When going online, and after each battle.
void ShowOwnRecord();

}  // namespace multiplayer::race
