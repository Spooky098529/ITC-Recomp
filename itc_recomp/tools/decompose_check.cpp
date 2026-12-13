// Checks interpolation::ScaledTransformFromWorldMatrix (src/interpolation/
// transform.cpp, four floats at a time since 2026-12-13) bit for bit
// against the scalar version it replaced (copied below), on world matrices
// made from random rotations, scales and positions, perturbed ones near its
// tolerances, and garbage (zeros, NaNs, infinities, mirrored rows); then
// times both. Linux:
//   clang++ -std=c++20 -O2 -march=x86-64-v2 -Iitc_recomp/src/interpolation \
//     itc_recomp/tools/decompose_check.cpp itc_recomp/src/interpolation/transform.cpp \
//     -o decompose_check
//   ./decompose_check [millions, default 20]
#include "transform.h"

#include <bit>
#include <chrono>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <random>

using namespace interpolation;

namespace old {

using Matrix3 = std::array<std::array<float, 3>, 3>;

Matrix3 RotationOf(const Matrix4& m) {
  Matrix3 r;
  for (int i = 0; i < 3; i++) {
    for (int j = 0; j < 3; j++) {
      r[i][j] = m[i * 4 + j];
    }
  }
  return r;
}

bool IsRotation(const Matrix3& r) {
  constexpr float kTolerance = 0.01f;
  for (int i = 0; i < 3; i++) {
    for (int j = i; j < 3; j++) {
      float dot = r[i][0] * r[j][0] + r[i][1] * r[j][1] + r[i][2] * r[j][2];
      float expected = i == j ? 1.0f : 0.0f;
      if (!(std::abs(dot - expected) < kTolerance)) {
        return false;
      }
    }
  }
  float determinant = r[0][0] * (r[1][1] * r[2][2] - r[1][2] * r[2][1]) -
                      r[0][1] * (r[1][0] * r[2][2] - r[1][2] * r[2][0]) +
                      r[0][2] * (r[1][0] * r[2][1] - r[1][1] * r[2][0]);
  return determinant > 0;
}

Quaternion QuaternionFromRotation(const Matrix3& m) {
  Quaternion q;
  float trace = m[0][0] + m[1][1] + m[2][2];
  if (trace > 0) {
    float s = 0.5f / std::sqrt(trace + 1.0f);
    q.w = 0.25f / s;
    q.x = (m[2][1] - m[1][2]) * s;
    q.y = (m[0][2] - m[2][0]) * s;
    q.z = (m[1][0] - m[0][1]) * s;
  } else if (m[0][0] > m[1][1] && m[0][0] > m[2][2]) {
    float s = 2.0f * std::sqrt(1.0f + m[0][0] - m[1][1] - m[2][2]);
    q.w = (m[2][1] - m[1][2]) / s;
    q.x = 0.25f * s;
    q.y = (m[0][1] + m[1][0]) / s;
    q.z = (m[0][2] + m[2][0]) / s;
  } else if (m[1][1] > m[2][2]) {
    float s = 2.0f * std::sqrt(1.0f + m[1][1] - m[0][0] - m[2][2]);
    q.w = (m[0][2] - m[2][0]) / s;
    q.x = (m[0][1] + m[1][0]) / s;
    q.y = 0.25f * s;
    q.z = (m[1][2] + m[2][1]) / s;
  } else {
    float s = 2.0f * std::sqrt(1.0f + m[2][2] - m[0][0] - m[1][1]);
    q.w = (m[1][0] - m[0][1]) / s;
    q.x = (m[0][2] + m[2][0]) / s;
    q.y = (m[1][2] + m[2][1]) / s;
    q.z = 0.25f * s;
  }
  return q;
}

std::optional<Transform> TransformFromWorldMatrix(const Matrix4& m) {
  Matrix3 rotation = RotationOf(m);
  if (!IsRotation(rotation)) {
    return std::nullopt;
  }
  return Transform{QuaternionFromRotation(rotation), {m[12], m[13], m[14]}};
}

std::optional<ScaledTransform> ScaledTransformFromWorldMatrix(const Matrix4& m) {
  constexpr float kTolerance = 1e-3f;
  if (!(std::abs(m[3]) < kTolerance && std::abs(m[7]) < kTolerance &&
        std::abs(m[11]) < kTolerance && std::abs(m[15] - 1) < kTolerance)) {
    return std::nullopt;
  }
  ScaledTransform out;
  Matrix4 unscaled = m;
  for (int i = 0; i < 3; i++) {
    float length = std::sqrt(m[i * 4] * m[i * 4] + m[i * 4 + 1] * m[i * 4 + 1] +
                             m[i * 4 + 2] * m[i * 4 + 2]);
    if (!(length > 1e-6f)) {
      return std::nullopt;
    }
    out.scale[i] = length;
    for (int j = 0; j < 3; j++) {
      unscaled[i * 4 + j] /= length;
    }
  }
  std::optional<Transform> transform = TransformFromWorldMatrix(unscaled);
  if (!transform) {
    return std::nullopt;
  }
  out.transform = *transform;
  return out;
}

}  // namespace old

static std::mt19937_64 rng(12345);
static float Uniform(float lo, float hi) {
  return lo + (hi - lo) * float(double(rng() >> 11) * 0x1p-53);
}

