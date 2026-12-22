// The car model's release (see car_model.h), call for call as the
// recompiled function.

#include "car_models/car_model.h"

#include "base/flags.h"
#include "base/log.h"
#include "car_models/load_slots.h"
#include "guest.h"
#include "car_models/raster.h"
#include "car_models/vinyl.h"
#include "model_animation/model_animation.h"
#include "models/part_model.h"
#include "native/buffers.h"
#include "schema/car_draw.h"
#include "schema/car_models.h"
#include "schema/scene_loaders.h"
#include "scene_loaders/objects.h"
#include "scene_models/scene_models.h"

#include <cstdlib>

ITC_FLAG_DECLARE(bool, log_stand_decals);

namespace car_models {

namespace {

using schema::CarModel;
using G = schema::CarModelsGlobals;

// The node file's slot, the XPR2s' slots.
uint32_t Slot(const CarModel& car, uint32_t i) {
  return i == 0 ? car.node_file_slot_address() : car.xpr_slots_address() + 24 * (i - 1);
}

void Require(bool done, const char* what) {
  if (!done) {
    ITC_LOG_ERROR("Car models: {} refused after its checks", what);
    std::abort();
  }
}

}  // namespace

bool CarModelReleasable(uint32_t car_model) {
  const CarModel car(car_model);
  uint32_t freed[3] = {};
  for (uint32_t i = 0; i < 3; i++) {
    const uint32_t slot = Slot(car, i);
    if (!LoadSlotReleasable(slot, &freed[i])) {
      return false;
    }
    // Two slots freeing the same pages: the second free would fail.
    for (uint32_t j = 0; j < i; j++) {
      if (freed[i] != 0 && freed[i] == freed[j]) {
        return false;
      }
    }
  }
  // CarModel::Reset's checks hold after the frees as before them (the node
  // values it checks are the ones freed first).
  return scene_loaders::CarModelResettable(car_model);
}

std::optional<uint32_t> CarModelRelease(uint32_t car_model) {
  ITC_NATIVE_RUNNING("sub_820D4508 CarModel::Release");
  if (!CarModelReleasable(car_model)) {
    return std::nullopt;
  }
  const CarModel car(car_model);
  Require(LoadSlotReleaseBuffer(Slot(car, 0)).has_value(), "LoadSlot::ReleaseBuffer");
  Require(model_animation::SkeletonFreeNodeValues(car.skeleton_address()),
          "Skeleton::FreeNodeValues");
  Require(LoadSlotReleaseBuffer(Slot(car, 1)).has_value(), "LoadSlot::ReleaseBuffer");
  Require(LoadSlotReleaseBuffer(Slot(car, 2)).has_value(), "LoadSlot::ReleaseBuffer");
  {
    const uint32_t d = car.unknown_6696();
    const uint32_t c = car.unknown_6692();
    const uint32_t b = car.vinyl_sheet_data();
    const uint32_t a = car.vinyl_sheet();
    DeferRelease(car.first_set().address, a, b, c, d);
  }
  {
    const uint32_t d = car.plate_texture_b_data();
    const uint32_t c = car.plate_texture_b();
    const uint32_t b = car.plate_texture_a_data();
    const uint32_t a = car.plate_texture_a();
    DeferRelease(car.first_set().address, a, b, c, d);
  }
  const auto r3 = scene_loaders::CarModelReset(car_model);
  Require(r3.has_value(), "CarModel::Reset");
  return r3;
}

int64_t CarModelLoadSetA(uint32_t car_model, const archive::LoadCall& load) {
  ITC_NATIVE_RUNNING("sub_820D59D8 CarModel::LoadSetA");
  const CarModel car(car_model);
  car.set_node_file_id(car.block() * 226 + 893);
  car.set_node_file_size(archive::AssetSize(car.node_file_id()));
  int64_t r3 = scene_models::AllocPages(car.node_file_buffer_address(), car.node_file_size());
  if (car.node_file_size() > 0) {
    // The state and request written by Queue before the loader can see the
    // request (archive::LoadMarks).
    r3 = load(car.node_file_id(), car.node_file_buffer(), kOnFileLoaded, car_model,
              {{archive::Mark(car.node_file_state_address(), 2),
                archive::MarkSerial(car.node_file_request_address())}});
  }
  car.set_body_xpr_id(car.block() * 226 + 891);
  car.set_body_xpr_size(archive::AssetSize(car.body_xpr_id()));
  r3 = scene_models::AllocPages(car.body_xpr_buffer_address(), car.body_xpr_size());
  if (car.body_xpr_size() != 0) {
    // The state and request written by Queue before the loader can see the
    // request (archive::LoadMarks).
    r3 = load(car.body_xpr_id(), car.body_xpr_buffer(), kOnFileLoaded, car_model,
              {{archive::Mark(car.body_xpr_state_address(), 2),
                archive::MarkSerial(car.body_xpr_request_address())}});
  } else {
    car.set_body_xpr_state(1);
  }
  return r3;
}

int64_t CarModelLoadSetB(uint32_t car_model, uint32_t pcr,
                          const archive::LoadCall& load) {
  ITC_NATIVE_RUNNING("sub_820D5AC0 CarModel::LoadSetB");
  const CarModel car(car_model);
  LoadSlotLoad(car.node_file_slot_address(), car.block() * 197 + 11063, car_model,
               kOnFileLoadedB, pcr, load);
  const uint32_t block = car.block();
  const uint32_t buffer = G::scene().load_buffer();
  const uint32_t id = block * 197 + 11061;
  car.set_body_xpr_id(id);
  car.set_body_xpr_size(archive::AssetSize(id));
  // The request and state written by Queue before the loader can see the
  // request (archive::LoadMarks).
  const int64_t serial =
      load(id, buffer, kOnFileLoadedB, car_model,
           {{archive::MarkSerial(car.body_xpr_request_address()),
             archive::Mark(car.body_xpr_state_address(), 2)}});
  return serial;
}

int32_t TeamEmblem(uint32_t block) {
  ITC_NATIVE_RUNNING("sub_820D3CF8 TeamEmblem");
  // Blocks 18 to 44; 19 to 23 and 26 have none.
  static constexpr int32_t kEmblems[27] = {179, -1,  -1,  -1,  -1,  -1,  168, 169, -1,
                                           170, 171, 172, 173, 174, 175, 176, 177, 178,
                                           184, 185, 186, 187, 188, 180, 181, 182, 183};
  const uint32_t index = block - 18;
  return index > 26 ? -1 : kEmblems[index];
}

namespace {

// The stickers' eight groups of six records, as LoadDecals goes through them.
constexpr uint32_t kGroups[8] = {1360, 976, 1744, 2128, 3280, 2896, 2512, 592};

// Whether the car has a vinyl layer or a sticker (LoadDecals loads any).
bool HasDecals(uint32_t car_model) {
  const CarModel car(car_model);
  const auto set = [](uint32_t record) {
    return int32_t(schema::CarModelDecalRecord(record).index()) >= 0;
  };
  for (uint32_t i = 0; i < 6; i++) {
    if (set(car.vinyl_layers_address() + 64 * i)) {
      return true;
    }
  }
  for (uint32_t j = 0; j < 48; j++) {
    if (set(car_model + kGroups[j / 6] + 64 * (j % 6))) {
      return true;
    }
  }
  return false;
}

// Whether the carbon bonnet's image is painted on the car's sheet (as the
// body's file loads, and by ReloadDecals).
bool HasCarbonBonnet(uint32_t car_model) {
  return int32_t(CarModel(car_model).extra_image()) == 1;
}

// The car's vinyl sheet, cleared. Not the game's: a car with nothing on it
// gets a 16 x 16 one, as traffic does (TrafficCarLoad). The game
// makes it 1024 x 1024 too and never compresses it: 4 MB of transparent pixels
// sent to the GPU as the car is first drawn.
void MakeSheet(uint32_t car_model, uint32_t stack) {
  const CarModel car(car_model);
  const bool painted = HasDecals(car_model) || HasCarbonBonnet(car_model);
  TextureCreate(kSheetFormat, painted ? G::vinyl_sheet_width() : 16,
                painted ? G::vinyl_sheet_height() : 16, car.vinyl_sheet_address(),
                car.vinyl_sheet_data_address(), stack);
}

}  // namespace

bool SheetWaitsForBonnet(uint32_t car_model) {
  return HasCarbonBonnet(car_model) && !HasDecals(car_model);
}

uint32_t CarModelLoadDecals(uint32_t car_model, const archive::LoadCall& load,
                            bool sheet_waits) {
  ITC_NATIVE_RUNNING("sub_820D5B50 CarModel::LoadDecals");
  const CarModel car(car_model);
  // Not the game's: the loader picks none of these loads until the decals
  // state below is written. The original queued up to 54 and only then wrote
  // the state 2; loads finished before that had their callback's 3 written
  // over (the car never ready), or one finished before the others were
  // queued found none loading and finished the decals early. Never with the
  // 360's DVD (docs/archived_docs/arm-port.md).
  const archive::HoldPicks hold;
  bool asked = false;
  for (uint32_t i = 0; i < 6; i++) {
    const uint32_t slot = car.layer_slots_address() + 48 * i;
    const int32_t index = int32_t(
        schema::CarModelDecalRecord(car.vinyl_layers_address() + 64 * i).index());
    if (index < 0) {
      schema::LoadSlot(slot).set_state(1);
      continue;
    }
    asked = true;
    LoadSlotLoadShared(slot, uint32_t(index + (i < 3 ? 163 : 189)), car_model,
                       kOnDecalLoaded, load);
  }
  for (int32_t j = 47; j >= 0; j--) {
    const schema::CarModelDecalRecord record(car_model + kGroups[j / 6] + 64 * uint32_t(j % 6));
    const uint32_t slot = car.sticker_slots_address() + 48 * uint32_t(j);
    const int32_t index = int32_t(record.index());
    if (index < 0) {
      schema::LoadSlot(slot).set_state(1);
      continue;
    }
    asked = true;
    const uint32_t id = record.region() == 9 ? uint32_t(index) : uint32_t(index + 383);
    LoadSlotLoadShared(slot, id, car_model, kOnDecalLoaded, load);
  }
  if (asked) {
    car.set_decals_state(2);
  } else if (!sheet_waits) {
    car.set_decals_state(3);
  }
  if (ITC_FLAG(log_stand_decals)) {
    int layers = 0, stickers = 0;
    for (uint32_t i = 0; i < 6; i++) {
      layers += schema::LoadSlot(car.layer_slots_address() + 48 * i).state() != 1;
    }
    for (uint32_t j = 0; j < 48; j++) {
      stickers += schema::LoadSlot(car.sticker_slots_address() + 48 * j).state() != 1;
    }
    ITC_LOG_INFO("stand decals: CarModel::LoadDecals car model {:08X} block {} layers {} "
                 "stickers {} state {}",
                 car_model, int32_t(car.block()), layers, stickers, car.decals_state());
  }
  return 1;
}

std::optional<uint32_t> CarModelLoadExterior(uint32_t car_model, uint32_t setup,
                                             uint32_t stack, uint32_t pcr,
                                             const archive::LoadCall& load) {
  ITC_NATIVE_RUNNING("sub_820D5EC8 CarModel::LoadExterior");
  const CarModel car(car_model);
  if (ITC_FLAG(log_stand_decals)) {
    ITC_LOG_INFO("stand decals: CarModel::LoadExterior car model {:08X} from record {:08X}",
                 car_model, setup);
  }
  if (!native::Buffers_Memcpy(car.record_address(), setup, 3696, 0x820D5EF0)) {
    return std::nullopt;
  }
  const uint32_t block = car.block();
  if (int32_t(block) >= 18) {
    const int32_t emblem = TeamEmblem(block);
    if (emblem != -1) {
      car.set_emblem_sticker(uint32_t(emblem));
      car.set_emblem_sticker_region(9);
    }
  }
  MakeSheet(car_model, stack - 112);  // the game makes it before the emblem
  // Not the game's, which leaves such a sheet uncompressed (4 MB, not 1): with
  // a carbon bonnet and no decals the car isn't ready until the body's
  // callback has painted the bonnet and compressed the sheet. The state is
  // written before the loader can see the body's request.
  const bool sheet_waits = SheetWaitsForBonnet(car_model);
  if (sheet_waits) {
    car.set_decals_state(2);
  }
  const uint32_t set = car.first_set().model_set();
  if (set == 0) {
    CarModelLoadSetA(car_model, load);
  } else if (set == 1) {
    CarModelLoadSetB(car_model, pcr, load);
  }
  return CarModelLoadDecals(car_model, load, sheet_waits);
}

uint32_t CarModelReloadDecals(uint32_t car_model, uint32_t stack,
                              const archive::LoadCall& load) {
  ITC_NATIVE_RUNNING("sub_820D5D20 CarModel::ReloadDecals");
  const CarModel car(car_model);
  DeferRelease(car.first_set().address, car.vinyl_sheet(), car.vinyl_sheet_data(),
               car.unknown_6692(), car.unknown_6696());
  car.set_decals_state(0);
  for (uint32_t k = 0; k < 3; k++) {
    LoadSlotReset(car.layer_slots_address() + 48 * k);
  }
  for (uint32_t k = 0; k < 6; k++) {
    LoadSlotReset(car.sticker_slots_address() + 48 * k);
  }
  // (+3724 isn't 1: the adapter's check.)
  const uint32_t block = car.block();
  if (int32_t(block) >= 18) {
    const int32_t emblem = TeamEmblem(block);
    if (emblem != -1) {
      car.set_emblem_sticker(uint32_t(emblem));
      car.set_emblem_sticker_region(9);
    }
  }
  MakeSheet(car_model, stack - 320);
  return CarModelLoadDecals(car_model, load);
}

uint32_t CarModelSetVinylTextures(uint32_t scene_model) {
  ITC_NATIVE_RUNNING("sub_820D5F88 CarModel::SetVinylTextures");
  // r3 is the first set's cockpit body (scene-loaders.toml's Cockpit).
  const schema::Cockpit cockpit(scene_model);
  uint32_t model = cockpit.part_models_address();
  for (int k = 0; k < 6; k++, model += 464) {
    const CarModel car = cockpit.car_model();
    models::PartModelSetVinylTextures(model, car.vinyl_sheet(), car.unknown_6692());
  }
  return model - 464;
}

}  // namespace car_models
