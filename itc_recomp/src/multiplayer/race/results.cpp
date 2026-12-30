#include "multiplayer/race/results.h"

#include <algorithm>
#include <chrono>

#include "base/log.h"
#include "guest.h"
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

// A race record's SP left: the host's entry, then the guest's.
constexpr uint32_t kHostSp = 788;
constexpr uint32_t kGuestSp = 1760;

struct Settling {
  bool reported = false;
  bool settled = false;
  std::optional<Clock::time_point> since;
};
Settling g_settling;

uint32_t RoundRecord(uint32_t round) {
  return vehicle_accessors::RacerRecordsAt(Globals::race_data().results_address(), round);
}

uint32_t OwnSp(uint32_t record, bool host) {
  // A car hit past 0 may have less than none.
  const int32_t sp = int32_t(guest::LoadU32(record + (host ? kHostSp : kGuestSp)));
  return uint32_t(std::clamp(sp, 0, int32_t(net::kFullSp)));
}

// It came from the opponent's game, and indexes the course's route.
bool IsOnRoute(uint32_t position) {
  const track_route::RouteFile file = track_route::RouteFile::OfRoute(track_route::kRoute);
  const uint32_t section = position >> 16;
  const uint32_t slice = position & 0xFFFF;
  return section < 0x8000 && section < file.section_count() &&
         int32_t(slice) < int32_t(int16_t(file.section(section).slice_count()));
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
    ITC_LOG_INFO("multiplayer: battle over, {} to {}", host ? result.host_wins : result.guest_wins,
                 host ? result.guest_wins : result.host_wins);
  }
  return OutcomeFor(result.winner, host);
}

}  // namespace

void ResultScreenOpened() { g_settling = {}; }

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

}  // namespace multiplayer::race
