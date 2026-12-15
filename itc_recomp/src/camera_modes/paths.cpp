// The TV camera's route and path math (docs/functions/camera-modes.md): the
// route ranges' camera spot and walk along the route, the fraction of a
// slice a point is past, the TV camera's tracking while another view shows,
// and the camera paths' keys evaluated along the course's route (the keyed
// curves, the route's Catmull-Rom spline and its frame). Plain C++ over
// guest memory, the originals' loads and stores in their order, their float
// steps as the translated code's (src/camera_modes/steps.h); the vector
// unit's work with flush-to-zero on, the rest with it off. The originals'
// stack frames (their locals and the vectors they load back) are written
// the same way, at the frames the callers hand in (`sp` is the caller's r1,
// each frame below it by the original's size); saved registers aren't.

#include "camera_modes/camera_modes.h"

#include "camera_modes/steps.h"
#include "camera_modes/words.h"

#include "base/flags.h"
#include "base/log.h"
#include "memory/handles.h"
#include "c_runtime/exit.h"
#include "c_runtime/strings.h"
#include "cameras/cameras.h"
#include "guest.h"
#include "matrix_math/matrix_math.h"
#include "race_overlays/race_overlays.h"
#include "track_collision/track_collision.h"
#include "track_route/file_words.h"
#include "track_route/refs.h"
#include "track_route/track_route.h"
#include "track_zones/track_zones.h"
#include "schema/camera_modes.h"
#include "schema/game_modes.h"
#include "schema/track_route.h"
#include "schema/track_zones.h"

#include <cstring>
#include <mutex>
#include <unordered_map>

namespace camera_modes {

using namespace steps;

namespace {

using G = schema::CameraModesGlobals;

ITC_FLAG_BOOL(replay_filters, true, "ITC",
              "The attract race's and replays' random color filters (none, black and "
              "white, sepia and a bright one), picked by TvCamera::Update (sub_821593D8) "
              "at each TV camera shot. false keeps the picture unfiltered: rand is still "
              "drawn as the game does, only the style it picks becomes 0 (none)");

constexpr uint32_t kOne = G::one_address();      // 1.0
constexpr uint32_t kZero = G::zero_address();    // 0.0
constexpr uint32_t kRoute = G::route_address();  // the course's route (its file)
constexpr uint32_t kFlip = G::flip_address();    // the z flip (-1.0, probably)

// TrackRoute::SplinePoint's Catmull-Rom matrix and its guard (bit 1).
constexpr uint32_t kSplineMatrix = G::spline_matrix_address();
constexpr uint32_t kSplineGuard = G::spline_guard_address();
constexpr uint32_t kSplineAtexit = 0x825DAE08;

namespace plain = track_collision::plain;

// guest.h's loads, a blob's (the route file's, the path files') read in
// place (plain::: the blob table inline, where guest.h calls HandleBytes out
// of line; the same values). Words go through words.h, which also reads a
// blob inline and finds a host object's word (the TV camera's, in the host
// RaceMode) without the owner's raw access: the same values.
uint32_t Load(uint32_t a) { return words::Load(a); }
void Store(uint32_t a, uint32_t v) { words::Store(a, v); }
uint32_t LoadU16(uint32_t a) { return plain::LoadU16(a); }
int32_t LoadS16(uint32_t a) { return int16_t(plain::LoadU16(a)); }
void StoreU16(uint32_t a, uint32_t v) { guest::StoreU16(a, uint16_t(v)); }
// lfs then stfs: the bits as the translated code keeps them (Matrix::FromFloats' note).
void CopyWord(uint32_t to, uint32_t from) { Store(to, Load(from)); }

// lvx: the aligned 16 bytes holding `address`.
simde__m128 LoadVector(uint32_t address) {
  const uint32_t at = address & ~0xFu;
  return VectorOf(Load(at), Load(at + 4), Load(at + 8), Load(at + 12));
}
// The vector unit's dot product of x, y and z, in every lane (vdot3).
simde__m128 Dot3(simde__m128 a, simde__m128 b) { return simde_mm_dp_ps(a, b, 0xEF); }
// -(a b - c): the translated vnmsubfp.
simde__m128 NegMulSub(simde__m128 a, simde__m128 b, simde__m128 c) {
  return simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(a, b), c),
                         simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000))));
}
// vsel: mask's lanes from `on`, the others from `off`.
simde__m128 Select(simde__m128 mask, simde__m128 off, simde__m128 on) {
  const simde__m128i m = simde_mm_castps_si128(mask);
  return simde_mm_castsi128_ps(
      simde_mm_or_si128(simde_mm_andnot_si128(m, simde_mm_castps_si128(off)),
                        simde_mm_and_si128(m, simde_mm_castps_si128(on))));
}
simde__m128 ReciprocalRoot(simde__m128 v) {
  return simde_mm_div_ps(simde_mm_set1_ps(1), simde_mm_sqrt_ps(v));
}

// The route file's bytes (the course's route, [kRoute]): from its
// host-order copy (track_route/file_words.h; the blob in place where the
// copy doesn't hold them), the same values as Load and LoadU16.
using track_route::FileU16;
using track_route::FileU32;
// The route's file and its sections' table.
uint32_t RouteFile() { return Load(kRoute); }
uint32_t SectionsOf(uint32_t file) {
  return FileU32(schema::TrackRouteFile(file).sections_address());
}

// The route file's records resolved once (track_route/refs.h): pointers into
// the file's host-order copy when it holds them, else the blob as FileU32
// and FileU16 read it (the same values).
using Section = track_route::SectionRef;
using RouteSlice = track_route::SliceRef;
// The current copy (the file is written only at load).
const track_route::FileCopy* Copy() {
  return track_route::g_file_copy.load(std::memory_order_acquire);
}
// A section by its record's address (a table word read before).
Section SectionAt(uint32_t address) {
  return Section(Copy(), address);
}
// A section of the route's table by its number (the low halfword).
Section SectionOf(uint32_t table, uint32_t number) {
  const track_route::FileCopy* const copy = Copy();
  return Section(copy, track_route::FileU32In(copy, table + ((number << 2) & 0x3FFFC)));
}

// A section's link (its section and slice halfwords).
struct RouteLink {
  Section s;
  uint32_t i;
  uint16_t section() const { return s.link_section(i); }
  uint16_t slice() const { return s.link_slice(i); }
};
// A point of a section's edge tables (12 bytes: x, y, z).
struct RouteEdgePoint : track_route::FileObject {
  RouteEdgePoint(const track_route::FileCopy* c, uint32_t a) : FileObject(c, a, 12) {}
  float x() const { return F(0); }
  float y() const { return F(4); }
  float z() const { return F(8); }
};

// A section's link `i` (0 to 2 forward, 3 to 5 back).
RouteLink LinkOf(const Section& section, uint32_t i) {
  return RouteLink{section, i};
}
// A section's slice count (signed).
int32_t SliceCount(const Section& section) {
  return int16_t(section.slice_count());
}
// A slice's record in a section (+124 + 84 x the slice, 32-bit wrap).
RouteSlice SliceOf(const Section& section, uint32_t slice) {
  return section.slice(int32_t(slice));
}
// A slice's point in the section's first (`table` 84) or second (96) edge
// table after the slice records: 12 bytes a slice (x, y, z).
RouteEdgePoint EdgeOf(const Section& section, uint32_t count, uint32_t table, uint32_t slice) {
  return RouteEdgePoint(section.copy, section.slices_address() + count * table + slice * 12);
}

// The camera path files made host order in place, by their blobs'
// addresses (PathWords): listed on the archive's loader thread, read and
// unlisted on the main thread, so under a lock.
std::mutex g_path_words_lock;
std::unordered_map<uint32_t, std::shared_ptr<const PathWords>> g_path_words;

// A camera path file's word at `a` (host order in its blob since
// CameraPath::OnLoaded): through `file` when it holds it; else the file
// holding `a` looked up (the direct entries, which have no file: never
// reached in play); else Load (not a path file's word).
uint32_t FileWord(const PathWords* file, uint32_t a) {
  if (file != nullptr) {
    if (const uint32_t* word = file->Find(a)) {
      return *word;
    }
  }
  if (const auto holding = PathWordsHolding(a)) {
    if (const uint32_t* word = holding->Find(a)) {
      return *word;
    }
  }
  return Load(a);
}
double FileFloat(const PathWords* file, uint32_t a) {
  return double(std::bit_cast<float>(FileWord(file, a)));
}

}  // namespace

