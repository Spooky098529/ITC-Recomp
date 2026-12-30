// A battle's results: each round reported to the server and settled by its
// answer. Points, wins and battles are the server's (session.h's OwnRecord).
// Main thread only.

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

// The results screen's mark, for its lifted steps (batch_037.cpp, batch_038.cpp).
bool MarkIsWon();
bool MarkIsLost();

}  // namespace multiplayer::race
