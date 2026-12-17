// The course's sections drawn in one draw each (batches.h).

#include "scenery_lists/batches.h"

#include "base/flags.h"
#include "base/log.h"
#include "guest.h"
#include "models/memory_blocks.h"
#include "models/model.h"
#include "models/model_load.h"
#include "native/buffers.h"
#include "native/texture_layers.h"
#include "native/vertex_arena.h"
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
              "For now the course's sections (merged objects, docs/scenery-batches.md), the light "
              "trails and the depth passes' groups; the cars' parts wait "
              "(scenery_batches::kRendererMerges). Its parts' own switches (--scenery_batches, "
              "--merged_car_parts, --merged_light_trails) apply only with it on");

ITC_FLAG_BOOL(scenery_batches, true, "ITC",
              "Draw each of the course's sections (a stretch of road with its buildings) in one "
              "draw, its materials picked per pixel, instead of a draw a material (~800 fewer "
              "draws a frame: the driver's cost on older PCs)");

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

std::mutex g_mutex;
// The plans' vertex copies' bytes, all together (logged).
std::atomic<uint64_t> g_vertex_copy_bytes{0};
// Shared: a draw keeps the plan it found while the loader thread replaces
// or drops it.
std::unordered_map<uint32_t, std::shared_ptr<const Plan>> g_plans;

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
  if (!ITC_FLAG(merge_draws) || !ITC_FLAG(scenery_batches)) {
    return;
  }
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
  // Each pair offset's segments (merged objects: each with its own vertex
  // copy below, its groups made apart).
  const uint32_t passes = uint32_t(kPairOffsets.size());
  for (uint32_t pass = 0; pass < passes; pass++) {
    for (uint32_t i = 0; i < count; i++) {
      const uint8_t* sh = all + i * kShapeBytes;
      if (Word(sh, 428) == 1) {
        continue;  // skinned
      }
      const uint32_t block = Word(sh, 396);
      const uint8_t* head = guest::PlainRange(block, kBlockHead);
      if (!head) {
        continue;
      }
      const uint32_t materials = Word(head, 8);
      const uint8_t* records = guest::PlainRange(block + kBlockHead, materials * kRecordBytes);
      if (!records || materials < 2) {
        continue;
      }
      // The joinable ones, a segment a vertex shader.
      struct Pick {
        uint32_t j, vertex_shader, pair;
      };
      std::vector<Pick> order;
      for (uint32_t j = 0; j < materials; j++) {
        const uint8_t* r = records + j * kRecordBytes;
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
      b.joined.assign(materials, 0);
      uint32_t joined = 0;
      for (size_t n = 0; n < order.size(); n++) {
        if (n == 0 || order[n].vertex_shader != order[n - 1].vertex_shader ||
            b.segments.back().records.size() >= kMaxSegmentMaterials) {
          b.segments.emplace_back();
        }
        Segment& g = b.segments.back();
        const uint32_t j = order[n].j;
        const uint8_t* r = records + j * kRecordBytes;
        const size_t before = g.indices.size();
        if (!ReadTriangles(r, g.indices)) {
          g.indices.resize(before);
          continue;
        }
        if (g.indices.size() == before) {
          continue;  // nothing left of it
        }
        if (!g.first) {
          g.first = r;
        }
        g.records.push_back(block + kBlockHead + j * kRecordBytes);
        g.ends.push_back(uint32_t(g.indices.size() / 3));
        b.joined[j] = 1;
        joined++;
      }
      // A segment of one material is no fewer draws: drawn as before.
      for (size_t n = 0; n < b.segments.size();) {
        Segment& g = b.segments[n];
        if (g.records.size() < 2) {
          for (uint32_t record : g.records) {
            b.joined[(record - block - kBlockHead) / kRecordBytes] = 0;
            joined--;
          }
          b.segments.erase(b.segments.begin() + std::ptrdiff_t(n));
        } else {
          n++;
        }
      }
      if (b.segments.empty()) {
        continue;
      }
      (void)joined;
      built.push_back(std::move(b));
    }
  }
  // Each shape's streams copied (batches.h, merged objects): a vertex for
  // each of its segments' materials using it, in their order, stream 0's
  // with kLayerWords after it (zero until the shape's groups are made); the
  // segments' indices moved to the copy. A shape whose streams can't be
  // read isn't joined.
  struct Copy {
    uint32_t shape = 0, pass = 0, streams = 0;
    uint32_t header[3] = {}, word24[3] = {}, word28[3] = {}, stride[3] = {};
    std::vector<uint8_t> bytes[3];
  };
  std::vector<Copy> copies;
  for (Built& b : built) {
    auto drop = [&] {
      b.segments.clear();
      b.joined.assign(b.joined.size(), 0);
    };
    const auto shape = scenery_lists::PartShapeInfo(model, b.shape, 0);
    if (!shape || shape->streams == 0 || shape->streams > 3) {
      drop();
      continue;
    }
    Copy copy;
    copy.shape = b.shape;
    copy.pass = b.pass;
    copy.streams = shape->streams;
    const uint8_t* bytes[3] = {};
    uint32_t vertices = UINT32_MAX;
    for (uint32_t k = 0; k < copy.streams; k++) {
      copy.header[k] = shape->buffers[k];
      copy.stride[k] = shape->strides[k];
      if (!copy.header[k] || copy.stride[k] == 0 || copy.stride[k] % 4 != 0) {
        vertices = 0;
        break;
      }
      copy.word24[k] = guest::LoadU32(copy.header[k] + 24);
      copy.word28[k] = guest::LoadU32(copy.header[k] + 28);
      const uint32_t size = (copy.word28[k] >> 2 & 0xFFFFFF) * 4;
      bytes[k] = guest::PlainRange(copy.word24[k] & ~3u, size);
      if (!bytes[k]) {
        vertices = 0;
        break;
      }
      vertices = std::min(vertices, size / copy.stride[k]);
    }
    bool readable = vertices != 0 && vertices != UINT32_MAX;
    for (const Segment& g : b.segments) {
      for (uint32_t v : g.indices) {
        readable = readable && v < vertices;
      }
    }
    if (!readable) {
      drop();
      continue;
    }
    // Each material's vertices: the original's numbers, a copy each.
    std::vector<uint32_t> from;
    std::vector<uint32_t> copy_of(vertices, UINT32_MAX);
    for (Segment& g : b.segments) {
      size_t t = 0;
      for (size_t m = 0; m < g.ends.size(); m++) {
        const size_t first = from.size();
        std::vector<uint32_t> used;
        for (; t < size_t(g.ends[m]) * 3; t++) {
          uint32_t& c = copy_of[g.indices[t]];
          if (c == UINT32_MAX) {
            c = uint32_t(from.size());
            from.push_back(g.indices[t]);
            used.push_back(g.indices[t]);
          }
          g.indices[t] = c;
        }
        for (uint32_t v : used) {
          copy_of[v] = UINT32_MAX;
        }
        g.vertex_first.push_back(uint32_t(first));
        g.vertex_count.push_back(uint32_t(from.size() - first));
      }
    }
    for (uint32_t k = 0; k < copy.streams; k++) {
      const uint32_t stride = copy.stride[k];
      const uint32_t out_stride = stride + (k == 0 ? 4 * kLayerWords : 0);
      copy.bytes[k].assign(from.size() * out_stride, 0);
      for (size_t c = 0; c < from.size(); c++) {
        std::memcpy(copy.bytes[k].data() + c * out_stride, bytes[k] + size_t(from[c]) * stride,
                    stride);
      }
    }
    copies.push_back(std::move(copy));
  }
  std::erase_if(built, [](const Built& b) { return b.segments.empty(); });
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
      const uint8_t* sh = all + i * kShapeBytes;
      if (Word(sh, 428) == 1) {
        continue;  // skinned
      }
      const uint32_t block = Word(sh, 396);
      const uint8_t* head = guest::PlainRange(block, kBlockHead);
      if (!head) {
        continue;
      }
      const uint32_t materials = Word(head, 8);
      const uint8_t* records = guest::PlainRange(block + kBlockHead, materials * kRecordBytes);
      if (!records || materials < 2) {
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
      for (uint32_t j = 0; j < materials; j++) {
        const uint8_t* r = records + j * kRecordBytes;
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
      b.joined.assign(materials, 0);
      for (size_t n = 0; n < order.size(); n++) {
        if (n == 0 || order[n].state_100 != order[n - 1].state_100 ||
            order[n].cull != order[n - 1].cull) {
          b.groups.emplace_back();
        }
        Segment& g = b.groups.back();
        const uint32_t j = order[n].j;
        const uint8_t* r = records + j * kRecordBytes;
        const size_t before = g.indices.size();
        if (!ReadTriangles(r, g.indices) || g.indices.size() == before) {
          g.indices.resize(before);
          continue;
        }
        if (!g.first) {
          g.first = r;
        }
        g.records.push_back(block + kBlockHead + j * kRecordBytes);
        b.joined[j] = 1;
      }
      uint32_t joined = 0;
      for (size_t n = 0; n < b.groups.size();) {
        if (b.groups[n].records.size() < 2) {
          for (uint32_t record : b.groups[n].records) {
            b.joined[(record - block - kBlockHead) / kRecordBytes] = 0;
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
  if (built.empty() && built_depth.empty()) {
    return;
  }
  uint32_t data_bytes = 0;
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
  uint32_t copy_bytes = 0;
  for (const Copy& c : copies) {
    for (uint32_t k = 0; k < c.streams; k++) {
      copy_bytes += Align(uint32_t(c.bytes[k].size()), 256);
    }
    segments += c.streams;  // (their headers)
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
    const uint64_t all = g_vertex_copy_bytes += copy_bytes;
    ITC_LOG_INFO("scenery_batches: model {:08X}'s vertex copies {} KB ({} MB in system memory)", model,
                 copy_bytes / 1024, all / (1024 * 1024));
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
  std::vector<models::ModelBuffer> buffers;
  uint32_t d = 0, n = 0;
  // A run's indices and header (a copy of a joined material's, 32-bit (bit
  // 31) in the 8-in-32 byte order (bits 29-30: 2), at its indices): the
  // header's address.
  auto put = [&](const Segment& g) {
    const uint32_t bytes = uint32_t(g.indices.size()) * 4;
    for (size_t i = 0; i < g.indices.size(); i++) {
      PutWord(dp + d, uint32_t(4 * i), g.indices[i]);
    }
    uint8_t* h = hp + n * kHeaderBytes;
    std::memcpy(h, g.first + kIndexHeader, kHeaderBytes);
    PutWord(h, 0, (Word(h, 0) & ~(7u << 29)) | 1u << 31 | 2u << 29);
    PutWord(h, 24, data + d);
    PutWord(h, 28, bytes);
    const uint32_t header = headers + n * kHeaderBytes;
    buffers.push_back({header, true});
    d += Align(bytes, 256);
    n++;
    return header;
  };
  // The streams' copies: a header each (a copy of the shape's, at the
  // copy).
  uint32_t v = 0;
  for (const Copy& c : copies) {
    Shape& s = plan.shapes[c.pass][c.shape];
    s.streams = c.streams;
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
  }
  for (Built& b : built) {
    Shape& s = plan.shapes[b.pass][b.shape];
    for (Segment& g : b.segments) {
      scenery_batches::Segment& out = s.segments.emplace_back();
      out.index_buffer = put(g);
      out.primitives = uint32_t(g.indices.size() / 3);
      out.records = std::move(g.records);
      out.ends = std::move(g.ends);
      out.indices = std::move(g.indices);
      out.vertex_first = std::move(g.vertex_first);
      out.vertex_count = std::move(g.vertex_count);
      out.groups = std::make_shared<Groups>();
    }
    s.joined = std::move(b.joined);
    s.copies = plan.copies;
  }
  for (BuiltDepth& b : built_depth) {
    DepthShape& s = plan.depth[b.mask][b.shape];
    for (Segment& g : b.groups) {
      DepthGroup& out = s.groups.emplace_back();
      out.index_buffer = put(g);
      out.primitives = uint32_t(g.indices.size() / 3);
      out.records = std::move(g.records);
    }
    s.joined = std::move(b.joined);
  }
  native::VertexArena_GpuOnlyBlock(data, buffers);
  ITC_LOG_INFO("scenery_batches: model {:08X}: {} materials in {} draws, depth {} in {}", model,
               draws_before, draws_after, depth_before, depth_after);
  std::lock_guard lock(g_mutex);
  g_plans[model] = std::make_shared<const Plan>(std::move(plan));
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
  if (!ITC_FLAG(merge_draws) || !ITC_FLAG(scenery_batches)) {
    return nullptr;
  }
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

void Release(uint32_t model) {
  std::shared_ptr<const Plan> plan;
  {
    std::lock_guard lock(g_mutex);
    auto it = g_plans.find(model);
    if (it == g_plans.end()) {
      return;
    }
    plan = std::move(it->second);
    g_plans.erase(it);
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
  if (n >= segment.vertex_first.size() || n >= groups.layers.size() || shape.copy0 == 0) {
    return;
  }
  const uint32_t stride = shape.stride[0];
  const uint32_t first = segment.vertex_first[n], count = segment.vertex_count[n];
  uint8_t* p = guest::PlainRange(shape.copy0 + first * stride, count * stride);
  if (!p || count == 0) {
    return;
  }
  uint32_t words[kLayerWords];
  words[0] = std::bit_cast<uint32_t>(float(groups.layers[n][0]));
  words[1] = std::bit_cast<uint32_t>(float(groups.layers[n][1]));
  for (uint32_t i = 0; i < 8; i++) {
    words[2 + i] = groups.offsets[n][i];
  }
  for (uint32_t i = 0; i < kLayerWords; i++) {
    words[i] = StreamWord(words[i], shape.endian0);
  }
  for (uint32_t c = 0; c < count; c++) {
    std::memcpy(p + c * stride + stride - 4 * kLayerWords, words, sizeof(words));
  }
  native::Buffers_NoteWrite(shape.copy0 + first * stride, count * stride, 0);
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
    for (uint32_t n : group.members) {
      WriteLayerWords(shape, segment, groups, n);
    }
  }
  native::VertexArena_GpuOnlyBlock(groups.data, buffers);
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
  native::VertexArena_GpuOnlyBlock(plan.vertex_copies, plan.copy_buffers);
  const uint64_t left = g_vertex_copy_bytes -= plan.vertex_copy_bytes;
  static int logged = 0;
  if (logged++ < 3 || left == 0) {
    ITC_LOG_INFO("scenery_batches: vertex copies the GPU's after {} draws ({} MB left in "
                 "system memory)",
                 c.draws, left / (1024 * 1024));
  }
}

void ResetGroups(Groups& groups) {
  if (groups.data) {
    models::FreeLater(groups.data);
  }
  if (groups.headers) {
    models::FreeLater(groups.headers);
  }
  groups.data = groups.headers = 0;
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
