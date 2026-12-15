#include "matrix_math/matrix_math.h"
#include "base/fmadds.h"

#include "guest.h"

#include "base/log.h"
#include "c_runtime/math.h"
#include "command_list/command_list.h"
#include "camera_modes/camera_modes.h"
#include "interpolation/blend_state.h"
#include "schema/matrix_math.h"
#include "schema/scene_models.h"
#include "schema/vehicle_accessors.h"
#include "vehicle_accessors/vectors.h"

#include "base/float_mode.h"
#include <simde/x86/avx.h>
#include <simde/x86/sse4.1.h>

#include <bit>
#include <cmath>

namespace matrix_math {

namespace {

using Fpscr = ::base::FloatMode;
using schema::Matrix;
using schema::MatrixMathFloat;
// The globals, with the image's .rdata floats (0x82000600 to 0x82077400,
// which nothing writes) as constants with the same bits (the host-order
// plan's last pass): no load from the image. The identity (0x82953740, set
// by its static set-up) and the fourth row (0x826382D0) are .data: read by
// address.
struct G : schema::MatrixMathGlobals {
  static constexpr uint32_t one_bits() { return 0x3F800000u; }   // [0x82000A30] 1.0
  static constexpr uint32_t zero_bits() { return 0x00000000u; }  // [0x82000A34] 0.0
  static constexpr float one() { return std::bit_cast<float>(one_bits()); }
  static constexpr float zero() { return std::bit_cast<float>(zero_bits()); }
  // [0x82001BE4] 0.5
  static constexpr float half() { return std::bit_cast<float>(0x3F000000u); }
  // [0x82001FA4] 1 / (2 pi)
  static constexpr float inverse_two_pi() { return std::bit_cast<float>(0x3E22F983u); }
  // [0x82001FA8] 2 pi
  static constexpr float two_pi() { return std::bit_cast<float>(0x40C90FDBu); }
  // [0x820021E8] 2.0
  static constexpr float two() { return std::bit_cast<float>(0x40000000u); }
};

// TurnRows' polynomial coefficients, the image's .rdata words at
// 0x820009C0-0x82000A1F: six vectors, four words each.
constexpr uint32_t kTurnPolynomials[6][4] = {
    {0x3F800000u, 0xBE2AAAABu, 0x3C088889u, 0xB9500D01u},
    {0x3638EF1Du, 0xB2D7322Bu, 0x2F309231u, 0xAB573F9Fu},
    {0x274A963Cu, 0xA317A4DAu, 0x1EB8DC78u, 0x9A3B0DA1u},
    {0x3F800000u, 0xBF000000u, 0x3D2AAAABu, 0xBAB60B61u},
    {0x37D00D01u, 0xB493F27Eu, 0x310F76C8u, 0xAD49CBA5u},
    {0x29573F9Fu, 0xA53413C3u, 0x20F2A15Du, 0x9C8671CBu},
};

namespace vl = vector_library;

// The "native running" lines of the functions with a host overload: one
// function each (one static), called by both versions, so each line is
// logged once, by whichever runs first.
#define ITC_MM_RUNNING(fn, name) \
  void fn() { ITC_NATIVE_RUNNING(name); }
ITC_MM_RUNNING(RunMultiply, "sub_8209BD50 Matrix::Multiply")
ITC_MM_RUNNING(RunVec4Transform, "sub_820AB560 Vec4::Transform")
ITC_MM_RUNNING(RunVec3SwapXZ, "sub_820AB688 Vec3::SwapXZ")
ITC_MM_RUNNING(RunMultiplyUnaligned, "sub_822B8F78 Matrix::MultiplyUnaligned")
ITC_MM_RUNNING(RunMultiplyReversed, "sub_82293988 Matrix::MultiplyReversed")
ITC_MM_RUNNING(RunInverseRotate, "sub_82293998 Matrix::InverseRotate")
ITC_MM_RUNNING(RunSet, "sub_822935A0 Matrix::Set")
ITC_MM_RUNNING(RunSetIdentity, "sub_822936E0 Matrix::SetIdentity")
ITC_MM_RUNNING(RunFromQuaternion, "sub_822936F0 Matrix::FromQuaternion")
ITC_MM_RUNNING(RunFromQuaternionAndRow, "sub_822937D8 Matrix::FromQuaternionAndRow")
ITC_MM_RUNNING(RunQuaternionXAxis, "sub_82293DF0 Quaternion::XAxis")
ITC_MM_RUNNING(RunQuaternionLengthSquared, "sub_82293CB0 Quaternion::LengthSquared")
ITC_MM_RUNNING(RunProjectPoint, "sub_82293600 Matrix::ProjectPoint")
ITC_MM_RUNNING(RunQuaternionFromMatrix, "sub_82293AD8 Quaternion::FromMatrix")
ITC_MM_RUNNING(RunQuaternionMultiply, "sub_82293D78 Quaternion::Multiply")
ITC_MM_RUNNING(RunQuaternionFromAxisAngle, "sub_82293E68 Quaternion::FromAxisAngle")
ITC_MM_RUNNING(RunQuaternionNormalizeSelf, "sub_82293F10 Quaternion::NormalizeSelf")
ITC_MM_RUNNING(RunSinCos, "sub_820B0E10 SinCos")
ITC_MM_RUNNING(RunCopy, "sub_820A0AC0 Matrix::Copy")
ITC_MM_RUNNING(RunRotateX, "sub_820A65F0 Matrix::RotateX")
ITC_MM_RUNNING(RunRotateY, "sub_820A67F8 Matrix::RotateY")
ITC_MM_RUNNING(RunRotateZ, "sub_820A2D30 Matrix::RotateZ")
#undef ITC_MM_RUNNING

// --- Scalar steps, as the translated code's doubles ---

double Lfs(uint32_t address) {
  return double(guest::LoadFloat(address));
}
// lfs then stfs of one word: its bits.
void CopyWord(uint32_t from, uint32_t to) {
  guest::StoreU32(to, guest::LoadU32(from));
}
double Fmuls(double a, double b) {
  return double(float(a * b));
}
double Fadds(double a, double b) {
  return double(float(a + b));
}
double Fsubs(double a, double b) {
  return double(float(a - b));
}
double Fdivs(double a, double b) {
  return double(float(a / b));
}
double Fmadds(double a, double b, double c) {
  return double(float(base::Fma(a, b, c)));
}
double Fmsubs(double a, double b, double c) {
  return double(float(base::Fma(a, b, -c)));
}
double Fnmsubs(double a, double b, double c) {
  return double(float(-base::Fma(a, b, -c)));
}

// --- The vector unit, as the translation does it ---

// Vectors as the translated code holds them: word 0 in the top lane.
simde__m128 VectorOf(uint32_t w0, uint32_t w1, uint32_t w2, uint32_t w3) {
  return simde_mm_castsi128_ps(
      simde_mm_set_epi32(int32_t(w0), int32_t(w1), int32_t(w2), int32_t(w3)));
}
// Word i (0 the top lane).
uint32_t WordOf(simde__m128 v, int i) {
  alignas(16) uint32_t lanes[4];
  simde_mm_store_si128(reinterpret_cast<simde__m128i*>(lanes), simde_mm_castps_si128(v));
  return lanes[3 - i];
}
simde__m128i I(simde__m128 v) {
  return simde_mm_castps_si128(v);
}
simde__m128 F(simde__m128i v) {
  return simde_mm_castsi128_ps(v);
}

// Flush-to-zero on while alive (the vector unit's mode), put back after.
class FlushToZero {
 public:
  // Written only when the mode changes (ldmxcsr is slow; the adapters
  // often leave flush-to-zero on already): the same mode inside and after.
  FlushToZero() : csr_(Fpscr::getcsr()) {
    if ((csr_ & uint32_t(Fpscr::FlushMask)) != uint32_t(Fpscr::FlushMask)) {
      Fpscr::setcsr(csr_ | uint32_t(Fpscr::FlushMask));
    }
  }
  ~FlushToZero() {
    if ((csr_ & uint32_t(Fpscr::FlushMask)) != uint32_t(Fpscr::FlushMask)) {
      Fpscr::setcsr(csr_);
    }
  }

