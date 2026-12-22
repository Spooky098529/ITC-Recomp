// See rt_scene.h.

#include "native/rt_scene.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

#include "base/flags.h"
#include "base/log.h"
#include "draws/cars/car.h"
#include "draws/course.h"

ITC_FLAG_STRING(rt_debug, "", "ITC",
                "With --renderer=vulkan-rt, a debugging aid: what each pixel's camera ray hits in "
                "the rays' scene, drawn over the frame: full, split (the right half) or mix "
                "(every other pixel); docs/ray-tracing.md");

namespace native {

namespace {

// A mesh's structure is made once its triangles have stayed the same for
// this many frames (its groups are made over a few draws).
constexpr uint64_t kSettledFrames = 3;

// `m` (columns) inverted; false if it can't be.
bool Invert(const float m[16], float out[16]) {
  double a[4][8] = {};
  for (int r = 0; r < 4; r++) {
    for (int c = 0; c < 4; c++) {
      a[r][c] = m[c * 4 + r];
    }
    a[r][4 + r] = 1.0;
  }
  for (int c = 0; c < 4; c++) {
    int pivot = c;
    for (int r = c + 1; r < 4; r++) {
      if (std::abs(a[r][c]) > std::abs(a[pivot][c])) {
        pivot = r;
      }
    }
    if (!(std::abs(a[pivot][c]) > 1e-30)) {
      return false;
    }
    std::swap(a[c], a[pivot]);
    const double scale = 1.0 / a[c][c];
    for (double& v : a[c]) {
      v *= scale;
    }
    for (int r = 0; r < 4; r++) {
      if (r != c) {
        const double f = a[r][c];
        for (int k = 0; k < 8; k++) {
          a[r][k] -= f * a[c][k];
        }
      }
    }
  }
  for (int r = 0; r < 4; r++) {
    for (int c = 0; c < 4; c++) {
      out[c * 4 + r] = float(a[r][4 + c]);
    }
  }
  return true;
}

}  // namespace

std::unique_ptr<RtScene> RtScene::Make(gpu::Backend& backend) {
  if (!backend.TracesRays()) {
    return nullptr;
  }
  return std::unique_ptr<RtScene>(new RtScene(backend));
}

RtScene::RtScene(gpu::Backend& backend) : backend_(backend) {
  const std::string& debug = ITC_FLAG(rt_debug);
  debug_ = debug == "full" ? 1 : debug == "split" ? 2 : debug == "mix" ? 3 : 0;
  if (!debug.empty() && !debug_) {
    ITC_LOG_WARN("native renderer: --rt_debug={}: not full, split or mix", debug);
  }
}

void RtScene::Block(uint32_t block, const uint8_t* bytes, uint32_t size) {
  if (size <= sizeof(BlockBytes)) {
    std::memcpy(blocks_[block].data(), bytes, size);
  }
}

void RtScene::MeshMade(uint32_t mesh, const uint8_t* vertices, uint32_t bytes, uint32_t stride) {
  for (uint32_t at = 0; stride >= 12 && at + 12 <= bytes; at += stride) {
    float p[3];
    std::memcpy(p, vertices + at, sizeof(p));
    if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) {
      not_finite_.insert(mesh);
      ITC_LOG_WARN("rt scene: mesh {} has a position that isn't finite: left out", mesh);
      return;
    }
  }
}

void RtScene::MeshChanged(uint32_t mesh) {
  auto it = meshes_.find(mesh);
  if (it != meshes_.end()) {
    // Its triangles' order is another now; found again as it's drawn.
    backend_.DestroyTraceMesh(it->second.traced);
    meshes_.erase(it);
    remade_++;
  }
}

void RtScene::MeshDropped(uint32_t mesh) {
  auto it = meshes_.find(mesh);
  if (it != meshes_.end()) {
    backend_.DestroyTraceMesh(it->second.traced);
    meshes_.erase(it);
  }
  not_finite_.erase(mesh);
}

void RtScene::AddRange(uint32_t id, bool course, const draws::Draw& d) {
  if (not_finite_.contains(id)) {
    return;
  }
  const uint32_t test = 4 * (course ? draws::course::material::kAlphaTest
                                    : draws::cars::material::kAlphaTest);
  const auto material = blocks_.find(d.blocks[3]);
  const bool opaque = material == blocks_.end() || material->second[test] == 7.0f;
  Mesh& mesh = meshes_[id];
  mesh.course = course;
  if (mesh.ranges.emplace(Range{d.first_index, d.index_count, d.base_vertex}, opaque).second) {
    mesh.wanted = true;
    mesh.changed = frame_;
  }
}

void RtScene::CourseDrawn(const draws::Draw& d) {
  // See-through materials and what isn't a list of triangles are left out.
  if (d.program != draws::Program::kCourse || d.course.kind == draws::course::Kind::kFog ||
      d.state.blend || !d.index_count || d.topology != uint8_t(gpu::Topology::kTriangleList)) {
    return;
  }
  course_draws_.push_back({d.blocks[0], d});
  pass_blocks_[d.blocks[0]]++;
}

