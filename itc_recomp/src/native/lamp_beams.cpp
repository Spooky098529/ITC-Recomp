#include "native/lamp_beams.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>

#include "base/log.h"
#include "draws/sprites/sprites.h"
#include "native/generated_camera_relative.h"
#include "native/generated_enhanced_lamp_beams.h"
#include "native/lamp_shadows.h"

namespace native {

namespace {
namespace light = draws::sprites::instance;
// (lamp_glow.vert has the first three too.) A street lamp's glow is 12.5 m wide; the red lights on
// tall buildings' are 2.5, and the tunnels' lamps have none.
constexpr float kStreetLamp = 5.0f;
constexpr float kFade = 150.0f, kFarthest = 220.0f;  // meters: beams fade out between
constexpr float kSame = 1.0f;  // lights nearer than this are one lamp, in two files
}  // namespace

void LampBeams::MeshMade(uint32_t mesh, const uint8_t* vertices, uint32_t bytes, uint32_t stride,
                         uint32_t index_bytes) {
  if (index_bytes || stride != light::kStride) {
    return;
  }
  std::vector<Lamp>& lamps = files_[mesh];
  lamps.clear();
  changed_ = true;
  for (uint32_t at = 0; at + stride <= bytes; at += stride) {
    float size;
    Lamp lamp;
    std::memcpy(&size, vertices + at + light::kSize, sizeof(size));
    std::memcpy(lamp.position, vertices + at + light::kPosition, sizeof(lamp.position));
    std::memcpy(lamp.color, vertices + at + light::kColor, sizeof(lamp.color));
    lamp.tunnel = size == 0.0f;
    if ((lamp.tunnel || size > kStreetLamp) && std::isfinite(lamp.position[0] + lamp.position[1] + lamp.position[2])) {
      for (float& c : lamp.color) {
        c /= 255.0f;
      }
      lamps.push_back(lamp);
    }
  }
}

void LampBeams::MeshDropped(uint32_t mesh) { changed_ |= files_.erase(mesh) != 0; }

const std::vector<LampBeams::Lamp>& LampBeams::Lamps() {
  if (changed_) {
    changed_ = false;
    version_++;
    lamps_.clear();
    std::unordered_map<uint64_t, std::vector<uint32_t>> squares;  // of kSame, by x and z
    for (const auto& [mesh, lamps] : files_) {
      for (const Lamp& lamp : lamps) {
        const int32_t x = int32_t(std::floor(lamp.position[0] / kSame)),
                      z = int32_t(std::floor(lamp.position[2] / kSame));
        auto key = [](int32_t a, int32_t b) { return uint64_t(uint32_t(a)) << 32 | uint32_t(b); };
        bool same = false;
        for (int n = 0; n < 9 && !same; n++) {
          const auto near = squares.find(key(x + n % 3 - 1, z + n / 3 - 1));
          same = near != squares.end() &&
                 std::any_of(near->second.begin(), near->second.end(), [&](uint32_t other) {
                   const float* o = lamps_[other].position;
                   return std::hypot(lamp.position[0] - o[0], lamp.position[1] - o[1],
                                     lamp.position[2] - o[2]) < kSame;
                 });
        }
        if (!same) {
          squares[key(x, z)].push_back(uint32_t(lamps_.size()));
          lamps_.push_back(lamp);
        }
      }
    }
    ITC_LOG_INFO("native renderer: {} lamps, {} of them in tunnels", lamps_.size(),
                 std::count_if(lamps_.begin(), lamps_.end(), [](const Lamp& l) { return l.tunnel; }));
  }
  return lamps_;
}

bool LampBeams::Describe(const double eye[3], const LampShadows& shadows, gpu::Backend::BeamRun& run) {
  near_.clear();
  for (const Lamp& lamp : Lamps()) {
    if (lamp.tunnel) {
      continue;
    }
    gpu::Backend::BeamLamp to;
    float squared = 0.0f;
    for (int i = 0; i < 3; i++) {
      to.place[i] = float(double(lamp.position[i]) - eye[i]);
      to.color[i] = lamp.color[i];
      squared += to.place[i] * to.place[i];
    }
    if (squared < kFarthest * kFarthest) {
      const float t = std::clamp((std::sqrt(squared) - kFade) / (kFarthest - kFade), 0.0f, 1.0f);
      to.place[3] = 1.0f - t * t * (3.0f - 2.0f * t);
      to.color[3] = shadows.Maps(size_t(&lamp - lamps_.data()));
      near_.push_back(to);
    }
  }
  if (near_.size() > gpu::Backend::kMostBeams) {
    std::nth_element(near_.begin(), near_.begin() + gpu::Backend::kMostBeams, near_.end(),
                     [](const auto& a, const auto& b) { return a.place[3] > b.place[3]; });
    near_.resize(gpu::Backend::kMostBeams);
  }
  run.lamps = near_.data();
  run.lamp_count = uint32_t(near_.size());
  return !near_.empty();
}

gpu::Shader* LampBeams::GlowShader(const draws::Draw& draw) {
  if (draw.program != draws::Program::kSprites ||
      draw.variant != draws::sprites::kProgramBillboard) {
    return nullptr;
  }
  if (!glow_made_) {
    glow_made_ = true;
    using gpu::Format;
    gpu::ShaderDesc desc;
    desc.stage = gpu::ShaderStage::kVertex;
    desc.spirv = k_enhanced_lamp_glow_vert;
    desc.spirv_words = std::size(k_enhanced_lamp_glow_vert);
    if (draws::camera_relative::PreciseVertices()) {
      desc.spirv = camera_relative::k_lamp_glow_vert;
      desc.spirv_words = std::size(camera_relative::k_lamp_glow_vert);
    }
    desc.bindings = {{0, light::kStride, true}};
    desc.attributes = {{0, 0, Format::kR32G32B32A32Float, light::kPosition},
                       {1, 0, Format::kR32G32B32A32Float, light::kColor},
                       {2, 0, Format::kR32G32Float, light::kSize}};
    glow_ = backend_.CreateShader(desc);
    if (!glow_) {
      ITC_LOG_ERROR("native renderer: the lamps' glow shader wasn't made: they stay as they were");
    }
  }
  return glow_;
}

}  // namespace native
