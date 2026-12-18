// The model draws' recorders and the visibility test as plain C++
// (docs/functions/scenery-lists.md); see scenery_lists.h. Built with
// -ffp-model=strict and -ffp-contract=off (CMakeLists.txt): the vector
// unit's work as the translation does it (SSE vectors with word 0 in the top
// lane, flush-to-zero on), the scalar work as its doubles rounded to single.

#include "draws/course_draws.h"
#include "draws/course_frame.h"
#include "draws/draws.h"
#include "draws/shadows/shadows.h"
#include "draws/test_draw.h"
#include "scenery_lists/scenery_lists.h"
#include "scenery_lists/batches.h"

#include "base/log.h"
#include "command_list/command_list.h"
#include "guest.h"
#include "interpolation/blend_state.h"
#include "c_runtime/strings.h"
#include "car_physics/car_physics.h"
#include "matrix_math/matrix_math.h"
#include "memory/owner_fields.h"
#include "models/model.h"
#include "models/texture_provider.h"
#include "memory/heap.h"
#include "native/shaders.h"
#include "native/state.h"
#include "native/texture_layers.h"
#include "schema/command_list.h"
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
// runs before any guest call (a recorder's ListCursor stored back): the
// plain C++ only reads the provider and its XPR, never the command list, so
// where it answers alone the cursor carries on without storing its header
// and loading it again.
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


// The matrix calls' return addresses in the originals (for the
// interpolation's notes).
constexpr uint32_t kVisibleMultiplyReturn = 0x8259522C;
constexpr uint32_t kObjectMultiplyReturn = 0x82595438;
constexpr uint32_t kObjectCopyReturn = 0x82595444;
constexpr uint32_t kLightsCopyReturn = 0x825954F4;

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
// `count` host-order words stored at host `p` in the guest's order, as a
// guest::StoreU32At each would store them.
void StoreRunAt(uint8_t* p, const uint32_t* words, uint32_t count) {
  uint32_t i = guest::SwapWords(reinterpret_cast<const uint8_t*>(words), p, count);
  for (; i < count; i++) {
    guest::StoreU32At(p + 4 * i, words[i]);
  }
}
uint32_t WordOf(simde__m128 v, int i) {
  alignas(16) uint32_t lanes[4];
  simde_mm_store_si128(reinterpret_cast<simde__m128i*>(lanes), simde_mm_castps_si128(v));
  return lanes[3 - i];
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
// the same (type, offset, count) left in RangeWordsEntry (2026-12-06): the
// same words, without its second blob lookup, the raw access's note, the
// layout's table and the per-word checks on each of the part models' reads.
// The first read of each goes through LoadHandleWords, which notes the raw
// access (logged once per type and offset) as before; with
// --log_raw_accesses (counted on every access) every read does.
struct RangeWordsEntry {
  const char* type = nullptr;
  const memory::Layout* layout = nullptr;
  uint32_t offset = 0;  // into the object (the raw access's note's)
  uint32_t inside = 0;  // into its element (an array's: the layout's offset)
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
                              (uint64_t(info.offset) << 32) ^ (uint64_t(count) << 26)) *
                             0x9E3779B97F4A7C15ull;
        RangeWordsEntry& e = t_range_words[key >> (64 - kRangeWordsBits)];
        if (e.count == count && e.offset == info.offset && e.inside == inside &&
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
          e = {info.type, info.layout, info.offset, inside, count, direct, host};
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
// A recorder's stack frame translated once (FrameRange), each word still
// stored or loaded as guest::StoreU32 and LoadU32 would; through them when
// the frame isn't one plain range. Guest calls from the frame run below it:
// its bytes stay where they are.
class FrameWords {
 public:
  FrameWords(uint32_t frame, uint32_t size) : frame_(frame), p_(FrameRange(frame, size)) {}
  void Store(uint32_t offset, uint32_t value) const {
    if (p_) [[likely]] {
      guest::StoreU32At(p_ + offset, value);
    } else {
      guest::StoreU32(frame_ + offset, value);
    }
  }
  void StoreFloat(uint32_t offset, float value) const {
    Store(offset, std::bit_cast<uint32_t>(value));
  }
  uint32_t Load(uint32_t offset) const {
    return p_ ? LoadAt(p_ + offset) : guest::LoadU32(frame_ + offset);
  }
  void StoreRun(uint32_t offset, uint32_t count, const uint32_t* words) const {
    if (p_) [[likely]] {
      StoreRunAt(p_ + offset, words, count);
    } else {
      guest::StoreWords(frame_ + offset, count, words);
    }
  }
  void LoadRun(uint32_t offset, uint32_t count, uint32_t* out) const {
    if (p_) [[likely]] {
      LoadRunAt(p_ + offset, count, out);
    } else {
      guest::LoadWords(frame_ + offset, count, out);
    }
  }
  // StoreRun(offset, 4, {w0, w1, w2, w3}) from registers: on the plain path
  // put together and byte-swapped in a register (the same 16 bytes), not
  // stored to a local array and loaded back first.
  void Store4(uint32_t offset, uint32_t w0, uint32_t w1, uint32_t w2, uint32_t w3) const {
#if defined(__SSE2__)
    if (p_) [[likely]] {
      const __m128i v = _mm_setr_epi32(int(w0), int(w1), int(w2), int(w3));
      _mm_storeu_si128(reinterpret_cast<__m128i*>(p_ + offset), guest::SwapVector(v));
      return;
    }
#endif
    const uint32_t w[4] = {w0, w1, w2, w3};
    StoreRun(offset, 4, w);
  }
  // Store(offset, first) then LoadRun(offset, 4, out). On the plain path
  // the four words are loaded before the store and `first` put in place of
  // the first in a register (the other three aren't the stored word's
  // bytes, and only this thread writes its stack), the words stored to
  // `out` as 16 bytes: loading 16 bytes back over a 4-byte store just made
  // can't be forwarded (the load waits for the store to reach the cache:
  // ~1/6 of RecordShapeChecked's time on itc-compat.exe's Athlon II), and
  // `out` read back as 16 bytes after is forwarded from one 16-byte store.
  void StoreThenLoad4(uint32_t offset, uint32_t first, uint32_t* out) const {
#if defined(__SSE2__)
    if (p_) [[likely]] {
      const __m128i before =
          guest::SwapVector(_mm_loadu_si128(reinterpret_cast<const __m128i*>(p_ + offset)));
      const __m128i words =
          _mm_or_si128(_mm_and_si128(before, _mm_setr_epi32(0, -1, -1, -1)),
                       _mm_cvtsi32_si128(int(first)));
      guest::StoreU32At(p_ + offset, first);
      _mm_storeu_si128(reinterpret_cast<__m128i*>(out), words);
      return;
    }
#endif
    Store(offset, first);
    LoadRun(offset, 4, out);
  }

 private:
  uint32_t frame_;
  uint8_t* p_;
};
// lfs then stfs.
void CopyFloat(uint32_t to, uint32_t from) {
  guest::StoreFloat(to, float(Lfs(from)));
}
// CopyFloat into the command list's slots (host order since 2026-12-14):
// the 360-order float at `from` loaded (lfs) and stored as a host word.
void CopyFloatToList(uint32_t to, uint32_t from) {
  command_list::StoreFloat(to, float(Lfs(from)));
}
// CopyFloatToList over `count` consecutive floats, in order, from 360-order
// memory (the image's globals) into the list's slots: the source translated
// once when it lies in one plain block, rather than float by float.
void CopyFloatsToList(uint32_t to, uint32_t from, uint32_t count) {
  const uint8_t* in = guest::PlainRange(from, 4 * count);
  uint8_t* out = in ? command_list::Bytes(to) : nullptr;
  if (out) [[likely]] {
    uint32_t i = 0;
#if defined(__SSE2__)
    // Four at a time where the ranges don't overlap (the image's globals
    // into the list's slots): the same conversions (float to double to
    // float, packed: the same IEEE results and flags), the source's words
    // byte-swapped to the host's order in a register (guest::SwapVector:
    // pshufb, or SSE2's shifts and shuffles in itc-compat.exe).
    //
    // float to double to float leaves a float's bits as they are and raises
    // no flag unless it's a denormal (flushed under DAZ or FTZ, the denormal
    // flag raised), a NaN (a signaling one quieted, the invalid flag raised)
    // or infinity (left to the conversions with the NaNs): four words none
    // of which is one of those are copied as they are, their exponents and
    // mantissas tested in the guest's byte order (a word's exponent is its
    // first byte's low 7 bits and its second byte's top bit: 0x0000807F in
    // a lane as the bytes load). No swap or conversion there, the slowest
    // steps on itc-compat.exe's SSE2. (Checked against the conversions on
    // 80 million random fours, denormals, zeros, infinities and both NaNs
    // among them, under each of FTZ and DAZ on and off: the same bytes and
    // the same MXCSR after.)
    const uintptr_t a = reinterpret_cast<uintptr_t>(in), b = reinterpret_cast<uintptr_t>(out);
    if (a + 4 * size_t(count) <= b || b + 4 * size_t(count) <= a) {
      const __m128i exponent_mask = _mm_set1_epi32(0x0000807F);
      const __m128i mantissa_mask = _mm_set1_epi32(int(0xFFFF7F00u));
      const __m128i zero = _mm_setzero_si128();
      for (; i + 4 <= count; i += 4) {
        const __m128i raw = _mm_loadu_si128(reinterpret_cast<const __m128i*>(in + 4 * i));
        const __m128i exponent = _mm_and_si128(raw, exponent_mask);
        const __m128i denormal = _mm_andnot_si128(
            _mm_cmpeq_epi32(_mm_and_si128(raw, mantissa_mask), zero),
            _mm_cmpeq_epi32(exponent, zero));
        const __m128i special =
            _mm_or_si128(denormal, _mm_cmpeq_epi32(exponent, exponent_mask));
        const __m128i swapped = guest::SwapVector(raw);
        if (_mm_movemask_epi8(special) == 0) [[likely]] {
          _mm_storeu_si128(reinterpret_cast<__m128i*>(out + 4 * i), swapped);
          continue;
        }
        const __m128 f = _mm_castsi128_ps(swapped);
        const __m128 low = _mm_cvtpd_ps(_mm_cvtps_pd(f));
        const __m128 high = _mm_cvtpd_ps(_mm_cvtps_pd(_mm_movehl_ps(f, f)));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out + 4 * i),
                         _mm_castps_si128(_mm_movelh_ps(low, high)));
      }
    }
#endif
    for (; i < count; i++) {
      const double value = double(AsFloat(LoadAt(in + 4 * i)));
      command_list::StoreAt(out + 4 * i, std::bit_cast<uint32_t>(float(value)));
    }
    return;
  }
  for (uint32_t i = 0; i < count; i++) {
    CopyFloatToList(to + 4 * i, from + 4 * i);
  }
}
// Four floats' bits stored as one range (guest::StoreWords).
void StoreFloats4(uint32_t address, float a, float b, float c, float d) {
  const uint32_t w[4] = {std::bit_cast<uint32_t>(a), std::bit_cast<uint32_t>(b),
                         std::bit_cast<uint32_t>(c), std::bit_cast<uint32_t>(d)};
  guest::StoreWords(address, 4, w);
}
// The same into the list's slots (host order).
void StoreFloats4ToList(uint32_t address, float a, float b, float c, float d) {
  const uint32_t w[4] = {std::bit_cast<uint32_t>(a), std::bit_cast<uint32_t>(b),
                         std::bit_cast<uint32_t>(c), std::bit_cast<uint32_t>(d)};
  command_list::StoreWords(address, w, 4);
}
// Word for word; each run of up to 32 words read, then written, as one range
// (guest::LoadWords and StoreWords). The callers' ranges never overlap.
// Both ranges plain and apart: the bytes copied as they are, which is what a
// word loaded (swapped to the host's order) and stored (swapped back)
// leaves. 360-order memory to 360-order memory only (the recorders' stack
// frames): copies into the command list's slots (host order) are
// command_list::CopyFromGuest.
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

// The command list's checks before a recorder: its chunk open or none open
// on any list, and room for `slots`.
bool CanRecord(uint32_t list, uint32_t slots) {
  const schema::CommandList l(list);
  if (l.chunk_open() == 0 && schema::CommandListGlobals::open_chunks() != 0) {
    return false;
  }
  const uint32_t used = l.used();
  return used + slots >= used && used + slots < l.capacity();
}

// Command 36 and the chunk closed; the slot's words (host order, as every
// slot since 2026-12-14) through one translation, in the same order.
void EndRecord(uint32_t list) {
  const uint32_t slot = command_list::AllocateSlots(list, 1);
  uint8_t* const p = command_list::Bytes(slot);
  command_list::StoreAt(p + 4, 0);
  command_list::StoreAt(p, 36);
  command_list::StoreAt(p + 8, 0);
  command_list::CloseChunk(list);
}
// A recorder's header command (id, arg0, arg1, in that order), host order.
void HeaderCommand(uint32_t slot, uint32_t id, uint32_t arg0, uint32_t arg1) {
  uint8_t* const p = command_list::Bytes(slot);
  command_list::StoreAt(p, id);
  command_list::StoreAt(p + 4, arg0);
  command_list::StoreAt(p + 8, arg1);
}

// The normalize loop: `count` vectors from `from` (360-order memory: the
// image's light vectors) to `out` (the command list's slots, host order since
// 2026-12-14; both at their 16-byte boundaries), x, y, z (and w) times the
// reciprocal square root of x² + y² + z², refined once; a zero length gives
// the dot product.
// The last results of the plain path, two of them (the lights' 3 and the
// headlights' 8 vectors, the same every draw of a frame): the input's bytes
// and the float mode (but its sticky flags, which the original puts back)
// fix the output's, so a match copies them instead (the mode switches it
// skips leave the same mode behind). Per thread. `in` holds the input's
// 360-order bytes, `out` the output's host-order ones (as the slots hold
// them).
struct NormalizeMemo {
  bool valid = false;
  uint32_t count = 0;
  uint32_t csr = 0;
  uint8_t in[128] = {};
  uint8_t out[128] = {};
};
constinit thread_local NormalizeMemo t_normalize[2];

void NormalizeVectors(uint32_t out, uint32_t from, uint32_t count, const uint8_t* in,
                      uint8_t* to);

void Normalize(uint32_t out, uint32_t from, uint32_t count) {
  // Both ranges translated once when aligned and plain (the lights' vectors
  // in the image, the command list's slots), else vector by vector.
  const uint8_t* in = nullptr;
  uint8_t* to = nullptr;
  if (((from | out) & 0xFu) == 0) {
    in = guest::PlainRange(from, 16 * count);
    to = in ? command_list::Bytes(out) : nullptr;
  }
  const size_t bytes = 16 * size_t(count);
  const uintptr_t a = reinterpret_cast<uintptr_t>(in), b = reinterpret_cast<uintptr_t>(to);
  if (!to || count > 8 || (a < b + bytes && b < a + bytes)) {
    NormalizeVectors(out, from, count, in, to);
    return;
  }
  NormalizeMemo& memo = t_normalize[count > 4 ? 1 : 0];
  const uint32_t csr = Fpscr::getcsr() & ~0x3Fu;
  if (memo.valid && memo.count == count && memo.csr == csr &&
      std::memcmp(memo.in, in, bytes) == 0) [[likely]] {
    std::memcpy(to, memo.out, bytes);
    return;
  }
  NormalizeVectors(out, from, count, in, to);
  std::memcpy(memo.in, in, bytes);
  std::memcpy(memo.out, to, bytes);
  memo.count = count;
  memo.csr = csr;
  memo.valid = true;
}