// --- The camera path files in host order ---

void PathWordsMake(uint32_t data) {
  uint32_t left = 0;
  uint8_t* bytes = memory::BlobPointer(data, &left);
  if (bytes == nullptr) {
    return;  // not a blob: its readers read it through Load
  }
  // The file's words swapped in place, once (every field is a word).
  auto* words = reinterpret_cast<uint32_t*>(bytes);
  const uint32_t count = left / 4;
  for (uint32_t i = 0; i < count; i++) {
    uint32_t word;
    std::memcpy(&word, bytes + 4 * i, sizeof word);
    word = __builtin_bswap32(word);
    std::memcpy(bytes + 4 * i, &word, sizeof word);
  }
  auto file = std::make_shared<PathWords>();
  file->base = data;
  file->words = words;
  file->count = count;
  const std::lock_guard lock(g_path_words_lock);
  g_path_words[data] = std::move(file);
}

void PathWordsDrop(uint32_t data) {
  const std::lock_guard lock(g_path_words_lock);
  g_path_words.erase(data);
}

std::shared_ptr<const PathWords> PathWordsOf(uint32_t data) {
  const std::lock_guard lock(g_path_words_lock);
  const auto found = g_path_words.find(data);
  return found == g_path_words.end() ? nullptr : found->second;
}

std::shared_ptr<const PathWords> PathWordsHolding(uint32_t address) {
  const std::lock_guard lock(g_path_words_lock);
  for (const auto& [base, file] : g_path_words) {
    if (address - base < file->count * 4u) {
      return file;
    }
  }
  return nullptr;
}

// --- The route ranges ---

int64_t RangeCameraAt(uint32_t range, uint32_t position) {
  ITC_NATIVE_RUNNING("sub_820FE830 RouteRange::CameraAt");
  const schema::RouteRange r(range);
  const uint32_t old = r.state();
  r.set_state(1);
  const track_zones::Position p{uint16_t(LoadU16(position)),
                                uint16_t(LoadU16(position + 2))};
  int64_t result = -1;
  if (track_zones::RangeTest(range, p) == 2) {
    result = int64_t(uint64_t(Load(track_zones::kSliceCount)));
  }
  r.set_state(old);
  return result;
}

void RangeAdvance(uint32_t out, uint32_t range, int32_t distance) {
  ITC_NATIVE_RUNNING("sub_820FE598 RouteRange::Advance");
  const schema::RouteRange r(range);
  int32_t section = int16_t(r.start_section());
  const int32_t end = int16_t(r.end_section());
  uint32_t left = uint32_t(distance);
  StoreU16(out + 0, 0);
  StoreU16(out + 2, 0);
  if (end != section) {
    const uint32_t table = SectionsOf(RouteFile());
    do {
      const Section s = SectionOf(table, uint32_t(section));
      const int32_t length = SliceCount(s);
      if (int32_t(left) < length) {
        break;
      }
      left -= uint32_t(length);
      int32_t links = 0;
      for (uint32_t i = 0; i < 3; i++) {
        if (LinkOf(s, i).section() != 0xFFFF) {
          links++;
        }
      }
      if (links == 1) {
        for (uint32_t i = 0; i < 3; i++) {
          if (LinkOf(s, i).section() != 0xFFFF) {
            section = int16_t(LinkOf(s, i).section());
            break;
          }
        }
      } else if (links > 1) {
        // The fork's link that's in the range's list of sections to take
        // (+12: a 64-slot list, its head +272, count +276, data +280).
        int32_t last = -1;
        for (uint32_t i = 0; i < 3; i++) {
          if (section == last) {
            break;
          }
          const uint32_t count = uint32_t(int16_t(r.take_count()));
          last = int16_t(LinkOf(s, i).section());
          if (count == 0) {
            continue;
          }
          const uint32_t list = r.take_nodes_address();
          const uint32_t head = uint32_t(int16_t(r.take_head())) * 4 + list;
          for (uint32_t j = 0; j < count; j++) {
            uint32_t node = head;
            for (uint32_t k = j; k != 0; k--) {
              node = uint32_t(LoadS16(node)) * 4 + list;
            }
            const uint32_t slot = (uint32_t(LoadS16(node + 2)) + 67) * 4;
            if (last == int32_t(Load(slot + list))) {
              section = last;
              break;
            }
          }
        }
      }
    } while (end != section);
  }
  StoreU16(out + 0, uint32_t(section));
  StoreU16(out + 2, left);
}

// --- The fraction of a slice a point is past ---

double SliceFraction(uint32_t position, uint32_t point, uint32_t sp) {
  ITC_NATIVE_RUNNING("sub_820F9B48 TrackRoute::SliceFraction");
  const uint32_t f = sp - 176;
  const uint32_t word = Load(position);
  const double px = Lfs(point + 0);
  const double py = Lfs(point + 4);
  const uint32_t file = Load(kRoute);
  const double pz = Lfs(point + 8);
  Store(f + 80, word);
  const uint32_t section = LoadU16(f + 80);
  const int32_t slice = LoadS16(f + 82);
  CopyWord(f + 124, kOne);
  CopyWord(f + 108, kOne);
  const Section s = SectionAt(FileU32(SectionsOf(file) + (section << 2)));
  const int32_t next = slice + 1;
  const bool within = SliceCount(s) > next;
  const int32_t n = SliceCount(s);
  const RouteEdgePoint a = EdgeOf(s, uint32_t(n), 84, uint32_t(slice));
  const RouteEdgePoint b = EdgeOf(s, uint32_t(n), 96, uint32_t(slice));
  // The point's foot on the line through the slice's two edge points.
  const double ax = double(a.x());
  Stfs(f + 96, Fsubs(px, ax));
  const double ay = double(a.y());
  Stfs(f + 100, Fsubs(py, ay));
  const double az = double(a.z());
  Stfs(f + 104, Fsubs(pz, az));
  double dx = Fsubs(double(b.x()), ax);
  double dy = Fsubs(double(b.y()), ay);
  double dz = Fsubs(double(b.z()), az);
  Stfs(f + 112, dx);
  Stfs(f + 116, dy);
  Stfs(f + 120, dz);
  {
    simde__m128 v13 = LoadVector(f + 96);
    simde__m128 v0 = LoadVector(f + 112);
    FlushToZero flush;
    v13 = Dot3(v0, v13);
    v0 = Dot3(v0, v0);
    Stvx(f + 128, v13);
    Stvx(f + 144, v0);
  }
  double scale = Fdivs(Lfs(f + 128), Lfs(f + 144));
  dx = Fmuls(dx, scale);
  dy = Fmuls(dy, scale);
  dz = Fmuls(dz, scale);
  const double qx = Fadds(dx, ax);
  const double qy = Fadds(dy, ay);
  const double qz = Fadds(dz, az);
  // The next slice: on in the section, else the section's link 0.
  uint32_t next_section = section;
  int32_t next_slice;
  if (within) {
    next_slice = int16_t(next);
  } else {
    next_section =
        uint32_t(track_route::Link(track_route::RouteFile::OfRoute(kRoute), section, 0));
    next_slice = 0;
  }
  const Section s2 = SectionOf(SectionsOf(file), next_section);
  const int32_t n2 = SliceCount(s2);
  const RouteEdgePoint a2 = EdgeOf(s2, uint32_t(n2), 84, uint32_t(next_slice));
  const RouteEdgePoint b2 = EdgeOf(s2, uint32_t(n2), 96, uint32_t(next_slice));
  const double ax2 = double(a2.x());
  Stfs(f + 96, Fsubs(px, ax2));
  const double ay2 = double(a2.y());
  const double ex = Fsubs(px, qx);
  Stfs(f + 100, Fsubs(py, ay2));
  const double az2 = double(a2.z());
  Stfs(f + 104, Fsubs(pz, az2));
  const double dx2 = Fsubs(double(b2.x()), ax2);
  const double dy2 = Fsubs(double(b2.y()), ay2);
  const double dz2 = Fsubs(double(b2.z()), az2);
  simde__m128 v13 = LoadVector(f + 96);
  Stfs(f + 112, dx2);
  Stfs(f + 116, dy2);
  Stfs(f + 120, dz2);
  Stfs(f + 96, ex);
  Stfs(f + 100, Fsubs(py, qy));
  Stfs(f + 104, Fsubs(pz, qz));
  simde__m128 v0 = LoadVector(f + 112);
  simde__m128 v12;
  {
    FlushToZero flush;
    v13 = Dot3(v0, v13);
    v0 = Dot3(v0, v0);
  }
  v12 = LoadVector(f + 96);
  Stvx(f + 144, v13);
  Stvx(f + 128, v0);
  const double scale2 = Fdivs(Lfs(f + 144), Lfs(f + 128));
  const double qx2 = Fadds(Fmuls(dx2, scale2), ax2);
  const double qy2 = Fadds(Fmuls(dy2, scale2), ay2);
  const double qz2 = Fadds(Fmuls(dz2, scale2), az2);
  Stfs(f + 112, Fsubs(qx2, qx));
  Stfs(f + 116, Fsubs(qy2, qy));
  Stfs(f + 120, Fsubs(qz2, qz));
  v0 = LoadVector(f + 112);
  {
    FlushToZero flush;
    v13 = Dot3(v0, v12);
    v0 = Dot3(v0, v0);
    Stvx(f + 144, v13);
    Stvx(f + 128, v0);
  }
  return Fdivs(Lfs(f + 144), Lfs(f + 128));
}

