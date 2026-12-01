// The reverb's two crossfading delay lines as native code (reverb_native.h):
// CrossfadeDelay (sub_824624F8, 16,384 entries: the early chains' input
// lines at the core + 104 and + 0x10088) and CrossfadeDelay256
// (sub_82463620, 256 entries: the tail's two lines), from
// reverb_stages.cpp's translations.
//
// The state (ReverbCrossfade): +4 the crossfade's position (1.0 down to
// 0.0), +8 the tap faded to, +12 the tap faded from, +16 the tap asked for,
// +20 the last output, +24 the write index, the line's floats at +32. Taps
// are read masked to the line; the block's 256 inputs are written unmasked
// from the write index (the line has room past its end for them).
//
// The output is one frame late: out[0] the last block's last output, out[k
// + 1] frame k's. The tail's callers pass out = in - 8, so a frame's output
// lands on an input already read; every frame reads its input and both taps
// before it writes the line and its output, as the original does.

#include "xaudio/reverb_native.h"

#include <climits>
#include <cmath>

namespace xaudio::reverb_native {

namespace {

using ppc_float::Fma;
using ppc_float::Round;

// The image's constants.
constexpr uint32_t kFadeScale = 0x82002814;  // the frames a crossfade takes, x 4
constexpr uint32_t kOne = 0x82000A30;
constexpr uint32_t kZero = 0x82000A34;
constexpr uint32_t kFadeStep = 0x82002CC4;
constexpr uint32_t kFadeEnd = 0x8204AA84;

// fctidz as the translated code does it.
int64_t ToInt64(double x) {
  return std::isnan(x)           ? int64_t(0x8000000000000000ull)
         : x > double(LLONG_MAX) ? LLONG_MAX
                                 : simde_mm_cvttsd_si64(simde_mm_load_sd(&x));
}

// The state's words.
constexpr uint32_t kPosition = 4, kTapTo = 8, kTapFrom = 12, kTapAsked = 16, kLastOutput = 20,
                   kWriteIndex = 24, kLine = 32;

template <uint32_t kMask, uint32_t kWrap>
struct Line {
  uint8_t* st;
  const uint8_t* in;
  uint8_t* out;
  double one, zero, step;
  double pos = 0;   // the position: the weight of the tap faded from
  double gain = 0;  // 1 - the position: the weight of the tap faded to

  uint8_t* L() const { return st + kLine; }
  double Tap(uint32_t index) const { return LoadF(L() + ((index << 2) & kMask)); }
  // The input's entry written at the line's slot `index` (unmasked).
  void Write(uint32_t index, uint32_t word) const { StoreW(L() + uint32_t(index << 2), word); }

  // Frames [first, first + count) crossfaded: the line at `write` less the
  // tap faded to (`to`) weighted by the gain, and at `write` less the tap
  // faded from weighted by the position; the input written at `write`.
  void Fade(uint32_t first, uint32_t count, uint32_t write, uint32_t to, uint32_t from) {
    const uint32_t a = write - to, b = write - from;
    for (uint32_t j = 0; j < count; j++) {
      const uint32_t frame = first + j;
      const uint32_t x = LoadW(in + 4 * frame);
      double ta = Tap(a + j);
      const double tb = Tap(b + j);
      Write(write + j, x);
      const double p = pos;
      pos = Round(pos - step);
      ta = Round(ta * gain);
      gain = Round(gain + step);
      StoreF(out + 4 * (frame + 1), Fma(tb, p, ta));
    }
  }