void NormalizeVectors(uint32_t out, uint32_t from, uint32_t count, const uint8_t* in,
                      uint8_t* to) {
  FlushToZero ftz;
  const simde__m128 half = simde_mm_mul_ps(
      simde_mm_cvtepi32_ps(simde_mm_set1_epi32(1)), simde_mm_castsi128_ps(simde_mm_set1_epi32(0x3F000000)));
  const simde__m128 zero = simde_mm_castsi128_ps(simde_mm_set1_epi32(0));
  for (uint32_t i = 0; i < count; i++) {
    simde__m128 v;
    if (to) {
      const uint32_t w[4] = {LoadAt(in + 16 * i), LoadAt(in + 16 * i + 4),
                             LoadAt(in + 16 * i + 8), LoadAt(in + 16 * i + 12)};
      v = VectorOfWords(w);
    } else {
      v = VectorAt((from + 16 * i) & ~0xFu);
    }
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
    // The result's words in the slots in host order.
    const simde__m128 r = simde_mm_castsi128_ps(result);
    const uint32_t w[4] = {WordOf(r, 0), WordOf(r, 1), WordOf(r, 2), WordOf(r, 3)};
    if (to) {
      command_list::StoreWordsAt(to + 16 * i, w, 4);
    } else {
      command_list::StoreWords((out + 16 * i) & ~0xFu, w, 4);
    }
  }
}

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
  const double left = Lfs(G::visible_left_address());
  const double right = Lfs(G::visible_right_address());
  const double minus_one = Lfs(G::minus_one_address());
  const simde__m128 v0 = Hi(v12, v11);
  const double zero = Lfs(G::zero_address());
  v12 = Lo(v12, v11);
  v11 = Lo(v10a, v9);
  const simde__m128 v13 = Hi(v10a, v9);
  const simde__m128 c8 = Hi(v11, v12);
  const simde__m128 c10 = Hi(v13, v0);
  const simde__m128 c9 = Lo(v13, v0);
  const simde__m128 c7 = Lo(v11, v12);
  int32_t near = 0, across = 0, up = 0;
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
  // The eight corners' vector work under one flush-to-zero switch (the
  // mode set and put back once, not per corner: the scalar work below runs
  // with it off as before; the vector results don't depend on the order).
  simde__m128 points[8];
  {
    FlushToZero ftz;
    for (int i = 0; i < 8; i++, corner += 16) {
      const simde__m128 c = corner_bytes ? VectorAtBytes(corner_bytes + 16 * i)
                            : aligned    ? VectorOfWords(corners + 4 * i)
                                         : VectorAt(corner & ~0xFu);
#if defined(ITC_COMPAT_CPU) && !defined(__SSE4_1__)
      // itc-compat.exe's dpps (base/simd_compat.h's DotProduct) for the four
      // columns at once: the point takes each dot product's lane 3, which
      // DotProduct sums as (p3 + p2) + (p1 + p0); here the four columns'
      // products (c times the column, as DotProduct multiplies) transposed,
      // so lane j holds column j's p0 to p3, and summed in that order: the
      // same operations on the same operands, lane by lane, in 7 steps
      // instead of 4 dot products' 24 and the 3 unpacks. (Checked against
      // DotProduct on 40 million random inputs, denormals, zeros and
      // infinities among them, with and without flush-to-zero: the same
      // bits; NaN inputs give a NaN either way, its payload as the
      // compiler orders each multiply's operands, and the result here is
      // only compared.)
      const simde__m128 r0 = simde_mm_mul_ps(c, c7);
      const simde__m128 r1 = simde_mm_mul_ps(c, c8);
      const simde__m128 r2 = simde_mm_mul_ps(c, c9);
      const simde__m128 r3 = simde_mm_mul_ps(c, c10);
      const simde__m128 t0 = simde_mm_unpacklo_ps(r0, r1);
      const simde__m128 t1 = simde_mm_unpacklo_ps(r2, r3);
      const simde__m128 t2 = simde_mm_unpackhi_ps(r0, r1);
      const simde__m128 t3 = simde_mm_unpackhi_ps(r2, r3);
      const simde__m128 p0 = simde_mm_movelh_ps(t0, t1);
      const simde__m128 p1 = simde_mm_movehl_ps(t1, t0);
      const simde__m128 p2 = simde_mm_movelh_ps(t2, t3);
      const simde__m128 p3 = simde_mm_movehl_ps(t3, t2);
      points[i] = simde_mm_add_ps(simde_mm_add_ps(p3, p2), simde_mm_add_ps(p1, p0));
#else
      const simde__m128 d13 = simde_mm_dp_ps(c, c10, 0xFF);
      const simde__m128 d11 = simde_mm_dp_ps(c, c8, 0xFF);
      const simde__m128 d12 = simde_mm_dp_ps(c, c9, 0xFF);
      const simde__m128 d0 = simde_mm_dp_ps(c, c7, 0xFF);
      points[i] = Hi(Hi(d0, d12), Hi(d11, d13));
#endif
    }
  }
  for (int i = 0; i < 8; i++) {
    const simde__m128 point = points[i];
    const double w = double(AsFloat(WordOf(point, 3)));
    const double scale = double(float(one / w));
    double x = double(float(double(AsFloat(WordOf(point, 0))) * scale));
    double y = double(float(double(AsFloat(WordOf(point, 1))) * scale));
    const double z = double(float(double(AsFloat(WordOf(point, 2))) * scale));
    if (w < zero) {
      x = double(float(x * minus_one));
      y = double(float(y * minus_one));
      near++;
    } else if (z < zero) {
      near--;
    }
    if (x > right) {
      across++;
    } else if (x < left) {
      across--;
    }
    if (y > right) {
      up++;
    } else if (y < left) {
      up--;
    }
  }
  if (across == 8 || across == -8 || up == 8 || up == -8 || near == 8 || near == -8) {
    return 0;
  }
  return 1;
}

}  // namespace

uint32_t IsShapeVisible(uint32_t model, uint32_t view_projection, uint32_t world,
                        uint32_t shape, uint32_t product) {
  // The model's +40 (a part model's in its host owner's bytes, mostly).
  return ShapeVisible(ObjectWordAt(ModelView(model).shapes_address()), view_projection, world,
                      shape, product);
}

std::optional<uint32_t> RecordObject(uint32_t view_projection, uint32_t world) {
  ITC_NATIVE_RUNNING("sub_825953D0 Recorder::RecordObject");
  const uint32_t list = G::record_list();
  if (!CanRecord(list, 11)) {
    return std::nullopt;
  }
  command_list::OpenChunk(list);
  const uint32_t header = command_list::AllocateSlots(list, 1);
  HeaderCommand(header, 7, 9, 0x00010009);
  const uint32_t constants = command_list::AllocateSlots(list, 9);
  // The world matrix (often a host object's) read once: copied to its slot
  // first, the product then taken from that copy (the same bits). The slots
  // hold host order (since 2026-12-14): both matrices are read from their
  // 360-order memory into host matrices (each word as guest::LoadU32 gives
  // it), the copy and the product made on them (matrix_math's host
  // overloads: the same steps and bits as the address versions) and stored
  // as host words. The interpolation's notes keep the original's identities
  // and order, with the matrices' values handed over (nothing is read at an
  // identity).
  vector_library::Mat4 copy, product;
  const vector_library::Mat4 world_matrix = MatrixAt(world);
  matrix_math::Copy(copy, world_matrix);
  command_list::StoreWords(constants + 64, &copy, 16);
  const vector_library::Mat4 view_projection_matrix = MatrixAt(view_projection);
  matrix_math::Multiply(product, copy, view_projection_matrix,
                        {constants, world, view_projection}, kObjectMultiplyReturn);
  command_list::StoreWords(constants, &product, 16);
  interpolation::BlendState_OnCopy({constants + 64, copy}, {world, world_matrix},
                                   kObjectCopyReturn);
  command_list::CopyFromGuest(constants + 128, G::camera_position_address(), 4);
  EndRecord(list);
  return header;
}

std::optional<uint32_t> RecordSceneLights() {
  ITC_NATIVE_RUNNING("sub_82595490 Recorder::RecordSceneLights");
  const uint32_t list = G::record_list();
  if (!CanRecord(list, 65)) {
    return std::nullopt;
  }
  command_list::OpenChunk(list);
  const uint32_t header = command_list::AllocateSlots(list, 1);
  HeaderCommand(header, 7, 63, 0x0101003F);
  const uint32_t constants = command_list::AllocateSlots(list, 63);
  // The view (the image's, 360 order) into the slots in host order: its
  // words as guest::LoadU32 gives them, copied (matrix_math's host overload:
  // the same bits as the address version) and stored as host words.
  {
    const vector_library::Mat4 view = MatrixAt(G::view_address());
    vector_library::Mat4 copy;
    matrix_math::Copy(copy, view);
    command_list::StoreWords(constants, &copy, 16);
    interpolation::BlendState_OnCopy({constants, copy}, {G::view_address(), view},
                                     kLightsCopyReturn);
  }
  command_list::CopyFromGuest(constants + 64, G::camera_position_address(), 4);
  SceneLightsRecordDirections(constants + 80);
  SceneLightsRecordProjectors(constants + 80 + 560);
  EndRecord(list);
  return header;
}

// `out` is in the command list's slots (host order): the image's 360-order
// words swapped at the copy.
void SceneLightsRecordDirections(uint32_t out) {
  ITC_NATIVE_RUNNING("sub_8258B980 SceneLights::RecordDirections");
  Normalize(out, G::light_directions_address(), 3);
  command_list::CopyFromGuest(out + 48, G::headlight_eyes_address(), 32);
  command_list::CopyFromGuest(out + 176, G::headlight_shapes_address(), 32);
  Normalize(out + 304, G::headlight_directions_address(), 8);
  command_list::CopyFromGuest(out + 432, G::headlight_extras_address(), 32);
}

void SceneLightsRecordProjectors(uint32_t out) {
  ITC_NATIVE_RUNNING("sub_82589B58 SceneLights::RecordProjectors");
  // Each run's two ranges translated once (CopyFloatsToList: `out` is in the
  // command list's slots, host order), in the same order.
  CopyFloatsToList(out, G::projector_origin_address(), 3);
  CopyFloatToList(out + 12, G::one_address());
  struct Run {
    uint32_t to, from, floats;
  };
  static constexpr Run kRuns[] = {
      {16, G::projector_rows_a_address(), 12},
      {64, G::projector_rows_b_address(), 12},
      {112, G::headlight_colors_a_address(), 32},
      {240, G::headlight_colors_b_address(), 32}};
  for (const Run& run : kRuns) {
    CopyFloatsToList(out + run.to, run.from, run.floats);
  }
}

