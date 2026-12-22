// The cars' meshes in the asset cache (cached_meshes.h).

#include "draws/cars/cached_meshes.h"

#include <algorithm>
#include <cstring>
#include <list>
#include <mutex>
#include <unordered_map>

#include "base/flags.h"
#include "base/hash.h"
#include "base/log.h"
#include "draws/cars/car.h"
#include "draws/cars/cars.h"
#include "guest.h"
#include "scenery_lists/batches.h"

ITC_FLAG_INT32(asset_cache_meshes_mb, 32, "ITC",
               "With --asset_cache, how much of the cars' converted meshes read last is kept in "
               "memory for the game to take, in MB");

namespace draws::cars::cached {

namespace {

// The hash's halves: the word at +20 of the headers of vertex buffers 0 and 1,
// 0xFFFF0000 in every file.
constexpr uint32_t kHashAt = 20;
constexpr uint32_t kHashWas = 0xFFFF0000;

// A part file (schema/models.h's PartFile, ModelShape and MaterialBlock).
constexpr uint32_t kPartVersion = 0x00150000;
constexpr uint32_t kPartHeader = 80, kPartNodes = 0x50;
constexpr uint32_t kShapeBytes = 544, kRecordBytes = 512;
constexpr uint32_t kDescriptors = 240, kVertexBuffers = 288, kMaterials = 396, kSkinned = 428;

// An asset's bytes in meshes.bin, in the PC's byte order: the header, an entry
// a mesh, then their bytes (each part at a multiple of 16).
struct BlockHeader {
  uint32_t meshes = 0, unused = 0;
};
struct BlockEntry {
  uint64_t hash = 0;
  uint32_t vertex_count = 0, index_count = 0, record_count = 0, index_32bit = 0;
  uint32_t records_at = 0, indices_at = 0, vertices_at = 0, unused = 0;
};
static_assert(sizeof(BlockEntry) == 40);

uint32_t Big32(const uint8_t* p) {
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}
void PutBig32(uint8_t* p, uint32_t v) {
  p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v);
}

uint32_t Append(std::vector<uint8_t>& to, const void* data, size_t bytes) {
  const size_t at = to.size();
  to.resize(at + ((bytes + 15) & ~size_t(15)));
  if (bytes) {
    std::memcpy(to.data() + at, data, bytes);
  }
  return uint32_t(at);
}

// A shape converted onto the end of `out`, or nothing where PartMeshFor would
// have to do something else with it.
std::optional<BlockEntry> ConvertShape(std::span<const uint8_t> part, const uint8_t* shape,
                                       std::span<const uint8_t> data, std::vector<uint8_t>& out) {
  if (Big32(shape + kSkinned) == 1 || Big32(shape + kVertexBuffers + kHashAt) != kHashWas ||
      Big32(shape + kVertexBuffers + 32 + kHashAt) != kHashWas) {
    return std::nullopt;
  }
  uint32_t types[3];
  SegmentStreams in;
  in.words_at = kNoWords;
  for (uint32_t k = 0; k < 3; k++) {
    types[k] = Big32(shape + kDescriptors + 16 * k + 4);
  }
  in.stream_count = StreamCount(types);
  in.vertex_count = UINT32_MAX;
  for (uint32_t k = 0; k < in.stream_count; k++) {
    const uint8_t* const header = shape + kVertexBuffers + 32 * k;
    const uint32_t at = Big32(header + 24) & ~3u, size = (Big32(header + 28) >> 2 & 0xFFFFFF) * 4;
    in.strides[k] = Big32(shape + kDescriptors + 16 * k + 8);
    in.endians[k] = Big32(header + 28) & 3;
    if (in.strides[k] == 0 || at > data.size() || size > data.size() - at) {
      return std::nullopt;
    }
    in.bytes[k] = data.data() + at;
    in.vertex_count = std::min(in.vertex_count, size / in.strides[k]);
  }
  const uint32_t block = Big32(shape + kMaterials);
  if (in.vertex_count == 0 || block > part.size() || part.size() - block < 16) {
    return std::nullopt;
  }
  const uint64_t records = uint64_t(Big32(&part[block + 8])) + Big32(&part[block + 12]);
  if (records == 0 || records > (part.size() - block - 16) / kRecordBytes) {
    return std::nullopt;
  }
  std::vector<uint32_t> triangles, counts;
  for (uint32_t j = 0; j < records; j++) {
    const size_t before = triangles.size();
    if (!scenery_batches::ReadTriangles(&part[block + 16 + kRecordBytes * size_t(j)], data,
                                        triangles)) {
      return std::nullopt;
    }
    counts.push_back(uint32_t(triangles.size() - before));
  }
  if (triangles.empty() || *std::ranges::max_element(triangles) >= in.vertex_count) {
    return std::nullopt;
  }
  std::vector<uint8_t> vertices(size_t(in.vertex_count) * vertex::kStride);
  if (!ConvertByTypes(types, in, vertices.data())) {
    return std::nullopt;
  }
  BlockEntry e;
  e.vertex_count = in.vertex_count;
  e.index_count = uint32_t(triangles.size());
  e.record_count = uint32_t(counts.size());
  // 0xFFFF is the strips' restart index (scene_draws.cpp, FitsSixteenBits).
  e.index_32bit = in.vertex_count > 0xFFFF;
  e.records_at = Append(out, counts.data(), counts.size() * 4);
  if (e.index_32bit) {
    e.indices_at = Append(out, triangles.data(), triangles.size() * 4);
  } else {
    const std::vector<uint16_t> narrow(triangles.begin(), triangles.end());
    e.indices_at = Append(out, narrow.data(), narrow.size() * 2);
  }
  e.vertices_at = Append(out, vertices.data(), vertices.size());
  // The counts too: the same bytes can be split between materials otherwise.
  e.hash = base::Hash64(out.data() + e.records_at, out.size() - e.records_at,
                        uint64_t(e.vertex_count) << 32 | e.index_count);
  return e;
}

struct Block {
  uint32_t asset;
  std::shared_ptr<const std::vector<uint8_t>> bytes;
};
std::mutex g_mutex;
std::list<Block> g_blocks;  // the last read first
std::unordered_map<uint32_t, std::list<Block>::iterator> g_by_asset;
std::unordered_map<uint64_t, std::pair<uint32_t, BlockEntry>> g_by_hash;  // its asset
uint64_t g_bytes = 0;

std::span<const BlockEntry> EntriesOf(const std::vector<uint8_t>& bytes) {
  BlockHeader header;
  std::memcpy(&header, bytes.data(), sizeof(header));
  return {reinterpret_cast<const BlockEntry*>(bytes.data() + sizeof(header)), header.meshes};
}

}  // namespace

