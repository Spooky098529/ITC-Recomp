// The unit tests' stubs (docs/archived_docs/unit-tests.md, "The stubs"): what the physics'
// sources reach outside the link closure (itc_recomp/unit_tests/
// CMakeLists.txt). Each stops the program with its name when reached, so a
// test that wanders into the lifted code or another area fails loudly
// instead of linking src/lifted/. None of them is on the physics step's
// path; a test that reaches one needs that function's own source added to
// the closure (or a fixture that keeps away from it).
//
// Two of the track's functions are wrapped instead (the linker's --wrap,
// CMakeLists.txt): the ground callback and TrackPosition::Update, so cars
// run on a flat ground without a track (fixtures.h, "The ground").

#include "unit_tests/stubs.h"

#include "c_runtime/exit.h"
#include "lifted/lifted.h"
#include "track_collision/track_collision.h"
#include "track_route/file_words.h"
#include "track_route/refs.h"
#include "track_route/track_route.h"
#include "vehicle_accessors/vectors.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace unit_tests {

void Reached(const char* what) {
  std::fprintf(stderr, "\nunit tests: %s reached (a stub: not in the unit tests' closure)\n",
               what);
  std::fflush(stderr);
  std::abort();
}

}  // namespace unit_tests

using unit_tests::Reached;

// --- The mod table's functions outside the physics (src/mods/mod_table.cpp) ---

namespace ai_drivers {
void AiLoadSkill_Original(uint32_t) { Reached("ai_drivers::AiLoadSkill_Original"); }
struct DriveCall;
void AiDriveCar_Original(uint32_t, uint32_t, uint32_t, const DriveCall*) { Reached("ai_drivers::AiDriveCar_Original"); }
}  // namespace ai_drivers
namespace camera_modes {
struct ChaseCall;
void ChaseCameraUpdate_Original(uint32_t, const ChaseCall*) { Reached("camera_modes::ChaseCameraUpdate_Original"); }
}  // namespace camera_modes
namespace career {
struct NextDayCall;
uint32_t CareerNextDay_Original(uint32_t, const NextDayCall*) { Reached("career::CareerNextDay_Original"); return 0; }
}  // namespace career
namespace race_states {
struct RaceEndCall;
void RaceGo_Original(uint32_t, uint32_t) { Reached("race_states::RaceGo_Original"); }
uint64_t RaceEnd_Original(uint64_t, const RaceEndCall*) { Reached("race_states::RaceEnd_Original"); return 0; }
}  // namespace race_states
namespace save_data {
uint32_t CareerNewGame_Original(uint32_t) { Reached("save_data::CareerNewGame_Original"); return 0; }
void CareerRestart_Original(uint32_t) { Reached("save_data::CareerRestart_Original"); }
}  // namespace save_data
namespace race_hud_machine {
void RacePrize_Original(uint32_t, uint32_t) { Reached("race_hud_machine::RacePrize_Original"); }
uint32_t OpponentPrize_Original(uint32_t) { Reached("race_hud_machine::OpponentPrize_Original"); return 0; }
uint32_t OpponentBonus_Original(uint32_t) { Reached("race_hud_machine::OpponentBonus_Original"); return 0; }
}  // namespace race_hud_machine

// --- The lifted code and the dispatch table ---

namespace lifted {
Result Call(uint32_t address, const Args&) {
  char what[64];
  std::snprintf(what, sizeof(what), "lifted %08X (lifted::Call)", address);
  Reached(what);
  return {};
}
}  // namespace lifted

// --- Other areas ---

namespace ai_drivers {
uint32_t TimeFromTicks(uint32_t) {
  Reached("ai_drivers::TimeFromTicks");
  return 0;
}
uint32_t BranchMasksFor(uint32_t) {
  Reached("ai_drivers::BranchMasksFor (AiPath::BranchMasksFor 8213D378)");
  return 0;
}
}  // namespace ai_drivers

namespace archive {
uint32_t Toc(uint32_t) {
  Reached("archive::Toc");
  return 0;
}
uint32_t AssetSize(uint32_t) {
  Reached("archive::AssetSize");
  return 0;
}
}  // namespace archive

namespace car_specs {
uint32_t Exists() {
  Reached("car_specs::Exists (Params::Exists)");
  return 0;
}
uint32_t GetCarSpec(uint32_t) {
  Reached("car_specs::GetCarSpec (Params::GetCarSpec)");
  return 0;
}
}  // namespace car_specs

namespace career {
uint32_t DayBlockBestStreak(uint32_t) {
  Reached("career::DayBlockBestStreak");
  return 0;
}
}  // namespace career

namespace minimap {
uint32_t RaceRacerVehicle(uint32_t) {
  Reached("minimap::RaceRacerVehicle (Race::RacerVehicle)");
  return 0;
}
}  // namespace minimap

namespace camera_modes {
void MatrixFromFloats(uint32_t, const uint32_t[16]) {
  Reached("camera_modes::MatrixFromFloats");
}
}  // namespace camera_modes

namespace race_setup {
void RaceDataEntryConstruct(uint32_t) {
  Reached("race_setup::RaceDataEntryConstruct");
}
uint32_t EventCurrent() {
  Reached("race_setup::EventCurrent (RaceEvent::Current)");
  return 0;
}
}  // namespace race_setup

