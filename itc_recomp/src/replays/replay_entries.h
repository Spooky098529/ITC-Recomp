// A race's replay as delta time's own entries (docs/archived_docs/delta-time.md; only with
// --delta_time). With the flag on, the race simulation steps on every
// main-loop pass by GetTimeDelta(), so the game's own replay (player 0's
// input record once a tick, InputRecording::Append and Next) drifts: the
// replay's passes and step lengths follow its own frame timing. Here a
// replay is one entry per main-loop pass of the race's timeline, holding
// what that pass fed the simulation: its delta (the float GetTimeDelta()
// gave it, from which the step count, the step length, the substeps, the
// collision world's share and its owed time, the camera's per-pass step
// and the edge latch all follow), whether it was a logic pass (the 30 Hz
// logic, input, AI and race states, falls on the same entries), and player
// 0's input record in effect (the 20-byte CarInput, changed only on logic
// passes). Playback drives the main loop from the entries: each logic entry
// a logic pass with its delta, render-only entries render-only passes with
// theirs, paced by real time.
//
// The timeline starts at the anchor, the pass after RaceStates::OnCountdown
// (sub_821643E0), which both the race (it calls RaceReplay::SaveStart there)
// and its replay (flags 0x40, after RaceReplay::RestoreStart) go through;
// delta time's own state is reset there identically (part C), and the
// first pass after it is a logic pass on both sides. A pass is recorded
// when it fed the simulation (RaceWorld::Tick's flag-on path ran on a logic
// pass, or SimStep_BeforeDraw stepped or banked on a render-only one) or
// PlayerUpdate's record or replay branch ran in it; passes with neither (the
// pause, fades) aren't, and playback lets the accumulator run them.
//
// Three stores, one per copy of the replay the game keeps (Slot): the
// race's (recorded during the race, played by the replay after it and by
// the theater after Replay::SetUpRace), the kept replay's (Replay::Keep),
// and the save buffer's (Replay::CopyFrom to and from it, the saved file).
// With --delta_time off nothing here is called. Main thread only.

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace replays {

// What one main-loop pass of the race's timeline fed the simulation.
struct ReplayEntry {
  // Bits of `flags`.
  static constexpr uint8_t kLogic = 0x1;      // a logic pass (a 30 Hz tick)
  static constexpr uint8_t kInput = 0x2;      // PlayerUpdate took `input` on it
  static constexpr uint8_t kSimulated = 0x4;  // the simulation ran (or banked) on it

  // The pass's GetTimeDelta() (seconds; 0 for a banked pass), as the float
  // the simulation reads: SimStep_Count(delta) steps of delta / that.
  float delta = 0.0f;
  uint8_t flags = 0;
  // Player 0's input record (CarInput, the guest's byte order) as
  // PlayerUpdate's record branch appends it (before the replay keeps the
  // pad's flags 0xC0 and camera halfword); on entries without kInput, the
  // last one's (the record in effect).
  uint8_t input[20] = {};

  bool logic() const { return (flags & kLogic) != 0; }
  bool has_input() const { return (flags & kInput) != 0; }
  bool simulated() const { return (flags & kSimulated) != 0; }
};

// The replay's copies the game keeps.
enum class Slot : int {
  kRace = 0,        // the race's own (InputRecordings' player 0 recording)
  kKept = 1,        // the kept replay (Replay::Keep, KeptReplay at 0x826C5B50)
  kSaveBuffer = 2,  // the save buffers' replay (SaveBuffers::replay, the file)
};
inline constexpr int kSlotCount = 3;

// A slot's entries.
const std::vector<ReplayEntry>& Entries(Slot slot);
// A slot emptied (and, for kRace, recording and playback stopped).
void Clear(Slot slot);
// Every slot emptied, recording and playback stopped (a mode change out of
// the race, Modes::Tick, beside SimStep_OnModeChange).
void ClearAll();
// `to` = `from`'s entries. Part B: Replay::CopyFrom (sub_821A66A8:
// kSaveBuffer from kKept for the save, kKept from kSaveBuffer after a load)
// and Replay::SetUpRace (sub_82105228: kRace from kKept, the theater).
void Copy(Slot to, Slot from);

// --- Recording (the race; flags 0x20) ---

// Part A: at the anchor in the race, RaceReplay::SaveStart (from
// RaceStates::OnCountdown without flags 0x40): kRace emptied, recording on.
void BeginRecording();
bool Recording();
// Part A: once a pass in the timeline, at the pass's end (the simulation
// and PlayerUpdate noted it: kSimulated, kInput, the input), only while
// Recording(). An entry without kInput gets the last entry's input.
void Record(const ReplayEntry& entry);
// Part A/B: the race's replay is complete: at Replay::Keep (RaceStates::
// OnRaceEnd) or RaceReplay::SaveEnd (RaceStates::ReplaySetUpTick, the
// replay starting), whichever first. Recording off; the entries after the
// last input are trimmed from the first logic entry past it (the replay
// ends, as the original's, on the tick whose PlayerUpdate finds no record).
void EndRecording();
// Part B: at Replay::Keep (sub_82104F68), after EndRecording: kKept = kRace.
void Keep();

// --- Playback (the replay; flags 0x40) ---

// Part A: at the anchor in the replay (RaceStates::OnCountdown with flags
// 0x40): kRace's entries from the start, playback on (with no entries it
// stays off: an old replay, the game's own records play).
void BeginPlayback();
// Part A: playback off (the entries ran out and the replay ended, the
// replay left: RaceStates::AfterReplayTick's step 2, a mode change).
void EndPlayback();
bool Playing();
// Every entry taken (or playback off).
bool AtEnd();
// The next entry, nullptr at the end.
const ReplayEntry* Peek();
// The index of the next entry.
size_t Cursor();
// The next entry taken (Part A: when its pass consumed it).
void Advance();
// Whether an entry with kInput lies at or after the cursor: when none does,
// PlayerUpdate's replay read fails (0x20000, the replay's end).
bool InputAhead();

// The real-time pacing: the replay's timeline is the simulated time, entry
// i due once real time since the anchor reaches the time it brings the
// world to (EntryTime(i): the sum of the paces of entries 0 to i, a pace
// being the delta of a simulated entry, 1/30 for a logic entry that didn't
// simulate, else 0).
double EntryTime(size_t index);

// What the coming pass plays (Part A, TimeStep_WaitForPass while
// Playing() and driving).
struct PassPlan {
  // The coming pass's kind: a logic pass plays one entry (Peek()); a
  // render-only pass plays `count` render-only entries from the cursor,
  // each its own SimStep_Count steps in order (count 0: none due yet).
  bool logic = false;
  size_t count = 0;
  // Seconds of real time until the next entry is due (0 when it's due):
  // the pass may sleep until then.
  double wait = 0.0;
};
// `now`: real time since the anchor, in seconds. A logic entry due gives a
// logic pass; else the render-only entries up to the next logic entry that
// are due (at most `max_batch`; 1 plays one entry a pass); with none due,
// count 0 and the wait until the next.
PassPlan PlanPass(double now, size_t max_batch);

// --- The saved file ---

// The entries' file format: a header of four little-endian words (kMagic,
// kVersion, kEntryBytes, the count), then each entry: the delta's bits
// (u32, little-endian), the flags (u8), three bytes 0, the input's 20
// bytes. kEntryBytes = 28.
inline constexpr uint32_t kMagic = 0x52435449;  // "ITCR"
inline constexpr uint32_t kVersion = 1;
inline constexpr uint32_t kEntryBytes = 28;
inline constexpr uint32_t kHeaderBytes = 16;
// Part B: the slot's entries appended to `bytes` (SaveSlot::WriteFile, a
// replay content: kSaveBuffer).
void Serialize(Slot slot, std::vector<uint8_t>& bytes);
// Part B: the slot's entries from `bytes` (SaveSlot::ReadFile, a replay
// content: kSaveBuffer). False (the slot left empty) for a wrong magic,
// version or entry size, or a short file.
bool Deserialize(Slot slot, std::span<const uint8_t> bytes);

}  // namespace replays
