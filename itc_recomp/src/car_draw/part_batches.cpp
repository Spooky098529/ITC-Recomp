// A car's group 0 entries in one, and its parts drawn a vertex shader at a
// time (--merged_car_parts; car_draw.h, PartBatch; docs/scenery-batches.md,
// "Next: the car").

#include "car_draw/car_draw.h"

#include "base/log.h"
#include "command_list/command_list.h"
#include "guest.h"
#include "models/memory_blocks.h"
#include "models/model_load.h"
#include "native/shaders.h"
#include "native/state.h"
#include "native/vertex_arena.h"
#include "schema/frame_driver.h"
#include "scenery_lists/batches.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <map>
#include <memory>
#include <unordered_map>

namespace car_draw {

namespace {

namespace sl = scenery_lists;

// At most this many parts in a segment (a joined draw's part matrices).
constexpr uint32_t kCarParts = 16;

// A shader object's microcode hash, 0 if its address and size (a pixel
// shader's +24 and +64, a vertex shader's +48 and +600, as Passes::Draw reads
// them) don't lie in the physical memory.
uint64_t ObjectMicrocodeHash(uint32_t object, uint32_t address_at, uint32_t size_at) {
  if (!object) {
    return 0;
  }
  const uint32_t physical = native::GpuPhysicalAddress(guest::LoadU32(object + address_at));
  const uint32_t size = guest::LoadU32(object + size_at);
  if (size == 0 || size > native::kPhysicalMemorySize ||
      physical > native::kPhysicalMemorySize - size) {
    return 0;
  }
  return native::MicrocodeHash(native::PhysicalHostAddress(physical), size);
}
uint64_t PixelShaderHash(uint32_t object) { return ObjectMicrocodeHash(object, 24, 64); }
uint64_t VertexShaderHash(uint32_t object) { return ObjectMicrocodeHash(object, 48, 600); }

constexpr uint32_t kRecordList = schema::FrameDriverGlobals::scene_list_address();
constexpr uint32_t kOpaque = 0x00010001;  // render state 3: one, zero (no blending)
constexpr uint32_t kRecordBytes = 512;
constexpr uint32_t kIndexHeader = 352;  // in a record
constexpr uint32_t kHeaderBytes = 32;
constexpr uint32_t kMaxRunMaterials = 256;  // the marker's 8-bit number
constexpr uint32_t kIndicesAHeader = 65536;  // a draw's start index is 16 bits
// Batches a plan is kept unused; batches between builds after the first few.
constexpr uint64_t kUnusedBatches = 3600;
constexpr uint64_t kBuildBackoff = 600;

uint32_t Align(uint32_t v, uint32_t to) { return (v + to - 1) & ~(to - 1); }

// The stream the part word is added to: the position's (fetch constant 94,
// as the car part vertex shaders read it: native/shader_ports.cpp).
constexpr uint32_t kPartStream = 1;

// A part number as the position stream's added word: a float as the stream's endian
// mode (0 none, 1 8-in-16, 2 8-in-32, 3 16-in-32) has its words, which the
// vertex arena swaps back as it copies the stream in.
uint32_t PartWord(uint32_t part, uint32_t endian) {
  const uint32_t v = std::bit_cast<uint32_t>(float(part));
  switch (endian & 3) {
    case 1:
      return (v & 0xFF00FF00u) >> 8 | (v & 0x00FF00FFu) << 8;
    case 2:
      return __builtin_bswap32(v);
    case 3:
      return v >> 16 | v << 16;
    default:
      return v;
  }
}

// A segment: a vertex shader's joined materials (with the same streams).
struct Segment {
  sl::PartShape shape;  // its first part's: the declaration, streams, strides
  uint32_t vertex_shader = 0;
  uint64_t vertex_hash = 0;  // its microcode's: objects that share it share a segment
  uint32_t endians[3] = {};
  uint32_t buffers[3] = {};             // the joined streams' headers
  std::vector<uint32_t> index_headers;  // from index kIndicesAHeader * n on
  struct Part {
    uint32_t plan_part = 0, first_index = 0;
  };
  std::vector<Part> parts;
};

struct Material {
  uint32_t material = 0;  // its number in the group
  uint32_t segment = 0, segment_part = 0, triangles = 0;
  sl::PartMaterial info;
};

struct Part {
  uint32_t model = 0, shape = 0;
  uint32_t world = 0;  // the world matrix it was drawn with
  int32_t count = 0;
  uint32_t streams = 0;
  uint32_t buffers[3] = {};
  uint32_t words[3][2] = {};  // their headers' +24 and +28
  std::vector<Material> joined;
};

struct Plan {
  std::vector<uint32_t> worlds;  // the world matrices its parts were drawn with, sorted
  std::vector<Part> parts;
  std::vector<Segment> segments;
  uint32_t data = 0, headers = 0;
  bool stale = false;
  uint64_t used = 0;   // the last batch that drew with it
  uint64_t built = 0;  // the batch it was made at
};

struct CarState {
  std::shared_ptr<Plan> plan;
  uint32_t builds = 0;
  uint64_t next_build = 0;
};

// Main thread only (the cars' draws).
std::unordered_map<uint32_t, CarState> g_cars;
uint64_t g_batches = 0;
uint32_t g_builds_logged = 0;  // plans whose details were logged (the first few)
thread_local PartBatch* t_batch = nullptr;

void FreePlan(Plan& plan) {
  if (plan.data) {
    models::FreeLater(plan.data);
  }
  if (plan.headers) {
    models::FreeLater(plan.headers);
  }
  plan.data = plan.headers = 0;
}

bool SameMaterial(const sl::PartMaterial& a, const sl::PartMaterial& b) {
  return a.vertex_shader == b.vertex_shader && a.pixel_shader == b.pixel_shader &&
         a.blend == b.blend && a.render_target == b.render_target &&
         a.index_buffer == b.index_buffer && a.primitive_type == b.primitive_type &&
         a.draw_count == b.draw_count;
}

// The part's shape and streams as when the plan was made.
bool PartUnchanged(const Part& part, const sl::PartShape& shape) {
  if (shape.count != part.count || shape.streams != part.streams || shape.skinned) {
    return false;
  }
  for (uint32_t k = 0; k < part.streams; k++) {
    if (shape.buffers[k] != part.buffers[k] ||
        guest::LoadU32(shape.buffers[k] + 24) != part.words[k][0] ||
        guest::LoadU32(shape.buffers[k] + 28) != part.words[k][1]) {
      return false;
    }
  }
  return true;
}

// The plan from the parts a batch drew (model, shape, world), in the order
// drawn.
std::shared_ptr<Plan> Build(const std::vector<std::array<uint32_t, 3>>& drawn,
                            std::vector<uint32_t> worlds) {
  auto plan = std::make_shared<Plan>();
  plan->worlds = std::move(worlds);
  const bool verbose = g_builds_logged++ < 8;
  struct Built {
    std::vector<std::vector<uint8_t>> streams[3];  // by segment part
    std::vector<uint32_t> vertices;                // each segment part's
    std::vector<std::vector<uint32_t>> indices;    // by segment part, its own numbers
    const uint8_t* index_header = nullptr;         // a joined record's
  };
  std::vector<Built> built;
  uint32_t joined_materials = 0, before = 0;
  for (const auto& [model, shape_index, world] : drawn) {
    Part part;
    part.model = model;
    part.shape = shape_index;
    part.world = world;
    const auto shape = sl::PartShapeInfo(model, shape_index, 0);
    const uint32_t p = uint32_t(plan->parts.size());
    if (!shape || shape->skinned || shape->count <= 0 || shape->streams <= kPartStream) {
      if (verbose) {
        ITC_LOG_INFO("merged car parts: part {:08X} shape {} left out: {} {}", model, shape_index,
                     bool(shape), shape ? shape->skinned : false);
      }
      plan->parts.push_back(std::move(part));
      continue;
    }
    part.count = shape->count;
    part.streams = shape->streams;
    // The streams' bytes and the vertices they hold.
    const uint8_t* bytes[3] = {};
    uint32_t sizes[3] = {}, endians[3] = {};
    uint32_t vertices = UINT32_MAX;
    bool readable = true;
    for (uint32_t k = 0; k < shape->streams; k++) {
      const uint32_t header = shape->buffers[k];
      if (!header || shape->strides[k] == 0) {
        readable = false;
        break;
      }
      part.buffers[k] = header;
      part.words[k][0] = guest::LoadU32(header + 24);
      part.words[k][1] = guest::LoadU32(header + 28);
      sizes[k] = (part.words[k][1] >> 2 & 0xFFFFFF) * 4;
      endians[k] = part.words[k][1] & 3;
      bytes[k] = guest::PlainRange(part.words[k][0] & ~3u, sizes[k]);
      if (!bytes[k]) {
        readable = false;
        break;
      }
      vertices = std::min(vertices, sizes[k] / shape->strides[k]);
    }
    if (!readable || vertices == 0 || vertices == UINT32_MAX) {
      plan->parts.push_back(std::move(part));
      continue;
    }
    for (int32_t j = 0; j < shape->count; j++) {
      const uint32_t record = shape->first + kRecordBytes * uint32_t(j);
      const auto info = sl::PartMaterialInfo(model, record);
      if (!info) {
        continue;
      }
      before++;
      if (info->blend != kOpaque || info->render_target ||
          (info->primitive_type != 4 && info->primitive_type != 6)) {
        if (verbose) {
          ITC_LOG_INFO("merged car parts: part {:08X} material {} left out: blend {:08X} target {} "
                       "type {} ps {:016X} vs {:016X}",
                       model, j, info->blend, info->render_target, info->primitive_type,
                       PixelShaderHash(info->pixel_shader),
                       VertexShaderHash(info->vertex_shader));
        }
        continue;
      }
      const uint8_t* r = guest::PlainRange(record, kRecordBytes);
      std::vector<uint32_t> triangles;
      if (!r || !scenery_batches::ReadTriangles(r, triangles) || triangles.empty() ||
          *std::max_element(triangles.begin(), triangles.end()) >= vertices) {
        continue;
      }
      // Its segment: the vertex shader's microcode and the same streams.
      const uint64_t vertex_hash = VertexShaderHash(info->vertex_shader);
      uint32_t s = 0;
      for (; s < plan->segments.size(); s++) {
        const Segment& g = plan->segments[s];
        // (A segment's parts are its draw's matrices: at most kCarParts.)
        const bool room = g.parts.size() < kCarParts ||
                          g.parts.back().plan_part == p;
        if (room && g.vertex_hash == vertex_hash &&
            g.shape.declaration == shape->declaration && g.shape.streams == shape->streams &&
            std::equal(g.shape.strides, g.shape.strides + 3, shape->strides) &&
            std::equal(g.endians, g.endians + 3, endians)) {
          break;
        }
      }
      if (s == plan->segments.size()) {
        Segment& g = plan->segments.emplace_back();
        g.shape = *shape;
        g.vertex_shader = info->vertex_shader;
        g.vertex_hash = vertex_hash;
        std::copy(endians, endians + 3, g.endians);
        built.emplace_back();
      }
      Segment& g = plan->segments[s];
      Built& b = built[s];
      if (g.parts.empty() || g.parts.back().plan_part != p) {
        g.parts.push_back({p, 0});
        for (uint32_t k = 0; k < shape->streams; k++) {
          const uint32_t n = vertices * shape->strides[k];
          if (k != kPartStream) {
            b.streams[k].emplace_back(bytes[k], bytes[k] + n);
            continue;
          }
          // The position's stream: each vertex followed by its part's number
          // (a float, in the stream's byte order), the car part vertex
          // shader's index into the draw's matrices (vertex/model.vert).
          const uint32_t stride = shape->strides[k];
          const uint32_t word = PartWord(uint32_t(g.parts.size() - 1), endians[k]);
          auto& out = b.streams[k].emplace_back(size_t(vertices) * (stride + 4));
          for (uint32_t v = 0; v < vertices; v++) {
            std::memcpy(out.data() + size_t(v) * (stride + 4), bytes[k] + size_t(v) * stride,
                        stride);
            std::memcpy(out.data() + size_t(v) * (stride + 4) + stride, &word, 4);
          }
        }
        b.vertices.push_back(vertices);
        b.indices.emplace_back();
      }
      if (!b.index_header) {
        b.index_header = r + kIndexHeader;
      }
      b.indices.back().insert(b.indices.back().end(), triangles.begin(), triangles.end());
      Material m;
      m.material = uint32_t(j);
      m.segment = s;
      m.segment_part = uint32_t(g.parts.size() - 1);
      m.triangles = uint32_t(triangles.size() / 3);
      m.info = *info;
      part.joined.push_back(m);
      joined_materials++;
    }
    plan->parts.push_back(std::move(part));
  }
  if (joined_materials == 0) {
    return plan;  // nothing to join: kept, so the parts aren't looked at again
  }
  // The block: each segment's streams and indices, 256-byte aligned.
  uint32_t data_bytes = 0, header_count = 0;
  for (size_t s = 0; s < built.size(); s++) {
    const Built& b = built[s];
    for (uint32_t k = 0; k < plan->segments[s].shape.streams; k++) {
      uint32_t n = 0;
      for (const auto& part : b.streams[k]) {
        n += uint32_t(part.size());
      }
      data_bytes += Align(n, 256);
    }
    uint32_t indices = 0;
    for (const auto& part : b.indices) {
      indices += uint32_t(part.size());
    }
    data_bytes += Align(indices * 4, 256);
    header_count += plan->segments[s].shape.streams + (indices + kIndicesAHeader - 1) / kIndicesAHeader;
  }
  const uint32_t data = models::AllocPhysicalEx(data_bytes, 0, 0xFFFFFFFFu, 4, 0x404);
  const uint32_t headers = models::AllocVirtual(header_count * kHeaderBytes);
  uint8_t* dp = data ? guest::PlainRange(data, data_bytes) : nullptr;
  uint8_t* hp = headers ? guest::PlainRange(headers, header_count * kHeaderBytes) : nullptr;
  if (!dp || !hp) {
    ITC_LOG_ERROR("merged car parts: no memory for a car's joined streams ({} bytes)",
                  data_bytes);
    if (data) {
      models::FreeLater(data);
    }
    if (headers) {
      models::FreeLater(headers);
    }
    for (Part& part : plan->parts) {
      part.joined.clear();
    }
    plan->segments.clear();
    return plan;
  }
  plan->data = data;
  plan->headers = headers;
  std::vector<models::ModelBuffer> buffers;
  uint32_t d = 0, h = 0;
  auto put_word = [](uint8_t* p, uint32_t offset, uint32_t value) {
    value = __builtin_bswap32(value);
    std::memcpy(p + offset, &value, 4);
  };
  auto word = [](const uint8_t* p, uint32_t offset) {
    uint32_t v;
    std::memcpy(&v, p + offset, 4);
    return __builtin_bswap32(v);
  };
  uint32_t draws = 0;
  for (size_t s = 0; s < built.size(); s++) {
    Segment& g = plan->segments[s];
    const Built& b = built[s];
    const Part& first = plan->parts[g.parts[0].plan_part];
    // The streams: each part's after the one before, a header each (a copy
    // of the first part's, at its data and size).
    for (uint32_t k = 0; k < g.shape.streams; k++) {
      uint32_t n = 0;
      for (const auto& part : b.streams[k]) {
        std::memcpy(dp + d + n, part.data(), part.size());
        n += uint32_t(part.size());
      }
      uint8_t* header = hp + h * kHeaderBytes;
      const uint8_t* original = guest::PlainRange(first.buffers[k], kHeaderBytes);
      if (original) {
        std::memcpy(header, original, kHeaderBytes);
      }
      put_word(header, 24, (data + d) | (first.words[k][0] & 3));
      put_word(header, 28, (n / 4) << 2 | (first.words[k][1] & 3));
      g.buffers[k] = headers + h * kHeaderBytes;
      buffers.push_back({g.buffers[k], false});
      h++;
      d += Align(n, 256);
    }
    // The indices: each part's moved by its first vertex, 32-bit, in the
    // 8-in-32 byte order.
    const uint32_t index_data = data + d;
    uint32_t i = 0, base = 0;
    for (size_t sp = 0; sp < b.indices.size(); sp++) {
      g.parts[sp].first_index = i;
      for (uint32_t v : b.indices[sp]) {
        put_word(dp + d, 4 * i, v + base);
        i++;
      }
      base += b.vertices[sp];
    }
    for (uint32_t from = 0; from < i; from += kIndicesAHeader) {
      uint8_t* header = hp + h * kHeaderBytes;
      std::memcpy(header, b.index_header, kHeaderBytes);
      put_word(header, 0, (word(header, 0) & ~(7u << 29)) | 1u << 31 | 2u << 29);
      put_word(header, 24, index_data + 4 * from);
      put_word(header, 28, 4 * (i - from));
      g.index_headers.push_back(headers + h * kHeaderBytes);
      buffers.push_back({headers + h * kHeaderBytes, true});
      h++;
    }
    d += Align(i * 4, 256);
    draws++;
  }
  native::VertexArena_GpuOnlyBlock(data, buffers);
  for (size_t s = 0; s < plan->segments.size(); s++) {
    const Segment& g = plan->segments[s];
    uint32_t materials = 0;
    for (const Part& part : plan->parts) {
      for (const Material& m : part.joined) {
        materials += m.segment == s;
      }
    }
    if (verbose) {
      ITC_LOG_INFO("merged car parts: segment {}: vertex shader {:08X} ({:016X}), declaration {:08X}, "
                   "strides {} {} {}, {} parts, {} materials",
                   s, g.vertex_shader, g.vertex_hash, g.shape.declaration, g.shape.strides[0],
                   g.shape.strides[1], g.shape.strides[2], g.parts.size(), materials);
    }
  }
  ITC_LOG_INFO("merged car parts: a car's plan: {} parts, {} of {} materials joined in {} "
               "segments ({} bytes)",
               plan->parts.size(), joined_materials, before, draws, data_bytes);
  return plan;
}

}  // namespace

PartBatch::PartBatch(const Calls& calls, uint32_t sp, uint32_t car)
    : calls_(calls), sp_(sp), car_(car) {
  previous_ = t_batch;
  t_batch = this;
  g_batches++;
  auto it = g_cars.find(car_);
  if (it != g_cars.end() && it->second.plan && !it->second.plan->stale &&
      scenery_batches::kRendererMerges) {
    Plan& plan = *it->second.plan;
    plan.used = g_batches;
    current_run_.assign(plan.segments.size(), -1);
    used_.assign(plan.parts.size(), 0);
  }
}

PartBatch::~PartBatch() {
  t_batch = previous_;
  Flush();
}

bool PartBatch::Keep(uint32_t entry, uint32_t key, double depth, uint32_t lr) {
  if (!t_batch) {
    return false;
  }
  t_batch->entries_.push_back({entry, key, lr, depth});
  return true;
}

bool PartBatch::Prepare(uint32_t model, uint32_t shape, uint32_t world,
                        uint32_t view_projection, uint32_t key, Join& join) {
  return t_batch && t_batch->DoPrepare(model, shape, world, view_projection, key, join);
}

void PartBatch::Committed(const Join& join, uint32_t constants, uint32_t lights,
                          const std::vector<uint32_t>& chunks) {
  if (t_batch) {
    t_batch->DoCommitted(join, constants, lights, chunks);
  }
}

bool PartBatch::DoPrepare(uint32_t model, uint32_t shape, uint32_t world,
                          uint32_t view_projection, uint32_t key, Join& join) {
  noted_.push_back({model, shape, world});
  auto it = g_cars.find(car_);
  if (it == g_cars.end() || !it->second.plan || used_.empty()) {
    return false;
  }
  Plan& plan = *it->second.plan;
  if (plan.stale) {
    return false;
  }
  // The part: from the last one found on (the plan's order), else anywhere.
  const uint32_t n = uint32_t(plan.parts.size());
  uint32_t p = n;
  // A part drawn again in the batch (the same model and world pointer, a
  // scratch matrix) takes its plan part again.
  for (uint32_t pass = 0; pass < 2 && p == n; pass++) {
    for (uint32_t i = 0; i < n; i++) {
      const uint32_t at = (cursor_ + i) % n;
      if ((pass == 1 || !used_[at]) && plan.parts[at].model == model &&
          plan.parts[at].shape == shape && plan.parts[at].world == world) {
        p = at;
        break;
      }
    }
  }
  if (p == n) {
    unplanned_ = true;
    return false;
  }
  const Part& part = plan.parts[p];
  if (part.joined.empty()) {
    return false;
  }
  // Unchanged since the plan: the shape's streams and each joined material.
  const auto now = sl::PartShapeInfo(model, shape, 0);
  if (!now || !PartUnchanged(part, *now)) {
    plan.stale = true;
    return false;
  }
  for (const Material& m : part.joined) {
    const auto info = sl::PartMaterialInfo(model, now->first + kRecordBytes * m.material);
    if (!info || !SameMaterial(*info, m.info)) {
      plan.stale = true;
      return false;
    }
  }
  join.own.assign(size_t(part.count), {});
  join.segments.clear();
  join.plan_part = p;
  join.key = key;
  join.world = world;
  join.view_projection = view_projection;
  {
    for (uint32_t w = 0; w < 16; w++) {
      const uint32_t a = guest::LoadU32(world + 4 * w);
      const uint32_t b = guest::LoadU32(view_projection + 4 * w);
      std::memcpy(join.world_bytes.data() + 4 * w, &a, 4);
      std::memcpy(join.view_projection_bytes.data() + 4 * w, &b, 4);
    }
  }
  for (const Material& m : part.joined) {
    join.own[m.material].skip = true;
    auto seg = std::find_if(join.segments.begin(), join.segments.end(),
                            [&](const Join::Segment& s) { return s.segment == m.segment; });
    if (seg == join.segments.end()) {
      Join::Segment& s = join.segments.emplace_back();
      s.segment = m.segment;
      s.segment_part = m.segment_part;
      s.picks.assign(size_t(part.count), {});
      for (auto& pick : s.picks) {
        pick.skip = true;
      }
      seg = join.segments.end() - 1;
    }
    seg->materials++;
    seg->triangles += m.triangles;
  }
  // Each segment's markers: on from its run's, or a run of its own.
  for (Join::Segment& s : join.segments) {
    const int32_t r = current_run_[s.segment];
    const bool goes_on = r >= 0 && runs_[size_t(r)].last_part + 1 == s.segment_part &&
                         runs_[size_t(r)].view_projection_bytes == join.view_projection_bytes &&
                         runs_[size_t(r)].key == key &&
                         runs_[size_t(r)].materials + s.materials <= kMaxRunMaterials;
    s.new_run = !goes_on;
    uint32_t number = goes_on ? runs_[size_t(r)].materials : 0;
    uint32_t end = goes_on ? runs_[size_t(r)].triangles : 0;
    for (const Material& m : part.joined) {
      if (m.segment != s.segment) {
        continue;
      }
      end += m.triangles;
      s.picks[m.material] = {false, int32_t(number++), end};
    }
  }
  return true;
}

void PartBatch::DoCommitted(const Join& join, uint32_t constants, uint32_t lights,
                            const std::vector<uint32_t>& chunks) {
  for (size_t i = 0; i < join.segments.size() && i < chunks.size(); i++) {
    const Join::Segment& s = join.segments[i];
    if (s.new_run) {
      current_run_[s.segment] = int32_t(runs_.size());
      runs_.push_back({s.segment, s.segment_part, s.segment_part, s.materials, s.triangles,
                       constants, lights, join.key, join.world, join.view_projection,
                       join.world_bytes, join.view_projection_bytes,
                       {{s.segment_part, constants, chunks[i]}}});
    } else {
      Run& run = runs_[size_t(current_run_[s.segment])];
      run.last_part = s.segment_part;
      run.materials += s.materials;
      run.triangles += s.triangles;
      run.pieces.push_back({s.segment_part, constants, chunks[i]});
    }
  }
  used_[join.plan_part] = 1;
  cursor_ = join.plan_part + 1;
}

void PartBatch::Flush() {
  const uint32_t list = guest::LoadU32(kRecordList);
  CarState* car = nullptr;
  if (auto it = g_cars.find(car_); it != g_cars.end()) {
    car = &it->second;
  }
  // Each run's draw: the joined streams, from its first part's indices.
  std::vector<uint32_t> run_draws(runs_.size(), 0);
  if (!runs_.empty() && car && car->plan) {
    car->plan->used = g_batches;
    for (size_t r = 0; r < runs_.size(); r++) {
      const Run& run = runs_[r];
      const Segment& g = car->plan->segments[run.segment];
      const uint32_t first = g.parts[run.first_part].first_index;
      sl::PartShape shape = g.shape;
      shape.strides[kPartStream] += 4;  // the part word
      const auto draw = sl::RecordJoinedDraw(shape, g.buffers,
                                             g.index_headers[first / kIndicesAHeader],
                                             first % kIndicesAHeader, run.triangles);
      if (draw) {
        run_draws[r] = *draw;
      } else {
        static int logged = 0;
        if (logged++ < 5) {
          ITC_LOG_ERROR("merged car parts: no room for a joined draw ({} materials left out)",
                        run.materials);
        }
      }
    }
  }
  std::vector<uint8_t> run_done(runs_.size(), 0);
  // Runs of the same key (the queue's bucket) a combined entry each: each
  // entry's three items, then the key's joined runs (their first part's
  // constants and lights, their chunks, their draw). The runs go last: a
  // material that doesn't set sampler 6 (the sphere map) uses the one an
  // earlier material left (model_draws.cpp, SetsSampler6), which the parts'
  // own items set.
  for (size_t first = 0; first < entries_.size();) {
    size_t end = first + 1;
    while (end < entries_.size() && entries_[end].key == entries_[first].key) {
      end++;
    }
    const uint32_t key = entries_[first].key;
    std::vector<uint32_t> items;
    for (size_t i = first; i < end; i++) {
      for (uint32_t item = 0; item < 3; item++) {
        items.push_back(command_list::Load(entries_[i].entry + 16 * item + 4));
      }
    }
    const size_t own_items = items.size();
    for (size_t r = 0; r < runs_.size(); r++) {
      if (run_done[r] || runs_[r].key != key) {
        continue;
      }
      run_done[r] = 1;
      if (!run_draws[r]) {
        continue;
      }
      // The lights, then each part's constants, its marker (its matrices
      // taken) and its chunk (its materials' markers), then the draw.
      const size_t before = items.size();
      items.push_back(runs_[r].lights);
      bool recorded = true;
      for (const Run::Piece& piece : runs_[r].pieces) {
        const auto marker = sl::RecordPartMarker(piece.segment_part);
        if (!marker) {
          recorded = false;
          break;
        }
        items.push_back(piece.constants);
        items.push_back(*marker);
        items.push_back(piece.chunk);
      }
      if (!recorded) {
        items.resize(before);
        static int logged = 0;
        if (logged++ < 5) {
          ITC_LOG_ERROR("merged car parts: no room for a run's part markers ({} materials left "
                        "out)",
                        runs_[r].materials);
        }
        continue;
      }
      items.push_back(run_draws[r]);
    }
    const bool runs = items.size() > own_items;
    const uint32_t count = uint32_t(end - first);
    uint32_t combined = 0;
    if (count > 1 || runs) {
      command_list::OpenChunk(list);
      combined = command_list::AllocateSlots(list, uint32_t(items.size()));
      command_list::CloseChunk(list);
    }
    if (combined == 0) {
      if (runs) {
        static int logged = 0;
        if (logged++ < 5) {
          ITC_LOG_ERROR("merged car parts: no room for a car's entry (its joined draws left "
                        "out)");
        }
      }
      for (size_t i = first; i < end; i++) {
        const Entry& e = entries_[i];
        calls_.draw.submit(calls_.draw.user, e.entry, e.key, e.depth, sp_, e.lr);
      }
    } else {
      double depth = entries_[first].depth;
      for (size_t i = first; i < end; i++) {
        depth = std::min(depth, entries_[i].depth);
      }
      for (size_t i = 0; i < items.size(); i++) {
        const uint32_t to = combined + 16 * uint32_t(i);
        command_list::StoreU16(to + 2, i + 1 == items.size() ? 4 : 3);
        command_list::Store(to + 4, items[i]);
      }
      calls_.draw.submit(calls_.draw.user, combined, key, depth, sp_, entries_[first].lr);
    }
    first = end;
  }
  for (size_t r = 0; r < runs_.size(); r++) {
    if (!run_done[r]) {
      static int logged = 0;
      if (logged++ < 5) {
        ITC_LOG_ERROR("merged car parts: a joined run's key had no entry ({} materials left "
                      "out)",
                      runs_[r].materials);
      }
    }
  }
  entries_.clear();
  runs_.clear();

  // The plan: made (again) from what this batch drew, when there's none, its
  // world matrices changed, or a part isn't in it.
  if (!noted_.empty() && scenery_batches::kRendererMerges) {
    std::vector<uint32_t> order;  // the worlds, in the order first drawn
    for (const Noted& n : noted_) {
      if (std::find(order.begin(), order.end(), n.world) == order.end()) {
        order.push_back(n.world);
      }
    }
    std::vector<uint32_t> worlds = order;
    std::sort(worlds.begin(), worlds.end());
    CarState& state = g_cars[car_];
    const bool wanted = !state.plan || state.plan->stale || unplanned_ ||
                        state.plan->worlds != worlds;
    if (wanted && g_batches >= state.next_build) {
      // In the order drawn (a run is consecutive parts of a segment), a
      // part drawn twice (a mirror's model) a plan part each time.
      std::vector<std::array<uint32_t, 3>> drawn;
      for (const Noted& n : noted_) {
        drawn.push_back({n.model, n.shape, n.world});
      }
      ITC_LOG_INFO("merged car parts: car {:08X} plan made (build {}): {} parts in {} worlds; "
                   "{}{}{}{}",
                   car_, state.builds + 1, drawn.size(), worlds.size(),
                   !state.plan ? "first" : "", state.plan && state.plan->stale ? "stale " : "",
                   unplanned_ ? "unplanned " : "",
                   state.plan && state.plan->worlds != worlds ? "worlds" : "");
      if (state.plan) {
        FreePlan(*state.plan);
      }
      state.plan = Build(drawn, std::move(worlds));
      state.plan->used = state.plan->built = g_batches;
      state.builds++;
      state.next_build = state.builds > 3 ? g_batches + kBuildBackoff : 0;
    }
  }
  noted_.clear();
  // Plans not drawn with for a while (the car gone) freed.
  if (g_batches % 600 == 0) {
    for (auto it = g_cars.begin(); it != g_cars.end();) {
      if (it->second.plan && it->second.plan->used + kUnusedBatches < g_batches) {
        FreePlan(*it->second.plan);
        it = g_cars.erase(it);
      } else {
        ++it;
      }
    }
  }
}

}  // namespace car_draw
