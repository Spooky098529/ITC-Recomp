// Checks base::Fma (src/base/fma.cpp), its path for CPUs without FMA
// (fma_detail::Checked, with the float-operand shortcut) and its emulation
// (src/base/fma_emulated.h) bit for bit against the FMA instruction, on
// random operands, special values and crafted near-ties (a x b at half a
// unit of c's last place). Linux, a CPU with FMA:
//   clang++ -std=c++20 -O2 -march=x86-64-v2 -frounding-math -Iitc_recomp/src \
//     itc_recomp/tools/fma_check.cpp itc_recomp/src/base/fma.cpp -o fma_check
//   ./fma_check [millions per kind, default 50]
#include "base/fma_emulated.h"
#include "base/fmadds.h"

#include <bit>
#include <cfloat>
#include <cinttypes>
#include <cfenv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <immintrin.h>
#include <random>

__attribute__((target("fma"))) static double Hardware(double a, double b, double c) {
  return _mm_cvtsd_f64(_mm_fmadd_sd(_mm_set_sd(a), _mm_set_sd(b), _mm_set_sd(c)));
}

__attribute__((target("fma"))) static float HardwareF(float a, float b, float c) {
  return _mm_cvtss_f32(_mm_fmadd_ss(_mm_set_ss(a), _mm_set_ss(b), _mm_set_ss(c)));
}

static std::mt19937_64 rng(12345);

// A double with a random sign, mantissa and an exponent in [lo, hi].
static double Random(int lo, int hi) {
  const uint64_t mantissa = rng() & ((uint64_t(1) << 52) - 1);
  const uint64_t e = uint64_t(1023 + lo + int(rng() % uint64_t(hi - lo + 1)));
  return std::bit_cast<double>((rng() & (uint64_t(1) << 63)) | e << 52 | mantissa);
}

static uint64_t g_checked = 0, g_bad = 0;

static void Check(double a, double b, double c, bool emulation_too) {
  const double want = Hardware(a, b, c);
  const double got = base::Fma(a, b, c);
  g_checked++;
  const bool both_nan = std::isnan(want) && std::isnan(got);
  if (!both_nan && std::bit_cast<uint64_t>(want) != std::bit_cast<uint64_t>(got)) {
    if (g_bad++ < 10) {
      std::printf("Fma(%a, %a, %a) = %a, want %a\n", a, b, c, got, want);
    }
  }
  const double k = base::fma_detail::Checked(a, b, c);
  if (!(std::isnan(want) && std::isnan(k)) &&
      std::bit_cast<uint64_t>(want) != std::bit_cast<uint64_t>(k)) {
    if (g_bad++ < 10) {
      std::printf("Checked(%a, %a, %a) = %a, want %a\n", a, b, c, k, want);
    }
  }
  if (emulation_too) {
    const double e = base::fma_detail::Emulated(a, b, c);
    if (std::bit_cast<uint64_t>(want) != std::bit_cast<uint64_t>(e)) {
      if (g_bad++ < 10) {
        std::printf("Emulated(%a, %a, %a) = %a, want %a\n", a, b, c, e, want);
      }
    }
  }
}

