// The car sounds' parts natively (car_sounds.h, docs/functions/car-sounds.md):
// the hits, the parts at +736, +840 and +888, the wind, the pass by, the
// engine with its two layers, the tires with their layer, the roll, the horn
// and the turbo, each from CarSound::Update every tick, and CarSound::Update
// itself. Their callees' plain C++ called directly
// (PlayOnce, IsPlaying, UpdateVoices, XAudio's SetVolume and Stop, the
// vehicle's accessors), each in a frame below the caller's, with the
// registers set as the original sets them before the call. Strict floating
// point (CMakeLists.txt), as the original's single-precision steps.

#include "car_sounds/car_sounds.h"
#include "base/fmadds.h"

#include "base/log.h"
#include "car_physics/vehicle_host.h"
#include "c_runtime/math.h"
#include "guest.h"
#include "memory/host_copy.h"
#include "memory/owner_fields.h"
#include "hooks/vehicle.h"
#include "schema/camera_modes.h"
#include "schema/car_physics.h"
#include "schema/car_sounds.h"
#include "schema/collision_world.h"
#include "schema/race_setup.h"
#include "schema/race_states.h"
#include "schema/race_world.h"
#include "schema/ai_drivers.h"
#include "vehicle/vehicle.h"
#include "vehicle_accessors/vehicle_accessors.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <optional>

