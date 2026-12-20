// The race overlays' update side as plain C++ (B7 in docs/archived_docs/rexglue-removal.md;
// the functions are in docs/functions/race-overlays.md). The overlays are
// guest objects shared with the recompiled code (their recordings, the
// update loops that call these), so these work on guest memory (level 1 of
// "The boundary rule"). Adapters: src/hooks/race_overlays.cpp.

#pragma once

#include "lifted/lifted.h"

#include <cstdint>

namespace race_overlays {

// --- The car overlays' views and the vehicles behind them ---
//
// A view (OverlayView, 16 bytes): +4 the vehicle, +8 its scene model, +12
// the viewport. Wheel records are 368 bytes apart in the vehicle.

// CarOverlays::View (sub_82126550): the view in `slot` (+4 + 4 x slot), 0
// for slot 25.
uint32_t View(uint32_t overlays, uint32_t slot);

// CarOverlays::ViewportEntry (sub_821264A8): the address of the 12-byte
// entry `index` of the table at 0x82008558.
uint32_t ViewportEntry(uint32_t index);

// OverlayView::SpeedKmh (sub_821268C0): the view's vehicle's speed in km/h
// (Vehicle::GetSpeedKmh, sub_820C0128, which the original tail-calls).
float SpeedKmh(uint32_t view);

// OverlayView::WheelSpin (sub_821268F0): the float at vehicle + 664 + 368 x
// wheel.
float WheelSpin(uint32_t view, uint32_t wheel);

// sub_82126908: the float at vehicle + 512 + 368 x wheel.
float WheelValue512(uint32_t view, uint32_t wheel);

// sub_82126920: the vehicle's float +3764 for wheels 0-1, +4036 for 2-3,
// else the game's 0.0 (0x82000A34).
float AxleValue3764(uint32_t view, uint32_t wheel);

// sub_82126958: the vehicle's float +3384 for wheels 0-1, +3388 for 2-3,
// else the game's 0.0, times the float at 0x82001FBC (rounded to single).
float AxleValue3384(uint32_t view, uint32_t wheel);

// OverlayView::WheelOnGround (sub_82126998): the byte at vehicle + 433 + 368
// x wheel.
uint32_t WheelOnGround(uint32_t view, uint32_t wheel);

// sub_82126A80: the vehicle's byte +2504.
uint32_t VehicleByte2504(uint32_t view);
// sub_82126AA0: the vehicle's word +2252.
uint32_t VehicleWord2252(uint32_t view);
// sub_82126AB0: the vehicle's word +340 (an object pointer).
uint32_t VehicleWord340(uint32_t view);
// sub_82126AC0: the vehicle's float +6256.
float VehicleFloat6256(uint32_t view);
// sub_82126AD0: the vehicle's float +6252.
float VehicleFloat6252(uint32_t view);

// sub_82126D18: the word at [0x826C5B2C] + 0xA3AF4 (probably the race mode).
uint32_t RaceMode();

// OverlayView::RacerFlags (sub_82127178): [[vehicle + 5712] + 3888].
uint32_t RacerFlags(uint32_t view);

// OverlayView::RacerId (sub_82126AE0): which of the 93 racer records (3,936
// bytes from [0x826C5B2C] + 48) is the vehicle's +5712, and that record's
// word +3912; -1 when none is.
int32_t RacerId(uint32_t view);

}  // namespace race_overlays

namespace race_overlays {

// --- The child overlays' setters ---
//
// Each copies a 16-byte vector word by word (the original's lfs then stfs:
// the translated code keeps the bits, signaling NaNs included).

// Smoke::SetVelocity (sub_8212A840): `vector` to the smoke's +32,544.
void SmokeSetVelocity(uint32_t smoke, uint32_t vector);
// Smoke::SetRegion (sub_8212A998): `a` to +32,608, `b` to +32,592, the view
// mode to +32,624.
void SmokeSetRegion(uint32_t smoke, uint32_t a, uint32_t b, uint32_t mode);
// ParticlesB::SetPosition (sub_8212BA70): `position` to +2,784.
void ParticlesBSetPosition(uint32_t effect, uint32_t position);
// Sparks::SetPosition (sub_8212DF90): `position` to +28,960.
void SparksSetPosition(uint32_t sparks, uint32_t position);
// Trail::SetLastPosition (sub_821299D8): `position` to +64,144.
void TrailSetLastPosition(uint32_t trail, uint32_t position);
// Marker::SetCameraPosition (sub_8212CE18): `position` to +272.
void MarkerSetCameraPosition(uint32_t marker, uint32_t position);
// LightSprite::SetPosition (sub_8211EBE0): when shown (+240), `position` to
// the sprite's position (+192).
void LightSpriteSetPosition(uint32_t sprite, uint32_t position);
// ModelSprite::PlaceHidden (sub_82121560): `position` to +272, +336 = 0.
void ModelSpritePlaceHidden(uint32_t sprite, uint32_t position);

// Overlay::SetTextures104 (sub_8212C0E0) and SetTextures108 (sub_8212D6D8):
// `value` to the overlay's +104 or +108.
void SetTextures104(uint32_t overlay, uint32_t value);
void SetTextures108(uint32_t overlay, uint32_t value);

// Marker::SetTextures (sub_8212CC10, 4 at +104), LightSprite::SetTextures
// (sub_8211E9C8, 9 at +104), ModelSprite::SetTextures (sub_8211F408, 25 at
// +108): the addresses of consecutive words from `table` (the texture
// table's entries, not their contents).
void MarkerSetTextures(uint32_t marker, uint32_t table);
void LightSpriteSetTextures(uint32_t sprite, uint32_t table);
void ModelSpriteSetTextures(uint32_t sprite, uint32_t table);

}  // namespace race_overlays

namespace race_overlays {

// --- Random numbers ---

// rand (sub_82293568), the game's own (not the C runtime's per-thread one):
// the seed at 0x82638188 = seed x 1,103,515,245 + 12,345; returns the new
// seed's upper halfword's low 15 bits.
uint32_t Rand();

// RandomRange (sub_8211F118): low + (high - low) x rand() x the float at
// 0x82002BD4, with the original's roundings (the difference and the product
// to single, then a fused multiply-add rounded to single). `drawn` gets
// rand()'s result (the original leaves it in r3).
float RandomRange(double low, double high, uint32_t* drawn = nullptr);

}  // namespace race_overlays

