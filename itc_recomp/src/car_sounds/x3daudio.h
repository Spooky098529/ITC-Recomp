// X3DAudio natively (docs/functions/car-sounds.md): the 3D positioning
// library linked into the game, translated as the game's code (the user's
// call for XACT, 2026-10-23, followed as the nearest precedent). Plain C++
// over the guest layout, matching the recompiled code bit for bit: each
// float operation rounded as the original's (single instructions rounded to
// float, fused multiply-adds as the generated code computes them), loads and
// stores in the original's order (so outputs that overlap inputs come out
// the same). The callers must have the host's flush to zero off
// (ctx.fpscr.disableFlushMode(), as the adapters do). The adapters are in
// src/hooks/car_sounds.cpp (behind --native_car_sounds).
//
// The structures (the listener, emitter, cone, DSP settings, curves) are
// read and written through a Mem: their owner translated once (a car
// sound, whose embedded structures are host-order members of the host
// CarSoundArray), each access inline in the host's order where the owner's
// layout has it so, with no handle lookup per access. Anything outside the
// owner (the stack frames, the matrix, the image's constants) as before.

#pragma once

#include "guest.h"
#include "memory/handles.h"
#include "memory/owner_fields.h"

#include <cstdint>

namespace x3daudio {

// Where X3DAudio's structures are: [start, start + size) translated once
// (owner_fields::Fields: the same bytes the views read, any address). A
// value outside every handle (a frame, guest memory) is read as guest.h
// reads it, inline. Keep one only while nothing frees the owner (the guest
// tan below runs no game code that does).
class Mem {
 public:
  Mem(uint32_t start, uint32_t size) : f_(start, size) {}
  uint32_t U32(uint32_t a) const { return memory::IsHandle(a) ? f_.U32(a) : guest::LoadU32(a); }
  float F32(uint32_t a) const { return memory::IsHandle(a) ? f_.F32(a) : guest::LoadFloat(a); }
  void SetU32(uint32_t a, uint32_t v) const {
    if (memory::IsHandle(a)) {
      f_.SetU32(a, v);
    } else {
      guest::StoreU32(a, v);
    }
  }
  void SetF32(uint32_t a, float v) const {
    if (memory::IsHandle(a)) {
      f_.SetF32(a, v);
    } else {
      guest::StoreFloat(a, v);
    }
  }

