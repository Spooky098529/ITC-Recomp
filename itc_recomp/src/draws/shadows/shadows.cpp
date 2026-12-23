// See shadows.h.

#include "draws/shadows/shadows.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <deque>
#include <format>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "base/flags.h"
#include "base/log.h"
#include "debug/tick_parts.h"
#include "draws/draws.h"
#include "draws/shadows/contract.h"
#include "guest.h"
#include "matrix_math/matrix_math.h"
#include "schema/frame_passes.h"
#include "schema/models.h"
#include "schema/scenery_lists.h"
#include "scenery_lists/batches.h"
#include "scenery_lists/scenery_lists.h"
#include "vehicle_accessors/vectors.h"

ITC_FLAG_DECLARE(bool, motion_blur);
ITC_FLAG_BOOL(scene_shadows_log, false, "ITC",
              "docs/archived_docs/shader-rework-step4-shadows.md: log the shadow passes' draws (keys, the "
              "shapes dropped, meshes) every 300 frames");

namespace draws::shadows {

namespace {

// --- The passes, by the depth key (the render queue's bucket) ---
//
// FramePasses::Record's state heads (frame_passes/record.cpp's kAdds,
// record_part2.cpp, record_part3.cpp) at record 0's buckets:
// - head 10 at 4 (pair 0, alpha test on with "greater or equal", Z enable
//   0, color write mask 1), heads 11-13 at 6, 8, 10 (masks 2, 4, 8), head 14
//   at 12 (mask 15, Z on): the ground shadows' pass (11), its four sets drawn
//   between them at keys 5, 7, 9, 11, a channel each;
// - head 7 at 16 (no color targets, pair 0, alpha test, Z enable and write,
//   Z function 6, depth bias and slope-scaled bias from the image's
//   0x82000F1C and 0x82000F18: -0.0001 and -8.0), head 8 at 20 (the biases
//   0), head 9 at 21 (the targets restored): the headlight projector's
//   depth (10) at keys 17-19, the car's self-shadow depth (20) at 22-23.
// The front end's descriptions (0x82002EF8, 0x82002F38) use the same keys.
// Records 1 and 2's (split screen: passes 13-18, heads at 29-46) aren't
// drawn: the game's split screen isn't reachable (multiplayer's menu items
// do nothing).
struct PassState {
  bool depth = false;      // Z test and write (function 6); else Z off
  uint8_t write_mask = 0;  // the color channels written (none in the depth passes)
  draws::Draw::DepthBias bias;
};
bool IsGroundKey(uint32_t key) { return key >= 5 && key <= 11 && key % 2 == 1; }
// The motion blur's velocity pass (Scenery::DrawArea's kDepths: 116 for pass
// types 0 and 1, 119 for 2): the targets, Z states and clear set by the
// motion blur's chunk (post_effects/record.cpp, a pass list) before them.
bool IsVelocityKey(uint32_t key) { return key == 116 || key == 119; }
bool IsProjectorKey(uint32_t key) { return key > 16 && key < 20; }
bool IsSelfShadowKey(uint32_t key) { return key > 21 && key < 24; }

std::optional<PassState> PassOfKey(uint32_t key) {
  if (IsGroundKey(key)) {
    // A ground shadow set: its channel by the head before it.
    return PassState{false, uint8_t(1u << ((key - 5) / 2)), {true, 0.0f, 0.0f}};
  }
  if (IsProjectorKey(key)) {
    // The headlight projector's depth: head 7's biases (as the head loads
    // them: a float converted to a double and back).
    using FG = schema::FramePassesGlobals;
    const float constant = float(double(guest::LoadFloat(FG::depth_bias_address())));
    const float slope = float(double(guest::LoadFloat(FG::slope_bias_address())));
    return PassState{true, 0, {true, constant, slope}};
  }
  if (IsSelfShadowKey(key)) {
    return PassState{true, 0, {true, 0.0f, 0.0f}};  // the self-shadow depth: head 8's 0
  }
  if (IsVelocityKey(key)) {
    // The motion blur's chunk: Z enable and write (render states 40, 48), Z
    // function 6; every channel written; the pass's depth bias.
    return PassState{true, 0xF, {}};
  }
  return std::nullopt;
}

// --- Meshes: a shape's depth positions and its materials' triangles ---

// The 360's D3DDECLTYPE values a position takes (course_meshes.cpp's).
constexpr uint32_t kFloat3 = 0x002A23B9;  // 32_32_32_FLOAT, xyz1
constexpr uint32_t kFloat4 = 0x001A23A6;  // 32_32_32_32_FLOAT, xyzw
constexpr uint8_t kUsagePosition = 0;

uint32_t FetchWord(const uint8_t* p, uint32_t endian) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  switch (endian & 3) {
    case 1: return (v & 0xFF00FF00u) >> 8 | (v & 0x00FF00FFu) << 8;
    case 2: return __builtin_bswap32(v);
    case 3: return v >> 16 | v << 16;
    default: return v;
  }
}

// What a mesh was read from: the shape's depth stream header, its stride and
// type, its materials' block and counts (a shape reused by another model
// differs in one of them).
struct Identity {
  uint32_t stream_address = 0, stream_size = 0, stride = 0, type = 0;
  uint32_t materials = 0, group0 = 0, group1 = 0;
  bool operator==(const Identity&) const = default;
};

Identity IdentityOf(uint32_t at) {
  Identity id;
  id.stream_address = guest::LoadU32(at + 320 + 24);
  id.stream_size = guest::LoadU32(at + 320 + 28);
  id.stride = guest::LoadU32(at + 264);
  id.type = guest::LoadU32(at + 260);
  id.materials = guest::LoadU32(at + 396);
  const schema::MaterialBlock block(id.materials);
  id.group0 = block.group0_count();
  id.group1 = block.group1_count();
  return id;
}

struct MaterialRange {
  uint32_t first_index = 0, index_count = 0;
  bool readable = true;  // false: an index buffer ReadTriangles doesn't read
};

// A shape read (any thread), its mesh not made yet.
struct Built {
  Identity id;
  std::vector<uint8_t> vertices;
  std::vector<uint32_t> indices;
  std::vector<MaterialRange> materials;  // group 0's records, then group 1's
};

enum class Fail : uint8_t { kNone, kSkinned, kDeclaration, kStream, kIndices, kCount };
const char* const kFailNames[] = {"none", "skinned", "declaration", "stream", "indices"};

// The shape at `at` read from its bytes (its depth stream by the depth
// declaration's position; its group 0 and 1 records' triangles).
Fail Read(uint32_t at, Built& out) {
  if (guest::LoadU32(at + 428) == 1) {
    return Fail::kSkinned;  // its positions written per draw (morphed)
  }
  out.id = IdentityOf(at);
  const Identity& id = out.id;
  const uint32_t declaration = scenery_lists::DepthVertexDeclaration(int32_t(id.type));
  if (!declaration) {
    return Fail::kDeclaration;
  }
  // The declaration's position element (D3DVERTEXELEMENT9s from +52, +24
  // the count: course_meshes.cpp's reading), in stream 1 (the recorder sets
  // the shape's +320 there).
  bool found = false;
  uint32_t offset = 0, type = 0;
  const uint32_t elements = guest::LoadU32(declaration + 24);
  for (uint32_t i = 0; i < elements && i < 32; i++) {
    const uint32_t e = declaration + 52 + 12 * i;
    const uint16_t stream = guest::LoadU16(e);
    if (stream == 0xFF) {
      break;
    }
    if (guest::LoadU8(e + 9) == kUsagePosition && guest::LoadU8(e + 10) == 0 && stream == 1) {
      found = true;
      offset = guest::LoadU16(e + 2);
      type = guest::LoadU32(e + 4);
      break;
    }
  }
  if (!found || (type != kFloat3 && type != kFloat4)) {
    static std::atomic<int> logged = 0;  // any thread (loads)
    if (logged++ < 4) {
      std::string els;
      for (uint32_t i = 0; i < elements && i < 8; i++) {
        const uint32_t e = declaration + 52 + 12 * i;
        els += std::format(" [stream {} +{} type {:08X} usage {}.{}]", guest::LoadU16(e),
                           guest::LoadU16(e + 2), guest::LoadU32(e + 4), guest::LoadU8(e + 9),
                           guest::LoadU8(e + 10));
      }
      ITC_LOG_WARN("shadow draws: the depth declaration {:08X} (stream type {}, {} elements) "
                   "has no position read:{}",
                   declaration, id.type, elements, els);
    }
    return Fail::kDeclaration;
  }
  // The stream's header: +24 the address (its type in the low bits), +28
  // the size in words from bit 2 with the endian in the low bits.
  const uint32_t address = id.stream_address & ~3u;
  const uint32_t size = (id.stream_size >> 2 & 0xFFFFFF) * 4;
  const uint32_t endian = id.stream_size & 3;
  if (id.stride == 0 || id.stride > 256 || offset + 12 > id.stride || size < id.stride) {
    return Fail::kStream;
  }
  const uint32_t count = size / id.stride;
  const uint8_t* bytes = guest::PlainRange(address, count * id.stride);
  if (!bytes) {
    return Fail::kStream;
  }
  out.vertices.resize(size_t(count) * vertex::kStride);
  for (uint32_t v = 0; v < count; v++) {
    const uint8_t* p = bytes + size_t(v) * id.stride + offset;
    uint32_t w[4] = {FetchWord(p, endian), FetchWord(p + 4, endian), FetchWord(p + 8, endian),
                     0x3F800000u};
    std::memcpy(out.vertices.data() + size_t(v) * vertex::kStride + vertex::kPosition, w, 16);
  }
  // The records' triangles, group 0's then group 1's (512 bytes each).
  const uint32_t records = schema::MaterialBlock(id.materials).records_address();
  const uint32_t total = id.group0 + id.group1;
  if (total > 4096) {
    return Fail::kIndices;
  }
  out.materials.resize(total);
  std::vector<uint32_t> triangles;
  for (uint32_t i = 0; i < total; i++) {
    MaterialRange& m = out.materials[i];
    m.first_index = uint32_t(out.indices.size());
    const uint32_t record = records + 512 * i;
    const uint8_t* r = guest::PlainRange(record, 512);
    triangles.clear();
    if (!r || guest::LoadU32(record + 340) == 0) {
      m.readable = r != nullptr;
      continue;
    }
    if (!scenery_batches::ReadTriangles(r, triangles) ||
        std::any_of(triangles.begin(), triangles.end(),
                    [&](uint32_t index) { return index >= count; })) {
      m.readable = false;
      continue;
    }
    out.indices.insert(out.indices.end(), triangles.begin(), triangles.end());
    m.index_count = uint32_t(triangles.size());
  }
  if (out.indices.empty()) {
    out.indices.push_back(0);  // a mesh needs an index buffer
  }
  return Fail::kNone;
}

struct ShapeMesh {
  uint32_t model = 0;
  Identity id;
  uint32_t mesh = 0;                  // 0: not made yet (built below)
  std::unique_ptr<Built> built;       // read on the loader thread, not made yet
  std::vector<MaterialRange> materials;
};

std::mutex g_mutex;  // the maps below (loads and releases come from the loader thread)
std::unordered_map<uint32_t, ShapeMesh> g_shapes;  // by shape address
std::unordered_map<uint32_t, std::vector<uint32_t>> g_model_shapes;  // by model
// Models whose data was handed to the GPU alone after OnModelLoaded read it:
// their shapes can't be read again.
std::unordered_set<uint32_t> g_held_models;
// Meshes to destroy, by the hand-over after which they go (the packet of
// a frame that may still name them goes first).
struct Doomed {
  uint32_t mesh;
  uint32_t after;
};
std::deque<Doomed> g_doomed;
uint32_t g_handovers = 0;

// --- Blocks ---
// The object blocks: a frame's taken in order, updated each frame they're
// used (main thread).
std::vector<uint32_t> g_object_blocks;
uint32_t g_objects_used = 0;
// The last object block's contents, reused while a frame's calls give the
// same (the course's areas: one world and view-projection a pass).
uint32_t g_last_object[draws::shadows::object::kSlots * 4] = {};
uint32_t g_last_object_block = 0;
// The material blocks by reference value (made once).
std::unordered_map<uint32_t, uint32_t> g_material_blocks;
// The velocity pass's block (contract.h's velocity::): the previous
// view-projection, as the motion blur last uploaded it.
uint32_t g_velocity_block = 0;
uint32_t g_velocity_words[velocity::kSlots * 4] = {};
bool g_velocity_sent = false;

// The alpha test's reference as the material block holds it: render state
// 100 as the replay takes it (render/state.cpp).
float AlphaRef(uint32_t ref) { return float(double(ref)) * (1.0f / 255.0f); }

uint32_t MaterialBlock(uint32_t ref) {
  auto [it, made] = g_material_blocks.try_emplace(ref, 0);
  if (made) {
    it->second = draws::NewBlock();
    const float value = AlphaRef(ref);
    const float slots[material::kSlots * 4] = {value, 0.0f, 0.0f, 0.0f};
    draws::UpdateBlock(it->second, slots, sizeof(slots), false);
  }
  return it->second;
}

uint32_t ObjectBlock(const uint32_t (&words)[object::kSlots * 4]) {
  if (g_last_object_block && std::memcmp(words, g_last_object, sizeof(g_last_object)) == 0) {
    return g_last_object_block;
  }
  if (g_objects_used == g_object_blocks.size()) {
    g_object_blocks.push_back(draws::NewBlock());
  }
  const uint32_t block = g_object_blocks[g_objects_used++];
  draws::UpdateBlock(block, words, sizeof(words), true);
  std::memcpy(g_last_object, words, sizeof(g_last_object));
  g_last_object_block = block;
  return block;
}

// --- Counts for --scene_shadows_log ---
struct Counts {
  uint64_t calls = 0, draws = 0, unreadable = 0, held_missing = 0;
  uint64_t alpha_skipped = 0;  // depth draws failing the alpha test, skipped when recorded
  uint64_t fails[size_t(Fail::kCount)] = {};
  uint64_t meshes_made = 0, mesh_bytes = 0;
  std::unordered_map<uint32_t, uint64_t> keys;
} g_counts;
// The shapes dropped (no mesh or an unreadable material: never seen), logged
// the first few times.
std::atomic<int> g_dropped_logged = 0;
void LogDropped(uint32_t shape, uint32_t key, const char* why) {
  if (g_dropped_logged++ < 4) {
    ITC_LOG_WARN("shadow draws: the shape at {:08X} (key {}) isn't drawn: {}", shape, key, why);
  }
}
uint64_t g_frames = 0;

// The made mesh for the shape at `at` (main thread, g_mutex held), else null.
ShapeMesh* MeshFor(uint32_t model, uint32_t at) {
  auto it = g_shapes.find(at);
  if (it != g_shapes.end() && it->second.built) {
    // Read on the loader thread: made now.
    const debug::tick_parts::Scope part("new shadow meshes (read by the loader)");
    ShapeMesh& s = it->second;
    Built& b = *s.built;
    s.mesh = draws::MakeMesh(b.vertices, vertex::kStride, b.indices);
    g_counts.meshes_made++;
    g_counts.mesh_bytes += b.vertices.size() + b.indices.size() * 4;
    s.materials = std::move(b.materials);
    s.built.reset();
  }
  if (it != g_shapes.end()) {
    if (it->second.id == IdentityOf(at)) {
      return &it->second;
    }
    // Another shape at the address (its model released without
    // Model::Release): read again below if its data is still there.
    if (it->second.mesh) {
      g_doomed.push_back({it->second.mesh, g_handovers + 1});
    }
    std::erase(g_model_shapes[it->second.model], at);
    g_shapes.erase(it);
    if (g_held_models.count(model)) {
      g_counts.held_missing++;
      return nullptr;
    }
  } else if (g_held_models.count(model)) {
    g_counts.held_missing++;
    return nullptr;
  }
  const debug::tick_parts::Scope part("new shadow meshes");
  Built b;
  const Fail fail = Read(at, b);
  if (fail != Fail::kNone) {
    g_counts.fails[size_t(fail)]++;
    return nullptr;
  }
  ShapeMesh& s = g_shapes[at];
  s.model = model;
  s.id = b.id;
  s.mesh = draws::MakeMesh(b.vertices, vertex::kStride, b.indices);
  s.materials = std::move(b.materials);
  g_counts.meshes_made++;
  g_counts.mesh_bytes += b.vertices.size() + b.indices.size() * 4;
  g_model_shapes[model].push_back(at);
  return &s;
}

void Log() {
  std::vector<std::pair<uint32_t, uint64_t>> keys(g_counts.keys.begin(), g_counts.keys.end());
  std::sort(keys.begin(), keys.end());
  std::string ks;
  for (auto [k, n] : keys) {
    ks += std::format(" {}:{}", k, n);
  }
  std::string fails;
  for (size_t i = 1; i < size_t(Fail::kCount); i++) {
    fails += std::format(" {} {}", kFailNames[i], g_counts.fails[i]);
  }
  size_t shapes;
  {
    std::lock_guard lock(g_mutex);
    shapes = g_shapes.size();
  }
  ITC_LOG_INFO("shadow draws (300 frames): {} depth calls ({} draws; keys{}), dropped:{}, {} "
               "unreadable materials, {} held shapes not read (data given back); {} meshes "
               "made ({:.1f} MB), {} shapes kept, {} object blocks; {} draws failing the "
               "alpha test not drawn",
               g_counts.calls, g_counts.draws, ks, fails, g_counts.unreadable,
               g_counts.held_missing, g_counts.meshes_made,
               double(g_counts.mesh_bytes) / (1 << 20), shapes, g_object_blocks.size(),
               g_counts.alpha_skipped);
  g_counts = {};
}

}  // namespace