namespace {


// A shape (544 bytes from the model's +40).
uint32_t ShapeIn(uint32_t shapes, uint32_t shape) {
  return shape * 544 + shapes;
}
uint32_t ShapeAt(uint32_t model, uint32_t shape) {
  return ShapeIn(ObjectWordAt(ModelView(model).shapes_address()), shape);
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

// Whether RecordShapeDepth records material `record`: its +404 shares the
// mask (when not 0; not a MaterialRecord field yet), and its +388 is 0 or
// the byte is set.
bool DepthRecords(const PlainRecord& r, uint32_t mask, uint32_t with_flagged) {
  if (mask != 0 && (r.At(r.address() + 404) & mask) == 0) {
    return false;
  }
  return r.render_state_96() == 0 || (with_flagged & 0xFF) != 0;
}

// The slots RecordShapeDepth takes (0 when it records nothing), from the
// shape's address, or its PlainShape.
uint32_t RecordShapeDepthSlotsIn(const PlainShape& sh, int32_t group, uint32_t mask,
                                 uint32_t with_flagged) {
  const int32_t count = CountIn(sh, group);
  if (count == 0) {
    return 0;
  }
  uint32_t slots = 7;
  if (sh.skinned() == 1 && schema::SkinBlock(sh.skin()).object() != 0) {
    slots += 2;
  }
  uint32_t record = FirstIn(sh, group);
  for (int32_t i = 0; i < count; i++, record += 512) {
    if (DepthRecords(PlainRecord(record), mask, with_flagged)) {
      slots += 7;
    }
  }
  return slots;
}
uint32_t RecordShapeDepthSlotsAt(uint32_t at, int32_t group, uint32_t mask,
                                 uint32_t with_flagged) {
  return RecordShapeDepthSlotsIn(PlainShape(at), group, mask, with_flagged);
}
uint32_t RecordShapeDepthSlots(uint32_t model, uint32_t shape, int32_t group,
                               uint32_t mask, uint32_t with_flagged) {
  return RecordShapeDepthSlotsAt(ShapeAt(model, shape), group, mask, with_flagged);
}

// One slot's three words (device-shaders' ChunkCommand: a command's id and
// arguments, or a payload row's), in this order, in host order (the slots'
// since 2026-12-14). The slot translated once rather than word by word.
void Slot(uint32_t slot, uint32_t w0, uint32_t w1, uint32_t w2) {
  uint8_t* const p = command_list::Bytes(slot);
  command_list::StoreAt(p, w0);
  command_list::StoreAt(p + 4, w1);
  command_list::StoreAt(p + 8, w2);
}
// A slot's first two words (its id and arg0) alone, its third left as it is.
void SlotHead(uint32_t slot, uint32_t id, uint32_t arg0) {
  uint8_t* const p = command_list::Bytes(slot);
  command_list::StoreAt(p, id);
  command_list::StoreAt(p + 4, arg0);
}

// The record list's slots over one recording, taken as
// command_list::AllocateSlots takes them (the same 32-bit capacity check,
// used count and write pointer, call by call), but with the list's header
// translated and read once and kept here: the recorders take ~40 slots a
// material one at a time (~50,000 calls a frame). The header is stored back
// (Flush) before anything that could read it or allocate on the list runs:
// every guest call, and the chunk's close. The slots' bytes are found once
// a load too (the list's buffer is one plain block), for their words, which
// are stored in host order (the slots' since 2026-12-14; the header, the
// list object's +12 and +44, stays a 360-order game object).
//
// The usual case (header and slots plain, a capacity below 2^24) is a bump
// of one byte offset against the room left at the load: `used + count >=
// capacity` is then `offset + 16 * count >= room` with nothing wrapping,
// and a slot taken there is inside the slots' bytes, written without a
// check. A room of 0 (not loaded, or not that case) sends Take to its slow
// path, which loads and keeps the exact old steps for the rest.
class ListCursor {
 public:
  // `abort_on_full`: a refused slot stops the program (Take's check, for the
  // recorders whose room was checked); else 0 is returned as AllocateSlots
  // does and the writes go where the original's would.
  ListCursor(uint32_t list, bool abort_on_full) : list_(list), abort_(abort_on_full) {}
  ListCursor(const ListCursor&) = delete;
  ListCursor& operator=(const ListCursor&) = delete;
  ~ListCursor() { Flush(); }

  [[gnu::always_inline]] uint32_t Take(uint32_t count = 1) {
    if (count < kFastCount) [[likely]] {
      const uint32_t next = offset_ + (count << 4);
      if (next < room_) [[likely]] {
        const uint32_t first = base_ + offset_;
        offset_ = next;
        return first;
      }
    }
    return TakeSlow(count);
  }
  // The header back in the list (as the calls so far would have left it);
  // the next Take reads it again.
  void Flush() {
    if (fast_) {
      if (offset_ != 0) {
        guest::StoreU32At(header_ + 12, used_ + (offset_ >> 4));
        guest::StoreU32At(header_ + 44, base_ + offset_);
      }
    } else if (dirty_) {
      guest::StoreU32At(header_ + 12, used_);
      guest::StoreU32At(header_ + 44, write_);
    }
    dirty_ = false;
    fast_ = false;
    loaded_ = false;
    room_ = 0;
    offset_ = 0;
  }

  // A slot's three words (Slot), two (SlotHead), one word, or `count` words
  // at `address` inside the slots taken since the last load.
  [[gnu::always_inline]] void Put3(uint32_t slot, uint32_t w0, uint32_t w1, uint32_t w2) {
    if (uint8_t* p = Host(slot, 12)) [[likely]] {
      Store3(p, w0, w1, w2);
      return;
    }
    Slot(slot, w0, w1, w2);
  }
  [[gnu::always_inline]] void Put2(uint32_t slot, uint32_t id, uint32_t arg0) {
    if (uint8_t* p = Host(slot, 8)) [[likely]] {
      command_list::StoreAt(p, id);
      command_list::StoreAt(p + 4, arg0);
      return;
    }
    SlotHead(slot, id, arg0);
  }
  [[gnu::always_inline]] void Word(uint32_t address, uint32_t value) {
    if (uint8_t* p = Host(address, 4)) [[likely]] {
      command_list::StoreAt(p, value);
      return;
    }
    command_list::Store(address, value);
  }
  void Words(uint32_t address, const uint32_t* words, uint32_t count) {
    if (uint8_t* p = Host(address, 4 * count)) [[likely]] {
      command_list::StoreWordsAt(p, words, count);
      return;
    }
    command_list::StoreWords(address, words, count);
  }
  // Words of four words held in registers: on the plain path put together
  // in a register and stored once (the same 16 bytes), rather than stored to
  // a local array word by word and loaded back as 16 bytes, which no CPU
  // forwards from four 4-byte stores (the load waits for them to reach the
  // cache: ~1/6 of RecordShapeChecked's time on itc-compat.exe's Athlon II).
  [[gnu::always_inline]] void Words4(uint32_t address, uint32_t w0, uint32_t w1, uint32_t w2,
                                     uint32_t w3) {
#if defined(__SSE2__)
    if (uint8_t* p = Host(address, 16)) [[likely]] {
      const __m128i v = _mm_setr_epi32(int(w0), int(w1), int(w2), int(w3));
      _mm_storeu_si128(reinterpret_cast<__m128i*>(p), v);
      return;
    }
#endif
    const uint32_t w[4] = {w0, w1, w2, w3};
    Words(address, w, 4);
  }
  // A slot taken and its words written (Slot(Take(list), ...)): on the bump
  // path straight into the slots' bytes (a slot it hands out lies in them).
  [[gnu::always_inline]] uint32_t Command(uint32_t w0, uint32_t w1, uint32_t w2) {
    const uint32_t next = offset_ + 16;
    if (next < room_) [[likely]] {
      uint8_t* const p = slots_ + offset_;
      const uint32_t slot = base_ + offset_;
      offset_ = next;
      Store3(p, w0, w1, w2);
      return slot;
    }
    const uint32_t slot = TakeSlow(1);
    Put3(slot, w0, w1, w2);
    return slot;
  }
  [[gnu::always_inline]] uint32_t Head(uint32_t id, uint32_t arg0) {
    const uint32_t next = offset_ + 16;
    if (next < room_) [[likely]] {
      uint8_t* const p = slots_ + offset_;
      const uint32_t slot = base_ + offset_;
      offset_ = next;
      command_list::StoreAt(p, id);
      command_list::StoreAt(p + 4, arg0);
      return slot;
    }
    const uint32_t slot = TakeSlow(1);
    Put2(slot, id, arg0);
    return slot;
  }
  // EndRecord: command 36 (arg0, id, arg1, as the original stores them) and
  // the chunk closed, the header stored back first.
  void End() {
    const uint32_t slot = Take();
    uint8_t* p = Host(slot, 12);
    if (!p) [[unlikely]] {
      p = command_list::Bytes(slot);
    }
    command_list::StoreAt(p + 4, 0);
    command_list::StoreAt(p, 36);
    command_list::StoreAt(p + 8, 0);
    Flush();
    command_list::CloseChunk(list_);
  }

 private:
  // Counts below this take the bump path (16 * count can't wrap).
  static constexpr uint32_t kFastCount = 1u << 24;

  static void Store3(uint8_t* p, uint32_t w0, uint32_t w1, uint32_t w2) {
    command_list::StoreAt(p, w0);
    command_list::StoreAt(p + 4, w1);
    command_list::StoreAt(p + 8, w2);
  }

  // Everything but the bump: the load, the exact steps where the bump path
  // doesn't hold, a full list (0, or the program stopped).
  [[gnu::noinline]] uint32_t TakeSlow(uint32_t count) {
    if (!loaded_) {
      Load();
    }
    uint32_t first;
    if (fast_) {
      const uint32_t next = offset_ + (count << 4);
      if (count < kFastCount && next < room_) {
        first = base_ + offset_;
        offset_ = next;
        return first;
      }
      if (count < kFastCount) {
        // Full: used + count >= capacity, nothing changed.
        first = 0;
      } else {
        // A huge count: the exact steps from here (the bump's offset is
        // exact, every count before was below kFastCount).
        Demote();
        first = Exact(count);
      }
    } else if (header_) [[likely]] {
      first = Exact(count);
    } else {
      first = command_list::AllocateSlots(list_, count);
    }
    if (first == 0 && abort_) {
      ITC_LOG_ERROR("scenery_lists: the command list refused a slot after its checks");
      std::abort();
    }
    return first;
  }
  // AllocateSlots' steps on the kept header.
  uint32_t Exact(uint32_t count) {
    const uint32_t used = used_ + count;
    if (used >= capacity_) {
      return 0;
    }
    const uint32_t first = write_;
    used_ = used;
    write_ = first + (count << 4);
    dirty_ = true;
    return first;
  }
  // From the bump's state to the exact one.
  void Demote() {
    write_ = base_ + offset_;
    dirty_ = offset_ != 0;
    used_ += offset_ >> 4;
    offset_ = 0;
    room_ = 0;
    fast_ = false;
  }
  void Load() {
    loaded_ = true;
    fast_ = false;
    room_ = 0;
    offset_ = 0;
    header_ = guest::PlainRange(list_, 48);
    slots_ = nullptr;
    if (!header_) [[unlikely]] {
      return;
    }
    capacity_ = LoadAt(header_ + 8);
    used_ = LoadAt(header_ + 12);
    write_ = LoadAt(header_ + 44);
    // Every slot Take can hand out before the next load.
    base_ = write_;
    span_ = capacity_ > used_ ? (uint64_t(capacity_ - used_) << 4) : 0;
    if (span_ != 0 && span_ <= 0xFFFFFFFFu) {
      slots_ = guest::PlainRange(base_, uint32_t(span_));
    }
    // The bump path: the slots plain and no wrap in its sums (the room and
    // 16 * count each below 2^28).
    if (slots_ && capacity_ < (1u << 24)) {
      fast_ = true;
      room_ = uint32_t(span_);
    }
  }
  [[gnu::always_inline]] uint8_t* Host(uint32_t address, uint32_t size) const {
    const uint32_t offset = address - base_;
    if (slots_ && uint64_t(offset) + size <= span_) [[likely]] {
      return slots_ + offset;
    }
    return nullptr;
  }

  // The bump path's state first (read on every slot).
  uint32_t offset_ = 0;   // bytes taken since the load (bump path)
  uint32_t room_ = 0;     // the bump path's limit in bytes, 0 when off
  uint32_t base_ = 0;     // the write pointer at the load
  uint8_t* slots_ = nullptr;
  uint64_t span_ = 0;
  uint32_t list_;
  bool abort_;
  bool loaded_ = false;
  bool fast_ = false;
  bool dirty_ = false;
  uint8_t* header_ = nullptr;
  uint32_t capacity_ = 0;
  uint32_t used_ = 0;   // at the load (bump path), else the running count
  uint32_t write_ = 0;  // the exact steps' write pointer
};

// The depth RecordObject recorded at its header `constants` (its c3's z,
// schema::RecordedObjectConstants' +72): a float of the command list's slots,
// host order, as lfs gives it.
double RecordedDepth(uint32_t constants) {
  return double(command_list::LoadFloat(
      schema::RecordedObjectConstants(constants).depth_address()));
}

// The three chain heads of a model draw's entry (3 slots): RecordObject's
// constants (kind 3), the scene lights (kind 3) and the shape's recording
// (kind 4, the last), each head's link (+4) then its kind (+2, a halfword),
// in host order (the slots' since 2026-12-14).
void StoreHeadsBefore(uint32_t entry, uint32_t constants, uint32_t lights) {
  command_list::StoreU16(entry + 2, 3);
  command_list::Store(entry + 4, constants);
  command_list::StoreU16(entry + 18, 3);
  command_list::Store(entry + 16 + 4, lights);
  command_list::StoreU16(entry + 34, 4);
}

// Around the model's per-draw hook (vtable slot 1) when it isn't the empty
// function: its r6 is the c13 color in the slots (vertex c9-c13's +64), which
// a hook (game code, 360 order) may read or write. Its four words are put in
// the 360's order for the call and back in the host's after it (the same
// bits as the original's, which kept them in the 360's order throughout).
// None seen in play: the scenery models', the models' (0x8206CD18) and the
// part models' (0x8200338C) slot 1 is the empty function.
void SwapHookWords(uint32_t address) {
  uint8_t* const p = command_list::Bytes(address);
  for (uint32_t i = 0; i < 16; i += 4) {
    command_list::StoreAt(p + i, __builtin_bswap32(command_list::LoadAt(p + i)));
  }
}

// RecordShapeDepth's recording, its room checked, from the shape's address.
// Its slots through one ListCursor (no guest call inside), the shape's and
// records' words through their bytes.
// `color_joined` (the main pass's pre-pass with our course draws on): by
// group 0 material, whether its color draw is merged (scenery_batches::
// Shape::joined); those get no depth draw here, their color draws writing
// the depth themselves (docs/shader-rework.md, step 3: a depth from the
// game's shader and a color from ours differ in the last bits, and the
// color failed its depth test).
uint32_t RecordShapeDepthCheckedAt(uint32_t at, int32_t group, uint32_t mask,
                                   uint32_t with_flagged,
                                   const scenery_batches::DepthShape* joined = nullptr,
                                   const std::vector<uint8_t>* color_joined = nullptr) {
  const uint32_t list = G::record_list();
  const PlainShape sh(at);
  const uint32_t stream =
      sh.skinned() == 1 ? sh.skinned_stream1() : sh.vertex_buffer1_address();
  // Merged objects: the shape's copy (batches.h, ShapeCopy) when it has one.
  const scenery_batches::ShapeCopy* copy = joined ? joined->copy : nullptr;
  std::shared_ptr<const scenery_batches::Plan> copy_plan;
  if (!copy && sh.skinned() != 1) {
    copy_plan = scenery_batches::CopyOf(at, &copy);
  }
  command_list::OpenChunk(list);
  ListCursor s(list, false);
  const uint32_t header = s.Command(10, 1, 0);
  const uint32_t declaration = s.Take();
  s.Word(declaration, DepthVertexDeclaration(int32_t(sh.stream1_type())));
  s.Command(11, 1, 0);
  uint32_t slot = s.Command(1, copy ? copy->stream[1] : stream, 0);
  s.Word(slot + 12, copy ? copy->stride[1] : sh.stream1_stride());
  s.Command(7, 1, 0x01012B01);
  {
    uint32_t w[4];
    LoadDataWords(G::depth_constant_address(), 4, w);  // the image's: inline
    s.Words(s.Take(), w, 4);
  }
  if (sh.skinned() == 1) {
    const uint32_t indices = sh.skin();
    if (schema::SkinBlock(indices).object() != 0) {
      s.Command(22, 1, 0);
      slot = s.Take();
      s.Word(slot + 8, 1);
      s.Word(slot + 4, schema::SkinBlock(indices).object());
    }
  }
  auto draw = [&](uint32_t state_100, uint32_t cull, uint32_t index_buffer, uint32_t type,
                  uint32_t primitives) {
    s.Command(1, 2, 0);
    s.Head(100, state_100);
    s.Head(56, cull);
    s.Command(12, 1, 0);
    s.Word(s.Take(), index_buffer);
    s.Command(18, 1, 0);
    s.Put3(s.Take(), type, 0, primitives);
  };
  // --scenery_batches (batches.h): a joined group's materials in one draw,
  // when its records' states still agree and the recorder still picks them
  // all; else each as before.
  std::vector<uint8_t> apart;
  if (color_joined && group != 0) {
    color_joined = nullptr;
  }
  if (joined && group == 0 && color_joined) {
    // The depth groups hold only materials whose color draw is merged.
  } else if (joined && group == 0) {
    for (const scenery_batches::DepthGroup& g : joined->groups) {
      const PlainRecord first(g.records.front());
      const uint32_t state_100 = first.render_state_100(), cull = first.cull_mode();
      bool same = true;
      for (uint32_t record : g.records) {
        const PlainRecord r(record);
        same &= r.render_state_100() == state_100 && r.cull_mode() == cull &&
                DepthRecords(r, mask, with_flagged);
      }
      if (same) {
        draw(state_100, cull, g.index_buffer, 4, g.primitives);
        continue;
      }
      if (apart.empty()) {
        apart.assign(joined->joined.size(), 0);
      }
      for (uint32_t record : g.records) {
        apart[(record - FirstIn(sh, 0)) / 512] = 1;
      }
    }
  } else {
    joined = nullptr;
  }
  const int32_t count = CountIn(sh, group);
  uint32_t record = FirstIn(sh, group);
  for (int32_t i = 0; i < count; i++, record += 512) {
    if (joined && size_t(i) < joined->joined.size() && joined->joined[size_t(i)] &&
        (apart.empty() || !apart[size_t(i)])) {
      continue;
    }
    if (color_joined && size_t(i) < color_joined->size() && (*color_joined)[size_t(i)]) {
      continue;
    }
    const PlainRecord r(record);
    if (!DepthRecords(r, mask, with_flagged)) {
      continue;
    }
    if (copy) {
      const scenery_batches::MaterialCopy* mc = copy->Of(record);
      if (mc && mc->primitives) {
        draw(r.render_state_100(), r.cull_mode(), mc->index_buffer, 4, mc->primitives);
      }
      continue;
    }
    draw(r.render_state_100(), r.cull_mode(), r.index_buffer_address(), r.primitive_type(),
         r.draw_count());
  }
  s.End();
  return header;
}
uint32_t RecordShapeDepthChecked(uint32_t model, uint32_t shape, int32_t group,
                                 uint32_t mask, uint32_t with_flagged) {
  return RecordShapeDepthCheckedAt(ShapeAt(model, shape), group, mask, with_flagged);
}

}  // namespace

std::optional<uint32_t> RecordShapeDepth(uint32_t model, uint32_t shape,
                                         int32_t group, uint32_t mask, uint32_t with_flagged) {
  ITC_NATIVE_RUNNING("sub_825960D0 Model::RecordShapeDepth");
  const uint32_t slots = RecordShapeDepthSlots(model, shape, group, mask, with_flagged);
  if (slots == 0) {
    return 0;
  }
  if (!CanRecord(G::record_list(), slots)) {
    return std::nullopt;
  }
  return RecordShapeDepthChecked(model, shape, group, mask, with_flagged);
}

std::optional<DepthDraw> DrawShapeDepth(uint32_t model, uint32_t view_projection,
                                        uint32_t world, uint32_t shape, uint32_t group,
                                        uint32_t mask, uint32_t with_flagged, uint32_t frame,
                                        const std::array<uint32_t, 9>& context,
                                        const scenery_batches::DepthShape* joined) {
  ITC_NATIVE_RUNNING("sub_82596D48 Model::DrawShapeDepth");
  const uint32_t list = G::record_list();
  const int32_t which = (group & 0xFF) != 0 ? 1 : 0;
  // The model's +28 and +40 read once (the original reads +40 four times).
  const ModelWords words(model);
  const uint32_t at = ShapeIn(words.shapes(), shape);
  // In a shadow pass (draws/shadows/shadows.h) our draws are the only path:
  // the object's constants and the shape's depth recording aren't recorded,
  // a 1-slot entry (+2 = 4, +4 our list's marker) stands for them.
  const uint32_t key = G::depth_key();
  const bool shadow = draws::shadows::IsShadowKey(key);
  // Every slot it would take, checked before anything is done.
  if (!CanRecord(list, shadow ? 1 + 3
                              : 11 + 2 + RecordShapeDepthSlotsAt(at, which, mask, with_flagged))) {
    return std::nullopt;
  }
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
      draw.r3 = list;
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
    command_list::OpenChunk(list);
    const uint32_t entry = command_list::AllocateSlots(list, 1);
    command_list::CloseChunk(list);
    const std::optional<uint32_t> marker = RecordSceneListMarker(ours.list);
    command_list::Store(entry + 4, marker.value_or(0));
    command_list::StoreU16(entry + 2, 4);
    draw.submit = true;
    draw.entry = entry;
    draw.key = key;
    draw.depth = -double(ours.depth);
    return draw;
  }
  interpolation::BlendState_BeforeRecordObject(view_projection, world);
  interpolation::BlendState_SetRecordContext(context);
  const auto constants = RecordObject(view_projection, world);
  interpolation::BlendState_SetRecordContext({});
  interpolation::BlendState_AfterRecordObject();
  if (!constants) {
    ITC_LOG_ERROR("Model::DrawShapeDepth: RecordObject declined after its checks");
    std::abort();
  }
  command_list::OpenChunk(list);
  const uint32_t entry = command_list::AllocateSlots(list, 2);
  command_list::CloseChunk(list);
  if (CountAt(at, which) == 0) {
    draw.r3 = list;
    return draw;
  }
  // The chain heads in host order (the slots' since 2026-12-14): the link
  // words (ChunkItem's +4) and the kinds' halfwords (+2, at ^ 2).
  command_list::Store(entry + 4, *constants);
  command_list::StoreU16(entry + 2, 3);
  command_list::StoreU16(entry + 18, 4);
  command_list::Store(entry + 16 + 4,
                      RecordShapeDepthCheckedAt(at, which, mask, with_flagged, joined));
  draw.submit = true;
  draw.entry = entry;
  draw.key = key;
  draw.depth = -RecordedDepth(*constants);
  return draw;
}

namespace {


// SceneryRecordShape's slots, or nullopt where it declines (see the header).
// The shape's and records' words through their bytes (PlainShape,
// PlainRecord): each DrawShape counts both groups' before recording.
// From the shape `sh` (ShapeAt's), which SceneryDrawShape's count shares
// between both groups and the depth draw (nothing writes in between).
std::optional<uint32_t> SceneryRecordShapeSlotsIn(uint32_t model, const PlainShape& sh,
                                                  int32_t group, uint32_t set_shaders,
                                                  uint32_t c76, uint32_t range) {
  const schema::SceneryModel m(model);
  const int32_t count = CountIn(sh, group);
  if (count == 0) {
    return 0;
  }
  if (!models::VertexDeclaration(sh.stream0_type(), int32_t(sh.stream1_type()),
                                 sh.stream2_type())) {
    return std::nullopt;
  }
  const uint32_t type = sh.stream1_type();
  const bool short_streams = type == 9 || type == 10 || sh.stream2_type() == 6;
  uint32_t slots = 2 + (short_streams ? 3 : 4) + 1 + 4 + 1 + 12 + 1 + 8 + 1;
  if (sh.skinned() == 1 && schema::SkinBlock(sh.skin()).object() != 0) {
    slots += 2;
  }
  // The model's +48 read once (nothing in the loop writes; it reads it on
  // every material).
  const uint32_t provider = m.texture_provider<schema::View>().address;
  uint32_t material = FirstIn(sh, group);
  for (int32_t i = 0; i < count; i++, material += 512) {
    const PlainRecord rec(material);
    const int32_t textures = int32_t(rec.texture_count());
    if (textures > 4 || int32_t(rec.material_animation()) != -1) {
      return std::nullopt;
    }
    slots += (set_shaders != 0 ? 4 : 0) + 6 + 6 + 2 + (group == 0 ? 3 : 0) + 2 + 4;
    if (provider != 0 && textures != 0) {
      slots += 2 + 4 * uint32_t(std::max(textures, 0));
    } else {
      slots += 5;
    }
    const uint32_t flags = rec.flags();
    slots += ((flags & 2) != 0 ? 2 : 0) + ((flags & 4) != 0 ? 2 : 0);
    slots += (range != 0 ? 4 : 0) + (c76 != 0 ? 4 : 0);
  }
  return slots;
}
std::optional<uint32_t> SceneryRecordShapeSlots(uint32_t model, uint32_t shape,
                                                int32_t group, uint32_t set_shaders,
                                                uint32_t c76, uint32_t range) {
  return SceneryRecordShapeSlotsIn(model, PlainShape(ShapeAt(model, shape)), group, set_shaders,
                                   c76, range);
}

// A slot, which the checks before made sure of.
uint32_t Take(uint32_t list, uint32_t count = 1) {
  const uint32_t slot = command_list::AllocateSlots(list, count);
  if (slot == 0) {
    ITC_LOG_ERROR("scenery_lists: the command list refused a slot after its checks");
    std::abort();
  }
  return slot;
}

// The bits CopyFloat stores for the word `bits` it loads (lfs then stfs:
// float, double, float).
uint32_t CopiedFloat(uint32_t bits) {
  return std::bit_cast<uint32_t>(float(double(AsFloat(bits))));
}
// CopyFloats into slots (up to 4 floats): the source's words read as one
// range (guest::LoadWords: each as LoadFloat reads it), stored through the
// cursor.
void CopyFloatsTo(ListCursor& s, uint32_t to, uint32_t from, uint32_t count) {
  uint32_t w[4];
  guest::LoadWords(from, count, w);
  for (uint32_t i = 0; i < count; i++) {
    w[i] = CopiedFloat(w[i]);
  }
  s.Words(to, w, count);
}

// Vertex c9-c13's textures' colors (the recorders' shared loop): texture
// `j`'s slot at `out`, its color's first two floats from the model's +320
// table where its index (+208) isn't -1, else (0, 0, 0, 1); returns the
// third float (the table's, or the record's +240 one). Inlined into the
// recorders (a call of its own a texture before); its two words stored as
// one run (the same bytes as word by word).
[[gnu::always_inline]] inline double TextureColor(ListCursor& s, const PlainRecord& rec,
                                                  uint32_t float4_values, uint32_t out,
                                                  uint32_t j, double zero, double one) {
  const int32_t index = int32_t(rec.At(rec.color_index_address() + 4 * j));
  if (index != -1) {
    const uint32_t color = (uint32_t(index) << 4) + float4_values;
    uint32_t c[3];
    LoadDataWords(color, 3, c);
    const uint32_t w[2] = {CopiedFloat(c[0]), CopiedFloat(c[1])};
    s.Words(out, w, 2);
    return double(AsFloat(c[2]));
  }
  // Its four words from registers (Words4: no store forwarding stall).
  const uint32_t zero_bits = std::bit_cast<uint32_t>(float(zero));
  s.Words4(out, zero_bits, zero_bits, zero_bits, std::bit_cast<uint32_t>(float(one)));
  return double(AsFloat(rec.At(rec.texture_float_address() + 4 * j)));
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
// y words and its third float as TextureColor gives them.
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
  groups.groups.clear();
  groups.group_of.assign(count, -1);
  groups.offsets.assign(count, {});
  groups.thirds.assign(count, {});
  groups.layers.assign(count, {});
  // (No words written once the copies are the GPU's: drawn alone.)
  if (!shape.copy || (shape.copies && shape.copies->frozen) ||
      m.texture_provider() == 0 ||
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
        scenery_batches::WriteLayerWords(shape, segment, groups, n);
      }
    }
  }
  return true;
}

