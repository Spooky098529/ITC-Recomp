// A race's replay as delta time's own entries: see replay_entries.h.

#include "replays/replay_entries.h"

#include <algorithm>
#include <cstring>

namespace replays {

namespace {

std::vector<ReplayEntry> g_slots[kSlotCount];
bool g_recording = false;
bool g_playing = false;
size_t g_cursor = 0;
// EntryTime's sums for kRace while playing (g_times[i]: entries 0 to i).
std::vector<double> g_times;

std::vector<ReplayEntry>& Of(Slot slot) {
  return g_slots[int(slot)];
}

double Pace(const ReplayEntry& e) {
  if (e.simulated()) {
    return double(e.delta);
  }
  return e.logic() ? 1.0 / 30.0 : 0.0;
}

void PutU32(std::vector<uint8_t>& bytes, uint32_t v) {
  for (int i = 0; i < 4; i++) {
    bytes.push_back(uint8_t(v >> (8 * i)));
  }
}

uint32_t GetU32(const uint8_t* p) {
  return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

}  // namespace

const std::vector<ReplayEntry>& Entries(Slot slot) {
  return Of(slot);
}

void Clear(Slot slot) {
  Of(slot).clear();
  if (slot == Slot::kRace) {
    g_recording = false;
    EndPlayback();
  }
}

void ClearAll() {
  for (int i = 0; i < kSlotCount; i++) {
    Clear(Slot(i));
  }
}

void Copy(Slot to, Slot from) {
  if (to == from) {
    return;
  }
  if (to == Slot::kRace) {
    g_recording = false;
    EndPlayback();
  }
  Of(to) = Of(from);
}

// --- Recording ---

void BeginRecording() {
  EndPlayback();
  Of(Slot::kRace).clear();
  g_recording = true;
}

bool Recording() {
  return g_recording;
}

void Record(const ReplayEntry& entry) {
  if (!g_recording) {
    return;
  }
  std::vector<ReplayEntry>& race = Of(Slot::kRace);
  ReplayEntry e = entry;
  if (!e.has_input()) {
    if (!race.empty()) {
      std::memcpy(e.input, race.back().input, sizeof(e.input));
    } else {
      std::memset(e.input, 0, sizeof(e.input));
    }
  }
  race.push_back(e);
}

void EndRecording() {
  if (!g_recording) {
    return;
  }
  g_recording = false;
  std::vector<ReplayEntry>& race = Of(Slot::kRace);
  // The first logic entry after the last input: the replay's end.
  size_t last_input = race.size();
  for (size_t i = race.size(); i-- > 0;) {
    if (race[i].has_input()) {
      last_input = i;
      break;
    }
  }
  if (last_input == race.size()) {
    return;  // no input: kept whole (nothing to end on)
  }
  for (size_t i = last_input + 1; i < race.size(); i++) {
    if (race[i].logic()) {
      race.resize(i);
      break;
    }
  }
}

void Keep() {
  Of(Slot::kKept) = Of(Slot::kRace);
}

// --- Playback ---

void BeginPlayback() {
  g_recording = false;
  g_cursor = 0;
  const std::vector<ReplayEntry>& race = Of(Slot::kRace);
  g_playing = !race.empty();
  g_times.clear();
  if (!g_playing) {
    return;
  }
  g_times.reserve(race.size());
  double t = 0.0;
  for (const ReplayEntry& e : race) {
    t += Pace(e);
    g_times.push_back(t);
  }
}

void EndPlayback() {
  g_playing = false;
  g_cursor = 0;
  g_times.clear();
}

bool Playing() {
  return g_playing;
}

bool AtEnd() {
  return !g_playing || g_cursor >= Of(Slot::kRace).size();
}

const ReplayEntry* Peek() {
  if (AtEnd()) {
    return nullptr;
  }
  return &Of(Slot::kRace)[g_cursor];
}

size_t Cursor() {
  return g_cursor;
}

void Advance() {
  if (!AtEnd()) {
    g_cursor++;
  }
}

bool InputAhead() {
  if (AtEnd()) {
    return false;
  }
  const std::vector<ReplayEntry>& race = Of(Slot::kRace);
  for (size_t i = g_cursor; i < race.size(); i++) {
    if (race[i].has_input()) {
      return true;
    }
  }
  return false;
}

double EntryTime(size_t index) {
  if (g_times.empty()) {
    return 0.0;
  }
  return g_times[std::min(index, g_times.size() - 1)];
}

PassPlan PlanPass(double now, size_t max_batch) {
  PassPlan plan;
  const ReplayEntry* next = Peek();
  if (next == nullptr) {
    return plan;
  }
  const double due = EntryTime(g_cursor);
  if (due > now) {
    plan.logic = next->logic();
    plan.wait = due - now;
    return plan;
  }
  if (next->logic()) {
    plan.logic = true;
    plan.count = 1;
    return plan;
  }
  const std::vector<ReplayEntry>& race = Of(Slot::kRace);
  const size_t batch = std::max<size_t>(max_batch, 1);
  size_t i = g_cursor;
  while (i < race.size() && plan.count < batch && !race[i].logic() && EntryTime(i) <= now) {
    plan.count++;
    i++;
  }
  return plan;
}

// --- The saved file ---

void Serialize(Slot slot, std::vector<uint8_t>& bytes) {
  const std::vector<ReplayEntry>& entries = Of(slot);
  bytes.reserve(bytes.size() + kHeaderBytes + kEntryBytes * entries.size());
  PutU32(bytes, kMagic);
  PutU32(bytes, kVersion);
  PutU32(bytes, kEntryBytes);
  PutU32(bytes, uint32_t(entries.size()));
  for (const ReplayEntry& e : entries) {
    uint32_t bits = 0;
    std::memcpy(&bits, &e.delta, 4);
    PutU32(bytes, bits);
    bytes.push_back(e.flags);
    bytes.push_back(0);
    bytes.push_back(0);
    bytes.push_back(0);
    bytes.insert(bytes.end(), e.input, e.input + sizeof(e.input));
  }
}

bool Deserialize(Slot slot, std::span<const uint8_t> bytes) {
  if (slot == Slot::kRace) {
    g_recording = false;
    EndPlayback();
  }
  std::vector<ReplayEntry>& entries = Of(slot);
  entries.clear();
  if (bytes.size() < kHeaderBytes) {
    return false;
  }
  const uint8_t* p = bytes.data();
  if (GetU32(p) != kMagic || GetU32(p + 4) != kVersion || GetU32(p + 8) != kEntryBytes) {
    return false;
  }
  const uint64_t count = GetU32(p + 12);
  if (bytes.size() - kHeaderBytes < count * kEntryBytes) {
    return false;
  }
  entries.resize(size_t(count));
  p += kHeaderBytes;
  for (ReplayEntry& e : entries) {
    const uint32_t bits = GetU32(p);
    std::memcpy(&e.delta, &bits, 4);
    e.flags = p[4];
    std::memcpy(e.input, p + 8, sizeof(e.input));
    p += kEntryBytes;
  }
  return true;
}

}  // namespace replays
