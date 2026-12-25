/* An example logic mod (docs/logic-mods.md): in the career's parking areas, Y
 * gets out to walk around in first person, and Y again goes back to the menu.
 *
 *   left stick            walk
 *   right stick or d-pad  look around
 *   RB held               run
 *   A                     jump
 *
 * F2 has its speeds, eye height and head bob.
 *
 * The walker is a cylinder on the scene's triangles (get_scene): walls and cars
 * push it out sideways, and it stands on what's under its middle. */

#include <math.h>

#include "itc_mod.h"

/* The parking area's screen: a pointer to it, and its camera's fields
 * (docs/functions/location-screen.md). */
#define SCREEN 0x82814E50u
#define EYE 592    /* x, y (up), z */
#define TARGET 608 /* x, y, z */
#define ROLL 664

/* Its UI movies: the menus, and an opponent's card. */
#define MENU_MOVIE 21
#define CARD_MOVIE 30

#define TICK (1.0f / 30.0f) /* parking areas run at 30 */

/* Meters and seconds. */
#define RADIUS 0.3f
#define STEP 0.35f /* the highest step walked up, or down without falling */
#define SPEED_UP 12.0f /* how fast the speed reaches the stick's, a second */
#define GRAVITY 9.8f
#define JUMP 3.2f
#define DEAD_ZONE 0.2f
#define MOST_PITCH 1.4f
#define STRIDE 1.5f      /* a bob's length */
#define SMOOTH 12.0f     /* how fast the eye follows a step */

/* A car's box, from its middle. */
#define CAR_LENGTH 2.25f
#define CAR_WIDTH 0.9f
#define CAR_HEIGHT 1.3f

/* The player's to change (F2): meters, and radians a second; the head's bob in
 * centimeters up and down. */
static float eye_height = 1.65f, walk_speed = 2.2f, run_speed = 5.0f, turn_speed = 2.6f;
static float head_bob = 2.5f;

#define MOST_TRIANGLES 4096
#define MOST_CARS 16

static const ItcModApi* game;
static ItcFn_ParkingAreaInput previous;

static int walking, y_held, a_held;
static float feet[3], speed[3]; /* speed[1]: falling or jumping */
static int grounded;
static float yaw, pitch, walked, bob, eye_lag;
static float old_eye[3], old_target[3], old_roll;

static ItcTriangle triangles[MOST_TRIANGLES];
static uint32_t triangle_count;
static ItcMatrix cars[MOST_CARS];
static uint32_t car_count;

static float Clamp(float v, float least, float most) { return v < least ? least : v > most ? most : v; }

static float Dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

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

/* --- The scene ------------------------------------------------------------ */

/* What's around a place, for the functions below: within `reach` sideways, from
 * `below` under it to `above` over it. */
static void LookAround(const float* place, float reach, float below, float above) {
  const float low[3] = {place[0] - reach, place[1] - below, place[2] - reach};
  const float high[3] = {place[0] + reach, place[1] + above, place[2] + reach};
  triangle_count = game->get_scene(game, low, high, triangles, MOST_TRIANGLES);
}

/* The highest surface under (x, z) no higher than `top`. */
static int Floor(float x, float z, float top, float* height) {
  int found = 0;
  for (uint32_t i = 0; i < triangle_count; i++) {
    const float *a = triangles[i].corners[0], *b = triangles[i].corners[1], *c = triangles[i].corners[2];
    const float bx = b[0] - a[0], bz = b[2] - a[2], cx = c[0] - a[0], cz = c[2] - a[2];
    const float area = bx * cz - bz * cx;
    if (fabsf(area) < 1e-6f) {
      continue; /* upright */
    }
    const float u = ((x - a[0]) * cz - (z - a[2]) * cx) / area;
    const float v = ((z - a[2]) * bx - (x - a[0]) * bz) / area;
    if (u < 0.0f || v < 0.0f || u + v > 1.0f) {
      continue;
    }
    const float y = a[1] + u * (b[1] - a[1]) + v * (c[1] - a[1]);
    if (y <= top && (!found || y > *height)) {
      *height = y;
      found = 1;
    }
  }
  return found;
}

