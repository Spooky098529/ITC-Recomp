// A battle's race on this side of the results: set up from the server's word,
// each round's start on the server's clock, retiring, and the opponent or the
// server gone. Main thread only.

#pragma once

#include <cstdint>

#include "race_hud_object/race_hud_object.h"

namespace multiplayer::race {

// The race that's loading or on is a battle (kind 6, type 8), and not its
// replay. False in the menus and the lobby, though the race data stays.
bool InBattle();
// Its round, from 0: the current stage.
uint8_t Round();

// sub_82269018: the race of RaceSetup, the host's car first on both sides.
// `sp`: the caller's stack pointer.
void SetUp(uint32_t sp, const race_hud_object::Calls& calls);

// --- The start (src/race_states/racers.cpp) ---

// The cars are being put at the round's start.
void StandingStartBegins();
// Each tick once they stand still: true when the countdown starts.
bool CountdownStarts();
bool CountdownEnds();

// --- Ends before the finish ---

// The opponent left or went silent, or the server is lost, with the battle
// not decided yet: the sign-in watch's reason for it, whose dialog says why,
// else 0. The same for a host, who keeps the match: its race is over too.
uint32_t WhyMatchIsLost();

// The game leaves a battle's race that was cut short. The server hides the
// match until its host is back in the lobby or gone: a host whose guest left
// keeps it, and the results screen goes on to one or the other. A ranked match
// the opponent's leaving decided waits for that screen too. In every other case
// the session is left here.
void BattleCutShort();

// The battle can't be paused, so its menu (go on, or retire) opens over the
// running race, and the car gets no input meanwhile.
void AskForMenu();       // the pause button
bool TakeMenuRequest();  // true once for each
void SetMenuOpen(bool open);
bool MenuIsOpen();
// The race is on, with no result yet: when the menu may be open.
bool RoundIsRunning();
// The own car's SP to 0: the race's own check then ends the round on both
// sides, lost for this player.
void Retire();

}  // namespace multiplayer::race
