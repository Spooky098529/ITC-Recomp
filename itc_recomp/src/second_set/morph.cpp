// The morph and the tire's table helpers (see morph.h), load for load and
// store for store as the recompiled functions, but for the blends, done on
// host pointers where the memory allows (BlendPlain).

#include "second_set/morph.h"

#include "base/log.h"
#include "c_runtime/strings.h"
#include "camera_modes/steps.h"
#include "debug/tick_parts.h"
#include "guest.h"
#include "native/buffers.h"
#include "schema/models.h"
#include "schema/second_set.h"

#include <bit>
#include <cstdlib>
#include <cstring>

namespace second_set {

namespace {

using namespace camera_modes::steps;

uint32_t Load(uint32_t address) { return guest::LoadU32(address); }
void Store(uint32_t address, uint32_t value) {
  guest::StoreU32(address, value);
}
double LoadDouble(uint32_t address) {
  return std::bit_cast<double>((uint64_t(Load(address)) << 32) | Load(address + 4));
}

// lvx: the aligned 16 bytes holding `address`, word 0 in the top lane.
simde__m128 Lvx(uint32_t address) {
  const uint32_t at = address & ~0xFu;
  return VectorOf(Load(at), Load(at + 4), Load(at + 8), Load(at + 12));
}

// Shape `shape` of `model` (the model's +40, 544 bytes a shape).
schema::ModelShape Shape(uint32_t model, uint32_t shape) {
  return schema::ModelShape(shape * schema::ModelShape::kSize + schema::Model(model).shapes().address);
}

// The blends' copies: whether Buffers_Memcpy will copy (checked before
// anything changes), and the copy.
bool WillCopy(uint32_t to, uint32_t from, uint32_t bytes) {
  return native::Buffers_NativeMemcpy() &&
         (bytes == 0 || !c_runtime::MayShare(to, bytes, from, bytes));
}
void Copy(uint32_t to, uint32_t from, uint32_t bytes, uint32_t caller) {
  if (!native::Buffers_Memcpy(to, from, bytes, caller)) {
    ITC_LOG_ERROR("Second set: a morph's memcpy refused after its checks");
    std::abort();
  }
}

// The weights' vector the originals build in their frames (three stfs of
// the weight, the fourth word 0.0, then lvx): a C++ value, as only the
// blend reads it. `weight` the float's bits as stfs stores them.
simde__m128 WeightVector(uint32_t weight, uint32_t zero) {
  return VectorOf(weight, weight, weight, zero);
}

// --- The blends on host pointers ---

constexpr uint32_t kMostTargets = 8;  // the record's room for them

// Four big-endian floats, in memory order (word 0 the low lane), and back.
#if defined(__SSE2__) && !defined(__SSSE3__)
// guest::SwapVector's steps, with the compiler kept from seeing a byte swap in
// them: it made 12 instructions (unpacks and a pack) of these 7.
__m128i SwapFloats(__m128i v) {
  __m128i high = _mm_srli_epi16(v, 8);
  __asm__("" : "+x"(high));
  v = _mm_or_si128(_mm_slli_epi16(v, 8), high);
  v = _mm_shufflelo_epi16(v, _MM_SHUFFLE(2, 3, 0, 1));
  return _mm_shufflehi_epi16(v, _MM_SHUFFLE(2, 3, 0, 1));
}
#elif defined(__SSE2__)
simde__m128i SwapFloats(simde__m128i v) { return guest::SwapVector(v); }
#else
simde__m128i SwapFloats(simde__m128i v) {
  return simde_mm_shuffle_epi8(
      v, simde_mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12));
}
#endif
simde__m128 LoadFloats(const uint8_t* p) {
  return simde_mm_castsi128_ps(
      SwapFloats(simde_mm_load_si128(reinterpret_cast<const simde__m128i*>(p))));
}
void StoreFloats(uint8_t* p, simde__m128 v) {
  simde_mm_store_si128(reinterpret_cast<simde__m128i*>(p), SwapFloats(simde_mm_castps_si128(v)));
}

bool Overlap(const uint8_t* a, const uint8_t* b, uint32_t bytes) {
  const auto x = reinterpret_cast<uintptr_t>(a), y = reinterpret_cast<uintptr_t>(b);
  return (x > y ? x - y : y - x) < bytes;
}

// One stream's blend: host pointers, each `bytes` long.
struct Stream {
  uint32_t out_address;
  uint8_t* out;
  const uint8_t* base;
  const uint8_t* targets[kMostTargets];
  bool base_only;  // every target is the base itself
};

// The stream at these addresses (the targets' at `targets`, a word each), or
// false where the blend must go vertex by vertex through the addresses: one
// not plain memory or not 16-byte aligned (lvx and stvx drop an address's low
// bits; the host's aligned loads need the pointer's clear too), or the output
// over what's read.
bool FindStream(uint32_t out, uint32_t base, uint32_t targets, uint32_t count, uint32_t bytes,
                Stream& s) {
  s.out_address = out;
  s.out = guest::PlainRange(out, bytes);
  s.base = guest::PlainRange(base, bytes);
  if (!s.out || !s.base || Overlap(s.out, s.base, bytes)) {
    return false;
  }
  uintptr_t low_bits = out | base | uintptr_t(s.out) | uintptr_t(s.base);
  s.base_only = true;
  for (uint32_t i = 0; i < count; i++) {
    const uint32_t target = Load(targets + 4 * i);
    s.targets[i] = guest::PlainRange(target, bytes);
    if (!s.targets[i] || Overlap(s.out, s.targets[i], bytes)) {
      return false;
    }
    low_bits |= target | uintptr_t(s.targets[i]);
    s.base_only &= s.targets[i] == s.base;
  }
  return (low_bits & 0xF) == 0;
}

// The output = the base + each target's (target - base) x its weight, in the
// targets' order: the originals' pass a target over the output, done a vertex
// at a time (a float stored and loaded again is the same float). Flush-to-zero
// must be on.
void BlendStream(const Stream& s, const simde__m128* weights, uint32_t count, uint32_t bytes) {
  if (s.base_only) {
    // Nothing moves, but the additions stay: they turn a -0.0 or a denormal
    // into 0.0.
    for (uint32_t at = 0; at < bytes; at += 16) {
      const simde__m128 b = LoadFloats(s.base + at);
      const simde__m128 d = simde_mm_sub_ps(b, b);
      simde__m128 o = b;
      for (uint32_t i = 0; i < count; i++) {
        o = simde_mm_add_ps(simde_mm_mul_ps(d, weights[i]), o);
      }
      StoreFloats(s.out + at, o);
    }
    return;
  }
  for (uint32_t at = 0; at < bytes; at += 16) {
    const simde__m128 b = LoadFloats(s.base + at);
    simde__m128 o = b;
    for (uint32_t i = 0; i < count; i++) {
      const simde__m128 d = simde_mm_sub_ps(LoadFloats(s.targets[i] + at), b);
      o = simde_mm_add_ps(simde_mm_mul_ps(d, weights[i]), o);
    }
    StoreFloats(s.out + at, o);
  }
}

// Blend6's work (`two` false) or Blend7's on host pointers. False, with
// nothing done, where it can't be: no target or vertex, or a stream
// FindStream refuses.
bool BlendPlain(const schema::Morph& m, bool two) {
  const uint32_t count = m.count();
  const uint32_t vertices = m.vertices();
  if (count == 0 || count > kMostTargets || vertices == 0 || vertices >= 0x10000000u ||
      !native::Buffers_NativeMemcpy()) {
    return false;
  }
  const uint32_t bytes = vertices << 4;
  Stream streams[2];
  if (!FindStream(m.out1().address, m.base_stream(), m.targets_address(), count, bytes,
                  streams[0])) {
    return false;
  }
  if (two) {
    if (!FindStream(m.out2().address, m.base_stream2(), m.target_seconds_address(), count, bytes,
                    streams[1])) {
      return false;
    }
    // Each stream is blended whole, so neither output may be over the other
    // stream.
    for (int k = 0; k < 2; k++) {
      const Stream& other = streams[1 - k];
      if (Overlap(streams[k].out, other.out, bytes) || Overlap(streams[k].out, other.base, bytes)) {
        return false;
      }
      for (uint32_t i = 0; i < count; i++) {
        if (Overlap(streams[k].out, other.targets[i], bytes)) {
          return false;
        }
      }
    }
  }
  // Read before flush-to-zero is on, as the originals' lfs. In memory order,
  // the fourth word's 0.0 in the top lane.
  simde__m128 weights[kMostTargets];
  const int32_t zero = int32_t(Bits(Lfs(0x82000A34)));
  for (uint32_t i = 0; i < count; i++) {
    const int32_t w = int32_t(Bits(Lfs(m.weights_address() + 4 * i)));
    weights[i] = simde_mm_castsi128_ps(simde_mm_setr_epi32(w, w, w, zero));
  }
  {
    FlushToZero ftz;
    for (int k = 0; k < (two ? 2 : 1); k++) {
      BlendStream(streams[k], weights, count, bytes);
    }
  }
  // The originals' memcpys of the bases left out (the blend writes every
  // byte), but not their records for the texture cache: the outputs can be in
  // the physical memory.
  for (int k = 0; k < (two ? 2 : 1); k++) {
    if (!memory::IsHandle(streams[k].out_address)) {
      native::Buffers_NoteWrite(streams[k].out_address, bytes,
                                !two ? 0x8258B5A8 : k == 0 ? 0x8258B6A4 : 0x8258B6B4);
    }
  }
  return true;
}

}  // namespace

