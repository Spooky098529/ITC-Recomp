// The car overlays' per-tick updates and two effects' recordings as hand
// ports of their lifted originals (docs/functions/race-overlays.md): the
// lifted code's registers, calls, float modes and operations kept as they
// are, with the stack frame translated once (guest::PlainRange) and the car
// overlays and their view (host objects since E5 step 4) read through their
// host structs instead of the raw host-object path. Their entries are in
// src/hooks/race_overlay_updates.cpp.

#pragma once

#include "lifted/lifted.h"

#include <cstdint>

namespace race_overlays::updates {

// CarOverlays::UpdateModelSprites (sub_82123E48): r3 = the car overlays.
// From a 544-byte frame below `r1`: the view in slot +128; nothing more when
// DebugSwitchOff isn't 0; else nine positions around the car's model points
// (Vec4::Transform by the body matrix), and each of the nine car-model
// sprites (+396) placed there (sub_82121760) or hidden by its kind, the
// racer flags, +820, +828 and RacerInCurrentStage. Returns r3 and f1 as the
// original leaves them.
lifted::Result UpdateModelSprites(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r6,
                                  uint64_t r7, uint64_t r8, double f1);

// CarOverlays::Update (sub_82126220, the overlays' slot 4): r3 = the car
// overlays. From a 272-byte frame below `r1`: the view in slot +128 and the
// viewport entry (+116); without a vehicle, +832 cleared and the overlays'
// slot 3 (once +832 is set); with a vehicle and a model, FindModel when the
// model matrix differs from the body's or the racer or vehicle changed,
// +836 = the racer id, +784 = the word at +1,860 of the viewport entry's
// record, UpdateEffects (for +136 0 or 3), then each child's slot 4 (its
// update) in the original's order.
// Returns r3 and f1 as the original leaves them.
lifted::Result Update(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r5, uint64_t r6,
                      uint64_t r7, uint64_t r8, double f1);

// CarOverlays::UpdateSparks (sub_82124728): r3 = the car overlays. From a
// 1,184-byte frame below `r1`: the eight model points by the body matrix;
// +812 = 1; unless DebugSwitchOff, for each of the eight sparks (+328) the
// contact (the collision object's +240 for sparks 0-3, that contact's +68
// for 4-7) checked against the box's sides, Sparks::Emit by the contact's
// strength, Sparks::UpdateStreak and SetPosition; then +812 = 0 in view
// modes 1 and 2. Returns r3 and f1 as the original leaves them.
lifted::Result UpdateSparks(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r6, uint64_t r7,
                            uint64_t r8, uint64_t r9);

// Smoke::Record (sub_8212ACF0, slot 7): r3 = the smoke, r4 = the camera
// pass. In a 68,400-byte frame below `r1`, a sprite list of the puffs'
// particles faced to the pass's camera, then Overlay::LayerFor and
// SpriteList::Draw. Returns r3 and f1 as the original leaves them.
lifted::Result SmokeRecord(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r7,
                           uint64_t r8, double f1);

// ParticlesC::Record (sub_8212C6D0, slot 7): r3 = the effect, r4 = the
// camera pass. In a 68,368-byte frame below `r1`, a sprite list of its
// entries faced to the pass's camera, then Overlay::LayerFor and
// SpriteList::Draw. Returns r3 and f1 as the original leaves them.
lifted::Result ParticlesCRecord(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4,
                                uint64_t r7, uint64_t r8, double f1);

}  // namespace race_overlays::updates
