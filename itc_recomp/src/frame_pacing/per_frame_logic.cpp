// Game logic that the game runs from its Draw message, counting frames.
//
// On the original hardware every Draw was a 30 Hz tick, so this logic counts
// ticks; render-only passes (see game_messages.h) draw several times a tick
// and would run it several times faster. Each function here skips its logic
// on render-only passes. Found with --find_per_frame_state.

#include "base/int_hash.h"
#include "base/unreached.h"
#include "game_messages.h"
#include "frame_pacing/per_frame_logic.h"
#include "frame_pacing/sim_step.h"
#include "frame_pacing/time_step.h"
#include "lifted/names.h"
#include "lifted/entries.h"
#include "lifted/originals.h"
#include "hooks/native_entry.h"
#include "guest.h"
#include "native/renderer.h"
#include "course_scenery/course_scenery.h"
#include "debug/frame_state_diff.h"
#include "debug/pause_movie_log.h"
#include "hooks/camera_modes.h"
#include "hooks/cameras.h"
#include "hooks/car_draw.h"
#include "hooks/minimap.h"
#include "hooks/lifted_call.h"
#include "hooks/mode_tick.h"
#include "hooks/race_hud.h"
#include "hooks/ui_movies.h"
#include "memory/handles.h"
#if defined(ITC_MODDING_ENABLED)
#include "mods/ui.h"
#endif
#include "race_overlays/race_overlays.h"
#include "race_overlays/updates.h"
#include "schema/game_modes.h"
#include "schema/car_physics.h"
#include "schema/race_overlays.h"
#include "vehicle_accessors/vehicle_accessors.h"
#include "sprites/world_sprites.h"

#include "base/flags.h"

#include "base/log.h"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <tuple>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "lifted/sdk.h"

ITC_FLAG_DECLARE(bool, native_modes_tick);
ITC_FLAG_BOOL(native_world_sprites, true, "ITC",
              "Run the world-space sprites' recorders (Sprite::Record sub_821281A8, the marker "
              "above opponents, and SpriteList::Record sub_82128750, the light trails; "
              "docs/functions/sprites.md) natively inside their wraps instead of "
              "through the translated code (their command list calls through the overrides "
              "and wraps; render-path code, checked by frame dumps)");
ITC_FLAG_DECLARE(bool, native_course_scenery);
ITC_FLAG_DECLARE(bool, log_pause_movie);
ITC_FLAG_DECLARE(bool, native_car_draw);
ITC_FLAG_BOOL(per_tick_blink_timers, true, "ITC",
              "Advance the car blink timers once per tick on render-only passes");
ITC_FLAG_BOOL(per_tick_ui_movies, true, "ITC",
              "Advance UI movies once per tick on render-only passes");
ITC_FLAG_BOOL(per_tick_ui_movie_tracks, true, "ITC",
              "On render-only passes, don't apply UI movies' animation tracks that add "
              "to a value the update doesn't put back (they moved ~5x as far: the pause "
              "sub-menus' arrow)");
ITC_FLAG_BOOL(per_tick_changed_ui_movies, true, "ITC",
              "On render-only passes, draw UI movies changed since the logic pass "
              "without advancing them (the pause sub-menus' arrow)");
ITC_FLAG_BOOL(per_tick_texture_animations, true, "ITC",
              "Advance texture animations (flashing lights) once per tick on "
              "render-only passes");
ITC_FLAG_BOOL(per_tick_minimap_blink, true, "ITC",
              "Advance the minimap's blink clock once per tick on render-only passes");
ITC_FLAG_BOOL(per_tick_play_time, true, "ITC",
              "Count play time once per tick on render-only passes");
ITC_FLAG_BOOL(log_replays, false, "ITC",
              "Log how replays from the logic pass's state went, every 2 s");
ITC_FLAG_DECLARE(bool, car_light_trails);
ITC_FLAG_BOOL(log_light_trails, false, "ITC",
              "With --delta_time: log on every race pass the first car's light trail head "
              "(ParticlesB: its newest particle's and, on render-only passes, the added one's "
              "distance to the lamp), and once a second the first car's first red trail "
              "(ParticlesC: live entries, the newest's gap to the light by pass type, the scale)");

// Blink timers (r3 = timer set, from the car's draw, sub_820DDE58): adds one
// to each of four frame counters (+8, +16, +24, +32, 64-bit) and resets each
// past its duration. Drives the flashing sprites above cars.
// The advance itself natively under --native_car_draw (src/car_draw/; its
// native caller honors the skip through hooks::CarDrawBlinkTimersHeld).
ITC_NATIVE_ENTRY_ALWAYS(820DC958) {
  
  if (hooks::CarDrawBlinkTimersHeld()) {
    return;
  }
  if (ITC_FLAG(native_car_draw)) {
    hooks::CarDrawBlinkTimersAdvance(ctx);
    return;
  }
  lifted::original::c820DC958(ctx);
}

// Texture animations (sub_820F11A8, from the draw step part sub_820F6068):
// advances every flipbook animation in the set at r3+1060 (sub_82146B20,
// one sub_82146AC0 each). Drives the flashing building lights; the light
// groups pick their frame's texture with sub_82146B80.
ITC_NATIVE_ENTRY_ALWAYS(820F11A8) {
  
  if (frame_pacing::GameMessages_IsRenderOnlyPass() &&
      ITC_FLAG(per_tick_texture_animations)) {
    return;
  }
  // The advance itself is the course scenery's (src/course_scenery/).
  if (ITC_FLAG(native_course_scenery)) {
    ctx.r3.u64 = course_scenery::AdvanceTextureAnimations(ctx.r3.u32);
    return;
  }
  lifted::original::c820F11A8(ctx);
}

// Minimap blink clock (sub_820F5740, from the draw step part sub_820F6068):
// after drawing, adds one to 0x826C5AA4, which wraps after 4 and then adds
// one to 0x826C5AA8, which wraps after 5. 0x826C5AA8 is the phase of the
// player's triangle flashing where it overlaps other cars' on the minimap.
// On a render-only pass, both are put back after the call, so it draws with
// the logic pass's phase and the clock advances once per tick.
// Minimap::Draw's body is native under --native_minimap (src/minimap/draw.cpp,
// hooks::MinimapDraw), inside the same wrap.
namespace {
void MinimapDrawBody(lifted::Regs& ctx) {
  if (hooks::MinimapDrawNative()) {
    // (the caller's r24: diagnostic only, not carried)
    hooks::MinimapDraw(ctx, 0);
  } else {
    lifted::original::c820F5740(ctx);
  }
}
}  // namespace

