#include "mods/scene.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace mods::scene {
namespace {

using Point = std::array<float, 3>;

struct Bounds {
  Point low, high;

  bool Touches(const float box_low[3], const float box_high[3]) const {
    for (int k = 0; k < 3; k++) {
      if (!(low[k] <= box_high[k] && high[k] >= box_low[k])) {
        return false;
      }
    }
    return true;
  }
  void Add(const Point& p) {
    for (int k = 0; k < 3; k++) {
      low[k] = std::min(low[k], p[k]);
      high[k] = std::max(high[k], p[k]);
    }
  }
};

struct Mesh {
  Bounds bounds;  // of all its vertices
  std::vector<Point> points;
  std::vector<uint32_t> indices;  // three a triangle, all inside points
};
std::unordered_map<const void*, Mesh> g_meshes;

}  // namespace

void Keep(const void* key, std::span<const uint8_t> vertices, uint32_t stride, uint32_t count,
          std::span<const uint32_t> indices) {
  if (!g_kept || count == 0) {
    return;
  }
  Mesh mesh;
  mesh.points.resize(count);
  for (uint32_t i = 0; i < count; i++) {
    std::memcpy(mesh.points[i].data(), vertices.data() + size_t(i) * stride, sizeof(Point));
  }
  mesh.bounds = {mesh.points[0], mesh.points[0]};
  for (const Point& p : mesh.points) {
    mesh.bounds.Add(p);
  }
  mesh.indices.reserve(indices.size());
  for (size_t i = 0; i + 3 <= indices.size(); i += 3) {
    if (indices[i] < count && indices[i + 1] < count && indices[i + 2] < count) {
      mesh.indices.insert(mesh.indices.end(), &indices[i], &indices[i] + 3);
    }
  }
  g_meshes[key] = std::move(mesh);
}

void Drop(const void* key) { g_meshes.erase(key); }

uint32_t Near(const float low[3], const float high[3], Triangle* triangles, uint32_t most) {
  uint32_t found = 0;
  for (const auto& [key, mesh] : g_meshes) {
    if (!mesh.bounds.Touches(low, high)) {
      continue;
    }
    for (size_t i = 0; i < mesh.indices.size(); i += 3) {
      const Point& a = mesh.points[mesh.indices[i]];
      Bounds bounds = {a, a};
      bounds.Add(mesh.points[mesh.indices[i + 1]]);
      bounds.Add(mesh.points[mesh.indices[i + 2]]);
      if (!bounds.Touches(low, high)) {
        continue;
      }
      if (found == most) {
        return found;
      }
      for (int c = 0; c < 3; c++) {
        std::memcpy(triangles[found].corners[c], mesh.points[mesh.indices[i + c]].data(), sizeof(Point));
      }
      found++;
    }
  }
  return found;
}

}  // namespace mods::scene