BlendResult Blend6(uint32_t morph, uint32_t stack) {
  ITC_NATIVE_RUNNING("sub_8258B578 Morph::Blend6");
  // The original's frame (128 bytes) held only the weights' vector at +80,
  // which only it read: a C++ value now. r3 as it leaves it: that slot's
  // address.
  const uint32_t weight_slot = stack - 128 + 80;
  const schema::Morph m(morph);
  if (BlendPlain(m, false)) {
    return {weight_slot, Flush::kOn};
  }
  const uint32_t bytes = m.vertices() << 4;
  const uint32_t out = m.out1().address;
  Copy(out, m.base_stream(), bytes, 0x8258B5A8);
  BlendResult result{out, Flush::kUnchanged};
  const uint32_t targets = m.count();
  if (targets == 0) {
    return result;
  }
  const uint32_t vertices = m.vertices();
  const uint32_t zero = Bits(Lfs(0x82000A34));
  result.flush = Flush::kOff;
  for (uint32_t i = 0; i < targets; i++) {
    const uint32_t w = Bits(Lfs(m.weights_address() + 4 * i));
    result.flush = Flush::kOff;
    if (vertices == 0) {
      continue;
    }
    result.r3 = weight_slot;
    const simde__m128 weight = WeightVector(w, zero);
    const uint32_t from = m.base_stream() - out;
    const uint32_t target = Load(m.targets_address() + 4 * i) - out;
    uint32_t at = out;
    for (uint32_t k = 0; k < vertices; k++) {
      const simde__m128 t = Lvx(target + at);
      const simde__m128 b = Lvx(from + at);
      FlushToZero ftz;
      const simde__m128 d = simde_mm_sub_ps(t, b);
      const simde__m128 o = Lvx(at);
      Stvx(at, simde_mm_add_ps(simde_mm_mul_ps(d, weight), o));
      at += 16;
    }
    result.flush = Flush::kOn;
  }
  return result;
}