ITC_NATIVE_ENTRY_ALWAYS(820F5740) {
  constexpr uint32_t kBlinkFrames = 0x826C5AA4, kBlinkPhase = 0x826C5AA8;
  if (!frame_pacing::GameMessages_IsRenderOnlyPass() || !ITC_FLAG(per_tick_minimap_blink)) {
    MinimapDrawBody(ctx);
    return;
  }
  uint32_t frames = guest::LoadU32(kBlinkFrames);
  uint32_t phase = guest::LoadU32(kBlinkPhase);
  MinimapDrawBody(ctx);
  guest::StoreU32(kBlinkFrames, frames);
  guest::StoreU32(kBlinkPhase, phase);
}

// Play time (sub_82107910, Modes::Tick, from Draw): adds one to the frame
// counter at 0x826C5B90, which sub_821109B8 turns into hours, minutes and
// seconds at 30 a second. On a render-only pass, take the one back first, so
// the counter advances once per tick and the call sees the logic pass's
// value. The tick's work: its plain C++ (src/mode_tick/modes_tick.h) with
// --native_modes_tick, else the original.
ITC_NATIVE_ENTRY_ALWAYS(82107910) {
  
  constexpr uint32_t kPlayTimeFrames = 0x826C5B90;
  if (frame_pacing::GameMessages_IsRenderOnlyPass() && ITC_FLAG(per_tick_play_time)) {
    guest::StoreU32(kPlayTimeFrames, guest::LoadU32(kPlayTimeFrames) - 1);
  }
  if (ITC_FLAG(native_modes_tick)) {
    hooks::ModesTickSteps(ctx);
  } else {
    lifted::original::c82107910(ctx);
  }
}

// Calls whose animation state and drawing are one: on a render-only pass,
// replay the call from the state its object had before the logic pass's same
// call, then put back the state after it. It draws what the logic pass drew,
// and the state advances once per tick. Calls are matched by object and by
// order within the pass (an object can be drawn once per view). If the
// object changed since the logic pass, or the logic pass had no such call,
// the call runs from the object's current state, which is then put back.
namespace {
// What the last ReplayFromLogicPass::Run did, for --log_pause_movie.
const char* g_replay_outcome = "";
int g_replay_occurrence = -1;

class ReplayFromLogicPass {
 public:
  ReplayFromLogicPass(const char* name, uint32_t bytes) : name_(name), bytes_(bytes) {}

  template <typename Call>
  void Run(uint32_t object, Call&& call) {
    uint64_t pass = frame_pacing::GameMessages_PassNumber();
    if (pass != pass_) {
      pass_ = pass;
      occurrences_.clear();
    }
    Key key{object, occurrences_[object]++};
    g_replay_occurrence = key.occurrence;
    // A movie in host memory (E5 step 5) is its handle's object: its bytes
    // saved and put back as they are kept there.
    uint8_t* state = memory::IsHandle(object)
                         ? static_cast<uint8_t*>(memory::HandleObject(object))
                         : guest::Pointer(object);
    if (!frame_pacing::GameMessages_IsRenderOnlyPass()) {
      States& states = states_[key];
      g_replay_outcome = "logic pass";
      states.before.assign(state, state + bytes_);
      call();
      states.after.assign(state, state + bytes_);
      return;
    }
    auto it = states_.find(key);
    if (it == states_.end() || it->second.after.size() != bytes_) {
      Count("no logic pass state", -1);
      g_replay_outcome = "no logic pass state";
      CallFromCurrentState(state, call);
      return;
    }
    if (std::memcmp(state, it->second.after.data(), bytes_) != 0) {
      int first = 0;
      while (state[first] == it->second.after[first]) {
        first++;
      }
      Count("changed since the logic pass", first);
      g_replay_outcome = "changed since the logic pass";
      CallFromCurrentState(state, call);
      return;
    }
    Count("replayed", -1);
    g_replay_outcome = "replayed";
    std::memcpy(state, it->second.before.data(), bytes_);
    call();
    std::memcpy(state, it->second.after.data(), bytes_);
  }

  // The object changed after the logic pass's call (an animation started
  // by code later in that pass: the pause sub-menus' arrow), or has no call
  // there to match: run from the state it has now and put that back, so it
  // still advances once a tick (--per_tick_changed_ui_movies; without it the
  // call just runs, advancing on every pass).
  template <typename Call>
  void CallFromCurrentState(uint8_t* state, Call&& call) {
    if (!ITC_FLAG(per_tick_changed_ui_movies)) {
      call();
      return;
    }
    current_.assign(state, state + bytes_);
    call();
    std::memcpy(state, current_.data(), bytes_);
  }

  void Count(const char* outcome, int offset) {
    if (!ITC_FLAG(log_replays)) {
      return;
    }
    counts_[{outcome, offset}]++;
    auto now = std::chrono::steady_clock::now();
    if (now - last_log_ < std::chrono::seconds(2)) {
      return;
    }
    last_log_ = now;
    for (const auto& [key, n] : counts_) {
      ITC_LOG_INFO("replay {}: {} {} (first differing byte +{:X})", name_, key.first, n,
                   key.second);
    }
    counts_.clear();
  }

 private:
  struct Key {
    uint32_t object;
    int occurrence;
    bool operator==(const Key&) const = default;
  };
  struct KeyHash {
    size_t operator()(const Key& k) const { return (size_t(k.object) << 8) ^ size_t(k.occurrence); }
  };
  struct States {
    std::vector<uint8_t> before, after;
  };
  const char* name_;
  uint32_t bytes_;
  uint64_t pass_ = ~0ull;
  std::map<std::pair<std::string, int>, int> counts_;
  std::chrono::steady_clock::time_point last_log_{};
  std::unordered_map<Key, States, KeyHash> states_;
  std::unordered_map<uint32_t, int, base::IntHash> occurrences_;
  std::vector<uint8_t> current_;
};

// UI movies (sub_8211D2F8 with r4 = 0 advances a frame and draws; the HUD,
// including the race start countdown). Furthest field used: ~+0x96C8.
ReplayFromLogicPass g_ui_movies("UI movies", 0xA000);

}  // namespace

