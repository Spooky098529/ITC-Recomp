// The menu after the race's replay save pages (docs/functions/race-screens.md):
// see after_race_save.h. Read from the generated code; never seen in play.
// ScreenPages::Go, SaveBuffers::Destroy and AfterRaceMenu::SetUpList (lifted)
// through `calls`, as AfterRaceMenu::ConfirmPage's calls go.

#include "race_screens/after_race_save.h"

#include "base/log.h"
#include "guest.h"
#include "schema/menu_helpers.h"
#include "schema/race_screens.h"

namespace race_screens {

namespace {

constexpr uint64_t kNone = ~uint64_t(0);
constexpr uint32_t kSaveBuffersDestroy = 0x8228F8F8;
constexpr uint32_t kAfterRaceSetUpList = 0x8221B6A0;

using G = schema::RaceScreensGlobals;

// Copied from after_race.cpp (private there).
uint32_t Frame(uint32_t sp, uint32_t bytes) {
  guest::StoreU32(sp - bytes, sp);
  return sp - bytes;
}

// ScreenPages::Go on [0x826D8518], read again at each call.
void Go(const Calls& calls, uint32_t frame, uint32_t lr, uint64_t page, uint64_t transition,
        uint64_t queued) {
  calls.Call(kPagesGo, frame, lr, G::after_pages().address, page, transition, queued);
}

}  // namespace

uint64_t AfterRaceMenuSavePage(uint64_t r4, uint32_t sp, const Calls& calls) {
  ITC_NATIVE_RUNNING("sub_8221A610 AfterRaceMenu::SavePage");
  const uint32_t frame = Frame(sp, 96);
  const int32_t answer = int32_t(uint32_t(RaceDialogUpdate(r4, frame, calls)));
  if (answer == 1) {
    Go(calls, frame, 0x8221A668, 5, 5, 6);
  } else if (answer == 2) {
    Go(calls, frame, 0x8221A648, 1, kNone, kNone);
    calls.Call(kSaveBuffersDestroy, frame, 0x8221A64C);
  }
  return 0;
}

uint64_t AfterRaceMenuSlotPage(uint64_t r4, uint32_t sp, const Calls& calls) {
  ITC_NATIVE_RUNNING("sub_8221B8A8 AfterRaceMenu::SlotPage");
  const uint32_t frame = Frame(sp, 96);
  const int32_t answer = int32_t(uint32_t(RaceDialogUpdate(r4, frame, calls)));
  if (answer == 1) {
    Go(calls, frame, 0x8221B900, 5, 6, kNone);
    calls.Call(kAfterRaceSetUpList, frame, 0x8221B904);
  } else if (answer == 2) {
    calls.Call(kSaveBuffersDestroy, frame, 0x8221B8CC);
    Go(calls, frame, 0x8221B8E4, 1, 8, 2);
  }
  return 0;
}

uint64_t AfterRaceMenuOverwritePage(uint64_t r4, uint32_t sp, const Calls& calls) {
  ITC_NATIVE_RUNNING("sub_8221A680 AfterRaceMenu::OverwritePage");
  const uint32_t frame = Frame(sp, 96);
  if (int32_t(uint32_t(RaceDialogUpdate(r4, frame, calls))) != 0) {
    calls.Call(kSaveBuffersDestroy, frame, 0x8221A69C);
    Go(calls, frame, 0x8221A6B4, 1, 8, 2);
  }
  return 0;
}

}  // namespace race_screens
