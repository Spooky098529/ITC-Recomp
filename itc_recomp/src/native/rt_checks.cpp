// See rt_checks.h.

#include "native/rt_checks.h"

#include <algorithm>
#include <cstring>
#include <format>
#include <vector>

#include "base/flags.h"
#include "base/log.h"
#include "draws/cars/car.h"
#include "draws/course.h"
#include "native/scene_programs.h"
#include "render/state.h"

ITC_FLAG_BOOL(log_rt_scene, false, "ITC",
              "With --renderer=vulkan-rt: every 5 s, what rays would see (the course's and "
              "cars' meshes and triangles, the memory their structures would take) and which "
              "texture each car program reflects, by pass (docs/ray-tracing.md)");

namespace native {

namespace {

std::string PassName(const RtChecks::DrawInfo& i) {
  return std::format("{}x{} format {} {}x{}", i.width, i.height, uint32_t(i.color_format),
                     i.samples, i.main_view ? " (main view)" : "");
}

}  // namespace

std::unique_ptr<RtChecks> RtChecks::Make(gpu::Backend& backend) {
  if (!ITC_FLAG(log_rt_scene) || !backend.TracesRays()) {
    return nullptr;
  }
  return std::unique_ptr<RtChecks>(new RtChecks(backend));
}

void RtChecks::DropMesh(uint32_t mesh) { meshes_.erase(mesh); }

void RtChecks::Block(uint32_t block, const uint8_t* bytes, uint32_t size) {
  // A material block's size (the course's or the cars'), or less.
  if (size <= sizeof(BlockBytes)) {
    std::memcpy(blocks_[block].data(), bytes, size);
  }
}

void RtChecks::Draw(const DrawInfo& i) {
  const draws::Draw& d = *i.draw;
  const bool course = d.program == draws::Program::kCourse;
  const bool car = d.program == draws::Program::kCars;
  if ((!course && !car) || i.depth_only || i.color_format == gpu::Format::kUndefined) {
    return;
  }
  if (car) {
    car_passes_[PassName(i)]++;
  }
  // Its material: whether rays may pass through it (an alpha test, or a
  // blend), and how strongly it reflects (MatParam.y).
  const BlockBytes& material = blocks_[d.blocks[3]];
  const uint32_t test = 4 * (course ? draws::course::material::kAlphaTest
                                    : draws::cars::material::kAlphaTest);
  const bool opaque = !d.state.blend && material[test] == 7.0f;
  const float strength = material[4 * draws::cars::material::kMatParam + 1];
  static_assert(draws::cars::material::kMatParam == draws::course::material::kMatParam);
  // Its environment texture: stage 6's.
  scene_programs::FamilyProgram family;
  uint32_t environment = 0;
  bool cube = false;
  const char* name = "";
  if (car && scene_programs::DescribeFamily(d.program, d.variant, family)) {
    name = family.name ? family.name : "";
    for (uint32_t b = 0; b < draws::kMaxTextures; b++) {
      if (family.stages[b] == 6 && d.textures[b].kind != draws::TextureKind::kNone) {
        environment = d.textures[b].value;
        cube = b < family.pixel.textures.size() &&
               family.pixel.textures[b] == gpu::ImageType::kCube;
      }
    }
  } else if (course && (d.course.variant & draws::course::variant::kEnvCube)) {
    name = "course";
    cube = true;
    const auto stages = draws::course::TexturesOf(d.course);
    environment = d.textures[stages.count - 1].value;
  }
  if (environment) {
    uint32_t fetch[6] = {};
    render::TextureFetchWords(6, environment, fetch);
    Environment& e =
        environments_[std::format("{} | {} | {} at {:08X}, format {}", PassName(i), name,
                                  cube ? "cube" : "sphere", fetch[1] & 0xFFFFF000u,
                                  fetch[1] & 0x3F)];
    e.weakest = e.draws ? std::min(e.weakest, strength) : strength;
    e.strongest = e.draws ? std::max(e.strongest, strength) : strength;
    e.draws++;
  }
  if (!i.made) {
    if (car && i.main_view) {
      skinned_draws_++;
      skinned_triangles_ += d.index_count / 3;
    }
    return;
  }
  if (car && i.main_view) {
    part_draws_++;
  }
  Mesh& mesh = meshes_[i.mesh];
  mesh.course = course;
  mesh.stride = i.stride;
  mesh.vertices = i.vertices;
  mesh.index_32bit = i.index_32bit;
  if (i.main_view && !mesh.from_main) {
    // The main view's ranges over another pass's (its groups' own region).
    mesh.from_main = true;
    mesh.ranges.clear();
    mesh.sized = false;
  }
  if (i.main_view == mesh.from_main) {
    if (mesh.ranges.emplace(std::pair{d.first_index, d.index_count}, opaque).second) {
      mesh.sized = false;
    }
  }
  (i.main_view ? main_ : other_).insert(i.mesh);
}

void RtChecks::Add(Total& total, Mesh& mesh) {
  if (!mesh.sized) {
    mesh.sized = true;
    mesh.triangles = 0;
    std::vector<gpu::TraceTriangles> list;
    for (const auto& [range, opaque] : mesh.ranges) {
      list.push_back({mesh.stride, mesh.vertices, mesh.index_32bit, opaque, range.second / 3});
      mesh.triangles += range.second / 3;
    }
    mesh.sizes = backend_.SizeTriangles(list.data(), uint32_t(list.size()));
  }
  total.meshes++;
  total.geometries += uint32_t(mesh.ranges.size());
  for (const auto& [range, opaque] : mesh.ranges) {
    total.cut_out += !opaque;
  }
  total.triangles += mesh.triangles;
  total.triangles_max = std::max(total.triangles_max, uint32_t(mesh.triangles));
  total.bytes += mesh.sizes.structure;
  total.scratch_max = std::max(total.scratch_max, mesh.sizes.scratch);
}

void RtChecks::EndFrame() {
  frames_++;
  const auto now = std::chrono::steady_clock::now();
  if (now - last_log_ >= std::chrono::seconds(5)) {
    last_log_ = now;
    auto log = [](const char* what, const Total& t) {
      ITC_LOG_INFO("rt scene: {}: {} meshes, {} geometries ({} blended or alpha tested), {} triangles (most in "
                   "one {}), structures {:.1f} MB before compacting, largest scratch {:.0f} KB",
                   what, t.meshes, t.geometries, t.cut_out, t.triangles, t.triangles_max,
                   double(t.bytes) / 1e6, double(t.scratch_max) / 1e3);
    };
    for (const bool course : {true, false}) {
      Total main, any, all;
      for (auto& [id, mesh] : meshes_) {
        if (mesh.course != course) {
          continue;
        }
        Add(all, mesh);
        if (main_.contains(id)) {
          Add(main, mesh);
        }
        if (main_.contains(id) || other_.contains(id)) {
          Add(any, mesh);
        }
      }
      log(course ? "course, main view's this frame" : "car parts, main view's this frame", main);
      log(course ? "course, any color pass's this frame"
                 : "car parts, any color pass's this frame", any);
      log(course ? "course, all drawn and still loaded" : "car parts, all drawn and still loaded",
          all);
    }
    ITC_LOG_INFO("rt scene: the main view's car draws this frame: {} rigid, {} skinned ({} "
                 "triangles)",
                 part_draws_, skinned_draws_, skinned_triangles_);
    for (const auto& [pass, count] : car_passes_) {
      ITC_LOG_INFO("rt scene: cars drawn in {}: {:.1f} draws a frame", pass,
                   double(count) / frames_);
    }
    for (const auto& [key, e] : environments_) {
      ITC_LOG_INFO("rt scene: environment: {}: {:.1f} draws a frame, strength {:.3f} to {:.3f}",
                   key, double(e.draws) / frames_, e.weakest, e.strongest);
    }
    car_passes_.clear();
    environments_.clear();
    frames_ = 0;
  }
  main_.clear();
  other_.clear();
  part_draws_ = skinned_draws_ = 0;
  skinned_triangles_ = 0;
}

}  // namespace native