namespace {
// The update's work: natively with --native_ui_movies (src/hooks/ui_movies.cpp).
ITC_REGS_STEP(UpdateUiMovie) {
  if (ctx.r4.u32 != 0 || !ITC_FLAG(per_tick_ui_movies)) {
    ui_movies_hooks::Update(ctx);
    return;
  }
  g_ui_movies.Run(ctx.r3.u32, [&] { ui_movies_hooks::Update(ctx); });
}
}  // namespace

// UI movie animation tracks: each movie update applies every playing
// animation (sub_825A08E0, keyframe interpolation at the animation's time),
// and sub_825A0548 writes one track's value into its node, outside the bytes
// the replay restores. A track whose descriptor's byte +8 is 0 adds its
// value to the node instead of setting it. Most nodes are put back to the
// movie's rest pose at the end of the update (sub_82119B80, from 8211D7CC),
// so their adds start again from it every update; skipping those on
// render-only passes drew the rest pose there (the arrow ghosting between
// its slide and its rest position). Adds on values the update doesn't put
// back were applied again on every render-only update: at 144 fps the pause
// sub-menus' arrow slid ~5x as far, off its item. So on a logic pass each
// adding track's target is noted as put back or not (its value at the end
// of the update is the one before the track), and on render-only passes
// only adds on targets not seen put back are skipped.
//
// sub_825A0548: r3 = the node, r4 = the track, whose word +0 is a property
// id; the property's descriptor (from sub_8259FE68) is entry id of a 12-byte
// table at 0x82970C28, filled on first use (byte 0x82970C20 set): +0 the node
// offset, +4 the type (0 float, 1 and 2 integer, 3 and up write nothing),
// byte +8 set (non-zero) or add (0), byte +9 indirect. The one word written
// is node + offset, plus, when indirect, sub_8259D600([node + 112], [track +
// 12]) = 16 * ([node + 112] + 2 * ([track + 12] + 4)).
namespace {
uint32_t g_ui_movie = 0;  // the UI movie being updated, for --log_pause_movie
constexpr uint32_t kTrackPropertiesReady = 0x82970C20;
constexpr uint32_t kTrackProperties = 0x82970C28;
constexpr uint32_t kTrackPropertyCount = 64;

struct AddedTarget {
  uint32_t target, before, property;
};
// The adding tracks' targets of each UI movie update in progress (updates
// can nest), with their values before the track; null outside an update.
std::deque<std::vector<AddedTarget>> g_added_by_depth;
size_t g_update_depth = 0;
std::vector<AddedTarget>* g_added = nullptr;
// Targets of adding tracks the last logic pass's update put back.
std::unordered_set<uint32_t, base::IntHash> g_put_back_targets;

uint32_t TrackTarget(uint32_t node, uint32_t track, uint32_t descriptor) {
  uint32_t target = node + guest::LoadU32(descriptor);
  if (guest::LoadU8(descriptor + 9) != 0) {
    target += 16 * (guest::LoadU32(node + 112) +
                    2 * (guest::LoadU32(track + 12) + 4));
  }
  return target;
}

// At the end of a logic pass's update: a target is put back when it holds
// its value from before its first track in the update (walked from the
// end, so that track decides).
void NotePutBackTargets(uint32_t movie, const std::vector<AddedTarget>& added) {
  for (auto it = added.rbegin(); it != added.rend(); ++it) {
    bool put_back = guest::LoadU32(it->target) == it->before;
    bool changed = put_back ? g_put_back_targets.insert(it->target).second
                            : g_put_back_targets.erase(it->target) != 0;
    if (changed && ITC_FLAG(log_pause_movie)) {
      debug::PauseMovieLog_PutBack(movie, it->property, it->target, put_back);
    }
  }
}
}  // namespace

ITC_NATIVE_ENTRY_ALWAYS(825A0548) {
  
  if (guest::LoadU8(kTrackPropertiesReady) == 0) {
    ui_movies_hooks::ApplyTrack(ctx);
    return;
  }
  uint32_t node = ctx.r3.u32, track = ctx.r4.u32;
  uint32_t property = guest::LoadU32(track);
  uint32_t descriptor = kTrackProperties + 12 * property;
  bool adds = property < kTrackPropertyCount && guest::LoadU8(descriptor + 8) == 0;
  uint32_t type = property < kTrackPropertyCount ? guest::LoadU32(descriptor + 4) : 3;
  bool noted = adds && g_added != nullptr;
  bool log = ITC_FLAG(log_pause_movie) && debug::PauseMovieLog_TracksWanted();
  if (type >= 3 || (!noted && !log)) {
    ui_movies_hooks::ApplyTrack(ctx);
    return;
  }
  uint32_t target = TrackTarget(node, track, descriptor);
  uint32_t before = guest::LoadU32(target);
  bool skip = false;
  if (noted) {
    if (frame_pacing::GameMessages_IsRenderOnlyPass()) {
      skip = !g_put_back_targets.contains(target);
    } else {
      g_added->push_back({target, before, property});
    }
  }
  if (skip) {
    if (ITC_FLAG(log_pause_movie)) {
      debug::PauseMovieLog_Skipped(g_ui_movie, property, target);
    }
  } else {
    ui_movies_hooks::ApplyTrack(ctx);
  }
  if (log) {
    debug::PauseMovieLog_Track(g_ui_movie, node, property, type, adds, target, before,
                               guest::LoadU32(target), skip);
  }
}

