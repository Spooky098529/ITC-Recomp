# Cockpit dials with interpolation

**Note (2026-12-19):** the blending half of this (the needles' pose on the
car blended to the frame, `BlendState_SetLivePose`, `--log_blend_state`)
was deleted with frame interpolation in the shader rework's step 5
(2026-12-18). The native dial updates (`--native_cockpit_dials`) remain.
Without `--delta_time` frames above 30 fps repeat the tick's frame; with
it the dials read their gauges every pass (`hooks/cockpit_dials.cpp`,
`InputsFor`), so the needles no longer step at 30 Hz there.

Branch `cockpit-dial-interpolation` (from `main` at `3d09aa6`, 2026-10-18).

## The problem

In cockpit view above 30 fps, the dashboard needles went wrong on fast
moves. Blending a needle's whole world matrix between ticks moved its
origin in a straight line, while the needle turns about a spindle away
from that origin, so in-between frames cut across the dial. The turbo
gauge also fell to its rest angle between ticks: Draw's per-car update
lowers its value on every pass, and only logic ticks set it again.

## What we did: native dial updates

`src/hooks/cockpit_dials.cpp` replaces the game's two dial update
functions with native versions (`--native_cockpit_dials`, on by default):

- `sub_820E42E8`: the speedometer (car + 696) and the tachometer
  (car + 700), angles from `sub_820D3740`;
- `sub_820E45A8`: the dash's other needles, angles from `sub_820D3688`.
  In mode 5 (`[dash + 4]`) its second needle is the turbo gauge
  (car + 704).

Both are called from Draw's per-car update (`sub_820DAC68`) on every pass.
A needle's world matrix is `(B * RotZ(angle)) * A * car world (car + 16)`,
with A and B its local matrices. The angle maps and the matrix math follow
the game's operations; `--check_native_cockpit_dials` compares them with
the translated code on logic passes (angles exact, poses within a float
step).

On every pass:

- The angle comes from the logic pass's gauge values, kept per car, so
  the needles step once a tick, as on the 360.
- The game draws the needle with its tick pose, on the tick's car. The
  game culls it with the tick's camera. Posed on the blended car instead,
  it was culled at speed on logic passes, behind the cockpit camera, and
  the in-between frames then lost it.
- The pose on the car blended to the frame (the car's last two ticks, by
  the frame's amount) goes to the replay beside the draw, through
  `BlendState_SetLivePose`. `blend_state.cpp` keeps that world matrix for
  the needle's product and blends only its camera, like the dash around
  it.

The needle's turn is never blended; only the car under it is, so the
needle stays on its spindle while the dial moves with the car.
`--log_blend_state` counts these live poses (unpaired, camera rejected,
left as drawn).

## The gauge pod's needles (2026-12-12, `renderer-cleanup`)

On a car with a three-gauge pod on the dash, the pod's needles flickered
against their dials, near the center cap, even with the car stopped. The
main cluster's needles didn't. It isn't ours: the game's needle model
grazes its dial, and the same flicker shows in 360 gameplay footage.

What was measured:

- `--log_cockpit_needles` (every 2 s, each needle `sub_820E45A8` draws):
  the pod's needles are its slots 4 to 6. B is A's inverse, so a needle's
  pose on the dash is `A^-1 * RotZ(angle) * A`: the model sits on the dash
  at rest and turns about A's local z axis through A's origin. Their A turn
  100°, 110° and 120° about y, fanning the three dials. The angles change
  in the 4th decimal from frame to frame at idle (the gauge values'
  jitter).
- The frame dump now writes the depth that picked each pixel's draw
  (`shown_depth.pfm`, the draw-ID pass's) and each main view draw's
  vertex constants c0-c7 in `draws.txt` (`matWVPVS`, and `matWorldVS` for
  the lit shaders). With the camera from a dial ring's two matrices, the
  dials' pixels unprojected into car space: each dial is flat (residual
  under 3e-7 m), square to its needle's spin axis (within 0.05°), with the
  pivot on its plane (-0.04 to -0.23 mm).
- The needles' pixels against their dials: the cap is ~2 mm high, and the
  shaft rises from ~0.02 mm at its root (8-10 mm from the pivot) to
  ~0.3 mm at its tip (~26 mm). Following the shaft in, its root dips into
  the dial just before the cap, and where it's within hundredths of a
  millimeter of the dial the frame's needle jitter picks the winner.

Ruled out on the way: frame interpolation (it flickers at 30 fps without
it), our dial port (`--native_cockpit_dials=false` flickers the same), the
shaders (the needle and the dial's face part share one), and our 32-bit
depth (rounding these draws' depth to the 360's float24 or unorm24 in the
shader changed nothing: the gaps are hundreds of float32 steps, more than
24 bits round away).

The fix, `--lift_pod_needles` (on by default; `lift_pod_needles` in
`itc.toml`, "Fix gauge pod needle flicker" in the launcher's game options,
under "Game tweaks"): slots 4 to 6 drawn 0.3 mm
along A's z (toward the driver), after `--check_native_cockpit_dials`'
comparison, so the root clears the dial; the cap still covers the pivot.
Checked on one car only (the user saw the flicker gone): slots 4 to 6 may
hold other needles on other cars, and the direction of A's z there isn't
checked.

## TODO

The needles step at 30 Hz. Two ways to make them move smoothly:

- Blend the angles: blend the kept gauge values between the last two ticks
  in `InputsFor` and work the frame pose's angle out from them (see the
  comment in `cockpit_dials.cpp`). The turn would still be about the
  spindle, so it wouldn't cut across the dial.
- Rework the game logic to run at a higher tick rate.
