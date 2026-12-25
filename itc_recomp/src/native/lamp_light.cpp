#include "native/lamp_light.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>

#include "base/flags.h"
#include "base/log.h"
#include "draws/cars/car.h"
#include "draws/course.h"
#include "native/generated_camera_relative.h"
#include "native/generated_enhanced_lamp_light.h"
#include "native/generated_vr_car_cube.h"

ITC_FLAG_INT32(lamp_light_brightness, 100, "ITC",
               "With --lamp_light: how bright the lamps are, in percent (0 to 400)");
ITC_FLAG_INT32(lamp_light_fill, 100, "ITC",
               "With --lamp_light: how bright it is where no lamp reaches, in percent (0 to 400)");
ITC_FLAG_INT32(lamp_light_baked, 0, "ITC",
               "With --lamp_light: how much of the light in the course's vertices is kept, in "
               "percent (0 to 100)");

namespace native {

namespace {
// (lamp_light.glsl has these too.)
constexpr int kSquares = 64, kMostLamps = 8192;  // (the course has 7,224)
constexpr float kReach = 100.0f, kTunnelReach = 40.0f;  // meters
constexpr float kSquare = 32.0f;
constexpr float kBrightness = 86.0f, kTunnelShare = 0.2f;  // by eye
constexpr float kSky[3] = {0.16f, 0.165f, 0.17f}, kCity[3] = {0.175f, 0.165f, 0.15f};

struct Head {
  float corner[4], sky[4], city[4], more[4];
  LampLight::Mirror mirror;
  gpu::Backend::Headlight heads[gpu::Backend::kMostHeads];
  uint32_t squares[kSquares * kSquares][2];
  struct {
    float place[4], color[4];
  } lamps[kMostLamps];
};
constexpr uint32_t kUntested = 1u << 31, kOwnLight = 1u << 30;  // the shaders' kWhat
}  // namespace

bool LampLight::Build(LampBeams& lamps, const LampShadows& shadows, const Headlights& heads,
                      const float eye[3], const draws::camera_relative::Camera& from,
                      bool lamps_lit, const Mirror& mirror) {
  given_ = false;
  if (!lamps_lit) {
    if (packed_.empty()) {
      packed_.assign(sizeof(Head) / 4, 0);
    }
    reinterpret_cast<Head*>(packed_.data())->mirror = mirror;
    given_ = backend_.SetLamps(packed_.data(), uint32_t(packed_.size() * 4));
    return false;
  }
  const std::vector<LampBeams::Lamp>& all = lamps.Lamps();
  constexpr float kHalf = kSquare * kSquares / 2;
  // (The grid is the world's, made again as the eye gets to another square of it; the places in
  // it are written each frame, measured as the draws' are.)
  const float corner[2] = {
      float(std::floor((from.x + eye[0]) / kSquare) * kSquare - kHalf),
      float(std::floor((from.z + eye[2]) / kSquare) * kSquare - kHalf)};
  if (!gridded_ || version_ != lamps.version() || corner[0] != corner_[0] ||
      corner[1] != corner_[1]) {
    gridded_ = true;
    version_ = lamps.version();
    std::copy_n(corner, 2, corner_);
    packed_.assign(sizeof(Head) / 4, 0);
    squares_.resize(kSquares * kSquares);
    for (std::vector<uint32_t>& square : squares_) {
      square.clear();
    }
    Head& head = *reinterpret_cast<Head*>(packed_.data());
    count_ = 0;
    numbers_.clear();
    size_t left_out = 0;
    for (const LampBeams::Lamp& lamp : all) {
      const float reach = lamp.tunnel ? kTunnelReach : kReach;
      const float x = lamp.position[0] - corner[0], z = lamp.position[2] - corner[1];
      if (std::min(x, z) < -reach || std::max(x, z) > 2 * kHalf + reach) {
        continue;
      }
      if (count_ == kMostLamps) {
        left_out++;
        continue;
      }
      auto& to = head.lamps[count_];
      for (int i = 0; i < 3; i++) {
        to.color[i] = lamp.color[i] * kBrightness * (lamp.tunnel ? kTunnelShare : 1.0f);
      }
      numbers_.push_back(size_t(&lamp - all.data()));
      to.place[3] = lamp.tunnel ? 1.0f : 0.0f;
      auto square = [](float at) { return std::clamp(int(std::floor(at / kSquare)), 0, kSquares - 1); };
      for (int j = square(z - reach); j <= square(z + reach); j++) {
        for (int i = square(x - reach); i <= square(x + reach); i++) {
          const float dx = x - std::clamp(x, i * kSquare, (i + 1) * kSquare),
                      dz = z - std::clamp(z, j * kSquare, (j + 1) * kSquare);
          if (dx * dx + dz * dz < reach * reach) {
            squares_[j * kSquares + i].push_back(count_);
          }
        }
      }
      count_++;
    }
    if (left_out && !full_logged_) {
      full_logged_ = true;
      ITC_LOG_WARN("native renderer: lamp light: {} lamps near the camera left out", left_out);
    }
    std::vector<uint32_t> list;
    for (int n = 0; n < kSquares * kSquares; n++) {
      head.squares[n][0] = uint32_t(list.size());
      list.insert(list.end(), squares_[n].begin(), squares_[n].end());
      head.squares[n][1] = uint32_t(list.size());
    }
    packed_.insert(packed_.end(), list.begin(), list.end());  // (`head` is gone)
  }
  // The settings, each frame's.
  Head& head = *reinterpret_cast<Head*>(packed_.data());
  head.mirror = mirror;
  const float fill = float(std::clamp(ITC_FLAG(lamp_light_fill), 0, 400)) / 100.0f;
  const float settings[12] = {
      float(corner[0] - from.x), float(corner[1] - from.z), kSquare, float(kSquares), kSky[0] * fill, kSky[1] * fill, kSky[2] * fill,
      float(std::clamp(ITC_FLAG(lamp_light_baked), 0, 100)) / 100.0f, kCity[0] * fill,
      kCity[1] * fill, kCity[2] * fill,
      float(std::clamp(ITC_FLAG(lamp_light_brightness), 0, 400)) / 100.0f};
  std::memcpy(head.corner, settings, sizeof(settings));
  head.more[0] = shadows.Any() ? 0.0f : 1.0f;
  head.more[1] = heads.On() ? float(heads.Lights().size()) : 0.0f;
  head.more[2] = heads.On() ? 1.0f : 0.0f;
  std::copy(heads.Lights().begin(), heads.Lights().end(), head.heads);
  for (uint32_t n = 0; n < count_; n++) {
    const auto place = draws::camera_relative::Relative(all[numbers_[n]].position, from);
    std::copy(place.begin(), place.end(), head.lamps[n].place);
    head.lamps[n].color[3] = shadows.Maps(numbers_[n]);
  }
  given_ = backend_.SetLamps(packed_.data(), uint32_t(packed_.size() * 4));
  return given_ && count_;
}

bool LampLight::Mirrors(const draws::Draw& d) {
  // (glsl/enhanced/car_lamps.frag's programs with ENV_SPHERE.)
  const uint32_t number = d.variant & draws::cars::variant::kPixelMask;
  return d.program == draws::Program::kCars &&
         (number == 19 || number == 20 || (number >= 30 && number <= 33));
}

bool LampLight::Shaders(const draws::Draw& d, bool untested, bool own_light,
                        const std::vector<gpu::ImageType>& textures, uint32_t samplers,
                        gpu::Shader*& vertex, gpu::Shader*& pixel) {
  const bool course = d.program == draws::Program::kCourse;
  if (course && !vertex_made_) {
    vertex_made_ = true;
    namespace v = draws::course::vertex;
    using gpu::Format;
    gpu::ShaderDesc desc;
    desc.stage = gpu::ShaderStage::kVertex;
    desc.spirv = lamp_light::k_vert;
    desc.spirv_words = std::size(lamp_light::k_vert);
    if (draws::camera_relative::PreciseVertices()) {
      desc.spirv = camera_relative::k_course_lamps_vert;
      desc.spirv_words = std::size(camera_relative::k_course_lamps_vert);
    }
    desc.bindings = {{0, v::kBaseStride, false}, {1, v::kWordStride, false}};
    desc.attributes = {{0, 0, Format::kR32G32B32A32Float, v::kPosition},
                       {1, 0, Format::kR16G16B16A16Float, v::kNormal},
                       {2, 0, Format::kR16G16B16A16Float, v::kTangent},
                       {3, 0, Format::kR8G8B8A8Unorm, v::kColor},
                       {4, 0, Format::kR16G16Float, v::kUv0},
                       {5, 0, Format::kR16G16Float, v::kUv1},
                       {7, 1, Format::kR32G32Uint, v::kLayers},
                       {8, 1, Format::kR32G32B32A32Float, v::kOffsets01}};
    vertex_ = backend_.CreateShader(desc);
  }
  if (course && !vertex_) {
    return false;
  }
  const uint32_t number = course ? d.course.variant : d.variant & draws::cars::variant::kPixelMask;
  const uint32_t what = (course ? number : 0) | (untested ? kUntested : 0) |
                        (own_light ? kOwnLight : 0);
  const uint64_t key = uint64_t(course ? 1 + uint32_t(d.course.kind) : 0) << 40 |
                       uint64_t(untested) << 32 | uint64_t(own_light) << 33 | number;
  auto [it, added] = pixels_.try_emplace(key, nullptr);
  if (added) {
    it->second = Pixel(d, what, textures, samplers);
  }
  if (!it->second) {
    return false;
  }
  if (course) {
    vertex = vertex_;
  }
  pixel = it->second;
  return true;
}

gpu::Shader* LampLight::Around(const draws::Draw& d, bool untested, bool own_light, bool both_eyes,
                               const std::vector<gpu::ImageType>& textures, uint32_t samplers) {
  constexpr uint32_t kBothEyes = 1u << 29;
  const uint32_t number = d.variant & draws::cars::variant::kPixelMask;
  const uint32_t what = (untested ? kUntested : 0) | (own_light ? kOwnLight : 0) |
                        (both_eyes ? kBothEyes : 0);
  auto [it, added] = pixels_.try_emplace(uint64_t(1) << 63 | uint64_t(what) << 8 | number, nullptr);
  if (added) {
    for (const vr_car_cube::Car& p : vr_car_cube::kCars) {
      if (p.number == number) {
        gpu::ShaderDesc desc;
        desc.stage = gpu::ShaderStage::kPixel;
        desc.textures = textures;
        desc.samplers = samplers;
        desc.reads_lamps = true;
        desc.constant = what;
        desc.spirv = p.spirv;
        desc.spirv_words = p.words;
        it->second = backend_.CreateShader(desc);
      }
    }
  }
  return it->second;
}

gpu::Shader* LampLight::Pixel(const draws::Draw& d, uint32_t what,
                              const std::vector<gpu::ImageType>& textures, uint32_t samplers) {
  gpu::ShaderDesc desc;
  desc.stage = gpu::ShaderStage::kPixel;
  desc.textures = textures;
  desc.samplers = samplers;
  desc.reads_lamps = true;
  desc.constant = what;
  if (d.program == draws::Program::kCourse) {
    namespace course = draws::course;
    const bool two = d.course.variant & course::variant::kTwoTextures,
               env = d.course.variant & course::variant::kEnvCube,
               bump = d.course.kind == course::Kind::kLitProjectedBump;
    for (const lamp_light::Course& p : lamp_light::kCourse) {
      if (p.views == textures.size() && p.two == two && p.env == env && p.bump == bump) {
        desc.spirv = p.spirv;
        desc.spirv_words = p.words;
      }
    }
  } else {
    for (const lamp_light::Car& p : lamp_light::kCars) {
      if (p.number == (d.variant & draws::cars::variant::kPixelMask)) {
        desc.spirv = p.spirv;
        desc.spirv_words = p.words;
      }
    }
    if (!desc.spirv) {
      return nullptr;  // (what takes no light)
    }
  }
  gpu::Shader* shader = desc.spirv ? backend_.CreateShader(desc) : nullptr;
  if (!shader) {
    ITC_LOG_ERROR("native renderer: lamp light: no shader for a {} draw's variant {:03X}, {} textures",
                  d.program == draws::Program::kCourse ? draws::course::KindName(d.course.kind) : "car",
                  d.program == draws::Program::kCourse ? d.course.variant : d.variant, textures.size());
  }
  return shader;
}

}  // namespace native
