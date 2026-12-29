// What Xbox Live answered, as fixed values (docs/networking/live-services.md):
// nobody is muted, everyone's skill is a beginner's, the leaderboard is empty
// and every session request succeeds at once. And who is signed in: the
// player's own name and id while the server knows them. Main thread only.
//
// The lifted functions these replace call them (src/lifted/); native code
// calls them directly.

#pragma once

#include <cstdint>
#include <string_view>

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
// sub_821495E8: the battle's leaderboard, empty, read at once. (A failed read
// would stop quick and custom match.)
void ReadBoard();
// sub_822601F0: the own row of the board just read. It never has one, so the
// own record keeps its points, battles and wins; the rank is 0 (none).
void TakeOwnRow();

}  // namespace multiplayer::live
