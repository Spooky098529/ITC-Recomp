# Known functions: matrix math

The game's matrix, vector and quaternion math: two libraries of plain
math functions with no state of their own. The first, around
`8209B000`-`820AC000` beside the camera passes and the billboards, has
the 4x4 matrix copy, multiply and inverse, the turns about x, y and z,
and a vector transformed by a matrix; the cameras, the cars' drawing,
the cockpit dials, the race overlays, the UI movies and the graphics
library call it (the first three are wrapped for frame interpolation:
see "Interpolation" in `../frame-interpolation.md` and the rows). The
second is the 4x4 matrix and quaternion half of the physics' vector
library (`82293598`-`82293F10`, with the two functions it reaches at
`822B8F78` and `822B9158` and the sine and cosine pair `820B0E10`); its
3D vector half and three matrix functions (`Matrix::SetTranslation`
`sub_82293818`, `Matrix::Rotate` `sub_82293880`,
`Matrix::TransformPoint` `sub_822938F0`) are in
[`vehicle-accessors.md`](vehicle-accessors.md) (shared, already
native behind `--native_vector_library`), as is `sqrtf`
(`sub_82293590`) and `Vec4::Copy` (`sub_822940E0`). `sin` and `cos`
(`sub_825A88A0`, `sub_825A8978`) are in [`c-runtime.md`](c-runtime.md).
Matrices are 4x4 floats, row-major, used with row vectors (v * M: the
fourth row is the translation); quaternions are (x, y, z, w).
Constants: the float at `0x82000A30` is 1.0 and `0x82000A34` probably
0.0, `0x82001BE4` probably 0.5; probably the identity at `0x82953740`
(`../known-data.md`; none of these read from guest memory here). Mapped by the B7 loop (`../loops/b7-loop.md`),
2026-10-22, from the generated code only (no runs): call counts aren't
known. Plain C++ already doing some of this: `Multiply` and `RotationZ`
in `src/hooks/cockpit_dials.cpp` (`RotationZ` with `std::cos` and
`std::sin`, not the game's polynomial) and `interpolation::Multiply`
and `Inverse` in `src/interpolation/transform.h`. Native versions of
the vector-unit functions (`vmsum4fp128`, `vrefp`) must give the
translation's results (the dot products as `dpps` does them, as
`cockpit_dials.cpp`'s `Multiply` does): check them with a harness.
Made native by the B7 loop (2026-10-22): `src/matrix_math/matrix_math.cpp`
behind `--native_matrix_math` (on by default; adapters in
`src/hooks/matrix_math.cpp`, and for the three wrapped functions their
wrappers, which keep the interpolation's and diagnostics' calls around the
work), checked by `--run_harnesses=matrix_math`. The vector unit's work
is the translation's own SSE steps (word 0 in the top lane, flush-to-zero
on, left on afterwards as the translated code does), the scalar work its
doubles step for step (built with `-ffp-model=strict -ffp-contract=off`);
`cockpit_dials.cpp`'s `Multiply` isn't reused (it skips flush-to-zero). The functions that build a matrix or keep values on their stack
(the turns, `Quaternion::XAxis`, `Quaternion::FromAxisAngle`) still build
them where the originals do, at the original's stack offsets below r1
(the adapters pass the address), and the turns' multiplies are noted for
interpolation with `interpolation::BlendState_OnMultiply` (the multiply's
wrapper isn't in the way of a native call).
Every case of numbers, and of one NaN among finite numbers, matches; where
two NaNs meet (or a NaN made from infinities meets one), which comes out
depends on the operand order the compiler chose (LLVM treats `dpps`,
`mulss` and `addss` as commutable), and the translated code, built without
`-ffp-model=strict`, may flip a NaN's sign: those cases are the harness's
"NaNs anywhere (expected to differ)" groups. Left out: the camera code beside the first library (`sub_820A3978`
`CameraPass::Update` and the viewports at `820AA2D0`-`820AB558`, now
in `cameras.md`) and the other functions in that range (files,
saves, billboards, the graphics library's objects): not math.

Two static matrices (the B7 loop's mapping agent, 2026-11-13, from a
lead): C runtime static set-ups at the end of XACT's range (`_cinit`'s
initializer table, `c-runtime.md`; no direct callers, once at boot)
build a 4x4 matrix of zeros at `0x8266D000` (`sub_825D8F88`) and the
identity right after it at `0x8266D040` (`sub_825D9060`), each through
`Matrix::FromFloats` (`sub_82090000`, its row in `camera-modes.md`)
from 16 floats on its stack, and register an empty clean-up with
`atexit` (`sub_825A7068`, `c-runtime.md`). Probably the constants of
a math library linked into the game (D3DX's or XNA math's), not
XACT's. No reader of either address was found by a search of the
generated code for their `lis`/`addi` forms (`0x82670000` − 12288 and
− 12224); one built from another base wasn't looked for. Made native on 2026-11-13 by the B7 loop (`--native_matrix_math` with native atexit, harness `matrix_math`), with their empty clean-ups.

Status:

- **Native**: plain C++ in `itc_recomp/src/` that doesn't use the
  PowerPC context (`ctx`): normal arguments and host structs (it may
  still read and write guest memory through `src/guest.h` while
  recompiled code shares the data). The game reaches it without `ctx`,
  from native or overridden callers, and the recompiled original is no
  longer called (except behind a fallback flag or to check against it).
  No `REX_FUNC` override of it exists, not even an adapter kept only for
  a harness (that's Overridden until the adapter goes).
  The end state for every function.
- **Overridden**: an `extern "C" REX_FUNC(sub_XXXXXXXX)` override in
  `itc_recomp/src/` (or a macro defining one) does the work instead of
  the original: a thin adapter in front of native code, or a body that
  still uses `ctx` (calling guest code, reading registers). It may call
  the original when its flag is off, or to check itself against it.
- **Wrapped**: an override that does something of its own (skipping
  render-only passes, logging, timing) and still calls the original
  (`__imp__sub_XXXXXXXX`) for the work.
- **Dropped**: its work isn't needed on PC (hardware set-up, kernel calls
  the SDK already stubbed), so it no longer runs: an override in
  `itc_recomp/src/` replaces it with nothing (or a fixed return value), or
  its callers, made native, leave the call out (no override then; the row
  says which caller). Logs, a harness or the renderer's frame dumps have
  shown that nothing reads what it did. The original is no longer called,
  except behind a fallback flag while the drop is being checked. A
  function the game never calls in the first place isn't Dropped: its
  status stays blank and its row says it's never called.
- **Merged**: its work is done inside a native caller's plain C++ (a
  few lines only that caller needs), so it has no function or override of
  its own in `itc_recomp/src/`. The row names the caller(s) and the
  harness that covers the work. The original is no longer called, except
  behind the caller's fallback flag.
