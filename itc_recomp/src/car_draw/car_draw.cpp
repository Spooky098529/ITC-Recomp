// The car draw's part draws and the height cull as plain C++
// (docs/functions/car-draw.md); see car_draw.h.

#include "car_draw/car_draw.h"

#include "action_mappers/action_mappers.h"
#include "base/log.h"
#include "car_physics/vehicle_host.h"
#include "command_list/command_list.h"
#include "debug/frame_state_diff.h"
#include "draws/cars/cars.h"
#include "guest.h"
#include "interpolation/blend_state.h"
#include "memory/handles.h"
#include "memory/host_copy.h"
#include "models/model.h"
#include "native/buffers.h"
#include "schema/car_draw.h"
#include "schema/frame_driver.h"
#include "schema/models.h"
#include "schema/race_states.h"
#include "schema/race_update.h"
#include "track_zones/track_zones.h"
#include "vehicle_accessors/vehicle_accessors.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace car_draw {

namespace {

namespace sl = scenery_lists;

constexpr uint32_t kRecordList = schema::FrameDriverGlobals::scene_list_address();
using G = schema::CarDrawGlobals;

constexpr uint32_t kOne = 0x82000A30;   // 1.0
constexpr uint32_t kZero = 0x82000A34;  // 0.0

double Lfs(uint32_t address) {
  return double(guest::LoadFloat(address));
}

// The frame `bytes` below `stack`, its back chain written (stwu's).
uint32_t Frame(uint32_t stack, uint32_t bytes) {
  const uint32_t frame = stack - bytes;
  guest::StoreU32(frame, stack);
  return frame;
}

// The depth the object's recorded constants hold (the header's +72, in the
// command list's slots: a host float), as the original's lfs.
double SlotDepth(uint32_t constants) {
  return double(command_list::LoadFloat(constants + 72));
}

// A slot, which the checks before made sure of.
uint32_t Take(uint32_t list, uint32_t count) {
  const uint32_t slot = command_list::AllocateSlots(list, count);
  if (slot == 0) {
    ITC_LOG_ERROR("car_draw: the command list refused a slot after its checks");
    std::abort();
  }
  return slot;
}

[[noreturn]] void Declined(const char* what) {
  ITC_LOG_ERROR("car_draw: {} declined after its checks", what);
  std::abort();
}

}  // namespace

// --- A record's words through its host owner ---

namespace {

// The innermost OwnerScope's owner on this thread (null: none).
thread_local const OwnerScope::Span* t_owner = nullptr;

}  // namespace

OwnerScope::OwnerScope(uint32_t owner, const void* object, uint32_t size,
                       const memory::Layout& layout) {
  if (!object) {
    return;
  }
  span_.start = owner;
  span_.size = size;
  span_.object = static_cast<const uint8_t*>(object);
  span_.layout = &layout;
  span_.classes = &owner_fields::ClassesFor(layout);
  previous_ = t_owner;
  t_owner = &span_;
  set_ = true;
}

OwnerScope::~OwnerScope() {
  if (set_) {
    t_owner = previous_;
  }
}

OwnedWords::OwnedWords(uint32_t record) : record_(record) {
  if (!memory::IsHandle(record)) {
    return;  // guest memory: by address
  }
  // Inside the scope's owner: the element the lookup below would find (the
  // scope's start is the element's, so the record's offset in it is the
  // lookup's offset % element).
  if (const OwnerScope::Span* s = t_owner; s && record - s->start < s->size) {
    inside_ = record - s->start;
    size_ = s->size;
    element_ = s->object;
    layout_ = s->layout;
    classes_ = s->classes;
    return;
  }
  // A blob by address too: its layout (BlobPointer's out-of-line lookup
  // found it in the same table entry; one past a blob's end, which it also
  // takes, is past the entry's span here).
  memory::HandleInfo info;
  if (!memory::DescribeHandle(record, &info) || !info.layout ||
      memory::IsBlobLayout(info.layout)) {
    return;
  }
  inside_ = info.offset % info.element;
  size_ = info.element;
  element_ = static_cast<const uint8_t*>(info.object) + (info.offset - inside_);
  layout_ = info.layout;
  // The layout's bytes classed once (as LoadOverlay's own table classes
  // them), so a word is one class check, not a search of the fields.
  classes_ = &owner_fields::ClassesFor(*info.layout);
}

