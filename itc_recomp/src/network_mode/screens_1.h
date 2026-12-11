// The type12-1 unit's hand ports (docs/multiplayer.md, "The netcode made native").
//
// The type 12 mode's screens 3, 8 and 9 (docs/functions/network-mode.md):
// their pages, steps and handlers, and the session search results' property
// readers (sub_8225F078 to sub_82263E20). Plain C++ over the game's memory
// by 360 address; guest calls by address through the dispatch table. Each
// function that calls out takes `sp` (the caller's stack pointer: its frame
// goes below it, as the original's) and `r13` (the thread's block, passed on
// to the callees). Those answering lifted::Result answer the last callee's
// r3 and f1.

#pragma once

#include <cstdint>

#include "lifted/lifted.h"

namespace network_mode::screens1 {

// --- Screen 3 ---
lifted::Result Screen3Run(uint32_t sp, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5, double f1);  // sub_8225F078
uint64_t Screen3Update(uint32_t sp, uint64_t r13);                                                // sub_8225F100

// --- The search results' properties (the results at [0x826C6AB0]+4, 92
// bytes each: +76 the property count, +84 the properties, 24 bytes each with
// the id at +0 and the value at +16; +80 the context count, +88 the
// contexts, 8 bytes each: id, value) ---
void CopyHostName(uint32_t out, uint32_t result_index);       // sub_8225FB88
uint64_t HostXuid(uint32_t result_index);                     // sub_8225FCB8
uint32_t PropertyCarLogo(uint32_t result_index);              // sub_8225FD18
uint32_t ContextGameMode(uint32_t result_index);              // sub_8225FD78
uint32_t PropertyHostSetting(uint32_t result_index);          // sub_8225FDD0
// The low word of property `id`: 0x20000008 (sub_8225FE30), 0x20000004
// (sub_8225FE98), 0x20000005 (sub_8225FF00).
int32_t PropertyLowWord(uint32_t result_index, uint32_t id);
uint32_t Property7(uint32_t result_index);                    // sub_8225FF68
uint32_t SettingToSlot(uint32_t setting);                     // sub_82260170
uint32_t SlotToSetting(uint32_t slot);                        // sub_822601B0

// --- The leaderboards, the picked session, the session's leave ---
uint32_t ReadLeaderboardValues(uint32_t sp, uint64_t r13, uint32_t mode);       // sub_822601F0
lifted::Result StartLeaderboardRead(uint32_t sp, uint64_t r13, uint32_t mode);  // sub_822603D8
uint32_t MakeDefaultCar(uint32_t sp, uint64_t r13, uint32_t car);               // sub_82260468
void SetPickedSession(uint32_t from, uint64_t value16, uint32_t value24);       // sub_82260680
void GetPickedSession(uint32_t to);                                             // sub_822606B8
void NoteError(uint32_t code);                                                  // sub_822606E8
lifted::Result LeaveSession(uint32_t sp, uint64_t r13);                         // sub_82260800
uint32_t OtherPlayerMuted(uint32_t sp, uint64_t r13, uint64_t user);            // sub_82260908

// --- Screen 8 (the rankings) ---
void Screen8ToPage5(uint32_t machine);                                          // sub_822609F0
lifted::Result Screen8ReadRanks(uint32_t sp, uint64_t r13, uint32_t machine);   // sub_82260A30
uint32_t Screen8PageUp(uint32_t machine);                                       // sub_82260AE8
uint32_t Screen8PageDown(uint32_t machine);                                     // sub_82260BC0
uint32_t Screen8Top(uint32_t machine);                                          // sub_82260CB8
uint32_t Screen8Bottom(uint32_t machine);                                       // sub_82260D38
uint32_t Screen8PreviousRead(uint32_t machine);                                 // sub_82260DF0
uint32_t Screen8NextRead(uint32_t machine);                                     // sub_82260E90
uint32_t Screen8OwnRank(uint32_t machine);                                      // sub_82260F58
void Screen8Opened(uint32_t machine);                                           // sub_82261250
lifted::Result Screen8FinishMovie(uint32_t sp, uint64_t r13);                   // sub_822612A0
void Screen8Leave(uint32_t machine, uint32_t dispatcher);                       // sub_822612E0
uint64_t Screen8SetUpMovie(uint32_t sp, uint64_t r13);                          // sub_82261418
uint64_t Screen8WaitForRead(uint32_t sp, uint64_t r13, uint32_t dispatcher);    // sub_822614C0
uint64_t Screen8WaitForNewRead(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher);  // sub_82261600
uint32_t Screen8FadeOut(uint32_t sp, uint64_t r13, uint32_t started);           // sub_82261710
uint64_t Screen8DrawRows(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t first,
                         uint32_t last_before);                                 // sub_822617C0
uint64_t Screen8DrawPlayer(uint32_t sp, uint64_t r13);                          // sub_82261A08
lifted::Result Screen8StartRead(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher);  // sub_82261C20
uint64_t Screen8Enter(uint32_t sp, uint64_t r13, uint32_t machine);             // sub_82261CE8
uint64_t Screen8OnRead(uint32_t sp, uint64_t r13, uint32_t machine);            // sub_82261E38
uint64_t Screen8Input(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher);     // sub_82262040
uint32_t Screen8Open(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started);         // sub_822624C0
uint32_t Screen8Redraw(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started);       // sub_82262678
uint32_t Screen8CursorMoved(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started);  // sub_82262820
lifted::Result Screen8Step(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher,
                           double f1);                                          // sub_82262E10
uint64_t Screen8Update(uint32_t sp, uint64_t r13, uint32_t machine);            // sub_82262F20

// --- Screen 9 (the match status between the two players) ---
void Screen9Set9644(uint32_t machine);                                          // sub_82263058
void Screen9Clear9644(uint32_t machine);                                        // sub_82263068
void Screen9ToPage2(uint32_t machine);                                          // sub_82263078
void Screen9Opened(uint32_t machine);                                           // sub_82263340
lifted::Result Screen9FinishMovie(uint32_t sp, uint64_t r13);                   // sub_82263390
void Screen9Leave(uint32_t machine, uint32_t dispatcher);                       // sub_822633D0
uint32_t Screen9ShowStatus(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started);  // sub_82263508
uint32_t Screen9FadeOut(uint32_t sp, uint64_t r13, uint32_t started);           // sub_82263790
lifted::Result Screen9ItemText(uint32_t sp, uint64_t r13, uint32_t machine);    // sub_82263840
uint64_t Screen9NodesA(uint32_t sp, uint64_t r13);                              // sub_82263920
uint64_t Screen9NodesB(uint32_t sp, uint64_t r13);                              // sub_822639C8
uint64_t Screen9NodesC(uint32_t sp, uint64_t r13);                              // sub_82263A98
uint64_t Screen9Step(uint32_t sp, uint64_t r13, uint32_t machine);              // sub_82263B68
uint64_t Screen9PlayerLeft(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher);  // sub_82263D80
uint32_t Screen9Open(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started);           // sub_82263E20

}  // namespace network_mode::screens1
