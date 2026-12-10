// The confirm dialog's save pages natively (docs/functions/race-screens.md):
// RaceDialog::Notice, WaitDevice, WaitSlot and CheckRoom, the pages 0, 2, 3
// and 4 RaceDialog::Update reaches through the dispatch table (the replay's
// save from the menu after the race, never seen in play), with the replay
// save functions only they call (docs/functions/save-interface.md):
// Replays::CheckRoom, SaveNew, SaveAs and Save. Plain C++ over the
// originals' loads and stores in their order; `sp` is the caller's stack
// pointer (the back chain of the original's frame written there, its
// register saves not). Their entries are in src/hooks/race_screens.cpp.

#pragma once

#include "race_screens/race_screens.h"

#include <cstdint>

namespace race_screens {

// sub_82217E20 RaceDialog::Notice (page 0): +24 counted; after 45 ticks
// with the message 3, or on accept (sound 0) by the message: 2, 10, 12
// Go(5, 1); 3 page 3 and SaveSlots::RequestDevice(0); 7, 11 page 1 (1, then
// 0), the message 6, +20 1. Returns 0.
uint64_t RaceDialogNotice(uint32_t sp, const Calls& calls);
// sub_82218168 RaceDialog::WaitDevice (page 2): after 90 ticks of the
// messages 0 and 9, the slot's state and the save's steps. Returns 0.
uint64_t RaceDialogWaitDevice(uint32_t sp, const Calls& calls);
// sub_822183A8 RaceDialog::WaitSlot (page 3): with a device, page 2 (the
// message 0, +20 2); without, page 1 (the message 8, +20 1). Returns 0.
uint64_t RaceDialogWaitSlot(uint32_t sp, const Calls& calls);
// sub_82218478 RaceDialog::CheckRoom (page 4): the slot's state 1, page 1
// (the message 4); else Replays::CheckRoom(0): 0 page 2 (the message 9)
// and Replays::SaveNew; 2 page 0 (7); 3 page 0 (11) and sub_8228FA58(0).
// Returns 0.
uint64_t RaceDialogCheckRoom(uint32_t sp, const Calls& calls);

// sub_82290040 Replays::CheckRoom: r3 = a player: 3 for no device, 4 not
// ready or pending, else 0 when the device's free bytes are at least
// XContentCalculateSize(1,296,624, 0), or 2.
uint32_t ReplaysCheckRoom(uint32_t player, uint32_t sp, const Calls& calls);
// sub_8228FE40 Replays::Save: r3 = a 36-byte replay record, r4 = the data:
// the file and display names made (sprintf, swprintf), then
// SaveInterface::Save on player 0's slot. Returns Save's r3.
uint64_t ReplaysSave(uint32_t record, uint32_t data, uint32_t sp, const Calls& calls);
// sub_82290530 Replays::SaveNew: the record being saved numbered (the first
// number from 1 not taken, or the count + 1), then Replays::Save (a tail
// call: its frame at `sp`).
uint64_t ReplaysSaveNew(uint32_t sp, const Calls& calls);
// sub_822905A0 Replays::SaveAs: the record being saved's +28 = `number`,
// then Replays::Save (a tail call).
uint64_t ReplaysSaveAs(uint32_t number, uint32_t sp, const Calls& calls);

}  // namespace race_screens