// The slots through one ListCursor, stored back before each guest call (the
// draw hook unless it's the empty function, the provider's slots where they
// call the guest); the shape's and records' words through their bytes.
uint32_t RecordShapeCheckedAt(const DrawCalls& calls, uint32_t frame,
                              uint32_t model, uint32_t at, uint32_t shape, int32_t group,
                              uint32_t set_shaders, uint32_t c76, uint32_t range,
                              uint32_t pair_offset,
                              const scenery_batches::Shape* joined = nullptr) {
  const SceneryModelWords m(model);
  const uint32_t list = G::record_list();
  const PlainShape sh(at);
  uint32_t stream = sh.vertex_buffer1_address();
  uint32_t second = sh.vertex_buffer2_address();
  if (sh.skinned() == 1) {
    stream = sh.skinned_stream1();
    second = sh.skinned_stream2();
  }
  // Merged objects: the shape's copy (batches.h, ShapeCopy), which every
  // draw of it reads (its own buffers aren't the GPU's).
  const scenery_batches::ShapeCopy* copy = joined ? joined->copy : nullptr;
  std::shared_ptr<const scenery_batches::Plan> copy_plan;
  if (!copy && sh.skinned() != 1) {
    copy_plan = scenery_batches::CopyOf(at, &copy);
  }
  command_list::OpenChunk(list);
  // The frame's +80 to +127 (the original's temporaries) through its bytes.
  const FrameWords fw(frame, 128);
  ListCursor s(list, true);
  // The provider's slots from this frame, the cursor stored back and the
  // provider's vtable word forgotten before each guest call.
  ProviderVtable provider_vtable;
  ProviderSlots provider_slots(calls, frame, [&s, &provider_vtable] {
    s.Flush();
    provider_vtable.Forget();
  });
  const uint32_t header = s.Take();
  fw.Store(84, header);
  s.Put3(header, 10, 1, 0);
  const uint32_t declaration = s.Take();
  s.Word(declaration, *models::VertexDeclaration(sh.stream0_type(), int32_t(sh.stream1_type()),
                                                 sh.stream2_type()));
  const uint32_t type = sh.stream1_type();
  const bool short_streams = type == 9 || type == 10 || sh.stream2_type() == 6;
  uint32_t slot;
  s.Command(11, short_streams ? 2 : 3, 0);
  if (copy && copy->streams == (short_streams ? 2u : 3u)) {
    for (uint32_t k = 0; k < copy->streams; k++) {
      slot = s.Command(k, copy->stream[k], 0);
      s.Word(slot + 12, copy->stride[k]);
    }
  } else {
    if (copy) {
      static int logged = 0;
      if (logged++ < 5) {
        ITC_LOG_ERROR("scenery_batches: shape {:08X}'s copy has {} streams, its draw {}", at,
                      copy->streams, short_streams ? 2 : 3);
      }
    }
    copy = nullptr;
    slot = s.Command(0, sh.vertex_buffer0_address(), 0);
    s.Word(slot + 12, sh.stream0_stride());
    slot = s.Command(1, stream, 0);
    s.Word(slot + 12, sh.stream1_stride());
    if (!short_streams) {
      slot = s.Command(2, second, 0);
      s.Word(slot + 12, sh.stream2_stride());
    }
  }
  if (sh.skinned() == 1) {
    const uint32_t indices = sh.skin();
    if (schema::SkinBlock(indices).object() != 0) {
      s.Command(22, 1, 0);
      slot = s.Take();
      s.Word(slot + 8, 1);
      s.Word(slot + 4, schema::SkinBlock(indices).object());
    }
  }
  s.Command(2, 4, 0);
  {
    // The shape's +432 read once (nothing between writes it).
    const uint32_t state28 = sh.sampler_state_28();
    for (uint32_t k = 0; k < 4; k++) {
      s.Command(k, 28, state28);
    }
  }
  uint32_t material = FirstIn(sh, group);
  const int32_t count = CountIn(sh, group);
  s.Command(2, 12, 0);
  for (uint32_t k = 0; k < 4; k++) {
    s.Command(k, 16, 4);
    s.Command(k, 20, 4);
    s.Command(k, 36, 3);
  }
  const double one = Lfs(G::one_address());
  const double zero = Lfs(G::zero_address());
  if (count > 0) {
    fw.StoreFloat(116, float(one));
    fw.StoreFloat(120, float(zero));
    fw.StoreFloat(124, float(zero));
    // A material recorded; with `merged` (scenery_batches::Groups, merged
    // objects), its draw is the group's: the marker, the segment's stream
    // copies, the group's indices, the shape's streams put back.
    auto record = [&](uint32_t material, int32_t i, const scenery_batches::Group* merged) {
      const PlainRecord rec(material);
      // What a merged group's draw through our renderer takes
      // (draws/course_draws.h), gathered as the commands are written.
      draws::course_draws::GroupDraw ours;
      const bool try_ours = merged && joined && draws::course_draws::Enabled();
      {
        const uint32_t ones = std::bit_cast<uint32_t>(float(one));
        fw.Store4(96, ones, ones, ones, ones);
      }
      fw.Store(80, rec.blend_mode());
      // The shaders: the model's own pair, or the shared one.
      if (set_shaders != 0) {
        const uint32_t pair = rec.shared_pair();
        if (pair == 0) {
          const uint32_t pairs = m.shader_pairs();
          ours.vertex_object =
              schema::ModelShaderPair((rec.shader_pair() << 4) + pairs).vertex_shader();
          ours.pixel_object =
              schema::ModelShaderPair((rec.shader_pair() << 4) + pairs).pixel_shader();
          s.Command(8, 1, 0);
          slot = s.Take();
          s.Word(slot, ours.vertex_object);
          s.Command(9, 1, 0);
          slot = s.Take();
          s.Word(slot, ours.pixel_object);
        } else {
          // Our draws pick their program by the pair (draws/course.h).
          ours.pair = rec.shared_pair() + pair_offset;
          ours.vertex_object = models::SharedVertexShader(ours.pair);
          ours.pixel_object = models::SharedPixelShader(ours.pair);
          s.Command(8, 1, 0);
          slot = s.Take();
          s.Word(slot, ours.vertex_object);
          s.Command(9, 1, 0);
          slot = s.Take();
          s.Word(slot, ours.pixel_object);
        }
      }
      // Vertex c9-c13: the textures' colors, then the material's +0.
      s.Command(7, 5, 0x00010905);
      const uint32_t vertex = s.Take(5);
      {
        const uint32_t float4_values = m.float4_values();
        for (int32_t j = 0; j < int32_t(rec.texture_count()); j++) {
          const double third = TextureColor(s, rec, float4_values, vertex + 16 * uint32_t(j),
                                            uint32_t(j), zero, one);
          fw.StoreFloat(96 + 4 * uint32_t(j), float(third));
        }
      }
      {
        uint32_t w[4];
        rec.Words(0, 4, w);
        s.Words(vertex + 64, w, 4);
        std::copy(w, w + 4, ours.c13);
      }
      // The model's per-draw hook (slot 1): the scenery models' is the empty
      // function, which runs no game code (the cursor carries on).
      {
        const uint32_t args[5] = {model, shape, uint32_t(i), vertex + 64, frame + 80};
        const uint32_t hook = m.vtable().draw_hook();
        if (hook != kEmptyFunction) {
          s.Flush();
          provider_vtable.Forget();
          provider_slots.Forget();
          SwapHookWords(vertex + 64);
        }
        calls.call(calls.user, hook, args, 5, frame, 0x82147170);
        if (hook != kEmptyFunction) {
          SwapHookWords(vertex + 64);
        }
      }
      // Pixel c63-c67, its 20 words put together as the original's copies
      // leave them (+44 the float copied over the +32 run's last word).
      s.Command(7, 5, 0x01013F05);
      const uint32_t pixel = s.Take(5);
      {
        uint32_t w[20];
        fw.LoadRun(96, 4, w + 16);
        rec.Words(64, 4, w + 0);
        fw.StoreThenLoad4(112, CopiedFloat(rec.At(rec.pixel_c64_x_address())), w + 4);
        rec.Words(16, 4, w + 8);
        w[11] = CopiedFloat(rec.At(rec.pixel_c64_z_address()));
        rec.Words(32, 4, w + 12);
        s.Words(pixel, w, 20);
        std::copy(w, w + 20, ours.pixel);
      }
      // The blend (render state 3) and, for the shape's group 0, 96 and 100
      // (`group`, the function's; a merged group is `merged`).
      s.Command(3, 1, 0);
      slot = s.Take();
      ours.blend_control = guest::LoadU32((fw.Load(80) << 2) + G::blend_states_address());
      s.Put2(slot, 0, ours.blend_control);
      ours.alpha_test = rec.render_state_96() != 0;
      ours.alpha_ref = ours.alpha_test ? 64 : rec.render_state_100();
      if (group == 0) {
        if (rec.render_state_96() != 0) {
          s.Command(1, 2, 0);
          s.Head(96, 1);
          s.Head(100, 64);
        } else {
          s.Command(1, 2, 0);
          s.Head(96, 0);
          s.Head(100, rec.render_state_100());
        }
      }
      s.Command(1, 1, 0);
      ours.cull = rec.cull_mode();
      s.Head(56, ours.cull);
      // The textures and their sampler states.
      const uint32_t provider = m.texture_provider();
      if (provider != 0 && rec.texture_count() != 0) {
        s.Command(4, rec.texture_count(), 0);
        for (int32_t k = 0; k < int32_t(rec.texture_count()); k++) {
          const uint32_t id = rec.xpr_index_address() + 4 * uint32_t(k);
          const uint32_t set = m.animations();
          uint32_t texture = 0;
          bool lookup = true;
          // The record's two ids, each read once (the original reads them
          // again for the animation's test; nothing between writes them).
          uint32_t first = rec.At(id);
          uint32_t second_word = rec.At(rec.texture_index_address() + 4 * uint32_t(k));
          if (set != 0 && first == 0) {
            const uint32_t entry = AnimationCurrentFrame(set, second_word);
            if (entry == 0) {
              lookup = false;
            } else {
              second_word = AnimationWord(entry + 4);  // the texture id
              first = AnimationWord(entry);            // unknown_0
            }
          }
          if (lookup) {
            const uint32_t from = m.texture_provider();
            const uint32_t args[3] = {from, first, second_word};
            texture = provider_slots.XprTexture(args, 0x821473D0, [&] {
              return schema::TextureProviderVtable(provider_vtable.Of(from)).xpr_texture_5();
            });
          }
          s.Head(uint32_t(k), texture);
          if (k < 4) {
            ours.textures[k] = texture;
          }
        }
        s.Command(2, rec.texture_count() * 3, 0);
        // The model's +432 read once (no call in this loop).
        const uint32_t state24 = m.sampler_state_24();
        for (int32_t k = 0; k < int32_t(rec.texture_count()); k++) {
          const uint32_t sampler = uint32_t(k);
          const uint32_t u = rec.At(rec.sampler_state_0_address() + 4 * sampler);
          const uint32_t v = rec.At(rec.sampler_state_4_address() + 4 * sampler);
          s.Command(sampler, 0, u);
          s.Command(sampler, 4, v);
          s.Command(sampler, 24, state24);
          if (sampler < 4) {
            ours.address_u[sampler] = u;
            ours.address_v[sampler] = v;
          }
        }
        ours.mip_filter = state24;
        ours.filter = 4;  // stages 0-3's Min/MagFilter, set above
        ours.max_anisotropy = 3;  // and MaxAnisotropy
        ours.lod_bias = sh.sampler_state_28();  // and MipMapLodBias
      } else {
        s.Command(4, 4, 0);
        for (uint32_t k = 0; k < 4; k++) {
          s.Head(k, 0);
        }
      }
      // The environment textures.
      for (const auto& [bit, function_slot, lr] :
           {std::tuple<uint32_t, uint32_t, uint32_t>{2, 24, 0x82147534},
            std::tuple<uint32_t, uint32_t, uint32_t>{4, 20, 0x82147590}}) {
        if ((rec.flags() & bit) == 0) {
          continue;
        }
        const uint32_t from = m.texture_provider();
        const uint32_t args[3] = {from, rec.environment_arg_1(),
                                  rec.environment_arg_0()};
        const uint32_t texture = provider_slots.XprTexture(args, lr, [&] {
          const schema::TextureProviderVtable vtable(provider_vtable.Of(from));
          return function_slot == 24 ? vtable.xpr_texture_6() : vtable.xpr_texture_5();
        });
        s.Command(4, 1, 0);
        s.Head(6, texture);
        ours.environment = texture;  // bit 4's after bit 2's: the last wins
      }
      // Vertex c86 from the range and pixel c76.
      if (range != 0) {
        s.Command(7, 1, 0x00015601);
        slot = s.Take();
        const double near = Lfs(range);
        const double far = Lfs(range + 4);
        const double span = double(float(far - near));
        const uint32_t w[4] = {std::bit_cast<uint32_t>(float(near)), std::bit_cast<uint32_t>(float(far)),
                               std::bit_cast<uint32_t>(float(double(float(one / span)))),
                               std::bit_cast<uint32_t>(float(zero))};
        s.Words(slot, w, 4);
      }
      if (c76 != 0) {
        s.Command(7, 1, 0x01014C01);
        slot = s.Take();
        CopyFloatsTo(s, slot, c76, 4);
        ours.has_c76 = true;
        guest::LoadWords(c76, 4, ours.c76);
      }
      if (const uint32_t test = draws::TestDrawList(); test != UINT32_MAX) [[unlikely]] {
        s.Command(7, 1, 0x01000001u | draws::kMarkerType << 16);  // --scene_test_draw
        slot = s.Take();
        s.Words4(slot, test, draws::PacketSerial(), 0, 0);
      }
      std::optional<uint32_t> our_list;
      if (try_ours) {
        ours.shape = joined;
        ours.group = merged;
        our_list = draws::course_draws::Record(ours);
      }
      if (our_list) {
        // Our list's marker in place of the group's marker and draw.
        s.Command(7, 1, 0x01000001u | draws::kMarkerType << 16);
        slot = s.Take();
        s.Words4(slot, *our_list, draws::PacketSerial(), 0, 0);
      } else if (merged) {
        s.Command(7, 1, 0x01000001u | scenery_batches::kMaterialMarkerType << 16);
        slot = s.Take();
        s.Words4(slot, merged->classes[0], merged->classes[1], 0, 0);
        s.Command(12, 1, 0);
        slot = s.Take();
        s.Word(slot, merged->index_buffer);
        s.Command(18, 1, 0);
        slot = s.Take();
        s.Put3(slot, 4, 0, merged->primitives);
      } else if (copy) {
        // The draw, its triangles in the copy (none: nothing drawn).
        const scenery_batches::MaterialCopy* mc = copy->Of(material);
        if (mc && mc->primitives) {
          s.Command(12, 1, 0);
          slot = s.Take();
          s.Word(slot, mc->index_buffer);
          s.Command(18, 1, 0);
          slot = s.Take();
          s.Put3(slot, 4, 0, mc->primitives);
        }
      } else {
        // The draw.
        s.Command(12, 1, 0);
        slot = s.Take();
        s.Word(slot, rec.index_buffer_address());
        s.Command(18, 1, 0);
        slot = s.Take();
        s.Put3(slot, rec.primitive_type(), 0, rec.draw_count());
      }
      // The constants put back.
      if (range != 0) {
        s.Command(7, 1, 0x00015601);
        slot = s.Take();
        CopyFloatsTo(s, slot, G::range_after_address(), 4);
      }
      if (c76 != 0) {
        s.Command(7, 1, 0x01014C01);
        slot = s.Take();
        CopyFloatsTo(s, slot, G::pixel_c76_after_address(), 4);
      }
    };
    if (!joined || group != 0) {
      for (int32_t i = 0; i < count; i++, material += 512) {
        record(material, i, nullptr);
      }
    } else {
      // In the game's order: a material not joined where it is, a
      // segment (its materials with markers, then its draw) where its
      // first material is; the segment's later materials then skipped.
      // Same-depth pieces are drawn with "greater or equal", the last one
      // winning: a material drawn after a segment's first stays after it.
      auto segment_starting = [&](int32_t i) -> const scenery_batches::Segment* {
        for (const scenery_batches::Segment& segment : joined->segments) {
          if (segment.records.front() == material + 512 * uint32_t(i)) {
            return &segment;
          }
        }
        return nullptr;
      };
      for (int32_t i = 0; i < count; i++) {
        if (size_t(i) >= joined->joined.size() || !joined->joined[size_t(i)]) {
          record(material + 512 * uint32_t(i), i, nullptr);
          continue;
        }
        const scenery_batches::Segment* segment = segment_starting(i);
        if (!segment) {
          continue;  // recorded with its segment
        }
        // Its groups (merged objects), made at its first draw and checked
        // at each: a group a draw where its first material is, the others
        // drawn alone, in the segment's order.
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
          const int32_t index = int32_t((segment->records[n] - material) / 512);
          if (g < 0) {
            record(segment->records[n], index, nullptr);
          } else if (groups.groups[size_t(g)].members.front() == n) {
            record(segment->records[n], index, &groups.groups[size_t(g)]);
          }
        }
      }
    }
  }
  s.Command(2, 8, 0);
  for (uint32_t k = 0; k < 4; k++) {
    s.Command(k, 16, 1);
    s.Command(k, 20, 1);
  }
  s.End();
  return header;
}
uint32_t RecordShapeChecked(const DrawCalls& calls, uint32_t frame,
                            uint32_t model, uint32_t shape, int32_t group, uint32_t set_shaders,
                            uint32_t c76, uint32_t range, uint32_t pair_offset,
                            const scenery_batches::Shape* joined = nullptr) {
  return RecordShapeCheckedAt(calls, frame, model, ShapeAt(model, shape), shape, group,
                              set_shaders, c76, range, pair_offset, joined);
}