  // The rest of the block once the taps moved on (from frame `done`, the
  // write index `write`): a new fade from the old tap faded to toward the
  // one asked for (or none when they're the same), then the last output and
  // the write index stored.
  void Finish(uint32_t done, uint32_t write) {
    const uint32_t asked = LoadW(st + kTapAsked);
    const uint32_t to = LoadW(st + kTapTo);
    pos = asked == to ? zero : one;
    StoreF(st + kPosition, pos);
    gain = Round(one - pos);
    StoreW(st + kTapFrom, to);
    StoreW(st + kTapTo, asked);
    uint32_t frame = done;
    if (int32_t(256 - done) >= 4) {
      const uint32_t count = (((252 - done) >> 2) + 1) << 2;
      Fade(done, count, write, asked, LoadW(st + kTapFrom));
      StoreF(st + kPosition, pos);
      write += count;
      frame = done + count;
    }
    if (frame < 256) {
      const uint32_t count = 256 - frame;
      const uint32_t to2 = LoadW(st + kTapTo);
      const uint32_t from2 = LoadW(st + kTapFrom);
      pos = LoadF(st + kPosition);
      Fade(frame, count, write, to2, from2);
      StoreF(st + kPosition, pos);
      write += count;
    }
    StoreW(st + kLastOutput, LoadW(out + 1024));
    StoreW(st + kWriteIndex, write & kWrap);
  }

