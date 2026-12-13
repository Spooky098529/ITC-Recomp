// A double-precision fused multiply-add without an FMA instruction, exact
// (the same double as std::fma) under two conditions the caller checks
// (base::Fma, base/fmadds.h): rounding to nearest, and every operand zero or
// with an exponent in [-400, 400], so no step overflows, underflows or meets
// a denormal (flushing then changes nothing). Boldo and Melquiond's
// algorithm ("Emulation of FMA and correctly rounded sums: proved algorithms
// using rounding to odd", IEEE Transactions on Computers, 2008): the product
// split exactly into two doubles (Dekker's TwoProduct, Veltkamp's split), the
// high part added to c exactly (Knuth's TwoSum), the two low parts added
// rounded to odd, then the last sum rounded to nearest. About 30 plain
// operations, against the C runtime's software fma's hundreds of cycles on
// CPUs without FMA (AMD's K10; and Windows' builds, which don't target FMA,
// call the C runtime's on every CPU). Checked bit for bit against the FMA
// instruction (tools/fma_check.cpp).

#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

namespace base {
namespace fma_detail {

// The exponent's range the emulation takes, [-400, 400]: |x| in
// [2^-400, 2^401). Compared as floats, in the float registers (no move to
// an integer register to read the exponent); false for NaN and infinity.
inline bool InRange(double x) {
  const double m = std::fabs(x);
  return m >= 0x1p-400 && m < 0x1p401;
}

[[gnu::always_inline]] inline double Emulated(double a, double b, double c) {
#pragma clang fp contract(off)
  // The product exactly: uh + ul = a * b.
  constexpr double kSplit = 134217729.0;  // 2^27 + 1
  const double ac = kSplit * a;
  const double ah = ac - (ac - a);
  const double al = a - ah;
  const double bc = kSplit * b;
  const double bh = bc - (bc - b);
  const double bl = b - bh;
  const double uh = a * b;
  const double ul = ((ah * bh - uh) + ah * bl + al * bh) + al * bl;
  // c + uh exactly: th + tl.
  const double th = c + uh;
  const double tb = th - c;
  const double tl = (c - (th - tb)) + (uh - tb);
  // tl + ul rounded to odd: rounded to nearest, then, when inexact with an
  // even last bit, moved one unit toward the exact sum.
  double v = tl + ul;
  const double vb = v - tl;
  const double ve = (tl - (v - vb)) + (ul - vb);
  if (ve != 0.0) {
    uint64_t bits;
    std::memcpy(&bits, &v, 8);
    if ((bits & 1) == 0) {
      bits += ((ve > 0.0) == (v > 0.0)) ? 1 : uint64_t(-1);
      std::memcpy(&v, &bits, 8);
    }
  }
  return th + v;
}

// a x b + c for floats, rounded once to a float: the product exact in a
// double, the sum rounded to odd in a double (29 bits to spare), then to a
// float (Boldo and Melquiond: rounding to odd, then to nearest in a
// precision at least two bits smaller, rounds correctly). Rounding to
// nearest; the caller keeps denormals and infinities away.
inline double FloatSumToOdd(float a, float b, float c) {
#pragma clang fp contract(off)
  const double p = double(a) * double(b);
  const double dc = double(c);
  double s = p + dc;
  const double sb = s - p;
  const double se = (p - (s - sb)) + (dc - sb);
  if (se != 0.0) {
    uint64_t bits;
    std::memcpy(&bits, &s, 8);
    if ((bits & 1) == 0) {
      bits += ((se > 0.0) == (s > 0.0)) ? 1 : uint64_t(-1);
      std::memcpy(&s, &bits, 8);
    }
  }
  return s;
}

}  // namespace fma_detail
}  // namespace base
