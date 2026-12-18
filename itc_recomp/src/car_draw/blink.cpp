// The light kit's blink as plain C++ (docs/functions/car-draw.md:
// LightKit::BlinkLevel and BlinkTimers::Advance); see car_draw.h. Built with
// -ffp-model=strict and -ffp-contract=off (CMakeLists.txt): the scalar work
// as the translated code's doubles (rounded to single where it rounds).

#include "car_draw/car_draw.h"
#include "base/fmadds.h"

#include "base/log.h"
#include "guest.h"
#include "schema/car_draw.h"
#include "schema/race_states.h"

#include <simde/x86/sse2.h>

#include <bit>
#include <climits>
#include <cmath>

namespace car_draw {

namespace {

using G = schema::CarDrawGlobals;


double Lfs(uint32_t address) {
  return double(guest::LoadFloat(address));
}
double Single(double value) {
  return double(float(value));
}
uint64_t LoadU64(uint32_t address) {
  return (uint64_t(guest::LoadU32(address)) << 32) | guest::LoadU32(address + 4);
}
void StoreU64(uint32_t address, uint64_t value) {
  guest::StoreU32(address, uint32_t(value >> 32));
  guest::StoreU32(address + 4, uint32_t(value));
}
double LoadDouble(uint32_t address) {
  return std::bit_cast<double>(LoadU64(address));
}

// fctiwz as the translation does it: NaN 0x80000000, saturated at INT_MAX,
// else cvttsd2si (0x80000000 below INT_MIN).
int32_t ToInt32(double value) {
  if (std::isnan(value)) {
    return int32_t(0x80000000u);
  }
  if (value >= double(INT_MAX)) {
    return INT_MAX;
  }
  return simde_mm_cvttsd_si32(simde_mm_load_sd(&value));
}

// The translation's tw/td trap: its warning, then on.
void Trap() {
  ITC_LOG_WARN("tw/td trap hit (type 0)");
}

}  // namespace

// --- LightKit::BlinkLevel ---

double LightKitBlinkLevel(uint64_t counter, double a, double b, double rate,
                          uint32_t stack) {
  ITC_NATIVE_RUNNING("sub_820DC4B0 LightKit::BlinkLevel");
  const uint64_t mask = std::rotl(counter, 1) - 1;
  const double scale = Lfs(0x82002C38);
  const schema::CarScene scene = G::scene();
  const int32_t race = int32_t(scene.model_set());
  double full = Lfs(0x82002A3C);
  const double offset = Lfs(0x82000D44);
  const double frames = Single(base::Fma(rate, scale, offset));
  guest::StoreU32(stack - 16, uint32_t(ToInt32(frames)));
  const int64_t period = int32_t(guest::LoadU32(stack - 16));
  const int64_t value = int64_t(counter);
  const int64_t quotient =
      (period != 0 && !(value == INT64_MIN && period == -1)) ? value / period : 0;
  if (period == 0) {
    Trap();
  }
  const uint64_t check = uint64_t(period) & ~mask;
  const uint64_t product = uint64_t(quotient) * uint64_t(period);
  StoreU64(stack - 16, uint64_t(period));
  const double length = Single(double(int64_t(LoadU64(stack - 16))));
  const uint64_t remainder = counter - product;
  if (int64_t(check) == -1) {
    Trap();
  }
  StoreU64(stack - 8, remainder);
  double t = Single(double(int64_t(LoadU64(stack - 8))));
  t = Single(t / length);
  if (race == 1 && int32_t(schema::RaceStatesGlobals::race_data().mode()) == 2) {
    full = Lfs(0x82002A10);
  }
  if (a > t) {
    return full;
  }
  const double zero = Lfs(0x82000A34);
  if (b == zero) {
    return zero;
  }
  const double one = Lfs(0x82000A30);
  const double after = Single(t - a);
  const double on = Single(one - a);
  const double before = Single(one - t);
  const double k = Single(one / Single(on * b));
  const double out = Single(-base::Fma(after, k, -one));
  double in = Single(-base::Fma(before, k, -one));
  if (!(out < in)) {
    in = out;
  }
  if (in > one) {
    return full;
  }
  if (in < zero) {
    return zero;
  }
  return Single(in * full);
}

// --- The LEDs' phase ---

double LightKitPhase(uint64_t counter, double rate) {
  const uint64_t mask = std::rotl(counter, 1) - 1;
  const double frames = base::Fmadds(rate, Lfs(0x82002C38), Lfs(0x82000D44));
  const int64_t period = ToInt32(frames);
  const int64_t value = int64_t(counter);
  const int64_t quotient =
      (period != 0 && !(value == INT64_MIN && period == -1)) ? value / period : 0;
  if (period == 0) {
    Trap();
  }
  const uint64_t check = uint64_t(period) & ~mask;
  const double length = Single(double(period));
  const uint64_t remainder = counter - uint64_t(quotient) * uint64_t(period);
  if (int64_t(check) == -1) {
    Trap();
  }
  return Single(Single(double(int64_t(remainder))) / length);
}

// --- LightKit::ChaseLevel ---

double LightKitChaseLevel(uint64_t counter, double rate, int32_t count, int32_t index) {
  ITC_NATIVE_RUNNING("sub_820DC5C8 LightKit::ChaseLevel");
  const uint64_t mask = std::rotl(counter, 1) - 1;
  const schema::CarScene scene = G::scene();
  const int32_t race = int32_t(scene.model_set());
  double full = Lfs(0x82002A3C);
  // The period in frames: rate x [0x820056D0] + [0x820056C8] (doubles,
  // fused), truncated as fctiwz.
  const double frames = base::Fma(rate, LoadDouble(0x820056D0), LoadDouble(0x820056C8));
  const int64_t period = ToInt32(frames);
  const int64_t value = int64_t(counter);
  const int64_t quotient =
      (period != 0 && !(value == INT64_MIN && period == -1)) ? value / period : 0;
  if (period == 0) {
    Trap();
  }
  const uint64_t check = uint64_t(period) & ~mask;
  const uint64_t remainder = counter - uint64_t(quotient) * uint64_t(period);
  const double low_index = Single(double(int64_t(index)));
  const double high_index = Single(double(int64_t(index) + 5));
  const double length = Single(double(period));
  const double phase = Single(double(int64_t(remainder)));
  const double slots = Single(double(int64_t(count) + 5));
  if (int64_t(check) == -1) {
    Trap();
  }
  // t, and the LED's window: index / (count + 5) to (index + 5) / (count + 5).
  const double t = Single(phase / length);
  const double low = Single(low_index / slots);
  const double high = Single(high_index / slots);
  const double width = Single(high - low);
  if (race == 1 && int32_t(schema::RaceStatesGlobals::race_data().mode()) == 2) {
    full = Lfs(0x82002A10);
  }
  const double zero = Lfs(0x82000A34);
  if (low > t || high < t) {
    return zero;
  }
  // A ramp up to [0x82002208] of the window (times [0x820021F4]), down after
  // (1 - (x - it) x [0x82002A40]).
  double x = Single(Single(t - low) / width);
  const double peak = Lfs(0x82002208);
  const double one = Lfs(0x82000A30);
  if (x < peak) {
    x = Single(x * Lfs(0x820021F4));
  } else {
    x = base::FmaddsNegated(Single(x - peak), Lfs(0x82002A40), -one);
  }
  if (x > one) {
    return full;
  }
  if (x < zero) {
    return zero;
  }
  return Single(full * x);
}

// --- BlinkTimers::Advance ---

void BlinkTimersAdvance(uint32_t block, uint32_t stack) {
  ITC_NATIVE_RUNNING("sub_820DC958 BlinkTimers::Advance");
  const schema::LightPoints timers(block);
  const uint64_t c24 = timers.sides_counter() + 1;
  const uint64_t c32 = timers.rear_counter() + 1;
  const uint64_t c16 = timers.front_counter() + 1;
  const uint64_t c8 = timers.blink_counter() + 1;
  const schema::LightKitRecord record = timers.record();
  const double scale = LoadDouble(0x820056D8);
  timers.set_sides_counter(c24);
  timers.set_rear_counter(c32);
  timers.set_front_counter(c16);
  timers.set_blink_counter(c8);
  const double offset = LoadDouble(0x820056C8);
  const double factor = LoadDouble(0x820056D0);
  // The front, sides and rear: the record's mode and rate, the counter.
  struct Group {
    uint32_t (schema::LightKitRecord::*mode)() const;
    float (schema::LightKitRecord::*rate)() const;
    void (schema::LightPoints::*reset)(uint64_t) const;
    uint64_t value;
  };
  const Group groups[3] = {
      {&schema::LightKitRecord::front_mode, &schema::LightKitRecord::front_rate,
       &schema::LightPoints::set_front_counter, c16},
      {&schema::LightKitRecord::sides_mode, &schema::LightKitRecord::sides_rate,
       &schema::LightPoints::set_sides_counter, c24},
      {&schema::LightKitRecord::rear_mode, &schema::LightKitRecord::rear_rate,
       &schema::LightPoints::set_rear_counter, c32}};
  for (const Group& g : groups) {
    if (int32_t((record.*g.mode)()) < 2) {
      continue;
    }
    StoreU64(stack - 16, g.value);
    const double limit = base::Fma(double((record.*g.rate)()), factor, offset) * scale;
    const double count = double(int64_t(LoadU64(stack - 16)));
    if (!(limit > count)) {
      (timers.*g.reset)(0);
    }
  }
}

}  // namespace car_draw
