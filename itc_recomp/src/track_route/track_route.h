// The course's route as plain C++ (B7 in docs/archived_docs/rexglue-removal.md; the
// functions are in docs/functions/track-route.md, the layout in
// docs/known-data.md): the road as a graph of sections, each a run of
// 84-byte slice records, and the route positions (two halfwords: a section
// and a slice) the race code and the track positions move along it. The
// route (0x826C5B10: +0 the file) and the positions are guest data shared
// with the recompiled code, so these work on guest memory, with the
// originals' loads and stores in their order and their float arithmetic
// step for step (src/car_physics/float_ops.h), so the results are the
// translated code's bit for bit. The originals' stack temporaries (a
// position or a float passed through their frame, the integers converted
// through the red zone) aren't written: nothing reads them after the
// return. Flush-to-zero off on entry (the adapters' job). Built with
// -ffp-model=strict and -ffp-contract=off (CMakeLists.txt).
// Adapters: src/hooks/track_route.cpp.
//
// A route's file ([route + 0]): +0 the sections' count, +8 a float (a
// slice's length), +12 the sections' table (a pointer each). A section: +0
// halfword its slices' count, +2 byte its kind (low four bits), +3 byte its
// branch number, +4 to +24 its bounds, +28 twelve links (halfwords: a
// section, -1 none, and a slice there; 0 to 2 forward, 3 to 5 back), +76 a
// byte table (8 a link: the lane on the other side), +124 the slices'
// records, then two tables of 12-byte points (+124 + 84 x count, +124 + 96
// x count). Sections are looked up by the low 16 bits of their number.
// The native readers read the file's bytes from its host-order copy, made
// when it has loaded (track_route/file_words.h).
//
// The functions below take 360 addresses, for the ITC entries (lifted
// callers, src/hooks/track_route.cpp) only: each resolves the route's file,
// its positions and its point once (track_route/refs.h: RouteFile, RoutePos,
// PointRef) and calls its form on those references, declared in refs.h with
// the functions only native code calls (the steps between sections, Point,
// Locate, Follow and the rest). Native callers resolve once and call the
// refs.h forms (a vehicle's track position: RoutePos::Of).

#pragma once

#include <cstdint>

