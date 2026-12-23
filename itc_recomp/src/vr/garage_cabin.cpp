#include "vr/garage_cabin.h"

#include <algorithm>
#include <map>

#include "base/log.h"
#include "car_models/load_slots.h"
#include "car_models/parts.h"
#include "guest.h"
#include "models/part_model.h"
#include "schema/car_models.h"
#include "schema/material_passes.h"
#include "schema/models.h"
#include "schema/scene_loaders.h"
#include "vr/vr.h"

namespace vr {
namespace {

// The cabin among an interior's six parts, and the garage's files for a car (sets of 226 from 891).
constexpr uint32_t kCabinPart = 2, kWheelPart = 5, kGarageFiles = 226, kFirstGarageFile = 891, kInteriorFile = 219;
// The body's parts: the slot each takes among the Interior's six, its first file and how many there are
// (CarParts::SlotOf's), and its shape's name's start.
struct BodyPart {
  uint32_t slot, file, count;
  const char* shape;
};
constexpr BodyPart kBody[] = {{0, 192, 1, "cpmg"}, {1, 193, 6, "fnmg"}, {3, 199, 10, "enmg"}};

// How bright a car's cockpit cabin is against its garage's, whose texture is painted lighter: by its
// block and the interior color chosen (tools/measure_garage_cabins.py prints them).
constexpr int kCars = 45, kColors = 6;
constexpr float kBrightness[kCars][kColors] = {
    {0.30f, 0.35f, 0.45f, 0.47f, 0.26f, 0.27f},
    {0.37f, 0.36f, 0.38f, 0.39f, 0.37f, 0.37f},
    {0.57f, 0.58f, 0.58f, 0.57f, 0.58f, 0.58f},
    {0.31f, 0.31f, 0.32f, 0.31f, 0.31f, 0.32f},
    {0.34f, 0.34f, 0.34f, 0.35f, 0.33f, 0.34f},
    {0.35f, 0.35f, 0.38f, 0.34f, 0.35f, 0.34f},
    {0.24f, 0.24f, 0.24f, 0.24f, 0.24f, 0.24f},
    {0.98f, 0.98f, 0.98f, 0.98f, 0.98f, 0.98f},
    {0.79f, 0.82f, 0.81f, 0.80f, 0.79f, 0.81f},
    {0.48f, 0.48f, 0.48f, 0.48f, 0.48f, 0.48f},
    {0.81f, 0.80f, 0.80f, 0.80f, 0.80f, 0.80f},
    {0.33f, 0.32f, 0.32f, 0.32f, 0.31f, 0.33f},
    {0.39f, 0.28f, 0.28f, 0.28f, 0.28f, 0.28f},
    {0.72f, 0.72f, 0.73f, 0.72f, 0.73f, 0.73f},
    {0.49f, 0.49f, 0.49f, 0.49f, 0.50f, 0.50f},
    {0.40f, 0.39f, 0.39f, 0.39f, 0.39f, 0.39f},
    {0.93f, 0.68f, 0.70f, 0.69f, 0.71f, 0.70f},
    {1.00f, 1.00f, 0.99f, 1.00f, 1.00f, 1.00f},
    {0.51f, 0.51f, 0.51f, 0.51f, 0.51f, 0.51f},
    {1.00f, 1.00f, 1.00f, 1.00f, 1.00f, 1.00f},
    {0.34f, 0.46f, 0.46f, 0.46f, 0.46f, 0.46f},
    {0.54f, 0.54f, 0.54f, 0.54f, 0.54f, 0.54f},
    {0.34f, 0.46f, 0.46f, 0.46f, 0.46f, 0.46f},
    {0.54f, 0.54f, 0.54f, 0.54f, 0.54f, 0.54f},
    {0.96f, 0.96f, 0.96f, 0.96f, 0.96f, 0.96f},
    {0.51f, 0.51f, 0.51f, 0.51f, 0.51f, 0.51f},
    {0.25f, 0.25f, 0.25f, 0.25f, 0.25f, 0.25f},
    {0.30f, 0.30f, 0.30f, 0.30f, 0.30f, 0.30f},
    {0.30f, 0.30f, 0.30f, 0.30f, 0.30f, 0.30f},
    {1.00f, 1.00f, 1.00f, 1.00f, 1.00f, 1.00f},
    {1.00f, 1.00f, 1.00f, 1.00f, 1.00f, 1.00f},
    {1.00f, 1.00f, 1.00f, 1.00f, 1.00f, 1.00f},
    {0.72f, 0.72f, 0.72f, 0.72f, 0.72f, 0.72f},
    {0.35f, 0.35f, 0.35f, 0.35f, 0.35f, 0.35f},
    {0.26f, 0.26f, 0.26f, 0.26f, 0.26f, 0.26f},
    {0.10f, 0.10f, 0.10f, 0.10f, 0.10f, 0.10f},
    {0.31f, 0.31f, 0.31f, 0.31f, 0.31f, 0.31f},
    {0.79f, 0.79f, 0.79f, 0.79f, 0.79f, 0.79f},
    {0.34f, 0.34f, 0.34f, 0.34f, 0.34f, 0.34f},
    {1.00f, 1.00f, 1.00f, 1.00f, 1.00f, 1.00f},
    {0.10f, 0.10f, 0.10f, 0.10f, 0.10f, 0.10f},
    {0.34f, 0.34f, 0.34f, 0.34f, 0.34f, 0.34f},
    {0.34f, 0.34f, 0.34f, 0.34f, 0.34f, 0.34f},
    {1.00f, 1.00f, 1.00f, 1.00f, 1.00f, 1.00f},
    {0.46f, 0.46f, 0.46f, 0.46f, 0.46f, 0.46f},
};

// A cockpit's: an Interior of our own, whose slots and models hold the garage's parts, so the game's
// callback for an interior's parts (Interior::OnPartLoaded) sets the models up.
struct Cabin {
  uint32_t interior = 0;
  uint32_t points = 0;  // the point block it's drawn with, 0 until it's all there
  uint32_t wheel = 0;   // the steering wheels' model, 0 until it's there
  GarageParts body;     // kBody's
  uint32_t slot(uint32_t part = kCabinPart) const {
    return schema::Interior(interior).part_slots_address() + 24 * part;
  }
  uint32_t model(uint32_t part = kCabinPart) const {
    return schema::Interior(interior).part_models_address() + 464 * part;
  }
};
constexpr uint32_t kSlots[] = {kCabinPart, kWheelPart, kBody[0].slot, kBody[1].slot, kBody[2].slot};
// The game's thread's, but for the loader's callback, which only writes the Interior.
std::map<uint32_t, Cabin> g_cabins;  // by cockpit
uint32_t g_choices[3] = {};          // kBody's: which of each part's files

// The model's shape whose name starts with `name`, -1 for none.
int32_t ShapeNamed(uint32_t model, const char* name) {
  const uint32_t shapes = schema::Model(model).shapes().address;
  for (uint32_t i = 0; i < schema::PartModel(model).shape_count(); i++) {
    bool same = true;
    for (uint32_t c = 0; name[c] && same; c++) {
      same = guest::LoadU8(shapes + schema::ModelShape::kSize * i + c) == uint8_t(name[c]);
    }
    if (same) {
      return int32_t(i);
    }
  }
  return -1;
}

}  // namespace

void SetGarageParts(uint32_t fenders, uint32_t engine) {
  g_choices[1] = fenders;
  g_choices[2] = engine;
}

void LoadGarageCabin(uint32_t cockpit, uint32_t block, uint32_t pcr, const archive::LoadCall& load) {
  Cabin& cabin = g_cabins[cockpit];
  cabin.points = 0;
  cabin.body = {};
  if (!cabin.interior) {
    cabin.interior = schema::Interior::New().address;
    for (const uint32_t part : kSlots) {
      if (!models::PartModelConstruct(cabin.model(part))) {
        ITC_LOG_WARN("vr: the garage's parts: no model made for one");
        g_cabins.erase(cockpit);
        return;
      }
    }
  }
  const uint32_t files = kFirstGarageFile + kGarageFiles * block;
  for (const uint32_t part : kSlots) {
    car_models::LoadSlotReset(cabin.slot(part));
  }
  car_models::LoadSlotLoad(schema::Cockpit(cockpit).xpr_slots_address() + 24, files, cockpit,
                           car_models::kOnCockpitPartLoaded, pcr, load);
  for (const uint32_t part : {kCabinPart, kWheelPart}) {
    car_models::LoadSlotLoadShared(cabin.slot(part), files + kInteriorFile + part, cabin.interior,
                                   car_models::kOnInteriorPartLoaded, load);
  }
  for (uint32_t i = 0; i < 3; i++) {
    const BodyPart& part = kBody[i];
    const uint32_t choice = g_choices[i] < part.count ? g_choices[i] : 0;
    car_models::LoadSlotLoadShared(cabin.slot(part.slot), files + part.file + choice, cabin.interior,
                                   car_models::kOnInteriorPartLoaded, load);
  }
}

void ReleaseGarageCabin(uint32_t cockpit) {
  if (const auto it = g_cabins.find(cockpit); it != g_cabins.end()) {
    it->second.points = 0;
    it->second.body = {};
    for (const uint32_t part : kSlots) {
      car_models::LoadSlotReset(it->second.slot(part));
    }
  }
}

bool GarageCabinLoading(uint32_t cockpit) {
  const auto it = g_cabins.find(cockpit);
  return it != g_cabins.end() && std::any_of(std::begin(kSlots), std::end(kSlots), [&](uint32_t part) {
           return schema::LoadSlot(it->second.slot(part)).state() == 2;
         });
}

void FinishGarageCabin(uint32_t cockpit, uint32_t points, uint32_t provider,
                       uint32_t texture) {
  const auto it = g_cabins.find(cockpit);
  if (it == g_cabins.end() || schema::LoadSlot(it->second.slot()).state() != 3) {
    ITC_LOG_WARN("vr: the garage's cabin isn't there");
    return;
  }
  const uint32_t model = it->second.model();
  schema::Model(model).set_texture_provider(provider);
  schema::PartModel(model).set_category3_texture(texture);
  const schema::Cockpit c(cockpit);
  const uint32_t car = c.car_model<schema::CarModel>().block(), color = c.texture_number();
  const float brightness = car < kCars ? kBrightness[car][color < kColors ? color : 0] : 1.0f;
  const schema::MaterialBlock materials =
      schema::ModelShape(schema::Model(model).shapes().address).materials();
  for (uint32_t j = 0; j < materials.record_count(); j++) {
    const schema::MaterialRecord material(materials.records_address() + 512 * j);
    for (const uint32_t at : {material.color_r_address(), material.color_g_address(),
                              material.color_b_address()}) {
      guest::StoreFloat(at, guest::LoadFloat(at) * brightness);
    }
  }
  ITC_LOG_INFO("vr: the garage's cabin for car {}, color {}: {} as bright", car, color, brightness);
  it->second.points = points;
  const bool wheel = schema::LoadSlot(it->second.slot(kWheelPart)).state() == 3;
  it->second.wheel = wheel ? it->second.model(kWheelPart) : 0;
  if (wheel) {
    schema::Model(it->second.wheel).set_texture_provider(provider);
    schema::PartModel(it->second.wheel).set_category3_texture(texture);
  }
  ITC_LOG_INFO("vr: the garage's steering wheel for car {}: {}", car, wheel ? "there" : "not there");
  for (uint32_t i = 0; i < 3; i++) {
    const uint32_t slot = kBody[i].slot, part = it->second.model(slot);
    const int32_t shape = schema::LoadSlot(it->second.slot(slot)).state() == 3
                              ? ShapeNamed(part, kBody[i].shape) : -1;
    if (shape < 0) {
      ITC_LOG_WARN("vr: the garage's {} {} for car {} isn't there", kBody[i].shape, g_choices[i], car);
      continue;
    }
    schema::Model(part).set_texture_provider(provider);
    schema::PartModel(part).set_category3_texture(texture);
    it->second.body[i] = {part, uint32_t(shape)};
    ITC_LOG_INFO("vr: the garage's {} {} for car {}", kBody[i].shape, g_choices[i], car);
  }
}

GarageParts GarageBody(uint32_t cockpit) {
  const auto it = g_cabins.find(cockpit);
  return it == g_cabins.end() ? GarageParts{} : it->second.body;
}

uint32_t GarageCabin(uint32_t points) {
  if (!CockpitView() || !GarageInterior()) {
    return 0;
  }
  for (const auto& [cockpit, cabin] : g_cabins) {
    if (cabin.points == points) {
      return cabin.model();
    }
  }
  return 0;
}

uint32_t GarageWheel(uint32_t points) {
  if (!CockpitView() || !GarageInterior()) {
    return 0;
  }
  for (const auto& [cockpit, cabin] : g_cabins) {
    if (cabin.points == points) {
      return cabin.wheel;
    }
  }
  return 0;
}

bool IsGarageCabin(uint32_t model) {
  for (const auto& [cockpit, cabin] : g_cabins) {
    if (cabin.points && (cabin.model() == model ||
                         std::any_of(cabin.body.begin(), cabin.body.end(),
                                     [&](const GaragePart& part) { return part.model == model; }))) {
      return true;
    }
  }
  return false;
}

}  // namespace vr