/* The nearest point of a triangle to p. */
static void Nearest(const ItcTriangle* t, const float* p, float* out) {
  const float *a = t->corners[0], *b = t->corners[1], *c = t->corners[2];
  float ab[3], ac[3], ap[3], bp[3], cp[3];
  for (int i = 0; i < 3; i++) {
    ab[i] = b[i] - a[i];
    ac[i] = c[i] - a[i];
    ap[i] = p[i] - a[i];
    bp[i] = p[i] - b[i];
    cp[i] = p[i] - c[i];
  }
  const float d1 = Dot(ab, ap), d2 = Dot(ac, ap), d3 = Dot(ab, bp), d4 = Dot(ac, bp);
  const float d5 = Dot(ab, cp), d6 = Dot(ac, cp);
  const float va = d3 * d6 - d5 * d4, vb = d5 * d2 - d1 * d6, vc = d1 * d4 - d3 * d2;
  float v, w; /* a + v ab + w ac */
  if (d1 <= 0.0f && d2 <= 0.0f) {
    v = w = 0.0f;
  } else if (d3 >= 0.0f && d4 <= d3) {
    v = 1.0f, w = 0.0f;
  } else if (d6 >= 0.0f && d5 <= d6) {
    v = 0.0f, w = 1.0f;
  } else if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
    v = d1 / (d1 - d3), w = 0.0f;
  } else if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
    v = 0.0f, w = d2 / (d2 - d6);
  } else if (va <= 0.0f && d4 >= d3 && d5 >= d6) {
    w = (d4 - d3) / ((d4 - d3) + (d5 - d6)), v = 1.0f - w;
  } else {
    const float all = va + vb + vc;
    if (!(fabsf(all) > 1e-12f)) {
      v = w = 0.0f; /* no area */
    } else {
      v = vb / all, w = vc / all;
    }
  }
  for (int i = 0; i < 3; i++) {
    out[i] = a[i] + v * ab[i] + w * ac[i];
  }
}

/* Pushes `place` (its feet) out of the walls, sideways: spheres up the body, from
 * above a step. How far it's still inside one. */
static float PushOutOfWalls(float* place) {
  static const float kHeights[] = {STEP + RADIUS, 1.0f, 1.4f};
  float deepest = 0.0f;
  for (int round = 0; round < 4; round++) {
    deepest = 0.0f;
    for (uint32_t i = 0; i < triangle_count; i++) {
      for (int k = 0; k < 3; k++) {
        const float middle[3] = {place[0], place[1] + kHeights[k], place[2]};
        float at[3];
        Nearest(&triangles[i], middle, at);
        const float x = middle[0] - at[0], y = middle[1] - at[1], z = middle[2] - at[2];
        const float aside = sqrtf(x * x + z * z);
        if (x * x + y * y + z * z >= RADIUS * RADIUS || aside < 1e-4f) {
          continue;
        }
        const float push = sqrtf(RADIUS * RADIUS - y * y) - aside;
        place[0] += x / aside * push;
        place[2] += z / aside * push;
        deepest = push > deepest ? push : deepest;
      }
    }
    if (deepest < 0.001f) {
      break;
    }
  }
  return deepest;
}

/* And out of the cars, whose length is along their x axis. */
static void PushOutOfCars(float* place) {
  for (uint32_t i = 0; i < car_count; i++) {
    const ItcMatrix* car = &cars[i];
    const float from[3] = {place[0] - car->place[0], 0.0f, place[2] - car->place[2]};
    if (place[1] > car->place[1] + CAR_HEIGHT || place[1] + eye_height < car->place[1]) {
      continue;
    }
    const float along = Dot(from, car->x), across = Dot(from, car->z);
    const float inside_x = CAR_LENGTH + RADIUS - fabsf(along);
    const float inside_z = CAR_WIDTH + RADIUS - fabsf(across);
    if (inside_x <= 0.0f || inside_z <= 0.0f) {
      continue;
    }
    const float* axis = inside_x < inside_z ? car->x : car->z;
    const float push = inside_x < inside_z ? copysignf(inside_x, along) : copysignf(inside_z, across);
    place[0] += axis[0] * push;
    place[2] += axis[2] * push;
  }
}

