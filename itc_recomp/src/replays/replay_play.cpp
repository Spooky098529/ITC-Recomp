// A race's replay entries recorded and played in the simulation loop: see
// replay_play.h.

#include "replays/replay_play.h"

#include "base/flags.h"
#include "base/log.h"
#include "frame_pacing/game_messages.h"
#include "frame_pacing/sim_step.h"
#include "guest.h"
#include "replays/replay_entries.h"
#include "schema/car_physics.h"
#include "schema/race_world.h"
#include "track_zones/track_zones.h"
#include "vehicle_accessors/vehicle_accessors.h"

#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <format>
#include <string>
#include <vector>

ITC_FLAG_BOOL(log_replay_steps, false, "ITC",
              "With --delta_time: at a replay's end or exit, log the replay entries played, any "
              "mismatch and the player car's position at a few ticks during the race's recording "
              "and the replay");

namespace replays {

namespace {

using Clock = frame_pacing::Clock;

// The most render-only entries one pass plays (when the replay's frames come
// slower than the race's).
constexpr size_t kMaxBatch = 16;
// Real time over this behind the entries is dropped (a hitch), not caught up.
constexpr double kMaxLag = 0.25;

Clock::duration Seconds(double s) {
  return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(s));
}

// --- Recording: the pass's note ---
bool g_note_valid = false;
ReplayEntry g_note;
uint64_t g_rec_logic = 0;  // logic entries recorded

// --- Playback ---
bool g_session = false;  // a playback began (its end is logged)
bool g_driving = false;
Clock::time_point g_origin{};  // real time at the entries' time 0
bool g_pass_driven = false;
PassPlan g_plan;
// The current pass's entries (from the cursor at its start).
size_t g_pass_first = 0, g_pass_count = 0;
bool g_pass_logic = false;
bool g_pass_consumed = false;  // Tick, the steps or PlayerUpdate took them
bool g_pass_ticked = false;    // the simulation ran on them
bool g_pass_input = false;     // PlayerUpdate took the entry's input
bool g_pass_cut = false;       // RenderOnlyEntriesCut gave them
bool g_anchor_pass = false;    // the pass the replay's anchor ran on
// Checks of the anchor's symmetry (--log_replay_steps): world ticks between
// RaceReplay::RestoreStart and the replay's anchor, and after the race's
// anchor in its own pass (both should be 0: the race goes from SaveStart's
// put-back straight to its timeline).
bool g_restored = false;  // RestoreStart ran, the anchor not yet
uint64_t g_restored_ticks = 0;
bool g_rec_anchor_pass = false;  // the pass the race's anchor ran on
Clock::time_point g_pass_start{};
uint64_t g_play_logic = 0;  // logic entries played

struct Stats {
  uint64_t played = 0, logic = 0, render_only = 0, batched_passes = 0, driven_passes = 0;
  uint64_t dropouts = 0, resumes = 0, skipped = 0, cut = 0;
  uint64_t sim_mismatch = 0, input_missing = 0, input_unexpected = 0, no_entry_input = 0;
  uint64_t record_diff = 0;
};
Stats g_stats;

// The player car's position at a few logic ticks.
struct Sample {
  uint64_t tick = 0;
  float x = 0, y = 0, z = 0;
  bool has_car = false;
};
constexpr std::array<uint64_t, 10> kSampleTicks = {1,   30,   150,  300,  600,
                                                   900, 1800, 3600, 5400, 7200};
std::vector<Sample> g_rec_samples, g_play_samples;

bool LogOn() {
  return ITC_FLAG(log_replay_steps);
}

bool SampleTick(uint64_t tick) {
  for (uint64_t t : kSampleTicks) {
    if (t == tick) {
      return true;
    }
  }
  return false;
}

// The followed car's body position (RaceScene::Update's Racers::Vehicle 0),
// as --log_sim_steps reads it.
Sample ReadSample(uint64_t tick) {
  Sample s;
  s.tick = tick;
  const uint32_t vehicle = track_zones::RacersVehicle(0);
  if (vehicle != 0) {
    const uint32_t body = schema::Vehicle(vehicle).body<schema::View>().address;
    if (body != 0) {
      const uint32_t position = vehicle_accessors::RigidBodyPosition(body);
      s.x = guest::LoadFloat(position + 0);
      s.y = guest::LoadFloat(position + 4);
      s.z = guest::LoadFloat(position + 8);
      s.has_car = true;
    }
  }
  return s;
}

std::string SampleText(const Sample* s) {
  if (s == nullptr) {
    return "-";
  }
  if (!s->has_car) {
    return "(no car)";
  }
  return std::format("({:.3f}, {:.3f}, {:.3f})", s->x, s->y, s->z);
}

const Sample* FindSample(const std::vector<Sample>& samples, uint64_t tick) {
  for (const Sample& s : samples) {
    if (s.tick == tick) {
      return &s;
    }
  }
  return nullptr;
}

void LogSummary() {
  if (!LogOn()) {
    return;
  }
  const Stats& s = g_stats;
  ITC_LOG_INFO("replay steps: the replay ended: {} of {} entries played ({} logic, {} "
               "render-only; {} driven passes, {} batched), {} dropouts, {} resumes, {} "
               "render-only entries skipped, {} stepped at a pause",
               s.played, Entries(Slot::kRace).size(), s.logic, s.render_only, s.driven_passes,
               s.batched_passes, s.dropouts, s.resumes, s.skipped, s.cut);
  ITC_LOG_INFO("replay steps: mismatches: {} simulated or not unlike the race, {} inputs not "
               "taken, {} PlayerUpdate on an entry without input, {} PlayerUpdate with no "
               "entry, {} game records unlike the entries'",
               s.sim_mismatch, s.input_missing, s.input_unexpected, s.no_entry_input,
               s.record_diff);
  for (uint64_t tick : kSampleTicks) {
    const Sample* rec = FindSample(g_rec_samples, tick);
    const Sample* play = FindSample(g_play_samples, tick);
    if (rec == nullptr && play == nullptr) {
      continue;
    }
    std::string distance;
    if (rec != nullptr && play != nullptr && rec->has_car && play->has_car) {
      const double dx = rec->x - play->x, dy = rec->y - play->y, dz = rec->z - play->z;
      distance = std::format(" apart {:.4f}", std::sqrt(dx * dx + dy * dy + dz * dz));
    }
    ITC_LOG_INFO("replay steps: tick {}: recorded {} played {}{}", tick, SampleText(rec),
                 SampleText(play), distance);
  }
}

void ResetPass() {
  g_pass_driven = false;
  g_pass_first = Cursor();
  g_pass_count = 0;
  g_pass_logic = false;
  g_pass_consumed = false;
  g_pass_ticked = false;
  g_pass_input = false;
  g_pass_cut = false;
  g_anchor_pass = false;
}

}  // namespace

