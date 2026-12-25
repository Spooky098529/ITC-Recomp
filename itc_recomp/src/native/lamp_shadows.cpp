#include "native/lamp_shadows.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

#include "draws/course.h"

namespace native {

namespace {
constexpr float kFarthest = 250.0f;  // meters from the eye: no lamp past it has a map
constexpr float kAround = 80.0f;     // how far to the side of a lamp its map is drawn
constexpr float kBelow = 60.0f;      // and how far down
constexpr float kNearCar = 45.0f;    // a lamp this near a car has the cars' map
constexpr float kNearCarTunnel = 22.0f;  // a tunnel's: lower, so its light ends sooner
uint64_t Key(const draws::Draw& d) { return uint64_t(d.mesh) << 32 | d.first_index; }
}  // namespace

void LampShadows::MeshMade(uint32_t mesh, const uint8_t* vertices, uint32_t bytes, uint32_t stride,
                           const uint8_t* indices, uint32_t index_bytes, bool index_32bit) {
  if (stride != draws::course::vertex::kBaseStride || !index_bytes) {
    return;
  }
  MeshDropped(mesh);
  Kept& kept = kept_[mesh];
  kept.places.resize(bytes / stride * 3);
  for (size_t n = 0; n < kept.places.size() / 3; n++) {
    std::memcpy(&kept.places[n * 3], vertices + n * stride, 12);
  }
  kept.indices.resize(index_bytes / 4);  // (`index_bytes`: as 32-bit ones, whichever they are)
  for (size_t n = 0; n < kept.indices.size(); n++) {
    if (index_32bit) {
      std::memcpy(&kept.indices[n], indices + n * 4, 4);
    } else {
      uint16_t index;
      std::memcpy(&index, indices + n * 2, 2);
      kept.indices[n] = index;
    }
  }
}

void LampShadows::IndicesChanged(uint32_t mesh, uint32_t offset, const uint8_t* bytes,
                                 uint32_t size) {
  const auto kept = kept_.find(mesh);
  if (kept == kept_.end() || size_t(offset) + size > kept->second.indices.size() * 4) {
    return;
  }
  std::memcpy(reinterpret_cast<uint8_t*>(kept->second.indices.data()) + offset, bytes, size);
  // The pieces in there are others now: found again as they're drawn.
  all_stale_ |= std::erase_if(pieces_, [&](const auto& p) {
                  const draws::Draw& d = p.second.draw;
                  return d.mesh == mesh && d.first_index < (offset + size) / 4 &&
                         d.first_index + d.index_count > offset / 4;
                }) != 0;
  fresh_.clear();
}

void LampShadows::MeshDropped(uint32_t mesh) {
  if (kept_.erase(mesh)) {
    all_stale_ |= std::erase_if(pieces_, [&](const auto& p) { return p.second.draw.mesh == mesh; }) != 0;
    fresh_.clear();
  }
}

void LampShadows::AddCourse(const draws::Draw& d) {
  auto [it, added] = pieces_.try_emplace(Key(d));
  if (!added && it->second.draw.index_count == d.index_count) {
    return;
  }
  Piece& piece = it->second;
  piece.draw = d;
  std::fill_n(piece.low, 3, std::numeric_limits<float>::max());
  std::fill_n(piece.high, 3, std::numeric_limits<float>::lowest());
  if (const auto kept = kept_.find(d.mesh); kept != kept_.end()) {
    const Kept& k = kept->second;
    const size_t end = std::min(size_t(d.first_index) + d.index_count, k.indices.size());
    for (size_t n = d.first_index; n < end; n++) {
      const size_t at = (size_t(k.indices[n]) + size_t(int64_t(d.base_vertex))) * 3;
      for (int i = 0; i < 3 && at + 3 <= k.places.size(); i++) {
        piece.low[i] = std::min(piece.low[i], k.places[at + i]);
        piece.high[i] = std::max(piece.high[i], k.places[at + i]);
      }
    }
  }
  fresh_.push_back(&piece);  // (the map's elements don't move)
}

bool LampShadows::Reaches(const Piece& p, const LampBeams::Lamp& lamp) const {
  const float* at = lamp.position;
  return p.low[0] < at[0] + kAround && p.high[0] > at[0] - kAround && p.low[2] < at[2] + kAround &&
         p.high[2] > at[2] - kAround && p.low[1] < at[1] && p.high[1] > at[1] - kBelow;
}

bool LampShadows::AddPiece(const Piece& piece, const Find& find,
                           std::vector<gpu::Backend::UpscalePart>& to) {
  gpu::Backend::UpscalePart part = find(piece.draw);
  if (!part.vertices || !part.indices) {
    return false;
  }
  part.first_index = piece.draw.first_index;
  part.index_count = piece.draw.index_count;
  part.base_vertex = piece.draw.base_vertex;
  part.to_clip[0] = part.to_clip[5] = part.to_clip[10] = part.to_clip[15] = 1.0f;
  to.push_back(part);
  return true;
}

void LampShadows::CourseNear(const float from_camera[3], const draws::camera_relative::Camera& from,
                             float reach, const Find& find,
                             std::vector<gpu::Backend::UpscalePart>& to) const {
  const float place[3] = {float(from_camera[0] + from.x), float(from_camera[1] + from.y),
                          float(from_camera[2] + from.z)};
  for (const auto& [key, piece] : pieces_) {
    float distance2 = 0.0f;
    for (int i = 0; i < 3; i++) {
      const float off = place[i] - std::clamp(place[i], piece.low[i], std::max(piece.low[i], piece.high[i]));
      distance2 += off * off;
    }
    if (distance2 < reach * reach && AddPiece(piece, find, to)) {
      float* const at = &to.back().to_clip[12];
      at[0] = float(-from.x), at[1] = float(-from.y), at[2] = float(-from.z);
    }
  }
}

void LampShadows::Build(LampBeams& all, const float eye[3],
                        const draws::camera_relative::Camera& from,
                        const std::vector<gpu::Backend::UpscalePart>& cars, const Find& find) {
  using Backend = gpu::Backend;
  const std::vector<LampBeams::Lamp>& lamps = all.Lamps();
  if (version_ != all.version()) {
    version_ = all.version();
    std::fill(std::begin(slots_), std::end(slots_), Slot{});
  }
  maps_.assign(lamps.size(), 0.0f);
  near_.clear();
  near_cars_.clear();
  for (uint32_t n = 0; n < lamps.size(); n++) {
    const auto lamp = draws::camera_relative::Relative(lamps[n].position, from);
    const float x = lamp[0] - eye[0], y = lamp[1] - eye[1], z = lamp[2] - eye[2], distance2 = x * x + y * y + z * z;
    if (distance2 >= kFarthest * kFarthest) {
      continue;
    }
    if (!lamps[n].tunnel) {
      near_.emplace_back(distance2, n);
    }
    const float reach = lamps[n].tunnel ? kNearCarTunnel : kNearCar;
    if (std::any_of(cars.begin(), cars.end(), [&](const Backend::UpscalePart& part) {
          const float dx = part.to_clip[12] - lamp[0], dz = part.to_clip[14] - lamp[2];
          return dx * dx + dz * dz < reach * reach;
        })) {
      near_cars_.emplace_back(distance2, n);
    }
  }
  std::sort(near_.begin(), near_.end());
  near_.resize(std::min(near_.size(), size_t(Backend::kCourseMaps)));
  // The course's maps: a lamp keeps its own while it's one of the nearest.
  std::unordered_map<int64_t, Slot*> held;
  std::vector<Slot*> free;
  for (Slot& slot : slots_) {
    const bool wanted = slot.lamp >= 0 && std::any_of(near_.begin(), near_.end(), [&](const auto& n) {
                          return int64_t(n.second) == slot.lamp;
                        });
    if (!wanted) {
      slot = Slot{};
      free.push_back(&slot);
      continue;
    }
    held[slot.lamp] = &slot;
    slot.stale |= all_stale_ || std::any_of(fresh_.begin(), fresh_.end(), [&](const Piece* p) {
                    return Reaches(*p, lamps[size_t(slot.lamp)]);
                  });
  }
  all_stale_ = false;
  fresh_.clear();
  std::vector<Backend::ShadowMap> course, car_maps;
  std::vector<std::vector<Backend::UpscalePart>> parts;
  parts.reserve(Backend::kCourseMapsAFrame);
  for (const auto& [distance2, n] : near_) {
    Slot*& slot = held[n];
    if (!slot) {
      slot = free.back();
      free.pop_back();
      slot->lamp = n;
    }
    if (slot->stale && course.size() < Backend::kCourseMapsAFrame) {
      std::vector<Backend::UpscalePart>& to = parts.emplace_back();
      for (const auto& [key, piece] : pieces_) {
        if (!Reaches(piece, lamps[n])) {
          continue;
        }
        AddPiece(piece, find, to);
      }
      const float* at = lamps[n].position;  // (the world's, as the course's vertices)
      course.push_back({{at[0], at[1], at[2]}, uint32_t(slot - slots_), to.data(), uint32_t(to.size())});
      slot->drawn = true;
      slot->stale = false;
    }
    if (slot->drawn) {
      maps_[n] = float(slot - slots_ + 1);
    }
  }
  // The cars', for the nearest lamps with one near.
  std::sort(near_cars_.begin(), near_cars_.end());
  near_cars_.resize(std::min(near_cars_.size(), size_t(Backend::kCarMaps)));
  for (const auto& [distance2, n] : near_cars_) {
    const auto at = draws::camera_relative::Relative(lamps[n].position, from);  // (as the cars)
    const uint32_t layer = uint32_t(car_maps.size());
    car_maps.push_back({{at[0], at[1], at[2]}, layer, cars.data(), uint32_t(cars.size())});
    maps_[n] += 256.0f * float(layer + 1);
  }
  if (!backend_.DrawLampShadows(course.data(), uint32_t(course.size()), car_maps.data(),
                                uint32_t(car_maps.size()))) {
    maps_.clear();
  }
}

}  // namespace native
