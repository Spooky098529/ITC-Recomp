#include "cameras/cameras.h"

#include "display/display.h"
#include "cameras/precise_places.h"
#include "base/fmadds.h"

#include "guest.h"

#include "base/flags.h"
#include "base/log.h"
#include "c_runtime/exit.h"
#include "c_runtime/math.h"
#include "c_runtime/strings.h"
#include "draws/cars/cars.h"
#include "draws/frame/frame.h"
#include "draws/course_frame.h"
#include "frame_pacing/game_messages.h"
#include "frame_pacing/time_step.h"
#include "graphics/resources.h"
#include "graphics/video_output.h"
#include "matrix_math/matrix_math.h"
#include "memory/heap.h"
#include "native/surface_classes.h"
#include "schema/camera_modes.h"
#include "schema/cameras.h"
#include "schema/post_effects.h"
#include "schema/video_output.h"
#include "vehicle_accessors/vectors.h"

#include "base/float_mode.h"
#include <simde/x86/avx.h>
#include <simde/x86/sse4.1.h>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstring>
#if defined(ITC_ENHANCED_RENDERING)
#include "vr/vr.h"
#endif

ITC_FLAG_BOOL(car_reflections, true, "ITC",
              "Draw the cars' reflections: camera pass 4 (and its cube map's faces, 5 to 9), "
              "the scene drawn again into the map every car's paint, windows, wheels and "
              "trim and the wing mirrors' glass reflect (~400 draws a frame)");
ITC_FLAG_BOOL(hud_mirror, true, "ITC",
              "Draw the rear-view mirror in the in-car views' HUD: camera pass 3, the scene "
              "drawn again behind the car");
ITC_FLAG_STRING(reflection_rate, "full", "ITC",
                "How often the car reflections (camera pass 4, and the cube faces 5 to 9) are "
                "drawn with --delta_time: full (every frame) or reduced (only on frames that "
                "run a logic tick, 30 a second as the 360 drew them; the other frames keep the "
                "last reflection image). The same without --delta_time");

#if defined(ITC_ENHANCED_RENDERING)
ITC_FLAG_BOOL(log_precise_camera, false, "Debug",
              "Work out the camera-relative cameras whatever the renderer, compare them with the "
              "game's own and log the differences every 5 s");
#endif

namespace cameras {

namespace {

using Fpscr = ::base::FloatMode;
// A camera's fields (+0 to +399) are CameraPass's first ones: the view serves
// any camera (a pass or AppCameraCamera).
using Cam = schema::CameraPass;
using G = schema::CamerasGlobals;
// Other areas' objects: the viewports (camera-modes.toml), the clear item (post-effects.toml), the video output
// (video-output.toml).
using Viewport = schema::Viewport;
using Entry = schema::ViewportEntry;
using ClearItem = schema::ClearItem;
using VideoOutput = schema::VideoOutput;

// The game's float constants the per-frame code reads (.rdata words, never
// written), as an lfs of their word gives them: the same bits, held here
// instead of loaded from the image.
constexpr double ImageFloat(uint32_t bits) {
  return double(std::bit_cast<float>(bits));
}
constexpr double kOne = ImageFloat(0x3F800000);               // 0x82000A30
constexpr double kZero = ImageFloat(0x00000000);              // 0x82000A34
constexpr double kHalf = ImageFloat(0x3F000000);              // 0x82001BE4
constexpr double kMinusOne = ImageFloat(0xBF800000);          // 0x82001BE0
constexpr double kTwoPi = ImageFloat(0x40C90FDB);             // 0x82001FA8, 2 pi
constexpr double kOverTwoPi = ImageFloat(0x3E22F983);         // 0x82001FA4, 1 / (2 pi)
constexpr double kPi = ImageFloat(0x40490FDB);                // 0x82002240
constexpr double kRadiansPerDegree = ImageFloat(0x3C8EFA35);  // 0x82002948
constexpr double kTwoOverPi = ImageFloat(0x3F22F983);         // 0x82002808, 2 / pi
constexpr double kZoomScale = ImageFloat(0x47000000);         // 0x82002800, 32768
// 0x82002804's word (0.06), copied as bits into entry 1's target y.
constexpr uint32_t kEntry1TargetY = 0x3D75C28F;
// 0x82001EF0's word: the cube map's size (256), an integer.
constexpr uint32_t kCubeMapSize = 0x00000100;

// --- Scalar steps, as the translated code's doubles ---

double Lfs(uint32_t address) {
  return double(guest::LoadFloat(address));
}
void Stfs(uint32_t address, double value) {
  guest::StoreFloat(address, float(value));
}
uint32_t Bits(double value) {
  return std::bit_cast<uint32_t>(float(value));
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
double Fnmsubs(double a, double b, double c) {
  return double(float(-base::Fma(a, b, -c)));
}
// fneg: the sign bit flipped.
double Fneg(double a) {
  return std::bit_cast<double>(std::bit_cast<uint64_t>(a) ^ 0x8000000000000000ull);
}

// An angle into [-pi, pi], as the library does it everywhere: pi with the
// angle's sign (its stored float's sign bit ORed into 0x40490FDB), added,
// times 1 / (2 pi), truncated (fctiwz: NaN gives INT_MIN, INT_MAX from
// INT_MAX up), that many 2 pi taken off (fnmsubs).
double WrapAngle(double x) {
  const double two_pi = kTwoPi;
  const double pi = double(std::bit_cast<float>((Bits(x) & 0x80000000u) | 0x40490FDBu));
  const double turns = Fmuls(Fadds(pi, x), kOverTwoPi);
  int32_t n;
  if (std::isnan(turns)) {
    n = INT32_MIN;
  } else if (turns >= double(INT_MAX)) {
    n = INT32_MAX;
  } else {
    n = simde_mm_cvttsd_si32(simde_mm_set_sd(turns));
  }
  return Fnmsubs(double(float(double(int64_t(n)))), two_pi, x);
}

// --- The vector unit, as the translation does it ---

// Vectors as the translated code holds them: word 0 in the top lane.
simde__m128 VectorOf(uint32_t w0, uint32_t w1, uint32_t w2, uint32_t w3) {
  return simde_mm_castsi128_ps(
      simde_mm_set_epi32(int32_t(w0), int32_t(w1), int32_t(w2), int32_t(w3)));
}
// The sine and cosine polynomials' coefficients (.rdata, 0x820009C0 to
// 0x82000A1F, never written), row `i` the 16 bytes at 0x820009C0 + 16 i, as
// lvx loads them.
simde__m128 Coefficients(int i) {
  static constexpr uint32_t kWords[6][4] = {
      {0x3F800000, 0xBE2AAAAB, 0x3C088889, 0xB9500D01},  // 0x820009C0
      {0x3638EF1D, 0xB2D7322B, 0x2F309231, 0xAB573F9F},  // 0x820009D0
      {0x274A963C, 0xA317A4DA, 0x1EB8DC78, 0x9A3B0DA1},  // 0x820009E0
      {0x3F800000, 0xBF000000, 0x3D2AAAAB, 0xBAB60B61},  // 0x820009F0
      {0x37D00D01, 0xB493F27E, 0x310F76C8, 0xAD49CBA5},  // 0x82000A00
      {0x29573F9F, 0xA53413C3, 0x20F2A15D, 0x9C8671CB},  // 0x82000A10
  };
  return VectorOf(kWords[i][0], kWords[i][1], kWords[i][2], kWords[i][3]);
}
// The aligned 16 bytes at `at` as one host range where they are in one
// block (a blob, a stack among them, the heap or the image: the guest's
// order) or in one typed host object's bytes as vector_library::ObjectBytes
// finds them (an app camera's matrices, a bytes field in the guest's order;
// a run of lone 4-byte fields in the host's, `*host_order`): the bytes each
// word's guest::LoadU32 and StoreU32 would reach. nullptr elsewhere (the
// physical memory, an overlay, a block's edge): each word by address.
uint8_t* VectorBytes(uint32_t at, bool* host_order) {
  *host_order = false;
  if (memory::IsPhysical(at)) {
    return nullptr;
  }
  if (memory::IsHandle(at)) {
    if (uint8_t* p = memory::BlobBytes(at, 16)) [[likely]] {
      return p;
    }
    // Before, each of the four words went out of line twice (HandleBytes
    // failing, then RawHandleLoad or Store): the camera's matrices are
    // written this way every pass.
    return vector_library::HostObjectBytes(at, 16, host_order);
  }
  if (at - memory::kHeapStart <= memory::kHeapBytes - 16) {
    return memory::g_heap + (at - memory::kHeapStart);
  }
  if (at - memory::kImageStart <= memory::kImageBytes - 16) {
    return memory::g_image + (at - memory::kImageStart);
  }
  return nullptr;
}
// The 16 bytes at `p` as the vector (word 0 in the top lane), in the
// guest's order or (`host_order`) the host's.
simde__m128 VectorAt(const uint8_t* p, bool host_order) {
  uint32_t w[4];
  std::memcpy(w, p, 16);
  if (host_order) [[unlikely]] {
    return VectorOf(w[0], w[1], w[2], w[3]);
  }
  return VectorOf(__builtin_bswap32(w[0]), __builtin_bswap32(w[1]), __builtin_bswap32(w[2]),
                  __builtin_bswap32(w[3]));
}
// lvx: the aligned 16 bytes holding `address`.
simde__m128 Lvx(uint32_t address) {
  const uint32_t at = address & ~0xFu;
  bool host_order;
  if (const uint8_t* p = VectorBytes(at, &host_order)) {
    return VectorAt(p, host_order);
  }
  return VectorOf(guest::LoadU32(at + 0), guest::LoadU32(at + 4),
                  guest::LoadU32(at + 8), guest::LoadU32(at + 12));
}
// Word i (0 the top lane).
uint32_t WordOf(simde__m128 v, int i) {
  alignas(16) uint32_t lanes[4];
  simde_mm_store_si128(reinterpret_cast<simde__m128i*>(lanes), simde_mm_castps_si128(v));
  return lanes[3 - i];
}
double Word0(simde__m128 v) {
  return double(std::bit_cast<float>(WordOf(v, 0)));
}
// stvx: to the aligned 16 bytes holding `address`.
void Stvx(uint32_t address, simde__m128 v) {
  const uint32_t at = address & ~0xFu;
  bool host_order;
  if (uint8_t* p = VectorBytes(at, &host_order)) {
    uint32_t w[4];
    for (int i = 0; i < 4; i++) {
      w[i] = host_order ? WordOf(v, i) : __builtin_bswap32(WordOf(v, i));
    }
    std::memcpy(p, w, 16);
    return;
  }
  for (int i = 0; i < 4; i++) {
    guest::StoreU32(at + 4 * i, WordOf(v, i));
  }
}
// vspltw: one word in every lane (the shuffle's immediate).
template <int kImm>
simde__m128 Splat(simde__m128 v) {
  return simde_mm_castsi128_ps(simde_mm_shuffle_epi32(simde_mm_castps_si128(v), kImm));
}
simde__m128 Mul(simde__m128 a, simde__m128 b) {
  return simde_mm_mul_ps(a, b);
}
simde__m128 Dot(simde__m128 a, simde__m128 b) {
  return simde_mm_dp_ps(a, b, 0xFF);
}

simde__m128 Sub(simde__m128 a, simde__m128 b) {
  return simde_mm_sub_ps(a, b);
}
simde__m128 Add(simde__m128 a, simde__m128 b) {
  return simde_mm_add_ps(a, b);
}
// vnmsubfp128 as the translation does it: -((a * b) - c).
simde__m128 NegMulSub(simde__m128 a, simde__m128 b, simde__m128 c) {
  return simde_mm_xor_ps(Sub(Mul(a, b), c), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000))));
}
// vmsum3fp128: x, y and z multiplied and summed, in every lane.
simde__m128 Dot3(simde__m128 a, simde__m128 b) {
  return simde_mm_dp_ps(a, b, 0xEF);
}
// The 0.5 the translation makes from vspltisw 1 (vcfsx's scale).
simde__m128 Half() {
  return simde_mm_mul_ps(simde_mm_cvtepi32_ps(simde_mm_set1_epi32(1)),
                         simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x3F000000))));
}
template <int kImm>
simde__m128 Shuffle(simde__m128 v) {
  return simde_mm_castsi128_ps(simde_mm_shuffle_epi32(simde_mm_castps_si128(v), kImm));
}
// The library's vector normalize, as the translation does it: the length
// squared (x, y, z) d, r = 1 / sqrt(d) (vrsqrtefp), one Newton step (r +=
// r (0.5 - d r r / 2)... as -((d / 2) r r - 0.5) r + r), v r; where d is 0,
// d itself (vsel on vcmpeqfp).
simde__m128 Normalize(simde__m128 v) {
  const simde__m128 d = Dot3(v, v);
  simde__m128 r = simde_mm_div_ps(simde_mm_set1_ps(1), simde_mm_sqrt_ps(d));
  const simde__m128 t = Mul(d, Half());
  const simde__m128 zero = simde_mm_cmpeq_ps(d, simde_mm_setzero_ps());
  const simde__m128 k = NegMulSub(t, Mul(r, r), Half());
  r = Add(Mul(r, k), r);
  const simde__m128 n = Mul(v, r);
  return simde_mm_castsi128_ps(simde_mm_or_si128(
      simde_mm_andnot_si128(simde_mm_castps_si128(zero), simde_mm_castps_si128(n)),
      simde_mm_and_si128(simde_mm_castps_si128(zero), simde_mm_castps_si128(d))));
}
// A word through lfs and stfs (a float register): its bits, as the
// hardware keeps them (the translated code's conversions there are folded
// away, a signaling NaN kept).
uint32_t Through(uint32_t word) {
  return word;
}

