#include "vr/vr.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>

#include "base/flags.h"
#include "base/log.h"
#include "game_state/game_state.h"
#include "guest.h"
#include "input/xinput.h"
#include "schema/cameras.h"
#include "vr/openxr.h"

ITC_FLAG_DECLARE(int32_t, max_fps);

ITC_FLAG_BOOL(vr_headset, true, "ITC",
              "With --renderer=vulkan-vr: use the headset, through OpenXR; false, or without one: "
              "both eyes side by side in the window");
ITC_FLAG_INT32(vr_reflection_strength, 25, "ITC",
               "With --renderer=vulkan-vr: how strongly the cars reflect what's around them from the "
               "cockpit, in percent (0 to 200)");
ITC_FLAG_BOOL(vr_hud, true, "ITC",
              "With --renderer=vulkan-vr: the race's HUD");
ITC_FLAG_INT32(vr_seat_forward, 27, "ITC",
               "With --renderer=vulkan-vr: how far ahead of the game's cockpit camera you sit, in "
               "centimeters (Page Up and Page Down change it while playing)");
ITC_FLAG_INT32(vr_seat_height, 8, "ITC",
               "With --renderer=vulkan-vr: how far above the game's cockpit camera you sit, in "
               "centimeters (Insert and Delete change it while playing)");
ITC_FLAG_INT32(vr_seat_right, 0, "ITC",
               "With --renderer=vulkan-vr: how far to the right of the game's cockpit camera you sit, "
               "in centimeters");
ITC_FLAG_INT32(vr_screen_distance, 200, "ITC",
               "With --renderer=vulkan-vr: how far away the menus' screen and the HUD are, in centimeters");
ITC_FLAG_INT32(vr_screen_width, 260, "ITC",
               "With --renderer=vulkan-vr: how wide the menus' screen and the HUD are, in centimeters");
ITC_FLAG_INT32(vr_screen_height, 0, "ITC",
               "With --renderer=vulkan-vr: how far above your eyes the middle of the menus' screen and "
               "the HUD is, in centimeters");
ITC_FLAG_BOOL(vr_steering_wheel, true, "ITC",
              "With --renderer=vulkan-vr: the cockpit's steering wheel, which the game leaves out");
ITC_FLAG_BOOL(vr_garage_interior, false, "ITC",
              "With --renderer=vulkan-vr: the garage's cabin is drawn around the cockpit's in races, for what that lacks");
ITC_FLAG_BOOL(vr_whole_car, false, "ITC",
              "With --renderer=vulkan-vr: the race's whole car around the driver, inside and out; false: "
              "the game's cockpit model, made for looking ahead");
ITC_FLAG_BOOL(vr_exact_eye, true, "ITC",
              "Testing, with --renderer=vulkan-vr: what's near is placed from the eye's exact place; "
              "false: as the game does, which shakes far from the map's origin");
ITC_FLAG_BOOL(vr_log_shake, false, "ITC",
              "Testing, with --renderer=vulkan-vr: logs how far the cockpit moves against the eye, as the "
              "game places it and from the eye's exact place (the head held still: --vr_headset=false)");
ITC_FLAG_INT32(vr_look_yaw, 0, "ITC",
               "Testing, with --renderer=vulkan-vr: the head turned this many degrees to the right");
ITC_FLAG_INT32(vr_look_pitch, 0, "ITC",
               "Testing, with --renderer=vulkan-vr: the head turned this many degrees up");
ITC_FLAG_INT32(vr_look_roll, 0, "ITC",
               "Testing, with --renderer=vulkan-vr: the head leaned this many degrees to the right");
ITC_FLAG_INT32(vr_eye_distance, 64, "ITC",
               "With --renderer=vulkan-vr, without a headset: how far apart the eyes are, in "
               "millimeters");

