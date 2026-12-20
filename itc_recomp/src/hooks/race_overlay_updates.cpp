// The car overlays' per-tick updates and two effects' recordings natively:
// entries in front of src/race_overlays/updates.cpp (hand ports of their
// lifted originals; docs/functions/race-overlays.md). Each takes the
// registers its lifted original took and leaves r3 and f1 as it left them;
// the float mode is left as the body's calls and operations leave it, as
// the original does.

#include "guest.h"
#include "hooks/native_entry.h"

#include "base/flags.h"
#include "race_overlays/race_overlays.h"
#include "race_overlays/updates.h"

ITC_FLAG_DECLARE(bool, native_race_overlays);
ITC_FLAG_DECLARE(bool, car_light_trails);

namespace {

void Apply(lifted::Regs& ctx, const lifted::Result& o) {
  ctx.r3.u64 = o.r3;
  ctx.f1.f64 = o.f1;
}

}  // namespace

using namespace race_overlays::updates;

// CarOverlays::UpdateModelSprites: r3 = the car overlays.
ITC_NATIVE_ENTRY(82123E48, ITC_FLAG(native_race_overlays)) {
  Apply(ctx, UpdateModelSprites(ctx.r1.u64, ctx.r13.u64, ctx.r3.u64, ctx.r6.u64, ctx.r7.u64,
                                ctx.r8.u64, ctx.f1.f64));
}

// CarOverlays::Update (the overlays' slot 4): r3 = the car overlays.
ITC_NATIVE_ENTRY(82126220, ITC_FLAG(native_race_overlays)) {
  Apply(ctx, Update(ctx.r1.u64, ctx.r13.u64, ctx.r3.u64, ctx.r5.u64, ctx.r6.u64, ctx.r7.u64,
                    ctx.r8.u64, ctx.f1.f64));
}

// CarOverlays::UpdateSparks: r3 = the car overlays (f1 isn't read: the
// original's first call passes its own 0.0).
ITC_NATIVE_ENTRY(82124728, ITC_FLAG(native_race_overlays)) {
  Apply(ctx, UpdateSparks(ctx.r1.u64, ctx.r13.u64, ctx.r3.u64, ctx.r6.u64, ctx.r7.u64,
                          ctx.r8.u64, ctx.r9.u64));
}

// Smoke::Record and ParticlesC::Record (slot 7, called by
// CarOverlays::Record through their vtables): r3 = the effect, r4 = the
// camera pass.
ITC_NATIVE_ENTRY(8212ACF0, ITC_FLAG(native_race_overlays)) {
  Apply(ctx, SmokeRecord(ctx.r1.u64, ctx.r13.u64, ctx.r3.u64, ctx.r4.u64, ctx.r7.u64,
                         ctx.r8.u64, ctx.f1.f64));
}
ITC_NATIVE_ENTRY(8212C6D0, ITC_FLAG(native_race_overlays)) {
  // --car_light_trails off: not drawn (r3 and f1 as they came).
  if (!ITC_FLAG(car_light_trails)) {
    return;
  }
  Apply(ctx, race_overlays::ParticlesCRecord(ctx.r1.u64, ctx.r13.u64,
                                             race_overlays::ParticlesCOf(ctx.r3.u32), ctx.r4.u32,
                                             ctx.r7.u64, ctx.r8.u64, ctx.f1.f64));
}

// The effects' updates and recordings that were lifted until wave C of the
// hot-path host order (docs/archived_docs/hot-path-host-order.md): the same registers
// their lifted bodies took, r3 and f1 left as they leave them.
// LightSprite::Update and ModelSprite::Update (slot 4): r3 = the effect.
ITC_NATIVE_ENTRY_ALWAYS(8211E8C0) {
  Apply(ctx, LightSpriteUpdate(ctx.r1.u64, ctx.r13.u64, ctx.r3.u64, ctx.r4.u64, ctx.r5.u64,
                               ctx.r6.u64, ctx.r7.u64, ctx.f1.f64));
}
ITC_NATIVE_ENTRY_ALWAYS(82121CC0) {
  Apply(ctx, ModelSpriteUpdate(ctx.r1.u64, ctx.r13.u64, ctx.r3.u64, ctx.f1.f64));
}

// LightSprite::Record, Trail::Record, Sparks::Record and Marker::Record
// (slot 7, called by CarOverlays::Record through their vtables): r3 = the
// effect, r4 = the camera pass.
ITC_NATIVE_ENTRY_ALWAYS(8211EC18) {
  Apply(ctx, LightSpriteRecord(ctx.r1.u64, ctx.r13.u64, ctx.r3.u64, ctx.r4.u64, ctx.r6.u64,
                               ctx.r7.u64, ctx.r8.u64, ctx.f1.f64));
}
ITC_NATIVE_ENTRY_ALWAYS(82129A08) {
  Apply(ctx, TrailRecord(ctx.r1.u64, ctx.r13.u64, ctx.r3.u64, ctx.r4.u64, ctx.r6.u64,
                         ctx.r7.u64, ctx.f1.f64));
}
ITC_NATIVE_ENTRY_ALWAYS(8212DFB8) {
  Apply(ctx, SparksRecord(ctx.r1.u64, ctx.r13.u64, ctx.r3.u64, ctx.r4.u64, ctx.r6.u64,
                          ctx.r8.u64, ctx.f1.f64));
}
ITC_NATIVE_ENTRY_ALWAYS(8212CE40) {
  Apply(ctx, MarkerRecord(ctx.r1.u64, ctx.r13.u64, ctx.r3.u64, ctx.r4.u64, ctx.r6.u64,
                          ctx.r7.u64, ctx.r8.u64, ctx.f1.f64));
}
