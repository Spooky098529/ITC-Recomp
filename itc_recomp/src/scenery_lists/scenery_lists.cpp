// The course set's lists of models and the model draws as plain C++
// (docs/functions/scenery-lists.md); see scenery_lists.h.

#include "scenery_lists/scenery_lists.h"

#include "base/log.h"
#include "game_data/data_file.h"
#include "guest.h"
#include "memory/heap.h"
#include "native/vertex_arena.h"
#include "memory/c_runtime_heap.h"
#include "models/model.h"
#include "schema/course_scenery.h"
#include "schema/models.h"
#include "schema/race_states.h"
#include "schema/scenery_lists.h"
#include "schema/sprites.h"
#include "scenery_lists/batches.h"
#include "track_zones/track_zones.h"
#include "vehicle_accessors/vehicle_accessors.h"

namespace scenery_lists {

namespace {

using G = schema::SceneryListsGlobals;

// A List64's node at `index` (the next node at +0, the data slot at +2,
// halfwords), from the list's +4.
uint32_t Node(uint32_t nodes, int16_t index) {
  return uint32_t(int32_t(index) << 2) + nodes;
}

}  // namespace

uint32_t ModelListRelease(uint32_t list, const ReleaseCalls& calls) {
  ITC_NATIVE_RUNNING("sub_82147FB8 ModelList::Release");
  const schema::ModelList l(list);
  uint32_t r3 = list;
  if (int32_t(l.count()) <= 0) {
    return r3;
  }
  const uint32_t nodes = list + 4;
  int32_t i = 0;
  do {
    uint32_t node = Node(nodes, int16_t(l.head()));
    for (uint32_t steps = uint32_t(i); steps != 0; steps--) {
      node = Node(nodes, int16_t(guest::LoadU16(node)));
    }
    const int32_t slot = int16_t(guest::LoadU16(node + 2));
    const uint32_t model = guest::LoadU32(uint32_t((slot + 67) << 2) + nodes);
    r3 = calls.release(calls.user, model);
    if (model != 0) {
      r3 = calls.destroy(calls.user, model);
    }
    i++;
  } while (i < int32_t(l.count()));
  return r3;
}

uint32_t ModelListLoad(uint32_t list, uint32_t container, uint32_t frame,
                       const LoadCalls& calls) {
  ITC_NATIVE_RUNNING("sub_82148428 ModelList::Load");
  const schema::ModelList l(list);
  const uint32_t nodes = list + 4;
  const int32_t count =
      int32_t(__builtin_bswap32(schema::SceneryListContainer(container).count_le()));
  // The List64 made empty: node i's data slot i and next i + 1 (node 63's
  // then -1), as the original's loop and stores.
  for (int32_t i = 0; i < 64; i++) {
    const uint32_t node = nodes + 4 * uint32_t(i);
    guest::StoreU16(node + 2, uint16_t(i));
    guest::StoreU16(node + 0, uint16_t(i + 1));
  }
  l.set_free_head(0);
  l.set_list_count(0);
  l.set_node63_next(0xFFFF);
  l.set_head(0xFFFF);
  l.set_list_262(0xFFFF);
  l.set_list_258(0xFFFF);
  uint32_t r3 = list;
  for (int32_t i = 0; i < count; i++) {
    const auto block = memory::crt::OperatorNew(kSceneryModelBytes);
    const uint32_t model = block ? *block : calls.allocate(calls.user, kSceneryModelBytes);
    if (model != 0) {
      if (!models::ModelConstruct(model)) {
        calls.construct(calls.user, model);
      }
      schema::SceneryModel(model).set_vtable(kSceneryModelVtable);
    }
    guest::StoreU32(frame + 80, model);
    const uint32_t entry = game_data::GetEntry(container, uint32_t(i), false);
    memory::PhysicalTag tag("model vertices: scenery lists");
    if (model != 0) {
      scenery_batches::BeforeLoad(model);
    }
    if (model == 0 || !models::ModelLoad(model, entry, 0, calls.model_load)) {
      calls.load(calls.user, model, entry);
    } else {
      // The scenery's models: their solid pieces joined (--scenery_batches;
      // Scenery::Draw draws the course set's +528 list with them), then
      // their vertex data only the GPU reads.
      scenery_batches::Build(model);
      native::VertexArena_GpuOnlyModel(model);
    }
    track_zones::List64Insert(nodes, model, uint32_t(int32_t(int16_t(l.list_count()))));
    r3 = nodes;
  }
  l.set_count(uint32_t(count));
  return r3;
}

uint32_t ModelListLoadPoints(uint32_t list, uint32_t container, uint32_t frame,
                             const LoadCalls& calls) {
  ITC_NATIVE_RUNNING("sub_82148528 ModelList::LoadPoints");
  const uint32_t load_frame = frame - 160;
  guest::StoreU32(load_frame, frame);
  ModelListLoad(list, container, load_frame, calls);
  const schema::ModelList l(list);
  constexpr uint32_t kPoints = G::point_groups_address();
  // The original's store order: +528, +532, +608, then +536 to +604.
  l.set_point_group_0(kPoints);
  l.set_point_group_1(kPoints + 256);
  l.set_animations(0);
  for (uint32_t i = 2; i < 20; i++) {
    guest::StoreU32(l.point_groups_address() + 4 * i, kPoints + 256 * i);
  }
  l.set_texture_provider(0);
  l.set_first_group(0);
  l.set_point_group_count(20);
  return kPoints + 256 * 8;
}

void ResetDrawState(uint32_t model) {
  ITC_NATIVE_RUNNING("sub_82146AA8 SceneryModel::ResetDrawState");
  const schema::SceneryModel m(model);
  m.set_animations(0);
  m.set_sampler_state_24(1);
  m.set_unknown_440(0);
}

uint32_t AnimationCurrentFrame(uint32_t set, uint32_t index) {
  ITC_NATIVE_RUNNING("sub_82146B80 AnimationSet::CurrentFrame");
  // The offsets' table (from the set's +4), indexed from first_offset; the
  // set's words host order (AnimationWord).
  const uint32_t offset = AnimationWord(set + 4 + (index << 2));
  const uint32_t animation = offset + ((AnimationWord(set) + 1) << 2) + set;
  const uint32_t current = AnimationWord(animation + 4);  // the frame
  const uint32_t count = AnimationWord(animation);        // the frame count
  if (int32_t(current) >= int32_t(count)) {
    return 0;
  }
  return ((((current + 2) << 1) + count) << 2) + animation;
}

uint32_t IsBEntryOn(int32_t entry) {
  ITC_NATIVE_RUNNING("sub_82147850 ModelList::IsBEntryOn");
  // The flag's entry, bit by bit from 0x1.
  static constexpr int32_t kEntries[12] = {3, 4, 5, 6, 7, 0, 1, 2, 8, 9, 10, 11};
  const uint32_t flags = schema::RaceData(G::race_data()).drawn_entries();
  uint32_t on = 0;
  for (int bit = 0; bit < 12; bit++) {
    if ((flags >> bit & 1) != 0 && entry == kEntries[bit]) {
      on = 1;
    }
  }
  return on;
}

int32_t CourseLayout() {
  ITC_NATIVE_RUNNING("sub_8228F408 Race::CourseLayout");
  const schema::RaceData race(G::race_data());
  if (!race) {
    return -1;
  }
  const uint32_t course = race.route_course();
  const uint32_t flags = race.branch_flags();
  const int32_t mode = int32_t(race.race_mode());
  const int32_t stage_type =
      int32_t(vehicle_accessors::StagesType(race.stages_address(), 0xFFFFFFFFu));
  if (mode == 8) {
    // The switch's table at 0x82011E58.
    static constexpr int32_t kLayouts[8] = {16, 17, 18, 19, 23, 23, 22, 23};
    return course <= 7 ? kLayouts[course] : -1;
  }
  // sub_8228F484 from here.
  if (mode == 3 || mode == 4 || mode == 7 || stage_type == 1) {
    // The switch's table at 0x82011E40 (8 to 10 none).
    static constexpr int32_t kLayouts[23] = {16, 17, 18, 19, 20, 21, 22, 23, -1, -1, -1, 4,
                                             5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15};
    return course <= 22 ? kLayouts[course] : -1;
  }
  if (mode != 2) {
    return -1;
  }
  if ((flags & 0x20) != 0) {
    return 2;
  }
  if ((flags & 0x4) != 0 && (flags & 0x8) != 0) {
    return 3;
  }
  return (flags & 0x10) != 0 ? 1 : 0;
}

uint32_t IsCEntryOn(uint32_t entry) {
  ITC_NATIVE_RUNNING("sub_82147958 ModelList::IsCEntryOn");
  const schema::RaceData race(G::race_data());
  const int32_t kind = int32_t(race.kind());
  if (kind == 5) {
    return 0;
  }
  if (kind == 3 ||
      (kind == 4 && vehicle_accessors::StagesType(race.stages_address(), 0xFFFFFFFFu) == 0)) {
    return entry == 24 ? 1 : 0;
  }
  const int32_t layout = CourseLayout();
  if (layout == -1) {
    return 0;
  }
  const schema::RaceData again(G::race_data());
  if ((again.flags() & 0x80) != 0) {
    return 0;
  }
  uint32_t on = 0;
  if (entry <= 23) {
    // The switch's table at 0x82008E80 (case 0 is sub_82147A20).
    static constexpr int32_t kLayouts[24] = {4,  5,  6,  7,  8,  9,  10, 11, 14, 15, 12, 13,
                                             0,  1,  3,  2,  16, 17, 18, 19, 20, 21, 22, 23};
    if (layout == kLayouts[entry]) {
      on = 1;
    }
  }
  if (entry - 16 <= 7) {
    // The stages' +1220: the race data's flags word.
    const uint32_t stage_flags = again.flags();
    if ((stage_flags & 0x20) == 0 && (stage_flags & 0x40) == 0) {
      on = 0;
    }
  }
  return on;
}

uint32_t PointListIsEntryOn(int32_t entry) {
  ITC_NATIVE_RUNNING("sub_82147B18 PointList::IsEntryOn");
  const schema::RaceData race(G::race_data());
  if (!race) {
    return 0;
  }
  const int32_t course = int32_t(race.route_course());
  const uint32_t flags = race.flags();
  const int32_t mode = int32_t(race.race_mode());
  if ((flags & 0x80) != 0) {
    return 0;
  }
  if (int32_t(race.kind()) == 5) {
    return 0;
  }
  if (mode == 4 || mode == 7) {
    return entry >= 0 && entry <= 7 && course == entry ? 1 : 0;
  }
  if (mode != 3) {
    return 0;
  }
  // Entries 8 to 19: the course each goes with.
  static constexpr int32_t kCourses[12] = {11, 12, 13, 14, 15, 16, 17, 18, 21, 22, 19, 20};
  return entry >= 8 && entry <= 19 && course == kCourses[entry - 8] ? 1 : 0;
}

void SetBillboardPass(uint32_t description, uint32_t pass, uint32_t word28) {
  ITC_NATIVE_RUNNING("sub_82148650 PassDescription::SetBillboardPass");
  const schema::BillboardPass d(description);
  d.set_camera_pass(pass);
  d.set_layer(word28);
}

uint32_t DepthVertexDeclaration(int32_t stream_type) {
  ITC_NATIVE_RUNNING("sub_82589970 VertexDeclarations::ForDepth");
  return stream_type == 11 ? G::depth_declaration_type11() : G::depth_declaration();
}

void TextureProviderClearAll(uint32_t provider) {
  ITC_NATIVE_RUNNING("sub_82594328 TextureProvider::ClearAll");
  const schema::TextureProvider p(provider);
  uint32_t slot = p.first().address;
  if (slot == p.last().address) {
    return;
  }
  do {
    schema::TextureSlot(slot).set_texture(0);
    slot += 4;
  } while (slot != p.last().address);
}

bool TextureProviderSet(uint32_t provider, uint32_t slot, uint32_t value) {
  ITC_NATIVE_RUNNING("sub_82594718 TextureProvider::Set");
  const schema::TexturePointerVector vector(schema::TextureProvider(provider).vector_address());
  const uint32_t first = vector.first().address;
  if (first == 0) {
    return false;
  }
  const uint32_t capacity = uint32_t(int32_t(vector.end() - first) >> 2);
  if (slot >= capacity) {
    return false;
  }
  const uint32_t size = uint32_t(int32_t(vector.last().address - first) >> 2);
  if (size <= slot) {
    return false;
  }
  schema::TextureSlot((slot << 2) + vector.first().address).set_texture(value);
  return true;
}

}  // namespace scenery_lists