// --- The anchors ---

void OnSaveStart() {
  BeginRecording();
  g_note_valid = false;  // the anchor's pass isn't in the timeline
  g_rec_anchor_pass = true;
  g_rec_logic = 0;
  g_rec_samples.clear();
  if (LogOn()) {
    ITC_LOG_INFO("replay steps: recording (pass {})", frame_pacing::GameMessages_PassNumber());
  }
}

void OnSaveEnd() {
  const bool was = Recording();
  EndRecording();
  if (was && LogOn()) {
    ITC_LOG_INFO("replay steps: recorded {} entries ({} logic)", Entries(Slot::kRace).size(),
                 g_rec_logic);
  }
}

void OnRestoreStart() {
  g_restored = true;
  g_restored_ticks = 0;
}

void OnCountdownInReplay() {
  if (!frame_pacing::DeltaTimeOn()) {
    return;
  }
  if (LogOn()) {
    ITC_LOG_INFO("replay steps: {} world ticks between RestoreStart and the replay's anchor{}",
                 g_restored_ticks, g_restored ? "" : " (no RestoreStart seen)");
  }
  g_restored = false;
  frame_pacing::SimStep_ResetForReplay();
  BeginPlayback();
  ResetPass();
  g_anchor_pass = true;  // this pass takes no entry (nor did the race's)
  g_driving = false;     // the first pass consuming entry 0 starts driving
  g_session = Playing();
  g_play_logic = 0;
  g_play_samples.clear();
  g_stats = {};
  if (LogOn()) {
    ITC_LOG_INFO("replay steps: playing {} entries (pass {}){}", Entries(Slot::kRace).size(),
                 frame_pacing::GameMessages_PassNumber(),
                 Playing() ? "" : ": none, the game's own records play");
  }
}