void frame_pacing::UiMovieUpdate(lifted::Regs& ctx) {
  if (ui_movies_hooks::UpdateCalleeStoodIn(0x8211D2F8, ctx)) {
    return;
  }
#if defined(ITC_MODDING_ENABLED)
  if (!mods::g_hidden_ui_movies.empty() && mods::UiMovieHidden(ctx.r3.u32)) {
    ctx.r3.u64 = 0;  // no animation running
    return;
  }
#endif
  uint32_t movie = ctx.r3.u32, r4 = ctx.r4.u32, caller = uint32_t(ctx.lr);
  uint32_t movie_before = g_ui_movie;
  std::vector<AddedTarget>* added_before = g_added;
  bool tracks = ITC_FLAG(per_tick_ui_movie_tracks);
  if (tracks) {
    if (g_update_depth == g_added_by_depth.size()) {
      g_added_by_depth.emplace_back();
    }
    g_added = &g_added_by_depth[g_update_depth++];
    g_added->clear();
  }
  bool log = ITC_FLAG(log_pause_movie);
  if (log) {
    g_ui_movie = movie;
    debug::PauseMovieLog_Before(movie, r4, caller);
    g_replay_outcome = "not replayed";
    g_replay_occurrence = -1;
  }
  UpdateUiMovie(ctx);
  if (log) {
    debug::PauseMovieLog_After(movie, caller, g_replay_outcome, g_replay_occurrence);
  }
  if (tracks) {
    if (!frame_pacing::GameMessages_IsRenderOnlyPass()) {
      NotePutBackTargets(movie, *g_added);
    }
    g_update_depth--;
  }
  g_added = added_before;
  g_ui_movie = movie_before;
}

ITC_NATIVE_ENTRY_ALWAYS(8211D2F8) {
  frame_pacing::UiMovieUpdate(ctx);
}