std::vector<uint8_t> ConvertPartFiles(std::span<uint8_t> asset, uint32_t& shapes) {
  std::vector<BlockEntry> entries;
  std::vector<uint8_t> bytes;
  for (size_t at = 0; at + kPartHeader <= asset.size(); at += 4) {
    const std::span<uint8_t> part = asset.subspan(at);
    if (Big32(part.data()) != kPartVersion || Big32(&part[20]) != kPartNodes ||
        Big32(&part[24]) != kPartNodes) {
      continue;
    }
    const uint32_t count = Big32(&part[12]), first = Big32(&part[28]);
    const uint64_t data = Big32(&part[64]), end = data + Big32(&part[68]);
    if (end > part.size() || first > data || count > (data - first) / kShapeBytes) {
      continue;
    }
    for (uint32_t i = 0; i < count; i++) {
      uint8_t* const shape = &part[first + kShapeBytes * size_t(i)];
      if (const auto e = ConvertShape(part.first(size_t(data)), shape,
                                      part.subspan(size_t(data), size_t(end - data)), bytes)) {
        entries.push_back(*e);
        PutBig32(shape + kVertexBuffers + kHashAt, uint32_t(e->hash >> 32));
        PutBig32(shape + kVertexBuffers + 32 + kHashAt, uint32_t(e->hash));
      }
    }
    at += size_t(end & ~3ull) - 4;
  }
  if (entries.empty()) {
    return {};
  }
  shapes += uint32_t(entries.size());
  std::vector<uint8_t> out;
  const BlockHeader header{uint32_t(entries.size())};
  const size_t start = (sizeof(header) + entries.size() * sizeof(BlockEntry) + 15) & ~size_t(15);
  for (BlockEntry& e : entries) {
    e.records_at += uint32_t(start);
    e.indices_at += uint32_t(start);
    e.vertices_at += uint32_t(start);
  }
  out.resize(start + bytes.size());
  std::memcpy(out.data(), &header, sizeof(header));
  std::memcpy(out.data() + sizeof(header), entries.data(), entries.size() * sizeof(BlockEntry));
  std::memcpy(out.data() + start, bytes.data(), bytes.size());
  return out;
}

