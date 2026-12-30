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

// What went wrong last: with a search, hosting or joining that kFailed, or a
// session that ended by itself (InSession turned false). Kept until the next
// start or LeaveSession.
enum class Trouble : uint8_t {
  kNone,
  kOffline,       // no connection to the server, or it was lost
  kNoAnswer,      // 10 s without one
  kRefused,       // the server wouldn't make the match
  kFull,          // joining
  kGone,          // joining: it isn't there any more
  // The guest's session is over with these; the host's isn't (InSession), only
  // OpponentIsHere turns false: also to be asked for during a race. A ranked
  // race that had started ends the match for both: see RankedOutcome.
  kOpponentLeft,
  kOpponentLost,  // nothing heard from them for too long
  kServer,        // a racer never finished loading (90 s)
};
Trouble WhatWentWrong();

// The three starts go online first when needed. Each fails by itself: no
// time limit of the screens' own is needed.

void SearchStart(const net::Search& search);  // its request number is ignored
Progress SearchProgress();  // kDone with none found too: look at 0x826C6AB0's count
void HostStart(const net::Rules& rules);
void JoinStart(uint32_t result);              // an index into the search's results
Progress HostOrJoinProgress();                // kDone in the lobby (state 0x1000)
// The host's; the guest is no longer ready. `ranked` is ignored: it stays.
void ChangeRules(const net::Rules& rules);
// The car at [0x82816180] + 832. Hosting and joining send it by themselves:
// only for one picked since. The same car again isn't sent.
void SendOwnCar();
void SetReady(bool ready);                    // the guest's; a new car or new rules undo it
void StartRace();                             // the host's; then wait for RaceIsSet
bool RaceIsSet();                             // both: the server sent RaceSetup
// sub_82260800's job. Also after the session ended by itself, once the screen
// has shown why: until then the opponent and the race's words stay readable.
void LeaveSession();

bool InSession();                             // lobby to results; false once it ended by itself
bool IsHost();
bool OpponentIsHere();
bool OpponentIsReady();                       // the guest, on both sides
bool OpponentsCarIsHere();                    // checked, and safe to build
const net::Player& Opponent();

// --- Ranked matches (docs/networking/ranked.md). `Rules` and `Search` say
// whether a match is ranked. ---

bool IsRanked();                              // this session, until LeaveSession
// The own record as the server last said it; zeros before that.
const net::Record& OwnRecord();
// After a ranked race's last RoundResult, or when the opponent left a race
// that had started. The session has ended with it (InSession is false, with
// no Trouble, and no error text). Kept until the next start or LeaveSession,
// as are Opponent(), Race(), Setup() and ResultOf(). OwnRecord may already have
// the match in it.
std::optional<net::RankedResult> RankedOutcome();
// The leaderboard, `count` rows (100 at most) from the rank `first`. Goes
// online when needed, and fails by itself after 10 s; State and WhyFailed say
// whether it was the connection. The same asked again while busy does nothing.
void BoardStart(uint32_t first, uint32_t count);
Progress BoardProgress();
const net::Board& Board();                    // the last one that came

// --- For the race. Rounds count from 0. What the server would close the
// connection for (a round out of turn, a report before the start) isn't sent,
// and logged. ---

uint32_t Race();                              // 0 for none; kept until BackToLobby or LeaveSession
const net::RaceSetup& Setup();
void SendLoaded(uint8_t round);               // once a round; again does nothing
std::optional<net::Micros> RoundStartsAt(uint8_t round);  // the server's clock
// Fills race and number. Dropped outside of the round's RoundStart to its
// RoundResult.
void SendCarUpdate(net::CarUpdate update);
// The opponent's updates of this round, oldest first; late ones are left out.
std::optional<net::CarUpdate> NextOpponentUpdate(uint8_t round);
// Once a round; again does nothing.
void SendRoundReport(uint8_t round, net::Winner winner, uint32_t own_sp, uint32_t route_position);
std::optional<net::RoundResult> ResultOf(uint8_t round);
void BackToLobby();                           // once the race is over or the opponent left

}  // namespace multiplayer
