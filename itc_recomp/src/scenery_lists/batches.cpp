// The course's sections drawn in one draw each (batches.h).

#include "scenery_lists/batches.h"

#include "draws/course_draws.h"

#include "base/flags.h"
#include "base/log.h"
#include "draws/course.h"
#include "draws/course_meshes.h"
#include "draws/shadows/shadows.h"
#include "guest.h"
#include "models/memory_blocks.h"
#include "models/model.h"
#include "models/model_load.h"
#include "native/buffers.h"
#include "native/model_pages.h"
#include "native/texture_layers.h"
#include "scenery_lists/scenery_lists.h"

#include <algorithm>
#include <bit>
#include <cstring>
#include <memory>
#include <atomic>
#include <mutex>
#include <unordered_map>

ITC_FLAG_BOOL(merge_draws, false, "ITC",
              "Draw merging (opt in): fewer draws a frame, for the driver's cost on older PCs. "
              "For now the light trails (--merged_light_trails applies only with it on). The course's plans and copies "
              "(merged objects, docs/scenery-batches.md) are made whatever it is: our course "
              "draws are made from them (docs/shader-rework.md, step 5)");


ITC_FLAG_BOOL(scenery_batches_main, true, "ITC",
              "--scenery_batches for the main passes' color draws (pass types 0-2)");
ITC_FLAG_BOOL(scenery_batches_offset_pairs, true, "ITC",
              "--scenery_batches for the passes with the +28 shader pairs");
ITC_FLAG_BOOL(scenery_batches_depth, true, "ITC",
              "--scenery_batches for the shadows' and the bloom targets' depth");
ITC_FLAG_BOOL(scenery_batches_prepass, true, "ITC",
              "--scenery_batches for the main pass's depth pre-pass");