 private:
  uint32_t csr_;
};

// A 4x4 matrix's 16 words (row-major).
struct Words {
  uint32_t w[16];
};

// The host bytes of `count` words at `address` when they lie inside a scene
// model's matrix (SceneModel +4304, a guest-order bytes field): the host
// object the matrix helpers are handed most (~1.4 M reads in 10 s of a race),
// reached through one handle lookup rather than guest::LoadWords' handle,
// layout and field-table lookups. nullptr for anything else.
constexpr uint32_t kSceneModelMatrix = 4304;
uint8_t* SceneModelMatrixBytes(uint32_t address, uint32_t count) {
  if (!memory::IsHandle(address)) [[likely]] {
    return nullptr;
  }
  memory::HandleInfo info;
  if (!memory::DescribeHandle(address, &info) || info.layout != &schema::kSceneModelLayout) {
    return nullptr;
  }
  const uint32_t inside = info.offset % info.element;
  if (uint64_t(info.offset) + 4 * count > info.size || inside < kSceneModelMatrix ||
      inside + 4 * count > kSceneModelMatrix + 64) {
    return nullptr;
  }
  return static_cast<uint8_t*>(info.object) + info.offset;
}

// The guest-order host bytes of `size` bytes at `address`, read and written
// in place: plain memory (the heap, the image, the physical memory), a blob
// (the calling thread's stack among them: the matrices handed here are most
// often stack frames) or a scene model's matrix. nullptr for anything else
// (guest::LoadWords and StoreWords then, as before). Checked inline, the
// blobs through their table: before, every handle (a stack frame too) was
// described out of line first, then went through guest::LoadWords'
// out-of-line copies and PlainRangeOther.
// Never the command list's slots (host order, command_list.h): a product
// stored there goes through MultiplyIntoList.
inline uint8_t* RangeBytes(uint32_t address, uint32_t size) {
  if (memory::IsHandle(address)) {
    if (uint8_t* p = memory::BlobBytes(address, size)) [[likely]] {
      return p;
    }
    return SceneModelMatrixBytes(address, size / 4);
  }
  return guest::PlainRange(address, size);
}

// `count` words as guest::LoadWords gives them.
inline void LoadRange(uint32_t address, uint32_t count, uint32_t* out) {
  if (const uint8_t* p = RangeBytes(address, 4 * count)) [[likely]] {
    for (uint32_t i = 0; i < count; i++) {
      uint32_t v;
      std::memcpy(&v, p + 4 * i, 4);
      out[i] = __builtin_bswap32(v);
    }
    return;
  }
  guest::LoadWords(address, count, out);
}
// And as guest::StoreWords stores them.
inline void StoreRange(uint32_t address, uint32_t count, const uint32_t* words) {
  if (uint8_t* p = RangeBytes(address, 4 * count)) [[likely]] {
    for (uint32_t i = 0; i < count; i++) {
      guest::StoreU32At(p + 4 * i, words[i]);
    }
    return;
  }
  guest::StoreWords(address, count, words);
}

// Sixteen guest-order bytes as VectorOf gives their four words (word 0 the
// top lane): all 16 bytes reversed, which also swaps each word's bytes.
// pshufb where there is SSSE3. With SSE2 alone (itc-compat.exe), each 16-bit
// half's bytes exchanged, then the eight halves reversed: 7 instructions,
// where simde's stand-in for pshufb compiled to 11 (unpacking to 16 bits and
// packing back). Moves only: the same bits either way.
inline simde__m128i ReverseBytes(simde__m128i v) {
#if defined(__SSSE3__)
  return simde_mm_shuffle_epi8(
      v, simde_mm_set_epi8(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15));
#else
  // The shifted half held in a register the compiler can't see into: it
  // took the shifts and the OR for a byte shuffle and lowered them (and the
  // shuffles after) to unpacking to 16 bits and packing back, 11
  // instructions again (clang 20, -msse3; seen 2026-11-30).
  simde__m128i high = simde_mm_slli_epi16(v, 8);
  __asm__("" : "+x"(high));
  v = simde_mm_or_si128(high, simde_mm_srli_epi16(v, 8));
  v = simde_mm_shuffle_epi32(v, 0x4E);
  v = simde_mm_shufflelo_epi16(v, 0x1B);
  return simde_mm_shufflehi_epi16(v, 0x1B);
#endif
}
inline simde__m128 VectorFromBytes(const uint8_t* p) {
  return F(ReverseBytes(simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(p))));
}
inline void VectorToBytes(uint8_t* p, simde__m128 v) {
  simde_mm_storeu_si128(reinterpret_cast<simde__m128i*>(p), ReverseBytes(I(v)));
}

// The four words read as one range (a host object's looked up once, not
// word by word).
simde__m128 VectorAt(uint32_t address) {
  if (const uint8_t* p = RangeBytes(address, 16)) [[likely]] {
    return VectorFromBytes(p);
  }
  uint32_t w[4];
  LoadRange(address, 4, w);
  return VectorOf(w[0], w[1], w[2], w[3]);
}
void StoreVector(uint32_t address, simde__m128 v) {
  if (uint8_t* p = RangeBytes(address, 16)) [[likely]] {
    VectorToBytes(p, v);
    return;
  }
  uint32_t w[4];
  for (int i = 0; i < 4; i++) {
    w[i] = WordOf(v, i);
  }
  StoreRange(address, 4, w);
}

// ITC_NOTE_HOST_HELPER without its out-of-line flag read for blobs (stack
// frames, the commonest handles here), which NoteHelperCaller skips anyway.
// A macro, so the caller noted stays the function using it.
#define NOTE_HOST_HELPER(address, store)                                       \
  do {                                                                         \
    if (memory::IsHandle(address) && !memory::BlobBytes(address, 1)) [[unlikely]] { \
      ITC_NOTE_HOST_HELPER(address, store);                                    \
    }                                                                          \
  } while (0)

// RangeBytes, also saying whether NOTE_HOST_HELPER would note the address
// (a handle that isn't a blob's): the blob looked up once for both. Forced
// inline (a few callers, three times each in Multiply): the compiler kept it
// out of line, 0.4% of itc-compat.exe's main thread in calls and the flag
// passed through memory (2026-11-30).
[[gnu::always_inline]] inline uint8_t* NotedRangeBytes(uint32_t address, uint32_t size, bool* note) {
  if (memory::IsHandle(address)) {
    if (uint8_t* p = memory::BlobBytes(address, size)) [[likely]] {
      *note = false;
      return p;
    }
    *note = !memory::BlobBytes(address, 1);
    return SceneModelMatrixBytes(address, size / 4);
  }
  *note = false;
  return guest::PlainRange(address, size);
}

Words LoadWords(uint32_t address) {
  Words m;
  LoadRange(address, 16, m.w);
  return m;
}

// b's columns as vectors (word 0 the top lane), built once per matrix.
struct Columns {
  simde__m128 c[4];
};
[[maybe_unused]] inline Columns ColumnsOf(const Words& b) {
  Columns columns;
  for (int j = 0; j < 4; j++) {
    columns.c[j] = VectorOf(b.w[j], b.w[4 + j], b.w[8 + j], b.w[12 + j]);
  }
  return columns;
}

// A matrix's four rows as vectors (word 0 the top lane), as VectorOf
// builds them.
struct Rows {
  simde__m128 r[4];
};
[[maybe_unused]] inline Rows RowsFromBytes(const uint8_t* p) {
  Rows rows;
  for (int i = 0; i < 4; i++) {
    rows.r[i] = VectorFromBytes(p + 16 * i);
  }
  return rows;
}
[[maybe_unused]] inline Rows RowsFromWords(const uint32_t* w) {
  Rows rows;
  for (int i = 0; i < 4; i++) {
    rows.r[i] = VectorOf(w[4 * i], w[4 * i + 1], w[4 * i + 2], w[4 * i + 3]);
  }
  return rows;
}
[[maybe_unused]] inline void RowsToWords(const Rows& rows, uint32_t* w) {
  for (int i = 0; i < 4; i++) {
    alignas(16) uint32_t lanes[4];
    simde_mm_store_si128(reinterpret_cast<simde__m128i*>(lanes), I(rows.r[i]));
    for (int j = 0; j < 4; j++) {
      w[4 * i + j] = lanes[3 - j];
    }
  }
}

// b's columns (ColumnsOf's vectors) from its rows by moves only (a 4x4
// transpose; the lanes reversed, so rows and columns taken from the end):
// no float work, the same bits.
inline Columns ColumnsOfRows(const Rows& b) {
  const simde__m128i x0 = I(b.r[3]), x1 = I(b.r[2]), x2 = I(b.r[1]), x3 = I(b.r[0]);
  const simde__m128i t0 = simde_mm_unpacklo_epi32(x0, x1);
  const simde__m128i t1 = simde_mm_unpacklo_epi32(x2, x3);
  const simde__m128i t2 = simde_mm_unpackhi_epi32(x0, x1);
  const simde__m128i t3 = simde_mm_unpackhi_epi32(x2, x3);
  Columns columns;
  columns.c[3] = F(simde_mm_unpacklo_epi64(t0, t1));
  columns.c[2] = F(simde_mm_unpackhi_epi64(t0, t1));
  columns.c[1] = F(simde_mm_unpacklo_epi64(t2, t3));
  columns.c[0] = F(simde_mm_unpackhi_epi64(t2, t3));
  return columns;
}

// A row (or vector) times b's columns: vmsum4fp128 with each, as the
// translated dpps (all of each product summed, the result in every lane),
// the four gathered into one vector (word j the jth) by moves.
inline simde__m128 RowTimes(simde__m128 row, const Columns& b) {
  const simde__m128i d0 = I(simde_mm_dp_ps(row, b.c[0], 0xFF));
  const simde__m128i d1 = I(simde_mm_dp_ps(row, b.c[1], 0xFF));
  const simde__m128i d2 = I(simde_mm_dp_ps(row, b.c[2], 0xFF));
  const simde__m128i d3 = I(simde_mm_dp_ps(row, b.c[3], 0xFF));
  return F(simde_mm_unpacklo_epi64(simde_mm_unpacklo_epi32(d3, d2),
                                   simde_mm_unpacklo_epi32(d1, d0)));
}

// When flush-to-zero can't matter to a product. Flush-to-zero (with
// denormals-are-zero) changes an add's or multiply's result only through a
// denormal: an operand, or the result. A matrix product (or a vector times a
// matrix) whose operands' words are each a zero or at least 2^-51 in
// magnitude (infinities and NaNs among them) meets none: every product of
// two words is a zero or at least 2^-102 (each rounding keeps it there:
// 2^-102 is a float), so a multiple of 2^-125; every sum of such is a
// multiple of 2^-125 too (exact below 2^-101, on a grid of multiples of it
// above), so a nonzero one is at least 2^-125, a normal float; the same in
// any order the sums are done (dpps' or ours). Then the product comes out
// the same bits whatever MXCSR's flush bits are (its rounding mode is kept
// either way), and is worked out in the mode as it is: no stmxcsr and, when
// the caller had flushing off (most of the native callers), no two ldmxcsr
// (slow on the Athlon II: ~40% of MultiplyBytes' samples in itc-compat.exe,
// 2026-11-30). Only MXCSR's sticky exception flags may then keep what the
// work raised, where the old restore put back the caller's (nothing reads
// them). Checked against the old code, flushing on, in seven modes (flush
// bits and rounding) on 70 million random matrix pairs weighted to tiny
// words: the same bytes; a bound of 2^-69 instead fails.
//
// The lanes holding a nonzero float below 2^-51 in magnitude (denormals
// among them): twice the word drops the sign, s; such a lane has
// 0 < s < 0x4C000000, which s + 0x34000000 puts above 0x34000000 (signed),
// zero at it, and every other word below it (wrapping past 0x7FFFFFFF).
inline simde__m128i TinyLanes(simde__m128 v) {
  const simde__m128i k = simde_mm_set1_epi32(0x34000000);
  return simde_mm_cmpgt_epi32(simde_mm_add_epi32(simde_mm_add_epi32(I(v), I(v)), k), k);
}
inline simde__m128i TinyLanes(const Rows& m) {
  return simde_mm_or_si128(simde_mm_or_si128(TinyLanes(m.r[0]), TinyLanes(m.r[1])),
                           simde_mm_or_si128(TinyLanes(m.r[2]), TinyLanes(m.r[3])));
}
inline bool FlushCannotMatter(const Rows& a, const Rows& b) {
  return simde_mm_movemask_epi8(simde_mm_or_si128(TinyLanes(a), TinyLanes(b))) == 0;
}
inline bool FlushCannotMatter(const Rows& m, simde__m128 v) {
  return simde_mm_movemask_epi8(simde_mm_or_si128(TinyLanes(m), TinyLanes(v))) == 0;
}

// Values held in registers at this point: the float work using them can't
// be moved across it. Inside a FlushToZero scope, on the operands after it
// starts and the results before it ends, so the work is done with
// flush-to-zero on: the compiler takes MXCSR's writes as unrelated to the
// float work and moved MultiplyBytes' dpps past the restore in the Linux
// build (seen 2026-11-30), which then flushed only when the caller had.
inline void Pin(simde__m128& v) {
  __asm__ volatile("" : "+x"(v));
}
inline void Pin(Rows& m) {
  for (int i = 0; i < 4; i++) {
    Pin(m.r[i]);
  }
}

#if defined(ITC_COMPAT_CPU) && !defined(__SSE4_1__)
// itc-compat.exe (no SSE4.1): dpps is base/simd_compat.h's DotProduct, which
// sums a row's products with a column in pairs, (p0 + p1) + (p2 + p3), lane i
// the product of the row's and the column's lane i (lane 0 word 3, the last).
// RowTimes keeps lane 0 of each, so word j of the result is
// (r3 b3j + r2 b2j) + (r1 b1j + r0 b0j), each step rounded to a float. Here
// the same products and sums, lane by lane over b's rows (the row's word k
// spread over every lane times b's row k): no transpose, no gathering, four
// multiplies and three adds instead of four emulated dpps. The masks
// DotProduct applies for 0xFF keep every bit.
// The vectors here are in the natural order (word k in lane k, not
// VectorOf's word 0 in the top lane): every step is lane by lane, so the
// lanes' order changes nothing in them, and guest-order bytes then need only
// each word's bytes swapped (5 instructions), not all 16 reversed (7).
// Bit for bit the same unless a NaN comes in: then which NaN comes out (its
// sign and payload) depends on each add's and multiply's operand order,
// which the compiler picks for the original (it takes them as commutative,
// and picked differently for RowTimes' four dot products). A product with a
// NaN in it is worked out again the original way (all of it: rows without
// one come out the same either way): no NaN anywhere in the steps when none
// comes out (a NaN operand gives a NaN result), and without NaNs the two
// orders give the same bits (IEEE adds and multiplies commute).

// Each word's four bytes reversed (guest order to the host's and back): the
// 16-bit halves exchanged, then each half's bytes, kept from the compiler's
// shuffle lowering as in ReverseBytes.
inline simde__m128i SwapWordBytes(simde__m128i v) {
  v = simde_mm_shufflelo_epi16(v, 0xB1);
  v = simde_mm_shufflehi_epi16(v, 0xB1);
  simde__m128i high = simde_mm_slli_epi16(v, 8);
  __asm__("" : "+x"(high));
  return simde_mm_or_si128(high, simde_mm_srli_epi16(v, 8));
}
inline simde__m128 NaturalFromBytes(const uint8_t* p) {
  return F(SwapWordBytes(simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(p))));
}
inline void NaturalToBytes(uint8_t* p, simde__m128 v) {
  simde_mm_storeu_si128(reinterpret_cast<simde__m128i*>(p), SwapWordBytes(I(v)));
}
// Four words as they are (host order, word k in lane k).
inline simde__m128 NaturalFromWords(const uint32_t* w) {
  return F(simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(w)));
}
inline void NaturalToWords(uint32_t* w, simde__m128 v) {
  simde_mm_storeu_si128(reinterpret_cast<simde__m128i*>(w), I(v));
}
inline Rows NaturalRowsFromBytes(const uint8_t* p) {
  Rows rows;
  for (int i = 0; i < 4; i++) {
    rows.r[i] = NaturalFromBytes(p + 16 * i);
  }
  return rows;
}
inline Rows NaturalRowsFromWords(const uint32_t* w) {
  Rows rows;
  for (int i = 0; i < 4; i++) {
    rows.r[i] = NaturalFromWords(w + 4 * i);
  }
  return rows;
}
// Between the natural order and VectorOf's: the lanes reversed (moves only).
inline simde__m128 Flip(simde__m128 v) {
  return F(simde_mm_shuffle_epi32(I(v), 0x1B));
}