// --- Host-order matrices (the host-order plan's wave D) ---

namespace vl = vector_library;

// A host matrix's row as the vector unit holds it (word 0 the top lane).
simde__m128 RowVector(const vl::Vector& row) {
  return VectorOf(std::bit_cast<uint32_t>(row.x), std::bit_cast<uint32_t>(row.y),
                  std::bit_cast<uint32_t>(row.z), std::bit_cast<uint32_t>(row.w));
}
// The 16 words at `address` (a camera's matrix field: the image's passes,
// an app camera's bytes field), their bits, as a host matrix: what
// Matrix::Multiply and Copy read there (guest::LoadWords).
vl::Mat4 LoadMatrix(uint32_t address) {
  uint32_t w[16];
  guest::LoadWords(address, 16, w);
  vl::Mat4 m;
  std::memcpy(&m, w, sizeof(m));
  return m;
}
// A host matrix's words stored at `address`, as Matrix::Copy and Multiply
// store them there (guest::StoreWords; Multiply's `address` 16-aligned).
void StoreMatrix(uint32_t address, const vl::Mat4& m) {
  uint32_t w[16];
  std::memcpy(w, &m, sizeof(w));
  guest::StoreWords(address, 16, w);
}
// The identity (rows of 1.0 and 0.0 words).
vl::Mat4 IdentityMatrix() {
  vl::Mat4 m;
  float* f = reinterpret_cast<float*>(&m);
  for (uint32_t i = 0; i < 16; i++) {
    f[i] = std::bit_cast<float>(i % 5 == 0 ? 0x3F800000u : 0u);
  }
  return m;
}

// Flush-to-zero on while alive (the vector unit's mode), put back after.
class FlushToZero {
 public:
  FlushToZero() : csr_(Fpscr::getcsr()) { Fpscr::setcsr(csr_ | uint32_t(Fpscr::FlushMask)); }
  ~FlushToZero() { Fpscr::setcsr(csr_); }

 private:
  uint32_t csr_;
};

}  // namespace

void SetFieldOfView(uint32_t camera, double degrees) {
  ITC_NATIVE_RUNNING("sub_82593278 Camera::SetFieldOfView");
  const double radians = Fmuls(degrees, kRadiansPerDegree);
  Stfs(Cam(camera).field_of_view_address(), WrapAngle(radians));
}

void BuildProjection(uint32_t camera, uint32_t fov, uint32_t aspect, uint32_t far,
                     uint32_t near) {
  ITC_NATIVE_RUNNING("sub_825932E8 Camera::BuildProjection");
  const uint32_t p = Cam(camera).projection_address();
  const simde__m128 zero = simde_mm_setzero_ps();
  // vupkd3d128's (3.0, 3.0, 0.0, 1.0), turned into (0, 0, 0, 1).
  simde__m128 v13 = simde_mm_castsi128_ps(
      simde_mm_shuffle_epi32(simde_mm_castps_si128(simde_mm_set_ps(3.0f, 3.0f, 0.0f, 1.0f)), 0x54));
  Stvx(p, zero);
  Stvx(p + 16, zero);
  Stvx(p + 48, zero);
  const uint32_t one = Bits(kOne);
  Stvx(p + 32, v13);
  const double half = Fmuls(Lfs(fov), kHalf);
  const double a = Lfs(aspect);
  const double x = WrapAngle(half);
  const double x2 = Fmuls(x, x);
  const double x3 = Fmuls(x2, x);
  const double n = Lfs(near);
  const double f = Lfs(far);
  // The polynomials: (1, x, x^2, x^3) and its powers dotted with the
  // coefficients, the translation's steps in its order.
  simde__m128 v2, v3, v4, v5, v6, v7, v8, v9, v10, v11, v12;
  {
    FlushToZero flush;
    v11 = VectorOf(one, Bits(x), Bits(x2), Bits(x3));
    v12 = Mul(v11, v11);
    v9 = Splat<0x55>(v11);
    v11 = Splat<0xAA>(v11);
    v6 = Coefficients(4);
    v8 = Splat<0x00>(v12);
    v10 = Mul(v12, v11);
    v5 = Coefficients(1);
    v11 = Mul(v8, v9);
    v4 = Coefficients(5);
    v3 = Coefficients(2);
    v9 = Mul(v12, v11);
    v2 = Coefficients(3);
    v8 = Mul(v10, v11);
    v7 = Mul(v9, v11);
    v6 = Dot(v9, v6);
    v11 = Mul(v8, v11);
    v8 = Dot(v8, v5);
    v9 = Coefficients(0);
    v7 = Dot(v7, v4);
    v12 = Dot(v12, v2);
    v10 = Dot(v10, v9);
  }
  const double depth = Fdivs(n, Fsubs(n, f));
  simde__m128 v12b;
  {
    FlushToZero flush;
    v12b = Dot(v11, v3);
  }
  const double w = Fneg(Fmuls(f, depth));
  const double sine_sum = Fadds(Fadds(Word0(v7), Word0(v6)), Word0(v12));
  const double cosine_sum = Fadds(Fadds(Word0(v12b), Word0(v8)), Word0(v10));
  const double y_scale = Fdivs(sine_sum, cosine_sum);
  const double x_scale = Fdivs(y_scale, a);
  // The four scales put into the rows (vrlimi128).
  const simde__m128 s = VectorOf(Bits(x_scale), Bits(y_scale), Bits(depth), Bits(w));
  const simde__m128 row0 = simde_mm_blend_ps(zero, simde_mm_permute_ps(s, 228), 8);
  const simde__m128 row1 = simde_mm_blend_ps(zero, simde_mm_permute_ps(s, 228), 4);
  v13 = simde_mm_blend_ps(v13, simde_mm_permute_ps(s, 228), 2);
  const simde__m128 row3 = simde_mm_blend_ps(zero, simde_mm_permute_ps(s, 147), 2);
  Stvx(p, row0);
  Stvx(p + 16, row1);
  Stvx(p + 32, v13);
  Stvx(p + 48, row3);
}

// The main pass's projection for a frame that isn't 16:9 (--fill_screen): a wider one sees more at
// the sides, a narrower one more above and below. Its field of view and aspect stay the game's.
static void FitToFrame(uint32_t camera) {
  const float stretch = display::g_frame_stretch.load(std::memory_order_relaxed);
  if (stretch == 1.0f || camera != schema::CamerasGlobals::passes_address()) {
    return;
  }
  const uint32_t p = Cam(camera).projection_address();
  if (stretch > 1.0f) {
    guest::StoreFloat(p, guest::LoadFloat(p) / stretch);
  } else {
    guest::StoreFloat(p + 20, guest::LoadFloat(p + 20) * stretch);
  }
}

void SetViewportSize(uint32_t camera, uint32_t width, uint32_t height) {
  ITC_NATIVE_RUNNING("sub_82593500 Camera::SetViewportSize");
  const double w = double(float(double(int64_t(uint64_t(width)))));
  const Cam c(camera);
  Stfs(c.width_address(), w);
  const double h = double(float(double(int64_t(uint64_t(height)))));
  Stfs(c.height_address(), h);
  Stfs(c.aspect_address(), Fdivs(w, h));
  BuildProjection(camera, c.field_of_view_address(), c.aspect_address(), c.far_address(),
                  c.near_address());
  FitToFrame(camera);
}

namespace {

simde__m128 Unpackhi(simde__m128 a, simde__m128 b) {
  return simde_mm_castsi128_ps(
      simde_mm_unpackhi_epi32(simde_mm_castps_si128(a), simde_mm_castps_si128(b)));
}
simde__m128 Unpacklo(simde__m128 a, simde__m128 b) {
  return simde_mm_castsi128_ps(
      simde_mm_unpacklo_epi32(simde_mm_castps_si128(a), simde_mm_castps_si128(b)));
}

}  // namespace

