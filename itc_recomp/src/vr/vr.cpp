#include "vr/vr.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <mutex>

#include "base/flags.h"
#include "base/log.h"
#include "game_state/game_state.h"
#include "guest.h"
#include "input/xinput.h"
#include "schema/cameras.h"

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
// The panel: meters ahead, and half its width.
constexpr double kPanelAhead = 2.0, kPanelHalf = 1.3;

std::atomic<bool> g_active{false};
std::mutex g_mutex;
Head g_mouse;       // the mouse's part
bool g_held = false;
bool g_cockpit = false;  // the game's thread's
Head g_head;             // and the cockpit camera's last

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
}  // namespace

void Start() {
  if (!g_active.exchange(true)) {
    SDL_AddEventWatch(OnEvent, nullptr);
    ITC_LOG_INFO("vr: no headset: both eyes side by side in the window; the right mouse button "
                 "held looks around, the middle one looks ahead");
  }
}

bool Active() { return g_active.load(std::memory_order_relaxed); }

Eye EyeOf(int eye) {
  const float x = float(ITC_FLAG(vr_eye_distance)) / 2000.0f;
  return eye == 0 ? Eye{-x, kOuter, kInner, kUpDown, kUpDown} : Eye{x, kInner, kOuter, kUpDown, kUpDown};
}

Head Look(double stick) {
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
  g_head = head;
  return head;
}

double ViewTangent() { return kUpDown * kRoom; }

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
  view.head = g_head;
  view.on = view.across > 0.0f && view.along > 0.0f && view.add != 0.0f && at(2, 3) == 1.0f;
  static bool logged = false;
  if (!logged) {
    logged = true;
    ITC_LOG_INFO("vr: the cockpit's view: {} across, {} along, depth {} and {}, w {}: {}",
                 view.across, view.along, view.slope, view.add, at(2, 3),
                 view.on ? "drawn for each eye" : "not one to draw for each eye");
  }
  return view;
}

void EyeMatrix(const View& view, int eye, float out[16]) {
  const Eye e = EyeOf(eye);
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

void PanelMatrix(const View& view, int eye, float out[16]) {
  const Eye e = EyeOf(eye);
  const Lens lens = LensOf(e);
  double axes[3][3];
  Axes(view.head, axes[0], axes[1], axes[2]);
  // The panel's place in the car for the screen's (x, y, 1), then from the head, then the eye's.
  const double* p = view.head.place;
  const double half_high = kPanelHalf * 9.0 / 16.0;
  double from_head[3][3];
  for (int i = 0; i < 3; i++) {
    from_head[i][0] = axes[i][0] * kPanelHalf;
    from_head[i][1] = -axes[i][1] * half_high;  // (y down)
    from_head[i][2] = axes[i][2] * (kPanelAhead - p[2]) - axes[i][0] * p[0] - axes[i][1] * p[1];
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
  PanelMatrix({}, eye, m);
  for (int i = 0; i < 4; i++) {
    const float side = i < 2 ? -1.0f : 1.0f;
    const int row = i & 1;
    out[i] = 0.5f + 0.5f * (side * m[4 * row + row] + m[12 + row]) / m[15];
  }
}

}  // namespace vr
