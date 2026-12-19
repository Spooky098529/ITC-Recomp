// The example case (docs/archived_docs/unit-tests.md, "Writing a case"): one function's
// output compared between the old form (one 1/60 s step) and delta time's
// (the same 1/60 s cut into shorter steps).
//
// Vehicle::UpdateSteering smooths the steering angle: the old form keeps
// half of +3104 (steering_smoothed) a step, delta time's pow(0.5, the
// step's share), so any cut of 1/60 s keeps exactly half too, up to the
// float rounding of the field between the steps.

#include "unit_tests/compare.h"
#include "unit_tests/environment.h"
#include "unit_tests/fixtures.h"
#include "unit_tests/framework.h"

#include "car_physics/car_physics.h"

namespace unit_tests {
namespace {

TEST(example_update_steering_smoothed) {
  Car car = MakeCar();
  Settle(car, 1.0);
  // At rest: the limit is the full angle (no speed-sensitive cut), no yaw
  // to counter-steer.
  car.h->steering_input = 0.3f;
  car.h->steering_smoothed = 0.0f;
  CompareForms(car,
               {
                   .step =
                       [&](double) {
                         CHECK(car_physics::VehicleUpdateSteering(car.h, Frame() - 160),
                               "UpdateSteering took its native path");
                       },
                   .record =
                       [&](Recorder& r) {
                         r.Add("steering_smoothed", car.h->steering_smoothed);
                         r.Add("steering", car.h->steering);
                       },
               },
               {
                   {"steering_smoothed", 0.0, "half kept either way; float rounding between steps",
                    1e-6},
                   {"steering", 0.0, "the input times the limit: no state, the same bits"},
               });
}

}  // namespace
}  // namespace unit_tests