// A row (natural) times b's rows (natural): the sums above, unchecked.
inline simde__m128 NaturalRowTimes(simde__m128 row, const Rows& b) {
  const simde__m128 q0 = simde_mm_mul_ps(F(simde_mm_shuffle_epi32(I(row), 0x00)), b.r[0]);
  const simde__m128 q1 = simde_mm_mul_ps(F(simde_mm_shuffle_epi32(I(row), 0x55)), b.r[1]);
  const simde__m128 q2 = simde_mm_mul_ps(F(simde_mm_shuffle_epi32(I(row), 0xAA)), b.r[2]);
  const simde__m128 q3 = simde_mm_mul_ps(F(simde_mm_shuffle_epi32(I(row), 0xFF)), b.r[3]);
  return simde_mm_add_ps(simde_mm_add_ps(q3, q2), simde_mm_add_ps(q1, q0));
}
// The original way (RowTimes on VectorOf's order), in and out natural: when
// a NaN came out. Out of line, so the common path keeps its registers.
[[gnu::noinline, gnu::cold]] simde__m128 OriginalRowTimes(simde__m128 row, const Rows& b) {
  Rows flipped;
  for (int i = 0; i < 4; i++) {
    flipped.r[i] = Flip(b.r[i]);
  }
  return Flip(RowTimes(Flip(row), ColumnsOfRows(flipped)));
}
[[gnu::noinline, gnu::cold]] Rows OriginalProduct(const Rows& a, const Rows& b) {
  Rows out;
  for (int i = 0; i < 4; i++) {
    out.r[i] = OriginalRowTimes(a.r[i], b);
  }
  return out;
}

// a * b (all natural) into `out`; false, `out` unset, when a NaN came out
// (the caller then works it out again with OriginalProduct from where it
// read a and b, still as they were: nothing is stored before). Flush-to-zero
// on: the caller's. The rows as separate values, not a loop over an array,
// and the operands not kept for the fallback: the compiler otherwise kept
// them and the product on the stack.
inline bool NaturalProduct(const Rows& a, const Rows& b, Rows* out) {
  const simde__m128 p0 = NaturalRowTimes(a.r[0], b);
  const simde__m128 p1 = NaturalRowTimes(a.r[1], b);
  const simde__m128 p2 = NaturalRowTimes(a.r[2], b);
  const simde__m128 p3 = NaturalRowTimes(a.r[3], b);
  // Any NaN in the four rows: one test for all of them.
  const simde__m128 nan =
      simde_mm_or_ps(simde_mm_cmpunord_ps(p0, p1), simde_mm_cmpunord_ps(p2, p3));
  if (simde_mm_movemask_ps(nan) != 0) [[unlikely]] {
    return false;
  }
  *out = Rows{{p0, p1, p2, p3}};
  return true;
}
[[gnu::noinline, gnu::cold]] Rows OriginalProductOfBytes(const uint8_t* a, const uint8_t* b) {
  const Rows bw = NaturalRowsFromBytes(b);
  const Rows aw = NaturalRowsFromBytes(a);
  return OriginalProduct(aw, bw);
}
[[gnu::noinline, gnu::cold]] Rows OriginalProductOfWords(const uint32_t* a, const uint32_t* b) {
  return OriginalProduct(NaturalRowsFromWords(a), NaturalRowsFromWords(b));
}
// One vector (natural) times b's rows (natural).
inline simde__m128 NaturalVectorTimes(simde__m128 row, const Rows& b) {
  const simde__m128 sum = NaturalRowTimes(row, b);
  if (simde_mm_movemask_ps(simde_mm_cmpunord_ps(sum, sum)) != 0) [[unlikely]] {
    return OriginalRowTimes(row, b);
  }
  return sum;
}
// The work as before, flush-to-zero on, where FlushCannotMatter fails or a
// NaN came out: a and b read again (still as they were), the product
// worked out the fast way, or the original way for a NaN.
[[gnu::noinline, gnu::cold]] Rows FlushedProductOfBytes(const uint8_t* a, const uint8_t* b) {
  FlushToZero flush;
  Rows bw = NaturalRowsFromBytes(b);
  Rows aw = NaturalRowsFromBytes(a);
  Pin(bw);
  Pin(aw);
  Rows product;
  if (!NaturalProduct(aw, bw, &product)) [[unlikely]] {
    product = OriginalProductOfBytes(a, b);
  }
  Pin(product);
  return product;
}
[[gnu::noinline, gnu::cold]] Rows FlushedProductOfWords(const uint32_t* a, const uint32_t* b) {
  FlushToZero flush;
  Rows aw = NaturalRowsFromWords(a);
  Rows bw = NaturalRowsFromWords(b);
  Pin(aw);
  Pin(bw);
  Rows product;
  if (!NaturalProduct(aw, bw, &product)) [[unlikely]] {
    product = OriginalProductOfWords(a, b);
  }
  Pin(product);
  return product;
}
[[gnu::noinline, gnu::cold]] simde__m128 FlushedVectorTimes(simde__m128 row, Rows b) {
  FlushToZero flush;
  Pin(row);
  Pin(b);
  simde__m128 sum = NaturalVectorTimes(row, b);
  Pin(sum);
  return sum;
}
#define ITC_MATRIX_NATURAL_PRODUCT 1
#else
// a * b as rows (Product's words); flush-to-zero on: the caller's.
inline Rows ProductRows(const Rows& a, const Rows& b) {
  const Columns columns = ColumnsOfRows(b);
  Rows out;
  for (int i = 0; i < 4; i++) {
    out.r[i] = RowTimes(a.r[i], columns);
  }
  return out;
}
// The same, flush-to-zero on, where FlushCannotMatter fails.
[[gnu::noinline, gnu::cold]] Rows FlushedProductRows(Rows a, Rows b) {
  FlushToZero flush;
  Pin(a);
  Pin(b);
  Rows product = ProductRows(a, b);
  Pin(product);
  return product;
}
[[gnu::noinline, gnu::cold]] simde__m128 FlushedRowTimes(simde__m128 row, Columns b) {
  FlushToZero flush;
  Pin(row);
  for (int i = 0; i < 4; i++) {
    Pin(b.c[i]);
  }
  simde__m128 sum = RowTimes(row, b);
  Pin(sum);
  return sum;
}
#endif

// Matrix::Multiply's body (out aligned already, or not for the unaligned
// one): b read first, then a, then out stored, all of a and b read before
// any of out is written (they may overlap). Both in guest-order bytes: the
// rows loaded and the product stored as vectors, no words in between.
// Noted (NOTE_HOST_HELPER: a, b, out) by the caller from `notes`.
struct Operands {
  const uint8_t* a;
  const uint8_t* b;
  uint8_t* out;
};
inline void MultiplyAt(uint32_t out, uint32_t a, uint32_t b, const Operands& at) {
  if (at.a && at.b && at.out) [[likely]] {
    MultiplyBytes(at.out, at.a, at.b);
    return;
  }
  uint32_t bw[16], aw[16], product[16];
  LoadRange(b, 16, bw);
  LoadRange(a, 16, aw);
  MultiplyWords(product, aw, bw);
  StoreRange(out, 16, product);
}

// Matrix::RotateX, Y and Z (sub_820A65F0, sub_820A67F8, sub_820A2D30): the
// same code but for which rows of the turn the sine and cosine go in (the
// vpermwi128 immediates, as x86 shuffles in the translation) and the return
// address of their call to Matrix::Multiply.
enum class Axis { kX, kY, kZ };