namespace race_overlays {

// --- The marker above opponents ---
//
// Its sprite is at +128: +176 the position, +208 to +216 the colors, +220
// the alpha as an integer, +224 shown, +228 the size, +232 the alpha, +236 a
// counter (the table's +0 when shown, counted up by the update), +240 the
// texture index. The marker's +120 is its parameter table, +256 the view
// mode, +272 the camera position, +288 1 for the camera-facing quad.

// Marker::Set (sub_8212CCE0): places the marker at `position`; `distance`
// 0.0 makes it the camera-facing quad (size from the table's +4), else the
// screen rectangle sized by the distance (clamped); `kind` 0-3 picks the
// texture (others 0); when not shown yet, shows it with the table's alpha
// (+8) and life (+0), colors 255. Returns 1.
uint32_t MarkerSet(uint32_t marker, uint32_t position, double distance,
                   uint32_t mode, uint32_t kind);

// Marker::Update (sub_8212CBE0, its slot 4): when shown, the age counts up
// (back to 0 when it would turn negative).
void MarkerUpdate(uint32_t marker);

}  // namespace race_overlays

namespace race_overlays {

// --- The trails ---
//
// A trail (64,160 bytes): its points (128 bytes each) from +128, +104 the
// capacity, +112 the parameter table, +64,128 the oldest point's index,
// +64,136 the count.

// Trail::Update (sub_821292E8, its slot 4; once a tick): drops the oldest
// point when its age (+60) is 0 or below (clearing its +112 and +48, and
// setting the next one's +112 to 1), then for each point from the oldest:
// the age counts down to 0; +48 = 1 once the table's +0 minus the age is
// above 1; the width (+56) fades from +124 by age over the table's +12
// ticks (age / the table's +12 x +124), clamped to 0 and +124; +44 the
// width as an integer. False, with nothing done, for a capacity of 0 or -1
// (where the original's division would trap); the original runs there.
bool TrailUpdate(uint32_t trail);

}  // namespace race_overlays

namespace race_overlays {

// --- The car-model sprites' kinds and textures ---

// CarOverlays::ModelSpriteKind (sub_82123188): the car-model sprites' kind
// for a racer id: 6 for 382, 392-394 and 397; 4 for 391; 1 for 357, 395,
// 396 and 399; 5 for 398; else 0. (The original first reads the view in
// the overlays' slot, sub_82126550, and ignores it: a load, left out.)
uint32_t ModelSpriteKind(int32_t racer);

// ModelSprite::Entry (sub_8211F300): word `index` (0-8; 0 above 8) of the
// kind's table: kind 1 0x82616CC4, 2 0x82616CE8, 3-5 0x82616D0C, 6
// 0x82616D30, 7 0x82616D54, 8 0x82616D78, others 0x826C5CF0. Covers its
// jump table's first case, sub_8211F3B4 (word 0), and kind 1's
// sub_8211F334 (never run in play).
uint32_t ModelSpriteEntry(uint32_t kind, uint32_t index);

}  // namespace race_overlays

namespace race_overlays {

// --- The emitters ---


// Trail::AddPoint (sub_82129598): when the count (+64,136) is below the
// capacity (+104, signed), `state` isn't 0 and `position` is away from the
// last position (+64,144: the length of their difference, worked out as the
// original's vector code does, isn't 0.0), a 128-byte point at the tail
// (+64,132; the points from +128): +0 the position, +16 the last position,
// +64 their difference; +52 the width; +112 the state (2 becomes 1 for a
// trail's first point); +124 and +56 the table's +8 plus speed times the
// float at 0x82001FBC, capped by the float at 0x82000C44; +44 that as an
// integer; +48 `value`; +60 the table's life (+0); +120 = 0; colors 255;
// +96 and +80 the position plus and minus `direction` crossed with the
// difference, scaled to the width over its length and by the float at
// 0x82001BE4. The tail moves on (modulo the capacity) and the count goes
// up. `direction` is the vector passed in r5 and r6 (words 0-1 and 2-3; the
// original also stores them in its caller's parameter area, which no caller
// reads). `*result` gets 1 for a point added, else 0. False, with nothing
// done, for a capacity of 0 or -1 (where the original's division can trap);
// the original runs there.
bool TrailAddPoint(uint32_t trail, uint32_t position, double speed, double width,
                   const uint32_t direction[4], uint32_t state, uint32_t value,
                   uint32_t* result);

}  // namespace race_overlays

namespace race_overlays {

// ParticlesB::Emit (sub_8212B4A8): when the count (+2,776) is below the
// capacity (+104, signed), a new 176-byte entry at the head (+2,772; the
// entries from +128): +48 the position, +64 the effect's position (+2,784),
// their difference with w the game's 1.0 to the effect's +2,800, +108 life
// and +100 size from the table (+112's +0, +4), +104 and +112 the table's
// +8 times `a` times the float at 0x82008540, +92 that as an integer, +80
// to +88 = 200, +96 and +116 = 1; then each of its +116 particles (48
// bytes from +128): placed around the position at a random angle (cos and
// sin of RandomRange(0x820029C4, 0x82002240)) and distance
// (RandomRange(0x82006908, 0x82002208)) times the float at 0x82001BE4,
// less the effect's +2,800 (a vector subtraction, flush-to-zero on), +16
// the effect's +2,800, +32 rand() % 3, +36 rand() % 4. The head moves on
// (modulo the capacity) and the count goes up. `*result` gets 1, or 0 when
// full. `*sine` gets the last particle's sine, unrounded (the original
// leaves it in f1; untouched when no particle is made). (The original's f2
// and f3 aren't read.) False, with nothing done,
// for a capacity of 0 or -1 (where the original's division can trap); the
// original runs there.
bool ParticlesBEmit(uint32_t effect, uint32_t position, double a,
                    uint32_t* result, double* sine);

}  // namespace race_overlays

namespace race_overlays {

// --- The scene model's points ---
//
// A scene model (a view's +8): +5048 an object whose +24 holds the first
// four points (16 bytes each from +6976), +5052 and +5064 words that must
// be set, +5060 the model's parts (points 4-21: 4-7 from +34,256, 8-13 from
// +23,120, 14-21 from +24,640, 240 bytes apart, each with a word that must
// be set 140 bytes before it).

// ModelParts::HasPoint (sub_820DF2A0): for points 4-21, 1 when the point's
// word is set, else 0; others return `parts` itself (the original leaves
// r3 alone).
uint32_t ModelPartsHasPoint(uint32_t parts, int32_t index);

// Model::HasPoint (sub_820D9DB0): 0 unless the model's +5048, +5052, +5060
// and +5064 are all set; then 1 for points below 4, else
// ModelPartsHasPoint on +5060.
uint32_t ModelHasPoint(uint32_t model, int32_t index);

// OverlayView::HasPoint (sub_82126A78): ModelHasPoint on the view's model.
uint32_t OverlayViewHasPoint(uint32_t view, int32_t index);

// Delta time (docs/archived_docs/delta-time.md, "Delta time fixes"): the car overlays'
// model point `index` (4 to 7, the lamps) in world space as of now, placed
// as CarOverlays::UpdateParticlesB places its emitter (its body matrix, the
// axle shift), in `out`; `frame` is scratch guest stack (176 bytes, as
// UpdateParticlesB's frame + 80 to + 176 is used). False without the view,
// its model or the point.
bool LampPointNow(uint32_t overlays, int32_t index, uint32_t frame, float out[3]);

}  // namespace race_overlays