// --- The TV camera's tracking ---

void TvTrack(uint32_t camera, uint32_t position, uint32_t frame,
             const std::function<void(uint32_t buffer, uint32_t index)>& request) {
  ITC_NATIVE_RUNNING("sub_82156980 TvCamera::Track");
  const schema::TvCamera c(camera);
  // A 40-slot list on the stack (frame + 96; List40::'s layout), the
  // ranges the position is on.
  const uint32_t list = frame + 96;
  for (uint32_t i = 0; i < 40; i++) {
    StoreU16(list + 4 * i + 2, i);
    StoreU16(list + 4 * i + 0, i + 1);
  }
  StoreU16(frame + 252, 0xFFFF);
  StoreU16(frame + 260, 0xFFFF);
  StoreU16(frame + 262, 0xFFFF);
  StoreU16(frame + 258, 0xFFFF);
  uint32_t ranges = c.range_count();
  StoreU16(frame + 256, 0);
  StoreU16(frame + 264, 0);
  uint32_t count = 0;
  uint32_t i = 0;
  Store(frame + 80, i);
  if (ranges > 0) {
    do {
      const uint32_t range = c.ranges_address() + i * 1064;
      const track_zones::Position p{uint16_t(LoadU16(position)),
                                    uint16_t(LoadU16(position + 2))};
      if (track_zones::RangeUpdate(range, p) != 0) {
        List40Insert(list, Load(frame + 80), uint32_t(int32_t(int16_t(count))));
        count = LoadU16(frame + 264);
      }
      i++;
      ranges = c.range_count();
      Store(frame + 80, i);
    } while (i < ranges);
  }
  const uint32_t listed = uint32_t(int32_t(int16_t(count)));
  if (listed == 0) {
    return;
  }
  // Each listed range's path asked for unless a path buffer (+43016, four
  // 28-byte buffers: +12 the index, +24 the state) has it; once one has,
  // none after are asked for (the original's flag isn't cleared).
  const uint32_t head = uint32_t(LoadS16(frame + 260)) * 4 + list;
  bool found = false;
  auto node_at = [&](uint32_t j) {
    uint32_t node = head;
    for (uint32_t k = j; k != 0; k--) {
      node = uint32_t(LoadS16(node)) * 4 + list;
    }
    return node;
  };
  for (uint32_t j = 0; j < listed; j++) {
    for (uint32_t k = 0; k < 4; k++) {
      const uint32_t node = node_at(j);
      const uint32_t index = Load(frame + 268 + uint32_t(LoadS16(node + 2)) * 4);
      if (Load(c.buffers_address() + 12 + 28 * k) == index) {
        found = true;
        break;
      }
    }
    if (found) {
      continue;
    }
    const uint32_t node = node_at(j);
    const uint32_t index = Load(frame + 268 + uint32_t(LoadS16(node + 2)) * 4);
    for (uint32_t k = 0; k < 4; k++) {
      const int32_t state = int32_t(Load(c.buffers_address() + 24 + 28 * k));
      if (state == 0 || state == 3) {
        request(c.buffers_address() + 28 * k, index);
        break;
      }
    }
  }
}

// --- The camera paths' curves ---

void HermiteBasis(uint32_t out, uint32_t a, uint32_t b, double t) {
  ITC_NATIVE_RUNNING("sub_82293A48 Hermite::Basis");
  const schema::HermiteOut to(out);
  const schema::HermiteKey ka(a);
  const schema::HermiteKey kb(b);
  double f0 = Fmuls(t, t);
  double f9 = double(ka.tangent0());
  double f8 = double(kb.tangent0());
  const double f7 = double(ka.value0());
  const double f6 = double(kb.value0());
  double f13 = Lfs(0x820021E8);  // 2.0
  double f11 = Lfs(0x820021E4);  // 3.0
  double f12 = Fnmsubs(t, f13, f11);
  f11 = Fmuls(f0, f11);
  f12 = Fmuls(f12, t);
  const double f10 = Fmuls(f12, t);
  f12 = Fmuls(f0, t);
  const double f5 = Fnmsubs(f0, f13, f12);
  f11 = Fmsubs(f12, f13, f11);
  f0 = Fsubs(f12, f0);
  f12 = Lfs(kOne);
  f13 = Fadds(f5, t);
  f12 = Fadds(f11, f12);
  f9 = Fmuls(f9, f13);
  f11 = Fmadds(f8, f0, f9);
  f11 = Fmadds(f7, f12, f11);
  f11 = Fmadds(f6, f10, f11);
  to.set_a(float(f11));
  f0 = Fmuls(double(kb.tangent1()), f0);
  const double b4 = double(kb.value1());
  f9 = double(ka.tangent1());
  f8 = double(ka.value1());
  f0 = Fmadds(b4, f10, f0);
  f0 = Fmadds(f9, f13, f0);
  f0 = Fmadds(f8, f12, f0);
  to.set_b(float(f0));
}

// The path file's readers below take the file (`file`, host order in its
// blob, from TvCamera::Step; null from the direct entries, FileWord then
// finding the file holding each word).
namespace {

// A curve key's float at `offset` (CameraCurveKey: +0 time, +4 value, +8
// leave, +12 tangent_in, +16 tangent; +20 kind a word): the getters' values.
float KeyFloat(const PathWords* file, uint32_t key, uint32_t offset) {
  return std::bit_cast<float>(FileWord(file, key + offset));
}

double CurveEvaluateIn(const PathWords* file, uint32_t curve, double t, uint32_t sp) {
  ITC_NATIVE_RUNNING("sub_820AC060 Curve::Evaluate");
  const uint32_t f = sp - 144;
  uint32_t prev = curve;
  uint32_t next = curve + 24;
  uint32_t end = next;
  while (FileWord(file, end + 20) != 3) {
    end += 24;
  }
  const double at = Fmuls(double(KeyFloat(file, end, 0)), t);
  double time;
  for (;;) {
    time = double(KeyFloat(file, next, 0));
    if (!(time < at)) {
      break;
    }
    next += 24;
    prev += 24;
  }
  const uint32_t kind = FileWord(file, prev + 20);
  if (kind < 1) {
    return double(KeyFloat(file, prev, 8));
  }
  if (kind == 1) {
    double f0 = double(KeyFloat(file, prev, 0));
    const double f13 = double(KeyFloat(file, next, 0));
    const double f11 = Fsubs(at, f0);
    f0 = Fsubs(f13, f0);
    const double f12 = double(KeyFloat(file, next, 4));
    const double f10 = double(KeyFloat(file, prev, 8));
    f0 = Fdivs(f11, f0);
    const double weight = Fsubs(Lfs(kOne), f0);
    f0 = Fmuls(f12, f0);
    return Fmadds(weight, f10, f0);
  }
  if (kind < 3) {
    // The two keys as (value, tangent) pairs on the stack (+96, +112), the
    // tangents scaled by the segment's length, Hermite::Basis into +80.
    const double f12 = time;
    Store(f + 100, FileWord(file, prev + 8));
    const double f13 = double(KeyFloat(file, prev, 0));
    Store(f + 116, FileWord(file, next + 4));
    const double f11 = Fsubs(at, f13);
    const double f10 = double(KeyFloat(file, prev, 16));
    Store(f + 96, FileWord(file, prev + 0));
    const double f9 = double(KeyFloat(file, next, 12));
    Store(f + 112, FileWord(file, next + 0));
    const double length = Fsubs(f12, f13);
    Stfs(f + 104, length);
    Stfs(f + 120, length);
    Stfs(f + 108, Fmuls(f10, length));
    Stfs(f + 124, Fmuls(f9, length));
    HermiteBasis(f + 80, f + 96, f + 112, Fdivs(f11, length));
    return Lfs(f + 84);
  }
  // A key of kind 3 or more: the stack's word at +80, as the original
  // leaves it (never seen: only a curve's end key has kind 3).
  return Lfs(f + 80);
}

double KeyValueIn(const PathWords* file, uint32_t pair, double t, uint32_t sp) {
  ITC_NATIVE_RUNNING("sub_820AC178 Key::Value");
  const uint32_t f = sp - 96;
  const int32_t kind = int32_t(FileWord(file, pair + 0));
  double value;
  if (kind == 0) {
    value = FileFloat(file, pair + 4);
  } else if (kind == 1) {
    value = CurveEvaluateIn(file, FileWord(file, pair + 4), t, f);
  } else {
    value = Lfs(kZero);
  }
  return Fmuls(value, Lfs(0x82002834));
}

void KeyVec3In(const PathWords* file, uint32_t pairs, uint32_t out, double t, uint32_t sp) {
  ITC_NATIVE_RUNNING("sub_820AC1D0 Key::Vec3");
  const schema::CameraVec4 to(out);
  const uint32_t f = sp - 112;
  to.set_x(float(KeyValueIn(file, pairs + 0, t, f)));
  to.set_y(float(KeyValueIn(file, pairs + 8, t, f)));
  to.set_z(float(KeyValueIn(file, pairs + 16, t, f)));
  CopyWord(to.w_address(), kOne);
}

}  // namespace