  // No fade under way: both taps weighted (the tap faded to by 1 - the
  // position, the one faded from by the position, still stepped down), each
  // product rounded and summed.
  void Steady(uint32_t write, uint32_t to, uint32_t to_less_from) {
    const uint32_t a = write - to, b = a + to_less_from;
    double g_to = Round(one - pos);
    double g_from = pos;
    for (uint32_t k = 0; k < 256; k++) {
      const uint32_t x = LoadW(in + 4 * k);
      double ta = Tap(a + k);
      double tb = Tap(b + k);
      ta = Round(ta * g_to);
      tb = Round(tb * g_from);
      Write(write + k, x);
      g_from = Round(g_from - step);
      g_to = Round(g_to + step);
      StoreF(out + 4 * (k + 1), Round(ta + tb));
    }
    StoreF(st + kPosition, g_from);
    StoreW(st + kLastOutput, LoadW(out + 1024));
    StoreW(st + kWriteIndex, (write + 256) & kWrap);
  }
};

}  // namespace

void CrossfadeDelay(uint8_t* state, const uint8_t* in, uint8_t* out) {
  ppc_float::Mode mode;
  mode.Scalar();
  Line<0xFFFC, 0x3FFF> c{state, in, out, double(guest::LoadFloat(kOne)),
                         double(guest::LoadFloat(kZero)), double(guest::LoadFloat(kFadeStep))};
  const double scale = double(guest::LoadFloat(kFadeScale));
  const uint32_t from = LoadW(state + kTapFrom);
  const uint32_t to = LoadW(state + kTapTo);
  const uint32_t to_less_from = to - from;
  StoreW(out, LoadW(state + kLastOutput));
  const bool taps_apart = to_less_from > 4 || from - to > 4;
  c.pos = LoadF(state + kPosition);
  uint32_t write = LoadW(state + kWriteIndex);
  // The frames left of the fade.
  const uint32_t fade_frames = uint32_t(ToInt64(Round(c.pos * scale))) >> 1;
  if (fade_frames < 256) {
    c.gain = Round(c.one - c.pos);
    uint32_t done = 0;
    if (int32_t(fade_frames) >= 4) {
      done = (fade_frames >> 2) << 2;
      c.Fade(0, done, write, to, from);
      StoreF(state + kPosition, c.pos);
      write += done;
    }
    if (done < fade_frames) {
      const uint32_t count = fade_frames - done;
      const uint32_t to2 = LoadW(state + kTapTo);
      const uint32_t from2 = LoadW(state + kTapFrom);
      c.pos = LoadF(state + kPosition);
      c.Fade(done, count, write, to2, from2);
      StoreF(state + kPosition, c.pos);
      write += count;
    }
    c.Finish(fade_frames, write);
    return;
  }
  // The fade is over: when the block doesn't wrap the line, either a plain
  // copy (the taps the same) or both taps unmasked, else the steady path.
  const uint32_t end = write + 256;
  const uint32_t at_from = write - from;
  const uint32_t at_to = write - to;
  if (end < 16384 && at_from + 256 < 16384 && at_to + 256 < 16384 && int32_t(at_from) >= 0 &&
      int32_t(at_to) >= 0) {
    const uint32_t line = (write + 8) << 2;  // the write slot's offset in the state
    if (!taps_apart) {
      // 65 copies of 16 bytes: the input into the line and the line at the
      // tap faded from into the output (+4), each pair's loads first (the
      // tap can lie within 16 bytes behind the write slot).
      uint32_t dst = line;
      uint32_t src = line - (from << 2);
      for (uint32_t k = 0; k < 65; k++) {
        uint8_t a[16], b[16];
        std::memcpy(a, in + 16 * k, 16);
        std::memcpy(b, state + src, 16);
        std::memcpy(state + dst, a, 16);
        std::memcpy(out + 4 + 16 * k, b, 16);
        dst += 16;
        src += 16;
      }
      StoreW(state + kWriteIndex, end);
      StoreF(state + kPosition, Round(c.pos - double(guest::LoadFloat(kFadeEnd))));
      StoreW(state + kLastOutput, LoadW(out + 1024));
      return;
    }
    // The taps apart: faded from +12's to +8's, read unmasked.
    const uint32_t at_to_offset = line - (to << 2);
    const uint32_t at_from_offset = at_to_offset + ((to << 2) - (from << 2));
    double g_to = Round(c.one - c.pos);
    for (uint32_t k = 0; k < 256; k++) {
      double ta = LoadF(state + at_to_offset + 4 * k);
      const double p = c.pos;
      ta = Round(ta * g_to);
      const double tb = LoadF(state + at_from_offset + 4 * k);
      StoreW(state + line + 4 * k, LoadW(in + 4 * k));
      c.pos = Round(c.pos - c.step);
      g_to = Round(g_to + c.step);
      StoreF(out + 4 * (k + 1), Fma(tb, p, ta));
    }
    const uint32_t last = LoadW(out + 1024);
    StoreW(state + kWriteIndex, end);
    StoreF(state + kPosition, c.pos);
    StoreW(state + kLastOutput, last);
    return;
  }
  c.Steady(write, to, to_less_from);
}

void CrossfadeDelay256(uint8_t* state, const uint8_t* in, uint8_t* out) {
  ppc_float::Mode mode;
  mode.Scalar();
  Line<0x3FC, 0xFF> c{state, in, out, double(guest::LoadFloat(kOne)),
                      double(guest::LoadFloat(kZero)), double(guest::LoadFloat(kFadeStep))};
  const double scale = double(guest::LoadFloat(kFadeScale));
  StoreW(out, LoadW(state + kLastOutput));
  c.pos = LoadF(state + kPosition);
  uint32_t write = LoadW(state + kWriteIndex);
  const uint32_t fade_frames = uint32_t(ToInt64(Round(c.pos * scale))) >> 1;
  if (fade_frames < 256) {
    c.gain = Round(c.one - c.pos);
    uint32_t done = 0;
    if (int32_t(fade_frames) >= 4) {
      done = (fade_frames >> 2) << 2;
      c.Fade(0, done, write, LoadW(state + kTapTo), LoadW(state + kTapFrom));
      StoreF(state + kPosition, c.pos);
      write += done;
    }
    if (done < fade_frames) {
      // One frame at a time to the fade's end, the weights' roles as the
      // original has them: the tap faded to by the gain in the sum, the tap
      // faded from by the position, rounded.
      const uint32_t count = fade_frames - done;
      const uint32_t to = LoadW(state + kTapTo);
      const uint32_t from = LoadW(state + kTapFrom);
      c.pos = LoadF(state + kPosition);
      const uint32_t a = write - to, b = write - from;
      for (uint32_t j = 0; j < count; j++) {
        const uint32_t frame = done + j;
        const uint32_t x = LoadW(in + 4 * frame);
        const double g = c.gain;
        c.gain = Round(c.gain + c.step);
        double tb = c.Tap(b + j);
        tb = Round(tb * c.pos);
        const double ta = c.Tap(a + j);
        c.Write(write + j, x);
        c.pos = Round(c.pos - c.step);
        StoreF(out + 4 * (frame + 1), Fma(ta, g, tb));
      }
      StoreF(state + kPosition, c.pos);
      write += count;
    }
    c.Finish(fade_frames, write);
    return;
  }
  const uint32_t to = LoadW(state + kTapTo);
  const uint32_t from = LoadW(state + kTapFrom);
  c.Steady(write, to, to - from);
}

}  // namespace xaudio::reverb_native