namespace race_overlays {

// ModelParts::PointPosition (sub_820E0910): for points 4-21, the point's 16
// bytes to `out` (two doublewords, as the original's ld and std); nothing
// for others. Returns `out` (the original leaves r3 alone).
uint32_t ModelPartsPointPosition(uint32_t out, uint32_t parts, int32_t index);

// Model::PointPosition (sub_820DA988): when the model's four words are set
// (as ModelHasPoint), points below 4 from the table at the +5048 object's
// +24 plus 6,976 (16 bytes each), others ModelPartsPointPosition on +5060;
// else the game's 0.0 (0x82000A34) to the four words of `out`. Returns
// `out`.
uint32_t ModelPointPosition(uint32_t out, uint32_t model, int32_t index);

// OverlayView::PointPosition (sub_82127140): ModelPointPosition on the
// view's model. Returns `out`.
uint32_t OverlayViewPointPosition(uint32_t out, uint32_t view, int32_t index);

}  // namespace race_overlays

namespace race_overlays {

// --- The sparks ---
//
// A sparks emitter: its sparks (144 bytes each) from +128, +104 the
// capacity, +28,928 a streak counter, +28,932 the head, +28,940 the count,
// +28,944 the spread, +28,960 the position, +28,976 streaking, +28,992 and
// +29,008 the last two positions, +29,024 50 random vectors.

// Sparks::UpdateStreak (sub_8212E660): the spread (+28,944) from `speed`
// times the float at 0x820029E4, clamped to the floats at 0x82001FBC and
// 0x82002C50; `position` (the vector passed in r4 and r5: words 0-1 and
// 2-3) to +28,960; `streaking` to +28,976; the counter counts up. When
// streaking, the last positions move on (the newer to +28,992, `position`
// to +29,008), the counter goes back to 0, and the 50 vectors get x, y and
// z from RandomRange(-spread, spread) times the spread factor (1.0, or the
// float at 0x820035B0 for `mode` 1); else they're (0, 0, 0, 1). Once the
// counter is above 2, +29,008 is copied to +28,992 (before the reset).
// Then each of the count's sparks from the head: state 2 adds its +32
// vector to +64 (vaddfp, flush-to-zero on); state 1 while streaking: 2 when
// the length of +48 - +64 (as the original's vector code works it out)
// passes +136, else +64 = `position`; 2 again when rand() % 10 is 0; +112
// = +64 - +48; state 1 when not streaking: as state 2. The original also
// stores `position` in its caller's parameter area, which its caller
// doesn't read. `*drawn` gets the last rand() result and `*value` the last
// RandomRange value (the original leaves them in r3 and f1; untouched when
// none is drawn).
void SparksUpdateStreak(uint32_t sparks, double speed,
                        const uint32_t position[4], uint32_t streaking, uint32_t mode,
                        uint32_t* drawn, double* value);

}  // namespace race_overlays

namespace race_overlays {

// Sparks::Emit (sub_8212D818): when the count (+28,940) is below the
// capacity (+104, signed), a new spark (144 bytes) at the head (+28,936):
// +100 size drawn between the table's +4 (the table at +112) times the
// float at 0x82001BE4 and +4; +104 the table's +8; +108 life (the table's
// +0); +96 = 1, +132 = 0; +136 a limit drawn between the floats at
// 0x820021E8 and 0x820021E4; +128 a state (rand() % 5, 1 above 1; 2 for a
// positive `strength`); colors by rand() % 5 (200 or 255 with +92 the size
// as an integer); then its position (+48) and +64 from `position`, moved
// toward the sparks' position less `vector` (the vector passed in r6 and
// r7) and by a random angle and radius when `strength` is positive, or
// spread by random amounts in state 0; +112 = +48 - +64; and its velocity
// (+32) drawn by the state, toward the side of `vector` against
// `position`. The head moves on (modulo the capacity) and the count goes
// up. `*result` gets 1, or 0 when full; `*last` gets the last value the
// original leaves in f1 (a RandomRange value or a sine; untouched when
// full). False, with nothing done, for a capacity of 0 or -1 (where the
// original's division can trap); the original runs there.
bool SparksEmit(uint32_t sparks, uint32_t position, double strength,
                const uint32_t vector[4], uint32_t* result, double* last);

}  // namespace race_overlays

namespace race_overlays {

// --- The tire smoke ---
//
// A smoke emitter: its puffs (720 bytes each) from +128, +104 the capacity,
// +112 the parameter table, +32,532 the head, +32,536 the count, +32,544
// the velocity, +32,560 and +32,576 a region's two points (Smoke::SetRegion).

// Smoke::Emit (sub_8212A350): when the count is below the capacity
// (signed), a new puff at the head: +112 `size`, +96 `value`, +104 and +120
// the table's +8, +108 life (the table's +0), +100 and +124 the frame's +84
// times the float at 0x820021E8 plus a draw up to the float at 0x82002C4C,
// +116 `speed` times the float at 0x820029E4 plus a draw from 1.0 to the
// float at 0x820029D4; +48 the frame's +64, +64 the smoke's velocity
// (+32,544); colors 255, +92 the alpha as an integer; a drift (the region's
// span when `region` is set, else +48 - +64, times a draw, plus random
// offsets; vaddfp with flush-to-zero on); +128 the particle count (`speed`
// times the float at 0x820029EC as an integer, clamped to 2-10); then each
// particle (48 bytes from +240): placed around +48 at a random angle and
// radius (or along +64 - +48 by its index while the puff's life is within 2
// of the previous puff's; from the sixth on, at +48 itself, the count cut to
// 5), the drift, rand() % 3, rand() % 4 and 1. The head moves on (modulo the
// capacity) and the count goes up. `*result` gets 1, or 0 when full;
// `*last` the last sine (the original leaves it in f1; untouched when
// full). False, with nothing done, for a capacity of 0 or -1 (where the
// original's division can trap); the original runs there.
bool SmokeEmit(uint32_t smoke, double size, double speed, uint32_t frame,
               uint32_t region, uint32_t value, uint32_t* result, double* last);

// CarOverlays::EmitSmoke (sub_82123240): adds `rate` (unless it's 0.0) to
// the wheel's accumulator (the overlays' +528 + 48 x wheel); once that
// reaches 1.0, emits its whole part on the wheel's smoke (+164 + 4 x wheel;
// SmokeEmit with `region` 1 for wheels 4 and above) and keeps the rest.
// Returns 0 (the original's r3). `*last` gets what the original leaves in
// f1 (untouched when nothing is emitted). False, with nothing done, when the
// smoke's capacity is 0 or -1 or the accumulator is the smoke's capacity
// word (where Smoke::Emit would decline after the accumulator changed);
// the original runs there.
bool EmitSmoke(uint32_t overlays, double rate, double speed, uint32_t frame,
               uint32_t wheel, uint32_t value, double* last);

}  // namespace race_overlays

