// roundevenf and roundeven (C23) for Windows' build for older CPUs
// (itc-compat, docs/archived_docs/windows.md, "Older CPUs"): without SSE4.1's roundss the
// compiler calls them for __builtin_roundeven (simde's _mm_round_ps to
// nearest), and Microsoft's C runtime has neither. Exact, and independent of
// the rounding mode the game sets: truncation (cvttss2si), then the
// remainder compared with one half, ties to the even neighbor.

#include <cmath>
#include <cstdint>

extern "C" float roundevenf(float x) {
  const float a = std::fabs(x);
  if (!(a < 8388608.0f)) {  // 2^23 on: already whole (or infinity, NaN)
    return x;
  }
  int32_t t = int32_t(a);
  const float rest = a - float(t);  // exact below 2^23
  if (rest > 0.5f || (rest == 0.5f && (t & 1))) {
    t++;
  }
  return std::copysign(float(t), x);
}

extern "C" double roundeven(double x) {
  const double a = std::fabs(x);
  if (!(a < 4503599627370496.0)) {  // 2^52 on
    return x;
  }
  int64_t t = int64_t(a);
  const double rest = a - double(t);
  if (rest > 0.5 || (rest == 0.5 && (t & 1))) {
    t++;
  }
  return std::copysign(double(t), x);
}
