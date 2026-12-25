/* An example logic mod (docs/logic-mods.md): drifting refills the player's nitrous.
 *
 * A drift here is the car going another way than its nose points, whatever made it do
 * so: it works with the game's handling and with other mods'. */

#include <math.h>

#include "itc_mod.h"

static ItcFn_VehicleSteerTowards previous_steer;
static ItcFn_VehicleSetSteering previous_ai_steer;
static ItcFn_VehiclePhysicsStep previous_step;

static float refill = 6.0f;       /* percent of a full one, each second */
static float least_angle = 12.0f; /* degrees */

/* The players' cars. */
typedef struct Player {
  const ItcVehicle* vehicle; /* null for a free slot */
  float full;                /* what the car started with */
  float last;                /* what it had after the last step */
} Player;
static Player players[4];
static unsigned next_slot;

static Player* Find(const ItcVehicle* v) {
  for (unsigned i = 0; i < 4; i++) {
    if (players[i].vehicle == v) {
      return &players[i];
    }
  }
  return 0;
}

/* The player's steering and the AI's: what tells whose car it is. */
static uint32_t Steer(ItcVehicle* v, double target, double dt, double rate, uint32_t left,
                      uint32_t right, double* call) {
  if (!Find(v)) {
    const Player fresh = {v, 0, 0};
    players[next_slot++ % 4] = fresh;
  }
  return previous_steer(v, target, dt, rate, left, right, call);
}

static double AiSteer(ItcVehicle* v, double steering) {
  Player* p = Find(v);
  if (p) {
    p->vehicle = 0;
  }
  return previous_ai_steer(v, steering);
}

static uint32_t Step(ItcVehicle* v, double dt, const ItcGameCall* call) {
  const uint32_t result = previous_step(v, dt, call);
  Player* p = Find(v);
  if (!p) {
    return result;
  }
  /* More than it was left with: the game filled it, for another race. */
  if (v->nitrous_value > p->last) {
    p->full = v->nitrous_value;
  }
  const float ahead = v->ground_velocity_x;
  const float angle = atan2f(fabsf(v->ground_velocity_z), ahead) * 57.29578f;
  if (ahead > 10.0f && v->wheels_on_ground >= 2 && angle > least_angle &&
      v->nitrous_value < p->full) {
    v->nitrous_value += p->full * refill * 0.01f * (float)dt;
    if (v->nitrous_value > p->full) {
      v->nitrous_value = p->full;
    }
  }
  p->last = v->nitrous_value;
  return result;
}

ITC_MOD_INIT(api) {
  api->option_slider(api, "Refill (% a second)", &refill, 1, 50);
  api->option_slider(api, "Least drift angle (degrees)", &least_angle, 5, 45);
  return ITC_HOOK(api, VehicleSteerTowards, Steer, &previous_steer) &&
         ITC_HOOK(api, VehicleSetSteering, AiSteer, &previous_ai_steer) &&
         ITC_HOOK(api, VehiclePhysicsStep, Step, &previous_step);
}