double CurveEvaluate(uint32_t curve, double t, uint32_t sp) {
  return CurveEvaluateIn(nullptr, curve, t, sp);
}

double KeyValue(uint32_t pair, double t, uint32_t sp) {
  return KeyValueIn(nullptr, pair, t, sp);
}

void KeyVec3(uint32_t pairs, uint32_t out, double t, uint32_t sp) {
  KeyVec3In(nullptr, pairs, out, t, sp);
}

// --- The course's route as a spline ---

void MatrixFromRows3(uint32_t out, uint32_t x, uint32_t y, uint32_t z) {
  ITC_NATIVE_RUNNING("sub_820AB5F0 Matrix::FromRows3");
  const schema::CameraMatrix to(out);
  constexpr uint32_t one = 0x3F800000;
  Stvx(to.row0_address(), VectorOf(one, 0, 0, 0));
  Stvx(to.m10_address(), VectorOf(0, one, 0, 0));
  Stvx(to.m20_address(), VectorOf(0, 0, one, 0));
  Stvx(to.m30_address(), VectorOf(0, 0, 0, one));
  for (uint32_t i = 0; i < 4; i++) {
    CopyWord(to.row0_address() + 4 * i, x + 4 * i);
  }
  for (uint32_t i = 0; i < 4; i++) {
    CopyWord(to.m10_address() + 4 * i, y + 4 * i);
  }
  for (uint32_t i = 0; i < 4; i++) {
    CopyWord(to.m20_address() + 4 * i, z + 4 * i);
  }
}