// The course's draws through our renderer (docs/shader-rework.md, step 5):
// what RecordShapeCheckedAt would record for the shape's `group` (with the
// shaders set: SceneryDrawShape's), as our draws in its order: a merged
// group's draw where its first material is, every other material drawn
// alone from the shape's copy (draws/course_draws.h). Nothing goes to the
// command list. False (and `out` incomplete) when a material can't be drawn
// so (a model's own shader pair, a skinned or uncopied shape, no mesh): the
// shape is then recorded as before. `why` counts the refusals.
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

bool IsIdentity(uint32_t address);

// Where a shape that isn't a course pass's own is drawn (SceneryDrawShape,
// ModelDrawShape; draws/course_draws.h's GroupDraw): its pass and lights
// blocks (0: the current pass's) and whether its world is the identity.
struct LooseView {
  uint32_t pass_block = 0, lights_block = 0;
  bool world_identity = true;
  uint32_t keys[2] = {};  // the groups' queue keys (a loose view's)
};

// The pass block for a draw with this view-projection, world and range
// (guest addresses; range 0: VS c86 as the recorders leave it), or the
// current pass's (`view` left as it is) when it's a course pass's own.
LooseView LooseViewOf(uint32_t view_projection, uint32_t world, uint32_t range) {
  LooseView view;
  view.world_identity = IsIdentity(world);
  if (range == 0 && view.world_identity &&
      draws::course_frame::MatchesCurrent(view_projection)) {
    return view;
  }
  // World x view-projection, as RecordObject's product.
  vector_library::Mat4 w, product;
  matrix_math::Copy(w, MatrixAt(world));
  matrix_math::Multiply(product, w, MatrixAt(view_projection));
  float wvp[16];
  static_assert(sizeof(product) == sizeof(wvp));
  std::memcpy(wvp, &product, sizeof(wvp));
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
  view.pass_block = draws::course_frame::LoosePassBlock(wvp, c86);
  view.lights_block = draws::course_frame::LightsBlockOrEmpty();
  view.keys[0] = guest::LoadU32(G::group0_key_address());
  view.keys[1] = guest::LoadU32(G::group1_key_address());
  return view;
}

bool GatherShapeDraws(const DrawCalls& calls, uint32_t frame, uint32_t model, uint32_t shape,
                      uint32_t at, int32_t group, uint32_t c76, uint32_t pair_offset,
                      const scenery_batches::Shape* joined, const LooseView& view,
                      std::vector<draws::Draw>& out) {
  const SceneryModelWords m(model);
  const PlainShape sh(at);
  const uint32_t hook = m.vtable().draw_hook();
  if (hook != kEmptyFunction) {
    g_gather.hook++;  // (counted: called for each material below)
  }
  const scenery_batches::ShapeCopy* copy = joined ? joined->copy : nullptr;
  std::shared_ptr<const scenery_batches::Plan> copy_plan;
  if (!copy && sh.skinned() != 1) {
    copy_plan = scenery_batches::CopyOf(at, &copy);
    if (!copy) {
      copy = scenery_batches::OwnCopyOf(model, shape);  // a model not the course's
    }
  }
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
    const std::optional<draws::Draw> d = draws::course_draws::Make(ours, &why);
    if (!d) {
      g_gather.refused[uint32_t(why) % 5]++;
      return false;
    }
    out.push_back(*d);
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

// Whether the matrix at `address` is the identity (the course's world).
bool IsIdentity(uint32_t address) {
  for (uint32_t row = 0; row < 4; row++) {
    for (uint32_t col = 0; col < 4; col++) {
      if (guest::LoadU32(address + 16 * row + 4 * col) != (row == col ? 0x3F800000u : 0u)) {
        return false;
      }
    }
  }
  return true;
}

// An entry for the render queue holding our list's marker (one out-of-line
// item, kind 4: the last), handed over where the shape's entry would go.
std::optional<uint32_t> SceneListEntry(uint32_t our_list) {
  const uint32_t list = G::record_list();
  if (!CanRecord(list, 4)) {
    return std::nullopt;
  }
  const std::optional<uint32_t> marker = RecordSceneListMarker(our_list);
  if (!marker) {
    return std::nullopt;
  }
  command_list::OpenChunk(list);
  const uint32_t entry = command_list::AllocateSlots(list, 1);
  command_list::CloseChunk(list);
  command_list::StoreU16(entry + 2, 4);
  command_list::Store(entry + 4, *marker);
  return entry;
}

}  // namespace

bool SceneryHasEmptyDrawHook(uint32_t model) {
  return SceneryModelWords(model).vtable().draw_hook() == kEmptyFunction;
}

std::optional<uint32_t> SceneryRecordShape(const DrawCalls& calls, uint32_t frame,
                                           uint32_t model, uint32_t shape, int32_t group,
                                           uint32_t set_shaders, uint32_t c76, uint32_t range,
                                           uint32_t pair_offset) {
  ITC_NATIVE_RUNNING("sub_82146BD0 SceneryModel::RecordShape");
  const auto slots =
      SceneryRecordShapeSlots(model, shape, group, set_shaders, c76, range);
  if (!slots) {
    return std::nullopt;
  }
  if (*slots == 0) {
    return 0;
  }
  if (!CanRecord(G::record_list(), *slots)) {
    return std::nullopt;
  }
  return RecordShapeChecked(calls, frame, model, shape, group, set_shaders, c76, range,
                            pair_offset);
}

namespace {

// The slots SceneryDrawShape takes when the shape is visible, or nullopt
// where a recorder would decline.
std::optional<uint32_t> SceneryDrawShapeSlots(uint32_t model, uint32_t shape,
                                              uint32_t depth_too, uint32_t c76,
                                              uint32_t range) {
  // The model's +40 and the shape's bytes found once for the three counts
  // (they only read).
  const PlainShape sh(ShapeAt(model, shape));
  const auto group0 = SceneryRecordShapeSlotsIn(model, sh, 0, 1, c76, range);
  const auto group1 = SceneryRecordShapeSlotsIn(model, sh, 1, 1, c76, range);
  if (!group0 || !group1) {
    return std::nullopt;
  }
  uint32_t slots = 6 + 11 + 65 + *group0 + *group1;
  if (int32_t(depth_too) != 0) {
    slots += 2 + RecordShapeDepthSlotsIn(sh, 0, 0, 0);
  }
  return slots;
}

}  // namespace

std::optional<SceneryDraw> SceneryDrawShape(const DrawCalls& calls,
                                            uint32_t frame, uint32_t model,
                                            uint32_t view_projection, uint32_t world,
                                            uint32_t shape, uint32_t depth_too, uint32_t c76,
                                            uint32_t range, uint32_t pair_offset,
                                            uint32_t caller_r24,
                                            const scenery_batches::Shape* joined,
                                            const scenery_batches::DepthShape* depth_joined) {
  ITC_NATIVE_RUNNING("sub_82147D88 SceneryModel::DrawShape");
  const uint32_t list = G::record_list();
  // Every slot it would take, checked before anything is done.
  auto slots = SceneryDrawShapeSlots(model, shape, depth_too, c76, range);
  if (slots && joined) {
    // A group's draw: its marker, the streams set and put back.
    for (const scenery_batches::Segment& segment : joined->segments) {
      *slots += 14 * uint32_t(segment.records.size());
    }
  }
  if (!slots || !CanRecord(list, *slots)) {
    return std::nullopt;
  }
  SceneryDraw draw;
  if (schema::SceneryModel(model).header() == 0) {
    draw.r3 = model;
    return draw;
  }
  if ((IsShapeVisible(model, view_projection, world, shape, frame - 96) & 0xFF) == 0) {
    draw.r3 = 0;
    return draw;
  }
  // The course's draws (docs/shader-rework.md, step 5): the shape drawn by
  // our lists, a marker entry a group where its entry would go; nothing else
  // of it reaches the command list, its depth pre-pass neither (our color
  // draws write the depth). A course pass's shape (its view-projection the
  // pass's, the identity world, no range) takes the pass's blocks; others
  // (the minimap's map, the point lists' objects) a pass block of their own
  // (LooseViewOf). A shape with a material we can't draw is recorded as
  // before.
  if (draws::course_draws::Enabled()) {
    const uint32_t record_frame = frame - kRecordShapeFrame;
    guest::StoreU32(record_frame, frame);  // its back chain, as stwu
    const uint32_t at = ShapeAt(model, shape);
    const LooseView view = LooseViewOf(view_projection, world, range);
    std::vector<draws::Draw> ours[2];
    bool all = true;
    for (int32_t g = 0; g < 2 && all; g++) {
      all = models::MaterialCount(model, shape, g) == 0 ||
            GatherShapeDraws(calls, record_frame, model, shape, at, g, c76, pair_offset, joined,
                             view, ours[g]);
    }
    g_gather.shapes++;
    if (g_gather.shapes % 100000 == 1) {
      ITC_LOG_INFO("scenery_lists: course shapes {} (recorded as before: {} without a copy, {} "
                   "a model's own pair, {} a draw hook, {} no shaders, {} no program, {} no "
                   "pass, {} no mesh)",
                   g_gather.shapes, g_gather.no_copy, g_gather.own_pair, g_gather.hook,
                   g_gather.refused[1], g_gather.refused[2], g_gather.refused[3],
                   g_gather.refused[4]);
    }
    if (all) {
      // The sort depth RecordObject records (its product's c3.z: world times
      // view-projection, the world the identity).
      vector_library::Mat4 copy, product;
      matrix_math::Copy(copy, MatrixAt(world));
      matrix_math::Multiply(product, copy, MatrixAt(view_projection));
      float depth_bits[16];
      static_assert(sizeof(product) == sizeof(depth_bits));
      std::memcpy(depth_bits, &product, sizeof(depth_bits));
      const double depth = double(depth_bits[14]);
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
        if (models::MaterialCount(model, shape, g.group) == 0 || ours[g.group].empty()) {
          draw.queued = false;
          draw.r3 = 0;
          continue;
        }
        const uint32_t our_list = draws::course_draws::RecordList(ours[g.group]);
        const std::optional<uint32_t> entry = SceneListEntry(our_list);
        if (!entry) {
          ITC_LOG_ERROR("SceneryModel::DrawShape: no room for our list's marker");
          continue;
        }
        draw.r3 = calls.submit(calls.user, *entry, guest::LoadU32(g.key),
                               g.negate ? -depth : depth, frame, g.lr);
        draw.queued = true;
      }
      return draw;
    }
  }
  command_list::OpenChunk(list);
  const uint32_t entry0 = Take(list, 3);
  const uint32_t entry1 = Take(list, 3);
  command_list::CloseChunk(list);
  interpolation::BlendState_BeforeRecordObject(view_projection, world);
  interpolation::BlendState_SetRecordContext({0x82147E10, caller_r24, world, 0x82960000u, shape,
                                              view_projection, entry1, entry0, model});
  const auto constants = RecordObject(view_projection, world);
  interpolation::BlendState_SetRecordContext({});
  interpolation::BlendState_AfterRecordObject();
  const auto lights = RecordSceneLights();
  if (!constants || !lights) {
    ITC_LOG_ERROR("SceneryModel::DrawShape: a recorder declined after its checks");
    std::abort();
  }
  const uint32_t record_frame = frame - kRecordShapeFrame;
  guest::StoreU32(record_frame, frame);  // its back chain, as stwu
  struct Group {
    int32_t group;
    uint32_t entry;
    uint32_t key;
    bool negate;
    uint32_t lr;
  };
  const Group groups[2] = {{0, entry0, G::group0_key_address(), true, 0x82147EA8},
                           {1, entry1, G::group1_key_address(), false, 0x82147F1C}};
  for (const Group& g : groups) {
    if (models::MaterialCount(model, shape, g.group) == 0) {
      draw.queued = false;
      draw.r3 = 0;
      continue;
    }
    StoreHeadsBefore(g.entry, *constants, *lights);
    command_list::Store(g.entry + 32 + 4,
                        RecordShapeChecked(calls, record_frame, model, shape, g.group, 1, c76,
                                           range, pair_offset, joined));
    const double depth = RecordedDepth(*constants);
    draw.r3 = calls.submit(calls.user, g.entry, guest::LoadU32(g.key),
                           g.negate ? -depth : depth, frame, g.lr);
    draw.queued = true;
  }
  if (int32_t(depth_too) == 0) {
    return draw;
  }
  command_list::OpenChunk(list);
  const uint32_t entry = Take(list, 2);
  command_list::CloseChunk(list);
  if (models::MaterialCount(model, shape, 0) == 0) {
    draw.queued = false;
    draw.r3 = 0;
    return draw;
  }
  command_list::StoreU16(entry + 2, 3);
  command_list::Store(entry + 4, *constants);
  command_list::StoreU16(entry + 18, 4);
  command_list::Store(
      entry + 16 + 4,
      RecordShapeDepthCheckedAt(ShapeAt(model, shape), 0, 0, 0, depth_joined,
                                joined && draws::course_draws::Enabled() ? &joined->joined
                                                                         : nullptr));
  draw.r3 = calls.submit(calls.user, entry, G::scenery_depth_key(), -RecordedDepth(*constants),
                         frame, 0x82147FB0);
  draw.queued = true;
  return draw;
}

// --- Model::RecordShape and Model::DrawShape (models.md, scenery-lists.md) ---