namespace race_overlays {
void ParticleConstruct(uint32_t) {
  Reached("race_overlays::ParticleConstruct");
}
}  // namespace race_overlays

namespace c_runtime {
int32_t AtexitFrom(uint32_t, const AtexitCall&) {
  Reached("c_runtime::AtexitFrom (atexit)");
  return 0;
}
}  // namespace c_runtime

// --- The course's route (track_route/: no route file in the unit tests) ---

namespace track_route {
std::atomic<const FileCopy*> g_file_copy{nullptr};
void NotInCopy(uint32_t) {
  Reached("track_route::NotInCopy (the route file's copy)");
  std::abort();
}
void FileCopyMake(uint32_t) {
  Reached("track_route::FileCopyMake");
}
void FileCopyDrop() {
  Reached("track_route::FileCopyDrop");
}
bool SlicePoint(uint32_t, uint32_t, uint32_t, uint32_t) {
  Reached("track_route::SlicePoint (TrackRoute::SlicePoint 820F9768)");
  return false;
}
void LanePoint(const RouteFile&, uint32_t, const RoutePos&, int32_t) {
  Reached("track_route::LanePoint (TrackRoute::LanePoint 820F8668)");
}
uint32_t Normalize(const RouteFile&, const RoutePos&, uint32_t) {
  Reached("track_route::Normalize (TrackRoute::Normalize 820F9FE8)");
  return 0;
}
uint32_t Point(const RouteFile&, uint32_t, const RoutePos&, uint32_t) {
  Reached("track_route::Point");
  return 0;
}
void Follow(const RouteFile&, const RoutePos&, const PointRef&, const RoutePos&, uint32_t) {
  Reached("track_route::Follow");
}
}  // namespace track_route

// --- The ground (wrapped: fixtures.h, "The ground") ---

namespace unit_tests {

namespace {
GroundPlane g_plane;
}  // namespace

void SetGroundPlane(const GroundPlane& plane) {
  g_plane = plane;
}
const GroundPlane& CurrentGroundPlane() {
  return g_plane;
}
void ResetGround() {
  g_plane = GroundPlane{};
}

}  // namespace unit_tests

using track_collision::HostGroundResult;
using track_collision::Pos;

extern "C" {

// The real ones (track_ground.cpp, track_cell.cpp).
uint32_t __real__ZN15track_collision28TrackCollisionGroundCallbackERNS_16HostGroundResultEjRKNS_3PosE(
    HostGroundResult& result, uint32_t point, const Pos& position);
void __real__ZN15track_collision19TrackPositionUpdateERKNS_3PosEj(const Pos& position,
                                                                   uint32_t frame);

// TrackCollision::GroundCallback as Vehicle::ProbeGround and Unflip call it:
// the game's own (TrackCollision::Ground's path for a track position of 0: a
// flat ground at y = 0, normal up, surface 0x04000000 masked to 0) unless a
// test set a plane, then the plane's (its normal, its height under the
// point, its surface kind).
uint32_t __wrap__ZN15track_collision28TrackCollisionGroundCallbackERNS_16HostGroundResultEjRKNS_3PosE(
    HostGroundResult& result, uint32_t point, const Pos& position) {
  const unit_tests::GroundPlane& p = unit_tests::CurrentGroundPlane();
  if (!p.set) {
    if (position.address != 0) {
      Reached("the ground callback with a track position (no track mesh: keep the wheels' "
              "+20 at 0, or set a ground plane)");
    }
    return __real__ZN15track_collision28TrackCollisionGroundCallbackERNS_16HostGroundResultEjRKNS_3PosE(
        result, point, position);
  }
  const vector_library::Vector at = vector_library::LoadVector(point);
  // The plane n . x = n.y * height (through (0, height, 0)): its y under the
  // point, the depth the point's y above it (as TrackCollision::Ground's: a
  // vertical distance).
  const double ground_y =
      double(p.height) - (double(p.nx) * double(at.x) + double(p.nz) * double(at.z)) / double(p.ny);
  result.depth = float(double(at.y) - ground_y);
  result.normal = {p.nx, p.ny, p.nz, result.normal.w};
  result.normal_copy = {p.nx, p.ny, p.nz, result.normal_copy.w};
  result.surface = p.surface & 0x80FFFFFFu;
  result.position = position.address;
  return 1;
}

// TrackPosition::Update (Vehicle::UpdateTrackPositions' five calls): nothing
// (no route or mesh to follow; the positions keep the points the caller
// wrote).
void __wrap__ZN15track_collision19TrackPositionUpdateERKNS_3PosEj(const Pos&, uint32_t) {}

}  // extern "C"
namespace car_dealer {
struct OpenCall;
uint64_t CarDealerOpen_Original(const OpenCall*) { Reached("car_dealer::CarDealerOpen_Original"); return 0; }
}  // namespace car_dealer
namespace garage_screen {
uint32_t SalePrice_Original(uint32_t, uint32_t) { Reached("garage_screen::SalePrice_Original"); return 0; }
}  // namespace garage_screen
namespace race_setup {
struct CoursePlaces;
void CourseRoute_Original(uint32_t, CoursePlaces*) { Reached("race_setup::CourseRoute_Original"); }
}  // namespace race_setup
