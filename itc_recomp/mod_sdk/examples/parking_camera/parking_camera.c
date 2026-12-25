/* An example logic mod (docs/logic-mods.md): in the career's parking areas, Y
 * lets go of the camera to fly it around, and Y again puts it back.
 *
 *   left stick            move, the way the camera looks
 *   right stick or d-pad  look around
 *   right, left trigger   up, down
 *   RB held               faster
 *
 * It goes through walls. The menu is hidden and gets no input meanwhile. */

#include <math.h>

#include "itc_mod.h"

/* The parking area's screen: a pointer to it, and its camera's fields
 * (docs/functions/location-screen.md). */
#define SCREEN 0x82814E50u
#define EYE 592     /* x, y (up), z */
#define TARGET 608  /* x, y, z */
#define ROLL 664

/* Its UI movies: the menus, and an opponent's card. */
#define MENU_MOVIE 21
#define CARD_MOVIE 30

#define TICK (1.0f / 30.0f) /* parking areas run at 30 */
#define SPEED 4.0f          /* meters a second */
#define FASTER 4.0f         /* times that with RB */
#define TURN 2.0f           /* radians a second */
#define DEAD_ZONE 0.2f
#define MOST_PITCH 1.5f     /* just short of straight up or down */

static const ItcModApi* game;
static ItcFn_ParkingAreaInput previous;

static int flying, y_held;
static float eye[3], yaw, pitch;
static float old_eye[3], old_target[3], old_roll;

static void Load3(uint32_t address, float* v) {
  for (uint32_t i = 0; i < 3; i++) {
    v[i] = game->load_float(game, address + 4 * i);
  }
}

static void Store3(uint32_t address, const float* v) {
  for (uint32_t i = 0; i < 3; i++) {
    game->store_float(game, address + 4 * i, v[i]);
  }
}

static float Stick(float v) {
  const float size = fabsf(v);
  return size < DEAD_ZONE ? 0.0f : copysignf((size - DEAD_ZONE) / (1.0f - DEAD_ZONE), v);
}

/* The d-pad as a stick, for the keyboard. */
static float Keys(uint32_t buttons, uint32_t less, uint32_t more) {
  return (buttons & more ? 1.0f : 0.0f) - (buttons & less ? 1.0f : 0.0f);
}

static float Clamp(float v, float most) { return v < -most ? -most : v > most ? most : v; }

static void Start(uint32_t screen) {
  Load3(screen + EYE, old_eye);
  Load3(screen + TARGET, old_target);
  old_roll = game->load_float(game, screen + ROLL);
  /* From where the camera is, looking where it looks. */
  float to[3];
  for (int i = 0; i < 3; i++) {
    eye[i] = old_eye[i];
    to[i] = old_target[i] - old_eye[i];
  }
  yaw = atan2f(to[0], to[2]);
  pitch = Clamp(atan2f(to[1], sqrtf(to[0] * to[0] + to[2] * to[2])), MOST_PITCH);
  game->store_float(game, screen + ROLL, 0.0f);
  game->hide_ui_movie(game, MENU_MOVIE, 1);
  game->hide_ui_movie(game, CARD_MOVIE, 1);
}

static void Stop(uint32_t screen) {
  Store3(screen + EYE, old_eye);
  Store3(screen + TARGET, old_target);
  game->store_float(game, screen + ROLL, old_roll);
  game->hide_ui_movie(game, MENU_MOVIE, 0);
  game->hide_ui_movie(game, CARD_MOVIE, 0);
}

static void Fly(uint32_t screen, const ItcPad* pad) {
  const float side = Stick(pad->left_x), ahead = Stick(pad->left_y);
  const float up = pad->right_trigger - pad->left_trigger;
  const float turn = Clamp(Stick(pad->right_x) + Keys(pad->buttons, ITC_PAD_LEFT, ITC_PAD_RIGHT), 1.0f);
  const float tilt = Clamp(Stick(pad->right_y) + Keys(pad->buttons, ITC_PAD_DOWN, ITC_PAD_UP), 1.0f);
  yaw += turn * TURN * TICK;
  pitch = Clamp(pitch + tilt * TURN * TICK, MOST_PITCH);

  const float forward[3] = {sinf(yaw) * cosf(pitch), sinf(pitch), cosf(yaw) * cosf(pitch)};
  const float right[3] = {cosf(yaw), 0.0f, -sinf(yaw)};
  const float step = SPEED * TICK * (pad->buttons & ITC_PAD_RB ? FASTER : 1.0f);
  float target[3];
  for (int i = 0; i < 3; i++) {
    eye[i] += (forward[i] * ahead + right[i] * side + (i == 1 ? up : 0.0f)) * step;
    target[i] = eye[i] + forward[i];
  }
  Store3(screen + EYE, eye);
  Store3(screen + TARGET, target);
}

static void Input(const ItcParkingAreaPage* page) {
  const uint32_t screen = game->load_u32(game, SCREEN);
  ItcPad pad;
  const int connected = game->pad(game, 0, &pad);
  const int y = connected && (pad.buttons & ITC_PAD_Y);
  if (y && !y_held) {
    flying = !flying;
    if (flying) {
      Start(screen);
    } else {
      Stop(screen);
    }
  }
  y_held = y;
  if (!flying) {
    previous(page);
  } else if (connected) {
    Fly(screen, &pad);
  }
}

ITC_MOD_INIT(api) {
  game = api;
  return ITC_HOOK(api, ParkingAreaInput, Input, &previous);
}
