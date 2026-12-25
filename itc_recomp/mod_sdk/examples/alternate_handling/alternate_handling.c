/* An example logic mod (docs/logic-mods.md): handling closer to a racing simulator's.
 *
 * The game's tires grip two to three times as hard as real ones and its cars hardly
 * lean. Here the tires have a road tire's grip; they give the most at a few degrees of
 * slip and less past it, take a moment to build it up, share it between cornering and
 * the engine or brakes, and gain less of it the more weight is on them. The body leans
 * and dives, which moves that weight, and the steering takes time. */

#include <math.h>

#include "itc_mod.h"

static const ItcModApi* itc;
static ItcFn_VehicleSteerTowards previous_steer;
static ItcFn_VehicleSetSteering previous_ai_steer;
static ItcFn_VehicleAntiLock previous_anti_lock;
static ItcFn_VehicleUpdateTireGrip previous_grip;
static ItcFn_VehicleUpdateTireForces previous_tires;
static ItcFn_VehicleApplyForces previous_apply;

static float grip = 62.0f;           /* percent of the game's */
static float peak = 6.5f;            /* the slip angle with the most grip, degrees */
static float sliding = 78.0f;        /* percent of the grip left far past it */
static float lean = 100.0f;          /* percent */
static float steering_speed = 75.0f; /* percent of the game's */
static int32_t no_abs = 0;
static int32_t everyone = 0; /* the opponents too */

typedef struct Car {
  const ItcVehicle* vehicle;
  int player;
  float lateral[4];     /* each tire's force across, built up over the road rolled */
  float across, along;  /* the tires' forces on the body, smoothed */
} Car;
static Car cars[32];
static unsigned next_slot;

static Car* Find(const ItcVehicle* v) {
  for (unsigned i = 0; i < 32; i++) {
    if (cars[i].vehicle == v) {
      return &cars[i];
    }
  }
  const Car fresh = {v, 0, {0, 0, 0, 0}, 0, 0};
  Car* c = &cars[next_slot++ % 32];
  *c = fresh;
  return c;
}

/* The car, if it's one of those changed. */
static Car* Changed(const ItcVehicle* v) {
  Car* c = Find(v);
  return c->player || everyone ? c : 0;
}

static float Clamp(float x, float least, float most) {
  return x < least ? least : x > most ? most : x;
}

static uint32_t Steer(ItcVehicle* v, double target, double dt, double rate, uint32_t left,
                      uint32_t right, double* call) {
  Find(v)->player = 1;
  return previous_steer(v, target, dt * steering_speed * 0.01, rate, left, right, call);
}

static double AiSteer(ItcVehicle* v, double steering) {
  Find(v)->player = 0;
  return previous_ai_steer(v, steering);
}

static void AntiLock(ItcVehicle* v) {
  const uint8_t abs = v->abs;
  if (no_abs && Changed(v)) {
    v->abs = 0;
  }
  previous_anti_lock(v);
  v->abs = abs;
}

static void Grip(ItcVehicle* v) {
  previous_grip(v);
  if (!Changed(v)) {
    return;
  }
  float even = 0;
  for (int i = 0; i < 4; i++) {
    even += v->wheels[i].load * 0.25f;
  }
  for (int i = 0; i < 4 && even > 0; i++) {
    /* Twice the weight, a fifth less grip for it. */
    const float heavy = Clamp(1.0f - 0.2f * (v->wheels[i].load / even - 1.0f), 0.75f, 1.15f);
    v->wheels[i].force_limit *= grip * 0.01f * heavy;
  }
}

/* A tire's grip in use, 0 to 1, by its slip in parts of the peak's. */
static float Curve(float slip) {
  const float bell = 2 * slip / (1 + slip * slip);
  const float left = sliding * 0.01f;
  return slip < 1 ? bell : left + (1 - left) * bell;
}

