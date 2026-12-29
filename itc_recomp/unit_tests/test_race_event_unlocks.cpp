// The final bosses' unlock conditions (src/race_event/conditions.cpp,
// docs/functions/race-event.md): a save with everyone else beaten, as a
// player's at the end of the game, on opponents made from scratch with the
// fields the unlock tests read.
//
// The eight final bosses (ids 392 to 399), as the game's data has them:
// - 392, 393, 396 and 397, an area each: open once the area is cleared
//   (EventCondition::LocationCleared, kind 23). 394 and 395 aren't listed:
//   they're raced along with 393 (its rivals).
// - 398: open once 392, 395, 396 and 397 are beaten (WonAll, kind 17).
// - 399 (kind 5): open once everyone else is beaten.
//
// LocationCleared once counted the unbeaten bosses (kinds 3 to 5) instead of
// the regular opponents (kind 0) and the team leaders (kind 2). Each area's
// boss then waited for itself and none ever opened.

#include "unit_tests/framework.h"

#include "guest.h"
#include "memory/heap.h"
#include "race_event/race_event.h"

#include <cstdint>
#include <string>

namespace unit_tests {
namespace {

constexpr uint32_t kOpponents = 400;
constexpr uint32_t kFirstFinalBoss = 392;
constexpr uint32_t kOpponentBytes = 3008;
constexpr uint32_t kSaveBytes = 0x1F978;
constexpr uint32_t kRecords = 0x199F8;            // the save's opponent records
constexpr uint32_t kSavePointer = 0x826C5B58;     // player 0's save data
constexpr uint32_t kTablesPointer = 0x826C5CA0;   // the data tables' object
constexpr uint32_t kAreaOfLocation = 0x82008D74;  // halfwords, ten locations

constexpr uint32_t kOpen = 1;     // Unlock::State's answers
constexpr uint32_t kWaiting = 2;

enum Kind : uint8_t { kRegular, kSpecial, kLeader, kBoss, kAreaBoss, kLastBoss };

// The boss of each area.
constexpr uint32_t kBossOf[4] = {397, 396, 393, 392};

// The save and the opponents, in place of the game's while a test runs.
class EndOfGame {
 public:
  EndOfGame()
      : save_(memory::Alloc(kSaveBytes, memory::kHeapZeroMemory)),
        tables_(memory::Alloc(64, memory::kHeapZeroMemory)),
        opponents_(memory::Alloc(kOpponents * kOpponentBytes, memory::kHeapZeroMemory)),
        old_save_(guest::LoadU32(kSavePointer)),
        old_tables_(guest::LoadU32(kTablesPointer)) {
    guest::StoreU32(kSavePointer, save_);
    guest::StoreU32(kTablesPointer, tables_);
    guest::StoreU32(tables_ + 16, opponents_);
    // The ten locations each get opponents of every ordinary kind, at levels
    // 1 to 4, and earlier bosses.
    for (uint32_t id = 0; id < kFirstFinalBoss; id++) {
      constexpr Kind kKinds[] = {kRegular, kSpecial, kLeader, kBoss};
      Make(id, kKinds[id / 10 % 4], id % 10, 1 + id / 40 % 4);
      SetWins(id, 1);
    }
    for (uint32_t area = 0; area < 4; area++) {
      Make(kBossOf[area], kBoss, area, 4);
      SetCondition(kBossOf[area], 23, {int32_t(area), -1, -1, -1});
    }
    for (uint32_t id : {394u, 395u}) {
      Make(id, kBoss, 2, 4);
      guest::StoreU8(At(id) + 46, 2);  // never listed
    }
    guest::StoreU16(At(393) + 92, 394);
    guest::StoreU16(At(394) + 92, 395);
    Make(398, kAreaBoss, 9, 4);
    SetCondition(398, 17, {392, 395, 396, 397});
    Make(399, kLastBoss, 0, 4);
  }
  ~EndOfGame() {
    guest::StoreU32(kSavePointer, old_save_);
    guest::StoreU32(kTablesPointer, old_tables_);
    for (uint32_t block : {save_, tables_, opponents_}) {
      memory::Free(block);
    }
  }
  EndOfGame(const EndOfGame&) = delete;
  EndOfGame& operator=(const EndOfGame&) = delete;

  void SetWins(uint32_t id, uint16_t wins) const {
    guest::StoreU16(save_ + kRecords + 12 * id + 2, wins);
  }
  uint32_t State(uint32_t id) const {
    return race_event::UnlockState(At(id), race_event::Guest{});
  }
  Kind KindOf(uint32_t id) const { return Kind(guest::LoadU8(At(id) + 35)); }
  uint32_t AreaOf(uint32_t id) const {
    return guest::LoadU16(kAreaOfLocation + 2 * guest::LoadU8(At(id) + 36));
  }
  void SetLevel(uint32_t id, uint32_t level) const {
    guest::StoreU16(At(id) + 42, uint16_t(level));
  }

 private:
  uint32_t At(uint32_t id) const { return opponents_ + kOpponentBytes * id; }

