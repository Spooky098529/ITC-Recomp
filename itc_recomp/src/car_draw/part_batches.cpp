// A car's group 0 entries in one, and its parts drawn a vertex shader at a
// time (--merged_car_parts; car_draw.h, PartBatch; docs/scenery-batches.md,
// "Next: the car").

#include "car_draw/car_draw.h"

#include "base/log.h"
#include "draws/cars/cars.h"
#include "command_list/command_list.h"
#include "guest.h"
#include "models/memory_blocks.h"
#include "models/model_load.h"
#include "native/shaders.h"
#include "native/state.h"
#include "native/texture_layers.h"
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

// A float's bits as a stream's endian mode (0 none, 1 8-in-16, 2 8-in-32,
// 3 16-in-32) has its words, which the vertex arena swaps back as it
// copies the stream in.
uint32_t StreamWord(uint32_t v, uint32_t endian) {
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
uint32_t FloatWord(float f, uint32_t endian) { return StreamWord(std::bit_cast<uint32_t>(f), endian); }

// The words after each vertex of stream 0's copy: the part's number in its
// segment, the layers of stages 0 and 1, vertex c9-c12's x and y (floats;
// the car part versions of the vertex shaders, native/shader_ports.cpp).
constexpr uint32_t kCarLayerWords = 11;

// A segment's group: materials of its parts with the same state but their
// textures' layers and offsets, drawn a run at a time.
struct Group {
  uint32_t classes[2] = {};
  bool sets_sampler6 = false;
  std::vector<uint32_t> index_headers;  // from index kIndicesAHeader * n on
  std::vector<uint32_t> part_first;     // by segment part: its first triangle (and the end)
  // Our car draws (draws/cars/cars.h): its pixel shader's microcode hash
  // and its indices' first in the segment's mesh.
  uint64_t pixel_hash = 0;
  uint32_t our_first_index = 0;
};

// A segment: a vertex shader's joined materials (with the same streams).
struct Segment {
  sl::PartShape shape;  // its first part's: the declaration, streams, strides
  uint32_t vertex_shader = 0;
  uint64_t vertex_hash = 0;  // its microcode's: objects that share it share a segment
  uint32_t endians[3] = {};
  uint32_t buffers[3] = {};  // the copied streams' headers
  struct Part {
    uint32_t plan_part = 0;
    // Until the plan's finished: the part's streams' bytes and vertices.
    const uint8_t* bytes[3] = {};
    uint32_t vertices = 0;
  };
  std::vector<Part> parts;
  std::vector<Group> groups;
  uint32_t our_mesh = 0;  // our car draws' mesh of its copy (0: none)
};

struct Material {
  uint32_t material = 0;  // its number in the group
  uint32_t segment = 0, segment_part = 0, triangles = 0;
  sl::PartMaterial info;
  uint32_t group = 0;
  bool first_in_part = false;  // its group's first in its part: records the state
  uint32_t textures[3] = {};   // as recorded (the capture)
  uint32_t offsets[8] = {}, thirds[4] = {};
  std::vector<uint32_t> indices;  // until finished: its triangles, the part's numbers
};

struct Part {
  uint32_t model = 0, shape = 0;
  uint32_t world = 0;  // the world matrix it was drawn with
  int32_t count = 0;
  uint32_t streams = 0;
  uint32_t buffers[3] = {};
  uint32_t words[3][2] = {};  // their headers' +24 and +28
  std::vector<Material> joined;
  bool captured = false;
};

struct Plan {
  std::vector<uint32_t> worlds;  // the world matrices its parts were drawn with, sorted
  std::vector<Part> parts;
  std::vector<Segment> segments;
  bool finished = false;  // the groups made and the copies written
  std::vector<uint32_t> acquired;  // textures given layers (TextureLayers_Acquire)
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
  for (Segment& g : plan.segments) {
    draws::cars::DestroySegmentMesh(g.our_mesh);
    g.our_mesh = 0;
  }
  if (plan.data) {
    models::FreeLater(plan.data);
  }
  if (plan.headers) {
    models::FreeLater(plan.headers);
  }
  plan.data = plan.headers = 0;
  for (uint32_t t : plan.acquired) {
    native::TextureLayers_Release(t);
  }
  plan.acquired.clear();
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
// drawn: its parts' joinable materials in segments, their triangles kept;
// finished (Finish) once their textures are known.
std::shared_ptr<Plan> Build(const std::vector<std::array<uint32_t, 3>>& drawn,
                            std::vector<uint32_t> worlds) {
  auto plan = std::make_shared<Plan>();
  plan->worlds = std::move(worlds);
  const bool verbose = g_builds_logged++ < 8;
  uint32_t joined_materials = 0, before = 0;
  for (const auto& [model, shape_index, world] : drawn) {
    Part part;
    part.model = model;
    part.shape = shape_index;
    part.world = world;
    const auto shape = sl::PartShapeInfo(model, shape_index, 0);
    const uint32_t p = uint32_t(plan->parts.size());
    if (!shape || shape->skinned || shape->count <= 0) {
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
    uint32_t endians[3] = {};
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
      const uint32_t size = (part.words[k][1] >> 2 & 0xFFFFFF) * 4;
      endians[k] = part.words[k][1] & 3;
      bytes[k] = guest::PlainRange(part.words[k][0] & ~3u, size);
      if (!bytes[k]) {
        readable = false;
        break;
      }
      vertices = std::min(vertices, size / shape->strides[k]);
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
      if (info->blend != kOpaque || info->render_target || info->textures > 3 ||
          (info->primitive_type != 4 && info->primitive_type != 6)) {
        if (verbose) {
          ITC_LOG_INFO("merged car parts: part {:08X} material {} left out: blend {:08X} target {} "
                       "type {} textures {} ps {:016X} vs {:016X}",
                       model, j, info->blend, info->render_target, info->primitive_type,
                       info->textures, PixelShaderHash(info->pixel_shader),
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
        // (A segment's parts are its draws' matrices: at most kCarParts.)
        const bool room = g.parts.size() < kCarParts || g.parts.back().plan_part == p;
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
      }
      Segment& g = plan->segments[s];
      if (g.parts.empty() || g.parts.back().plan_part != p) {
        Segment::Part& sp = g.parts.emplace_back();
        sp.plan_part = p;
        std::copy(bytes, bytes + 3, sp.bytes);
        sp.vertices = vertices;
      }
      Material m;
      m.material = uint32_t(j);
      m.segment = s;
      m.segment_part = uint32_t(g.parts.size() - 1);
      m.triangles = uint32_t(triangles.size() / 3);
      m.info = *info;
      m.indices = std::move(triangles);
      part.joined.push_back(std::move(m));
      joined_materials++;
    }
    plan->parts.push_back(std::move(part));
  }
  if (verbose) {
    ITC_LOG_INFO("merged car parts: a car's plan: {} parts, {} of {} materials in {} segments",
                 plan->parts.size(), joined_materials, before, plan->segments.size());
  }
  return plan;
}

// Every part with joinable materials has had them recorded (their textures
// noted).
bool Captured(const Plan& plan) {
  for (const Part& part : plan.parts) {
    if (!part.joined.empty() && !part.captured) {
      return false;
    }
  }
  return true;
}

// The plan finished: the materials' groups, the copies of the segments'
// streams (each material's vertices, stream 0 with kCarLayerWords after
// each) and each group's indices, in memory the GPU alone reads. Materials
// that can't join a group are left to their parts. False with nothing
// joined (no memory).
bool Finish(Plan& plan) {
  plan.finished = true;
  struct Key {
    uint32_t segment;
    std::vector<uint32_t> words;
    bool operator<(const Key& o) const {
      return segment != o.segment ? segment < o.segment : words < o.words;
    }
  };
  std::map<Key, uint32_t> groups;  // to its number in its segment
  struct Words {
    uint32_t layers[2];
  };
  std::vector<std::vector<Words>> layer_words(plan.parts.size());
  for (size_t p = 0; p < plan.parts.size(); p++) {
    Part& part = plan.parts[p];
    std::vector<Material> kept;
    for (Material& m : part.joined) {
      const uint32_t record = sl::PartShapeInfo(part.model, part.shape, 0)->first +
                              kRecordBytes * m.material;
      auto key = sl::PartMaterialGroupKey(part.model, record, m.textures);
      if (!key) {
        continue;
      }
      // The shaders by their microcode (each part has its own objects over
      // the same few; the vertex shader's is the segment's).
      const uint64_t pixel_hash = PixelShaderHash(m.info.pixel_shader);
      key->key[0] = uint32_t(pixel_hash);
      key->key[1] = uint32_t(pixel_hash >> 32);
      plan.acquired.insert(plan.acquired.end(), key->acquired.begin(), key->acquired.end());
      Segment& g = plan.segments[m.segment];
      auto [at, added] = groups.try_emplace({m.segment, std::move(key->key)},
                                            uint32_t(g.groups.size()));
      if (added) {
        Group& group = g.groups.emplace_back();
        group.classes[0] = key->classes[0];
        group.classes[1] = key->classes[1];
        group.sets_sampler6 = key->sets_sampler6;
        group.pixel_hash = pixel_hash;
      }
      m.group = at->second;
      sl::PartMaterialOffsets(part.model, record, m.offsets, m.thirds);
      layer_words[p].push_back({{key->layers[0], key->layers[1]}});
      kept.push_back(std::move(m));
    }
    part.joined = std::move(kept);
    // Each group's first in the part records its state.
    std::vector<std::pair<uint32_t, uint32_t>> seen;  // (segment, group)
    for (Material& m : part.joined) {
      const std::pair<uint32_t, uint32_t> sg{m.segment, m.group};
      m.first_in_part = std::find(seen.begin(), seen.end(), sg) == seen.end();
      if (m.first_in_part) {
        seen.push_back(sg);
      }
    }
  }
  // The copies: a segment's streams, part after part, each part's
  // materials' vertices (from its lowest to its highest) one after another.
  // `starts[p][i]`: part p's material i's first vertex in its segment's
  // copy, less its lowest.
  std::vector<std::vector<int64_t>> starts(plan.parts.size());
  std::vector<std::array<std::vector<uint8_t>, 3>> streams(plan.segments.size());
  for (size_t s = 0; s < plan.segments.size(); s++) {
    Segment& g = plan.segments[s];
    uint32_t vertices = 0;
    for (uint32_t sp = 0; sp < g.parts.size(); sp++) {
      const Segment::Part& gp = g.parts[sp];
      Part& part = plan.parts[gp.plan_part];
      starts[gp.plan_part].resize(part.joined.size());
      for (size_t i = 0; i < part.joined.size(); i++) {
        const Material& m = part.joined[i];
        if (m.segment != s) {
          continue;
        }
        const auto [lo, hi] = std::minmax_element(m.indices.begin(), m.indices.end());
        const uint32_t n = *hi - *lo + 1;
        starts[gp.plan_part][i] = int64_t(vertices) - *lo;
        for (uint32_t k = 0; k < g.shape.streams; k++) {
          const uint32_t stride = g.shape.strides[k];
          const uint8_t* from = gp.bytes[k] + size_t(*lo) * stride;
          auto& out = streams[s][k];
          if (k != 0) {
            out.insert(out.end(), from, from + size_t(n) * stride);
            continue;
          }
          // Stream 0: each vertex followed by its words.
          const uint32_t e = g.endians[0];
          const Words& w = layer_words[gp.plan_part][i];
          uint32_t words[kCarLayerWords] = {FloatWord(float(sp), e),
                                            FloatWord(float(w.layers[0]), e),
                                            FloatWord(float(w.layers[1]), e)};
          for (uint32_t o = 0; o < 8; o++) {
            words[3 + o] = StreamWord(m.offsets[o], e);
          }
          const size_t at = out.size();
          out.resize(at + size_t(n) * (stride + 4 * kCarLayerWords));
          for (uint32_t v = 0; v < n; v++) {
            uint8_t* to = out.data() + at + size_t(v) * (stride + 4 * kCarLayerWords);
            std::memcpy(to, from + size_t(v) * stride, stride);
            std::memcpy(to + stride, words, sizeof(words));
          }
        }
        vertices += n;
      }
    }
  }
  // Each group's indices: its members' triangles, part after part.
  struct GroupIndices {
    std::vector<uint32_t> indices;
  };
  std::vector<std::vector<GroupIndices>> group_indices(plan.segments.size());
  for (size_t s = 0; s < plan.segments.size(); s++) {
    Segment& g = plan.segments[s];
    group_indices[s].resize(g.groups.size());
    for (Group& group : g.groups) {
      group.part_first.assign(g.parts.size() + 1, 0);
    }
    for (uint32_t sp = 0; sp < g.parts.size(); sp++) {
      const uint32_t p = g.parts[sp].plan_part;
      const Part& part = plan.parts[p];
      for (size_t gi = 0; gi < g.groups.size(); gi++) {
        auto& out = group_indices[s][gi].indices;
        g.groups[gi].part_first[sp] = uint32_t(out.size() / 3);
        for (size_t i = 0; i < part.joined.size(); i++) {
          const Material& m = part.joined[i];
          if (m.segment != s || m.group != gi) {
            continue;
          }
          for (uint32_t v : m.indices) {
            out.push_back(uint32_t(int64_t(v) + starts[p][i]));
          }
        }
      }
    }
    for (size_t gi = 0; gi < g.groups.size(); gi++) {
      g.groups[gi].part_first[g.parts.size()] =
          uint32_t(group_indices[s][gi].indices.size() / 3);
    }
  }
  // The block: each segment's streams and groups' indices, 256-byte aligned.
  uint32_t data_bytes = 0, header_count = 0;
  for (size_t s = 0; s < plan.segments.size(); s++) {
    for (uint32_t k = 0; k < plan.segments[s].shape.streams; k++) {
      data_bytes += Align(uint32_t(streams[s][k].size()), 256);
      header_count++;
    }
    for (const GroupIndices& gi : group_indices[s]) {
      const uint32_t n = uint32_t(gi.indices.size());
      data_bytes += Align(n * 4, 256);
      header_count += (n + kIndicesAHeader - 1) / kIndicesAHeader;
    }
  }
  auto drop = [&plan] {
    for (Part& part : plan.parts) {
      part.joined.clear();
    }
    plan.segments.clear();
  };
  if (data_bytes == 0) {
    drop();
    return false;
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
    drop();
    return false;
  }
  plan.data = data;
  plan.headers = headers;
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
  uint32_t draws = 0, materials = 0;
  for (size_t s = 0; s < plan.segments.size(); s++) {
    Segment& g = plan.segments[s];
    const Part& first = plan.parts[g.parts[0].plan_part];
    // The streams, a header each (a copy of the first part's, at its data
    // and size).
    for (uint32_t k = 0; k < g.shape.streams; k++) {
      const auto& bytes = streams[s][k];
      std::memcpy(dp + d, bytes.data(), bytes.size());
      uint8_t* header = hp + h * kHeaderBytes;
      const uint8_t* original = guest::PlainRange(first.buffers[k], kHeaderBytes);
      if (original) {
        std::memcpy(header, original, kHeaderBytes);
      }
      put_word(header, 24, (data + d) | (first.words[k][0] & 3));
      put_word(header, 28, uint32_t(bytes.size() / 4) << 2 | (first.words[k][1] & 3));
      g.buffers[k] = headers + h * kHeaderBytes;
      buffers.push_back({g.buffers[k], false});
      h++;
      d += Align(uint32_t(bytes.size()), 256);
    }
    // Each group's indices, 32-bit, in the 8-in-32 byte order (the header a
    // copy of the first part's first record's).
    const uint8_t* record = nullptr;
    for (const Segment::Part& gp : g.parts) {
      const Part& part = plan.parts[gp.plan_part];
      for (const Material& m : part.joined) {
        if (!record && m.segment == s) {
          record = guest::PlainRange(
              sl::PartShapeInfo(part.model, part.shape, 0)->first + kRecordBytes * m.material,
              kRecordBytes);
        }
      }
    }
    for (size_t gi = 0; gi < g.groups.size() && record; gi++) {
      const auto& indices = group_indices[s][gi].indices;
      const uint32_t index_data = data + d;
      for (size_t i = 0; i < indices.size(); i++) {
        put_word(dp + d, uint32_t(4 * i), indices[i]);
      }
      const uint32_t n = uint32_t(indices.size());
      for (uint32_t from = 0; from < n; from += kIndicesAHeader) {
        uint8_t* header = hp + h * kHeaderBytes;
        std::memcpy(header, record + kIndexHeader, kHeaderBytes);
        put_word(header, 0, (word(header, 0) & ~(7u << 29)) | 1u << 31 | 2u << 29);
        put_word(header, 24, index_data + 4 * from);
        put_word(header, 28, 4 * (n - from));
        g.groups[gi].index_headers.push_back(headers + h * kHeaderBytes);
        buffers.push_back({headers + h * kHeaderBytes, true});
        h++;
      }
      d += Align(n * 4, 256);
      draws++;
    }
    for (Segment::Part& gp : g.parts) {
      std::fill(std::begin(gp.bytes), std::end(gp.bytes), nullptr);
    }
  }
  native::VertexArena_GpuOnlyBlock(data, buffers);
  // Our car draws: each segment's copy as a mesh of ours, its groups'
  // indices one after another.
  if (draws::cars::Enabled()) {
    for (size_t s = 0; s < plan.segments.size(); s++) {
      Segment& g = plan.segments[s];
      std::vector<uint32_t> indices;
      for (size_t gi = 0; gi < g.groups.size(); gi++) {
        g.groups[gi].our_first_index = uint32_t(indices.size());
        const auto& from = group_indices[s][gi].indices;
        indices.insert(indices.end(), from.begin(), from.end());
      }
      draws::cars::SegmentStreams in;
      in.declaration = g.shape.declaration;
      in.stream_count = g.shape.streams;
      uint32_t vertices = 0;
      for (uint32_t k = 0; k < g.shape.streams && k < 3; k++) {
        in.bytes[k] = streams[s][k].data();
        in.strides[k] = g.shape.strides[k] + (k == 0 ? 4 * kCarLayerWords : 0);
        in.endians[k] = g.endians[k];
        const uint32_t n = in.strides[k] ? uint32_t(streams[s][k].size() / in.strides[k]) : 0;
        vertices = k == 0 ? n : std::min(vertices, n);
      }
      in.words_at = g.shape.strides[0];
      in.vertex_count = vertices;
      g.our_mesh = vertices ? draws::cars::MakeSegmentMesh(in, indices) : 0;
      if (!g.our_mesh) {
        ITC_LOG_INFO("car draws: a segment (vertex shader {:016X}, declaration {:08X}) has no "
                     "mesh of ours: its runs stay with the replay",
                     g.vertex_hash, g.shape.declaration);
      }
    }
  }
  for (Part& part : plan.parts) {
    for (Material& m : part.joined) {
      m.indices = {};
      materials++;
    }
  }
  ITC_LOG_INFO("merged car parts: a car's plan finished: {} materials in {} groups of {} "
               "segments ({} bytes)",
               materials, draws, plan.segments.size(), data_bytes);
  return true;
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
  Part& part = plan.parts[p];
  if (part.joined.empty()) {
    return false;
  }
  // Unchanged since the plan: the shape's streams and each joined material
  // (and, once its groups are made, its offsets and third floats).
  const auto now = sl::PartShapeInfo(model, shape, 0);
  if (!now || !PartUnchanged(part, *now)) {
    plan.stale = true;
    return false;
  }
  for (const Material& m : part.joined) {
    const uint32_t record = now->first + kRecordBytes * m.material;
    const auto info = sl::PartMaterialInfo(model, record);
    if (!info || !SameMaterial(*info, m.info)) {
      plan.stale = true;
      return false;
    }
    if (plan.finished) {
      uint32_t offsets[8], thirds[4];
      sl::PartMaterialOffsets(model, record, offsets, thirds);
      if (std::memcmp(offsets, m.offsets, sizeof(offsets)) ||
          std::memcmp(thirds, m.thirds, sizeof(thirds))) {
        plan.stale = true;
        return false;
      }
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
  if (!plan.finished) {
    // Recorded as before, their textures noted (the plan's finished with
    // them at the batch's end).
    for (Material& m : part.joined) {
      join.own[m.material].textures = m.textures;
    }
    return true;
  }
  for (const Material& m : part.joined) {
    join.own[m.material].skip = true;
    auto seg = std::find_if(join.segments.begin(), join.segments.end(),
                            [&](const Join::Segment& s) { return s.segment == m.segment; });
    if (seg == join.segments.end()) {
      Join::Segment& s = join.segments.emplace_back();
      s.segment = m.segment;
      s.segment_part = m.segment_part;
      seg = join.segments.end() - 1;
    }
    seg->materials++;
    seg->triangles += m.triangles;
    if (m.first_in_part) {
      // Its group's state: the material recorded with a marker in place of
      // its draw.
      Join::Piece& piece = seg->pieces.emplace_back();
      piece.group = m.group;
      piece.picks.assign(size_t(part.count), {});
      for (auto& pick : piece.picks) {
        pick.skip = true;
      }
      piece.picks[m.material].skip = false;
      piece.picks[m.material].marker = 0;
      piece.record = now->first + kRecordBytes * m.material;
    }
  }
  // Each segment: on from its run, or a run of its own.
  for (Join::Segment& s : join.segments) {
    const int32_t r = current_run_[s.segment];
    s.new_run = !(r >= 0 && runs_[size_t(r)].last_part + 1 == s.segment_part &&
                  runs_[size_t(r)].view_projection_bytes == join.view_projection_bytes &&
                  runs_[size_t(r)].key == key);
  }
  return true;
}

void PartBatch::DoCommitted(const Join& join, uint32_t constants, uint32_t lights,
                            const std::vector<uint32_t>& chunks) {
  used_[join.plan_part] = 1;
  cursor_ = join.plan_part + 1;
  auto it = g_cars.find(car_);
  if (it == g_cars.end() || !it->second.plan) {
    return;
  }
  Plan& plan = *it->second.plan;
  if (!plan.finished) {
    plan.parts[join.plan_part].captured = true;
    return;
  }
  size_t c = 0;
  for (const Join::Segment& s : join.segments) {
    Run::Piece piece{s.segment_part, constants, {}, {}};
    for (const Join::Piece& p : s.pieces) {
      if (c < chunks.size()) {
        piece.chunks.push_back({p.group, chunks[c++]});
        Run::Piece::Material& m = piece.materials.emplace_back();
        m.model = plan.parts[join.plan_part].model;
        m.record = p.record;
        std::copy(std::begin(p.textures), std::end(p.textures), m.textures);
        m.environment = p.environment;
      }
    }
    if (s.new_run) {
      current_run_[s.segment] = int32_t(runs_.size());
      runs_.push_back({s.segment, s.segment_part, s.segment_part, s.materials, s.triangles,
                       constants, lights, join.key, join.world, join.view_projection,
                       join.world_bytes, join.view_projection_bytes, {std::move(piece)}});
    } else {
      Run& run = runs_[size_t(current_run_[s.segment])];
      run.last_part = s.segment_part;
      run.materials += s.materials;
      run.triangles += s.triangles;
      run.pieces.push_back(std::move(piece));
    }
  }
}

void PartBatch::Flush() {
  const uint32_t list = guest::LoadU32(kRecordList);
  CarState* car = nullptr;
  if (auto it = g_cars.find(car_); it != g_cars.end()) {
    car = &it->second;
  }
  // Each run's groups: a state chunk (the first of the run's parts with
  // one) and a draw of the group's triangles of the run's parts.
  std::vector<std::vector<uint32_t>> run_draws(runs_.size());
  std::vector<uint8_t> run_sets_sampler6(runs_.size(), 0);
  if (!runs_.empty() && car && car->plan && car->plan->finished) {
    car->plan->used = g_batches;
    for (size_t r = 0; r < runs_.size(); r++) {
      const Run& run = runs_[r];
      const Segment& g = car->plan->segments[run.segment];
      sl::PartShape shape = g.shape;
      shape.strides[0] += 4 * kCarLayerWords;
      // The groups that set sampler 6 (the car's sphere map) first: a
      // material that doesn't draws with the one an earlier material set,
      // in its own draw one of the car's (with every material joined, no
      // part's own items set it before the runs).
      std::vector<uint32_t> order;
      for (uint32_t pass = 0; pass < 2; pass++) {
        for (uint32_t gi = 0; gi < g.groups.size(); gi++) {
          if (g.groups[gi].sets_sampler6 == (pass == 0)) {
            order.push_back(gi);
          }
        }
      }
      for (const uint32_t gi : order) {
        const Group& group = g.groups[gi];
        const uint32_t first = group.part_first[run.first_part];
        const uint32_t triangles = group.part_first[run.last_part + 1] - first;
        if (triangles == 0) {
          continue;
        }
        uint32_t state = 0;
        for (const Run::Piece& piece : run.pieces) {
          for (const auto& [chunk_group, chunk] : piece.chunks) {
            if (chunk_group == gi && !state) {
              state = chunk;
            }
          }
        }
        const uint32_t start = 3 * first;
        const auto draw = state ? sl::RecordJoinedGroupDraw(
                                      shape, g.buffers, group.index_headers[start / kIndicesAHeader],
                                      start % kIndicesAHeader, triangles, group.classes)
                                : std::nullopt;
        if (draw) {
          run_sets_sampler6[r] |= group.sets_sampler6;
          run_draws[r].push_back(state);
          run_draws[r].push_back(*draw);
        } else {
          static int logged = 0;
          if (logged++ < 5) {
            ITC_LOG_ERROR("merged car parts: a group's draw left out ({})",
                          state ? "no room" : "no state chunk");
          }
        }
      }
    }
  }
  // Our car draws (draws/cars/cars.h, --scene_cars_draws): each run whose
  // groups all have a program of ours drawn from our list, its marker's
  // chunk in place of the run's items.
  std::vector<uint32_t> run_marker(runs_.size(), 0);
  if (draws::cars::Enabled() && !runs_.empty() && car && car->plan && car->plan->finished) {
    for (size_t r = 0; r < runs_.size(); r++) {
      const Run& run = runs_[r];
      const Segment& g = car->plan->segments[run.segment];
      if (!g.our_mesh || run_draws[r].empty()) {
        continue;
      }
      draws::cars::RunDraw rd;
      rd.key = run.key;
      rd.lights = run.lights;
      for (const Run::Piece& piece : run.pieces) {
        if (piece.segment_part < std::size(rd.part_constants)) {
          rd.part_constants[piece.segment_part] = piece.constants;
        }
      }
      for (uint32_t gi = 0; gi < g.groups.size(); gi++) {
        const Group& group = g.groups[gi];
        const uint32_t first = group.part_first[run.first_part];
        const uint32_t triangles = group.part_first[run.last_part + 1] - first;
        if (triangles == 0) {
          continue;
        }
        // The group's first material in the run (the replay's state chunk).
        const Run::Piece::Material* material = nullptr;
        for (const Run::Piece& piece : run.pieces) {
          for (size_t c = 0; c < piece.chunks.size() && !material; c++) {
            if (piece.chunks[c].first == gi && c < piece.materials.size()) {
              material = &piece.materials[c];
            }
          }
          if (material) {
            break;
          }
        }
        if (!material) {
          continue;  // (the replay leaves it out too)
        }
        draws::cars::GroupDraw& d = rd.groups.emplace_back();
        d.mesh = g.our_mesh;
        d.first_index = group.our_first_index + 3 * first;
        d.index_count = 3 * triangles;
        d.vertex_shader = g.vertex_hash;
        d.pixel_shader = group.pixel_hash;
        d.model = material->model;
        d.record = material->record;
        std::copy(std::begin(material->textures), std::end(material->textures), d.textures);
        d.environment = material->environment;
        d.classes[0] = group.classes[0];
        d.classes[1] = group.classes[1];
      }
      if (const auto list = draws::cars::RecordRun(rd)) {
        if (const auto marker = sl::RecordSceneListMarker(*list)) {
          run_marker[r] = *marker;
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
    // The runs that set sampler 6 first (as the groups in a run).
    std::vector<size_t> run_order;
    for (uint32_t pass = 0; pass < 2; pass++) {
      for (size_t r = 0; r < runs_.size(); r++) {
        if (bool(run_sets_sampler6[r]) == (pass == 0)) {
          run_order.push_back(r);
        }
      }
    }
    for (const size_t r : run_order) {
      if (run_done[r] || runs_[r].key != key) {
        continue;
      }
      run_done[r] = 1;
      if (run_marker[r]) {
        items.push_back(run_marker[r]);  // our list in place of its items
        continue;
      }
      if (run_draws[r].empty()) {
        continue;
      }
      // The lights, then each part's constants and marker (its matrices
      // taken), then the groups' state chunks and draws.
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
      items.insert(items.end(), run_draws[r].begin(), run_draws[r].end());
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
    } else if (!wanted && !state.plan->finished && !state.plan->stale &&
               Captured(*state.plan)) {
      // Its textures noted this batch: its groups and copies made.
      Finish(*state.plan);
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
