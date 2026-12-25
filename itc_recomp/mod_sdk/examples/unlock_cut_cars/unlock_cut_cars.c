/* An example logic mod (docs/logic-mods.md): the four cars cut from the game, which
 * are still in its files, are at the dealer from the start of a new career.
 *
 * The dealer shows the cars whose bits are set in the player's save. A new career sets
 * them for the cars it starts with and leaves these out, so this adds them after it:
 * for a career from nothing, and for one that keeps the last one's cars (which puts
 * the old bits back over the new ones). A career already begun stays as it is. */

#include "itc_mod.h"

/* The cars' numbers. */
enum { ECLI = 3, S30 = 9, L86 = 18, T86 = 20 };

static const ItcModApi* itc;
static ItcFn_CareerNewGame previous_new_game;
static ItcFn_CareerRestart previous_restart;

static void UnlockCutCars(uint32_t save) {
  static const uint32_t cars[] = {ECLI, S30, L86, T86};
  for (uint32_t i = 0; i < sizeof(cars) / sizeof(cars[0]); i++) {
    itc->unlock_car(itc, save, cars[i], 1);
  }
  itc->log(itc, "the cut cars are at the dealer in this career");
}

static uint32_t NewGame(uint32_t save) {
  const uint32_t result = previous_new_game(save);
  UnlockCutCars(save);
  return result;
}

static void Restart(uint32_t save) {
  previous_restart(save);
  UnlockCutCars(save);
}

ITC_MOD_INIT(api) {
  itc = api;
  return ITC_HOOK(api, CareerNewGame, NewGame, &previous_new_game) &&
         ITC_HOOK(api, CareerRestart, Restart, &previous_restart);
}