BlendResult Blend7(uint32_t morph, uint32_t stack) {
  ITC_NATIVE_RUNNING("sub_8258B678 Morph::Blend7");
  // The original's frame (160 bytes) held the sizes at +80 and +84 (never
  // read back) and the weights' vector at +96, which only it read: a C++
  // value now, the sizes' stores dropped.
  (void)stack;
  const schema::Morph m(morph);
  if (BlendPlain(m, true)) {
    const uint32_t last = 4 * (m.count() - 1);
    return {uint64_t(Load(m.target_seconds_address() + last)) -
                uint64_t(Load(m.targets_address() + last)),
            Flush::kOn};
  }
  const uint32_t bytes = m.vertices() << 4;
  Copy(m.out1().address, m.base_stream(), bytes, 0x8258B6A4);
  const uint32_t out2 = m.out2().address;
  Copy(out2, m.base_stream2(), bytes, 0x8258B6B4);
  BlendResult result{out2, Flush::kUnchanged};
  const uint32_t targets = m.count();
  if (targets != 0) {
    const uint32_t vertices = m.vertices();
    const uint32_t zero = Bits(Lfs(0x82000A34));
    for (uint32_t i = 0; i < targets; i++) {
      const uint32_t w = Bits(Lfs(m.weights_address() + 4 * i));
      result.flush = Flush::kOff;
      if (vertices == 0) {
        continue;
      }
      const uint32_t base1 = m.base_stream();
      const uint32_t target1 = Load(m.targets_address() + 4 * i);
      const uint32_t second = Load(m.target_seconds_address() + 4 * i);
      const uint32_t base2 = m.base_stream2();
      const uint32_t out1 = m.out1().address;
      result.r3 = uint64_t(second) - uint64_t(target1);
      const simde__m128 weight = WeightVector(w, zero);
      for (uint32_t k = 0; k < vertices; k++) {
        const uint32_t step = 16 * k;
        const simde__m128 s = Lvx(second + step);
        const simde__m128 b2 = Lvx(base2 + step);
        FlushToZero ftz;
        const simde__m128 d2 = simde_mm_sub_ps(s, b2);
        const simde__m128 b1 = Lvx(base1 + step);
        const simde__m128 t1 = Lvx(target1 + step);
        const simde__m128 d1 = simde_mm_sub_ps(t1, b1);
        const simde__m128 o2 = Lvx(out2 + step);
        const simde__m128 o1 = Lvx(out1 + step);
        const simde__m128 n2 = simde_mm_add_ps(simde_mm_mul_ps(d2, weight), o2);
        const simde__m128 n1 = simde_mm_add_ps(simde_mm_mul_ps(d1, weight), o1);
        Stvx(out2 + step, n2);
        Stvx(out1 + step, n1);
      }
      result.flush = Flush::kOn;
    }
  }
  return result;
}