// A world matrix: a random rotation (from a random unit quaternion, so every
// branch of QuaternionFromRotation is met), scaled per row, then moved.
static Matrix4 RandomWorld(float scale_lo, float scale_hi, float far) {
  float q[4], n = 0;
  for (float& v : q) {
    v = Uniform(-1, 1);
    n += v * v;
  }
  n = std::sqrt(n);
  for (float& v : q) {
    v /= n;
  }
  const float x = q[0], y = q[1], z = q[2], w = q[3];
  const float r[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)},
                         {2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)},
                         {2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)}};
  Matrix4 m{};
  for (int i = 0; i < 3; i++) {
    const float s = Uniform(scale_lo, scale_hi);
    for (int j = 0; j < 3; j++) {
      m[i * 4 + j] = r[i][j] * s;
    }
  }
  m[12] = Uniform(-far, far);
  m[13] = Uniform(-far, far);
  m[14] = Uniform(-far, far);
  m[15] = 1;
  return m;
}

static uint64_t g_checked = 0, g_bad = 0, g_some = 0;

static bool Same(float a, float b) {
  return std::bit_cast<uint32_t>(a) == std::bit_cast<uint32_t>(b) ||
         (std::isnan(a) && std::isnan(b));
}

static void Check(const Matrix4& m) {
  const std::optional<ScaledTransform> want = old::ScaledTransformFromWorldMatrix(m);
  const std::optional<ScaledTransform> got = ScaledTransformFromWorldMatrix(m);
  g_checked++;
  bool same = want.has_value() == got.has_value();
  if (same && want) {
    g_some++;
    const Quaternion& a = want->transform.rotation;
    const Quaternion& b = got->transform.rotation;
    same = Same(a.x, b.x) && Same(a.y, b.y) && Same(a.z, b.z) && Same(a.w, b.w);
    for (int k = 0; k < 3; k++) {
      same = same && Same(want->transform.position[k], got->transform.position[k]) &&
             Same(want->scale[k], got->scale[k]);
    }
  }
  if (!same && g_bad++ < 10) {
    std::printf("differs:");
    for (float v : m) {
      std::printf(" %a", v);
    }
    std::printf(" (old %s, new %s)\n", want ? "some" : "none", got ? "some" : "none");
  }
}

int main(int argc, char** argv) {
  const uint64_t n = (argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 20) * 1000000;
  std::vector<Matrix4> sample;
  for (uint64_t i = 0; i < n; i++) {
    Matrix4 m = RandomWorld(0.01f, 100.0f, 10000.0f);
    Check(m);
    if (sample.size() < 4096) {
      sample.push_back(m);
    }
    // Near the tolerances: a nearly orthogonal pair, a near-zero row,
    // column 3 near its limits, a mirrored row, unit scales.
    Matrix4 p = RandomWorld(1, 1, 100);
    p[int(rng() % 12)] += Uniform(-0.02f, 0.02f);
    Check(p);
    Matrix4 t = RandomWorld(0.5f, 2, 10);
    t[3 + 4 * int(rng() % 4)] += Uniform(-2e-3f, 2e-3f);
    Check(t);
    Matrix4 mirrored = RandomWorld(0.5f, 2, 10);
    for (int j = 0; j < 3; j++) {
      mirrored[j] = -mirrored[j];
    }
    Check(mirrored);
    Matrix4 tiny = RandomWorld(1e-7f, 3e-6f, 10);
    Check(tiny);
  }
  // Garbage: random bits, zeros, NaNs and infinities in random places.
  const float specials[] = {0.0f, -0.0f, NAN, INFINITY, -INFINITY, 1.0f, 1e-30f, 1e30f};
  for (uint64_t i = 0; i < n / 10; i++) {
    Matrix4 m = RandomWorld(0.1f, 10, 100);
    m[int(rng() % 16)] = specials[rng() % 8];
    Check(m);
    Matrix4 g;
    for (float& v : g) {
      v = std::bit_cast<float>(uint32_t(rng()));
    }
    g[3] = g[7] = g[11] = 0;
    g[15] = 1;
    Check(g);
  }
  std::printf("%" PRIu64 " checked (%" PRIu64 " decomposed), %" PRIu64 " differ\n", g_checked,
              g_some, g_bad);
  // Timing: the same 4,096 matrices, old then new, a few rounds.
  for (int round = 0; round < 3; round++) {
    for (int version = 0; version < 2; version++) {
      float sink = 0;
      const auto start = std::chrono::steady_clock::now();
      for (int k = 0; k < 2000; k++) {
        for (const Matrix4& m : sample) {
          const std::optional<ScaledTransform> t = version == 0
                                                       ? old::ScaledTransformFromWorldMatrix(m)
                                                       : ScaledTransformFromWorldMatrix(m);
          sink += t ? t->transform.rotation.w : 0;
        }
      }
      const double ns = std::chrono::duration<double, std::nano>(
                            std::chrono::steady_clock::now() - start).count() /
                        (2000.0 * double(sample.size()));
      std::printf("%s %.1f ns a call (%g)\n", version == 0 ? "old" : "new", ns, double(sink));
    }
  }
  return g_bad != 0;
}