namespace vr {

namespace {
constexpr double kRadian = 3.14159265358979 / 180.0;
// Made up, about a headset's: an eye sees farther to its own side, and its picture is half the
// frame's (8 wide to 9 high).
constexpr float kOuter = 1.0f, kInner = 7.0f / 9.0f, kUpDown = 1.0f;
constexpr double kRoom = 1.15;  // the game's view past the eyes', for what's near and to the side

std::atomic<bool> g_active{false};
std::mutex g_mutex;
Head g_mouse;       // the mouse's part
bool g_held = false;
bool g_cockpit = false;  // the game's thread's
View g_looked;           // and what the cockpit camera last looked as
View g_shown;            // the render thread's

Eye MadeUpEye(int eye) {
  const float x = float(ITC_FLAG(vr_eye_distance)) / 2000.0f;
  return eye == 0 ? Eye{-x, kOuter, kInner, kUpDown, kUpDown} : Eye{x, kInner, kOuter, kUpDown, kUpDown};
}

void MoveSeat(SDL_Scancode key) {
  const int ahead = key == SDL_SCANCODE_PAGEUP ? 2 : key == SDL_SCANCODE_PAGEDOWN ? -2 : 0;
  const int up = key == SDL_SCANCODE_INSERT ? 2 : key == SDL_SCANCODE_DELETE ? -2 : 0;
  if (ahead || up) {
    ITC_FLAG(vr_seat_forward) = std::clamp(ITC_FLAG(vr_seat_forward) + ahead, -50, 80);
    ITC_FLAG(vr_seat_height) = std::clamp(ITC_FLAG(vr_seat_height) + up, -50, 50);
    ITC_LOG_INFO("vr: the seat: --vr_seat_forward={} --vr_seat_height={}", ITC_FLAG(vr_seat_forward),
                 ITC_FLAG(vr_seat_height));
  }
}

// The right button held turns the head, the middle one lets it look straight ahead again.
bool SDLCALL OnEvent(void*, SDL_Event* event) {
  std::lock_guard lock(g_mutex);
  switch (event->type) {
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
      if (event->button.button == SDL_BUTTON_RIGHT) {
        g_held = event->button.down;
      } else if (event->button.button == SDL_BUTTON_MIDDLE) {
        g_mouse = {};
        xr::LookAhead();
      }
      break;
    case SDL_EVENT_KEY_DOWN:
      MoveSeat(event->key.scancode);
      if (event->key.scancode == SDL_SCANCODE_HOME) {
        g_mouse = {};
        xr::LookAhead();
      }
      break;
    case SDL_EVENT_MOUSE_MOTION:
      if (g_held) {
        g_mouse.yaw = std::remainder(g_mouse.yaw + event->motion.xrel * 0.15 * kRadian, 360.0 * kRadian);
        g_mouse.pitch = std::clamp(g_mouse.pitch - event->motion.yrel * 0.15 * kRadian,
                                   -80.0 * kRadian, 80.0 * kRadian);
      }
      break;
    default:
      break;
  }
  return true;
}

// The head's right, up and ahead in the car's (right, up, ahead).
void Axes(const Head& h, double right[3], double up[3], double ahead[3]) {
  const double sy = std::sin(h.yaw), cy = std::cos(h.yaw), sp = std::sin(h.pitch),
               cp = std::cos(h.pitch), sr = std::sin(h.roll), cr = std::cos(h.roll);
  const double r[3] = {cy, 0.0, -sy}, u[3] = {-sp * sy, cp, -sp * cy};
  for (int i = 0; i < 3; i++) {
    right[i] = cr * r[i] - sr * u[i];
    up[i] = cr * u[i] + sr * r[i];
  }
  ahead[0] = cp * sy, ahead[1] = sp, ahead[2] = cp * cy;
}

// An eye's own projection: clip x = across * x + shift_x * w, and so y (up).
struct Lens {
  double across, along, shift_x, shift_y;
};
Lens LensOf(const Eye& e) {
  return {2.0 / (e.right + e.left), 2.0 / (e.up + e.down), -double(e.right - e.left) / (e.right + e.left),
          -double(e.up - e.down) / (e.up + e.down)};
}

schema::CameraPass ReflectionPass() {
  return schema::CameraPass(schema::CamerasGlobals::passes_address() + 4 * schema::CameraPass::kSize);
}
}  // namespace

void Start() {
  if (!g_active.exchange(true)) {
    SDL_AddEventWatch(OnEvent, nullptr);
    if (ITC_FLAG(vr_headset) && xr::Connect()) {
      // The headset's frames are what paces the game (its thread waits for each to be drawn).
      ITC_FLAG(max_fps) = std::max(ITC_FLAG(max_fps), 144);
      ITC_LOG_INFO("vr: both sticks pressed in, Home or the middle mouse button makes where you look straight ahead");
      return;
    }
    ITC_LOG_INFO("vr: no headset: both eyes side by side in the window; the right mouse button "
                 "held looks around, the middle one looks ahead");
  }
}

bool Active() { return g_active.load(std::memory_order_relaxed); }

void LookAhead() {
  {
    std::lock_guard lock(g_mutex);
    g_mouse = {};
  }
  xr::LookAhead();
}

bool ShowHud() { return ITC_FLAG(vr_hud); }

float ReflectionStrength() {
  return float(std::clamp(ITC_FLAG(vr_reflection_strength), 0, 200)) / 100.0f;
}

bool Headset() { return xr::Connected(); }

void Show(const View& view) {
  g_shown = view;
  // Both sticks pressed in: where the head looks is straight ahead.
  static bool pressed = false;
  constexpr uint16_t kSticks = 0x40 | 0x80;
  input::XInputGamepad pad;
  const bool press = input::XInput_PeekGamepad(0, &pad) && (pad.buttons & kSticks) == kSticks;
  if (press && !pressed) {
    xr::LookAhead();
  }
  pressed = press;
  if (!view.on) {
    // (The panel is put where the head first looks, and again when it's asked for.)
    Head head;
    Pose pose;
    Eye eyes[2];
    xr::Locate(head, pose, eyes);
  }
}
const View& Shown() { return g_shown; }

Head Look(double stick) {
  View& looked = g_looked;
  looked.tracked = xr::Locate(looked.head, looked.pose, looked.eyes);
  if (looked.tracked) {
    return looked.head;  // (the stick and the mouse would turn the world around the head)
  }
  looked.eyes[0] = MadeUpEye(0);
  looked.eyes[1] = MadeUpEye(1);
  Head head;
  {
    std::lock_guard lock(g_mutex);
    head = g_mouse;
  }
  head.yaw += stick + ITC_FLAG(vr_look_yaw) * kRadian;
  head.pitch += ITC_FLAG(vr_look_pitch) * kRadian;
  head.roll += ITC_FLAG(vr_look_roll) * kRadian;
  // (The game's look has no up and down.)
  input::XInputGamepad pad;
  if (input::XInput_PeekGamepad(0, &pad) && std::abs(int(pad.thumb_ry)) > 8000) {
    const double past = (std::abs(double(pad.thumb_ry)) - 8000.0) / (32767.0 - 8000.0);
    head.pitch += std::copysign(past, double(pad.thumb_ry)) * 60.0 * kRadian;
  }
  head.pitch = std::clamp(head.pitch, -85.0 * kRadian, 85.0 * kRadian);
  looked.head = head;
  return head;
}

double ViewTangent() {
  double most = 0.0;  // (16 wide to 9 high)
  for (const Eye& e : g_looked.eyes) {
    most = std::max<double>({most, e.up, e.down, e.left * 9.0 / 16.0, e.right * 9.0 / 16.0});
  }
  return (most > 0.0 ? most : double(kUpDown)) * kRoom;
}

namespace {
double g_eye[3] = {};  // (the game's thread's)

// --vr_log_shake: the car's middle seen from the eye (meters right, up, ahead), its least and most.
void LogShake(const float world[16], const float projection[16], const float before[4],
              const float after[4], float far_out) {
  static double least[2][3], most[2][3];
  static int count = 0;
  static float last[3] = {};
  if (std::memcmp(last, world + 12, sizeof(last)) == 0) {
    return;  // (once a frame: the cockpit's draws share its place)
  }
  std::memcpy(last, world + 12, sizeof(last));
  const float* const rows[2] = {before, after};
  for (int k = 0; k < 2; k++) {
    const double seen[3] = {rows[k][0] / projection[0], rows[k][1] / projection[5], rows[k][3]};
    for (int i = 0; i < 3; i++) {
      least[k][i] = count ? std::min(least[k][i], seen[i]) : seen[i];
      most[k][i] = count ? std::max(most[k][i], seen[i]) : seen[i];
    }
  }
  if (++count == 60) {
    auto mm = [&](int k, int i) { return (most[k][i] - least[k][i]) * 1000.0; };
    ITC_LOG_INFO("vr: shake over 60 frames, {:.0f} m out: the game's {:.2f} {:.2f} {:.2f} mm, exact "
                 "{:.2f} {:.2f} {:.2f} mm (right, up, ahead)", far_out, mm(0, 0), mm(0, 1), mm(0, 2),
                 mm(1, 0), mm(1, 1), mm(1, 2));
    count = 0;
  }
}
}  // namespace

void SetEye(const double place[3]) { std::copy_n(place, 3, g_eye); }

void FromEye(uint32_t view_projection, const float world[16], float product[16]) {
  const schema::CameraPass pass(schema::CamerasGlobals::passes_address());
  if (view_projection != pass.view_projection_address() || !CockpitView() ||
      game_state::g_state.mode != game_state::Mode::kRace) {
    return;
  }
  // (The view was made from this eye, rounded: not another camera's.)
  for (int i = 0; i < 3; i++) {
    if (std::abs(guest::LoadFloat(pass.eye_x_address() + 4 * i) - g_eye[i]) > 0.01) {
      return;
    }
  }
  float seen[16], projection[16], row[4];
  guest::LoadWords(view_projection, 16, reinterpret_cast<uint32_t*>(seen));
  guest::LoadWords(pass.projection_address(), 16, reinterpret_cast<uint32_t*>(projection));
  double away[3];
  for (int i = 0; i < 3; i++) {
    away[i] = double(world[12 + i]) - g_eye[i];
  }
  for (int c = 0; c < 4; c++) {
    row[c] = float(away[0] * seen[c] + away[1] * seen[4 + c] + away[2] * seen[8 + c] +
                   projection[12 + c]);
  }
  if (ITC_FLAG(vr_log_shake) && std::hypot(away[0], away[1], away[2]) < 1.6) {
    LogShake(world, projection, product + 12, row, float(std::hypot(g_eye[0], g_eye[2])));
  }
  if (ITC_FLAG(vr_exact_eye)) {
    std::copy_n(row, 4, product + 12);
  }
}

void Seat(double place[3]) {
  place[0] = ITC_FLAG(vr_seat_right) / 100.0;
  place[1] = ITC_FLAG(vr_seat_height) / 100.0;
  place[2] = ITC_FLAG(vr_seat_forward) / 100.0;
}

Screen ScreenPlace() {
  return {std::max(ITC_FLAG(vr_screen_distance), 10) / 100.0,
          std::max(ITC_FLAG(vr_screen_width), 10) / 200.0, ITC_FLAG(vr_screen_height) / 100.0};
}

bool SeesAround(const uint32_t view_projection[16]) {
  if (!CockpitView() || game_state::g_state.mode != game_state::Mode::kRace) {
    return false;
  }
  uint32_t own[16];
  guest::LoadWords(ReflectionPass().view_projection_address(), 16, own);
  return std::memcmp(own, view_projection, sizeof(own)) == 0;
}

bool PaintBare() {
  return CockpitView() && game_state::g_state.mode == game_state::Mode::kRace &&
         ITC_FLAG(vr_reflection_strength) <= 0;
}

bool WholeCar() {
  return CockpitView() && game_state::g_state.mode == game_state::Mode::kRace &&
         ITC_FLAG(vr_whole_car);
}

bool SteeringWheel() {
  return CockpitView() && game_state::g_state.mode == game_state::Mode::kRace &&
         ITC_FLAG(vr_steering_wheel);
}

bool GarageInterior() { return Active() && ITC_FLAG(vr_garage_interior); }

void InCockpit(bool in) { g_cockpit = in; }
bool CockpitView() { return Active() && g_cockpit; }

View FrameView() {
  View view;
  if (!CockpitView() || game_state::g_state.mode != game_state::Mode::kRace) {
    return view;
  }
  // The main pass's, as this frame's draws were recorded with it.
  const uint32_t m = schema::CameraPass(schema::CamerasGlobals::passes_address()).projection_address();
  auto at = [m](int row, int column) { return guest::LoadFloat(m + 16 * row + 4 * column); };
  view.across = at(0, 0);
  view.along = at(1, 1);
  view.slope = at(2, 2);
  view.add = at(3, 2);
  view.head = g_looked.head;
  std::copy_n(g_looked.eyes, 2, view.eyes);
  view.tracked = g_looked.tracked;
  view.pose = g_looked.pose;
  view.on = view.across > 0.0f && view.along > 0.0f && view.add != 0.0f && at(2, 3) == 1.0f;
  const uint32_t looks = schema::CameraPass(schema::CamerasGlobals::passes_address()).view_address();
  const uint32_t place = schema::CamerasGlobals::passes_address();
  for (int eye = 0; eye < 2; eye++) {
    for (int i = 0; i < 3; i++) {
      view.eye_places[eye][i] =
          guest::LoadFloat(schema::CameraPass(place).eye_x_address() + 4 * i) +
          view.eyes[eye].x * guest::LoadFloat(looks + 16 * i);
    }
  }
  const schema::CameraPass around = ReflectionPass();
  auto of = [](uint32_t m, int row, int column) { return guest::LoadFloat(m + 16 * row + 4 * column); };
  for (int axis = 0; axis < 3; axis++) {
    for (int i = 0; i < 3; i++) {
      view.around_axes[axis][i] = of(around.view_address(), i, axis);
    }
  }
  view.around_across = of(around.projection_address(), 0, 0);
  view.around_along = of(around.projection_address(), 1, 1);
  view.around_slope = of(around.projection_address(), 2, 2);
  view.bare = PaintBare();
  view.around = view.on && (view.bare || (view.around_across > 0.0f && view.around_along > 0.0f &&
                                          of(around.projection_address(), 2, 3) == 1.0f));
  static bool logged = false;
  if (!logged) {
    logged = true;
    ITC_LOG_INFO("vr: the cockpit's view: {} across, {} along, depth {} and {}, w {}: {}",
                 view.across, view.along, view.slope, view.add, at(2, 3),
                 view.on ? "drawn for each eye" : "not one to draw for each eye");
    ITC_LOG_INFO("vr: the reflections' camera: {} across, {} along, depth {}: {}", view.around_across,
                 view.around_along, view.around_slope,
                 view.around ? "drawn all around" : "drawn as it is");
  }
  return view;
}

void EyeMatrix(const View& view, int eye, float out[16]) {
  const Eye& e = view.eyes[eye];
  const Lens lens = LensOf(e);
  std::fill_n(out, 16, 0.0f);
  // x' = lens.across * (x / view.across - e.x) + lens.shift_x * w, the eye's place by the 1 that
  // (z - slope * w) / add is. The depth and w stay as they are, to the bit.
  const double place = lens.across * e.x / view.add;
  out[0] = float(lens.across / view.across);
  out[8] = float(-place);
  out[12] = float(lens.shift_x + place * view.slope);
  out[5] = float(lens.along / view.along);
  out[13] = float(-lens.shift_y);  // (y down)
  out[10] = out[15] = 1.0f;
}

void AroundMatrix(const View& view, int face, float out[16]) {
  const int axis = face / 2;
  const float side = face & 1 ? -1.0f : 1.0f;
  // A place's way from the camera, in the world, by its clip x, y (down) and w.
  auto from_clip = [&](int i, int column) {
    return column == 0   ? view.around_axes[0][i] / view.around_across
           : column == 1 ? -view.around_axes[1][i] / view.around_along
           : column == 3 ? view.around_axes[2][i]
                         : 0.0f;
  };
  for (int c = 0; c < 4; c++) {
    float* column = out + 4 * c;
    column[0] = side * from_clip((axis + 1) % 3, c) / kAroundEdge;
    column[1] = -from_clip((axis + 2) % 3, c) / kAroundEdge;
    column[3] = side * from_clip(axis, c);
    // (z is slope * w + something of the camera's own, whichever way it looks.)
    column[2] = view.around_slope * (column[3] - (c == 3 ? 1.0f : 0.0f)) + (c == 2 ? 1.0f : 0.0f);
  }
}

void PanelMatrix(const View& view, int eye, float out[16]) {
  const Eye& e = view.eyes[eye];
  const Lens lens = LensOf(e);
  double axes[3][3];
  Axes(view.head, axes[0], axes[1], axes[2]);
  // The panel's place in the car for the screen's (x, y, 1), then from the head, then the eye's.
  const double* p = view.head.place;
  const Screen screen = ScreenPlace();
  const double half_high = screen.half * 9.0 / 16.0;
  double from_head[3][3];
  for (int i = 0; i < 3; i++) {
    from_head[i][0] = axes[i][0] * screen.half;
    from_head[i][1] = -axes[i][1] * half_high;  // (y down)
    from_head[i][2] = axes[i][2] * (screen.ahead - p[2]) - axes[i][0] * p[0] +
                      axes[i][1] * (screen.up - p[1]);
  }
  from_head[0][2] -= e.x;
  std::fill_n(out, 16, 0.0f);
  for (int c = 0; c < 3; c++) {
    const int column = c == 2 ? 3 : c;
    const double x = from_head[0][c], y = from_head[1][c], ahead = from_head[2][c];
    out[4 * column + 0] = float(lens.across * x + lens.shift_x * ahead);
    out[4 * column + 1] = float(-(lens.along * y + lens.shift_y * ahead));
    out[4 * column + 2] = float(0.5 * ahead);  // (no depth is tested; what's behind is left out)
    out[4 * column + 3] = float(ahead);
  }
}

void FlatRect(int eye, float out[4]) {
  float m[16];
  View ahead;
  ahead.eyes[eye] = MadeUpEye(eye);
  PanelMatrix(ahead, eye, m);
  for (int i = 0; i < 4; i++) {
    const float side = i < 2 ? -1.0f : 1.0f;
    const int row = i & 1;
    out[i] = 0.5f + 0.5f * (side * m[4 * row + row] + m[12 + row]) / m[15];
  }
}

}  // namespace vr