namespace race_overlays {

// --- Set-up: constructors, clears and bindings ---
//
// Called while a race's overlays are made (their allocations stay
// recompiled); none of these allocates.

// Overlay::Overlay (sub_82126498): the base class's vtable (0x820085D8) to
// +0.
void OverlayConstruct(uint32_t overlay);

// CarOverlays::ClearViews (sub_82126530): the 25 view slots (+4 to +100)
// to 0.
void ClearViews(uint32_t overlays);

// ViewDesc::Clear (sub_82126860): +0 and +4 to 0.
void ViewDescClear(uint32_t desc);

// OverlayView::OverlayView (sub_82126870): the vtable (0x82010B5C) to +0,
// +4 and +8 to 0.
void OverlayViewConstruct(uint32_t view);

// OverlayView::Set (sub_82126890): the description's three words (the
// vehicle, its scene model, the viewport) to +4, +8 and +12.
void OverlayViewSet(uint32_t view, uint32_t desc);

// CarOverlays::BindViewport (sub_821264C0): `out` +0 = [[0x826C2CE8] + 4 x
// entry.0] + 80 x entry.1, +4 = the camera pass 0x826BAC00 + 592 x
// entry.2, +8 and +12 the two words at 0x820085A0 + 8 x `second` (`entry`
// the 12-byte entry `index` at 0x82008558).
void BindViewport(uint32_t out, uint32_t index, uint32_t second);

// Overlays::SetRenderTargets (sub_82128190): the render queue and the
// command list to 0x826C5D5C and 0x826C5D60.
void SetRenderTargets(uint32_t queue, uint32_t list);

// Particle::Particle (sub_8212B3D0): the game's 1.0 (0x82000A30, its bits)
// to +12 and +28.
void ParticleConstruct(uint32_t particle);

// RaceOverlays::Clear (sub_8215DE80): the list's 25 pointers to 0.
void RaceOverlaysClear(uint32_t list);

// RaceOverlays::ShareTextures (sub_8215E000): entries 1-24 that are set get
// overlay 0's texture table (SetTextures104 with [list[0] + 104]). Returns
// what the original leaves in r3 (entry 24).
uint32_t ShareTextures(uint32_t list);
// RaceOverlays::SlotOf (sub_8215E048): an overlay's index (0-24) to its
// view slot: the index itself (the jump table's cases, sub_8215E078 the
// first), 0 for anything above 24.
uint32_t SlotOf(uint32_t index);

}  // namespace race_overlays

namespace race_overlays {

// --- Resets ---
//
// The children's slot 3 (reached through their vtables) and the entries
// and sprites they clear. "0.0" and "1.0" are the game's words at
// 0x82000A34 and 0x82000A30, copied with their bits (the original's
// lfs/stfs); a "unit vector" is (0.0, 0.0, 0.0, 1.0). The identity rows the
// original stores with stvx go to the 16-byte-aligned address below, as
// stvx does.

// LightSprite::Reset (sub_8211E9F0): +272 a unit vector, the sprite at +144
// cleared.
void LightSpriteReset(uint32_t sprite);
// ModelSprite::Reset (sub_8211F430): the sprite at +224 cleared, +368 and
// +384 unit vectors, +404 and +408 -1, ten unit vectors from +416.
void ModelSpriteReset(uint32_t sprite);
// Sprite::ResetStyle2 (sub_82123A00): the identity matrix at +0 (stvx),
// +64 and +68 0, +72 2, 1.0 at +92 and +108.
void SpriteResetStyle2(uint32_t sprite);
// Trail::Reset (sub_82129498): head, tail and count (+64,128 to +64,136) 0,
// the last position (+64,144) a unit vector, then each of the +104 points
// (128 bytes from +128) cleared, the count read again each time.
void TrailReset(uint32_t trail);
// SmokeEmitter::Reset (sub_8212A218): the emitter's vectors cleared, the
// identity matrix at +144 (stvx), +92 1, +128 10, +112 and +224 the float
// at 0x82002A90, its ten 48-byte particles from +240 cleared.
void SmokeEmitterReset(uint32_t emitter);
// SmokeEmitter::SmokeEmitter (sub_8212B230): 1.0 in the w of its vectors
// and of its ten particles from +240.
void SmokeEmitterConstruct(uint32_t emitter);
// ParticlesB::ResetEntry (sub_8212B3E8): a 176-byte entry's vectors unit
// vectors, +92 and +116 1, the rest 0.
void ParticlesBResetEntry(uint32_t entry);
// Marker::Reset (sub_8212CC38): the camera position (+272) a unit vector,
// +288 1, the sprite at +128 cleared.
void MarkerReset(uint32_t marker);
// Sparks::Reset (sub_8212D6E0): the counters (+28,928 to +28,940, +28,976)
// 0, its vectors unit vectors, the 50 vectors at +29,024, then each of the
// +104 entries (144 bytes from +128) cleared, the count read again each
// time.
void SparksReset(uint32_t sparks);

}  // namespace race_overlays