uint32_t OwnedWords::Load(uint32_t address) const {
  const uint32_t at = inside_ + (address - record_);
  if (!element_ || address < record_ || uint64_t(at) + 4 > size_) {
    return guest::LoadU32(address);
  }
  const owner_fields::Classes& c = *classes_;
  if (c.At(at) == 4) {
    uint32_t v;
    std::memcpy(&v, element_ + at, 4);  // a lone word field: the host's order
    return v;
  }
  // No field covers any of the word's bytes (every layout field is at most
  // 8 bytes wide): the guest's order.
  if ((c.At(at) | c.At(at + 1) | c.At(at + 2) | c.At(at + 3)) == 0) {
    uint32_t v;
    std::memcpy(&v, element_ + at, 4);
    return __builtin_bswap32(v);
  }
  return uint32_t(memory::LoadOverlay(element_, *layout_, at, 4));
}

// --- Model::Draw ---

namespace {

// Model::Draw as the 360 command list's recording (the fallback where our
// draws can't take a part: draws/cars/cars.h, PartReady).
std::optional<Draw> ModelDrawRecorded(const Calls& calls, uint32_t stack, uint32_t model,
                                      uint32_t view_projection, uint32_t world, uint32_t shape,
                                      uint32_t depth_too, uint32_t caller_r24) {
  const uint32_t list = guest::LoadU32(kRecordList);
  // --merged_car_parts: the group 0 materials the car's plan joins, recorded
  // apart with markers (PartBatch).
  PartBatch::Join join;
  const bool joined =
      models::MaterialCount(model, shape, 0) != 0 &&
      PartBatch::Prepare(model, shape, world, view_projection,
                         guest::LoadU32(G::key_group0_address()), join);
  // Every slot it would take, checked before anything is done: the two
  // entries, RecordObject's 11, RecordSceneLights' 65, the groups'
  // materials and the depth entry.
  {
    const auto group0 =
        sl::ModelRecordMaterialsSlotCount(model, shape, 0, 1, joined ? join.own.data() : nullptr);
    const auto group1 = sl::ModelRecordMaterialsSlotCount(model, shape, 1, 1);
    if (!group0 || !group1) {
      return std::nullopt;
    }
    uint32_t slots = 6 + 11 + 65 + *group0 + *group1;
    for (const PartBatch::Join::Segment& segment : join.segments) {
      for (const PartBatch::Join::Piece& piece : segment.pieces) {
        const auto more =
            sl::ModelRecordMaterialsSlotCount(model, shape, 0, 1, piece.picks.data());
        if (!more) {
          return std::nullopt;
        }
        slots += *more;
      }
    }
    if (int32_t(depth_too) != 0) {
      slots += 2 + sl::RecordShapeDepthSlotCount(model, shape, 0, 0, 0);
    }
    if (!sl::CommandListHasRoom(list, slots)) {
      return std::nullopt;
    }
  }
  const uint32_t frame = Frame(stack, kModelDrawFrame);
  Draw draw;
  // The model's header word (+28), read through its host owner (a part
  // model inside a car's host object) once looked up.
  if (OwnedWords(model).Load(schema::Model(model).header_address()) == 0) {
    draw.r3 = model;
    return draw;
  }
  const uint32_t visible =
      sl::IsShapeVisible(model, view_projection, world, shape, frame - 96);
  if ((visible & 0xFF) == 0) {
    draw.r3 = visible;
    return draw;
  }
  command_list::OpenChunk(list);
  const uint32_t entry0 = Take(list, 3);
  const uint32_t entry1 = Take(list, 3);
  command_list::CloseChunk(list);
  // The recorder's wrapper's context: the return address and r24-r31 there
  // (the caller's r24, the world matrix, the shape, the view-projection,
  // 0x82970000, the second and first entries, the model).
  interpolation::BlendState_BeforeRecordObject(view_projection, world);
  interpolation::BlendState_SetRecordContext({0x820D0564, caller_r24, world, shape,
                                              view_projection, 0x82970000u, entry1, entry0,
                                              model});
  const auto constants = sl::RecordObject(view_projection, world);
  interpolation::BlendState_SetRecordContext({});
  interpolation::BlendState_AfterRecordObject();
  const auto lights = sl::RecordSceneLights();
  if (!constants || !lights) {
    Declined("Model::Draw's recorders");
  }
  // Model::RecordMaterials' frame below this one (it saves its arguments in
  // this frame).
  const uint32_t record_frame = frame - sl::kModelRecordMaterialsFrame;
  struct Group {
    int32_t group;
    uint32_t entry;
    uint32_t key;
    uint32_t lr;
  };
  const Group groups[2] = {{0, entry0, G::key_group0_address(), 0x820D05EC},
                           {1, entry1, G::key_group1_address(), 0x820D0654}};
  for (const Group& g : groups) {
    if (models::MaterialCount(model, shape, g.group) == 0) {
      // r3 the count's.
      draw.queued = false;
      draw.r3 = 0;
      continue;
    }
    // The entry's three chain heads (slots, host order: command_list's).
    command_list::StoreU16(g.entry + 2, 3);
    command_list::Store(g.entry + 4, *constants);
    command_list::StoreU16(g.entry + 18, 3);
    command_list::Store(g.entry + 20, *lights);
    command_list::StoreU16(g.entry + 34, 4);
    Frame(frame, sl::kModelRecordMaterialsFrame);  // its back chain, as its stwu
    const bool picked = g.group == 0 && joined;
    const auto materials = sl::ModelRecordMaterials(calls.draw, record_frame, model, shape,
                                                    g.group, 1,
                                                    picked ? join.own.data() : nullptr);
    if (!materials) {
      Declined("Model::RecordMaterials");
    }
    command_list::Store(g.entry + 36, *materials);
    if (picked) {
      // The joined materials' groups, a state chunk each.
      std::vector<uint32_t> chunks;
      for (PartBatch::Join::Segment& segment : join.segments) {
        for (PartBatch::Join::Piece& piece : segment.pieces) {
          // What the material's recording sets, for our car draws
          // (draws/cars/cars.h).
          for (sl::MaterialPick& pick : piece.picks) {
            if (!pick.skip) {
              pick.textures = piece.textures;
              pick.environment = &piece.environment;
            }
          }
          Frame(frame, sl::kModelRecordMaterialsFrame);
          const auto chunk = sl::ModelRecordMaterials(calls.draw, record_frame, model, shape,
                                                      0, 1, piece.picks.data());
          if (!chunk) {
            Declined("Model::RecordMaterials (joined)");
          }
          chunks.push_back(*chunk);
        }
      }
      PartBatch::Committed(join, *constants, *lights, chunks);
    }
    draw.queued = true;
    if (g.group == 0 &&
        PartBatch::Keep(g.entry, guest::LoadU32(g.key), SlotDepth(*constants), g.lr)) {
      continue;  // handed over with the car's others (nothing reads this r3)
    }
    draw.r3 = calls.draw.submit(calls.draw.user, g.entry, guest::LoadU32(g.key),
                                SlotDepth(*constants), frame, g.lr);
  }
  if (int32_t(depth_too) == 0) {
    return draw;
  }
  command_list::OpenChunk(list);
  const uint32_t entry = Take(list, 2);
  command_list::CloseChunk(list);
  if (models::MaterialCount(model, shape, 0) == 0) {
    draw.queued = false;
    draw.r3 = 0;
    return draw;
  }
  command_list::StoreU16(entry + 2, 3);
  command_list::Store(entry + 4, *constants);
  command_list::StoreU16(entry + 18, 4);
  const auto depth = sl::RecordShapeDepth(model, shape, 0, 0, 0);
  if (!depth) {
    Declined("Model::RecordShapeDepth");
  }
  command_list::Store(entry + 20, *depth);
  draw.r3 = calls.draw.submit(calls.draw.user, entry, G::key_depth(),
                              SlotDepth(*constants), frame, 0x820D06E4);
  draw.queued = true;
  return draw;
}

// Model::Draw through our draws (docs/shader-rework.md, step 5): each group
// with materials drawn from a list of ours (draws/cars/cars.h,
// RecordPartGroup), its marker's chunk handed to the render queue in place of
// the group's entry, with the key and depth the entry had. A group with a
// blended material (render state 3 not one, zero: the lamps, the glass) is
// still recorded as before (with the object's constants and the lights),
// and so is the depth entry (`depth_too`). Where a material can't be drawn
// ours, the whole draw is recorded as before.
std::optional<Draw> ModelDrawOurs(const Calls& calls, uint32_t stack, uint32_t model,
                                  uint32_t view_projection, uint32_t world, uint32_t shape,
                                  uint32_t depth_too, uint32_t caller_r24, bool& taken) {
  constexpr uint32_t kOpaque = 0x00010001;  // render state 3: one, zero
  taken = false;
  const uint32_t list = guest::LoadU32(kRecordList);
  // Which groups are recorded (a blended material), and room for every
  // slot, checked before anything is done.
  bool recorded[2] = {};
  bool ours_any = false;
  for (int32_t g = 0; g < 2; g++) {
    if (models::MaterialCount(model, shape, g) == 0) {
      continue;
    }
    const auto info = sl::PartShapeInfo(model, shape, g);
    if (!info) {
      return std::nullopt;
    }
    for (int32_t i = 0; i < info->count; i++) {
      const auto m = sl::PartMaterialInfo(model, info->first + 512 * uint32_t(i));
      if (!m) {
        return std::nullopt;
      }
      if (m->blend != kOpaque) {
        recorded[g] = true;
      }
    }
    ours_any |= !recorded[g];
  }
  if (!ours_any) {
    return std::nullopt;  // nothing of ours: recorded as before
  }
  const bool any_recorded = recorded[0] || recorded[1];
  {
    uint32_t slots = 2 * (3 + 1);
    if (any_recorded) {
      slots += 6 + 11 + 65;
      for (int32_t g = 0; g < 2; g++) {
        if (recorded[g]) {
          const auto more = sl::ModelRecordMaterialsSlotCount(model, shape, g, 1);
          if (!more) {
            return std::nullopt;
          }
          slots += *more;
        }
      }
    }
    if (int32_t(depth_too) != 0) {
      slots += 11 + 2 + sl::RecordShapeDepthSlotCount(model, shape, 0, 0, 0);
    }
    if (!sl::CommandListHasRoom(list, slots)) {
      return std::nullopt;
    }
  }
  const uint32_t frame = Frame(stack, kModelDrawFrame);
  Draw draw;
  if (OwnedWords(model).Load(schema::Model(model).header_address()) == 0) {
    taken = true;
    draw.r3 = model;
    return draw;
  }
  const uint32_t visible =
      sl::IsShapeVisible(model, view_projection, world, shape, frame - 96);
  if ((visible & 0xFF) == 0) {
    taken = true;
    draw.r3 = visible;
    return draw;
  }
  const uint32_t record_frame = frame - sl::kModelRecordMaterialsFrame;
  draws::cars::PartGroup groups[2];
  draws::cars::PartGroup ours[2];
  uint32_t ours_count = 0;
  const uint32_t keys[2] = {G::key_group0_address(), G::key_group1_address()};
  for (int32_t g = 0; g < 2; g++) {
    groups[g].group = g;
    groups[g].key = guest::LoadU32(keys[g]);
    if (models::MaterialCount(model, shape, g) == 0 || recorded[g]) {
      continue;
    }
    Frame(frame, sl::kModelRecordMaterialsFrame);  // its back chain, as its stwu
    auto materials = sl::PartMaterialDraws(calls.draw, record_frame, model, shape, g);
    if (!materials) {
      return std::nullopt;
    }
    groups[g].materials = std::move(*materials);
    ours[ours_count++] = groups[g];
  }
  if (!draws::cars::PartReady(model, shape, ours, ours_count)) {
    return std::nullopt;
  }
  taken = true;
  float object[36];
  float lights[252];
  sl::ObjectValues(view_projection, world, object);
  sl::SceneLightsValues(lights);
  // The recorded groups' entries, the object's constants and the lights (as
  // the recording's, in its order).
  uint32_t entries[2] = {};
  std::optional<uint32_t> constants, lights_chunk;
  auto record_object = [&](uint32_t entry0, uint32_t entry1) {
    interpolation::BlendState_BeforeRecordObject(view_projection, world);
    interpolation::BlendState_SetRecordContext({0x820D0564, caller_r24, world, shape,
                                                view_projection, 0x82970000u, entry1, entry0,
                                                model});
    constants = sl::RecordObject(view_projection, world);
    interpolation::BlendState_SetRecordContext({});
    interpolation::BlendState_AfterRecordObject();
    if (!constants) {
      Declined("Model::Draw's RecordObject");
    }
  };
  if (any_recorded) {
    command_list::OpenChunk(list);
    entries[0] = Take(list, 3);
    entries[1] = Take(list, 3);
    command_list::CloseChunk(list);
    record_object(entries[0], entries[1]);
    lights_chunk = sl::RecordSceneLights();
    if (!lights_chunk) {
      Declined("Model::Draw's RecordSceneLights");
    }
  }
  const double depth = double(object[14]);  // the recorded constants' +72
  const uint32_t lrs[2] = {0x820D05EC, 0x820D0654};
  for (int32_t g = 0; g < 2; g++) {
    if (models::MaterialCount(model, shape, g) == 0) {
      draw.queued = false;
      draw.r3 = 0;
      continue;
    }
    uint32_t entry = 0;
    if (recorded[g]) {
      entry = entries[g];
      command_list::StoreU16(entry + 2, 3);
      command_list::Store(entry + 4, *constants);
      command_list::StoreU16(entry + 18, 3);
      command_list::Store(entry + 20, *lights_chunk);
      command_list::StoreU16(entry + 34, 4);
      Frame(frame, sl::kModelRecordMaterialsFrame);
      const auto materials =
          sl::ModelRecordMaterials(calls.draw, record_frame, model, shape, g, 1);
      if (!materials) {
        Declined("Model::RecordMaterials");
      }
      command_list::Store(entry + 36, *materials);
    } else {
      const uint32_t our_list =
          draws::cars::RecordPartGroup(model, shape, groups[g], object, lights);
      const auto marker = sl::RecordSceneListMarker(our_list);
      if (!marker) {
        Declined("Model::Draw's marker");
      }
      command_list::OpenChunk(list);
      entry = Take(list, 1);
      command_list::CloseChunk(list);
      command_list::StoreU16(entry + 2, 4);
      command_list::Store(entry + 4, *marker);
    }
    draw.r3 = calls.draw.submit(calls.draw.user, entry, groups[g].key, depth, frame, lrs[g]);
    draw.queued = true;
  }
  if (int32_t(depth_too) == 0) {
    return draw;
  }
  // The depth entry, the replay's: the object's constants and the shape's
  // depth recording.
  if (!constants) {
    record_object(0, 0);
  }
  command_list::OpenChunk(list);
  const uint32_t entry = Take(list, 2);
  command_list::CloseChunk(list);
  if (models::MaterialCount(model, shape, 0) == 0) {
    draw.queued = false;
    draw.r3 = 0;
    return draw;
  }
  command_list::StoreU16(entry + 2, 3);
  command_list::Store(entry + 4, *constants);
  command_list::StoreU16(entry + 18, 4);
  const auto depth_chunk = sl::RecordShapeDepth(model, shape, 0, 0, 0);
  if (!depth_chunk) {
    Declined("Model::RecordShapeDepth");
  }
  command_list::Store(entry + 20, *depth_chunk);
  draw.r3 = calls.draw.submit(calls.draw.user, entry, G::key_depth(), SlotDepth(*constants),
                              frame, 0x820D06E4);
  draw.queued = true;
  return draw;
}

}  // namespace