  // An opponent with no condition (kind 0: always met) and no rivals.
  void Make(uint32_t id, Kind kind, uint32_t location, uint32_t level) const {
    const uint32_t o = At(id);
    guest::StoreU16(o + 0, uint16_t(id));
    guest::StoreU8(o + 34, 48);  // the category (bosses': outside the 48 counted)
    guest::StoreU8(o + 35, kind);
    guest::StoreU8(o + 36, uint8_t(location));
    guest::StoreU16(o + 40, 7);  // every mode
    SetLevel(id, level);
    guest::StoreU8(o + 46, 1);  // listed while locked
    for (uint32_t condition : {48u, 68u, 100u}) {
      StoreCondition(o + condition, 0, {-1, -1, -1, -1});
    }
    for (uint32_t rival : {92u, 94u, 96u}) {
      guest::StoreU16(o + rival, 0xFFFF);
    }
  }
  void SetCondition(uint32_t id, uint16_t kind, const int32_t (&arguments)[4]) const {
    StoreCondition(At(id) + 48, kind, arguments);
  }
  static void StoreCondition(uint32_t at, uint16_t kind, const int32_t (&arguments)[4]) {
    guest::StoreU16(at + 0, 1);  // the answer wanted
    guest::StoreU16(at + 2, kind);
    for (uint32_t k = 0; k < 4; k++) {
      guest::StoreU32(at + 4 + 4 * k, uint32_t(arguments[k]));
    }
  }

  uint32_t save_, tables_, opponents_;
  uint32_t old_save_, old_tables_;
};

std::string Name(uint32_t id) {
  return "opponent " + std::to_string(id);
}

// The whole chain, from a save with only the eight final bosses left.
TEST(unlocks_final_bosses_in_order) {
  const EndOfGame game;
  for (uint32_t boss : kBossOf) {
    CHECK_EQ(game.State(boss), kOpen, Name(boss) + ", its area cleared");
  }
  CHECK_EQ(game.State(398), kWaiting, "398, the areas' bosses unbeaten");
  CHECK_EQ(game.State(399), kWaiting, "399, the other bosses unbeaten");

  for (uint32_t id : {392u, 393u, 394u, 395u, 396u}) {
    game.SetWins(id, 1);
  }
  CHECK_EQ(game.State(397), kOpen, "397, the other areas' bosses beaten");
  CHECK_EQ(game.State(398), kWaiting, "398, one area's boss unbeaten");
  game.SetWins(397, 1);
  CHECK_EQ(game.State(398), kOpen, "398, the areas' bosses beaten");
  CHECK_EQ(game.State(399), kWaiting, "399, 398 unbeaten");
  game.SetWins(398, 1);
  CHECK_EQ(game.State(399), kOpen, "399, everyone else beaten");
}

// Each earlier opponent unbeaten on its own: a regular opponent or a team
// leader keeps its area's boss waiting, and only that one; a special opponent
// or an earlier boss keeps none.
TEST(unlocks_area_boss_waits_for_regulars_and_leaders) {
  const EndOfGame game;
  for (uint32_t id = 0; id < kFirstFinalBoss; id++) {
    game.SetWins(id, 0);
    const Kind kind = game.KindOf(id);
    const bool counts = kind == kRegular || kind == kLeader;
    for (uint32_t area = 0; area < 4; area++) {
      const uint32_t wanted = counts && game.AreaOf(id) == area ? kWaiting : kOpen;
      CHECK_EQ(game.State(kBossOf[area]), wanted,
               Name(kBossOf[area]) + " with " + Name(id) + " (kind " + std::to_string(kind) +
                   ", area " + std::to_string(game.AreaOf(id)) + ") unbeaten");
    }
    game.SetWins(id, 1);
  }
}

// Early saves: with nobody beaten, then half of the earlier opponents, every
// final boss stays locked.
TEST(unlocks_final_bosses_locked_on_early_saves) {
  const EndOfGame game;
  const auto all_waiting = [&](const std::string& save) {
    for (uint32_t id : {392u, 393u, 396u, 397u, 398u, 399u}) {
      CHECK_EQ(game.State(id), kWaiting, Name(id) + ", " + save);
    }
  };
  for (uint32_t id = 0; id < kFirstFinalBoss; id++) {
    game.SetWins(id, 0);
  }
  all_waiting("nobody beaten");
  for (uint32_t id = 0; id < kFirstFinalBoss / 2; id++) {
    game.SetWins(id, 1);
  }
  all_waiting("half beaten");
}

// An unbeaten opponent above the boss's level doesn't count; one at it does.
TEST(unlocks_area_boss_ignores_higher_levels) {
  const EndOfGame game;
  constexpr uint32_t kId = 0;  // a regular opponent of area 0
  game.SetWins(kId, 0);
  game.SetLevel(kId, 4);
  CHECK_EQ(game.State(kBossOf[0]), kWaiting, "an unbeaten opponent at the boss's level");
  game.SetLevel(kId, 5);
  CHECK_EQ(game.State(kBossOf[0]), kOpen, "an unbeaten opponent above the boss's level");
}

}  // namespace
}  // namespace unit_tests