// Race overlays (sub_8215DEA0, from Update handler sub_8215E150; r3 = a list
// of 25 objects): updates each (vtable slot 4), then records its drawing
// (slot 5). The marker above opponent cars is one, recorded only during
// Update and lasting a frame, so it showed on logic passes only (flicker).
// Render-only passes deliver Update to this handler alone (see
// game_messages.cpp), and here only the recording runs. Both loops are run
// here (as the original does) to give each its own numbering for camera
// products.
//
// The overlays place themselves with the camera passes as game logic left
// them. By a render-only pass's Update, Draw has reused the passes for other
// views, so the logic pass's camera passes are put back around the
// recording.
namespace {
constexpr uint32_t kCameraPasses = 0x826BAC00;
constexpr uint32_t kCameraPassesBytes = 21 * 592;
std::vector<uint8_t> g_overlay_cameras;  // as of the logic pass's overlays
// A render-only pass's own camera passes, put back after the recording
// (kept from pass to pass rather than allocated on each).
std::vector<uint8_t> g_overlay_cameras_current;

// Delta time (docs/archived_docs/delta-time.md, step 3b; only with --delta_time). The car
// overlays place their children on the tick (CarOverlays::Update, logic
// passes only), while the cars move on every pass. On a render-only pass
// that stepped, the recording moves what follows a car to this pass and puts
// it back after, so no tick state changes: the marker above opponents by its
// car's body movement since the logic pass (its camera position, +272, by
// the followed car's), and the light trails' particles (ParticlesB) by the
// share of their per-tick velocity the next tick would give them.
struct OverlayTick {
  uint32_t overlay = 0;
  bool has_own = false, has_followed = false;
  float own[3] = {};       // its car's body position (view slot +128)
  float followed[3] = {};  // the followed car's (view slot 0)
};
std::array<OverlayTick, 25> g_overlay_ticks;
// The words moved for a recording, put back after it (address, old bits).
std::vector<std::pair<uint32_t, uint32_t>> g_overlay_moved;

// The body position of the car of `overlays`' view `slot`; false without one.
bool OverlayBodyPosition(uint32_t overlays, uint32_t slot, float out[3]) {
  const uint32_t view = race_overlays::View(overlays, slot);
  if (view == 0) {
    return false;
  }
  const uint32_t vehicle = schema::OverlayView(view).vehicle();
  if (vehicle == 0) {
    return false;
  }
  const uint32_t body = schema::Vehicle(vehicle).body().address;
  if (body == 0) {
    return false;
  }
  const uint32_t position = vehicle_accessors::RigidBodyPosition(body);
  for (uint32_t k = 0; k < 3; k++) {
    out[k] = guest::LoadFloat(position + 4 * k);
  }
  return true;
}

// `address`'s three floats moved by `by` (each kept to put back).
void MoveForRecording(uint32_t address, const float by[3]) {
  for (uint32_t k = 0; k < 3; k++) {
    const uint32_t at = address + 4 * k;
    const uint32_t bits = guest::LoadU32(at);
    g_overlay_moved.emplace_back(at, bits);
    guest::StoreFloat(at, std::bit_cast<float>(bits) + by[k]);
  }
}

// On a logic pass, after the updates: each car overlay's cars' positions.
void NoteOverlayTick(uint32_t index, uint32_t overlay, const schema::CarOverlaysData* car) {
  OverlayTick& tick = g_overlay_ticks[index];
  tick = {};
  if (car == nullptr) {
    return;
  }
  tick.overlay = overlay;
  tick.has_own = OverlayBodyPosition(overlay, schema::CarOverlays(overlay).view_slot(), tick.own);
  tick.has_followed = OverlayBodyPosition(overlay, 0, tick.followed);
}

// `address`'s word set to `bits` (the old kept to put back).
void SetForRecording(uint32_t address, uint32_t bits) {
  g_overlay_moved.emplace_back(address, guest::LoadU32(address));
  guest::StoreU32(address, bits);
}

// A light trail's (ParticlesB's) ring of entries, when sane.
struct TrailRing {
  uint32_t entries = 0;
  int32_t capacity = 0, count = 0, oldest = 0;
  // The address of the `n`th entry from the oldest.
  uint32_t At(int32_t n) const {
    return entries + uint32_t((oldest + n) % capacity) * schema::ParticlesBEntry::kSize;
  }
};
bool ReadTrailRing(uint32_t effect, TrailRing* ring) {
  const schema::ParticlesB b(effect);
  ring->entries = b.entries_address();
  ring->capacity = int32_t(b.capacity());
  ring->count = int32_t(b.count());
  ring->oldest = int32_t(b.oldest());
  constexpr int32_t kMostEntries =
      int32_t((schema::ParticlesB::kSize - 128) / schema::ParticlesBEntry::kSize);
  return ring->capacity > 0 && ring->capacity <= kMostEntries && ring->count > 0 &&
         ring->count <= ring->capacity && ring->oldest >= 0 && ring->oldest < ring->capacity;
}

// Scratch guest stack for the lamps' world points (below the recording's
// frame, unused while it's taken), and --log_light_trails' once a pass.
uint32_t g_overlay_scratch = 0;
bool g_trail_logged = false;

float Distance(const float a[3], uint32_t b) {
  const float dx = a[0] - guest::LoadFloat(b + 0);
  const float dy = a[1] - guest::LoadFloat(b + 4);
  const float dz = a[2] - guest::LoadFloat(b + 8);
  return std::sqrt(dx * dx + dy * dy + dz * dz);
}

// --log_light_trails: the trail's newest particle's (and the added head's)
// distance to its lamp as of this pass, with the ring's state and its table.
void LogTrailHead(uint32_t index, uint32_t lamp_index, uint32_t effect, const TrailRing& ring,
                  uint32_t newest, bool added, double fraction) {
  const uint32_t overlay = g_overlay_ticks[index].overlay;
  float lamp[3];
  if (overlay == 0 ||
      !race_overlays::LampPointNow(overlay, int32_t(4 + lamp_index), g_overlay_scratch, lamp)) {
    return;
  }
  const schema::ParticlesB b(effect);
  const schema::ParticlesBEntry entry(newest);
  const float newest_gap =
      Distance(lamp, schema::OverlayParticle(entry.particle_address()).position_address());
  const float emitter_gap = Distance(lamp, b.position_address());
  float head_gap = -1.0f;
  if (added) {
    head_gap = Distance(lamp, schema::OverlayParticle(schema::ParticlesBEntry(ring.At(ring.count))
                                                          .particle_address())
                                  .position_address());
  }
  ITC_LOG_INFO("light trail: pass {} {} fraction {:.3f} overlay {} lamp {}: newest {:.3f} m, "
               "emitter {:.3f} m, added head {:.3f} m; count {}/{} life {} (table {}, fade {}); "
               "oldest size {:.3f} alpha {}; the third oldest size {:.3f} alpha {}",
               frame_pacing::GameMessages_PassNumber(),
               frame_pacing::GameMessages_IsRenderOnlyPass() ? "render-only" : "logic", fraction,
               index, 4 + lamp_index, newest_gap, emitter_gap, head_gap, ring.count,
               ring.capacity, entry.life(), b.params().life(), b.params().fade_ticks(),
               schema::ParticlesBEntry(ring.At(0)).size(),
               schema::ParticlesBEntry(ring.At(0)).alpha_int(),
               schema::ParticlesBEntry(ring.At(std::min(2, ring.count - 1))).size(),
               schema::ParticlesBEntry(ring.At(std::min(2, ring.count - 1))).alpha_int());
}

// On a logic pass, after the updates (--log_light_trails): the first car
// overlay's trail head as the logic pass draws it.
void LogLogicTrailHead(uint32_t index, uint32_t overlay) {
  if (g_trail_logged || g_overlay_ticks[index].overlay != overlay) {
    return;
  }
  const uint8_t* effects = schema::CarOverlays(overlay).particles_b();
  for (uint32_t i = 0; i < 4; i++) {
    uint32_t effect;
    std::memcpy(&effect, effects + 4 * i, 4);
    effect = __builtin_bswap32(effect);
    TrailRing ring;
    if (effect == 0 || !ReadTrailRing(effect, &ring)) {
      continue;
    }
    g_trail_logged = true;
    LogTrailHead(index, i, effect, ring, ring.At(ring.count - 1), false, 0.0);
    return;
  }
}

// On a render-only pass that stepped, before the recordings: the car
// overlay's marker and light trails moved to this pass.
void MoveOverlayForRecording(uint32_t index, uint32_t overlay, double fraction) {
  const OverlayTick& tick = g_overlay_ticks[index];
  if (tick.overlay != overlay) {
    return;
  }
  const schema::CarOverlays self(overlay);
  float now[3];
  const uint32_t marker = self.marker_bits();
  if (marker != 0) {
    const schema::Marker m(marker);
    if (tick.has_own && OverlayBodyPosition(overlay, self.view_slot(), now)) {
      const float by[3] = {now[0] - tick.own[0], now[1] - tick.own[1], now[2] - tick.own[2]};
      MoveForRecording(schema::OverlaySpriteEntry(m.sprite_address()).position_address(), by);
    }
    if (tick.has_followed && OverlayBodyPosition(overlay, 0, now)) {
      const float by[3] = {now[0] - tick.followed[0], now[1] - tick.followed[1],
                           now[2] - tick.followed[2]};
      MoveForRecording(m.camera_position_address(), by);
    }
  }
  // The light trails: ParticlesB::Update moves each particle by its velocity
  // (+16) once a tick; here by that times the tick's share simulated so far.
  // Their age shows in their size and fade, also taken that share further,
  // and the trail's head follows the lamp: CarOverlays::UpdateParticlesB
  // emits a particle at the lamp only on logic passes, so between ticks the
  // lamp (moved on every pass) drew away from the newest particle by up to a
  // tick's travel and the gap closed at the next emit (the trail stepped at
  // 30 Hz). A copy of the newest, moved by the lamp's movement since the
  // emit (the next emit's place, as of this pass) and faded in by the
  // share, is drawn in the ring's free slot ("Delta time fixes").
  const uint8_t* effects = self.particles_b();
  const uint32_t scratch = g_overlay_scratch;
  for (uint32_t i = 0; i < 4; i++) {
    uint32_t effect;
    std::memcpy(&effect, effects + 4 * i, 4);
    effect = __builtin_bswap32(effect);
    TrailRing ring;
    if (effect == 0 || !ReadTrailRing(effect, &ring)) {
      continue;
    }
    const schema::ParticlesB b(effect);
    const schema::OverlayParams table = b.params();
    const int32_t most_life = int32_t(table.life());
    const uint32_t fade_ticks = table.fade_ticks();
    // The added head, from the newest before any is moved: when the next
    // emit will find room (the ring not full) and the emitter ran lately
    // (the newest emitted this tick or the one before: a full ring declines
    // an emit, and the emitter's position, +2784, is set on every tick).
    const schema::ParticlesBEntry newest(ring.At(ring.count - 1));
    float lamp[3];
    bool added = false;
    if (ring.count < ring.capacity && newest.particle_count() == 1 &&
        int32_t(newest.life()) >= most_life - 2 && most_life > 0 &&
        race_overlays::LampPointNow(overlay, int32_t(4 + i), scratch, lamp)) {
      const uint32_t slot = ring.At(ring.count);
      for (uint32_t at = 0; at < schema::ParticlesBEntry::kSize; at += 4) {
        SetForRecording(slot + at, guest::LoadU32(newest.address + at));
      }
      const schema::ParticlesBEntry head(slot);
      const uint32_t emitter = b.position_address();
      const uint32_t position = schema::OverlayParticle(head.particle_address()).position_address();
      for (uint32_t k = 0; k < 3; k++) {
        guest::StoreFloat(position + 4 * k,
                          guest::LoadFloat(position + 4 * k) +
                              (lamp[k] - guest::LoadFloat(emitter + 4 * k)));
      }
      // As the next emit's particle after its tick's update: its size
      // (the table's plus 1 / (twice its life)) and alpha, here faded in.
      head.set_size(float(double(table.size()) + 1.0 / double(2 * most_life)));
      head.set_life(uint32_t(most_life - 1));
      const float alpha = float(double(newest.most_alpha()) * fraction);
      head.set_alpha(alpha);
      head.set_alpha_int(uint32_t(int32_t(alpha)));
      SetForRecording(b.count_address(), uint32_t(ring.count + 1));
      added = true;
    }
    for (int32_t n = 0; n < ring.count; n++) {
      const schema::ParticlesBEntry entry(ring.At(n));
      // One particle fits in an entry (48 bytes from +128 of 176).
      if (entry.particle_count() == 0) {
        continue;
      }
      const schema::OverlayParticle particle(entry.particle_address());
      const uint32_t velocity = particle.velocity_address();
      const float by[3] = {float(guest::LoadFloat(velocity + 0) * fraction),
                           float(guest::LoadFloat(velocity + 4) * fraction),
                           float(guest::LoadFloat(velocity + 8) * fraction)};
      MoveForRecording(particle.position_address(), by);
      // The size grows by 1 / (twice the table's life) a tick; the alpha
      // is the most times life / the fade's ticks while life is below them
      // (ParticlesB::Update), here with life less the share.
      if (most_life > 0 && int32_t(entry.life()) > 0) {
        SetForRecording(entry.size_address(),
                        std::bit_cast<uint32_t>(float(
                            double(entry.size()) + fraction / double(2 * most_life))));
      }
      const double life = double(int32_t(entry.life())) - fraction;
      if (fade_ticks > 0 && double(fade_ticks) > life) {
        const double most = entry.most_alpha();
        const float alpha =
            float(std::clamp(most * std::max(life, 0.0) / double(fade_ticks), 0.0,
                             std::max(most, 0.0)));
        SetForRecording(entry.alpha_address(), std::bit_cast<uint32_t>(alpha));
        SetForRecording(entry.alpha_int_address(), uint32_t(int32_t(alpha)));
      }
    }
    if (ITC_FLAG(log_light_trails) && !g_trail_logged) {
      g_trail_logged = true;
      LogTrailHead(index, i, effect, ring, newest.address, added, fraction);
    }
  }
}

// An overlay's slot 4 or 5 by its address: the car overlays' update and
// recording (CarOverlays::Update sub_82126220, CarOverlays::Record
// sub_82122958) straight to their plain C++ as their entries
// (src/hooks/race_overlay_updates.cpp, src/hooks/race_overlays.cpp) run it,
// on the registers the call by address would pass them; anything else
// through the dispatch table as before.
void CallOverlaySlot(lifted::Regs& ctx, uint32_t function) {
  switch (function) {
    case 0x82126220: {
      ctx.ctr.u64 = function;
      const lifted::Result o = race_overlays::updates::Update(
          ctx.r1.u64, ctx.r13.u64, ctx.r3.u64, ctx.r5.u64, ctx.r6.u64, ctx.r7.u64, ctx.r8.u64,
          ctx.f1.f64);
      ctx.Apply(o);
      return;
    }
    case 0x82122958: {
      ctx.ctr.u64 = function;
      const uint64_t r5_to_r10[6] = {ctx.r5.u64, ctx.r6.u64, ctx.r7.u64,
                                     ctx.r8.u64, ctx.r9.u64, ctx.r10.u64};
      double f1 = ctx.f1.f64;
      ctx.r3.u64 = race_overlays::CarOverlaysRecord(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32,
                                                    r5_to_r10, &f1);
      ctx.f1.f64 = f1;
      return;
    }
    default:
      lifted::CallFromContext(ctx, function);
      return;
  }
}
}  // namespace