uint32_t ModelStreamData(uint32_t model, uint32_t shape) {
  ITC_NATIVE_RUNNING("sub_82594A60 Model::StreamData");
  return Shape(model, shape).stream1_offset();
}

uint32_t ModelStreamSize(uint32_t model, uint32_t shape) {
  ITC_NATIVE_RUNNING("sub_82594A78 Model::StreamSize");
  // Stream 1's descriptor's +12 (models' ModelShape has no field there).
  return Load(Shape(model, shape).stream1_address() + 12);
}

uint32_t ModelStreamData2(uint32_t model, uint32_t shape) {
  ITC_NATIVE_RUNNING("sub_82594A90 Model::StreamData2");
  return Shape(model, shape).stream2_offset();
}

uint32_t ModelStreamSize2(uint32_t model, uint32_t shape) {
  ITC_NATIVE_RUNNING("sub_82594AA8 Model::StreamSize2");
  // Stream 2's descriptor's +12 (models' ModelShape has no field there).
  return Load(Shape(model, shape).stream2_address() + 12);
}

Flush MorphSetUp(uint32_t model, uint32_t morph, uint32_t shape,
                 uint32_t indices, uint32_t weights, uint32_t count) {
  ITC_NATIVE_RUNNING("sub_82594C18 Morph::SetUp");
  const schema::ModelShape at = Shape(model, shape);
  const uint32_t first = at.skin_array_a();
  const uint32_t second = at.skin_array_b();
  if (count >= 8) {
    count = 7;
  }
  const schema::Morph m(morph);
  m.set_base_stream(first + 16);
  m.set_base_stream2(second + 16);
  m.set_vertices(Load(first + 0));
  m.set_count(count);
  m.set_kind(Load(second + 4));
  Flush flush = Flush::kUnchanged;
  for (uint32_t i = 0; i < count; i++) {
    const uint32_t target = Shape(model, Load(indices + 4 * i)).skin_array_a();
    if (m.vertices() != Load(target + 0)) {
      ITC_LOG_WARN("Second set: Morph::SetUp's debug message 0x8206CD20 ({} against {})",
                   m.vertices(), Load(target + 0));
    }
    if (m.kind() != Load(second + 4)) {
      ITC_LOG_WARN("Second set: Morph::SetUp's debug message 0x8206CD4C ({} against {})",
                   m.kind(), Load(target + 4));
    }
    Store(m.target_seconds_address() + 4 * i, second + 16);
    Store(m.targets_address() + 4 * i, target + 16);
    Stfs(m.weights_address() + 4 * i, Lfs(weights + 4 * i));
    flush = Flush::kOff;
  }
  return flush;
}

std::optional<BlendResult> MorphBlend(uint32_t morph, uint32_t stack) {
  const debug::tick_parts::Scope part("reshaping the wheels");
  ITC_NATIVE_RUNNING("sub_8258BD28 Morph::Blend");
  const schema::Morph m(morph);
  const uint32_t kind = m.kind();
  if (kind == 8) {
    return std::nullopt;
  }
  if (kind != 6 && kind != 7) {
    return BlendResult{morph, Flush::kUnchanged};
  }
  const uint32_t bytes = m.vertices() << 4;
  if (!WillCopy(m.out1().address, m.base_stream(), bytes) ||
      (kind == 7 && !WillCopy(m.out2().address, m.base_stream2(), bytes))) {
    return std::nullopt;
  }
  return kind == 6 ? Blend6(morph, stack) : Blend7(morph, stack);
}