/* Whether there's room to stand at a place, on the floor found under it. */
static int RoomAt(float* place, float drop) {
  LookAround(place, 1.0f, drop, 2.0f);
  float height;
  if (!Floor(place[0], place[2], place[1], &height)) {
    return 0;
  }
  place[1] = height;
  LookAround(place, 1.0f, 1.0f, 2.0f);
  float moved[3] = {place[0], place[1], place[2]};
  PushOutOfWalls(moved);
  PushOutOfCars(moved);
  return fabsf(moved[0] - place[0]) + fabsf(moved[2] - place[2]) < 0.01f;
}

/* --- Walking -------------------------------------------------------------- */

/* One part of a tick's way, short enough not to pass through a wall. */
static void Move(float time) {
  float to[3] = {feet[0] + speed[0] * time, feet[1], feet[2] + speed[2] * time};
  PushOutOfWalls(to);
  PushOutOfCars(to);
  float height;
  const float stuck = PushOutOfWalls(to);
  if (stuck > 0.05f || !Floor(to[0], to[2], feet[1] + STEP, &height)) {
    /* A gap too narrow, or the scenery's end: stay. */
    to[0] = feet[0];
    to[2] = feet[2];
    if (!Floor(to[0], to[2], feet[1] + STEP, &height)) {
      height = feet[1];
    }
  }
  const float before = feet[1];
  if (grounded && before - height <= STEP) {
    feet[1] = height;
    eye_lag += before - height; /* the eye follows smoothly */
  } else {
    speed[1] -= GRAVITY * time;
    feet[1] += speed[1] * time;
    grounded = feet[1] <= height;
    if (grounded) {
      feet[1] = height;
      speed[1] = 0.0f;
    }
  }
  feet[0] = to[0];
  feet[2] = to[2];
}

/* A stick with its dead zone, finer near its middle. */
static void Stick(float* x, float* y) {
  const float size = sqrtf(*x * *x + *y * *y);
  if (size < DEAD_ZONE) {
    *x = *y = 0.0f;
    return;
  }
  const float past = Clamp((size - DEAD_ZONE) / (1.0f - DEAD_ZONE), 0.0f, 1.0f);
  *x *= past / size;
  *y *= past / size;
}

/* The d-pad as a stick, for the keyboard. */
static float Keys(uint32_t buttons, uint32_t less, uint32_t more) {
  return (buttons & more ? 1.0f : 0.0f) - (buttons & less ? 1.0f : 0.0f);
}

static void Walk(uint32_t screen, const ItcPad* pad) {
  float side = pad->left_x, ahead = pad->left_y, turn = pad->right_x, tilt = pad->right_y;
  Stick(&side, &ahead);
  Stick(&turn, &tilt);
  turn = Clamp(turn * fabsf(turn) + Keys(pad->buttons, ITC_PAD_LEFT, ITC_PAD_RIGHT), -1.0f, 1.0f);
  tilt = Clamp(tilt * fabsf(tilt) + Keys(pad->buttons, ITC_PAD_DOWN, ITC_PAD_UP), -1.0f, 1.0f);
  yaw += turn * turn_speed * TICK;
  pitch = Clamp(pitch + tilt * turn_speed * 0.7f * TICK, -MOST_PITCH, MOST_PITCH);

  const float fast = pad->buttons & ITC_PAD_RB ? run_speed : walk_speed;
  const float wanted_x = (sinf(yaw) * ahead + cosf(yaw) * side) * fast;
  const float wanted_z = (cosf(yaw) * ahead - sinf(yaw) * side) * fast;
  /* Less say in the air. */
  const float follow = Clamp(SPEED_UP * TICK * (grounded ? 1.0f : 0.2f), 0.0f, 1.0f);
  speed[0] += (wanted_x - speed[0]) * follow;
  speed[2] += (wanted_z - speed[2]) * follow;
  const int a = (pad->buttons & ITC_PAD_A) != 0;
  if (a && !a_held && grounded) {
    speed[1] = JUMP;
    grounded = 0;
  }
  a_held = a;

  const float was[3] = {feet[0], feet[1], feet[2]};
  car_count = game->get_cars(game, cars, MOST_CARS);
  LookAround(feet, 1.0f, 3.0f, 2.5f);
  for (int i = 0; i < 4; i++) {
    Move(TICK / 4);
  }
  const float x = feet[0] - was[0], z = feet[2] - was[2];
  const float went = sqrtf(x * x + z * z);
  /* What a wall stopped is lost. */
  speed[0] = x / TICK;
  speed[2] = z / TICK;

  walked += grounded ? went : 0.0f;
  const float full = grounded ? Clamp(went / (walk_speed * TICK), 0.0f, 1.0f) : 0.0f;
  bob += (full - bob) * 0.2f;
  eye_lag -= eye_lag * Clamp(SMOOTH * TICK, 0.0f, 1.0f);
  const float eye[3] = {feet[0],
                        feet[1] + eye_height + eye_lag + bob * head_bob * 0.01f * sinf(walked / STRIDE * 6.2832f),
                        feet[2]};
  const float target[3] = {eye[0] + sinf(yaw) * cosf(pitch), eye[1] + sinf(pitch),
                           eye[2] + cosf(yaw) * cosf(pitch)};
  Store3(screen + EYE, eye);
  Store3(screen + TARGET, target);
}