bool IsShadowKey(uint32_t key) {
  return IsGroundKey(key) || IsProjectorKey(key) || IsSelfShadowKey(key) || IsVelocityKey(key);
}

void SetOldViewProjection(const uint32_t words[16]) {
  if (!g_velocity_block) {
    g_velocity_block = draws::NewBlock();
  }
  if (g_velocity_sent && std::memcmp(words, g_velocity_words, sizeof(g_velocity_words)) == 0) {
    return;
  }
  std::memcpy(g_velocity_words, words, sizeof(g_velocity_words));
  draws::UpdateBlock(g_velocity_block, g_velocity_words, sizeof(g_velocity_words), true);
  g_velocity_sent = true;
}

void HandOver() {
  g_handovers++;
  g_objects_used = 0;
  g_last_object_block = 0;
  {
    std::lock_guard lock(g_mutex);
    while (!g_doomed.empty() && g_doomed.front().after < g_handovers) {
      draws::DestroyMesh(g_doomed.front().mesh);
      g_doomed.pop_front();
    }
  }
  if (ITC_FLAG(scene_shadows_log) && ++g_frames % 300 == 0) {
    Log();
  }
}

Recorded RecordDepth(const DepthCall& c) {
  g_counts.calls++;
  const std::optional<PassState> pass = PassOfKey(c.key);
  // The object block: world x view-projection (RecordObject's product, the
  // same steps and bits), the layer weight (the recorder's pixel constant
  // 43, read when the draw is recorded). The product's row 3 z is the depth
  // the queue sorts by.
  uint32_t words[object::kSlots * 4];
  {
    vector_library::Mat4 world, view_projection, product;
    guest::LoadWords(c.world, 16, reinterpret_cast<uint32_t*>(&world));
    guest::LoadWords(c.view_projection, 16, reinterpret_cast<uint32_t*>(&view_projection));
    matrix_math::Multiply(product, world, view_projection);
    std::memcpy(words + 4 * object::kWorldViewProjection, &product, 64);
    guest::LoadWords(schema::SceneryListsGlobals::depth_constant_address(), 4,
                     words + 4 * object::kWeight);
  }
  Recorded out;
  std::memcpy(&out.depth, words + 4 * object::kWorldViewProjection + 14, 4);
  out.list = draws::OpenList(draws::Target::kAny);
  if (!pass) {
    return out;  // (not a shadow key: the caller checks IsShadowKey)
  }
  if (IsVelocityKey(c.key) && !ITC_FLAG(motion_blur)) {
    return out;  // --motion_blur off: the velocities aren't drawn (nothing reads them)
  }
#if defined(ITC_ENHANCED_RENDERING)
  if (IsVelocityKey(c.key) && WantObjectBlur()) {
    return out;  // (nor with the renderer's own blur)
  }
#endif
  std::lock_guard lock(g_mutex);
  ShapeMesh* s = MeshFor(c.model, c.shape_at);
  if (!s) {
    LogDropped(c.shape_at, c.key, "its depth data can't be read");
    return out;
  }
  // The group's records the recorder picks (DepthRecords: the record's +404
  // shares the mask when it isn't 0; +388 is 0, or with_flagged's byte set),
  // runs of neighbors with the same render states 100 and 56 drawn as one.
  const uint32_t first = c.group == 0 ? 0 : s->id.group0;
  const uint32_t count = c.group == 0 ? s->id.group0 : s->id.group1;
  const uint32_t records = schema::MaterialBlock(s->id.materials).records_address();
  struct Run {
    uint32_t first_index, index_count, state_100, cull;
  };
  std::vector<Run> runs;
  for (uint32_t i = first; i < first + count; i++) {
    const uint32_t record = records + 512 * i;
    if (c.mask != 0 && (guest::LoadU32(record + 404) & c.mask) == 0) {
      continue;
    }
    if (guest::LoadU32(record + 388) != 0 && (c.with_flagged & 0xFF) == 0) {
      continue;
    }
    const MaterialRange& m = s->materials[i];
    if (!m.readable) {
      g_counts.unreadable++;
      LogDropped(c.shape_at, c.key, "a material's indices can't be read");
      return out;
    }
    if (m.index_count == 0) {
      continue;
    }
    const uint32_t state_100 = guest::LoadU32(record + 112);
    const uint32_t cull = guest::LoadU32(record + 344);
    if (!runs.empty() && runs.back().state_100 == state_100 && runs.back().cull == cull &&
        runs.back().first_index + runs.back().index_count == m.first_index) {
      runs.back().index_count += m.index_count;
    } else {
      runs.push_back({m.first_index, m.index_count, state_100, cull});
    }
  }
  const bool velocity = IsVelocityKey(c.key);
  if (!velocity) {
    // The depth program's alpha test (shadows/depth.frag: the object's
    // weight.a "greater or equal" the material's reference, else discard)
    // compares two values fixed for the draw, so a draw passes or fails
    // whole: test it here and leave out the runs that fail. The same floats
    // the blocks hold, the same comparison (a NaN fails). The depth-only
    // passes then draw with no pixel shader (native/scene_draws.cpp
    // DepthOnly); the ground shadows' keep theirs for the color.
    float weight_a;
    std::memcpy(&weight_a, words + 4 * object::kWeight + 3, 4);
    const size_t before = runs.size();
    std::erase_if(runs, [&](const Run& r) { return !(weight_a >= AlphaRef(r.state_100)); });
    g_counts.alpha_skipped += before - runs.size();
  }
  if (runs.empty()) {
    return out;
  }
  if (velocity && !g_velocity_sent) {
    // No previous view-projection uploaded yet (the motion blur records
    // later in the frame): the identity until it does.
    const uint32_t one = 0x3F800000u;
    const uint32_t identity[16] = {one, 0, 0, 0, 0, one, 0, 0, 0, 0, one, 0, 0, 0, 0, one};
    SetOldViewProjection(identity);
  }
  const uint32_t object_block = ObjectBlock(words);
  for (const Run& r : runs) {
    draws::Draw d;
    d.program = draws::Program::kShadows;
    d.variant = velocity ? kVelocity : kDepth;
    d.state.cull = uint8_t(r.cull & 3);
    d.state.front_clockwise = uint8_t((r.cull >> 2) & 1);
    d.state.z_enable = pass->depth;
    d.state.z_write = pass->depth;
    d.state.z_func = 6;  // the heads' Z function (greater or equal)
    d.state.write_mask = pass->write_mask;
    d.depth_bias = pass->bias;
    d.mesh = s->mesh;
    d.first_index = r.first_index;
    d.index_count = r.index_count;
    d.blocks[1] = object_block;
    if (velocity) {
      d.blocks[2] = g_velocity_block;
    } else {
      d.blocks[3] = MaterialBlock(r.state_100);
    }
    draws::Add(out.list, d);
  }
  g_counts.draws += runs.size();
  g_counts.keys[c.key]++;
  return out;
}