void SplinePoint(uint32_t out, uint32_t matrix, uint32_t position, double t,
                 uint32_t sp, const c_runtime::AtexitCall& atexit) {
  ITC_NATIVE_RUNNING("sub_820AB6A0 TrackRoute::SplinePoint");
  const uint32_t f = sp - 720;
  // The position into the caller's frame (the original's stw r5,756(r1)).
  Store(f + 756, position);
  const double one = Lfs(kOne);
  for (uint32_t i = 0; i < 4; i++) {
    CopyWord(f + 380 + 16 * i, kOne);
  }
  CopyWord(f + 204, kOne);
  CopyWord(f + 188, kOne);
  CopyWord(f + 444, kOne);
  CopyWord(f + 460, kOne);
  CopyWord(f + 316, kOne);
  CopyWord(f + 332, kOne);
  CopyWord(f + 348, kOne);
  CopyWord(f + 364, kOne);
  const int32_t before = LoadS16(f + 758) - 1;
  const uint32_t section = LoadU16(f + 756);
  CopyWord(f + 340, kOne);
  CopyWord(f + 348, kOne);
  CopyWord(f + 220, kOne);
  const double zero = Lfs(kZero);
  CopyWord(f + 336, kZero);
  StoreU16(f + 160, section);
  CopyWord(f + 344, kZero);
  StoreU16(f + 162, uint32_t(before));
  for (uint32_t i = 0; i < 6; i++) {
    StoreU16(f + 164 + 2 * i, 0xFFFF);
  }
  const uint32_t file = Load(kRoute);
  // The four points (f + 160: section and slice halfwords): the slice before
  // the position (over the section's first back link, 3 to 5, when it's the
  // section's first), the position and the two after it, forks taken at the
  // first link that isn't the point's section yet.
  if (before < 0) {
    const Section s = SectionOf(SectionsOf(file), section);
    for (uint32_t k = 3; k < 6; k++) {
      if (LinkOf(s, k).section() != 0xFFFF) {
        StoreU16(f + 160, LinkOf(s, k).section());
        StoreU16(f + 162, LinkOf(s, k).slice());
        break;
      }
    }
  }
  const uint32_t table = SectionsOf(file);
  int32_t stored;
  do {
    int32_t current = LoadS16(f + 160);
    stored = 1;
    for (uint32_t e = f + 164; e != f + 176; e += 4) {
      const uint32_t prev_section = LoadU16(e - 4);
      const int32_t next = LoadS16(e - 2) + 1;
      const Section prev_s = SectionAt(FileU32(table + (prev_section << 2)));
      if (SliceCount(prev_s) > next) {
        stored++;
        StoreU16(e + 2, uint32_t(next));
        StoreU16(e + 0, prev_section);
        continue;
      }
      const Section s = SectionOf(table, uint32_t(current));
      int32_t links = 0;
      for (uint32_t i = 0; i < 3; i++) {
        if (LinkOf(s, i).section() != 0xFFFF) {
          links++;
        }
      }
      int32_t pick = -1;
      if (links == 1) {
        for (uint32_t i = 0; i < 3; i++) {
          if (LinkOf(s, i).section() != 0xFFFF) {
            pick = int32_t(i);
            break;
          }
        }
      } else if (links > 1) {
        for (uint32_t i = 0; i < 3; i++) {
          const int32_t link = int16_t(LinkOf(s, i).section());
          if (link != -1 && LoadS16(e) != link) {
            pick = int32_t(i);
            break;
          }
        }
      }
      if (pick < 0) {
        continue;
      }
      const uint32_t link_section = LinkOf(s, uint32_t(pick)).section();
      const uint32_t link_slice = LinkOf(s, uint32_t(pick)).slice();
      current = int16_t(link_section);
      stored++;
      StoreU16(e + 2, link_slice);
      StoreU16(e + 0, link_section);
    }
  } while (stored < 4);
  // The points' centers (each slice's record +124) and the two edge points
  // (after the records: +124 + n x 84 and + n x 96, 12 bytes a slice) at the
  // second and third.
  const uint32_t table2 = SectionsOf(file);
  auto section_at = [&](uint32_t e) { return SectionAt(FileU32(table2 + (LoadU16(e) << 2))); };
  const Section s0 = section_at(f + 160), s1 = section_at(f + 164);
  const Section s2 = section_at(f + 168), s3 = section_at(f + 172);
  const uint32_t sl0 = uint32_t(LoadS16(f + 162)), sl1 = uint32_t(LoadS16(f + 166));
  const uint32_t sl2 = uint32_t(LoadS16(f + 170)), sl3 = uint32_t(LoadS16(f + 174));
  const RouteSlice p0 = SliceOf(s0, sl0), p1 = SliceOf(s1, sl1),
                                p2 = SliceOf(s2, sl2), p3 = SliceOf(s3, sl3);
  const uint32_t n1 = uint32_t(SliceCount(s1));
  const uint32_t n2 = uint32_t(SliceCount(s2));
  const RouteEdgePoint e1a = EdgeOf(s1, n1, 84, sl1), e1b = EdgeOf(s1, n1, 96, sl1);
  const RouteEdgePoint e2a = EdgeOf(s2, n2, 84, sl2), e2b = EdgeOf(s2, n2, 96, sl2);
  const double f29 = double(p0.center_x()), f28 = double(p0.center_y()), f27 = double(p0.center_z());
  const double f26 = double(p3.center_x()), f25 = double(p3.center_y()), f24 = double(p3.center_z());
  const double f20 = double(p2.center_x()), f19 = double(p2.center_y()), f18 = double(p2.center_z());
  const double f23 = double(p1.center_x()), f22 = double(p1.center_y()), f21 = double(p1.center_z());
  const double f16 = double(e1a.x()), f15 = double(e1a.y()),
               f14 = double(e1a.z());
  const uint32_t guard = Load(kSplineGuard);
  for (uint32_t i = 0; i < 3; i++) {
    Store(f + 304 + 4 * i, e1b.U32(4 * i));
  }
  for (uint32_t i = 0; i < 3; i++) {
    Store(f + 448 + 4 * i, e2a.U32(4 * i));
  }
  for (uint32_t i = 0; i < 2; i++) {
    Store(f + 320 + 4 * i, e2b.U32(4 * i));
  }
  Store(f + 328, e2b.U32(8));
  CopyWord(f + 240, kFlip);
  if ((guard & 1) == 0) {
    // The Catmull-Rom matrix, made once from floats on the stack.
    CopyWord(f + 260, kZero);
    CopyWord(f + 248, kZero);
    CopyWord(f + 264, kZero);
    CopyWord(f + 272, kZero);
    CopyWord(f + 268, kOne);
    CopyWord(f + 256, 0x820021E8);
    CopyWord(f + 284, 0x820021E8);
    CopyWord(f + 276, 0x820021F8);
    CopyWord(f + 288, 0x82002828);
    CopyWord(f + 236, kZero);
    CopyWord(f + 280, kFlip);
    CopyWord(f + 244, kFlip);
    CopyWord(f + 252, 0x82002824);
    CopyWord(f + 224, kOne);
    CopyWord(f + 228, 0x820021E4);
    CopyWord(f + 232, kFlip);
    Store(f + 148, f + 260);
    Store(kSplineGuard, guard | 1);
    Store(f + 140, f + 248);
    Store(f + 132, f + 256);
    Store(f + 124, f + 264);
    Store(f + 116, f + 272);
    Store(f + 108, f + 268);
    Store(f + 100, f + 236);
    Store(f + 92, f + 280);
    Store(f + 84, f + 244);
    const uint32_t from[16] = {f + 232, f + 228, f + 288, f + 224, f + 284, f + 252,
                               f + 276, f + 244, f + 280, f + 236, f + 268, f + 272,
                               f + 264, f + 256, f + 248, f + 260};
    MatrixFromFloats(kSplineMatrix, from);
    c_runtime::AtexitFrom(kSplineAtexit, atexit);
  }
  // (t³, t², t, 1) through the basis and the four points.
  const double f31 = t;
  double f0 = Fmuls(f31, f31);
  Stfs(f + 168, f31);
  CopyWord(f + 172, kOne);
  for (uint32_t i = 0; i < 3; i++) {
    Store(f + 368 + 4 * i, p0.U32(4 * i));
  }
  CopyWord(f + 380, kOne);
  for (uint32_t i = 0; i < 3; i++) {
    Store(f + 384 + 4 * i, p1.U32(4 * i));
  }
  CopyWord(f + 396, kOne);
  for (uint32_t i = 0; i < 3; i++) {
    Store(f + 400 + 4 * i, p2.U32(4 * i));
  }
  CopyWord(f + 412, kOne);
  for (uint32_t i = 0; i < 3; i++) {
    Store(f + 416 + 4 * i, p3.U32(4 * i));
  }
  CopyWord(f + 428, kOne);
  Stfs(f + 160, Fmuls(f0, f31));
  Stfs(f + 164, f0);
  matrix_math::Vec4Transform(f + 160, kSplineMatrix, f + 160);
  matrix_math::Vec4Transform(f + 160, f + 368, f + 160);
  // The point, the tangent (+192: the chords P3 - P1 and P2 - P0 blended)
  // and the side (+176: the edge vectors at P1 and P2 blended).
  double f13 = Fsubs(f26, f23);
  double f6 = Lfs(f + 160);
  f0 = Fsubs(one, f31);
  double f12 = Fsubs(f20, f29);
  double f11 = Fsubs(f19, f28);
  double f9 = Fsubs(f25, f22);
  double f10 = Fsubs(f18, f27);
  const simde__m128 zeros = simde_mm_setzero_ps();
  simde__m128 v10 = simde_mm_set1_ps(0.5f);
  double f8 = Fsubs(f24, f21);
  double f7 = Fmuls(f13, f31);
  f13 = Lfs(0x82001BE4);
  Stfs(out + 0, Fmuls(f6, f13));
  Stfs(out + 4, Fmuls(Lfs(f + 164), f13));
  Stfs(out + 8, Fmuls(Lfs(f + 168), f13));
  f13 = Fmuls(f12, f0);
  f12 = Fmuls(f11, f0);
  f9 = Fmuls(f9, f31);
  f11 = Fmuls(f10, f0);
  f10 = Lfs(f + 448);
  f8 = Fmuls(f8, f31);
  Stfs(f + 192, Fadds(f7, f13));
  Stfs(f + 196, Fadds(f9, f12));
  f9 = Lfs(f + 320);
  Stfs(f + 200, Fadds(f8, f11));
  f13 = Lfs(f + 304);
  f12 = Lfs(f + 308);
  f10 = Fsubs(f10, f9);
  f11 = Lfs(f + 312);
  f13 = Fsubs(f16, f13);
  f9 = Lfs(f + 452);
  f12 = Fsubs(f15, f12);
  f8 = Lfs(f + 324);
  f11 = Fsubs(f14, f11);
  simde__m128 v7 = LoadVector(f + 192);
  simde__m128 v0, v13, v9, v11, v6;
  {
    FlushToZero flush;
    v0 = Dot3(v7, v7);
    v13 = ReciprocalRoot(v0);
    v9 = simde_mm_mul_ps(v0, v10);
    v11 = simde_mm_cmpeq_ps(v0, zeros);
    v6 = simde_mm_mul_ps(v13, v13);
  }
  f9 = Fsubs(f9, f8);
  f7 = Lfs(f + 328);
  f8 = Lfs(f + 456);
  f13 = Fmuls(f13, f0);
  f8 = Fsubs(f8, f7);
  {
    FlushToZero flush;
    v10 = NegMulSub(v9, v6, v10);
  }
  f10 = Fmuls(f10, f31);
  v9 = simde_mm_set1_ps(0.5f);
  f12 = Fmuls(f12, f0);
  f0 = Fmuls(f11, f0);
  f9 = Fmuls(f9, f31);
  f8 = Fmuls(f8, f31);
  f13 = Fadds(f13, f10);
  Stfs(f + 176, f13);
  simde__m128 v5;
  {
    FlushToZero flush;
    v5 = simde_mm_add_ps(simde_mm_mul_ps(v13, v10), v13);
  }
  Stfs(f + 180, Fadds(f12, f9));
  Stfs(f + 184, Fadds(f0, f8));
  v6 = LoadVector(f + 176);
  {
    // Both normalized (a zero length left as is), the up vector (+208) their
    // cross product, its y at +336.
    FlushToZero flush;
    simde__m128 v12 = Dot3(v6, v6);
    v13 = ReciprocalRoot(v12);
    v10 = simde_mm_cmpeq_ps(v12, zeros);
    const simde__m128 v8 = simde_mm_mul_ps(v7, v5);
    const simde__m128 v4 = simde_mm_mul_ps(v12, v9);
    v7 = simde_mm_mul_ps(v13, v13);
    v11 = Select(v11, v8, v0);
    Stvx(f + 192, v11);
    v9 = NegMulSub(v4, v7, v9);
    v0 = simde_mm_add_ps(simde_mm_mul_ps(v13, v9), v13);
    v13 = simde_mm_castsi128_ps(simde_mm_shuffle_epi32(simde_mm_castps_si128(v11), 0x78));
    v11 = simde_mm_castsi128_ps(simde_mm_shuffle_epi32(simde_mm_castps_si128(v11), 0x9C));
    v0 = simde_mm_mul_ps(v6, v0);
    v10 = Select(v10, v0, v12);
    v0 = simde_mm_castsi128_ps(simde_mm_shuffle_epi32(simde_mm_castps_si128(v10), 0x9C));
    Stvx(f + 176, v10);
    v12 = simde_mm_castsi128_ps(simde_mm_shuffle_epi32(simde_mm_castps_si128(v10), 0x78));
    v0 = simde_mm_mul_ps(v0, v13);
    v9 = LoadVector(f + 336);
    v0 = NegMulSub(v12, v11, v0);
    Stvx(f + 208, v0);
    v0 = Dot3(v0, v9);
    Stvx(f + 336, v0);
  }
  if (Lfs(f + 336) < zero) {
    // Upside down: the side and the up vector flipped.
    const double flip = Lfs(f + 240);
    for (const uint32_t at : {176u, 180u, 184u, 208u, 212u, 216u}) {
      Stfs(f + at, Fmuls(Lfs(f + at), flip));
    }
  }
  MatrixFromRows3(matrix, f + 192, f + 208, f + 176);
}