// The turn's four rows for the angle's float (as the original reads it from
// its address).
template <Axis kAxis>
void TurnRows(float angle, simde__m128i rows[4]) {
  // The angle into [-pi, pi]: pi with the angle's sign (its bits ORed into
  // 0x40490FDB, from the stored float), added, times 1 / (2 pi), truncated
  // (fctiwz: NaN gives INT_MIN, INT_MAX and above INT_MAX), that many 2 pi
  // taken off (fnmsubs).
  double x = double(angle);
  const double two_pi = double(G::two_pi());
  const uint32_t one = std::bit_cast<uint32_t>(G::one());
  const uint32_t stored = std::bit_cast<uint32_t>(float(x));
  const double pi = double(std::bit_cast<float>((stored & 0x80000000u) | 0x40490FDBu));
  const double turns = Fmuls(Fadds(pi, x), double(G::inverse_two_pi()));
  int32_t n;
  if (std::isnan(turns)) {
    n = INT32_MIN;
  } else if (turns >= double(INT32_MAX)) {
    n = INT32_MAX;
  } else {
    n = simde_mm_cvttsd_si32(simde_mm_set_sd(turns));
  }
  x = Fnmsubs(double(float(double(int64_t(n)))), two_pi, x);
  const double x2 = Fmuls(x, x);
  const double x3 = Fmuls(x2, x);
  // The polynomials: (1, x, x^2, x^3) and its powers dotted with the
  // coefficients at 0x820009C0-0x82000A1F (vector unit, flush-to-zero on),
  // from kTurnPolynomials (the same words, word 0 the top lane).
  simde__m128 coefficients[6];
  for (uint32_t i = 0; i < 6; i++) {
    const uint32_t* c = kTurnPolynomials[i];
    coefficients[i] = VectorOf(c[0], c[1], c[2], c[3]);
  }
  const simde__m128 c9c0 = coefficients[0];
  const simde__m128 c9d0 = coefficients[1];
  const simde__m128 c9e0 = coefficients[2];
  const simde__m128 c9f0 = coefficients[3];
  const simde__m128 ca00 = coefficients[4];
  const simde__m128 ca10 = coefficients[5];
  simde__m128 v0, v3, v4, v9, v10, v11, v12, v13, d112;
  {
    FlushToZero flush;
    v13 = VectorOf(one, std::bit_cast<uint32_t>(float(x)), std::bit_cast<uint32_t>(float(x2)),
                   std::bit_cast<uint32_t>(float(x3)));
    v0 = simde_mm_mul_ps(v13, v13);
    v4 = F(simde_mm_shuffle_epi32(I(v13), 0x55));
    v13 = F(simde_mm_shuffle_epi32(I(v13), 0xAA));
    v12 = simde_mm_mul_ps(v0, v13);
    d112 = simde_mm_dp_ps(v0, c9f0, 0xFF);
    v3 = F(simde_mm_shuffle_epi32(I(v0), 0x0));
    v11 = simde_mm_dp_ps(v12, c9c0, 0xFF);
    v13 = simde_mm_mul_ps(v3, v4);
    v0 = simde_mm_mul_ps(v0, v13);
    v12 = simde_mm_mul_ps(v12, v13);
    v10 = simde_mm_dp_ps(v0, ca00, 0xFF);
    const simde__m128 v11b = simde_mm_mul_ps(v0, v13);
    v9 = simde_mm_dp_ps(v12, c9d0, 0xFF);
    v0 = simde_mm_mul_ps(v12, v13);
    v13 = simde_mm_dp_ps(v11b, ca10, 0xFF);
  }
  const double f13 = Fadds(double(std::bit_cast<float>(WordOf(v13, 0))),
                           double(std::bit_cast<float>(WordOf(v10, 0))));
  simde__m128 d112b;
  {
    FlushToZero flush;
    d112b = simde_mm_dp_ps(v0, c9e0, 0xFF);
  }
  auto word0 = [](simde__m128 v) { return double(std::bit_cast<float>(WordOf(v, 0))); };
  const uint32_t zero = std::bit_cast<uint32_t>(G::zero());
  const double cosine = Fadds(f13, word0(d112));
  const double sine = Fadds(Fadds(word0(d112b), word0(v9)), word0(v11));
  const uint32_t c = std::bit_cast<uint32_t>(float(cosine));
  const uint32_t s = std::bit_cast<uint32_t>(float(sine));
  const uint32_t minus_s = std::bit_cast<uint32_t>(float(-sine));
  // (s, -s, c, 0), then the turn's rows from it and from vupkd3d128's
  // (3.0, 3.0, 0.0, 1.0) (the 0.0 and 1.0).
  const simde__m128i sc = I(VectorOf(s, minus_s, c, zero));
  const simde__m128i k = I(simde_mm_set_ps(3.0f, 3.0f, 0.0f, 1.0f));
  if constexpr (kAxis == Axis::kZ) {
    rows[0] = simde_mm_shuffle_epi32(sc, 0x70);
    rows[1] = simde_mm_shuffle_epi32(sc, 0x90);
    rows[2] = simde_mm_shuffle_epi32(k, 0x51);
  } else if constexpr (kAxis == Axis::kX) {
    rows[0] = simde_mm_shuffle_epi32(k, 0x15);
    rows[1] = simde_mm_shuffle_epi32(sc, 0x1C);
    rows[2] = simde_mm_shuffle_epi32(sc, 0x24);
  } else {
    rows[0] = simde_mm_shuffle_epi32(sc, 0x48);
    rows[1] = simde_mm_shuffle_epi32(k, 0x45);
    rows[2] = simde_mm_shuffle_epi32(sc, 0xC4);
  }
  rows[3] = simde_mm_shuffle_epi32(k, 0x54);
}

// The return address of each Rotate's call to Matrix::Multiply (what
// interpolation notes the product under).
template <Axis kAxis>
constexpr uint32_t kRotateReturn = kAxis == Axis::kZ   ? 0x820A2F28
                                   : kAxis == Axis::kX ? 0x820A67E8
                                                       : 0x820A69F0;

template <Axis kAxis>
void Rotate(uint32_t out, uint32_t in, uint32_t angle, uint32_t turn) {
  simde__m128i rows[4];
  TurnRows<kAxis>(MatrixMathFloat(angle).value(), rows);
  const uint32_t at = turn & ~0xFu;
  for (uint32_t i = 0; i < 4; i++) {
    StoreVector(at + 16 * i, F(rows[i]));
  }
  // out = in * the turn, noted for interpolation as the original's call.
  Multiply(out, in, turn);
  interpolation::BlendState_OnMultiply(out, in, turn, kRotateReturn<kAxis>);
}

// The same on host-order matrices: the turn built in `turn` (a host Mat4
// the caller keeps, where the original's stack frame had it), the product
// noted with the matrices' data under the identities given.
template <Axis kAxis>
void Rotate(vl::Mat4& out, const vl::Mat4& in, float angle, vl::Mat4& turn,
            const RotateIds& ids) {
  simde__m128i rows[4];
  TurnRows<kAxis>(angle, rows);
  for (uint32_t i = 0; i < 4; i++) {
    uint32_t w[4];
    for (int j = 0; j < 4; j++) {
      w[j] = WordOf(F(rows[i]), j);
    }
    std::memcpy(&turn.r[i], w, 16);
  }
  Multiply(out, in, turn);
  interpolation::BlendState_OnMultiply({ids.out, out}, {ids.in, in}, {ids.turn, turn},
                                       kRotateReturn<kAxis>);
}

}  // namespace

namespace {
// Multiply's work; the operands' bytes found (when all three are plain
// bytes or a blob's, unnoted, and out aligned: `found`).
[[gnu::always_inline]] inline Operands MultiplyFound(uint32_t out, uint32_t a, uint32_t b,
                                                    bool* found) {
  RunMultiply();
  // Each operand's bytes found once (with whether it's noted), then the
  // product from and into them (guest::LoadWords and StoreWords otherwise).
  bool note_a, note_b, note_out;
  const uint32_t at = out & ~0xFu;
  Operands operands;
  operands.b = NotedRangeBytes(b, 64, &note_b);
  operands.a = NotedRangeBytes(a, 64, &note_a);
  // NOTE_HOST_HELPER looks at `out` as given (its blob byte), the store at
  // its 16-byte boundary.
  if (at == out) {
    operands.out = NotedRangeBytes(at, 64, &note_out);
  } else {
    operands.out = RangeBytes(at, 64);
    note_out = memory::IsHandle(out) && !memory::BlobBytes(out, 1);
  }
  if (note_a) [[unlikely]] {
    ITC_NOTE_HOST_HELPER(a, false);
  }
  if (note_b) [[unlikely]] {
    ITC_NOTE_HOST_HELPER(b, false);
  }
  if (note_out) [[unlikely]] {
    ITC_NOTE_HOST_HELPER(out, true);
  }
  MultiplyAt(at, a, b, operands);
  *found = operands.a && operands.b && operands.out && at == out && !note_a && !note_b &&
           !note_out;
  return operands;
}
}  // namespace

void Multiply(uint32_t out, uint32_t a, uint32_t b) {
  bool found;
  MultiplyFound(out, a, b, &found);
}

void Multiply(uint32_t out, uint32_t a, uint32_t b, const MultiplyIds& ids, uint32_t caller) {
  bool found;
  const Operands at = MultiplyFound(out, a, b, &found);
  if (found) [[likely]] {
    // The bytes as they are after the product (an operand that is out holds
    // it), read where they are when interpolation reads them.
    interpolation::BlendState_OnMultiply(interpolation::NotedMatrix::Guest(ids.out, at.out),
                                         interpolation::NotedMatrix::Guest(ids.a, at.a),
                                         interpolation::NotedMatrix::Guest(ids.b, at.b), caller);
  } else {
    interpolation::BlendState_OnMultiply(ids.out, ids.a, ids.b, caller);
  }
}

namespace {
// a and b read from their 360-order memory (b first, as MultiplyAt reads
// them), their product (MultiplyWords: Multiply's bits) stored at out's
// 16-byte boundary in the list's host order.
void ListProduct(uint32_t out, uint32_t a, uint32_t b, uint32_t* aw, uint32_t* bw,
                 uint32_t* product) {
  LoadRange(b, 16, bw);
  LoadRange(a, 16, aw);
  MultiplyWords(product, aw, bw);
  command_list::StoreWords(out & ~0xFu, product, 16);
}
}  // namespace

ListWords MultiplyIntoList(uint32_t out, uint32_t a, uint32_t b) {
  ListWords w;
  ListProduct(out, a, b, w.a, w.b, w.product);
  return w;
}

void MultiplyIntoList(uint32_t out, uint32_t a, uint32_t b, const MultiplyIds& ids,
                      uint32_t caller) {
  uint32_t aw[16], bw[16], product[16];
  ListProduct(out, a, b, aw, bw, product);
  interpolation::BlendState_OnMultiply(
      interpolation::NotedMatrix(ids.out, reinterpret_cast<const float*>(product)),
      interpolation::NotedMatrix(ids.a, reinterpret_cast<const float*>(aw)),
      interpolation::NotedMatrix(ids.b, reinterpret_cast<const float*>(bw)), caller);
}

uint8_t* MatrixBytes(uint32_t address, uint32_t size) {
  return RangeBytes(address, size);
}

// Flush-to-zero on for the product (FlushCannotMatter: set only where it
// could change it).
void MultiplyBytes(uint8_t* out, const uint8_t* a, const uint8_t* b) {
#if defined(ITC_MATRIX_NATURAL_PRODUCT)
  const Rows bw = NaturalRowsFromBytes(b);
  const Rows aw = NaturalRowsFromBytes(a);
  Rows product;
  if (!FlushCannotMatter(aw, bw) || !NaturalProduct(aw, bw, &product)) [[unlikely]] {
    product = FlushedProductOfBytes(a, b);
  }
  for (int i = 0; i < 4; i++) {
    NaturalToBytes(out + 16 * i, product.r[i]);
  }
#else
  const Rows bw = RowsFromBytes(b);
  const Rows aw = RowsFromBytes(a);
  Rows product;
  if (FlushCannotMatter(aw, bw)) [[likely]] {
    product = ProductRows(aw, bw);
  } else {
    product = FlushedProductRows(aw, bw);
  }
  for (int i = 0; i < 4; i++) {
    VectorToBytes(out + 16 * i, product.r[i]);
  }
#endif
}

