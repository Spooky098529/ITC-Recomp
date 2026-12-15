// The course's sections drawn in one draw each (batches.h).

#include "scenery_lists/batches.h"

#include "base/flags.h"
#include "base/log.h"
#include "guest.h"
#include "models/memory_blocks.h"
#include "models/model.h"
#include "models/model_load.h"
#include "native/merged_draws.h"
#include "native/vertex_arena.h"

#include <algorithm>
#include <cstring>
#include <mutex>
#include <unordered_map>

ITC_FLAG_BOOL(scenery_batches, true, "ITC",
              "Draw each of the course's sections (a stretch of road with its buildings) in one "
              "draw, its materials picked per pixel, instead of a draw a material (~800 fewer "
              "draws a frame: the driver's cost on older PCs)");

namespace scenery_batches {

namespace {

constexpr uint32_t kShapeBytes = 544;
constexpr uint32_t kRecordBytes = 512;
constexpr uint32_t kBlockHead = 16;     // a material block's counts before its records
constexpr uint32_t kIndexHeader = 352;  // in a record
constexpr uint32_t kHeaderBytes = 32;

std::mutex g_mutex;
std::unordered_map<uint32_t, Plan> g_plans;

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

// A material's triangles (their vertices' numbers, three a triangle), its
// strip made a list with each triangle's facing kept and the degenerate
// ones left out. False for an index buffer it doesn't read.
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

// Whether a group 0 material can be in the joined draw: drawn with a
// shared shader pair (the course's), no more than three textures, no
// material animation.
bool Joinable(const uint8_t* r) {
  return Word(r, 392) != 0 && Word(r, 128) <= 3 && Word(r, 396) == 0xFFFFFFFFu;
}


}  // namespace

void Build(uint32_t model) {
  if (!ITC_FLAG(scenery_batches) || !native::MergedDrawsSupported()) {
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
  };
  struct Built {
    uint32_t shape, pass;
    std::vector<Segment> segments;
    std::vector<uint8_t> joined;
  };
  std::vector<Built> built;
  uint32_t draws_before = 0, draws_after = 0, segments = 0;
  for (uint32_t pass = 0; pass < kPairOffsets.size(); pass++) {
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
      // The joinable ones by their vertex shader, then their shared pair
      // (stable): a segment a vertex shader.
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
      std::stable_sort(order.begin(), order.end(), [](const Pick& x, const Pick& y) {
        return x.vertex_shader != y.vertex_shader ? x.vertex_shader < y.vertex_shader
                                                  : x.pair < y.pair;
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
      if (pass == 0) {
        draws_before += joined;
        draws_after += uint32_t(b.segments.size());
      }
      segments += uint32_t(b.segments.size());
      built.push_back(std::move(b));
    }
  }
  if (built.empty()) {
    return;
  }
  uint32_t data_bytes = 0;
  for (const Built& b : built) {
    for (const Segment& g : b.segments) {
      data_bytes += Align(uint32_t(g.indices.size()) * 4, 256);
    }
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
    return;
  }
  Plan plan;
  plan.data = data;
  plan.headers = headers;
  plan.vertex_data = vertex_data;
  for (auto& shapes : plan.shapes) {
    shapes.resize(count);
  }
  std::vector<models::ModelBuffer> buffers;
  uint32_t d = 0, n = 0;
  for (Built& b : built) {
    Shape& s = plan.shapes[b.pass][b.shape];
    for (Segment& g : b.segments) {
      const uint32_t bytes = uint32_t(g.indices.size()) * 4;
      for (size_t i = 0; i < g.indices.size(); i++) {
        PutWord(dp + d, uint32_t(4 * i), g.indices[i]);
      }
      // The header: a copy of a joined material's, 32-bit (bit 31) in the
      // 8-in-32 byte order (bits 29-30: 2), at the segment's indices.
      uint8_t* h = hp + n * kHeaderBytes;
      std::memcpy(h, g.first + kIndexHeader, kHeaderBytes);
      PutWord(h, 0, (Word(h, 0) & ~(7u << 29)) | 1u << 31 | 2u << 29);
      PutWord(h, 24, data + d);
      PutWord(h, 28, bytes);
      const uint32_t header = headers + n * kHeaderBytes;
      buffers.push_back({header, true});
      scenery_batches::Segment& out = s.segments.emplace_back();
      out.index_buffer = header;
      out.primitives = uint32_t(g.indices.size() / 3);
      out.records = std::move(g.records);
      out.ends = std::move(g.ends);
      d += Align(bytes, 256);
      n++;
    }
    s.joined = std::move(b.joined);
  }
  native::VertexArena_GpuOnlyBlock(data, buffers);
  ITC_LOG_INFO("scenery_batches: model {:08X}: {} materials in {} draws", model, draws_before,
               draws_after);
  std::lock_guard lock(g_mutex);
  g_plans[model] = std::move(plan);
}

const Plan* Find(uint32_t model) {
  if (!ITC_FLAG(scenery_batches)) {
    return nullptr;
  }
  std::lock_guard lock(g_mutex);
  auto it = g_plans.find(model);
  if (it == g_plans.end() || it->second.vertex_data != guest::LoadU32(model + 20)) {
    return nullptr;
  }
  return &it->second;
}

void Release(uint32_t model) {
  Plan plan;
  {
    std::lock_guard lock(g_mutex);
    auto it = g_plans.find(model);
    if (it == g_plans.end()) {
      return;
    }
    plan = std::move(it->second);
    g_plans.erase(it);
  }
  models::FreeLater(plan.data);
  models::FreeLater(plan.headers);
}

uint32_t ReleaseNodes(uint32_t model) {
  std::lock_guard lock(g_mutex);
  return g_plans.contains(model) ? 2 : 0;
}

}  // namespace scenery_batches