void RoutePoint(uint32_t out, uint32_t position, uint32_t offset, double t,
                uint32_t sp, const c_runtime::AtexitCall& atexit) {
  ITC_NATIVE_RUNNING("sub_820ABDA8 CameraPath::RoutePoint");
  const schema::CameraVec3 to(out);
  const uint32_t f = sp - 208;
  CopyWord(f + 124, kOne);
  CopyWord(f + 140, kOne);
  CopyWord(f + 156, kOne);
  CopyWord(f + 172, kOne);
  CopyWord(f + 108, kOne);
  track_route::ClampPosition(f + 80, position);
  SplinePoint(out, f + 112, Load(f + 80), t, f, atexit);
  matrix_math::Vec4Transform(f + 96, f + 112, offset);
  to.set_x(float(Fadds(double(to.x()), Lfs(f + 96))));
  const double y = Fadds(Lfs(f + 100), double(to.y()));
  const double out_z = double(to.z());
  const double z = Fadds(Lfs(f + 104), out_z);
  to.set_y(float(y));
  to.set_z(float(z));
}

// --- CameraPath::Evaluate ---

namespace {

// The eye or target (`to`) blended toward `placed` (the caller's frame)
// moved by `by` (a position, or none) by the weight: to = to (1 - w) + (by
// + placed) w, the sum kept at `placed`.
void BlendPlaced(uint32_t to, uint32_t placed, uint32_t transform, double one,
                 double weight) {
  const double keep = Fsubs(one, weight);
  double x = Fadds(Lfs(transform + 0), Lfs(placed + 0));
  double y = Fadds(Lfs(transform + 4), Lfs(placed + 4));
  double z = Fadds(Lfs(transform + 8), Lfs(placed + 8));
  Stfs(to + 0, Fmuls(Lfs(to + 0), keep));
  x = Fmuls(x, weight);
  Stfs(to + 4, Fmuls(Lfs(to + 4), keep));
  y = Fmuls(y, weight);
  Stfs(to + 8, Fmuls(Lfs(to + 8), keep));
  z = Fmuls(z, weight);
  const double to_x = Lfs(to + 0);
  Stfs(placed + 0, x);
  Stfs(placed + 4, y);
  Stfs(placed + 8, z);
  Stfs(to + 0, Fadds(to_x, x));
  Stfs(to + 4, Fadds(Lfs(to + 4), y));
  Stfs(to + 8, Fadds(Lfs(to + 8), z));
}

}  // namespace

namespace {

void PathEvaluateIn(const PathWords* file, uint32_t key, uint32_t out, uint32_t range,
                    uint32_t transform, double t, uint32_t sp,
                    const c_runtime::AtexitCall& atexit) {
  ITC_NATIVE_RUNNING("sub_820AC248 CameraPath::Evaluate");
  const schema::CameraPathKey k(key);
  const schema::CameraShotOut o(out);
  const uint32_t f = sp - 272;
  double time = t;
  const double one = Lfs(kOne);
  CopyWord(f + 108, kOne);
  CopyWord(f + 156, kOne);
  const double zero = Lfs(kZero);
  if (time < zero) {
    time = zero;
  } else if (time > one) {
    time = one;
  }
  // A (kind, value) pair: 0 the float, 1 the curve at the time, else
  // `otherwise`.
  auto pair = [&](uint32_t at, double otherwise) {
    const int32_t kind = int32_t(FileWord(file, at + 0));
    if (kind == 0) {
      return FileFloat(file, at + 4);
    }
    if (kind == 1) {
      return CurveEvaluateIn(file, FileWord(file, at + 4), time, f);
    }
    return otherwise;
  };
  o.set_roll(float(Fmuls(pair(k.fov_kind_address(), zero), Lfs(0x8200283C))));
  o.set_zoom(float(Fdivs(Lfs(0x82002838), pair(k.zoom_kind_address(), zero))));
  KeyVec3In(file, k.eye_position_x_kind_address(), o.eye_address(), time, f);
  KeyVec3In(file, k.target_position_x_kind_address(), o.target_address(), time, f);
  bool eye_moved = false;
  bool target_moved = false;
  // The eye and target moved by the transform (+0 its position, +16 its
  // matrix) by their weights (+72, +168).
  double weight = pair(k.eye_weight_kind_address(), zero);
  if (weight != zero) {
    CopyWord(f + 124, kOne);
    KeyVec3In(file, k.eye_offset_x_kind_address(), f + 112, time, f);
    matrix_math::Vec3SwapXZ(f + 112);
    matrix_math::Vec4Transform(f + 112, transform + 16, f + 112);
    eye_moved = true;
    BlendPlaced(o.eye_address(), f + 112, transform, one, weight);
  }
  weight = pair(k.target_weight_kind_address(), zero);
  if (weight != zero) {
    CopyWord(f + 140, kOne);
    KeyVec3In(file, k.target_offset_x_kind_address(), f + 128, time, f);
    matrix_math::Vec3SwapXZ(f + 128);
    matrix_math::Vec4Transform(f + 128, transform + 16, f + 128);
    target_moved = true;
    BlendPlaced(o.target_address(), f + 128, transform, one, weight);
  }
  // Then placed on the course's route (+104 and +200 the weights, +80 and
  // +176 the offsets, +112 and +208 the distances along the range in
  // slices, the fraction the spline's).
  auto on_route = [&](uint32_t to, uint32_t offset_key, uint32_t distance_key, bool target) {
    KeyVec3In(file, offset_key, f + 144, time, f);
    matrix_math::Vec3SwapXZ(f + 144);
    const double distance = pair(distance_key, zero);
    Store(f + 80, uint32_t(Fctiwz(distance)));
    const uint32_t whole = Load(f + 80);
    RangeAdvance(f + 88, range, int32_t(whole));
    const int64_t wide = int32_t(whole);
    Store(f + 80, uint32_t(uint64_t(wide) >> 32));
    Store(f + 84, uint32_t(wide));
    const double slices = Single(double(wide));
    RoutePoint(f + 96, Load(f + 88), f + 144, Fsubs(distance, slices), f, atexit);
    const double keep = Fsubs(one, weight);
    const double to_x = Lfs(to + 0);
    const double x = target ? Fmuls(weight, Lfs(f + 96)) : Fmuls(Lfs(f + 96), weight);
    const double y = Fmuls(Lfs(f + 100), weight);
    const double z = Fmuls(Lfs(f + 104), weight);
    if (!target) {
      Stfs(f + 96, x);
      Stfs(f + 100, y);
      Stfs(f + 104, z);
    }
    Stfs(to + 0, Fmuls(to_x, keep));
    Stfs(to + 4, Fmuls(Lfs(to + 4), keep));
    Stfs(to + 8, Fmuls(Lfs(to + 8), keep));
    Stfs(to + 0, Fadds(Lfs(to + 0), x));
    Stfs(to + 4, Fadds(Lfs(to + 4), y));
    Stfs(to + 8, Fadds(Lfs(to + 8), z));
  };
  weight = pair(k.eye_route_weight_kind_address(), zero);
  if (weight != zero) {
    on_route(o.eye_address(), k.eye_route_offset_x_kind_address(),
             k.eye_route_slices_kind_address(), false);
    eye_moved = true;
  }
  weight = pair(k.target_route_weight_kind_address(), zero);
  if (weight != zero) {
    on_route(o.target_address(), k.target_route_offset_x_kind_address(),
             k.target_route_slices_kind_address(), true);
    target_moved = true;
  }
  // Left in the path's own space: z flipped.
  const double flip = Lfs(kFlip);
  if (!eye_moved) {
    o.set_eye_z(float(Fmuls(double(o.eye_z()), flip)));
  }
  if (!target_moved) {
    o.set_target_z(float(Fmuls(double(o.target_z()), flip)));
  }
}

}  // namespace