void MultiplyWords(uint32_t* out, const uint32_t* a, const uint32_t* b) {
#if defined(ITC_MATRIX_NATURAL_PRODUCT)
  // All of a and b read (into registers, or again for the fallback) before
  // out is written.
  const Rows aw = NaturalRowsFromWords(a);
  const Rows bw = NaturalRowsFromWords(b);
  Rows product;
  if (!FlushCannotMatter(aw, bw) || !NaturalProduct(aw, bw, &product)) [[unlikely]] {
    product = FlushedProductOfWords(a, b);
  }
  for (int i = 0; i < 4; i++) {
    NaturalToWords(out + 4 * i, product.r[i]);
  }
#else
  const Rows aw = RowsFromWords(a);
  const Rows bw = RowsFromWords(b);
  if (FlushCannotMatter(aw, bw)) [[likely]] {
    RowsToWords(ProductRows(aw, bw), out);
  } else {
    RowsToWords(FlushedProductRows(aw, bw), out);
  }
#endif
}

void Copy(uint32_t dst, uint32_t src) {
  RunCopy();
  // Apart (or the same matrix), the five passes leave a plain copy: one
  // read and one write of the range (guest::LoadWords: once in itc-compat).
  if (dst == src || dst + 64 <= src || src + 64 <= dst) {
    // Both in guest-order bytes: the same bytes moved as they are (each
    // found once, with whether NOTE_HOST_HELPER notes it).
    bool note_src, note_dst;
    uint8_t* to = NotedRangeBytes(dst, 64, &note_dst);
    const uint8_t* from = NotedRangeBytes(src, 64, &note_src);
    if (note_src) [[unlikely]] {
      ITC_NOTE_HOST_HELPER(src, false);
    }
    if (note_dst) [[unlikely]] {
      ITC_NOTE_HOST_HELPER(dst, true);
    }
    if (to && from) [[likely]] {
      std::memmove(to, from, 64);
      return;
    }
    uint32_t w[16];
    LoadRange(src, 16, w);
    StoreRange(dst, 16, w);
    return;
  }
  NOTE_HOST_HELPER(src, false);
  NOTE_HOST_HELPER(dst, true);
  // Overlapping: both in 360-order memory, or both in the command list's
  // host-order slots (a word loaded and stored through the same swap moves
  // its bytes as they are, so the passes are right for either).
  // Twice a word at a time, once eight bytes at a time (both words read
  // before either is written), then twice a word at a time again.
  for (int pass = 0; pass < 2; pass++) {
    for (uint32_t i = 0; i < 64; i += 4) {
      CopyWord(src + i, dst + i);
    }
  }
  for (uint32_t i = 0; i < 64; i += 8) {
    const uint32_t w0 = guest::LoadU32(src + i);
    const uint32_t w1 = guest::LoadU32(src + i + 4);
    guest::StoreU32(dst + i, w0);
    guest::StoreU32(dst + i + 4, w1);
  }
  for (int pass = 0; pass < 2; pass++) {
    for (uint32_t i = 0; i < 64; i += 4) {
      CopyWord(src + i, dst + i);
    }
  }
}

void Inverse(uint32_t out, uint32_t in) {
  ITC_NATIVE_RUNNING("sub_820A9988 Matrix::Inverse");
  // The translated code's steps on its vector registers, one statement each
  // (the names are the registers'); D3DX's inverse by cofactors. The
  // original's copies of the input and its transposes on its stack are
  // only scratch: the rows are read here once.
  simde__m128 rows[4];
  if (const uint8_t* p = RangeBytes(in, 64)) [[likely]] {
    for (uint32_t i = 0; i < 4; i++) {
      rows[i] = VectorFromBytes(p + 16 * i);
    }
  } else {
    for (uint32_t i = 0; i < 4; i++) {
      rows[i] = VectorAt(in + 16 * i);
    }
  }
  const simde__m128 sign = simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000)));
  simde__m128 v0, v1, v2, v3, v4, v5, v6, v7, v8, v9, v10, v11, v12, v13;
  simde__m128 v22, v23, v24, v25, v26, v27, v28, v29, v30, v31;
  simde__m128 result[4];
  {
    FlushToZero flush;
    v3 = F(simde_mm_set1_epi32(0));
    v0 = rows[2];
    v12 = rows[0];
    v13 = F(simde_mm_unpackhi_epi32(I(v0), I(v12)));
    v6 = F(simde_mm_unpacklo_epi32(I(v0), I(v12)));
    v11 = rows[3];
    v10 = rows[1];
    v7 = F(simde_mm_unpackhi_epi32(I(v11), I(v10)));
    v12 = F(simde_mm_unpacklo_epi32(I(v11), I(v10)));
    v11 = F(simde_mm_unpackhi_epi32(I(v7), I(v13)));
    v10 = F(simde_mm_unpacklo_epi32(I(v7), I(v13)));
    v9 = F(simde_mm_unpackhi_epi32(I(v12), I(v6)));
    v8 = F(simde_mm_unpacklo_epi32(I(v12), I(v6)));
    v2 = F(simde_mm_shuffle_epi32(I(v10), 0x44));
    v4 = F(simde_mm_shuffle_epi32(I(v11), 0xFA));
    v1 = F(simde_mm_shuffle_epi32(I(v9), 0xFA));
    v31 = F(simde_mm_shuffle_epi32(I(v8), 0x44));
    v4 = simde_mm_mul_ps(v4, v2);
    v29 = F(simde_mm_shuffle_epi32(I(v10), 0xFA));
    v30 = F(simde_mm_shuffle_epi32(I(v9), 0x44));
    v2 = simde_mm_mul_ps(v1, v31);
    v31 = F(simde_mm_shuffle_epi32(I(v11), 0x44));
    v1 = F(simde_mm_shuffle_epi32(I(v8), 0xFA));
    v27 = F(simde_mm_shuffle_epi32(I(v10), 0x9E));
    v26 = F(simde_mm_shuffle_epi32(I(v11), 0x7B));
    v25 = F(simde_mm_shuffle_epi32(I(v8), 0x9E));
    v24 = F(simde_mm_shuffle_epi32(I(v9), 0x7B));
    v23 = F(simde_mm_shuffle_epi32(I(v9), 0x12));
    v4 = simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(v31, v29), v4), sign);
    v0 = v6;
    v5 = v7;
    v0 = simde_mm_blend_ps(v0, simde_mm_permute_ps(v13, 78), 3);
    v5 = simde_mm_blend_ps(v5, simde_mm_permute_ps(v12, 78), 12);
    v12 = simde_mm_blend_ps(v12, simde_mm_permute_ps(v7, 78), 3);
    v7 = simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(v30, v1), v2), sign);
    v13 = simde_mm_blend_ps(v13, simde_mm_permute_ps(v6, 78), 12);
    v0 = simde_mm_mul_ps(v0, v5);
    // vspltisw -1, then vslw by itself: 0x80000000 in each word.
    v1 = F(simde_mm_set1_epi32(int(0x80000000)));
    v29 = F(simde_mm_unpackhi_epi32(I(v1), I(v3)));
    v6 = F(simde_mm_shuffle_epi32(I(v7), 0x39));
    v28 = F(simde_mm_unpackhi_epi32(I(v3), I(v1)));
    v0 = simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(v12, v13), v0), sign);
    v13 = v4;
    v12 = F(simde_mm_shuffle_epi32(I(v7), 0x63));
    v1 = v6;
    v5 = F(simde_mm_shuffle_epi32(I(v13), 0x63));
    v2 = v12;
    v4 = F(simde_mm_shuffle_epi32(I(v13), 0x39));
    v31 = v5;
    v30 = v4;
    v2 = simde_mm_blend_ps(v2, simde_mm_permute_ps(v0, 147), 8);
    v1 = simde_mm_blend_ps(v1, simde_mm_permute_ps(v0, 228), 4);
    v31 = simde_mm_blend_ps(v31, simde_mm_permute_ps(v0, 57), 8);
    v30 = simde_mm_blend_ps(v30, simde_mm_permute_ps(v0, 78), 4);
    v2 = simde_mm_mul_ps(v27, v2);
    v27 = F(simde_mm_shuffle_epi32(I(v10), 0x49));
    v1 = simde_mm_mul_ps(v26, v1);
    v26 = F(simde_mm_shuffle_epi32(I(v11), 0x12));
    v31 = simde_mm_mul_ps(v25, v31);
    v25 = F(simde_mm_shuffle_epi32(I(v8), 0x49));
    v6 = simde_mm_blend_ps(v6, simde_mm_permute_ps(v0, 147), 1);
    v22 = F(simde_mm_alignr_epi8(I(v7), I(v0), 8));
    v12 = simde_mm_blend_ps(v12, simde_mm_permute_ps(v0, 78), 2);
    v30 = simde_mm_mul_ps(v24, v30);
    v5 = simde_mm_blend_ps(v5, simde_mm_permute_ps(v0, 228), 2);
    v7 = F(simde_mm_shuffle_epi32(I(v7), 0xB1));
    v4 = simde_mm_blend_ps(v4, simde_mm_permute_ps(v0, 57), 1);
    v9 = F(simde_mm_shuffle_epi32(I(v9), 0x8D));
    v2 = simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(v27, v6), v2), sign);
    v6 = F(simde_mm_unpacklo_epi32(I(v0), I(v13)));
    v1 = simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(v26, v12), v1), sign);
    v12 = F(simde_mm_shuffle_epi32(I(v10), 0x33));
    v10 = F(simde_mm_shuffle_epi32(I(v22), 0xC7));
    v7 = simde_mm_blend_ps(v7, simde_mm_permute_ps(v0, 147), 9);
    v13 = F(simde_mm_shuffle_epi32(I(v13), 0xB1));
    v31 = simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(v25, v4), v31), sign);
    // vupkd3d128 of zeros: (3.0, 3.0, 0.0, 1.0), word 0 first; only the
    // 1.0 (word 3) is used, splatted below.
    v4 = simde_mm_set_ps(3.0f, 3.0f, 0.0f, 1.0f);
    v9 = F(simde_mm_xor_si128(I(v9), I(v28)));
    v12 = F(simde_mm_xor_si128(I(v12), I(v29)));
    v8 = F(simde_mm_shuffle_epi32(I(v8), 0x33));
    v6 = F(simde_mm_shuffle_epi32(I(v6), 0xCB));
    v13 = simde_mm_blend_ps(v13, simde_mm_permute_ps(v0, 57), 9);
    v30 = simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(v23, v5), v30), sign);
    v5 = F(simde_mm_shuffle_epi32(I(v11), 0x8D));
    v8 = F(simde_mm_xor_si128(I(v8), I(v29)));
    v0 = v13;
    v13 = F(simde_mm_shuffle_epi32(I(v4), 0x0));
    v10 = simde_mm_add_ps(simde_mm_mul_ps(v12, v10), v2);
    v5 = F(simde_mm_xor_si128(I(v5), I(v28)));
    v8 = simde_mm_add_ps(simde_mm_mul_ps(v8, v6), v31);
    v7 = simde_mm_add_ps(simde_mm_mul_ps(v5, v7), v1);
    v9 = simde_mm_add_ps(simde_mm_mul_ps(v9, v0), v30);
    v0 = v13;
    // The determinant, its reciprocal (vrefp: 1 / x) refined by two Newton
    // steps, the estimate kept where the refined one is NaN.
    v11 = simde_mm_dp_ps(v10, v11, 0xFF);
    v12 = simde_mm_div_ps(simde_mm_set1_ps(1), v11);
    v0 = simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(v11, v12), v0), sign);
    v0 = simde_mm_add_ps(simde_mm_mul_ps(v12, v0), v12);
    v13 = simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(v11, v0), v13), sign);
    v11 = simde_mm_cmpeq_ps(v0, v0);
    v0 = simde_mm_add_ps(simde_mm_mul_ps(v0, v13), v0);
    v0 = F(simde_mm_or_si128(simde_mm_andnot_si128(I(v11), I(v12)),
                             simde_mm_and_si128(I(v11), I(v0))));
    result[0] = simde_mm_mul_ps(v10, v0);
    result[1] = simde_mm_mul_ps(v7, v0);
    result[2] = simde_mm_mul_ps(v8, v0);
    result[3] = simde_mm_mul_ps(v9, v0);
  }
  const uint32_t at = out & ~0xFu;
  if (uint8_t* p = RangeBytes(at, 64)) [[likely]] {
    for (uint32_t i = 0; i < 4; i++) {
      VectorToBytes(p + 16 * i, result[i]);
    }
    return;
  }
  for (uint32_t i = 0; i < 4; i++) {
    StoreVector(at + 16 * i, result[i]);
  }
}

