// The car draws' notes of their matrix products and copies for frame
// interpolation in its identity and data form (the host-order plan's wave
// D): each operand noted under the same number as before (its 360 address:
// a stack frame's, the scene model's block, the image's, a pass's), with its
// 16 floats in host order read here, after the work, from the guest-order
// bytes at that address (what the address form of the note would read
// there; an operand that is also the output holds the output), so the note
// reads nothing itself. Where an operand isn't in guest-order bytes found
// here (a host object's fields, a range matrix_math reads word by word), the
// address form, as before.

#pragma once

#include "base/flags.h"
#include "interpolation/blend_state.h"
#include "matrix_math/matrix_math.h"

#include <cstdint>
#include <cstring>

ITC_FLAG_DECLARE(bool, interpolate_draw_state);

namespace car_draw {

// Whether the notes read their operands at all (without interpolation they
// note nothing and return at once): the data isn't read here then, and the
// address form is called as before.
inline bool NotesRead() {
  return ITC_FLAG(interpolate_draw_state);
}

// The 16 floats, in host order, of the 64 guest-order bytes at `p`.
inline void HostFloats(const uint8_t* p, float out[16]) {
  for (int i = 0; i < 16; i++) {
    uint32_t v;
    std::memcpy(&v, p + 4 * i, 4);
    v = __builtin_bswap32(v);
    std::memcpy(&out[i], &v, 4);
  }
}

// The note of out = a * b, done (Matrix::Multiply's wrapper's
// BlendState_OnMultiply, `lr` the original call's return address), with the
// operands' guest-order bytes found by the caller (`po`, `pa`, `pb`; any
// null: the address form).
inline void NoteMultiply(uint32_t out, const uint8_t* po, uint32_t a, const uint8_t* pa,
                         uint32_t b, const uint8_t* pb, uint32_t lr) {
  if (po && pa && pb && NotesRead()) [[likely]] {
    float fo[16], fa[16], fb[16];
    HostFloats(po, fo);
    HostFloats(pa, fa);
    HostFloats(pb, fb);
    interpolation::BlendState_OnMultiply({out, fo}, {a, fa}, {b, fb}, lr);
    return;
  }
  interpolation::BlendState_OnMultiply(out, a, b, lr);
}
// The same with the bytes found by address (matrix_math::MatrixBytes).
inline void NoteMultiply(uint32_t out, uint32_t a, uint32_t b, uint32_t lr) {
  if (!NotesRead()) {
    interpolation::BlendState_OnMultiply(out, a, b, lr);
    return;
  }
  NoteMultiply(out, matrix_math::MatrixBytes(out, 64), a, matrix_math::MatrixBytes(a, 64), b,
               matrix_math::MatrixBytes(b, 64), lr);
}

// The note of dst = src, done (Matrix::Copy's wrapper's BlendState_OnCopy).
inline void NoteCopy(uint32_t dst, const uint8_t* pd, uint32_t src, const uint8_t* ps,
                     uint32_t lr) {
  if (pd && ps && NotesRead()) [[likely]] {
    float fd[16], fs[16];
    HostFloats(pd, fd);
    HostFloats(ps, fs);
    interpolation::BlendState_OnCopy({dst, fd}, {src, fs}, lr);
    return;
  }
  interpolation::BlendState_OnCopy(dst, src, lr);
}
inline void NoteCopy(uint32_t dst, uint32_t src, uint32_t lr) {
  if (!NotesRead()) {
    interpolation::BlendState_OnCopy(dst, src, lr);
    return;
  }
  NoteCopy(dst, matrix_math::MatrixBytes(dst, 64), src, matrix_math::MatrixBytes(src, 64), lr);
}

// Matrix::Multiply and Matrix::Copy by address (matrix_math's), then their
// notes as above.
inline void MultiplyNoted(uint32_t out, uint32_t a, uint32_t b, uint32_t lr) {
  matrix_math::Multiply(out, a, b);
  NoteMultiply(out, a, b, lr);
}
inline void CopyNoted(uint32_t dst, uint32_t src, uint32_t lr) {
  matrix_math::Copy(dst, src);
  NoteCopy(dst, src, lr);
}

}  // namespace car_draw
