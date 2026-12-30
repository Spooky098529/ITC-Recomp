// What Xbox Live answered (docs/networking/live-services.md). Fixed values:
// nobody is muted, everyone's skill is a beginner's and every session request
// succeeds at once. From our server: the leaderboard's rows, the own record,
// and who is signed in, the player's own name and id while the server knows
// them. Main thread only.
//
// The lifted functions these replace call them (src/lifted/); native code
// calls them directly.

#pragma once

#include <cstdint>
#include <string_view>

#include "multiplayer/session.h"

namespace multiplayer::live {

// --- Signed in (src/hooks/network.cpp calls it, once a tick) ---

struct Identity {
  std::string_view name;  // ASCII; the first 15 characters are used
  uint64_t xuid = 0;
  uint64_t machine_id = 0;  // what the game tells players apart by
  bool on_live = false;
};
// The one user of the user table (0x826C7670), and their bit in the mask of
// users on Live (0x826C795C): without it the original leaves its online modes
// ("not signed in to Live"). The sign-in watch is told the new name, or it
// would take it for another user and throw the player out.
void SignInAs(const Identity& identity);

// --- The battle's session (0x826C7820) ---

inline constexpr uint32_t kSession = 0x826C7820;

enum class SessionState : uint32_t {
  kNone = 0,
  kCreating = 1,
  kIdle = 2,
  kArbitrating = 4,
  kArbitrated = 5,
  kStarting = 6,
  kRacing = 7,
  kEnding = 8,
  kEnded = 9,
  kModifying = 10,
  kDeleting = 11,
};
// The event the original's poll (sub_8214F160) would have raised with
// sub_8214C320 a few ticks later.
enum class SessionEvent : uint32_t {
  kCreated = 0,
  kArbitrated = 1,
  kStarted = 3,
  kEnded = 5,
  kDeleted = 7,
  kModified = 8,
  kNone = 0xFFFFFFFF,
};
// sub_8214ED30 Session::SetState: a request (creating, arbitrating, starting,
// ending, deleting) is done on return, the state the one after it. The caller
// handles the event. `invited` (creating only): two private slots.
SessionEvent RequestSessionState(uint32_t session, SessionState state, bool invited);
// sub_8214E778 Session::Modify: kNone (and nothing changed) with no session.
SessionEvent ModifySession(uint32_t session, uint32_t flags);
// sub_8214E850, sub_8214E908 (joining) and sub_8214E9C8, sub_8214EB28
// (leaving), local and remote alike: only the slots in use are counted.
void JoinSession(uint32_t session, uint32_t player_record);
void LeaveSession(uint32_t session, uint32_t player_record);

// --- The rest ---

// sub_821492B8: a beginner's skill for each of the player record's users.
void ReadSkill(uint32_t player_record);
// sub_82576EE0 XUserMuteListQuery's answer.
inline constexpr uint32_t kMuted = 0;

// --- Reading the leaderboard ---
//
// One read at a time: a new one takes the last one's place. Its outcome is
// where the original's screens look: the request at 0x826C6080 (997 while
// under way, a negative error at +24 when it failed), and for a page the rows
// at [0x826C6AD4], as XUSER_STATS_READ_RESULTS. Native code asks BoardRead.
// While it's under way, and when it failed, the results are there without rows.
// A read goes online when needed and always ends (30 s at most).
//
// The session reads one thing at a time too: native code that calls its
// BoardStart itself (screens/leaderboard.cpp) and these mustn't overlap.

// sub_821495E8 by rank: the rows from the rank `first` (from 1), 100 at most.
void ReadBoard(uint32_t first = 1);
// sub_822603D8, and sub_821495E8 by player: the rows around the own one. Before
// the menus' searches and the leaderboard; a failed one stops those.
void ReadOwnRow();
// The last read: kNone before the first.
Progress BoardRead();
// sub_822601F0, once a read is done: the own points, battles and wins into the
// user table (0x826C77BC, 0x826C77CC, 0x826C77DC), and the own rank and average
// (0x82816120, 0x82816124). The rank is 0 for someone not on the board.
void TakeOwnRow();
// Ends a read once the server answered. Once a tick, after SessionTick.
void ReadTick();

// ReadTick's work, apart from the session for the unit tests.
struct ReadNews {
  Progress progress = Progress::kNone;
  const net::Board& board;
  const net::Record& own;
  net::Micros now = 0;
};
void EndRead(const ReadNews& news);

}  // namespace multiplayer::live
