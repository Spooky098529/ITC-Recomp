// The model draws (into our lists, src/draws/) and the visibility test as
// plain C++
// (docs/functions/scenery-lists.md); see scenery_lists.h. Built with
// -ffp-model=strict and -ffp-contract=off (CMakeLists.txt): the vector
// unit's work as the translation does it (SSE vectors with word 0 in the top
// lane, flush-to-zero on), the scalar work as its doubles rounded to single.

#include "draws/cars/cars.h"
#include "draws/course_draws.h"
#include "draws/course_frame.h"
#include "draws/course_meshes.h"
#include "draws/draws.h"
#include "draws/shadows/shadows.h"
#include "draws/test_draw.h"
#include "scenery_lists/scenery_lists.h"
#include "scenery_lists/batches.h"

#include "base/flags.h"
#include "base/int_hash.h"
#include "base/log.h"
#include "debug/tick_parts.h"
#include "guest.h"
#include "c_runtime/strings.h"
#include "cameras/precise_places.h"
#include "car_physics/car_physics.h"
#include "matrix_math/matrix_math.h"
#include "memory/owner_fields.h"
#include "models/model.h"
#include "models/texture_provider.h"
#include "memory/heap.h"
#include "native/shaders.h"
#include "native/state.h"
#include "native/texture_layers.h"
#include "schema/device_shaders.h"
#include "schema/material_passes.h"
#include "schema/models.h"
#include "schema/scenery_lists.h"
#include "schema/sprites.h"
#include "vehicle_accessors/vectors.h"

#include "base/float_mode.h"
#include <simde/x86/sse4.1.h>

#include <algorithm>
#include <bit>
#include <map>
#include <optional>
#include <tuple>
#include <unordered_map>
#include <cstdlib>
#include <cstring>
#if defined(ITC_ENHANCED_RENDERING)
#include "vr/vr.h"
#endif

ITC_FLAG_BOOL(course_kept_draws, true, "ITC",
              "Keep each course shape's finished draws, made once, and patch per pass only "
              "what the game changes (animated textures, scrolled texture offsets, the pass's "
              "blocks; docs/draws.md, Kept draws)");
ITC_FLAG_BOOL(course_kept_draws_check, false, "ITC",
              "A debugging aid for the kept course draws: each kept shape's draws also made "
              "again the old way and compared (mismatches logged; the kept ones drawn)");

ITC_FLAG_BOOL(car_kept_draws, true, "ITC",
              "Keep what a car part's materials hold from their load on, and read per draw only "
              "what the game changes (docs/draws.md, Kept car draws)");
ITC_FLAG_BOOL(car_kept_draws_check, false, "ITC",
              "A debugging aid for the kept car draws: each part's materials also read the old "
              "way and compared (mismatches logged; the kept ones drawn)");

namespace scenery_lists {

namespace {

using Fpscr = ::base::FloatMode;
using G = schema::SceneryListsGlobals;
// Other areas' views the draws read (models.md, material-passes.md).
using ModelView = schema::Model;
using Shape = schema::ModelShape;
using Record = schema::MaterialRecord;

// The texture provider's slots for one recording's calls from one frame.
// Call: a call of the slot `function` (args: the provider, the slot, the
// index) with `lr`: its plain C++ where it's the game's slots 5 to 7
// (models::CallXprTexture, as its adapter runs it: its own guest calls from
// its 96-byte frame below `frame`, the back chain written first), else the
// guest call; its inner guest call (the models::ProviderCallRef
// CallXprTexture takes) a reference to this object's Inner, no
// std::function made (2026-12-06: it was built once a recording). `flush()`
// runs before any guest call: the plain C++ only reads the provider and its
// XPR.
//
// XprTexture: the same call of slot 5 or 6 answered by the provider's host
// copy (models::ProviderAt, 2026-12-14: asked once for a provider and again
// only for another one or after a guest call, then a plain load a texture;
// no vtable word read, no byte swap), the slot's target read and Call made
// only where the copy can't answer (null: --native_models off, the vtable
// not the game's, ...). ProviderAt checked that the vtable's slots 5 and 6
// are sub_825941D0, so the answer is CallXprTexture's.
template <typename FlushFn>
class ProviderSlots {
 public:
  ProviderSlots(const DrawCalls& calls, uint32_t frame, FlushFn flush)
      : calls_(calls), frame_(frame), flush_(flush) {}
  ProviderSlots(const ProviderSlots&) = delete;
  ProviderSlots& operator=(const ProviderSlots&) = delete;

  uint32_t Call(uint32_t function, const uint32_t (&args)[3], uint32_t lr) {
    if (function == models::kTextureProviderXprTexture) {
      const auto inner = [this](uint32_t target, uint32_t frame, uint32_t inner_lr,
                                uint64_t r3, uint64_t r4) -> uint64_t {
        return Inner(target, frame, inner_lr, r3, r4);
      };
      const auto direct =
          models::CallXprTexture(function, args[0], args[1], args[2], frame_, inner);
      if (direct) {
        return uint32_t(*direct);
      }
    }
    Flush();
    return calls_.call(calls_.user, function, args, 3, frame_, lr);
  }

  // `function_of()` gives the slot's target (the vtable's +20 or +24 on
  // args[0]), read only where the copy can't answer.
  template <typename FunctionOf>
  [[gnu::always_inline]] uint32_t XprTexture(const uint32_t (&args)[3], uint32_t lr,
                                            FunctionOf&& function_of) {
    if (const models::Provider* p = Copy(args[0])) [[likely]] {
      return uint32_t(p->GetXprTexture(args[1], args[2]));
    }
    return Call(function_of(), args, lr);
  }

  // Before any guest call the recorder makes itself (a draw hook, the render
  // target): `flush()`, and the provider's copy asked for again after it
  // (the call may store to the provider's words).
  void Flush() {
    flush_();
    Forget();
  }
  // The copy asked for again at the next texture: for a guest call the
  // recorder flushes on its own (its ListCursor and this, as RecordShape's
  // draw hook).
  void Forget() { copy_known_ = false; }

 private:
  // The provider's inner guest call (r3, r4) from `inner` with `inner_lr`.
  uint64_t Inner(uint32_t target, uint32_t inner, uint32_t inner_lr, uint64_t r3,
                 uint64_t r4) {
    Flush();
    guest::StoreU32(inner, frame_);
    const uint32_t inner_args[2] = {uint32_t(r3), uint32_t(r4)};
    return calls_.call(calls_.user, target, inner_args, 2, inner, inner_lr);
  }

  // The copy of `provider` (null kept too: the old path then, as exact).
  [[gnu::always_inline]] const models::Provider* Copy(uint32_t provider) {
    if (!copy_known_ || provider != copy_provider_) [[unlikely]] {
      copy_ = models::ProviderAt(provider);
      copy_provider_ = provider;
      copy_known_ = true;
    }
    return copy_;
  }

  const DrawCalls& calls_;
  uint32_t frame_;
  FlushFn flush_;
  const models::Provider* copy_ = nullptr;
  uint32_t copy_provider_ = 0;
  bool copy_known_ = false;
};

// A texture provider's vtable word (its +0) as the view reads it, read again
// only for another provider or once game code may have run (Forget, beside
// each ListCursor::Flush before a guest call): the scenery's providers are
// mostly embedded in host owners, where each read is a lookup through the
// owner's layout, and the recorders read it once a texture. Native code in
// between (the provider's slots' and the XPR's plain C++, the animation
// frames) only reads.
class ProviderVtable {
 public:
  uint32_t Of(uint32_t provider) {
    if (!known_ || provider != provider_) {
      vtable_ = schema::TextureProvider(provider).vtable().address;
      provider_ = provider;
      known_ = true;
    }
    return vtable_;
  }
  void Forget() { known_ = false; }

 private:
  uint32_t provider_ = 0;
  uint32_t vtable_ = 0;
  bool known_ = false;
};

// Model::IsShapeVisible's matrix call's return address in the original (for
// the interpolation's notes).
constexpr uint32_t kVisibleMultiplyReturn = 0x8259522C;

// Flush-to-zero on while alive (the vector unit's mode), put back after.
class FlushToZero {
 public:
  FlushToZero() : csr_(Fpscr::getcsr()) { Fpscr::setcsr(csr_ | uint32_t(Fpscr::FlushMask)); }
  ~FlushToZero() { Fpscr::setcsr(csr_); }

 private:
  uint32_t csr_;
};

// Vectors as the translated code holds them: word 0 in the top lane. The
// four words read as one range (guest::LoadWords: a blob's or host object's
// looked up once, not word by word).
simde__m128 VectorOfWords(const uint32_t* w) {
  return simde_mm_castsi128_ps(simde_mm_set_epi32(int32_t(w[0]), int32_t(w[1]),
                                                  int32_t(w[2]), int32_t(w[3])));
}
simde__m128 VectorAt(uint32_t address) {
  uint32_t w[4];
  guest::LoadWords(address, 4, w);
  return VectorOfWords(w);
}
// VectorOfWords of the four guest-order words at host `p`: word 0 in the top
// lane, each word's bytes reversed, is all 16 bytes reversed, done in a
// register (the same bits) rather than word by word through memory.
simde__m128 VectorAtBytes(const uint8_t* p) {
  simde__m128i v = simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(p));
#if defined(__SSSE3__)
  v = simde_mm_shuffle_epi8(
      v, simde_mm_setr_epi8(15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0));
#else
  // SSE2 alone (itc-compat): each 16-bit half's bytes exchanged, the halves
  // reversed in each 64-bit half, then the two 64-bit halves swapped.
  v = simde_mm_or_si128(simde_mm_slli_epi16(v, 8), simde_mm_srli_epi16(v, 8));
  v = simde_mm_shufflelo_epi16(v, SIMDE_MM_SHUFFLE(0, 1, 2, 3));
  v = simde_mm_shufflehi_epi16(v, SIMDE_MM_SHUFFLE(0, 1, 2, 3));
  v = simde_mm_shuffle_epi32(v, SIMDE_MM_SHUFFLE(1, 0, 3, 2));
#endif
  return simde_mm_castsi128_ps(v);
}
// `count` guest-order words at host `p` into `out` in the host's order (four
// at a time in a register, guest::SwapWords, then the rest), as a LoadAt
// each would give them.
void LoadRunAt(const uint8_t* p, uint32_t count, uint32_t* out) {
  uint32_t i = guest::SwapWords(p, reinterpret_cast<uint8_t*>(out), count);
  for (; i < count; i++) {
    uint32_t v;
    std::memcpy(&v, p + 4 * i, 4);
    out[i] = __builtin_bswap32(v);
  }
}
// The vector's four words in the translated code's order (word 0 from the
// top lane): the lanes reversed in the register, then one store.
void WordsOf(simde__m128 v, uint32_t* out) {
  simde_mm_storeu_si128(reinterpret_cast<simde__m128i*>(out),
                        simde_mm_shuffle_epi32(simde_mm_castps_si128(v),
                                               SIMDE_MM_SHUFFLE(0, 1, 2, 3)));
}
simde__m128 Hi(simde__m128 a, simde__m128 b) {
  return simde_mm_castsi128_ps(
      simde_mm_unpackhi_epi32(simde_mm_castps_si128(a), simde_mm_castps_si128(b)));
}
simde__m128 Lo(simde__m128 a, simde__m128 b) {
  return simde_mm_castsi128_ps(
      simde_mm_unpacklo_epi32(simde_mm_castps_si128(a), simde_mm_castps_si128(b)));
}

float AsFloat(uint32_t bits) {
  return std::bit_cast<float>(bits);
}
double Lfs(uint32_t address) {
  return double(guest::LoadFloat(address));
}
// A word at a host pointer in the guest's order.
uint32_t LoadAt(const uint8_t* p) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  return __builtin_bswap32(v);
}
// The host bytes of [address, address + size) in the calling thread's stack
// (the recorders' frames: its span checked inline, without PlainRange's
// heap, image and physical checks and its out-of-line blob search), else
// as PlainRange gives them.
uint8_t* FrameRange(uint32_t address, uint32_t size) {
  if (uint8_t* p = memory::StackBytes(address, size)) [[likely]] {
    return p;
  }
  return guest::PlainRange(address, size);
}
// The host bytes of [address, address + size) when plain, as PlainRange
// gives them, a blob's (the model files' shapes, records and tables) found
// first through the blobs' table inline rather than PlainRange's heap,
// image and physical checks and its out-of-line search. Inlined: called once
// a shape, a record and a texture's color (~0.4% of the main thread as a
// call of its own on itc-compat.exe).
[[gnu::always_inline]] inline uint8_t* DataRange(uint32_t address, uint32_t size) {
  if (memory::IsHandle(address)) {
    if (uint8_t* p = memory::BlobBytes(address, size)) [[likely]] {
      return p;
    }
  }
  return guest::PlainRange(address, size);
}
// `count` (up to 32) words from `address` as guest::LoadWords reads them,
// through DataRange.
[[gnu::always_inline]] inline void LoadDataWords(uint32_t address, uint32_t count, uint32_t* out) {
  if (const uint8_t* p = DataRange(address, 4 * count)) [[likely]] {
    LoadRunAt(p, count, out);
    return;
  }
  guest::LoadWords(address, count, out);
}
// `count` (up to 32) words of an object that may live in a host owner's
// bytes (a part model in the car parts', interior's, cockpit's or wheels'
// host objects), each as guest::LoadU32 gives it, as guest::LoadWords
// reads them: a handle's blob bytes inline, else its object's words through
// memory::LoadHandleWords at once, without LoadWords' out-of-line plain
// range search and stack check first (the stack is a blob: BlobBytes finds
// it); anything else, or a range LoadHandleWords declines, as LoadWords.
//
// A typed host object's range LoadHandleWords reads directly (each word a
// lone 4-byte field, in the host's order, or four bytes no field covers, in
// the guest's) is read here in place, from what the first LoadHandleWords of
// the same (type, offset in the element, count) left in RangeWordsEntry (2026-12-06): the
// same words, without its second blob lookup, the raw access's note, the
// layout's table and the per-word checks on each of the part models' reads.
// The first read of each goes through LoadHandleWords, which notes the raw
// access (logged once per type and offset) as before; with
// --log_raw_accesses (counted on every access) every read does.
struct RangeWordsEntry {
  const char* type = nullptr;
  const memory::Layout* layout = nullptr;
  // Into its element (an array's: the layout's offset). Not the offset into
  // the array: the part models' hundreds of elements share an entry (keyed
  // by it they evicted each other).
  uint32_t inside = 0;
  uint32_t count = 0;   // 0: an empty entry
  bool direct = false;  // false: LoadHandleWords' overlay or word-by-word path
  uint32_t host = 0;    // the words in the host's order (bit i: word i)
};
constexpr uint32_t kRangeWordsBits = 8;
thread_local RangeWordsEntry t_range_words[1u << kRangeWordsBits];

// How LoadHandleWords reads [inside, inside + 4 x count) of an element of
// `layout` (memory::host_copy.cpp's ExactTable, from the layout's fields):
// directly when each word is covered by no field or by one 4-byte field
// alone starting at it; `*host` marks the latter.
bool RangeWordsDirect(const memory::Layout& layout, uint32_t inside, uint32_t count,
                      uint32_t* host) {
  *host = 0;
  for (uint32_t i = 0; i < count; i++) {
    const uint32_t b = inside + 4 * i;
    uint32_t n = 0;
    bool lone = false;
    for (uint32_t k = 0; k < layout.count; k++) {
      const memory::LayoutField& f = layout.fields[k];
      if (f.offset < b + 4 && f.offset + f.width > b) {
        n++;
        lone = f.offset == b && f.width == 4;
      }
    }
    if (n == 1 && lone) {
      *host |= 1u << i;
    } else if (n != 0) {
      return false;
    }
  }
  return true;
}

void ObjectWordsAt(uint32_t address, uint32_t count, uint32_t* out) {
  if (memory::IsHandle(address)) {
    if (const uint8_t* p = memory::BlobBytes(address, 4 * count)) {
      LoadRunAt(p, count, out);
      return;
    }
    static const bool raw_logging = memory::RawAccessLogging();
    memory::HandleInfo info;
    if (!raw_logging && count != 0 && count <= 32 && memory::DescribeHandle(address, &info) &&
        info.layout && uint64_t(info.offset) + 4 * count <= info.size) [[likely]] {
      const uint32_t inside =
          info.offset < info.element ? info.offset : info.offset % info.element;
      if (inside + 4 * count <= info.element) {
        const uint64_t key = (uint64_t(reinterpret_cast<uintptr_t>(info.layout)) ^
                              (uint64_t(inside) << 32) ^ (uint64_t(count) << 26)) *
                             0x9E3779B97F4A7C15ull;
        RangeWordsEntry& e = t_range_words[key >> (64 - kRangeWordsBits)];
        if (e.count == count && e.inside == inside &&
            e.layout == info.layout && e.type == info.type) [[likely]] {
          if (e.direct) {
            const uint8_t* q = static_cast<const uint8_t*>(info.object) + info.offset;
            for (uint32_t i = 0; i < count; i++) {
              uint32_t v;
              std::memcpy(&v, q + 4 * i, 4);
              out[i] = (e.host >> i) & 1 ? v : __builtin_bswap32(v);
            }
            return;
          }
        } else {
          uint32_t host = 0;
          const bool direct = RangeWordsDirect(*info.layout, inside, count, &host);
          e = {info.type, info.layout, inside, count, direct, host};
        }
      }
    }
    if (memory::LoadHandleWords(address, count, out)) {
      return;
    }
  }
  guest::LoadWords(address, count, out);
}
uint32_t ObjectWordAt(uint32_t address) {
  uint32_t w;
  ObjectWordsAt(address, 1, &w);
  return w;
}
// lfs then stfs.
void CopyFloat(uint32_t to, uint32_t from) {
  guest::StoreFloat(to, float(Lfs(from)));
}
// Word for word; each run of up to 32 words read, then written, as one range
// (guest::LoadWords and StoreWords). The callers' ranges never overlap.
// Both ranges plain and apart: the bytes copied as they are, which is what a
// word loaded (swapped to the host's order) and stored (swapped back)
// leaves. 360-order memory to 360-order memory only (the draws' stack
// frames).
void CopyWords(uint32_t to, uint32_t from, uint32_t words) {
  const size_t bytes = 4 * size_t(words);
  if (const uint8_t* in = guest::PlainRange(from, uint32_t(bytes))) [[likely]] {
    if (uint8_t* out = guest::PlainRange(to, uint32_t(bytes))) [[likely]] {
      const uintptr_t a = reinterpret_cast<uintptr_t>(in), b = reinterpret_cast<uintptr_t>(out);
      if (a + bytes <= b || b + bytes <= a) [[likely]] {
        std::memcpy(out, in, bytes);
        return;
      }
    }
  }
  uint32_t w[32];
  for (uint32_t done = 0; done < words;) {
    const uint32_t n = std::min<uint32_t>(words - done, 32);
    guest::LoadWords(from + 4 * done, n, w);
    guest::StoreWords(to + 4 * done, n, w);
    done += n;
  }
}