void Update(uint32_t camera, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_82593568 Camera::Update");
  const Cam c(camera);
  // The identity (the original's frame + 112: vupkd3d128's (0, 0, 0, 1)
  // shuffled into each row), turned by the negated angles. A host matrix
  // (the host-order plan's wave D), noted under its frame address as before;
  // the angle (frame + 80, each Stfs'd there and read back as a float) a
  // host float, the turns (frame - 80) a host matrix noted at their address.
  const uint32_t m_id = frame + 112, turn_id = frame - 80;
  vl::Mat4 m = IdentityMatrix();
  vl::Mat4 turn;
  matrix_math::RotateY(m, m, float(Fneg(Lfs(c.angles_y_address()))), turn,
                       {m_id, m_id, turn_id});
  matrix_math::RotateX(m, m, float(Fneg(Lfs(c.angles_x_address()))), turn,
                       {m_id, m_id, turn_id});
  matrix_math::RotateZ(m, m, float(Fneg(Lfs(c.angles_z_address()))), turn,
                       {m_id, m_id, turn_id});
  // The position (+272) dotted with the turned matrix's columns, as the
  // translation's merges and dot products do it (the original's frame + 96,
  // held here); its x, y and z negated into the fourth row.
  simde__m128 dots;
  {
    simde__m128 v9 = RowVector(m.r[3]), v11 = RowVector(m.r[2]), v8 = RowVector(m.r[1]),
                v10 = RowVector(m.r[0]);
    simde__m128 v12 = Unpackhi(v9, v8);
    simde__m128 v13 = Unpackhi(v11, v10);
    v11 = Unpacklo(v11, v10);
    v10 = Unpacklo(v9, v8);
    v9 = Unpackhi(v12, v13);
    v13 = Unpacklo(v12, v13);
    simde__m128 v0 = Lvx(c.position_x_address());
    v12 = Unpackhi(v10, v11);
    v11 = Unpacklo(v10, v11);
    {
      FlushToZero flush;
      v10 = Dot(v0, v9);
      v13 = Dot(v0, v13);
      v12 = Dot(v0, v12);
      v0 = Dot(v0, v11);
    }
    v12 = Unpackhi(v12, v10);
    v0 = Unpackhi(v0, v13);
    dots = Unpackhi(v0, v12);
  }
  // (Each an Stfs into the fourth row: the float's bits.)
  m.r[3].x = float(Fneg(double(std::bit_cast<float>(WordOf(dots, 0)))));
  m.r[3].y = float(Fneg(double(std::bit_cast<float>(WordOf(dots, 1)))));
  m.r[3].z = float(Fneg(double(std::bit_cast<float>(WordOf(dots, 2)))));
  // Copied to +208, then +208 to +16 (Matrix::Copy twice, apart: the words
  // stored), noted with the matrices' data under their addresses.
  StoreMatrix(c.view_built_address(), m);
  StoreMatrix(c.view_address(), m);
  Stfs(c.aspect_address(), Fdivs(Lfs(c.width_address()), Lfs(c.height_address())));
  BuildProjection(camera, c.field_of_view_address(), c.aspect_address(), c.far_address(),
                  c.near_address());
  FitToFrame(camera);
  // +144 = the view (+16, still m's words) x the projection (+80).
  {
    const vl::Mat4 projection = LoadMatrix(c.projection_address());
    vl::Mat4 product;
    matrix_math::Multiply(product, m, projection);
    StoreMatrix(c.view_projection_address() & ~0xFu, product);
  }
  // +372: the half field of view's polynomials, as BuildProjection's (the
  // translation's steps in its order; the original's stack words held here).
  const double half = kHalf;
  const uint32_t one = Bits(kOne);
  const double x = WrapAngle(Fmuls(Lfs(c.field_of_view_address()), half));
  const double x2 = Fmuls(x, x);
  const double x3 = Fmuls(x2, x);
  const simde__m128 ca00 = Coefficients(4), ca10 = Coefficients(5),
                    c9f0 = Coefficients(3), c9c0 = Coefficients(0),
                    c9d0 = Coefficients(1), c9e0 = Coefficients(2);
  simde__m128 s80, s96, s176, s192, s208, s224;
  {
    FlushToZero flush;
    simde__m128 v13 = VectorOf(one, Bits(x), Bits(x2), Bits(x3));
    simde__m128 v0 = Mul(v13, v13);
    const simde__m128 v5 = Splat<0x55>(v13);
    v13 = Splat<0xAA>(v13);
    simde__m128 v12 = Mul(v0, v13);
    s208 = Dot(v0, c9f0);
    const simde__m128 v4 = Splat<0x00>(v0);
    s192 = Dot(v12, c9c0);
    v13 = Mul(v4, v5);
    v0 = Mul(v0, v13);
    v12 = Mul(v12, v13);
    const simde__m128 v9 = Mul(v0, v13);
    s96 = Dot(v0, ca00);
    v13 = Mul(v12, v13);
    s224 = Dot(v12, c9d0);
    s176 = Dot(v13, c9e0);
    s80 = Dot(v9, ca10);
  }
  double f13 = Fadds(Word0(s80), Word0(s96));
  f13 = Fadds(f13, Word0(s208));
  double f12 = Fadds(Word0(s176), Word0(s224));
  const double h = Fmuls(Lfs(c.height_address()), half);
  f12 = Fadds(f12, Word0(s192));
  Stfs(c.view_scale_address(), Fmuls(Fdivs(h, f12), f13));
}

void Construct(uint32_t camera, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_82593908 Camera::Camera");
  const double zero = kZero;
  const double one = kOne;
  const Cam c(camera);
  c.set_vtable(0x82001EC0);
  // The fourth word of every row from the view (+16) to +367.
  for (uint32_t at = c.view_address() + 12; at < c.field_of_view_address(); at += 16) {
    Stfs(at, one);
  }
  // The position and the angles (through the original's stack, as words).
  // The image's .rdata floats (never written) as their bits: -10.0
  // (0x8200277C), -30.0 (0x82008E48), and below the near plane 0.1
  // (0x82001FBC), the far 3000 (0x82001FC8), the width 640 (0x82009EB8), the
  // height 480 (0x8200B5CC), the aspect (0x82052CFC) and pi / 4 (0x82001FC4).
  const uint32_t position[4] = {Bits(zero), Bits(ImageFloat(0xC1200000)),
                                Bits(ImageFloat(0xC1F00000)), Bits(one)};
  for (uint32_t i = 0; i < 4; i++) {
    guest::StoreU32(c.position_x_address() + 4 * i, position[i]);
    guest::StoreU32(c.angles_x_address() + 4 * i, i == 3 ? Bits(one) : Bits(zero));
  }
  Stfs(c.near_address(), ImageFloat(0x3DCCCCCD));
  Stfs(c.far_address(), ImageFloat(0x453B8000));
  Stfs(c.width_address(), ImageFloat(0x44200000));
  Stfs(c.height_address(), ImageFloat(0x43F00000));
  Stfs(c.aspect_address(), ImageFloat(0xB8A8B87B));
  Stfs(c.field_of_view_address(), WrapAngle(ImageFloat(0x3F490FDB)));
  BuildProjection(camera, c.field_of_view_address(), c.aspect_address(), c.far_address(),
                  c.near_address());
  Update(camera, frame - 320);
}

uint32_t Mode(int32_t which) {
  ITC_NATIVE_RUNNING("sub_8209F718 CameraPasses::Mode");
  return which == 1 ? G::mode() : 0xFFFFFFFFu;
}

bool SetMode(int32_t which, uint32_t mode) {
  ITC_NATIVE_RUNNING("sub_8209F738 CameraPasses::SetMode");
  if (which != 1) {
    return true;
  }
  const uint32_t pass = Pass(4);
  const bool sets_view = mode == 0 || mode == 1;
  if (sets_view && Cam(pass).vtable().set_field_of_view() != 0x82593278) {
    return false;
  }
  G::set_mode(mode);
  if (sets_view) {
    SetFieldOfView(pass, Lfs(mode == 0 ? 0x82001E8C : 0x82001E88));
  }
  return true;
}

uint32_t RenderTarget(uint32_t id) {
  ITC_NATIVE_RUNNING("sub_8209F7A8 CameraPasses::RenderTarget");
  static constexpr uint32_t kTextures[] = {
      G::render_target_0_address(),  0,
      G::render_target_2_address(),  G::render_target_3_address(),
      G::render_target_4_address(),  G::render_target_5_address(),
      G::render_target_6_address(),  G::render_target_7_address(),
      G::render_target_8_address(),  G::render_target_9_address(),
      G::render_target_10_address(), G::render_target_11_address(),
      G::render_target_12_address(),
  };
  if (id > 12) {
    return 0;
  }
  if (id == 1) {
    const uint32_t mode = G::mode();
    return mode == 0 ? G::render_target_1_2d()
           : mode == 1 ? G::render_target_1_cube()
                       : 0;
  }
  return guest::LoadU32(kTextures[id]);
}

uint32_t MakeRenderTarget(uint32_t frame, uint32_t id, const DeviceCalls& calls) {
  ITC_NATIVE_RUNNING("sub_8209FBF0 CameraPasses::MakeRenderTarget");
  struct Target {
    uint32_t size;
    uint32_t format;
    uint32_t global;
  };
  // Ids 0 and 2 to 12 (id 0 is 512 x 128; id 1 below).
  static constexpr Target kTargets[] = {
      {512, 0x182801B6, G::render_target_0_address()},
      {0, 0, 0},
      {1024, 0x1A220197, G::render_target_2_address()},
      {512, 0x18280186, G::render_target_3_address()},
      {1024, 0x18280186, G::render_target_4_address()},
      {512, 0x1A220197, G::render_target_5_address()},
      {256, 0x18280186, G::render_target_6_address()},
      {256, 0x18280186, G::render_target_7_address()},
      {512, 0x1A220197, G::render_target_8_address()},
      {256, 0x18280186, G::render_target_9_address()},
      {256, 0x18280186, G::render_target_10_address()},
      {256, 0x18280186, G::render_target_11_address()},
      {1024, 0x1A220197, G::render_target_12_address()},
  };
  const uint32_t local = frame + 80;
  guest::StoreU32(local,
                  graphics::video_output::LockDevice(calls.video_output(0)));
  if (const uint32_t old = calls.render_target(id); old != 0) {
    calls.release(old);
  }
  if (id == 1) {
    const int32_t mode = int32_t(G::mode());
    const uint32_t size = kCubeMapSize;  // id 1's size
    if (mode == 0) {
      G::set_render_target_1_2d(graphics::CreateTexture(size, size, 1, 1, 1, 0x182801B6, 3));
    } else if (mode == 1) {
      G::set_render_target_1_cube(graphics::CreateTexture(size, size, 6, 1, 1, 0x182801B6, 18));
    }
  } else if (id <= 12) {
    const Target& t = kTargets[id];
    const uint32_t height = id == 0 ? 128 : t.size;
    guest::StoreU32(t.global,
                    graphics::CreateTexture(t.size, height, 1, 1, 1, t.format, 3));
  }
  const uint32_t video_output = calls.video_output(1);
  graphics::video_output::UnlockDevice(video_output, local);
  return video_output;
}

