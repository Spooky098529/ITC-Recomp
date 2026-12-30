#include "multiplayer/race/start.h"

#include <chrono>
#include <optional>

#include "base/log.h"
#include "guest.h"
#include "multiplayer/car_data.h"
#include "multiplayer/race/start_timing.h"
#include "multiplayer/session.h"
#include "multiplayer/session_calls.h"
#include "schema/race_setup.h"
#include "schema/race_states.h"
#include "schema/race_world.h"
#include "schema/vehicle_accessors.h"
#include "vehicle_accessors/vehicle_accessors.h"

namespace multiplayer::race {

namespace {

using G = schema::RaceStatesGlobals;

constexpr uint32_t kBattleKind = 6;
constexpr uint32_t kBattleType = 8;
constexpr uint32_t kReplayFlag = 0x80;

// The session's other globals.
constexpr uint32_t kReceivedResult = 0x826C6B0C;  // 255: none
constexpr uint32_t kOwnCar = 0x82816180;          // the car select's data; the car at + 832

// The sign-in watch's reasons, by what its dialog says of the opponent. Both
// then end the battle.
constexpr uint32_t kDisconnected = 5;
constexpr uint32_t kStoppedResponding = 6;

// The callees, by address (through their overrides).
constexpr uint32_t kResetGlobal = 0x821021A8;    // RaceData::ResetGlobal
constexpr uint32_t kStagesClear = 0x82101900;    // Stages::Clear
constexpr uint32_t kRaceSetRoute = 0x82101D38;   // Race::SetRoute
constexpr uint32_t kStagesSetRoute = 0x82101E90; // Stages::SetRoute
constexpr uint32_t kSetEffects = 0x820FF968;     // the race data's +32
constexpr uint32_t kSetTraffic = 0x820FF918;     // the race data's +0x59618
constexpr uint32_t kSetLastStage = 0x820FFAB0;   // the stages' +808: the race ends after them
constexpr uint32_t kCarInit = 0x820CD5D8;        // Car::Init
constexpr uint32_t kCarRefresh = 0x820C4998;     // Car::Refresh
constexpr uint32_t kAddRacer = 0x821017C0;       // Race::AddRacer
constexpr uint32_t kStagesAddRacer = 0x820FFAB8; // Stages::AddRacer
constexpr uint32_t kAddStage = 0x82101828;       // Race::AddStage
constexpr uint32_t kPlaceRacers = 0x82102048;    // Race::PlaceRacers

constexpr uint32_t kWholeCourse = 48;  // SetRoute's location: none of the parking areas
constexpr uint64_t kNewStage = ~uint64_t(0);
constexpr uint32_t kCarRecordBytes = 3936;
constexpr uint32_t kSetUpFrame = 4352;  // a car record at + 256
constexpr uint32_t kResultsEntryBytes = 972;

StartWait g_wait;
bool g_menu_asked = false;
bool g_menu_open = false;

net::Micros LocalNow() {
  return std::chrono::duration_cast<std::chrono::microseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

std::optional<CarBytes> CarAtOwn() {
  const uint32_t select = guest::LoadU32(kOwnCar);
  if (select == 0) {
    return std::nullopt;
  }
  CarBytes bytes;
  for (uint32_t i = 0; i < bytes.size(); i++) {
    bytes[i] = guest::LoadU8(select + 832 + i);
  }
  return bytes;
}

}  // namespace

bool InBattle() {
  const schema::RaceData race = G::race_data();
  return race.address != 0 && G::racers_manager() != 0 && race.kind() == kBattleKind && race.race_mode() == kBattleType &&
         (race.flags() & kReplayFlag) == 0;
}

uint8_t Round() {
  return uint8_t(schema::Stages(G::race_data().stages_address()).current());
}

void SetUp(uint32_t sp, const race_hud_object::Calls& calls) {
  ITC_NATIVE_RUNNING("sub_82269018 (the battle's race set-up)");
  const uint32_t frame = sp - kSetUpFrame;
  guest::StoreU32(frame, sp);
  const net::RaceSetup setup = Setup();
  const uint32_t rounds = 2u * setup.wins_needed + 3;

  calls.Call(kResetGlobal, frame, 0);
  const uint32_t stages = G::race_data().stages_address();
  calls.Call(kStagesClear, frame, 0, stages);
  G::race_data().set_kind(kBattleKind);
  schema::RaceData(G::race_data().address).set_race_mode(kBattleType);
  calls.Call(kRaceSetRoute, frame, 0, setup.course, kWholeCourse);
  calls.Call(kSetEffects, frame, 0, 0);

  const std::optional<CarBytes> own = CarAtOwn();
  const CarBytes* const opponents = OpponentsCar();
  if (Race() == 0 || !own || opponents == nullptr) {
    // Raced with what's there, so nothing below reads a car that isn't:
    // WhyMatchIsLost ends it.
    ITC_LOG_ERROR("multiplayer: a race set up without {}",
                  Race() == 0 ? "the server's word" : !own ? "the own car" : "the opponent's car");
  }
  const CarBytes none{};
  const CarBytes& mine = own ? *own : opponents != nullptr ? *opponents : none;
  const CarBytes& theirs = opponents != nullptr ? *opponents : mine;

  const uint32_t car = frame + 256;
  const double no_value = 0;
  for (uint32_t racer = 0; racer < 2; racer++) {
    const bool is_own = (racer == 0) == IsHost();
    calls.Call(kCarInit, frame, 0, car);
    if (is_own) {
      // The own shift assist: the opponent's isn't sent.
      schema::Car(car).set_unknown_3892(
          guest::LoadU32(vehicle_accessors::SaveDataOf(0) + 129136));
    }
    const CarBytes& bytes = is_own ? mine : theirs;
    for (uint32_t i = 0; i < bytes.size(); i++) {
      guest::StoreU8(car + i, bytes[i]);
    }
    calls.Call(kCarRefresh, frame, 0, car);
    calls.Call(kAddRacer, frame, 0, car, 0, is_own ? 0 : 1, 0, &no_value);
  }
  calls.Call(kSetTraffic, frame, 0, 0);
  calls.Call(kSetLastStage, frame, 0, stages, 1);
  for (uint32_t i = 0; i < rounds; i++) {
    calls.Call(kStagesAddRacer, frame, 0, stages, 0, 2, kNewStage);
    calls.Call(kStagesAddRacer, frame, 0, stages, 1, 2, kNewStage);
    calls.Call(kStagesSetRoute, frame, 0, stages, setup.course, kWholeCourse, kNewStage);
    calls.Call(kAddStage, frame, 0, 0);
  }
  calls.Call(kPlaceRacers, frame, 0);
  g_menu_asked = g_menu_open = false;
  ITC_LOG_INFO("multiplayer: race {} set up as the {}: course {}, {} wins needed, {} rounds at most",
               Race(), IsHost() ? "host" : "guest", setup.course, setup.wins_needed, rounds);
}

void StandingStartBegins() {
  g_wait = {};
  g_menu_asked = g_menu_open = false;
}

bool CountdownStarts() {
  const uint8_t round = Round();
  const std::optional<net::Micros> at = RoundStartsAt(round);
  switch (g_wait.Next(at, ServerNow(), LocalNow())) {
    case StartWait::Step::kSendLoaded:
      ITC_LOG_INFO("multiplayer: race {} round {}: loaded", Race(), round);
      SendLoaded(round);
      return false;
    case StartWait::Step::kCountDown:
      ITC_LOG_INFO("multiplayer: race {} round {}: countdown, {} ms after the server's start",
                   Race(), round, (ServerNow() - *at) / 1000);
      guest::StoreU8(kReceivedResult, 255);
      return true;
    case StartWait::Step::kGiveUp:
      if (G::sign_in_state() == 0) {
        ITC_LOG_ERROR("multiplayer: race {} round {}: no start from the server", Race(), round);
        G::set_sign_in_state(1);
        G::set_sign_in_reason(kStoppedResponding);
      }
      return false;
    case StartWait::Step::kWait:
      return false;
  }
  return false;
}

bool CountdownEnds() {
  return CountdownIsOver(RoundStartsAt(Round()), ServerNow());
}

uint32_t WhyMatchIsLost() {
  if (!InBattle()) {
    return 0;
  }
  if (State() == Online::kYes && InSession() && OpponentIsHere() && Race() != 0) {
    return 0;
  }
  // Decided: the results are shown, whoever has left since.
  const std::optional<net::RoundResult> result = ResultOf(Round());
  if (result && result->race_over != 0) {
    return 0;
  }
  const Trouble why = WhatWentWrong();
  return why == Trouble::kOpponentLost || why == Trouble::kServer ? kStoppedResponding
                                                                  : kDisconnected;
}

void BattleCutShort() {
  if (const std::optional<net::RankedResult> ranked = RankedOutcome()) {
    // Won by the opponent leaving: the results screen shows it, then leaves.
    ITC_LOG_INFO("multiplayer: race {} cut short in round {}, the ranked match decided", Race(),
                 Round());
    return;
  }
  const bool keep = State() == Online::kYes && InSession() && IsHost() && !OpponentIsHere();
  ITC_LOG_INFO("multiplayer: race {} cut short in round {}, the match {}", Race(), Round(),
               keep ? "kept" : "left");
  if (!keep) {
    LeaveSession();
    calls::SetState(3);  // no session: the state left above still reads as a lobby's
  }
}

void AskForMenu() { g_menu_asked = true; }

bool TakeMenuRequest() {
  const bool asked = g_menu_asked;
  g_menu_asked = false;
  return asked;
}

void SetMenuOpen(bool open) { g_menu_open = open; }
bool MenuIsOpen() { return g_menu_open; }

bool RoundIsRunning() {
  return InBattle() && (G::race_data().flags() & 0x20) != 0 && G::progress().address != 0 &&
         G::progress().end() == 0;
}

void Retire() {
  if (!RoundIsRunning()) {
    return;
  }
  ITC_LOG_INFO("multiplayer: race {} round {}: retired", Race(), Round());
  const uint32_t own = IsHost() ? 0 : 1;
  guest::StoreU32(G::progress().e0_sp_address() + kResultsEntryBytes * own, 0);
}

}  // namespace multiplayer::race