static uint32_t Tires(ItcVehicle* v, uint32_t call) {
  const uint32_t result = previous_tires(v, call);
  Car* c = Changed(v);
  if (!c) {
    return result;
  }
  /* The game's own below walking pace or so, where slip angles mean nothing. */
  const float share = Clamp((v->speed - 4.0f) / 6.0f, 0, 1);
  const float built = Clamp(v->speed * v->substep_dt / 0.45f, 0, 1);
  for (int i = 0; i < 4; i++) {
    ItcVehicleWheel* w = &v->wheels[i];
    const float limit = w->force_limit;
    if (!w->on_ground || limit <= 0) {
      c->lateral[i] = 0;
      continue;
    }
    float angle = fabsf(w->slip_angle);
    if (angle > 1.5707963f) {
      angle = fabsf(3.1415927f - angle);
    }
    const float slip = tanf(Clamp(angle, 0, 1.5f)) / tanf(peak * 0.01745329f);
    /* What the engine and brakes leave. */
    const float used = Clamp(w->longitudinal_force / limit, -1, 1);
    const float left = sqrtf(Clamp(1 - used * used, 0.04f, 1));
    const float force = limit * Curve(slip) * left * (w->slip_side < 0 ? -1.0f : 1.0f);
    c->lateral[i] += (force - c->lateral[i]) * built;
    w->lateral_force += (c->lateral[i] - w->lateral_force) * share;
  }
  return result;
}

static uint32_t Apply(ItcVehicle* v, uint32_t call) {
  Car* c = Changed(v);
  if (c && v->wheels_on_ground >= 3) {
    float across = 0, along = 0;
    for (int i = 0; i < 4; i++) {
      across += v->wheels[i].lateral_force;
      along += v->wheels[i].longitudinal_force;
    }
    const float smooth = Clamp(v->dt / 0.08f, 0, 1);
    c->across += (across - c->across) * smooth;
    c->along += (along - c->along) * smooth;
    /* As if the body's weight were higher up: its outer side, or its nose under the
     * brakes, pushed down and the other side up by as much. */
    const float height = 0.09f * lean * 0.01f;
    const float wheelbase = itc->load_float(itc, v->car_data + 4);
    const float track = itc->load_float(itc, v->car_data + 8);
    const float roll = c->across * height / (2 * track);
    const float pitch = c->along * height / (2 * wheelbase);
    float* wheels = &v->wheel_accumulators_0_x;
    for (int i = 0; i < 4; i++) {
      const ItcVehicleWheel *w = &v->wheels[i], *other = &v->wheels[i ^ 1];
      const float right = (w->contact_point_x - other->contact_point_x) * v->ground_side_x +
                          (w->contact_point_y - other->contact_point_y) * v->ground_side_y +
                          (w->contact_point_z - other->contact_point_z) * v->ground_side_z;
      const float up = (right > 0 ? roll : -roll) + (i < 2 ? pitch : -pitch);
      wheels[4 * i] += v->ground_up_x * up;
      wheels[4 * i + 1] += v->ground_up_y * up;
      wheels[4 * i + 2] += v->ground_up_z * up;
    }
  }
  return previous_apply(v, call);
}

ITC_MOD_INIT(api) {
  itc = api;
  api->option_slider(api, "Grip (%)", &grip, 30, 100);
  api->option_slider(api, "Best slip angle (degrees)", &peak, 4, 16);
  api->option_slider(api, "Grip left when sliding (%)", &sliding, 40, 100);
  api->option_slider(api, "Body lean (%)", &lean, 0, 300);
  api->option_slider(api, "Steering speed (%)", &steering_speed, 20, 100);
  api->option_checkbox(api, "No ABS", &no_abs);
  api->option_checkbox(api, "Opponents too", &everyone);
  return ITC_HOOK(api, VehicleSteerTowards, Steer, &previous_steer) &&
         ITC_HOOK(api, VehicleSetSteering, AiSteer, &previous_ai_steer) &&
         ITC_HOOK(api, VehicleAntiLock, AntiLock, &previous_anti_lock) &&
         ITC_HOOK(api, VehicleUpdateTireGrip, Grip, &previous_grip) &&
         ITC_HOOK(api, VehicleUpdateTireForces, Tires, &previous_tires) &&
         ITC_HOOK(api, VehicleApplyForces, Apply, &previous_apply);
}