// The 360-order matrix at `address` (any memory) as a host matrix: its 16
// words as guest::LoadWords gives them.
vector_library::Mat4 MatrixAt(uint32_t address) {
  uint32_t w[16];
  guest::LoadWords(address, 16, w);
  vector_library::Mat4 m;
  std::memcpy(&m, w, sizeof(m));
  return m;
}

// A shape our draws can't draw (a material refused: none in play, logged
// by the gather's counts): not drawn, logged (the first few). r3 0, nothing
// queued.
template <typename Draw>
Draw NotDrawn(const char* who, uint32_t model, uint32_t shape) {
  static int logged = 0;
  if (logged++ < 10) {
    ITC_LOG_ERROR("{}: model {:08X} shape {} not drawn (a material our draws refuse)", who,
                  model, shape);
  }
  Draw draw;
  draw.r3 = 0;
  return draw;
}

// The normalize loop: `count` vectors at `in` (360-order bytes: the image's
// light vectors) into `to` (host order), x, y, z (and w) times the
// reciprocal square root of x² + y² + z², refined once; a zero length gives
// the dot product (SceneLights::RecordDirections' steps).
void NormalizeVectors(uint32_t count, const uint8_t* in, uint8_t* to) {
  FlushToZero ftz;
  const simde__m128 half = simde_mm_mul_ps(
      simde_mm_cvtepi32_ps(simde_mm_set1_epi32(1)), simde_mm_castsi128_ps(simde_mm_set1_epi32(0x3F000000)));
  const simde__m128 zero = simde_mm_castsi128_ps(simde_mm_set1_epi32(0));
  for (uint32_t i = 0; i < count; i++) {
    const uint32_t in_words[4] = {LoadAt(in + 16 * i), LoadAt(in + 16 * i + 4),
                                  LoadAt(in + 16 * i + 8), LoadAt(in + 16 * i + 12)};
    const simde__m128 v = VectorOfWords(in_words);
    const simde__m128 dot = simde_mm_dp_ps(v, v, 0xEF);
    simde__m128 estimate = simde_mm_div_ps(simde_mm_set1_ps(1), simde_mm_sqrt_ps(dot));
    const simde__m128 half_dot = simde_mm_mul_ps(dot, half);
    const simde__m128 is_zero = simde_mm_cmpeq_ps(dot, zero);
    const simde__m128 square = simde_mm_mul_ps(estimate, estimate);
    const simde__m128 step = simde_mm_xor_ps(
        simde_mm_sub_ps(simde_mm_mul_ps(half_dot, square), half),
        simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000))));
    estimate = simde_mm_add_ps(simde_mm_mul_ps(estimate, step), estimate);
    const simde__m128 scaled = simde_mm_mul_ps(v, estimate);
    const simde__m128i result = simde_mm_or_si128(
        simde_mm_andnot_si128(simde_mm_castps_si128(is_zero), simde_mm_castps_si128(scaled)),
        simde_mm_and_si128(simde_mm_castps_si128(is_zero), simde_mm_castps_si128(dot)));
    // The result's words in host order.
    uint32_t w[4];
    WordsOf(simde_mm_castsi128_ps(result), w);
    std::memcpy(to + 16 * i, w, 16);
  }
}

// The product's four rows (as the translation loads them) made the columns
// the corners are dotted with, as Model::IsShapeVisible shuffles them.
void VisibleColumns(simde__m128 v11, simde__m128 v9, simde__m128 v12, simde__m128 v10a,
                    simde__m128 c[4]) {
  const simde__m128 v0 = Hi(v12, v11);
  v12 = Lo(v12, v11);
  v11 = Lo(v10a, v9);
  const simde__m128 v13 = Hi(v10a, v9);
  c[1] = Hi(v11, v12);  // c8
  c[3] = Hi(v13, v0);   // c10
  c[2] = Lo(v13, v0);   // c9
  c[0] = Lo(v11, v12);  // c7
}

uint32_t CornersVisible(uint32_t shapes, uint32_t shape, const simde__m128 c[4]);

// Model::IsShapeVisible's body from the model's +40 (`shapes`), which the
// draws here read with the model's other words at once (ModelWords).
uint32_t ShapeVisible(uint32_t shapes, uint32_t view_projection, uint32_t world,
                      uint32_t shape, uint32_t product) {
  ITC_NATIVE_RUNNING("sub_825951E0 Model::IsShapeVisible");
  const double one = Lfs(G::one_address());
  // The product (the caller's stack frame) translated once for the w stores
  // and the 16 words read back: the stack's bytes stay where they are across
  // the multiply.
  uint8_t* const pp = FrameRange(product, 64);
  // The original's w stores before the multiply (overwritten by it).
  for (uint32_t offset : {12u, 28u, 44u, 60u}) {
    if (pp) [[likely]] {
      guest::StoreU32At(pp + offset, std::bit_cast<uint32_t>(float(one)));
    } else {
      guest::StoreFloat(product + offset, float(one));
    }
  }
  matrix_math::Multiply(product, world, view_projection, {product, world, view_projection},
                        kVisibleMultiplyReturn);
  // The product's columns, as the translation transposes it: its four rows
  // straight from the frame's bytes (each a register's load and byte
  // reversal), else its 16 words read as one range.
  simde__m128 v12, v9, v11, v10a;
  if (pp) [[likely]] {
    v11 = VectorAtBytes(pp + 0);
    v9 = VectorAtBytes(pp + 16);
    v12 = VectorAtBytes(pp + 32);
    v10a = VectorAtBytes(pp + 48);
  } else {
    uint32_t pw[16];
    guest::LoadWords(product, 16, pw);
    v11 = VectorOfWords(pw + 0);
    v9 = VectorOfWords(pw + 4);
    v12 = VectorOfWords(pw + 8);
    v10a = VectorOfWords(pw + 12);
  }
  simde__m128 c[4];
  VisibleColumns(v11, v9, v12, v10a, c);
  return CornersVisible(shapes, shape, c);
}

// The visibility test's constants (one, the view's sides, -1, 0: image
// constants nothing writes), each in all four lanes, read once.
struct VisibleConstants {
  simde__m128 one, left, right, minus_one, zero;
};
const VisibleConstants& Constants() {
  static const VisibleConstants k = [] {
    VisibleConstants v;
    v.one = simde_mm_set1_ps(guest::LoadFloat(G::one_address()));
    v.left = simde_mm_set1_ps(guest::LoadFloat(G::visible_left_address()));
    v.right = simde_mm_set1_ps(guest::LoadFloat(G::visible_right_address()));
    v.minus_one = simde_mm_set1_ps(guest::LoadFloat(G::minus_one_address()));
    v.zero = simde_mm_set1_ps(guest::LoadFloat(G::zero_address()));
    return v;
  }();
  return k;
}

// Lane `k` of `v` in all four lanes.
template <int k>
simde__m128 Splat(simde__m128 v) {
  return simde_mm_shuffle_ps(v, v, SIMDE_MM_SHUFFLE(k, k, k, k));
}

// The rest of Model::IsShapeVisible: the shape's eight corners times the
// product's columns `c` (c7 to c10), divided by their w and counted against
// the view's sides.
//
// Four corners at a time: each batch's corners transposed (lane i corner i's
// component k), so a column's dot product with the four is lane by lane
// (p3 c3 + p2 c2) + (p1 c1 + p0 c0), the products and sums dpps (and the
// transposed sums before this) makes, in the same order. The divide and
// scales are float operations, as the original's frsp-rounded double ones
// give the same bits (a float quotient's double rounding is innocuous: 53 >=
// 2 * 24 + 2 bits; a float times a float is exact in double, so rounding it
// once is the float multiply; denormal, infinite and NaN results the same).
// The counts reach 8 or -8 only when all eight corners count the same way,
// so the answer is whether any of the six masks has all eight corners set
// (`near` -1 is z < 0 without w < 0, `across` -1 is x < left without
// x > right, as the original's else-ifs count them). (Checked against the
// per-corner scalar version this replaced, dpps and transposed dot products
// both, on 200 million random inputs, denormals, zeros, infinities and NaNs
// among them, under each rounding mode, with flush-to-zero on and off
// around it: the same answers; and on every call of attract races on Linux
// and compat.)
uint32_t CornersVisible(uint32_t shapes, uint32_t shape, const simde__m128 c[4]) {
  const VisibleConstants& k = Constants();
  // The shape's +96 on: its eight corners (not a ModelShape field yet),
  // read as one range when aligned (nothing below writes them): straight
  // from the model file's bytes (DataRange, as LoadDataWords finds them),
  // else as LoadDataWords reads them.
  uint32_t corner = shapes + shape * 544 + 96;
  const bool aligned = (corner & 0xFu) == 0;
  const uint8_t* const corner_bytes = aligned ? DataRange(corner, 128) : nullptr;
  uint32_t corners[32];
  if (aligned && !corner_bytes) {
    guest::LoadWords(corner, 32, corners);
  }
  simde__m128 p[8];
  for (int i = 0; i < 8; i++, corner += 16) {
    p[i] = corner_bytes ? VectorAtBytes(corner_bytes + 16 * i)
           : aligned    ? VectorOfWords(corners + 4 * i)
                        : VectorAt(corner & ~0xFu);
  }
  // Each column's lanes in all four lanes: x from c10, y c9, z c8, w c7 (the
  // point's words 0 to 3, from its top lane down).
  const simde__m128 cols[4] = {c[3], c[2], c[1], c[0]};
  simde__m128 s[4][4];
  for (int j = 0; j < 4; j++) {
    s[j][0] = Splat<0>(cols[j]);
    s[j][1] = Splat<1>(cols[j]);
    s[j][2] = Splat<2>(cols[j]);
    s[j][3] = Splat<3>(cols[j]);
  }
  // xyzw[b][j]: batch b's (corners 4b to 4b + 3) component j. The dot
  // products under one flush-to-zero switch (the vector unit's mode); the
  // rest with it off, as the original's scalar steps run.
  simde__m128 xyzw[2][4];
  {
    FlushToZero ftz;
    // The corners in and the sums out pinned (vector_library::PinInMode),
    // so the compiler can't move the products and sums across the mode's
    // switches.
    vector_library::PinInMode(p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7]);
    for (int b = 0; b < 2; b++) {
      simde__m128 p0 = p[4 * b], p1 = p[4 * b + 1], p2 = p[4 * b + 2], p3 = p[4 * b + 3];
      SIMDE_MM_TRANSPOSE4_PS(p0, p1, p2, p3);
      for (int j = 0; j < 4; j++) {
        xyzw[b][j] = simde_mm_add_ps(
            simde_mm_add_ps(simde_mm_mul_ps(p3, s[j][3]), simde_mm_mul_ps(p2, s[j][2])),
            simde_mm_add_ps(simde_mm_mul_ps(p1, s[j][1]), simde_mm_mul_ps(p0, s[j][0])));
      }
    }
    vector_library::PinInMode(xyzw[0][0], xyzw[0][1], xyzw[0][2], xyzw[0][3], xyzw[1][0],
                              xyzw[1][1], xyzw[1][2], xyzw[1][3]);
  }
  // Per mask, the corners where it's set in both batches (all eight when
  // its sign bits are all set).
  simde__m128 all[6];
  for (int b = 0; b < 2; b++) {
    const simde__m128 w = xyzw[b][3];
    const simde__m128 scale = simde_mm_div_ps(k.one, w);
    simde__m128 x = simde_mm_mul_ps(xyzw[b][0], scale);
    simde__m128 y = simde_mm_mul_ps(xyzw[b][1], scale);
    const simde__m128 z = simde_mm_mul_ps(xyzw[b][2], scale);
    const simde__m128 behind = simde_mm_cmplt_ps(w, k.zero);
    const simde__m128 in_front_below = simde_mm_andnot_ps(behind, simde_mm_cmplt_ps(z, k.zero));
    x = simde_mm_or_ps(simde_mm_and_ps(behind, simde_mm_mul_ps(x, k.minus_one)),
                       simde_mm_andnot_ps(behind, x));
    y = simde_mm_or_ps(simde_mm_and_ps(behind, simde_mm_mul_ps(y, k.minus_one)),
                       simde_mm_andnot_ps(behind, y));
    const simde__m128 x_right = simde_mm_cmpgt_ps(x, k.right);
    const simde__m128 x_left = simde_mm_andnot_ps(x_right, simde_mm_cmplt_ps(x, k.left));
    const simde__m128 y_right = simde_mm_cmpgt_ps(y, k.right);
    const simde__m128 y_left = simde_mm_andnot_ps(y_right, simde_mm_cmplt_ps(y, k.left));
    const simde__m128 m[6] = {behind, in_front_below, x_right, x_left, y_right, y_left};
    for (int i = 0; i < 6; i++) {
      all[i] = b == 0 ? m[i] : simde_mm_and_ps(all[i], m[i]);
    }
  }
  int full = 0;
  for (int i = 0; i < 6; i++) {
    full |= simde_mm_movemask_ps(all[i]) == 0xF;
  }
  return full ? 0 : 1;
}

}  // namespace

uint32_t IsShapeVisible(uint32_t model, uint32_t view_projection, uint32_t world,
                        uint32_t shape, uint32_t product) {
  // The model's +40 (a part model's in its host owner's bytes, mostly).
  return ShapeVisible(ObjectWordAt(ModelView(model).shapes_address()), view_projection, world,
                      shape, product);
}

namespace {

// A shape (544 bytes from the model's +40).
uint32_t ShapeIn(uint32_t shapes, uint32_t shape) {
  return shape * 544 + shapes;
}

// A shape's world and view-projection as the course's draws use them
// (SceneryDrawShape, ModelDrawShapeGroups): the visibility test's columns,
// the loose view's product and the sort depth, from one product.
struct ShapeMatrices {
  uint32_t world[16], view_projection[16];  // as guest::LoadWords gives them
  vector_library::Mat4 product;             // world x view-projection
  simde__m128 columns[4];                   // its c7 to c10 (VisibleColumns)
  bool identity;                            // the world the identity
#if defined(ITC_ENHANCED_RENDERING)
  bool all_around = false;                  // in VR: every shape is seen (vr::SeesAround)
#endif
};

// The matrices at `world` and `view_projection` (guest addresses). Game
// thread: the last pair's are kept, by their words, not their addresses (a
// course pass's shapes share the identity world and the pass's
// view-projection), so the product is made once a pass. The product is the
// host Multiply's (the same bits as the address Multiply
// Model::IsShapeVisible makes); nothing reads the original's copy of it in
// the caller's frame (its r1 - 96, stack below RecordShape's frame), so it
// isn't stored.
ShapeMatrices MatricesFor(uint32_t world, uint32_t view_projection) {
  static ShapeMatrices kept;
  static bool valid = false;
  uint32_t w[16], v[16];
  guest::LoadWords(world, 16, w);
  guest::LoadWords(view_projection, 16, v);
  if (valid && std::memcmp(w, kept.world, sizeof(w)) == 0 &&
      std::memcmp(v, kept.view_projection, sizeof(v)) == 0) [[likely]] {
    return kept;
  }
  static constexpr uint32_t kIdentity[16] = {0x3F800000, 0, 0, 0, 0, 0x3F800000, 0, 0,
                                             0, 0, 0x3F800000, 0, 0, 0, 0, 0x3F800000};
  std::memcpy(kept.world, w, sizeof(w));
  std::memcpy(kept.view_projection, v, sizeof(v));
  kept.identity = std::memcmp(w, kIdentity, sizeof(w)) == 0;
  vector_library::Mat4 wm, vm, copy;
  static_assert(sizeof(wm) == sizeof(w));
  std::memcpy(&wm, w, sizeof(w));
  std::memcpy(&vm, v, sizeof(v));
  matrix_math::Copy(copy, wm);
  matrix_math::Multiply(kept.product, copy, vm);
  uint32_t pw[16];
  std::memcpy(pw, &kept.product, sizeof(pw));
  VisibleColumns(VectorOfWords(pw + 0), VectorOfWords(pw + 4), VectorOfWords(pw + 8),
                 VectorOfWords(pw + 12), kept.columns);
#if defined(ITC_ENHANCED_RENDERING)
  kept.all_around = vr::SeesAround(v);
#endif
  valid = true;
  return kept;
}

// Model::IsShapeVisible from the shapes' table and the matrices' columns.
uint32_t ShapeVisibleWith(uint32_t shapes, uint32_t shape, const ShapeMatrices& m) {
  ITC_NATIVE_RUNNING("sub_825951E0 Model::IsShapeVisible");
#if defined(ITC_ENHANCED_RENDERING)
  if (m.all_around) {
    return 1;
  }
#endif
  return CornersVisible(shapes, shape, m.columns);
}

// The sort depth RecordObject records: its product's c3.z.
double SortDepth(const ShapeMatrices& m) {
  float f[16];
  static_assert(sizeof(f) == sizeof(m.product));
  std::memcpy(f, &m.product, sizeof(f));
  return double(f[14]);
}

// The model's words a draw reads, each range read once a call
// (guest::LoadWords): +24 to +48 at once, and the part model's +432 to
// +460, the +320 table and the texture provider's vtable word the first
// time they're needed (the original reads them only on some paths). The
// model is mostly a part model kept in a host owner's bytes (the car
// parts', interior's, cockpit's and wheels'), where each word read on its
// own is a lookup through the owner's handle; nothing the draws call
// writes these words.
class ModelWords {
 public:
  explicit ModelWords(uint32_t model) : model_(model) {
    ObjectWordsAt(ModelView(model).shader_pairs_address(), 7, head_);
  }
  uint32_t shader_pairs() const { return head_[0]; }      // +24
  uint32_t header() const { return head_[1]; }            // +28
  uint32_t shapes() const { return head_[4]; }            // +40
  uint32_t texture_provider() const { return head_[6]; }  // +48
  uint32_t float4_values() {                              // +320
    if (!has_float4_) {
      float4_ = ObjectWordAt(ModelView(model_).float4_values_address());
      has_float4_ = true;
    }
    return float4_;
  }
  // The texture provider's (+48's) vtable: its +0 word (guest::VtableWord, as
  // the view's load gives it; a provider inside a host owner read through
  // the owner's layout without the raw access's note). Through
  // owner_fields::Fields, which gives what VtableWord does (a blob's bytes,
  // the owner's layout, guest::LoadU32 otherwise) with the owner's classes
  // read inline instead of VtableWord's out-of-line OwnerLoad and its
  // LoadOverlay, once per model drawn.
  schema::TextureProviderVtable provider_vtable() {
    if (!has_vtable_) {
      const uint32_t provider = texture_provider();
      vtable_ = owner_fields::Fields(provider, 4).U32(provider);
      has_vtable_ = true;
    }
    return schema::TextureProviderVtable(vtable_);
  }
  // The words above from +24 and +432 on, to keep and to compare.
  void Head(uint32_t out[7]) const { std::copy(head_, head_ + 7, out); }
  void PartWords(uint32_t out[8]) {
    Part(0);
    std::copy(part_, part_ + 8, out);
  }
  bool Same(const uint32_t head[7], const uint32_t part[8]) {
    Part(0);
    return std::memcmp(head, head_, sizeof(head_)) == 0 &&
           std::memcmp(part, part_, sizeof(part_)) == 0;
  }
  uint32_t use_override_texture() { return Part(0); }    // +432
  uint32_t replaced_texture_index() { return Part(1); }  // +436
  uint32_t force_pair_1005() { return Part(2); }         // +440
  uint32_t vinyl_sheet() { return Part(3); }             // +444
  uint32_t category3_texture() { return Part(5); }       // +452
  uint32_t override_texture() { return Part(6); }        // +456
  uint32_t replacement_texture() { return Part(7); }     // +460

