// The game's matrix, vector and quaternion math as plain C++
// (docs/functions/matrix-math.md: 4x4 matrices of 16-byte rows, used with
// row vectors; quaternions (x, y, z, w)). The matrices are in guest memory,
// shared with the recompiled code, so these work on guest memory, with the
// originals' loads and stores in their order where an output may be one of
// the inputs, and their arithmetic step for step so the results are the
// translated code's bit for bit:
// - the vector unit's work (vmsum4fp128's dot products, the inverse's
//   steps) as the translation does it, on SSE vectors with word 0 in the top
//   lane and flush-to-zero on (set and put back here; the adapters leave it
//   on afterwards, as the translated code does);
// - the scalar work as the translation's doubles: fmuls, fadds, fsubs and
//   fdivs rounded to single, fmadds, fmsubs and fnmsubs as std::fma rounded
//   to single, the operands in the PowerPC code's order; flush-to-zero off
//   (the adapters' job).
// Built with -ffp-model=strict and -ffp-contract=off (CMakeLists.txt).
// Adapters: src/hooks/matrix_math.cpp; Matrix::Multiply's and
// Matrix::Copy's in src/interpolation/blend_state.cpp, Vec4::Transform's in
// src/debug/frame_state_diff.cpp (they keep the interpolation's and the
// diagnostics' calls around the work).

#pragma once

#include "c_runtime/exit.h"

#include <cstdint>

namespace vector_library {
struct Vector;
struct Mat4;
}  // namespace vector_library