namespace {


// ModelRecordShape's slots, or nullopt where it declines (see the header).
std::optional<uint32_t> ModelRecordShapeSlots(uint32_t model, uint32_t shape,
                                              int32_t group, uint32_t set_shaders,
                                              uint32_t c76, uint32_t range) {
  const uint32_t at = ShapeAt(model, shape);
  const int32_t count = CountAt(at, group);
  if (count == 0) {
    return 0;
  }
  if (!models::VertexDeclaration(guest::LoadU32(Shape(at).stream0_address() + 4),
                                 int32_t(guest::LoadU32(Shape(at).stream1_address() + 4)),
                                 guest::LoadU32(Shape(at).stream2_address() + 4))) {
    return std::nullopt;
  }
  const uint32_t type = guest::LoadU32(Shape(at).stream1_address() + 4);
  const bool short_streams = type == 9 || type == 10 || guest::LoadU32(Shape(at).stream2_address() + 4) == 6;
  // The header, the declaration, the streams, the samplers' state 28 and
  // the end.
  uint32_t slots = 2 + (short_streams ? 3 : 4) + 5 + 1;
  if (Shape(at).skinned() == 1 &&
      Shape(at).skin().object() != 0) {
    slots += 2;
  }
  const uint32_t provider = ModelView(model).texture_provider().address;
  uint32_t material = FirstAt(at, group);
  for (int32_t i = 0; i < count; i++, material += 512) {
    const int32_t textures = int32_t(Record(material).texture_count());
    if (textures > 4 || int32_t(Record(material).material_animation()) != -1) {
      return std::nullopt;
    }
    slots += (set_shaders != 0 ? 4 : 0) + 6 + 6 + 2 + (group == 0 ? 3 : 0) + 2 + 4;
    if (provider != 0 && textures != 0) {
      slots += 2 + 3 * uint32_t(std::max(textures, 0));
    } else {
      slots += 5;
    }
    const uint32_t flags = Record(material).flags();
    const bool ids = int32_t(Record(material).environment_arg_1()) != -1 &&
                     int32_t(Record(material).environment_arg_0()) != -1;
    slots += ((flags & 2) != 0 && ids ? 2 : 0) + ((flags & 4) != 0 && ids ? 2 : 0);
    slots += (range != 0 ? 4 : 0) + (c76 != 0 ? 4 : 0);
  }
  return slots;
}

// The arguments the original saves in its caller's frame (its +332 to +364).
void SaveRecordShapeArguments(uint32_t frame, uint32_t shape, int32_t group,
                              uint32_t set_shaders, uint32_t c76, uint32_t range) {
  guest::StoreU32(frame + 348, set_shaders);
  guest::StoreU32(frame + 356, c76);
  guest::StoreU32(frame + 364, range);
  guest::StoreU32(frame + 332, shape);
  guest::StoreU32(frame + 340, uint32_t(group));
}

uint32_t ModelRecordShapeChecked(const DrawCalls& calls, uint32_t frame,
                                 uint32_t model, uint32_t shape, int32_t group,
                                 uint32_t set_shaders, uint32_t c76, uint32_t range) {
  SaveRecordShapeArguments(frame, shape, group, set_shaders, c76, range);
  const uint32_t list = G::record_list();
  // The provider's slots from this frame (no cursor here: nothing to store
  // back before a guest call).
  ProviderSlots slots(calls, frame, [] {});
  const uint32_t at = ShapeAt(model, shape);
  // Merged objects: the shape's copy (batches.h, ShapeCopy) when it has one
  // (its own buffers aren't the GPU's).
  const scenery_batches::ShapeCopy* copy = nullptr;
  const std::shared_ptr<const scenery_batches::Plan> copy_plan =
      Shape(at).skinned() == 1 ? nullptr : scenery_batches::CopyOf(at, &copy);
  uint32_t stream = Shape(at).vertex_buffer1_address();
  uint32_t second = Shape(at).vertex_buffer2_address();
  if (Shape(at).skinned() == 1) {
    stream = Shape(at).skinned_stream1();
    second = Shape(at).skinned_stream2();
  }
  command_list::OpenChunk(list);
  uint32_t header = Take(list);
  guest::StoreU32(frame + 92, header);
  Slot(header, 10, 1, 0);
  const uint32_t declaration = Take(list);
  command_list::Store(declaration,
                      *models::VertexDeclaration(guest::LoadU32(Shape(at).stream0_address() + 4),
                                                 int32_t(guest::LoadU32(Shape(at).stream1_address() + 4)),
                                                 guest::LoadU32(Shape(at).stream2_address() + 4)));
  const uint32_t type = guest::LoadU32(Shape(at).stream1_address() + 4);
  const bool short_streams = type == 9 || type == 10 || guest::LoadU32(Shape(at).stream2_address() + 4) == 6;
  uint32_t slot;
  Slot(Take(list), 11, short_streams ? 2 : 3, 0);
  if (copy && copy->streams != (short_streams ? 2u : 3u)) {
    static int logged = 0;
    if (logged++ < 5) {
      ITC_LOG_ERROR("scenery_batches: shape {:08X}'s copy has {} streams, its draw {}", at,
                    copy->streams, short_streams ? 2 : 3);
    }
    copy = nullptr;
  }
  if (copy) {
    for (uint32_t k = 0; k < copy->streams; k++) {
      slot = Take(list);
      Slot(slot, k, copy->stream[k], 0);
      command_list::Store(slot + 12, copy->stride[k]);
    }
  } else {
    slot = Take(list);
    Slot(slot, 0, Shape(at).vertex_buffer0_address(), 0);
    command_list::Store(slot + 12, guest::LoadU32(Shape(at).stream0_address() + 8));
    slot = Take(list);
    Slot(slot, 1, stream, 0);
    command_list::Store(slot + 12, guest::LoadU32(Shape(at).stream1_address() + 8));
    if (!short_streams) {
      slot = Take(list);
      Slot(slot, 2, second, 0);
      command_list::Store(slot + 12, guest::LoadU32(Shape(at).stream2_address() + 8));
    }
  }
  if (Shape(at).skinned() == 1) {
    const uint32_t indices = Shape(at).skin().address;
    if (schema::SkinBlock(indices).object() != 0) {
      Slot(Take(list), 22, 1, 0);
      slot = Take(list);
      command_list::Store(slot + 8, 1);  // ChunkCommand's arg1
      command_list::Store(slot + 4, schema::SkinBlock(indices).object());  // arg0
    }
  }
  Slot(Take(list), 2, 4, 0);
  for (uint32_t k = 0; k < 4; k++) {
    Slot(Take(list), k, 28, guest::LoadU32(Shape(at).sampler_state_28_address()));
  }
  uint32_t material = FirstAt(at, group);
  const int32_t count = CountAt(at, group);
  const double one = Lfs(G::one_address());
  const double zero = Lfs(G::zero_address());
  if (count > 0) {
    guest::StoreU32(frame + 88, G::pixel_c76_after_address());
    guest::StoreU32(frame + 84, G::range_after_address());
    for (int32_t i = 0; i < count; i++, material += 512) {
      StoreFloats4(frame + 96, float(one), float(one), float(one), float(one));
      guest::StoreU32(frame + 80, Record(material).blend_mode());
      // The shaders: the model's own pair, or the shared one.
      if (set_shaders != 0) {
        const uint32_t pair = Record(material).shared_pair();
        Slot(Take(list), 8, 1, 0);
        if (pair == 0) {
          command_list::Store(Take(list),
                              schema::ModelShaderPair((Record(material).shader_pair() << 4) +
                                                       ModelView(model).shader_pairs().address).vertex_shader());
          Slot(Take(list), 9, 1, 0);
          command_list::Store(Take(list),
                              schema::ModelShaderPair((Record(material).shader_pair() << 4) +
                                                       ModelView(model).shader_pairs().address).pixel_shader());
        } else {
          slot = Take(list);
          command_list::Store(slot,
                              models::SharedVertexShader(Record(material).shared_pair()));
          Slot(Take(list), 9, 1, 0);
          slot = Take(list);
          command_list::Store(slot,
                              models::SharedPixelShader(Record(material).shared_pair()));
        }
      }
      // Vertex c9-c13: the textures' colors, then the material's +0.
      Slot(Take(list), 7, 5, 0x00010905);
      const uint32_t vertex = Take(list, 5);
      for (int32_t j = 0; j < int32_t(Record(material).texture_count()); j++) {
        const uint32_t out = vertex + 16 * uint32_t(j);
        const int32_t index = int32_t(guest::LoadU32(Record(material).color_index_address() + 4 * uint32_t(j)));
        double third;
        if (index != -1) {
          const uint32_t color = (uint32_t(index) << 4);
          CopyFloatToList(out + 0, color + ModelView(model).float4_values());
          CopyFloatToList(out + 4, color + ModelView(model).float4_values() + 4);
          third = Lfs(color + ModelView(model).float4_values() + 8);
        } else {
          StoreFloats4ToList(out, float(zero), float(zero), float(zero), float(one));
          third = Lfs(Record(material).texture_float_address() + 4 * uint32_t(j));
        }
        guest::StoreFloat(frame + 96 + 4 * uint32_t(j), float(third));
      }
      command_list::CopyFromGuest(vertex + 64, Record(material).color_r_address(), 4);
      // (The material animation, +396 not -1, was declined by the count.)
      // The model's per-draw hook (slot 1).
      {
        const uint32_t args[5] = {model, shape, uint32_t(i), vertex + 64, frame + 80};
        const uint32_t hook = ModelView(model).vtable().draw_hook();
        // The empty function runs no game code: the provider's copy kept.
        if (hook != kEmptyFunction) {
          slots.Forget();
          SwapHookWords(vertex + 64);
        }
        calls.call(calls.user, hook, args, 5, frame, 0x82595A9C);
        if (hook != kEmptyFunction) {
          SwapHookWords(vertex + 64);
        }
      }
      // Pixel c63-c67: the material's +64, +80 (its w as a float), +16 (w
      // the float at +88), +32, then the colors' third floats.
      Slot(Take(list), 7, 5, 0x01013F05);
      const uint32_t pixel = Take(list, 5);
      uint32_t colors[4];
      guest::LoadWords(frame + 96, 4, colors);
      command_list::CopyFromGuest(pixel + 0, Record(material).pixel_c63_xy_address(), 4);
      command_list::CopyFromGuest(pixel + 16, Record(material).pixel_c64_x_address(), 4);
      CopyFloatToList(pixel + 28, material + 92);
      command_list::CopyFromGuest(pixel + 32, Record(material).pixel_c65_r_address(), 4);
      CopyFloatToList(pixel + 44, Record(material).pixel_c64_z_address());
      command_list::CopyFromGuest(pixel + 48, Record(material).pixel_c66_r_address(), 4);
      command_list::StoreWords(pixel + 64, colors, 4);
      // The blend (render state 3) and, for group 0, 96 and 100.
      Slot(Take(list), 3, 1, 0);
      slot = Take(list);
      SlotHead(slot, 0,
               guest::LoadU32((guest::LoadU32(frame + 80) << 2) + G::model_blend_states_address()));
      if (group == 0) {
        const bool flagged = Record(material).render_state_96() != 0;
        Slot(Take(list), 1, 2, 0);
        slot = Take(list);
        SlotHead(slot, 96, flagged ? 1 : 0);
        slot = Take(list);
        SlotHead(slot, 100, flagged ? 64 : Record(material).render_state_100());
      }
      Slot(Take(list), 1, 1, 0);
      slot = Take(list);
      SlotHead(slot, 56, Record(material).cull_mode());
      // The textures (the provider's slot 5) and their sampler states 0 and
      // 4.
      if (ModelView(model).texture_provider().address != 0 && Record(material).texture_count() != 0) {
        slot = Take(list);
        Slot(slot, 4, Record(material).texture_count(), 0);
        for (int32_t k = 0; k < int32_t(Record(material).texture_count()); k++) {
          const uint32_t from = ModelView(model).texture_provider().address;
          const uint32_t args[3] = {from, guest::LoadU32(Record(material).xpr_index_address() + 4 * uint32_t(k)),
                                    guest::LoadU32(Record(material).texture_index_address() + 4 * uint32_t(k))};
          const uint32_t texture = slots.XprTexture(args, 0x82595CBC, [from] {
            return schema::TextureProvider(from).vtable().xpr_texture_5();
          });
          slot = Take(list);
          SlotHead(slot, uint32_t(k), texture);
        }
        slot = Take(list);
        Slot(slot, 2, Record(material).texture_count() << 1, 0);
        for (int32_t k = 0; k < int32_t(Record(material).texture_count()); k++) {
          const uint32_t sampler = uint32_t(k);
          slot = Take(list);
          Slot(slot, sampler, 0, guest::LoadU32(Record(material).sampler_state_0_address() + 4 * sampler));
          slot = Take(list);
          Slot(slot, sampler, 4, guest::LoadU32(Record(material).sampler_state_4_address() + 4 * sampler));
        }
      } else {
        Slot(Take(list), 4, 4, 0);
        for (uint32_t k = 0; k < 4; k++) {
          slot = Take(list);
          SlotHead(slot, k, 0);
        }
      }
      // The environment textures (the provider's slots 6 and 5, by +104's
      // bits 0x2 and 0x4), when neither id (+124, +120) is -1.
      for (const auto& [bit, function_slot, lr] :
           {std::tuple<uint32_t, uint32_t, uint32_t>{2, 24, 0x82595E18},
            std::tuple<uint32_t, uint32_t, uint32_t>{4, 20, 0x82595E88}}) {
        if ((Record(material).flags() & bit) == 0) {
          continue;
        }
        const uint32_t first = Record(material).environment_arg_1();
        if (int32_t(first) == -1) {
          continue;
        }
        const uint32_t second_id = Record(material).environment_arg_0();
        if (int32_t(second_id) == -1) {
          continue;
        }
        const uint32_t from = ModelView(model).texture_provider().address;
        const uint32_t args[3] = {from, first, second_id};
        const uint32_t texture = slots.XprTexture(args, lr, [from, function_slot] {
          return function_slot == 24 ? schema::TextureProvider(from).vtable().xpr_texture_6()
                                     : schema::TextureProvider(from).vtable().xpr_texture_5();
        });
        Slot(Take(list), 4, 1, 0);
        slot = Take(list);
        SlotHead(slot, 6, texture);
      }
      // Vertex c86 from the range (through the frame's +112) and pixel c76.
      if (range != 0) {
        Slot(Take(list), 7, 1, 0x00015601);
        slot = Take(list);
        const double near = Lfs(range);
        const double far = Lfs(range + 4);
        guest::StoreFloat(frame + 112, float(near));
        const double span = double(float(far - near));
        guest::StoreFloat(frame + 124, float(zero));
        guest::StoreFloat(frame + 116, float(far));
        guest::StoreFloat(frame + 120, float(double(float(one / span))));
        command_list::CopyFromGuest(slot, frame + 112, 4);
      }
      if (c76 != 0) {
        Slot(Take(list), 7, 1, 0x01014C01);
        command_list::CopyFromGuest(Take(list), c76, 4);
      }
      // The draw (merged objects: its triangles in the shape's copy; one
      // with none keeps its own, drawing nothing).
      const scenery_batches::MaterialCopy* mc = copy ? copy->Of(material) : nullptr;
      if (mc && mc->primitives) {
        Slot(Take(list), 12, 1, 0);
        command_list::Store(Take(list), mc->index_buffer);
        Slot(Take(list), 18, 1, 0);
        slot = Take(list);
        Slot(slot, 4, 0, mc->primitives);
      } else {
        Slot(Take(list), 12, 1, 0);
        command_list::Store(Take(list), Record(material).index_buffer_address());
        Slot(Take(list), 18, 1, 0);
        slot = Take(list);
        Slot(slot, Record(material).primitive_type(), 0, Record(material).draw_count());
      }
      // The constants put back (the addresses from the frame's +84 and +88).
      if (range != 0) {
        Slot(Take(list), 7, 1, 0x00015601);
        command_list::CopyFromGuest(Take(list), guest::LoadU32(frame + 84), 4);
      }
      if (c76 != 0) {
        Slot(Take(list), 7, 1, 0x01014C01);
        command_list::CopyFromGuest(Take(list), guest::LoadU32(frame + 88), 4);
      }
    }
    header = guest::LoadU32(frame + 92);
  }
  EndRecord(list);
  return header;
}

}  // namespace

std::optional<uint32_t> ModelRecordShape(const DrawCalls& calls, uint32_t frame,
                                         uint32_t model, uint32_t shape, int32_t group,
                                         uint32_t set_shaders, uint32_t c76, uint32_t range) {
  ITC_NATIVE_RUNNING("sub_82595550 Model::RecordShape");
  const auto slots = ModelRecordShapeSlots(model, shape, group, set_shaders, c76, range);
  if (!slots) {
    return std::nullopt;
  }
  if (*slots == 0) {
    SaveRecordShapeArguments(frame, shape, group, set_shaders, c76, range);
    return 0;
  }
  if (!CanRecord(G::record_list(), *slots)) {
    return std::nullopt;
  }
  return ModelRecordShapeChecked(calls, frame, model, shape, group, set_shaders, c76,
                                 range);
}

namespace {

// Model::DrawShape's shape as our draws (docs/shader-rework.md, step 5): each
// material of `group` a draw alone from the shape's copy (batches.h,
// ShapeCopy), what ModelRecordShapeChecked records for it gathered (its
// shaders' kind, c13 and its hook, pixel c63-c67, the blend from the models'
// table, the alpha test and cull, the provider's textures and sampler
// states, the environment textures, c76), no command written. False when a
// material can't be drawn so (no copy, a model's own pair that isn't one of
// our kinds, no mesh): the shape is then recorded as before.
bool GatherModelShapeDraws(const DrawCalls& calls, uint32_t frame, uint32_t model,
                           uint32_t shape, int32_t group, uint32_t c76, const LooseView& view,
                           std::vector<draws::Draw>& out) {
  const uint32_t at = ShapeAt(model, shape);
  const int32_t count = CountAt(at, group);
  if (count <= 0) {
    return true;
  }
  const scenery_batches::ShapeCopy* copy = nullptr;
  const std::shared_ptr<const scenery_batches::Plan> copy_plan =
      Shape(at).skinned() == 1 ? nullptr : scenery_batches::CopyOf(at, &copy);
  if (!copy && Shape(at).skinned() != 1) {
    copy = scenery_batches::OwnCopyOf(model, shape);  // a model not the course's
  }
  if (!copy) {
    g_gather.no_copy++;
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
    const std::optional<draws::Draw> d = draws::course_draws::Make(ours, &why);
    if (!d) {
      g_gather.refused[uint32_t(why) % 5]++;
      return false;
    }
    out.push_back(*d);
  }
  return true;
}

}  // namespace

