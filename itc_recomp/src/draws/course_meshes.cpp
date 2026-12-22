// See course_meshes.h.

#include "draws/course_meshes.h"

#include "draws/course_draws.h"

#include <chrono>
#include <cmath>
#include <cstring>
#include <iterator>
#include <mutex>
#include <unordered_set>

#include "base/flags.h"
#include "base/log.h"
#include "draws/course.h"
#include "draws/draws.h"
#include "guest.h"
#include "native/stream_ahead.h"
#include "native/texture_layers.h"

ITC_FLAG_DECLARE(bool, log_memory_use);

namespace draws::course_meshes {

namespace {

namespace V = draws::course::vertex;

// --log_memory_use: the layer words' rewrites.
struct RewriteCounts {
  uint64_t calls = 0, vertices = 0, bytes = 0, scroll_calls = 0, scroll_vertices = 0;
  uint64_t frames = 0, frames_with = 0;
  bool this_frame = false;
};
RewriteCounts g_rewrites;  // main thread
std::chrono::steady_clock::time_point g_last_log;

void LogStats() {
  if (!ITC_FLAG(log_memory_use)) {
    return;
  }
  RewriteCounts& r = g_rewrites;
  r.frames++;
  r.frames_with += r.this_frame ? 1 : 0;
  r.this_frame = false;
  const auto now = std::chrono::steady_clock::now();
  if (now - g_last_log < std::chrono::seconds(5)) {
    return;
  }
  g_last_log = now;
  // No CPU copies are held since WriteLayers sends only the words (the
  // line's start kept for the logs' readers).
  ITC_LOG_INFO("course_meshes: CPU copies none; layer rewrites in {} frames: {} calls, {} "
               "vertices, {:.1f} MB re-sent, in {} frames; of them scrolling {} calls, {} "
               "vertices",
               r.frames, r.calls, r.vertices, r.bytes / 1048576.0, r.frames_with,
               r.scroll_calls, r.scroll_vertices);
  r = {};
}

// The 360's D3DDECLTYPE values the course's declarations use
// (docs/archived_docs/shader-rework.md, "Vertex inputs"; bits 0-5 the fetch format, from
// bit 10 the swizzle).
constexpr uint32_t kFloat3 = 0x002A23B9;    // 32_32_32_FLOAT, xyz1
constexpr uint32_t kFloat4 = 0x001A23A6;    // 32_32_32_32_FLOAT, xyzw
constexpr uint32_t kFloat16x4 = 0x001A2360; // 16_16_16_16_FLOAT, xyzw
constexpr uint32_t kFloat16x2 = 0x002C235F; // 16_16_FLOAT, xy01
constexpr uint32_t kD3dColor = 0x00182886;  // 8_8_8_8 normalized, swizzle zyxw

// D3DDECLUSAGE.
constexpr uint8_t kUsagePosition = 0, kUsageNormal = 3, kUsageTexcoord = 5, kUsageTangent = 6,
                  kUsageColor = 10;

// A word of a stream as the 360's vertex fetch sees it: read in the host's
// order, then swapped by the fetch constant's endian mode (0 none, 1
// 8-in-16, 2 8-in-32, 3 16-in-32), as the vertex arena swaps streams.
uint32_t FetchWord(const uint8_t* p, uint32_t endian) {
  uint32_t v;
  std::memcpy(&v, p, 4);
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

void Put(uint8_t* p, uint32_t value) { std::memcpy(p, &value, 4); }

// A half-float pair's word with x in its low 16 bits (as R16G16 takes it),
// from a fetched word: the 8-in-32 swap the course's streams use leaves the
// pair's first half (x) in the high 16 bits (the declaration's component
// order puts it back for the replay's fetches; seen in frame dumps, the
// textures turned 90 degrees otherwise).
uint32_t HalfPair(uint32_t fetched, uint32_t endian) {
  return (endian & 3) == 2 ? fetched >> 16 | fetched << 16 : fetched;
}

// WriteLayers writes a vertex's layer words and eight offset floats as one
// run: its whole entry in the words region.
static_assert(V::kLayers == 0 && V::kOffsets01 == V::kLayers + 8 &&
              V::kOffsets23 == V::kOffsets01 + 16 && V::kOffsets23 + 16 == V::kWordStride);

struct Element {
  bool present = false;
  uint32_t stream = 0, offset = 0, type = 0;
};

std::mutex g_mutex;
struct Pending {
  std::shared_ptr<ShapeMesh> mesh;
  bool release = false;
  std::vector<uint8_t> vertices;
  std::vector<uint32_t> indices;
  native::stream_ahead::MeshCount piece;  // of a piece of the course that waits for it
};
std::vector<Pending> g_pending;  // in order

}  // namespace

// g_pending not empty: read without the lock first (Flush), then again
// under it.
std::atomic<bool> detail::g_any{false};

bool Enabled() {
  // Made for our course draws (the shapes' copies).
  return course_draws::Enabled();
}

// A vertex's bytes in our meshes: its base, then its layer words when the
// course is merged (none with Direct3D 9: native::TextureLayers_Merging).
uint32_t VertexBytes() {
  return native::TextureLayers_Merging() ? V::kBytes : V::kBaseStride;
}

bool ConvertVertices(uint32_t declaration, const Stream streams[3], uint32_t stream_count,
                     uint32_t count, std::vector<uint8_t>& out) {
  if (!declaration || stream_count == 0 || stream_count > 3) {
    return false;
  }
  // The declaration's elements (D3DVERTEXELEMENT9 as the library keeps
  // them: +24 the count, +52 12-byte elements: +0 the stream, +2 the
  // offset, +4 the type, +9 the usage, +10 the usage index).
  Element position, normal, tangent, color, uv[3];
  const uint32_t elements = guest::LoadU32(declaration + 24);
  if (elements > 32) {
    return false;
  }
  for (uint32_t i = 0; i < elements; i++) {
    const uint32_t e = declaration + 52 + 12 * i;
    Element el{true, guest::LoadU16(e), guest::LoadU16(e + 2), guest::LoadU32(e + 4)};
    const uint8_t usage = guest::LoadU8(e + 9), index = guest::LoadU8(e + 10);
    if (el.stream == 0xFF) {
      break;  // D3DDECL_END
    }
    Element* to = nullptr;
    if (usage == kUsagePosition && index == 0) {
      to = &position;
    } else if (usage == kUsageNormal && index == 0) {
      to = &normal;
    } else if ((usage == kUsageNormal && index == 1) || (usage == kUsageTangent && index == 0)) {
      to = &tangent;
    } else if (usage == kUsageColor && index == 0) {
      to = &color;
    } else if (usage == kUsageTexcoord && index < 3) {
      to = &uv[index];
    }
    if (!to) {
      static int logged = 0;
      if (logged++ < 5) {
        ITC_LOG_INFO("course meshes: declaration {:08X}'s element usage {}.{} (type {:08X}) "
                     "not carried",
                     declaration, usage, index, el.type);
      }
      continue;
    }
    // Each element's size by its type: one the layout doesn't take leaves
    // the shape without a mesh.
    uint32_t size = 0;
    switch (el.type) {
      case kFloat3: size = 12; break;
      case kFloat4: size = 16; break;
      case kFloat16x4: size = 8; break;
      case kFloat16x2: case kD3dColor: size = 4; break;
      default: break;
    }
    const bool fits =
        (to == &position && (el.type == kFloat3 || el.type == kFloat4)) ||
        ((to == &normal || to == &tangent) && el.type == kFloat16x4) ||
        (to == &color && el.type == kD3dColor) ||
        (to >= uv && to < uv + 3 && el.type == kFloat16x2);
    if (!fits || el.stream >= stream_count || el.offset % 4 != 0 ||
        el.offset + size > streams[el.stream].stride) {
      static int logged = 0;
      if (logged++ < 10) {
        ITC_LOG_WARN("course meshes: declaration {:08X}'s element usage {}.{} (stream {} +{}, "
                     "type {:08X}) not taken: the shape has no mesh",
                     declaration, usage, index, el.stream, el.offset, el.type);
      }
      return false;
    }
    *to = el;
  }
  if (!position.present) {
    return false;
  }
  // The bases, then the words region (left zero; none without merging).
  out.assign(size_t(count) * VertexBytes(), 0);
  auto at = [&](const Element& el, uint32_t v) {
    const Stream& s = streams[el.stream];
    return s.bytes + size_t(v) * s.stride + el.offset;
  };
  for (uint32_t v = 0; v < count; v++) {
    uint8_t* o = out.data() + size_t(v) * V::kBaseStride;
    {
      const uint8_t* p = at(position, v);
      const uint32_t endian = streams[position.stream].endian;
      for (uint32_t c = 0; c < 3; c++) {
        Put(o + V::kPosition + 4 * c, FetchWord(p + 4 * c, endian));
      }
      // w: the fourth float, else 1 (FLOAT3's swizzle).
      Put(o + V::kPosition + 12,
          position.type == kFloat4 ? FetchWord(p + 12, endian) : 0x3F800000u);
    }
    // Half floats: R16G16 takes x in the low 16 bits of each word
    // (HalfPair). Missing ones stay zero (the shaders without them don't read them).
    if (normal.present) {
      const uint32_t endian = streams[normal.stream].endian;
      Put(o + V::kNormal, HalfPair(FetchWord(at(normal, v), endian), endian));
      Put(o + V::kNormal + 4, HalfPair(FetchWord(at(normal, v) + 4, endian), endian));
    }
    if (tangent.present) {
      const uint32_t endian = streams[tangent.stream].endian;
      Put(o + V::kTangent, HalfPair(FetchWord(at(tangent, v), endian), endian));
      Put(o + V::kTangent + 4, HalfPair(FetchWord(at(tangent, v) + 4, endian), endian));
    }
    // D3DCOLOR: the fetched word is 0xAARRGGBB (x its low byte); the
    // swizzle zyxw gives r, g, b, a, stored in that order. Missing: white.
    if (color.present) {
      const uint32_t w = FetchWord(at(color, v), streams[color.stream].endian);
      o[V::kColor + 0] = uint8_t(w >> 16);
      o[V::kColor + 1] = uint8_t(w >> 8);
      o[V::kColor + 2] = uint8_t(w);
      o[V::kColor + 3] = uint8_t(w >> 24);
    } else {
      Put(o + V::kColor, 0xFFFFFFFFu);
    }
    constexpr uint32_t kUvOffsets[3] = {V::kUv0, V::kUv1, V::kUv2};
    for (uint32_t k = 0; k < 3; k++) {
      if (uv[k].present) {
        Put(o + kUvOffsets[k], HalfPair(FetchWord(at(uv[k], v), streams[uv[k].stream].endian),
                                         streams[uv[k].stream].endian));
      }
    }
  }
  return true;
}

void Queue(const std::shared_ptr<ShapeMesh>& mesh, std::vector<uint8_t> vertices,
           std::vector<uint32_t> indices) {
  native::stream_ahead::MeshCount piece = native::stream_ahead::PieceMeshes();
  if (piece) {
    piece->fetch_add(1, std::memory_order_relaxed);
  }
  std::lock_guard lock(g_mutex);
  g_pending.push_back(
      {mesh, false, std::move(vertices), std::move(indices), std::move(piece)});
  detail::g_any.store(true, std::memory_order_release);
}

void Release(const std::shared_ptr<ShapeMesh>& mesh) {
  std::lock_guard lock(g_mutex);
  g_pending.push_back({mesh, true, {}, {}, {}});
  detail::g_any.store(true, std::memory_order_release);
}

void CountScrollRewrite(uint32_t vertices) {
  g_rewrites.scroll_calls++;
  g_rewrites.scroll_vertices += vertices;
}

void FrameStats() { LogStats(); }

// Queue runs once per shape copy as a course loads (the loader thread) or
// when OwnCopyOf makes or remakes a copy, so this only does work then.
void detail::FlushPending() {
  std::vector<Pending> pending;
  {
    std::lock_guard lock(g_mutex);
    if (!g_any.load(std::memory_order_relaxed)) {
      return;
    }
    pending.swap(g_pending);
    g_any.store(false, std::memory_order_relaxed);
  }
  std::unordered_set<const ShapeMesh*> released;
  for (const Pending& p : pending) {
    if (p.release) {
      released.insert(p.mesh.get());
    }
  }
  // While pieces of the course wait for their meshes, about this many bytes
  // of them a packet; the rest stay queued.
  constexpr size_t kPieceBytes = 1024 * 1024;
  const bool spread = native::stream_ahead::Streaming();
  size_t piece_bytes = 0;
  std::vector<Pending> later;
  for (Pending& p : pending) {
    ShapeMesh& m = *p.mesh;
    if (p.release) {
      if (m.mesh) {
        draws::DestroyMesh(m.mesh);
      }
      m.mesh = 0;
      m.released = true;
      continue;
    }
    // A mesh released before it was made (its release later in the list)
    // isn't made.
    if (m.released || released.contains(&m)) {
      if (p.piece) {
        p.piece->fetch_sub(1, std::memory_order_release);
      }
      continue;
    }
    if (p.piece && spread) {
      if (piece_bytes >= kPieceBytes) {
        later.push_back(std::move(p));
        continue;
      }
      piece_bytes += p.vertices.size() + p.indices.size() * sizeof(uint32_t);
    }
    m.vertex_count = uint32_t(p.vertices.size() / VertexBytes());
    m.mesh = draws::MakeMesh(p.vertices, V::kBaseStride, p.indices,
                             native::TextureLayers_Merging() ? V::WordsAt(m.vertex_count) : 0);
    p.vertices = {};  // the packet holds them now
    if (p.piece) {
      p.piece->fetch_sub(1, std::memory_order_release);
    }
  }
  if (!later.empty()) {
    std::lock_guard lock(g_mutex);
    g_pending.insert(g_pending.begin(), std::make_move_iterator(later.begin()),
                     std::make_move_iterator(later.end()));
    g_any.store(true, std::memory_order_release);
  }
}

void WriteLayers(ShapeMesh& mesh, uint32_t first, uint32_t count, const uint32_t layers[2],
                 const uint32_t offsets[8]) {
  if (!native::TextureLayers_Merging()) {
    return;  // no words region (no groups are made either)
  }
  Flush();
  if (!mesh.mesh || count == 0 || first >= mesh.vertex_count ||
      count > mesh.vertex_count - first) {
    static int logged = 0;
    if (count && logged++ < 10) {
      ITC_LOG_WARN("course_meshes: layer words not written (mesh {}, {} vertices, range {}+{})",
                   mesh.mesh, mesh.vertex_count, first, count);
    }
    return;
  }
  // The words as each vertex holds them (host order, as ConvertVertices
  // writes the rest), once a vertex: the range's entries in the words
  // region are contiguous, one update.
  uint8_t entry[V::kWordStride];
  Put(entry + V::kLayers, layers[0]);
  Put(entry + V::kLayers + 4, layers[1]);
  for (uint32_t i = 0; i < 8; i++) {
    Put(entry + V::kOffsets01 + 4 * i, offsets[i]);
  }
  static std::vector<uint8_t> words;  // main thread; kept for its capacity
  words.resize(size_t(count) * V::kWordStride);
  for (uint32_t v = 0; v < count; v++) {
    std::memcpy(words.data() + size_t(v) * V::kWordStride, entry, V::kWordStride);
  }
  draws::UpdateMesh(mesh.mesh, false, V::WordsAt(mesh.vertex_count) + first * V::kWordStride,
                    words);
  g_rewrites.calls++;
  g_rewrites.vertices += count;
  g_rewrites.bytes += words.size();
  g_rewrites.this_frame = true;
  static int dumped = 0;
  if (dumped < 12) {
    // A debugging aid (step 3): the words a group's vertices are given.
    dumped++;
    auto f = [&](uint32_t i) { float x; std::memcpy(&x, &offsets[i], 4); return x; };
    ITC_LOG_INFO("course_meshes: mesh {} vertices {}+{}: layers {} {} offsets ({} {}) ({} {})",
                 mesh.mesh, first, count, layers[0], layers[1], f(0), f(1), f(2), f(3));
  }
}

void WriteIndices(ShapeMesh& mesh, uint32_t first, std::span<const uint32_t> indices) {
  Flush();
  if (!mesh.mesh || indices.empty()) {
    return;
  }
  draws::UpdateMesh(mesh.mesh, true, first * 4,
                    std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(indices.data()),
                                             indices.size_bytes()));
}

}  // namespace draws::course_meshes
