// The cameras' unrounded places (docs/camera-relative.md, "The camera").
//
// A camera mode works out its eye and target from the car it follows, adds the
// car's place and stores floats, a millimeter coarse far from the map's
// middle. Beside each stored point the mode notes the same point in doubles
// here; the stored one is never changed. The notes are found by the stored
// floats, as the game copies those from the viewport to its entries, to the
// camera passes, and back from last tick's passes.
//
// The game thread's only.

#pragma once

#include "draws/camera_relative.h"
#include "guest.h"
#include "schema/cameras.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <source_location>

namespace cameras::precise {

using Double3 = std::array<double, 3>;
using Words3 = std::array<uint32_t, 3>;
using draws::camera_relative::Matrix;

inline Double3 Sub(const Double3& a, const Double3& b) {
  return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}
// a + b * s
inline Double3 AddScaled(const Double3& a, const Double3& b, double s) {
  return {a[0] + b[0] * s, a[1] + b[1] * s, a[2] + b[2] * s};
}
inline double Dot(const Double3& a, const Double3& b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
inline Double3 Cross(const Double3& a, const Double3& b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
inline Double3 Unit(const Double3& a) {
  const double size = std::sqrt(Dot(a, a));
  return size > 0.0 ? Double3{a[0] / size, a[1] / size, a[2] / size} : a;
}

// A point through a matrix (row vectors, the place in 12 to 14).
inline Double3 Through(const std::array<float, 16>& m, const Double3& v) {
  Double3 out;
  for (int i = 0; i < 3; i++) {
    out[i] = v[0] * double(m[i]) + v[1] * double(m[4 + i]) + v[2] * double(m[8 + i]) +
             double(m[12 + i]);
  }
  return out;
}

// A view or view-projection that takes world places, made to take places
// measured from `main` (its last row moved).
inline Matrix MovedTo(const Matrix& m, const Double3& main) {
  Matrix out = m;
  for (int c = 0; c < 4; c++) {
    out[12 + c] = float(main[0] * m[c] + main[1] * m[4 + c] + main[2] * m[8 + c] + double(m[12 + c]));
  }
  return out;
}

// The latest notes, newest first when looked for: some ten a pass of the
// game's logic, kept long enough to outlast a tick at a few hundred frames a second.
class Notes {
 public:
  // `exact` for the point stored as `stored`; not taken when they're further
  // apart than rounding puts them (a mistake: the stored one is used then).
  void Add(const Words3& stored, const Double3& exact) {
    // (By the largest of the three: a place along a direction worked out from
    // one large rounded coordinate is off by its rounding in all of them.)
    double largest = 0.0;
    for (const uint32_t word : stored) {
      largest = std::max(largest, std::abs(double(std::bit_cast<float>(word))));
    }
    for (int i = 0; i < 3; i++) {
      const double at = double(std::bit_cast<float>(stored[i]));
      if (!(std::abs(at - exact[i]) <= 1e-4 + largest * 1e-6)) {
        refused_++;
        return;
      }
    }
    next_ = (next_ + 1) % kCount;
    notes_[next_] = {stored, exact, true};
  }
  const Double3* Find(const Words3& stored) const {
    for (uint32_t i = 0; i < kCount; i++) {
      const Note& note = notes_[(next_ + kCount - i) % kCount];
      if (!note.used) {
        break;
      }
      if (note.stored == stored) {
        return &note.exact;
      }
    }
    return nullptr;
  }
  uint64_t refused() const { return refused_; }

 private:
  static constexpr uint32_t kCount = 256;
  struct Note {
    Words3 stored;
    Double3 exact;
    bool used = false;
  };
  std::array<Note, kCount> notes_{};
  uint32_t next_ = 0;
  uint64_t refused_ = 0;
};

// A view (row vectors, as CameraPass::Update builds it, before its roll):
// looking along `forward` from `eye`, a place measured from the main camera.
inline Matrix ViewMatrix(const Double3& eye, const Double3& forward, const Double3& up) {
  const Double3 ahead = Unit(forward);
  const Double3 right = Unit(Cross(up, ahead));
  const Double3 over = Cross(ahead, right);
  Matrix m{};
  const Double3* columns[3] = {&right, &over, &ahead};
  for (int c = 0; c < 3; c++) {
    for (int r = 0; r < 3; r++) {
      m[4 * r + c] = float((*columns[c])[r]);
    }
    m[12 + c] = float(-Dot(eye, *columns[c]));
  }
  m[15] = 1.0f;
  return m;
}

// --- The game's points, by address ---

#if defined(ITC_ENHANCED_RENDERING)
// Whether the notes are made: a renderer that supports precise vertices (with the setting off
// too, so that it can be turned on at any frame), or
// --log_precise_camera (cameras.cpp).
inline bool g_checking = false;
inline bool Wanted() { return draws::camera_relative::Supported() || g_checking; }

inline Notes g_notes;

inline Words3 LoadPoint(uint32_t address) {
  Words3 w;
  guest::LoadWords(address, 3, w.data());
  return w;
}
inline Double3 Rounded(const Words3& w) {
  return {double(std::bit_cast<float>(w[0])), double(std::bit_cast<float>(w[1])),
          double(std::bit_cast<float>(w[2]))};
}
// The point stored at `address`, unrounded when it was noted.
inline Double3 Exact(uint32_t address) {
  const Words3 w = LoadPoint(address);
  const Double3* found = g_notes.Find(w);
  return found ? *found : Rounded(w);
}
// From one stored point to another: unrounded when both were noted, else as
// the game has it (one rounded and one not would be worse than two rounded).
inline Double3 Between(uint32_t from, uint32_t to, bool* exact = nullptr) {
  const Words3 a = LoadPoint(from), b = LoadPoint(to);
  const Double3* ea = g_notes.Find(a);
  const Double3* eb = g_notes.Find(b);
  if (exact) {
    *exact = ea && eb;
  }
  return ea && eb ? Sub(*eb, *ea) : Sub(Rounded(b), Rounded(a));
}
// (`from`: the caller, for --log_precise_camera, which says whose notes are refused.)
void LogRefused(const Words3& stored, const Double3& exact, const std::source_location& from);
inline void Note(uint32_t address, const Double3& exact,
                 const std::source_location& from = std::source_location::current()) {
  const Words3 stored = LoadPoint(address);
  const uint64_t refused = g_notes.refused();
  g_notes.Add(stored, exact);
  if (g_checking && g_notes.refused() != refused) [[unlikely]] {
    LogRefused(stored, exact, from);
  }
}
// After Vec4::Transform(out, matrix, point): what `out` was before it was rounded.
inline void NoteTransformed(uint32_t out, uint32_t matrix, uint32_t point,
                            const std::source_location& from = std::source_location::current()) {
  if (!Wanted()) {
    return;
  }
  std::array<uint32_t, 16> w;
  guest::LoadWords(matrix, 16, w.data());
  Note(out, Through(std::bit_cast<std::array<float, 16>>(w), Rounded(LoadPoint(point))), from);
}

// The main camera (pass 0) as last updated: what everything drawn is measured from.
inline draws::camera_relative::Camera g_main;
inline const draws::camera_relative::Camera& Main() { return g_main; }
// What this frame's places are measured from: the main camera, or with the setting off nothing.
inline draws::camera_relative::Camera MeasuredFrom() {
  return draws::camera_relative::PreciseVertices() ? g_main : draws::camera_relative::Camera{};
}

// A pass's second view and view-projection, measured from the main camera
// (cameras.cpp). `exact_turn`: its direction came from noted points.
struct PassView {
  Matrix view, view_projection;
  bool exact_turn = false;
};
PassView RelativeView(uint32_t pass);

// The addresses of the view and view-projection a pass draws with: the pass's
// own, or, when the renderer supports precise vertices, the relative ones,
// worked out again when the pass's or the main camera changed. The partners of
// SceneModel::active_matrix. A pass given another view-projection than its
// update made (the car shadows') gets that one, moved to the main camera.
uint32_t RelativeViewAddress(uint32_t pass);
uint32_t RelativeViewProjectionAddress(uint32_t pass);
// The relative partner of the view-projection just stored in `pass` (a shadow
// map's or a headlight's), at `matrix`: handed out while that one is there.
void SetRelativeViewProjection(uint32_t pass, uint32_t matrix);
// The pass's eye, measured as what's drawn is.
inline Double3 ActiveEye(uint32_t pass) {
  const uint32_t eye = schema::CameraPass(pass).eye_x_address();
  return draws::camera_relative::PreciseVertices()
             ? Sub(Exact(eye), Double3{g_main.x, g_main.y, g_main.z})
             : Rounded(LoadPoint(eye));
}
// The point (x, y, z, w) at `from` measured from the main camera, at `to`.
// For one nothing noted: map data, or a place whose own rounding doesn't show.
inline void StoreRelative(uint32_t to, uint32_t from) {
  const Double3 place = Sub(Rounded(LoadPoint(from)), Double3{g_main.x, g_main.y, g_main.z});
  for (uint32_t i = 0; i < 3; i++) {
    guest::StoreFloat(to + 4 * i, float(place[i]));
  }
  guest::StoreU32(to + 12, guest::LoadU32(from + 12));
}
inline uint32_t ActiveView(uint32_t pass) {
  return draws::camera_relative::PreciseVertices() ? RelativeViewAddress(pass)
                                                   : schema::CameraPass(pass).view_address();
}
inline uint32_t ActiveViewProjection(uint32_t pass) {
  return draws::camera_relative::PreciseVertices()
             ? RelativeViewProjectionAddress(pass)
             : schema::CameraPass(pass).view_projection_address();
}

#else
// The builds without the enhanced renderers (compat and 32-bit): nothing noted, no second values;
// every question answered with the game's own. All of it folds away.
constexpr bool Wanted() { return false; }
inline Words3 LoadPoint(uint32_t address) {
  Words3 w;
  guest::LoadWords(address, 3, w.data());
  return w;
}
inline Double3 Rounded(const Words3& w) {
  return {double(std::bit_cast<float>(w[0])), double(std::bit_cast<float>(w[1])),
          double(std::bit_cast<float>(w[2]))};
}
inline Double3 Exact(uint32_t address) { return Rounded(LoadPoint(address)); }
inline Double3 Between(uint32_t from, uint32_t to) { return Sub(Exact(to), Exact(from)); }
inline void Note(uint32_t, const Double3&) {}
inline void NoteTransformed(uint32_t, uint32_t, uint32_t) {}
inline constexpr draws::camera_relative::Camera kMiddle{};
constexpr const draws::camera_relative::Camera& Main() { return kMiddle; }
constexpr draws::camera_relative::Camera MeasuredFrom() { return {}; }
inline void SetRelativeViewProjection(uint32_t, uint32_t) {}
inline void StoreRelative(uint32_t, uint32_t) {}
inline Double3 ActiveEye(uint32_t pass) { return Exact(schema::CameraPass(pass).eye_x_address()); }
inline uint32_t ActiveView(uint32_t pass) { return schema::CameraPass(pass).view_address(); }
inline uint32_t ActiveViewProjection(uint32_t pass) {
  return schema::CameraPass(pass).view_projection_address();
}
#endif

}  // namespace cameras::precise