std::optional<SceneryDraw> ModelDrawShape(const DrawCalls& calls, uint32_t frame,
                                          uint32_t model, uint32_t view_projection,
                                          uint32_t world, uint32_t shape, uint32_t depth_too,
                                          uint32_t c76, uint32_t range, uint32_t caller_r24) {
  ITC_NATIVE_RUNNING("sub_82596B18 Model::DrawShape");
  const uint32_t list = G::record_list();
  // Every slot it would take, checked before anything is done.
  {
    const auto group0 = ModelRecordShapeSlots(model, shape, 0, 1, c76, range);
    const auto group1 = ModelRecordShapeSlots(model, shape, 1, 1, c76, range);
    if (!group0 || !group1) {
      return std::nullopt;
    }
    uint32_t slots = 6 + 11 + 65 + *group0 + *group1;
    if (int32_t(depth_too) != 0) {
      slots += 2 + RecordShapeDepthSlots(model, shape, 0, 0, 0);
    }
    if (!CanRecord(list, slots)) {
      return std::nullopt;
    }
  }
  SceneryDraw draw;
  if (ModelView(model).header().address == 0) {
    draw.r3 = model;
    return draw;
  }
  if ((IsShapeVisible(model, view_projection, world, shape, frame - 96) & 0xFF) == 0) {
    draw.r3 = 0;
    return draw;
  }
  // Our draws (docs/shader-rework.md, step 5: the course set's model and the
  // other models drawn so), as SceneryDrawShape's: a marker entry a group
  // where its entry would go, nothing else recorded (no depth pre-pass: our
  // color draws write the depth).
  if (draws::course_draws::Enabled()) {
    const uint32_t record_frame = frame - kModelRecordShapeFrame;
    guest::StoreU32(record_frame, frame);  // its back chain, as stwu
    const LooseView view = LooseViewOf(view_projection, world, range);
    std::vector<draws::Draw> ours[2];
    bool all = true;
    for (int32_t g = 0; g < 2 && all; g++) {
      all = models::MaterialCount(model, shape, g) == 0 ||
            GatherModelShapeDraws(calls, record_frame, model, shape, g, c76, view, ours[g]);
    }
    if (all) {
      vector_library::Mat4 copy, product;
      matrix_math::Copy(copy, MatrixAt(world));
      matrix_math::Multiply(product, copy, MatrixAt(view_projection));
      float depth_bits[16];
      static_assert(sizeof(product) == sizeof(depth_bits));
      std::memcpy(depth_bits, &product, sizeof(depth_bits));
      const double depth = double(depth_bits[14]);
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
        if (models::MaterialCount(model, shape, g.group) == 0 || ours[g.group].empty()) {
          continue;
        }
        const uint32_t our_list = draws::course_draws::RecordList(ours[g.group]);
        const std::optional<uint32_t> entry = SceneListEntry(our_list);
        if (!entry) {
          ITC_LOG_ERROR("Model::DrawShape: no room for our list's marker");
          continue;
        }
        draw.r3 = calls.submit(calls.user, *entry, guest::LoadU32(g.key),
                               g.negate ? -depth : depth, frame, g.lr);
        draw.queued = true;
      }
      return draw;
    }
  }
  command_list::OpenChunk(list);
  const uint32_t entry0 = Take(list, 3);
  const uint32_t entry1 = Take(list, 3);
  command_list::CloseChunk(list);
  // The recorder's wrapper's context: the return address and r24-r31 there
  // (the caller's r24, the world matrix, the shape, the view-projection,
  // 0x82970000, the second and first entries, the model).
  interpolation::BlendState_BeforeRecordObject(view_projection, world);
  interpolation::BlendState_SetRecordContext({0x82596BA0, caller_r24, world, shape,
                                              view_projection, 0x82970000u, entry1, entry0,
                                              model});
  const auto constants = RecordObject(view_projection, world);
  interpolation::BlendState_SetRecordContext({});
  interpolation::BlendState_AfterRecordObject();
  const auto lights = RecordSceneLights();
  if (!constants || !lights) {
    ITC_LOG_ERROR("Model::DrawShape: a recorder declined after its checks");
    std::abort();
  }
  // r3 as the original leaves it: the lights' header until a queue call.
  draw.r3 = *lights;
  const uint32_t record_frame = frame - kModelRecordShapeFrame;
  guest::StoreU32(record_frame, frame);  // its back chain, as stwu
  struct Group {
    int32_t group;
    uint32_t entry;
    uint32_t key;
    bool negate;
    uint32_t lr;
  };
  const Group groups[2] = {{0, entry0, G::group0_key_address(), true, 0x82596C38},
                           {1, entry1, G::group1_key_address(), false, 0x82596CA8}};
  for (const Group& g : groups) {
    if (models::MaterialCount(model, shape, g.group) == 0) {
      continue;
    }
    StoreHeadsBefore(g.entry, *constants, *lights);
    command_list::Store(g.entry + 32 + 4,
                        ModelRecordShapeChecked(calls, record_frame, model, shape, g.group, 1,
                                                c76, range));
    const double depth = RecordedDepth(*constants);
    draw.r3 = calls.submit(calls.user, g.entry, guest::LoadU32(g.key),
                           g.negate ? -depth : depth, frame, g.lr);
    draw.queued = true;
  }
  if (int32_t(depth_too) == 0) {
    return draw;
  }
  command_list::OpenChunk(list);
  const uint32_t entry = Take(list, 2);
  command_list::CloseChunk(list);
  draw.queued = false;
  draw.r3 = list;  // as the chunk's close leaves it
  if (models::MaterialCount(model, shape, 0) == 0) {
    return draw;
  }
  command_list::StoreU16(entry + 2, 3);
  command_list::Store(entry + 4, *constants);
  command_list::StoreU16(entry + 18, 4);
  command_list::Store(entry + 16 + 4, RecordShapeDepthChecked(model, shape, 0, 0, 0));
  draw.r3 = calls.submit(calls.user, entry, G::scenery_depth_key(), -RecordedDepth(*constants),
                         frame, 0x82596D3C);
  draw.queued = true;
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
TextureSource SourceOf(ModelWords& part, const PlainRecord& rec) {
  const uint32_t pair = rec.shared_pair();
  const int32_t textures = int32_t(rec.texture_count());
  if ((part.texture_provider() == 0 || textures == 0) && pair == 0) {
    return TextureSource::kUntextured;
  }
  const bool replaced = part.replacement_texture() != 0 &&
                        rec.texture_index() == part.replaced_texture_index();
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
  switch (int32_t(rec.category())) {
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

// ModelRecordMaterials' slots, or nullopt where it declines (see the header).
std::optional<uint32_t> ModelRecordMaterialsSlots(ModelWords& words, uint32_t shape,
                                                  int32_t group, uint32_t set_shaders,
                                                  const MaterialPick* picks = nullptr) {
  const PlainShape sh(ShapeIn(words.shapes(), shape));
  const int32_t count = CountIn(sh, group);
  if (count == 0) {
    return 0;
  }
  if (!models::VertexDeclaration(sh.stream0_type(), int32_t(sh.stream1_type()),
                                 sh.stream2_type())) {
    return std::nullopt;
  }
  const uint32_t type = sh.stream1_type();
  const bool short_streams = type == 9 || type == 10 || sh.stream2_type() == 6;
  // The header, the declaration, the streams and the end.
  uint32_t slots = 2 + (short_streams ? 3 : 4) + 1;
  if (sh.skinned() == 1 && schema::SkinBlock(sh.skin()).object() != 0) {
    slots += 2;
  }
  uint32_t material = FirstIn(sh, group);
  for (int32_t i = 0; i < count; i++, material += 512) {
    const PlainRecord rec(material);
    const int32_t textures = int32_t(rec.texture_count());
    if (textures > 4) {
      return std::nullopt;
    }
    if (picks && picks[i].skip) {
      continue;  // (a marker takes fewer slots than the draw counted)
    }
    const uint32_t each = uint32_t(std::max(textures, 0));
    // The shaders, render state 3, vertex c9-c13, pixel c63-c67, 96 for
    // group 0, 48/100/56 and the draw.
    slots += (set_shaders != 0 ? 4 : 0) + 2 + 6 + 6 + (group == 0 ? 2 : 0) + 4 + 4;
    switch (SourceOf(words, rec)) {
      case TextureSource::kNone:
        break;
      case TextureSource::kTwo1002:
        slots += 8;
        break;
      case TextureSource::kReplaced1003:
      case TextureSource::kFill456:
      case TextureSource::kFill460:
      case TextureSource::kProvider:
        slots += 2 + 3 * each;
        break;
      default:  // untextured, or one texture with its two sampler states
        slots += 5;
        break;
    }
    if (SetsSampler6(rec)) {
      slots += 6;
    }
  }
  return slots;
}

// The two sampler states (0 and 4) of `count` textures.
void TextureSamplerStates(ListCursor& s, const PlainRecord& rec, int32_t count) {
  s.Command(2, uint32_t(count) << 1, 0);
  for (int32_t k = 0; k < count; k++) {
    const uint32_t sampler = uint32_t(k);
    s.Command(sampler, 0, rec.At(rec.sampler_state_0_address() + 4 * sampler));
    s.Command(sampler, 4, rec.At(rec.sampler_state_4_address() + 4 * sampler));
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

template <typename Slots>
void RecordMaterialTextures(const DrawCalls& calls, uint32_t frame, Slots& slots,
                            ListCursor& s, ModelWords& words, const PlainRecord& rec,
                            uint32_t* captured = nullptr) {
  const TextureSource source = SourceOf(words, rec);
  // (Each texture set kept in `captured` too, stages 0-2.)
  struct Capturing {
    ListCursor& s;
    uint32_t* captured;
    void Head(uint32_t k, uint32_t texture) {
      if (captured && k < 3) {
        captured[k] = texture;
      }
      s.Head(k, texture);
    }
  } heads{s, captured};
  // One texture as sampler 0 (the header, the texture slot's +0 then +4),
  // then its two states.
  auto single = [&](auto texture_of, bool texture_first) {
    uint32_t texture = 0;
    if (texture_first) {
      texture = texture_of();
    }
    s.Command(4, 1, 0);
    if (!texture_first) {
      texture = texture_of();
    }
    heads.Head(0, texture);
    TextureSamplerStates(s, rec, 1);
  };
  // Every texture from `texture_of(k)` (called before its slot), then the
  // states.
  auto each = [&](auto texture_of) {
    s.Command(4, rec.texture_count(), 0);
    for (int32_t k = 0; k < int32_t(rec.texture_count()); k++) {
      const uint32_t texture = texture_of(uint32_t(k));
      heads.Head(uint32_t(k), texture);
    }
    TextureSamplerStates(s, rec, int32_t(rec.texture_count()));
  };
  uint32_t provider_lr = 0x820CF71C;
  switch (int32_t(rec.category())) {
    case 0:
      provider_lr = 0x820CFCA4;
      break;
    case 3:
      provider_lr = 0x820CF9AC;
      break;
    case 5:
      provider_lr = 0x820CF860;
      break;
    default:
      break;
  }
  switch (source) {
    case TextureSource::kUntextured:
      s.Command(4, 4, 0);
      for (uint32_t k = 0; k < 4; k++) {
        s.Head(k, 0);
      }
      break;
    case TextureSource::kNone:
      break;
    case TextureSource::kModel444:
      single([&] { return words.vinyl_sheet(); }, false);
      break;
    case TextureSource::kModel452:
      single([&] { return words.category3_texture(); }, false);
      break;
    case TextureSource::kProvider1001:
      single([&] { return ProviderTexture(slots, words, rec, 0, 0x820D0250); },
             true);
      break;
    case TextureSource::kProvider1003:
      single([&] { return ProviderTexture(slots, words, rec, 0, 0x820D0144); },
             false);
      break;
    case TextureSource::kRenderTarget:
      single(
          [&] {
            const uint32_t args[1] = {0};
            slots.Flush();  // the cursor stored back, the provider's copy forgotten
            return calls.call(calls.user, kRenderTarget, args, 1, frame, 0x820CF814);
          },
          false);
      break;
    case TextureSource::kTwo1002: {
      const uint32_t texture =
          ProviderTexture(slots, words, rec, 0, 0x820D017C);
      s.Command(4, 2, 0);
      heads.Head(0, texture);
      heads.Head(1, words.vinyl_sheet());
      // Two textures' states, whatever the count.
      s.Command(2, 4, 0);
      for (uint32_t k = 0; k < 2; k++) {
        s.Command(k, 0, rec.At(rec.sampler_state_0_address() + 4 * k));
        s.Command(k, 4, rec.At(rec.sampler_state_4_address() + 4 * k));
      }
      break;
    }
    case TextureSource::kReplaced1003:
      each([&](uint32_t k) {
        if (rec.At(rec.texture_index_address() + 4 * k) == words.replaced_texture_index()) {
          return words.replacement_texture();
        }
        return ProviderTexture(slots, words, rec, k, 0x820D0058);
      });
      break;
    case TextureSource::kFill456:
      each([&](uint32_t) { return words.override_texture(); });
      break;
    case TextureSource::kFill460:
      each([&](uint32_t) { return words.replacement_texture(); });
      break;
    case TextureSource::kProvider:
      each([&](uint32_t k) {
        return ProviderTexture(slots, words, rec, k, provider_lr);
      });
      break;
  }
}

// The slots through one ListCursor, stored back before each guest call (the
// provider's slots, CameraPasses::RenderTarget); the shape's and records'
// words through their bytes.
uint32_t ModelRecordMaterialsChecked(const DrawCalls& calls, uint32_t frame,
                                     ModelWords& words, uint32_t shape, int32_t group,
                                     uint32_t set_shaders, const MaterialPick* picks = nullptr) {
  const uint32_t list = G::record_list();
  const PlainShape sh(ShapeIn(words.shapes(), shape));
  uint32_t stream = sh.vertex_buffer1_address();
  uint32_t second = sh.vertex_buffer2_address();
  if (sh.skinned() == 1) {
    stream = sh.skinned_stream1();
    second = sh.skinned_stream2();
  }
  command_list::OpenChunk(list);
  // The frame's +80 to +111 (the original's temporaries) through its bytes.
  const FrameWords fw(frame, 112);
  ListCursor s(list, true);
  // The provider's slots from this frame, the cursor stored back before each
  // guest call.
  ProviderSlots slots(calls, frame, [&s] { s.Flush(); });
  const uint32_t header = s.Take();
  fw.Store(84, header);
  s.Put3(header, 10, 1, 0);
  const uint32_t declaration = s.Take();
  s.Word(declaration, *models::VertexDeclaration(sh.stream0_type(), int32_t(sh.stream1_type()),
                                                 sh.stream2_type()));
  const uint32_t type = sh.stream1_type();
  const bool short_streams = type == 9 || type == 10 || sh.stream2_type() == 6;
  uint32_t slot;
  s.Command(11, short_streams ? 2 : 3, 0);
  slot = s.Command(0, sh.vertex_buffer0_address(), 0);
  s.Word(slot + 12, sh.stream0_stride());
  slot = s.Command(1, stream, 0);
  s.Word(slot + 12, sh.stream1_stride());
  if (!short_streams) {
    slot = s.Command(2, second, 0);
    s.Word(slot + 12, sh.stream2_stride());
  }
  if (sh.skinned() == 1) {
    const uint32_t indices = sh.skin();
    if (schema::SkinBlock(indices).object() != 0) {
      s.Command(22, 1, 0);
      slot = s.Take();
      s.Word(slot + 8, 1);
      s.Word(slot + 4, schema::SkinBlock(indices).object());
    }
  }
  uint32_t material = FirstIn(sh, group);
  const int32_t count = CountIn(sh, group);
  if (count > 0) {
    const double zero = Lfs(G::zero_address());
    const double one = Lfs(G::one_address());
    const uint32_t zero_bits = std::bit_cast<uint32_t>(float(zero));
    const uint32_t one_bits = std::bit_cast<uint32_t>(float(one));
    fw.Store(80, G::car_blend_states_address());
    for (int32_t i = 0; i < count; i++, material += 512) {
      if (picks && picks[i].skip) {
        continue;  // recorded in another chunk (car_draw's PartBatch)
      }
      const PlainRecord rec(material);
      {
        const uint32_t w[4] = {one_bits, one_bits, one_bits, one_bits};
        fw.StoreRun(96, 4, w);
      }
      const uint32_t pair = rec.shared_pair();
      // The shaders: the model's own pair, or a shared one (1005 for every
      // material when the model's +440 is set, 1000's for 1004).
      if (set_shaders != 0) {
        s.Command(8, 1, 0);
        if (pair == 0 && words.force_pair_1005() == 0) {
          slot = s.Take();
          s.Word(slot, schema::ModelShaderPair((rec.shader_pair() << 4) +
                                               words.shader_pairs()).vertex_shader());
          s.Command(9, 1, 0);
          slot = s.Take();
          s.Word(slot, schema::ModelShaderPair((rec.shader_pair() << 4) +
                                               words.shader_pairs()).pixel_shader());
        } else {
          const uint32_t shared = words.force_pair_1005() != 0 ? 1005
                                  : pair == 1004                         ? 1000
                                                                         : pair;
          slot = s.Take();
          s.Word(slot, models::SharedVertexShader(shared));
          s.Command(9, 1, 0);
          slot = s.Take();
          s.Word(slot, models::SharedPixelShader(shared));
        }
      }
      // The blend (render state 3, the table at the frame's +80).
      s.Command(3, 1, 0);
      slot = s.Take();
      s.Put2(slot, 0, guest::LoadU32((rec.blend_mode() << 2) + fw.Load(80)));
      // Vertex c9-c13: four colors (0, 0, 0, 1) and the textures' third
      // floats (+240) at the frame's +96, each texture's color from the
      // model's table (+320) where its index (+208) isn't -1; then the
      // material's +0.
      s.Command(7, 5, 0x00010905);
      const uint32_t vertex = s.Take(5);
      const int32_t textures = int32_t(rec.texture_count());
      if (textures <= 4) [[likely]] {
        // The 20 words and the frame's four floats put together here and
        // each stored once, as the steps below leave them (nothing between
        // reads the slots or the frame's +96, and the reads are of the
        // record and the model's table: no call): TextureColor's (0, 0, 0,
        // 1) is what the four colors start as, its two words over a color
        // the table's; each float is CopiedFloat of the +240 one, or of
        // the table's third (float(double(float)), as its StoreFloat).
        uint32_t w[20];
        for (uint32_t j = 0; j < 4; j++) {
          w[4 * j + 0] = zero_bits;
          w[4 * j + 1] = zero_bits;
          w[4 * j + 2] = zero_bits;
          w[4 * j + 3] = one_bits;
        }
        uint32_t f[4];
        rec.Words(240, 4, f);
        for (uint32_t j = 0; j < 4; j++) {
          f[j] = CopiedFloat(f[j]);
        }
        for (int32_t j = 0; j < textures; j++) {
          const uint32_t float4_values = words.float4_values();
          const int32_t index = int32_t(rec.At(rec.color_index_address() + 4 * uint32_t(j)));
          double third;
          if (index != -1) {
            uint32_t c[3];
            LoadDataWords((uint32_t(index) << 4) + float4_values, 3, c);
            w[4 * j + 0] = CopiedFloat(c[0]);
            w[4 * j + 1] = CopiedFloat(c[1]);
            third = double(AsFloat(c[2]));
          } else {
            third = double(AsFloat(rec.At(rec.texture_float_address() + 4 * uint32_t(j))));
          }
          f[j] = std::bit_cast<uint32_t>(float(third));
        }
        rec.Words(0, 4, w + 16);
        s.Words(vertex, w, 20);
        // From registers (f's words each read back as stored): a 16-byte
        // load over f's 4-byte stores just made can't be forwarded.
        fw.Store4(96, f[0], f[1], f[2], f[3]);
      } else {
        // The old steps (a count above 4, which the slot count declines,
        // could only come from a guest call before changing the record).
        {
          uint32_t w[16];
          for (uint32_t j = 0; j < 4; j++) {
            w[4 * j + 0] = zero_bits;
            w[4 * j + 1] = zero_bits;
            w[4 * j + 2] = zero_bits;
            w[4 * j + 3] = one_bits;
          }
          s.Words(vertex, w, 16);
          // CopyFloats(frame + 96, +240, 4): each float loaded and stored.
          uint32_t f[4];
          rec.Words(240, 4, f);
          for (uint32_t j = 0; j < 4; j++) {
            f[j] = CopiedFloat(f[j]);
          }
          fw.StoreRun(96, 4, f);
        }
        for (int32_t j = 0; j < int32_t(rec.texture_count()); j++) {
          const double third = TextureColor(s, rec, words.float4_values(),
                                            vertex + 16 * uint32_t(j), uint32_t(j), zero, one);
          fw.StoreFloat(96 + 4 * uint32_t(j), float(third));
        }
        {
          uint32_t w[4];
          rec.Words(0, 4, w);
          s.Words(vertex + 64, w, 4);
        }
      }
      // Pixel c63-c67: the material's +64, +80, +16 (w the float at +88),
      // +32, then the frame's four floats (as words): its 20 words put
      // together as the original's copies leave them.
      s.Command(7, 5, 0x01013F05);
      const uint32_t pixel = s.Take(5);
      {
        uint32_t w[20];
        fw.LoadRun(96, 4, w + 16);
        rec.Words(64, 4, w + 0);
        rec.Words(80, 4, w + 4);
        rec.Words(16, 4, w + 8);
        w[11] = CopiedFloat(rec.At(rec.pixel_c64_z_address()));
        rec.Words(32, 4, w + 12);
        s.Words(pixel, w, 20);
      }
      // Render state 96 for group 0 (by +388).
      if (group == 0) {
        s.Command(1, 1, 0);
        s.Head(96, rec.render_state_96() != 0 ? 1 : 0);
      }
      // 48 (0 when [0x826C5104] is set), 100 and 56 (the cull mode, 2 and 6
      // swapped when [0x826C5100] is set).
      s.Command(1, 3, 0);
      s.Head(48, G::render_state_48_off() != 0 ? 0 : 1);
      s.Head(100, rec.render_state_100());
      slot = s.Take();
      uint32_t cull = rec.cull_mode();
      if (G::cull_swap() != 0 && (cull == 2 || cull == 6)) {
        cull = cull == 2 ? 6 : 2;
      }
      s.Put2(slot, 56, cull);
      RecordMaterialTextures(calls, frame, slots, s, words, rec,
                             picks ? picks[i].textures : nullptr);
      // Sampler 6 and its states 16, 20 and 36.
      if (SetsSampler6(rec)) {
        uint32_t texture = G::sampler6_texture();
        if (texture == 0) {
          const uint32_t provider = words.texture_provider();
          const uint32_t args[3] = {provider, rec.environment_arg_1(),
                                    rec.environment_arg_0()};
          texture = slots.XprTexture(args, 0x820CFE74,
                                     [&words] { return words.provider_vtable().xpr_texture_6(); });
        }
        if (picks && picks[i].environment) {
          *picks[i].environment = texture;  // our car draws' copy
        }
        s.Command(4, 1, 0);
        s.Head(6, texture);
        s.Command(2, 3, 0);
        s.Command(6, 16, 4);
        s.Command(6, 20, 4);
        s.Command(6, 36, 3);
      }
      if (picks && picks[i].marker >= 0) {
        // The marker: the renderer takes the material's state here; its
        // joined draw comes later.
        s.Command(7, 1,
                  0x01000001u | scenery_batches::kCarMaterialMarkerType << 16 |
                      uint32_t(picks[i].marker) << 8);
        slot = s.Take();
        s.Words4(slot, picks[i].end, 0, 0, 0);
        continue;
      }
      // The draw.
      s.Command(12, 1, 0);
      slot = s.Take();
      s.Word(slot, rec.index_buffer_address());
      s.Command(18, 1, 0);
      slot = s.Take();
      s.Put3(slot, rec.primitive_type(), 0, rec.draw_count());
    }
  }
  s.End();
  return fw.Load(84);
}

}  // namespace

std::optional<uint32_t> ModelRecordMaterials(const DrawCalls& calls,
                                             uint32_t frame, uint32_t model, uint32_t shape,
                                             int32_t group, uint32_t set_shaders,
                                             const MaterialPick* picks) {
  ITC_NATIVE_RUNNING("sub_820CECA0 Model::RecordMaterials");
  ModelWords words(model);
  const auto slots = ModelRecordMaterialsSlots(words, shape, group, set_shaders, picks);
  if (!slots) {
    return std::nullopt;
  }
  if (*slots != 0 && !CanRecord(G::record_list(), *slots)) {
    return std::nullopt;
  }
  // The arguments the original saves in its caller's frame.
  guest::StoreU32(frame + 316, shape);
  guest::StoreU32(frame + 324, uint32_t(group));
  guest::StoreU32(frame + 332, set_shaders);
  if (*slots == 0) {
    return 0;
  }
  return ModelRecordMaterialsChecked(calls, frame, words, shape, group, set_shaders, picks);
}

std::optional<uint32_t> ModelRecordMaterialsSlotCount(uint32_t model,
                                                      uint32_t shape, int32_t group,
                                                      uint32_t set_shaders,
                                                      const MaterialPick* picks) {
  ModelWords words(model);
  return ModelRecordMaterialsSlots(words, shape, group, set_shaders, picks);
}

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

std::optional<PartShape> PartShapeInfo(uint32_t model, uint32_t shape, int32_t group) {
  ModelWords words(model);
  const PlainShape sh(ShapeIn(words.shapes(), shape));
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

namespace {

std::optional<uint32_t> JoinedDraw(const PartShape& shape, const uint32_t buffers[3],
                                   uint32_t index_buffer, uint32_t start, uint32_t primitives,
                                   const uint32_t* classes) {
  const uint32_t list = G::record_list();
  const uint32_t slots = 2 + 1 + shape.streams + 2 + 2 + 1 + (classes ? 2 : 0);
  if (!CanRecord(list, slots)) {
    return std::nullopt;
  }
  command_list::OpenChunk(list);
  ListCursor s(list, true);
  const uint32_t header = s.Take();
  s.Put3(header, 10, 1, 0);
  const uint32_t declaration = s.Take();
  s.Word(declaration, shape.declaration);
  if (classes) {
    s.Command(7, 1, 0x01000001u | scenery_batches::kMaterialMarkerType << 16);
    s.Words4(s.Take(), classes[0], classes[1], 1, 0);
  }
  s.Command(11, shape.streams, 0);
  for (uint32_t k = 0; k < shape.streams; k++) {
    const uint32_t slot = s.Command(k, buffers[k], 0);
    s.Word(slot + 12, shape.strides[k]);
  }
  s.Command(12, 1, 0);
  uint32_t slot = s.Take();
  s.Word(slot, index_buffer);
  s.Command(18, 1, 0);
  slot = s.Take();
  s.Put3(slot, 4, start & 0xFFFF, primitives);
  s.End();
  return header;
}

}  // namespace

std::optional<uint32_t> RecordJoinedDraw(const PartShape& shape, const uint32_t buffers[3],
                                         uint32_t index_buffer, uint32_t start,
                                         uint32_t primitives) {
  return JoinedDraw(shape, buffers, index_buffer, start, primitives, nullptr);
}

std::optional<uint32_t> RecordJoinedGroupDraw(const PartShape& shape, const uint32_t buffers[3],
                                              uint32_t index_buffer, uint32_t start,
                                              uint32_t primitives, const uint32_t classes[2]) {
  return JoinedDraw(shape, buffers, index_buffer, start, primitives, classes);
}

PartMaterialState PartMaterialStateOf(uint32_t model, uint32_t record) {
  // As ModelRecordMaterialsChecked records them (its words, in the same
  // steps).
  ModelWords words(model);
  const PlainRecord rec(record);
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

void PartMaterialOffsets(uint32_t model, uint32_t record, uint32_t* offsets, uint32_t* thirds) {
  ModelWords words(model);
  const PlainRecord rec(record);
  const uint32_t textures = std::min(std::max(int32_t(rec.texture_count()), 0), 4);
  for (uint32_t k = 0; k < 4; k++) {
    offsets[2 * k] = offsets[2 * k + 1] = 0;
    thirds[k] = 0;
    if (k < textures) {
      MaterialColor(rec, words.float4_values(), k, &offsets[2 * k], thirds[k]);
    }
  }
}

std::optional<PartGroupKey> PartMaterialGroupKey(uint32_t model, uint32_t record,
                                                 const uint32_t textures[3]) {
  ModelWords words(model);
  const PlainRecord rec(record);
  const int32_t count = int32_t(rec.texture_count());
  const TextureSource source = SourceOf(words, rec);
  if (count < 0 || count > 3 || source == TextureSource::kRenderTarget) {
    return std::nullopt;
  }
  PartGroupKey out;
  std::vector<uint32_t>& key = out.key;
  key.reserve(64);
  // What ModelRecordMaterialsChecked sets: the shaders, the blend, vertex
  // c13 (+0), pixel c63-c66 (+64, +80, +16 with +88, +32), 96, 100, the
  // cull mode, the textures' source, sampler states and third floats,
  // sampler 6.
  const PartMaterial info = *PartMaterialInfo(model, record);
  key.insert(key.end(), {info.vertex_shader, info.pixel_shader, info.blend,
                         info.render_state_96, info.render_state_100, rec.cull_mode(),
                         uint32_t(source), uint32_t(count)});
  uint32_t w[20];
  rec.Words(0, 4, w);
  rec.Words(64, 4, w + 4);
  rec.Words(80, 4, w + 8);
  rec.Words(16, 4, w + 12);
  rec.Words(32, 4, w + 16);
  key.insert(key.end(), w, w + 20);
  key.push_back(rec.At(rec.pixel_c64_z_address()));
  const bool sampler6 = SetsSampler6(rec);
  key.push_back(sampler6);
  out.sets_sampler6 = sampler6;
  if (sampler6) {
    key.insert(key.end(), {rec.environment_arg_0(), rec.environment_arg_1()});
  }
  const uint32_t states = source == TextureSource::kTwo1002 ? 2 : uint32_t(count);
  for (uint32_t k = 0; k < states; k++) {
    key.insert(key.end(), {rec.At(rec.sampler_state_0_address() + 4 * k),
                           rec.At(rec.sampler_state_4_address() + 4 * k)});
  }
  uint32_t thirds[4];
  PartMaterialOffsets(model, record, out.offsets.data(), thirds);
  key.insert(key.end(), thirds, thirds + 4);
  for (uint32_t k = 0; k < 3; k++) {
    const uint32_t t = textures[k];
    uint32_t layer = 0;
    const uint32_t c = k < 2 && t ? native::TextureLayers_Acquire(t, layer) : 0;
    if (c) {
      out.acquired.push_back(t);
      out.classes[k] = c;
      out.layers[k] = layer;
      key.insert(key.end(), {1, c});
    } else {
      key.insert(key.end(), {0, t});  // the same texture for every member
    }
  }
  return out;
}

std::optional<uint32_t> RecordPartMarker(uint32_t number) {
  const uint32_t list = G::record_list();
  if (!CanRecord(list, 3)) {
    return std::nullopt;
  }
  command_list::OpenChunk(list);
  ListCursor s(list, true);
  const uint32_t header =
      s.Command(7, 1, 0x01000001u | scenery_batches::kCarPartMarkerType << 16 | number << 8);
  s.Words4(s.Take(), 0, 0, 0, 0);
  s.End();
  return header;
}

std::optional<uint32_t> RecordSceneListMarker(uint32_t our_list) {
  const uint32_t list = G::record_list();
  if (!CanRecord(list, 3)) {
    return std::nullopt;
  }
  command_list::OpenChunk(list);
  ListCursor s(list, true);
  const uint32_t header = s.Command(7, 1, draws::kMarkerCommand);
  s.Words4(s.Take(), our_list, draws::PacketSerial(), 0, 0);
  s.End();
  return header;
}

uint32_t RecordShapeDepthSlotCount(uint32_t model, uint32_t shape, int32_t group,
                                   uint32_t mask, uint32_t with_flagged) {
  return RecordShapeDepthSlots(model, shape, group, mask, with_flagged);
}

bool CommandListHasRoom(uint32_t list, uint32_t slots) {
  return CanRecord(list, slots);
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
  // Every draw's slots, checked before anything is done: the points drawn
  // (y not below the lowest) times each model's draw.
  {
    const double low = Lfs(G::point_low_address());
    uint64_t slots = 0;
    for (int which = 0; which < 2; which++) {
      const uint32_t model = ListModel(nodes, which);
      const auto draw = SceneryDrawShapeSlots(model, 0, 0, 0, frame + (which ? 176 : 160));
      if (!draw) {
        return std::nullopt;
      }
      const int32_t first = which ? 192 : int32_t(uint32_t(start) << 6);
      const int32_t end = which ? 256 : 192;
      if (which == 0 && start >= 3) {
        continue;
      }
      for (int32_t at = first; at < end; at += 16) {
        const uint32_t point = guest::LoadU32(list + points) + uint32_t(at);
        if (!(Lfs(point + 4) < low)) {
          slots += *draw;
        }
      }
    }
    const uint32_t record_list = G::record_list();
    if (slots > 0xFFFFu || !CanRecord(record_list, uint32_t(slots))) {
      return std::nullopt;
    }
  }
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

// --- Our car draws' values, nothing recorded (docs/shader-rework.md, step 5;
// draws/cars/cars.h) ---

void ObjectValues(uint32_t view_projection, uint32_t world, float out[36]) {
  // RecordObject's c0-c8, its steps on host matrices (no interpolation notes).
  vector_library::Mat4 copy, product;
  matrix_math::Copy(copy, MatrixAt(world));
  matrix_math::Multiply(product, copy, MatrixAt(view_projection));
  std::memcpy(out, &product, 64);
  std::memcpy(out + 16, &copy, 64);
  guest::LoadWords(G::camera_position_address(), 4, reinterpret_cast<uint32_t*>(out + 32));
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
  guest::LoadWords(G::camera_position_address(), 4, w + 16);
  uint8_t* const bytes = reinterpret_cast<uint8_t*>(out);
  auto normalize = [&](uint32_t to_float, uint32_t from, uint32_t count) {
    const uint8_t* in = guest::PlainRange(from, 16 * count);
    if (in && (from & 0xF) == 0) {
      NormalizeVectors(0, from, count, in, bytes + 4 * to_float);
    } else {
      std::memset(bytes + 4 * to_float, 0, 16 * count);
    }
  };
  normalize(20, G::light_directions_address(), 3);
  guest::LoadWords(G::headlight_eyes_address(), 32, w + 32);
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

namespace {
// The textures the last car material set (PartMaterialDraws), for a material
// that sets none (a shared pair other than 1000-1004).
struct PartTexturesLeft {
  uint32_t count = 0;
  uint32_t textures[4] = {};
};
PartTexturesLeft g_part_textures_left;
}  // namespace

std::optional<std::vector<PartMaterialDraw>> PartMaterialDraws(const DrawCalls& calls,
                                                               uint32_t frame, uint32_t model,
                                                               uint32_t shape, int32_t group) {
  ModelWords words(model);
  const PlainShape sh(ShapeIn(words.shapes(), shape));
  const int32_t count = CountIn(sh, group);
  std::vector<PartMaterialDraw> out;
  if (count <= 0) {
    return out;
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
      return std::nullopt;
    }
    // The textures as RecordMaterialTextures sets them (stages 0-3).
    auto provider = [&](uint32_t k, uint32_t lr) {
      return ProviderTexture(slots, words, rec, k, lr);
    };
    const uint32_t n = uint32_t(std::max(textures, 0));
    switch (SourceOf(words, rec)) {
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
    d.sets_sampler6 = SetsSampler6(rec);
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
  return out;
}

}  // namespace scenery_lists