void OnModelLoaded(uint32_t model) {
  if (model == 0) {
    return;
  }
  const schema::Model m(model);
  const uint32_t shapes = m.shapes().address;
  const uint32_t count = m.shape_count();
  if (!shapes || count > 100000) {
    return;
  }
  std::vector<std::pair<uint32_t, std::unique_ptr<Built>>> read;
  for (uint32_t i = 0; i < count; i++) {
    const uint32_t at = shapes + 544 * i;
    auto b = std::make_unique<Built>();
    if (Read(at, *b) == Fail::kNone) {
      read.emplace_back(at, std::move(b));
    }
  }
  std::lock_guard lock(g_mutex);
  for (auto& [at, b] : read) {
    if (auto it = g_shapes.find(at); it != g_shapes.end()) {
      if (it->second.mesh) {
        g_doomed.push_back({it->second.mesh, g_handovers + 1});
      }
      std::erase(g_model_shapes[it->second.model], at);
    }
    ShapeMesh& s = g_shapes[at];
    s = {};
    s.model = model;
    s.id = b->id;
    s.built = std::move(b);
    g_model_shapes[model].push_back(at);
  }
  g_held_models.insert(model);
}

void OnModelReleased(uint32_t model) {
  std::lock_guard lock(g_mutex);
  g_held_models.erase(model);
  auto it = g_model_shapes.find(model);
  if (it == g_model_shapes.end()) {
    return;
  }
  for (uint32_t at : it->second) {
    auto s = g_shapes.find(at);
    if (s == g_shapes.end() || s->second.model != model) {
      continue;
    }
    if (s->second.mesh) {
      g_doomed.push_back({s->second.mesh, g_handovers + 1});
    }
    g_shapes.erase(s);
  }
  g_model_shapes.erase(it);
}

}  // namespace draws::shadows