/* --- Getting out and back ------------------------------------------------- */

/* Where to stand: under the menu's camera when that's near the ground, else by one
 * of the cars. */
static int FindPlace(void) {
  car_count = game->get_cars(game, cars, MOST_CARS);
  float place[3] = {old_eye[0], old_eye[1], old_eye[2]};
  if (RoomAt(place, 4.0f)) {
    for (int k = 0; k < 3; k++) {
      feet[k] = place[k];
    }
    return 1;
  }
  for (uint32_t i = 0; i < car_count; i++) {
    for (int way = 0; way < 16; way++) {
      const float angle = (float)way * 0.7854f, away = way < 8 ? 3.5f : 5.0f;
      const float by[3] = {cars[i].place[0] + sinf(angle) * away, cars[i].place[1] + 1.0f,
                           cars[i].place[2] + cosf(angle) * away};
      float at[3] = {by[0], by[1], by[2]};
      if (RoomAt(at, 2.0f)) {
        for (int k = 0; k < 3; k++) {
          feet[k] = at[k];
        }
        yaw = atan2f(cars[i].place[0] - at[0], cars[i].place[2] - at[2]);
        pitch = -0.1f;
        return 1;
      }
    }
  }
  return 0;
}

static int GetOut(uint32_t screen) {
  Load3(screen + EYE, old_eye);
  Load3(screen + TARGET, old_target);
  old_roll = game->load_float(game, screen + ROLL);
  yaw = atan2f(old_target[0] - old_eye[0], old_target[2] - old_eye[2]);
  pitch = 0.0f;
  if (!FindPlace()) {
    game->log(game, "nowhere to stand");
    return 0;
  }
  speed[0] = speed[1] = speed[2] = 0.0f;
  walked = bob = eye_lag = 0.0f;
  grounded = 1;
  game->store_float(game, screen + ROLL, 0.0f);
  game->hide_ui_movie(game, MENU_MOVIE, 1);
  game->hide_ui_movie(game, CARD_MOVIE, 1);
  return 1;
}

static void GoBack(uint32_t screen) {
  Store3(screen + EYE, old_eye);
  Store3(screen + TARGET, old_target);
  game->store_float(game, screen + ROLL, old_roll);
  game->hide_ui_movie(game, MENU_MOVIE, 0);
  game->hide_ui_movie(game, CARD_MOVIE, 0);
}

static void Input(const ItcParkingAreaPage* page) {
  const uint32_t screen = game->load_u32(game, SCREEN);
  ItcPad pad = {0};
  game->pad(game, 0, &pad);
  const int y = (pad.buttons & ITC_PAD_Y) != 0;
  if (y && !y_held) {
    if (walking) {
      GoBack(screen);
      walking = 0;
    } else {
      walking = GetOut(screen);
    }
  }
  y_held = y;
  if (walking) {
    Walk(screen, &pad);
  } else {
    previous(page);
  }
}

ITC_MOD_INIT(api) {
  game = api;
  api->keep_scene(api);
  api->option_slider(api, "Walking speed", &walk_speed, 0.5f, 6.0f);
  api->option_slider(api, "Running speed", &run_speed, 1.0f, 15.0f);
  api->option_slider(api, "Turning speed", &turn_speed, 0.5f, 6.0f);
  api->option_slider(api, "Eye height", &eye_height, 0.5f, 2.5f);
  api->option_slider(api, "Head bob", &head_bob, 0.0f, 10.0f);
  return ITC_HOOK(api, ParkingAreaInput, Input, &previous);
}