void RotateX(uint32_t out, uint32_t in, uint32_t angle, uint32_t turn) {
  RunRotateX();
  Rotate<Axis::kX>(out, in, angle, turn);
}

void RotateY(uint32_t out, uint32_t in, uint32_t angle, uint32_t turn) {
  RunRotateY();
  Rotate<Axis::kY>(out, in, angle, turn);
}

void RotateZ(uint32_t out, uint32_t in, uint32_t angle, uint32_t turn) {
  RunRotateZ();
  Rotate<Axis::kZ>(out, in, angle, turn);
}

void ObjectInverse(uint32_t object) {
  ITC_NATIVE_RUNNING("sub_820A9BC8 ObjectInverse");
  Inverse(object + 560, object + 208);
}

namespace {

#if defined(ITC_MATRIX_NATURAL_PRODUCT)
// Vec4::Transform's product: the vector times m's rows, both natural
// (NaturalRowTimes: the same sums as RowTimes'), flush-to-zero on only
// where it could change it (FlushCannotMatter); a NaN out: the old way too
// (NaturalVectorTimes' fallback, flushing).
inline simde__m128 TransformProduct(const Rows& rows, simde__m128 vector) {
  simde__m128 result = NaturalRowTimes(vector, rows);
  if (!FlushCannotMatter(rows, vector) ||
      simde_mm_movemask_ps(simde_mm_cmpunord_ps(result, result)) != 0) [[unlikely]] {
    result = FlushedVectorTimes(vector, rows);
  }
  return result;
}
#else
// Vec4::Transform's product: the vector times m's columns (VectorOf's
// order), flush-to-zero on only where it could change it
// (FlushCannotMatter: the columns hold the rows' words).
inline simde__m128 TransformProduct(const Columns& columns, simde__m128 vector) {
  if (FlushCannotMatter(Rows{{columns.c[0], columns.c[1], columns.c[2], columns.c[3]}},
                        vector)) [[likely]] {
    return RowTimes(vector, columns);
  }
  return FlushedRowTimes(vector, columns);
}
#endif

}  // namespace

void Vec4Transform(uint32_t out, uint32_t m, uint32_t v) {
  RunVec4Transform();
  // m's rows read as vectors when in guest-order bytes (its words
  // otherwise), the four dot products gathered and stored as one vector:
  // the same reads, dpps and stores, without the words in between.
  const uint8_t* pm = RangeBytes(m, 64);
#if defined(ITC_MATRIX_NATURAL_PRODUCT)
  // m's rows and v as they are, in the natural order; m read first, then
  // v, then out stored.
  Rows rows;
  if (pm) [[likely]] {
    rows = NaturalRowsFromBytes(pm);
  } else {
    const Words mw = LoadWords(m);
    rows = NaturalRowsFromWords(mw.w);
  }
  const uint32_t vat = v & ~0xFu;
  simde__m128 vector;
  if (const uint8_t* pv = RangeBytes(vat, 16)) [[likely]] {
    vector = NaturalFromBytes(pv);
  } else {
    uint32_t w[4];
    LoadRange(vat, 4, w);
    vector = NaturalFromWords(w);
  }
  const simde__m128 result = TransformProduct(rows, vector);
  const uint32_t oat = out & ~0xFu;
  if (uint8_t* po = RangeBytes(oat, 16)) [[likely]] {
    NaturalToBytes(po, result);
    return;
  }
  uint32_t w[4];
  NaturalToWords(w, result);
  StoreRange(oat, 4, w);
#else
  Columns columns;
  if (pm) [[likely]] {
    columns = ColumnsOfRows(RowsFromBytes(pm));
  } else {
    const Words mw = LoadWords(m);
    columns = ColumnsOf(mw);
  }
  const simde__m128 vector = VectorAt(v & ~0xFu);
  StoreVector(out & ~0xFu, TransformProduct(columns, vector));
#endif
}

