// See scene_programs.h.

#include "native/scene_programs.h"

#include <cstddef>
#include <format>
#include <mutex>
#include <string>
#include <unordered_map>

#include "base/log.h"
#include "draws/course.h"
#include "guest.h"
#include "native/generated_scene_course.h"
#include "native/generated_scene_course_hlsl.h"

namespace native::scene_programs {

namespace {

namespace vertex = draws::course::vertex;

// The first course program's place in draws::Program; kPrograms follows the
// enum's order from there.
constexpr size_t kFirst = size_t(draws::Program::kCourse1684090C_197CCCA2);
constexpr size_t kCount = std::size(scene_course::kPrograms);

constexpr bool InOrder() {
  for (size_t i = 0; i < kCount; i++) {
    if (size_t(scene_course::kPrograms[i].program) != kFirst + i) {
      return false;
    }
  }
  return kFirst + kCount <= size_t(draws::Program::kCount);
}
static_assert(InOrder(), "draws::Program's course entries differ from generated_scene_course.h's "
                         "(compile_scene.py --list)");

const scene_course::Program* Get(draws::Program program) {
  const size_t n = size_t(program);
  return n >= kFirst && n < kFirst + kCount ? &scene_course::kPrograms[n - kFirst] : nullptr;
}

// draws::course::vertex's attributes by location (course.h's comments).
struct Attribute {
  uint32_t offset;
  gpu::Format format;
};
constexpr Attribute kAttributes[] = {
    {vertex::kPosition, gpu::Format::kR32G32B32A32Float},   // 0
    {vertex::kNormal, gpu::Format::kR16G16B16A16Float},     // 1
    {vertex::kTangent, gpu::Format::kR16G16B16A16Float},    // 2
    {vertex::kColor, gpu::Format::kR8G8B8A8Unorm},          // 3
    {vertex::kUv0, gpu::Format::kR16G16Float},              // 4
    {vertex::kUv1, gpu::Format::kR16G16Float},              // 5
    {vertex::kUv2, gpu::Format::kR16G16Float},              // 6
    {vertex::kLayers, gpu::Format::kR32G32Uint},            // 7
    {vertex::kOffsets01, gpu::Format::kR32G32B32A32Float},  // 8
    {vertex::kOffsets23, gpu::Format::kR32G32B32A32Float},  // 9
};

}  // namespace

namespace {
std::mutex g_learned_mutex;
std::unordered_map<uint64_t, draws::Program> g_learned;  // objects -> program
uint64_t ObjectsKey(uint32_t vertex_object, uint32_t pixel_object) {
  return uint64_t(vertex_object) << 32 | pixel_object;
}
}  // namespace

void Learn(uint32_t vertex_object, uint32_t pixel_object, uint64_t vertex_port_hash,
           uint64_t pixel_port_hash) {
  const draws::Program program = Find(vertex_port_hash, pixel_port_hash);
  std::lock_guard lock(g_learned_mutex);
  if (program != draws::Program::kCount &&
      !g_learned.contains(ObjectsKey(vertex_object, pixel_object))) {
    // Which usage and usage index each of the vertex shader's fetches reads
    // (the object's +60 count, +64 records: bits 12-15 the usage, 16-19
    // the index): our programs assume TEXCOORD n for UVn.
    static int logged = 0;
    if (logged++ < 40) {
      std::string fetches;
      const uint32_t count = guest::LoadU32(vertex_object + 60);
      for (uint32_t j = 0; j < count && j < 32; j++) {
        const uint32_t w = guest::LoadU32(vertex_object + 64 + 4 * j);
        fetches += std::format(" {}.{}", (w >> 12) & 0xF, (w >> 16) & 0xF);
      }
      ITC_LOG_INFO("scene_programs: {} (objects {:08X} {:08X}): fetches (usage.index){}",
                   Name(program), vertex_object, pixel_object, fetches);
    }
  }
  g_learned[ObjectsKey(vertex_object, pixel_object)] = program;
}

draws::Program Learned(uint32_t vertex_object, uint32_t pixel_object) {
  std::lock_guard lock(g_learned_mutex);
  auto it = g_learned.find(ObjectsKey(vertex_object, pixel_object));
  return it == g_learned.end() ? draws::Program::kCount : it->second;
}

draws::Program Find(uint64_t vertex_port_hash, uint64_t pixel_port_hash) {
  for (const scene_course::Program& p : scene_course::kPrograms) {
    if (p.vertex_hash == vertex_port_hash && p.pixel_hash == pixel_port_hash) {
      return p.program;
    }
  }
  return draws::Program::kCount;
}

bool IsCourse(draws::Program program) { return Get(program) != nullptr; }

Textures TexturesOf(draws::Program program) {
  Textures t;
  if (const scene_course::Program* p = Get(program)) {
    t.count = p->texture_count;
    for (uint32_t i = 0; i < p->texture_count; i++) {
      t.stages[i] = p->texture_stages[i];
    }
    t.cube = p->cube_textures;
  }
  return t;
}

bool Describe(draws::Program program, gpu::ShaderDesc& vs, gpu::ShaderDesc& ps) {
  const scene_course::Program* p = Get(program);
  if (!p) {
    return false;
  }
  vs = {};
  vs.stage = gpu::ShaderStage::kVertex;
  vs.spirv = p->vertex_spirv;
  vs.spirv_words = p->vertex_words;
  vs.bindings = {{0, vertex::kStride, false}};
  for (uint32_t location = 0; location < std::size(kAttributes); location++) {
    if (p->attributes & (1u << location)) {
      vs.attributes.push_back(
          {location, 0, kAttributes[location].format, kAttributes[location].offset});
    }
  }
  ps = {};
  ps.stage = gpu::ShaderStage::kPixel;
  ps.spirv = p->pixel_spirv;
  ps.spirv_words = p->pixel_words;
  for (uint32_t i = 0; i < p->texture_count; i++) {
    ps.textures.push_back((p->cube_textures & (1u << i)) ? gpu::ImageType::kCube
                                                          : gpu::ImageType::k2DArray);
  }
  ps.samplers = p->texture_count;
#if defined(_WIN32)
  vs.hlsl = scene_course::kHlsl[p->vertex_hlsl];
  ps.hlsl = scene_course::kHlsl[p->pixel_hlsl];
#endif
  return true;
}

const char* Name(draws::Program program) {
  const scene_course::Program* p = Get(program);
  return p ? p->name : nullptr;
}

}  // namespace native::scene_programs
