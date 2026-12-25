/* An example logic mod (docs/logic-mods.md): the four cars cut from the game, which
 * are still in its files, are at the dealer from the start of a new career.
 *
 * The dealer shows the cars whose bits are set in the player's save. A new career sets
 * them for the cars it starts with and leaves these out, so this adds them after it:
 * for a career from nothing, and for one that keeps the last one's cars (which puts
 * the old bits back over the new ones). A career already begun stays as it is.
 *
 * The game's price for them is 998,999. What they cost and sell for here are options
 * (F2); a new price is the dealer's the next time it's opened. */

#include "itc_mod.h"

/* The cars, by their numbers. */
static struct CutCar {
  uint32_t car;
  const char *buy_label, *sell_label;
  int32_t buy, sell;
} cut_cars[] = {
    {3, "ECLI buy price", "ECLI sell price", 8000, 4000},
    {9, "S30 buy price", "S30 sell price", 12000, 6000},
    {18, "L86 buy price", "L86 sell price", 3000, 1500},
    {20, "T86 buy price", "T86 sell price", 3000, 1500},
};
#define CUT_CARS (sizeof(cut_cars) / sizeof(cut_cars[0]))

static const ItcModApi* itc;
static ItcFn_CareerNewGame previous_new_game;
static ItcFn_CareerRestart previous_restart;
static ItcFn_CarDealerOpen previous_open;
static ItcFn_SalePrice previous_sale;

static void UnlockCutCars(uint32_t save) {
  for (uint32_t i = 0; i < CUT_CARS; i++) {
    itc->unlock_car(itc, save, cut_cars[i].car, 1);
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

static uint64_t DealerOpen(const ItcGameCall* call) {
  for (uint32_t i = 0; i < CUT_CARS; i++) {
    const uint32_t spec = itc->car_spec(itc, cut_cars[i].car);
    if (spec) {
      itc->store_u32(itc, spec + ITC_CAR_SPEC_PRICE, (uint32_t)cut_cars[i].buy);
    }
  }
  return previous_open(call);
}

static uint32_t SalePrice(uint32_t car, uint32_t call) {
  const uint32_t number = itc->load_u32(itc, car + 12);
  for (uint32_t i = 0; i < CUT_CARS; i++) {
    if (cut_cars[i].car == number) {
      return (uint32_t)cut_cars[i].sell;
    }
  }
  return previous_sale(car, call);
}

ITC_MOD_INIT(api) {
  itc = api;
  for (uint32_t i = 0; i < CUT_CARS; i++) {
    api->option_number(api, cut_cars[i].buy_label, &cut_cars[i].buy, 0, 9999999);
    api->option_number(api, cut_cars[i].sell_label, &cut_cars[i].sell, 0, 9999999);
  }
  return ITC_HOOK(api, CareerNewGame, NewGame, &previous_new_game) &&
         ITC_HOOK(api, CareerRestart, Restart, &previous_restart) &&
         ITC_HOOK(api, CarDealerOpen, DealerOpen, &previous_open) &&
         ITC_HOOK(api, SalePrice, SalePrice, &previous_sale);
}