// --- The main loop ---

void OnPassFinished() {
  // Recording: the pass that fed the simulation or took input.
  if (g_note_valid && Recording() &&
      (g_note.flags & (ReplayEntry::kSimulated | ReplayEntry::kInput)) != 0) {
    Record(g_note);
    if (g_note.logic()) {
      g_rec_logic++;
      if (LogOn() && SampleTick(g_rec_logic)) {
        g_rec_samples.push_back(ReadSample(g_rec_logic));
      }
    }
  }
  g_note_valid = false;
  g_rec_anchor_pass = false;

  if (Playing() && (g_pass_count > 0 || g_pass_driven)) {
    if (g_pass_consumed && g_pass_count > 0) {
      const std::vector<ReplayEntry>& entries = Entries(Slot::kRace);
      if (g_pass_logic) {
        const ReplayEntry& e = entries[g_pass_first];
        if (e.simulated() != g_pass_ticked) {
          if (LogOn() && g_stats.sim_mismatch < 10) {
            ITC_LOG_INFO("replay steps: entry {} {} in the race, {} here (pass {})",
                         g_pass_first, e.simulated() ? "simulated" : "didn't simulate",
                         g_pass_ticked ? "simulated" : "didn't",
                         frame_pacing::GameMessages_PassNumber());
          }
          g_stats.sim_mismatch++;
        }
        if (e.has_input() && !g_pass_input) {
          if (LogOn() && g_stats.input_missing < 10) {
            ITC_LOG_INFO("replay steps: entry {}'s input not taken (pass {})", g_pass_first,
                         frame_pacing::GameMessages_PassNumber());
          }
          g_stats.input_missing++;
        }
      }
      for (size_t i = 0; i < g_pass_count; i++) {
        Advance();
      }
      g_stats.played += g_pass_count;
      if (g_pass_logic) {
        g_stats.logic++;
        g_play_logic++;
        if (LogOn() && SampleTick(g_play_logic)) {
          g_play_samples.push_back(ReadSample(g_play_logic));
        }
      } else {
        g_stats.render_only += g_pass_count;
        if (g_pass_count > 1) {
          g_stats.batched_passes++;
        }
      }
      if (g_pass_cut) {
        g_stats.cut += g_pass_count;
      }
      if (!g_driving) {
        // Real time from this pass on: the entries just played were due at
        // its start.
        g_driving = true;
        g_origin = g_pass_start - Seconds(EntryTime(Cursor() - 1));
        g_stats.resumes++;
        if (LogOn() && g_stats.resumes <= 10) {
          ITC_LOG_INFO("replay steps: driving from entry {} (pass {})", Cursor(),
                       frame_pacing::GameMessages_PassNumber());
        }
      }
    } else if (g_pass_driven) {
      // A driven pass that took nothing: the accumulator runs the passes
      // until one consumes its entry.
      g_driving = false;
      g_stats.dropouts++;
      frame_pacing::TimeStep_RestartForReplay();
      if (LogOn() && g_stats.dropouts <= 10) {
        ITC_LOG_INFO("replay steps: entry {} ({}) not consumed: driving left (pass {})",
                     g_pass_first, g_pass_logic ? "logic" : "render-only",
                     frame_pacing::GameMessages_PassNumber());
      }
    }
  }
  if (Playing() && AtEnd()) {
    // The entries ran out: the frame's own delta from the next pass.
    EndPlayback();
    frame_pacing::TimeStep_RestartForReplay();
  }
  if (g_session && !Playing()) {
    LogSummary();
    g_session = false;
    g_driving = false;
  }
  ResetPass();
}