namespace matrix_math {

// Matrix::Multiply (sub_8209BD50): out = a * b, both read first (any
// alignment), out stored aligned (to its 16-byte boundary, as stvx). Multiply,
// Copy, Inverse, Vec4Transform, MultiplyUnaligned, MultiplyReversed and the
// Rotates read and store an operand in the command list's slots as host
// words (command_list.h), the rest in 360 order: a product or copy into a
// constants payload holds the same values the 360 order's bytes did. The
// others (quaternions, Set, SwapXZ...) are never handed slots.
void Multiply(uint32_t out, uint32_t a, uint32_t b);
// Multiply's work on bytes and words, for callers that found the matrices
// themselves (car_draw's block matrices): out = a * b with a and b as
// guest-order bytes (16 big-endian words each) or as words, the same dot
// products (flush-to-zero on); all of a and b read before out is written.
void MultiplyBytes(uint8_t* out, const uint8_t* a, const uint8_t* b);
void MultiplyWords(uint32_t* out, const uint32_t* a, const uint32_t* b);
// The guest-order bytes of [address, address + size) when Multiply reads
// and writes them in place (plain memory, a blob, a scene model's matrix),
// else nullptr (guest::LoadWords and StoreWords then). Never for the
// command list's slots (host order since 2026-12-14): a product stored
// there goes through MultiplyIntoList, chosen where the call is written.
uint8_t* MatrixBytes(uint32_t address, uint32_t size);
// Matrix::Copy (sub_820A0AC0): the 16 words, copied five times over as the
// original does (it only matters when the two overlap).
void Copy(uint32_t dst, uint32_t src);
// Matrix::Inverse (sub_820A9988): out = the inverse of in (read first, any
// alignment), out stored aligned.
void Inverse(uint32_t out, uint32_t in);
// Matrix::RotateX, RotateY and RotateZ (sub_820A65F0, sub_820A67F8,
// sub_820A2D30): out = in * the turn about that axis by the float at
// `angle`, its sine and cosine from the game's polynomials (not std::sin).
// The turn is built at `turn` (64 bytes of guest memory, 16-byte aligned:
// the original's stack, r1 - 80), then multiplied with Multiply and noted
// for interpolation (interpolation::BlendState_OnMultiply) with the return
// address of the original's call.
void RotateX(uint32_t out, uint32_t in, uint32_t angle, uint32_t turn);
void RotateY(uint32_t out, uint32_t in, uint32_t angle, uint32_t turn);
void RotateZ(uint32_t out, uint32_t in, uint32_t angle, uint32_t turn);
// sub_820A9BC8: an object's +560 = Inverse of its +208 (the name ours;
// whose object isn't known).
void ObjectInverse(uint32_t object);
// Vec4::Transform (sub_820AB560): out = v * m, all four components; m read
// first (any alignment), v and out aligned.
void Vec4Transform(uint32_t out, uint32_t m, uint32_t v);
// Vec3::SwapXZ (sub_820AB688): swaps the words at +0 and +8.
void Vec3SwapXZ(uint32_t v);
// sub_8209B038: the words at +12, +28, +44 and +60 = 1.0 (0x82000A30's).
void SetWsToOne(uint32_t m);

// Matrix::MultiplyUnaligned (sub_822B8F78): out = a * b, any word-aligned
// addresses, all read before out is written.
void MultiplyUnaligned(uint32_t out, uint32_t a, uint32_t b);
// Matrix::MultiplyReversed (sub_82293988): out = b * a (through
// Matrix::MultiplyTo, sub_82293598, merged: a tail call).
void MultiplyReversed(uint32_t out, uint32_t a, uint32_t b);
// Matrix::InverseRotate (sub_82293998): out = (v.x, v.y, v.z) times the
// transposed upper 3x3 of m, w 0.0 (Matrix::Transpose, sub_822936D8, and
// Matrix::TransposeUnaligned, sub_822B9158, merged: the transposed words
// held here instead of on the original's stack).
void InverseRotate(uint32_t out, uint32_t m, uint32_t v);
// Matrix::Set (sub_822935A0): the four rows copied with Vec4::Copy.
void Set(uint32_t out, uint32_t in);
// Matrix::SetIdentity (sub_822936E0): Set(out, 0x82953740).
void SetIdentity(uint32_t out);
// Matrix::FromQuaternion (sub_822936F0): the upper 3x3 of the quaternion's
// turn; the fourth row and column left as they were.
void FromQuaternion(uint32_t out, uint32_t q);
// Matrix::FromQuaternionAndRow (sub_822937D8): FromQuaternion, then the
// fourth row copied from 0x826382D0 (Vec4::Copy); the fourth column left.
void FromQuaternionAndRow(uint32_t out, uint32_t q);
// Quaternion::XAxis (sub_82293DF0): out = (1, 0, 0, 1) projected by the
// quaternion's turn (a matrix built at `scratch`, 64 bytes of guest memory:
// the original's stack, r1 - 96): the x axis turned.
void QuaternionXAxis(uint32_t out, uint32_t q, uint32_t scratch);
// Quaternion::LengthSquared (sub_82293CB0): x² + y² + z² + w².
float QuaternionLengthSquared(uint32_t q);
// Matrix::ProjectPoint (sub_82293600): (p, 1) * m divided by its w, out w
// 1.0; all read before out is written.
void ProjectPoint(uint32_t out, uint32_t m, uint32_t p);
// Quaternion::FromMatrix (sub_82293AD8): the quaternion of m's upper 3x3.
void QuaternionFromMatrix(uint32_t out, uint32_t m);
// Quaternion::Multiply (sub_82293D78): out = a b (Hamilton product).
void QuaternionMultiply(uint32_t out, uint32_t a, uint32_t b);
// Quaternion::FromAxisAngle (sub_82293E68): (0, 0, 0, 1) when the angle is
// 0.0; otherwise SinCos(angle × 0.5) (the sine and cosine stored at
// `scratch` and +4, the original's stack, r1 - 32) and out = (axis × s, c).
// Returns what the original leaves in f1: the angle, or the cosine's double.
double QuaternionFromAxisAngle(uint32_t out, uint32_t axis, double angle,
                               uint32_t scratch);
// Quaternion::NormalizeSelf (sub_82293F10): q / |q|.
void QuaternionNormalizeSelf(uint32_t q);
// SinCos (sub_820B0E10): sin and cos of the angle stored as floats at
// `sine` and `cosine` (the C runtime's, src/c_runtime/math.h); returns the
// cosine's double (the original leaves it in f1).
double SinCos(double angle, uint32_t sine, uint32_t cosine);

// The two static matrices (C runtime static set-ups, no direct callers:
// _cinit's initializer table, once at boot). sub_825D8F88
// ZeroMatrix::StaticInit: the float 0.0 (0x82000A34) at the 16 words of its
// frame's +160 to +220 (sp - 304 + ...), their addresses from +220 down to
// +160, the last nine at the frame's +84 to +148 as the original passes them,
// Matrix::FromFloats (camera_modes::MatrixFromFloats) into 0x8266D000, and
// its clean-up 0x825DACA0 registered with atexit (through `call` when the
// native one can't); returns atexit's r3. `sp` is the caller's r1.
// sub_825D9060 IdentityMatrix::StaticInit: the same with 1.0 (0x82000A30) at
// +160, +180, +200 and +220, into 0x8266D040, clean-up 0x825DAC98 (the
// two matrices: schema::MatrixMathGlobals' zero_matrix and identity_matrix).
int32_t ZeroMatrixStaticInit(uint32_t sp, const c_runtime::AtexitCall& call);
int32_t IdentityMatrixStaticInit(uint32_t sp, const c_runtime::AtexitCall& call);
// sub_825DACA0 and sub_825DAC98: their clean-ups, empty (a lone blr; never
// seen in play: the exit's).
void ZeroMatrixExit();
void IdentityMatrixExit();

// --- Host-order overloads (the host-order plan's wave A2) ---
//
// The functions above on host-order operands in host memory, in the vector
// library's host form (src/vehicle_accessors/vectors.h): vectors and
// quaternions as vector_library::Vector, matrices as vector_library::Mat4,
// passed by reference. An output may be the same object as an input: each
// shares its address version's steps (the same loads and stores in the same
// order, the same arithmetic), so the two give the same bits, and logs the
// same "native running" line. No interpolation note: a product or copy
// interpolation notes (BlendState_OnMultiply or OnCopy after it) keeps its
// operands at their addresses and calls the address versions, or calls the
// noted host overloads below.
// Multiply: out = a * b (MultiplyWords' product, as Multiply's).
void Multiply(vector_library::Mat4& out, const vector_library::Mat4& a,
              const vector_library::Mat4& b);
// Copy: dst = src (two host matrices are the same object or apart: a plain
// copy, what the original's five passes leave then).
void Copy(vector_library::Mat4& dst, const vector_library::Mat4& src);

// --- Noted host-order overloads (the host-order plan's wave D) ---
//
// The products and copies interpolation notes, on host-order matrices: the
// work as the host overloads above, then the note with the matrices' data
// (interpolation::BlendState_OnMultiply or OnCopy's NotedMatrix overloads,
// the data after the work) under the identities given: the 32-bit numbers
// the operands were noted under before (their 360 addresses: a heap or image
// address, a handle, a guest stack frame address), unchanged, so pairing
// comes out the same. Nothing is read or stored at an identity.
struct MultiplyIds {
  uint32_t out, a, b;
};
struct CopyIds {
  uint32_t dst, src;
};
struct RotateIds {
  uint32_t out, in, turn;
};
// out = a * b, noted with `caller` (the guest return address of the
// Matrix::Multiply call it replaces), as Multiply(uint32_t...) followed by
// BlendState_OnMultiply(out, a, b, caller).
void Multiply(vector_library::Mat4& out, const vector_library::Mat4& a,
              const vector_library::Mat4& b, const MultiplyIds& ids, uint32_t caller);
// Multiply(out, a, b) on the 360-order operands at those addresses, then
// noted with `caller` under `ids` (often out, a, b; as
// BlendState_OnMultiply(ids.out, ids.a, ids.b, caller) after it), the
// operands' bytes handed to interpolation as found for the product, so it
// doesn't look them up again (none found: noted by address). An id other
// than its operand's address: the bytes there hold the same values (a copy).
void Multiply(uint32_t out, uint32_t a, uint32_t b, const MultiplyIds& ids, uint32_t caller);
// Multiply for a product stored into the command list's slots (host order,
// command_list.h): a and b read from their 360-order memory, the product's
// bits Multiply's, stored at out's 16-byte boundary as host words. The noted
// form notes it as Multiply(out, a, b, ids, caller) does, the three
// matrices' values handed over (nothing read at an identity); the other
// returns them (host words), for a caller that notes it later itself.
struct ListWords {
  uint32_t a[16], b[16], product[16];
};
ListWords MultiplyIntoList(uint32_t out, uint32_t a, uint32_t b);
void MultiplyIntoList(uint32_t out, uint32_t a, uint32_t b, const MultiplyIds& ids,
                      uint32_t caller);
// dst = src, noted with `caller` (the Matrix::Copy call's return address), as
// Copy(uint32_t...) followed by BlendState_OnCopy(dst, src, caller). Not for
// the motion blur's copy (interpolation::BlendState_MotionBlurCopy).
void Copy(vector_library::Mat4& dst, const vector_library::Mat4& src, const CopyIds& ids,
          uint32_t caller);
// RotateX, RotateY and RotateZ on host order: out = in * the turn about the
// axis by `angle` (the float the address versions read at their `angle`),
// the turn built in `turn` (a host matrix the caller keeps, where the
// original's frame had it at r1 - 80), noted as the address versions note
// it (their call's return address) under ids.out, ids.in and ids.turn.
void RotateX(vector_library::Mat4& out, const vector_library::Mat4& in, float angle,
             vector_library::Mat4& turn, const RotateIds& ids);
void RotateY(vector_library::Mat4& out, const vector_library::Mat4& in, float angle,
             vector_library::Mat4& turn, const RotateIds& ids);
void RotateZ(vector_library::Mat4& out, const vector_library::Mat4& in, float angle,
             vector_library::Mat4& turn, const RotateIds& ids);
// MultiplyReversed: out = b * a.
void MultiplyReversed(vector_library::Mat4& out, const vector_library::Mat4& a,
                      const vector_library::Mat4& b);
void Vec4Transform(vector_library::Vector& out, const vector_library::Mat4& m,
                   const vector_library::Vector& v);
void Vec3SwapXZ(vector_library::Vector& v);
void InverseRotate(vector_library::Vector& out, const vector_library::Mat4& m,
                   const vector_library::Vector& v);
void Set(vector_library::Mat4& out, const vector_library::Mat4& in);
// SetIdentity: the image's identity matrix (0x82953740) copied in.
void SetIdentity(vector_library::Mat4& out);
void FromQuaternion(vector_library::Mat4& out, const vector_library::Vector& q);
// FromQuaternionAndRow: the fourth row from the image's 0x826382D0.
void FromQuaternionAndRow(vector_library::Mat4& out, const vector_library::Vector& q);
// QuaternionXAxis: the scratch matrix a host local.
void QuaternionXAxis(vector_library::Vector& out, const vector_library::Vector& q);
float QuaternionLengthSquared(const vector_library::Vector& q);
void ProjectPoint(vector_library::Vector& out, const vector_library::Mat4& m,
                  const vector_library::Vector& p);
void QuaternionFromMatrix(vector_library::Vector& out, const vector_library::Mat4& m);
void QuaternionMultiply(vector_library::Vector& out, const vector_library::Vector& a,
                        const vector_library::Vector& b);
// QuaternionFromAxisAngle: the sine and cosine held on the host (the
// original's stack words not written).
double QuaternionFromAxisAngle(vector_library::Vector& out,
                               const vector_library::Vector& axis, double angle);
void QuaternionNormalizeSelf(vector_library::Vector& q);
double SinCos(double angle, float& sine, float& cosine);

}  // namespace matrix_math