ITC_NATIVE_ENTRY_ALWAYS(8215DEA0) {
  
  constexpr uint32_t kOverlayCount = 25;
  constexpr uint32_t kUpdateSlot = 16;  // vtable offset of slot 4
  constexpr uint32_t kRecordSlot = 20;  // vtable offset of slot 5
  // RaceModeData::overlays' offset: the list's place in play.
  constexpr uint32_t kRaceModeOverlays = 157552;
  static_assert(offsetof(schema::RaceModeData, overlays) == kRaceModeOverlays);
  uint32_t list = ctx.r3.u32;
  bool render_only = frame_pacing::GameMessages_IsRenderOnlyPass();
  uint8_t* cameras = guest::Pointer(kCameraPasses);
  std::vector<uint8_t>& current = g_overlay_cameras_current;
  // Delta time (step 3b): on a render-only pass that stepped, the camera
  // passes set from the viewports after the step are kept for the
  // recording (the others put back as the logic pass had them), and the
  // children that follow a car are moved to this pass (below).
  const bool delta_time = frame_pacing::DeltaTimeOn();
  const uint32_t current_passes =
      delta_time && render_only ? frame_pacing::SimStep_CurrentCameraPasses() : 0;

  const bool paused = guest::LoadU32(list - 4) == 6;

  bool shouldMove = current_passes != 0 || (paused && delta_time);

  if (!render_only) {
    g_overlay_cameras.assign(cameras, cameras + kCameraPassesBytes);
  } else {
    current.assign(cameras, cameras + kCameraPassesBytes);
    if (g_overlay_cameras.size() == kCameraPassesBytes) {
      std::memcpy(cameras, g_overlay_cameras.data(), kCameraPassesBytes);
      for (uint32_t pass = 0; pass < 21; pass++) {
        if ((current_passes >> pass) & 1) {
          std::memcpy(cameras + 592 * pass, current.data() + 592 * pass, 592);
        }
      }
    }
  }
  // The original's stack frame (stwu r1,-112(r1)), so the overlays' stack
  // temporaries are at the same addresses on every pass (camera products are
  // keyed by their operands' addresses).
  guest::StackFrame frame(ctx, 112);
  // (`step`: what's done for each overlay; the slot calls by default.)
  auto for_each_overlay = [&](uint32_t slot, auto step) {
    for (uint32_t i = 0; i < kOverlayCount; i++) {
      // The list is RaceMode's +157552 (bytes kept in the guest's order) in
      // play: read in place, the race mode found inline each time (an update
      // could change the list, so it's read again each time, as the
      // original does); else through the handle as before.
      uint32_t overlay;
      if (const auto* rm = static_cast<const schema::RaceModeData*>(
              memory::HandleOwn(list - kRaceModeOverlays, &schema::kRaceModeLayout))) {
        std::memcpy(&overlay, rm->overlays + 4 * i, 4);
        overlay = __builtin_bswap32(overlay);
      } else {
        overlay = guest::LoadU32(list + 4 * i);
      }
      if (overlay == 0) {
        continue;
      }
      // The car overlays are host objects since E5 step 4: their vtable
      // word their own (a lone member, the host's order), else through the
      // handle.
      const auto* car = static_cast<const schema::CarOverlaysData*>(
          memory::HandleOwn(overlay, &schema::kCarOverlaysLayout));
      if (slot == 0) {
        step(i, overlay, car);
        continue;
      }
      ctx.r3.u64 = overlay;
      const uint32_t vtable = car ? car->vtable : guest::VtableWord(overlay);
      CallOverlaySlot(ctx, guest::LoadU32(vtable + slot));
    }
  };
  const auto none = [](uint32_t, uint32_t, const schema::CarOverlaysData*) {};
  g_trail_logged = false;
  g_overlay_scratch = ctx.r1.u32 - 512;
  if (!render_only && !paused) {
    for_each_overlay(kUpdateSlot, none);
    if (delta_time) {
      for_each_overlay(0, [](uint32_t i, uint32_t overlay, const schema::CarOverlaysData* car) {
        NoteOverlayTick(i, overlay, car);
      });
      if (ITC_FLAG(log_light_trails)) {
        for_each_overlay(0, [](uint32_t i, uint32_t overlay, const schema::CarOverlaysData*) {
          LogLogicTrailHead(i, overlay);
        });
      }
    }
  }
  // Delta time: the lights' red trails (ParticlesC) step on every race pass
  // that simulated time, logic and render-only, after the updates and before
  // the recording (race_overlays::ParticlesCStep; their tick updates only
  // keep the tick ring's rand() draws then).
  if (delta_time && ITC_FLAG(car_light_trails)) {
    const double scale =
        frame_pacing::SimStep_RaceStepDelta() * double(frame_pacing::kTicksPerSecond);
    bool first = true;
    for_each_overlay(0, [&](uint32_t, uint32_t overlay, const schema::CarOverlaysData* car) {
      if (car == nullptr) {
        return;
      }
      race_overlays::ParticlesCStep(overlay, g_overlay_scratch, scale,
                                    first && ITC_FLAG(log_light_trails));
      first = false;
    });
  }
  if (shouldMove) {
    g_overlay_moved.clear();
    const double fraction = frame_pacing::SimStep_TickFraction();
    for_each_overlay(0, [fraction](uint32_t i, uint32_t overlay, const schema::CarOverlaysData*) {
      MoveOverlayForRecording(i, overlay, fraction);
    });
  }
  for_each_overlay(kRecordSlot, none);
  if (shouldMove) {
    for (auto it = g_overlay_moved.rbegin(); it != g_overlay_moved.rend(); ++it) {
      guest::StoreU32(it->first, it->second);
    }
    g_overlay_moved.clear();
  }
  if (render_only) {
    std::memcpy(cameras, current.data(), kCameraPassesBytes);
  }
}