void PathEvaluate(uint32_t key, uint32_t out, uint32_t range, uint32_t transform,
                  double t, uint32_t sp, const c_runtime::AtexitCall& atexit) {
  PathEvaluateIn(nullptr, key, out, range, transform, t, sp, atexit);
}


// --- The TV camera's update ---

namespace {

uint64_t Load64(uint32_t a) { return words::Load64(a); }
void Store64(uint32_t a, uint64_t v) { words::Store64(a, v); }
void CopyWords(uint32_t to, uint32_t from, uint32_t count) {
  words::CopyWords(to, from, count);
}

// Whether a camera path's record (+0 and +4 the two ends of its slices, in
// either order) covers the slice `x`, as TvCamera::Step's two walks test it
// (unsigned compares).
// The record's near (+0) and far (+4) from the path file (host order), as
// CameraPathRecord's getters gave them from the 360-order blob.
bool Covers(const PathWords* file, uint32_t record, uint32_t x) {
  const uint32_t a = FileWord(file, record + 0);  // near
  if (!(x < a)) {
    if (FileWord(file, record + 4) > x) {  // far
      return true;
    }
    if (x > a) {
      return false;
    }
  }
  return FileWord(file, record + 4) < x;  // far
}

// The first record from the buffer's +4 to its +8 (20 bytes apart; the
// first one tested whatever +8 holds) covering `x`, or 0. The buffer (in the
// TV camera, in the host RaceMode) found once; +8 still read each step, as
// the original does.
uint32_t CoveringRecord(const PathWords* file, uint32_t buffer, uint32_t x) {
  const vector_library::GuestWords b(buffer, schema::CameraPathBuffer::kSize);
  uint32_t record = b.U(4);  // first_path
  for (;;) {
    // A record outside the file (its walk past the file's end): none.
    if (file && !file->Find(record + 4)) {
      return 0;
    }
    if (Covers(file, record, x)) {
      return record;
    }
    record += 20;
    if (record > b.U(8)) {  // last_path
      return 0;
    }
  }
}

// The four path buffers (+43016, 28 bytes apart: +12 the index, +24 the
// state): those empty or loaded (0 or 3) whose index isn't `spot` asked
// for `index`.
void RequestFree(uint32_t camera, int32_t spot, uint32_t index, uint32_t back,
                 const TvStepCalls& calls) {
  const schema::TvCamera c(camera);
  // The four buffers' words found once (in the host RaceMode, the guest's
  // order), and again after each request (game code may run there).
  constexpr uint32_t kBuffers = 4 * schema::CameraPathBuffer::kSize;
  vector_library::GuestWords buffers(c.buffers_address(), kBuffers);
  for (uint32_t k = 0; k < 4; k++) {
    const uint32_t at = schema::CameraPathBuffer::kSize * k;
    const uint32_t buffer = c.buffers_address() + at;
    const int32_t state = int32_t(buffers.U(at + 24));  // state
    if (state == 0 || state == 3) {
      if (spot != int32_t(buffers.U(at + 12))) {  // index
        calls.request(buffer, index, back);
        buffers = vector_library::GuestWords(c.buffers_address(), kBuffers);
      }
    }
  }
}

}  // namespace