namespace race_overlays {

// --- The children's updates ---

// Smoke::InRegion (sub_8212A868): 1 when (point - a) . (a - b) < 0.0 and
// (point - b) . (b - a) < 0.0 (the region's points a at +32,592 and b at
// +32,608; differences by fsubs, dot products of x, y and z by vmsum3fp128
// with flush-to-zero on), else 0. Writes nothing to guest memory (the
// original's temporaries are below the stack pointer).
uint32_t SmokeInRegion(uint32_t smoke, uint32_t point);

// Sparks::Update (sub_8212DDC8): for each of the count (+28,940) entries
// from the head (+28,932; 144 bytes from +128, the index moving on modulo
// the capacity +104): its life (+108) counts down to 0; at 0, +96 = 0 and
// the head moves on and the count goes down (in memory; the loop runs the
// count it started with); +104 = the table's +8, times 1/the table's +12
// times life while life is below +12 (unsigned), clamped to 0.0 and the
// table's +8; +92 = that as an integer; +112 = +48 - +64 (x, y, z); +48 +=
// +32. False, with nothing done, when the original could trap or reach
// outside its entries (a capacity of 0 or -1, a head below 0 or INT_MAX,
// entries past the end of guest memory); the original runs there.
bool SparksUpdate(uint32_t sparks);

// Smoke::Update (sub_8212AA78): the oldest emitter (the head, +32,528; 720
// bytes from +128), when its life (+108) is out, reset (SmokeEmitterReset)
// and dropped (the head moves on modulo the capacity +104 and the count
// +32,536 goes down, both read again after the reset). Then for each of the
// count emitters from the head: its life counts down to 0; +96 = 1 once the
// table's (+112) +0 less life is above 1 (unsigned); +100 = +124 + +116 x
// +124 x (table +0 - life) / table +0; +104 = +120 times 1/the table's +12
// times life while life is below +12 (unsigned), clamped to 0.0 and +120;
// +92 = that as an integer; its +128 particles (48 bytes from +240) move by
// their velocity (+16) and get +40 = 1, or 0 when the region is on (+32,624
// = 1) and Smoke::InRegion says they're inside it. `r3` is left as the
// original leaves it (the last InRegion result, when it ran). False, with
// nothing done, when the original could trap or reach outside its emitters
// (EntriesInRange's cases); the original runs there.
bool SmokeUpdate(uint32_t smoke, uint32_t* r3);

// ParticlesB::Update (sub_8212B748): the oldest entry (+2,768; 176 bytes
// from +128), when its life (+108) is out, reset (ParticlesBResetEntry) and
// dropped (the head moves on modulo the capacity +104 and the count +2,776
// goes down, both read again after the reset). Then for each of the count
// entries from the head: life counts down to 0; +100 = the table's (+112)
// +4 + (table +0 - life) / (2 x table +0); +104 = +112 times life / the
// table's +12 while life is below it (unsigned), clamped to 0.0 and +112;
// +92 = that as an integer; each of its +116 particles (48 bytes from +128)
// gets the velocity (+16) the effect's +2,800 times (the table's +4 x its
// length + the float at 0x82002A3C, at most the one at 0x82002A34; w 1.0)
// and moves by it. False, with nothing done, when the original could trap
// or reach outside its entries (EntriesInRange's cases); the original runs
// there.
bool ParticlesBUpdate(uint32_t effect);


}  // namespace race_overlays