namespace {

// The scalar functions' steps, shared by the address versions and the host
// ones: templates over the words' access (vl::AddressWords where the
// address version went through the schema's views, guest::LoadU32 and
// StoreU32 a word; vl::GuestWords where it found the memory once;
// vl::HostWords for a host Vector or Mat4), with byte offsets (a matrix's
// m<row><column> at 16 row + 4 column).

// Vec3::SwapXZ's steps.
template <typename W>
void SwapXZSteps(const W& vector) {
  const uint32_t x = vector.U(0);
  const uint32_t z = vector.U(8);
  vector.SetU(8, x);
  vector.SetU(0, z);
}

// Matrix::InverseRotate's steps on m's words, already read (the transpose:
// all of m read before anything is written); t(i, j) is the transpose's row
// i, column j: m's row j, column i.
template <typename WV, typename WO>
void InverseRotateSteps(const Words& mw, const WV& vector, const WO& result) {
  auto t = [&mw](int i, int j) { return double(std::bit_cast<float>(mw.w[4 * j + i])); };
  const double vy = double(vector.F(4));
  const double vz = double(vector.F(8));
  const double t20z = Fmuls(vz, t(2, 0));
  const double t22z = Fmuls(vz, t(2, 2));
  // lfs then stfs of the library's 0.0: its bits.
  result.SetU(12, G::zero_bits());
  const double t11y = Fmuls(vy, t(1, 1));
  const double vx = double(vector.F(0));
  const double x0 = Fmadds(vx, t(0, 0), t20z);
  const double y0 = Fmadds(vz, t(2, 1), t11y);
  const double z0 = Fmadds(vx, t(0, 2), t22z);
  result.SetF(0, float(Fmadds(vy, t(1, 0), x0)));
  result.SetF(4, float(Fmadds(vx, t(0, 1), y0)));
  result.SetF(8, float(Fmadds(vy, t(1, 2), z0)));
}

// Vec4::Copy of a guest vector (the image's) into a host one: the words in
// order, read as Vec4Copy reads them (its memory found once).
void CopyIn(vl::Vector& to, uint32_t from) {
  vl::RunningVec4Copy();
  const vl::GuestWords source(from, 16);
  const vl::HostWords dest(&to);
  for (uint32_t i = 0; i < 16; i += 4) {
    dest.SetU(i, source.U(i));
  }
}

// Quaternion::LengthSquared's steps.
template <typename W>
float LengthSquaredSteps(const W& quaternion) {
  const double y = double(quaternion.F(4));
  const double yy = Fmuls(y, y);
  const double x = double(quaternion.F(0));
  const double z = double(quaternion.F(8));
  const double w = double(quaternion.F(12));
  const double sum = Fmadds(z, z, Fmadds(x, x, yy));
  return float(Fmadds(w, w, sum));
}

// Matrix::FromQuaternion's steps after the length.
template <typename WM, typename WQ>
void FromQuaternionSteps(const WM& matrix, const WQ& quaternion, double length_squared) {
  const double y = double(quaternion.F(4));
  const double z = double(quaternion.F(8));
  const double x = double(quaternion.F(0));
  const double w = double(quaternion.F(12));
  const double s = Fdivs(double(G::two()), length_squared);
  const double ys = Fmuls(y, s);
  const double zs = Fmuls(z, s);
  const double xs = Fmuls(x, s);
  const double yys = Fmuls(y, ys);
  const double zzs = Fmuls(z, zs);
  const double xxs = Fmuls(x, xs);
  const double wys = Fmuls(w, ys);
  const double wxs = Fmuls(w, xs);
  const double xys = Fmuls(x, ys);
  const double wzs = Fmuls(w, zs);
  const double xzs = Fmuls(x, zs);
  const double yzs = Fmuls(y, zs);
  const double yy_zz = Fadds(zzs, yys);
  const double xx_zz = Fadds(zzs, xxs);
  const double xx_yy = Fadds(yys, xxs);
  matrix.SetF(4, float(Fadds(xys, wzs)));    // m01
  matrix.SetF(8, float(Fsubs(xzs, wys)));    // m02
  matrix.SetF(32, float(Fadds(xzs, wys)));   // m20
  const double one = double(G::one());
  matrix.SetF(16, float(Fsubs(xys, wzs)));   // m10
  const double yz_wx = Fadds(yzs, wxs);
  matrix.SetF(0, float(Fsubs(one, yy_zz)));  // m00
  const double m11 = Fsubs(one, xx_zz);
  matrix.SetF(24, float(yz_wx));             // m12
  const double yz_minus_wx = Fsubs(yzs, wxs);
  matrix.SetF(20, float(m11));               // m11
  const double m22 = Fsubs(one, xx_yy);
  matrix.SetF(36, float(yz_minus_wx));       // m21
  matrix.SetF(40, float(m22));               // m22
}

// Matrix::ProjectPoint's steps. Locals named by the matrix's byte offsets.
template <typename WM, typename WP, typename WO>
void ProjectPointSteps(const WM& matrix, const WP& point, const WO& result) {
  const double py = double(point.F(4));
  const double m28 = double(matrix.F(28));
  const double w0 = Fmuls(m28, py);
  const double m20 = double(matrix.F(20));
  const double m24 = double(matrix.F(24));
  const double y0 = Fmuls(m20, py);
  const double m16 = double(matrix.F(16));
  const double z0 = Fmuls(m24, py);
  const double px = double(point.F(0));
  const double x0 = Fmuls(py, m16);
  const double m12 = double(matrix.F(12));
  const double m4 = double(matrix.F(4));
  const double m8 = double(matrix.F(8));
  const double m0 = double(matrix.F(0));
  const double pz = double(point.F(8));
  const double m44 = double(matrix.F(44));
  const double w1 = Fmadds(m12, px, w0);
  const double m36 = double(matrix.F(36));
  const double y1 = Fmadds(m4, px, y0);
  const double m32 = double(matrix.F(32));
  const double z1 = Fmadds(m8, px, z0);
  const double m60 = double(matrix.F(60));
  const double x1 = Fmadds(px, m0, x0);
  const double m40 = double(matrix.F(40));
  const double m52 = double(matrix.F(52));
  const double m48 = double(matrix.F(48));
  const double one = double(G::one());
  const double m56 = double(matrix.F(56));
  result.SetF(12, float(one));
  const double w2 = Fmadds(m44, pz, w1);
  const double y2 = Fmadds(m36, pz, y1);
  const double z2 = Fmadds(m40, pz, z1);
  const double x2 = Fmadds(m32, pz, x1);
  const double w = Fadds(w2, m60);
  const double y = Fadds(y2, m52);
  const double z = Fadds(z2, m56);
  const double x = Fadds(x2, m48);
  const double inverse = Fdivs(one, w);
  result.SetF(0, float(Fmuls(x, inverse)));
  result.SetF(4, float(Fmuls(inverse, y)));
  result.SetF(8, float(Fmuls(inverse, z)));
}

// Quaternion::XAxis's steps: `axis` the words of `out`; SetIdentity,
// FromQuaternionAndRow and ProjectPoint the address or host versions, by
// the operands' types.
template <typename WA, typename Out, typename Q, typename S>
void XAxisSteps(const WA& axis, Out& out, const Q& q, S& scratch) {
  const double one = double(G::one());
  axis.SetF(0, float(one));
  const double zero = double(G::zero());
  axis.SetF(4, float(zero));
  axis.SetF(8, float(zero));
  axis.SetF(12, float(one));
  SetIdentity(scratch);
  FromQuaternionAndRow(scratch, q);
  ProjectPoint(out, scratch, out);
}

// Quaternion::FromMatrix's steps.
template <typename WM, typename WQ>
void QuaternionFromMatrixSteps(const WM& matrix, const WQ& quaternion) {
  const double m22 = double(matrix.F(40));
  const double m00 = double(matrix.F(0));
  const double m11 = double(matrix.F(20));
  const double trace = Fadds(Fadds(m00, m22), m11);
  const double zero = double(G::zero());
  if (trace > zero) {
    const double s = double(vector_library::Sqrtf(Fadds(trace, double(G::one()))));
    const double half = double(G::half());
    quaternion.SetF(12, float(Fmuls(s, half)));
    const double m21 = double(matrix.F(36));
    const double t = Fdivs(half, s);
    const double m12 = double(matrix.F(24));
    quaternion.SetF(0, float(Fmuls(Fsubs(m12, m21), t)));
    const double m02 = double(matrix.F(8));
    const double m20 = double(matrix.F(32));
    quaternion.SetF(4, float(Fmuls(Fsubs(m20, m02), t)));
    const double m01 = double(matrix.F(4));
    const double m10 = double(matrix.F(16));
    quaternion.SetF(8, float(Fmuls(Fsubs(m01, m10), t)));
    return;
  }
  // The largest diagonal element i (j and k the next two); q's x, y and z
  // in a table on the original's stack that first held the next indices.
  uint32_t q[3] = {1, 2, 0};
  int i = 0;
  if (m11 > m00) {
    i = 1;
  }
  if (m22 > double(matrix.F(20 * uint32_t(i)))) {
    i = 2;
  }
  const int j = int(q[i]);
  const int k = int(q[j]);
  auto at = [&matrix](int row, int column) {
    return double(matrix.F(uint32_t(16 * row + 4 * column)));
  };
  const double mii = at(i, i);
  const double mjj = at(j, j);
  const double mkk = at(k, k);
  const double r = Fsubs(mii, Fadds(mkk, mjj));
  double s = double(vector_library::Sqrtf(Fadds(r, double(G::one()))));
  const bool s_zero = s == zero;
  const double half = double(G::half());
  q[i] = std::bit_cast<uint32_t>(float(Fmuls(s, half)));
  if (!s_zero) {
    s = Fdivs(half, s);
  }
  const double mjk = at(j, k);
  const double mkj = at(k, j);
  quaternion.SetF(12, float(Fmuls(Fsubs(mjk, mkj), s)));
  const double mij = at(i, j);
  const double mji = at(j, i);
  const double sum_ij = Fadds(mji, mij);
  const double mki = at(k, i);
  const double mik = at(i, k);
  const double sum_ik = Fadds(mki, mik);
  q[j] = std::bit_cast<uint32_t>(float(Fmuls(sum_ij, s)));
  q[k] = std::bit_cast<uint32_t>(float(Fmuls(sum_ik, s)));
  quaternion.SetU(0, q[0]);
  quaternion.SetU(4, q[1]);
  quaternion.SetU(8, q[2]);
}

// Quaternion::Multiply's steps: every load before the first store.
template <typename WA, typename WB, typename WO>
void QuaternionMultiplySteps(const WA& qa, const WB& qb, const WO& product) {
  const double aw = double(qa.F(12));
  const double by = double(qb.F(4));
  const double bw = double(qb.F(12));
  double f5 = Fmuls(by, aw);
  const double az = double(qa.F(8));
  const double ax = double(qa.F(0));
  double f4 = Fmuls(az, bw);
  const double bx = double(qb.F(0));
  double f6 = Fmuls(ax, bw);
  double f3 = Fmuls(bx, ax);
  const double ay = double(qa.F(4));
  const double bz = double(qb.F(8));
  f5 = Fmadds(az, bx, f5);
  f4 = Fmadds(by, ax, f4);
  f6 = Fmadds(bx, aw, f6);
  f3 = Fmsubs(aw, bw, f3);
  const double f0 = Fmadds(bw, ay, f5);
  const double f12 = Fmadds(aw, bz, f4);
  f6 = Fmadds(bz, ay, f6);
  f5 = Fnmsubs(by, ay, f3);
  product.SetF(4, float(Fnmsubs(ax, bz, f0)));
  product.SetF(8, float(Fnmsubs(bx, ay, f12)));
  product.SetF(0, float(Fnmsubs(by, az, f6)));
  product.SetF(12, float(Fnmsubs(az, bz, f5)));
}

// Quaternion::FromAxisAngle's sine and cosine: in the original's stack
// (`at` and +4, stored by SinCos and read back with lfs) or held on the
// host (the same floats).
struct GuestSinCos {
  uint32_t at;
  double SinCos(double x) { return matrix_math::SinCos(x, at, at + 4); }
  double Sine() const { return Lfs(at); }
  double Cosine() const { return Lfs(at + 4); }
};
struct HostSinCos {
  float sine = 0, cosine = 0;
  double SinCos(double x) { return matrix_math::SinCos(x, sine, cosine); }
  double Sine() const { return double(sine); }
  double Cosine() const { return double(cosine); }
};

// Quaternion::FromAxisAngle's steps; what the original leaves in f1.
template <typename WQ, typename WA, typename S>
double FromAxisAngleSteps(const WQ& quaternion, const WA& axis, double angle, S scratch) {
  const double zero = double(G::zero());
  if (angle == zero) {
    quaternion.SetF(0, float(zero));
    quaternion.SetF(4, float(zero));
    quaternion.SetF(8, float(zero));
    quaternion.SetF(12, float(double(G::one())));
    return angle;
  }
  const double cosine = scratch.SinCos(Fmuls(angle, double(G::half())));
  const double s = scratch.Sine();
  quaternion.SetF(0, float(Fmuls(double(axis.F(0)), s)));
  quaternion.SetF(4, float(Fmuls(double(axis.F(4)), s)));
  const double z = double(axis.F(8));
  const double c = scratch.Cosine();
  const double zs = Fmuls(z, s);
  quaternion.SetF(12, float(c));
  quaternion.SetF(8, float(zs));
  return cosine;
}

// Quaternion::NormalizeSelf's steps.
template <typename W>
void NormalizeSelfSteps(const W& quaternion) {
  const double y = double(quaternion.F(4));
  const double yy = Fmuls(y, y);
  const double x = double(quaternion.F(0));
  const double z = double(quaternion.F(8));
  const double w = double(quaternion.F(12));
  const double sum = Fmadds(w, w, Fmadds(z, z, Fmadds(x, x, yy)));
  const double length = double(float(std::sqrt(sum)));
  const double inverse = Fdivs(double(G::one()), length);
  quaternion.SetF(0, float(Fmuls(x, inverse)));
  quaternion.SetF(12, float(Fmuls(w, inverse)));
  quaternion.SetF(4, float(Fmuls(y, inverse)));
  quaternion.SetF(8, float(Fmuls(z, inverse)));
}

// SinCos's steps: the sine stored, then the cosine.
template <typename StoreSine, typename StoreCosine>
double SinCosSteps(double angle, StoreSine store_sine, StoreCosine store_cosine) {
  store_sine(float(c_runtime::Sin(angle)));
  const double c = c_runtime::Cos(angle);
  store_cosine(float(c));
  return c;
}

}  // namespace

void Vec3SwapXZ(uint32_t v) {
  RunVec3SwapXZ();
  SwapXZSteps(vl::AddressWords(v));
}

void SetWsToOne(uint32_t m) {
  ITC_NATIVE_RUNNING("sub_8209B038 SetWsToOne");
  const uint32_t one = G::one_bits();
  const Matrix matrix(m);
  guest::StoreU32(matrix.m03_address(), one);
  guest::StoreU32(matrix.m13_address(), one);
  guest::StoreU32(matrix.m23_address(), one);
  guest::StoreU32(matrix.m33_address(), one);
}

void MultiplyUnaligned(uint32_t out, uint32_t a, uint32_t b) {
  RunMultiplyUnaligned();
  bool note_a, note_b, note_out;
  Operands operands;
  operands.b = NotedRangeBytes(b, 64, &note_b);
  operands.a = NotedRangeBytes(a, 64, &note_a);
  operands.out = NotedRangeBytes(out, 64, &note_out);
  if (note_a) [[unlikely]] {
    ITC_NOTE_HOST_HELPER(a, false);
  }
  if (note_b) [[unlikely]] {
    ITC_NOTE_HOST_HELPER(b, false);
  }
  if (note_out) [[unlikely]] {
    ITC_NOTE_HOST_HELPER(out, true);
  }
  MultiplyAt(out, a, b, operands);
}

void MultiplyReversed(uint32_t out, uint32_t a, uint32_t b) {
  RunMultiplyReversed();
  MultiplyUnaligned(out, b, a);
}

void InverseRotate(uint32_t out, uint32_t m, uint32_t v) {
  RunInverseRotate();
  // The transpose first (all of m read before anything is written).
  const Words mw = LoadWords(m);
  InverseRotateSteps(mw, vl::AddressWords(v), vl::AddressWords(out));
}

void Set(uint32_t out, uint32_t in) {
  RunSet();
  for (uint32_t row = 0; row < 64; row += 16) {
    vector_library::Vec4Copy(out + row, in + row);
  }
}

void SetIdentity(uint32_t out) {
  RunSetIdentity();
  Set(out, G::identity_address());
}

void FromQuaternion(uint32_t out, uint32_t q) {
  RunFromQuaternion();
  const double length_squared = double(QuaternionLengthSquared(q));
  // q's and out's memory found once (a rigid body's orientation and its
  // matrix, bytes fields of a host owner, are its callers' most), read and
  // written word by word in place in the same order: all of q's loads come
  // before out's first store, so an out over q sees what it did before.
  const vl::GuestWords quaternion(q, 16);
  // The nine words written run to m22 (+40).
  const vl::GuestWords matrix(out, 44);
  FromQuaternionSteps(matrix, quaternion, length_squared);
}

