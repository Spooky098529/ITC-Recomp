// See cars.h.

#include "draws/cars/cars.h"

#include "base/flags.h"

ITC_FLAG_BOOL(scene_cars_draws, false, "ITC",
              "docs/shader-rework.md, step 4: the cars drawn by our own programs and blocks "
              "instead of the 360 command list's replay");

namespace draws::cars {

bool Enabled() { return ITC_FLAG(scene_cars_draws); }

void HandOver() {}

}  // namespace draws::cars
