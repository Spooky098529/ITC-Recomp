/* An example logic mod (docs/logic-mods.md): arcade drifting for the player's car, in
 * the manner of Ridge Racer 7.
 *
 * Off the throttle (or on the brake) while steering, the car starts to drift. From
 * then on it's driven by a rule and not by its tires: the stick sets how far the nose
 * points into the corner and how tightly the car goes round, and it keeps its speed.
 * Steering the other way, or letting go of the stick, straightens it. Otherwise it's
 * the game's own handling with more grip and quicker steering.
 *
 * Left is positive for the angles here, as for the car's turning; the game's
 * steering_input and sideways values are positive to the right. */

#include <math.h>

#include "itc_mod.h"

#define DEGREES 0.01745329f

static const ItcModApi* itc;
static ItcFn_VehicleSteerTowards previous_steer;
static ItcFn_VehicleSetSteering previous_ai_steer;
static ItcFn_VehicleUpdateSteering previous_wheels;
static ItcFn_VehicleEngineTorque previous_torque;
static ItcFn_VehicleUpdateTireGrip previous_grip;
static ItcFn_VehicleUpdateTireForces previous_tires;
static ItcFn_VehicleApplyForces previous_apply;

static float drift_angle = 38.0f; /* the most, in degrees */
static float cornering = 100.0f;  /* percent: how tightly a drift goes round */
static float grip = 120.0f;       /* percent of the game's, when not drifting */
static float power = 115.0f;      /* percent of the game's torque */

typedef struct Drift {
  const ItcVehicle* vehicle; /* one the player drives; null for a free slot */
  float side;                /* 1 drifting to the left, -1 to the right, 0 not */
  float angle;               /* the nose's from the way the car goes, wanted now */
  float share;               /* of the rule in what the car does, 0 to 1 */
  float neutral;             /* seconds with the stick let go of */
} Drift;
static Drift drifts[4];
static unsigned next_slot;

static Drift* Find(const ItcVehicle* v) {
  for (unsigned i = 0; i < 4; i++) {
    if (drifts[i].vehicle == v) {
      return &drifts[i];
    }
  }
  return 0;
}

static float Clamp(float x, float least, float most) {
  return x < least ? least : x > most ? most : x;
}

static float Toward(float from, float to, float most) {
  return from + Clamp(to - from, -most, most);
}

/* The player's steering: this is what tells the player's car from the AI's. */
static uint32_t Steer(ItcVehicle* v, double target, double dt, double rate, uint32_t left,
                      uint32_t right, double* call) {
  if (!Find(v)) {
    const Drift fresh = {v, 0, 0, 0, 0};
    drifts[next_slot++ % 4] = fresh;
  }
  return previous_steer(v, target, dt * 2.0, rate, left, right, call);
}

static double AiSteer(ItcVehicle* v, double steering) {
  Drift* d = Find(v);
  if (d) {
    d->vehicle = 0;
  }
  return previous_ai_steer(v, steering);
}

static double Torque(ItcVehicle* v, double x) {
  return previous_torque(v, x) * (Find(v) ? power * 0.01 : 1.0);
}

static void Grip(ItcVehicle* v) {
  previous_grip(v);
  if (Find(v)) {
    for (int i = 0; i < 4; i++) {
      v->wheels[i].force_limit *= grip * 0.01f;
    }
  }
}

/* Whether a drift starts, goes on or ends, once a step. */
static void Decide(Drift* d, const ItcVehicle* v) {
  const float steer = -v->steering_input;
  const int fast = v->ground_velocity_x > (d->side ? 14.0f : 22.0f);
  if (!fast || v->wheels_on_ground < 2) {
    d->side = 0;
    return;
  }
  if (!d->side) {
    const int lifted = v->throttle < 0.15f || v->brake > 0.1f || v->handbrake > 0.1f;
    if (lifted && fabsf(steer) > 0.45f && v->gear > 0) {
      d->side = steer > 0 ? 1.0f : -1.0f;
      d->neutral = 0;
    }
    return;
  }
  d->neutral = fabsf(steer) < 0.15f ? d->neutral + v->dt : 0;
  /* (The nose is back in line: the end of one steered out of.) */
  if (d->neutral > 0.3f || (steer * d->side < -0.3f && d->angle * d->side < 5 * DEGREES)) {
    d->side = 0;
  }
}

static uint32_t Wheels(ItcVehicle* v, uint32_t call) {
  const uint32_t result = previous_wheels(v, call);
  Drift* d = Find(v);
  if (d) {
    Decide(d, v);
    d->share = Toward(d->share, d->side ? 1.0f : 0.0f, v->dt * (d->side ? 6.0f : 3.0f));
    if (d->share > 0) {
      /* The front wheels point where the car goes: countersteered. */
      const float angle = Clamp(-d->angle, -0.6f, 0.6f);
      v->steering += (angle - v->steering) * d->share;
      v->front_left_angle += (angle - v->front_left_angle) * d->share;
      v->front_right_angle += (angle - v->front_right_angle) * d->share;
    }
  }
  return result;
}