namespace race_overlays {

// --- The children's constructors, and the resets made of their entries' ---
//
// The constructors run Overlay::Overlay, store their vtable and put the
// game's 1.0 (its word) in the w of their vectors; they return the object.

// LightSprite::LightSprite (sub_8211F060): vtable 0x82008444; 1.0 at +156
// to +220 (every 16 bytes) and +284.
void LightSpriteConstruct(uint32_t sprite);
// ModelSprite::ModelSprite (sub_82122880): vtable 0x820084E8; 1.0 at +236
// to +300, +380, +396 and +428 to +572.
void ModelSpriteConstruct(uint32_t sprite);
// Trail::Trail (sub_8212A140): vtable 0x820086C0; 1.0 at +12, +28, +76, +92
// and +108 of each of the 500 points (128 bytes from +128) and at +64,156.
void TrailConstruct(uint32_t trail);
// Smoke::Smoke (sub_8212B2E8): +116 0, vtable 0x820086F4, the 45 emitters
// from +128 constructed (SmokeEmitterConstruct), 1.0 at +32,556 to +32,620.
void SmokeConstruct(uint32_t smoke);
// Marker::Marker (sub_8212D620): vtable 0x82008784; 1.0 at +140 to +204 and
// +284.
void MarkerConstruct(uint32_t marker);
// Sparks::Sparks (sub_8212E9A0): vtable 0x820087BC; 1.0 at +12 to +76 and
// +124 of each of the 200 entries (144 bytes from +128), at +28,972,
// +29,004, +29,020 and +29,036 to +29,820.
void SparksConstruct(uint32_t sparks);
// ParticlesB::ParticlesB (sub_8212BFE8): Overlay::Overlay, vtable
// 0x82008720; 1.0 at +12 to +76 (every 16 bytes) of each of the 15 entries
// (176 bytes from +128) and each entry's 48-byte particle (+128) constructed
// (Particle::Particle through the array helper, c_runtime::VectorConstruct),
// then 1.0 at +2,796 and +2,812.
void ParticlesBConstruct(uint32_t particles);

// --- The two children's destructors with particle arrays ---
//
// The plain destructors put their vtable back, destroy each particle array
// through the array helper (c_runtime::VectorDestruct with the empty
// destructor, 0x82106540: nothing is called) and put the base vtable back
// (Overlay::Overlay); they return the object. The deleting ones (slot 0)
// then free the object (operator delete) when bit 0 of `flags` is set; they
// return false, with nothing done, when that block isn't one the allocation
// layer gave (free's error path, the original's). Their adapters call them
// only while the game's heap is the layer's (hooks::NativeHeapActive).

// Smoke::~Smoke (sub_8212B288): vtable 0x820086F4, the ten 48-byte
// particles at +240 of each of the 45 emitters (720 bytes from +128),
// last emitter first.
void SmokeDestruct(uint32_t smoke);
// Smoke's deleting destructor (sub_8212B358).
bool SmokeDeletingDestructor(uint32_t smoke, uint32_t flags);
// ParticlesB::~ParticlesB (sub_8212BF88): vtable 0x82008720, the particle
// at +128 of each of the 15 entries, last first.
void ParticlesBDestruct(uint32_t particles);
// ParticlesB's deleting destructor (sub_8212C070).
bool ParticlesBDeletingDestructor(uint32_t particles, uint32_t flags);

// Smoke::Reset (sub_8212A9E0): +32,528 to +32,536 0, +32,544, +32,560 and
// +32,576 unit vectors, then each of the +104 emitters (720 bytes from
// +128) reset (SmokeEmitterReset), the count read again each time.
void SmokeReset(uint32_t smoke);
// ParticlesB::Reset (sub_8212BA98): +2,768 to +2,776 0, +2,784 and +2,800
// unit vectors, then each of the +104 entries (176 bytes from +128) reset
// (ParticlesBResetEntry), the count read again each time.
void ParticlesBReset(uint32_t particles);

// --- The view's body and wheels, through the vehicle accessors ---
//
// These call the vehicle accessors' plain C++ (src/vehicle_accessors/)
// directly.

// OverlayView::BodyMatrix (sub_821268B0): RigidBody::Matrix of the
// vehicle's +336, the body's 64-byte matrix.
uint32_t BodyMatrix(uint32_t view);
// OverlayView::WheelContact (sub_821268C8): Vehicle::WheelContact + 16 (the
// contact point, probably).
uint32_t WheelContact(uint32_t view, uint32_t wheel);
// OverlayView::WheelSurfaceMarks (sub_821269B0): the contact record's
// halfword +80, sign-extended and compared unsigned: 0 for 1, 2 and 8, else
// 1.
uint32_t WheelSurfaceMarks(uint32_t view, uint32_t wheel);
// OverlayView::WheelSlip (sub_82126A70): Vehicle::WheelSlip of the view's
// vehicle (which the original tail-calls).
float WheelSlip(uint32_t view, uint32_t wheel, double threshold);
// OverlayView::BodyPosition (sub_82126F80): out = the 16 bytes at
// RigidBody::Position (bits as they are); returns out.
uint32_t BodyPosition(uint32_t out, uint32_t view);
// OverlayView::ModelPoint (sub_82126ED0): out = the view's vehicle's +344
// box's corner `index` (its vtable slot 12, BoxShape::Corner, sub_820B9ED0:
// box + 176 + 16 x index) x, y, z (bits as they are) with w = the game's
// 1.0; all four the game's 0.0 without the box. `sp` and `r13` the call's,
// for the slot called through the dispatch table when the box isn't a host
// box (from the original's 112-byte frame); `f1` in and out as the
// original's register (passed to that call and set from it; else
// unchanged). Returns out. A hand port of the lifted original (2026-11-29).
uint32_t ModelPoint(uint32_t sp, uint64_t r13, uint32_t out, uint32_t view, uint64_t index,
                    double* f1);
// CarOverlays::Reset (sub_82123880, the overlays' slot 3): each child's slot 3
// (its reset) through its vtable, from the original's 112-byte frame below
// `sp`, in the original's order (trails and smokes, light sprites and
// particle effects B, sparks, car-model sprites, the marker, particle
// effects C); then the four 12-byte wheel counters at +432 and the 60 words
// at +480 cleared, +788 = 6, +768 to +776 = the game's 0.0, +780 = its 1.0.
// Returns the last call's r3, its f1 in `f1`. A hand port of the lifted
// original (2026-11-29).
uint64_t CarOverlaysReset(uint32_t sp, uint64_t r13, uint32_t overlays, double* f1);
// CarOverlays::Record (sub_82122958, the overlays' slot 5): when the view in
// +128's slot has a vehicle and a model, each child's slot 7 (+28, its
// recording) through its vtable with r4 the camera pass, from the original's
// 128-byte frame below `sp`, in the original's order, with its return
// addresses and r31 (the recorder's pairing key); then +788 = +784. r5 to
// r10 as the original was called with them (passed on; r10 as the sparks'
// loop leaves it). Returns the last call's r3 (else the view), its f1 in
// `f1` (in: the caller's). A hand port of the lifted original (2026-11-30).
uint64_t CarOverlaysRecord(uint32_t sp, uint64_t r13, uint32_t overlays,
                           const uint64_t (&r5_to_r10)[6], double* f1);
// ModelSprite::Record (sub_821225D8, slot 7): r4 = the camera pass (stored
// at +400); nothing more when the sprite (+224) is behind the pass's camera
// (its record at 0x826BAC00 + 592 * pass); else, unless the sprite's first
// axis is 0 long, its axes (+0, +16) made to face the camera, sized by
// +100; then a draw by its kind (+112, 1 to 8: sub_82121D78, sub_82120008,
// sub_82120868, sub_82120BB8, sub_82121280; none seen in play) through the
// dispatch table from the original's 128-byte frame below `r1`. The
// lifted code's registers, stack writes, float modes and operations, with
// the sprite, the camera and the frame reached once (guest::PlainRange).
// Returns r3 (the last draw's, else the sprite), its f1 in `f1` (in: the
// caller's). A hand port of the lifted original (2026-11-30).
uint64_t ModelSpriteRecord(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r6,
                           uint64_t r7, uint64_t r8, double* f1);
// ParticlesB::Record (sub_8212BB20, slot 7): r4 = the camera pass. In a
// 68,416-byte frame below `r1`, a sprite list at +176 (SpriteList::Reset,
// sub_821298C0; its texture the holder's (+108) first, +68 = 1); from the
// oldest entry (+2,768) for the count (+2,776), each entry's axes (+0, +16)
// made to face the pass's camera and sized by +100 (unless the first is 0
// long), and each of its particles (+116) a quad in the list (corners,
// the entry's color +80, the particle's +32 and +36), at most 500; then the
// list's count, Overlay::LayerFor (sub_82126630) and SpriteList::Draw
// (sub_821292B0). The lifted code's registers, stack writes, float modes
// and operations, with the effect and the frame reached once
// (guest::PlainRange). Returns the draw's r3, its f1 in `f1` (in: the
// caller's). A hand port of the lifted original (2026-11-30).
uint64_t ParticlesBRecord(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r6,
                          uint64_t r7, uint64_t r8, double* f1);
// OverlayView::BodyMatrixCopy (sub_82126FF0): 1.0 stored in out's rows' w,
// then out = the body's 64-byte matrix (which covers them again: the copy
// is the matrix as it is, bits too); returns out.
uint32_t BodyMatrixCopy(uint32_t out, uint32_t view);

// CarOverlays::IsBehindCamera (sub_82124630): with the camera pass at
// overlays +800 (its eye at +400) and the body matrix of the view in slot
// +128: 0 when the dot product (vmsum3fp128, flush-to-zero on) of point -
// eye and point - the matrix's fourth row (the car's position) is below the
// game's 0.0, else 1 (NaNs too).
uint32_t IsBehindCamera(uint32_t overlays, uint32_t point);

// --- The racers' save flags and stages (the marker's and car-model sprites'
// inputs) ---
//
// The save flags are halfwords of player 0's save data (SaveData::Of(0)),
// 12 bytes a racer id: 1 when nonzero, 0 for ids above 399 (unsigned).

// sub_82126BB0: the halfword at +0x199FA.
uint32_t SaveFlag199FA(uint32_t id);
// sub_82126C08: the halfword at +0x199F8.
uint32_t SaveFlag199F8(uint32_t id);
// sub_82126C58: the halfword at +0x199FC.
uint32_t SaveFlag199FC(uint32_t id);
// sub_82126CB0: SaveFlag199F8 or SaveFlag199FC.
uint32_t SaveFlag199F8Or199FC(uint32_t id);
// sub_82126B50: 0 for ids above 399; else Stages::HasRacer(race data +
// 0x59620, Racers::IndexOf(race data + 48, id), the current stage).
uint32_t RacerInCurrentStage(uint32_t id);

// CarOverlays::UpdateTrails (sub_82124EE0): nothing when DebugSwitchOff
// isn't 0; else for each wheel 0-3 and its trail (+148 + 4i), with the
// parameter table at +144 and the view in slot +128: the wheel's counter
// (+432 + 12i) set to 0 when the wheel is off the ground, on a surface that
// leaves no marks, or doesn't slip (WheelSlip with the table's +152 is
// 0.0); else a point is due when the table's +156 <= the counter <= its
// +160 (unsigned), and the counter goes up, capped at twice +160. The
// point, at `scratch` (16 bytes of guest memory: the adapter passes the
// original's own stack slot), is the wheel's contact position plus the
// vector at 0x826C5D40 (fadds; w 1.0), plus the vector at 0x82616F40 (vaddfp,
// flush-to-zero on). A due point goes to Trail::AddPoint (direction (0, 1,
// 0, 0), the speed in km/h, width AxleValue3384 times the float at
// 0x820021E8, state 2 when the wheel's +440 + 12i was set else 1, value 1,
// or 0 in view modes 1 and 2 (+784) until a point is due on wheel 2 or 3);
// +440 + 12i = whether one was added; then Trail::SetLastPosition (the
// point). False, with nothing done, when a trail's capacity is 0 or -1
// (Trail::AddPoint would decline); the original runs there.
bool UpdateTrails(uint32_t overlays, uint32_t scratch);

// OverlayView::NoSaveFlags (sub_82127198): 1 when the id is 399 or below
// (unsigned) and neither SaveFlag199FA nor SaveFlag199F8Or199FC is set,
// else 0 (r3, a view, isn't read). Only MarkerKind and FlagsKind call it.
uint32_t NoSaveFlags(uint32_t id);
// CarOverlays::FlagsKind (sub_82122DB8): with the view in slot +128 (not
// read further): 0 when NoSaveFlags(id); else 1 unless SaveFlag199FA is
// set for `a`, `b` (and `c`, `d` up to the first that's -1), 2 when all
// are. Only MarkerKind calls it (with c and d -1).
uint32_t FlagsKind(uint32_t overlays, uint32_t id, int32_t a, int32_t b,
                   int32_t c, int32_t d);
// CarOverlays::MarkerKind (sub_82122EA8): `fallback` for ids (signed)
// outside 67-68, 107-109, 111-114, 248-250, 304-306, 374-375, 383-385 and
// 393-395; for 67-68 and 374-375, FlagsKind with the range; for the others
// 0 when NoSaveFlags(id), else 2 when SaveFlag199FA is set for each id of
// the range, else 1.
uint32_t MarkerKind(uint32_t overlays, int32_t id, uint32_t fallback);

}  // namespace race_overlays

