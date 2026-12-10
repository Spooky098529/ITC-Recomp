// The menu after the race's replay list page and its replay save
// (docs/functions/race-screens.md): see after_race_list.h. Read from the
// generated code; never seen in play.

#include "race_screens/after_race_list.h"

#include "base/log.h"
#include "guest.h"
#include "schema/menu_helpers.h"
#include "schema/race_screens.h"
#include "schema/race_states.h"
#include "schema/save_interface.h"
#include "vehicle_accessors/vehicle_accessors.h"

namespace race_screens {

namespace {

constexpr uint64_t kNone = ~uint64_t(0);
constexpr uint32_t kLast = 0xFFFFFFFFu;  // RacerRecords::At's -1: the last record

// The guest calls through their overrides (as kind6_pages.cpp names them).
constexpr uint32_t kSlotState = 0x8228F9E8;           // SaveSlots::State
constexpr uint32_t kSaveBuffersDestroy = 0x8228F8F8;  // SaveBuffers::Destroy
constexpr uint32_t kGetLocalTime = 0x822968B8;

using G = schema::RaceScreensGlobals;

// Copied from after_race.cpp (private there): the frame's back chain.
uint32_t Frame(uint32_t sp, uint32_t bytes) {
  guest::StoreU32(sp - bytes, sp);
  return sp - bytes;
}

uint64_t Go(const Calls& calls, uint32_t frame, uint32_t lr, uint64_t page, uint64_t transition,
            uint64_t queued) {
  return calls.Call(kPagesGo, frame, lr, G::after_pages().address, page, transition, queued);
}

}  // namespace

uint64_t AfterRaceMenuListPage(uint32_t sp, const Calls& calls) {
  ITC_NATIVE_RUNNING("sub_8221B298 AfterRaceMenu::ListPage");
  const uint32_t frame = Frame(sp, 112);
  if (int32_t(G::after_data().unknown_20()) == 1) {
    calls.Call(kSaveBuffersDestroy, frame, 0x8221B2C8);
    Go(calls, frame, 0x8221B2DC, 1, 8, 2);
  }
  if (int32_t(uint32_t(calls.Call(kSlotState, frame, 0x8221B2E4, 0))) == 1) {
    RaceDialogShowSaving(frame, calls);
    Go(calls, frame, 0x8221B304, 4, kNone, kNone);
  }
  calls.Call(kListUpdate, frame, 0x8221B310, G::after_list().address);
  const schema::MenuList list = G::after_list();
  if (int32_t(list.move()) != 0 || list.scroll() != list.scroll_before()) {
    // A move or a scroll: page 5 again with transition 7, sound 4.
    Go(calls, frame, 0x8221B3A4, 5, 7, kNone);
    calls.Call(kMenuSoundPlay, frame, 0x8221B3AC, 4);
    return 0;
  }
  if (int32_t(uint32_t(calls.Call(kListAccepted, frame, 0x8221B334, list.address))) != 0) {
    calls.Call(kMenuSoundPlay, frame, 0x8221B344, 0);
    Go(calls, frame, 0x8221B358, 3, 9, kNone);
    AfterRaceMenuSaveReplay(frame, calls);
    return 0;
  }
  if (int32_t(uint32_t(calls.Call(kListCancelled, frame, 0x8221B368,
                                  G::after_list().address))) == 0) {
    return 0;
  }
  calls.Call(kSaveBuffersDestroy, frame, 0x8221B374);
  Go(calls, frame, 0x8221B388, 1, 8, 2);
  calls.Call(kMenuSoundPlay, frame, 0x8221B3AC, 2);
  return 0;
}

uint64_t AfterRaceMenuSaveReplay(uint32_t sp, const Calls& calls) {
  ITC_NATIVE_RUNNING("sub_8221B0C0 AfterRaceMenu::SaveReplay");
  const uint32_t frame = Frame(sp, 176);
  const uint32_t race = guest::LoadU32(kRaceData);
  const uint32_t selection = ListSelection(G::after_list().address);
  const uint32_t records = schema::RaceData(race).results_address();  // +0x59AE8
  // The slot: the list's scroll (+4) and selection.
  const uint32_t slot = G::after_list().scroll() + selection;
  vehicle_accessors::RacerRecordsAt(records, kLast);  // its answer unused
  // The 36-byte record in the frame: cleared, the replay read, the date and
  // time (GetLocalTime), +24 the race data's +60, +16 the last record's +20.
  const uint32_t record = frame + 80;
  const schema::SaveReplayRecord built(record);
  for (uint32_t k = 0; k < 36; k += 4) {
    guest::StoreU32(record + k, 0);
  }
  const uint32_t replay = guest::LoadU32(kRaceReplay);
  calls.Call(kGetLocalTime, frame, 0x8221B12C, record);
  built.set_course(schema::RaceData(race).record0_place());
  built.set_time(guest::LoadU32(vehicle_accessors::RacerRecordsAt(records, kLast) + 20));
  // By the race kind: +32 a value of the last record, +20 the kind's index.
  switch (int32_t(schema::RaceData(race).kind())) {  // +0xA3AF0
    case 1:
      built.set_result(guest::LoadU32(vehicle_accessors::RacerRecordsAt(records, kLast) + 980));
      built.set_mode(0);
      break;
    case 2:
      built.set_result(guest::LoadU32(vehicle_accessors::RacerRecordsAt(records, kLast) + 3892));
      built.set_mode(1);
      break;
    case 4:
      built.set_result(0);
      built.set_mode(2);
      break;
    case 6:
      built.set_result(guest::LoadU32(vehicle_accessors::RacerRecordsAt(records, kLast) + 3892));
      built.set_mode(3);
      break;
    default:
      break;
  }
  return RaceDialogAskSlot(slot, record, replay, frame, calls);
}

}  // namespace race_screens
