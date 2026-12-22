// The model class (see model.h), store for store as the recompiled
// functions.

#include "models/model.h"
#include "scenery_lists/batches.h"

#include "base/log.h"
#include "draws/shadows/shadows.h"
#include "guest.h"
#include "lifted/entries.h"
#include "lifted/lifted.h"
#include "memory/handles.h"
#include "memory/heap.h"
#include "memory/host_copy.h"
#include "model_animation/model_animation.h"
#include "models/memory_blocks.h"
#include "models/texture_provider.h"
#include "models/xpr.h"
#include "schema/models.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>

namespace models {

namespace {

uint32_t Load(uint32_t address) {
  return guest::LoadU32(address);
}

using G = schema::ModelsGlobals;

// A shader pair's word `word` (0 to 3: the vertex and pixel shaders, their
// microcode).
uint32_t PairWord(const schema::ModelShaderPair& pair, uint32_t word) {
  switch (word) {
    case 0:
      return pair.vertex_shader();
    case 1:
      return pair.pixel_shader();
    case 2:
      return pair.vertex_microcode();
    default:
      return pair.pixel_microcode();
  }
}

// A callee whose checks the caller made: aborts when it refuses anyway.
void Require(bool done, const char* what) {
  if (!done) {
    ITC_LOG_ERROR("Model: {} refused after its checks", what);
    std::abort();
  }
}

// The blocks Model::Release puts off, at most (each one not null; those
// without their header's tag are skipped), and XPR::Release's two.
uint32_t ReleaseNodes(uint32_t model) {
  const schema::Model m(model);
  uint32_t nodes = 2 + scenery_batches::ReleaseNodes(model);
  nodes += m.header_block().address != 0;
  nodes += m.vertex_data() != 0;
  nodes += m.shader_pairs().address != 0;
  const uint32_t pairs = m.shader_pairs().address;
  const uint32_t count = m.shader_pair_count();
  for (uint32_t i = 0; i < count && nodes < 0x10000000u; i++) {
    const schema::ModelShaderPair pair(pairs + schema::ModelShaderPair::kSize * i);
    for (uint32_t word = 0; word < 4; word++) {
      nodes += PairWord(pair, word) != 0;
    }
  }
  return nodes;
}

// FreeLater on a block when it isn't null, its checks made.
void FreeIfAny(uint32_t block) {
  if (block != 0) {
    Require(FreeLater(block), "Memory::FreeLater");
  }
}

// Model::Release's work, its checks made.
uint32_t Release(uint32_t model) {
  const schema::Model m(model);
  scenery_batches::Release(model);
  NextLoadSerial();
  draws::shadows::OnModelReleased(model);  // the shadow passes' meshes
  FreeIfAny(m.header_block().address);
  FreeIfAny(m.vertex_data());
  for (uint32_t i = 0; i < m.shader_pair_count(); i++) {
    const schema::ModelShaderPair pair(m.shader_pairs().address + schema::ModelShaderPair::kSize * i);
    for (uint32_t word = 0; word < 4; word++) {
      FreeIfAny(PairWord(pair, word));
    }
  }
  FreeIfAny(m.shader_pairs().address);
  m.set_header_block(0u);
  m.set_vertex_data(0u);
  m.set_shader_pairs(0u);
  m.set_shader_pair_count(0u);
  m.set_header(0u);
  m.set_shapes(0u);
  m.set_texture_provider(0u);
  m.set_file_04(0u);
  m.set_shape_count(0u);
  m.set_file_08(0u);
  m.set_file_10(0u);
  const auto r3 = XprRelease(m.xpr_address());
  Require(r3.has_value(), "XPR::Release");
  return *r3;
}

// Whether `width` bytes at `offset` of a host type laid out as `layout`
// cut one of its scalar members (sorted by offset, each at most 8 bytes
// wide, as memory/host_copy.cpp's search takes them). Bytes no member
// covers keep the guest's order in the host object.
bool CutsMember(const memory::Layout* layout, uint32_t offset, uint32_t width) {
  if (!layout || !layout->fields) {
    return false;
  }
  const uint32_t from = offset >= 8 ? offset - 8 : 0;
  const memory::LayoutField* f = std::lower_bound(
      layout->fields, layout->fields + layout->count, from,
      [](const memory::LayoutField& a, uint32_t o) { return a.offset < o; });
  for (; f != layout->fields + layout->count && f->offset < offset + width; ++f) {
    if (f->offset + f->width > offset) {
      return true;
    }
  }
  return false;
}

// A model's shapes (its +40), as guest::LoadU32 gives the word. The models
// the material accessors are handed are mostly part models embedded in a
// host owner (the car parts', cockpit's, interior's, wheels', traffic's and
// pool 4's: `bytes` fields of their types, kept in the guest's order), where
// the word read by address is a raw access through the owner's handle (the
// lookup, the note and the overlay's copy and swaps) on every call. Here the
// owner is looked up once and, when no member of its type covers the word,
// the word read from its host bytes, big-endian, as the overlay would give
// it; anything else (guest memory, a member of the owner's own) by address,
// as before.
uint32_t ShapesOf(uint32_t model) {
  const uint32_t address = schema::Model(model).shapes_address();
  memory::HandleInfo info;
  if (memory::IsHandle(address) && memory::DescribeHandle(address, &info) &&
      uint64_t(info.offset) + 4 <= info.size) {
    const uint32_t inside = info.offset % info.element;
    if (inside + 4 <= info.element && !CutsMember(info.layout, inside, 4)) {
      return schema::host::LoadU32(static_cast<const uint8_t*>(info.object) + info.offset);
    }
  }
  return schema::Model(model).shapes().address;
}

// The shape's material block (its +396), the shape at the model's +40.
schema::MaterialBlock BlockOf(uint32_t model, uint32_t shape) {
  return schema::ModelShape(shape * schema::ModelShape::kSize + ShapesOf(model)).materials();
}

}  // namespace

namespace {
std::atomic<uint32_t> g_load_serial{1};
}  // namespace

uint32_t LoadSerial() { return g_load_serial.load(std::memory_order_acquire); }
void NextLoadSerial() { g_load_serial.fetch_add(1, std::memory_order_release); }

bool ModelConstruct(uint32_t model) {
  ITC_NATIVE_RUNNING("sub_825948C0 Model::Model");
  if (!CanAllocatePointers(kTextureProviderSlots)) {
    return false;
  }
  const schema::Model m(model);
  m.set_vtable(kModelVtable);
  XprConstruct(m.xpr_address());
  Require(TextureProviderConstruct(m.textures_address(), -1).has_value(),
          "TextureProvider::TextureProvider");
  model_animation::SkeletonConstruct(m.skeleton_address());
  // The five track sets, in the constructor's order.
  for (uint32_t set : {m.track_set_float4_address(), m.track_set_float_a_address(),
                       m.track_set_float_b_address(), m.track_set_material_address(),
                       m.track_set_208_address()}) {
    model_animation::TrackSetConstruct(set);
  }
  m.set_header_block(0u);
  m.set_vertex_data(0u);
  m.set_header(0u);
  m.set_shapes(0u);
  m.set_shader_pairs(0u);
  m.set_texture_provider(0u);
  m.set_file_04(0u);
  m.set_shape_count(0u);
  m.set_file_08(0u);
  m.set_file_10(0u);
  m.set_shader_pair_count(0u);
  return true;
}

std::optional<uint32_t> ModelRelease(uint32_t model) {
  ITC_NATIVE_RUNNING("sub_82594970 Model::Release");
  if (!PendingFreesHaveRoom(ReleaseNodes(model))) {
    return std::nullopt;
  }
  return Release(model);
}

uint32_t ModelReleaseNodes(uint32_t model) {
  return ReleaseNodes(model);
}

bool ModelMembersDestructible(uint32_t model) {
  const schema::Model m(model);
  const uint32_t storage =
      schema::TextureProvider(m.textures_address()).first().address;
  return model_animation::TrackSetReleasable(m.track_set_208_address(), true) &&
         model_animation::TrackSetReleasable(m.track_set_material_address(), true) &&
         model_animation::TrackSetReleasable(m.track_set_float_b_address(), false) &&
         model_animation::TrackSetReleasable(m.track_set_float_a_address(), false) &&
         model_animation::TrackSetReleasable(m.track_set_float4_address(), true) &&
         model_animation::SkeletonDestructible(m.skeleton_address()) &&
         (storage == 0 || memory::IsHeapBlock(storage));
}

std::optional<uint32_t> ModelDestruct(uint32_t model) {
  ITC_NATIVE_RUNNING("sub_82594F58 Model::~Model");
  // Everything the members' plain C++ would leave to the original, before
  // anything changes. XPR::~XPR frees nothing after the release (its words
  // are 0 then), but checks for its two nodes: counted in ReleaseNodes.
  if (!PendingFreesHaveRoom(ReleaseNodes(model)) ||
      !ModelMembersDestructible(model)) {
    return std::nullopt;
  }
  const schema::Model m(model);
  m.set_vtable(kModelVtable);
  Release(model);
  Require(model_animation::TrackSetReleaseArray(m.track_set_208_address()),
          "TrackSet::ReleaseArray");
  Require(model_animation::TrackSetReleaseArray(m.track_set_material_address()),
          "TrackSet::ReleaseArray");
  Require(model_animation::TrackSetRelease(m.track_set_float_b_address()),
          "TrackSet::Release");
  Require(model_animation::TrackSetRelease(m.track_set_float_a_address()),
          "TrackSet::Release");
  Require(model_animation::TrackSetReleaseArray(m.track_set_float4_address()),
          "TrackSet::ReleaseArray");
  Require(model_animation::SkeletonDestruct(m.skeleton_address()),
          "Skeleton::~Skeleton");
  Require(TextureProviderDestruct(m.textures_address()).has_value(),
          "TextureProvider::~TextureProvider");
  const auto r3 = XprDestruct(m.xpr_address());
  Require(r3.has_value(), "XPR::~XPR");
  return *r3;
}

uint32_t MaterialCount(uint32_t model, uint32_t shape, int32_t group) {
  ITC_NATIVE_RUNNING("sub_82594AD8 Model::MaterialCount");
  const schema::MaterialBlock block = BlockOf(model, shape);
  return group == 0 ? block.group0_count() : block.group1_count();
}

uint32_t Material(uint32_t model, uint32_t shape, uint32_t index, int32_t group) {
  ITC_NATIVE_RUNNING("sub_82594B20 Model::Material");
  const schema::MaterialBlock block = BlockOf(model, shape);
  if (group == 0) {
    return (index << 9) + block.records_address();
  }
  return ((block.group0_count() + index) << 9) + block.records_address();
}

uint32_t SharedVertexShader(uint32_t pair) {
  ITC_NATIVE_RUNNING("sub_825896D8 SharedVertexShader");
  const uint32_t table = G::shared_vertex_shaders();
  return table == 0 ? 0 : Load((pair << 2) + table);
}

void SetSharedShaders(uint32_t vertex, uint32_t pixel) {
  ITC_NATIVE_RUNNING("sub_825896C0 SetSharedShaders");
  G::set_shared_vertex_shaders(vertex);
  G::set_shared_pixel_shaders(pixel);
}

uint32_t SharedPixelShader(uint32_t pair) {
  ITC_NATIVE_RUNNING("sub_82589700 SharedPixelShader");
  const uint32_t table = G::shared_pixel_shaders();
  return table == 0 ? 0 : Load((pair << 2) + table);
}

std::optional<uint32_t> VertexDeclaration(uint32_t a, int32_t b, uint32_t c) {
  ITC_NATIVE_RUNNING("sub_82589728 VertexDeclaration");
  constexpr uint32_t kKinds = G::stream_kinds_address();
  constexpr uint32_t kTable = G::vertex_declarations_address();
  const uint32_t index = Load((a << 2) + kKinds) << 2;
  const int32_t kind = int32_t(Load((c << 2) + kKinds + 72));
  int32_t offset;
  if (b == 9) {
    offset = -28;
  } else if (b == 10) {
    offset = -56;
  } else if (b == 5) {
    static constexpr int32_t kSmall[3] = {224, 196, 168};
    static constexpr int32_t kLarge[3] = {140, 112, 84};
    if (kind < 0 || kind > 2) {
      return std::nullopt;
    }
    offset = int32_t(a) <= 4 ? kSmall[kind] : kLarge[kind];
  } else if (b == 11) {
    static constexpr int32_t kOffsets[3] = {56, 28, 0};
    if (kind < 0 || kind > 2) {
      return std::nullopt;
    }
    offset = kOffsets[kind];
  } else {
    return std::nullopt;
  }
  return Load(index + kTable + uint32_t(offset));
}

namespace {

// The calls Model::SkinShape makes, with the registers the original leaves
// in them: r5 to r9 as it came, r10 the shapes' address, f1 the last call's
// (f2 to f13 zero, as the lifted function's).
struct SkinCalls {
  uint64_t r1;
  uint64_t r13;
  uint64_t r5, r6, r7, r8, r9, r10;
  uint32_t shape;  // the caller's r31
  double f1;