bool Loaded(uint32_t asset) {
  std::lock_guard lock(g_mutex);
  const auto it = g_by_asset.find(asset);
  if (it == g_by_asset.end()) {
    return false;
  }
  g_blocks.splice(g_blocks.begin(), g_blocks, it->second);
  return true;
}

void Add(uint32_t asset, std::vector<uint8_t> bytes) {
  if (bytes.size() < sizeof(BlockHeader) || Loaded(asset)) {
    return;
  }
  const uint64_t most = uint64_t(std::max(ITC_FLAG(asset_cache_meshes_mb), 0)) << 20;
  std::lock_guard lock(g_mutex);
  g_bytes += bytes.size();
  g_blocks.push_front({asset, std::make_shared<const std::vector<uint8_t>>(std::move(bytes))});
  g_by_asset[asset] = g_blocks.begin();
  for (const BlockEntry& e : EntriesOf(*g_blocks.front().bytes)) {
    g_by_hash[e.hash] = {asset, e};
  }
  // (Never the one just read, whatever its size.)
  while (g_bytes > most && g_blocks.size() > 1) {
    const Block& last = g_blocks.back();
    for (const BlockEntry& e : EntriesOf(*last.bytes)) {
      if (auto it = g_by_hash.find(e.hash); it != g_by_hash.end() && it->second.first == last.asset) {
        g_by_hash.erase(it);
      }
    }
    g_bytes -= last.bytes->size();
    g_by_asset.erase(last.asset);
    g_blocks.pop_back();
  }
}

uint64_t HashOf(uint32_t vertex_buffer0, uint32_t vertex_buffer1) {
  const uint32_t high = guest::LoadU32(vertex_buffer0 + kHashAt);
  const uint32_t low = guest::LoadU32(vertex_buffer1 + kHashAt);
  return high == kHashWas && low == kHashWas ? 0 : uint64_t(high) << 32 | low;
}

std::optional<Mesh> Find(uint64_t hash) {
  std::lock_guard lock(g_mutex);
  const auto it = g_by_hash.find(hash);
  if (it == g_by_hash.end()) {
    return std::nullopt;
  }
  const auto& [asset, e] = it->second;
  Mesh m;
  m.keep = g_by_asset.at(asset)->bytes;
  const uint8_t* const bytes = m.keep->data();
  m.hash = hash;
  m.vertex_count = e.vertex_count;
  m.index_32bit = e.index_32bit != 0;
  m.record_indices = {reinterpret_cast<const uint32_t*>(bytes + e.records_at), e.record_count};
  m.indices = {bytes + e.indices_at, size_t(e.index_count) * (e.index_32bit ? 4 : 2)};
  m.vertices = {bytes + e.vertices_at, size_t(e.vertex_count) * vertex::kStride};
  return m;
}

}  // namespace draws::cars::cached