std::optional<Draw> ModelDraw(const Calls& calls, uint32_t stack, uint32_t model,
                              uint32_t view_projection, uint32_t world, uint32_t shape,
                              uint32_t depth_too, uint32_t caller_r24) {
  ITC_NATIVE_RUNNING("sub_820D04E8 Model::Draw");
  bool taken = false;
  auto ours = ModelDrawOurs(calls, stack, model, view_projection, world, shape, depth_too,
                            caller_r24, taken);
  if (taken) {
    return ours;
  }
  return ModelDrawRecorded(calls, stack, model, view_projection, world, shape, depth_too,
                           caller_r24);
}

// --- CarPart::Draw ---

std::optional<Draw> CarPartDraw(const Calls& calls, uint32_t stack, uint32_t part,
                                uint32_t view_projection, uint32_t world, uint32_t r6,
                                uint32_t r7, uint32_t caller_r24, uint32_t caller_r28) {
  ITC_NATIVE_RUNNING("sub_820D06F0 CarPart::Draw");
  const schema::CarPart record(part);
  // The record's model and shape, read through its host owner (a scene
  // object's point block) looked up once.
  const OwnedWords words(part);
  const uint32_t model = words.Load(record.model_address());
  if (model == 0) {
    Draw draw;
    draw.r3 = 0;
    return draw;
  }
  const uint32_t shape = words.Load(record.shape_address());
  if (int32_t(r7) == 0) {
    return ModelDraw(calls, stack, model, view_projection, world, shape, r6, caller_r24);
  }
  // Model::DrawShapeDepth(model, r4, r5, shape, 0, 0, 0): what its
  // recorder's wrapper keeps is the return address 0x82596D9C and r24-r31 =
  // r9, r8, r7, r6, r28, r3, r5, r4 at its entry.
  const std::array<uint32_t, 9> context = {0x82596D9C, 0, 0, 0, shape, caller_r28,
                                           model,      world, view_projection};
  const uint32_t frame = stack - kDrawShapeDepthFrame;
  const auto depth = sl::DrawShapeDepth(model, view_projection, world, shape, 0, 0, 0,
                                        frame, context);
  if (!depth) {
    return std::nullopt;
  }
  Frame(stack, kDrawShapeDepthFrame);  // its back chain, as its stwu
  Draw draw;
  if (!depth->submit) {
    draw.r3 = depth->r3;
    return draw;
  }
  draw.r3 = calls.draw.submit(calls.draw.user, depth->entry, depth->key, depth->depth, frame,
                              0x82596E60);
  draw.queued = true;
  return draw;
}

