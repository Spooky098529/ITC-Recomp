// Fixtures for test_input_whole*.cpp (docs/archived_docs/unit-tests.md): ApplyInput
// called on its own in the old form and delta time's, and whole cars run
// for whole ticks the old way (two FixedSteps of 1/60 a tick, as
// Vehicle::Tick) and delta time's (VehicleSimStep with steps of h, the
// tick's input set before the first step starting at or after the tick's
// time, as the game's logic pass comes before the frame's step).

#pragma once

#include "unit_tests/compare.h"
#include "unit_tests/environment.h"
#include "unit_tests/fixtures.h"
#include "unit_tests/framework.h"

#include "car_physics/car_physics.h"
#include "car_physics/host_body.h"
#include "car_physics/step_scale.h"
#include "vehicle/vehicle.h"

#include <cmath>
#include <format>
#include <functional>
#include <numbers>
#include <string>
#include <vector>

namespace unit_tests::input_whole {

namespace cp = car_physics;

// The edge flags VehicleTick and VehicleSimStep clear after a step.
constexpr uint32_t kEdges = kInputShiftUp | kInputShiftDown | kInputNitrous;

// --- ApplyInput on its own ---

// SteerTowards' original (tan's error path): counted, with the dt handed
// to it summed, instead of the fixtures' abort.
struct SteerFallbacks {
  int calls = 0;
  double dt_sum = 0.0;
  double target = 0.0, f3 = 0.0;
  uint32_t left = 0, right = 0;
};

// One ApplyInput as the step's first part: the old form (no scope) calls the
// four-argument overload (the float at 0x82601838), the delta form the
// five-argument one with `dt`; the edge flags cleared after, as
// VehicleTick and VehicleSimStep do.
inline void ApplyInputStep(Car& car, double dt, SteerFallbacks* fallbacks = nullptr) {
  auto steer = [&](double target, double step, double f3, uint32_t left, uint32_t right) {
    if (!fallbacks) {
      Reached("SteerTowards' original from ApplyInput (unexpected in this case)");
    }
    fallbacks->calls++;
    fallbacks->dt_sum += step;
    fallbacks->target = target;
    fallbacks->f3 = f3;
    fallbacks->left = left;
    fallbacks->right = right;
  };
  if (!cp::DeltaStep()) {
    vehicle::VehicleApplyInput(car.vehicle, car.input, Frame() - 176, steer);
  } else {
    vehicle::VehicleApplyInput(car.vehicle, car.input, Frame() - 176, steer, dt);
  }
  car.in->flags &= ~kEdges;
}

// What ApplyInput writes.
inline void RecordInputs(const Car& car, Recorder& r) {
  r.Add("steering_input", car.h->steering_input);
  r.Add("steering_result", car.h->steering_result);
  r.Add("steering_speed_sensitive", car.h->speed_sensitive_steering);
  r.Add("throttle", car.h->throttle);
  r.Add("brake", car.h->brake);
  r.Add("handbrake", car.h->handbrake);
  r.Add("reverse_throttle", car.h->reverse_throttle);
  r.Add("flag_shift_up", car.h->shift_up_request);
  r.Add("flag_shift_down", car.h->shift_down_request);
  r.Add("flag_2286", car.h->unknown_2286);
  r.Add("flag_nitrous_on", car.h->nitrous_on);
  r.Add("input_flags", double(car.in->flags));
}

// The splits ApplyInput's cases use: the standard three, and one 1/60 s
// step inside the scope (delta time's code at the original's step).
inline std::vector<Split> InputSplits() {
  std::vector<Split> splits = StandardSplits();
  splits.push_back({"1x1/60 scoped", {FixedDt()}});
  splits.push_back(EvenSplit(8));
  return splits;
}

// --- Whole cars ---

struct WholeState {
  std::vector<Recorder::Value> values;
  double heading = 0.0;  // unwrapped, radians
  double moved = 0.0;    // the center of mass' distance from its start, m
};

// The car's heading about +y (0 along +x, as Place's), from the body's
// matrix row 0 (the car's forward axis).
inline double Heading(const Car& car) {
  const vector_library::Mat4& m = cp::BodyMatrix(car.rb, cp::kBodyMatrix);
  return std::atan2(-double(m.r[0].z), double(m.r[0].x));
}

struct WholeRun {
  int ticks = 30;
  // The tick's input (called before the tick's steps; may read the car).
  std::function<void(Car&, int tick)> on_tick;
  // Extra outputs beyond the standard ones.
  std::function<void(Car&, Recorder&)> record;
  // Compared at LongSchedules instead of WholeSchedules.
  bool long_steps = false;
};

// A schedule: each step's seconds and whether a tick starts before it
// (its index, -1 none).
struct Schedule {
  std::string label;
  std::vector<double> steps;
  std::vector<int> tick_before;
  bool fixed = false;  // the old form: FixedStep (no scope)
};

// The old form: two FixedSteps a tick.
inline Schedule FixedSchedule(int ticks) {
  Schedule s;
  s.label = "old 2x1/60";
  s.fixed = true;
  for (int t = 0; t < ticks; t++) {
    s.steps.push_back(FixedDt());
    s.tick_before.push_back(t);
    s.steps.push_back(FixedDt());
    s.tick_before.push_back(-1);
  }
  return s;
}

// Delta time's steps of `h` over the ticks' span (the last one shorter),
// each tick's input before the first step starting at or after its time.
inline Schedule DeltaSchedule(int ticks, double h, const std::string& label) {
  Schedule s;
  s.label = label;
  const double total = double(ticks) / 30.0;
  double t = 0.0;
  int next_tick = 0;
  while (total - t > 1e-9) {
    const double dt = std::min(h, total - t);
    int tick = -1;
    if (next_tick < ticks && t >= double(next_tick) / 30.0 - 1e-9) {
      tick = next_tick++;
    }
    s.steps.push_back(dt);
    s.tick_before.push_back(tick);
    t += dt;
  }
  return s;
}

// Delta time's steps tick by tick from a pattern (summing to 1/30 s).
inline Schedule PatternSchedule(int ticks, const std::vector<double>& pattern,
                                const std::string& label) {
  Schedule s;
  s.label = label;
  for (int t = 0; t < ticks; t++) {
    for (size_t i = 0; i < pattern.size(); i++) {
      s.steps.push_back(pattern[i]);
      s.tick_before.push_back(i == 0 ? t : -1);
    }
  }
  return s;
}

// The label of delta time's code at the original's schedule (two scoped
// 1/60 steps a tick), checked within kScopedTolerance whatever the case
// states: the conversions at scale dt x 60 = 1.00000002 (the float 1/60 x
// 60), so the pow forms move the last bits, and those ulps grow with the
// car's sensitivity over the span (1e-4 relative + 1e-5 absolute covers 150
// ticks of the cases here; a real conversion fault at scale 1 is far
// larger).
inline const char* const kScopedSixtieth = "2x1/60 scoped";
inline const Tolerance kScopedTolerance = {
    "", 1e-5, "delta time's code at the 1/60 step: only the scale's last bits differ", 1e-4};

// The whole cars' schedules: delta time's code at 1/60 (two scoped steps a
// tick), 1/120, 1/144, 1/240, 1/1000 and an uneven 7 ms + 11 ms + the rest
// of the tick.
inline std::vector<Schedule> WholeSchedules(int ticks) {
  return {
      PatternSchedule(ticks, {FixedDt(), FixedDt()}, kScopedSixtieth),
      DeltaSchedule(ticks, 1.0 / 120.0, "1/120"),
      DeltaSchedule(ticks, 1.0 / 144.0, "1/144"),
      DeltaSchedule(ticks, 1.0 / 240.0, "1/240"),
      DeltaSchedule(ticks, 1.0 / 1000.0, "1/1000"),
      PatternSchedule(ticks, {0.007, 0.011, 1.0 / 30.0 - 0.018}, "7ms+11ms+15.3ms"),
  };
}

// Steps longer than the original's 1/60 s, as frames under 60 fps give (one
// step a frame: frame_pacing::SimStep_Count): the usual ones to 1/30 s.
// Below 30 fps the simulation's clock gives 1/30 s a frame.
inline std::vector<Schedule> LongSchedules(int ticks) {
  return {
      DeltaSchedule(ticks, 0.017, "17ms"),
      DeltaSchedule(ticks, 1.0 / 50.0, "1/50"),
      DeltaSchedule(ticks, 1.0 / 40.0, "1/40"),
      DeltaSchedule(ticks, 1.0 / 30.0, "1/30"),
      PatternSchedule(ticks, {0.024, 1.0 / 30.0 - 0.024}, "24ms+9.3ms"),
  };
}

// Runs the schedule from the car's current state and records the standard
// outputs: position, heading (unwrapped), yaw rate, speed, steering, wheel
// spins, rpm, gear, boost, wheels on the ground. The car is put back.
inline WholeState RunWhole(Car& car, const WholeRun& run, const Schedule& schedule) {
  const Snapshot start = Take(car);
  const vector_library::Vector from = cp::BodyVector(car.rb, cp::kBodyCenterOfMass);
  double heading = Heading(car);
  double unwrapped = heading;
  for (size_t i = 0; i < schedule.steps.size(); i++) {
    if (schedule.tick_before[i] >= 0 && run.on_tick) {
      run.on_tick(car, schedule.tick_before[i]);
    }
    if (schedule.fixed) {
      FixedStep(car);
    } else {
      DeltaSimStep(car, schedule.steps[i]);
    }
    const double now = Heading(car);
    double d = now - heading;
    while (d > std::numbers::pi) d -= 2.0 * std::numbers::pi;
    while (d < -std::numbers::pi) d += 2.0 * std::numbers::pi;
    unwrapped += d;
    heading = now;
  }
  Recorder r;
  const vector_library::Vector& p = cp::BodyVector(car.rb, cp::kBodyCenterOfMass);
  const vector_library::Vector& w = cp::BodyVector(car.rb, cp::kBodyAngularVelocity);
  r.Add("pos_x", p.x);
  r.Add("pos_y", p.y);
  r.Add("pos_z", p.z);
  r.Add("heading", unwrapped);
  r.Add("yaw_rate", w.y);
  r.Add("speed", car.h->speed);
  r.Add("steering", car.h->steering);
  for (uint32_t k = 0; k < 4; k++) {
    r.Add(std::format("spin{}", k), car.wheel(k)->spin);
  }
  r.Add("rpm", double(car.h->rpm) * double(car.cd->max_rpm));
  r.Add("gear", car.h->gear);
  r.Add("boost", car.h->boost);
  r.Add("wheels_on_ground", car.h->wheels_on_ground);
  if (run.record) {
    run.record(car, r);
  }
  WholeState state;
  state.values = r.values();
  state.heading = unwrapped;
  state.moved = std::sqrt(double(p.x - from.x) * (p.x - from.x) + double(p.y - from.y) * (p.y - from.y) +
                          double(p.z - from.z) * (p.z - from.z));
  Restore(car, start);
  return state;
}

inline const Tolerance* FindTol(const std::vector<Tolerance>& tolerances, const std::string& name) {
  const Tolerance* best = nullptr;
  for (const Tolerance& t : tolerances) {
    if (name.compare(0, t.prefix.size(), t.prefix) == 0 &&
        (!best || t.prefix.size() > best->prefix.size())) {
      best = &t;
    }
  }
  return best;
}

// The old form against every schedule; each output within its tolerance
// (|old - delta| <= abs + rel x |old|; the longest prefix; for the
// positions, "pos_*", rel is a share of the distance the old run moved, not
// of the coordinate). Every value is
// noted (shown with -v) as "<name> old <v> | <schedule> <v> ...". Returns
// the runs (the old form first).
inline std::vector<WholeState> CompareWhole(Car& car, const WholeRun& run,
                                            const std::vector<Tolerance>& tolerances,
                                            const char* file = __builtin_FILE(),
                                            int line = __builtin_LINE()) {
  std::vector<Schedule> schedules =
      run.long_steps ? LongSchedules(run.ticks) : WholeSchedules(run.ticks);
  schedules.insert(schedules.begin(), FixedSchedule(run.ticks));
  std::vector<WholeState> states;
  for (const Schedule& s : schedules) {
    states.push_back(RunWhole(car, run, s));
  }
  const WholeState& old = states[0];
  for (size_t i = 0; i < old.values.size(); i++) {
    const Recorder::Value& a = old.values[i];
    std::string note = std::format("{:<16} old {:.7g}", a.name, a.value);
    const Tolerance* stated = FindTol(tolerances, a.name);
    for (size_t k = 1; k < states.size(); k++) {
      const Tolerance* t = schedules[k].label == kScopedSixtieth ? &kScopedTolerance : stated;
      const Recorder::Value& b = states[k].values[i];
      note += std::format(" | {} {:.7g}", schedules[k].label, b.value);
      const std::string what = std::format("{} [{}]", a.name, schedules[k].label);
      if (!t) {
        Fail(what + ": no tolerance stated", file, line);
        continue;
      }
      const bool position = a.name.compare(0, 4, "pos_") == 0 && t != &kScopedTolerance;
      const double allowed = t->abs + t->rel * (position ? old.moved : std::fabs(a.value));
      const bool both_nan = std::isnan(a.value) && std::isnan(b.value);
      const double diff = std::fabs(a.value - b.value);
      CheckTrue(both_nan || diff <= allowed,
                std::format("{}: old {:.9g}, delta {:.9g} (diff {:.3g}, allowed {:.3g}: {})", what,
                            a.value, b.value, diff, allowed, t->why),
                file, line);
    }
    Note(note);
  }
  return states;
}

}  // namespace unit_tests::input_whole