 private:
  uint32_t Part(int i) {
    if (!has_part_) {
      ObjectWordsAt(ModelView(model_).use_override_texture_address(), 8, part_);
      has_part_ = true;
    }
    return part_[i];
  }

  uint32_t model_;
  uint32_t head_[7];
  uint32_t part_[8];
  uint32_t float4_ = 0;
  uint32_t vtable_ = 0;
  bool has_part_ = false;
  bool has_float4_ = false;
  bool has_vtable_ = false;
};

// Model::MaterialCount and Model::Material's first material (models/model.cpp)
// from the shape ShapeAt gave: the same reads after the model's +40, which
// the caller reads once (a part model inside a host owner, its +40 reached
// through the owner's handle on every read).
int32_t CountAt(uint32_t at, int32_t group) {
  const schema::MaterialBlock block = Shape(at).materials();
  return int32_t(group == 0 ? block.group0_count() : block.group1_count());
}
uint32_t FirstAt(uint32_t at, int32_t group) {
  const schema::MaterialBlock block = Shape(at).materials();
  if (group == 0) {
    return block.records_address();
  }
  return (block.group0_count() << 9) + block.records_address();
}

// A material record (512 bytes, in its model's header block) translated once:
// each field still read where the view's accessor would read it, from the
// record's bytes when the whole record is one plain range, else through
// guest::LoadU32. The recorders read ~40 of its words a material.
class PlainRecord {
 public:
  explicit PlainRecord(uint32_t address)
      : address_(address), p_(DataRange(address, Record::kSize)) {}
  // The word at `address`, inside the record or not.
  uint32_t At(uint32_t address) const {
    const uint32_t offset = address - address_;
    if (p_ && offset <= Record::kSize - 4) [[likely]] {
      return LoadAt(p_ + offset);
    }
    return guest::LoadU32(address);
  }
  uint32_t address() const { return address_; }
  uint32_t color_r_address() const { return address_ + 0; }
  uint32_t pixel_c65_r_address() const { return address_ + 16; }
  uint32_t pixel_c66_r_address() const { return address_ + 32; }
  uint32_t pixel_c63_xy_address() const { return address_ + 64; }
  uint32_t pixel_c64_x_address() const { return address_ + 80; }
  uint32_t pixel_c64_z_address() const { return address_ + 88; }
  uint32_t shader_pair() const { return Word(96); }
  uint32_t flags() const { return Word(104); }
  uint32_t blend_mode() const { return Word(108); }
  uint32_t render_state_100() const { return Word(112); }
  uint32_t environment_arg_0() const { return Word(120); }
  uint32_t environment_arg_1() const { return Word(124); }
  uint32_t texture_count() const { return Word(128); }
  uint32_t xpr_index_address() const { return address_ + 144; }
  uint32_t texture_index_address() const { return address_ + 176; }
  uint32_t color_index_address() const { return address_ + 208; }
  uint32_t texture_float_address() const { return address_ + 240; }
  uint32_t sampler_state_0_address() const { return address_ + 272; }
  uint32_t sampler_state_4_address() const { return address_ + 304; }
  uint32_t draw_count() const { return Word(340); }
  uint32_t cull_mode() const { return Word(344); }
  uint32_t primitive_type() const { return Word(348); }
  uint32_t index_buffer_address() const { return address_ + 352; }
  uint32_t render_state_96() const { return Word(388); }
  uint32_t shared_pair() const { return Word(392); }
  uint32_t texture_index() const { return Word(176); }
  uint32_t category() const { return Word(408); }
  uint32_t material_animation() const { return Word(396); }
  // `count` words from `offset` on, each as At gives it (guest::LoadWords
  // when the record isn't one plain range).
  void Words(uint32_t offset, uint32_t count, uint32_t* out) const {
    if (p_) [[likely]] {
      LoadRunAt(p_ + offset, count, out);
      return;
    }
    guest::LoadWords(address_ + offset, count, out);
  }

 private:
  uint32_t Word(uint32_t offset) const {
    return p_ ? LoadAt(p_ + offset) : guest::LoadU32(address_ + offset);
  }

  uint32_t address_;
  const uint8_t* p_;
};

// A shape (544 bytes, from its model's +40) translated once, as PlainRecord:
// each field read where the view would read it, from the shape's bytes when
// they're one plain range (the model file's blob), else guest::LoadU32.
class PlainShape {
 public:
  explicit PlainShape(uint32_t at) : at_(at), p_(DataRange(at, Shape::kSize)) {}
  uint32_t address() const { return at_; }
  uint32_t stream0_type() const { return Word(244); }
  uint32_t stream0_stride() const { return Word(248); }
  uint32_t stream1_type() const { return Word(260); }
  uint32_t stream1_stride() const { return Word(264); }
  uint32_t stream2_type() const { return Word(276); }
  uint32_t stream2_stride() const { return Word(280); }
  uint32_t vertex_buffer0_address() const { return at_ + 288; }
  uint32_t vertex_buffer1_address() const { return at_ + 320; }
  uint32_t vertex_buffer2_address() const { return at_ + 352; }
  uint32_t materials() const { return Word(396); }
  uint32_t skin() const { return Word(408); }
  uint32_t skinned_stream1() const { return Word(412); }
  uint32_t skinned_stream2() const { return Word(420); }
  uint32_t skinned() const { return Word(428); }
  uint32_t sampler_state_28() const { return Word(432); }

 private:
  uint32_t Word(uint32_t offset) const {
    return p_ ? LoadAt(p_ + offset) : guest::LoadU32(at_ + offset);
  }

  uint32_t at_;
  const uint8_t* p_;
};

// CountAt and FirstAt from a PlainShape (the same reads).
int32_t CountIn(const PlainShape& sh, int32_t group) {
  const schema::MaterialBlock block(sh.materials());
  return int32_t(group == 0 ? block.group0_count() : block.group1_count());
}
uint32_t FirstIn(const PlainShape& sh, int32_t group) {
  const schema::MaterialBlock block(sh.materials());
  if (group == 0) {
    return block.records_address();
  }
  return (block.group0_count() << 9) + block.records_address();
}

}  // namespace

std::optional<DepthDraw> DrawShapeDepth(uint32_t model, uint32_t view_projection,
                                        uint32_t world, uint32_t shape, uint32_t group,
                                        uint32_t mask, uint32_t with_flagged, uint32_t frame,
                                        const std::array<uint32_t, 9>& context) {
  ITC_NATIVE_RUNNING("sub_82596D48 Model::DrawShapeDepth");
  static_cast<void>(context);
  const int32_t which = (group & 0xFF) != 0 ? 1 : 0;
  // The model's +28 and +40 read once (the original reads +40 four times).
  const ModelWords words(model);
  const uint32_t at = ShapeIn(words.shapes(), shape);
  // In a shadow pass (draws/shadows/shadows.h) our draws are the only path:
  // a chunk of ours stands for the object's constants and the shape's depth
  // recording. Other keys aren't drawn (none in play).
  const uint32_t key = G::depth_key();
  const bool shadow = draws::shadows::IsShadowKey(key);
  DepthDraw draw;
  if (words.header() == 0) {
    draw.r3 = model;
    return draw;
  }
  if ((ShapeVisible(words.shapes(), view_projection, world, shape, frame - 96) & 0xFF) == 0) {
    draw.r3 = 0;
    return draw;
  }
  if (shadow) {
    if (CountAt(at, which) == 0) {
      draw.r3 = G::record_list();  // (a register leftover, as the original leaves it)
      return draw;
    }
    draws::shadows::DepthCall call;
    call.model = model;
    call.shape_at = at;
    call.group = which;
    call.mask = mask;
    call.with_flagged = with_flagged;
    call.view_projection = view_projection;
    call.world = world;
    call.key = key;
    const draws::shadows::Recorded ours = draws::shadows::RecordDepth(call);
    draw.submit = true;
    draw.entry = RecordSceneListMarker(ours.list);
    draw.key = key;
    draw.depth = -double(ours.depth);
    return draw;
  }
  static int logged = 0;
  if (logged++ < 10) {
    ITC_LOG_ERROR("Model::DrawShapeDepth: model {:08X} shape {} not drawn: depth key {} isn't a "
                  "shadow pass's",
                  model, shape, key);
  }
  draw.r3 = 0;
  return draw;
}

namespace {

// The bits CopyFloat stores for the word `bits` it loads (lfs then stfs:
// float, double, float).
uint32_t CopiedFloat(uint32_t bits) {
  return std::bit_cast<uint32_t>(float(double(AsFloat(bits))));
}

// A scenery model's words (448 bytes from operator new, in the heap) read
// through its host bytes found once, each where the view's accessor reads it
// and when (a guest call between may write them: nothing is kept); through
// the view when the model isn't in the heap. The heap's bytes stay where
// they are for the program's life, so the pointer outlives any guest call.
class SceneryModelWords {
 public:
  explicit SceneryModelWords(uint32_t model) : model_(model) {
    const uint32_t heap = model - memory::kHeapStart;
    if (heap < memory::kHeapBytes &&
        memory::kHeapBytes - heap >= schema::SceneryModel::kSize) [[likely]] {
      p_ = memory::g_heap + heap;
    }
  }
  schema::SceneryModelVtable vtable() const {                     // +0
    return schema::SceneryModelVtable(Word(0));
  }
  uint32_t shader_pairs() const { return Word(24); }              // +24
  uint32_t header() const { return Word(28); }                    // +28
  uint32_t shapes() const { return Word(40); }                    // +40
  uint32_t texture_provider() const { return Word(48); }          // +48
  uint32_t float4_values() const { return Word(320); }            // +320
  uint32_t sampler_state_24() const { return Word(432); }         // +432
  uint32_t animations() const { return Word(436); }               // +436

 private:
  uint32_t Word(uint32_t offset) const {
    return p_ ? LoadAt(p_ + offset) : guest::LoadU32(model_ + offset);
  }

