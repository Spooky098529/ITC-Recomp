// The parking areas' lights for the ray tracing renderer (docs/ray-tracing.md, step 18):
// all that's particular to them is here. An area's lamps are its light files' (as on
// the course), the lit ceiling panels found in its scenery, and the ones listed below,
// where neither has any. RtScene lights the area with them as with any lamps.

#include "native/rt_scene.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <span>

#include "base/log.h"

namespace native {

namespace {

struct Place {
  float x, y, z;
};

// Shiodome's and Kyobashi's (the same garage) elevator hall: its round ceiling lamps
// aren't lit in the scenery.
constexpr Place kElevatorHall[] = {{17.0f, 3.3f, -21.0f}, {21.0f, 3.3f, -21.0f}, {25.0f, 3.3f, -21.0f}};

// Shibuya's, over both rows of cars: the scenery has a few panels at the ramps alone.
constexpr Place kShibuyaRows[] = {
    {-21.0f, 3.6f, -9.0f}, {-14.0f, 3.6f, -9.0f}, {-7.0f, 3.6f, -9.0f}, {0.0f, 3.6f, -9.0f},
    {7.0f, 3.6f, -9.0f},   {14.0f, 3.6f, -9.0f},  {21.0f, 3.6f, -9.0f}, {-21.0f, 3.6f, 9.0f},
    {-14.0f, 3.6f, 9.0f},  {-7.0f, 3.6f, 9.0f},   {0.0f, 3.6f, 9.0f},   {7.0f, 3.6f, 9.0f},
    {14.0f, 3.6f, 9.0f},   {21.0f, 3.6f, 9.0f},
};

// Brightnesses are shares of a street lamp's, by eye.
struct Area {
  const char* name;
  float files;   // times the light files' lamps
  float panels;  // a square meter of ceiling panel
  std::span<const Place> lamps;
  float lamp;    // one of `lamps`
};
constexpr Area kAreas[] = {
    {"Shiodome", 1.0f, 0.4f, kElevatorHall, 0.25f},
    {"Kyobashi", 1.0f, 0.4f, kElevatorHall, 0.25f},
    {"Tatsumi", 1.0f, 0.0f, {}, 0.0f},
    // Its lamps are tunnel lamps, low and a few meters apart.
    {"Shibaura", 0.5f, 0.0f, {}, 0.0f},
    {"Shibuya", 1.0f, 0.4f, kShibuyaRows, 0.35f},
    {"Yoyogi", 1.0f, 0.0f, {}, 0.0f},
};

// A panel: flat, white (lit whatever is around it) and facing down, in square meters.
constexpr float kPanelLeast = 0.2f, kPanelMost = 3.0f;

const Area* AreaOf(uint32_t number) {
  return number >= 1 && number <= std::size(kAreas) ? &kAreas[number - 1] : nullptr;
}

}  // namespace

float RtScene::ParkingAreaFileLamps() const {
  const Area* area = AreaOf(parking_area_);
  return area ? area->files : 1.0f;
}

void RtScene::AddParkingAreaLamps(uint32_t id, const Mesh& mesh) {
  const Area* area = AreaOf(parking_area_);
  const auto found = kept_.find(id);
  if (!area || area->panels == 0.0f || !mesh.course || mesh.sky || found == kept_.end()) {
    return;
  }
  const Kept& kept = found->second;
  struct Panel {
    float low[3], high[3], area;
  };
  std::vector<Panel> panels;
  for (const auto& [range, material] : mesh.ranges) {
    for (uint32_t n = range.first; n + 3 <= range.first + range.count && n + 3 <= kept.indices.size(); n += 3) {
      const float* v[3];
      bool white = true;
      for (int k = 0; k < 3 && white; k++) {
        const uint32_t vertex = uint32_t(int32_t(kept.indices[n + k]) + range.base);
        white = vertex < kept.vertices.size() && kept.vertices[vertex].white;
        v[k] = white ? kept.vertices[vertex].position : nullptr;
      }
      if (!white) {
        continue;
      }
      float a[3], b[3];
      for (int k = 0; k < 3; k++) {
        a[k] = v[1][k] - v[0][k];
        b[k] = v[2][k] - v[0][k];
      }
      const float normal[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
      const float length = std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
      if (length < 1e-3f || normal[1] > -0.8f * length) {
        continue;
      }
      Panel panel{{}, {}, length / 2};
      for (int k = 0; k < 3; k++) {
        panel.low[k] = std::min({v[0][k], v[1][k], v[2][k]});
        panel.high[k] = std::max({v[0][k], v[1][k], v[2][k]});
      }
      // One with the panels it touches.
      for (size_t i = 0; i < panels.size();) {
        const Panel& other = panels[i];
        bool touches = true;
        for (int k = 0; k < 3; k++) {
          touches &= panel.low[k] <= other.high[k] + 0.05f && other.low[k] <= panel.high[k] + 0.05f;
        }
        if (!touches) {
          i++;
          continue;
        }
        for (int k = 0; k < 3; k++) {
          panel.low[k] = std::min(panel.low[k], other.low[k]);
          panel.high[k] = std::max(panel.high[k], other.high[k]);
        }
        panel.area += other.area;
        panels[i] = panels.back();
        panels.pop_back();
        i = 0;
      }
      panels.push_back(panel);
    }
  }
  std::vector<Lamp> lamps;
  auto add = [&](float x, float y, float z, float level) {
    lamps.push_back({{x, y, z}, {level, level, level}, true});
  };
  for (const Panel& p : panels) {
    if (p.area >= kPanelLeast && p.area <= kPanelMost) {
      // (Under it, so it doesn't shade itself.)
      add((p.low[0] + p.high[0]) / 2, p.low[1] - 0.1f, (p.low[2] + p.high[2]) / 2, area->panels * p.area);
    }
  }
  if (lamps.empty()) {
    return;  // not the garage's mesh
  }
  const size_t from_panels = lamps.size();
  for (const Place& p : area->lamps) {
    add(p.x, p.y, p.z, area->lamp);
  }
  ITC_LOG_INFO("rt scene: {}: {} lamps from its ceiling panels, {} listed", area->name, from_panels,
               area->lamps.size());
  lamps_[id] = std::move(lamps);
  lamps_changed_ = true;
}

}  // namespace native
