// The interior accessory's swing on delta time (docs/archived_docs/delta-time.md, "The
// interior accessory's swing"; the functions in docs/functions/accessories.md):
// AccessorySkeleton::Swing (sub_820F0120) and SwingNode (sub_820EFD70) as
// plain C++ over the skeleton's guest layout, stepped by a share of the
// original's tick. The original steps once a tick (1/30 s); `t` is the step's
// dt x 30. At t = 1 every store is the original's, bit for bit (the
// original's arithmetic is kept there); otherwise the per-tick values are
// converted as the car physics' were (step 3a):
//
// - Swing: the anchor's displacement since the last step (+336 - +400) is
//   taken as a tick's (divided by t) and its change from the last step's
//   (+416, kept as a tick's) as a tick's acceleration (divided by t again);
//   the swing vector (+432) keeps pow(0.5, t) of itself (half a tick); the
//   swing angle and its speed (+268, +272), a linear map a tick, take that
//   map raised to t (exact for a constant input: any cut of a tick lands on
//   the same angle).
// - SwingNode: the swing vector and gravity (amounts a tick moved off the
//   point) and the velocity's move and spring (per tick) times t; the
//   velocity's 0.9 a tick as pow(0.9, t); the length constraint as it is.
//
// The skeleton's other steps (its matrices) have no time in them and stay
// the originals (accessories::StepDelta, accessories.h). Main thread only.

#pragma once

#include <cstdint>

namespace accessories {

// AccessorySkeleton::SwingNode (sub_820EFD70) by a share `t` of the tick:
// the swinging node `index`'s matrix from its parent's, and its chain point
// (the swing entry, skeleton [+144] + 64 x index) moved by `swing` (x, y, z)
// and gravity, then by its velocity, kept at the node's length (+140) from
// the parent, the velocity pulled toward hanging below it and damped; before
// the first step (+152) or while not swinging (+264), hung straight below.
void SwingNodeStep(uint32_t skeleton, int32_t index, const float swing[3], double t);

// AccessorySkeleton::Swing (sub_820F0120) by a share `t` of the tick, up to
// its last two calls (sub_8259A400, sub_8259B660; no time in them) and the
// +152 = 1 after them, which the caller makes: the swing vector from the
// anchor's acceleration, SwingNodeStep for each swinging node, and after the
// first step while swinging (+264), the swing angle and its speed, the
// movement (+416) and the last matrix (+352 = +288).
void SwingStep(uint32_t skeleton, double t);

}  // namespace accessories