  lifted::Args MakeArgs(uint64_t r3, uint64_t r4, uint32_t lr) const {
    lifted::Args a;
    a.r1 = r1;
    a.r13 = r13;
    a.r[0] = r3;
    a.r[1] = r4;
    a.r[2] = r5;
    a.r[3] = r6;
    a.r[4] = r7;
    a.r[5] = r8;
    a.r[6] = r9;
    a.r[7] = r10;
    a.f[0] = f1;
    a.lr = lr;
    a.r31 = shape;
    return a;
  }
  // WorkMem::AllocVertexBuffer (car_draw's direct entry).
  uint64_t AllocVertexBuffer(uint64_t header_out, uint64_t bytes, uint32_t lr) {
    const lifted::Result o = lifted::entry::e8258A9E8(MakeArgs(header_out, bytes, lr));
    f1 = o.f1;
    return o.r3;
  }
};

constexpr uint32_t kSkinBlend = 0x8258BCD8;  // the blend done in place, with no queue

}  // namespace

lifted::Result ModelSkinShape(uint64_t model, uint64_t a, uint64_t b, uint64_t shape_index,
                              const SkinShapeRegs& regs) {
  ITC_NATIVE_RUNNING("sub_82594FD0 Model::SkinShape");
  // The frame (224 bytes) and its back chain, as the original's stwu.
  const uint32_t frame = uint32_t(regs.r1) - 224;
  guest::StoreU32(frame, uint32_t(regs.r1));
  const uint64_t r1 = (regs.r1 & 0xFFFFFFFF00000000ull) | frame;
  const uint32_t shapes = guest::LoadU32(schema::Model(uint32_t(model)).shapes_address());
  const uint64_t shape64 = shape_index * 544 + shapes;
  const uint32_t shape = uint32_t(shape64);
  SkinCalls calls{r1, regs.r13, b, shape_index, regs.r7, regs.r8, regs.r9, shapes, shape,
                  regs.f1};
  if (guest::LoadU32(shape + 428) != 1) {  // skinned
    return {model, calls.f1};
  }
  const uint32_t stream_a = guest::LoadU32(shape + 400);  // skin_array_a
  const uint32_t stream_b = guest::LoadU32(shape + 404);  // skin_array_b
  const uint32_t skin = guest::LoadU32(shape + 408);
  const uint32_t data_a = stream_a + 16;
  const uint32_t data_b = stream_b + 16;
  const uint32_t type = guest::LoadU32(stream_a + 4);
  if (type == 9 || type == 10) {
    const uint64_t r3 = calls.AllocVertexBuffer(shape64 + 412, guest::LoadU32(stream_a + 12),
                                                0x82595064);
    guest::StoreU32(shape + 416, uint32_t(r3));
    guest::StoreU32(shape + 424, 0);
  } else {
    uint64_t r3 = calls.AllocVertexBuffer(shape64 + 412, guest::LoadU32(stream_a + 12),
                                          0x82595038);
    guest::StoreU32(shape + 416, uint32_t(r3));
    const uint32_t bytes = guest::LoadU32(stream_b + 12);
    if (bytes == 0) {
      guest::StoreU32(shape + 424, 0);
    } else {
      r3 = calls.AllocVertexBuffer(shape64 + 420, bytes, 0x82595050);
      guest::StoreU32(shape + 424, uint32_t(r3));
    }
  }
  // The job record at the frame's +80, in the original's order.
  guest::StoreU32(frame + 80, guest::LoadU32(skin + 8));
  guest::StoreU32(frame + 84, guest::LoadU32(skin + 12));
  const uint32_t bones = guest::LoadU32(skin + 16);
  guest::StoreU32(frame + 92, data_a);
  guest::StoreU32(frame + 88, bones);
  const uint32_t out_a = guest::LoadU32(shape + 416);
  guest::StoreU32(frame + 100, data_b);
  guest::StoreU32(frame + 96, out_a);
  const uint32_t out_b = guest::LoadU32(shape + 424);
  guest::StoreU32(frame + 108, uint32_t(a));
  guest::StoreU32(frame + 112, uint32_t(b));
  guest::StoreU32(frame + 104, out_b);
  guest::StoreU32(frame + 116, guest::LoadU32(skin + 0));
  guest::StoreU32(frame + 120, guest::LoadU32(stream_a + 4));
  guest::StoreU32(frame + 124, guest::LoadU32(stream_b + 4));
  // The original, with the job queue [0x8296B910] set, made a job (the queue's
  // slot 1) skinning on a worker thread and queued its release
  // (Model::QueueJobRelease: command 22 for the replay); here the blend runs
  // in place either way (what it did without a queue), so the vertices are
  // there when our car draws read them (docs/archived_docs/shader-rework.md, step 5).
  const uint64_t r3 = lifted::Call(kSkinBlend, calls.MakeArgs(r1 + 80, a, 0x82595100)).r3;
  guest::StoreU32(skin + 20, 0);
  return {r3, calls.f1};
}

}  // namespace models
