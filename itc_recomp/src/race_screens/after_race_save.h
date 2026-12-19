// The menu after the race's replay save pages (docs/functions/race-screens.md),
// never seen in play: ported for AfterRaceMenu::Update's dispatch by address
// (docs/archived_docs/known-issues.md, "Calls by address with no dispatch entry"). Each is
// a page handler run with the caller's r4 (RaceDialog::Update's) and `sp`
// the caller's stack pointer; each returns 0 (r3).

#pragma once

#include "race_screens/race_screens.h"

#include <cstdint>

namespace race_screens {

// sub_8221A610 AfterRaceMenu::SavePage (page 2): RaceDialog::Update: 1 ->
// Go(5, transition 5, then 6); 2 -> Go(1) and SaveBuffers::Destroy.
uint64_t AfterRaceMenuSavePage(uint64_t r4, uint32_t sp, const Calls& calls);
// sub_8221B8A8 AfterRaceMenu::SlotPage (page 3): RaceDialog::Update: 1 ->
// Go(5, 6) and SetUpList; 2 -> SaveBuffers::Destroy and Go(1, 8, then 2).
uint64_t AfterRaceMenuSlotPage(uint64_t r4, uint32_t sp, const Calls& calls);
// sub_8221A680 AfterRaceMenu::OverwritePage (page 4): on any answer of
// RaceDialog::Update, SaveBuffers::Destroy and Go(1, 8, then 2).
uint64_t AfterRaceMenuOverwritePage(uint64_t r4, uint32_t sp, const Calls& calls);

}  // namespace race_screens