namespace track_route {

// The course's route.
constexpr uint32_t kRoute = 0x826C5B10;

// --- Lookups (src/track_route/track_route.cpp) ---

// TrackRoute::LanePoint (sub_820F8668): out (x, y, z, 1.0) = the slice's
// center moved across the road by (lane - (n - 1) / 2) / n of its width (n
// the slice's lanes; a lane at n or above taken as n - 1).
void LanePoint(uint32_t route, uint32_t out, uint32_t position, int32_t lane);
// TrackRoute::LaneAt (sub_820F8920): the lane the point is in (0 to n - 1;
// 0 for slices with one lane).
uint32_t LaneAt(uint32_t route, uint32_t point, uint32_t position);
// TrackRoute::Link (sub_820F89F0): the link's section; when it's -1, link 0
// (for links 0 to 2) or 3 (the others); when that's -1 too, the section.
// Sign-extended from 16 bits (the original's r3).
int32_t Link(uint32_t route, uint32_t section, uint32_t link);
// TrackRoute::SpecialSection (sub_820F8D38): 0 to 5 for the sections 293,
// 230, 156, 20, 39 and 77 of kind 4 whose slice's byte +57 is 4; else -1.
int32_t SpecialSection(uint32_t route, uint32_t position);
// TrackRoute::SliceTest (sub_820F8DE8): by the section's kind (its row).
uint32_t SliceTest(uint32_t route, uint32_t position);
// TrackRoute::SectionOutcode (sub_820F8EF0): the point against the
// section's bounds widened by [0x82002568]: bits 1, 2 x below or above, 4,
// 8 y, 16, 32 z.
uint32_t SectionOutcode(uint32_t route, uint32_t point, uint32_t section);

// --- Steps between sections (src/track_route/track_route.cpp) ---

// TrackRoute::Normalize (sub_820F9FE8): 1 when the position is on the
// route (its section and slice within the counts); else, with a section on
// the route, NormalizeBack then NormalizeForward (with the masks or 0), 1
// when both did; else 0, the position set to (0, 0) unless it's on the
// route then.
uint32_t Normalize(uint32_t route, uint32_t position, uint32_t masks);
// TrackRoute::NormalizePath (sub_820FA0F8): Normalize, forward by
// NormalizeForwardPath.
uint32_t NormalizePath(uint32_t route, uint32_t position, uint32_t path,
                       uint32_t masks);

// TrackRoute::NormalizeLane (sub_820FA210): 1 when on the route; past the
// end, StepForwardLane while past it (the lane at `lane` carried), else
// Normalize; before the start, NormalizeBack, else 0 and the position (0,
// 0) unless it's on the route.
uint32_t NormalizeLane(uint32_t route, uint32_t position, uint32_t lane);
// TrackRoute::NormalizeLaneMasked (sub_820FA350): as NormalizeLane, a
// section off the route (0, 0) and 0 first, forward by
// StepForwardLaneMasked, else NormalizeLane.
uint32_t NormalizeLaneMasked(uint32_t route, uint32_t position, uint32_t lane,
                             uint32_t masks);

// --- Points and slices ---

// TrackRoute::LocateAt (sub_820FB888): LocateShoulder on the position's
// slice. `frame`: LocateShoulder's (the original tail-calls it).
uint32_t LocateAt(uint32_t route, uint32_t point, uint32_t position,
                  uint32_t frame);
// TrackRoute::ToMainRoad (sub_820FA728): in a copy (at `frame` + 80, the
// original's frame), up to 10 sections forward (the default branch mask,
// [0x82008A00]), else up to 10 back, to the first on the main road
// (IsMainRoad); found, the slice less the slices moved when `flag` is set,
// normalized, and the position = the copy. Returns the original's r3 (the
// last Normalize's answer, or 0 when none was found).
uint32_t ToMainRoad(uint32_t route, uint32_t position, uint32_t flag,
                    uint32_t frame);
// TrackRoute::Follow's full search (sub_820FB2B0, never seen in play, so
// without a row): the nearest slice holding the point (OnSlice's score)
// among the sections the section's links lead to, then the section before
// (`before`, -1 none) and its links, then every section of kind byte 0x30
// and up; a score from the first two below [0x8200681C] ends the search.
// None: out as it was when whole, else the section before with out's slice,
// else (0, 0). Out = the result. `frame`: the original's (its +80, +84 and
// +88 its position, best and score, as the original keeps them).
void FullSearch(uint32_t route, uint32_t out, uint32_t point, uint32_t section,
                uint32_t before, uint32_t frame);
// TrackRoute::OnSlice (sub_820FB1B8): 1 when the point is within the
// position's section's bounds (SectionOutcode) and on its slice (Locate);
// the score at `score` (when not 0). `frame`: the original's.
uint32_t OnSlice(uint32_t route, uint32_t point, uint32_t position, uint32_t score,
                 uint32_t frame);

// --- The linear index (the global route's file) ---

// TrackRoute::ToIndex (sub_820AB408): the slices before the packed position
// (section in the high halfword) plus its slice.
uint32_t ToIndex(uint32_t packed);
// TrackRoute::FromIndex (sub_820AB498): the packed position holding the
// index, kept on the route.
uint32_t FromIndex(uint32_t index);
// TrackRoute::ClampPosition (sub_820F8420): out = FromIndex(ToIndex(packed)).
void ClampPosition(uint32_t out, uint32_t packed);

// --- Distances (these resolve their arguments once and call the forms on
// resolved references, track_route/refs.h) ---

// TrackRoute::Distance (sub_820F9278): the distance from a to b in meters
// (f1); 10000.0 ([0x82002814]) when they aren't linked. `linked` (when not
// null; set only for positions in different sections) whether
// LinkDistance found them (the original's r3 then).
double Distance(uint32_t route, uint32_t a, uint32_t b, bool* linked = nullptr);

// TrackRoute::PathDistance (sub_820FA9D0): f1 = the distance from a to b
// (packed positions) along the path (`length` sections, halfwords): from
// each section to the next (k = 1 on), the slices stepped one at a time to
// the slice the next section's link back names, then over this section's
// link to the next, each step adding the distance between slice centers;
// until the path's last entry that is b's section; then from the lesser
// slice to the greater (the position reached and b) a slice at a time.
// `frame`: the original's (its +80 to +191 its positions and vectors, as the
// original keeps them; the stores into its caller's frame aren't made).
// The original's r3 isn't kept (no caller reads it).
double PathDistance(uint32_t route, uint32_t a, uint32_t b, uint32_t path,
                    int32_t length, uint32_t frame);

// --- Points of a slice (the global route's file) ---

// TrackRoute::SlicePoint (sub_820F9768, with its case 0, sub_820F985C):
// out (x, y, z) = point `which` of the section's slice: 0 and 3 the center,
// 1 and 2 the two point tables', 4 the center's half-sum with itself;
// above 16, nothing. False, with nothing done, for 5 to 16 (sub_820F8FA0's
// cases, never seen in play: the original's).
bool SlicePoint(uint32_t out, uint32_t which, uint32_t section, uint32_t slice);

}  // namespace track_route