bool Driving() {
  return Playing() && g_driving;
}

bool WaitForDrivenPass(Clock::time_point earliest) {
  frame_pacing::SleepUntil(earliest);
  for (int i = 0; i < 4; i++) {
    const Clock::time_point now = Clock::now();
    double t = std::chrono::duration<double>(now - g_origin).count();
    const double due = EntryTime(Cursor());
    if (t - due > kMaxLag) {
      g_origin = now - Seconds(due);
      t = due;
    }
    g_plan = PlanPass(t + 1e-7, kMaxBatch);
    if (g_plan.count > 0 || Peek() == nullptr) {
      break;
    }
    frame_pacing::SleepUntil(now + Seconds(g_plan.wait));
  }
  g_pass_driven = true;
  g_stats.driven_passes++;
  return g_plan.logic;
}

bool PassDriven() {
  return g_pass_driven && Playing();
}

float OnPassStart(bool logic_pass, Clock::time_point start, float own_delta) {
  g_pass_start = start;
  if (Recording()) {
    g_note = {};
    g_note.delta = own_delta;
    g_note.flags = logic_pass ? ReplayEntry::kLogic : 0;
    g_note_valid = true;
  }
  if (!Playing()) {
    g_pass_driven = false;
    return own_delta;
  }
  g_pass_logic = logic_pass;
  g_pass_first = Cursor();
  g_pass_count = 0;
  if (g_pass_driven) {
    if (logic_pass) {
      g_pass_count = (g_plan.logic && Peek() != nullptr && Peek()->logic()) ? 1 : 0;
    } else {
      g_pass_count = g_plan.count;
    }
  } else if (logic_pass) {
    // On trial: the next logic entry. Render-only entries before it (their
    // steps lost: the world couldn't take them) are passed over.
    size_t skipped = 0;
    while (Peek() != nullptr && !Peek()->logic()) {
      Advance();
      skipped++;
    }
    if (skipped != 0) {
      g_stats.skipped += skipped;
      if (LogOn()) {
        ITC_LOG_INFO("replay steps: {} render-only entries passed over before entry {} (pass "
                     "{})",
                     skipped, Cursor(), frame_pacing::GameMessages_PassNumber() + 1);
      }
    }
    g_pass_first = Cursor();
    g_pass_count = Peek() != nullptr ? 1 : 0;
  }
  if (g_pass_count == 0) {
    // A logic pass with no entry left keeps its own delta (the end); a
    // render-only pass that takes none steps nothing.
    return logic_pass ? own_delta : 0.0f;
  }
  const std::vector<ReplayEntry>& entries = Entries(Slot::kRace);
  if (g_pass_count == 1) {
    return entries[g_pass_first].delta;
  }
  double sum = 0.0;
  for (size_t i = 0; i < g_pass_count; i++) {
    sum += double(entries[g_pass_first + i].delta);
  }
  return float(sum);
}

// --- The simulation ---

void OnWorldTicked() {
  if (g_restored) {
    g_restored_ticks++;
  }
  if ((g_rec_anchor_pass || g_anchor_pass) && LogOn()) {
    ITC_LOG_INFO("replay steps: the world ticked after the {}'s anchor in its pass (pass {})",
                 g_anchor_pass ? "replay" : "race", frame_pacing::GameMessages_PassNumber());
  }
  if (g_note_valid) {
    g_note.flags |= ReplayEntry::kSimulated;
  }
  if (Playing() && g_pass_logic && g_pass_count > 0) {
    g_pass_consumed = true;
    g_pass_ticked = true;
  }
}

