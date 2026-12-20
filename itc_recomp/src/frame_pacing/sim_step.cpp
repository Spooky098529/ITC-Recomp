// Delta time's per-pass simulation step: see sim_step.h.

#include "frame_pacing/sim_step.h"

#include "base/flags.h"
#include "base/log.h"
#include "camera_modes/camera_modes.h"
#include "car_physics/step_scale.h"
#include "frame_pacing/game_messages.h"
#include "frame_pacing/time_step.h"
#include "hooks/camera_modes.h"
#include "hooks/course_scenery.h"
#include "hooks/race_update.h"
#include "hooks/race_world.h"
#include "replays/replay_entries.h"
#include "replays/replay_play.h"
#include "schema/camera_modes.h"
#include "schema/boot_mode.h"
#include "schema/car_physics.h"
#include "schema/race_world.h"
#include "track_collision/track_collision.h"
#include "track_zones/track_zones.h"
#include "vehicle/vehicle.h"
#include "vehicle_accessors/vehicle_accessors.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include <string>

ITC_FLAG_BOOL(log_sim_steps, false, "ITC",
              "With --delta_time: log once a second the passes, mean delta and simulation steps "
              "by pass type, and the player car's position on the last few passes");
ITC_FLAG_BOOL(log_car_yaw, false, "ITC",
              "Log on every race pass the followed car's heading: the physics' orientation, "
              "the body's matrix, the drawn matrix, its spin and the heading's change");