// --- SceneModel::IsNearPlayerHeight ---

uint32_t SceneModelIsNearPlayerHeight(const Calls& calls, uint32_t stack,
                                      uint32_t pass, uint32_t position) {
  ITC_NATIVE_RUNNING("sub_820DAB58 SceneModel::IsNearPlayerHeight");
  static_cast<void>(calls);  // (its memcpy's original no longer needed)
  constexpr uint32_t kHeightApart = 0x82002DF4;
  const uint32_t frame = Frame(stack, kNearPlayerHeightFrame);
  if (vehicle_accessors::VehicleGet(0) == 0) {
    return 1;
  }
  const uint32_t index = guest::LoadU32(pass + 0);
  uint32_t player = 0;
  if (index == 2) {
    player = 1;
  } else if (index >= 4) {
    return 1;
  } else {
    const schema::RaceData race = schema::RaceStatesGlobals::race_data();
    if (int32_t(race.kind()) == 6 && int32_t(race.added_count()) == 2) {
      player = schema::RaceUpdateGlobals::followed() == 0 ? 1 : 0;
    }
  }
  const uint32_t vehicle = track_zones::RacersVehicle(player);
  if (vehicle == 0) {
    return 1;
  }
  const float zero = guest::LoadFloat(kZero);
  guest::StoreFloat(frame + 80, zero);
  guest::StoreFloat(frame + 84, zero);
  guest::StoreFloat(frame + 88, zero);
  guest::StoreFloat(frame + 92, guest::LoadFloat(kOne));
  // memcpy (0x820DAC1C) of the vehicle's +3312 into the frame's +96: the
  // vehicle's host struct's 16 f32 fields (host order) stored as the guest's
  // words, what the copy through its handle gave.
  {
    const schema::VehicleData* h = car_physics::HVehicle(vehicle);
    uint32_t words[16];
    std::memcpy(words, &h->matrix_3312_m00, sizeof(words));
    guest::StoreWords(frame + 96, 16, words);
  }
  debug::Vec4Transform(frame + 80, frame + 96, frame + 80);
  const double y = Lfs(frame + 84);
  const double apart =
      std::fabs(double(float(y - double(schema::NearHeightPosition(position).y()))));
  if (apart > Lfs(kHeightApart)) {
    return 0;
  }
  return 1;
}

}  // namespace car_draw