static uint32_t Tires(ItcVehicle* v, uint32_t call) {
  const uint32_t result = previous_tires(v, call);
  const Drift* d = Find(v);
  if (d && d->share > 0) {
    for (int i = 0; i < 4; i++) {
      v->wheels[i].lateral_force *= 1.0f - d->share;
    }
  }
  return result;
}

static uint32_t Apply(ItcVehicle* v, uint32_t call) {
  Drift* d = Find(v);
  const float ahead = v->ground_velocity_x, right = v->ground_velocity_z;
  const float speed = sqrtf(ahead * ahead + right * right);
  if (!d || d->share <= 0 || speed < 5.0f || ahead < 0 || v->wheels_on_ground < 2) {
    if (d) {
      d->angle = 0;
    }
    return previous_apply(v, call);
  }
  const float mass = itc->load_float(itc, v->car_data);
  const float wheelbase = itc->load_float(itc, v->car_data + 4);
  const float inertia = itc->load_float(itc, v->car_data + 68); /* about the up axis */
  const float steer = -v->steering_input;
  const float nose = atan2f(right, ahead);

  float wanted = 0, sideways = steer * 14.0f; /* m/s2 */
  if (d->side) {
    const float into = Clamp(steer * d->side, -1, 1);
    const float middle = drift_angle * 0.55f;
    wanted = into > 0 ? middle + (drift_angle - middle) * into : middle * (1 + 2 * into);
    wanted = d->side * DEGREES * (wanted > 0 ? wanted : 0);
    sideways = d->side * (16.0f + 13.0f * into) * cornering * 0.01f;
  }
  d->angle = Toward(d->angle, wanted, 110 * DEGREES * v->dt);

  /* Across the way the car goes, which turns it without slowing it; and along it, for
   * what the engine loses by pushing at an angle. */
  const float across = mass * sideways * d->share;
  const float along = mass * v->throttle * 5.0f * fabsf(sinf(nose)) * d->share;
  const float force_ahead = (across * right + along * ahead) / speed;
  const float force_right = (-across * ahead + along * right) / speed;
  v->body_accumulator_x += v->ground_forward_x * force_ahead + v->ground_side_x * force_right;
  v->body_accumulator_y += v->ground_forward_y * force_ahead + v->ground_side_y * force_right;
  v->body_accumulator_z += v->ground_forward_z * force_ahead + v->ground_side_z * force_right;

  /* The nose: turned with the car's way, and to its angle from it, by equal pushes to
   * the front wheels and, the other way, the rear ones. */
  const float turning = v->angular_velocity_x * v->body_row1_x +
                        v->angular_velocity_y * v->body_row1_y +
                        v->angular_velocity_z * v->body_row1_z;
  const float turn = Clamp(sideways / speed + 6.0f * (d->angle - nose), -2.5f, 2.5f);
  const float push = -inertia * (turn - turning) / 0.1f / (2 * wheelbase) * d->share;
  float* wheels = &v->wheel_accumulators_0_x;
  for (int i = 0; i < 4; i++) {
    const float f = i < 2 ? push : -push;
    wheels[4 * i] += v->ground_side_x * f;
    wheels[4 * i + 1] += v->ground_side_y * f;
    wheels[4 * i + 2] += v->ground_side_z * f;
  }
  return previous_apply(v, call);
}

ITC_MOD_INIT(api) {
  itc = api;
  api->option_slider(api, "Drift angle (degrees)", &drift_angle, 15, 60);
  api->option_slider(api, "Drift cornering (%)", &cornering, 50, 200);
  api->option_slider(api, "Grip (%)", &grip, 50, 200);
  api->option_slider(api, "Engine power (%)", &power, 50, 200);
  return ITC_HOOK(api, VehicleSteerTowards, Steer, &previous_steer) &&
         ITC_HOOK(api, VehicleSetSteering, AiSteer, &previous_ai_steer) &&
         ITC_HOOK(api, VehicleUpdateSteering, Wheels, &previous_wheels) &&
         ITC_HOOK(api, VehicleEngineTorque, Torque, &previous_torque) &&
         ITC_HOOK(api, VehicleUpdateTireGrip, Grip, &previous_grip) &&
         ITC_HOOK(api, VehicleUpdateTireForces, Tires, &previous_tires) &&
         ITC_HOOK(api, VehicleApplyForces, Apply, &previous_apply);
}