namespace race_overlays {

// --- The car overlays' effect updates (CarOverlays::UpdateEffects' calls) ---
//
// Each places a child overlay at a model point in world space (WorldPoint in
// the .cpp: the body matrix (BodyMatrixCopy) at `frame` + 112, the point
// (OverlayView::PointPosition) at `frame` + 96, copied to `frame` + 80 and
// transformed there by Vec4::Transform's plain C++). `frame` is the
// original's stack frame (its r1 after the stwu: 16 bytes of guest memory at
// +80, +96 and 64 at +112, and +92 written first with the game's 1.0); the
// adapters pass the original's own. The view is the one in slot +128.

// sub_82126A90: the vehicle's float +2508. Only UpdateLightSprites calls it
// (into f1, which LightSprite::Show doesn't read); never ran in play.
float VehicleFloat2508(uint32_t view);
// LightSprite::Show (sub_8211EAA0): the sprite at +144 shown at `position`
// (its +48), +96 = 1, +100 and +104 = the table's (+140) +4 and +8 (bits as
// they are), +108 = its +0, +112 = 0, +116 = rand() % 4, colors 255 at +80
// to +88, +92 = +104 as an integer (fctiwz). Never ran in play (the
// vehicle's +2504 stayed 0).
void LightSpriteShow(uint32_t sprite, uint32_t position);
// CarOverlays::UpdateLightSprites (sub_821251C0): nothing more when
// DebugSwitchOff isn't 0; else for model points 4-7 that exist and the
// light sprites (+200 + 4i): the point with x less the float at 0x82001FBC,
// in world space; LightSprite::Show there when the vehicle's byte +2504 is
// set; LightSprite::SetPosition. Then +720 = the vehicle's word +2252 (read
// first).
void UpdateLightSprites(uint32_t overlays, uint32_t frame);
// CarOverlays::UpdateParticlesB (sub_821252D0): as UpdateLightSprites
// (DebugSwitchOff, points 4-7, x less the float at 0x82001FBC) for particle
// effect B's emitters (+360 + 4i): ParticlesB::Emit with the vehicle's
// +6256 (the original also reads the speed and +6252, into registers Emit
// doesn't read), then ParticlesB::SetPosition. False, with nothing done,
// when an emitter's capacity is 0 or -1 (ParticlesB::Emit would decline);
// the original runs there.
bool UpdateParticlesB(uint32_t overlays, uint32_t frame);
// CarOverlays::UpdateParticlesC (sub_82125798): for model points 14-17 that
// exist and particle effect C's emitters (+380 + 4i): the point in world
// space (x as it is), ParticlesC::Emit there when
// CarOverlays::IsBehindCamera returns 0, then ParticlesC::SetPosition with the speed in km/h. No DebugSwitchOff check.
void UpdateParticlesC(uint32_t overlays, uint32_t frame);


// Smoke::SetFrame (sub_8212B1B0): for each of the smoke's +104 emitters (720
// bytes from +128; the count read again each time): +208 to +220 the frame's
// +64 to +76, +144 the frame's 64 bytes (memcpy, c_runtime::Memcpy), +224
// its +80 (bits as they are). False, with nothing done, where a copy
// wouldn't be the library's plain one (into the physical views, or sharing
// memory with the frame) or there are more than 65,536 emitters; the
// original runs there. Only UpdateSmoke calls it.
bool SmokeSetFrame(uint32_t smoke, uint32_t frame);
// sub_82126A00: 1 when the wheel's contact surface (Vehicle::WheelContact's
// halfword +80, sign-extended) is 8, else 0.
uint32_t WheelOnSurface8(uint32_t view, uint32_t wheel);
// sub_82126A38: 1 when the surface is 1 or 2, else 0.
uint32_t WheelOnSurface1Or2(uint32_t view, uint32_t wheel);
// CarOverlays::UpdateSmoke (sub_82125B60): the car's axes (half the
// difference of wheels 2 and 3's contacts, plus wheel 3's, at `frame` + 80;
// of 0 and 1, plus 1's, at +96; the additions vaddfp with flush-to-zero on),
// then, unless DebugSwitchOff, a frame at +112 (an identity matrix, +176 a
// position, +192 a size, +196 a value) and for each wheel 0-3 and its smoke
// (+164 + 4i): a rate, the larger of the slip (WheelSlip with the table's
// +20) and the spin, each clamped and scaled (0x820029D0 and 0x82008060,
// 0x82002C38 and 0x8200805C); the position the contact plus 0x826C5D40, its
// y plus WheelValue512; Smoke::SetFrame and SetRegion; on the ground,
// smoke by the surface (EmitSmoke: marks with the table's +8 + +12 x slip
// unless the slip is 0.0; surface 8 with +24 x rate, the wheel's counter
// (+436 + 12i) up to 25; surfaces 1-2 with +68 x rate; the size drawn from
// the table's +16, +44 or +80); then while the counter is above 0 and the
// wheel is on a marking surface or off the ground, smoke with +28 x rate
// and the counter down by 1; finally Smoke::SetVelocity (+176). `frame` is
// the original's stack frame (its r1 after the stwu, 400 bytes below). False,
// with nothing done, where EmitSmoke or Smoke::SetFrame would decline for a
// wheel; the original runs there.
bool UpdateSmoke(uint32_t overlays, uint32_t frame);

// OverlayView::ModelMatrix (sub_821270E8): 1.0 stored in out's rows' w,
// then out = the 64 bytes at the view's model + 4,304 (memcpy, through
// c_runtime::Memcpy; it covers them again). False, with nothing done, where
// the copy wouldn't be the library's plain one (into the physical views, or
// sharing memory with the model's matrix); the original runs there.
bool ModelMatrix(uint32_t out, uint32_t view);

}  // namespace race_overlays

