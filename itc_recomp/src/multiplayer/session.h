// The battle's session as the game sees it: takes client.h's events, keeps the
// game's own globals as the original's screens and race read them (the state
// word 0x826C6AA8, the user table, peers, rules, search results; see
// docs/networking/), and answers what Xbox Live did with fixed values. It
// replaces the original's network manager (0x82148000 to 0x82150000) and its
// session code. Main thread only.

#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "multiplayer/client.h"

namespace multiplayer {

// Once a game tick, where Network::Update (sub_8214E268) ran.
void SessionTick();

// --- For the screens. Each starts something; the state word, the error text
// and these answers say how it goes. ---

enum class Progress : uint8_t { kNone, kBusy, kDone, kFailed };

void SearchStart(const net::Search& search);  // its request number is ignored
Progress SearchProgress();  // kDone with none found too: look at 0x826C6AB0's count
void HostStart(const net::Rules& rules);
void JoinStart(uint32_t result);              // an index into the search's results
Progress HostOrJoinProgress();                // kDone in the lobby (state 0x1000)
void ChangeRules(const net::Rules& rules);    // the host's
void SendOwnCar();                            // the car at [0x82816180] + 832
void SetReady(bool ready);                    // the guest's
void StartRace();                             // the host's; then wait for RaceIsSet
bool RaceIsSet();                             // both: the server sent RaceSetup
void LeaveSession();                          // sub_82260800's job

bool InSession();
bool IsHost();
bool OpponentIsHere();
bool OpponentIsReady();
bool OpponentsCarIsHere();                    // checked, and safe to build
const net::Player& Opponent();

// --- For the race. ---

uint32_t Race();                              // 0 for none
const net::RaceSetup& Setup();
void SendLoaded(uint8_t round);
std::optional<net::Micros> RoundStartsAt(uint8_t round);  // the server's clock
void SendCarUpdate(net::CarUpdate update);    // fills race and number
// The opponent's updates of this round, oldest first; late ones are left out.
std::optional<net::CarUpdate> NextOpponentUpdate(uint8_t round);
void SendRoundReport(uint8_t round, net::Winner winner, uint32_t own_sp, uint32_t route_position);
std::optional<net::RoundResult> ResultOf(uint8_t round);
void BackToLobby();

}  // namespace multiplayer
