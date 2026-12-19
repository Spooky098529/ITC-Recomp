// The old form against delta time's (docs/archived_docs/unit-tests.md, "The comparison"):
// the same game time stepped once at 1/60 s the original way (no
// DeltaStepScope: DeltaStep() false, the original's constants and
// arithmetic) and cut into shorter steps delta time's way (each inside a
// DeltaStepScope), from the same starting state, then named outputs
// compared, each within a tolerance the case states (and says why).
//
//   CompareForms(car, {
//       .step = [&](double dt) { car_physics::VehicleUpdateSteering(car.h, Frame()); },
//       .record = [&](Recorder& r) { r.Add("steering_smoothed", car.h->steering_smoothed); },
//     },
//     {{"steering_smoothed", 2e-7, "pow(0.5, s) twice is 0.5 exactly; float rounding"}});
//
// The splits default to StandardSplits(): 2 x 1/120, 4 x 1/240 and an
// uneven 7 ms + (1/60 - 7 ms). Each delta step gets the vehicle's step
// fields as VehicleBeginStep and VehicleSimStep leave them (dt, 1/dt and
// substep_dt = dt / the substep count, vehicle::DeltaSubsteps; put back to
// the fixed step's after
// each call, as VehicleSimStep pins them), unless `set_step_fields` is off
// (a step that calls VehicleBeginStep itself sets them anyway).

#pragma once

#include "unit_tests/fixtures.h"

#include <functional>
#include <string>
#include <vector>

namespace unit_tests {

class Recorder {
 public:
  void Add(const std::string& name, double value) { values_.push_back({name, value}); }
  struct Value {
    std::string name;
    double value;
  };
  const std::vector<Value>& values() const { return values_; }

 private:
  std::vector<Value> values_;
};

// A tolerance for the outputs whose names start with `prefix` (the longest
// matching prefix wins): |old - delta| <= abs + rel x |old|. Every output
// needs one (an output without a tolerance fails: "no tolerance stated").
// `why`: the reason it's exact, or what the error comes from.
struct Tolerance {
  std::string prefix;
  double abs = 0.0;
  std::string why;
  double rel = 0.0;
};

// A way to cut the span: the steps' seconds (summing to the span).
struct Split {
  std::string label;
  std::vector<double> steps;
};
// 2 x 1/120, 4 x 1/240, and 7 ms then the rest of 1/60.
std::vector<Split> StandardSplits();
// k equal steps of 1/(60 k).
Split EvenSplit(int k);

struct StepForms {
  // One step of `dt` seconds: called with the fixed dt (FixedDt()) in the
  // old form, and with each split's steps inside a DeltaStepScope.
  std::function<void(double dt)> step;
  // The outputs after the span.
  std::function<void(Recorder&)> record;
  // Set the vehicle's dt, inverse_dt and substep_dt before each step (see
  // above).
  bool set_step_fields = true;
  // The span in 1/60 s steps: the old form takes `spans` steps, the delta
  // form the split `spans` times over.
  int spans = 1;
};

struct Comparison {
  bool ok = true;
  // The largest |old - delta| per output (over the splits), for notes.
  std::vector<Recorder::Value> worst;
};

// Runs the old form and each split from the car's current state (taken and
// put back with Take and Restore: the car is left as it started), records
// the outputs, and checks each against the old form's within its
// tolerance (CHECK_NEAR-style lines named "<output> [<split>]"). Returns
// what it found.
Comparison CompareForms(Car& car, const StepForms& forms, const std::vector<Tolerance>& tolerances,
                        const std::vector<Split>& splits = StandardSplits(),
                        const char* file = __builtin_FILE(), int line = __builtin_LINE());

// The outputs of one run (old when `splits` is empty) from the car's
// current state, the state put back after: for cases that compare
// something other than old against delta.
Recorder RunOld(Car& car, const StepForms& forms);
Recorder RunDelta(Car& car, const StepForms& forms, const Split& split);

}  // namespace unit_tests
