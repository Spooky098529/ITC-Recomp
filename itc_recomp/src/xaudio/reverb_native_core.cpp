// ReverbCore::Process (sub_82463B90) as native code: its prologue (the two
// early chains) and the order of its parts (reverb_native.h), run with flush
// to zero on.

#include "xaudio/reverb_core.h"
#include "xaudio/reverb_native.h"

#include "base/log.h"
#include "guest.h"
#include "schema/xaudio_objects.h"

#include <atomic>

namespace xaudio {

namespace reverb_native {
namespace {

// A guest range's host bytes when it's plain host memory and the host
// address keeps the guest address's low four bits (lvx and stvx align down
// by them), else nullptr.
uint8_t* Bytes(uint32_t address, uint32_t size) {
  uint8_t* p = guest::PlainRange(address, size);
  if (p == nullptr || ((reinterpret_cast<uintptr_t>(p) - address) & 15) != 0) {
    return nullptr;
  }
  return p;
}

bool Resolve(uint64_t core64, uint32_t inputs, uint32_t outputs, uint32_t sp, Ctx& c) {
  c.core = uint32_t(core64);
  c.core_bytes = Bytes(c.core, kCoreBytes);
  c.r1 = sp - kFrameBytes;
  c.frame = Bytes(c.r1, kFrameSpan);
  if (c.core_bytes == nullptr || c.frame == nullptr) {
    return false;
  }
  // As the translated prologue picks them: by the core's stereo flag (+100),
  // 1 the left input twice, 2 the right twice, else left then right.
  const schema::ReverbInputs in(inputs);
  const uint32_t stereo = schema::ReverbCore(c.core).stereo();
  if (int32_t(stereo) == 1) {
    c.input_a = c.input_b = in.left();
  } else if (int32_t(stereo) == 2) {
    c.input_a = c.input_b = in.right();
  } else {
    c.input_a = in.left();
    c.input_b = in.right();
  }
  const schema::ReverbOutputs out(outputs);
  c.front_left = out.front_left();
  c.front_right = out.front_right();
  c.back_left = out.back_left();
  c.back_right = out.back_right();
  // The crossfading line's copy path reads 16 bytes past a channel.
  c.input_a_bytes = Bytes(c.input_a, kChannelBytes + 16);
  c.input_b_bytes = Bytes(c.input_b, kChannelBytes + 16);
  c.front_left_bytes = Bytes(c.front_left, kChannelBytes);
  c.front_right_bytes = Bytes(c.front_right, kChannelBytes);
  c.back_left_bytes = Bytes(c.back_left, kChannelBytes);
  c.back_right_bytes = Bytes(c.back_right, kChannelBytes);
  if (!c.input_a_bytes || !c.input_b_bytes || !c.front_left_bytes || !c.front_right_bytes ||
      !c.back_left_bytes || !c.back_right_bytes) {
    return false;
  }
  c.mix = (c.r1 + 16559) & 0xFFFFFF80u;
  c.w220 = (c.r1 + 15391) & 0xFFFFFF80u;
  c.w216 = ((c.r1 + 14223) & 0xFFFFFF80u) + 8;
  c.w208 = (c.r1 + 9967) & 0xFFFFFF80u;
  c.w212 = ((c.r1 + 7791) & 0xFFFFFF80u) + 8;
  return true;
}

uint64_t Run(const Ctx& c) {
  // Flush to zero and denormals as zero (MXCSR's FTZ and DAZ, FPCR's FZ) for
  // the whole call, the caller's mode put back on return: the rings and the
  // filters' states decay into denormals once a sound stops, and each
  // operation on one costs ~100 cycles without it. No stage changes the mode.
  ppc_float::Mode mode;
  mode.Vector();
  const uint32_t r1 = c.r1;
  constexpr uint32_t k2 = 0x20000;  // the translated code's 131072
  // The frame's words the translated prologue writes: the core at sp + 20
  // (the caller's frame), the inputs and the outputs' pointers.
  StoreW(c.F(r1 + 17908), c.core);
  StoreW(c.F(r1 + 148), c.input_a);
  StoreW(c.F(r1 + 144), c.input_b);
  StoreW(c.F(r1 + 316), c.front_left);
  StoreW(c.F(r1 + 308), c.front_right);
  StoreW(c.F(r1 + 300), c.back_left);
  StoreW(c.F(r1 + 292), c.back_right);

  // The first channel's early chain.
  CrossfadeDelay(c.C(104), c.input_a_bytes, c.F(r1 + 7664));
  LowPass(c.C(k2 + 168), c.F(r1 + 7664), c.F(r1 + 9840), 256);
  Delay512(c.C(k2 + 240), c.F(r1 + 9840), c.F(r1 + 1440), c.F(r1 + 5600));
  AllPass128(c.C(k2 + 2332), c.F(r1 + 1440));
  Delay2048(c.C(k2 + 2868), c.F(r1 + 1440), c.F(c.mix), c.F(r1 + 12016));
  AllPass256(c.C(k2 + 11104), c.F(c.mix));
  AllPass512To(c.C(k2 + 12152), c.F(c.mix), c.F(r1 + 400));
  StoreW(c.F(r1 + 220), c.w220);
  StoreW(c.F(r1 + 216), c.w216);
  Delay1024(c.C(k2 + 14224), c.F(r1 + 400), c.F(c.w220), c.F(c.w216));

  // The second's.
  CrossfadeDelay(c.C(0x10000 + 136), c.input_b_bytes, c.F(r1 + 7664));
  LowPass(c.C(k2 + 200), c.F(r1 + 7664), c.F(r1 + 9840), 256);
  Delay512(c.C(k2 + 18360), c.F(r1 + 9840), c.F(r1 + 2480), c.F(r1 + 400));
  AllPass128(c.C(k2 + 20452), c.F(r1 + 2480));
  Delay2048(c.C(k2 + 20988), c.F(r1 + 2480), c.F(r1 + 4560), c.F(r1 + 13056));
  AllPass256(c.C(k2 + 29224), c.F(r1 + 4560));
  AllPass512To(c.C(k2 + 30272), c.F(r1 + 4560), c.F(r1 + 3520));
  StoreW(c.F(r1 + 208), c.w208);
  StoreW(c.F(r1 + 212), c.w212);
  StoreW(c.F(r1 + 204), c.w208);
  Delay1024(c.C(k2 + 32344), c.F(r1 + 3520), c.F(c.w208), c.F(c.w212));

  Mix(c);
  Network(c);
  return Tail(c);
}

}  // namespace
}  // namespace reverb_native

uint64_t ReverbCoreProcess(uint64_t core64, uint32_t inputs, uint32_t outputs, uint32_t sp) {
  ITC_NATIVE_RUNNING("sub_82463B90 ReverbCore::Process");
  reverb_native::Ctx c;
  if (!reverb_native::Resolve(core64, inputs, outputs, sp, c)) [[unlikely]] {
    // Not seen: the core, the stack and the mix buffers are plain host
    // memory. The outputs stay as Reverb::Process cleared them.
    static std::atomic<int> logged{0};
    if (logged.fetch_add(1) < 4) {
      ITC_LOG_ERROR("reverb: core {:08X} left out (not plain host memory)", uint32_t(core64));
    }
    return 0;
  }
  // The inputs (host order) swapped into big-endian copies, with the 16
  // bytes past each channel the crossfading line's copy path reads; at the
  // guest address's low four bits, as Lvx aligns down by them.
  constexpr uint32_t kCopy = reverb_native::kChannelBytes + 16;
  alignas(16) uint8_t copies[2][kCopy + 16];
  const auto copy = [&](int k, uint32_t address, const uint8_t* host) {
    uint8_t* to = copies[k] + (address & 15);
    const uint32_t words = kCopy / 4;
    for (uint32_t i = guest::SwapWords(host, to, words); i < words; i++) {
      uint32_t v;
      std::memcpy(&v, host + 4 * i, 4);
      v = __builtin_bswap32(v);
      std::memcpy(to + 4 * i, &v, 4);
    }
    return to;
  };
  const uint8_t* a = copy(0, c.input_a, c.input_a_bytes);
  c.input_b_bytes = c.input_b == c.input_a ? a : copy(1, c.input_b, c.input_b_bytes);
  c.input_a_bytes = a;
  return reverb_native::Run(c);
}

}  // namespace xaudio
