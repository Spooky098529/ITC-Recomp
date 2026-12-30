#include "multiplayer/race/results.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>

#include "base/log.h"
#include "guest.h"
#include "helpers/executable.h"
#include "mode_tick/mode_tick.h"
#include "multiplayer/session.h"
#include "schema/race_hud_machine.h"
#include "schema/race_screens_unseen.h"
#include "schema/race_states.h"
#include "track_route/refs.h"
#include "track_route/track_route.h"
#include "vehicle_accessors/vehicle_accessors.h"

namespace multiplayer::race {

namespace {

using Clock = std::chrono::steady_clock;
using Globals = schema::RaceScreensUnseenGlobals;

// How long to wait for a round's result: the original's 900 ticks. The server
// settles a round 3 s after the first report, so this is a lost connection.
constexpr std::chrono::seconds kMostWait{30};

// Where the guest's next start is read from (RaceStart::Place): the route
// position's section and slice, inside the original's packet 23.
constexpr uint32_t kGuestNextStart = 0x826C6B0E;

// The user table's points, battles and wins, a word for each of four slots,
// and the average the results show.
constexpr uint32_t kUserPoints = 0x826C77BC;
constexpr uint32_t kUserBattles = 0x826C77CC;
constexpr uint32_t kUserWins = 0x826C77DC;
constexpr uint32_t kOwnAverage = 0x82816124;

// A race record's SP left: the host's entry, then the guest's.
constexpr uint32_t kHostSp = 788;
constexpr uint32_t kGuestSp = 1760;

struct Settling {
  bool reported = false;
  bool settled = false;
  std::optional<Clock::time_point> since;
};
Settling g_settling;
uint32_t g_last_points = 0;

struct Kept {
  Record record;
  bool read = false;
  bool damaged = false;  // its file is left alone
};
Kept g_kept;

uint32_t RoundRecord(uint32_t round) {
  return vehicle_accessors::RacerRecordsAt(Globals::race_data().results_address(), round);
}

uint32_t OwnSp(uint32_t record, bool host) {
  // A car hit past 0 may have less than none.
  const int32_t sp = int32_t(guest::LoadU32(record + (host ? kHostSp : kGuestSp)));
  return uint32_t(std::clamp(sp, 0, int32_t(net::kFullSp)));
}

Tally CountRounds(bool host) {
  Tally tally;
  tally.rounds = Globals::race_data().results_count();
  for (uint32_t i = 0; i < tally.rounds; i++) {
    const uint32_t record = RoundRecord(i);
    const Outcome outcome =
        OutcomeFor(WinnerOf(schema::RacerResultsRecord(record).finish()), host);
    tally.own_wins += outcome == Outcome::kWon ? 1 : 0;
    tally.opponent_wins += outcome == Outcome::kLost ? 1 : 0;
    tally.own_sp += OwnSp(record, host);
  }
  return tally;
}

// It came from the opponent's game, and indexes the course's route.
bool IsOnRoute(uint32_t position) {
  const track_route::RouteFile file = track_route::RouteFile::OfRoute(track_route::kRoute);
  const uint32_t section = position >> 16;
  const uint32_t slice = position & 0xFFFF;
  return section < 0x8000 && section < file.section_count() &&
         int32_t(slice) < int32_t(int16_t(file.section(section).slice_count()));
}

std::filesystem::path RecordPath() {
  std::error_code error;
  const std::filesystem::path folder = helpers::ExecutableFolder(error);
  return error ? std::filesystem::path() : folder / "multiplayer_record.txt";
}

void ReadKept() {
  if (g_kept.read) {
    return;
  }
  g_kept.read = true;
  const std::filesystem::path path = RecordPath();
  std::error_code error;
  if (path.empty() || (!std::filesystem::exists(path, error) && !error)) {
    return;
  }
  std::ifstream file(path, std::ios::binary);
  const std::string text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  const std::optional<Record> read = file.is_open() ? ReadRecord(text) : std::nullopt;
  if (!read) {
    g_kept.damaged = true;
    ITC_LOG_ERROR("multiplayer: multiplayer_record.txt can't be read: points, wins and battles "
                  "start from 0 and aren't saved until it's fixed or deleted");
    return;
  }
  g_kept.record = *read;
}

void WriteKept() {
  const std::filesystem::path path = RecordPath();
  if (g_kept.damaged || path.empty()) {
    return;
  }
  std::filesystem::path next = path;
  next += ".new";
  bool good = false;
  {
    std::ofstream file(next, std::ios::binary | std::ios::trunc);
    file << RecordText(g_kept.record);
    file.close();
    good = !file.fail();
  }
  std::error_code error;
  if (good) {
    std::filesystem::rename(next, path, error);
  }
  if (!good || error) {
    ITC_LOG_ERROR("multiplayer: multiplayer_record.txt couldn't be written ({})",
                  error ? error.message() : "no room or no access");
  }
}

void BattleOver(bool host, const net::RoundResult& result) {
  const Tally tally = CountRounds(host);
  const uint32_t own_wins = host ? result.host_wins : result.guest_wins;
  const uint32_t opponent_wins = host ? result.guest_wins : result.host_wins;
  if (tally.own_wins != own_wins || tally.opponent_wins != opponent_wins) {
    ITC_LOG_ERROR("multiplayer: the race's records say {} to {}, the server {} to {}",
                  tally.own_wins, tally.opponent_wins, own_wins, opponent_wins);
  }
  ReadKept();
  g_last_points = PointsEarned(tally, g_kept.record.points, Opponent().record.points);
  g_kept.record = AddBattle(g_kept.record, own_wins > opponent_wins, g_last_points);
  WriteKept();
  ShowOwnRecord();
  ITC_LOG_INFO("multiplayer: battle over, {} to {}, {} points earned; now {} points, {} wins in {} "
               "battles",
               own_wins, opponent_wins, g_last_points, g_kept.record.points, g_kept.record.wins,
               g_kept.record.battles);
}

// The server's result takes the place of what this game saw.
Outcome Take(const net::RoundResult& result, uint32_t record_address, bool host) {
  const schema::RacerResultsRecord record(record_address);
  const EndReason reason = ReasonOf(result.winner);
  if (record.finish() != uint32_t(reason)) {
    ITC_LOG_INFO("multiplayer: round {}: this game had end reason {}, the server says {}",
                 result.round, record.finish(), uint32_t(reason));
  }
  record.set_finish(uint32_t(reason));
  // The original's guest cleared the outcome of a draw. NextMessage stops
  // counting wins at a cleared one, so the two games then disagreed on when
  // the battle ended.
  if (record.outcome() == 0) {
    record.set_outcome(1);
  }

  const schema::RaceProgress progress(Globals::net_players().address);
  uint32_t start = result.route_position;
  if (!IsOnRoute(start)) {
    ITC_LOG_ERROR("multiplayer: round {}: the next start {:08X} isn't on the course", result.round,
                  start);
    start = IsOnRoute(progress.kind8_position()) ? progress.kind8_position() : 0;
  }
  progress.set_kind8_position(start);
  guest::StoreU16(kGuestNextStart, uint16_t(start >> 16));
  guest::StoreU16(kGuestNextStart + 2, uint16_t(start));
  if (result.race_over != 0) {
    BattleOver(host, result);
  }
  return OutcomeFor(result.winner, host);
}

}  // namespace

void ResultScreenOpened() {
  g_settling = {};
  if (Globals::race_data().results_count() <= 1) {
    g_last_points = 0;
  }
}

std::optional<Outcome> SettleRound() {
  const uint32_t rounds = Globals::race_data().results_count();
  if (g_settling.settled) {
    return std::nullopt;
  }
  if (!g_settling.since) {
    g_settling.since = Clock::now();
  }
  if (rounds == 0 || rounds > 2u * net::kMostWinsNeeded + 3) {
    return std::nullopt;
  }
  const uint8_t round = uint8_t(rounds - 1);
  const uint32_t record = RoundRecord(round);
  const bool host = IsHost();
  if (!g_settling.reported) {
    // The server closes the connection on a report from before the start.
    const std::optional<net::Micros> start = RoundStartsAt(round);
    if (start && ServerNow() >= *start) {
      g_settling.reported = true;
      const net::Winner winner = WinnerOf(schema::RacerResultsRecord(record).finish());
      const uint32_t sp = OwnSp(record, host);
      const uint32_t next = schema::RaceProgress(Globals::net_players().address).kind8_position();
      ITC_LOG_INFO("multiplayer: round {} ended here: winner {}, own SP {}, next start {:08X}",
                   round, uint32_t(winner), sp, next);
      SendRoundReport(round, winner, sp, next);
    }
  }
  const std::optional<net::RoundResult> result = ResultOf(round);
  if (!result) {
    return std::nullopt;
  }
  g_settling.settled = true;
  return Take(*result, record, host);
}

bool SettlingTookTooLong() {
  return !g_settling.settled && g_settling.since && Clock::now() - *g_settling.since > kMostWait;
}

uint32_t LastPointsEarned() { return g_last_points; }

const Record& OwnRecord() {
  ReadKept();
  return g_kept.record;
}

void ShowOwnRecord() {
  const Record& record = OwnRecord();
  const int32_t signed_in = mode_tick::PlayersSignedInSlot(0);
  const uint32_t slot = signed_in >= 0 && signed_in < 4 ? uint32_t(signed_in) : 0;
  guest::StoreU32(kUserPoints + 4 * slot, record.points);
  guest::StoreU32(kUserBattles + 4 * slot, record.battles);
  guest::StoreU32(kUserWins + 4 * slot, record.wins);
  guest::StoreU32(kOwnAverage, record.battles != 0 ? record.points / record.battles : 0);
}

}  // namespace multiplayer::race