namespace schema {
struct ParticlesCData;
}

namespace race_overlays {

// --- Particle effect C: the red trails behind the cars' lights ---
//
// A host struct (schema::ParticlesCData, schema/race-overlays.toml) with
// room for kParticlesCSlots entries, a ring of the first `capacity` (20, as
// the game sets it). Native code takes the struct; the handle the car
// overlays hold (+380 + 4i) is translated once, by ParticlesCOf, where a
// vtable call or the car overlays' word hands it over. The functions are
// the game's, with the same results at 30 fps (docs/functions/sprites.md).

inline constexpr uint32_t kParticlesCSlots = 300;

// The struct behind a ParticlesC handle (logged and stopped if it isn't one).
schema::ParticlesCData* ParticlesCOf(uint32_t handle);

// ParticlesC::ParticlesC (sub_8212CAF8): the vtable (the base's, then
// 0x82008750); 1.0 in the w of each entry's five vectors and of the
// position (the game's object: its 20 entries).
void ParticlesCConstruct(schema::ParticlesCData* c);
// ParticlesC::Init (sub_8212C0C0, slot 6): the capacity = `capacity` (r5;
// 20, at most kParticlesCSlots), the parameter table = the set-up's (r4)
// +8, then the reset (slot 3, the original's tail call).
void ParticlesCInit(schema::ParticlesCData* c, uint32_t setup, uint32_t capacity);
// ParticlesC::~ParticlesC (sub_8212CB70, slot 0): the vtables put back (its
// own, then the base's). The deleting form's free (r4 bit 0) is the
// caller's, through the handle (the game's DeleteChildren passes 0 and
// frees with VirtualFree, the schema's host_free).
void ParticlesCDestruct(schema::ParticlesCData* c);
// ParticlesC::Reset (sub_8212C0E8, slot 3): the speed 0.0, the ring empty,
// the position a unit vector (0, 0, 0, 1), then each of the capacity's
// entries cleared (its vectors unit vectors, colors and life 0, alpha_int
// 1, size and alpha 0.0, hidden).
void ParticlesCReset(schema::ParticlesCData* c);
void ParticlesCReset(uint32_t handle);
// ParticlesC::SetPosition (sub_8212C6A8): `position` (4 floats) to the
// emitter's position and `speed` (rounded to single) to its speed.
void ParticlesCSetPosition(schema::ParticlesCData* c, const float position[4], double speed);
// ParticlesC::Emit (sub_8212C1C0): when the count is below the capacity, a
// new entry at the head: its position `position`, its origin the emitter's
// position, its velocity their difference (w 1.0), life, size and alpha
// from the parameter table, alpha_int the alpha as an integer, shown,
// colors 255, 0, 0; the head moves on (modulo the capacity) and the count
// goes up. Returns 1, or 0 when full.
uint32_t ParticlesCEmit(schema::ParticlesCData* c, const float position[4]);
// ParticlesC::Update (sub_8212C2F0, slot 4, once a tick): for each of the
// count entries from the oldest: life counts down to 0; at 0 it's hidden
// and the oldest moves on and the count goes down (the loop runs the count
// it started with); alpha = the table's alpha times life / the table's fade
// ticks while life is below them, clamped to 0.0 and the table's alpha,
// times the speed x the float at 0x82002BF0 (at most 1.0), plus rand() % 3;
// alpha_int that as an integer. Then the newest entry takes the emitter's
// position, and for count - 1 entries from there back, the entry before
// each is pulled to within the speed x the float at 0x8200874C x the
// table's size of it (left alone at a distance of 0.0). `r3` is left as the
// original leaves it (the last rand() result, when it ran). Nothing with
// --car_light_trails off.
void ParticlesCUpdate(schema::ParticlesCData* c, uint32_t* r3);
// ParticlesC::Record (sub_8212C6D0, slot 7): r4 = the camera pass. Each
// shown entry from the oldest, its axes (right_*, up_*) faced to the pass's
// camera (the camera's direction at +464, crossed with (0, 1, 0), sized by
// the entry's size; kept when the direction is 0 long), a quad in a sprite
// list (at most 500) in a 68,368-byte frame below `r1` (the game's stack;
// the list at +176), then Overlay::LayerFor and SpriteList::Draw. Returns
// r3 and f1 as the original leaves them (r5 to r9 passed on as it leaves
// them).
lifted::Result ParticlesCRecord(uint64_t r1, uint64_t r13, schema::ParticlesCData* c,
                                uint32_t pass, uint64_t r7, uint64_t r8, double f1);

// Delta time's red trails (with --delta_time only; docs/delta-time.md). The
// entries step on every race pass (ParticlesCStep) and use all
// kParticlesCSlots slots (Init sets the capacity so, the game's 20 kept as
// tick_capacity); the ticks keep a ring of their own (a bit a tick in
// tick_emits) as the game's would be, only for rand()'s draws, so the game's
// random sequence doesn't depend on the frame rate.
//
// CarOverlays::UpdateParticlesC's emit on a tick: the tick ring's, when it
// has room (tick_capacity).
void ParticlesCTickEmit(schema::ParticlesCData* c);
// ParticlesC::Update on a tick: the tick ring's entries from the oldest,
// rand() % 3 drawn for each (tick_jitter by the tick it was emitted in) and
// those whose life runs out gone; `r3` the last draw, as the original's.
void ParticlesCTickUpdate(schema::ParticlesCData* c, uint32_t* r3);
// The race overlays' handler (per_frame_logic.cpp), on every race pass after
// the updates and before the recording, for each car overlay: for each of
// its four trails, an entry at the light now (its origin the emitter's
// previous place, as Emit) when in front of the camera and the effects
// update (+136 0 or 3), standing for `scale` ticks (this pass's simulated
// time); the emitter set there with the speed; every entry aged by `scale`,
// those past the table's life gone; the alpha from the continuous age
// times the entry's share; the newest at the light and each before it the
// game's link length x the newer one's share from it. Nothing for a scale of
// 0 (paused, banked) but a reset's emptying (SimStep_ResetEpoch).
// `log`: --log_light_trails' once-a-second line for the first trail.
void ParticlesCStep(uint32_t overlays, uint32_t frame, double scale, bool log);

}  // namespace race_overlays