uint32_t RtScene::Camera() const {
  uint32_t block = 0, most = 0;
  for (const auto& [id, count] : pass_blocks_) {
    if (count > most) {
      block = id;
      most = count;
    }
  }
  return block;
}

void RtScene::BeginBuild(const draws::Packet& packet) {
  frame_++;
  // The course: what the last frame's main view drew with the camera's own
  // block.
  const uint32_t camera = Camera();
  for (const CourseDraw& d : course_draws_) {
    if (d.pass_block == camera) {
      AddRange(d.draw.mesh, true, d.draw);
    }
  }
  course_draws_.clear();
  pass_blocks_.clear();
  // The cars' rigid parts, by this frame's matrices: a part once, whichever
  // passes and materials draw it.
  parts_.clear();
  for (const draws::List& list : packet.lists) {
    for (const draws::Draw& d : list.draws) {
      if (d.program != draws::Program::kCars || d.index_mesh || !d.index_count ||
          d.state.write_mask == 0 || d.state.blend ||
          d.topology != uint8_t(gpu::Topology::kTriangleList)) {
        continue;
      }
      const auto object = blocks_.find(d.blocks[1]);
      if (object == blocks_.end()) {
        continue;
      }
      AddRange(d.mesh, false, d);
      Instance part{d.mesh, {}};
      std::memcpy(part.world.data(), object->second.data() + 4 * draws::cars::object::kWorld,
                  sizeof(part.world));
      // (A part's draws follow each other.)
      bool there = false;
      for (size_t i = parts_.size(); i-- > 0 && !there;) {
        there = parts_[i].mesh == part.mesh &&
                std::memcmp(parts_[i].world.data(), part.world.data(), sizeof(part.world)) == 0;
      }
      if (!there && std::all_of(part.world.begin(), part.world.end(),
                                [](float v) { return std::isfinite(v); })) {
        parts_.push_back(part);
      }
    }
  }
}

void RtScene::Make(uint32_t id, Mesh& mesh, const MeshBuffers& b) {
  (void)id;
  if (frame_ - mesh.changed < kSettledFrames || !b.vertices || !b.indices) {
    return;
  }
  mesh.wanted = false;
  std::vector<gpu::TraceTriangles> list;
  for (const auto& [range, opaque] : mesh.ranges) {
    gpu::TraceTriangles t;
    t.vertex_stride = b.stride;
    t.vertices = b.vertex_count;
    t.index_32bit = b.index_32bit;
    t.opaque = opaque;
    t.triangles = range.count / 3;
    t.vertex_buffer = b.vertices;
    t.index_buffer = b.indices;
    t.first_index = range.first;
    t.first_vertex = uint32_t(range.base);
    list.push_back(t);
  }
  backend_.DestroyTraceMesh(mesh.traced);
  mesh.traced = backend_.CreateTraceMesh(list.data(), uint32_t(list.size()));
}

void RtScene::EndBuild() {
  instances_.clear();
  uint32_t course = 0;
  for (const auto& [id, mesh] : meshes_) {
    if (mesh.course && mesh.traced) {
      gpu::TraceInstance& to = instances_.emplace_back();  // world coordinates already
      to.mesh = mesh.traced;
      course++;
    }
  }
  for (const Instance& part : parts_) {
    const auto it = meshes_.find(part.mesh);
    if (it == meshes_.end() || !it->second.traced) {
      continue;
    }
    gpu::TraceInstance& to = instances_.emplace_back();
    to.mesh = it->second.traced;
    for (int r = 0; r < 3; r++) {
      for (int c = 0; c < 4; c++) {
        to.transform[r * 4 + c] = part.world[size_t(c * 4 + r)];
      }
    }
    to.custom = 1 + part.mesh % 0xFFFFFE;
  }
  backend_.SetTraceInstances(instances_.data(), uint32_t(instances_.size()));
  const auto now = std::chrono::steady_clock::now();
  if (now - last_log_ >= std::chrono::seconds(5)) {
    last_log_ = now;
    ITC_LOG_INFO("rt scene: {} course shapes and {} car parts asked for; {}; {} meshes' triangles "
                 "changed since the last line",
                 course, instances_.size() - course, backend_.DescribeTrace(), remade_);
    remade_ = 0;
  }
}

void RtScene::DrawDebug(gpu::Image* target, const gpu::Rect& area) {
  const auto block = blocks_.find(Camera());
  if (block == blocks_.end()) {
    return;  // no course in the main view
  }
  gpu::TraceView view;
  view.mode = debug_;
  if (!Invert(block->second.data() + 4 * draws::course::pass::kViewProjection, view.to_world)) {
    return;
  }
  std::memcpy(view.eye, block->second.data() + 4 * draws::course::pass::kEye, sizeof(view.eye));
  backend_.Use(target, gpu::Usage::kColorTarget);
  backend_.DrawTraceView(target, area, view);
}

}  // namespace native