  uint32_t model_;
  const uint8_t* p_ = nullptr;
};

// Merged objects (scenery_lists/batches.h): texture j's vertex c9+j x and
// y words and its third float (the table's, or the record's +240 one).
void MaterialColor(const PlainRecord& rec, uint32_t float4_values, uint32_t j, uint32_t* xy,
                   uint32_t& third) {
  const int32_t index = int32_t(rec.At(rec.color_index_address() + 4 * j));
  if (index != -1) {
    uint32_t c[3];
    LoadDataWords((uint32_t(index) << 4) + float4_values, 3, c);
    xy[0] = CopiedFloat(c[0]);
    xy[1] = CopiedFloat(c[1]);
    third = CopiedFloat(c[2]);
    return;
  }
  xy[0] = xy[1] = std::bit_cast<uint32_t>(float(Lfs(G::zero_address())));
  third = CopiedFloat(rec.At(rec.texture_float_address() + 4 * j));
}

// A segment's groups made (its first draw): its materials whose state the
// recorder would set the same (their records' words it reads, their
// textures' third floats, their stage 2 textures) but for their stage 0
// and 1 textures, of one class each (native/texture_layers.h), and their
// texture coordinates' offsets. `texture(rec, k)`: the record's texture k
// as the recorder gets it. Materials with an animated texture or none
// are drawn alone; the textures aren't looked at again.
template <typename Texture>
void MakeGroups(const scenery_batches::Shape& shape, const scenery_batches::Segment& segment,
                scenery_batches::Groups& groups, const SceneryModelWords& m, Texture texture) {
  const size_t count = segment.records.size();
  groups.made = true;
  groups.generation = scenery_batches::NextGroupsGeneration();
  groups.groups.clear();
  groups.group_of.assign(count, -1);
  groups.offsets.assign(count, {});
  groups.thirds.assign(count, {});
  groups.layers.assign(count, {});
  // (No words written once the copies are the GPU's: drawn alone.)
  if (!native::TextureLayers_Merging() || !shape.copy ||
      (shape.copies && shape.copies->frozen) || m.texture_provider() == 0 ||
      m.vtable().draw_hook() != kEmptyFunction) {
    return;
  }
  std::vector<std::array<uint32_t, 2>> classes(count, {0, 0});
  std::map<std::vector<uint32_t>, size_t> by_key;
  const uint32_t float4_values = m.float4_values();
  for (size_t n = 0; n < count; n++) {
    const PlainRecord rec(segment.records[n]);
    const uint32_t textures = rec.texture_count();
    if (textures == 0 || textures > 3) {
      continue;
    }
    std::vector<uint32_t> key;
    key.reserve(48);
    uint32_t w[16];
    rec.Words(0, 4, w);
    rec.Words(16, 4, w + 4);
    rec.Words(32, 4, w + 8);
    rec.Words(64, 4, w + 12);
    key.assign(w, w + 16);
    const uint32_t flags = rec.flags();
    key.insert(key.end(), {rec.shared_pair(), rec.At(rec.pixel_c64_x_address()),
                           rec.At(rec.pixel_c64_z_address()), rec.blend_mode(),
                           rec.render_state_96(), rec.render_state_100(), rec.cull_mode(),
                           textures, flags & 6});
    if (flags & 6) {
      key.insert(key.end(), {rec.environment_arg_0(), rec.environment_arg_1()});
    }
    bool ok = true;
    for (uint32_t k = 0; k < textures && ok; k++) {
      key.insert(key.end(), {rec.At(rec.sampler_state_0_address() + 4 * k),
                             rec.At(rec.sampler_state_4_address() + 4 * k)});
      if (m.animations() != 0 && rec.At(rec.xpr_index_address() + 4 * k) == 0) {
        ok = false;  // an animated texture
        break;
      }
      MaterialColor(rec, float4_values, k, &groups.offsets[n][2 * k], groups.thirds[n][k]);
      key.push_back(groups.thirds[n][k]);
      const uint32_t t = texture(rec, k);
      if (k < 2) {
        uint32_t layer = 0;
        const uint32_t c = native::TextureLayers_Acquire(t, layer);
        if (c == 0) {
          ok = false;
          break;
        }
        groups.textures.push_back(t);
        classes[n][k] = c;
        groups.layers[n][k] = layer;
        key.push_back(c);
      } else {
        key.push_back(t);
      }
    }
    if (!ok) {
      continue;
    }
    auto [at, added] = by_key.try_emplace(std::move(key), groups.groups.size());
    if (added) {
      scenery_batches::Group& g = groups.groups.emplace_back();
      g.classes[0] = classes[n][0];
      g.classes[1] = classes[n][1];
    }
    groups.groups[at->second].members.push_back(uint32_t(n));
  }
  // A group of one is drawn alone.
  std::erase_if(groups.groups,
                [](const scenery_batches::Group& g) { return g.members.size() < 2; });
  for (size_t g = 0; g < groups.groups.size(); g++) {
    for (uint32_t n : groups.groups[g].members) {
      groups.group_of[n] = int32_t(g);
    }
  }
  scenery_batches::FinishGroups(shape, segment, groups);
}

// A segment's groups at a later draw: false (to be made again) if a
// member's third float moved off its group's, its offsets written again
// where they moved (texture scrolling).
bool CheckGroups(const scenery_batches::Shape& shape, const scenery_batches::Segment& segment,
                 scenery_batches::Groups& groups, uint32_t float4_values) {
  for (const scenery_batches::Group& g : groups.groups) {
    for (uint32_t n : g.members) {
      const PlainRecord rec(segment.records[n]);
      const uint32_t textures = std::min(rec.texture_count(), 3u);
      bool moved = false;
      for (uint32_t k = 0; k < textures; k++) {
        uint32_t xy[2], third;
        MaterialColor(rec, float4_values, k, xy, third);
        if (third != groups.thirds[n][k]) {
          return false;
        }
        if (xy[0] != groups.offsets[n][2 * k] || xy[1] != groups.offsets[n][2 * k + 1]) {
          groups.offsets[n][2 * k] = xy[0];
          groups.offsets[n][2 * k + 1] = xy[1];
          moved = true;
        }
      }
      if (moved && shape.copies && shape.copies->frozen) {
        return false;  // the words can't be written again: drawn alone
      }
      if (moved) {
        draws::course_meshes::CountScrollRewrite(segment.vertex_count[n]);
        scenery_batches::WriteLayerWords(shape, segment, groups, n);
      }
    }
  }
  return true;
}

// The course's draws through our renderer (docs/archived_docs/shader-rework.md, step 5):
// what RecordShapeCheckedAt would record for the shape's `group` (with the
// shaders set: SceneryDrawShape's), as our draws in its order: a merged
// group's draw where its first material is, every other material drawn
// alone from the shape's copy (draws/course_draws.h). False (and `out`
// incomplete) when a material can't be drawn so (a model's own shader pair,
// a skinned or uncopied shape, no mesh): the shape isn't drawn then. `why` counts the refusals.
struct GatherRefusals {
  uint64_t shapes = 0, no_copy = 0, own_pair = 0, hook = 0, refused[5] = {};
};
GatherRefusals g_gather;

// A shader object's microcode hash (`address_at` and `size_at` its
// microcode's address and size words: a pixel shader's 24 and 64, a vertex
// shader's 48 and 600), as the shader ports are keyed; 0 when unreadable.
uint64_t ShaderObjectHash(uint32_t object, uint32_t address_at, uint32_t size_at) {
  if (!object) {
    return 0;
  }
  const uint32_t address = guest::LoadU32(object + address_at);
  const uint32_t size = guest::LoadU32(object + size_at);
  static std::unordered_map<uint64_t, uint64_t> hashes;  // by object and address
  const uint64_t key = uint64_t(object) << 32 | address;
  if (auto it = hashes.find(key); it != hashes.end()) {
    return it->second;
  }
  const uint32_t physical = native::GpuPhysicalAddress(address);
  uint64_t hash = 0;
  if (size != 0 && size <= native::kPhysicalMemorySize &&
      physical <= native::kPhysicalMemorySize - size) {
    hash = native::MicrocodeHash(native::PhysicalHostAddress(physical), size);
  }
  if (hashes.size() > 65536) {
    hashes.clear();
  }
  hashes.emplace(key, hash);
  return hash;
}

// A model's own shader pair (a material whose shared pair is 0, `pairs` the
// model's +24): the pseudo pair of ours standing for its shaders
// (draws/course.h's PairOfShaders; 0 none) and its shader objects.
uint32_t OwnPair(uint32_t pairs, uint32_t index, uint32_t& vertex_object,
                 uint32_t& pixel_object) {
  const schema::ModelShaderPair pair((index << 4) + pairs);
  vertex_object = pair.vertex_shader();
  pixel_object = pair.pixel_shader();
  return draws::course::PairOfShaders(ShaderObjectHash(vertex_object, 48, 600),
                                      ShaderObjectHash(pixel_object, 24, 64));
}

// The model's per-draw hook (vtable slot 1) for a material our draws take,
// when it isn't the empty function (none seen in play): called as the
// recorders call it, with the material's c13 color (`c13`, host words) in a
// block of ours in the 360's order and its blend mode at the frame's +80;
// both read back after.
void CallDrawHook(const DrawCalls& calls, uint32_t frame, uint32_t hook, uint32_t lr,
                  uint32_t model, uint32_t shape, uint32_t index, uint32_t c13[4],
                  uint32_t& blend_mode) {
  static uint32_t scratch = 0;
  if (!scratch) {
    scratch = memory::Alloc(16, memory::kHeapZeroMemory);
  }
  guest::StoreWords(scratch, 4, c13);
  guest::StoreU32(frame + 80, blend_mode);
  const uint32_t args[5] = {model, shape, index, scratch, frame + 80};
  calls.call(calls.user, hook, args, 5, frame, lr);
  guest::LoadWords(scratch, 4, c13);
  blend_mode = guest::LoadU32(frame + 80);
}

// Where a shape that isn't a course pass's own is drawn (SceneryDrawShape,
// ModelDrawShape; draws/course_draws.h's GroupDraw): its pass and lights
// blocks (0: the current pass's) and whether its world is the identity.
struct LooseView {
  uint32_t pass_block = 0, lights_block = 0;
  bool world_identity = true;
  uint32_t keys[2] = {};  // the groups' queue keys (a loose view's)
};

// With draws::camera_relative::PreciseVertices: a world matrix and a camera
// pass's view-projection (host words, the game's own) as their partners
// measured from the main camera; none for a view-projection no pass has (one
// already measured so, as the cars' callers give).
struct RelativeMatrices {
  draws::camera_relative::Matrix world, view_projection;
};
std::optional<RelativeMatrices> RelativeOf(const uint32_t world[16],
                                           const uint32_t view_projection[16]) {
  if (!draws::camera_relative::PreciseVertices()) {
    return std::nullopt;
  }
  for (uint32_t n = 0; n < draws::course_frame::kCameraPasses; n++) {
    const uint32_t pass =
        schema::CamerasGlobals::passes_address() + n * schema::CameraPass::kSize;
    uint32_t words[16];
    guest::LoadWords(schema::CameraPass(pass).view_projection_address(), 16, words);
    if (std::memcmp(words, view_projection, sizeof(words)) != 0) {
      continue;
    }
    RelativeMatrices out;
    std::memcpy(out.world.data(), world, 64);
    out.world = draws::camera_relative::Relative(out.world, cameras::precise::Main());
    guest::LoadWords(cameras::precise::ActiveViewProjection(pass), 16,
                     reinterpret_cast<uint32_t*>(out.view_projection.data()));
    return out;
  }
  return std::nullopt;
}

// The pass block for a draw with these matrices and range (a guest address;
// 0: VS c86 as the recorders leave it), or the current pass's (`view` left
// as it is) when it's a course pass's own.
LooseView LooseViewOf(const ShapeMatrices& m, uint32_t range) {
  LooseView view;
  view.world_identity = m.identity;
  if (range == 0 && m.identity && draws::course_frame::MatchesCurrentWords(m.view_projection)) {
    return view;
  }
  // World x view-projection, as RecordObject's product.
  float wvp[16];
  static_assert(sizeof(m.product) == sizeof(wvp));
  std::memcpy(wvp, &m.product, sizeof(wvp));
  bool in_world = false;
  if (const std::optional<RelativeMatrices> relative = RelativeOf(m.world, m.view_projection)) {
    // Measured from the main camera: the world's vertices by their shader, a
    // model's by its world matrix.
    in_world = m.identity;
    vector_library::Mat4 world, view_projection, product;
    std::memcpy(&view_projection, relative->view_projection.data(), 64);
    std::memcpy(&world, relative->world.data(), 64);
    matrix_math::Multiply(product, world, view_projection);
    std::memcpy(wvp, m.identity ? static_cast<const void*>(&view_projection) : &product, 64);
  }
  // VS c86 as the recorders set it from the range (near, far, 1 / (far -
  // near), 0), else as they put it back.
  float c86[4];
  if (range != 0) {
    const double one = Lfs(G::one_address());
    const double zero = Lfs(G::zero_address());
    const double near = Lfs(range);
    const double far = Lfs(range + 4);
    const double span = double(float(far - near));
    c86[0] = float(near);
    c86[1] = float(far);
    c86[2] = float(double(float(one / span)));
    c86[3] = float(zero);
  } else {
    uint32_t words[4];
    guest::LoadWords(G::range_after_address(), 4, words);
    std::memcpy(c86, words, sizeof(c86));
  }
  view.pass_block = draws::course_frame::LoosePassBlock(wvp, c86, in_world);
  view.lights_block = draws::course_frame::LightsBlockOrEmpty();
  view.keys[0] = guest::LoadU32(G::group0_key_address());
  view.keys[1] = guest::LoadU32(G::group1_key_address());
  return view;
}

// A shape's copy (scenery_batches::CopyOf, else OwnCopyOf), looked up by
// the first of its groups that has materials and kept for the other.
struct CopyLookup {
  bool done = false;
  const scenery_batches::ShapeCopy* copy = nullptr;
  std::shared_ptr<const scenery_batches::Plan> plan;  // kept while drawing
};

// The kept course draws (docs/draws.md, Kept draws): what a draw GatherShapeDraws made
// needs patched each pass. Measured over attract races on three courses,
// the only inputs that change once a course is loaded are the animated
// textures (an animation set's current frame) and the scrolled texture
// offsets of lone materials (float4 entries: the material block's
// TexOffsetVS); records, c76, colors, shaders, blends and meshes don't.
struct KeptMaterial {
  const scenery_batches::Group* group = nullptr;   // a group's draw
  draws::course_draws::LoneBlock* lone = nullptr;  // else a lone material's
  float bytes[draws::course_draws::kMaterialFloats] = {};  // its block's bytes
  // Animated textures: the draw's binding and the set's index word.
  uint8_t animated = 0;
  uint8_t anim_binding[4] = {};
  uint32_t anim_index[4] = {};
  // Lone materials' float4 entries (textures 0-3; 0: none): textures 0 and
  // 1's scrolled offsets, and each one's third float (pixel c67).
  uint32_t scroll[4] = {};
};
// What GatherShapeDraws gives the kept draws (null: not keeping).
struct KeptCapture {
  std::vector<KeptMaterial>* materials = nullptr;
  bool keepable = true;
  bool any_animated = false;
};

bool GatherShapeDraws(const DrawCalls& calls, uint32_t frame, uint32_t model, uint32_t shape,
                      uint32_t at, int32_t group, uint32_t c76, uint32_t pair_offset,
                      const scenery_batches::Shape* joined, const LooseView& view,
                      CopyLookup& lookup, std::vector<draws::Draw>& out,
                      KeptCapture* capture = nullptr) {
  const SceneryModelWords m(model);
  const PlainShape sh(at);
  const uint32_t hook = m.vtable().draw_hook();
  if (hook != kEmptyFunction) {
    g_gather.hook++;  // (counted: called for each material below)
  }
  if (!lookup.done) {
    lookup.done = true;
    lookup.copy = joined ? joined->copy : nullptr;
    if (!lookup.copy && sh.skinned() != 1) {
      lookup.plan = scenery_batches::CopyOf(at, &lookup.copy);
      if (!lookup.copy) {
        lookup.copy = scenery_batches::OwnCopyOf(model, shape);  // a model not the course's
      }
    }
  }
  const scenery_batches::ShapeCopy* const copy = lookup.copy;
  if (!copy) {
    g_gather.no_copy++;
    return false;
  }
  ProviderVtable provider_vtable;
  ProviderSlots provider_slots(calls, frame, [&provider_vtable] { provider_vtable.Forget(); });
  uint32_t first_material = FirstIn(sh, group);
  const int32_t count = CountIn(sh, group);
  if (count <= 0) {
    return true;
  }
  const double one = Lfs(G::one_address());
  const double zero = Lfs(G::zero_address());
  const uint32_t one_bits = std::bit_cast<uint32_t>(float(one));
  const uint32_t zero_bits = std::bit_cast<uint32_t>(float(zero));
  // The recorder's frame words +96 to +127 as its materials leave them:
  // +116 one, +120 and +124 zero for the shape, +96 to +108 ones then the
  // textures' third floats for each material.
  uint32_t fwords[8] = {0, 0, 0, 0, 0, one_bits, zero_bits, zero_bits};
  // One material (`merged`: a group's draw, else alone).
  auto gather = [&](uint32_t material, const scenery_batches::Group* merged) -> bool {
    const PlainRecord rec(material);
    if (!merged) {
      // Nothing drawn where the recorder's copy draw draws nothing: no
      // triangles, or a material the copy doesn't hold (group 1's: the copy
      // is of group 0's materials, and the recorder sets the copy's streams
      // for both groups, so their own index buffers aren't drawn either).
      const scenery_batches::MaterialCopy* mc = copy->Of(material);
      if (!mc || mc->primitives == 0) {
        return true;
      }
    }
    draws::course_draws::GroupDraw ours;
    ours.pass_block = view.pass_block;
    ours.lights_block = view.lights_block;
    ours.world_identity = view.world_identity;
    ours.key = view.pass_block ? view.keys[group != 0] : 0;
    if (rec.shared_pair() == 0) {
      // The model's own pair: ours when its shaders are one of our kinds.
      ours.pair = OwnPair(m.shader_pairs(), rec.shader_pair(), ours.vertex_object,
                          ours.pixel_object);
      if (ours.pair == 0) {
        g_gather.own_pair++;
        return false;
      }
    } else {
      ours.pair = rec.shared_pair() + pair_offset;
      ours.vertex_object = models::SharedVertexShader(ours.pair);
      ours.pixel_object = models::SharedPixelShader(ours.pair);
    }
    for (uint32_t k = 0; k < 4; k++) {
      fwords[k] = one_bits;
    }
    {
      const uint32_t float4_values = m.float4_values();
      for (uint32_t j = 0; j < rec.texture_count(); j++) {
        uint32_t xy[2], third;
        const int32_t index = int32_t(rec.At(rec.color_index_address() + 4 * j));
        if (index != -1) {
          uint32_t c[3];
          LoadDataWords((uint32_t(index) << 4) + float4_values, 3, c);
          xy[0] = CopiedFloat(c[0]);
          xy[1] = CopiedFloat(c[1]);
          third = std::bit_cast<uint32_t>(float(double(AsFloat(c[2]))));
        } else {
          xy[0] = xy[1] = zero_bits;
          third = std::bit_cast<uint32_t>(
              float(double(AsFloat(rec.At(rec.texture_float_address() + 4 * j)))));
        }
        if (j < 2) {
          ours.offsets[2 * j] = xy[0];
          ours.offsets[2 * j + 1] = xy[1];
        }
        if (j < 8) {
          fwords[j] = third;
        }
      }
    }
    rec.Words(0, 4, ours.c13);
    uint32_t blend_mode = rec.blend_mode();
    if (hook != kEmptyFunction) {
      provider_vtable.Forget();
      provider_slots.Forget();
      CallDrawHook(calls, frame, hook, 0x82147170, model, shape,
                   (material - first_material) / 512, ours.c13, blend_mode);
    }
    {
      uint32_t* w = ours.pixel;
      rec.Words(64, 4, w + 0);
      fwords[4] = CopiedFloat(rec.At(rec.pixel_c64_x_address()));
      std::copy(fwords + 4, fwords + 8, w + 4);
      rec.Words(16, 4, w + 8);
      w[11] = CopiedFloat(rec.At(rec.pixel_c64_z_address()));
      rec.Words(32, 4, w + 12);
      std::copy(fwords, fwords + 4, w + 16);
    }
    ours.blend_control = guest::LoadU32((blend_mode << 2) + G::blend_states_address());
    ours.alpha_test = rec.render_state_96() != 0;
    ours.alpha_ref = ours.alpha_test ? 64 : rec.render_state_100();
    ours.cull = rec.cull_mode();
    const uint32_t provider = m.texture_provider();
    if (provider != 0 && rec.texture_count() != 0) {
      for (int32_t k = 0; k < int32_t(rec.texture_count()) && k < 4; k++) {
        const uint32_t id = rec.xpr_index_address() + 4 * uint32_t(k);
        const uint32_t set = m.animations();
        uint32_t texture = 0;
        bool lookup = true;
        uint32_t first = rec.At(id);
        uint32_t second_word = rec.At(rec.texture_index_address() + 4 * uint32_t(k));
        if (set != 0 && first == 0) {
          const uint32_t entry = AnimationCurrentFrame(set, second_word);
          if (entry == 0) {
            lookup = false;
          } else {
            second_word = AnimationWord(entry + 4);
            first = AnimationWord(entry);
          }
        }
        if (lookup) {
          const uint32_t from = m.texture_provider();
          const uint32_t args[3] = {from, first, second_word};
          texture = provider_slots.XprTexture(args, 0x821473D0, [&] {
            return schema::TextureProviderVtable(provider_vtable.Of(from)).xpr_texture_5();
          });
        }
        ours.textures[k] = texture;
        ours.address_u[k] = rec.At(rec.sampler_state_0_address() + 4 * uint32_t(k));
        ours.address_v[k] = rec.At(rec.sampler_state_4_address() + 4 * uint32_t(k));
      }
      ours.mip_filter = m.sampler_state_24();
      ours.filter = 4;
      ours.max_anisotropy = 3;
      ours.lod_bias = sh.sampler_state_28();
    }
    for (const auto& [bit, function_slot, lr] :
         {std::tuple<uint32_t, uint32_t, uint32_t>{2, 24, 0x82147534},
          std::tuple<uint32_t, uint32_t, uint32_t>{4, 20, 0x82147590}}) {
      if ((rec.flags() & bit) == 0) {
        continue;
      }
      const uint32_t from = m.texture_provider();
      const uint32_t args[3] = {from, rec.environment_arg_1(), rec.environment_arg_0()};
      ours.environment = provider_slots.XprTexture(args, lr, [&] {
        const schema::TextureProviderVtable vtable(provider_vtable.Of(from));
        return function_slot == 24 ? vtable.xpr_texture_6() : vtable.xpr_texture_5();
      });
    }
    // Pixel c76: the shape's, else as the recorders leave it (the frame's,
    // put back after each draw that sets one: the fog kind's fogColor).
    ours.has_c76 = true;
    guest::LoadWords(c76 != 0 ? c76 : G::pixel_c76_after_address(), 4, ours.c76);
    ours.shape = joined;
    ours.group = merged;
    if (!merged) {
      ours.copy = copy;
      ours.record = material;
    }
    draws::course_draws::Refusal why = draws::course_draws::Refusal::kNone;
    KeptMaterial* kept = nullptr;
    if (capture) {
      kept = &capture->materials->emplace_back();
    }
    // Built in place (the reference is good until the next emplace).
    if (!draws::course_draws::Make(ours, out.emplace_back(), &why, kept ? kept->bytes : nullptr)) {
      out.pop_back();
      g_gather.refused[uint32_t(why) % 5]++;
      return false;
    }
    if (kept) {
      // What's patched per pass (KeptMaterial).
      kept->group = merged;
      kept->lone = merged ? nullptr : draws::course_draws::LoneBlockOf(material);
      const uint32_t textures = rec.texture_count();
      if (textures > 4) {
        capture->keepable = false;  // (fwords' carried words)
      }
      const draws::course::TextureStages t = draws::course::TexturesOf(out.back().course);
      const uint32_t set = m.animations();
      if (provider != 0 && set != 0) {
        for (uint32_t k = 0; k < textures && k < 4; k++) {
          if (rec.At(rec.xpr_index_address() + 4 * k) != 0) {
            continue;
          }
          for (uint32_t i = 0; i < t.count && i < draws::kMaxTextures; i++) {
            if (t.stages[i] == k && (k >= 2 || !merged) && kept->animated < 4) {
              kept->anim_binding[kept->animated] = uint8_t(i);
              kept->anim_index[kept->animated] =
                  rec.At(rec.texture_index_address() + 4 * k);
              kept->animated++;
              capture->any_animated = true;
            }
          }
        }
      }
      if (!merged) {
        for (uint32_t j = 0; j < textures && j < 4; j++) {
          const int32_t index = int32_t(rec.At(rec.color_index_address() + 4 * j));
          if (index != -1) {
            kept->scroll[j] = (uint32_t(index) << 4) + m.float4_values();
          }
        }
      }
    }
    return true;
  };
  if (!joined || group != 0) {
    for (int32_t i = 0; i < count; i++) {
      if (!gather(first_material + 512 * uint32_t(i), nullptr)) {
        return false;
      }
    }
    return true;
  }
  // The recorder's order (RecordShapeCheckedAt): a material not joined
  // where it is, a segment's groups and lone materials where its first
  // material is.
  for (int32_t i = 0; i < count; i++) {
    const uint32_t material = first_material + 512 * uint32_t(i);
    if (size_t(i) >= joined->joined.size() || !joined->joined[size_t(i)]) {
      if (!gather(material, nullptr)) {
        return false;
      }
      continue;
    }
    const scenery_batches::Segment* segment = nullptr;
    for (const scenery_batches::Segment& g : joined->segments) {
      if (g.records.front() == material) {
        segment = &g;
        break;
      }
    }
    if (!segment) {
      continue;  // with its segment
    }
    scenery_batches::Groups& groups = *segment->groups;
    if (groups.made && !CheckGroups(*joined, *segment, groups, m.float4_values())) {
      scenery_batches::ResetGroups(groups);
    }
    if (!groups.made) {
      MakeGroups(*joined, *segment, groups, m, [&](const PlainRecord& rec, uint32_t k) {
        const uint32_t from = m.texture_provider();
        const uint32_t args[3] = {from, rec.At(rec.xpr_index_address() + 4 * k),
                                  rec.At(rec.texture_index_address() + 4 * k)};
        return provider_slots.XprTexture(args, 0x821473D0, [&] {
          return schema::TextureProviderVtable(provider_vtable.Of(from)).xpr_texture_5();
        });
      });
    }
    for (size_t n = 0; n < segment->records.size(); n++) {
      const int32_t g = groups.group_of[n];
      if (g < 0) {
        if (!gather(segment->records[n], nullptr)) {
          return false;
        }
      } else if (groups.groups[size_t(g)].members.front() == n) {
        if (!gather(segment->records[n], &groups.groups[size_t(g)])) {
          return false;
        }
      }
    }
  }
  return true;
}

// A shape's two groups' draws in kept vectors (game thread): the outermost
// call's are kept from shape to shape; a nested one (a guest call inside
// drawing another shape) gets vectors of its own. `Tag` gives each caller
// its own kept pair.
template <int Tag>
struct ScratchDraws {
  ScratchDraws() : ours(++users == 1 ? kept : nested) {
    ours[0].clear();
    ours[1].clear();
  }
  ~ScratchDraws() { --users; }
  ScratchDraws(const ScratchDraws&) = delete;
  ScratchDraws& operator=(const ScratchDraws&) = delete;