 private:
  owner_fields::Fields f_;
};

// A callee's r3 and f1 as the original leaves them.
struct Result {
  uint64_t r3;
  double f1;
};

// --- The vector helpers (three floats each) ---

// sub_824819E0 X3DVec::Sub: out = a - b.
void VecSub(const Mem& m, uint32_t a, uint32_t b, uint32_t out);
// sub_82481998 X3DVec::Length: sqrt(x² + y² + z²) (y² first, then z and x
// fused, in double; the root rounded to single).
float VecLength(const Mem& m, uint32_t v);
// sub_824819B8 X3DVec::Dot: a · b (y first, then z and x fused, each step
// rounded to single).
float VecDot(const Mem& m, uint32_t a, uint32_t b);
// sub_82481A18 X3DVec::Cross: out = a × b (each component a fused
// multiply-subtract rounded to single, stored before the next is read).
void VecCross(const Mem& m, uint32_t a, uint32_t b, uint32_t out);

// --- The distance curves ---

// sub_82480818 X3DAudio::EvaluateCurve: the curve at `curve` (+0 the points,
// 8 bytes each: distance, value; +4 the count) at distance / scaler (both
// f registers as the caller has them): linear between the first point past
// it and the one before; the last point's value when none is past it (with
// a count of 0, the word before the points).
float EvaluateCurve(uint32_t curve, double scaler, double distance);

// sub_82480918 X3DAudio::Curves: by `flags` (X3DAudioCalculate's) the
// emitter's curves at the DSP settings' distance (+36) with the emitter's
// scaler (+84): 0x4 the direct low-pass (+72 into the DSP settings' +16),
// 0x8 the reverb low-pass (+76 into +20), 0x10 the reverb (+80 into +24),
// 0x1 the volume (+64) into the matrix's channels and, from the first
// channel whose azimuth is X3DAUDIO_2PI (the LFE), the LFE curve (+68)
// there and at every later LFE channel. A null curve: the library's default
// two points, built at `frame` + 80 (the curve) and + 96 (the points) as
// the original builds it in its 128-byte frame. Returns the last curve
// evaluated (the original's r3), 0 when none was.
uint32_t Curves(const Mem& m, uint32_t emitter, uint32_t flags, uint32_t dsp, uint32_t frame);

// --- The matrix ---

// tan (sub_825A8A50) through the translated code, for where
// c_runtime::Tan can't stand in for its adapter (the rounding mode not
// nearest, or its _except1 paths: an infinity or NaN, a huge or denormal
// argument; never seen in play): called with r1 = `sp` (Pan's stack
// pointer) and f1 = x, from Pan's return address. Gives tan's f1 and the r3
// it leaves.
struct TanResult {
  double f1;
  uint64_t r3;
};
struct TanCall {
  TanResult (*guest)(void* user, uint32_t sp, double x) = nullptr;
  void* user = nullptr;
};

// What Pan's prologue saves below its caller's stack pointer: the return
// address at -8, r28 to r31 at -40 to -16 (doublewords) and f31 at -48.
struct PanSaves {
  uint32_t lr;
  uint64_t r28, r29, r30, r31;
  uint64_t f31;  // the bits
};

// sub_82480F80 X3DAudio::Pan: the source channel `channel`'s gains over the
// two speakers either side of `azimuth` (the caller's f1). The handle's
// speakers (+0 the count: 2 and 6 have azimuth tables, built in the frame;
// any other count reads the table at address 0, as the original does, and
// faults on the zero page unless the count is 0), the nearest speaker on
// either side by the azimuth's wrapped difference; that channel's column of
// the matrix zeroed (every destination row), then its old row-0 value
// (Curves' volume) put on the near speaker alone when either difference is
// within the threshold at 0x8204D2D0, or split by a tangent law (tan) over
// the two. `sp` is the caller's stack pointer: the original's 192-byte frame
// below it is written as the original leaves it (the back chain, `saves`,
// the azimuth tables at +80 to +143). Returns the r3 the original leaves:
// `handle` (its r3 on entry), or tan's when the tangent law ran.
uint64_t Pan(const Mem& m, uint64_t handle, uint32_t dsp, uint32_t channel, double azimuth,
             uint32_t sp, const PanSaves& saves, const TanCall& tan);

// sub_82481390 X3DAudio::Matrix: the matrix for every emitter channel: the
// listener's frame (its front copied to the frame's +88, top × front at
// +120, front × that at +152), each channel's position (the emitter's
// position, offset along its front rotated about its top by the channel's
// azimuth and scaled by its radius when it has more than one channel; +104)
// less the listener's (+136) in that frame: near the listener's axis
// (within the floats at 0x82006910 and 0x8204D2F8) the channel's volume
// (row 0) split evenly over the non-LFE speakers (the count stored as a
// doubleword at +80), else panned at its atan2 azimuth (Pan, with its frame
// below this one); LFE channels (azimuth X3DAUDIO_2PI, with more than one)
// zero their column and put the volume on the handle's LFE speaker (+4,
// none for -1). `handle`, `emitter` and `dsp` are the caller's r3, r5 and r6
// as whole registers and `f31` the caller's f31 bits (what Pan's prologue
// saves); `frame` is the original's 304-byte frame (r1 - 304; its prologue's
// saves are the adapter's). Returns the r3 the original leaves.
uint64_t Matrix(const Mem& m, uint64_t handle, uint32_t listener, uint64_t emitter, uint64_t dsp,
                uint64_t f31, uint32_t frame, const TanCall& tan);

// --- The cone, Doppler and X3DAudioCalculate ---

// What Cone's prologue saves below its caller's stack pointer: the return
// address at -8, r29 to r31 at -32 to -16 and f29 to f31 at -56 to -40 (the
// bits).
struct ConeSaves {
  uint32_t lr;
  uint64_t r29, r30, r31;
  uint64_t f29, f30, f31;
};

// sub_82480BA8 X3DAudio::Cone: the emitter's cone (`emitter` + 0: +0 the
// inner angle, +4 the outer, +8/+12 the inner and outer volumes, +16/+20
// the low-pass, +24/+28 the reverb) at the listener: the outer values when
// the outer angle is 0; the inner ones when the inner angle is X3DAUDIO_2PI
// or the DSP settings' distance (+36) isn't above the float at 0x82006910;
// else the cosine of the angle (the listener's position less the emitter's,
// dotted with the emitter's front, over the distance) against cos(inner / 2)
// and cos(outer / 2) (`cos`): inner within the inner cone, outer outside the
// outer, linear between. By `flags`: 0x1 the volume times the matrix's
// first word, 0x4 and 0x8 the low-pass times the DSP settings' +16 and +20,
// 0x10 the reverb times +24. `sp` is the caller's stack pointer: the
// original's 160-byte frame below it written as the original leaves it (the
// back chain, `saves`, the vector at +88). Returns the r3 the original
// leaves: `handle`, or the frame's +88 when it worked out the angle.
uint64_t Cone(const Mem& m, uint64_t handle, uint32_t listener, uint32_t emitter,
              uint32_t flags, uint32_t dsp, uint32_t sp, const ConeSaves& saves);

// What Doppler's prologue saves: the return address at -8, r28 to r31 at -40
// to -16 and f31 at -48 (the bits).
struct DopplerSaves {
  uint32_t lr;
  uint64_t r28, r29, r30, r31;
  uint64_t f31;
};

// sub_82480E90 X3DAudio::Doppler: when the DSP settings' distance (+36) is
// above the float at 0x82006910, the listener's (+36) and the emitter's
// (+40) velocities along the listener's position less the emitter's (over
// the distance) into +44 and +40, and the Doppler factor (c - vl) / (c -
// ve), both times the emitter's scaler (+88) and clamped to the handle's +12,
// with c the handle's +8, into +28; else 1, 0 and 0. `sp` as Cone's (the
// 144-byte frame, the vector at +80). Returns the r3 the original leaves:
// `handle`, or the frame's +80.
uint64_t Doppler(const Mem& m, uint64_t handle, uint32_t listener, uint32_t emitter,
                 uint32_t dsp, uint32_t sp, const DopplerSaves& saves);

// What EmitterAngle's prologue saves below its caller's stack pointer: the
// return address at -8, r30 and r31 at -24 and -16, f31 at -32 (the bits).
struct EmitterAngleSaves {
  uint32_t lr;
  uint64_t r30, r31;
  uint64_t f31;
};

// sub_82480780 X3DAudio::EmitterAngle (never seen in play): the cosine of
// the listener's angle off the emitter's front (the listener's position
// less the emitter's, dotted with the emitter's front (+4), over the DSP
// settings' distance (+36)) when that distance is above the float at
// 0x82006910, else the float at 0x82000A34 (0); its acos into the DSP
// settings' +32. `sp` is the caller's stack pointer: the original's 128-byte
// frame below it written as the original leaves it (the back chain, `saves`,
// the vector at +80). Returns the r3 the original leaves (`handle`, or the
// frame's +80 when it worked out the angle) and its f1 (the cosine).
Result EmitterAngle(const Mem& m, uint64_t handle, uint32_t listener, uint32_t emitter,
                    uint32_t dsp, uint32_t sp, const EmitterAngleSaves& saves);

// What Delay's prologue saves: the return address at -8, r29 to r31 at -32
// to -16, f30 and f31 at -48 and -40 (the bits).
struct DelaySaves {
  uint32_t lr;
  uint64_t r29, r30, r31;
  uint64_t f30, f31;
};

// sub_82481708 X3DAudio::Delay (never seen in play): the emitter's position
// less the listener's in the listener's frame (its front, top x front, and
// front x that, in the frame); when either of the two coordinates it uses is
// outside [the float at 0x8204D2F8, the float at 0x82006910], their atan2's
// sine into one of the DSP settings' two delays (+4's +0 when y is above 0,
// else -sine into +4) and 0 into the other; else 0 into both. `sp` as
// Cone's (the 208-byte frame: the front at +80, the cross products at +96
// and +144, the emitter's position at +112, the difference at +128).
// Returns the r3 the original leaves (the frame's +112) and its f1 (`f1`,
// the caller's, or the sine's double).
Result Delay(const Mem& m, uint32_t listener, uint32_t emitter, uint32_t dsp, double f1,
             uint32_t sp, const DelaySaves& saves);

// X3DAudioCalculate's registers on entry (whole: its callees' prologues save
// them) and the callee-saved registers its callees' prologues save (r26 and
// f23 to f31 as the caller has them; r27 to r31 are Calculate's own saves).
struct CalculateArgs {
  uint64_t handle, listener, emitter, flags, dsp;  // r3 to r7
};
struct CalculateSaves {
  uint32_t lr;
  uint64_t r26, r27, r28, r29, r30, r31;
  uint64_t f23, f24, f25, f26, f27, f28, f29, f30, f31;  // the bits
};

// sub_82481880 X3DAudioCalculate: the listener's position less the
// emitter's (VecSub) and its length (VecLength) into the DSP settings' +36;
// then by the flags (the low word): 0x40 EmitterAngle; 0x1D Curves, then
// Cone when the emitter has one channel (+52) and a cone (+0); 0x1 Matrix;
// 0x2 Delay; 0x20 Doppler, each through its plain C++ above (from the
// original's return addresses, with the frames and prologue saves the
// originals leave below Calculate's 144-byte frame). `sp` is the caller's
// stack pointer. Returns the r3 the original leaves.
uint64_t Calculate(const Mem& m, const CalculateArgs& args, uint32_t sp,
                   const CalculateSaves& saves, const TanCall& tan);

}  // namespace x3daudio