- **Patched**: the generated code was edited in place (search for
  `PATCH:`).
- **Lifted**: translated from `generated/` by `itc_recomp/tools/lift.py`
  into plain C++ in `itc_recomp/src/lifted/` (the lift sweep,
  `docs/loops/lift-sweep.md`): typed parameters, registers as locals,
  calls direct or through the dispatch table. While the SDK or code not
  native yet still reaches it, its entry for them is an override in
  `src/lifted/` (deleted when nothing reaches it that way).
- **Host**: E5 (`docs/e5-native.md`, steps 3 to 5): our C++ whose objects
  are host structs (host byte order, host pointers, made with `new` or
  kept in containers), read and written as C++ members instead of by
  offset in guest memory. A Native or Lifted function becomes Host when
  its area's objects move to the host.

A function usually moves from recompiled or Wrapped to Overridden to
Native as the `ctx` edge moves up through its callers, or straight to
Dropped when its work isn't needed.
`itc_recomp/tools/check_function_statuses.py` checks this column, in
every file of the tables, against `src/` (an override marked Native, a
status with no override, an override with no row, a row in two files);
run it after changing either, on any branch.

| Address | Name | Status | Notes |
|---|---|---|---|
| `sub_8209BD50` | `Matrix::Multiply` | Overridden | out (r3) = a (r4) * b (r5), 4x4. Interpolation notes every multiply into a camera (see "Interpolation" in `../frame-interpolation.md`). Both inputs are copied to the stack first (8 bytes at a time, any alignment), so out may be a or b; each element a row of a dotted with a column of b (`vmsum4fp128`), out stored aligned (`stvx`). Leaf. 59 callers (45 seen): the cameras (`CameraPass::Update`, `Projector::Build`, `sub_820C5DE8`), the cars' and scene models' drawing (`820D0000`-`820F6000`), the cockpit dials, the billboards (`sub_8209C1A0`, `sprites.md`), the sprite recorders (`sub_82128750`, `sub_821281A8`), the per-object recorder `sub_825953D0`, `UiMovie::ApplyTransform` (`ui-movies.md`), the turns below. Native in `src/matrix_math/matrix_math.cpp` (`matrix_math::Multiply`, `--native_matrix_math`; harness `matrix_math`): the interpolation's wrapper (`src/interpolation/blend_state.cpp`) is its adapter, doing the work natively (or calling the original with the flag off), then `interpolation::GetDrawState().OnMultiply(base, out, a, b, caller)` as before with `caller` the call's guest return address (`0x82595438`, the per-object recorder's, is told apart by it; only main-thread calls are noted): native callers calling `matrix_math::Multiply` directly will have to make that call themselves, with the return address of the call they replace. The translated code leaves flush-to-zero on (the adapter does too). Where two NaNs meet in one product, which comes out depends on the operand order the compiler gave `dpps` (commutable to LLVM), in the translated code as in ours: harness group "NaNs anywhere (expected to differ)"; numbers, and one NaN among finite numbers, match. `src/hooks/cockpit_dials.cpp` calls `__imp__sub_8209BD50` on purpose (not noted) and has a plain C++ `Multiply` with the same results (`_mm_dp_ps`). Moved from `functions.md`. |
| `sub_820A0AC0` | `Matrix::Copy` | Overridden | r3 = destination, r4 = source, 4x4. Interpolation follows copies of cameras and products. Copies the 16 floats one at a time as floats (`lfs`/`stfs`, any alignment), five times over: twice a word at a time, once 8 bytes at a time (`ld`/`std`), twice a word at a time again (the same result unless the two overlap; `matrix_math::Copy` does the same). Leaf. 52 callers (38 seen): the cameras, the cars' drawing, `MotionBlur::Record` (`sub_821363F0`, `post-effects.md`), the UI movies' draw contexts (`sub_8259D9F8`, `ui-movies.md`) and others. Native in `src/matrix_math/matrix_math.cpp` (`matrix_math::Copy`, `--native_matrix_math`; harness `matrix_math`): the interpolation's wrapper (`src/interpolation/blend_state.cpp`) is its adapter: for the copy returning to `0x8213653C` (the motion blur's previous view-projection, r29 the view) the source noted is `interpolation::BlendState_MotionBlurNotedSource(base, r29, src)` (and logged with `--log_motion_blur_velocity`; `MotionBlur::Record`'s plain C++ does the same through `interpolation::BlendState_MotionBlurCopy`, `post-effects.md`); the copy natively (or the original with the flag off), then `interpolation::GetDrawState().OnCopy(base, dst, noted_src, caller)` (main thread only). Native callers calling `matrix_math::Copy` directly will have to make both calls, with the replaced call's return address as `caller`. Moved from `functions.md`. |
| `sub_820A2D30` | `Matrix::RotateZ` | Overridden | r3 = out, r4 = in, r5 = &angle: out = in * RotZ, rows `(c, s, 0, 0)`, `(-s, c, 0, 0)`, sine and cosine from a polynomial. The angle is first brought into [-π, π] (adds π with its sign, times the float at `0x82001FA4`, probably 1/(2π), truncated, that many times the float at `0x82001FA8`, probably 2π, taken off; π built from its bits), then sine and cosine from polynomials in (1, x, x², x³) with coefficients at `0x820009C0`-`0x82000A1F` (`vmsum4fp128`); the turn is built on the stack and multiplied with `Matrix::Multiply` (`sub_8209BD50`, so it's noted as any multiply). 17 callers (10 seen): `CameraPass::Update`, `Car::TickUpdate` (`sub_8215C780`), `UiMovie::ApplyTransform` (`ui-movies.md`), the cockpit dials (native in `src/hooks/cockpit_dials.cpp`, which builds the turn with `std::cos` and `std::sin` instead) and others. Moved from `functions.md`. Native in `src/matrix_math/matrix_math.cpp` (`matrix_math::RotateZ`, `--native_matrix_math`; adapter `src/hooks/matrix_math.cpp`; harness `matrix_math`): one template (`Rotate`) for the three turns, the translated code's steps (the scalar reduction as its doubles, `fctiwz` as the translation's: NaN gives INT_MIN, INT_MAX and above INT_MAX; the polynomials' powers and `vmsum4fp128`s on SSE vectors, flush-to-zero on), the coefficients and constants read from guest memory. The turn is still built where the original builds it (r1 - 80, its stack) and multiplied with `matrix_math::Multiply`, then noted with `interpolation::BlendState_OnMultiply` with the original call's return address (`0x820A2F28`), as `Matrix::Multiply`'s wrapper would. With the angle a NaN, or far beyond 2π (its polynomials overflow to inf - inf), the turn holds NaNs of both signs (`fneg` of the sine) that meet in the multiply: harness group "NaNs anywhere (expected to differ)"; the "one NaN" group keeps the angle within 1024. |
| `sub_820A65F0` | `Matrix::RotateX` | Overridden | As `Matrix::RotateZ` (`sub_820A2D30`, the same code and constants) about x: out = in * RotX, rows `(1, 0, 0, 0)`, `(0, c, s, 0)`, `(0, -s, c, 0)`, `(0, 0, 0, 1)`. Calls `sub_8209BD50`. 19 callers (10 seen): the cars' drawing (`820E0998`-`820EF660`), `Car::TickUpdate`, `sub_82150590`, `sub_8217CAB8`, `sub_82228588`, `sub_82593568`, `sub_82599C58`. Native: `matrix_math::RotateX` (as `Matrix::RotateZ`, the turn's rows from other `vpermwi128` immediates; noted with return address `0x820A67E8`; `--native_matrix_math`, adapter `src/hooks/matrix_math.cpp`, harness `matrix_math`, the same "(expected to differ)" group). |
| `sub_820A67F8` | `Matrix::RotateY` | Overridden | As `Matrix::RotateZ` about y: out = in * RotY, rows `(c, 0, -s, 0)`, `(0, 1, 0, 0)`, `(s, 0, c, 0)`, `(0, 0, 0, 1)`. Calls `sub_8209BD50`. 34 callers (21 seen): the cars' and scene models' drawing (`820D02D0`-`820F5740`), `Car::TickUpdate`, `sub_82148058`, `sub_82150590`, `sub_82153A50`, `sub_8217CAB8`, `sub_82228588`, `sub_82593568`, `sub_82599C58` and others. Native: `matrix_math::RotateY` (as `Matrix::RotateZ`; noted with return address `0x820A69F0`; `--native_matrix_math`, adapter `src/hooks/matrix_math.cpp`, harness `matrix_math`, the same "(expected to differ)" group). |
| `sub_820A9988` | `Matrix::Inverse` | Overridden | r3 = out (stored aligned), r4 = in (copied to the stack first, any alignment): the general 4x4 inverse by cofactors (vector unit), each divided by the determinant: its reciprocal from `vrefp` refined by two Newton steps, the estimate kept when the refined one is NaN. No check for a singular matrix. Leaf. 10 callers (8 seen): `sub_820D02D0`, `sub_820D1D70`, `sub_820D1EB8`, `sub_82136FA8`, `sub_8217CAB8`, `sub_82228588`, `TextureProjection::Fit` (`sub_82598768`), `sub_820A9BC8`. Native in `src/matrix_math/matrix_math.cpp` (`matrix_math::Inverse`, `--native_matrix_math`; adapter `src/hooks/matrix_math.cpp`, harness `matrix_math`): the translated code's vector steps one by one on SSE vectors (D3DX's inverse; `vrefp` is an exact 1 / x there, `vmaddfp` and `vnmsubfp` a multiply then an add, not fused), flush-to-zero on. `vupkd3d128` of zeros gives (3.0, 3.0, 0.0, 1.0), and its 1.0 (word 3) is splatted for the Newton steps. Two NaNs meeting: "(expected to differ)" as `Matrix::Multiply`. |
| `sub_820A9BC8` | `ObjectInverse` | Overridden | r3 = an object: its +560 = `Matrix::Inverse` of its +208 (tail call). No direct callers: slot 5 of the AppCamera's camera (vtable 0x820027B0), called by `sub_820A8508` every tick; runs in attract races. Native: `matrix_math::ObjectInverse` (the name ours; `--native_matrix_math`, adapter `src/hooks/matrix_math.cpp`, kept as it's reached through a pointer; r3 and r4 come back as the tail call's arguments, +560 and +208; harness `matrix_math`). |
| `sub_820AB560` | `Vec4::Transform` | Overridden | Native in `src/matrix_math/matrix_math.cpp` (`matrix_math::Vec4Transform`, `--native_matrix_math`; harness `matrix_math`); its adapter is the diagnostics' wrapper in `src/debug/frame_state_diff.cpp` (written out there instead of `ITC_FRAME_STATE_WRAP`), which still names which draw step part advances per-frame state (`--find_per_frame_state`) and skips it with `--debug_hide`. What it does: r3 = out (stored aligned), r4 = a 4x4 matrix (copied to the stack first, any alignment), r5 = a 16-byte vector (aligned): out = v * M, all four components (w included as given; each a dot product of v with a column, `vmsum4fp128`). Leaf. 39 callers (27 seen): the scene models' and cars' drawing (`sub_820C5DE8`, `sub_820C9170`, `820D1EB8`-`820DAC68`, `sub_820F34C8`), the race overlays (`CarOverlays::UpdateModelSprites` `sub_82123E48`, `UpdateSparks` `sub_82124728`, `UpdateLightSprites` `sub_821251C0`, `UpdateParticlesB` `sub_821252D0`, `UpdateParticlesC` `sub_82125798`: six groups in [`race-overlays.md`](race-overlays.md) wait on it, by `b7_groups.py`), the UI movies (`UiMovie::DrawPicture` `sub_8259ED40` and `DrawPrimitive` `sub_8259F348` in `ui-movies.md`, `UiMovie::DrawTexts` `sub_8211CD90` and `sub_8211BEE8` in `ui-movies-game.md`), `sub_82136FA8`, `sub_82152E78`-`sub_82155E58`, `sub_8217BE98`. The adapter keeps the wrap's calls around the work (skipped when `debug::IsHidden(0x820AB560)`, `debug::FrameStateDiff_Before` and `_After(base, "draw step part", 0x820AB560)`); flush-to-zero left on, as by the translated code. Moved from `functions.md`. |
| `sub_820AB688` | `Vec3::SwapXZ` | Overridden | r3 = a vector: swaps its floats at +0 and +8. Leaf. 2 callers (1 seen): `sub_82155800` (`sub_820AC248` never ran). Native: `matrix_math::Vec3SwapXZ` (`--native_matrix_math`, adapter `src/hooks/matrix_math.cpp`, harness `matrix_math`). |
| `sub_8209B038` |  | Overridden | r3: the floats at +12, +28, +44 and +60 = 1.0 (`0x82000A30`): the w of four 16-byte vectors (or a matrix's fourth column). Leaf. No direct callers: reached through a pointer, `Minimap::Draw`'s (`minimap.md`; the only code forming its address), which passes it to the vector constructor iterator as its marker pools' element constructor. Native: `matrix_math::SetWsToOne` (the name ours; `--native_matrix_math`, adapter `src/hooks/matrix_math.cpp`, harness `matrix_math`). |
| `sub_82293598` | `Matrix::MultiplyTo` | Merged | Tail-calls `sub_822B8F78` (r3 = out, r4 = a, r5 = b: out = a * b). From `sub_82293988` only. Merged: `matrix_math::MultiplyReversed` calls `matrix_math::MultiplyUnaligned` directly (harness `matrix_math`: "Matrix::MultiplyTo (sub_82293598)" against it, and `Matrix::MultiplyReversed`'s cases). |
| `sub_822B8F78` | `Matrix::MultiplyUnaligned` | Native | r3 = out, r4 = a, r5 = b, any alignment (loaded with `lvsl`/`vperm`, stored a word at a time with `stvewx`): out = a * b, each element a row of a dotted with a column of b (`vmsum4fp128`, as `Matrix::Multiply`); returns r3. Both inputs are read before out is written. Saves and restores registers with `sub_825A6E88`. From `sub_82293598` only. Not wrapped: interpolation doesn't see these multiplies. Native: `matrix_math::MultiplyUnaligned` (`src/matrix_math/matrix_math.cpp`, no adapter), from `matrix_math::MultiplyReversed`, whose flag (`--native_matrix_math`) switches it; harness `matrix_math` (two NaNs meeting: "(expected to differ)" as `Matrix::Multiply`). |
| `sub_82293988` | `Matrix::MultiplyReversed` | Overridden | r3 = out, r4, r5: out = r5 * r4 (swaps them for `sub_82293598`). From `sub_820B6F38` (the car physics, a lead in `../loops/leads.md`). Native: `matrix_math::MultiplyReversed` (`--native_matrix_math`, adapter `src/hooks/matrix_math.cpp`, r3 left as out; harness `matrix_math`). |
| `sub_822935A0` | `Matrix::Set` | Native | r3 = out, r4 = a 4x4 matrix: copies its four rows with `Vec4::Copy` (`sub_822940E0`, as floats). From `sub_822936E0` only. Returns r3 = out + 48 (the last copy's destination). Native: `matrix_math::Set` (no adapter), from `matrix_math::SetIdentity`, whose flag switches it; copies with `vector_library::Vec4Copy` (`vehicle-accessors.md`). Harness `matrix_math`. |
| `sub_822936E0` | `Matrix::SetIdentity` | Overridden | r3 = out: `sub_822935A0(r3, 0x82953740)`, probably the identity (its name from what its callers do with it; not read from guest memory, `../known-data.md`). 7 callers (7 seen): the car physics (`sub_820AFE90`, `sub_820B0EE8`, `sub_820B6F38`, `sub_820B77D0`, `sub_820BB580`), `sub_82293DF0`, `sub_825DA050`. Native: `matrix_math::SetIdentity` (`--native_matrix_math`, adapter `src/hooks/matrix_math.cpp`, r3 = out + 48 as the original; harness `matrix_math`). |
| `sub_822936D8` | `Matrix::Transpose` | Merged | Tail-calls `sub_822B9158` (r3 = out, r4 = in). From `sub_82293998` only. Merged into `matrix_math::InverseRotate` (`sub_82293998`), which reads the transposed words straight from the matrix instead of copying them to its stack (harness `matrix_math`: `Matrix::InverseRotate`'s cases). |
| `sub_822B9158` | `Matrix::TransposeUnaligned` | Merged | r3 = out, r4 = in, any alignment (`lvsl`/`vperm` in, `stvewx` out): out = the transpose of in (read before out is written); returns r3. Saves and restores registers with `sub_825A6E84`. From `sub_822936D8` only. Merged into `matrix_math::InverseRotate` (`sub_82293998`), as `sub_822936D8` (harness `matrix_math`: `Matrix::InverseRotate`'s cases). |
| `sub_82293600` | `Matrix::ProjectPoint` | Native | r3 = out, r4 = a 4x4 matrix, r5 = a point (x, y, z): (x × row 0 + y × row 1 + z × row 2 + row 3) divided by its w (one division, 1.0 / w, then three products), out w 1.0. out may be r5 (read first). Saves f26-f31 with `sub_825A7910`/`sub_825A795C`. From `sub_82293DF0` only. f1 is left as m's +40 (a scratch register; not compared). Native: `matrix_math::ProjectPoint` (no adapter), from `matrix_math::QuaternionXAxis` (`Quaternion::XAxis`), whose flag (`--native_matrix_math`) now switches it; harness `matrix_math`, two NaNs meeting "(expected to differ)". |
| `sub_82293998` | `Matrix::InverseRotate` | Native | r3 = out, r4 = a 4x4 matrix, r5 = a vector: the matrix transposed on the stack (`sub_822936D8`), then out = (x, y, z) × its upper 3x3 (so out.x = row 0 · v and so on: the inverse turn for a pure rotation), out w 0.0 (`0x82000A34`; stored after v.y and v.z are read and before v.x is). 3 callers (3 seen): the car physics (`sub_820B2CC0`, `sub_820B4420`, `sub_820B7500`). Native: `matrix_math::InverseRotate` (`--native_matrix_math`, adapter `src/hooks/matrix_math.cpp`, r3 = out; the transpose merged in; harness `matrix_math`). Its adapter removed (B7 loop, 2026-10-26): its callers in play, Vehicle::ProbeGround, are native and call its plain C++ directly (`--native_matrix_math` now switches only them). |
| `sub_822936F0` | `Matrix::FromQuaternion` | Overridden | r3 = out, r4 = a quaternion (x, y, z, w): s = the float at `0x820021E8` (probably 2.0) / `Quaternion::LengthSquared` (`sub_82293CB0`), then the upper 3x3: `(1 - s(y² + z²), s(xy + wz), s(xz - wy))`, `(s(xy - wz), 1 - s(x² + z²), s(yz + wx))`, `(s(xz + wy), s(yz - wx), 1 - s(x² + y²))` (D3D's rotation from a quaternion). Writes +0-+8, +16-+24, +32-+40 only: the fourth column and row are left as they were. 2 callers (2 seen): `sub_820B6F38` (the car physics), `sub_822937D8`. Returns r3 = the quaternion (left by the call to `sub_82293CB0`). Native: `matrix_math::FromQuaternion` (`--native_matrix_math`, adapter `src/hooks/matrix_math.cpp`, which sets that r3; harness `matrix_math`). |
| `sub_822937D8` | `Matrix::FromQuaternionAndRow` | Native | r3 = out, r4 = a quaternion: `sub_822936F0`, then the fourth row (+48) copied from `0x826382D0` (`Vec4::Copy`; probably (0, 0, 0, 1)). The fourth column is left as it was (its caller starts from the identity). From `sub_82293DF0` only. Native: `matrix_math::FromQuaternionAndRow` (`src/matrix_math/matrix_math.cpp`, no adapter), from `matrix_math::QuaternionXAxis`, whose flag (`--native_matrix_math`) switches it; harness `matrix_math` (r3 comes back as out + 48, `Vec4::Copy`'s destination). |
| `sub_82293AD8` | `Quaternion::FromMatrix` | Overridden | r3 = out, r4 = a 4x4 matrix (its 3x3): when the trace (+0 + +20 + +40) is above 0.0: s = `sqrtf`(trace + 1.0), w = s × 0.5 (`0x82001BE4`), and with t = 0.5 / s: x = (m12 - m21) t, y = (m20 - m02) t, z = (m01 - m10) t. Otherwise the largest diagonal element i (j, k the next two, from a table {1, 2, 0} on the stack): s = `sqrtf`(m_ii - (m_jj + m_kk) + 1.0), q_i = s × 0.5, t = 0.5 / s (left 0.0 when s is 0.0), w = (m_jk - m_kj) t, q_j = (m_ij + m_ji) t, q_k = (m_ik + m_ki) t. Calls `sqrtf` (`sub_82293590`); saves registers with `sub_825A6E7C`. 2 callers (2 seen): `sub_820AFE90`, `sub_820C3608` (the car physics and its set-up). The table on the stack becomes q's x, y, z (q_i written over its entry once j and k are read), copied to out last; with s a NaN, t = 0.5 / s. Native: `matrix_math::QuaternionFromMatrix` (`--native_matrix_math`, adapter `src/hooks/matrix_math.cpp`, `sqrtf` through `vector_library::Sqrtf`; harness `matrix_math`, NaNs anywhere "(expected to differ)": the translated code's NaN signs and payloads as its compiler left them). |
| `sub_82293CB0` | `Quaternion::LengthSquared` | Native | r3 = a quaternion: x² + y² + z² + w² in f1. Leaf. From `sub_822936F0` only. Native: `matrix_math::QuaternionLengthSquared` (no adapter), from `matrix_math::FromQuaternion`, whose flag switches it. Harness `matrix_math`. |
| `sub_82293D78` | `Quaternion::Multiply` | Overridden | r3 = out, r4 = a, r5 = b: the Hamilton product a b (x = aw bx + ax bw + ay bz - az by, ..., w = aw bw - ax bx - ay by - az bz; `fmadds`/`fnmsubs` in that order). All inputs read before out is written. Leaf. From `sub_820B7658` (the car physics) only. Native: `matrix_math::QuaternionMultiply` (`--native_matrix_math`, adapter `src/hooks/matrix_math.cpp`; harness `matrix_math`). |
| `sub_82293DF0` | `Quaternion::XAxis` | Overridden | r3 = out, r4 = a quaternion: out = (1, 0, 0, 1), a matrix on the stack set to the identity (`sub_822936E0`) and to the quaternion's turn (`sub_822937D8`), then out = `Matrix::ProjectPoint`(that matrix, out): the x axis turned by the quaternion. 2 callers (2 seen): `sub_820C23E8`, `sub_82166658`. Native: `matrix_math::QuaternionXAxis` (`--native_matrix_math`, adapter `src/hooks/matrix_math.cpp`; the matrix still built where the original builds it, its stack at r1 - 96, with `matrix_math::SetIdentity`, `FromQuaternionAndRow` and `ProjectPoint` called directly; r3 left as out; harness `matrix_math`). Runs in attract races. |
| `sub_82293E68` | `Quaternion::FromAxisAngle` | Native | r3 = out, r4 = an axis, f1 = an angle: (0, 0, 0, 1) when the angle is exactly 0.0; otherwise `SinCos`(angle × 0.5) (`sub_820B0E10`, the float at `0x82001BE4`) and out = (axis.x s, axis.y s, axis.z s, c). The axis isn't normalized here. 4 callers (4 seen): the car physics (`sub_820AF1C0`, `sub_820B0EE8`, `sub_820B1B00`, `sub_820B7658`). f1 comes back as the angle (0.0 branch) or the cosine's double (left by `SinCos`). Native: `matrix_math::QuaternionFromAxisAngle` (`--native_matrix_math`, adapter `src/hooks/matrix_math.cpp`, which sets f1; calls `matrix_math::SinCos` directly with the sine and cosine where the original keeps them, its stack at r1 - 32; harness `matrix_math`, f1 compared). Runs in attract races. Its adapter removed (B7 loop, 2026-10-26): its callers in play, CarData::Derive, are native and call its plain C++ directly (`--native_matrix_math` now switches only them). |
| `sub_82293F10` | `Quaternion::NormalizeSelf` | Overridden | r3 = a quaternion: all four floats × 1.0 / `fsqrts`(x² + y² + z² + w²) (no check for 0.0). Leaf. From `sub_820B71E8` (the car physics) only. Native: `matrix_math::QuaternionNormalizeSelf` (`--native_matrix_math`, adapter `src/hooks/matrix_math.cpp`; harness `matrix_math`). |
| `sub_820B0E10` | `SinCos` | Overridden | f1 = an angle, r4 = &sine, r5 = &cosine: `sin` (`sub_825A88A0`) and `cos` (`sub_825A8978`, both in `c-runtime.md`) of it, each rounded to a float. 2 callers (2 seen): `sub_820B1B00` (the car physics), `sub_82293E68`. In the car physics' address range, but math. f1 comes back as the cosine's double. Native: `matrix_math::SinCos` (`--native_matrix_math`, adapter `src/hooks/matrix_math.cpp`), calling `c_runtime::Sin` and `Cos` directly; harness `matrix_math`. |
| `sub_825D8F88` | `ZeroMatrix::StaticInit` (probably) | Overridden | No arguments, no direct callers: a C runtime static set-up (`_cinit`'s initializer table), once at boot. A 304-byte frame (`__savegprlr_23`): the float at `0x82000A34` (0.0) stored to its 16 words at +160 to +220, their addresses passed in r4 to r10 and at +84 to +148 (every 8 bytes), then `Matrix::FromFloats(0x8266D000, ...)` (`sub_82090000`, `camera-modes.md`), then `atexit(0x825DACA0)` (`sub_825A7068`, `c-runtime.md`); r3 = atexit's. Seen in play. Read in full (the B7 loop's mapping agent, 2026-11-13, from a lead). Ours (B7 loop, 2026-11-13): `matrix_math::ZeroMatrixStaticInit` (`src/matrix_math/matrix_math.cpp`), adapter in `src/hooks/matrix_math.cpp` (`--native_matrix_math` with native atexit; kept: `_cinit`'s table calls it): the frame's 16 floats and the 9 pointers past r10 written as the original's (saved registers aren't), `Matrix::FromFloats`' plain C++ (`camera_modes::MatrixFromFloats`), `atexit` through `c_runtime::AtexitFrom`. Harness `matrix_math` (8 cases, 0 differ: the matrices as they are or random, the frame's locals, r3 and the exit table's added words compared). Ran at boot (`itc_5260`). |
| `sub_825D9060` | `IdentityMatrix::StaticInit` (probably) | Overridden | The same for the identity at `0x8266D040`: the float at `0x82000A30` (1.0) at +160, +180, +200 and +220 (the diagonal), `0x82000A34` (0.0) elsewhere, then `Matrix::FromFloats(0x8266D040, ...)` and `atexit(0x825DAC98)`. Seen in play. Read in full (the B7 loop's mapping agent, 2026-11-13). Ours (B7 loop, 2026-11-13): `matrix_math::IdentityMatrixStaticInit`, as `sub_825D8F88`'s (the same files and flag). Harness `matrix_math` (8 cases, 0 differ: the matrices as they are or random, the frame's locals, r3 and the exit table's added words compared). Ran at boot (`itc_5260`). |
| `sub_825DACA0` | | Overridden | `ZeroMatrix::StaticInit`'s clean-up (registered with `atexit`): returns (a lone `blr`). Not seen in play (the exit's, never reached in play). Read in full. Ported though not seen (the user's call, 2026-11-12): `matrix_math::ZeroMatrixExit` (empty), adapter in `src/hooks/matrix_math.cpp` (`--native_matrix_math`; kept: reached through atexit's table). Harness `matrix_math` (4 cases, 0 differ). |
| `sub_825DAC98` | | Overridden | `IdentityMatrix::StaticInit`'s clean-up: the same empty function. Not seen in play. Read in full. Ported though not seen (the user's call, 2026-11-12): `matrix_math::IdentityMatrixExit` (empty), as `sub_825DACA0`. Harness `matrix_math` (4 cases, 0 differ). |
