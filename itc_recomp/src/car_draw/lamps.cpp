// The head and tail lights with their camera-facing glows as plain C++
// (docs/functions/car-draw.md: PartsPoints::DrawTailLights and
// DrawHeadlights); see car_draw.h. Built with -ffp-model=strict
// (CMakeLists.txt): the scalar floats as the translated code's doubles
// rounded to single (fused where the original fuses), the one vector add
// with flush-to-zero on as the translation turns it on; the matrix work is
// matrix_math's, noted for frame interpolation as the wrappers note the
// originals' calls.

#include "car_draw/car_draw.h"
#include "cameras/precise_places.h"

#include "base/log.h"
#include "camera_modes/steps.h"
#include "guest.h"
#include "material_passes/material_passes.h"
#include "matrix_math/matrix_math.h"
#include "memory/handles.h"
#include "memory/owner_fields.h"
#include "native/buffers.h"
#include "schema/cameras.h"
#include "schema/car_draw.h"
#include "schema/scene_models.h"

#include <cmath>
#include <cstddef>
#include <cstring>
#include <initializer_list>

namespace car_draw {

using namespace camera_modes::steps;

namespace {

// The guest-order host bytes of [address, address + size) where
// guest::LoadU32 and StoreU32 read and write them as plain bytes (guest
// memory, a blob such as a stack frame: the fresh matrices here are frame
// temporaries), else nullptr. Found once instead of each word's address
// checked and translated.
uint8_t* PlainBytes(uint32_t address, uint32_t size) {
  if (memory::IsHandle(address)) {
    return memory::BlobBytes(address, size);
  }
  return guest::PlainRange(address, size);
}

}  // namespace

// The identity's four rows (vupkd3d of zeros and its shuffles), stored as
// stvx stores them.
void StoreIdentity(uint32_t at) {
  constexpr uint32_t kOneBits = 0x3F800000;
  // The four stvx's 64 bytes from the 16-byte boundary at once, the same
  // bytes (the words in guest order), where they're plain bytes.
  if (uint8_t* p = PlainBytes(at & ~0xFu, 64)) [[likely]] {
    std::memset(p, 0, 64);
    for (uint32_t row = 0; row < 4; row++) {
      guest::StoreU32At(p + 16 * row + 4 * row, kOneBits);
    }
    return;
  }
  for (uint32_t row = 0; row < 4; row++) {
    Stvx(at + 16 * row,
         VectorOf(row == 0 ? kOneBits : 0, row == 1 ? kOneBits : 0, row == 2 ? kOneBits : 0,
                  row == 3 ? kOneBits : 0));
  }
}

// `bytes` from `from` to `to`, doubleword by doubleword in order (ld, std).
void CopyDoublewords(uint32_t to, uint32_t from, uint32_t bytes) {
  // Apart (or the same range), the order doesn't matter: the bytes moved as
  // they are where both are plain bytes. Overlapping, word by word below.
  // (Whole doublewords: the loop's.)
  if (bytes % 8 == 0 &&
      (to == from || uint64_t(to) + bytes <= from || uint64_t(from) + bytes <= to)) {
    if (uint8_t* target = PlainBytes(to, bytes)) [[likely]] {
      if (const uint8_t* source = PlainBytes(from, bytes)) [[likely]] {
        std::memmove(target, source, bytes);
        return;
      }
    }
  }
  for (uint32_t i = 0; i < bytes; i += 8) {
    const uint32_t hi = guest::LoadU32(from + i);
    const uint32_t lo = guest::LoadU32(from + i + 4);
    guest::StoreU32(to + i, hi);
    guest::StoreU32(to + i + 4, lo);
  }
}

// --- The draw block's matrices, typed ---

namespace {

// The block in its scene model (schema::SceneModelData): the model's own
// fields at the block's +8 and +12 (host order), its world (+16: 16 host
// floats) and +628 (a host float); the bytes between the world and +628 (the
// wheels' matrices, no fields) are in guest order. Pinned here: a schema change putting a field there
// stops the build instead of reading it in the wrong order.
constexpr uint32_t kBlockInModel = 4288;
static_assert(offsetof(schema::SceneModelData, draw_enabled) == kBlockInModel + 8);
static_assert(offsetof(schema::SceneModelData, matrix) == kBlockInModel + 16);
static_assert(sizeof(schema::SceneModelData::matrix) == 64);
static_assert(offsetof(schema::SceneModelData, pad_4368) == kBlockInModel + 80);
static_assert(sizeof(schema::SceneModelData::pad_4368) == 548);
static_assert(offsetof(schema::SceneModelData, windows_alpha) == kBlockInModel + 628);
constexpr uint32_t kWorld = 16;
#if defined(ITC_ENHANCED_RENDERING)
constexpr uint32_t kRelative = 832;  // past the block, in the model
static_assert(offsetof(schema::SceneModelData, relative_matrix) == kBlockInModel + kRelative);
#endif
constexpr uint32_t kGuestOrderStart = kWorld + 64;
constexpr uint32_t kGuestOrderEnd = 628;

}  // namespace

BlockMatrices::BlockMatrices(uint32_t block_) : block(block_) {
  if (memory::IsHandle(block_)) {
    if (const auto* model = schema::SceneModel(block_ - kBlockInModel).direct()) {
      bytes = reinterpret_cast<const uint8_t*>(model) + kBlockInModel;
    }
  }
}

// The rest of the block's words: +16 to +79 its world (host order), +0 to +7 and +632 to +735 lie in the scene
// model's padding (guest order), +628 is its windows_alpha (host order).
static_assert(offsetof(schema::SceneModelData, pad_4276) == kBlockInModel - 12);
static_assert(sizeof(schema::SceneModelData::pad_4276) == 20);
static_assert(offsetof(schema::SceneModelData, cockpit_only) == kBlockInModel + 12);
static_assert(offsetof(schema::SceneModelData, pad_4920) == kBlockInModel + 632);
static_assert(sizeof(schema::SceneModelData::pad_4920) == 104);
static_assert(kBlockInModel + 736 == offsetof(schema::SceneModelData, pad_4920) + 104);

uint32_t BlockWord(uint32_t block, uint32_t offset) {
  if (memory::IsHandle(block)) {
    if (const auto* model = schema::SceneModel(block - kBlockInModel).direct()) {
      uint32_t v;
      std::memcpy(&v, reinterpret_cast<const uint8_t*>(model) + kBlockInModel + offset, 4);
      const bool host = offset == 8 || offset == 12 || offset == 628 ||
                        (offset >= kWorld && offset < kGuestOrderStart);
      return host ? v : __builtin_bswap32(v);
    }
  }
  return guest::LoadU32(block + offset);
}

#if defined(ITC_ENHANCED_RENDERING)
uint32_t ActiveMatrix(uint32_t block) {
  return schema::SceneModel(block - kBlockInModel).active_matrix();
}

void SetActiveMatrix(uint32_t model) {
  const schema::SceneModel m(model);
  schema::SceneModelData* d = m.direct();
  if (!draws::camera_relative::PreciseVertices() || !d) {
    m.set_active_matrix(m.matrix_address());
    return;
  }
  d->relative_matrix = draws::camera_relative::Relative(d->matrix, cameras::precise::Main());
  d->active_matrix = m.relative_matrix_address();
}
#endif

void BlockMatrices::Load(uint32_t address, uint32_t out[16]) const {
  const uint32_t offset = address - block;
  bool host = offset == kWorld;
#if defined(ITC_ENHANCED_RENDERING)
  host = host || offset == kRelative;
#endif
  if (bytes && host) {
    std::memcpy(out, bytes + offset, 64);
    return;
  }
  if (bytes && offset >= kGuestOrderStart && offset <= kGuestOrderEnd - 64) {
    for (uint32_t i = 0; i < 16; i++) {
      uint32_t v;
      std::memcpy(&v, bytes + offset + 4 * i, 4);
      out[i] = __builtin_bswap32(v);
    }
    return;
  }
  guest::LoadWords(address, 16, out);
}

namespace {

// The guest-order bytes of the 64-byte matrix at `address` as Load reads
// it: from the block's host bytes, else where matrix_math reads it in place
// (plain memory, a blob such as a stack frame, a scene model's matrix);
// nullptr when only guest::LoadWords reaches it.
const uint8_t* MatrixAt(const BlockMatrices& m, uint32_t address) {
  const uint32_t offset = address - m.block;
  if (m.bytes && offset >= kGuestOrderStart && offset <= kGuestOrderEnd - 64) {
    return m.bytes + offset;
  }
  return matrix_math::MatrixBytes(address, 64);
}

}  // namespace

void MultiplyMatrices(const BlockMatrices& m, uint32_t out, uint32_t a, uint32_t b) {
  // matrix_math's product: each row's vmsum4fp128 with each column of b.
  // All three in guest-order bytes: read and stored as vectors.
  const uint32_t at = out & ~0xFu;
  const uint8_t* pb = MatrixAt(m, b);
  const uint8_t* pa = MatrixAt(m, a);
  uint8_t* po = matrix_math::MatrixBytes(at, 64);
  if (pa && pb && po) [[likely]] {
    matrix_math::MultiplyBytes(po, pa, pb);
    return;
  }
  uint32_t bw[16], aw[16], product[16];
  m.Load(b, bw);
  m.Load(a, aw);
  matrix_math::MultiplyWords(product, aw, bw);
  guest::StoreWords(at, 16, product);
}

void CopyMatrixFrom(const BlockMatrices& m, uint32_t to, uint32_t from) {
  if (to == from || to + 64 <= from || from + 64 <= to) {
    // Both in guest-order bytes: the bytes moved as they are.
    const uint8_t* source = MatrixAt(m, from);
    uint8_t* target = source ? matrix_math::MatrixBytes(to, 64) : nullptr;
    if (target) [[likely]] {
      std::memmove(target, source, 64);
      return;
    }
    uint32_t w[16];
    m.Load(from, w);
    guest::StoreWords(to, 16, w);
    return;
  }
  matrix_math::Copy(to, from);
}

namespace {

using G = schema::CarDrawGlobals;
constexpr uint32_t kOne = 0x82000A30;    // 1.0
constexpr uint32_t kZero = 0x82000A34;   // 0.0
constexpr uint32_t kHalf = 0x82001BE4;   // 0.5
constexpr uint32_t kTwo = 0x820021E8;    // 2.0
constexpr uint32_t kTransposeRotation = 0x820D1CB0;
constexpr uint32_t kSetMaterials = 0x820D3318;
constexpr uint32_t kProjectorMatrices = 0x820D1EB8;
constexpr uint32_t kModelDraw = 0x820D04E8;

uint32_t Load(uint32_t address) {
  return guest::LoadU32(address);
}
uint64_t Load64(uint32_t address) {
  return (uint64_t(Load(address)) << 32) | Load(address + 4);
}
void Store(uint32_t address, uint32_t value) {
  guest::StoreU32(address, value);
}

// The frame `bytes` below `stack`, its back chain written (stwu's).
uint32_t Frame(uint32_t stack, uint32_t bytes) {
  const uint32_t frame = stack - bytes;
  Store(frame, stack);
  return frame;
}

// The block's flag bits (the low word of its +0 doubleword, ld'd each time).
uint32_t Bits(uint32_t block) {
  return BlockWord(block, 4);  // the scene model's bytes, looked up once
}

// [0x826C5104] = !x (cntlzw and the shift): Model::RecordMaterials' cull
// swap flipped around the lamps' glows.
void Flip() {
  G::set_lights_flip(G::lights_flip() == 0 ? 1 : 0);
}

// 1.0 (lfs'd once) into each of the frame's words at `offsets`.
void Ones(uint32_t frame, std::initializer_list<uint32_t> offsets) {
  const double one = Lfs(kOne);
  for (uint32_t at : offsets) {
    Stfs(frame + at, one);
  }
}

simde__m128 Lvx(uint32_t address) {
  const uint32_t at = address & ~0xFu;
  return VectorOf(Load(at), Load(at + 4), Load(at + 8), Load(at + 12));
}

void Identity(uint32_t at) {
  StoreIdentity(at);
}
void Copy(uint32_t to, uint32_t from, uint32_t bytes) {
  CopyDoublewords(to, from, bytes);
}

// An identity built at `at` and copied to `to` (the original's fresh
// matrices).
void FreshIdentity(uint32_t to, uint32_t at) {
  Identity(at);
  Copy(to, at, 64);
}

// Matrix::Multiply and Matrix::Copy, noted as their wrappers note the
// originals' calls returning to `lr`; r3 their out.
Left Multiply(uint32_t out, uint32_t a, uint32_t b, uint32_t lr) {
  matrix_math::Multiply(out, a, b);
  return Left{false, out};
}
Left CopyMatrix(uint32_t to, uint32_t from, uint32_t lr) {
  matrix_math::Copy(to, from);
  return Left{false, to};
}
// The same with the block's matrices (its world) read typed.
Left Multiply(const BlockMatrices& m, uint32_t out, uint32_t a, uint32_t b, uint32_t lr) {
  MultiplyMatrices(m, out, a, b);
  return Left{false, out};
}
Left CopyMatrix(const BlockMatrices& m, uint32_t to, uint32_t from, uint32_t lr) {
  CopyMatrixFrom(m, to, from);
  return Left{false, to};
}

// memcpy (sub_825A7410) from the frame at `sp` returning to `lr`: natively,
// else its original.
void Memcpy(const Calls& calls, uint32_t to, uint32_t from, uint32_t bytes,
            uint32_t sp, uint32_t lr) {
  if (!native::Buffers_Memcpy(to, from, bytes, lr)) {
    calls.memcpy(to, from, bytes, sp, lr);
  }
}

// PartModel::SetPair1002Alpha(the record's model, its shape, the block's
// +636) from `frame`.
Left CoverAlpha(uint32_t record, uint32_t block, uint32_t frame) {
  const double f1 = double(BlockFloat(block, 636));
  const schema::CarPart part(record);
  const OwnedWords words(record);  // the record's owner looked up once
  const uint32_t shape = words.Load(part.shape_address());
  const uint32_t model = words.Load(part.model_address());
  return Left{false, material_passes::SetPair1002Alpha(model, shape, f1, frame)};
}

// Matrix::TransposeRotation(frame + 656, the pass's view): its plain C++
// (r3 its out, left as the call set it), else its original.
Left ViewTransposed(const Calls& calls, uint32_t frame, uint32_t pass,
                    uint32_t lr) {
  const uint32_t out = frame + 656, view = cameras::precise::ActiveView(pass);
  if (material_passes::TransposeRotation(out, view, frame)) {
    return Left{false, out};
  }
  const uint64_t regs[2] = {out, view};
  calls.call(kTransposeRotation, regs, 2, frame, lr);
  return Left{true, 0};
}

// The glow model's color: the -1 shape, category and shared pair (+148,
// +140, +132), the 32 bytes at +304 copied to +96 (memcpy), then
// PartModel::SetMaterials(model, the flags at `flags`, the color at +272).
Left GlowColor(const Calls& calls, uint32_t frame, uint32_t model,
               uint32_t flags, uint32_t memcpy_lr, uint32_t lr) {
  Store(frame + 148, 0xFFFFFFFFu);
  Store(frame + 140, 0xFFFFFFFFu);
  Store(frame + 132, 0xFFFFFFFFu);
  Memcpy(calls, frame + 96, frame + 304, 32, frame, memcpy_lr);
  const uint64_t regs[7] = {Load64(frame + flags),      Load64(frame + flags + 8),
                            Load64(frame + flags + 16), Load64(frame + 272),
                            Load64(frame + 280),        Load64(frame + 288),
                            Load64(frame + 296)};
  std::optional<uint64_t> r3;
  if (material_passes::SetMaterials(model, regs, frame, &r3)) {
    return Left{false, r3 ? *r3 : model};
  }
  const uint64_t all[8] = {model,   regs[0], regs[1], regs[2],
                           regs[3], regs[4], regs[5], regs[6]};
  calls.call(kSetMaterials, all, 8, frame, lr);
  return Left{true, 0};
}

// Projector::Matrices(pass, frame + 1360 (the world's rotation), `scale`,
// frame + 1296, frame + 448 (the node's position), 1, `side`, 1): its
// plain C++, else its original. The answer (0: facing away) and r3.
uint32_t Project(const Calls& calls, uint32_t frame, uint32_t pass, uint32_t scale,
                 uint32_t side, uint32_t lr, Left& left) {
  const material_passes::ProjectorArgs args{pass,        frame + 1360, scale,
                                            frame + 1296, frame + 448,  side};
  if (const auto r3 = material_passes::ProjectorMatrices(args, frame)) {
    left = Left{false, *r3};
    return *r3;
  }
  const uint64_t regs[8] = {pass, frame + 1360, scale, frame + 1296, frame + 448, 1, side, 1};
  const uint64_t r3 = calls.call(kProjectorMatrices, regs, 8, frame, lr);
  left = Left{true, 0};
  return uint32_t(r3);
}

// The unit vector from +384 (the matrix at +336's last row) to the pass's
// eye (+400) at +160 (+172 1.0), an identity at +272 copied to +1232, the
// 1.0 w's at `ones`, +448 += +160 (vaddfp) and +160's 16 bytes copied to
// +1280 (+460 1.0 between). The translation at +1232 draws nothing; the one
// at +448 places the glow, a meter toward the eye.
void TowardEye(uint32_t frame, uint32_t pass,
               std::initializer_list<uint32_t> ones) {
  const double one = Lfs(kOne);
  const cameras::precise::Double3 eye = cameras::precise::ActiveEye(pass);
  double f12 = Lfs(frame + 392);
  double f0 = Fsubs(eye[2], f12);
  f12 = Lfs(frame + 388);
  double f13 = Fsubs(eye[1], f12);
  const double f11 = Lfs(frame + 384);
  f12 = Fsubs(eye[0], f11);
  Stfs(frame + 172, one);
  Identity(frame + 272);
  double length = Fmuls(f0, f0);
  length = Fmadds(f13, f13, length);
  length = Fmadds(f12, f12, length);
  length = Single(std::sqrt(length));
  const double inverse = Fdivs(one, length);
  Stfs(frame + 160, Fmuls(f12, inverse));
  Stfs(frame + 164, Fmuls(f13, inverse));
  Stfs(frame + 168, Fmuls(f0, inverse));
  Copy(frame + 1232, frame + 272, 64);
  Ones(frame, ones);
  {
    FlushToZero ftz;
    Stvx(frame + 448, simde_mm_add_ps(Lvx(frame + 448), Lvx(frame + 160)));
  }
  const uint32_t w0 = Load(frame + 160), w1 = Load(frame + 164);
  const uint32_t w2 = Load(frame + 168), w3 = Load(frame + 172);
  Stfs(frame + 460, one);
  Store(frame + 1280, w0);
  Store(frame + 1284, w1);
  Store(frame + 1288, w2);
  Store(frame + 1292, w3);
}

// Model::Draw(the glow model, the pass's view-projection, frame + 336,
// shape, 0) from `frame`, r24 = `r24` for its recorder's context: its plain
// C++, else its original.
Left GlowDraw(const Calls& calls, uint32_t frame, uint32_t model,
              uint32_t view_projection, uint32_t shape, uint64_t r24, uint32_t lr) {
  const auto draw = ModelDraw(calls, frame, model, view_projection, frame + 336, shape, 0,
                              uint32_t(r24));
  if (!draw) {
    const uint64_t regs[5] = {model, view_projection, frame + 336, shape, 0};
    calls.call_r24(kModelDraw, regs, 5, frame, lr, r24);
    return Left{true, 0};
  }
  if (draw->queued) {
    return Left{true, 0};
  }
  return Left{false, draw->r3};
}

}  // namespace

// --- The tail lights ---

namespace {

// The tail lights' glows' call sites (the parts' and the traffic's), in
// order.
struct TailSites {
  uint32_t view, color_memcpy, color, multiply1, copy1, multiply2, copy2, copy_world,
      memcpy_world, project, multiply3, multiply4, copy3, multiply5, multiply6, copy4, fade_draw,
      draw;
};

constexpr TailSites kPartsTailSites = {
    0x820DFA28, 0x820DFB34, 0x820DFB58, 0x820DFC0C, 0x820DFC18, 0x820DFC50,
    0x820DFC5C, 0x820DFD70, 0x820DFDA8, 0x820DFDCC, 0x820DFED8, 0x820DFEF8,
    0x820DFF04, 0x820DFF24, 0x820DFF44, 0x820DFF50, 0x820DFF9C, 0x820DFFCC};
constexpr TailSites kTrafficTailSites = {
    0x820E5BF8, 0x820E5CF8, 0x820E5D1C, 0x820E5DD0, 0x820E5DDC, 0x820E5E14,
    0x820E5E20, 0x820E5F34, 0x820E5F6C, 0x820E5F90, 0x820E609C, 0x820E60BC,
    0x820E60C8, 0x820E60E8, 0x820E6108, 0x820E6114, 0x820E6160, 0x820E6190};

// What both tail lights' draws do after their lamps (the same code at the
// same frame offsets): the view's transposed rotation, the red color, then
// the glows at nodes 0 to 3 with [0x826C5104] flipped around them. They draw
// glows with bit 0x1 and not 0x20 of the block's bits, the parts' also with
// 0x40 (`any_with_0x40`).
Left TailGlows(const Calls& calls, uint32_t frame, uint32_t group, uint32_t block,
               uint32_t pass, bool any_with_0x40, const TailSites& sites) {
  const uint32_t vp = cameras::precise::ActiveViewProjection(pass), world = ActiveMatrix(block);
  Left left;
  // The 1.0 w's of the view's transposed rotation and of the matrix at +336.
  const double one = Lfs(kOne);
  for (uint32_t at : {668u, 684u, 700u, 716u, 348u}) {
    Stfs(frame + at, one);
  }
  Flip();
  for (uint32_t at : {364u, 380u, 396u, 412u, 428u, 444u, 460u}) {
    Stfs(frame + at, one);
  }
  left = ViewTransposed(calls, frame, pass, sites.view);
  FreshIdentity(frame + 400, frame + 208);
  // The color (1, 0, 0, 1) at +160 (copied to +272) and SetMaterials'
  // flags at +176 (the first field only).
  Stfs(frame + 160, one);
  Stfs(frame + 172, one);
  Stfs(frame + 284, one);
  Stfs(frame + 300, one);
  const double zero = Lfs(kZero);
  Stfs(frame + 164, zero);
  Stfs(frame + 168, zero);
  Stfs(frame + 316, one);
  Store(frame + 196, 0);
  Store(frame + 192, 0);
  Store(frame + 176, 1);
  const uint32_t c0 = Load(frame + 160), c1 = Load(frame + 164);
  const uint32_t c2 = Load(frame + 168), c3 = Load(frame + 172);
  Store(frame + 188, 0);
  Store(frame + 184, 0);
  Store(frame + 180, 0);
  Store(frame + 272, c0);
  Store(frame + 276, c1);
  Store(frame + 280, c2);
  Store(frame + 284, c3);
  const uint32_t bits = Bits(block);
  if ((!any_with_0x40 || (bits & 0x40) == 0) && ((bits & 0x1) == 0 || (bits & 0x20) != 0)) {
    Flip();
    return left;
  }

  // The glows: the scene's glow model in red at the four tl**_0k_ef nodes.
  const schema::CarScene scene = G::scene();
  const uint32_t model = scene.glow_model_address();
  left = GlowColor(calls, frame, model, 176, sites.color_memcpy, sites.color);
  const int32_t shapes = int32_t(scene.glow_model_shapes());
  const double two = Lfs(kTwo);
  const double half = Lfs(kHalf);
  const BlockMatrices blk(block);  // the world read typed
  for (uint32_t node = 0; node < 4; node++) {
    const schema::CarPart record(group + 240 * node);
    // The record's words with its owner (a point block) found once per
    // node: the draws below may run game code.
    const owner_fields::Fields words(record.address, schema::CarPart::kSize);
    if (words.U32(record.model_address()) == 0) {
      continue;
    }
    // The node's position through the block's world, at +384 and +448.
    FreshIdentity(frame + 336, frame + 208);
    const uint64_t p0 = words.Load(record.position_lo_address(), 8),
                   p1 = words.Load(record.position_hi_address(), 8);
    Stfs(frame + 732, one);
    Stfs(frame + 748, one);
    Stfs(frame + 764, one);
    Store(frame + 384, uint32_t(p0 >> 32));
    Store(frame + 388, uint32_t(p0));
    Stfs(frame + 780, one);
    Store(frame + 392, uint32_t(p1 >> 32));
    Store(frame + 396, uint32_t(p1));
    Multiply(blk, frame + 720, frame + 336, world, sites.multiply1);
    CopyMatrix(frame + 336, frame + 720, sites.copy1);
    Ones(frame, {988, 1004, 1020, 1036});
    Copy(frame + 448, frame + 384, 16);
    Multiply(frame + 976, frame + 656, frame + 400, sites.multiply2);
    CopyMatrix(frame + 336, frame + 976, sites.copy2);
    // The scale (+848), the projector's view (+1296) and the world's
    // rotation (+1168, its last row (0, 0, 0, 1), copied to +1360).
    FreshIdentity(frame + 848, frame + 528);
    FreshIdentity(frame + 1296, frame + 464);
    FreshIdentity(frame + 1168, frame + 592);
    left = CopyMatrix(blk, frame + 1168, world, sites.copy_world);
    Stfs(frame + 176, zero);
    Stfs(frame + 180, zero);
    Stfs(frame + 184, zero);
    Stfs(frame + 188, one);
    Copy(frame + 1216, frame + 176, 16);
    Memcpy(calls, frame + 1360, frame + 1168, 64, frame, sites.memcpy_world);
    if (Project(calls, frame, pass, frame + 848, 0, sites.project, left) == 0) {
      continue;
    }
    TowardEye(frame, pass, {924, 940, 956, 972});
    Multiply(frame + 912, frame + 848, frame + 336, sites.multiply3);
    Ones(frame, {1116, 1132, 1148, 1164});
    Multiply(frame + 1104, frame + 912, frame + 1232, sites.multiply4);
    CopyMatrix(frame + 336, frame + 1104, sites.copy3);
    // The world: the scale x the view's transposed rotation x the
    // translation at +400.
    Ones(frame, {1052, 1068, 1084, 1100});
    Multiply(frame + 1040, frame + 848, frame + 656, sites.multiply5);
    Ones(frame, {796, 812, 828, 844});
    Multiply(frame + 784, frame + 1040, frame + 400, sites.multiply6);
    left = CopyMatrix(frame + 336, frame + 784, sites.copy4);
    // Small glows fade: each shape's alpha |s d| x 2.0 first (NaN draws
    // plainly, as the original's bge).
    if (std::fabs(Lfs(frame + 848)) < half) {
      for (int32_t shape = 0; shape < shapes; shape++) {
        const double alpha = Fmuls(std::fabs(Lfs(frame + 848)), two);
        left = Left{false, material_passes::SetAlpha(model, uint32_t(shape), alpha, frame)};
        left = GlowDraw(calls, frame, model, vp, uint32_t(shape), 0, sites.fade_draw);
      }
    } else {
      for (int32_t shape = 0; shape < shapes; shape++) {
        left = GlowDraw(calls, frame, model, vp, uint32_t(shape), 0, sites.draw);
      }
    }
  }
  Flip();
  return left;
}

}  // namespace

Left PartsDrawTailLights(const Calls& calls, uint32_t stack, uint32_t group,
                         uint32_t block, uint32_t pass, uint32_t caller_r24,
                         uint32_t caller_r28) {
  ITC_NATIVE_RUNNING("sub_820DF8B0 PartsPoints::DrawTailLights");
  const uint32_t frame = Frame(stack, kPartsTailLightsFrame);
  const uint32_t vp = cameras::precise::ActiveViewProjection(pass), world = ActiveMatrix(block);
  auto lamp = [&](uint32_t record, uint32_t lr) {
    return PartsDrawRecord(calls, frame, group + record, vp, world, 0, caller_r24,
                           caller_r28, lr);
  };
  // The lamps: on, brake, reversing, the winkers; the cover.
  if (Bits(block) & 0x1) {
    lamp(1920, 0x820DF900);
  }
  if (Bits(block) & 0x8) {
    lamp(2160, 0x820DF928);
  }
  if (Bits(block) & 0x10) {
    lamp(2400, 0x820DF950);
  }
  if (Bits(block) & 0x2) {
    lamp(2640, 0x820DF978);
  }
  if (Bits(block) & 0x4) {
    lamp(2880, 0x820DF9A0);
  }
  CoverAlpha(group + 3120, block, frame);
  lamp(3120, 0x820DF9D0);
  return TailGlows(calls, frame, group, block, pass, true, kPartsTailSites);
}

Left TrafficDrawTailLights(const Calls& calls, uint32_t stack, uint32_t group,
                           uint32_t block, uint32_t pass, uint32_t caller_r24,
                           uint32_t caller_r28) {
  ITC_NATIVE_RUNNING("sub_820E5B08 TrafficPoints::DrawTailLights");
  const uint32_t frame = Frame(stack, kTrafficTailLightsFrame);
  const uint32_t vp = cameras::precise::ActiveViewProjection(pass), world = ActiveMatrix(block);
  auto lamp = [&](uint32_t record, uint32_t lr) {
    return PartsDrawRecord(calls, frame, group + record, vp, world, 0, caller_r24,
                           caller_r28, lr);
  };
  // The lamps: on, brake; the cover (no alpha call).
  if (Bits(block) & 0x1) {
    lamp(2160, 0x820E5B58);
  }
  if (Bits(block) & 0x8) {
    lamp(2400, 0x820E5B80);
  }
  lamp(2640, 0x820E5BA0);
  return TailGlows(calls, frame, group, block, pass, false, kTrafficTailSites);
}

// --- The headlights ---

Left PartsDrawHeadlights(const Calls& calls, uint32_t stack, uint32_t group,
                         uint32_t block, uint32_t pass, uint64_t index, uint64_t sub,
                         uint32_t caller_r24) {
  ITC_NATIVE_RUNNING("sub_820E1690 PartsPoints::DrawHeadlights");
  const uint32_t frame = Frame(stack, kPartsHeadlightsFrame);
  Left left;
  left.r3 = group;
  const schema::PartsPoints points(group);
  if (OwnedWords(group).Load(points.record0_model_address()) == 0) {
    return left;
  }
  // The lamps with the pop-up's matrix (+3120): low, high, the winkers; the
  // cover. r28 is the pass here.
  const uint32_t vp = cameras::precise::ActiveViewProjection(pass), popup = points.headlights_popup_matrix_address();
  auto lamp = [&](uint32_t record, uint32_t lr) {
    return PartsDrawRecord(calls, frame, group + record, vp, popup, 0, caller_r24, pass,
                           lr);
  };
  if (Bits(block) & 0x1) {
    lamp(1680, 0x820E16F4);
  }
  if (Bits(block) & 0x40) {
    lamp(1920, 0x820E171C);
  }
  if (Bits(block) & 0x2) {
    lamp(2160, 0x820E1744);
  }
  if (Bits(block) & 0x4) {
    lamp(2400, 0x820E176C);
  }
  CoverAlpha(group + 2640, block, frame);
  lamp(2640, 0x820E1798);

  const double one = Lfs(kOne);
  for (uint32_t at : {668u, 684u, 700u, 716u, 348u}) {
    Stfs(frame + at, one);
  }
  Flip();
  for (uint32_t at : {364u, 380u, 396u, 412u, 428u, 444u, 460u}) {
    Stfs(frame + at, one);
  }
  ViewTransposed(calls, frame, pass, 0x820E17F0);
  FreshIdentity(frame + 400, frame + 192);
  // SetMaterials' flags at +160 (the first field only) and the color from
  // the table at +256, copied to +272.
  Stfs(frame + 284, one);
  Stfs(frame + 300, one);
  Stfs(frame + 316, one);
  for (uint32_t at : {180u, 176u, 172u, 168u, 164u}) {
    Store(frame + at, 0);
  }
  material_passes::TableVector(frame + 256, uint32_t(index), uint32_t(sub));
  left = Left{false, frame + 256};
  const uint32_t bits = Bits(block);
  const uint64_t c1 = Load64(frame + 256 + 8);
  const uint64_t c0 = Load64(frame + 256);
  Store(frame + 160, 1);
  Store(frame + 272, uint32_t(c0 >> 32));
  Store(frame + 276, uint32_t(c0));
  Store(frame + 280, uint32_t(c1 >> 32));
  Store(frame + 284, uint32_t(c1));
  if ((bits & 0x40) == 0 && ((bits & 0x1) == 0 || (bits & 0x20) != 0)) {
    Flip();
    return left;
  }

  // The glows: the low beams' nodes (records 1 to 4), with the high beams
  // also 5 and 6, each facing the camera; the glows follow the block's
  // world, not the pop-up.
  const schema::CarScene scene = G::scene();
  const uint32_t model = scene.glow_model_address();
  left = GlowColor(calls, frame, model, 160, 0x820E18F0, 0x820E1914);
  const int32_t shapes = int32_t(scene.glow_model_shapes());
  const double zero = Lfs(kZero);
  const uint32_t world = ActiveMatrix(block);
  const BlockMatrices blk(block);  // the world read typed
  for (uint32_t node = 1; node < 7; node++) {
    const schema::CarPart record(group + 240 * node);
    // The record's words with its owner found once per node (as TailGlows).
    const owner_fields::Fields words(record.address, schema::CarPart::kSize);
    if (words.U32(record.model_address()) == 0) {
      continue;
    }
    if (node >= 5 && (Bits(block) & 0x40) == 0) {
      continue;
    }
    FreshIdentity(frame + 336, frame + 192);
    const uint64_t p0 = words.Load(record.position_lo_address(), 8),
                   p1 = words.Load(record.position_hi_address(), 8);
    Stfs(frame + 732, one);
    Stfs(frame + 748, one);
    Stfs(frame + 764, one);
    Store(frame + 384, uint32_t(p0 >> 32));
    Store(frame + 388, uint32_t(p0));
    Stfs(frame + 780, one);
    Store(frame + 392, uint32_t(p1 >> 32));
    Store(frame + 396, uint32_t(p1));
    Multiply(blk, frame + 720, frame + 336, world, 0x820E19D8);
    CopyMatrix(frame + 336, frame + 720, 0x820E19E4);
    Ones(frame, {1052, 1068, 1084, 1100});
    Copy(frame + 448, frame + 384, 16);
    Multiply(frame + 1040, frame + 656, frame + 400, 0x820E1A1C);
    CopyMatrix(frame + 336, frame + 1040, 0x820E1A28);
    // The scale (+1168), the projector's view (+1296) and the world's
    // rotation (+1104, its last row (0, 0, 0, 1), copied to +1360).
    FreshIdentity(frame + 1168, frame + 464);
    FreshIdentity(frame + 1296, frame + 528);
    FreshIdentity(frame + 1104, frame + 592);
    left = CopyMatrix(blk, frame + 1104, world, 0x820E1B3C);
    Stfs(frame + 256, zero);
    Stfs(frame + 260, zero);
    Stfs(frame + 264, zero);
    Stfs(frame + 268, one);
    Copy(frame + 1152, frame + 256, 16);
    Memcpy(calls, frame + 1360, frame + 1104, 64, frame, 0x820E1B74);
    if (Project(calls, frame, pass, frame + 1168, 1, 0x820E1B98, left) == 0) {
      continue;
    }
    TowardEye(frame, pass, {988, 1004, 1020, 1036});
    Multiply(frame + 976, frame + 1168, frame + 336, 0x820E1CA4);
    Ones(frame, {860, 876, 892, 908});
    Multiply(frame + 848, frame + 976, frame + 1232, 0x820E1CC4);
    CopyMatrix(frame + 336, frame + 848, 0x820E1CD0);
    Ones(frame, {924, 940, 956, 972});
    Multiply(frame + 912, frame + 1168, frame + 656, 0x820E1CF0);
    Ones(frame, {796, 812, 828, 844});
    Multiply(frame + 784, frame + 912, frame + 400, 0x820E1D10);
    left = CopyMatrix(frame + 336, frame + 784, 0x820E1D1C);
    for (int32_t shape = 0; shape < shapes; shape++) {
      left = GlowDraw(calls, frame, model, vp, uint32_t(shape), 0xFFFFFFFF826C0000ull,
                      0x820E1D40);
    }
  }
  Flip();
  return left;
}

// --- The traffic's headlights ---

Left TrafficDrawHeadlights(const Calls& calls, uint32_t stack, uint32_t group,
                           uint32_t block, uint32_t pass, uint32_t caller_r24,
                           uint32_t caller_r28) {
  ITC_NATIVE_RUNNING("sub_820E61D8 TrafficPoints::DrawHeadlights");
  const uint32_t frame = Frame(stack, kTrafficHeadlightsFrame);
  const uint32_t vp = cameras::precise::ActiveViewProjection(pass), world = ActiveMatrix(block);
  // hl00add_low with bit 0x1 (r28 the caller's), then the cover with its
  // alpha (r28 the block's world from here on).
  if (Bits(block) & 0x1) {
    PartsDrawRecord(calls, frame, group + 1200, vp, world, 0, caller_r24, caller_r28,
                    0x820E6228);
  }
  CoverAlpha(group + 1440, block, frame);
  PartsDrawRecord(calls, frame, group + 1440, vp, world, 0, caller_r24, world, 0x820E6258);

  const double one = Lfs(kOne);
  for (uint32_t at : {668u, 684u, 700u, 716u, 348u}) {
    Stfs(frame + at, one);
  }
  Flip();
  for (uint32_t at : {364u, 380u, 396u, 412u, 428u, 444u, 460u}) {
    Stfs(frame + at, one);
  }
  Left left = ViewTransposed(calls, frame, pass, 0x820E62B0);
  FreshIdentity(frame + 400, frame + 208);
  // The color (1, 1, 1, 1) at +160 (copied to +272) and SetMaterials' flags
  // at +176 (the first field only).
  for (uint32_t at : {160u, 164u, 168u, 172u, 284u}) {
    Stfs(frame + at, one);
  }
  Store(frame + 176, 1);
  const uint32_t bits = Bits(block);
  const uint64_t c0 = Load64(frame + 160);
  Stfs(frame + 300, one);
  const uint64_t c1 = Load64(frame + 168);
  Stfs(frame + 316, one);
  Store(frame + 196, 0);
  Store(frame + 192, 0);
  Store(frame + 272, uint32_t(c0 >> 32));
  Store(frame + 276, uint32_t(c0));
  Store(frame + 188, 0);
  Store(frame + 184, 0);
  Store(frame + 180, 0);
  Store(frame + 280, uint32_t(c1 >> 32));
  Store(frame + 284, uint32_t(c1));
  if ((bits & 0x1) == 0 || (bits & 0x20) != 0) {
    Flip();
    return left;
  }

  // The glows: the scene's glow model in white at nodes 0 to 3, each facing
  // the camera, with the block's world.
  const schema::CarScene scene = G::scene();
  const uint32_t model = scene.glow_model_address();
  left = GlowColor(calls, frame, model, 176, 0x820E63A8, 0x820E63CC);
  const int32_t shapes = int32_t(scene.glow_model_shapes());
  const double zero = Lfs(kZero);
  const BlockMatrices blk(block);  // the world read typed
  for (uint32_t node = 0; node < 4; node++) {
    const schema::CarPart record(group + 240 * node);
    if (OwnedWords(record.address).Load(record.model_address()) == 0) {
      continue;
    }
    FreshIdentity(frame + 336, frame + 208);
    const uint64_t p0 = record.position_lo(), p1 = record.position_hi();
    Stfs(frame + 732, one);
    Stfs(frame + 748, one);
    Stfs(frame + 764, one);
    Store(frame + 384, uint32_t(p0 >> 32));
    Store(frame + 388, uint32_t(p0));
    Stfs(frame + 780, one);
    Store(frame + 392, uint32_t(p1 >> 32));
    Store(frame + 396, uint32_t(p1));
    Multiply(blk, frame + 720, frame + 336, world, 0x820E6478);
    CopyMatrix(frame + 336, frame + 720, 0x820E6484);
    Ones(frame, {1052, 1068, 1084, 1100});
    Copy(frame + 448, frame + 384, 16);
    Multiply(frame + 1040, frame + 656, frame + 400, 0x820E64BC);
    CopyMatrix(frame + 336, frame + 1040, 0x820E64C8);
    // The scale (+1168), the projector's view (+1296) and the world's
    // rotation (+1104, its last row (0, 0, 0, 1), copied to +1360).
    FreshIdentity(frame + 1168, frame + 528);
    FreshIdentity(frame + 1296, frame + 464);
    FreshIdentity(frame + 1104, frame + 592);
    left = CopyMatrix(blk, frame + 1104, world, 0x820E65DC);
    Stfs(frame + 176, zero);
    Stfs(frame + 180, zero);
    Stfs(frame + 184, zero);
    Stfs(frame + 188, one);
    Copy(frame + 1152, frame + 176, 16);
    Memcpy(calls, frame + 1360, frame + 1104, 64, frame, 0x820E6614);
    if (Project(calls, frame, pass, frame + 1168, 1, 0x820E6638, left) == 0) {
      continue;
    }
    TowardEye(frame, pass, {988, 1004, 1020, 1036});
    Multiply(frame + 976, frame + 1168, frame + 336, 0x820E6744);
    Ones(frame, {860, 876, 892, 908});
    Multiply(frame + 848, frame + 976, frame + 1232, 0x820E6764);
    CopyMatrix(frame + 336, frame + 848, 0x820E6770);
    Ones(frame, {924, 940, 956, 972});
    Multiply(frame + 912, frame + 1168, frame + 656, 0x820E6790);
    Ones(frame, {796, 812, 828, 844});
    Multiply(frame + 784, frame + 912, frame + 400, 0x820E67B0);
    left = CopyMatrix(frame + 336, frame + 784, 0x820E67BC);
    for (int32_t shape = 0; shape < shapes; shape++) {
      left = GlowDraw(calls, frame, model, vp, uint32_t(shape), 0, 0x820E67E0);
    }
  }
  Flip();
  return left;
}

}  // namespace car_draw
