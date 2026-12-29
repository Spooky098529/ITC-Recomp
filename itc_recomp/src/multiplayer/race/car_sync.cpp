#include "multiplayer/race/car_sync.h"

#include <algorithm>
#include <optional>

#include "base/log.h"
#include "car_physics/vehicle_host.h"
#include "guest.h"
#include "multiplayer/race/car_sync_car.h"
#include "multiplayer/race/car_sync_path.h"
#include "multiplayer/session.h"
#include "schema/ai_drivers.h"
#include "schema/car_physics.h"
#include "schema/car_sounds.h"
#include "schema/vehicle_accessors.h"
#include "schema/minimap.h"
#include "schema/race_setup.h"
#include "schema/race_states.h"
#include "schema/race_world.h"
#include "vehicle_accessors/vehicle_accessors.h"

namespace multiplayer::race {

namespace {

namespace va = vehicle_accessors;

constexpr uint32_t kOpponent = 0x400;            // Race::AddRacer's flag on the other player's car
constexpr uint32_t kResultBytes = 972;           // the progress' entries, one a racer record
constexpr uint32_t kInputRecords = 0x826C5B30;   // pointers, by vehicle

struct RaceCar {
  uint32_t vehicle = 0;  // its address
  schema::VehicleData* car = nullptr;
  schema::CarInputData* input = nullptr;
  uint32_t sp = 0;       // its SP's address
};
struct Cars {
  RaceCar own, opponent;
};

struct Sync {
  uint32_t race = 0;
  uint8_t round = 0;
  PoseClock clock;
  SendTimer timer;
  OpponentPath path;
  OpponentInput input;
  uint32_t sent_sp = net::kFullSp;
  // For the round's line in the log.
  uint32_t received = 0, refused = 0, silences = 0;
  double error_sum = 0, error_most = 0;
  bool silent = false;
};
bool g_battle = false;  // the last race tick was an online battle's
std::optional<Sync> g_sync;  // a round that has a start time and no result

std::optional<Cars> FindCars() {
  const schema::RaceManager manager = schema::RaceWorldGlobals::racers_manager();
  const uint32_t progress = schema::RaceStatesGlobals::progress().address;
  if (manager.address == 0 || progress == 0) {
    return std::nullopt;
  }
  Cars cars;
  const uint32_t count = std::min<uint32_t>(manager.racer_count(), 7);
  for (uint32_t i = 0; i < count; i++) {
    const schema::MinimapRacerEntry entry(guest::LoadU32(manager.racers_address() + 4 * i));
    const uint32_t vehicle = va::VehicleGet(entry.vehicle_index());
    if (vehicle == 0) {
      continue;
    }
    RaceCar car;
    car.vehicle = vehicle;
    car.car = car_physics::HVehicle(vehicle);
    car.input = schema::CarInput(guest::LoadU32(kInputRecords + 4 * (entry.vehicle_index() & 0xFF)))
                    .data();
    car.sp = schema::RaceProgress(progress).e0_sp_address() + kResultBytes * entry.record();
    if (car.car->body == 0 || !car.input) {
      continue;
    }
    ((schema::Vehicle(vehicle).car_flags() & kOpponent) != 0 ? cars.opponent : cars.own) = car;
  }
  if (!cars.own.car || !cars.opponent.car) {
    return std::nullopt;
  }
  return cars;
}

uint8_t CurrentRound() {
  return uint8_t(schema::RaceStatesGlobals::race_data().current_stage());
}

void LogRound(const Sync& s) {
  ITC_LOG_INFO("car sync: race {} round {}: {} updates received, {} refused; the opponent's car off "
               "by {:.2f} m on average and {:.2f} m at most, placed anew {} times, silent {} times",
               s.race, s.round, s.received, s.refused,
               s.received != 0 ? s.error_sum / s.received : 0.0, s.error_most, s.path.snaps(),
               s.silences);
}

// Starts and ends g_sync with the round, or with the session.
void FollowRound() {
  const uint8_t round = CurrentRound();
  const bool on = g_battle && InSession() && Race() != 0 && RoundStartsAt(round) && !ResultOf(round);
  if (g_sync && (!on || g_sync->race != Race() || g_sync->round != round)) {
    LogRound(*g_sync);
    if (const auto cars = FindCars()) {
      // Nobody drives it now: not on into the wall on its last input.
      g_sync->input.Apply(nullptr, 0, *cars->opponent.input, cars->opponent.car);
    }
    g_sync.reset();
  }
  if (on && !g_sync) {
    g_sync.emplace();
    g_sync->race = Race();
    g_sync->round = round;
  }
}

void ReceiveUpdates(Sync& s) {
  const Micros now = ServerNow();
  while (const auto update = NextOpponentUpdate(s.round)) {
    if (!s.path.Receive(*update, now)) {
      if (s.refused++ == 0) {
        ITC_LOG_WARN("car sync: an update of the opponent's car refused (said once a round)");
      }
      continue;
    }
    s.received++;
    // The opponent's horn sounds from here (HornSound::Update).
    for (uint32_t i = 0; i < 18; i++) {
      guest::StoreU8(schema::CarSoundsGlobals::horn_record_address() + i, update->input[i]);
    }
  }
  const bool silent = s.path.heard() && s.path.Coasting(now);
  if (silent != s.silent) {
    s.silent = silent;
    s.silences += silent ? 1 : 0;
    ITC_LOG_INFO("car sync: {}", silent ? "nothing from the opponent: its car coasts"
                                        : "the opponent's updates are back");
  }
}

void SendOwn(Sync& s, const RaceCar& own) {
  if (!s.timer.Due(ServerNow())) {
    return;
  }
  // The server drops an update whose SP rose; before the start it's full.
  if (ServerNow() >= *RoundStartsAt(s.round)) {
    s.sent_sp = std::min(s.sent_sp, uint32_t(std::max(int32_t(guest::LoadU32(own.sp)), 0)));
  }
  net::CarUpdate update;
  update.round = s.round;
  update.at = uint64_t(s.clock.now());
  update.input = WriteInput(*own.input, own.car);
  update.sp = s.sent_sp;
  SetMotion(update, ReadMotion(own.car));
  SendCarUpdate(update);
}

}  // namespace

void CarSyncTick(bool two_cars) {
  g_battle = two_cars;
  FollowRound();
}

void CarSyncBeforeSteps(double seconds) {
  if (!g_sync) {
    return;
  }
  FollowRound();
  if (!g_sync) {
    return;
  }
  Sync& s = *g_sync;
  ReceiveUpdates(s);
  const auto cars = FindCars();
  if (!cars || !s.path.heard()) {
    return;
  }
  const net::CarUpdate* last = s.path.last();
  s.input.Apply(s.path.Coasting(ServerNow()) ? nullptr : last, seconds, *cars->opponent.input,
                cars->opponent.car);
  guest::StoreU32(cars->opponent.sp, last->sp);
}

void CarSyncAfterStep() {
  if (!g_sync) {
    return;
  }
  const auto cars = FindCars();
  if (!cars || cars->own.car->collision_object == 0) {
    return;
  }
  // Only the two cars are in the race: a contact with an object is with the other.
  uint32_t contact =
      schema::CollisionObject(cars->own.car->collision_object).first_contact().address;
  for (int i = 0; contact != 0 && i < 32; i++) {
    if (va::ContactObject(contact) != 0) {
      g_sync->path.NoteTouch(g_sync->clock.now());
      return;
    }
    contact = va::ContactNext(contact, 0xFFFFFFFF);
  }
}

void CarSyncAfterSteps(double seconds, uint32_t frame) {
  if (!g_sync) {
    return;
  }
  Sync& s = *g_sync;
  const Micros now = s.clock.Advance(seconds, ServerNow());
  const auto cars = FindCars();
  if (!cars) {
    return;
  }
  const bool compared = s.path.fresh();
  if (const auto correction = s.path.Step(ReadMotion(cars->opponent.car), now, seconds)) {
    Correct(cars->opponent.vehicle, cars->opponent.car, *correction, frame);
    if (compared && !s.path.fresh()) {
      s.error_sum += s.path.last_error();
      s.error_most = std::max(s.error_most, s.path.last_error());
    }
    if (correction->snap) {
      ITC_LOG_DEBUG("car sync: the opponent's car placed anew, {:.1f} m off", s.path.last_error());
    }
  }
  SendOwn(s, cars->own);
}

bool OwnerSetsSp(uint32_t car_flags) { return g_battle && (car_flags & kOpponent) != 0; }

}  // namespace multiplayer::race
