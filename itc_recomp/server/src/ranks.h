// Ranked matches: every player's points, wins and battles by their key, the
// leaderboard, and each match played. In memory, and in one SQLite file
// (ranks.db) that a thread of its own writes: nothing here waits for the disk.
//
// Points come from net/ranking.h. They never go down, but for Undo.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "multiplayer/net/crypto.h"
#include "multiplayer/net/messages.h"
#include "multiplayer/net/ranking.h"

namespace server {

namespace net = multiplayer::net;

// With this many players, the last on the board makes room for someone new.
constexpr size_t kMostRanked = 100'000;
// Older matches are forgotten; the points they gave stay. About 200 bytes each.
constexpr size_t kMostMatchesKept = 100'000;

// One ranked match that counts, racer 0 the host.
struct RankedMatch {
  struct Side {
    net::Key key{};
    std::string name;
    uint8_t car_maker = 0;
    net::Tally tally;
  };
  std::array<Side, 2> racers;
  net::Winner winner = net::Winner::kDraw;
  bool forfeit = false;  // the loser left: they earn nothing
  uint8_t course = 0;
};

// One kept, for the owner's `matches` command.
struct PastMatch {
  uint64_t number = 0;   // counts from 1, never used again
  int64_t at = 0;        // seconds since 1970
  std::array<std::string, 2> names;
  std::array<uint32_t, 2> points{};
  net::Winner winner = net::Winner::kDraw;
  bool forfeit = false;
  bool undone = false;
};

// For one thread: the server's.
class Ranks {
 public:
  // An empty board when there's no file. nullopt when it's damaged, can't be
  // read or written, or is a newer server's: it's left as it is.
  static std::optional<Ranks> Load(const std::filesystem::path& file);

  Ranks(Ranks&&) noexcept;
  Ranks& operator=(Ranks&&) noexcept;
  ~Ranks();  // writes what isn't yet

  // Zeros for someone who hasn't played. A hidden player's has rank 0.
  net::Record Of(const net::Key& key) const;
  // Counts it: the points each racer earned.
  std::array<uint32_t, 2> Add(const RankedMatch& match, int64_t now_seconds);
  // Their name on the board from now on; nothing for someone who hasn't played.
  // Matches keep the names they were played under.
  void Rename(const net::Key& key, const std::string& name);
  // Another number whenever anyone's points, wins or battles may have changed.
  uint64_t changes() const;
  // Players from rank `first` on, `count` at most. Ties: who got there first.
  std::vector<net::Player> Board(uint32_t first, size_t count) const;
  size_t size() const;  // players on the board

  // Banned players aren't on the board, and nobody's rank counts them. Told
  // again whenever the bans change. Asked about the players there are now, and
  // not kept: call it after the banned player's match has ended, or their
  // first one puts them on the board.
  void Hide(const std::function<bool(const net::Key&)>& hidden);

  // The newest first; `name`: only this player's, without case, all when empty.
  std::vector<PastMatch> Matches(const std::string& name, size_t most) const;
  // Takes a match's points, win and battles back from both. False when there's
  // none with this number, or it was undone before.
  bool Undo(uint64_t number);

 private:
  struct State;
  explicit Ranks(std::unique_ptr<State> state);
  std::unique_ptr<State> state_;
};

}  // namespace server