namespace scenery_batches {

namespace {

constexpr uint32_t kShapeBytes = 544;
constexpr uint32_t kRecordBytes = 512;
constexpr uint32_t kBlockHead = 16;     // a material block's counts before its records
constexpr uint32_t kIndexHeader = 352;  // in a record
constexpr uint32_t kHeaderBytes = 32;
// A shape's vertex buffers' objects (in the shape: the headers ModelBuffers
// lists).
constexpr uint32_t kVertexBufferObjects[3] = {288, 320, 352};

std::mutex g_mutex;
// The plans' vertex copies' bytes, all together (logged).
std::atomic<uint64_t> g_vertex_copy_bytes{0};
// Shared: a draw keeps the plan it found while the loader thread replaces
// or drops it.
std::unordered_map<uint32_t, std::shared_ptr<const Plan>> g_plans;
// The copied shapes' addresses: their models (CopyOf).
std::unordered_map<uint32_t, uint32_t> g_shape_models;

uint32_t Word(const uint8_t* p, uint32_t offset) {
  uint32_t v;
  std::memcpy(&v, p + offset, 4);
  return __builtin_bswap32(v);
}
void PutWord(uint8_t* p, uint32_t offset, uint32_t value) {
  value = __builtin_bswap32(value);
  std::memcpy(p + offset, &value, 4);
}
uint32_t Align(uint32_t v, uint32_t to) { return (v + to - 1) & ~(to - 1); }

// A word in a stream's endian mode (0 none, 1 8-in-16, 2 8-in-32, 3
// 16-in-32), which the vertex arena swaps back as it copies the stream in.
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

}  // namespace

bool ReadTriangles(const uint8_t* record, std::vector<uint32_t>& out) {
  const uint8_t* ib = record + kIndexHeader;
  const uint32_t word0 = Word(ib, 0);
  const bool wide = word0 >> 31;
  const uint32_t endian = word0 >> 29 & 3;
  const uint32_t address = Word(ib, 24);
  const uint32_t bytes = Word(ib, 28);
  const uint32_t type = Word(record, 348);
  const uint32_t count = Word(record, 340);
  if (count == 0 || (type != 4 && type != 6)) {
    return false;
  }
  if ((wide && endian != 2) || (!wide && endian != 1)) {
    return false;
  }
  const uint32_t indices = type == 4 ? 3 * count : count + 2;
  const uint32_t size = wide ? 4 : 2;
  if (uint64_t(indices) * size > bytes) {
    return false;
  }
  const uint8_t* p = guest::PlainRange(address, indices * size);
  if (!p) {
    return false;
  }
  auto at = [&](uint32_t i) -> uint32_t {
    return wide ? Word(p, 4 * i) : uint32_t(p[2 * i]) << 8 | p[2 * i + 1];
  };
  if (type == 4) {
    for (uint32_t i = 0; i < indices; i++) {
      out.push_back(at(i));
    }
    return true;
  }
  const uint32_t restart = wide ? 0xFFFFFFFFu : 0xFFFFu;
  uint32_t run = 0, a = 0, b = 0;
  for (uint32_t i = 0; i < indices; i++) {
    const uint32_t v = at(i);
    if (v == restart) {
      run = 0;
      continue;
    }
    if (run >= 2 && a != b && b != v && a != v) {
      const bool odd = (run - 2) & 1;
      out.push_back(odd ? b : a);
      out.push_back(odd ? a : b);
      out.push_back(v);
    }
    a = b;
    b = v;
    run++;
  }
  return true;
}

namespace {

// Whether a group 0 material can be in the joined draw: drawn with a
// shared shader pair (the course's), no more than three textures, no
// material animation.
bool Joinable(const uint8_t* r) {
  return Word(r, 392) != 0 && Word(r, 128) <= 3 && Word(r, 396) == 0xFFFFFFFFu;
}


}  // namespace

void Build(uint32_t model) {
  const uint32_t vertex_data = guest::LoadU32(model + 20);
  const uint32_t shapes = guest::LoadU32(model + 40);
  const uint32_t count = guest::LoadU32(model + 412);
  if (vertex_data == 0 || shapes == 0 || count == 0 || count > 0x10000) {
    return;
  }
  const uint8_t* all = guest::PlainRange(shapes, count * kShapeBytes);
  if (!all) {
    return;
  }
  // Each shape's copy: every material's triangles read (a shape with one
  // it can't read isn't copied, drawn from its own buffers as before), each
  // material's vertices a range of the copy, its triangles moved there.
  struct Copied {
    bool ok = false;
    uint32_t block = 0, materials = 0;
    const uint8_t* records = nullptr;
    std::vector<std::vector<uint32_t>> triangles;  // by material, in the copy
    std::vector<uint32_t> vertex_first, vertex_count;
    uint32_t streams = 0;
    uint32_t header[3] = {}, word24[3] = {}, word28[3] = {}, stride[3] = {};
    std::vector<uint8_t> bytes[3];
    uint32_t declaration = 0, vertices = 0;  // the shape's, and the copy's count
  };
  std::vector<Copied> copied(count);
  std::vector<uint32_t> copied_objects;
  for (uint32_t i = 0; i < count; i++) {
    const uint8_t* sh = all + i * kShapeBytes;
    if (Word(sh, 428) == 1) {
      continue;  // skinned
    }
    Copied& c = copied[i];
    c.block = Word(sh, 396);
    const uint8_t* head = guest::PlainRange(c.block, kBlockHead);
    if (!head) {
      continue;
    }
    c.materials = Word(head, 8);
    c.records = guest::PlainRange(c.block + kBlockHead, c.materials * kRecordBytes);
    if (!c.records || c.materials == 0 || c.materials > 0x1000) {
      continue;
    }
    const auto shape = scenery_lists::PartShapeInfo(model, i, 0);
    if (!shape || shape->skinned || shape->streams < 2 || shape->streams > 3 ||
        shape->first != c.block + kBlockHead) {
      continue;
    }
    c.streams = shape->streams;
    c.declaration = shape->declaration;
    const uint8_t* bytes[3] = {};
    uint32_t vertices = UINT32_MAX;
    for (uint32_t k = 0; k < c.streams; k++) {
      c.header[k] = shape->buffers[k];
      c.stride[k] = shape->strides[k];
      if (!c.header[k] || c.stride[k] == 0 || c.stride[k] % 4 != 0) {
        vertices = 0;
        break;
      }
      c.word24[k] = guest::LoadU32(c.header[k] + 24);
      c.word28[k] = guest::LoadU32(c.header[k] + 28);
      const uint32_t size = (c.word28[k] >> 2 & 0xFFFFFF) * 4;
      bytes[k] = guest::PlainRange(c.word24[k] & ~3u, size);
      if (!bytes[k]) {
        vertices = 0;
        break;
      }
      vertices = std::min(vertices, size / c.stride[k]);
    }
    if (vertices == 0 || vertices == UINT32_MAX) {
      continue;
    }
    c.triangles.resize(c.materials);
    bool readable = true;
    for (uint32_t j = 0; j < c.materials && readable; j++) {
      readable = ReadTriangles(c.records + j * kRecordBytes, c.triangles[j]);
      for (uint32_t v : c.triangles[j]) {
        readable = readable && v < vertices;
      }
    }
    if (!readable) {
      continue;
    }
    std::vector<uint32_t> from;
    std::vector<uint32_t> copy_of(vertices, UINT32_MAX);
    for (uint32_t j = 0; j < c.materials; j++) {
      const size_t first = from.size();
      for (uint32_t& v : c.triangles[j]) {
        uint32_t& n = copy_of[v];
        if (n == UINT32_MAX) {
          n = uint32_t(from.size());
          from.push_back(v);
        }
        v = n;
      }
      for (size_t n = first; n < from.size(); n++) {
        copy_of[from[n]] = UINT32_MAX;
      }
      c.vertex_first.push_back(uint32_t(first));
      c.vertex_count.push_back(uint32_t(from.size() - first));
    }
    for (uint32_t k = 0; k < c.streams; k++) {
      const uint32_t stride = c.stride[k];
      const uint32_t out_stride = stride + (k == 0 ? 4 * kLayerWords : 0);
      c.bytes[k].assign(from.size() * out_stride, 0);
      for (size_t n = 0; n < from.size(); n++) {
        std::memcpy(c.bytes[k].data() + n * out_stride, bytes[k] + size_t(from[n]) * stride,
                    stride);
      }
    }
    c.vertices = uint32_t(from.size());
    c.ok = true;
    for (uint32_t k = 0; k < 3; k++) {
      copied_objects.push_back(shapes + i * kShapeBytes + kVertexBufferObjects[k]);
    }
    for (uint32_t j = 0; j < c.materials; j++) {
      copied_objects.push_back(c.block + kBlockHead + j * kRecordBytes + kIndexHeader);
    }
  }
  struct Segment {
    const uint8_t* first = nullptr;  // a record whose index header the segment's copies
    std::vector<uint32_t> records, ends, indices;
    std::vector<uint32_t> vertex_first, vertex_count;
  };
  struct Built {
    uint32_t shape, pass;
    std::vector<Segment> segments;
    std::vector<uint8_t> joined;
  };
  std::vector<Built> built;
  uint32_t draws_before = 0, draws_after = 0, segments = 0;
  // Each pair offset's segments (merged objects: their groups made apart,
  // over the shape's one copy).
  const uint32_t passes = uint32_t(kPairOffsets.size());
  for (uint32_t pass = 0; pass < passes; pass++) {
    for (uint32_t i = 0; i < count; i++) {
      const Copied& c = copied[i];
      if (!c.ok || c.materials < 2) {
        continue;
      }
      // The joinable ones, a segment a vertex shader.
      struct Pick {
        uint32_t j, vertex_shader, pair;
      };
      std::vector<Pick> order;
      for (uint32_t j = 0; j < c.materials; j++) {
        const uint8_t* r = c.records + j * kRecordBytes;
        if (Joinable(r)) {
          const uint32_t pair = Word(r, 392) + kPairOffsets[pass];
          order.push_back({j, models::SharedVertexShader(pair), pair});
        }
      }
      // By vertex shader only, the game's order kept inside each: a decal
      // drawn after the face it lies on, as the game draws them (same-depth
      // pieces otherwise fight).
      std::stable_sort(order.begin(), order.end(), [](const Pick& x, const Pick& y) {
        return x.vertex_shader < y.vertex_shader;
      });
      Built b;
      b.shape = i;
      b.pass = pass;
      b.joined.assign(c.materials, 0);
      for (size_t n = 0; n < order.size(); n++) {
        if (n == 0 || order[n].vertex_shader != order[n - 1].vertex_shader ||
            b.segments.back().records.size() >= kMaxSegmentMaterials) {
          b.segments.emplace_back();
        }
        Segment& g = b.segments.back();
        const uint32_t j = order[n].j;
        if (c.triangles[j].empty()) {
          continue;  // nothing left of it
        }
        g.indices.insert(g.indices.end(), c.triangles[j].begin(), c.triangles[j].end());
        if (!g.first) {
          g.first = c.records + j * kRecordBytes;
        }
        g.records.push_back(c.block + kBlockHead + j * kRecordBytes);
        g.ends.push_back(uint32_t(g.indices.size() / 3));
        g.vertex_first.push_back(c.vertex_first[j]);
        g.vertex_count.push_back(c.vertex_count[j]);
        b.joined[j] = 1;
      }
      // A segment of one material is no fewer draws: drawn as before.
      for (size_t n = 0; n < b.segments.size();) {
        Segment& g = b.segments[n];
        if (g.records.size() < 2) {
          for (uint32_t record : g.records) {
            b.joined[(record - c.block - kBlockHead) / kRecordBytes] = 0;
          }
          b.segments.erase(b.segments.begin() + std::ptrdiff_t(n));
        } else {
          n++;
        }
      }
      if (b.segments.empty()) {
        continue;
      }
      built.push_back(std::move(b));
    }
  }
  for (const Built& b : built) {
    if (b.pass == 0) {
      for (const Segment& g : b.segments) {
        draws_before += uint32_t(g.records.size());
      }
      draws_after += uint32_t(b.segments.size());
    }
    segments += uint32_t(b.segments.size());
  }
  // The depth passes' groups: each mask's group 0 materials by their
  // render states 100 and 56 (stable), a group of one drawn as before.
  struct BuiltDepth {
    uint32_t shape, mask;
    std::vector<Segment> groups;
    std::vector<uint8_t> joined;
  };
  std::vector<BuiltDepth> built_depth;
  uint32_t depth_before = 0, depth_after = 0;
  for (uint32_t m = 0; m < kDepthKinds.size(); m++) {
    for (uint32_t i = 0; i < count; i++) {
      const Copied& c = copied[i];
      if (!c.ok || c.materials < 2) {
        continue;
      }
      struct Pick {
        uint32_t j, state_100, cull;
      };
      const std::vector<uint8_t>* main_joined = nullptr;
      for (const Built& b : built) {
        if (b.pass == 0 && b.shape == i) {
          main_joined = &b.joined;
        }
      }
      std::vector<Pick> order;
      for (uint32_t j = 0; j < c.materials; j++) {
        const uint8_t* r = c.records + j * kRecordBytes;
        const DepthKind& kind = kDepthKinds[m];
        // The main pass's depth only where its color draw is joined too:
        // the same triangles, in the same order, so the color draw's depth
        // test meets the same depths (a strip's and a list's can differ).
        if (!kind.flagged && !(main_joined && j < main_joined->size() && (*main_joined)[j])) {
          continue;
        }
        if ((kind.mask == 0 || (Word(r, 404) & kind.mask) != 0) &&
            (kind.flagged || Word(r, 388) == 0)) {
          order.push_back({j, Word(r, 112), Word(r, 344)});
        }
      }
      std::stable_sort(order.begin(), order.end(), [](const Pick& x, const Pick& y) {
        return x.state_100 != y.state_100 ? x.state_100 < y.state_100 : x.cull < y.cull;
      });
      BuiltDepth b;
      b.shape = i;
      b.mask = m;
      b.joined.assign(c.materials, 0);
      for (size_t n = 0; n < order.size(); n++) {
        if (n == 0 || order[n].state_100 != order[n - 1].state_100 ||
            order[n].cull != order[n - 1].cull) {
          b.groups.emplace_back();
        }
        Segment& g = b.groups.back();
        const uint32_t j = order[n].j;
        if (c.triangles[j].empty()) {
          continue;
        }
        g.indices.insert(g.indices.end(), c.triangles[j].begin(), c.triangles[j].end());
        if (!g.first) {
          g.first = c.records + j * kRecordBytes;
        }
        g.records.push_back(c.block + kBlockHead + j * kRecordBytes);
        b.joined[j] = 1;
      }
      uint32_t joined = 0;
      for (size_t n = 0; n < b.groups.size();) {
        if (b.groups[n].records.size() < 2) {
          for (uint32_t record : b.groups[n].records) {
            b.joined[(record - c.block - kBlockHead) / kRecordBytes] = 0;
          }
          b.groups.erase(b.groups.begin() + std::ptrdiff_t(n));
        } else {
          joined += uint32_t(b.groups[n].records.size());
          n++;
        }
      }
      if (b.groups.empty()) {
        continue;
      }
      if (m == 2) {
        depth_before += joined;
        depth_after += uint32_t(b.groups.size());
      }
      segments += uint32_t(b.groups.size());
      built_depth.push_back(std::move(b));
    }
  }
  uint32_t data_bytes = 0, copy_bytes = 0, shapes_copied = 0;
  for (const Copied& c : copied) {
    if (!c.ok) {
      continue;
    }
    shapes_copied++;
    for (uint32_t k = 0; k < c.streams; k++) {
      copy_bytes += Align(uint32_t(c.bytes[k].size()), 256);
    }
    segments += c.streams;  // (their headers)
    for (const std::vector<uint32_t>& t : c.triangles) {
      if (!t.empty()) {
        data_bytes += Align(uint32_t(t.size()) * 4, 256);
        segments++;
      }
    }
  }
  if (shapes_copied == 0) {
    return;
  }
  for (const Built& b : built) {
    for (const Segment& g : b.segments) {
      data_bytes += Align(uint32_t(g.indices.size()) * 4, 256);
    }
  }
  for (const BuiltDepth& b : built_depth) {
    for (const Segment& g : b.groups) {
      data_bytes += Align(uint32_t(g.indices.size()) * 4, 256);
    }
  }
  const uint32_t vertex_copies =
      copy_bytes ? models::AllocPhysicalEx(copy_bytes, 0, 0xFFFFFFFFu, 4, 0x404) : 0;
  uint8_t* vp = vertex_copies ? guest::PlainRange(vertex_copies, copy_bytes) : nullptr;
  if (copy_bytes && !vp) {
    ITC_LOG_ERROR("scenery_batches: no memory for a model's vertex copies ({} bytes)",
                  copy_bytes);
    if (vertex_copies) {
      models::FreeLater(vertex_copies);
    }
    return;
  }
  const uint32_t data = models::AllocPhysicalEx(data_bytes, 0, 0xFFFFFFFFu, 4, 0x404);
  const uint32_t headers = models::AllocVirtual(segments * kHeaderBytes);
  uint8_t* dp = data ? guest::PlainRange(data, data_bytes) : nullptr;
  uint8_t* hp = headers ? guest::PlainRange(headers, segments * kHeaderBytes) : nullptr;
  if (!dp || !hp) {
    ITC_LOG_ERROR("scenery_batches: no memory for a model's joined indices ({} bytes)",
                  data_bytes);
    if (data) {
      models::FreeLater(data);
    }
    if (headers) {
      models::FreeLater(headers);
    }
    if (vertex_copies) {
      models::FreeLater(vertex_copies);
    }
    return;
  }
  Plan plan;
  plan.data = data;
  plan.vertex_copies = vertex_copies;
  plan.vertex_copy_bytes = copy_bytes;
  {
    const uint64_t in_all = g_vertex_copy_bytes += copy_bytes;
    ITC_LOG_INFO("scenery_batches: model {:08X}'s vertex copies {} KB, {} of {} shapes ({} MB "
                 "in system memory)",
                 model, copy_bytes / 1024, shapes_copied, count, in_all / (1024 * 1024));
  }
  plan.headers = headers;
  plan.vertex_data = vertex_data;
  plan.shapes_address = shapes;
  plan.shape_count = count;
  for (auto& shapes : plan.shapes) {
    shapes.resize(count);
  }
  for (auto& shapes : plan.depth) {
    shapes.resize(count);
  }
  plan.shape_copies.resize(count);
  std::sort(copied_objects.begin(), copied_objects.end());
  plan.copied_objects = std::move(copied_objects);
  std::vector<models::ModelBuffer> buffers;
  uint32_t d = 0, n = 0;
  // A run's indices and header (a copy of a material's, 32-bit (bit 31) in
  // the 8-in-32 byte order (bits 29-30: 2), at its indices): the header's
  // address.
  auto put = [&](const uint8_t* first, const std::vector<uint32_t>& indices) {
    const uint32_t bytes = uint32_t(indices.size()) * 4;
    for (size_t i = 0; i < indices.size(); i++) {
      PutWord(dp + d, uint32_t(4 * i), indices[i]);
    }
    uint8_t* h = hp + n * kHeaderBytes;
    std::memcpy(h, first + kIndexHeader, kHeaderBytes);
    PutWord(h, 0, (Word(h, 0) & ~(7u << 29)) | 1u << 31 | 2u << 29);
    PutWord(h, 24, data + d);
    PutWord(h, 28, bytes);
    const uint32_t header = headers + n * kHeaderBytes;
    buffers.push_back({header, true});
    d += Align(bytes, 256);
    n++;
    return header;
  };
  // The shapes' copies: a header each stream (a copy of the shape's, at the
  // copy), a list each material.
  uint32_t v = 0;
  for (uint32_t i = 0; i < count; i++) {
    const Copied& c = copied[i];
    if (!c.ok) {
      continue;
    }
    ShapeCopy& s = plan.shape_copies[i];
    s.streams = c.streams;
    s.records = c.block + kBlockHead;
    for (uint32_t k = 0; k < c.streams; k++) {
      std::memcpy(vp + v, c.bytes[k].data(), c.bytes[k].size());
      uint8_t* h = hp + n * kHeaderBytes;
      if (const uint8_t* original = guest::PlainRange(c.header[k], kHeaderBytes)) {
        std::memcpy(h, original, kHeaderBytes);
      }
      PutWord(h, 24, (vertex_copies + v) | (c.word24[k] & 3));
      PutWord(h, 28, uint32_t(c.bytes[k].size() / 4) << 2 | (c.word28[k] & 3));
      s.stream[k] = headers + n * kHeaderBytes;
      s.stride[k] = c.stride[k] + (k == 0 ? 4 * kLayerWords : 0);
      plan.copy_buffers.push_back({s.stream[k], false});
      if (k == 0) {
        s.copy0 = vertex_copies + v;
        s.endian0 = c.word28[0] & 3;
      }
      v += Align(uint32_t(c.bytes[k].size()), 256);
      n++;
    }
    s.materials.resize(c.materials);
    for (uint32_t j = 0; j < c.materials; j++) {
      MaterialCopy& m = s.materials[j];
      m.vertex_first = c.vertex_first[j];
      m.vertex_count = c.vertex_count[j];
      if (!c.triangles[j].empty()) {
        m.index_buffer = put(c.records + j * kRecordBytes, c.triangles[j]);
        m.primitives = uint32_t(c.triangles[j].size() / 3);
      }
    }
    s.written = std::make_shared<std::vector<std::array<uint32_t, kLayerWords + 1>>>(
        c.materials, std::array<uint32_t, kLayerWords + 1>{});
    for (auto& pass_shapes : plan.shapes) {
      pass_shapes[i].copy = &s;
      pass_shapes[i].copies = plan.copies;
    }
    for (auto& depth_shapes : plan.depth) {
      depth_shapes[i].copy = &s;
    }
  }
  for (Built& b : built) {
    Shape& s = plan.shapes[b.pass][b.shape];
    for (Segment& g : b.segments) {
      scenery_batches::Segment& out = s.segments.emplace_back();
      out.index_buffer = put(g.first, g.indices);
      out.primitives = uint32_t(g.indices.size() / 3);
      out.records = std::move(g.records);
      out.ends = std::move(g.ends);
      out.indices = std::move(g.indices);
      out.vertex_first = std::move(g.vertex_first);
      out.vertex_count = std::move(g.vertex_count);
      out.groups = std::make_shared<Groups>();
    }
    s.joined = std::move(b.joined);
  }
  for (BuiltDepth& b : built_depth) {
    DepthShape& s = plan.depth[b.mask][b.shape];
    for (Segment& g : b.groups) {
      DepthGroup& out = s.groups.emplace_back();
      out.index_buffer = put(g.first, g.indices);
      out.primitives = uint32_t(g.indices.size() / 3);
      out.records = std::move(g.records);
    }
    s.joined = std::move(b.joined);
  }
  // Our meshes of the copies (draws/course_meshes.h): made on the main
  // thread (Flush), from here queued.
  if (draws::course_meshes::Enabled()) {
    uint32_t meshes = 0;
    for (uint32_t i = 0; i < count; i++) {
      const Copied& c = copied[i];
      if (!c.ok) {
        continue;
      }
      ShapeCopy& s = plan.shape_copies[i];
      draws::course_meshes::Stream streams[3];
      for (uint32_t k = 0; k < c.streams; k++) {
        streams[k] = {c.bytes[k].data(), s.stride[k], c.word28[k] & 3};
      }
      std::vector<uint8_t> vertices;
      if (!draws::course_meshes::ConvertVertices(c.declaration, streams, c.streams, c.vertices,
                                                 vertices)) {
        continue;
      }
      std::vector<uint32_t> indices;
      for (uint32_t j = 0; j < c.materials; j++) {
        s.materials[j].mesh_first = uint32_t(indices.size());
        indices.insert(indices.end(), c.triangles[j].begin(), c.triangles[j].end());
      }
      for (auto& pass_shapes : plan.shapes) {
        for (scenery_batches::Segment& g : pass_shapes[i].segments) {
          g.mesh_first = uint32_t(indices.size());
          indices.insert(indices.end(), g.indices.begin(), g.indices.end());
        }
      }
      s.mesh = std::make_shared<draws::course_meshes::ShapeMesh>();
      draws::course_meshes::Queue(s.mesh, std::move(vertices), std::move(indices));
      meshes++;
    }
    ITC_LOG_INFO("scenery_batches: model {:08X}: {} of {} copied shapes as our meshes", model,
                 meshes, shapes_copied);
  }
  native::ModelPages_GiveBack(data);
  ITC_LOG_INFO("scenery_batches: model {:08X}: {} materials in {} draws, depth {} in {}", model,
               draws_before, draws_after, depth_before, depth_after);
  std::lock_guard lock(g_mutex);
  // (A plan moved keeps its vectors' elements where they are: the shapes'
  // copy pointers stay good.)
  for (uint32_t i = 0; i < count; i++) {
    if (copied[i].ok) {
      g_shape_models[shapes + i * kShapeBytes] = model;
    }
  }
  g_plans[model] = std::make_shared<const Plan>(std::move(plan));
}

std::shared_ptr<const Plan> CopyOf(uint32_t shape_address, const ShapeCopy** copy) {
  *copy = nullptr;
  std::lock_guard lock(g_mutex);
  auto owner = g_shape_models.find(shape_address);
  if (owner == g_shape_models.end()) {
    return nullptr;
  }
  auto it = g_plans.find(owner->second);
  if (it == g_plans.end()) {
    return nullptr;
  }
  const Plan& plan = *it->second;
  const uint32_t i = (shape_address - plan.shapes_address) / kShapeBytes;
  if (i >= plan.shape_copies.size() || plan.shape_copies[i].streams == 0) {
    return nullptr;
  }
  *copy = &plan.shape_copies[i];
  return it->second;
}

void HandOver(uint32_t model) {
  // The shadow passes' meshes read first (draws/shadows/shadows.h): the data
  // leaves system memory below.
  draws::shadows::OnModelLoaded(model);
  std::shared_ptr<const Plan> plan;
  {
    std::lock_guard lock(g_mutex);
    auto it = g_plans.find(model);
    if (it != g_plans.end()) {
      plan = it->second;
    }
  }
  if (!plan) {
    native::ModelPages_GiveBackModel(model);
    return;
  }
  native::ModelPages_GiveBack(plan->vertex_data);
}

const std::vector<DepthShape>* DepthShapes(const Plan& plan, uint32_t mask,
                                           uint32_t with_flagged) {
  const bool flagged = (with_flagged & 0xFF) != 0;
  for (size_t m = 0; m < kDepthKinds.size(); m++) {
    if (kDepthKinds[m].mask == mask && kDepthKinds[m].flagged == flagged) {
      return &plan.depth[m];
    }
  }
  return nullptr;
}

std::shared_ptr<const Plan> Find(uint32_t model) {
  std::lock_guard lock(g_mutex);
  auto it = g_plans.find(model);
  if (it == g_plans.end()) {
    return nullptr;
  }
  const Plan& plan = *it->second;
  if (plan.vertex_data != guest::LoadU32(model + 20) || plan.shapes_address != guest::LoadU32(model + 40) ||
      plan.shape_count != guest::LoadU32(model + 412)) {
    return nullptr;
  }
  return it->second;
}

namespace {

// OwnCopyOf's copies by shape address (main thread), with what they were
// read from.
struct OwnCopy {
  uint32_t words[3][2] = {};  // the streams' headers' +24 and +28
  uint32_t block = 0;         // the shape's material block
  bool failed = false;
  ShapeCopy copy;
};
std::unordered_map<uint32_t, OwnCopy> g_own_copies;
std::mutex g_own_mutex;  // Release may come from the loader thread

}  // namespace

const ShapeCopy* OwnCopyOf(uint32_t model, uint32_t shape) {
  // Why a shape has no copy, once a shape.
  auto refuse = [&](const char* why, uint64_t a = 0, uint64_t b = 0) -> const ShapeCopy* {
    static std::vector<uint64_t> logged;
    const uint64_t key = (uint64_t(model) << 16) | shape;
    if (std::find(logged.begin(), logged.end(), key) == logged.end() && logged.size() < 64) {
      logged.push_back(key);
      ITC_LOG_WARN("scenery_batches: model {:08X} shape {}: no copy of our own: {} ({}, {})",
                   model, shape, why, a, b);
    }
    return nullptr;
  };
  const auto info = scenery_lists::PartShapeInfo(model, shape, 0);
  if (!info) {
    return refuse("no shape info");
  }
  if (info->skinned || info->streams < 2 || info->streams > 3) {
    return refuse("skinned, or streams not 2 or 3", info->skinned, info->streams);
  }
  const uint32_t at = guest::LoadU32(model + 40) + shape * kShapeBytes;
  uint32_t words[3][2] = {};
  for (uint32_t k = 0; k < info->streams; k++) {
    if (!info->buffers[k]) {
      return refuse("a stream without a buffer", k);
    }
    words[k][0] = guest::LoadU32(info->buffers[k] + 24);
    words[k][1] = guest::LoadU32(info->buffers[k] + 28);
  }
  const uint32_t block = guest::LoadU32(at + 396);
  std::lock_guard lock(g_own_mutex);
  auto it = g_own_copies.find(at);
  if (it != g_own_copies.end()) {
    OwnCopy& c = it->second;
    if (c.block == block && std::memcmp(c.words, words, sizeof(words)) == 0) {
      return c.failed ? refuse("failed before") : &c.copy;
    }
    if (c.copy.mesh) {
      draws::course_meshes::Release(c.copy.mesh);
    }
    g_own_copies.erase(it);
  }
  OwnCopy& c = g_own_copies[at];
  std::memcpy(c.words, words, sizeof(words));
  c.block = block;
  c.failed = true;
  // The streams.
  draws::course_meshes::Stream streams[3];
  uint32_t vertices = UINT32_MAX;
  for (uint32_t k = 0; k < info->streams; k++) {
    const uint32_t stride = info->strides[k];
    const uint32_t size = (words[k][1] >> 2 & 0xFFFFFF) * 4;
    const uint8_t* bytes = stride ? guest::PlainRange(words[k][0] & ~3u, size) : nullptr;
    if (!bytes || stride % 4 != 0) {
      return refuse("a stream's bytes not had, or its stride", k, stride);
    }
    streams[k] = {bytes, stride, words[k][1] & 3};
    vertices = std::min(vertices, size / stride);
  }
  // Every material's triangles.
  const uint8_t* head = guest::PlainRange(block, kBlockHead);
  if (!head || vertices == 0 || vertices == UINT32_MAX) {
    return refuse("no material block, or no vertices", block, vertices);
  }
  // Both groups' records (group 1's after group 0's: Model::Material).
  const uint32_t materials = Word(head, 8) + Word(head, 12);
  const uint32_t records = block + kBlockHead;
  if (materials == 0 || materials > 0x1000 || info->first != records) {
    return refuse("the block's materials (count, first record against the block's)", materials,
                  (uint64_t(info->first) << 32) | records);
  }
  std::vector<uint32_t> indices, triangles;
  c.copy.materials.assign(materials, {});
  for (uint32_t j = 0; j < materials; j++) {
    const uint8_t* r = guest::PlainRange(records + j * kRecordBytes, kRecordBytes);
    triangles.clear();
    if (!r || !ReadTriangles(r, triangles) ||
        std::any_of(triangles.begin(), triangles.end(),
                    [&](uint32_t v) { return v >= vertices; })) {
      return refuse("a material's triangles (unread, or past the vertices)", j, vertices);
    }
    c.copy.materials[j].primitives = uint32_t(triangles.size() / 3);
    c.copy.materials[j].mesh_first = uint32_t(indices.size());
    indices.insert(indices.end(), triangles.begin(), triangles.end());
  }
  std::vector<uint8_t> converted;
  if (!draws::course_meshes::ConvertVertices(info->declaration, streams, info->streams, vertices,
                                             converted)) {
    return refuse("the vertex declaration not converted", info->declaration);
  }
  if (indices.empty()) {
    indices.push_back(0);  // a mesh needs an index buffer
  }
  c.copy.streams = info->streams;
  c.copy.records = records;
  c.copy.mesh = std::make_shared<draws::course_meshes::ShapeMesh>();
  draws::course_meshes::Queue(c.copy.mesh, std::move(converted), std::move(indices));
  c.failed = false;
  return &c.copy;
}

void Release(uint32_t model) {
  // OwnCopyOf's copies of the model's shapes dropped.
  if (const uint32_t shapes = guest::LoadU32(model + 40); shapes != 0) {
    std::lock_guard lock(g_own_mutex);
    const uint32_t end = shapes + guest::LoadU32(model + 412) * kShapeBytes;
    for (auto it = g_own_copies.begin(); it != g_own_copies.end();) {
      if (it->first >= shapes && it->first < end) {
        if (it->second.copy.mesh) {
          draws::course_meshes::Release(it->second.copy.mesh);
        }
        it = g_own_copies.erase(it);
      } else {
        ++it;
      }
    }
  }
  std::shared_ptr<const Plan> plan;
  {
    std::lock_guard lock(g_mutex);
    auto it = g_plans.find(model);
    if (it == g_plans.end()) {
      return;
    }
    plan = std::move(it->second);
    g_plans.erase(it);
    for (uint32_t i = 0; i < plan->shape_copies.size(); i++) {
      if (plan->shape_copies[i].streams != 0) {
        g_shape_models.erase(plan->shapes_address + i * kShapeBytes);
      }
    }
  }
  for (const ShapeCopy& s : plan->shape_copies) {
    if (s.mesh) {
      draws::course_meshes::Release(s.mesh);
    }
  }
  models::FreeLater(plan->data);
  models::FreeLater(plan->headers);
  if (plan->vertex_copies) {
    models::FreeLater(plan->vertex_copies);
    if (!plan->copies->frozen) {
      g_vertex_copy_bytes -= plan->vertex_copy_bytes;
    }
  }
}

Groups::~Groups() {
  for (const Group& group : groups) {
    draws::course_draws::ReleaseBlock(group.material_block);
  }
  for (uint32_t texture : textures) {
    native::TextureLayers_Release(texture);
  }
  if (data) {
    models::FreeLater(data);
  }
  if (headers) {
    models::FreeLater(headers);
  }
}

void WriteLayerWords(const Shape& shape, const Segment& segment, const Groups& groups,
                     uint32_t n) {
  const ShapeCopy* copy = shape.copy;
  if (!copy || n >= segment.vertex_first.size() || n >= groups.layers.size() ||
      copy->copy0 == 0) {
    return;
  }
  const uint32_t stride = copy->stride[0];
  const uint32_t first = segment.vertex_first[n], count = segment.vertex_count[n];
  // Our mesh's vertices too (draws/course_meshes.h): the layers as integers.
  if (copy->mesh) {
    draws::course_meshes::WriteLayers(*copy->mesh, first, count, groups.layers[n].data(),
                                      groups.offsets[n].data());
  }
  uint8_t* p = guest::PlainRange(copy->copy0 + first * stride, count * stride);
  if (!p || count == 0) {
    return;
  }
  uint32_t words[kLayerWords];
  words[0] = std::bit_cast<uint32_t>(float(groups.layers[n][0]));
  words[1] = std::bit_cast<uint32_t>(float(groups.layers[n][1]));
  for (uint32_t i = 0; i < 8; i++) {
    words[2 + i] = groups.offsets[n][i];
  }
  // The passes' groups share the copy: words other than another group
  // wrote for the material leave that group's draw wrong (logged).
  const uint32_t j = (segment.records[n] - copy->records) / kRecordBytes;
  if (copy->written && j < copy->written->size()) {
    auto& w = (*copy->written)[j];
    // (Offsets that move, scrolling coordinates, remake the groups of both:
    // only the layers can differ between them.)
    if (w[kLayerWords] && (w[0] != words[0] || w[1] != words[1])) {
      static int logged = 0;
      if (logged++ < 20) {
        ITC_LOG_INFO("scenery_batches: material {:08X}'s layer words written again with "
                     "others (layers {} {} -> {} {})",
                     segment.records[n], std::bit_cast<float>(w[0]),
                     std::bit_cast<float>(w[1]), std::bit_cast<float>(words[0]),
                     std::bit_cast<float>(words[1]));
      }
    }
    std::memcpy(w.data(), words, sizeof(words));
    w[kLayerWords] = 1;
  }
  for (uint32_t i = 0; i < kLayerWords; i++) {
    words[i] = StreamWord(words[i], copy->endian0);
  }
  for (uint32_t c = 0; c < count; c++) {
    std::memcpy(p + c * stride + stride - 4 * kLayerWords, words, sizeof(words));
  }
  native::Buffers_NoteWrite(copy->copy0 + first * stride, count * stride, 0);
}

bool FinishGroups(const Shape& shape, const Segment& segment, Groups& groups) {
  if (groups.groups.empty()) {
    return true;
  }
  // Each group's triangles, its members' one after another.
  std::vector<std::vector<uint32_t>> indices(groups.groups.size());
  uint32_t data_bytes = 0;
  for (size_t g = 0; g < groups.groups.size(); g++) {
    for (uint32_t n : groups.groups[g].members) {
      const uint32_t from = n == 0 ? 0 : segment.ends[n - 1], to = segment.ends[n];
      indices[g].insert(indices[g].end(), segment.indices.begin() + 3 * from,
                        segment.indices.begin() + 3 * to);
    }
    data_bytes += Align(uint32_t(indices[g].size()) * 4, 256);
  }
  const uint32_t header_bytes = uint32_t(groups.groups.size()) * kHeaderBytes;
  groups.data = models::AllocPhysicalEx(data_bytes, 0, 0xFFFFFFFFu, 4, 0x404);
  groups.headers = models::AllocVirtual(header_bytes);
  uint8_t* dp = groups.data ? guest::PlainRange(groups.data, data_bytes) : nullptr;
  uint8_t* hp = groups.headers ? guest::PlainRange(groups.headers, header_bytes) : nullptr;
  const uint8_t* first = guest::PlainRange(segment.records.front() + kIndexHeader, kHeaderBytes);
  if (!dp || !hp || !first) {
    ITC_LOG_ERROR("scenery_batches: no memory for a segment's groups ({} bytes)", data_bytes);
    ResetGroups(groups);
    groups.made = true;
    groups.groups.clear();
    std::fill(groups.group_of.begin(), groups.group_of.end(), -1);
    return false;
  }
  std::vector<models::ModelBuffer> buffers;
  uint32_t d = 0;
  // Our mesh: the groups' indices one after another in the segment's region.
  draws::course_meshes::ShapeMesh* mesh = shape.copy ? shape.copy->mesh.get() : nullptr;
  uint32_t mesh_at = segment.mesh_first;
  for (size_t g = 0; g < groups.groups.size(); g++) {
    const std::vector<uint32_t>& v = indices[g];
    for (size_t i = 0; i < v.size(); i++) {
      PutWord(dp + d, uint32_t(4 * i), v[i]);
    }
    // A copy of a material's header, 32-bit (bit 31) in the 8-in-32 byte
    // order (bits 29-30: 2), at its indices.
    uint8_t* h = hp + g * kHeaderBytes;
    std::memcpy(h, first, kHeaderBytes);
    PutWord(h, 0, (Word(h, 0) & ~(7u << 29)) | 1u << 31 | 2u << 29);
    PutWord(h, 24, groups.data + d);
    PutWord(h, 28, uint32_t(v.size()) * 4);
    Group& group = groups.groups[g];
    group.index_buffer = groups.headers + uint32_t(g) * kHeaderBytes;
    group.primitives = uint32_t(v.size() / 3);
    buffers.push_back({group.index_buffer, true});
    d += Align(uint32_t(v.size()) * 4, 256);
    group.in_mesh = false;
    if (mesh) {
      draws::course_meshes::WriteIndices(*mesh, mesh_at, v);
      group.mesh_first = mesh_at;
      group.in_mesh = mesh->mesh != 0;
      mesh_at += uint32_t(v.size());
    }
    for (uint32_t n : group.members) {
      WriteLayerWords(shape, segment, groups, n);
    }
  }
  native::ModelPages_GiveBack(groups.data);
  return true;
}

void AfterDraw(const Plan& plan) {
  CopiesState& c = *plan.copies;
  if (c.frozen || plan.vertex_copies == 0) {
    return;
  }
  c.draws++;
  bool all = c.draws >= kFreezeDraws;
  if (!all && c.draws % 30 == 0) {
    all = true;
    for (const auto& shapes : plan.shapes) {
      for (const Shape& s : shapes) {
        for (const Segment& g : s.segments) {
          if (!g.groups->made) {
            all = false;
            break;
          }
        }
      }
    }
  }
  if (!all) {
    return;
  }
  c.frozen = true;
  native::ModelPages_GiveBack(plan.vertex_copies);
  // No layer words are written from here on: our meshes' CPU copies go too.
  for (const ShapeCopy& s : plan.shape_copies) {
    if (s.mesh) {
      draws::course_meshes::DropVertices(*s.mesh);
    }
  }
  const uint64_t left = g_vertex_copy_bytes -= plan.vertex_copy_bytes;
  static int logged = 0;
  if (logged++ < 3 || left == 0) {
    ITC_LOG_INFO("scenery_batches: vertex copies the GPU's after {} draws ({} MB left in "
                 "system memory)",
                 c.draws, left / (1024 * 1024));
  }
}

std::optional<draws::course_meshes::Range> GroupMesh(const Shape& shape, const Group& group) {
  if (!group.in_mesh || !shape.copy || !shape.copy->mesh) {
    return std::nullopt;
  }
  draws::course_meshes::Flush();
  const uint32_t mesh = shape.copy->mesh->mesh;
  if (!mesh) {
    return std::nullopt;
  }
  return draws::course_meshes::Range{mesh, group.mesh_first, group.primitives * 3, 0};
}

std::optional<draws::course_meshes::Range> MaterialMesh(const ShapeCopy& copy, uint32_t record) {
  const MaterialCopy* m = copy.Of(record);
  if (!m || m->primitives == 0 || !copy.mesh) {
    return std::nullopt;
  }
  draws::course_meshes::Flush();
  const uint32_t mesh = copy.mesh->mesh;
  if (!mesh) {
    return std::nullopt;
  }
  return draws::course_meshes::Range{mesh, m->mesh_first, m->primitives * 3, 0};
}

void ResetGroups(Groups& groups) {
  if (groups.data) {
    models::FreeLater(groups.data);
  }
  if (groups.headers) {
    models::FreeLater(groups.headers);
  }
  groups.data = groups.headers = 0;
  for (const Group& group : groups.groups) {
    draws::course_draws::ReleaseBlock(group.material_block);
  }
  groups.groups.clear();
  groups.made = false;
}

void BeforeLoad(uint32_t model) {
  bool had = false;
  {
    std::lock_guard lock(g_mutex);
    had = g_plans.contains(model);
  }
  if (had) {
    static int logged = 0;
    if (logged++ < 20) {
      ITC_LOG_INFO("scenery_batches: model {:08X} loaded again with its plan still kept "
                   "(no Model::Release): dropped",
                   model);
    }
    Release(model);
  }
}

uint32_t ReleaseNodes(uint32_t model) {
  std::lock_guard lock(g_mutex);
  return g_plans.contains(model) ? 2 : 0;
}

}  // namespace scenery_batches