// The rival intro cutscene (Update handler 0x82159948, a jump to
// sub_821594B8): it steps the cutscene and, deep inside (a virtual call,
// sub_821561F8, sub_82155A28), draws the rival's logo with sub_82211A28 (r3
// = the logo's movie entry: +4 flags, bit 8 shown, bit 16 finished; +8 the
// movie's id), which looks up the movie and advances and draws it
// (sub_8211E1B8, r4 = 0, from 0x82211A74), and when it has ended calls
// sub_8211DF20 and sets bit 16. During Update only, so the logo showed on
// logic passes only (flicker). Render-only passes deliver Update to this
// handler too (--redraw_rival_logo, game_messages.cpp); there the cutscene
// isn't stepped, only the logo's draw is run, with the entry the logic pass
// drew. The UI movie replay (sub_8211D2F8 above) keeps the movie advancing
// once a tick. The logo's draw itself: natively with --native_race_hud
// (src/hooks/race_hud.cpp).
namespace {
bool g_in_rival_cutscene = false;
uint32_t g_rival_logo = 0;  // the entry the last logic pass drew, or 0
}  // namespace

void (*race_hud_hooks::g_rival_logo_draw_stand_in)(lifted::Regs&) = nullptr;

ITC_NATIVE_ENTRY_ALWAYS(82211A28) {
  
  if (g_in_rival_cutscene) {
    g_rival_logo = ctx.r3.u32;
  }
  if (race_hud_hooks::g_rival_logo_draw_stand_in != nullptr) {
    lifted::Sdk(ctx, race_hud_hooks::g_rival_logo_draw_stand_in);
    return;
  }
  race_hud_hooks::DrawRivalLogo(ctx);
}

ITC_NATIVE_ENTRY_ALWAYS(821594B8) {
  
  if (!frame_pacing::GameMessages_IsRenderOnlyPass()) {
    g_rival_logo = 0;
    g_in_rival_cutscene = true;
    // Natively with --native_camera_modes (src/hooks/camera_modes.cpp).
    hooks::CameraModesUpdate(ctx);
    g_in_rival_cutscene = false;
    return;
  }
  if (g_rival_logo == 0) {
    return;
  }
  // The original's stack frame (stwu r1,-176(r1)).
  guest::StackFrame frame(ctx, 176);
  ctx.r3.u64 = g_rival_logo;
  ctx.lr = 0x82155BE0;
  lifted::Enter(ctx, game::RivalLogo::Draw);
}

