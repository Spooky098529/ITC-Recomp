#include "vr/garage_cabin.h"

#include <algorithm>
#include <cstring>
#include <map>

#include "base/flags.h"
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

ITC_FLAG_INT32(vr_garage_cut, 30, "ITC",
               "With --vr_garage_interior: where the garage's cabin takes over from the cockpit's, in "
               "centimeters behind the car's middle");

namespace vr {
namespace {

// The cabin among an interior's six parts, and the garage's files for a car (sets of 226 from 891).
// The roof is the garage's all along: the cockpit's is black in front. Meters above the floor.
constexpr float kRoof = 0.95f;
constexpr uint32_t kCabinPart = 2, kGarageFiles = 226, kFirstGarageFile = 891, kInteriorFile = 219;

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

// A cockpit's: an Interior of our own, of which only the cabin's slot and model are used, so the game's
// callback for an interior's parts (Interior::OnPartLoaded) sets the model up.
struct Cabin {
  uint32_t interior = 0;
  uint32_t points = 0;  // the point block it's drawn with, 0 until it's all there
  uint32_t slot() const { return schema::Interior(interior).part_slots_address() + 24 * kCabinPart; }
  uint32_t model() const {
    return schema::Interior(interior).part_models_address() + 464 * kCabinPart;
  }
};
// The game's thread's, but for the loader's callback, which only writes the Interior.
std::map<uint32_t, Cabin> g_cabins;      // by cockpit
std::map<uint32_t, bool> g_cut;          // the cut models: whether what's behind the cut is kept

}  // namespace

void LoadGarageCabin(uint32_t cockpit, uint32_t block, uint32_t pcr, const archive::LoadCall& load) {
  Cabin& cabin = g_cabins[cockpit];
  cabin.points = 0;
  if (!cabin.interior) {
    cabin.interior = schema::Interior::New().address;
    if (!models::PartModelConstruct(cabin.model())) {
      ITC_LOG_WARN("vr: the garage's cabin: no model made for it");
      g_cabins.erase(cockpit);
      return;
    }
  }
  const uint32_t files = kFirstGarageFile + kGarageFiles * block;
  car_models::LoadSlotReset(cabin.slot());
  car_models::LoadSlotLoad(schema::Cockpit(cockpit).xpr_slots_address() + 24, files, cockpit,
                           car_models::kOnCockpitPartLoaded, pcr, load);
  car_models::LoadSlotLoadShared(cabin.slot(), files + kInteriorFile + kCabinPart, cabin.interior,
                                 car_models::kOnInteriorPartLoaded, load);
}

void ReleaseGarageCabin(uint32_t cockpit) {
  if (const auto it = g_cabins.find(cockpit); it != g_cabins.end()) {
    it->second.points = 0;
    car_models::LoadSlotReset(it->second.slot());
  }
}

bool GarageCabinLoading(uint32_t cockpit) {
  const auto it = g_cabins.find(cockpit);
  return it != g_cabins.end() && schema::LoadSlot(it->second.slot()).state() == 2;
}

void FinishGarageCabin(uint32_t cockpit, uint32_t points, uint32_t front, uint32_t provider,
                       uint32_t texture) {
  const auto it = g_cabins.find(cockpit);
  if (it == g_cabins.end() || schema::LoadSlot(it->second.slot()).state() != 3) {
    ITC_LOG_WARN("vr: the garage's cabin isn't there");
    g_cut.erase(front);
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
  g_cut[front] = false;
  g_cut[model] = true;
}

uint32_t GarageCabin(uint32_t points) {
  if (!CockpitView()) {
    return 0;
  }
  for (const auto& [cockpit, cabin] : g_cabins) {
    if (cabin.points == points) {
      return cabin.model();
    }
  }
  return 0;
}

bool IsCut(uint32_t model) { return g_cut.contains(model); }

void CutTriangles(uint32_t model, const uint8_t* vertices, uint32_t stride,
                  std::vector<uint32_t>& triangles) {
  const bool behind = g_cut.at(model);
  // Whole triangles, by their middle: the two cabins are nearly the same mesh, so they meet.
  const float cut = -0.01f * float(ITC_FLAG(vr_garage_cut));
  const size_t before = triangles.size();
  float least = 1e9f, most = -1e9f;
  size_t kept = 0;
  for (size_t i = 0; i + 2 < triangles.size(); i += 3) {
    float middle = 0, height = 0;
    for (size_t k = 0; k < 3; k++) {
      float at[2];  // ahead, up
      std::memcpy(at, vertices + size_t(triangles[i + k]) * stride, sizeof(at));
      middle += at[0] / 3;
      height += at[1] / 3;
      least = std::min(least, at[0]);
      most = std::max(most, at[0]);
    }
    if ((middle < cut || height > kRoof) == behind) {
      for (size_t k = 0; k < 3; k++) {
        triangles[kept++] = triangles[i + k];
      }
    }
  }
  triangles.resize(kept);
  ITC_LOG_INFO("vr: the {} cabin's material: {} of {} triangles kept, x {} to {}",
               behind ? "garage's" : "cockpit's", kept / 3, before / 3, least, most);
}

}  // namespace vr
