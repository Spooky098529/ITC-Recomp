// What the VR renderer (--renderer=vulkan-vr, docs/vulkan-vr.md) and the game share: where the head
// is and what each eye sees: the headset's, by OpenXR (openxr.h), or without one made up (the mouse,
// a pad's stick, flags) and both eyes shown side by side in the window. The game's cockpit camera (camera_modes/chase.cpp) looks
// where the head does, with a view wide enough for both eyes; the renderer draws that view's draws
// once an eye, each moved by a matrix (EyeMatrix) from the game's clip space to the eye's.

#pragma once

#include <atomic>
#include <cstdint>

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
  float eye_places[2][3] = {};  // in the world
  // The reflections' camera (pass 4): `around` with one to draw all around, its right, up and ahead
  // in the world, its projection.
  bool around = false;
  bool bare = false;  // the paint reflects nothing (PaintBare): that camera draws nothing
  float around_axes[3][3] = {};
  float around_across = 1.0f, around_along = 1.0f, around_slope = 0.0f;
};

// The renderer's start, any thread's question: whether this is the VR renderer.
void Start();
bool Active();
void LookAhead();  // where the head looks now is straight ahead
bool ShowHud();    // the race's HUD is wanted
float ReflectionStrength();  // the cars' reflections', 1 for the game's
bool Headset();  // there's one in use
// The render thread: the frame begun is seen as `view` (not on: flat).
void Show(const View& view);
const View& Shown();

// The game's thread. The cockpit camera: the head now (`stick`: the game's own look to the side,
// added), the view that frame is drawn with; the tangent of half its height, for both eyes.
Head Look(double stick);
double ViewTangent();
// Where the cockpit camera's eye is in the world, as doubles: the game's floats are a millimeter apart
// 8 km from the map's origin, which shakes what's near the head. FromEye makes what `world` places in
// the main view (`view_projection`, their addresses) from it: the last row of world x view x
// projection, from the difference of the two places. Nothing done for any other view.
void SetEye(const double place[3]);
void FromEye(uint32_t view_projection, const float world[16], float product[16]);
// Where the seat is from the game's cockpit camera, which is far back for a headset: meters right,
// up, ahead.
void Seat(double place[3]);
// The cars' reflections in the cockpit's view: camera pass 4, which the game draws looking one way,
// is drawn all around (AroundMatrix) into tiles of its picture. Whether `view_projection` (16 words,
// as guest::LoadWords gives them) is that pass's, whose shapes are then all drawn, not only those
// it looks at.
bool SeesAround(const uint32_t view_projection[16]);
bool PaintBare();  // from the cockpit in a race, with the reflections' strength 0: the pass is left out
bool WholeCar();   // from the cockpit in a race: the car is drawn whole, not the game's cockpit model
bool SteeringWheel();  // from the cockpit in a race: its steering wheel is drawn, which the game hides
bool GarageInterior();  // the garage's cabin is drawn around the cockpit's (garage_cabin.h)
void InCockpit(bool in);  // whether the race's camera is the cockpit's
bool CockpitView();       // and this is the VR renderer
View FrameView();         // at the frame's hand-over

// Column matrices for clip spaces with y down (the shaders' gl_Position), whole an eye's: from the
// game's camera's to an eye's; from the screen's (-1 to 1, w 1) to a panel's before the car, seen by
// an eye.
void EyeMatrix(const View& view, int eye, float out[16]);
void PanelMatrix(const View& view, int eye, float out[16]);
// From the reflections' camera's clip space to a face's, of the six around it: 2 * the world's axis it
// looks along (x, y, z), + 1 looking down it. Its right is the next axis (turned with it), its up the
// one after. A face sees kAroundEdge past its sides, so what's read near them isn't cut off there. In
// the picture they're 3 across and 2 down. (glsl/enhanced/car_lamps.frag's CAR_CUBE has these too.)
constexpr int kFaces = 6, kFacesAcross = 3, kFacesDown = 2;
constexpr float kAroundEdge = 1.02f;
void AroundMatrix(const View& view, int face, float out[16]);
// The panel seen by an eye looking straight ahead, for what's all flat: left, top, right and bottom,
// 0 to 1 of the eye's picture.
void FlatRect(int eye, float out[4]);

}  // namespace vr
