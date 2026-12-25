// The scene's geometry as triangles, for mods (ItcModApi's get_scene): a copy of
// the positions the course's meshes are made from (draws/course_meshes.cpp), kept
// only when a mod asked for it as it started. Logic thread.

#pragma once

#include <cstdint>
#include <span>

namespace mods::scene {

inline bool g_kept = false;  // a mod asked (keep_scene)

struct Triangle {
  float corners[3][3];
};

// A mesh made, known by `key`: `count` vertices of `stride` bytes, each starting
// with its x, y and z.
void Keep(const void* key, std::span<const uint8_t> vertices, uint32_t stride, uint32_t count,
          std::span<const uint32_t> indices);
// Its mesh destroyed.
void Drop(const void* key);

// The triangles whose bounds touch the box, at most `most`: how many.
uint32_t Near(const float low[3], const float high[3], Triangle* triangles, uint32_t most);

}  // namespace mods::scene
