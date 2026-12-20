// The cars' red light trails (ParticlesB, docs/delta-time.md "The light
// trails") under --delta_time: emitted and stepped on every race pass, from
// a ring of our own per effect, and drawn from it.
//
// The game emits a particle at each rear light once a tick (CarOverlays::
// UpdateParticlesB sub_821252D0, ParticlesB::Emit sub_8212B4A8) and moves
// and ages them once a tick (ParticlesB::Update sub_8212B748); its ring holds
// 15. At 60 fps and above that drew a trail stepping at 30 Hz. Under delta
// time the game's emit and update only say that they ran this tick (their
// gates: the overlays' update, the effects' update, the light's point); the
// trail itself emits on every pass at the light's current world point,
// moves and ages each particle by the pass's simulated time, and ParticlesB::
// Record (sub_8212BB20) draws this ring instead of the game's. A particle
// lives the table's life in game time (15 ticks, 0.5 s) at any frame rate,
// so the trail keeps its length; each emit stands for its share of a tick
// and is drawn with its alpha scaled by it, so the overlapping quads add up
// to the 30 fps brightness. Its random picks come from its own generator, so
// the game's rand() sequence doesn't depend on the frame rate.
//
// Without --delta_time nothing here runs: the game's trail as the original.
//
// Plain C++, main thread only.

#pragma once

#include <cstdint>

namespace race_overlays::light_trails {

// A logic pass's overlays are about to update (the marks below are this
// pass's from here on).
void BeginLogicPass();

// CarOverlays::UpdateParticlesB would emit into `effect` this tick: its
// light is model point 4 + `light`, `factor` the vehicle's +6256 (the
// emit's alpha factor).
void NoteEmit(uint32_t effect, uint32_t overlays, int32_t light, double factor);
// ParticlesB::Update would run on `effect` this tick; false when it has no
// trail here (nothing noted: the game's update runs).
bool NoteAge(uint32_t effect);
// ParticlesB::Emit declined (the game's ring full; without --delta_time,
// for --log_light_trails).
void NoteDeclined();

// On each race pass (logic and render-only) that simulated `share` of a tick
// (> 0), after the overlays' update and before their recording: the trails
// of `overlays` (a car overlays) aged, moved and emitted. `scratch` is 176
// bytes of guest stack for the lights' world points.
void StepOverlay(uint32_t overlays, uint32_t scratch, double share);

// ParticlesB::Record's stand-in for an effect with a trail here: the ring
// drawn as Record draws the game's (the same sprite list below `r1`, the
// same layer and draw), r4 = the camera pass. False (nothing done) when
// `effect` has no trail here (the caller records the game's ring).
bool Record(uint64_t r1, uint64_t r13, uint32_t effect, uint32_t pass, uint64_t r6,
            uint64_t r7, uint64_t r8, double* f1_inout, uint64_t* r3_out);

// ParticlesB::Reset: the effect's trail emptied (its generator reseeded).
void Clear(uint32_t effect);
// ParticlesB's destructor: the effect's trail forgotten.
void Erase(uint32_t effect);
// The mode changes, or delta time's state is reset for a replay: every
// trail emptied.
void ClearAll();

// --log_light_trails without --delta_time: the game's trail of the first car
// overlay, once a tick, after the overlays' update.
void LogGameTrail(uint32_t overlays, uint32_t scratch);
// --log_light_trails: once a pass, so only the first trail logs.
void BeginPassLog();

}  // namespace race_overlays::light_trails
