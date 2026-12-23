// What the VR renderer (--renderer=vulkan-vr, docs/vulkan-vr.md) and the game share: where the head
// is and what each eye sees: the headset's, by OpenXR (openxr.h), or without one made up (the mouse,
// a pad's stick, flags) and both eyes shown side by side in the window. The game's cockpit camera (camera_modes/chase.cpp) looks
// where the head does, with a view wide enough for both eyes; the renderer draws that view's draws
// once an eye, each moved by a matrix (EyeMatrix) from the game's clip space to the eye's.

#pragma once

#include <atomic>

namespace vr {

// The head from where it is when it looks straight ahead in the car: radians, turned right, up and
// leaned to the right; meters right, up and ahead.
struct Head {
  double yaw = 0.0, pitch = 0.0, roll = 0.0;
  double place[3] = {};
};
// An eye: meters to the right of the head's middle, and how far it sees to each side (tangents).
struct Eye {
  float x;
  float left, right, up, down;
};
// The head as OpenXR has it: a quaternion (x, y, z, w) and meters (right, up, back).
struct Pose {
  float turn[4] = {0, 0, 0, 1};
  float place[3] = {};
};
// The screen what's flat is shown on, the HUD too: meters ahead, half its width, and up.
struct Screen {
  double ahead, half, up;
};
Screen ScreenPlace();
// The game's camera a frame is drawn from (a packet's; `on`: from the cockpit, in VR).
struct View {
  bool on = false;
  Head head;
  Eye eyes[2] = {};
  bool tracked = false;  // the head is the headset's, as `pose` has it
  Pose pose;
  // Its projection: clip x = across * x, y = along * y, z = slope * w + add, w the distance ahead.
  float across = 1.0f, along = 1.0f, slope = 0.0f, add = 1.0f;
};

// The renderer's start, any thread's question: whether this is the VR renderer.
void Start();
bool Active();
void LookAhead();  // where the head looks now is straight ahead
bool ShowHud();    // the race's HUD is wanted
bool Headset();  // there's one in use
// The render thread: the frame begun is seen as `view` (not on: flat).
void Show(const View& view);
const View& Shown();

// The game's thread. The cockpit camera: the head now (`stick`: the game's own look to the side,
// added), the view that frame is drawn with; the tangent of half its height, for both eyes.
Head Look(double stick);
double ViewTangent();
// Where the seat is from the game's cockpit camera, which is far back for a headset: meters right,
// up, ahead.
void Seat(double place[3]);
// The cars' paint finds its reflection by the view's axes, in a picture drawn looking back past the
// game's camera: both kept the car's (`right`, `up`, `ahead`, in the world), or what's reflected
// would move with the head. CarAxes sets them; SteadyReflections puts them in the view's matrix a
// car's drawn with (its first three rows), and does nothing but in VR from the cockpit, for the view
// looking `facing`, the head's way (the mirror's cars keep their own).
void CarAxes(const double right[3], const double up[3], const double ahead[3],
             const double facing[3]);
void SteadyReflections(float view[12]);
void InCockpit(bool in);  // whether the race's camera is the cockpit's
bool CockpitView();       // and this is the VR renderer
View FrameView();         // at the frame's hand-over

// Column matrices for clip spaces with y down (the shaders' gl_Position), whole an eye's: from the
// game's camera's to an eye's; from the screen's (-1 to 1, w 1) to a panel's before the car, seen by
// an eye.
void EyeMatrix(const View& view, int eye, float out[16]);
void PanelMatrix(const View& view, int eye, float out[16]);
// The panel seen by an eye looking straight ahead, for what's all flat: left, top, right and bottom,
// 0 to 1 of the eye's picture.
void FlatRect(int eye, float out[4]);

}  // namespace vr
