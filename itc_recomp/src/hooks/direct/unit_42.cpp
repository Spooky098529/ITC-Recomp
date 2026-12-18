// Direct entries for the fallback originals (docs/missing-functions.md):
// hand ports with no adapter that lifted/originals.cpp calls by a constant
// address, reached through ITC_DIRECT_ENTRY's lifted::entry::e<address>.
// Swarm unit 42's shims that need nothing private to an area's hooks file.

#include "hooks/native_entry.h"
#include "command_list/command_list.h"
#include "car_scene_draw/car_scene_draw.h"
#include "hooks/billboards.h"
#include "hooks/car_scene_draw.h"
#include "lifted/originals.h"
#include "schema/track_zones.h"
#include "sprites/billboards.h"
#include "track_zones/track_zones.h"

// --- sprites ---

// Billboards::RecordState: its commands are recorded no more (our renderer
// draws the billboards, sprites/billboard_record.cpp); only an original
// Billboards::Record (never run) would call it, so the program stops.
ITC_DIRECT_ENTRY(8209C1A0) {
  command_list::HostOrderStop("sub_8209C1A0 Billboards::RecordState (no longer recorded)");
}

// LightGroups::Draw: r3 = the set, r4 = the groups, r5 = the XPR, r6 = the
// animations; its register step (hooks::LightGroupsDraw), always (the light
// file is host order: its original can't read it).
ITC_DIRECT_ENTRY(82148658) { hooks::LightGroupsDraw(ctx); }

// --- track_zones ---

// TrackZones::TrackZones: r3 = the owner (left).
ITC_DIRECT_ENTRY(8228B608) { track_zones::OwnerConstruct(ctx.r3.u32); }

// List128::Insert: r3 = the list (left), r4 = &the word, r5 = the position
// (as List64::Insert's adapter).
ITC_DIRECT_ENTRY(8228BC18) {
  track_zones::List128Insert(ctx.r3.u32, schema::TrackZonesListWord(ctx.r4.u32).value(),
                             ctx.r5.u32);
}
