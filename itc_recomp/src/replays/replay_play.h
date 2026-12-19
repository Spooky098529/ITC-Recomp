// A race's replay entries recorded and played in the simulation loop
// (replays/replay_entries.h holds the entries; docs/archived_docs/delta-time.md; only with
// --delta_time, nothing here is called without it).
//
// Recording (the race, from RaceReplay::SaveStart to the replay's start or
// Replay::Keep): each main-loop pass notes what it fed the simulation (its
// delta, whether it was a logic pass, whether RaceWorld::Tick or
// SimStep_BeforeDraw stepped or banked, player 0's input record when
// PlayerUpdate took one), and at its end the pass is recorded when it
// simulated or took input.
//
// Playback (the replay, from RaceStates::OnCountdown with the race data's
// flag 0x80, the anchor): the passes take their deltas from the entries
// instead of the frame's own time. While "driving", each pass plays the
// entries due by real time (replays::PlanPass): a logic pass exactly when
// the next entry is a logic one, else a render-only pass playing the
// render-only entries due, in order, each its own steps. A driven pass that
// consumed nothing (the viewer's pause, a game state the race went through
// on a pass the timeline doesn't hold) leaves driving: the accumulator then
// runs the passes, each logic pass taking the next logic entry on trial,
// and the first pass that consumes its entry starts driving again. The
// entries' end falls back to the frame's own delta.
//
// --log_replay_steps: at the replay's end or exit, the entries played, the
// mismatches and the player car's position at a few ticks during recording
// and playback. Main thread only.

#pragma once

#include <cstddef>
#include <cstdint>

#include "frame_pacing/time_step.h"

namespace replays {

struct ReplayEntry;

// --- The anchors ---

// RaceReplay::SaveStart (the race's countdown): recording from the next pass.
void OnSaveStart();
// RaceReplay::SaveEnd (the replay starting): the race's recording complete.
void OnSaveEnd();
// RaceReplay::RestoreStart (the replay's or the theater's start): for
// --log_replay_steps, the world ticks until the anchor are counted.
void OnRestoreStart();
// RaceStates::OnCountdown with flags 0x80 (the replay's countdown, the
// anchor; a hand edit in lifted/batch_008.cpp's f821643E0): delta time's
// state reset as at SaveStart, playback from the next pass (no entries: the
// game's own records play).
void OnCountdownInReplay();

// --- The main loop (frame_pacing/time_step.cpp) ---

// TimeStep_WaitForPass's start: the pass that just ran is finished (recorded,
// its played entries taken, driving started or left, the end and its log).
void OnPassFinished();
// Whether the coming pass is driven by the entries (in a race, playing,
// driving).
bool Driving();
// A driven pass: sleeps until `earliest` (the frame cap's slot) and the next
// entry's real time, plans the pass and returns whether it's a logic pass.
bool WaitForDrivenPass(frame_pacing::Clock::time_point earliest);
// Whether the coming pass (just planned) is driven: TimeStep_StartPass skips
// the accumulator's bookkeeping.
bool PassDriven();
// TimeStep_StartPass, once the pass's own delta is set: notes the pass for
// recording and, while playing, takes its entries. Returns the delta the
// pass plays (the entries'), or `own_delta` when it takes none.
float OnPassStart(bool logic_pass, frame_pacing::Clock::time_point start, float own_delta);

// --- The simulation (frame_pacing/sim_step.cpp) ---

// RaceWorld::Tick's flag-on path ran on this logic pass (SimStep_NoteWorld).
void OnWorldTicked();
// SimStep_BeforeDraw stepped or banked on this render-only pass.
void OnRenderOnlySimulated();
// While playing: the render-only entries this pass plays (`count` 0 when it
// takes none: nothing steps). False when not playing (the pass's own delta).
bool RenderOnlyEntries(const ReplayEntry** first, size_t* count);
// While playing, on a render-only pass that finds the world out of its
// ticking state (the viewer paused after the logic pass): the render-only
// entries up to the next logic entry, all of them stepped now, as the race
// stepped them before its next tick. False when not playing or none.
bool RenderOnlyEntriesCut(const ReplayEntry** first, size_t* count);
// The entries RenderOnlyEntries or RenderOnlyEntriesCut gave were stepped.
void OnRenderOnlyEntriesPlayed();

// --- PlayerUpdate (racer_controllers.cpp) ---

// The race data's flags 0x20: player 0's record (20 bytes, the guest's byte
// order) as InputRecording::Append takes it.
void OnInputRecorded(const uint8_t record[20]);

enum class InputAnswer {
  kNotPlaying,  // the game's own records (ReplayNextThisTick)
  kInput,       // `out` holds the record to replay
  kEnd,         // none left: the replay's end (the race data's 0x20000)
};
// The race data's flags 0x40, player 0: the record this logic pass replays.
InputAnswer TakeInput(uint8_t out[20]);
// The game's own record for the same tick (InputRecording::Next's), compared
// with the entry's for --log_replay_steps.
void CompareGameRecord(const uint8_t game[20], const uint8_t entry[20]);

}  // namespace replays
