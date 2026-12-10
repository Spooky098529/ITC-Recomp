// The menu after the race's replay list page and its replay save
// (docs/functions/race-screens.md), never seen in play: plain C++ over the
// screen's globals, as the area's other ports (race_screens.h). Ported for
// the pages' dispatch by address (AfterRaceMenu::Update's table), which had
// no entry for them.

#pragma once

#include "race_screens/race_screens.h"

#include <cstdint>

namespace race_screens {

// sub_8221B298 AfterRaceMenu::ListPage (page 5, the replay list), from a
// 112-byte frame: with the data's +20 1, SaveBuffers::Destroy and
// ScreenPages::Go(1, 8, then 2); with SaveSlots::State(0) 1,
// RaceDialog::ShowSaving and Go(4); MenuList::Update; a move or scroll:
// Go(5, 7), sound 4; else accept: sound 0, Go(3, 9), SaveReplay; else back:
// SaveBuffers::Destroy, Go(1, 8, then 2), sound 2. The guest calls through
// `calls` (their overrides). Returns 0.
uint64_t AfterRaceMenuListPage(uint32_t sp, const Calls& calls);

// sub_8221B0C0 AfterRaceMenu::SaveReplay (no arguments), from a 176-byte
// frame: the slot (the list's +4 scroll + MenuList::Selection); a 36-byte
// record at the frame's +80 cleared, GetLocalTime into it (through its
// override), +24 the race data's +60, +16 the last racer record's +20; by
// the race kind (+0xA3AF0) 1: +32 the last record's +980, +20 0; 2: its
// +3892, 1; 4: 0, 2; 6: its +3892, 3; then RaceDialog::AskSlot(slot,
// record, [0x826C5B50]). AskSlot's r3.
uint64_t AfterRaceMenuSaveReplay(uint32_t sp, const Calls& calls);

}  // namespace race_screens
