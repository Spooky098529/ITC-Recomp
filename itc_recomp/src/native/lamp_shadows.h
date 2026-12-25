// The street lamps' shadows (--lamp_shadows, docs/vulkan-enhanced.md): the enhanced renderer's alone.
// Which lamps have a shadow map, and what's drawn into each: the course's solid pieces, kept from
// the draws they were first seen in, once a lamp; and the cars, every frame. Render thread.

#pragma once

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

#include "draws/draws.h"
#include "gpu/backend.h"
#include "native/lamp_beams.h"

namespace native {

class LampShadows {
 public:
  explicit LampShadows(gpu::Backend& backend) : backend_(backend) {}
  // A mesh made, changed or gone: the course's vertices' places and its indices are kept, for how
  // far each piece reaches. `bytes`: of the vertices alone, not the words after them.
  void MeshMade(uint32_t mesh, const uint8_t* vertices, uint32_t bytes, uint32_t stride,
                const uint8_t* indices, uint32_t index_bytes, bool index_32bit);
  void IndicesChanged(uint32_t mesh, uint32_t offset, const uint8_t* bytes, uint32_t size);
  void MeshDropped(uint32_t mesh);
  // A solid course draw of this frame's.
  void AddCourse(const draws::Draw& draw);
  // This frame's maps, before anything that reads them. `cars`: their parts, `to_clip` to the world
  // measured from `from`, as `eye` is.
  using Find = std::function<gpu::Backend::UpscalePart(const draws::Draw& draw)>;
  void Build(LampBeams& lamps, const float eye[3], const draws::camera_relative::Camera& from,
             const std::vector<gpu::Backend::UpscalePart>& cars,
             const Find& find);
  // The course's pieces within `reach` of a place, for a headlight's map: added to `to`, placed
  // from `from` as `place` is.
  void CourseNear(const float place[3], const draws::camera_relative::Camera& from, float reach, const Find& find,
                  std::vector<gpu::Backend::UpscalePart>& to) const;
  // None this frame: all's lit.
  void Skip() { maps_.clear(); }
  bool Any() const { return !maps_.empty(); }
  // A lamp's maps as the shaders take them (lamp_shadows.glsl), by its number in LampBeams::Lamps.
  float Maps(size_t lamp) const { return lamp < maps_.size() ? maps_[lamp] : 0.0f; }

 private:
  struct Kept {
    std::vector<float> places;  // three a vertex
    std::vector<uint32_t> indices;
  };
  struct Piece {
    draws::Draw draw;
    float low[3], high[3];
  };
  struct Slot {
    int64_t lamp = -1;
    bool drawn = false, stale = true;
  };
  static bool AddPiece(const Piece& piece, const Find& find,
                       std::vector<gpu::Backend::UpscalePart>& to);
  bool Reaches(const Piece& piece, const LampBeams::Lamp& lamp) const;

  gpu::Backend& backend_;
  std::unordered_map<uint32_t, Kept> kept_;
  std::unordered_map<uint64_t, Piece> pieces_;  // by mesh and first index
  std::vector<Piece*> fresh_;                   // since the last Build
  bool all_stale_ = false;
  Slot slots_[gpu::Backend::kCourseMaps];
  uint32_t version_ = 0;
  std::vector<float> maps_;  // a lamp each
  std::vector<std::pair<float, uint32_t>> near_, near_cars_;  // squared from the eye, and the lamp
};

}  // namespace native