void TvStep(uint32_t camera, uint32_t frame, const TvStepCalls& calls,
            const c_runtime::AtexitCall& atexit) {
  ITC_NATIVE_RUNNING("sub_821562F8 TvCamera::Step");
  const schema::TvCamera c(camera);
  const schema::CameraTarget target(c.tracker_address());
  const uint32_t f = frame;
  const uint32_t tracker = c.tracker_address();
  TargetTrack(tracker, c.vehicle(), f - 256);
  // The track position at f + 80, the transform (the tracked point and the
  // turn) at f + 176.
  const uint32_t position = Load(target.track_position_address() + 4);
  const uint64_t point_high = Load64(target.position_z_address());
  Store(f + 80, position);
  Store64(f + 176, Load64(target.position_address()));
  Store64(f + 184, point_high);
  if (!c_runtime::Memcpy(f + 192, target.turn_address(), 64)) {
    calls.copy(f + 192, target.turn_address(), 64);
  }
  // The camera's words (inside the host RaceMode, in the guest's order)
  // found once from here, read and written in place at the views' offsets
  // (the same values); found again after the calls that could run game code.
  vector_library::GuestWords cam(camera, schema::TvCamera::kSize);
  const auto in = [camera](uint32_t address) { return address - camera; };
  // The ranges the position is on, listed (a 40-slot list at f + 256;
  // List40::'s layout, its data words at f + 428).
  const uint32_t list = f + 256;
  for (uint32_t i = 0; i < 40; i++) {
    StoreU16(list + 4 * i + 2, i);
    StoreU16(list + 4 * i + 0, i + 1);
  }
  uint32_t ranges = cam.U(in(c.range_count_address()));
  StoreU16(f + 416, 0);
  StoreU16(f + 412, 0xFFFF);
  StoreU16(f + 422, 0xFFFF);
  StoreU16(f + 420, 0xFFFF);
  StoreU16(f + 418, 0xFFFF);
  StoreU16(f + 424, 0);
  uint32_t count = 0;
  uint32_t head = 0xFFFF;
  uint32_t i = 0;
  Store(f + 88, i);
  if (ranges > 0) {
    do {
      const track_zones::Position p{uint16_t(LoadU16(f + 80)),
                                    uint16_t(LoadU16(f + 82))};
      if (track_zones::RangeUpdate(c.ranges_address() + i * 1064, p) != 0) {
        List40Insert(list, Load(f + 88), uint32_t(int32_t(int16_t(count))));
        count = LoadU16(f + 424);
      }
      i++;
      ranges = cam.U(in(c.range_count_address()));
      Store(f + 88, i);
    } while (i < ranges);
    head = LoadU16(f + 420);
  }
  const uint32_t listed = uint32_t(int32_t(int16_t(count)));
  if (listed == 0) {
    return;
  }
  auto node_at = [&](uint32_t j) {
    uint32_t node = uint32_t(int32_t(int16_t(head))) * 4 + list;
    for (uint32_t k = j; k != 0; k--) {
      node = uint32_t(LoadS16(node)) * 4 + list;
    }
    return node;
  };
  auto data_of = [&](uint32_t node) {
    return Load(uint32_t(LoadS16(node + 2)) * 4 + f + 428);
  };
  // The spot: the one kept (+360) when it's listed among more than one, else
  // the first listed.
  bool kept = false;
  int32_t spot = 0;
  if (listed > 1) {
    const uint32_t current = cam.U(in(c.spot_address()));
    for (uint32_t j = 0; j < listed; j++) {
      if (current == data_of(node_at(j))) {
        spot = int32_t(current);
        kept = spot != -1;
        break;
      }
    }
  }
  if (!kept) {
    spot = int32_t(data_of(node_at(0)));
  }
  cam.SetU(in(c.spot_address()), uint32_t(spot));
  const uint32_t range = c.ranges_address() + uint32_t(spot) * 1064;
  const uint32_t slice = uint32_t(RangeCameraAt(range, f + 80));
  // The path buffer holding the spot's path.
  uint32_t buffer = 0;
  bool held = false;
  for (uint32_t k = 0; k < 4; k++) {
    const schema::CameraPathBuffer held_buffer(c.buffers_address() + schema::CameraPathBuffer::kSize * k);
    if (int32_t(cam.U(in(held_buffer.index_address()))) == spot) {
      buffer = held_buffer.address;
      held = true;
      break;
    }
  }
  if (!held || buffer == 0) {
    for (uint32_t k = 0; k < 4; k++) {
      const uint32_t b = c.buffers_address() + schema::CameraPathBuffer::kSize * k;
      const int32_t state = int32_t(schema::CameraPathBuffer(b).state());
      if (state == 0 || state == 3) {
        if (c.spot() != schema::CameraPathBuffer(b).index()) {
          calls.request(b, uint32_t(spot), 0x82156544);
        }
      }
    }
    return;
  }
  if (int32_t(cam.U(in(schema::CameraPathBuffer(buffer).state_address()))) != 3) {
    return;
  }
  // The loaded file (host order in its blob, PathWords), found once by the
  // buffer's block (+20).
  const std::shared_ptr<const PathWords> file_words =
      PathWordsOf(cam.U(in(schema::CameraPathBuffer(buffer).block_address())));
  const PathWords* const file = file_words.get();
  if (file == nullptr) {
    // Its file freed already (the buffer still marked loaded): the original
    // read the freed blob's old bytes; nothing to read here, the step left
    // out.
    static bool logged = false;
    if (!logged) {
      logged = true;
      ITC_LOG_INFO("TvCamera::Step: a loaded path buffer's file is freed already: step left out");
    }
    return;
  }
  const uint32_t record = CoveringRecord(file, buffer, slice);
  if (record == 0) {
    return;
  }
  // t: the slice's fraction plus its place between the record's ends, over
  // their span, clamped to 0-1.
  const uint32_t a = FileWord(file, record + 0);  // near
  const uint32_t b = FileWord(file, record + 4);  // far
  uint32_t low, high;
  if (b > a) {
    low = a;
    high = b;
  } else {
    low = b;
    high = a;
  }
  const int64_t span_words = int64_t(int32_t(high - low));
  Store64(f + 88, uint64_t(span_words));
  const double span = Single(double(span_words));
  const double fraction = SliceFraction(f + 80, tracker, f);
  const uint64_t past_words = uint64_t(slice - low);
  const double along = Fdivs(fraction, span);
  Store64(f + 88, past_words);
  double past = Single(double(int64_t(past_words)));
  const double zero = Lfs(kZero);
  past = Fdivs(past, span);
  const double one = Lfs(kOne);
  double t = Fadds(along, past);
  if (t < zero) {
    t = zero;
  } else if (t > one) {
    t = one;
  }
  // The path's state (+43520): 0 to 1; 1 to 2 near the far end; 2 to 0 back
  // at the near end.
  const uint32_t state_at = in(c.filter_state_address());
  const uint32_t state = cam.U(state_at);
  if (state < 1) {
    cam.SetU(state_at, 1);
  } else if (state == 1) {
    if (!(int32_t(high - 1) > int32_t(slice))) {
      cam.SetU(state_at, 2);
    }
  } else if (state < 3) {
    if (!(int32_t(low) < int32_t(slice))) {
      cam.SetU(state_at, 0);
    }
  }
  PathEvaluateIn(file, FileWord(file, record + 16) /* keys */, c.path_out_address(), range,
                 f + 176, t, f, atexit);
  cam = vector_library::GuestWords(camera, schema::TvCamera::kSize);
  const uint32_t viewport_at = in(c.viewport_address());
  const uint32_t zoom_at = in(c.zoom_address());
  cameras::ViewportSetZoom(cam.U(viewport_at), double(cam.F(zoom_at)));
  {
    const uint32_t viewport = cam.U(viewport_at);
    const double zoom = double(cam.F(zoom_at));
    const double ratio = Fdivs(double(schema::Viewport(viewport).near()),
                               double(schema::Viewport(viewport).zoom()));
    cameras::SetNear(Fmuls(ratio, zoom));
  }
  cameras::ViewportSetRoll(cam.U(viewport_at), double(cam.F(in(c.roll_address()))));
  CopyWords(schema::Viewport(cam.U(viewport_at)).eye_address(), c.eye_address(), 4);
  CopyWords(schema::Viewport(cam.U(viewport_at)).target_address(), c.target_address(), 4);
  {
    const uint32_t viewport = cam.U(viewport_at);
    CopyWords(schema::Viewport(viewport).up_address(),
              schema::Viewport(viewport).base_up_address(), 4);
  }
  CopyWords(schema::Viewport(cam.U(viewport_at)).look_address(), tracker, 4);
  // The slice changed since +352: the next record's (+356 past this
  // record's end, the way the slice moved).
  const int32_t last = int32_t(cam.U(in(c.slice_address())));
  if (int32_t(slice) == last) {
    return;
  }
  if (int32_t(slice) > last) {
    uint32_t end = FileWord(file, record + 0);         // near
    const uint32_t other = FileWord(file, record + 4);  // far
    if (!(end > other)) {
      end = other;
    }
    cam.SetU(in(c.next_address()), end + 1);
  } else if (int32_t(slice) < last) {
    uint32_t end = FileWord(file, record + 0);         // near
    const uint32_t other = FileWord(file, record + 4);  // far
    if (!(end < other)) {
      end = other;
    }
    cam.SetU(in(c.next_address()), end - 1);
  }
  const uint32_t next = CoveringRecord(file, buffer, cam.U(in(c.next_address())));
  if (next != 0) {
    Stfs(f + 124, one);
    Stfs(f + 140, one);
    Stfs(f + 156, one);
    const double at = next < record ? one : zero;
    // The walk can stop one record past the last (its keys word a float,
    // e.g. 409EB884): the original then read its shot from wherever that
    // pointed (junk on the 360; no block here). Its next eye left as it is.
    const uint32_t keys = FileWord(file, next + 16);
    if (file && !file->Find(keys)) {
      static bool logged = false;
      if (!logged) {
        logged = true;
        ITC_LOG_INFO("TvCamera::Step: the next shot's keys {:08X} outside its path file "
                     "(a record past the last): not evaluated",
                     keys);
      }
      cam.SetU(in(c.slice_address()), slice);
      return;
    }
    PathEvaluateIn(file, keys, f + 96, range, f + 176, at, f, atexit);
    cam = vector_library::GuestWords(camera, schema::TvCamera::kSize);
    CopyWords(schema::Viewport(cam.U(viewport_at)).next_eye_address(), f + 112, 4);
    cam.SetU(in(c.slice_address()), slice);
    return;
  }
  // None: the position's section's twelve links, each on a range a path
  // buffer doesn't hold asked for.
  const uint32_t table = FileU32(RouteFile() + 12);
  const Section section = SectionAt(FileU32(table + (LoadU16(f + 80) << 2)));
  for (uint32_t link = 0; link != 12; link++) {
    const uint32_t to = section.link_section(link);
    int32_t pick = -1;
    const uint32_t to_slice = section.link_slice(link);
    StoreU16(f + 88, to);
    StoreU16(f + 90, to_slice);
    if (int16_t(to) == -1) {
      continue;
    }
    uint32_t r = 0;
    if (cam.U(in(c.range_count_address())) > 0) {
      uint32_t at = c.ranges_address();
      do {
        const track_zones::Position p{uint16_t(LoadU16(f + 88)),
                                      uint16_t(LoadU16(f + 90))};
        if (track_zones::RangeTest(at, p) == 2) {
          pick = int32_t(r);
          break;
        }
        r++;
        at += 1064;
      } while (r < cam.U(in(c.range_count_address())));
    }
    bool has = false;
    for (uint32_t k = 0; k < 4; k++) {
      if (pick == int32_t(cam.U(in(c.buffers_address()) + 12 + 28 * k))) {
        has = true;
        break;
      }
    }
    if (has) {
      continue;
    }
    RequestFree(camera, spot, uint32_t(pick), 0x821568D8, calls);
    cam = vector_library::GuestWords(camera, schema::TvCamera::kSize);
  }
  CopyWords(schema::Viewport(cam.U(viewport_at)).next_eye_address(), c.eye_address(), 4);
  cam.SetU(in(c.slice_address()), slice);
}

void TvUpdate(uint32_t camera, uint32_t frame, const TvUpdateCalls& calls,
              const c_runtime::AtexitCall& atexit) {
  ITC_NATIVE_RUNNING("sub_821593D8 TvCamera::Update");
  const schema::TvCamera c(camera);
  constexpr uint32_t kStyle = G::filter_style_address();
  constexpr uint32_t kGuard = G::filter_guard_address();
  const uint32_t chase = c.fallback_address();
  const uint32_t update = Load(Load(chase));
  if (update == 0x82154808) {
    ChaseUpdate(chase, frame - 144, calls.video_output);
  } else {
    calls.slot0(update, chase);
  }
  if (c.paused() == 0) {
    TvStep(camera, frame - 720, calls.step, atexit);
  }
  // The attract race's color filter: none once, then while +43520 is 0 one
  // of the four styles by rand.
  const uint32_t guard = Load(kGuard);
  if ((guard & 1) == 0) {
    Store(kGuard, guard | 1);
    Store(kStyle, 0);
  }
  if (c.filter_state() == 0) {
    Store(frame + 80, 0);
    Store(frame + 84, 1);
    Store(frame + 88, 2);
    Store(frame + 92, 3);
    const int32_t drawn = int32_t(race_overlays::Rand());
    const int32_t pick = drawn % 4;
    Store(kStyle, Load(frame + 80 + (uint32_t(pick) << 2)));
    if (!ITC_FLAG(replay_filters)) {
      Store(kStyle, 0);
    }
  }
  if (!ColorFilterSetStyle(kStyle)) {
    calls.set_style_original(kStyle);
  }
}

}  // namespace camera_modes
