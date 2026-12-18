// See compare.h.

#include "unit_tests/compare.h"

#include "unit_tests/framework.h"

#include "car_physics/step_scale.h"
#include "vehicle/vehicle.h"

#include <cmath>
#include <format>

namespace unit_tests {

namespace {

const Tolerance* FindTolerance(const std::vector<Tolerance>& tolerances, const std::string& name) {
  const Tolerance* best = nullptr;
  for (const Tolerance& t : tolerances) {
    if (name.compare(0, t.prefix.size(), t.prefix) == 0 &&
        (!best || t.prefix.size() > best->prefix.size())) {
      best = &t;
    }
  }
  return best;
}

// The vehicle's step fields as the fixed step has them.
struct StepFields {
  float dt, inverse_dt, substep_dt;
};
StepFields FixedFields(const Car& car) {
  const double dt = FixedDt();
  return {float(dt), float(1.0 / dt), car.h->substep_dt};
}
void SetFields(Car& car, const StepFields& f) {
  car.h->dt = f.dt;
  car.h->inverse_dt = f.inverse_dt;
  car.h->substep_dt = f.substep_dt;
}

}  // namespace

std::vector<Split> StandardSplits() {
  return {EvenSplit(2), EvenSplit(4), {"7ms+9.67ms", {0.007, 1.0 / 60.0 - 0.007}}};
}

Split EvenSplit(int k) {
  Split s;
  s.label = std::format("{}x1/{}", k, 60 * k);
  s.steps.assign(size_t(k), 1.0 / (60.0 * k));
  return s;
}

Recorder RunOld(Car& car, const StepForms& forms) {
  const Snapshot start = Take(car);
  const StepFields fixed = FixedFields(car);
  for (int n = 0; n < forms.spans; n++) {
    if (forms.set_step_fields) {
      SetFields(car, fixed);
    }
    forms.step(FixedDt());
  }
  Recorder r;
  forms.record(r);
  Restore(car, start);
  return r;
}

Recorder RunDelta(Car& car, const StepForms& forms, const Split& split) {
  const Snapshot start = Take(car);
  const StepFields fixed = FixedFields(car);
  const uint32_t fixed_count = car.h->substep_count;
  for (int n = 0; n < forms.spans; n++) {
    for (double dt : split.steps) {
      const car_physics::DeltaStepScope scaled;
      if (forms.set_step_fields) {
        // VehicleSimStep's substeps (vehicle::DeltaSubsteps).
        car.h->substep_count = vehicle::DeltaSubsteps(dt, fixed_count, FixedDt());
        SetFields(car, {float(dt), float(1.0 / dt),
                        float(dt / double(car.h->substep_count))});
      }
      forms.step(dt);
      if (forms.set_step_fields) {
        SetFields(car, fixed);
        car.h->substep_count = fixed_count;
      }
    }
  }
  Recorder r;
  forms.record(r);
  Restore(car, start);
  return r;
}

Comparison CompareForms(Car& car, const StepForms& forms, const std::vector<Tolerance>& tolerances,
                        const std::vector<Split>& splits, const char* file, int line) {
  Comparison result;
  const Recorder old = RunOld(car, forms);
  for (const Recorder::Value& v : old.values()) {
    result.worst.push_back({v.name, 0.0});
  }
  for (const Split& split : splits) {
    const Recorder delta = RunDelta(car, forms, split);
    if (delta.values().size() != old.values().size()) {
      Fail(std::format("[{}] recorded {} outputs, the old form {}", split.label,
                       delta.values().size(), old.values().size()),
           file, line);
      result.ok = false;
      continue;
    }
    for (size_t i = 0; i < old.values().size(); i++) {
      const Recorder::Value& a = old.values()[i];
      const Recorder::Value& b = delta.values()[i];
      const std::string what = std::format("{} [{}]", a.name, split.label);
      const Tolerance* t = FindTolerance(tolerances, a.name);
      if (!t) {
        Fail(what + ": no tolerance stated", file, line);
        result.ok = false;
        continue;
      }
      const double allowed = t->abs + t->rel * std::fabs(a.value);
      const bool both_nan = std::isnan(a.value) && std::isnan(b.value);
      const double diff = std::fabs(a.value - b.value);
      const bool ok = both_nan || diff <= allowed;
      if (!both_nan) {
        result.worst[i].value = std::max(result.worst[i].value, diff);
      }
      CheckTrue(ok,
                std::format("{}: old {:.9g}, delta {:.9g} (diff {:.3g}, allowed {:.3g}: {})", what,
                            a.value, b.value, diff, allowed, t->why),
                file, line);
      result.ok &= ok;
    }
  }
  return result;
}

}  // namespace unit_tests