namespace car_sounds {

namespace {

namespace xa = xaudio;
namespace va = vehicle_accessors;

using Holder = schema::CarSoundVoiceHolder;
using G = schema::CarSoundsGlobals;

uint32_t Load(uint32_t address) { return guest::LoadU32(address); }
void Store(uint32_t address, uint32_t value) {
  guest::StoreU32(address, value);
}
void Store64(uint32_t address, uint64_t value) {
  Store(address, uint32_t(value >> 32));
  Store(address + 4, uint32_t(value));
}
double LoadF(uint32_t address) { return double(guest::LoadFloat(address)); }
// A single-precision step's result, as the register holds it.
double Single(double value) { return double(float(value)); }
// fmadds: the fused product and sum, rounded once to single.
double Fmadds(double a, double b, double c) { return double(float(base::Fma(a, b, c))); }

// fctidz's low word, as the translation leaves it (stfiwx).
uint32_t FctidzWord(double value) {
  if (std::isnan(value)) {
    return 0;
  }
  if (value > 9223372036854775808.0) {
    return 0xFFFFFFFFu;  // LLONG_MAX
  }
  if (value >= 9223372036854775808.0 || value < -9223372036854775808.0) {  // indefinite
    return 0;
  }
  return uint32_t(uint64_t(int64_t(value)));
}
// fctidz's whole word, as the translation leaves it (stfd).
uint64_t Fctidz64(double value) {
  if (std::isnan(value) || value >= 9223372036854775808.0 ||
      value < -9223372036854775808.0) {
    return value > 9223372036854775808.0 ? uint64_t(INT64_MAX) : 0x8000000000000000ull;
  }
  return uint64_t(int64_t(value));
}
// fctiwz's low word, as the translation leaves it (stfiwx).
uint32_t FctiwzWord(double value) {
  if (std::isnan(value)) {
    return 0x80000000u;
  }
  if (value >= double(INT32_MAX)) {
    return uint32_t(INT32_MAX);
  }
  if (value <= -2147483649.0) {
    return 0x80000000u;
  }
  return uint32_t(int32_t(value));
}

xa::Regs Args(std::initializer_list<uint64_t> r) {
  xa::Regs regs;
  for (const uint64_t value : r) {
    regs.r[regs.count++] = value;
  }
  return regs;
}
xa::Regs ArgsF1(std::initializer_list<uint64_t> r, double f1) {
  xa::Regs regs = Args(r);
  regs.f1_set = true;
  regs.f1 = f1;
  return regs;
}
void SetRegs(const GuestCall& call, xa::Regs regs) { call(0, 0, regs); }
// f1 as a leaf's plain C++ leaves it (its result), for the guest calls after.
void SetF1(const GuestCall& call, double f1) { SetRegs(call, ArgsF1({}, f1)); }

// A word at `at` inside a host object's view `v` (the car sounds are in
// host memory since E5 step 4): read and written through the view at its
// offset, as the guest's bytes give it.
template <typename V>
uint32_t LoadIn(const V& v, uint32_t at) {
  return uint32_t(v.load_at(at - v.address, 4));
}
template <typename V>
void StoreIn(const V& v, uint32_t at, uint32_t value) {
  v.store_at(at - v.address, 4, value);
}
template <typename V>
void StoreFIn(const V& v, uint32_t at, double value) {
  StoreIn(v, at, std::bit_cast<uint32_t>(float(value)));
}

// The voice in `slot` (the original's (slot + 1) x 4 from the holder).
uint32_t VoiceAt(uint32_t holder, uint32_t slot) {
  return uint32_t(Holder(holder).load_at(4 + (slot << 2), 4));
}

// The frames (their originals' sizes).
constexpr uint32_t kApiFrame = 112;
constexpr uint32_t kPlayOnceFrame = 128;
constexpr uint32_t kIsPlayingFrame = 112;
constexpr uint32_t kUpdateVoicesFrame = 112;

// The constants.
constexpr uint32_t kZero = 0x82000A34;        // 0.0
constexpr uint32_t kOne = 0x82007FC8;         // 1.0
constexpr uint32_t kVolume = 0x82007FEC;      // the one-shots' volume scale
constexpr uint32_t kPitch = 0x8200803C;       // the one-shots' pitch
constexpr uint32_t kLevelScale = 0x82008054;  // strength to the wave's level
constexpr uint32_t kLevelMax = 0x820021E8;
constexpr uint32_t kAmountScale = 0x82008050;
constexpr uint32_t kVolumeSlope = 0x8200804C;
constexpr uint32_t kVolumeBase = 0x820029CC;
constexpr uint32_t kVolumeScale = 0x82008028;
constexpr uint32_t kHitHigh = 0x82002A0C;
constexpr uint32_t kHitLow = 0x82001FC0;
constexpr uint32_t kCounterScale = 0x82008000;

// PlayOnce (r3 the holder, r4 its view +40, r5 the wave, r8 `loop`, f1 the
// volume, f2 the pitch) in a frame below `frame`.
uint32_t Play(uint32_t holder, uint32_t wave, uint32_t loop, double volume,
              double pitch, const Voices& voices, uint32_t frame, const GuestCall& call) {
  const uint32_t view = schema::CarSoundPart(holder).view().address;
  SetRegs(call, ArgsF1({holder, view, wave}, volume));
  return PlayOnce(holder, view, wave, loop, volume, pitch, voices,
                  xa::FrameBelow(frame, kPlayOnceFrame), call);
}

uint32_t Update(uint32_t holder, uint64_t output, uint32_t frame,
                const GuestCall& call) {
  SetRegs(call, Args({holder, output}));
  return UpdateVoices(holder, output, xa::FrameBelow(frame, kUpdateVoicesFrame), call);
}

uint32_t Playing(uint32_t holder, uint32_t slot, uint32_t frame,
                 const GuestCall& call) {
  SetRegs(call, Args({holder, slot}));
  return IsPlaying(holder, slot, xa::FrameBelow(frame, kIsPlayingFrame), call);
}

uint32_t SetVolume(uint32_t voice, double volume, uint32_t frame,
                   const GuestCall& call) {
  SetRegs(call, ArgsF1({voice}, volume));
  xa::FrameBelow(frame, kApiFrame);
  return xa::ApiSetVolume(voice, volume, call);
}

uint32_t StopVoice(uint32_t voice, uint32_t frame, const GuestCall& call) {
  SetRegs(call, Args({voice, 0}));
  xa::FrameBelow(frame, kApiFrame);
  return xa::ApiStop(voice, 0, 0, 0, 0, call);
}

// The hits' counter (+48 the ticks left) for a wave played at `level`
// (the fctidz word): +48 the level + 1 (as a 64-bit word at the frame's +80,
// back through fcfid) times [0x82008000].
void HitCounters(uint32_t part, uint32_t level, uint32_t frame) {
  const schema::CarSoundHits p(part);
  const uint64_t next = uint64_t(level) + 1;
  Store64(frame + 80, next & 0xFFFFFFFFu);
  const double count = Single(double(int64_t(next & 0xFFFFFFFFu)));
  p.set_wait_ticks(FctidzWord(Single(count * LoadF(kCounterScale))));
}

}  // namespace

uint32_t HitImpact(uint32_t part, uint32_t vehicle, const Voices& voices,
                   uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8210E778 HitSounds::Impact");
  const schema::CarSoundHits p(part);
  if ((schema::Vehicle(vehicle).collision_flags() & 1) == 0) {
    return part;
  }
  uint32_t level = 0;   // r29
  uint64_t wave = 0;    // r28
  double strength = LoadF(kZero);  // f31
  Store(frame + 80, 0);
  uint32_t r3 = schema::Vehicle(vehicle).collision_object();
  if (r3 != 0) {
    SetRegs(call, Args({r3, 0x00FFFFFF}));
    r3 = va::CollisionObjectFirstContact(r3, 0x00FFFFFF);
    if (r3 != 0) {
      SetRegs(call, Args({r3}));
      strength = double(va::ContactStrength(r3));
      SetF1(call, strength);
      double f0 = Single(strength * LoadF(kLevelScale));
      const double max = LoadF(kLevelMax);
      if (f0 > max) {
        f0 = max;
      }
      level = FctidzWord(f0);
      Store(frame + 80, level);
      wave = uint64_t(level) + 7;
    }
  }
  double f0 = Single(strength * LoadF(kAmountScale));
  double amount = LoadF(kOne);  // f11
  if (!(f0 > amount)) {
    amount = f0;
  }
  const double high = LoadF(kHitHigh);
  f0 = Single(Fmadds(amount, LoadF(kVolumeSlope), LoadF(kVolumeBase)) *
              LoadF(kVolumeScale));
  const auto play = [&] {
    const double volume = Single(f0 * LoadF(kVolume));
    r3 = Play(part, uint32_t(wave), 0, volume, LoadF(kPitch), voices, frame, call);
    HitCounters(part, level, frame);
    p.set_strength(FctiwzWord(strength));
    p.set_since_impact(0);
  };
  if (strength > high && int32_t(p.since_impact()) == -1) {
    play();
  } else if (strength > LoadF(kHitLow) && int32_t(p.since_impact()) >= 0) {
    play();
  } else if (strength > high) {
    p.set_since_impact(0);
  }
  return r3;
}

uint32_t HitScrape(uint32_t part, uint32_t vehicle, const Voices& voices,
                   uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8210E938 HitSounds::Scrape");
  const schema::CarSoundHits p(part);
  const uint32_t flags = schema::Vehicle(vehicle).collision_flags();
  if ((flags & 1) != 0 || (flags & 2) == 0) {
    // Out of contact: the looping voice (+56) stopped once it has played
    // more than two ticks since (+52).
    uint32_t r3 = Playing(part, p.scrape_slot(), frame, call);
    if (r3 == 0) {
      return r3;
    }
    const uint32_t ticks = p.scrape_ticks() + 1;
    p.set_scrape_ticks(ticks);
    if (ticks <= 2) {
      return r3;
    }
    r3 = StopVoice(VoiceAt(part, p.scrape_slot()), frame, call);
    p.set_scrape_slot(0xFFFFFFFFu);
    return r3;
  }
  double amount = LoadF(kZero);  // f27
  uint32_t r3 = schema::Vehicle(vehicle).collision_object();
  if (r3 != 0) {
    SetRegs(call, Args({r3, 0xFF000000}));
    r3 = va::CollisionObjectFirstContact(r3, 0xFF000000);
    if (r3 != 0) {
      SetRegs(call, Args({r3}));
      const double strength = double(va::ContactStrength(r3));
      r3 = vehicle;
      SetRegs(call, ArgsF1({vehicle}, strength));
      const double speed = double(Vehicle_GetSpeedKmh(vehicle));
      SetF1(call, speed);
      amount = Single(Single(speed * strength) * LoadF(0x8200805C));
    }
  }
  const double scaled = Single(amount * LoadF(kAmountScale));  // f26
  const double one = LoadF(kOne);                              // f25
  const double slope = LoadF(kVolumeSlope);                    // f30
  const double pitch = LoadF(kPitch);                          // f23
  const double level_max = LoadF(kLevelMax);                   // f28
  const double vbase = LoadF(kVolumeBase);                     // f29
  const double low = LoadF(kHitLow);                           // f24
  const double clamped = scaled > one ? one : scaled;
  double volume = Single(Fmadds(clamped, slope, vbase) * LoadF(kVolumeScale));  // f31
  if (amount > LoadF(0x82001FD8) && amount < low) {
    if (Playing(part, p.scrape_slot(), frame, call) != 0) {
      const double f0 = Single((scaled > one ? one : scaled) * level_max);
      const uint32_t voice = VoiceAt(part, p.scrape_slot());
      volume = Single(Fmadds(f0, slope, vbase) * LoadF(0x82008058));
      r3 = SetVolume(voice, Single(volume * LoadF(kVolume)), frame, call);
    } else {
      r3 = Play(part, 10, 1, Single(volume * LoadF(kVolume)), pitch, voices, frame,
                call);
      p.set_scrape_slot(r3);
    }
    p.set_wait_ticks(4);
    p.set_scrape_ticks(0);
  }
  if (amount > low) {
    double f0 = Single(amount * LoadF(kLevelScale));
    if (f0 > level_max) {
      f0 = level_max;
    }
    const uint32_t level = FctidzWord(f0);
    Store(frame + 80, level);
    r3 = Play(part, level + 7, 0, Single(volume * LoadF(kVolume)), pitch, voices, frame,
              call);
    HitCounters(part, level, frame);
  }
  return r3;
}

uint32_t HitWave9(uint32_t part, uint32_t vehicle, const Voices& voices,
                  uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8210EB90 HitSounds::Wave9");
  const schema::CarSoundHits p(part);
  if ((schema::Vehicle(vehicle).collision_flags() & 4) == 0) {
    return part;
  }
  const uint32_t r3 =
      Play(part, 9, 0, LoadF(kVolume), LoadF(kPitch), voices, frame, call);
  p.set_wait_ticks(32);
  return r3;
}

uint32_t HitSoundsUpdate(uint32_t part, uint64_t vehicle, uint64_t output,
                         const Voices& voices, uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8210FD78 HitSounds::Update");
  const schema::CarSoundHits p(part);
  const uint32_t ticks = p.wait_ticks();
  if (ticks == 0) {
    const uint32_t v = uint32_t(vehicle);
    SetRegs(call, Args({part, vehicle, output}));
    HitImpact(part, v, voices, xa::FrameBelow(frame, 144), call);
    SetRegs(call, Args({part, vehicle}));
    HitScrape(part, v, voices, xa::FrameBelow(frame, 192), call);
    SetRegs(call, Args({part, vehicle}));
    HitWave9(part, v, voices, xa::FrameBelow(frame, 96), call);
  } else {
    p.set_wait_ticks(ticks - 1);
  }
  int32_t since = int32_t(p.since_impact());
  if (since >= 0) {
    p.set_since_impact(uint32_t(since + 1));
  }
  since = int32_t(p.since_impact());
  if (since > 32) {
    p.set_since_impact(0xFFFFFFFFu);
  }
  return Update(part, output, frame, call);
}

uint32_t Part736Update(uint32_t part, uint32_t vehicle, uint64_t output,
                       const Voices& voices, uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8210EBF0 CarSound::Part736Update");
  const schema::CarSoundGear p(part);
  if (schema::Vehicle(vehicle).gear() == 0) {
    return part;
  }
  if (schema::Vehicle(vehicle).wastegate_open() != 0) {
    const schema::Car car(schema::Vehicle(vehicle).car());
    double scale;
    // +2019: a byte inside the car's block 2 (no field of its own yet).
    if (guest::LoadU8(car.address + 2019) == 1) {
      scale = LoadF(0x82007FC8);
    } else {
      const uint32_t kind = car.engine_stage();
      if (kind < 2) {
        scale = LoadF(0x82007FD4);
      } else if (kind < 5) {
        scale = LoadF(0x8200295C);
      } else {
        scale = LoadF(0x82007FC8);
      }
    }
    if (p.wait_ticks() == 0) {
      const double f13 = Single(double(schema::Vehicle(vehicle).wastegate()) * scale);
      const uint32_t slot = Play(part, 4, 0, Single(f13 * LoadF(0x82002C50)),
                                 LoadF(kPitch), voices, frame, call);
      p.set_slot(slot);
      p.set_wait_ticks(32);
    }
  } else {
    const uint32_t ticks = p.wait_ticks();
    if (ticks != 0) {
      p.set_wait_ticks(ticks - 1);
    }
  }
  return Update(part, output, frame, call);
}

uint32_t Part840Update(uint32_t part, uint32_t vehicle, uint64_t output,
                       const Voices& voices, uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8210ECF0 CarSound::Part840Update");
  const schema::CarSoundEvents p(part);
  const double pitch = LoadF(kPitch);
  if (schema::Vehicle(vehicle).backfire() != 0) {
    Play(part, 6, 0, LoadF(kVolume), pitch, voices, frame, call);
  }
  if (schema::Vehicle(vehicle).blow_off_open() != 0 && p.wave18_wait() == 0) {
    Play(part, 18, 0, LoadF(kVolume), pitch, voices, frame, call);
    p.set_wave18_wait(2);
  }
  const uint8_t left = uint8_t(p.wave18_wait() - 1);
  p.set_wave18_wait(left);
  if (int8_t(left) < 0) {
    p.set_wave18_wait(0);
  }
  return Update(part, output, frame, call);
}

uint32_t Part888Update(uint32_t part, uint32_t vehicle, uint64_t output,
                       const Voices& voices, uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8210EEE0 CarSound::Part888Update");
  const schema::CarSoundFade p(part);
  const double full = LoadF(0x82002C50);  // f31
  const double zero = LoadF(kZero);       // f30
  const double rest = LoadF(0x82001BE0);  // f28
  const double step = LoadF(kOne);        // f29
  if (int32_t(p.playing()) == 0) {
    if (schema::Vehicle(vehicle).nitrous_on() != 0) {
      if (double(p.fade_in()) == rest) {
        p.set_fade_in(float(LoadF(0x82007FB8)));
      }
      const uint32_t slot = Play(part, 17, 1, full, LoadF(kPitch), voices, frame, call);
      p.set_fade_out(float(rest));
      p.set_slot(slot);
      p.set_playing(1);
    }
  } else {
    double f0 = Single(double(p.fade_in()) - step);
    p.set_fade_in(float(f0));
    if (f0 < zero) {
      p.set_fade_in(float(zero));
    }
    const double f13 = Single(double(p.fade_in()) * LoadF(0x820029EC));
    const uint32_t voice = VoiceAt(part, p.slot());
    SetVolume(voice, Fmadds(f13, LoadF(0x82007FD8), full), frame, call);
    if (schema::Vehicle(vehicle).nitrous_on() == 0 && double(p.fade_out()) == rest) {
      p.set_fade_out(float(LoadF(0x820029D0)));
    }
  }
  double f0 = double(p.fade_out());
  if (!(f0 == rest)) {
    f0 = Single(f0 - step);
    p.set_fade_out(float(f0));
    const double f13 = Single(f0 * LoadF(0x82008060));
    const uint32_t voice = VoiceAt(part, p.slot());
    SetVolume(voice, Single(f13 * full), frame, call);
    if (double(p.fade_out()) == zero) {
      if (Playing(part, p.slot(), frame, call) != 0) {
        StopVoice(VoiceAt(part, p.slot()), frame, call);
      }
      p.set_fade_out(float(rest));
      p.set_fade_in(float(rest));
      p.set_playing(0);
    }
  }
  return Update(part, output, frame, call);
}

uint32_t WindSoundUpdate(uint32_t part, uint32_t vehicle, uint64_t output,
                         const Voices& voices, uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8210EDB0 WindSound::Update");
  const schema::CarSoundWind p(part);
  // The four halfwords at the vehicle's +5410 (96 bytes apart), bit 0: the
  // wheels' track positions' flags (host structs inside a vehicle since the
  // host-order plan's track position follow-up; anything else by address).
  bool any = false;
  const schema::VehicleData* const hv = car_physics::TryInVehicle<schema::VehicleData>(vehicle);
  for (uint32_t i = 0; i < 4; i++) {
    const uint16_t flags =
        hv ? reinterpret_cast<const schema::TrackPositionData*>(
                 hv->wheel_track_positions + schema::TrackPosition::kSize * i)->flags
           : schema::TrackPosition(schema::Vehicle(vehicle).wheel_track_positions_address() + 96 * i).flags();
    if ((flags & 1) != 0) {
      any = true;
      break;
    }
  }
  if (any) {
    if (int32_t(p.played()) == 0) {
      SetRegs(call, Args({vehicle}));
      const double first = double(Vehicle_GetSpeedKmh(vehicle));
      SetF1(call, first);
      if (first > LoadF(0x8200257C)) {
        SetRegs(call, Args({vehicle}));
        const double speed = double(Vehicle_GetSpeedKmh(vehicle));
        SetF1(call, speed);
        double scale = LoadF(0x820021E4);  // f12
        double f0 = Single(speed * LoadF(0x82002A08));
        const double one = LoadF(kOne);
        if (f0 > one) {
          f0 = one;
        }
        const uint32_t view_mode = schema::CameraModesGlobals::viewports().first().view_mode();
        if (int32_t(view_mode) == 1) {
          scale = LoadF(0x820021F4);
        }
        const double f13 = Single(scale * f0);
        Play(part, 5, 0, Single(f13 * LoadF(0x82001FBC)), LoadF(kPitch), voices,
             frame, call);
        p.set_played(1);
      }
    }
  } else if (int32_t(p.played()) == 1) {
    p.set_played(0);
  }
  return Update(part, output, frame, call);
}

uint32_t PassBySoundUpdate(uint32_t part, uint32_t vehicle, uint64_t output,
                           uint32_t passed, const Voices& voices, uint32_t frame,
                           const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8210F088 PassBySound::Update");
  if (vehicle == 0) {
    return part;
  }
  if ((schema::Vehicle(vehicle).car_flags() & 0x81) == 0 && int32_t(passed) != 0) {
    Play(part, 15, 0, LoadF(0x82002A10), LoadF(kPitch), voices, frame, call);
  }
  return Update(part, output, frame, call);
}

// --- The engine (sub_8210E470 and its two layers) ---

namespace {

constexpr uint32_t kLayerUpdateFrame = 272;
constexpr uint32_t kPitchedFrame = 144;
constexpr uint32_t kSetPitchScaledFrame = 96;

constexpr uint32_t kSpeedCap = 0x82007FC4;     // the engine's speed's cap
constexpr uint32_t kCurveEnd = 0x82001BE0;     // a curve's end (x at most it)
constexpr uint32_t kLayerVolume = 0x82008028;  // the table's word to a volume
constexpr uint32_t kLayerGain = 0x82007FD4;
constexpr uint32_t kEngineRest = 0x82003384;  // the engine's +172 without a vehicle

double LoadDouble(uint32_t address) {
  const uint64_t bits = (uint64_t(Load(address)) << 32) | Load(address + 4);
  return std::bit_cast<double>(bits);
}

}  // namespace

uint32_t EngineLayerUpdate(uint32_t layer, double speed, double volume,
                           double pitch, double gain, uint64_t output, const Voices& voices,
                           uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8210D478 EngineLayer::Update");
  const schema::CarSoundEngineLayer l(layer);
  using Entry = schema::CarSoundEngineEntry;
  const uint32_t table = l.table().address;  // r25
  uint32_t out = l.amounts_address();        // r22
  if (table == 0) {
    return 0;
  }
  {
    const double cap = LoadF(kSpeedCap);
    if (speed > cap) {
      speed = cap;
    }
  }
  uint32_t entry = schema::CarSoundEngineTable(table).entries_address();  // r29
  if (!(int32_t(Entry(entry).id()) > -1)) {
    return 0;
  }
  const uint32_t holder = l.holder_address();                // r26
  const Holder h(holder);
  uint32_t slot_at = h.voices_address();  // r30
  const double scale = LoadF(kLayerVolume);  // f26
  const double end = LoadF(kCurveEnd);       // f29
  const double zero = LoadF(kZero);          // f27
  uint32_t slot = 0;                               // r28
  do {
    const uint32_t second = Entry(entry).pitch_curve_address();  // r31
    double amount = zero;                // f31
    double rate = zero;                  // f30
    // The first curve (entry + 8): the volume's amount at the speed, stored
    // at the layer's next float.
    {
      uint32_t r11 = Entry(entry).volume_curve_address(), r10 = r11;
      bool found = false;
      for (;;) {
        const double x = LoadF(r11);
        if (!(x > end)) {
          break;
        }
        if (!(speed > x)) {
          found = true;
          break;
        }
        r10 = r11;
        r11 += 8;
      }
      if (found) {
        if (r11 == r10) {
          amount = LoadF(r11 + 4);
        } else {
          const double x0 = LoadF(r10), x1 = LoadF(r11);
          const double dx = Single(speed - x0);
          const double span = Single(x1 - x0);
          const double y0 = LoadF(r10 + 4), y1 = LoadF(r11 + 4);
          const double dy = Single(y1 - y0);
          amount = Fmadds(Single(dx / span), dy, y0);
        }
        StoreFIn(l, out, amount);
        out += 4;
      }
      if (!(LoadF(r11) > end)) {
        amount = LoadF(r11 - 4);
        StoreFIn(l, out, amount);
        out += 4;
      }
    }
    // The second curve (entry + 72): the pitch at the speed.
    {
      uint32_t r11 = second, r10 = second;
      double x = LoadF(second);
      bool found = false;
      while (x > end) {
        if (!(speed > x)) {
          found = true;
          break;
        }
        r10 = r11;
        r11 += 8;
        x = LoadF(r11);
      }
      if (found) {
        if (r11 == r10) {
          rate = LoadF(r11 + 4);
        } else {
          const double x0 = LoadF(r10), x1 = LoadF(r11);
          const double dx = Single(speed - x0);
          const double span = Single(x1 - x0);
          const double y0 = LoadF(r10 + 4), y1 = LoadF(r11 + 4);
          const double dy = Single(y1 - y0);
          rate = Fmadds(Single(dx / span), dy, y0);
        }
      }
      if (!(LoadF(r11) > end)) {
        rate = LoadF(r11 - 4);
      }
    }
    // Started when it has an amount and isn't playing.
    uint32_t voice = LoadIn(h, slot_at);
    SetRegs(call, Args({voice, frame + 80}));
    xa::FrameBelow(frame, kApiFrame);
    xa::ApiGetState(voice, frame + 80, 0, 0, 0, call);
    if (amount > zero && (guest::LoadU8(frame + 80) & 1) == 0) {
      voice = LoadIn(h, slot_at);
      SetRegs(call, Args({voice, 0}));
      xa::FrameBelow(frame, kApiFrame);
      xa::ApiStart(voice, 0, voices.thread, call);
    }
    // The volume: the table's word (as fcfid gives it, through the frame's
    // +88) times the scale, the amount, f2, f5 and the gain.
    const uint32_t word = schema::CarSoundEngineTable(table).volume_scale();
    voice = LoadIn(h, slot_at);
    Store64(frame + 88, word);
    double level = Single(double(int64_t(uint64_t(word))));
    level = Single(level * scale);
    level = Single(level * amount);
    level = Single(level * volume);
    level = Single(Single(level * gain) * LoadF(kLayerGain));
    SetVolume(voice, level, frame, call);
    // The pitch (SetPitchScaled: r7 0, r9 the entry's +4, f3 `pitch`; the
    // original's f2, [0x8200295C], isn't read by it).
    SetRegs(call, ArgsF1({holder, slot}, rate));
    SetPitchScaled(holder, slot, rate, pitch, 0, Entry(entry).pitch_scale(),
                   xa::FrameBelow(frame, kSetPitchScaledFrame), call);
    // The output map: the whole r7 at the frame's +96.
    voice = LoadIn(h, slot_at);
    Store64(frame + 96, output);
    SetRegs(call, Args({voice, frame + 96}));
    xa::FrameBelow(frame, kApiFrame);
    xa::ApiSetOutputMatrix(voice, frame + 96, 0, 0, 0, call);
    entry += Entry::kSize;
    slot++;
    slot_at += 4;
  } while (int32_t(Entry(entry).id()) > -1);
  return 0;
}

uint32_t EngineLayerUpdatePitched(uint32_t engine, double speed, double f2,
                                  double f3, double f4, uint64_t output, const Voices& voices,
                                  uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8210D718 EngineLayer::UpdatePitched");
  constexpr uint32_t k = 0x82007FC4;  // r31: the constants from it
  const double threshold = LoadF(k + 28);
  double f0;
  if (speed > threshold) {
    f0 = LoadF(k + 0);
    if (!(speed > f0)) {
      f0 = speed;
    }
    const double x = Single(Single(f0 - threshold) * LoadF(0x82008030));
    const double y = LoadDouble(0x820056D8);
    const double curve = Single(c_runtime::Pow(x, y));
    f0 = Single(-base::Fma(curve, LoadF(k + 36), -LoadF(k + 28)));
    const double cap = LoadF(k + 0);
    if (f0 > cap) {
      f0 = cap;
    }
  } else {
    f0 = speed;
  }
  const double scaled = Single(f0 * LoadF(0x8200802C));
  const double mix = Fmadds(f2, LoadF(0x82002A3C), LoadF(k + 20));
  const double volume = Single(scaled * mix);
  const uint32_t layer = schema::CarSoundEngine(engine).pitched_layer_address();
  SetRegs(call, ArgsF1({layer}, speed));
  return EngineLayerUpdate(layer, speed, volume, f3, f4, output, voices,
                           xa::FrameBelow(frame, kLayerUpdateFrame), call);
}

uint32_t EngineSoundUpdate(uint32_t engine, uint32_t vehicle, uint64_t output,
                           double f1, double f2, const Voices& voices, uint32_t frame,
                           const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8210E470 EngineSound::Update");
  const schema::CarSoundEngine e(engine);
  constexpr uint32_t k = 0x82007FC8;  // r29
  double speed;                       // f30
  if (vehicle != 0) {
    const double top = double(car_physics::HCarData(car_physics::HVehicle(vehicle)->car_data)->rev_limit);
    SetRegs(call, Args({vehicle}));
    const double value = double(va::VehicleFloat2224(vehicle));
    SetF1(call, value);
    speed = Single(Single(value / top) * LoadF(k - 4));
  } else {
    const double rise = Single(double(e.idle_speed()) + LoadF(0x82001FD8));
    e.set_idle_speed(float(rise));
    if (rise > LoadF(0x82008048)) {
      e.set_idle_speed(float(LoadF(kEngineRest)));
    }
    speed = double(e.idle_speed());
  }
  const double one = LoadF(k);       // f10
  const double zero = LoadF(kZero);  // f11
  double load;                             // f31
  if (vehicle != 0) {
    double target;  // f12
    if (schema::Vehicle(vehicle).unknown_2248() != 0) {
      target = zero;
    } else if (double(schema::Vehicle(vehicle).shift_timer()) > zero && schema::Vehicle(vehicle).gear_previous() != 0) {
      target = zero;
    } else if (schema::Vehicle(vehicle).gear() == -1) {
      target = double(schema::Vehicle(vehicle).reverse_throttle());
    } else {
      target = double(schema::Vehicle(vehicle).throttle());
    }
    const double last = double(e.load());
    load = Fmadds(Single(target - last), LoadF(0x82002968), last);
  } else {
    load = one;
  }
  SetRegs(call, ArgsF1({engine}, speed));
  EngineLayerUpdate(e.layer_address(), speed, Fmadds(load, zero, one), f1, f2, output, voices,
                    xa::FrameBelow(frame, kLayerUpdateFrame), call);
  SetRegs(call, ArgsF1({engine}, speed));
  const uint32_t r3 = EngineLayerUpdatePitched(engine, speed, load, f1, f2, output, voices,
                                               xa::FrameBelow(frame, kPitchedFrame), call);
  e.set_load(float(load));
  return r3;
}

// --- The tires (sub_8210E5C0 with its layer) and the roll (sub_8210DB60) ---

namespace {

constexpr uint32_t kTireLayerFrame = 160;
constexpr uint32_t kSlipWheelValueFrame = 240;
constexpr uint32_t kTireVolume = 0x82007FEC;    // the tires' and roll's volume scale
constexpr uint32_t kTirePitch = 0x82008038;     // added to the tires' pitch word
constexpr uint32_t kTireRampScale = 0x820029EC; // +8 x 10 to the ramp's length
constexpr uint32_t kTireRampShort = 0x82001FD8; // the ramp below 10 ticks
constexpr uint32_t kTireRampMax = 0x82008034;   // the ramp's cap
constexpr uint32_t kSlipSpeed = 0x82002BCC;     // SlipWheelValue's f1
constexpr uint32_t kSlipThreshold = 0x82007FF0; // MaxWheelSlip's f1
constexpr uint32_t kRollScale = 0x82008044;     // the speed squared to the volume
constexpr uint32_t kRollPitchScale = 0x82008040;
constexpr uint32_t kRollPitch = 0x8200803C;     // added to the roll's pitch word

// The pitch from a word converted through the frame's +80 (or +88): the
// 64-bit word stored, fcfid, frsp, then + `add` (fadds).
double PitchOfWord(uint32_t at, int64_t word, uint32_t add) {
  Store64(at, uint64_t(word));
  return Single(Single(double(word)) + LoadF(add));
}

}  // namespace

uint32_t TireLayerUpdate(uint32_t part, uint32_t layer, uint32_t active,
                         uint64_t output, double scale, const Voices& voices, uint32_t frame,
                         const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8210D890 TireLayer::Update");
  const schema::CarSoundTires p(part);
  const schema::CarSoundTires l(layer);
  const uint32_t holder = p.holder_address();
  uint32_t r3;
  if (active != 0) {  // r26
    // Playing (started first if not): the volume +80 x f1, the pitch from
    // the half-word +76, the output; +9 = 0, +8 up by one.
    const uint32_t playing = Playing(holder, l.slot(), frame, call);
    uint32_t voice = VoiceAt(holder, l.slot());
    if (playing == 0) {
      SetRegs(call, Args({voice, 0}));
      xa::FrameBelow(frame, kApiFrame);
      xa::ApiStart(voice, 0, voices.thread, call);
      voice = VoiceAt(holder, l.slot());
    }
    SetVolume(voice,
              Single(Single(double(p.volume()) * scale) * LoadF(kTireVolume)), frame,
              call);
    const int64_t word = int16_t(p.pitch());
    const double pitch = PitchOfWord(frame + 80, word, kTirePitch);
    const uint32_t slot = l.slot();
    SetRegs(call, ArgsF1({holder, slot}, pitch));
    SetPitch(holder, slot, pitch, 0, frame, call);
    voice = VoiceAt(holder, l.slot());
    Store64(frame + 80, output);
    SetRegs(call, Args({voice, frame + 80}));
    xa::FrameBelow(frame, kApiFrame);
    r3 = xa::ApiSetOutputMatrix(voice, frame + 80, 0, 0, 0, call);
    l.set_ramp_step(0);
    l.set_slip_ticks(uint8_t(l.slip_ticks() + 1));
    l.set_was_active(active);
    return r3;
  }
  r3 = Playing(holder, l.slot(), frame, call);
  if (r3 == 0) {
    l.set_was_active(active);
    return r3;
  }
  if (l.was_active() != 0) {
    // Just stopped slipping: the ramp's length +10 from the ticks it played
    // (+8 x 10 x [0x820029EC], fctidz's low byte; under 10, [0x82001FD8];
    // else that byte as a float, at most [0x82008034], fctidz's low byte).
    const int64_t ticks = int32_t(uint32_t(l.slip_ticks()) * 10);
    Store64(frame + 80, uint64_t(ticks));
    double f0 = Single(Single(double(ticks)) * LoadF(kTireRampScale));
    uint64_t word = Fctidz64(f0);
    Store64(frame + 80, word);
    const uint8_t length = uint8_t(word);
    l.set_ramp_length(length);
    if (length < 10) {
      f0 = LoadF(kTireRampShort);
    } else {
      Store64(frame + 80, length);
      f0 = Single(double(int64_t(length)));
      const double cap = LoadF(kTireRampMax);
      if (f0 > cap) {
        f0 = cap;
      }
    }
    word = Fctidz64(f0);
    Store64(frame + 80, word);
    l.set_ramp_length(uint8_t(word));
  }
  // The ramp: the pitch half-way from +76 toward +9 x 128 (at most 16383),
  // while +9 is below +10; then stopped, +8 and +9 cleared. +9 up by one.
  const uint32_t step = l.ramp_step();
  int32_t target = int32_t(step << 7);
  if (target > 16383) {
    target = 16383;
  }
  const uint32_t length = l.ramp_length();
  const uint16_t now = p.pitch();
  const int32_t diff = int32_t(uint32_t(int64_t(int16_t(target)) - int64_t(int16_t(now))));
  const int64_t mid = int16_t(uint16_t(uint32_t(diff / 2) + now));
  if (step < length) {
    uint32_t voice = VoiceAt(holder, l.slot());
    SetVolume(voice, Single(double(p.volume()) * LoadF(kTireVolume)), frame,
              call);
    const uint32_t slot = l.slot();
    const double pitch = PitchOfWord(frame + 80, mid, kTirePitch);
    SetRegs(call, ArgsF1({holder, slot}, pitch));
    SetPitch(holder, slot, pitch, 0, frame, call);
    voice = VoiceAt(holder, l.slot());
    Store64(frame + 80, output);
    SetRegs(call, Args({voice, frame + 80}));
    xa::FrameBelow(frame, kApiFrame);
    r3 = xa::ApiSetOutputMatrix(voice, frame + 80, 0, 0, 0, call);
  } else {
    r3 = StopVoice(VoiceAt(holder, l.slot()), frame, call);
    l.set_slip_ticks(0);
    l.set_ramp_step(0);
  }
  l.set_ramp_step(uint8_t(l.ramp_step() + 1));
  l.set_was_active(active);
  return r3;
}

uint32_t TireSoundUpdate(uint32_t part, uint32_t vehicle, uint64_t output,
                         const Voices& voices, uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8210E5C0 TireSound::Update");
  const schema::CarSoundTires p(part);
  const double speed = LoadF(kSlipSpeed);
  SetRegs(call, ArgsF1({vehicle}, speed));
  const double slip = vehicle::VehicleSlipWheelValue(vehicle, speed, xa::FrameBelow(frame, kSlipWheelValueFrame));  // f29
  SetF1(call, slip);
  uint32_t grounded = 0;  // r9: the wheels whose +433 is set
  for (uint32_t i = 0; i < 4; i++) {
    if (car_physics::HWheel(vehicle + 416 + 368 * i)->on_ground != 0) {
      grounded++;
    }
  }
  const double zero = LoadF(kZero);  // f31
  const double one = LoadF(kOne);    // f30
  uint32_t active = 0;                     // r29
  bool slipping = false;
  if (grounded != 0) {
    const double threshold = LoadF(kSlipThreshold);
    SetRegs(call, ArgsF1({vehicle}, threshold));
    const double most = double(va::VehicleMaxWheelSlip(vehicle, threshold));
    SetF1(call, most);
    if (most != zero) {  // fcmpu: a NaN slips
      active = 1;
      SetRegs(call, ArgsF1({part, vehicle}, slip));
      TireSoundAmount(part, slip);
      p.set_slip_steps(uint16_t(p.slip_steps() + 1));
      p.set_slip_time(float(Single(double(p.slip_time()) + one)));
      slipping = true;
    }
  } else {
    // No wheel down: both voices (+28, +32) stopped when playing (their
    // states at the frame's +80 and +81).
    for (uint32_t i = 0; i < 2; i++) {
      const uint32_t voice = VoiceAt(p.holder_address(), i);
      if (voice == 0) {
        continue;
      }
      SetRegs(call, Args({voice, frame + 80 + i}));
      xa::FrameBelow(frame, kApiFrame);
      xa::ApiGetState(voice, frame + 80 + i, 0, 0, 0, call);
      if ((guest::LoadU8(frame + 80 + i) & 1) != 0) {
        StopVoice(VoiceAt(p.holder_address(), i),
                  frame, call);
      }
    }
  }
  if (!slipping) {
    // Neither slot (+0, +12) playing: +80, +72 = 0.0, +70, +76 = 0.
    const uint32_t holder = p.holder_address();
    if (Playing(holder, p.slot(), frame, call) == 0 &&
        Playing(holder, p.slot_2(), frame, call) == 0) {
      p.set_volume(float(zero));
      p.set_slip_steps(uint16_t(active));
      p.set_slip_time(float(zero));
      p.set_pitch(uint16_t(active));
    }
  }
  SetRegs(call, ArgsF1({part, part, active}, one));
  return TireLayerUpdate(part, part, active, output, one, voices,
                         xa::FrameBelow(frame, kTireLayerFrame), call);
}

uint32_t RollSoundUpdate(uint32_t part, uint32_t vehicle, uint64_t output,
                         const Voices& voices, uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8210DB60 RollSound::Update");
  // Its one voice: the holder's slot 0.
  const Holder roll_holder(schema::CarSoundRoll(part).holder_address());
  const uint32_t voice_word = roll_holder.voices_address();
  SetRegs(call, Args({vehicle}));
  const double speed = double(Vehicle_GetSpeedKmh(vehicle));
  SetF1(call, speed);
  double f0 = Single(Single(speed * speed) * LoadF(kRollScale));
  const double cap = LoadF(kOne);
  if (f0 > cap) {
    f0 = cap;
  }
  const double volume = Single(f0 * LoadF(kTireVolume));  // f31
  Store(frame + 88, FctiwzWord(Single(volume * LoadF(kRollPitchScale))));
  const double zero = LoadF(kZero);
  uint32_t voice = LoadIn(roll_holder, voice_word);
  uint32_t r3 = voice;
  bool playing = false;  // r29
  if (voice != 0) {
    SetRegs(call, Args({voice, frame + 80}));
    xa::FrameBelow(frame, kApiFrame);
    r3 = xa::ApiGetState(voice, frame + 80, 0, 0, 0, call);
    playing = (guest::LoadU8(frame + 80) & 1) != 0;
  }
  if (playing) {
    if (volume == zero) {
      return StopVoice(LoadIn(roll_holder, voice_word), frame, call);
    }
  } else {
    if (volume == zero) {
      return r3;
    }
    voice = LoadIn(roll_holder, voice_word);
    SetRegs(call, Args({voice, 0}));
    xa::FrameBelow(frame, kApiFrame);
    xa::ApiStart(voice, 0, voices.thread, call);
  }
  // The pitch from the word at +88 (as the GetState above may have left it),
  // then the volume x [0x82007FEC] again and the output.
  const int64_t word = int32_t(Load(frame + 88));
  const double pitch = PitchOfWord(frame + 88, word, kRollPitch);
  SetRegs(call, ArgsF1({part, 0}, pitch));
  SetPitch(part, 0, pitch, 0, frame, call);
  voice = LoadIn(roll_holder, voice_word);
  SetVolume(voice, Single(volume * LoadF(kTireVolume)), frame, call);
  voice = LoadIn(roll_holder, voice_word);
  Store64(frame + 88, output);
  SetRegs(call, Args({voice, frame + 88}));
  xa::FrameBelow(frame, kApiFrame);
  return xa::ApiSetOutputMatrix(voice, frame + 88, 0, 0, 0, call);
}

// --- The horn (sub_8210F118) and the turbo (sub_8210F4E8) ---

namespace {

constexpr uint32_t kHornButton = 0x20000;      // the input word's bit (probably the horn)
constexpr uint32_t kHornVolume = 0x82007FD8;
constexpr uint32_t kHornPitchScale = 1600;     // SetPitchScaled's r9
constexpr uint32_t kTurboStep = 0x82008068;    // +59 x it added to the volume +60
constexpr uint32_t kTurboVolumeMax = 0x82008064;
constexpr uint32_t kTurboOff = 0x82002A2C;     // the boost below it stops the voice
constexpr uint32_t kTurboRise = 0x820021EC;    // the boost's rise to the pitch word
constexpr uint32_t kTurboRound = 0x820029CC;   // added before fctiwz

// fctiwz's whole 64-bit result as the translation leaves it (stfd): the
// truncated int32 sign-extended, 0x80000000 for a NaN, INT32_MAX at or above
// it, INT32_MIN (sign-extended) below its range.
uint64_t Fctiwz64(double value) {
  if (std::isnan(value)) {
    return 0x80000000u;
  }
  if (value >= double(INT32_MAX)) {
    return uint64_t(INT32_MAX);
  }
  if (value <= -2147483649.0) {
    return uint64_t(int64_t(INT32_MIN));
  }
  return uint64_t(int64_t(int32_t(value)));
}

// One horn: the 20-byte input record at `record` copied to the frame's +80;
// with its first word's button bit, the looping wave 11 + `horn` played
// (its slot into the word at `slot_at`, the word at `flag_at` = 1) or kept
// pitched; without it, the voice stopped when the flag is 1 and it plays
// (the flag 0). `flag_at` and `slot_at` are the horn part's words (+56 and
// +48, or +60 and +52).
void HornUpdate(uint32_t part, uint32_t record, uint32_t horn, uint32_t flag_at,
                uint32_t slot_at, double volume, double pitch, double f3, const Voices& voices,
                uint32_t frame, const GuestCall& call) {
  // A host record (E5 step 4) is copied with each field swapped.
  if (!memory::CopyWithHandles(frame + 80, record, schema::CarInput::kSize)) {
    for (uint32_t i = 0; i < schema::CarInput::kSize; i += 4) {
      Store(frame + 80 + i, Load(record + i));
    }
  }
  const schema::CarSoundHorn h(part);
  const uint32_t flag = LoadIn(h, flag_at);
  if ((Load(frame + 80) & kHornButton) != 0) {
    uint32_t slot;
    if (flag == 0) {
      slot = Play(part, horn + 11, 1, volume, pitch, voices, frame, call);
      StoreIn(h, slot_at, slot);
    } else {
      slot = LoadIn(h, slot_at);
    }
    SetRegs(call, ArgsF1({part, slot}, pitch));
    SetPitchScaled(part, slot, pitch, f3, 0, kHornPitchScale,
                   xa::FrameBelow(frame, kSetPitchScaledFrame), call);
    if (flag == 0) {
      StoreIn(h, flag_at, 1);
    }
  } else if (flag == 1) {
    if (Playing(part, LoadIn(h, slot_at), frame, call) != 0) {
      StopVoice(VoiceAt(part, LoadIn(h, slot_at)), frame, call);
      StoreIn(h, flag_at, 0);
    }
  }
}

}  // namespace

uint32_t HornSoundUpdate(uint32_t part, uint32_t vehicle, uint64_t output,
                         double f1, const Voices& voices, uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8210F118 HornSound::Update");
  const schema::CarSoundHorn h(part);
  if (vehicle == 0) {
    return part;
  }
  const uint32_t mode = schema::RaceStatesGlobals::race_data().race_mode();
  const uint32_t horn = schema::Car(schema::Vehicle(vehicle).car()).exterior_item_3() & 0xFF;
  if (int32_t(mode) == 8) {
    const double pitch = LoadF(kPitch);       // f31
    const double volume = LoadF(kHornVolume);  // f28
    const uint32_t side = schema::RaceWorldGlobals::human_flag() == 0 ? 1 : 0;  // r30: 0 picks input record 1 in mode 8
    const uint32_t flags = schema::Vehicle(vehicle).car_flags();
    const bool first = (flags & 1) != 0, second = (flags & 0x80) != 0;
    if (side == 0 ? first : second) {
      HornUpdate(part, Load(G::input_records_address() + 4 * side), horn,
                 h.playing_address(), h.slot_address(), volume, pitch, f1, voices, frame, call);
    }
    if (side == 0 ? second : first) {
      HornUpdate(part, G::horn_record_address(), horn, h.playing_2_address(),
                 h.slot_2_address(), volume, pitch, f1, voices, frame, call);
    }
  } else {
    HornUpdate(part, Load(G::input_records_address()), horn, h.playing_address(),
               h.slot_address(), LoadF(kHornVolume), LoadF(kPitch), f1, voices, frame,
               call);
  }
  return Update(part, output, frame, call);
}

uint32_t TurboSoundUpdate(uint32_t part, uint32_t vehicle, uint64_t output,
                          const Voices& voices, uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8210F4E8 TurboSound::Update");
  const schema::CarSoundTurbo p(part);
  const double boost = double(schema::Vehicle(vehicle).boost());  // f30
  // The volume +60 up by +59 x [0x82008068], at most [0x82008064] (the
  // byte through the frame's +80).
  {
    const uint32_t ramp = p.volume_steps();
    Store64(frame + 80, ramp);
    double f0 = Fmadds(Single(double(int64_t(ramp))), LoadF(kTurboStep),
                       double(p.volume()));
    const double max = LoadF(kTurboVolumeMax);
    if (f0 > max) {
      f0 = max;
    }
    p.set_volume(float(f0));
  }
  const double one = LoadF(kOne);    // f29
  const double zero = LoadF(kZero);  // f31
  const uint8_t wait = p.wait_ticks();
  const auto word_pitch = [&](int64_t word) {
    Store64(frame + 80, uint64_t(word));
    return Single(double(word));
  };
  if (wait != 0) {
    p.set_wait_ticks(uint8_t(wait + 255));
  } else if (Playing(part, p.slot(), frame, call) == 0 && boost > one &&
             boost > double(p.last_boost())) {
    // Spooling up: the looping wave 3 at the volume +60, its pitch from +56.
    const double pitch = word_pitch(int64_t(int16_t(p.pitch())) + 8192);
    const uint32_t slot =
        Play(part, 3, 1, double(p.volume()), pitch, voices, frame, call);
    p.set_volume(float(zero));
    p.set_slot(slot);
    p.set_volume_steps(0);
    p.set_wait_ticks(16);
  } else if (boost < LoadF(kTurboOff)) {
    if (Playing(part, p.slot(), frame, call) != 0) {
      StopVoice(VoiceAt(part, p.slot()), frame, call);
      p.set_volume(float(zero));
      p.set_volume_steps(0);
    }
  }
  const uint32_t playing = Playing(part, p.slot(), frame, call);
  const int32_t word = int16_t(p.pitch());
  if (playing != 0) {
    if (word < 3072) {
      const double rise = Single(boost - double(p.last_boost()));
      if (!(rise < zero)) {
        // +56 up by the rise x [0x820021EC] (+ [0x820029CC], fctiwz's low
        // half-word through the frame's +80), at most 3072.
        const double now = word_pitch(word);
        const double f0 =
            Single(Fmadds(rise, LoadF(kTurboRise), now) + LoadF(kTurboRound));
        const uint64_t bits = Fctiwz64(f0);
        Store64(frame + 80, bits);
        const uint16_t next = uint16_t(bits);
        p.set_pitch(int16_t(next) > 3072 ? 3072 : next);
      }
    }
    const uint32_t slot = p.slot();
    const double pitch =
        word_pitch(int64_t(int16_t(p.pitch())) + 8192);
    SetRegs(call, ArgsF1({part, slot}, pitch));
    SetPitch(part, slot, pitch, 0, frame, call);
    SetVolume(VoiceAt(part, p.slot()), double(p.volume()), frame,
              call);
    p.set_volume_steps(uint8_t(p.volume_steps() + 1));
  } else {
    // Not playing: the pitch word +56 back down by 255 a tick, to 0.
    const int32_t down = word - 255;
    p.set_pitch(down >= 0 ? uint16_t(down) : 0);
  }
  p.set_last_boost(float(boost));
  return Update(part, output, frame, call);
}

// --- The car sound's update (sub_82110048) ---

namespace {

constexpr uint32_t kDopplerMax = 0x820029D4;  // +204 at most
constexpr uint32_t kDopplerMin = 0x82001070;  // +204 at least
// The submix's effect parameters (48 bytes each): outside, and inside
// (probably a tunnel's reverb).
constexpr uint32_t kReverbBytes = 48;
constexpr uint32_t kSetEffectFrame = 144;
constexpr uint32_t kUpdate3DReturn = 0x82110080;
constexpr uint32_t kCarSoundFrame = 128;

// The submix voice's SetEffectParameters (r4 0, r5 1, r6 3, r7 the frame's
// +`at`: the block's address, then its size).
uint32_t SetReverb(uint32_t block, uint32_t at, uint32_t frame,
                   const GuestCall& call) {
  Store(frame + at + 4, 0);
  Store(frame + at, block);
  Store(frame + at + 4, kReverbBytes);
  const uint32_t submix = G::submix();
  SetRegs(call, Args({submix, 0, 1, 3, frame + at}));
  xa::FrameBelow(frame, kSetEffectFrame);
  return xa::ApiSetEffectParameters(submix, 0, 1, 3, frame + at, call);
}

}  // namespace

uint64_t CarSoundUpdate(uint64_t sound64, const Update3DSaves& s,
                        const Voices& voices, uint32_t frame, const GuestCall& call,
                        const x3daudio::TanCall& tan) {
  ITC_NATIVE_RUNNING("sub_82110048 CarSound::Update");
  const uint32_t sound = uint32_t(sound64);
  const schema::CarSound cs(sound);
  const schema::X3DAudioDspSettings dsp(cs.dsp_address());
  // The prologue: __savegprlr_29 (r29 to r31 at sp - 32 to - 16, lr at
  // - 8), the back chain of the 128-byte frame.
  const uint32_t sp = frame + kCarSoundFrame;
  Store64(sp - 32, s.r29);
  Store64(sp - 24, s.r30);
  Store64(sp - 16, s.r31);
  Store(sp - 8, s.lr);
  Store(frame, sp);
  // The sound's words read through one translation (owner_fields::Fields)
  // per stretch between calls, made again after each call that may run game
  // code (Update3D, the submix's reverb, each part's update): in a race the
  // sounds are the CarSoundArray's elements, where the views' direct() fails
  // and each read went out of line (memory::OwnerLoad), ~7 times a sound for
  // the vehicle alone. A sound on its own handle keeps the views (their
  // direct() reads it in place), as before.
  const bool own = cs.direct() != nullptr;
  std::optional<owner_fields::Fields> sf;
  const auto words = [&]() -> const owner_fields::Fields& {
    if (!sf) {
      sf.emplace(sound, schema::CarSound::kSize);
    }
    return *sf;
  };
  const auto ran_game_code = [&] { sf.reset(); };
  const auto vehicle_now = [&] {
    return own ? cs.vehicle<schema::View>().address : words().U32(cs.vehicle_address());
  };
  const auto doppler_now = [&] {
    return own ? dsp.doppler_factor() : words().F32(dsp.doppler_factor_address());
  };
  const uint32_t vehicle = vehicle_now();
  if (vehicle == 0) {
    return sound64;
  }
  // r29: the vehicle's +6148 has bit 0x1 or 0x80 (the players' cars,
  // probably).
  const uint64_t players = (schema::Vehicle(vehicle).car_flags() & 0x81) != 0 ? 1 : 0;
  Update3DSaves saves = s;
  saves.lr = kUpdate3DReturn;
  saves.r29 = players;
  saves.r31 = sound64;
  SetRegs(call, Args({sound64, players, vehicle}));
  uint64_t r3 = Update3D(sound64, players, vehicle, frame, saves, tan);
  ran_game_code();

  // The Doppler factor (+204) clamped (each bound's word stored as is).
  const double max = LoadF(kDopplerMax);
  if (double(doppler_now()) > max) {
    dsp.set_doppler_factor(float(max));
  }
  const double min = LoadF(kDopplerMin);
  if (double(doppler_now()) < min) {
    dsp.set_doppler_factor(float(min));
  }

  // For the players' cars, the submix's effect switched with the vehicle's
  // half-word +5314 bit 1 (+0 the state: 1 inside, 0 outside).
  if (players != 0) {
    const uint32_t state = own ? cs.tunnel_reverb() : words().U32(cs.tunnel_reverb_address());
    const uint32_t own_position = schema::Vehicle(vehicle_now()).own_track_position_address();
    const auto* const own_host = car_physics::TryInVehicle<schema::TrackPositionData>(own_position);
    const bool inside =
        ((own_host ? own_host->flags : schema::TrackPosition(own_position).flags()) & 2) != 0;
    if (state == 0) {
      if (inside) {
        r3 = SetReverb(G::reverb_tunnel_address(), 80, frame, call);
        ran_game_code();
        cs.set_tunnel_reverb(1);
      }
    } else if (state == 1 && !inside) {
      r3 = SetReverb(G::reverb_off_address(), 88, frame, call);
      ran_game_code();
      cs.set_tunnel_reverb(0);
    }
  }
  if ((own ? cs.live() : words().U32(cs.live_address())) == 0) {
    return r3;
  }

  // The parts, each with r4 the vehicle (+400) and r5 the DSP output (+352,
  // 8 bytes), read again for each (and the translation made again after
  // each, which may run game code).
  const auto car = [&] { return vehicle_now(); };
  const auto output = [&] {
    return own ? cs.output() : words().Load(cs.output_address(), 8);
  };
  const auto below = [&](uint32_t bytes) { return xa::FrameBelow(frame, bytes); };
  {
    const double f2 = own ? double(cs.engine_gain()) : double(words().F32(cs.engine_gain_address()));
    const double f1 = double(doppler_now());
    const uint32_t v = car();
    const uint64_t out = output();
    SetRegs(call, ArgsF1({sound64 + (cs.engine_address() - sound), v, out}, f1));
    r3 = EngineSoundUpdate(cs.engine_address(), v, out, f1, f2, voices, below(160), call);
    ran_game_code();
  }
  {
    const uint64_t out = output();
    const uint32_t v = car();
    SetRegs(call, Args({sound64 + (cs.tires_address() - sound), v, out}));
    r3 = TireSoundUpdate(cs.tires_address(), v, out, voices, below(160), call);
    ran_game_code();
  }
  {
    const uint64_t out = output();
    const uint32_t v = car();
    SetRegs(call, Args({sound64 + (cs.hits_address() - sound), v, out}));
    r3 = HitSoundsUpdate(cs.hits_address(), v, out, voices, below(112), call);
    ran_game_code();
  }
  {
    const uint32_t passed = own ? cs.passed_close() : words().U32(cs.passed_close_address());
    const uint64_t out = output();
    const uint32_t v = car();
    SetRegs(call, Args({sound64 + (cs.pass_by_address() - sound), v, out, passed}));
    r3 = PassBySoundUpdate(cs.pass_by_address(), v, out, passed, voices, below(112), call);
    ran_game_code();
  }
  {
    const uint64_t out = output();
    const uint32_t v = car();
    SetRegs(call, Args({sound64 + (cs.turbo_address() - sound), v, out}));
    r3 = TurboSoundUpdate(cs.turbo_address(), v, out, voices, below(144), call);
    ran_game_code();
  }
  if (players == 0) {
    return r3;
  }
  // The players' cars' parts.
  using PartFn = uint32_t (*)(uint32_t, uint32_t, uint64_t, const Voices&, uint32_t,
                              const GuestCall&);
  const struct {
    uint32_t at;
    PartFn fn;
    uint32_t frame_bytes;
  } parts[] = {{cs.gear_address(), Part736Update, 112},  {cs.events_address(), Part840Update, 128},
               {cs.fade_address(), Part888Update, 144},  {cs.roll_address(), RollSoundUpdate, 144},
               {cs.wind_address(), WindSoundUpdate, 128}};
  for (const auto& p : parts) {
    const uint64_t out = output();
    const uint32_t v = car();
    SetRegs(call, Args({sound64 + (p.at - sound), v, out}));
    r3 = p.fn(p.at, v, out, voices, below(p.frame_bytes), call);
    ran_game_code();
  }
  const double f1 = double(doppler_now());
  const uint64_t out = output();
  const uint32_t v = car();
  SetRegs(call, ArgsF1({sound64 + (cs.horn_address() - sound), v, out}, f1));
  return HornSoundUpdate(cs.horn_address(), v, out, f1, voices, below(192), call);
}

}  // namespace car_sounds