namespace frame_pacing {

namespace {

// RaceWorld's state while it runs Tick (the intro's and the driving's).
constexpr uint32_t kWorldTicking = 7;

// What the latest logic pass ran (cleared when a logic pass starts).
uint32_t g_world = 0;
uint32_t g_world_dispatcher = 0;
uint32_t g_director = 0;
uint32_t g_scene = 0;
// The pass the last steps ran on (so a pass never steps twice).
uint64_t g_ran_pass = ~uint64_t(0);
// The render-only pass whose camera passes were last set from their
// viewports after the steps, and which (SimStep_CurrentCameraPasses).
uint64_t g_cameras_pass = ~uint64_t(0);
uint32_t g_cameras_set = 0;
// The simulated time since the latest logic pass's steps (SimStep_TickFraction).
double g_since_logic = 0.0;
// The race simulation's time this pass stepped, and which pass
// (SimStep_PassDelta).
double g_pass_delta = 0.0;
uint64_t g_pass_delta_pass = ~uint64_t(0);

void NotePassDelta(double delta) {
  g_pass_delta = delta;
  g_pass_delta_pass = GameMessages_PassNumber();
}

// --log_sim_steps.
struct PassStats {
  uint64_t passes = 0;
  double delta = 0.0;
  uint64_t steps = 0;
};
PassStats g_stats[2];  // logic, render-only
uint64_t g_skipped_not_simulating = 0, g_skipped_state = 0;
struct RingEntry {
  uint64_t pass = 0;
  bool render_only = false;
  double delta = 0.0;
  int steps = 0;
  float x = 0, y = 0, z = 0;
  bool has_car = false;
};
constexpr int kRing = 6;
RingEntry g_ring[kRing];
int g_ring_next = 0, g_ring_count = 0;
std::chrono::steady_clock::time_point g_last_log{};

// --log_car_yaw. A matrix's heading in degrees: its third row's x and z
// (with the second row's y, the up axis's height, to check the row's
// meaning), and the last logged headings, for the change since.
struct Heading {
  float degrees = 0.0f;
  float up = 0.0f;
};
Heading MatrixHeading(uint32_t matrix) {
  Heading h;
  const float x = guest::LoadFloat(matrix + 32);
  const float z = guest::LoadFloat(matrix + 40);
  h.degrees = float(std::atan2(double(x), double(z)) * 180.0 / 3.14159265358979);
  h.up = guest::LoadFloat(matrix + 20);
  return h;
}
float HeadingChange(float now, float before) {
  float d = now - before;
  while (d > 180.0f) {
    d -= 360.0f;
  }
  while (d < -180.0f) {
    d += 360.0f;
  }
  return d;
}
float g_yaw_last_body = 0.0f;
float g_yaw_last_drawn = 0.0f;
bool g_yaw_has_body = false, g_yaw_has_drawn = false;

void LogCarYaw(bool render_only, double delta, int steps) {
  const uint32_t vehicle = track_zones::RacersVehicle(0);
  if (vehicle == 0) {
    return;
  }
  const uint32_t body = schema::Vehicle(vehicle).body<schema::View>().address;
  if (body == 0) {
    return;
  }
  const Heading orientation = MatrixHeading(vehicle_accessors::RigidBodyOrientation(body));
  const Heading matrix = MatrixHeading(vehicle_accessors::RigidBodyMatrix(body));
  const uint32_t spin = vehicle_accessors::RigidBodyAngularVelocity(body);
  const float change = g_yaw_has_body ? HeadingChange(matrix.degrees, g_yaw_last_body) : 0.0f;
  ITC_LOG_INFO("car yaw: pass {} {} delta {:.3f} ms n {} orientation {:.3f} matrix {:.3f} "
               "(up {:.3f}) change {:.3f} ({:.1f}/s) spin ({:.3f}, {:.3f}, {:.3f})",
               GameMessages_PassNumber(), render_only ? "render" : "logic", delta * 1000.0,
               steps, orientation.degrees, matrix.degrees, matrix.up, change,
               delta > 0.0 ? change / delta : 0.0, guest::LoadFloat(spin + 0),
               guest::LoadFloat(spin + 4), guest::LoadFloat(spin + 8));
  g_yaw_last_body = matrix.degrees;
  g_yaw_has_body = true;
}

void Note(bool render_only, double delta, int steps) {
  if (ITC_FLAG(log_car_yaw)) {
    LogCarYaw(render_only, delta, steps);
  }
  if (!ITC_FLAG(log_sim_steps)) {
    return;
  }
  PassStats& stats = g_stats[render_only ? 1 : 0];
  stats.passes++;
  stats.delta += delta;
  stats.steps += uint64_t(steps);
  RingEntry entry;
  entry.pass = GameMessages_PassNumber();
  entry.render_only = render_only;
  entry.delta = delta;
  entry.steps = steps;
  // The followed car's body position (RaceScene::Update's Racers::Vehicle 0).
  const uint32_t vehicle = track_zones::RacersVehicle(0);
  if (vehicle != 0) {
    const uint32_t body = schema::Vehicle(vehicle).body<schema::View>().address;
    if (body != 0) {
      const uint32_t position = vehicle_accessors::RigidBodyPosition(body);
      entry.x = guest::LoadFloat(position + 0);
      entry.y = guest::LoadFloat(position + 4);
      entry.z = guest::LoadFloat(position + 8);
      entry.has_car = true;
    }
  }
  g_ring[g_ring_next] = entry;
  g_ring_next = (g_ring_next + 1) % kRing;
  g_ring_count = std::min(g_ring_count + 1, kRing);
}

void LogStats() {
  if (!ITC_FLAG(log_sim_steps)) {
    return;
  }
  const auto now = std::chrono::steady_clock::now();
  if (now - g_last_log < std::chrono::seconds(1)) {
    return;
  }
  g_last_log = now;
  const auto type = [](const PassStats& s) {
    const double mean = s.passes != 0 ? s.delta / double(s.passes) * 1000.0 : 0.0;
    return std::format("{} passes mean delta {:.3f} ms {} steps", s.passes, mean, s.steps);
  };
  ITC_LOG_INFO("sim steps: logic {}; render-only {}; skipped {} (not simulating {}, world "
               "state not 7 {})",
               type(g_stats[0]), type(g_stats[1]),
               g_skipped_not_simulating + g_skipped_state, g_skipped_not_simulating,
               g_skipped_state);
  std::string ring;
  for (int i = 0; i < g_ring_count; i++) {
    const RingEntry& e = g_ring[(g_ring_next - g_ring_count + i + kRing) % kRing];
    ring += std::format("{}[{} {} {:.3f} ms n {}", ring.empty() ? "" : " ", e.pass,
                        e.render_only ? "render" : "logic", e.delta * 1000.0, e.steps);
    ring += e.has_car ? std::format(" ({:.3f}, {:.3f}, {:.3f})]", e.x, e.y, e.z)
                      : std::string(" (no car)]");
  }
  ITC_LOG_INFO("sim steps: last passes {}", ring);
  g_stats[0] = {};
  g_stats[1] = {};
  g_skipped_not_simulating = 0;
  g_skipped_state = 0;
}

}  // namespace

bool SimStep_LogCarYawOn() {
  return ITC_FLAG(log_car_yaw);
}

void SimStep_LogCarYawDrawn(uint32_t world, bool with_logic) {
  const Heading drawn = MatrixHeading(world);
  const float change = g_yaw_has_drawn ? HeadingChange(drawn.degrees, g_yaw_last_drawn) : 0.0f;
  ITC_LOG_INFO("car yaw: pass {} drawn ({}) {:.3f} change {:.3f} position ({:.3f}, {:.3f}, "
               "{:.3f})",
               GameMessages_PassNumber(), with_logic ? "tick" : "pose only", drawn.degrees,
               change, guest::LoadFloat(world + 48), guest::LoadFloat(world + 52),
               guest::LoadFloat(world + 56));
  g_yaw_last_drawn = drawn.degrees;
  g_yaw_has_drawn = true;
}

int SimStep_Count(double delta) {
  if (delta <= 0.0) {
    return 0;
  }
  return std::max(1, int(std::ceil(delta * 60.0 - 1e-3)));
}

void SimStep_OnLogicPassStart() {
  g_world = 0;
  g_world_dispatcher = 0;
  g_director = 0;
  g_scene = 0;
}

void SimStep_OnModeChange() {
  SimStep_OnLogicPassStart();
  // The tick's kept contacts are the old mode's world's.
  track_collision::TrackCollisionClearTickContacts();
  vehicle::VehicleClearInputEdges();
}

void SimStep_ResetForReplay() {
  if (!DeltaTimeOn()) {
    return;
  }
  // The tick's contacts and the pairs' owed time (g_world_pairs_owed = 0:
  // CollisionWorld::Update keeps the boxes again on its next step).
  track_collision::TrackCollisionClearTickContacts();
  car_physics::g_pairs_share = 1.0;
  car_physics::g_world_share = 1.0;
  vehicle::VehicleClearInputEdges();
  // The traction counter's float is taken from its field again.
  car_physics::DeltaStepStates().clear();
  SimStep_OnLogicPassStart();
  g_ran_pass = ~uint64_t(0);
  g_cameras_pass = ~uint64_t(0);
  g_cameras_set = 0;
  g_since_logic = 0.0;
  g_pass_delta_pass = ~uint64_t(0);
  TimeStep_RestartForReplay();
  if (ITC_FLAG(log_sim_steps)) {
    ITC_LOG_INFO("sim steps: delta time's state reset for the replay (pass {})",
                 GameMessages_PassNumber());
  }
}

void SimStep_NoteWorld(uint32_t world, int steps, double step_dt) {
  g_world = world;
  g_world_dispatcher = GameMessages_CurrentDispatcher();
  g_ran_pass = GameMessages_PassNumber();
  g_since_logic = 0.0;
  NotePassDelta(step_dt * steps);
  replays::OnWorldTicked();  // a replay's entry: recorded or consumed
  Note(false, step_dt * steps, steps);
  LogStats();
}

void SimStep_NoteDirector(uint32_t director) {
  g_director = director;
}

void SimStep_NoteScene(uint32_t scene) {
  g_scene = scene;
}

uint32_t SimStep_CurrentCameraPasses() {
  if (!GameMessages_IsRenderOnlyPass() || g_cameras_pass != GameMessages_PassNumber()) {
    return 0;
  }
  return g_cameras_set;
}

double SimStep_TickFraction() {
  return std::clamp(g_since_logic * double(kTicksPerSecond), 0.0, 1.0);
}

double SimStep_PassDelta() {
  if (g_pass_delta_pass == GameMessages_PassNumber()) {
    return g_pass_delta;
  }
  return GameMessages_IsRenderOnlyPass() ? 0.0 : 1.0 / double(kTicksPerSecond);
}

void SimStep_BeforeDraw(lifted::Regs& ctx, uint32_t dispatcher) {
  if (!GameMessages_IsRenderOnlyPass()) {
    camera_modes::LogCutsceneMotion(g_director, false, GameMessages_PassNumber(), 0,
                                    g_world != 0 ? schema::RaceWorld(g_world).state() : 0,
                                    false);
    return;
  }
  if (g_world == 0 || dispatcher != g_world_dispatcher ||
      g_ran_pass == GameMessages_PassNumber()) {
    if (g_world == 0 && ITC_FLAG(log_sim_steps) && GameMessages_InRace()) {
      g_skipped_not_simulating++;
    }
    return;
  }
  // The world is still one of the dispatcher's machines (the mode's notes are
  // cleared when it's deleted, SimStep_OnModeChange; this also covers a new
  // mode made at the old one's address).
  {
    const schema::ModeDispatcher d(dispatcher);
    const uint32_t count = std::min<uint32_t>(d.handler_count(), 50);
    bool found = false;
    for (uint32_t i = 0; i < count && !found; i++) {
      found = schema::host::LoadU32(d.handlers() + 4 * i) == g_world;
    }
    if (!found) {
      if (ITC_FLAG(log_sim_steps)) {
        ITC_LOG_INFO("sim steps: the world {:08X} isn't the dispatcher's: notes cleared", g_world);
      }
      SimStep_OnLogicPassStart();
      return;
    }
  }
  // The pause (state 24) and the race's end are posted during the logic
  // pass's Update and delivered after its Draw: by the next render-only pass
  // the world has left state 7.
  if (schema::RaceWorld(g_world).state() != kWorldTicking) {
    if (ITC_FLAG(log_sim_steps)) {
      g_skipped_state++;
    }
    camera_modes::LogCutsceneMotion(g_director, true, GameMessages_PassNumber(), 0,
                                    schema::RaceWorld(g_world).state(), false);
    // A replay whose viewer paused after the logic pass: the render-only
    // entries the race stepped before its next tick are stepped now, so the
    // next entry is that tick's (replays/replay_play.h).
    const replays::ReplayEntry* cut = nullptr;
    size_t cut_count = 0;
    double cut_delta = 0.0;
    if (replays::RenderOnlyEntriesCut(&cut, &cut_count)) {
      for (size_t i = 0; i < cut_count; i++) {
        const double d = cut[i].delta;
        const int n = SimStep_Count(d);
        if (n != 0) {
          hooks::RaceWorldSimSteps(ctx, d / n, n);
        }
        cut_delta += d;
      }
      replays::OnRenderOnlyEntriesPlayed();
    }
    NotePassDelta(cut_delta);
    g_ran_pass = GameMessages_PassNumber();
    return;
  }
  double dt = GetTimeDelta();
  int steps = SimStep_Count(dt);
  // A replay playing: the pass's entries in order, each its own steps (one
  // entry: the race's own steps), in place of the pass's delta.
  const replays::ReplayEntry* played = nullptr;
  size_t played_count = 0;
  const bool playing = replays::RenderOnlyEntries(&played, &played_count);
  if (playing) {
    dt = 0.0;
    steps = 0;
    for (size_t i = 0; i < played_count; i++) {
      const double d = played[i].delta;
      const int n = SimStep_Count(d);
      if (n != 0) {
        hooks::RaceWorldSimSteps(ctx, d / n, n);
      }
      dt += d;
      steps += n;
    }
    if (played_count != 0) {
      replays::OnRenderOnlyEntriesPlayed();
    }
  }
  if (steps == 0) {
    replays::OnRenderOnlySimulated();  // a race recording: a banked pass
    // Under the delta's floor: banked for the next pass, nothing moved. The
    // camera passes still set from the viewports (unchanged since the last
    // pass's), for the race overlays' recording (step 3b).
    if (g_scene != 0) {
      g_cameras_set = hooks::CourseSceneryRefreshCameraPasses(ctx);
      g_cameras_pass = GameMessages_PassNumber();
    }
    NotePassDelta(0.0);
    g_ran_pass = GameMessages_PassNumber();
    Note(true, 0.0, 0);
    LogStats();
    return;
  }
  if (!playing) {
    hooks::RaceWorldSimSteps(ctx, dt / steps, steps);
  }
  replays::OnRenderOnlySimulated();  // a race recording: a stepped pass
  // The camera: the chase (0), in-car (1), bumper (2) and TV (4) views. The
  // intro's (3) and the cutscene's (5) count ticks: their tick's shot is put
  // on the cars where they are now, its time taken the tick's share on
  // (camera_modes::DirectorCameraPass), so the camera and the cars move
  // together.
  bool placed = false;
  if (g_director != 0) {
    const uint32_t view = schema::CameraDirector(g_director).view();
    if (view == 0 || view == 1 || view == 2 || view == 4) {
      hooks::CameraModesSimStep(ctx, g_director);
    } else if (view == 3 || view == 5) {
      ctx.fpscr.disableFlushMode();
      const double fraction =
          std::clamp((g_since_logic + dt) * double(kTicksPerSecond), 0.0, 1.0);
      placed = camera_modes::DirectorCameraPass(g_director, fraction, ctx.r1.u32 - 320);
    }
  }
  if (g_scene != 0) {
    // The camera passes from the viewports the camera just moved, as
    // RaceScene::Update's Scenery::Update sets them on a logic pass (step
    // 3b): the cars' draws, the race overlays' recordings and everything
    // else before Scenery::Draw would otherwise use the passes the last
    // Draw left (a pass behind the car and the camera).
    g_cameras_set = hooks::CourseSceneryRefreshCameraPasses(ctx);
    g_cameras_pass = GameMessages_PassNumber();
    hooks::RaceUpdateSimTickUpdate(ctx, g_scene);
  }
  NotePassDelta(dt);
  g_ran_pass = GameMessages_PassNumber();
  g_since_logic += dt;
  camera_modes::LogCutsceneMotion(g_director, true, g_ran_pass, steps, kWorldTicking, placed);
  Note(true, dt, steps);
  LogStats();
}

}  // namespace frame_pacing
