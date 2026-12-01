// ReverbCore::Process (sub_82463B90) as native code: its prologue (the two
// early chains) and the order of its parts (reverb_native.h), and
// --check_reverb_native, which runs the translated Process and the native one
// on the same memory and compares what they leave.

#include "xaudio/reverb_core.h"
#include "xaudio/reverb_native.h"

#include "base/flags.h"
#include "base/log.h"
#include "guest.h"
#include "schema/xaudio_objects.h"

#include <atomic>
#include <cstring>
#include <vector>

ITC_FLAG_BOOL(reverb_native, true, "Audio",
              "XAudio's reverb core as native code (false: the translated one)");
ITC_FLAG_BOOL(check_reverb_native, false, "Audio",
              "Run the translated reverb core and the native one on the same memory each "
              "call, and log where they differ (a diagnostic, slow)");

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
  ppc_float::Mode mode;
  mode.Scalar();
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

// --check_reverb_native.
std::atomic<uint64_t> g_calls{0}, g_differed{0};
std::atomic<int> g_logged{0};

void Report(const char* region, const uint8_t* translated, const uint8_t* native,
            uint32_t size, uint32_t base) {
  uint32_t first = size, count = 0;
  for (uint32_t i = 0; i < size; i += 4) {
    if (std::memcmp(translated + i, native + i, 4) != 0) {
      if (first == size) {
        first = i;
      }
      count++;
    }
  }
  if (count == 0) {
    return;
  }
  if (g_logged++ < 40) {
    ITC_LOG_ERROR(
        "reverb native check: {} differs in {} words, the first at +{} (guest {:08X}): "
        "{:08X} translated, {:08X} native",
        region, count, first, base + first, LoadW(translated + first), LoadW(native + first));
  }
}

uint64_t Checked(uint64_t core64, uint32_t inputs, uint32_t outputs, uint32_t sp) {
  Ctx c;
  if (!Resolve(core64, inputs, outputs, sp, c)) {
    return ReverbCoreProcessTranslated(core64, inputs, outputs, sp);
  }
  struct Region {
    const char* name;
    uint8_t* bytes;
    uint32_t size, guest;
    uint32_t compare_from;  // the frame: only the caller's words at sp on
  };
  const Region regions[] = {
      {"the core", c.core_bytes, kCoreBytes, c.core, 0},
      {"the frame from sp", c.frame, kFrameSpan, c.r1, kFrameBytes},
      {"front left", c.front_left_bytes, kChannelBytes, c.front_left, 0},
      {"front right", c.front_right_bytes, kChannelBytes, c.front_right, 0},
      {"back left", c.back_left_bytes, kChannelBytes, c.back_left, 0},
      {"back right", c.back_right_bytes, kChannelBytes, c.back_right, 0},
  };
  thread_local std::vector<uint8_t> before[6], after[6];
  for (int i = 0; i < 6; i++) {
    before[i].assign(regions[i].bytes, regions[i].bytes + regions[i].size);
  }
  const uint64_t translated = ReverbCoreProcessTranslated(core64, inputs, outputs, sp);
  for (int i = 0; i < 6; i++) {
    after[i].assign(regions[i].bytes, regions[i].bytes + regions[i].size);
  }
  for (int i = 0; i < 6; i++) {
    std::memcpy(regions[i].bytes, before[i].data(), regions[i].size);
  }
  const uint64_t native = Run(c);
  const int logged = g_logged.load();
  for (int i = 0; i < 6; i++) {
    const Region& r = regions[i];
    Report(r.name, after[i].data() + r.compare_from, r.bytes + r.compare_from,
           r.size - r.compare_from, r.guest + r.compare_from);
  }
  if (translated != native && g_logged++ < 40) {
    ITC_LOG_ERROR("reverb native check: returned {:016X} translated, {:016X} native", translated,
                  native);
  }
  const bool differed = g_logged.load() != logged;
  const uint64_t calls = ++g_calls;
  const uint64_t bad = differed ? ++g_differed : g_differed.load();
  if (calls % 2000 == 0) {
    ITC_LOG_INFO("reverb native check: {} calls checked, {} differed", calls, bad);
  }
  return native;
}

}  // namespace
}  // namespace reverb_native

uint64_t ReverbCoreProcess(uint64_t core64, uint32_t inputs, uint32_t outputs, uint32_t sp) {
  ITC_NATIVE_RUNNING("sub_82463B90 ReverbCore::Process");
  if (!ITC_FLAG(reverb_native)) {
    return ReverbCoreProcessTranslated(core64, inputs, outputs, sp);
  }
  if (ITC_FLAG(check_reverb_native)) [[unlikely]] {
    return reverb_native::Checked(core64, inputs, outputs, sp);
  }
  reverb_native::Ctx c;
  if (!reverb_native::Resolve(core64, inputs, outputs, sp, c)) [[unlikely]] {
    return ReverbCoreProcessTranslated(core64, inputs, outputs, sp);
  }
  return reverb_native::Run(c);
}

}  // namespace xaudio