void OnRenderOnlySimulated() {
  if (g_note_valid) {
    g_note.flags |= ReplayEntry::kSimulated;
  }
}

bool RenderOnlyEntries(const ReplayEntry** first, size_t* count) {
  if (!Playing()) {
    return false;
  }
  *count = g_pass_logic ? 0 : g_pass_count;
  *first = *count != 0 ? &Entries(Slot::kRace)[g_pass_first] : nullptr;
  return true;
}

bool RenderOnlyEntriesCut(const ReplayEntry** first, size_t* count) {
  if (!Playing() || g_pass_logic || g_pass_consumed) {
    return false;
  }
  const std::vector<ReplayEntry>& entries = Entries(Slot::kRace);
  const size_t from = Cursor();
  size_t n = 0;
  while (from + n < entries.size() && !entries[from + n].logic()) {
    n++;
  }
  if (n == 0) {
    return false;
  }
  g_pass_first = from;
  g_pass_count = n;
  g_pass_cut = true;
  *first = &entries[from];
  *count = n;
  if (LogOn()) {
    ITC_LOG_INFO("replay steps: the world left its ticking state: {} render-only entries from "
                 "{} stepped now (pass {})",
                 n, from, frame_pacing::GameMessages_PassNumber());
  }
  return true;
}

void OnRenderOnlyEntriesPlayed() {
  if (Playing() && g_pass_count > 0) {
    g_pass_consumed = true;
    g_pass_ticked = true;
  }
}

// --- PlayerUpdate ---

void OnInputRecorded(const uint8_t record[20]) {
  if (!g_note_valid || !Recording()) {
    return;
  }
  std::memcpy(g_note.input, record, sizeof(g_note.input));
  g_note.flags |= ReplayEntry::kInput;
}

InputAnswer TakeInput(uint8_t out[20]) {
  if (!Playing()) {
    return InputAnswer::kNotPlaying;
  }
  if (g_pass_logic && g_pass_count == 1) {
    const ReplayEntry& e = Entries(Slot::kRace)[g_pass_first];
    g_pass_consumed = true;
    if (e.has_input()) {
      std::memcpy(out, e.input, sizeof(e.input));
      g_pass_input = true;
      return InputAnswer::kInput;
    }
    if (!InputAhead()) {
      return InputAnswer::kEnd;  // the race's last tick found no record either
    }
    if (LogOn() && g_stats.input_unexpected < 10) {
      ITC_LOG_INFO("replay steps: PlayerUpdate on entry {}, which took no input in the race "
                   "(pass {}): the input in effect",
                   g_pass_first, frame_pacing::GameMessages_PassNumber());
    }
    g_stats.input_unexpected++;
    std::memcpy(out, e.input, sizeof(e.input));
    return InputAnswer::kInput;
  }
  // No entry taken on this pass (the anchor's pass, a render-only one).
  if (!InputAhead()) {
    return InputAnswer::kEnd;
  }
  if (!g_anchor_pass) {
    if (LogOn() && g_stats.no_entry_input < 10) {
      ITC_LOG_INFO("replay steps: PlayerUpdate on a pass with no entry (next {}, pass {}): the "
                   "game's own record",
                   Cursor(), frame_pacing::GameMessages_PassNumber());
    }
    g_stats.no_entry_input++;
  }
  return InputAnswer::kNotPlaying;
}

void CompareGameRecord(const uint8_t game[20], const uint8_t entry[20]) {
  if (std::memcmp(game, entry, 20) == 0) {
    return;
  }
  if (LogOn() && g_stats.record_diff < 10) {
    ITC_LOG_INFO("replay steps: entry {}'s input isn't the game's own record for its tick "
                 "(pass {})",
                 g_pass_first, frame_pacing::GameMessages_PassNumber());
  }
  g_stats.record_diff++;
}

}  // namespace replays