  static inline std::vector<draws::Draw> kept[2];
  static inline int users = 0;
  std::vector<draws::Draw> nested[2];
  std::vector<draws::Draw>* const ours;
};

// --- The kept course draws (docs/draws.md, Kept draws) ---
//
// A course pass's shape (no loose view, no draw hook, its copy a plan's),
// both groups' finished draws kept by shape, pair offset and c76 address,
// made once (the first draw, through GatherShapeDraws) and then patched per
// pass: the pass's blocks, the animated textures, lone materials' scrolled
// offsets (KeptMaterial), with the material blocks sent when their bytes
// differ (SendMaterial, as Make sends them). Segments whose groups' members
// scroll get CheckGroups each pass as before. Dropped when the plan is
// (the model released or built again: Plan::dropped), when a segment's
// groups are made again (Groups::generation), or when the model words the
// draws were made from differ. Game thread only.
struct KeptShape {
  std::shared_ptr<const scenery_batches::Plan> plan;  // keeps its pointers good
  const scenery_batches::Shape* joined = nullptr;
  uint32_t model = 0, c76_from = 0;
  uint32_t words[6] = {};  // the model's words they were made from (KeptWords)
  struct SegmentRef {
    const scenery_batches::Segment* segment;
    uint32_t generation;
    bool scrolls;  // a group member with a float4 entry: CheckGroups each pass
  };
  std::vector<SegmentRef> segments;
  bool any_animated = false;
  std::vector<draws::Draw> draws[2];
  std::vector<KeptMaterial> materials[2];
};
std::unordered_map<uint64_t, KeptShape, base::IntHash> g_kept;
uint32_t g_kept_generation = UINT32_MAX;  // scenery_batches::Generation's last seen
uint32_t g_kept_textures_generation = UINT32_MAX;  // SharedTexturesGeneration's

uint64_t KeptKey(uint32_t at, uint32_t pair_offset, uint32_t c76) {
  return uint64_t(at) << 32 | uint64_t(pair_offset & 0xFF) << 24 | (c76 & 0xFFFFFF);
}

void KeptWords(const SceneryModelWords& m, uint32_t out[6]) {
  out[0] = m.vtable().address;
  out[1] = m.shader_pairs();
  out[2] = m.texture_provider();
  out[3] = m.float4_values();
  out[4] = m.sampler_state_24();
  out[5] = m.animations();
}

struct KeptStats {
  uint64_t kept = 0, made = 0, dropped = 0, checks = 0, mismatches = 0;
};
KeptStats g_kept_stats;

// The kept shape's draws patched for this pass, or null (not kept, or no
// longer good: made again by the caller).
KeptShape* PatchKept(uint64_t key, uint32_t model, const scenery_batches::Shape* joined,
                     uint32_t c76_from) {
  // A draw's textures are the course set's, shared by its models, or its
  // model's own, which come and go with the model (AreaModel::Parse and
  // Reset). So when a model is built or released (the course's areas
  // streaming in and out, about every 2 s in a race) only its draws go, by
  // its plan's flag, and when the set's textures are, all of them.
  if (const uint32_t textures = scenery_batches::SharedTexturesGeneration();
      textures != g_kept_textures_generation) [[unlikely]] {
    g_kept_stats.dropped += g_kept.size();
    g_kept.clear();
    g_kept_textures_generation = textures;
  }
  if (const uint32_t generation = scenery_batches::Generation();
      generation != g_kept_generation) [[unlikely]] {
    const debug::tick_parts::Scope part("kept scenery draws dropped");
    g_kept_stats.dropped += std::erase_if(g_kept, [](const auto& e) {
      return e.second.plan->dropped->load(std::memory_order_acquire);
    });
    g_kept_generation = generation;
  }
  auto it = g_kept.find(key);
  if (it == g_kept.end()) {
    return nullptr;
  }
  KeptShape& k = it->second;
  auto drop = [&]() -> KeptShape* {
    g_kept_stats.dropped++;
    g_kept.erase(it);
    return nullptr;
  };
  if (k.plan->dropped->load(std::memory_order_acquire) || k.model != model ||
      k.joined != joined || k.c76_from != c76_from) {
    return drop();
  }
  const SceneryModelWords m(model);
  uint32_t words[6];
  KeptWords(m, words);
  if (std::memcmp(words, k.words, sizeof(words)) != 0) {
    return drop();
  }
  for (const KeptShape::SegmentRef& r : k.segments) {
    const scenery_batches::Groups& groups = *r.segment->groups;
    if (!groups.made || groups.generation != r.generation) {
      return drop();
    }
  }
  const draws::course_frame::Blocks frame = draws::course_frame::Current();
  if (!frame.pass || !frame.lights) {
    return nullptr;  // (Make refuses: the old path counts it)
  }
  // Texture scrolling in merged groups: their vertices' offsets written
  // again, or the groups made again (dropped).
  for (const KeptShape::SegmentRef& r : k.segments) {
    if (r.scrolls &&
        !CheckGroups(*joined, *r.segment, *r.segment->groups, words[3])) {
      scenery_batches::ResetGroups(*r.segment->groups);
      return drop();
    }
  }
  const models::Provider* provider = nullptr;
  if (k.any_animated) {
    provider = models::ProviderAt(words[2]);
    if (!provider) {
      return drop();
    }
  }
  draws::course_meshes::Flush();
  using namespace draws::course::material;
  for (int g = 0; g < 2; g++) {
    for (size_t i = 0; i < k.draws[g].size(); i++) {
      draws::Draw& d = k.draws[g][i];
      KeptMaterial& km = k.materials[g][i];
      d.blocks[0] = frame.pass;
      d.blocks[2] = frame.lights;
      for (uint32_t a = 0; a < km.animated; a++) {
        const uint32_t entry = AnimationCurrentFrame(words[5], km.anim_index[a]);
        d.textures[km.anim_binding[a]].value =
            entry == 0 ? 0
                       : uint32_t(provider->GetXprTexture(AnimationWord(entry),
                                                          AnimationWord(entry + 4)));
      }
      for (uint32_t j = 0; j < 4; j++) {
        if (km.scroll[j] == 0) {
          continue;
        }
        uint32_t c[3];
        LoadDataWords(km.scroll[j], 3, c);
        if (j < 2) {
          km.bytes[kTexOffsets * 4 + 2 * j] = AsFloat(CopiedFloat(c[0]));
          km.bytes[kTexOffsets * 4 + 2 * j + 1] = AsFloat(CopiedFloat(c[1]));
        }
        km.bytes[kModTexAlpha * 4 + j] = AsFloat(CopiedFloat(c[2]));
      }
      d.blocks[3] = draws::course_draws::SendMaterial(km.group, km.lone, km.bytes);
    }
  }
  g_kept_stats.kept++;
  return &k;
}

// A shape's draws just made (GatherShapeDraws with `captures`) kept, when
// they can be.
void Keep(uint64_t key, uint32_t model, uint32_t at, const scenery_batches::Shape* joined,
          uint32_t c76_from, const std::shared_ptr<const scenery_batches::Plan>& plan,
          std::vector<draws::Draw>* made, std::vector<KeptMaterial>* materials,
          const KeptCapture* captures) {
  if (!plan || !captures[0].keepable || !captures[1].keepable ||
      scenery_batches::Generation() != g_kept_generation ||
      scenery_batches::SharedTexturesGeneration() != g_kept_textures_generation) {
    return;
  }
  KeptShape k;
  k.plan = plan;
  k.joined = joined;
  k.model = model;
  k.c76_from = c76_from;
  const SceneryModelWords m(model);
  KeptWords(m, k.words);
  k.any_animated = captures[0].any_animated || captures[1].any_animated;
  if (joined) {
    const PlainShape sh(at);
    const uint32_t first = FirstIn(sh, 0);
    const int32_t count = CountIn(sh, 0);
    for (int32_t i = 0; i < count; i++) {
      if (size_t(i) >= joined->joined.size() || !joined->joined[size_t(i)]) {
        continue;
      }
      const uint32_t material = first + 512 * uint32_t(i);
      for (const scenery_batches::Segment& seg : joined->segments) {
        if (seg.records.front() != material) {
          continue;
        }
        const scenery_batches::Groups& groups = *seg.groups;
        if (!groups.made) {
          return;
        }
        bool scrolls = false;
        for (const scenery_batches::Group& g : groups.groups) {
          for (uint32_t n : g.members) {
            const PlainRecord rec(seg.records[n]);
            const uint32_t textures = std::min(rec.texture_count(), 3u);
            for (uint32_t t = 0; t < textures; t++) {
              scrolls |= int32_t(rec.At(rec.color_index_address() + 4 * t)) != -1;
            }
          }
        }
        k.segments.push_back({&seg, groups.generation, scrolls});
        break;
      }
    }
  }
  for (int g = 0; g < 2; g++) {
    k.draws[g] = made[g];
    k.materials[g] = std::move(materials[g]);
    if (k.draws[g].size() != k.materials[g].size()) {
      return;
    }
  }
  g_kept_stats.made++;
  g_kept.insert_or_assign(key, std::move(k));
}

}  // namespace

bool SceneryHasEmptyDrawHook(uint32_t model) {
  return SceneryModelWords(model).vtable().draw_hook() == kEmptyFunction;
}

std::optional<SceneryDraw> SceneryDrawShape(const DrawCalls& calls,
                                            uint32_t frame, uint32_t model,
                                            uint32_t view_projection, uint32_t world,
                                            uint32_t shape, uint32_t depth_too, uint32_t c76,
                                            uint32_t range, uint32_t pair_offset,
                                            uint32_t caller_r24,
                                            const scenery_batches::Shape* joined) {
  ITC_NATIVE_RUNNING("sub_82147D88 SceneryModel::DrawShape");
  static_cast<void>(depth_too);  // (no depth pre-pass: our color draws write the depth)
  static_cast<void>(caller_r24);
  SceneryDraw draw;
  const SceneryModelWords mw(model);
  if (mw.header() == 0) {
    draw.r3 = model;
    return draw;
  }
  const uint32_t shapes = mw.shapes();
  // (A copy: a guest call inside the gathers could draw another shape.)
  const ShapeMatrices mx = MatricesFor(world, view_projection);
  if ((ShapeVisibleWith(shapes, shape, mx) & 0xFF) == 0) {
    draw.r3 = 0;
    return draw;
  }
  // The course's draws (docs/archived_docs/shader-rework.md, step 5): the shape drawn by
  // our lists, a chunk of ours a group where its entry would go; no depth
  // pre-pass (our color draws write the depth). A course pass's shape (its
  // view-projection the pass's, the identity world, no range) takes the
  // pass's blocks; others (the minimap's map, the point lists' objects) a
  // pass block of their own (LooseViewOf). A shape with a material we can't
  // draw isn't drawn (logged).
  if (draws::course_draws::Enabled()) {
    const uint32_t record_frame = frame - kRecordShapeFrame;
    guest::StoreU32(record_frame, frame);  // its back chain, as stwu
    const uint32_t at = ShapeIn(shapes, shape);
    const LooseView view = LooseViewOf(mx, range);
    ScratchDraws<0> scratch;
    std::vector<draws::Draw>* ours = scratch.ours;
    // Model::MaterialCount's (the shape's +396 block), read once.
    const PlainShape sh(at);
    const int32_t counts[2] = {CountIn(sh, 0), CountIn(sh, 1)};
    // The kept draws (KeptShape): a course pass's own shape, no draw hook.
    const bool keeping = ITC_FLAG(course_kept_draws) && view.pass_block == 0 &&
                         mw.vtable().draw_hook() == kEmptyFunction;
    const bool checking = keeping && ITC_FLAG(course_kept_draws_check);
    const uint32_t c76_from = c76 != 0 ? c76 : G::pixel_c76_after_address();
    const uint64_t key = KeptKey(at, pair_offset, c76);
    KeptShape* kept = keeping && !checking ? PatchKept(key, model, joined, c76_from) : nullptr;
    bool all = true;
    if (!kept) {
      std::optional<debug::tick_parts::Scope> part;
      if (keeping) {
        part.emplace("scenery draws made again");
      }
      CopyLookup lookup;
      std::vector<KeptMaterial> materials[2];
      KeptCapture captures[2];
      for (int32_t g = 0; g < 2; g++) {
        captures[g].materials = &materials[g];
      }
      for (int32_t g = 0; g < 2 && all; g++) {
        all = counts[g] == 0 ||
              GatherShapeDraws(calls, record_frame, model, shape, at, g, c76, pair_offset,
                               joined, view, lookup, ours[g], keeping ? &captures[g] : nullptr);
      }
      if (all && keeping) {
        const uint32_t provider = mw.texture_provider();
        std::shared_ptr<const scenery_batches::Plan> plan =
            joined ? scenery_batches::Find(model) : lookup.plan;
        if (provider != 0 && !models::ProviderAt(provider)) {
          plan = nullptr;  // (its textures through guest calls)
        }
        if (checking) {
          // The kept draws patched after the old way's (which made its
          // CheckGroups writes), compared with them.
          if (KeptShape* k = PatchKept(key, model, joined, c76_from)) {
            g_kept_stats.checks++;
            for (int g = 0; g < 2; g++) {
              const char* what = nullptr;
              size_t at_draw = 0;
              if (k->draws[g].size() != ours[g].size()) {
                what = "draw count";
              }
              for (size_t i = 0; !what && i < ours[g].size(); i++) {
                what = draws::course_draws::DrawDifference(k->draws[g][i], ours[g][i]);
                if (!what && std::memcmp(k->materials[g][i].bytes, materials[g][i].bytes,
                                         sizeof(materials[g][i].bytes)) != 0) {
                  what = "material bytes";
                }
                at_draw = i;
              }
              if (what) {
                if (g_kept_stats.mismatches++ < 40) {
                  ITC_LOG_ERROR("course kept draws check: model {:08X} shape {} group {} pair "
                                "offset {} draw {}: {} differs",
                                model, shape, g, pair_offset, at_draw, what);
                }
              }
            }
            if (g_kept_stats.checks % 200000 == 0) {
              ITC_LOG_INFO("course kept draws check: {} shapes checked, {} mismatches",
                           g_kept_stats.checks, g_kept_stats.mismatches);
            }
            kept = k;
          } else {
            Keep(key, model, at, joined, c76_from, plan, ours, materials, captures);
          }
        } else {
          Keep(key, model, at, joined, c76_from, plan, ours, materials, captures);
        }
      }
    }
    if (kept) {
      ours = kept->draws;
      all = true;
    }
    g_gather.shapes++;
    if (g_gather.shapes % 100000 == 1) {
      ITC_LOG_INFO("scenery_lists: course shapes {} (recorded as before: {} without a copy, {} "
                   "a model's own pair, {} a draw hook, {} no shaders, {} no program, {} no "
                   "pass, {} no mesh)",
                   g_gather.shapes, g_gather.no_copy, g_gather.own_pair, g_gather.hook,
                   g_gather.refused[1], g_gather.refused[2], g_gather.refused[3],
                   g_gather.refused[4]);
      ITC_LOG_INFO("scenery_lists: kept course draws: {} shapes from kept draws, {} made, {} "
                   "dropped, {} kept now",
                   g_kept_stats.kept, g_kept_stats.made, g_kept_stats.dropped, g_kept.size());
    }
    if (all) {
      // The sort depth RecordObject records (world times view-projection).
      const double depth = SortDepth(mx);
      struct Group {
        int32_t group;
        uint32_t key;
        bool negate;
        uint32_t lr;
      };
      const Group groups[2] = {{0, G::group0_key_address(), true, 0x82147EA8},
                               {1, G::group1_key_address(), false, 0x82147F1C}};
      draw.queued = false;
      draw.r3 = 0;
      for (const Group& g : groups) {
        if (counts[g.group] == 0 || ours[g.group].empty()) {
          draw.queued = false;
          draw.r3 = 0;
          continue;
        }
        const uint32_t our_list = draws::course_draws::RecordList(ours[g.group]);
        draw.r3 = calls.submit(calls.user, RecordSceneListMarker(our_list),
                               guest::LoadU32(g.key), g.negate ? -depth : depth, frame, g.lr);
        draw.queued = true;
      }
      return draw;
    }
  }
  return NotDrawn<SceneryDraw>("SceneryModel::DrawShape", model, shape);
}