// World-space sprite lists (sub_82128750: r3 = list, r4 = camera; from the
// race overlays: the light trails behind headlights and tail lights) and
// single sprites (sub_821281A8: the marker above opponents), recorded as the
// game leaves them (frame interpolation's blend of their corners went with
// the replay, docs/archived_docs/shader-rework.md).
namespace {
// The recorders' work: their plain C++ (src/sprites/world_sprites.h). With
// --native_world_sprites off the originals would record into the 360
// command list, gone: the program stops instead, named. r3 and f1 as the entries leave them.
lifted::Result RecordSpriteList(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5,
                                uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, double f1) {
  if (!ITC_FLAG(native_world_sprites)) {
    base::Unreached(
        "SpriteList::Record's original (sub_82128750) with --native_world_sprites off");
  }
  return {sprites::SpriteListRecord(uint32_t(r1), r13, uint32_t(r3), uint32_t(r4), uint32_t(r5)),
          f1};
}
lifted::Result RecordSprite(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5,
                            uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, double f1) {
  if (!ITC_FLAG(native_world_sprites)) {
    base::Unreached(
        "Sprite::Record's original (sub_821281A8) with --native_world_sprites off");
  }
  return {sprites::SpriteRecord(uint32_t(r1), r13, uint32_t(r3), uint32_t(r4), uint32_t(r5)), f1};
}

// SpriteList::Record's entry without its registers: the recorder, unless
// hidden (--debug_hide: {r3, f1} as they came).
lifted::Result SpriteListRecordWrapped(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4,
                                       uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8,
                                       uint64_t r9, double f1) {
  if (debug::IsHidden(0x82128750)) {
    return {r3, f1};
  }
  return RecordSpriteList(r1, r13, r3, r4, r5, r6, r7, r8, r9, f1);
}
}  // namespace

// World-space sprite recorder (sub_82128750: r3 = sprite list, r4 = camera;
// the light trails).
ITC_NATIVE_ENTRY_ALWAYS(82128750) {
  ctx.Apply(SpriteListRecordWrapped(ctx.r1.u64, ctx.r13.u64, ctx.r3.u64, ctx.r4.u64, ctx.r5.u64,
                                    ctx.r6.u64, ctx.r7.u64, ctx.r8.u64, ctx.r9.u64, ctx.f1.f64));
}

// Diagnostics (--log_camera_pass_records): which camera passes are recorded
// (sub_820A3978: r3 = camera pass) on logic and on render-only passes, and
// from where, every 2 s, in races.
ITC_FLAG_BOOL(log_camera_pass_records, false, "ITC",
              "Log which camera passes are recorded on logic and render-only passes");

ITC_NATIVE_ENTRY_ALWAYS(820A3978) {
  
  if (ITC_FLAG(log_camera_pass_records) && frame_pacing::GameMessages_InRace()) {
    static std::map<std::tuple<uint32_t, uint32_t, uint32_t>, std::pair<int, int>> counts;
    static auto last = std::chrono::steady_clock::now();
    static uint64_t logic_start = 0, render_start = 0;
    uint32_t handler, message;
    frame_pacing::GameMessages_CurrentHandler(handler, message);
    auto& entry = counts[{ctx.r3.u32, handler, message}];
    (frame_pacing::GameMessages_IsRenderOnlyPass() ? entry.second : entry.first)++;
    auto now = std::chrono::steady_clock::now();
    if (now - last >= std::chrono::seconds(2)) {
      last = now;
      uint64_t logic, render;
      frame_pacing::GameMessages_PassCounts(logic, render);
      for (const auto& [key, n] : counts) {
        auto [pass, handler, message] = key;
        ITC_LOG_INFO("camera pass record: pass {:08X} (type {}) in handler {:08X} message {}: {} "
                     "on {} logic, {} on {} render-only passes",
                     pass, guest::LoadU32(pass + 584), handler, int32_t(message), n.first,
                     logic - logic_start, n.second, render - render_start);
      }
      counts.clear();
      logic_start = logic;
      render_start = render;
    }
  }
  // The work natively (src/cameras/cameras.cpp, --native_cameras) or
  // translated.
  if (!hooks::CameraPassUpdate(ctx)) {
    lifted::original::c820A3978(ctx);
  }
}

// Single world-space sprites (sub_821281A8: r3 = sprite, r4 = camera; the
// marker above opponents, from the race overlays).
namespace {
// Sprite::Record's entry without its registers (`lr` its return address).
lifted::Result SpriteRecordWrapped(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4,
                                   uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8,
                                   uint64_t r9, double f1, uint32_t lr) {
  return RecordSprite(r1, r13, r3, r4, r5, r6, r7, r8, r9, f1);
}
}  // namespace

ITC_NATIVE_ENTRY_ALWAYS(821281A8) {
  ctx.Apply(SpriteRecordWrapped(ctx.r1.u64, ctx.r13.u64, ctx.r3.u64, ctx.r4.u64, ctx.r5.u64,
                                ctx.r6.u64, ctx.r7.u64, ctx.r8.u64, ctx.r9.u64, ctx.f1.f64,
                                uint32_t(ctx.lr)));
}

// SpriteList::Draw (sub_821292B0) and Sprite::Draw (sub_82129298): a
// recording when the object's +64 word is 0, as their lifted forms (a tail
// jump to the recorder, the return address passed on), from plain C++.
lifted::Result sprites::DrawSpriteList(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4,
                                       uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8,
                                       uint64_t r9, double f1) {
  if (guest::LoadU32(uint32_t(r3) + 64) != 0) {
    return {r3, f1};
  }
  return SpriteListRecordWrapped(r1, r13, r3, r4, r5, r6, r7, r8, r9, f1);
}

lifted::Result sprites::DrawSprite(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4,
                                   uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8,
                                   uint64_t r9, double f1, uint32_t lr) {
  if (guest::LoadU32(uint32_t(r3) + 64) != 0) {
    return {r3, f1};
  }
  return SpriteRecordWrapped(r1, r13, r3, r4, r5, r6, r7, r8, r9, f1, lr);
}