void SetUpSurfaces(uint32_t frame, uint32_t pass, const SurfaceCalls& calls) {
  ITC_NATIVE_RUNNING("sub_820A2F40 CameraPass::SetUpSurfaces");
  namespace gr = graphics;
  namespace vo = graphics::video_output;
  const uint32_t local = frame + 80;
  guest::StoreU32(local, 0);
  calls.release_surfaces();
  const Cam p(pass);
  const uint32_t type = p.type();
  uint32_t color = 0;
  uint32_t depth = 0;
  if (type <= 2) {
    guest::StoreU32(local, vo::LockDevice(calls.video_output(0)));
    // The default surfaces (src/graphics/default_surfaces.h): the device
    // isn't read.
    color = gr::GetRenderTarget(0);
    depth = gr::GetDepthStencilSurface();
    vo::UnlockDevice(calls.video_output(1), local);
  } else if (type >= 5 && type <= 9) {
    if (Mode(1) == 1) {
      const uint32_t surface = calls.cube_surface(calls.render_target(1), type - 4);
      // Drawn with pass 4's depth: the same scale (reflection_resolution).
      native::SetSurfaceClass(surface, native::SurfaceClass::kReflection);
      const Cam pass4(Pass(4));
      color = type == 5 ? pass4.color_surface().address : surface;
      depth = pass4.depth_surface().address;
    }
  } else if (type <= 20) {
    // Types 3, 4 and 10 to 20: the render target's id, and whether the
    // depth surface's parameters are {0, -1, 0} (else after the color one).
    static constexpr uint32_t kIds[21] = {0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 2,
                                          3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
    const bool fixed = type == 10 || type == 13 || type == 16 || type == 20;
    const int32_t samples = type == 3 || type == 4 || type == 19 ? 2 : 0;
    const uint32_t format = type == 4 ? 0x1A2201BF : 0x18280186;
    const uint32_t id = kIds[type];
    calls.make_render_target(id);
    if (type == 4) {
      const uint32_t mode = Mode(1);
      if (mode == 0) {
        gr::GetSurfaceLevel(calls.render_target(1), 0);
      } else if (mode == 1) {
        calls.cube_surface(calls.render_target(1), 0);
      }
    } else {
      gr::GetSurfaceLevel(calls.render_target(id), 0);
    }
    guest::StoreU32(local, vo::LockDevice(calls.video_output(0)));
    const uint32_t color_parameters = frame + 440;
    const uint32_t depth_parameters = frame + 120;
    for (uint32_t i = 0; i < 12; i += 4) {
      guest::StoreU32(color_parameters + i, 0);
    }
    color = gr::CreateSurface(p.viewport_width(), p.viewport_height(), format, samples,
                              color_parameters);
    for (uint32_t i = 0; i < 12; i += 4) {
      guest::StoreU32(depth_parameters + i, 0);
    }
    if (fixed) {
      guest::StoreU32(depth_parameters + 4, 0xFFFFFFFF);
    } else {
      guest::StoreU32(depth_parameters + 0,
                      schema::CameraSurface(color).edram_bytes() / 5120);
    }
    depth = gr::CreateSurface(p.viewport_width(), p.viewport_height(), 0x1A220197, samples,
                              depth_parameters);
    // Their targets' scale (native/surface_classes.h): the mirror (3) and the
    // car reflections (4) by reflection_resolution, the minimap (19) at the
    // frame's, the projector, ground-shadow and self-shadow passes (10-18,
    // 20) by shadow_resolution.
    const native::SurfaceClass surface_class = type == 3 || type == 4 ? native::SurfaceClass::kReflection
                                               : type == 19 ? native::SurfaceClass::kFrame
                                                            : native::SurfaceClass::kShadow;
    native::SetSurfaceClass(color, surface_class);
    native::SetSurfaceClass(depth, surface_class);
    vo::UnlockDevice(calls.video_output(1), local);
  }
  p.set_color_surface(color);
  p.set_depth_surface(depth);
}

uint32_t InitPass(uint32_t pass, uint32_t type, const PassInitCalls& calls) {
  ITC_NATIVE_RUNNING("sub_820A3DB0 CameraPass::Init");
  // The game's float constants (words at 0x82000000 + offset), copied as
  // the original's lfs and stfs do (none is a NaN): the image's .rdata
  // words (never written) as their bits, read from the image only for an
  // offset not listed.
  auto constant = [](uint32_t offset) -> uint32_t {
    switch (offset) {
      case 2608: return 0x3F800000u;  // 1.0
      case 2612: return 0x00000000u;  // 0.0
      case 7820: return 0x42A00000u;  // 80
      case 8108: return 0x43800000u;  // 256
      case 8112: return 0x42200000u;  // 40
      case 8116: return 0x3FC90FDBu;  // pi / 2
      case 8120: return 0x43160000u;  // 150
      case 8124: return 0x3DCCCCCDu;  // 0.1
      case 8128: return 0x43FA0000u;  // 500
      case 8132: return 0x3F490FDBu;  // pi / 4
      case 8136: return 0x453B8000u;  // 3000
      case 8140: return 0x459C4000u;  // 5000
      case 8144: return 0x3F3BB6DBu;  // 0.733
      case 8148: return 0x44FA0000u;  // 2000
      case 8152: return 0x41200000u;  // 10
      case 8156: return 0x442694DAu;  // 666.33
      default: return guest::LoadU32(0x82000000 + offset);
    }
  };
  // A word into a field (the constants' bits into the float ones, as words).
  auto store = [&](uint32_t field, uint32_t value) { guest::StoreU32(field, value); };
  const Cam p(pass);
  p.set_color_surface(0);
  p.set_depth_surface(0);
  calls.construct();
  if (type <= 20) {
    uint32_t width = 256, height = 256;
    uint32_t y = 0;
    uint32_t settings_544 = constant(2608);
    uint32_t far_548 = constant(7820);
    uint32_t settings_524 = constant(2608);
    uint32_t settings_552 = 0;
    uint32_t clear_color = 0xFF000000;
    bool field_of_view = true;
    uint32_t fov = constant(8116);
    if (type == 0) {
      width = VideoOutput(calls.video_output(0)).display_width();
      height = VideoOutput(calls.video_output(1)).display_height();
      settings_524 = constant(8144);
      far_548 = constant(8140);
      field_of_view = false;
    } else if (type <= 3) {
      width = type == 3 ? 512 : 1024;
      height = type == 3 ? 128 : 288;
      y = type == 2 ? 288 : 0;
      far_548 = constant(type == 3 ? 8128 : 8136);
      settings_552 = 1;
      fov = constant(8132);
    } else if (type <= 9) {
      settings_544 = constant(8124);
      if (type == 4) {
        far_548 = constant(Mode(1) == 0 ? 8120 : 7820);
      } else if (type == 7) {
        far_548 = constant(8112);
      }
    } else if (type <= 18) {
      static constexpr uint32_t kSizes[9] = {1024, 512, 1024, 512, 256, 256, 512, 256, 256};
      width = height = kSizes[type - 10];
    } else if (type == 19) {
      far_548 = constant(8108);
      clear_color = 0;
    } else {
      width = height = 1024;
    }
    p.set_viewport_x(0);
    p.set_viewport_y(y);
    p.set_viewport_width(width);
    p.set_viewport_height(height);
    p.set_unknown_512(0);
    store(p.zoom_address(), constant(8156));
    store(p.unknown_520_address(), constant(2608));
    store(p.unknown_524_address(), settings_524);
    store(p.unknown_528_address(), constant(2612));
    store(p.unknown_532_address(), constant(8152));
    store(p.unknown_536_address(), constant(8148));
    store(p.unknown_540_address(), constant(8148));
    store(p.init_near_address(), settings_544);
    store(p.init_far_address(), far_548);
    p.set_unknown_552(settings_552);
    p.set_unknown_556(0);
    p.set_unknown_560(1);
    p.set_clear_color(clear_color);
    p.set_unknown_568(1);
    p.set_clear_depth(0);
    if (field_of_view) {
      store(p.field_of_view_address(), fov);
    }
  }
  // lfs and stfs through a double, as the original.
  p.set_near(float(double(p.init_near())));
  p.set_far(float(double(p.init_far())));
  p.set_type(type);
  p.set_enabled(0);
  // fcfid of the sign-extended words, then frsp.
  p.set_width(float(double(int64_t(int32_t(p.viewport_width())))));
  p.set_height(float(double(int64_t(int32_t(p.viewport_height())))));
  calls.update();
  calls.set_up_surfaces();
  return 0;
}

uint32_t InitPasses(const PassesInitCalls& calls) {
  ITC_NATIVE_RUNNING("sub_8209F960 CameraPasses::InitPasses");
  for (uint32_t i = 0; i < kPassCount; i++) {
    calls.init_pass(Pass(i), i, G::init_argument());
  }
  const uint32_t mode = G::mode();
  if (!SetMode(1, mode)) {
    calls.set_mode(mode);
  }
  return mode;
}

uint32_t InitAll(const PassesInitCalls& calls) {
  ITC_NATIVE_RUNNING("sub_8209F9B8 CameraPasses::Init");
  for (uint32_t at : {G::init_argument_address(), G::mode_address(),
                      G::render_target_0_address(), G::render_target_1_2d_address(),
                      G::render_target_1_cube_address(), G::render_target_2_address(),
                      G::render_target_3_address(), G::render_target_4_address(),
                      G::render_target_5_address(), G::render_target_6_address(),
                      G::render_target_7_address(), G::render_target_8_address(),
                      G::render_target_9_address(), G::render_target_10_address(),
                      G::render_target_11_address()}) {
    guest::StoreU32(at, 0);
  }
  return InitPasses(calls);
}

void Enable(uint32_t pass) {
  ITC_NATIVE_RUNNING("sub_820A0968 CameraPass::Enable");
  Cam(pass).set_enabled(1);
}

void Disable(uint32_t pass) {
  ITC_NATIVE_RUNNING("sub_820A0958 CameraPass::Disable");
  Cam(pass).set_enabled(0);
}

namespace {

// Whether this main-loop pass draws the reflection passes (4, and 5-9 in
// mode 1): not on --delta_time's render-only passes with
// --reflection_rate=reduced. Counts both every 5 s in races (info log).
bool ReflectionRateReduced() {
  static const bool reduced = [] {
    const std::string& rate = ITC_FLAG(reflection_rate);
    if (rate != "full" && rate != "reduced") {
      ITC_LOG_WARN("--reflection_rate={}: not full or reduced; full", rate);
    }
    return rate == "reduced";
  }();
  return reduced;
}

// The reflection passes (bit n: pass 4 + n) the last EnableForView would
// have enabled had it drawn reflections (StartPassReflections).
uint32_t g_reflection_passes_wanted = 0;

bool ReflectionsThisPass() {
  const bool skip = ReflectionRateReduced() && frame_pacing::DeltaTimeOn() &&
                    frame_pacing::GameMessages_IsRenderOnlyPass();
  // Counted once a pass (a race pass calls EnableForView twice: the draw
  // step and the car scene's draw).
  static uint64_t drawn = 0, skipped = 0, counted_pass = ~0ull;
  static auto last = std::chrono::steady_clock::now();
  const uint64_t pass = frame_pacing::GameMessages_PassNumber();
  if (pass != counted_pass) {
    counted_pass = pass;
    (skip ? skipped : drawn)++;
  }
  const auto now = std::chrono::steady_clock::now();
  if (now - last >= std::chrono::seconds(5)) {
    last = now;
    if (skipped != 0 || frame_pacing::GameMessages_InRace()) {
      ITC_LOG_INFO("camera passes: reflection pass 4 drawn on {} passes, skipped on {} "
                   "render-only passes",
                   drawn, skipped);
    }
    drawn = skipped = 0;
  }
  return !skip;
}

}  // namespace

uint32_t EnableForView() {
  ITC_NATIVE_RUNNING("sub_820AA1A8 CameraPasses::EnableForView");
  if (G::viewports().split() == 0) {
    for (uint32_t i : {0, 10, 11, 12, 19, 20}) {
      Enable(Pass(i));
    }
    const uint32_t view_mode = G::viewports().first().view_mode();
    if ((view_mode == 2 || view_mode == 1) && ITC_FLAG(hud_mirror)) {
      Enable(Pass(3));
    }
  } else {
    for (uint32_t i : {1, 2, 13, 14, 15, 16, 17, 18, 20}) {
      Enable(Pass(i));
    }
  }
  // The reflection passes: with --delta_time only on logic passes (the 360
  // drew them at 30 a second); on render-only passes they stay disabled, so
  // nothing records their scene draws, clear or resolve, and the cars sample
  // the resolve destination (render target 1's texture, which only passes
  // 4-9 resolve into) as the last logic pass left it. (Render-only passes
  // are races' alone, and a race's first pass is a logic pass.)
  g_reflection_passes_wanted = !ITC_FLAG(car_reflections) ? 0u : Mode(1) == 1 ? 0x3Fu : 1u;
  bool reflections = ITC_FLAG(car_reflections) && ReflectionsThisPass();
#if defined(ITC_ENHANCED_RENDERING)
  if (vr::PaintBare()) {
    reflections = false;
    g_reflection_passes_wanted = 0;
  }
#endif
  // r3 as the original leaves it (the last pass it enables) either way.
  if (Mode(1) == 1) {
    for (uint32_t i = 4; i <= 9 && reflections; i++) {
      Enable(Pass(i));
    }
    return Pass(9);
  }
  if (reflections) {
    Enable(Pass(4));
  }
  return Pass(4);
}

void StartPassReflections(bool render_only) {
  // A race pass collects the reflection passes' scene draws (the course's
  // and the cars' records check each pass's enabled word) before its draw
  // step's EnableForView records their clear and resolve: the collection
  // sees what the last pass left. Set at the pass's start to what this
  // pass's EnableForView will decide, so both agree (else a logic pass
  // after a render-only one cleared and resolved pass 4 with nothing drawn
  // into it, and the cars showed an empty reflection).
  if (!ReflectionRateReduced() || !frame_pacing::DeltaTimeOn()) {
    return;
  }
  for (uint32_t n = 0; n < 6; n++) {
    if (((g_reflection_passes_wanted >> n) & 1) != 0 && !render_only) {
      Enable(Pass(4 + n));
    } else {
      Disable(Pass(4 + n));
    }
  }
}

void SetNear(double near) {
  ITC_NATIVE_RUNNING("sub_820AA368 CameraPasses::SetNear");
  Stfs(Cam(Pass(0)).near_address(), near);
}

bool ReleaseSurfaces(uint32_t pass,
                     const std::function<void(uint32_t surface, uint32_t field)>& release) {
  ITC_NATIVE_RUNNING("sub_820A0C40 CameraPass::ReleaseSurfaces");
  const Cam p(pass);
  const int32_t type = int32_t(p.type());
  if (type < 3 || (type > 4 && uint32_t(type - 10) > 10)) {
    return false;
  }
  for (uint32_t field : {p.color_surface_address(), p.depth_surface_address()}) {
    const uint32_t surface = guest::LoadU32(field);
    if (surface != 0) {
      release(surface, field - pass);
      guest::StoreU32(field, 0);
    }
  }
  return true;
}

void FromViewport(uint32_t pass, uint32_t player, uint32_t entry) {
  ITC_NATIVE_RUNNING("sub_820AA4A8 CameraPass::FromViewport");
  const Cam p(pass);
  // The player's viewport (the Viewports' +0 or +4, lone host-order words:
  // read as members; anything else through the layout as before).
  const schema::Viewports viewports = G::viewports();
  const schema::ViewportsData* vd = player < 2 ? viewports.direct() : nullptr;
  const uint32_t viewport = vd ? (player == 0 ? vd->first : vd->second)
                               : uint32_t(viewports.load_at(player << 2, 4));
  const Entry at(viewport + Entry::kSize * entry);
  for (uint32_t i = 0; i < 48; i += 8) {
    const uint32_t high = guest::LoadU32(at.eye_x_address() + i);
    const uint32_t low = guest::LoadU32(at.eye_y_address() + i);
    guest::StoreU32(p.eye_x_address() + i, high);
    guest::StoreU32(p.eye_y_address() + i, low);
  }
  PassSetZoom(pass, Lfs(at.zoom_address()));
#if defined(ITC_ENHANCED_RENDERING)
  // The main view from the cockpit in VR: wide enough for both eyes, which no zoom gives (its angle,
  // the whole view's up and down, is an arc tangent: under 90 degrees).
  if (pass == Pass(0) && entry == 0 && vr::CockpitView()) {
    Stfs(p.field_of_view_address(), 2.0 * std::atan(vr::ViewTangent()));
  }
#endif
  guest::StoreU32(p.far_address(), Through(guest::LoadU32(at.far_address())));
  guest::StoreU32(p.roll_address(), Through(guest::LoadU32(at.roll_address())));
}

void PassSetZoom(uint32_t pass, double zoom) {
  ITC_NATIVE_RUNNING("sub_820AA378 CameraPass::SetZoom");
  const Cam p(pass);
  Stfs(p.zoom_address(), zoom);
  const int32_t height = int32_t(p.viewport_height());
  const double h = double(float(double(int64_t(height))));
  const double ratio = Fdivs(Fmuls(h, kHalf), zoom);
  const double angle = double(float(c_runtime::Atan(ratio)));
  Stfs(p.field_of_view_address(), WrapAngle(angle));
}

bool ReleaseViewports() {
  ITC_NATIVE_RUNNING("sub_820AA430 Viewports::Release");
  const schema::Viewports block = G::viewports();
  if (!memory::IsPages(block.address) || !memory::IsPages(block.first().address) ||
      !memory::IsPages(block.second().address)) {
    return false;
  }
  memory::FreePages(G::viewports().first().address);
  memory::FreePages(G::viewports().second().address);
  // A host object (E5 step 5): deleted in place of the VirtualFree at
  // 0x820AA484 (which returned 1).
  G::viewports().Delete();
  G::set_viewports(0);
  return true;
}

void ViewportSetZoom(uint32_t viewport, double zoom) {
  ITC_NATIVE_RUNNING("sub_820AAE90 Viewport::SetZoom");
  const uint32_t size = kCubeMapSize;
  const double half = Fmuls(double(float(double(int64_t(uint64_t(size))))), kHalf);
  const double angle = double(float(c_runtime::Atan(half)));
  auto entry = [&](uint32_t i) { return Entry(viewport + Entry::kSize * i); };
  Stfs(entry(0).zoom_address(), zoom);
  Stfs(entry(1).zoom_address(), zoom);
  const double fixed = Fmuls(angle, kTwoOverPi);
  for (uint32_t i = 2; i <= 7; i++) {
    Stfs(entry(i).zoom_address(), fixed);
  }
  for (uint32_t i = 8; i <= 17; i++) {
    Stfs(entry(i).zoom_address(), zoom);
  }
  const double inverse = Fdivs(kOne, Lfs(Viewport(viewport).far_18_address()));
  Stfs(entry(18).zoom_address(), Fmuls(inverse, kZoomScale));
  Stfs(entry(19).zoom_address(), zoom);
}

void ViewportSetRoll(uint32_t viewport, double angle) {
  ITC_NATIVE_RUNNING("sub_820AA2D0 Viewport::SetRoll");
  const double pi = kPi;
  double x = Fadds(angle, pi);
  const double two_pi = kTwoPi;
  while (x > two_pi) {
    x = Fsubs(x, two_pi);
  }
  const double zero = kZero;
  while (x < zero) {
    x = Fadds(x, two_pi);
  }
  x = Fsubs(x, pi);
  auto entry = [&](uint32_t i) { return Entry(viewport + Entry::kSize * i); };
  Stfs(entry(0).roll_address(), x);
  Stfs(entry(1).roll_address(), Fneg(x));
  for (uint32_t i = 2; i <= 17; i++) {
    Stfs(entry(i).roll_address(), x);
  }
  Stfs(entry(19).roll_address(), x);
}

uint32_t ViewportUpdateEntries(uint32_t viewport) {
  ITC_NATIVE_RUNNING("sub_820AA550 Viewport::UpdateEntries");
  const uint32_t v = viewport;
  const Viewport vp(v);
  auto entry = [&](uint32_t i) { return v + Entry::kSize * i; };
  auto E = [&](uint32_t e) { return Entry(e); };
  // A word copied through a float register (lfs, stfs): its bits.
  auto copy = [&](uint32_t to, uint32_t from) {
    guest::StoreU32(to, Through(guest::LoadU32(from)));
  };
  auto copy4 = [&](uint32_t to, uint32_t from) {
    for (uint32_t i = 0; i < 16; i += 4) {
      copy(to + i, from + i);
    }
  };
  // Entry 0's eye, target and up kept (eight bytes at a time).
  for (uint32_t i = 0; i < 48; i += 8) {
    const uint32_t high = guest::LoadU32(E(v).eye_x_address() + i);
    const uint32_t low = guest::LoadU32(E(v).eye_y_address() + i);
    guest::StoreU32(vp.last_view_address() + i, high);
    guest::StoreU32(vp.last_view_address() + 4 + i, low);
  }
  copy4(E(v).eye_address(), vp.eye_address());
  copy4(E(v).target_address(), vp.target_address());
  copy4(E(v).up_address(), vp.up_address());
  // Entry 1: along the target's direction, y fixed, normalized, scaled and
  // put on the eye.
  const uint32_t e1 = entry(1), t1 = E(e1).target_address();
  const uint32_t from = vp.view_mode() == 1 ? vp.view1_target_address() : vp.target_address();
  Stfs(t1, Fsubs(Lfs(from), Lfs(vp.eye_x_address())));
  Stfs(t1 + 4, Fsubs(Lfs(from + 4), Lfs(vp.eye_y_address())));
  Stfs(t1 + 8, Fsubs(Lfs(from + 8), Lfs(vp.eye_z_address())));
  guest::StoreU32(E(e1).target_y_address(), Through(kEntry1TargetY));
  {
    FlushToZero flush;
    Stvx(t1, Normalize(Lvx(t1)));
  }
  const double scale = kMinusOne;
  for (uint32_t i = 0; i < 12; i += 4) {
    Stfs(t1 + i, Fmuls(Lfs(t1 + i), scale));
  }
  for (uint32_t i = 0; i < 12; i += 4) {
    Stfs(t1 + i, Fadds(Lfs(t1 + i), Lfs(vp.eye_address() + i)));
  }
  if (precise::Wanted()) {
    // (The same, unrounded.)
    precise::Double3 along = precise::Between(vp.eye_address(), from);
    along[1] = double(std::bit_cast<float>(kEntry1TargetY));
    precise::Note(t1, precise::AddScaled(precise::Exact(vp.eye_address()), precise::Unit(along),
                                         scale));
  }
  copy4(E(e1).eye_address(), vp.eye_address());
  copy4(E(e1).up_address(), vp.up_address());
  // The rest: one, zero.
  const uint32_t mode = Mode(1);
  const double one = kOne;
  const double zero = kZero;
  auto up = [&](uint32_t e, double x, double y, double z, double w) {
    Stfs(E(e).up_x_address(), x);
    Stfs(E(e).up_y_address(), y);
    Stfs(E(e).up_z_address(), z);
    Stfs(E(e).up_w_address(), w);
  };
  const uint32_t e2 = entry(2);
  if (mode == 0) {
    copy4(E(e2).eye_address(), vp.look_address());
    copy4(E(e2).target_address(), E(v).eye_address());
    up(e2, zero, one, zero, one);
  } else if (mode == 1) {
    copy4(E(e2).eye_address(), vp.look_address());
    Stfs(E(e2).target_x_address(), Fadds(Lfs(E(e2).eye_x_address()), one));
    copy(E(e2).target_y_address(), E(e2).eye_y_address());
    copy(E(e2).target_z_address(), E(e2).eye_z_address());
    up(e2, zero, one, zero, zero);
  }
  // An entry at `eye` looking one unit along an axis (0 x, 1 y, 2 z) one
  // way or the other.
  auto face = [&](uint32_t e, uint32_t eye, uint32_t axis, bool plus) {
    copy4(E(e).eye_address(), eye);
    for (uint32_t k = 0; k < 3; k++) {
      if (k == axis) {
        const double c = Lfs(E(e).eye_address() + 4 * k);
        Stfs(E(e).target_address() + 4 * k, plus ? Fadds(c, one) : Fsubs(c, one));
      } else {
        copy(E(e).target_address() + 4 * k, E(e).eye_address() + 4 * k);
      }
    }
  };
  face(entry(3), vp.look_address(), 0, false);
  up(entry(3), zero, one, zero, zero);
  face(entry(4), vp.look_address(), 1, true);
  up(entry(4), zero, zero, scale, zero);
  face(entry(5), vp.look_address(), 1, false);
  up(entry(5), zero, zero, one, zero);
  face(entry(6), vp.look_address(), 2, true);
  up(entry(6), zero, one, zero, zero);
  face(entry(7), vp.look_address(), 2, false);
  up(entry(7), zero, one, zero, zero);
  for (uint32_t i = 8; i <= 16; i++) {
    face(entry(i), E(v).eye_address(), 2, false);
    up(entry(i), zero, one, zero, one);
  }
  const uint32_t e17 = entry(17);
  copy4(E(e17).eye_address(), vp.eye_address());
  copy4(E(e17).target_address(), vp.target_address());
  copy4(E(e17).up_address(), vp.up_address());
  const uint32_t e18 = entry(18);
  const Entry top(e18);
  const double height = Fmuls(Lfs(vp.far_18_address()), kHalf);
  copy(top.eye_x_address(), vp.look_x_address());
  Stfs(top.eye_y_address(), height);
  copy(top.eye_z_address(), vp.look_z_address());
  Stfs(top.eye_w_address(), one);
  copy(top.target_x_address(), vp.look_x_address());
  Stfs(top.target_y_address(), zero);
  copy(top.target_z_address(), vp.look_z_address());
  Stfs(top.target_w_address(), one);
  up(e18, zero, zero, one, one);
  face(entry(19), E(v).eye_address(), 2, false);
  up(entry(19), zero, one, zero, one);
  return entry(16);
}

uint32_t ViewportUpdate(uint32_t viewport) {
  ITC_NATIVE_RUNNING("sub_820AAE40 Viewport::Update");
  return ViewportUpdateEntries(viewport);
}

uint32_t ViewportSet(uint32_t viewport, uint32_t eye, uint32_t target, uint32_t up,
                     uint32_t fourth) {
  ITC_NATIVE_RUNNING("sub_820AAE48 Viewport::Set");
  uint32_t to = Viewport(viewport).eye_address();
  for (uint32_t from : {eye, target, up, fourth}) {
    for (uint32_t i = 0; i < 16; i += 8) {
      const uint32_t high = guest::LoadU32(from + i);
      const uint32_t low = guest::LoadU32(from + i + 4);
      guest::StoreU32(to + i, high);
      guest::StoreU32(to + i + 4, low);
    }
    to += 16;
  }
  return ViewportUpdateEntries(viewport);
}

uint32_t ViewportLookAt(uint32_t viewport, uint32_t eye, uint32_t target) {
  ITC_NATIVE_RUNNING("sub_820AAF68 Viewport::LookAt");
  auto copy16 = [&](uint32_t to, uint32_t from) {
    for (uint32_t i = 0; i < 16; i += 8) {
      const uint32_t high = guest::LoadU32(from + i);
      const uint32_t low = guest::LoadU32(from + i + 4);
      guest::StoreU32(to + i, high);
      guest::StoreU32(to + i + 4, low);
    }
  };
  const Viewport vp(viewport);
  copy16(vp.eye_address(), eye);
  copy16(vp.target_address(), target);
  const uint32_t zero = Bits(kZero), one = Bits(kOne);
  guest::StoreU32(vp.up_x_address(), zero);
  guest::StoreU32(vp.up_y_address(), one);
  guest::StoreU32(vp.up_z_address(), zero);
  guest::StoreU32(vp.up_w_address(), one);
  copy16(vp.look_address(), target);
  return ViewportUpdateEntries(viewport);
}

// The passes' chunks are pass lists of ours since step 5 of the shader
// rework (draws/frame/frame.h, docs/archived_docs/shader-rework-step5-frame.md): each
// chunk the original recorded is a chain of ops in its order, with a
// marker chunk in its place.

uint32_t RecordViewport(uint32_t pass) {
  ITC_NATIVE_RUNNING("sub_820A0978 CameraPass::RecordViewport");
  // Command 30: the pass's viewport (halfwords, as the original's), depths
  // 0.0 to 1.0.
  const Cam p(pass);
  draws::frame::Chain chain;
  chain.Viewport(uint16_t(p.viewport_x()), uint16_t(p.viewport_y()),
                 uint16_t(p.viewport_width()), uint16_t(p.viewport_height()), float(kZero),
                 float(kOne));
  return chain.Marker();
}

uint32_t RecordClear(uint32_t flags, uint32_t color, uint32_t depth) {
  ITC_NATIVE_RUNNING("sub_8209FA38 RecordClear");
  // Command 26: the flags, the color, the depth (an unsigned integer, as a
  // float), stencil 0.
  draws::frame::Chain chain;
  chain.Clear(flags, color, float(double(int64_t(uint64_t(depth)))), 0);
  return chain.Marker();
}

namespace {

// Commands 23 (the four render targets, `surfaces` the pass's color surface
// each, else 0) and 24 (the depth surface, +580).
void Targets(draws::frame::Chain& chain, uint32_t pass, bool surfaces) {
  for (uint32_t i = 0; i < 4; i++) {
    chain.RenderTarget(i, surfaces ? Cam(pass).color_surface().address : 0);
  }
  chain.DepthTarget(Cam(pass).depth_surface().address);
}

// The second chunk: command 7 (pixel bool 0 = `value`).
draws::frame::Chain ConstantsChain(uint32_t value) {
  draws::frame::Chain chain;
  chain.Constants(1, 2, 0, 1, &value);
  return chain;
}

}  // namespace

Submissions RecordBegin(uint32_t pass) {
  ITC_NATIVE_RUNNING("sub_820A0CC0 CameraPass::RecordBegin");
  const Cam p(pass);
  const uint32_t type = p.type();
  Submissions out;
  if (type == 3 || type == 4 || type == 19) {
    draws::frame::Chain chain;
    Targets(chain, pass, true);
    const uint32_t depth = p.clear_depth();
    chain.Clear(49, p.clear_color(), float(double(int64_t(uint64_t(depth)))), 0);
    out.count = 1;
    out.chunk[0] = chain.Marker();
    out.key[0] = type == 3 ? 49 : type == 4 ? 55 : 103;
    return out;
  }
  if (type < 10 || type > 20 || type == 19) {
    return out;
  }
  // Types 10 to 18 and 20: their render targets, a clear and the constants'
  // chunk. In threes: 10, 13, 16 (no surfaces, flags 48); 11, 14, 17 and 12,
  // 15, 18 (the surface, flags 49).
  // The original's type 20 clears only when pass 10 is disabled: on the
  // 360 its depth surface shares EDRAM with pass 10's, whose resolve
  // clears it to 0 after (flag 0x200), so type 20 starts from 0 and its
  // draws (GREATER_EQUAL) write over it. Our targets don't share memory:
  // without its own clear it kept its first contents (1.0), nothing passed,
  // and the cars sampling it as their shadow map shadowed themselves
  // everywhere (the parking area's dark cars, whose one light is shadowed).
  // So it always clears, as the original does without pass 10: the same
  // start the 360 gives it.
  const uint32_t set = type == 20 ? 0 : (type - 10) % 3;
  draws::frame::Chain chain;
  Targets(chain, pass, set != 0);
  chain.Clear(set == 0 ? 48 : 49, 0, float(kZero), 0);
  out.count = 2;
  out.chunk[0] = chain.Marker();
  out.chunk[1] = ConstantsChain(1).Marker();
  static constexpr uint32_t kFirst[3] = {16, 4, 13}, kLast[3] = {41, 29, 38};
  if (type == 20) {
    out.key[0] = 22;
    out.key[1] = 161;
  } else if (type >= 16) {
    out.key[0] = kLast[set];
    out.key[1] = 382;
  } else {
    out.key[0] = kFirst[set];
    out.key[1] = 161;
  }
  draws::course_frame::OnUseProjTex(out.key[1], true);  // our draws' copy
  draws::cars::OnUseProjTex(out.key[1], true);
  return out;
}

Submissions RecordEnd(uint32_t pass, base::FunctionRef<uint32_t(uint32_t id)> render_target) {
  ITC_NATIVE_RUNNING("sub_820A1C30 CameraPass::RecordEnd");
  const uint32_t type = Cam(pass).type();
  if (type < 3 || type > 20) {
    return Submissions{};
  }
  // The render target's id, the resolve's mode (its flags) and face (its
  // slice), whether the constants' chunk follows, and the keys.
  uint32_t id, mode, face = 0;
  bool constants = false;
  Submissions out;
  if (type <= 9) {
    id = type == 3 ? 0 : 1;
    mode = 768;
    face = type <= 4 ? 0 : type - 4;
    static constexpr uint32_t kKeys[] = {54, 60, 66, 72, 78, 84, 90};
    out.key[0] = kKeys[type - 3];
  } else if (type <= 18) {
    const uint32_t set = (type - 10) % 3;
    id = type - 8;
    mode = set == 0 ? 516 : 0;
    constants = true;
    static constexpr uint32_t kFirst[3] = {20, 12, 15}, kLast[3] = {45, 37, 40};
    out.key[0] = type >= 16 ? kLast[set] : kFirst[set];
    out.key[1] = 603;
  } else if (type == 19) {
    id = 11;
    mode = 768;
    out.key[0] = 105;
  } else {
    id = 12;
    mode = 4;
    constants = true;
    out.key[0] = 24;
    out.key[1] = 603;
  }
  // Command 25: the bound target resolved into the render target's texture
  // (its destination only: no rectangle, point or clear color given), level
  // 0, slice the face, clear Z 0.0, stencil 0.
  draws::frame::Chain chain;
  const uint32_t texture = render_target(id);
  const float no_color[4] = {};
  chain.Resolve(mode, texture, face != 0, no_color, float(kZero), 0);
  out.count = 1;
  out.chunk[0] = chain.Marker();
  if (constants) {
    out.count = 2;
    out.chunk[1] = ConstantsChain(0).Marker();
    draws::course_frame::OnUseProjTex(out.key[1], false);  // our draws' copy
    draws::cars::OnUseProjTex(out.key[1], false);
  }
  return out;
}

void RecordBegins(base::FunctionRef<void(uint32_t pass)> record) {
  ITC_NATIVE_RUNNING("sub_8209F8A0 CameraPasses::RecordBegins");
  for (uint32_t i = 0; i < kPassCount; i++) {
    if (Cam(Pass(i)).enabled() != 0) {
      record(Pass(i));
    }
  }
}

void RecordEnds(base::FunctionRef<void(uint32_t pass)> record) {
  ITC_NATIVE_RUNNING("sub_8209F900 CameraPasses::RecordEnds");
  for (uint32_t i = 0; i < kPassCount; i++) {
    if (Cam(Pass(i)).enabled() != 0) {
      record(Pass(i));
    }
  }
}

#if defined(ITC_ENHANCED_RENDERING)
precise::PassView precise::RelativeView(uint32_t pass) {
  const Cam p(pass);
  PassView out;
  const Double3 eye =
      Sub(Exact(p.eye_x_address()), Double3{g_main.x, g_main.y, g_main.z});
  const Double3 forward = Between(p.eye_x_address(), p.target_x_address(), &out.exact_turn);
  vl::Mat4 view = std::bit_cast<vl::Mat4>(
      ViewMatrix(eye, forward, Rounded(LoadPoint(p.up_x_address()))));
  vl::Mat4 turn, product;
  matrix_math::RotateZ(view, view, guest::LoadFloat(p.roll_address()), turn, {0, 0, 0});
  matrix_math::Multiply(product, view, LoadMatrix(p.projection_address()));
  out.view = std::bit_cast<Matrix>(view);
  out.view_projection = std::bit_cast<Matrix>(product);
  return out;
}

namespace {

// Each pass's view-projection as its update left it: one that differs was
// written since by something else.
std::array<precise::Matrix, 21> g_updated{};

// The relative views and view-projections handed out by address, and what
// they were made from.
struct RelativePass {
  std::array<uint32_t, 16> view, view_projection;
  std::array<uint32_t, 8> eye_and_target;
  uint32_t roll = 0;
  draws::camera_relative::Camera main;
  bool made = false;
};
std::array<RelativePass, 21> g_relative_from{};
// SetRelativeViewProjection's: a view-projection and its relative partner.
struct GivenPass {
  std::array<uint32_t, 16> stored, relative;
  bool given = false;
};
std::array<GivenPass, 21> g_given{};
uint32_t g_relative = 0;  // a blob: a view and a view-projection a pass

uint32_t RelativePassAddress(uint32_t pass) {
  const uint32_t index = (pass - Pass(0)) / Cam::kSize;
  if (index >= g_relative_from.size()) {
    return 0;
  }
  if (g_relative == 0) {
    g_relative = memory::NewBlob(128 * uint32_t(g_relative_from.size()), "relative camera passes");
  }
  const uint32_t at = g_relative + 128 * index;
  const Cam p(pass);
  RelativePass now;
  guest::LoadWords(p.view_address(), 16, now.view.data());
  guest::LoadWords(p.view_projection_address(), 16, now.view_projection.data());
  guest::LoadWords(p.eye_x_address(), 8, now.eye_and_target.data());
  now.roll = guest::LoadU32(p.roll_address());
  now.main = precise::Main();
  RelativePass& last = g_relative_from[index];
  if (last.made && last.view == now.view && last.view_projection == now.view_projection &&
      last.eye_and_target == now.eye_and_target && last.roll == now.roll &&
      last.main.x == now.main.x && last.main.y == now.main.y && last.main.z == now.main.z) {
    return at;
  }
  const precise::Double3 main{now.main.x, now.main.y, now.main.z};
  const auto stored = std::bit_cast<precise::Matrix>(now.view_projection);
  precise::Matrix view, view_projection;
  if (stored == g_updated[index]) {
    const precise::PassView relative = precise::RelativeView(pass);
    view = relative.view;
    view_projection = relative.view_projection;
  } else {
    const GivenPass& given = g_given[index];
    view = precise::MovedTo(std::bit_cast<precise::Matrix>(now.view), main);
    view_projection = given.given && given.stored == now.view_projection
                          ? std::bit_cast<precise::Matrix>(given.relative)
                          : precise::MovedTo(stored, main);
  }
  guest::StoreWords(at, 16, std::bit_cast<std::array<uint32_t, 16>>(view).data());
  guest::StoreWords(at + 64, 16, std::bit_cast<std::array<uint32_t, 16>>(view_projection).data());
  now.made = true;
  last = now;
  return at;
}

// --log_precise_camera: how far the relative views are from the game's.
void CheckPass(uint32_t pass) {
  static struct {
    uint32_t views = 0, exact = 0;
    double turn = 0, place = 0, far_out = 0;
  } passes[21];
  static auto logged = std::chrono::steady_clock::now();
  const Cam p(pass);
  const uint32_t index = (pass - Pass(0)) / Cam::kSize;
  if (index >= 21) {
    return;
  }
  auto& s = passes[index];
  const precise::PassView relative = precise::RelativeView(pass);
  const auto view = std::bit_cast<precise::Matrix>(LoadMatrix(p.view_address()));
  const auto stored = precise::Rounded(precise::LoadPoint(p.eye_x_address()));
  // The main camera's place through the relative view and the same place through the game's.
  const auto& main = precise::Main();
  s.views++;
  s.exact += relative.exact_turn;
  for (int i = 0; i < 3; i++) {
    for (int r = 0; r < 3; r++) {
      s.turn = std::max(s.turn, std::abs(double(view[4 * r + i]) - double(relative.view[4 * r + i])));
    }
    const double there = main.x * view[i] + main.y * view[4 + i] + main.z * view[8 + i] + view[12 + i];
    s.place = std::max(s.place, std::abs(there - double(relative.view[12 + i])));
    s.far_out = std::max(s.far_out, std::abs(stored[i]));
  }
  const auto now = std::chrono::steady_clock::now();
  if (now - logged < std::chrono::seconds(5)) {
    return;
  }
  logged = now;
  for (uint32_t i = 0; i < 21; i++) {
    if (passes[i].views != 0) {
      ITC_LOG_INFO("precise camera: pass {} views {} unrounded {}: turn off by {:.6f}, place by "
                   "{:.6f} m, furthest from the middle {:.0f} m",
                   i, passes[i].views, passes[i].exact, passes[i].turn, passes[i].place,
                   passes[i].far_out);
      passes[i] = {};
    }
  }
  ITC_LOG_INFO("precise camera: notes refused {}", precise::g_notes.refused());
}

// The end of a pass's update: the main camera's place kept, unrounded.
void NotePass(uint32_t pass) {
  if (ITC_FLAG(log_precise_camera)) [[unlikely]] {
    precise::g_checking = true;
  }
  if (!precise::Wanted()) {
    return;
  }
  if (const uint32_t index = (pass - Pass(0)) / Cam::kSize; index < g_updated.size()) {
    g_updated[index] = std::bit_cast<precise::Matrix>(LoadMatrix(Cam(pass).view_projection_address()));
  }
  if (pass == Pass(0)) {
    const precise::Double3 eye = precise::Exact(Cam(pass).eye_x_address());
    precise::g_main = {eye[0], eye[1], eye[2]};
  }
  if (precise::g_checking) [[unlikely]] {
    CheckPass(pass);
  }
}

}  // namespace

void precise::LogRefused(const Words3& stored, const Double3& exact,
                         const std::source_location& from) {
  // The first of each caller's, then every 100th.
  static std::array<std::pair<uint32_t, uint64_t>, 32> seen{};
  for (auto& [line, count] : seen) {
    if (count != 0 && line != from.line()) {
      continue;
    }
    line = from.line();
    if (count++ % 100 == 0) {
      const Double3 at = Rounded(stored);
      ITC_LOG_INFO("precise camera: refused at {}:{} ({} so far): stored {:.4f} {:.4f} {:.4f}, "
                   "unrounded {:+.4f} {:+.4f} {:+.4f} from it",
                   from.function_name(), from.line(), count, at[0], at[1], at[2], exact[0] - at[0],
                   exact[1] - at[1], exact[2] - at[2]);
    }
    return;
  }
}

// (A disabled pass is handed over as 0: its own fields' addresses then, as without the relative ones.)
uint32_t precise::RelativeViewAddress(uint32_t pass) {
  const uint32_t at = RelativePassAddress(pass);
  return at != 0 ? at : Cam(pass).view_address();
}
void precise::SetRelativeViewProjection(uint32_t pass, uint32_t matrix) {
  const uint32_t index = (pass - Pass(0)) / Cam::kSize;
  if (index >= g_given.size()) {
    return;
  }
  GivenPass& given = g_given[index];
  guest::LoadWords(Cam(pass).view_projection_address(), 16, given.stored.data());
  guest::LoadWords(matrix, 16, given.relative.data());
  given.given = true;
  g_relative_from[index].made = false;
}
uint32_t precise::RelativeViewProjectionAddress(uint32_t pass) {
  const uint32_t at = RelativePassAddress(pass);
  return at != 0 ? at + 64 : Cam(pass).view_projection_address();
}
#endif

bool PassUpdate(uint32_t pass, uint32_t frame,
                base::FunctionRef<void(uint32_t key)> record_viewport) {
  ITC_NATIVE_RUNNING("sub_820A3978 CameraPass::Update");
  const Cam p(pass);
  if (p.vtable().set_viewport_size() != 0x82593500) {
    return false;
  }
  const uint32_t type = p.type();
  if (type <= 2) {
    record_viewport(type == 2 ? 371 : 150);
  }
  SetViewportSize(pass, p.viewport_width(), p.viewport_height());
  if ((type >= 10 && type <= 18) || type == 20) {
    return true;
  }
  // The forward, target - eye, with w 1.0, into +464 (through the stack, as
  // the original copies it).
  const uint32_t one = Bits(kOne);
  const double fx = Fsubs(Lfs(p.target_x_address()), Lfs(p.eye_x_address()));
  const double fy = Fsubs(Lfs(p.target_y_address()), Lfs(p.eye_y_address()));
  const double fz = Fsubs(Lfs(p.target_z_address()), Lfs(p.eye_z_address()));
  guest::StoreU32(p.forward_x_address(), Bits(fx));
  guest::StoreU32(p.forward_y_address(), Bits(fy));
  guest::StoreU32(p.forward_z_address(), Bits(fz));
  guest::StoreU32(p.forward_w_address(), one);
  simde__m128 forward;
  {
    FlushToZero flush;
    Stvx(p.forward_x_address(), Normalize(Lvx(p.forward_x_address())));
  }
  // The normalized forward as the stack copy reads it back (w normalized
  // too), then +476 = 1.0.
  forward = VectorOf(guest::LoadU32(p.forward_x_address()),
                     guest::LoadU32(p.forward_y_address()),
                     guest::LoadU32(p.forward_z_address()),
                     guest::LoadU32(p.forward_w_address()));
  guest::StoreU32(p.forward_w_address(), one);
  const simde__m128 up = Lvx(p.up_x_address());
  const uint32_t zero = Bits(kZero);
  simde__m128 right, up2;
  {
    FlushToZero flush;
    right = NegMulSub(Shuffle<0x78>(up), Shuffle<0x9C>(forward),
                      Mul(Shuffle<0x9C>(up), Shuffle<0x78>(forward)));
    right = Normalize(right);
    forward = Normalize(forward);
    up2 = NegMulSub(Shuffle<0x78>(forward), Shuffle<0x9C>(right),
                    Mul(Shuffle<0x9C>(forward), Shuffle<0x78>(right)));
  }
  // -eye (each word negated through a float register).
  uint32_t eye[4];
  for (uint32_t i = 0; i < 4; i++) {
    eye[i] = Bits(Fneg(Lfs(p.eye_x_address() + 4 * i)));
  }
  const simde__m128 minus_eye = VectorOf(eye[0], eye[1], eye[2], eye[3]);
  simde__m128 dots[3];
  {
    FlushToZero flush;
    dots[0] = Dot3(minus_eye, right);
    dots[1] = Dot3(minus_eye, up2);
    dots[2] = Dot3(minus_eye, forward);
  }
  // The view (the original's frame + 128, a host matrix noted under that
  // address: the host-order plan's wave D): the right, up and forward as
  // columns, -eye's dots as the fourth row.
  const uint32_t view_id = frame + 128;
  vl::Mat4 view;
  {
    uint32_t w[16];
    const simde__m128 columns[3] = {right, up2, forward};
    for (uint32_t row = 0; row < 3; row++) {
      for (uint32_t column = 0; column < 3; column++) {
        w[4 * row + column] = Through(WordOf(columns[column], int(row)));
      }
      w[4 * row + 3] = zero;
    }
    for (uint32_t column = 0; column < 3; column++) {
      w[12 + column] = Through(WordOf(dots[column], 0));
    }
    w[15] = one;
    std::memcpy(&view, w, sizeof(view));
  }
  // Copied to +16 (Matrix::Copy, apart: the words stored) and turned by the
  // roll (Matrix::RotateZ, its turn the original's frame - 80, a host
  // matrix), as the original's calls, noted with the data under the
  // addresses they had.
  const uint32_t view_out = p.view_address();
  StoreMatrix(view_out, view);
  vl::Mat4 turn;
  matrix_math::RotateZ(view, view, guest::LoadFloat(p.roll_address()), turn,
                       {view_out, view_out, frame - 80});
  StoreMatrix(view_out & ~0xFu, view);
  // +480: the up again, from the forward at +464 (w 1.0) and +432.
  {
    FlushToZero flush;
    const simde__m128 f = Lvx(p.forward_x_address());
    const simde__m128 u = Lvx(p.up_x_address());
    Stvx(p.up_again_address(),
         NegMulSub(Shuffle<0x78>(u), Shuffle<0x9C>(f), Mul(Shuffle<0x9C>(u), Shuffle<0x78>(f))));
    Stvx(p.up_again_address(), Normalize(Lvx(p.up_again_address())));
  }
  // +144 = the view (+16, `view`'s words) x the projection (+80).
  const vl::Mat4 projection = LoadMatrix(p.projection_address());
  vl::Mat4 product;
  matrix_math::Multiply(product, view, projection);
  StoreMatrix(p.view_projection_address() & ~0xFu, product);
#if defined(ITC_ENHANCED_RENDERING)
  NotePass(pass);
#endif
  return true;
}

// --- Viewports::Init and Viewport::Init ---

void ViewportInit(uint32_t viewport, double tangent, uint32_t frame,
                  const ViewportCalls& calls) {
  ITC_NATIVE_RUNNING("sub_820AAFF0 Viewport::Init");
  const uint32_t video = calls.video_output(frame);
  const int32_t width = int32_t(VideoOutput(video).display_width());
  const double scaled = Fmuls(double(float(double(int64_t(width)))), double(float(tangent)));
  ViewportSetZoom(viewport, Fmuls(scaled, kHalf));
  const double zero = kZero;
  const double one = kOne;
  ViewportSetRoll(viewport, zero);
  Stfs(Cam(Pass(0)).near_address(), one);
  const Viewport vp(viewport);
  auto entry = [&](uint32_t i) { return Entry(viewport + Entry::kSize * i); };
  vp.set_view_mode(0);
  // The entries' far planes: entry 0 from pass 0, 1 to 16 from passes 3 to
  // 18, 17 the .rdata float at 0x82002814 (10000, as its bits), 18 and 19
  // from passes 19 and 20.
  for (uint32_t i = 0; i < 20; i++) {
    if (i == 17) {
      Stfs(entry(i).far_address(), ImageFloat(0x461C4000));
      continue;
    }
    const uint32_t from = i == 0 ? Cam(Pass(0)).far_address()
                          : i <= 16 ? Cam(Pass(i + 2)).far_address()
                                    : Cam(Pass(i + 1)).far_address();
    Stfs(entry(i).far_address(), Lfs(from));
  }
  for (uint32_t i = 0; i < 20; i++) {
    entry(i).set_unknown_0(0);
  }
  // The three vectors, each made once.
  constexpr uint32_t kOrigin = G::origin_vector_address(), kSide = G::side_vector_address(),
                     kUp = G::up_vector_address();
  if ((G::vector_guard() & 1) == 0) {
    const uint32_t guard = G::vector_guard() | 1;
    Stfs(kOrigin + 0, zero);
    Stfs(kOrigin + 4, zero);
    Stfs(kOrigin + 8, zero);
    Stfs(kOrigin + 12, one);
    G::set_vector_guard(guard);
    c_runtime::AtexitFrom(0x825DAE00, calls.atexit);
  }
  if ((G::vector_guard() & 2) == 0) {
    G::set_vector_guard(G::vector_guard() | 2);
    Stfs(kSide + 0, ImageFloat(0x41200000));  // 0x82001FD8's 10
    Stfs(kSide + 4, zero);
    Stfs(kSide + 8, zero);
    Stfs(kSide + 12, one);
    c_runtime::AtexitFrom(0x825DADF8, calls.atexit);
  }
  if ((G::vector_guard() & 4) == 0) {
    const uint32_t guard = G::vector_guard() | 4;
    Stfs(kUp + 0, zero);
    Stfs(kUp + 4, one);
    Stfs(kUp + 8, zero);
    Stfs(kUp + 12, one);
    G::set_vector_guard(guard);
    c_runtime::AtexitFrom(0x825DADF0, calls.atexit);
  }
  const uint32_t vectors[3] = {kOrigin, kSide, kUp};
  for (uint32_t v = 0; v < 3; v++) {
    for (uint32_t k = 0; k < 4; k++) {
      Stfs(vp.base_eye_address() + 16 * v + 4 * k, Lfs(vectors[v] + 4 * k));
    }
  }
  for (uint32_t v = 0; v < 7; v++) {
    Stfs(vp.unknown_1728_address() + 16 * v + 0, zero);
    Stfs(vp.unknown_1728_address() + 16 * v + 4, zero);
    Stfs(vp.unknown_1728_address() + 16 * v + 8, zero);
    Stfs(vp.unknown_1728_address() + 16 * v + 12, one);
  }
  const double far = ImageFloat(0x45FA0000);  // 0x82002810's 8000
  Stfs(vp.zoom_address(), Lfs(entry(0).zoom_address()));
  Stfs(vp.near_address(), Lfs(Cam(Pass(0)).near_address()));
  Stfs(vp.far_18_address(), far);
  Stfs(entry(18).zoom_address(), ImageFloat(0x4083126F));  // 0x8200280C's
  Stfs(entry(18).far_address(), far);
}

std::optional<uint32_t> ViewportsInit(uint32_t frame, const ViewportCalls& calls) {
  ITC_NATIVE_RUNNING("sub_820AB358 Viewports::Init");
  // tan (sub_825A8A50) as its adapter gives it with nearest rounding set.
  using Fpscr = ::base::FloatMode;
  double tangent;
  if ((Fpscr::getcsr() & Fpscr::RoundMaskVal) != 0 ||
      !c_runtime::Tan(std::bit_cast<double>(uint64_t(guest::LoadU32(0x82002818)) << 32 |
                                            guest::LoadU32(0x8200281C)),
                      &tangent)) {
    return std::nullopt;
  }
  // A host object (E5 step 5) in place of the VirtualAlloc(12) at
  // 0x820AB380; [0x826C2CE8] holds its handle, Viewports::Release deletes it.
  const schema::Viewports block = schema::Viewports::New();
  G::set_viewports(block);
  c_runtime::XMemSet(block.address, 0, schema::Viewports::kSize);
  uint32_t viewport = 0;
  for (uint32_t i = 0; i < 2; i++) {
    viewport = memory::AllocPages(Viewport::kSize, 4096);
    if (i == 0) {
      block.set_first(viewport);
    } else {
      block.set_second(viewport);
    }
    c_runtime::XMemSet(viewport, 0, Viewport::kSize);
    ViewportInit(viewport, tangent, frame - kViewportInitFrame, calls);
  }
  block.set_split(0);
  return viewport;
}

}  // namespace cameras