void FromQuaternionAndRow(uint32_t out, uint32_t q) {
  RunFromQuaternionAndRow();
  FromQuaternion(out, q);
  vector_library::Vec4Copy(Matrix(out).m30_address(), G::fourth_row_address());
}

void QuaternionXAxis(uint32_t out, uint32_t q, uint32_t scratch) {
  RunQuaternionXAxis();
  XAxisSteps(vl::AddressWords(out), out, q, scratch);
}

float QuaternionLengthSquared(uint32_t q) {
  RunQuaternionLengthSquared();
  // Found once, as FromQuaternion's (a read only).
  return LengthSquaredSteps(vl::GuestWords(q, 16));
}

void ProjectPoint(uint32_t out, uint32_t m, uint32_t p) {
  RunProjectPoint();
  ProjectPointSteps(vl::AddressWords(m), vl::AddressWords(p), vl::AddressWords(out));
}

void QuaternionFromMatrix(uint32_t out, uint32_t m) {
  RunQuaternionFromMatrix();
  QuaternionFromMatrixSteps(vl::AddressWords(m), vl::AddressWords(out));
}

void QuaternionMultiply(uint32_t out, uint32_t a, uint32_t b) {
  RunQuaternionMultiply();
  // Each operand's memory found once (b is most often a rigid body's
  // orientation, a host owner's bytes field), read and written in place in
  // the same order: every load comes before the first store, so an out over
  // a or b sees what it did before.
  const vl::GuestWords qa(a, 16);
  const vl::GuestWords qb(b, 16);
  const vl::GuestWords product(out, 16);
  QuaternionMultiplySteps(qa, qb, product);
}

double QuaternionFromAxisAngle(uint32_t out, uint32_t axis, double angle,
                               uint32_t scratch) {
  RunQuaternionFromAxisAngle();
  return FromAxisAngleSteps(vl::AddressWords(out), vl::AddressWords(axis), angle,
                            GuestSinCos{scratch});
}

void QuaternionNormalizeSelf(uint32_t q) {
  RunQuaternionNormalizeSelf();
  // q's memory found once (a rigid body's orientation, its callers' most),
  // read and written in place in the same order.
  NormalizeSelfSteps(vl::GuestWords(q, 16));
}

double SinCos(double angle, uint32_t sine, uint32_t cosine) {
  RunSinCos();
  return SinCosSteps(
      angle, [sine](float v) { MatrixMathFloat(sine).set_value(v); },
      [cosine](float v) { MatrixMathFloat(cosine).set_value(v); });
}

// --- Host-order overloads: the same steps on HostWords ---

void Multiply(vl::Mat4& out, const vl::Mat4& a, const vl::Mat4& b) {
  RunMultiply();
  // All of a and b read (b first, as MultiplyAt) before out is written.
  uint32_t bw[16], aw[16], product[16];
  std::memcpy(bw, &b, 64);
  std::memcpy(aw, &a, 64);
  MultiplyWords(product, aw, bw);
  std::memcpy(&out, product, 64);
}

void Multiply(vl::Mat4& out, const vl::Mat4& a, const vl::Mat4& b, const MultiplyIds& ids,
              uint32_t caller) {
  Multiply(out, a, b);
  interpolation::BlendState_OnMultiply({ids.out, out}, {ids.a, a}, {ids.b, b}, caller);
}

void Copy(vl::Mat4& dst, const vl::Mat4& src) {
  RunCopy();
  // Two host matrices are the same object or apart: the five passes leave a
  // plain copy (as the address version's apart case).
  std::memmove(&dst, &src, 64);
}

void Copy(vl::Mat4& dst, const vl::Mat4& src, const CopyIds& ids, uint32_t caller) {
  Copy(dst, src);
  interpolation::BlendState_OnCopy({ids.dst, dst}, {ids.src, src}, caller);
}

void RotateX(vl::Mat4& out, const vl::Mat4& in, float angle, vl::Mat4& turn,
             const RotateIds& ids) {
  RunRotateX();
  Rotate<Axis::kX>(out, in, angle, turn, ids);
}

void RotateY(vl::Mat4& out, const vl::Mat4& in, float angle, vl::Mat4& turn,
             const RotateIds& ids) {
  RunRotateY();
  Rotate<Axis::kY>(out, in, angle, turn, ids);
}

void RotateZ(vl::Mat4& out, const vl::Mat4& in, float angle, vl::Mat4& turn,
             const RotateIds& ids) {
  RunRotateZ();
  Rotate<Axis::kZ>(out, in, angle, turn, ids);
}

void MultiplyReversed(vl::Mat4& out, const vl::Mat4& a, const vl::Mat4& b) {
  RunMultiplyReversed();
  RunMultiplyUnaligned();
  // MultiplyUnaligned(out, b, a): a read first (its b), then b.
  uint32_t bw[16], aw[16], product[16];
  std::memcpy(aw, &a, 64);
  std::memcpy(bw, &b, 64);
  MultiplyWords(product, bw, aw);
  std::memcpy(&out, product, 64);
}

void Vec4Transform(vl::Vector& out, const vl::Mat4& m, const vl::Vector& v) {
  RunVec4Transform();
  // m read first, then v, then out stored (out may be v).
  uint32_t mw[16], vw[4], ow[4];
  std::memcpy(mw, &m, 64);
  std::memcpy(vw, &v, 16);
#if defined(ITC_MATRIX_NATURAL_PRODUCT)
  NaturalToWords(ow, TransformProduct(NaturalRowsFromWords(mw), NaturalFromWords(vw)));
#else
  const simde__m128 result =
      TransformProduct(ColumnsOfRows(RowsFromWords(mw)), VectorOf(vw[0], vw[1], vw[2], vw[3]));
  for (int i = 0; i < 4; i++) {
    ow[i] = WordOf(result, i);
  }
#endif
  std::memcpy(&out, ow, 16);
}

void Vec3SwapXZ(vl::Vector& v) {
  RunVec3SwapXZ();
  SwapXZSteps(vl::HostWords(&v));
}

void InverseRotate(vl::Vector& out, const vl::Mat4& m, const vl::Vector& v) {
  RunInverseRotate();
  Words mw;
  std::memcpy(mw.w, &m, 64);
  InverseRotateSteps(mw, vl::HostWords(&v), vl::HostWords(&out));
}

void Set(vl::Mat4& out, const vl::Mat4& in) {
  RunSet();
  for (int row = 0; row < 4; row++) {
    vl::Vec4Copy(out.r[row], in.r[row]);
  }
}

void SetIdentity(vl::Mat4& out) {
  RunSetIdentity();
  RunSet();
  for (uint32_t row = 0; row < 4; row++) {
    CopyIn(out.r[row], G::identity_address() + 16 * row);
  }
}

void FromQuaternion(vl::Mat4& out, const vl::Vector& q) {
  RunFromQuaternion();
  const double length_squared = double(QuaternionLengthSquared(q));
  FromQuaternionSteps(vl::HostWords(&out), vl::HostWords(&q), length_squared);
}

void FromQuaternionAndRow(vl::Mat4& out, const vl::Vector& q) {
  RunFromQuaternionAndRow();
  FromQuaternion(out, q);
  CopyIn(out.r[3], G::fourth_row_address());
}

void QuaternionXAxis(vl::Vector& out, const vl::Vector& q) {
  RunQuaternionXAxis();
  vl::Mat4 scratch;
  XAxisSteps(vl::HostWords(&out), out, q, scratch);
}

float QuaternionLengthSquared(const vl::Vector& q) {
  RunQuaternionLengthSquared();
  return LengthSquaredSteps(vl::HostWords(&q));
}

void ProjectPoint(vl::Vector& out, const vl::Mat4& m, const vl::Vector& p) {
  RunProjectPoint();
  ProjectPointSteps(vl::HostWords(&m), vl::HostWords(&p), vl::HostWords(&out));
}

void QuaternionFromMatrix(vl::Vector& out, const vl::Mat4& m) {
  RunQuaternionFromMatrix();
  QuaternionFromMatrixSteps(vl::HostWords(&m), vl::HostWords(&out));
}

void QuaternionMultiply(vl::Vector& out, const vl::Vector& a, const vl::Vector& b) {
  RunQuaternionMultiply();
  QuaternionMultiplySteps(vl::HostWords(&a), vl::HostWords(&b), vl::HostWords(&out));
}

double QuaternionFromAxisAngle(vl::Vector& out, const vl::Vector& axis, double angle) {
  RunQuaternionFromAxisAngle();
  return FromAxisAngleSteps(vl::HostWords(&out), vl::HostWords(&axis), angle, HostSinCos{});
}

void QuaternionNormalizeSelf(vl::Vector& q) {
  RunQuaternionNormalizeSelf();
  NormalizeSelfSteps(vl::HostWords(&q));
}

double SinCos(double angle, float& sine, float& cosine) {
  RunSinCos();
  return SinCosSteps(
      angle, [&sine](float v) { sine = v; }, [&cosine](float v) { cosine = v; });
}

namespace {

// The static set-ups' body: `diagonal` the word on the diagonal (the bits
// of the image's .rdata 0.0 or 1.0), 0.0's bits off it.
int32_t StaticMatrixInit(uint32_t sp, uint32_t matrix, uint32_t diagonal,
                         uint32_t exit_function, const c_runtime::AtexitCall& call) {
  const uint32_t f = sp - 304;
  for (uint32_t i = 0; i < 16; i++) {
    // lfs then stfs: the bits as the translated code keeps them.
    const bool on_diagonal = i % 5 == 0;
    guest::StoreU32(f + 160 + 4 * i,
                    on_diagonal ? diagonal : G::zero_bits());
  }
  uint32_t from[16];
  for (uint32_t i = 0; i < 16; i++) {
    from[i] = f + 220 - 4 * i;
  }
  // The arguments past r10 (the 8th to the 16th pointers) at +84 to +148.
  for (uint32_t i = 0; i < 9; i++) {
    guest::StoreU32(f + 84 + 8 * i, from[7 + i]);
  }
  camera_modes::MatrixFromFloats(matrix, from);
  return c_runtime::AtexitFrom(exit_function, call);
}

}  // namespace

int32_t ZeroMatrixStaticInit(uint32_t sp, const c_runtime::AtexitCall& call) {
  ITC_NATIVE_RUNNING("sub_825D8F88 ZeroMatrix::StaticInit");
  return StaticMatrixInit(sp, G::zero_matrix_address(), G::zero_bits(), 0x825DACA0, call);
}

int32_t IdentityMatrixStaticInit(uint32_t sp, const c_runtime::AtexitCall& call) {
  ITC_NATIVE_RUNNING("sub_825D9060 IdentityMatrix::StaticInit");
  return StaticMatrixInit(sp, G::identity_matrix_address(), G::one_bits(), 0x825DAC98,
                          call);
}

void ZeroMatrixExit() { ITC_NATIVE_RUNNING("sub_825DACA0 ZeroMatrix's clean-up"); }

void IdentityMatrixExit() { ITC_NATIVE_RUNNING("sub_825DAC98 IdentityMatrix's clean-up"); }

}  // namespace matrix_math