std::optional<BlendResult> MorphRun(uint32_t morph, uint32_t out1, uint32_t out2,
                                    uint32_t stack) {
  ITC_NATIVE_RUNNING("sub_82594D10 Morph::Run");
  const schema::Morph m(morph);
  const uint32_t kind = m.kind();
  if (kind == 8) {
    return std::nullopt;
  }
  if (kind == 6 || kind == 7) {
    const uint32_t bytes = m.vertices() << 4;
    if (!WillCopy(out1, m.base_stream(), bytes) ||
        (kind == 7 && !WillCopy(out2, m.base_stream2(), bytes))) {
      return std::nullopt;
    }
  }
  m.set_out1(out1);
  m.set_out2(out2);
  return MorphBlend(morph, stack);
}

void TireFillEntries(uint32_t entries, uint32_t index, uint32_t value, double f1,
                     uint32_t stack) {
  ITC_NATIVE_RUNNING("sub_820E6F28 TireFillEntries");
  // The original's red-zone word at r1 - 16 (fctidz's store, never read
  // back but by it) is a C++ value now.
  (void)stack;
  const int64_t skip = int64_t(int32_t(index)) - 12;
  const int32_t skip32 = int32_t(uint32_t(skip));
  double f13 = Lfs(value);
  double f0 = Fmuls(f1, Lfs(0x8200222C));
  const double f11 = Lfs(0x820021E8);
  const uint32_t entry = uint32_t(uint64_t(skip) * 24) + entries;
  const double f12 = Lfs(0x82002D0C);
  f0 = Fmuls(f0, f13);
  Stfs(entry + 0, f13);
  Stfs(entry + 8, f0);
  Stfs(entry + 4, f1);
  const double f10 = Lfs(0x82002A0C);
  f13 = Single(double(int64_t(int32_t(uint32_t(skip + 12)))));
  f13 = Fmuls(f13, f12);
  Stfs(entry + 12, f13);
  f0 = Fmadds(f0, f11, f13);
  Stfs(entry + 16, f0);
  const double scale = Lfs(0x82001BE4);
  for (int32_t k = 0; k < 12; k++) {
    const uint32_t at = entries + 12 + 24 * uint32_t(k);
    f13 = Lfs(value);
    Stfs(at - 12, f13);
    if (k == skip32) {
      continue;
    }
    f13 = Lfs(value);
    double f9 = f13;
    Stfs(at - 12, f13);
    Stfs(at + 4, f0);
    const int64_t n = int64_t(k + 12);
    f13 = Single(double(n));
    f13 = Fmuls(f13, f12);
    Stfs(at + 0, f13);
    const double f8 = Fsubs(f0, f13);
    f13 = Fmuls(f8, scale);
    Stfs(at - 4, f13);
    f9 = Fdivs(f13, f9);
    f13 = Fmuls(f9, f10);
    Stfs(at - 8, f13);
  }
}

void TireReadEntry(uint32_t index, uint32_t entries, uint32_t out4, uint32_t out1,
                   uint32_t out2, uint32_t stack) {
  ITC_NATIVE_RUNNING("sub_820E7010 TireReadEntry");
  // The original's red-zone word at r1 - 16 (fctidz's store, read back only
  // by it) is a C++ value now.
  (void)stack;
  const double zero = Lfs(0x82000A34);
  const uint64_t i = uint64_t(int64_t(int32_t(index))) - 12;
  const uint32_t entry = uint32_t(i * 24) + entries;
  double f13 = Single(double(int64_t(int32_t(uint32_t(i)))));
  double f0 = Fmuls(f13, Lfs(0x82002A88));
  Stfs(out4 + 0, f0);
  const double f12a = Lfs(entry + 0);
  f13 = Lfs(0x82006630);
  double f10 = Fsubs(f12a, f13);
  const double f12 = LoadDouble(0x82006628);
  f10 = Single(f10 * f12);
  Stfs(out4 + 4, f10);
  const double f9 = Lfs(entry + 8);
  f10 = Fsubs(f9, Lfs(0x8200257C));
  Stfs(out4 + 12, zero);
  Stfs(out4 + 8, Single(f10 * f12));
  Stfs(out1, f0);
  f0 = Lfs(entry + 0);
  f13 = Fsubs(f0, f13);
  f13 = Fmuls(f13, Lfs(0x82001BE4));
  f0 = Fmuls(f13, Lfs(0x820029D8));
  Stfs(out2, f0);
}

}  // namespace second_set