// --- Model::RecordShape and Model::DrawShape (models.md, scenery-lists.md) ---

namespace {

}  // namespace

namespace {

// Why GatherModelShapeDraws last refused a material, for the "not drawn" log.
const char* g_model_refusal = "";

// Model::DrawShape's shape as our draws (docs/archived_docs/shader-rework.md, step 5): each
// material of `group` a draw alone from the shape's copy (batches.h,
// ShapeCopy), what ModelRecordShapeChecked records for it gathered (its
// shaders' kind, c13 and its hook, pixel c63-c67, the blend from the models'
// table, the alpha test and cull, the provider's textures and sampler
// states, the environment textures, c76), no command written. False when a
// material can't be drawn so (no copy, a model's own pair that isn't one of
// our kinds, no mesh): the shape is then recorded as before.
bool GatherModelShapeDraws(const DrawCalls& calls, uint32_t frame, uint32_t model,
                           uint32_t shape, uint32_t at, int32_t group, uint32_t c76,
                           const LooseView& view, CopyLookup& lookup,
                           std::vector<draws::Draw>& out) {
  const int32_t count = CountAt(at, group);
  if (count <= 0) {
    return true;
  }
  if (!lookup.done) {
    lookup.done = true;
    if (Shape(at).skinned() != 1) {
      lookup.plan = scenery_batches::CopyOf(at, &lookup.copy);
      if (!lookup.copy) {
        lookup.copy = scenery_batches::OwnCopyOf(model, shape);  // a model not the course's
      }
    }
  }
  const scenery_batches::ShapeCopy* const copy = lookup.copy;
  if (!copy) {
    g_gather.no_copy++;
    g_model_refusal = Shape(at).skinned() == 1 ? "no copy (a skinned shape)" : "no copy of the shape";
    return false;
  }
  ProviderSlots slots(calls, frame, [] {});
  const ModelView mv(model);
  const uint32_t hook = mv.vtable().draw_hook();
  const uint32_t provider = mv.texture_provider().address;
  const uint32_t float4_values = mv.float4_values();
  const double one = Lfs(G::one_address());
  const double zero = Lfs(G::zero_address());
  const uint32_t one_bits = std::bit_cast<uint32_t>(float(one));
  const uint32_t zero_bits = std::bit_cast<uint32_t>(float(zero));
  const uint32_t first = FirstAt(at, group);
  for (int32_t i = 0; i < count; i++) {
    const uint32_t material = first + 512 * uint32_t(i);
    const PlainRecord rec(material);
    const scenery_batches::MaterialCopy* mc = copy->Of(material);
    if (!mc || mc->primitives == 0) {
      continue;  // nothing drawn (the recorder's copy draw draws nothing)
    }
    draws::course_draws::GroupDraw ours;
    ours.pass_block = view.pass_block;
    ours.lights_block = view.lights_block;
    ours.world_identity = view.world_identity;
    ours.key = view.pass_block ? view.keys[group != 0] : 0;
    if (rec.shared_pair() == 0) {
      ours.pair = OwnPair(mv.shader_pairs().address, rec.shader_pair(), ours.vertex_object,
                          ours.pixel_object);
      if (ours.pair == 0) {
        g_gather.own_pair++;
        g_model_refusal = "its own shader pair, not one of our kinds";
        return false;
      }
    } else {
      ours.pair = rec.shared_pair();
      ours.vertex_object = models::SharedVertexShader(ours.pair);
      ours.pixel_object = models::SharedPixelShader(ours.pair);
    }
    // Vertex c9-c12 (the textures' offsets, x and y) and the textures'
    // third floats (pixel c67, ones where no texture).
    uint32_t thirds[4] = {one_bits, one_bits, one_bits, one_bits};
    for (uint32_t j = 0; j < rec.texture_count() && j < 4; j++) {
      const int32_t index = int32_t(rec.At(rec.color_index_address() + 4 * j));
      uint32_t xy[2];
      if (index != -1) {
        uint32_t c[3];
        guest::LoadWords((uint32_t(index) << 4) + float4_values, 3, c);
        xy[0] = CopiedFloat(c[0]);
        xy[1] = CopiedFloat(c[1]);
        thirds[j] = CopiedFloat(c[2]);
      } else {
        xy[0] = xy[1] = zero_bits;
        thirds[j] = CopiedFloat(rec.At(rec.texture_float_address() + 4 * j));
      }
      if (j < 2) {
        ours.offsets[2 * j] = xy[0];
        ours.offsets[2 * j + 1] = xy[1];
      }
    }
    rec.Words(0, 4, ours.c13);
    uint32_t blend_mode = rec.blend_mode();
    if (hook != kEmptyFunction) {
      slots.Forget();
      CallDrawHook(calls, frame, hook, 0x82595A9C, model, shape, uint32_t(i), ours.c13,
                   blend_mode);
    }
    // Pixel c63-c67 as ModelRecordShapeChecked copies them.
    {
      uint32_t* w = ours.pixel;
      rec.Words(64, 4, w + 0);
      rec.Words(80, 4, w + 4);
      w[7] = CopiedFloat(rec.At(material + 92));
      rec.Words(16, 4, w + 8);
      w[11] = CopiedFloat(rec.At(rec.pixel_c64_z_address()));
      rec.Words(32, 4, w + 12);
      std::copy(thirds, thirds + 4, w + 16);
    }
    ours.blend_control = guest::LoadU32((blend_mode << 2) + G::model_blend_states_address());
    if (group == 0) {
      ours.alpha_test = rec.render_state_96() != 0;
      ours.alpha_ref = ours.alpha_test ? 64 : rec.render_state_100();
    } else {
      // Group 1's records set no alpha test: the state head's (reference 0).
      ours.alpha_test = draws::course_draws::HeadBefore(view.keys[1]).alpha_test;
      ours.alpha_ref = 0;
    }
    ours.cull = rec.cull_mode();
    if (provider != 0 && rec.texture_count() != 0) {
      for (uint32_t k = 0; k < rec.texture_count() && k < 4; k++) {
        const uint32_t args[3] = {provider, rec.At(rec.xpr_index_address() + 4 * k),
                                  rec.At(rec.texture_index_address() + 4 * k)};
        ours.textures[k] = slots.XprTexture(args, 0x82595CBC, [provider] {
          return schema::TextureProvider(provider).vtable().xpr_texture_5();
        });
        ours.address_u[k] = rec.At(rec.sampler_state_0_address() + 4 * k);
        ours.address_v[k] = rec.At(rec.sampler_state_4_address() + 4 * k);
      }
      // (The model's recorder sets only the samplers' LOD bias; the filters
      // are the state head's: min, mag and mip 1.)
      ours.mip_filter = 1;
      ours.filter = 1;
      ours.max_anisotropy = 0;
      ours.lod_bias = guest::LoadU32(Shape(at).sampler_state_28_address());
    }
    for (const auto& [bit, function_slot, lr] :
         {std::tuple<uint32_t, uint32_t, uint32_t>{2, 24, 0x82595E18},
          std::tuple<uint32_t, uint32_t, uint32_t>{4, 20, 0x82595E88}}) {
      if ((rec.flags() & bit) == 0 || int32_t(rec.environment_arg_1()) == -1 ||
          int32_t(rec.environment_arg_0()) == -1) {
        continue;
      }
      const uint32_t args[3] = {provider, rec.environment_arg_1(), rec.environment_arg_0()};
      ours.environment = slots.XprTexture(args, lr, [provider, function_slot] {
        return function_slot == 24 ? schema::TextureProvider(provider).vtable().xpr_texture_6()
                                   : schema::TextureProvider(provider).vtable().xpr_texture_5();
      });
    }
    ours.has_c76 = true;
    guest::LoadWords(c76 != 0 ? c76 : G::pixel_c76_after_address(), 4, ours.c76);
    ours.copy = copy;
    ours.record = material;
    draws::course_draws::Refusal why = draws::course_draws::Refusal::kNone;
    if (!draws::course_draws::Make(ours, out.emplace_back(), &why)) {
      out.pop_back();
      g_gather.refused[uint32_t(why) % 5]++;
      g_model_refusal = "course_draws refused it (see its counts)";
      return false;
    }
  }
  return true;
}

}  // namespace

namespace {

// Model::DrawShape's shape drawn through the cars' programs
// (draws/cars/cars.h, PartReady and RecordPartGroup), a marker entry a group
// at the keys and depths the course path gives; nullopt when the cars' draws
// can't take every material.
std::optional<SceneryDraw> ModelDrawAsPart(const DrawCalls& calls, uint32_t frame,
                                           uint32_t model, uint32_t view_projection,
                                           uint32_t world, uint32_t shape) {
  const uint32_t record_frame = frame - kModelRecordMaterialsFrame;
  draws::cars::PartGroup groups[2];
  draws::cars::PartGroup ours[2];
  uint32_t ours_count = 0;
  const uint32_t keys[2] = {G::group0_key_address(), G::group1_key_address()};
  guest::StoreU32(record_frame, frame);  // its back chain, as stwu
  const PartDraws* const kept = KeptPartDraws(calls, record_frame, model, shape);
  if (!kept) {
    return std::nullopt;
  }
  for (int32_t g = 0; g < 2; g++) {
    groups[g].group = g;
    groups[g].key = guest::LoadU32(keys[g]);
    groups[g].materials = kept->groups[g];
    if (!groups[g].materials.empty()) {
      ours[ours_count++] = groups[g];
    }
  }
  if (ours_count == 0 ||
      !draws::cars::PartReady(model, shape, ours, ours_count, kept->serial)) {
    return std::nullopt;
  }
  float object[36];
  ObjectValues(view_projection, world, object);
  {
    uint32_t w[16], v[16];
    guest::LoadWords(world, 16, w);
    guest::LoadWords(view_projection, 16, v);
    if (const std::optional<RelativeMatrices> relative = RelativeOf(w, v)) {
      static const uint32_t at = memory::NewBlob(128, "a relative model's matrices");
      guest::StoreWords(at, 16, reinterpret_cast<const uint32_t*>(relative->world.data()));
      guest::StoreWords(at + 64, 16,
                        reinterpret_cast<const uint32_t*>(relative->view_projection.data()));
      ObjectValues(at + 64, at, object);
    }
  }
  const float* const lights = SceneLightsValuesCached();
  const double depth = double(object[14]);  // the recorded constants' +72
  const bool negate[2] = {true, false};
  const uint32_t lrs[2] = {0x82596C38, 0x82596CA8};
  SceneryDraw draw;
  draw.queued = false;
  draw.r3 = 0;
  for (int32_t g = 0; g < 2; g++) {
    if (groups[g].materials.empty()) {
      continue;
    }
    const uint32_t our_list =
        draws::cars::RecordPartGroup(model, shape, groups[g], object, lights);
    draw.r3 = calls.submit(calls.user, RecordSceneListMarker(our_list), groups[g].key,
                           negate[g] ? -depth : depth, frame, lrs[g]);
    draw.queued = true;
  }
  static bool logged = false;
  if (!logged) {
    logged = true;
    ITC_LOG_INFO("Model::DrawShape: model {:08X} shape {} drawn through the cars' programs",
                 model, shape);
  }
  return draw;
}

}  // namespace

namespace {

// Model::DrawShape's groups from its record on (the model loaded, the shape
// visible or not tested), as Model::RecordShape(model, shape, group, 1, c76,
// range) would have recorded them: a marker entry a group handed to the
// render queue at the group's key ([0x8296B90C] with minus the depth,
// [0x8296B900] with it, read as the call finds them). `who` names the caller
// in the logs.
SceneryDraw ModelDrawShapeGroups(const DrawCalls& calls, uint32_t frame, uint32_t model,
                                 uint32_t shapes, uint32_t view_projection, uint32_t world,
                                 uint32_t shape, uint32_t c76, uint32_t range,
                                 const char* who) {
  SceneryDraw draw;
  // Our draws (docs/archived_docs/shader-rework.md, step 5: the course set's model and the
  // other models drawn so), as SceneryDrawShape's: a marker entry a group
  // where its entry would go, nothing else recorded (no depth pre-pass: our
  // color draws write the depth).
  if (draws::course_draws::Enabled()) {
    const uint32_t record_frame = frame - kModelRecordShapeFrame;
    guest::StoreU32(record_frame, frame);  // its back chain, as stwu
    const ShapeMatrices mx = MatricesFor(world, view_projection);
    const LooseView view = LooseViewOf(mx, range);
    ScratchDraws<1> scratch;
    std::vector<draws::Draw>* const ours = scratch.ours;
    const uint32_t at = ShapeIn(shapes, shape);
    // Model::MaterialCount's (the shape's +396 block), read once.
    const PlainShape sh(at);
    const int32_t counts[2] = {CountIn(sh, 0), CountIn(sh, 1)};
    CopyLookup lookup;
    bool all = true;
    for (int32_t g = 0; g < 2 && all; g++) {
      all = counts[g] == 0 || GatherModelShapeDraws(calls, record_frame, model, shape, at, g,
                                                    c76, view, lookup, ours[g]);
    }
    if (all) {
      const double depth = SortDepth(mx);
      struct Group {
        int32_t group;
        uint32_t key;
        bool negate;
        uint32_t lr;
      };
      const Group groups[2] = {{0, G::group0_key_address(), true, 0x82596C38},
                               {1, G::group1_key_address(), false, 0x82596CA8}};
      draw.queued = false;
      draw.r3 = 0;
      for (const Group& g : groups) {
        if (counts[g.group] == 0 || ours[g.group].empty()) {
          continue;
        }
        const uint32_t our_list = draws::course_draws::RecordList(ours[g.group]);
        draw.r3 = calls.submit(calls.user, RecordSceneListMarker(our_list),
                               guest::LoadU32(g.key), g.negate ? -depth : depth, frame, g.lr);
        draw.queued = true;
      }
      return draw;
    }
  }
  // A model whose materials use the car parts' shaders (the garage stage's
  // floor, Floor::Draw sub_820C8480: its own pair, vs_C5A6F2B6 and
  // ps_9C3EB092, the parts' ps_00):
  // drawn through the cars' programs as car_draw's ModelDrawOurs draws a
  // part, the object and the scene's lights given as values.
  if (std::optional<SceneryDraw> part = ModelDrawAsPart(calls, frame, model, view_projection,
                                                        world, shape)) {
    return *part;
  }
  static int reasons_logged = 0;
  if (reasons_logged++ < 10) {
    ITC_LOG_ERROR("{}: model {:08X} shape {}: {} (materials {} and {})", who, model, shape,
                  g_model_refusal, models::MaterialCount(model, shape, 0),
                  models::MaterialCount(model, shape, 1));
  }
  return NotDrawn<SceneryDraw>(who, model, shape);
}

}  // namespace

std::optional<SceneryDraw> ModelDrawShape(const DrawCalls& calls, uint32_t frame,
                                          uint32_t model, uint32_t view_projection,
                                          uint32_t world, uint32_t shape, uint32_t depth_too,
                                          uint32_t c76, uint32_t range, uint32_t caller_r24) {
  ITC_NATIVE_RUNNING("sub_82596B18 Model::DrawShape");
  static_cast<void>(depth_too);  // (no depth pre-pass: our color draws write the depth)
  static_cast<void>(caller_r24);
  SceneryDraw draw;
  if (ModelView(model).header().address == 0) {
    draw.r3 = model;
    return draw;
  }
  const uint32_t shapes = ModelWords(model).shapes();
  if ((ShapeVisibleWith(shapes, shape, MatricesFor(world, view_projection)) & 0xFF) == 0) {
    draw.r3 = 0;
    return draw;
  }
  return ModelDrawShapeGroups(calls, frame, model, shapes, view_projection, world, shape, c76,
                              range, "Model::DrawShape");
}

// --- The accessories' shapes (accessories.md) ---

SceneryDraw AccessoryDrawShape(const DrawCalls& calls, uint32_t frame, uint32_t accessory,
                               uint32_t view_projection, uint32_t world, uint32_t shape) {
  ITC_NATIVE_RUNNING("sub_820EF790 Accessory::DrawShape");
  // The two keys raised by the shape's +436 (each at most 682, compared
  // unsigned), put back after its groups.
  const uint32_t key0 = G::group0_key(), key1 = G::group1_key();
  const uint32_t shapes = ModelWords(accessory).shapes();
  const uint32_t raise = guest::LoadU32(ShapeIn(shapes, shape) + 436);
  G::set_group0_key(std::min(raise + key0, 682u));
  G::set_group1_key(std::min(raise + key1, 682u));
  // Model::RecordShape(accessory, shape, group, 1, 0, 0) for each group:
  // no c76, no range; no header or visibility test (the original has none).
  const SceneryDraw draw = ModelDrawShapeGroups(calls, frame, accessory, shapes,
                                                view_projection, world, shape, 0, 0,
                                                "Accessory::DrawShape");
  G::set_group0_key(key0);
  G::set_group1_key(key1);
  return draw;
}

SceneryDraw AccessoryDrawShapes(const DrawCalls& calls, uint32_t stack, uint32_t accessory,
                                uint32_t view_projection, uint32_t world,
                                uint32_t view_projection_2, uint32_t world_2,
                                uint32_t depth_too, int32_t shape) {
  ITC_NATIVE_RUNNING("sub_820EF9B8 Accessory::DrawShapes");
  // The second view-projection, its world and the depth pass went into
  // Accessory::DrawShape's depth entries only: no depth pre-pass here (our
  // color draws write the depth), as Model::DrawShape's.
  static_cast<void>(view_projection_2);
  static_cast<void>(world_2);
  static_cast<void>(depth_too);
  // The frames, their back chains written as the originals' stwu: its own
  // (192 bytes) and Accessory::DrawShape's below it (208).
  const uint32_t frame = stack - kAccessoryDrawShapesFrame;
  guest::StoreU32(frame, stack);
  const uint32_t shape_frame = frame - kAccessoryDrawShapeFrame;
  guest::StoreU32(shape_frame, frame);
  // -1: every shape (+412); another index draws shape 0 only when it's 0
  // (the original's loop runs from it while below 1).
  int32_t first = shape, end = 1;
  if (shape == -1) {
    first = 0;
    end = int32_t(ModelView(accessory).shape_count());
  }
  SceneryDraw draw;
  draw.r3 = 0;
  for (int32_t s = first; s < end; s++) {
    draw = AccessoryDrawShape(calls, shape_frame, accessory, view_projection, world,
                              uint32_t(s));
  }
  return draw;
}

// --- Model::RecordMaterials (models.md) ---