int main(int argc, char** argv) {
  const uint64_t n = (argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 50) * 1000000;
  // Random operands in the emulation's range, close in size and far apart.
  for (uint64_t i = 0; i < n; i++) {
    Check(Random(-60, 60), Random(-60, 60), Random(-120, 120), true);
    Check(Random(-400, 400), Random(-400, 400), Random(-400, 400), true);
  }
  // Cancellation: c near -(a x b).
  for (uint64_t i = 0; i < n; i++) {
    const double a = Random(-200, 200), b = Random(-200, 200);
    const double p = a * b;
    const double c = -p + Random(-30, 30) * std::ldexp(std::fabs(p), -52) * double(rng() % 3);
    if (base::fma_detail::InRange(c)) {
      Check(a, b, c, true);
    }
    Check(a, b, -p, true);
  }
  // Near-ties: a x b about half a unit of c's last place, and exactly.
  for (uint64_t i = 0; i < n; i++) {
    const double c = Random(-100, 100);
    int e;
    std::frexp(c, &e);
    const double half = std::ldexp(1.0, e - 54);  // half an ulp of c
    const double a = Random(-20, 20);
    double b = half / a;
    for (int k = -2; k <= 2; k++) {
      Check(a, std::nextafter(b, k < 0 ? -INFINITY : INFINITY) * (k == 0 ? 1.0 : 1.0), c, true);
      b = std::nextafter(b, INFINITY);
    }
    // Exact products of small integers times a power of two at half an ulp.
    const double ia = double(1 + rng() % 4096), ib = double(1 + rng() % 4096);
    Check(ia * std::ldexp(1.0, e - 54 - 24), ib, c, true);
    Check(ia, -ib * std::ldexp(1.0, e - 54 - 24), c, true);
  }
  // Float operands widened to doubles (Checked's shortcut), with c any
  // double, near a x b's ties and cancelling it; then in each directed
  // rounding mode (the shortcut holds in all of them; Checked's other paths
  // read FloatMode, which this program doesn't set, so only floats there).
  auto float_cases = [](uint64_t count) {
    for (uint64_t i = 0; i < count; i++) {
      const double a = double(float(Random(-60, 60))), b = double(float(Random(-60, 60)));
      Check(a, b, Random(-150, 150), false);
      Check(a, b, -(a * b), false);
      const double p = a * b;  // exact
      Check(a, b, -p + std::ldexp(std::fabs(p), -53) * double(int(rng() % 5) - 2), false);
      Check(a, b, std::nextafter(-p, INFINITY) * 0x1p-30, false);
    }
  };
  float_cases(n);
  for (int mode : {FE_UPWARD, FE_DOWNWARD, FE_TOWARDZERO}) {
    std::fesetround(mode);
    float_cases(n / 4);
    std::fesetround(FE_TONEAREST);
  }
  // base::Fma alone over everything else: zeros, denormals, infinities,
  // NaNs, huge and tiny values (it falls back to std::fma there).
  const double specials[] = {0.0, -0.0, 1.0, -1.0, DBL_MIN, -DBL_MIN, DBL_TRUE_MIN, -DBL_TRUE_MIN,
                             DBL_MAX, -DBL_MAX, INFINITY, -INFINITY, NAN, 0x1p-401, 0x1p400,
                             0x1.fffffffffffffp400, 0x1p401, 0x1p-400, 3.0, 1e300, 1e-300};
  for (double a : specials) {
    for (double b : specials) {
      for (double c : specials) {
        Check(a, b, c, false);
      }
      for (int i = 0; i < 1000; i++) {
        Check(a, b, Random(-1022, 1023), false);
        Check(a, Random(-1022, 1023), b, false);
      }
    }
  }
  for (uint64_t i = 0; i < n / 10; i++) {
    Check(Random(-1022, 1023), Random(-1022, 1023), Random(-1022, 1023), false);
  }
  // The float overload against the float FMA (vfmadd231ss).
  for (uint64_t i = 0; i < n; i++) {
    auto rf = [](int lo, int hi) { return float(Random(lo, hi)); };
    float a = rf(-40, 40), b = rf(-40, 40), c = rf(-80, 80);
    if (i & 1) {
      c = -a * b * (1.0f + float(int(rng() % 5) - 2) * 0x1p-24f);
    }
    const float want = HardwareF(a, b, c);
    const float got = base::Fma(a, b, c);
    g_checked++;
    if (std::bit_cast<uint32_t>(want) != std::bit_cast<uint32_t>(got) && g_bad++ < 10) {
      std::printf("Fma(%a, %a, %a) = %a, want %a (float)\n", a, b, c, got, want);
    }
  }
  std::printf("%" PRIu64 " checked, %" PRIu64 " differ\n", g_checked, g_bad);
  return g_bad != 0;
}