namespace {

constexpr uint32_t kRenderTarget = 0x8209F7A8;     // CameraPasses::RenderTarget

// Where a material's textures come from (the original's branches).
enum class TextureSource {
  kUntextured,      // no provider or no textures, no shared pair: 4 samplers unset
  kNone,            // a shared pair other than 1000-1004: nothing
  kModel444,        // pairs 1000 and 1004: the model's +444 as sampler 0
  kProvider1001,    // pair 1001: the provider's first texture
  kTwo1002,         // pair 1002: the provider's first, then the model's +444
  kProvider1003,    // pair 1003 without the replacement: the provider's first
  kReplaced1003,    // pair 1003: each texture, +460 where its id is +436's
  kModel452,        // category 3 with one texture: the model's +452
  kRenderTarget,    // category 5 with one texture: CameraPasses::RenderTarget(0)
  kFill456,         // the model's +456 for every texture
  kFill460,         // the model's +460 for every texture
  kProvider,        // the provider's slot 5 for every texture
};

// The model's words through ModelWords (read once a call: the part model's
// +432 to +460 the first time past the first check, where the original
// always reads +460); the record's through its bytes.
// `replaced`: the record's first texture is the one the part replaces.
TextureSource SourceWith(ModelWords& part, uint32_t pair, int32_t textures, int32_t category,
                         bool replaced) {
  if ((part.texture_provider() == 0 || textures == 0) && pair == 0) {
    return TextureSource::kUntextured;
  }
  if (pair != 0) {
    switch (pair) {
      case 1000:
      case 1004:
        return TextureSource::kModel444;
      case 1001:
        return TextureSource::kProvider1001;
      case 1002:
        return TextureSource::kTwo1002;
      case 1003:
        return replaced ? TextureSource::kReplaced1003 : TextureSource::kProvider1003;
      default:
        return TextureSource::kNone;
    }
  }
  switch (category) {
    case 3:
      return part.category3_texture() != 0 && textures == 1 ? TextureSource::kModel452
                                                            : TextureSource::kProvider;
    case 5:
      return textures == 1 ? TextureSource::kRenderTarget : TextureSource::kProvider;
    default:
      if (int32_t(part.use_override_texture()) != 0 && part.override_texture() != 0) {
        return TextureSource::kFill456;
      }
      return replaced ? TextureSource::kFill460 : TextureSource::kProvider;
  }
}

TextureSource SourceOf(ModelWords& part, const PlainRecord& rec) {
  return SourceWith(part, rec.shared_pair(), int32_t(rec.texture_count()),
                    int32_t(rec.category()),
                    part.replacement_texture() != 0 &&
                        rec.texture_index() == part.replaced_texture_index());
}

// Whether sampler 6 is set (the environment texture and its states).
bool SetsSampler6(const PlainRecord& rec) {
  if ((rec.flags() & 4) != 0 || rec.shared_pair() == 0) {
    return true;
  }
  switch (int32_t(rec.category())) {
    case 1:
    case 2:
    case 7:
    case 9:
    case 10:
      return true;
    default:
      return false;
  }
}

// The provider's slot 5 for texture `k` (its ids at +144 and +176), the
// cursor stored back before a guest call (`slots`' flush).
template <typename Slots>
uint32_t ProviderTexture(Slots& slots, ModelWords& words, const PlainRecord& rec, uint32_t k,
                         uint32_t lr) {
  const uint32_t provider = words.texture_provider();
  const uint32_t args[3] = {provider, rec.At(rec.xpr_index_address() + 4 * k),
                            rec.At(rec.texture_index_address() + 4 * k)};
  return slots.XprTexture(args, lr, [&words] { return words.provider_vtable().xpr_texture_5(); });
}

}  // namespace

std::optional<PartMaterial> PartMaterialInfo(uint32_t model, uint32_t record) {
  ModelWords words(model);
  const PlainRecord rec(record);
  PartMaterial m;
  const uint32_t pair = rec.shared_pair();
  if (pair == 0 && words.force_pair_1005() == 0) {
    const schema::ModelShaderPair p((rec.shader_pair() << 4) + words.shader_pairs());
    m.vertex_shader = p.vertex_shader();
    m.pixel_shader = p.pixel_shader();
  } else {
    const uint32_t shared = words.force_pair_1005() != 0 ? 1005 : pair == 1004 ? 1000 : pair;
    m.vertex_shader = models::SharedVertexShader(shared);
    m.pixel_shader = models::SharedPixelShader(shared);
  }
  m.blend = guest::LoadU32((rec.blend_mode() << 2) + G::car_blend_states_address());
  m.render_state_96 = rec.render_state_96() != 0 ? 1 : 0;
  m.render_state_100 = rec.render_state_100();
  m.render_target = SourceOf(words, rec) == TextureSource::kRenderTarget;
  m.textures = uint32_t(std::max(int32_t(rec.texture_count()), 0));
  m.index_buffer = rec.index_buffer_address();
  m.primitive_type = rec.primitive_type();
  m.draw_count = rec.draw_count();
  return m;
}

namespace {
std::optional<PartShape> PartShapeOf(const PlainShape& sh, int32_t group) {
  PartShape out;
  out.skinned = sh.skinned() == 1;
  out.types[0] = sh.stream0_type();
  out.types[1] = sh.stream1_type();
  out.types[2] = sh.stream2_type();
  const auto declaration = models::VertexDeclaration(out.types[0], int32_t(out.types[1]),
                                                     out.types[2]);
  if (!declaration) {
    return std::nullopt;
  }
  out.declaration = *declaration;
  out.streams = out.types[1] == 9 || out.types[1] == 10 || out.types[2] == 6 ? 2 : 3;
  out.buffers[0] = sh.vertex_buffer0_address();
  out.buffers[1] = sh.vertex_buffer1_address();
  out.buffers[2] = sh.vertex_buffer2_address();
  out.skinned_buffers[0] = out.buffers[0];
  out.skinned_buffers[1] = sh.skinned_stream1();
  out.skinned_buffers[2] = sh.skinned_stream2();
  out.strides[0] = sh.stream0_stride();
  out.strides[1] = sh.stream1_stride();
  out.strides[2] = sh.stream2_stride();
  out.first = FirstIn(sh, group);
  out.count = CountIn(sh, group);
  return out;
}
}  // namespace

std::optional<PartShape> PartShapeInfo(uint32_t model, uint32_t shape, int32_t group) {
  ModelWords words(model);
  return PartShapeOf(PlainShape(ShapeIn(words.shapes(), shape)), group);
}

bool PartShapeInfos(uint32_t model, uint32_t shape, PartShape out[2]) {
  ModelWords words(model);
  const PlainShape sh(ShapeIn(words.shapes(), shape));
  const auto first = PartShapeOf(sh, 0);
  if (!first) {
    return false;
  }
  out[0] = *first;
  out[1] = *first;
  out[1].first = FirstIn(sh, 1);
  out[1].count = CountIn(sh, 1);
  return true;
}

namespace {
PartMaterialState MaterialStateOf(ModelWords& words, const PlainRecord& rec) {
  // As ModelRecordMaterialsChecked records them (its words, in the same
  // steps).
  PartMaterialState out;
  rec.Words(0, 4, out.c13);
  uint32_t f[4];
  rec.Words(240, 4, f);
  for (uint32_t j = 0; j < 4; j++) {
    f[j] = CopiedFloat(f[j]);
  }
  const int32_t textures = std::min(int32_t(rec.texture_count()), 4);
  for (int32_t j = 0; j < textures; j++) {
    const int32_t index = int32_t(rec.At(rec.color_index_address() + 4 * uint32_t(j)));
    double third;
    if (index != -1) {
      uint32_t c[3];
      LoadDataWords((uint32_t(index) << 4) + words.float4_values(), 3, c);
      third = double(AsFloat(c[2]));
    } else {
      third = double(AsFloat(rec.At(rec.texture_float_address() + 4 * uint32_t(j))));
    }
    f[j] = std::bit_cast<uint32_t>(float(third));
  }
  uint32_t* w = out.pixel;
  rec.Words(64, 4, w + 0);
  rec.Words(80, 4, w + 4);
  rec.Words(16, 4, w + 8);
  w[11] = CopiedFloat(rec.At(rec.pixel_c64_z_address()));
  rec.Words(32, 4, w + 12);
  std::copy(f, f + 4, w + 16);
  out.z_write = G::render_state_48_off() != 0 ? 0 : 1;
  out.alpha_test = rec.render_state_96() != 0 ? 1 : 0;
  out.alpha_ref = rec.render_state_100();
  uint32_t cull = rec.cull_mode();
  out.record_cull = cull;
  if (G::cull_swap() != 0 && (cull == 2 || cull == 6)) {
    cull = cull == 2 ? 6 : 2;
  }
  out.cull = cull;
  const uint32_t states = SourceOf(words, rec) == TextureSource::kTwo1002
                              ? 2
                              : uint32_t(std::max(textures, 0));
  for (uint32_t k = 0; k < states && k < 4; k++) {
    out.address_u[k] = rec.At(rec.sampler_state_0_address() + 4 * k);
    out.address_v[k] = rec.At(rec.sampler_state_4_address() + 4 * k);
  }
  out.sets_sampler6 = SetsSampler6(rec);
  return out;
}

void MaterialOffsets(ModelWords& words, const PlainRecord& rec, uint32_t* offsets,
                     uint32_t* thirds) {
  const uint32_t textures = std::min(std::max(int32_t(rec.texture_count()), 0), 4);
  for (uint32_t k = 0; k < 4; k++) {
    offsets[2 * k] = offsets[2 * k + 1] = 0;
    thirds[k] = 0;
    if (k < textures) {
      MaterialColor(rec, words.float4_values(), k, &offsets[2 * k], thirds[k]);
    }
  }
}
}  // namespace

PartMaterialState PartMaterialStateOf(uint32_t model, uint32_t record) {
  ModelWords words(model);
  return MaterialStateOf(words, PlainRecord(record));
}

void PartMaterialOffsets(uint32_t model, uint32_t record, uint32_t* offsets, uint32_t* thirds) {
  ModelWords words(model);
  MaterialOffsets(words, PlainRecord(record), offsets, thirds);
}

void PartMaterialStateAndOffsets(uint32_t model, uint32_t record, PartMaterialState& state,
                                 uint32_t offsets[8]) {
  ModelWords words(model);
  const PlainRecord rec(record);
  state = MaterialStateOf(words, rec);
  uint32_t thirds[4];
  MaterialOffsets(words, rec, offsets, thirds);
}

uint32_t RecordSceneListMarker(uint32_t our_list) {
  return draws::NewChunk({our_list});
}

namespace {

// The model of the List64 node `steps` from the head (0 or 1).
uint32_t ListModel(uint32_t nodes, int steps) {
  auto node_at = [&](int16_t index) { return uint32_t(int32_t(index) << 2) + nodes; };
  uint32_t node = node_at(int16_t(schema::ModelList(nodes - 4).head()));
  if (steps != 0) {
    node = node_at(int16_t(guest::LoadU16(node)));
  }
  const int32_t slot = int16_t(guest::LoadU16(node + 2));
  return guest::LoadU32(uint32_t((slot + 67) << 2) + nodes);
}

// The identity's four rows at +96 (the vector unit's stores).
void StoreIdentity(uint32_t frame) {
  for (uint32_t row = 0; row < 4; row++) {
    for (uint32_t i = 0; i < 4; i++) {
      guest::StoreU32(frame + 96 + 16 * row + 4 * i, row == i ? 0x3F800000u : 0u);
    }
  }
}

}  // namespace

std::optional<uint32_t> PointListDraw(const DrawCalls& calls, uint32_t frame,
                                      uint32_t list, uint32_t entry, uint32_t pass,
                                      uint32_t caller_r24, uint32_t r3) {
  ITC_NATIVE_RUNNING("sub_82148058 PointList::Draw");
  const schema::ModelList l(list);
  const uint32_t nodes = list + 4;
  const uint32_t points = (entry + 132) << 2;  // the entry's word, from the list
  const int32_t start = l.first_group();
  const double one = Lfs(G::one_address());
  const double zero = Lfs(G::zero_address());
  for (uint32_t offset : {108u, 124u, 140u, 156u}) {
    guest::StoreFloat(frame + offset, float(one));
  }
  for (uint32_t offset : {208u, 212u, 216u}) {
    guest::StoreFloat(frame + offset, float(zero));
  }
  guest::StoreFloat(frame + 220, float(one));
  StoreIdentity(frame);
  const uint32_t view_projection = frame + 240;
  if (!c_runtime::Memcpy(view_projection, pass + 144, 64)) {
    return std::nullopt;
  }
  r3 = view_projection;
  const double far = Lfs(G::point_range_far_address());
  const double near = Lfs(G::point_range_near_address());
  const double turn2 = Lfs(G::point_turn2_address());
  const double low = Lfs(G::point_low_address());
  const double turn = Lfs(G::point_turn_address());
  // One point: its copies and the angle on the stack, then, when its y isn't
  // below the lowest, the turned and moved identity and the model's shape 0.
  // `at` is where the point's x, y, z go (+176 or +160), `range` the range's
  // (+160 or +176).
  auto draw_point = [&](uint32_t model, uint32_t point, uint32_t at, uint32_t range,
                        uint32_t r24) {
    CopyWords(frame + 192, point, 4);
    CopyWords(frame + 224, point, 4);
    CopyFloat(frame + at, frame + 192);
    CopyFloat(frame + at + 8, frame + 200);
    CopyFloat(frame + at + 4, frame + 196);
    const double y = Lfs(frame + 196);
    CopyWords(frame + 208, frame + at, 4);
    guest::StoreFloat(frame + 80, float(Lfs(frame + 236) * turn));
    if (y < low) {
      return;
    }
    StoreIdentity(frame);
    matrix_math::RotateY(frame + 96, frame + 96, frame + 80, frame - 80);
    guest::StoreFloat(frame + 80, float(turn2));
    matrix_math::RotateY(frame + 96, frame + 96, frame + 80, frame - 80);
    car_physics::MatrixMultiplyTranslation(frame + 96, frame + 96, frame + 208,
                                           frame - 192);
    guest::StoreFloat(frame + range + 0, float(near));
    guest::StoreFloat(frame + range + 4, float(far));
    guest::StoreFloat(frame + range + 8, float(zero));
    guest::StoreFloat(frame + range + 12, float(zero));
    guest::StoreU32(frame - kSceneryDrawShapeFrame, frame);  // its back chain
    const auto draw = SceneryDrawShape(calls, frame - kSceneryDrawShapeFrame, model,
                                       view_projection, frame + 96, 0, 0, 0, frame + range, 0,
                                       r24);
    if (!draw) {
      ITC_LOG_ERROR("PointList::Draw: a draw declined after its checks");
      std::abort();
    }
    r3 = draw->r3;
  };
  // The first model at groups +616 to 2.
  const uint32_t first = ListModel(nodes, 0);
  ResetDrawState(first);
  schema::SceneryModel(first).set_texture_provider(l.texture_provider());
  schema::SceneryModel(first).set_animations(l.animations<schema::View>().address);
  uint32_t r24 = caller_r24;
  if (start < 3) {
    guest::StoreFloat(frame + 188, float(one));
    r24 = points;
    uint32_t at = uint32_t(start) << 6;
    do {
      for (int i = 0; i < 4; i++, at += 16) {
        draw_point(first, guest::LoadU32(list + points) + at, 176, 160, r24);
      }
    } while (int32_t(at) < 192);
  }
  // The second model at group 3.
  guest::StoreFloat(frame + 172, float(one));
  const uint32_t second = ListModel(nodes, 1);
  ResetDrawState(second);
  schema::SceneryModel(second).set_texture_provider(l.texture_provider());
  schema::SceneryModel(second).set_animations(l.animations<schema::View>().address);
  for (uint32_t at = 192; at < 256; at += 16) {
    draw_point(second, guest::LoadU32(list + points) + at, 160, 176, r24);
  }
  return r3;
}

// --- Our car draws' values, nothing recorded (docs/archived_docs/shader-rework.md, step 5;
// draws/cars/cars.h) ---

// The scene's eye, measured as what's drawn is.
static void EyeInto(float out[4]) {
  guest::LoadWords(G::camera_position_address(), 4, reinterpret_cast<uint32_t*>(out));
  if (draws::camera_relative::PreciseVertices()) {
    const auto& main = cameras::precise::Main();
    const auto eye = cameras::precise::Exact(G::camera_position_address());
    out[0] = float(eye[0] - main.x);
    out[1] = float(eye[1] - main.y);
    out[2] = float(eye[2] - main.z);
  }
}

void ObjectValues(uint32_t view_projection, uint32_t world, float out[36]) {
  // RecordObject's c0-c8, its steps on host matrices (no interpolation notes).
  vector_library::Mat4 copy, product;
  matrix_math::Copy(copy, MatrixAt(world));
  matrix_math::Multiply(product, copy, MatrixAt(view_projection));
  std::memcpy(out, &product, 64);
  std::memcpy(out + 16, &copy, 64);
  EyeInto(out + 32);
}

void SceneLightsValues(float out[252]) {
  // RecordSceneLights' c0-c62 (its slots' layout: the view, the eye, then
  // SceneLightsRecordDirections' and RecordProjectors' at their offsets).
  {
    vector_library::Mat4 copy;
    matrix_math::Copy(copy, MatrixAt(G::view_address()));
    std::memcpy(out, &copy, 64);
  }
  uint32_t* const w = reinterpret_cast<uint32_t*>(out);
  EyeInto(out + 16);
  uint8_t* const bytes = reinterpret_cast<uint8_t*>(out);
  auto normalize = [&](uint32_t to_float, uint32_t from, uint32_t count) {
    const uint8_t* in = guest::PlainRange(from, 16 * count);
    if (in && (from & 0xF) == 0) {
      NormalizeVectors(count, in, bytes + 4 * to_float);
    } else {
      std::memset(bytes + 4 * to_float, 0, 16 * count);
    }
  };
  normalize(20, G::light_directions_address(), 3);
  guest::LoadWords(G::headlight_eyes_address(), 32, w + 32);
  if (draws::camera_relative::PreciseVertices()) {
    // The second values of what has a place: the view and the lights.
    const auto& main = cameras::precise::Main();
    draws::camera_relative::Matrix view;
    std::memcpy(view.data(), out, 64);
    view = cameras::precise::MovedTo(view, {main.x, main.y, main.z});
    std::memcpy(out, view.data(), 64);
    for (uint32_t i = 0; i < 8; i++) {
      const auto place = draws::camera_relative::Relative(out + 32 + 4 * i, main);
      std::memcpy(out + 32 + 4 * i, place.data(), 12);
    }
  }
  guest::LoadWords(G::headlight_shapes_address(), 32, w + 64);
  normalize(96, G::headlight_directions_address(), 8);
  guest::LoadWords(G::headlight_extras_address(), 32, w + 128);
  for (uint32_t i = 0; i < 3; i++) {
    out[160 + i] = float(Lfs(G::projector_origin_address() + 4 * i));
  }
  out[163] = float(Lfs(G::one_address()));
  struct Run {
    uint32_t to, from, floats;
  };
  const Run runs[] = {{164, G::projector_rows_a_address(), 12},
                      {176, G::projector_rows_b_address(), 12},
                      {188, G::headlight_colors_a_address(), 32},
                      {220, G::headlight_colors_b_address(), 32}};
  for (const Run& run : runs) {
    for (uint32_t i = 0; i < run.floats; i++) {
      out[run.to + i] = float(Lfs(run.from + 4 * i));
    }
  }
}

const float* SceneLightsValuesCached() {
  // Every guest range SceneLightsValues reads (keep in step with it).
  struct Source {
    uint32_t address, size;
  };
  const Source sources[] = {
      {G::view_address(), 64},
      {G::camera_position_address(), 16},
      {G::light_directions_address(), 48},
      {G::headlight_eyes_address(), 128},
      {G::headlight_shapes_address(), 128},
      {G::headlight_directions_address(), 128},
      {G::headlight_extras_address(), 128},
      {G::projector_origin_address(), 12},
      {G::one_address(), 4},
      {G::projector_rows_a_address(), 48},
      {G::projector_rows_b_address(), 48},
      {G::headlight_colors_a_address(), 128},
      {G::headlight_colors_b_address(), 128},
  };
  constexpr size_t kBytes = 64 + 16 + 48 + 4 * 128 + 12 + 4 + 48 + 48 + 2 * 128;
  static float values[252];
  static uint8_t saved[kBytes];
  static bool valid = false;
  const uint8_t* at[std::size(sources)];
  bool same = valid;
#if defined(ITC_ENHANCED_RENDERING)
  // The places among them are measured from the main camera, if from anything.
  static draws::camera_relative::Camera from;
  const draws::camera_relative::Camera main = cameras::precise::MeasuredFrom();
  same = same && from.x == main.x && from.y == main.y && from.z == main.z;
  from = main;
#endif
  size_t offset = 0;
  for (size_t i = 0; i < std::size(sources); i++) {
    at[i] = guest::PlainRange(sources[i].address, sources[i].size);
    if (!at[i]) {
      // Not plain memory (none in play): computed every time.
      valid = false;
      SceneLightsValues(values);
      return values;
    }
    if (same && std::memcmp(saved + offset, at[i], sources[i].size) != 0) {
      same = false;
    }
    offset += sources[i].size;
  }
  if (same) {
    return values;
  }
  offset = 0;
  for (size_t i = 0; i < std::size(sources); i++) {
    std::memcpy(saved + offset, at[i], sources[i].size);
    offset += sources[i].size;
  }
  valid = true;
  SceneLightsValues(values);
  return values;
}

namespace {
// The textures the last car material set (PartMaterialDraws), for a material
// that sets none (a shared pair other than 1000-1004).
struct PartTexturesLeft {
  uint32_t count = 0;
  uint32_t textures[4] = {};
};
PartTexturesLeft g_part_textures_left;

// The material's textures and environment now (`source` SourceOf's), into
// `d` (its sets_sampler6 set).
template <typename Slots>
void MaterialTextures(const DrawCalls& calls, Slots& slots, ModelWords& words,
                      const PlainRecord& rec, TextureSource source, uint32_t frame,
                      PartMaterialDraw& d) {
  const int32_t textures = int32_t(rec.texture_count());
  // The textures as RecordMaterialTextures sets them (stages 0-3).
  auto provider = [&](uint32_t k, uint32_t lr) {
    return ProviderTexture(slots, words, rec, k, lr);
  };
  const uint32_t n = uint32_t(std::max(textures, 0));
  switch (source) {
    case TextureSource::kUntextured:
      d.texture_count = 4;
      break;
    case TextureSource::kNone:
      // Draws with the textures an earlier material left bound: the last
      // car material's here (our draws keep no sampler state).
      d.texture_count = g_part_textures_left.count;
      std::copy(std::begin(g_part_textures_left.textures),
                std::end(g_part_textures_left.textures), d.textures);
      break;
    case TextureSource::kModel444:
      d.texture_count = 1;
      d.textures[0] = words.vinyl_sheet();
      break;
    case TextureSource::kModel452:
      d.texture_count = 1;
      d.textures[0] = words.category3_texture();
      break;
    case TextureSource::kProvider1001:
      d.texture_count = 1;
      d.textures[0] = provider(0, 0x820D0250);
      break;
    case TextureSource::kProvider1003:
      d.texture_count = 1;
      d.textures[0] = provider(0, 0x820D0144);
      break;
    case TextureSource::kRenderTarget: {
      const uint32_t args[1] = {0};
      slots.Flush();
      d.texture_count = 1;
      d.textures[0] = calls.call(calls.user, kRenderTarget, args, 1, frame, 0x820CF814);
      break;
    }
    case TextureSource::kTwo1002:
      d.texture_count = 2;
      d.textures[0] = provider(0, 0x820D017C);
      d.textures[1] = words.vinyl_sheet();
      break;
    case TextureSource::kReplaced1003:
      d.texture_count = n;
      for (uint32_t k = 0; k < n; k++) {
        d.textures[k] =
            rec.At(rec.texture_index_address() + 4 * k) == words.replaced_texture_index()
                ? words.replacement_texture()
                : provider(k, 0x820D0058);
      }
      break;
    case TextureSource::kFill456:
      d.texture_count = n;
      for (uint32_t k = 0; k < n; k++) {
        d.textures[k] = words.override_texture();
      }
      break;
    case TextureSource::kFill460:
      d.texture_count = n;
      for (uint32_t k = 0; k < n; k++) {
        d.textures[k] = words.replacement_texture();
      }
      break;
    case TextureSource::kProvider: {
      uint32_t lr = 0x820CF71C;
      switch (int32_t(rec.category())) {
        case 0: lr = 0x820CFCA4; break;
        case 3: lr = 0x820CF9AC; break;
        case 5: lr = 0x820CF860; break;
        default: break;
      }
      d.texture_count = n;
      for (uint32_t k = 0; k < n; k++) {
        d.textures[k] = provider(k, lr);
      }
      break;
    }
  }
  g_part_textures_left.count = d.texture_count;
  std::copy(std::begin(d.textures), std::end(d.textures), g_part_textures_left.textures);
  if (d.sets_sampler6) {
    uint32_t texture = G::sampler6_texture();
    if (texture == 0) {
      const uint32_t args[3] = {words.texture_provider(), rec.environment_arg_1(),
                                rec.environment_arg_0()};
      texture = slots.XprTexture(args, 0x820CFE74,
                                 [&words] { return words.provider_vtable().xpr_texture_6(); });
    }
    d.environment = texture;
  }
}
}  // namespace

bool PartMaterialDraws(const DrawCalls& calls, uint32_t frame, uint32_t model, uint32_t shape,
                       int32_t group, std::vector<PartMaterialDraw>& out) {
  out.clear();
  ModelWords words(model);
  const PlainShape sh(ShapeIn(words.shapes(), shape));
  const int32_t count = CountIn(sh, group);
  if (count <= 0) {
    return true;
  }
  ProviderSlots slots(calls, frame, [] {});
  uint32_t material = FirstIn(sh, group);
  for (int32_t i = 0; i < count; i++, material += 512) {
    const PlainRecord rec(material);
    PartMaterialDraw& d = out.emplace_back();
    d.record = material;
    d.info = *PartMaterialInfo(model, material);
    const int32_t textures = int32_t(rec.texture_count());
    if (textures > 4) {
      return false;
    }
    d.sets_sampler6 = SetsSampler6(rec);
    MaterialTextures(calls, slots, words, rec, SourceOf(words, rec), frame, d);
  }
  return true;
}

// --- The kept car draws (docs/draws.md, Kept car draws) ---
//
// A part's materials kept by model and shape: what a record holds from its
// load on (its shader pair, alpha test, sampler states, category, the
// indices into the float4 table) read once. What the game writes to the
// records while the model is loaded is read again every call, some of it
// changing between two draws of one frame (material_passes/: the colors and
// c63-c66 by the paint, the alpha per draw, the cull mode, the blend mode,
// the texture ids for the gauges' digits), with the float4 table's entries
// (Model::Animate), the globals and the textures. Dropped when a model is
// loaded or released (models::LoadSerial) or when the model's words differ.
namespace {

struct KeptPartMaterial {
  TextureSource source[2];  // by whether the first texture is the replaced one
  uint32_t blend_mode = 0;
  uint32_t color[4] = {};   // the textures' float4 entries' addresses (0: none)
};
struct KeptPart {
  PartDraws draws;
  uint32_t head[7], part[8], float4_values;
  std::vector<KeptPartMaterial> materials[2];
};
std::unordered_map<uint64_t, KeptPart, base::IntHash> g_kept_parts;
uint32_t g_kept_parts_serial = 0;  // models::LoadSerial's when made
int g_kept_parts_users = 0;

struct KeptPartStats {
  uint64_t kept = 0, made = 0, checks = 0, mismatches = 0;
} g_kept_part_stats;

// The part's kept draws made (all but what PatchPart sets); false as
// PartMaterialDraws.
bool MakePart(uint32_t model, uint32_t shape, ModelWords& words, KeptPart& k) {
  static uint32_t next = 0;
  k.draws.serial = ++next;
  words.Head(k.head);
  words.PartWords(k.part);
  k.float4_values = words.float4_values();
  const PlainShape sh(ShapeIn(words.shapes(), shape));
  for (int32_t g = 0; g < 2; g++) {
    k.draws.groups[g].clear();
    k.materials[g].clear();
    const int32_t count = CountIn(sh, g);
    uint32_t material = count > 0 ? FirstIn(sh, g) : 0;
    for (int32_t i = 0; i < count; i++, material += 512) {
      const PlainRecord rec(material);
      const int32_t textures = int32_t(rec.texture_count());
      if (textures > 4) {
        return false;
      }
      PartMaterialDraw& d = k.draws.groups[g].emplace_back();
      d.record = material;
      d.info = *PartMaterialInfo(model, material);
      d.state = MaterialStateOf(words, rec);
      d.sets_sampler6 = SetsSampler6(rec);
      uint32_t thirds[4];
      MaterialOffsets(words, rec, d.offsets, thirds);
      KeptPartMaterial& m = k.materials[g].emplace_back();
      for (int r = 0; r < 2; r++) {
        m.source[r] = SourceWith(words, rec.shared_pair(), textures, int32_t(rec.category()),
                                 r != 0);
      }
      m.blend_mode = rec.blend_mode();
      for (int32_t j = 0; j < textures; j++) {
        const int32_t index = int32_t(rec.At(rec.color_index_address() + 4 * uint32_t(j)));
        if (index != -1) {
          m.color[j] = (uint32_t(index) << 4) + words.float4_values();
        }
      }
    }
  }
  return true;
}

// What can change since the last call, as PartMaterialDraws, PartMaterialInfo
// and MaterialStateOf read it.
void PatchPart(const DrawCalls& calls, uint32_t frame, ModelWords& words, KeptPart& k) {
  ProviderSlots slots(calls, frame, [] {});
  const uint32_t z_write = G::render_state_48_off() != 0 ? 0 : 1;
  const bool swap = G::cull_swap() != 0;
  for (int32_t g = 0; g < 2; g++) {
    std::vector<PartMaterialDraw>& draws = k.draws.groups[g];
    for (size_t i = 0; i < draws.size(); i++) {
      PartMaterialDraw& d = draws[i];
      KeptPartMaterial& m = k.materials[g][i];
      const PlainRecord rec(d.record);
      PartMaterialState& s = d.state;
      uint32_t w[12];
      rec.Words(0, 12, w);
      std::copy(w, w + 4, s.c13);
      std::copy(w + 4, w + 12, s.pixel + 8);
      rec.Words(64, 8, s.pixel);
      s.pixel[11] = CopiedFloat(s.pixel[6]);  // c65's w from c64's z
      s.z_write = z_write;
      const uint32_t cull = rec.cull_mode();
      s.record_cull = cull;
      s.cull = swap && (cull == 2 || cull == 6) ? cull ^ 4 : cull;
      if (const uint32_t mode = rec.blend_mode(); mode != m.blend_mode) {
        m.blend_mode = mode;
        d.info.blend = guest::LoadU32((mode << 2) + G::car_blend_states_address());
      }
      for (uint32_t j = 0; j < 4; j++) {
        if (m.color[j] != 0) {
          uint32_t c[3];
          LoadDataWords(m.color[j], 3, c);
          d.offsets[2 * j] = CopiedFloat(c[0]);
          d.offsets[2 * j + 1] = CopiedFloat(c[1]);
          s.pixel[16 + j] = CopiedFloat(c[2]);
        }
      }
      const bool replaced = words.replacement_texture() != 0 &&
                            rec.texture_index() == words.replaced_texture_index();
      MaterialTextures(calls, slots, words, rec, m.source[replaced], frame, d);
    }
  }
}

// --car_kept_draws_check: the part's draws read again the old way, compared
// with the kept ones (`left`: the textures left before the part).
void CheckPart(const DrawCalls& calls, uint32_t frame, uint32_t model, uint32_t shape,
               const KeptPart& k, const PartTexturesLeft& left) {
  const PartTexturesLeft after = g_part_textures_left;
  g_part_textures_left = left;
  for (int32_t g = 0; g < 2; g++) {
    std::vector<PartMaterialDraw> old;
    PartMaterialDraws(calls, frame, model, shape, g, old);
    const std::vector<PartMaterialDraw>& ours = k.draws.groups[g];
    const char* what = old.size() != ours.size() ? "material count" : nullptr;
    for (size_t i = 0; !what && i < old.size(); i++) {
      PartMaterialDraw& o = old[i];
      const PartMaterialDraw& n = ours[i];
      PartMaterialStateAndOffsets(model, o.record, o.state, o.offsets);
      const PartMaterialState &a = o.state, &b = n.state;
      const auto same = [](const auto& x, const auto& y) {
        return std::memcmp(&x, &y, sizeof(x)) == 0;
      };
      if (o.record != n.record) what = "record";
      else if (o.info != n.info) what = "info";
      else if (o.texture_count != n.texture_count || !same(o.textures, n.textures)) what = "textures";
      else if (o.sets_sampler6 != n.sets_sampler6 || o.environment != n.environment) what = "environment";
      else if (!same(o.offsets, n.offsets)) what = "offsets";
      else if (!same(a.c13, b.c13)) what = "c13";
      else if (!same(a.pixel, b.pixel)) what = "pixel constants";
      else if (a.z_write != b.z_write || a.alpha_test != b.alpha_test ||
               a.alpha_ref != b.alpha_ref || a.cull != b.cull || a.record_cull != b.record_cull)
        what = "render states";
      else if (!same(a.address_u, b.address_u) || !same(a.address_v, b.address_v)) what = "addressing";
    }
    g_kept_part_stats.checks++;
    if (what && g_kept_part_stats.mismatches++ < 40) {
      ITC_LOG_ERROR("car kept draws check: model {:08X} shape {} group {}: {} differs", model,
                    shape, g, what);
    }
  }
  g_part_textures_left = after;
}

const PartDraws* PartDrawsWith(const DrawCalls& calls, uint32_t frame, uint32_t model,
                               uint32_t shape, ModelWords& words) {
  struct Use {
    Use() { ++g_kept_parts_users; }
    ~Use() { --g_kept_parts_users; }
  } use;
  // (Never cleared under a caller whose guest call got here.)
  if (const uint32_t serial = models::LoadSerial();
      serial != g_kept_parts_serial && g_kept_parts_users == 1) [[unlikely]] {
    const debug::tick_parts::Scope part("kept car draws dropped");
    g_kept_parts.clear();
    g_kept_parts_serial = serial;
  }
  KeptPart& k = g_kept_parts[uint64_t(model) << 32 | shape];
  if (k.draws.serial == 0 || !ITC_FLAG(car_kept_draws) || !words.Same(k.head, k.part) ||
      words.float4_values() != k.float4_values) [[unlikely]] {
    g_kept_part_stats.made++;
    const debug::tick_parts::Scope part("car draws made again");
    if (!MakePart(model, shape, words, k)) {
      k.draws.serial = 0;
      return nullptr;
    }
  } else {
    g_kept_part_stats.kept++;
  }
  const bool checking = ITC_FLAG(car_kept_draws_check);
  const PartTexturesLeft left = checking ? g_part_textures_left : PartTexturesLeft{};
  PatchPart(calls, frame, words, k);
  if (checking) [[unlikely]] {
    CheckPart(calls, frame, model, shape, k, left);
  }
  if (KeptPartStats& c = g_kept_part_stats; (c.kept + c.made) % 200000 == 1) {
    ITC_LOG_INFO("car kept draws: {} parts from kept draws, {} made; {} groups checked, {} "
                 "mismatches", c.kept, c.made, c.checks, c.mismatches);
  }
  return &k.draws;
}

}  // namespace

const PartDraws* KeptPartDraws(const DrawCalls& calls, uint32_t frame, uint32_t model,
                               uint32_t shape) {
  ModelWords words(model);
  return PartDrawsWith(calls, frame, model, shape, words);
}

PartSeen VisiblePartDraws(const DrawCalls& calls, uint32_t frame, uint32_t model,
                          uint32_t view_projection, uint32_t world, uint32_t shape,
                          float object[36], const PartDraws** draws) {
  ModelWords words(model);
  if (words.header() == 0) {
    return PartSeen::kNotLoaded;
  }
  {
    const ShapeMatrices mx = MatricesFor(world, view_projection);
    if ((ShapeVisibleWith(words.shapes(), shape, mx) & 0xFF) == 0) {
      return PartSeen::kHidden;
    }
    // ObjectValues' (the same product).
    std::memcpy(object, &mx.product, 64);
    std::memcpy(object + 16, mx.world, 64);
  }
  EyeInto(object + 32);
  *draws = PartDrawsWith(calls, frame, model, shape, words);
  return *draws ? PartSeen::kSeen : PartSeen::kRefused;
}

}  // namespace scenery_lists
