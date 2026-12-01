// XAudio's reverb core's signal path as plain C++ (reverb_core.h;
// docs/functions/xaudio-objects.md). Translated step by step from the
// original, in its order of loads, stores and roundings, with the registers'
// names kept (the function is one long schedule of address arithmetic and
// spills, and its buffers are the stages' inputs and outputs): the scalar
// unit's float work with flush to zero off and the vector unit's with it on
// (ppc_float.h); a float stored straight from its load keeps its bits, as the
// translated code's folded lfs/stfs pairs do. The stack frame is the
// original's (17,888 bytes below the caller's stack pointer), and every word
// the original writes there is written, except its register saves. Built with
// strict floating point and no contraction (CMakeLists.txt).

#include "xaudio/reverb_core.h"
#include "xaudio/reverb_native.h"

#include "base/flags.h"
#include "base/log.h"
#include "guest.h"
#include "schema/xaudio_objects.h"
#include "xaudio/ppc_float.h"
#include "xaudio/reverb_stages.h"

#include <atomic>
#include <bit>
#include <cstring>

ITC_FLAG_BOOL(check_reverb_core, false, "Audio",
              "Check every load and store of the reverb core's fast path against guest::'s "
              "for the same address, and log what differs (a diagnostic, slow)");

// Its fast accessors were for Windows' build for older CPUs (itc-compat)
// only until 2026-12-01; on in every build since.
ITC_FLAG_BOOL(reverb_core_fast, true, "Audio",
              "The reverb core's own regions read as plain host memory (false: through "
              "guest::, to compare)");

namespace xaudio {

namespace {

using namespace ppc_float;

constexpr uint32_t kFrameBytes = 17888;  // stwu r1,-17888(r1)

uint32_t L32(uint32_t address) { return guest::LoadU32(address); }
void S32(uint32_t address, uint32_t value) {
  guest::StoreU32(address, value);
}
// lfs: the word as a float, widened.
double ToDouble(uint32_t word) { return double(std::bit_cast<float>(word)); }
// stfs: rounded to a float.
void SF(uint32_t address, double value) {
  guest::StoreU32(address, std::bit_cast<uint32_t>(float(value)));
}

}  // namespace

namespace {

// --check_reverb_core: a fast access against guest::'s for the same address.
std::atomic<uint64_t> g_checked{0}, g_mismatched{0};
[[gnu::noinline, gnu::cold]] void CheckAccess(const char* what, uint32_t address, uint32_t fast,
                                              uint32_t through_guest) {
  const uint64_t n = ++g_checked;
  if (fast != through_guest) {
    if (g_mismatched++ < 10) {
      ITC_LOG_ERROR("reverb core check: a {} at {:08X}: {:08X} fast, {:08X} through guest::", what,
                    address, fast, through_guest);
    }
  }
  if (n % 10000000 == 0) {
    ITC_LOG_INFO("reverb core check: {} accesses checked, {} differed", n, g_mismatched.load());
  }
}

// The slow paths out of line (2026-12-01): inlined at each of the ~600
// accesses (guest::'s whole load or store, twice with the check), they made
// this function ~280 KB of code, many times the Athlon II's instruction
// cache.
[[gnu::noinline]] uint32_t GuestLoad(uint32_t address) { return guest::LoadU32(address); }
[[gnu::noinline]] void GuestStore(uint32_t address, uint32_t value) {
  guest::StoreU32(address, value);
}
[[gnu::noinline, gnu::cold]] void CheckLoad(uint32_t address, uint32_t fast) {
  CheckAccess("load", address, fast, guest::LoadU32(address));
}
[[gnu::noinline, gnu::cold]] void CheckStore(uint32_t address, uint32_t value) {
  CheckAccess("store", address, value, guest::LoadU32(address));
}

uint64_t Process(uint64_t core64, uint32_t inputs, uint32_t outputs, uint32_t sp, bool fast) {
  Mode mode;
  mode.Scalar();
  const uint32_t core = uint32_t(core64);
  const uint32_t r1 = sp - kFrameBytes;

  // Its own two regions read and written as plain host memory (2026-11-29):
  // the core (in the heap) and its frame (the calling thread's stack, up to
  // the caller's words it writes at sp + 20). Through guest::'s accessors
  // every one of the ~600 loads and stores a pass translated its address and
  // was volatile, so nothing stayed in a register; this function was 40% of
  // XAudio's threads (on an Athlon II they couldn't keep up with the sound).
  // The same addresses, values and order: other addresses go through
  // guest:: as before. These shadow the file's L32, S32 and SF.
  struct Region {
    uint32_t guest = 0, size = 0;
    uint8_t* host = nullptr;
  };
  Region regions[2];
  // The whole heap (2026-12-01; before, the core's first 0x30000 bytes, and
  // the network's state past them went through guest::): no
  // handle or physical address lies in it, so its bytes are guest::'s.
  if (fast) {
    regions[0] = {memory::kHeapStart, memory::kHeapBytes, memory::g_heap};
  }
  if (uint8_t* frame = fast ? memory::StackBytes(r1, kFrameBytes + 64) : nullptr) {
    regions[1] = {r1, kFrameBytes + 64, frame};
  }
  // Inlined (~600 call sites; out of line they were most of this function's
  // time).
  auto host_of = [&](uint32_t address) __attribute__((always_inline)) -> uint8_t* {
    if (address - regions[1].guest < regions[1].size) {
      return regions[1].host + (address - regions[1].guest);
    }
    if (address - regions[0].guest < regions[0].size) {
      return regions[0].host + (address - regions[0].guest);
    }
    return nullptr;
  };
  const bool check = ITC_FLAG(check_reverb_core);
  auto L32 = [&](uint32_t address) __attribute__((always_inline)) -> uint32_t {
    if (const uint8_t* p = host_of(address)) {
      uint32_t v;
      std::memcpy(&v, p, 4);
      v = __builtin_bswap32(v);
      if (check) [[unlikely]] {
        CheckLoad(address, v);
      }
      return v;
    }
    return GuestLoad(address);
  };
  auto S32 = [&](uint32_t address, uint32_t value) __attribute__((always_inline)) {
    if (uint8_t* p = host_of(address)) {
      const uint32_t v = __builtin_bswap32(value);
      std::memcpy(p, &v, 4);
      if (check) [[unlikely]] {
        CheckStore(address, value);
      }
      return;
    }
    GuestStore(address, value);
  };
  auto SF = [&](uint32_t address, double value) __attribute__((always_inline)) {
    S32(address, std::bit_cast<uint32_t>(float(value)));
  };
  uint32_t r3 = 0, r4 = 0, r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0;
  uint32_t r14 = 0, r15 = 0, r16 = 0, r17 = 0, r18 = 0, r19 = 0, r20 = 0, r21 = 0, r22 = 0;
  uint32_t r23 = 0, r24 = 0, r25 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0, f1 = 0, f2 = 0, f3 = 0, f4 = 0, f5 = 0, f6 = 0, f7 = 0, f8 = 0, f9 = 0;
  double f10 = 0, f11 = 0, f12 = 0, f13 = 0, f14 = 0, f15 = 0, f16 = 0, f17 = 0, f18 = 0;
  double f19 = 0, f20 = 0, f21 = 0, f22 = 0, f23 = 0, f24 = 0, f25 = 0, f26 = 0, f27 = 0;
  double f28 = 0, f29 = 0, f30 = 0, f31 = 0;
  [[maybe_unused]] uint32_t w0 = 0, w1 = 0, w2 = 0, w3 = 0, w4 = 0, w5 = 0, w6 = 0, w7 = 0;
  [[maybe_unused]] uint32_t w8 = 0, w9 = 0, w10 = 0, w11 = 0, w12 = 0, w13 = 0, w14 = 0;
  [[maybe_unused]] uint32_t w15 = 0, w16 = 0, w17 = 0, w18 = 0, w19 = 0, w20 = 0, w21 = 0;
  [[maybe_unused]] uint32_t w22 = 0, w23 = 0, w24 = 0, w25 = 0, w26 = 0, w27 = 0, w28 = 0;
  [[maybe_unused]] uint32_t w29 = 0, w30 = 0, w31 = 0;

  // The input channels by +100 (the stereo flag); the caller's word at
  // sp + 20 the core; the inputs and the output channels' pointers kept in
  // the frame.
  const schema::ReverbInputs in(inputs);
  const schema::ReverbOutputs out(outputs);
  r30 = core;
  r11 = schema::ReverbCore(r30).stereo();
  S32(r1 + 17908, r30);
  if (int32_t(r11) == 1) {
    r11 = in.left();
    r29 = r11;
  } else if (int32_t(r11) == 2) {
    r11 = in.right();
    r29 = r11;
  } else {
    r11 = in.left();
    r29 = in.right();
  }
  S32(r1 + 148, r11);
  S32(r1 + 144, r29);
  S32(r1 + 316, out.front_left());
  S32(r1 + 308, out.front_right());
  S32(r1 + 300, out.back_left());
  S32(r1 + 292, out.back_right());

  // The first channel's early chain (the core's +104, +0x200A8, +0x200F0,
  // +0x2091C, +0x20B34, +0x22B60, +0x22F78, +0x23790; the buffers in the
  // frame, two of them 128-byte aligned).
  ReverbCrossfadeDelay(core64 + 104, r11, r1 + 7664, r1);
  ReverbLowPass(r30 + 131072 + 168, r1 + 7664, r1 + 9840, 256);
  ReverbDelay512(r30 + 131072 + 240, r1 + 9840, r1 + 1440, r1 + 5600);
  ReverbAllPass128(r30 + 131072 + 2332, r1 + 1440);
  r31 = (r1 + 16559) & 0xFFFFFF80u;
  ReverbDelay2048(r30 + 131072 + 2868, r1 + 1440, r31, r1 + 12016);
  ReverbAllPass256(r30 + 131072 + 11104, r31);
  ReverbAllPass512To(r30 + 131072 + 12152, r31, r1 + 400);
  r5 = (r1 + 15391) & 0xFFFFFF80u;
  r6 = ((r1 + 14223) & 0xFFFFFF80u) + 8;
  S32(r1 + 220, r5);
  S32(r1 + 216, r6);
  ReverbDelay1024(r30 + 131072 + 14224, r1 + 400, r5, r6);

  // The second channel's (the core's +0x10088, +0x200C8, +0x247B8, +0x24FE4,
  // +0x251FC, +0x27228, +0x27640, +0x27E58).
  ReverbCrossfadeDelay(core64 + 65536 + 136, r29, r1 + 7664, r1);
  ReverbLowPass(r30 + 131072 + 200, r1 + 7664, r1 + 9840, 256);
  ReverbDelay512(r30 + 131072 + 18360, r1 + 9840, r1 + 2480, r1 + 400);
  ReverbAllPass128(r30 + 131072 + 20452, r1 + 2480);
  ReverbDelay2048(r30 + 131072 + 20988, r1 + 2480, r1 + 4560, r1 + 13056);
  ReverbAllPass256(r30 + 131072 + 29224, r1 + 4560);
  ReverbAllPass512To(r30 + 131072 + 30272, r1 + 4560, r1 + 3520);
  r5 = (r1 + 9967) & 0xFFFFFF80u;
  r6 = ((r1 + 7791) & 0xFFFFFF80u) + 8;
  S32(r1 + 208, r5);
  S32(r1 + 212, r6);
  S32(r1 + 204, r5);
  ReverbDelay1024(r30 + 131072 + 32344, r1 + 3520, r5, r6);

  // The two chains' taps mixed, eight frames a pass (32 passes), by the
  // gains at +0x247B0, +0x200EC, +0x247B4 and +0x200E8, then x +96, into
  // the buffers at 6640, 3520 and the others (the original's address
  // arithmetic and spills as it does them).
  r11 = 0x00020000u;
  w0 = L32(schema::ReverbCore(r30).chain_mix_level_address()); f0 = ToDouble(w0);
  r10 = 0x00020000u;
  r11 = r11 | 18352u;
  r10 = r10 | 236u;
  r9 = 0x00020000u;
  r8 = 0x00020000u;
  r9 = r9 | 18356u;
  w13 = L32(r30 + r11); f13 = ToDouble(w13);
  r11 = r1 + 4560u;
  w12 = L32(r30 + r10); f12 = ToDouble(w12);
  r10 = r1 + 1440u;
  r11 = r11 - r31;
  r8 = r8 | 232u;
  w11 = L32(r30 + r9); f11 = ToDouble(w11);
  r9 = r1 + 400u;
  r7 = r1 + 2480u;
  r5 = r1 + 5604u;
  S32(r1 + 140, r11);
  r11 = r10 - r31;
  w10 = L32(r30 + r8); f10 = ToDouble(w10);
  r8 = r1 + 2484u;
  r7 = r7 - r31;
  r6 = r1 + 5600u;
  r22 = r31 + 4u;
  S32(r1 + 120, r11);
  r11 = r9 - r31;
  r4 = r1 + 4564u;
  S32(r1 + 152, r7);
  r7 = r6 - r31;
  r3 = r1 + 1444u;
  r30 = r1 + 404u;
  S32(r1 + 160, r22);
  S32(r1 + 188, r11);
  r11 = r8 - r31;
  r29 = r1 + 2488u;
  r28 = r1 + 5608u;
  S32(r1 + 112, r7);
  r27 = r1 + 4568u;
  r26 = r1 + 1448u;
  S32(r1 + 100, r11);
  r11 = r5 - r31;
  r25 = r1 + 408u;
  r24 = r1 + 2492u;
  r23 = r1 + 5612u;
  S32(r1 + 196, r11);
  r11 = r4 - r31;
  S32(r1 + 156, r11);
  r11 = r3 - r31;
  r10 = r1 + 1452u;
  r9 = r1 + 6664u;
  r8 = r1 + 3544u;
  r7 = r1 + 2500u;
  S32(r1 + 180, r11);
  r11 = r30 - r31;
  S32(r1 + 80, r10);
  r10 = r1 + 412u;
  r6 = r1 + 5620u;
  r5 = r1 + 4580u;
  r4 = r1 + 1460u;
  S32(r1 + 200, r11);
  r11 = r29 - r31;
  S32(r1 + 84, r10);
  r10 = r1 + 2496u;
  r3 = r1 + 420u;
  r30 = r1 + 2504u;
  r29 = r1 + 5624u;
  S32(r1 + 172, r11);
  r11 = r28 - r31;
  S32(r1 + 96, r10);
  r10 = r1 + 5616u;
  r28 = r1 + 4584u;
  r22 = r1 + 3524u;
  r21 = r1 + 6648u;
  S32(r1 + 176, r11);
  r11 = r27 - r31;
  S32(r1 + 92, r10);
  r10 = r1 + 4576u;
  r27 = r1 + 1464u;
  r20 = r1 + 3528u;
  r19 = r1 + 6652u;
  S32(r1 + 136, r11);
  r11 = r26 - r31;
  S32(r1 + 88, r10);
  r10 = r1 + 1456u;
  r26 = r1 + 424u;
  r18 = r1 + 3532u;
  r17 = r1 + 6656u;
  S32(r1 + 164, r11);
  r11 = r25 - r31;
  S32(r1 + 104, r10);
  r10 = r1 + 416u;
  r25 = r1 + 6640u;
  r16 = r1 + 3536u;
  r15 = r1 + 6660u;
  S32(r1 + 192, r11);
  r11 = r24 - r31;
  r24 = r1 + 3520u;
  r14 = r1 + 3540u;
  r7 = r7 - r31;
  r6 = r6 - r31;
  S32(r1 + 184, r11);
  r11 = r23 - r31;
  r23 = r1 + 6644u;
  S32(r1 + 128, r11);
  r11 = r1 + 4572u;
  r11 = r11 - r31;
  S32(r1 + 168, r11);
  r11 = L32(r1 + 80);
  S32(r1 + 80, r9);
  r11 = r11 - r31;
  S32(r1 + 124, r11);
  r11 = L32(r1 + 84);
  S32(r1 + 84, r8);
  r8 = r10 - r31;
  r11 = r11 - r31;
  S32(r1 + 116, r11);
  r11 = L32(r1 + 96);
  r11 = r11 - r31;
  S32(r1 + 132, r11);
  r11 = L32(r1 + 92);
  r11 = r11 - r31;
  S32(r1 + 92, r11);
  r11 = L32(r1 + 88);
  r11 = r11 - r31;
  S32(r1 + 96, r11);
  r11 = L32(r1 + 104);
  r9 = r11 - r31;
  r11 = r15 - r31;
  r5 = r5 - r31;
  r4 = r4 - r31;
  r3 = r3 - r31;
  r30 = r30 - r31;
  S32(r1 + 88, r11);
  r11 = r14 - r31;
  r29 = r29 - r31;
  r28 = r28 - r31;
  r27 = r27 - r31;
  r26 = r26 - r31;
  S32(r1 + 104, r11);
  r25 = r25 - r31;
  r11 = L32(r1 + 80);
  r24 = r24 - r31;
  r23 = r23 - r31;
  r11 = r11 - r31;
  r22 = r22 - r31;
  r21 = r21 - r31;
  r20 = r20 - r31;
  r19 = r19 - r31;
  S32(r1 + 80, r11);
  r18 = r18 - r31;
  r11 = L32(r1 + 84);
  r17 = r17 - r31;
  r16 = r16 - r31;
  r11 = r11 - r31;
  r10 = 0u;
  S32(r1 + 84, r11);
  r11 = L32(r1 + 160);
  do {
    r31 = r1 + 4560u;
    r15 = L32(r1 + 140);
    r14 = L32(r1 + 152);
    w9 = L32(r11 - 4); f9 = ToDouble(w9);
    f9 = Round(f9 * f12);
    w7 = L32(r11 + 4); f7 = ToDouble(w7);
    w5 = L32(r11 + 8); f5 = ToDouble(w5);
    f7 = Round(f7 * f12);
    f5 = Round(f5 * f12);
    w4 = L32(r10 + r31); f4 = ToDouble(w4);
    r31 = L32(r1 + 136);
    w8 = L32(r15 + r11); f8 = ToDouble(w8);
    r15 = L32(r1 + 156);
    w2 = L32(r14 + r11); f2 = ToDouble(w2);
    r14 = L32(r1 + 112);
    f4 = Round(f4 * f11);
    f8 = Round(f8 * f11);
    w3 = L32(r31 + r11); f3 = ToDouble(w3);
    r31 = r1 + 2480u;
    w6 = L32(r15 + r11); f6 = ToDouble(w6);
    r15 = r1 + 1440u;
    f6 = Round(f6 * f11);
    w1 = L32(r14 + r11); f1 = ToDouble(w1);
    f3 = Round(f3 * f11);
    r14 = L32(r1 + 120);
    f2 = Fma(f2, f13, f1);
    w1 = L32(r11); f1 = ToDouble(w1);
    w30 = L32(r10 + r31); f30 = ToDouble(w30);
    r31 = L32(r1 + 100);
    w29 = L32(r10 + r15); f29 = ToDouble(w29);
    r15 = r1 + 400u;
    f9 = Fma(f30, f13, f9);
    f4 = Fma(f29, f10, f4);
    w31 = L32(r14 + r11); f31 = ToDouble(w31);
    r14 = L32(r1 + 188);
    f8 = Fma(f31, f10, f8);
    w28 = L32(r31 + r11); f28 = ToDouble(w28);
    r31 = L32(r1 + 180);
    f7 = Fma(f28, f13, f7);
    w31 = L32(r14 + r11); f31 = ToDouble(w31);
    r14 = L32(r1 + 196);
    w27 = L32(r31 + r11); f27 = ToDouble(w27);
    r31 = L32(r1 + 172);
    f6 = Fma(f27, f10, f6);
    w27 = L32(r10 + r15); f27 = ToDouble(w27);
    r15 = L32(r1 + 200);
    f2 = Fma(f1, f12, f2);
    f4 = Round(f4 + f27);
    w29 = L32(r14 + r11); f29 = ToDouble(w29);
    f8 = Round(f8 + f31);
    w26 = L32(r31 + r11); f26 = ToDouble(w26);
    r31 = L32(r1 + 164);
    f5 = Fma(f26, f13, f5);
    r14 = L32(r1 + 184);
    f7 = Round(f7 + f29);
    w30 = L32(r31 + r11); f30 = ToDouble(w30);
    r31 = r1 + 5600u;
    f3 = Fma(f30, f10, f3);
    w30 = L32(r15 + r11); f30 = ToDouble(w30);
    r15 = L32(r1 + 176);
    w27 = L32(r14 + r11); f27 = ToDouble(w27);
    f6 = Round(f6 + f30);
    w28 = L32(r10 + r31); f28 = ToDouble(w28);
    r31 = r1 + 6640u;
    f9 = Round(f9 + f28);
    w26 = L32(r15 + r11); f26 = ToDouble(w26);
    r15 = L32(r1 + 192);
    f5 = Round(f5 + f26);
    w28 = L32(r15 + r11); f28 = ToDouble(w28);
    r15 = r1 + 3520u;
    f3 = Round(f3 + f28);
    f9 = Round(f9 * f0);
    SF(r10 + r31, f9);
    f9 = Round(f4 * f0);
    SF(r10 + r15, f9);
    f9 = Round(f2 * f0);
    SF(r25 + r11, f9);
    f9 = Round(f8 * f0);
    SF(r24 + r11, f9);
    f9 = Round(f7 * f0);
    SF(r23 + r11, f9);
    r31 = L32(r1 + 168);
    f9 = Round(f6 * f0);
    SF(r22 + r11, f9);
    f9 = Round(f5 * f0);
    SF(r21 + r11, f9);
    f9 = Round(f3 * f0);
    SF(r20 + r11, f9);
    r10 = r10 + 32u;
    w9 = L32(r11 + 12); f9 = ToDouble(w9);
    w8 = L32(r31 + r11); f8 = ToDouble(w8);
    r31 = L32(r1 + 96);
    f9 = Round(f9 * f12);
    w7 = L32(r11 + 16); f7 = ToDouble(w7);
    f8 = Round(f8 * f11);
    w5 = L32(r11 + 20); f5 = ToDouble(w5);
    f7 = Round(f7 * f12);
    w4 = L32(r5 + r11); f4 = ToDouble(w4);
    f5 = Round(f5 * f12);
    w30 = L32(r9 + r11); f30 = ToDouble(w30);
    w6 = L32(r31 + r11); f6 = ToDouble(w6);
    r31 = L32(r1 + 124);
    f6 = Round(f6 * f11);
    w29 = L32(r7 + r11); f29 = ToDouble(w29);
    f4 = Round(f4 * f11);
    w3 = L32(r11 + 24); f3 = ToDouble(w3);
    f3 = Round(f3 * f12);
    w28 = L32(r4 + r11); f28 = ToDouble(w28);
    w2 = L32(r28 + r11); f2 = ToDouble(w2);
    w1 = L32(r31 + r11); f1 = ToDouble(w1);
    r31 = L32(r1 + 132);
    f9 = Fma(f27, f13, f9);
    w26 = L32(r30 + r11); f26 = ToDouble(w26);
    f8 = Fma(f1, f10, f8);
    w25 = L32(r27 + r11); f25 = ToDouble(w25);
    f2 = Round(f2 * f11);
    w23 = L32(r26 + r11); f23 = ToDouble(w23);
    f5 = Fma(f29, f13, f5);
    w29 = L32(r3 + r11); f29 = ToDouble(w29);
    w31 = L32(r31 + r11); f31 = ToDouble(w31);
    r31 = L32(r1 + 128);
    f7 = Fma(f31, f13, f7);
    w31 = L32(r8 + r11); f31 = ToDouble(w31);
    f6 = Fma(f30, f10, f6);
    w30 = L32(r6 + r11); f30 = ToDouble(w30);
    f4 = Fma(f28, f10, f4);
    w28 = L32(r29 + r11); f28 = ToDouble(w28);
    f3 = Fma(f26, f13, f3);
    w24 = L32(r31 + r11); f24 = ToDouble(w24);
    r31 = L32(r1 + 116);
    f9 = Round(f9 + f24);
    f2 = Fma(f25, f10, f2);
    f5 = Round(f5 + f30);
    w27 = L32(r31 + r11); f27 = ToDouble(w27);
    r31 = L32(r1 + 92);
    f8 = Round(f8 + f27);
    f6 = Round(f6 + f31);
    f4 = Round(f4 + f29);
    f3 = Round(f3 + f28);
    w1 = L32(r31 + r11); f1 = ToDouble(w1);
    r31 = L32(r1 + 88);
    f7 = Round(f7 + f1);
    f9 = Round(f9 * f0);
    SF(r19 + r11, f9);
    f2 = Round(f2 + f23);
    f9 = Round(f8 * f0);
    SF(r18 + r11, f9);
    f9 = Round(f7 * f0);
    SF(r17 + r11, f9);
    f9 = Round(f6 * f0);
    SF(r16 + r11, f9);
    f9 = Round(f5 * f0);
    SF(r31 + r11, f9);
    r31 = L32(r1 + 104);
    f9 = Round(f4 * f0);
    SF(r31 + r11, f9);
    r31 = L32(r1 + 80);
    f9 = Round(f3 * f0);
    SF(r31 + r11, f9);
    r31 = L32(r1 + 84);
    f9 = Round(f2 * f0);
    SF(r31 + r11, f9);
    r11 = r11 + 32u;
  } while (int32_t(r10) < 1024);

  // The frame-at-a-time network (256 frames): the core's filters, delay
  // lines and all-passes from +0x30000 on, read through the addresses the
  // original keeps in its frame.
  r11 = L32(r1 + 17908);
  r31 = L32(r1 + 17908);
  r10 = r11 + 196608u;
  r10 = r10 - 29064u;
  S32(r1 + 152, r10);
  r10 = r11 + 196608u;
  r11 = r11 + 196608u;
  r10 = r10 - 26992u;
  r11 = r11 - 24920u;
  S32(r1 + 136, r10);
  S32(r1 + 344, r11);
  r11 = 0x00020000u;
  r11 = r11 | 38556u;
  S32(r1 + 116, r11);
  r11 = 0x00020000u;
  r11 = r11 | 40624u;
  S32(r1 + 128, r11);
  r11 = 0x00020000u;
  r11 = r11 | 40656u;
  S32(r1 + 132, r11);
  r11 = 0x00020000u;
  r11 = r11 | 40676u;
  S32(r1 + 124, r11);
  r11 = 0u;
  S32(r1 + 100, r11);
  r11 = r31 + 196608u;
  r11 = r11 - 29052u;
  S32(r1 + 192, r11);
  r17 = L32(r1 + 152);
  r3 = r17 + 16u;
  r11 = L32(r1 + 116);
  r11 = r31 + r11;
  S32(r1 + 176, r11);
  r11 = L32(r1 + 128);
  r11 = r31 + r11;
  S32(r1 + 200, r11);
  r11 = L32(r1 + 132);
  r11 = r31 + r11;
  S32(r1 + 196, r11);
  r11 = L32(r1 + 124);
  r11 = r31 + r11;
  S32(r1 + 188, r11);
  r11 = r31 + 196608u;
  r11 = r11 - 24828u;
  S32(r1 + 164, r11);
  r11 = r31 + 196608u;
  r11 = r11 - 8412u;
  S32(r1 + 172, r11);
  r11 = r31 + 196608u;
  r11 = r11 - 24816u;
  S32(r1 + 132, r11);
  r11 = r31 + 196608u;
  r11 = r11 - 8384u;
  S32(r1 + 180, r11);
  r11 = r31 + 196608u;
  r11 = r11 - 6312u;
  S32(r1 + 348, r11);
  r11 = r31 + 196608u;
  r11 = r11 - 4244u;
  S32(r1 + 244, r11);
  r11 = r31 + 196608u;
  r11 = r11 - 4212u;
  S32(r1 + 232, r11);
  r11 = r31 + 196608u;
  r11 = r11 - 4192u;
  S32(r1 + 356, r11);
  r11 = r31 + 196608u;
  r11 = r11 - 4160u;
  S32(r1 + 240, r11);
  r11 = r31 + 196608u;
  r11 = r11 + 12256u;
  S32(r1 + 340, r11);
  r11 = std::rotl(r10, 0);
  r30 = r11 + 16u;
  r11 = r31 + 196608u;
  r11 = r11 - 4148u;
  S32(r1 + 124, r11);
  r11 = r31 + 196608u;
  r11 = r11 + 12284u;
  S32(r1 + 248, r11);
  r11 = r31 + 196608u;
  r11 = r11 + 20504u;
  r10 = r31 + 196608u;
  r9 = r31 + 196608u;
  r10 = r10 - 8396u;
  r26 = r31 + 196608u;
  S32(r1 + 372, r11);
  r11 = r31 + 196608u;
  r29 = r10 + 16u;
  r11 = r11 + 28720u;
  S32(r1 + 304, r10);
  r25 = r31 + 196608u;
  r10 = r31 + 262144u;
  r24 = r31 + 262144u;
  r9 = r9 - 6324u;
  S32(r1 + 256, r11);
  r11 = r31 + 262144u;
  r8 = r31 + 196608u;
  r11 = r11 - 28600u;
  r10 = r10 + 168u;
  r26 = r26 + 12272u;
  S32(r1 + 360, r9);
  r25 = r25 + 28708u;
  r24 = r24 - 28612u;
  S32(r1 + 224, r11);
  r11 = r31 + 262144u;
  r8 = r8 - 24836u;
  S32(r1 + 140, r10);
  r11 = r11 - 24484u;
  S32(r1 + 320, r26);
  r7 = r31 + 196608u;
  S32(r1 + 376, r25);
  r6 = r31 + 196608u;
  S32(r1 + 332, r24);
  r22 = r31 + 196608u;
  r21 = r31 + 196608u;
  S32(r1 + 264, r11);
  r11 = r31 + 262144u;
  r5 = r31 + 196608u;
  r11 = r11 - 8072u;
  r4 = r31 + 262144u;
  r20 = r31 + 196608u;
  r7 = r7 - 24896u;
  r6 = r6 - 4228u;
  S32(r1 + 128, r11);
  r11 = r31 + 262144u;
  r22 = r22 - 24864u;
  r11 = r11 - 8036u;
  r21 = r21 - 4196u;
  r5 = r5 - 4168u;
  r28 = r9 + 16u;
  r4 = r4 - 24492u;
  S32(r1 + 324, r11);
  r11 = r31 + 262144u;
  r20 = r20 + 20488u;
  r11 = r11 + 184u;
  S32(r1 + 272, r11);
  r11 = r31 + 262144u;
  r11 = r11 + 8400u;
  S32(r1 + 328, r11);
  r11 = r31 + 262144u;
  r11 = r11 + 16616u;
  S32(r1 + 280, r11);
  r11 = r31 + 262144u;
  r11 = r11 + 20732u;
  S32(r1 + 336, r11);
  r11 = r31 + 327680u;
  r11 = r11 - 28392u;
  S32(r1 + 116, r11);
  r11 = r31 + 262144u;
  r11 = r11 + 20744u;
  S32(r1 + 168, r11);
  r11 = r31 + 262144u;
  r11 = r11 - 24472u;
  S32(r1 + 184, r11);
  r11 = r31 + 196608u;
  r11 = r11 - 8420u;
  S32(r1 + 352, r11);
  r11 = r31 + 196608u;
  r11 = r11 - 4252u;
  S32(r1 + 312, r11);
  r11 = r8 + 24u;
  r23 = r31 + 262144u;
  r19 = L32(r1 + 208);
  r10 = r31 + 262144u;
  r23 = r23 + 20724u;
  r10 = r10 - 8076u;
  r9 = r31 + 262144u;
  r18 = 256u;
  r9 = r9 + 16604u;
  S32(r1 + 80, r23);
  r23 = r31 + 327680u;
  S32(r1 + 236, r10);
  r10 = r31 + 262144u;
  r23 = r23 - 28396u;
  r10 = r10 - 8048u;
  S32(r1 + 120, r18);
  S32(r1 + 84, r9);
  r27 = r20 + 20u;
  r9 = r4 + 24u;
  r26 = r26 + 16u;
  S32(r1 + 276, r23);
  r23 = 0u;
  S32(r1 + 156, r10);
  r10 = r31 + 262144u;
  r25 = r25 + 16u;
  r10 = r10 + 8388u;
  r24 = r24 + 16u;
  S32(r1 + 112, r23);
  r23 = L32(r1 + 204);
  r16 = r23 - r19;
  S32(r1 + 160, r10);
  r10 = r31 + 196608u;
  r10 = r10 + 12248u;
  S32(r1 + 96, r16);
  r16 = L32(r1 + 220);
  r16 = r16 - r19;
  S32(r1 + 368, r10);
  r10 = r5 + 24u;
  S32(r1 + 104, r16);
  r16 = L32(r1 + 216);
  r16 = r16 - r19;
  S32(r1 + 88, r16);
  r16 = L32(r1 + 212);
  r19 = r16 - r19;
  r16 = 0x82000000u;
  S32(r1 + 204, r19);
  r19 = 0x82000000u;
  w0 = L32(r16 + 3124); f0 = ToDouble(w0);
  S32(r1 + 296, w0);
  w18 = L32(r19 + 8680); f18 = ToDouble(w18);
  for (bool first = true;; first = false) {
    if (!first) {
      r18 = L32(r1 + 120);
    }
    r19 = L32(r1 + 100);
    r19 = r19 & 0x1Fu;
    if (r19 == 0) {  // a cache hint on the inputs every 32 frames (nothing else)
      r19 = L32(r1 + 148);
      r19 = L32(r1 + 144);
    }
    r19 = L32(r1 + 116);
    w8 = L32(r17 + 8); f8 = ToDouble(w8);
    r15 = L32(r1 + 168);
    w15 = L32(r17 + 4); f15 = ToDouble(w15);
    r18 = L32(r17);
    r17 = r1 + 6640u;
    r16 = r1 + 3520u;
    r14 = r1 + 12016u;
    w13 = L32(r19); f13 = ToDouble(w13);
    r19 = L32(r1 + 128);
    w0 = L32(r15); f0 = ToDouble(w0);
    r15 = L32(r1 + 184);
    w12 = L32(r19); f12 = ToDouble(w12);
    r19 = L32(r1 + 132);
    w11 = L32(r15); f11 = ToDouble(w11);
    r15 = L32(r1 + 192);
    w5 = L32(r19); f5 = ToDouble(w5);
    r19 = L32(r1 + 204);
    w7 = L32(r15); f7 = ToDouble(w7);
    r15 = L32(r1 + 176);
    r19 = r19 + r23;
    w31 = L32(r15); f31 = ToDouble(w31);
    r15 = L32(r1 + 112);
    S32(r1 + 92, r19);
    r19 = L32(r1 + 124);
    w4 = L32(r19); f4 = ToDouble(w4);
    r19 = L32(r3);
    r19 = r19 + 2u;
    r19 = std::rotl(r19, 2) & 0xFFFFFFFCu;
    S32(r1 + 288, r19);
    r19 = r15;
    w10 = L32(r19 + r17); f10 = ToDouble(w10);
    r17 = r1 + 13056u;
    w9 = L32(r19 + r16); f9 = ToDouble(w9);
    r19 = L32(r1 + 200);
    f6 = Round(f10 + f0);
    f9 = Round(f9 + f11);
    w30 = L32(r19); f30 = ToDouble(w30);
    r19 = L32(r1 + 196);
    w29 = L32(r19); f29 = ToDouble(w29);
    r19 = L32(r1 + 188);
    w28 = L32(r19); f28 = ToDouble(w28);
    r19 = L32(r1 + 164);
    w27 = L32(r19); f27 = ToDouble(w27);
    r19 = L32(r1 + 172);
    w3 = L32(r19); f3 = ToDouble(w3);
    r19 = L32(r1 + 180);
    w26 = L32(r19); f26 = ToDouble(w26);
    r19 = L32(r1 + 348);
    w25 = L32(r19); f25 = ToDouble(w25);
    r19 = L32(r1 + 244);
    w24 = L32(r19); f24 = ToDouble(w24);
    r19 = L32(r1 + 232);
    w23 = L32(r19); f23 = ToDouble(w23);
    r19 = L32(r1 + 356);
    w22 = L32(r19); f22 = ToDouble(w22);
    r19 = L32(r1 + 240);
    w21 = L32(r19); f21 = ToDouble(w21);
    r19 = L32(r1 + 340);
    w2 = L32(r19); f2 = ToDouble(w2);
    r19 = L32(r1 + 248);
    w20 = L32(r19); f20 = ToDouble(w20);
    r19 = L32(r1 + 372);
    w19 = L32(r19); f19 = ToDouble(w19);
    r19 = L32(r1 + 256);
    w0 = L32(r19); f0 = ToDouble(w0);
    r19 = L32(r1 + 224);
    S32(r1 + 228, w0);
    w0 = L32(r19); f0 = ToDouble(w0);
    r19 = L32(r1 + 264);
    S32(r1 + 364, w0);
    w11 = L32(r19); f11 = ToDouble(w11);
    r19 = L32(r1 + 324);
    w0 = L32(r19); f0 = ToDouble(w0);
    r19 = L32(r1 + 272);
    S32(r1 + 108, w0);
    w0 = L32(r19); f0 = ToDouble(w0);
    r19 = L32(r1 + 328);
    S32(r1 + 252, w0);
    w0 = L32(r19); f0 = ToDouble(w0);
    S32(r1 + 268, w0);
    r19 = L32(r1 + 280);
    f16 = Round(f9 + f4);
    r15 = L32(r1 + 96);
    f17 = Round(f6 + f5);
    w0 = L32(r19); f0 = ToDouble(w0);
    r19 = L32(r1 + 336);
    S32(r1 + 260, w0);
    w1 = L32(r15 + r17); f1 = ToDouble(w1);
    r17 = L32(r1 + 104);
    w10 = L32(r15 + r14); f10 = ToDouble(w10);
    w0 = L32(r19); f0 = ToDouble(w0);
    r19 = L32(r3);
    S32(r1 + 284, w0);
    f17 = Round(f17 * f18);
    r19 = r19 - r18;
    r18 = L32(r1 + 88);
    w14 = L32(r17 + r23); f14 = ToDouble(w14);
    r17 = L32(r1 + 152);
    r19 = r19 & 0x1FFu;
    f16 = Round(f16 * f18);
    r19 = r19 + 2u;
    w0 = L32(r18 + r23); f0 = ToDouble(w0);
    r18 = L32(r1 + 92);
    r19 = std::rotl(r19, 2) & 0xFFFFFFFCu;
    w6 = L32(r18); f6 = ToDouble(w6);
    r18 = L32(r1 + 288);
    w9 = L32(r19 + r3); f9 = ToDouble(w9);
    f8 = Fma(f8, f9, f13);
    f8 = Round(f8 + f12);
    f8 = Round(f8 + f14);
    SF(r18 + r3, f8);
    r19 = L32(r3);
    r19 = r19 + 1u;
    r19 = r19 & 0x1FFu;
    S32(r3, r19);
    f9 = Fma(f15, f8, f9);
    r19 = L32(r1 + 136);
    SF(r17 + 12, f9);
    r18 = L32(r30);
    f9 = Round(f10 + f31);
    r16 = L32(r19);
    w15 = L32(r19 + 8); f15 = ToDouble(w15);
    w14 = L32(r19 + 4); f14 = ToDouble(w14);
    r18 = r18 - r16;
    r18 = r18 & 0x1FFu;
    r16 = r18 + 2u;
    r18 = L32(r30);
    r18 = r18 + 2u;
    r16 = std::rotl(r16, 2) & 0xFFFFFFFCu;
    r18 = std::rotl(r18, 2) & 0xFFFFFFFCu;
    w8 = L32(r16 + r30); f8 = ToDouble(w8);
    f7 = Fma(f15, f8, f7);
    SF(r18 + r30, f7);
    r18 = L32(r30);
    r18 = r18 + 1u;
    r18 = r18 & 0x1FFu;
    S32(r30, r18);
    f8 = Fma(f7, f14, f8);
    SF(r19 + 12, f8);
    r19 = L32(r1 + 344);
    r18 = r19 + 12u;
    r16 = L32(r19);
    w8 = L32(r19 + 4); f8 = ToDouble(w8);
    r16 = r16 & 0x1u;
    w7 = L32(r18 + 4); f7 = ToDouble(w7);
    r16 = r16 + 4u;
    r16 = std::rotl(r16, 2) & 0xFFFFFFFCu;
    w31 = L32(r16 + r19); f31 = ToDouble(w31);
    S32(r18 + 8, w7);
    f8 = Fma(f31, f8, f9);
    SF(r18 + 4, f9);
    SF(r19 + 8, f8);
    r19 = L32(r7);
    w8 = L32(r7 + 8); f8 = ToDouble(w8);
    r18 = r19 & 0x1u;
    w7 = L32(r7 + 4); f7 = ToDouble(w7);
    r19 = r7 + 20u;
    w31 = L32(r7 + 12); f31 = ToDouble(w31);
    r18 = r18 + 6u;
    r18 = std::rotl(r18, 2) & 0xFFFFFFFCu;
    w15 = L32(r19 + 4); f15 = ToDouble(w15);
    w9 = L32(r18 + r7); f9 = ToDouble(w9);
    f12 = Round(f13 - f12);
    f8 = Fma(f8, f9, f30);
    SF(r19 + 4, f8);
    S32(r19 + 8, w15);
    r19 = r22 + 16u;
    w30 = L32(r23); f30 = ToDouble(w30);
    f7 = Round(f8 * f7);
    f9 = Fma(f9, f31, f7);
    SF(r7 + 16, f9);
    r18 = L32(r22);
    w9 = L32(r22 + 12); f9 = ToDouble(w9);
    w8 = L32(r19 + 4); f8 = ToDouble(w8);
    r18 = r18 & 0x1u;
    r18 = r18 + 5u;
    r18 = std::rotl(r18, 2) & 0xFFFFFFFCu;
    w7 = L32(r18 + r22); f7 = ToDouble(w7);
    f9 = Fma(f7, f9, f29);
    SF(r19 + 4, f9);
    S32(r19 + 8, w8);
    w8 = L32(r22 + 8); f8 = ToDouble(w8);
    f9 = Round(f9 * f8);
    SF(r22 + 4, f9);
    r19 = L32(r11);
    w7 = L32(r8 + 16); f7 = ToDouble(w7);
    r18 = L32(r8);
    w8 = L32(r8 + 4); f8 = ToDouble(w8);
    r16 = r19;
    r19 = r19 - r18;
    r18 = L32(r8 + 12);
    r19 = r19 & 0xFFFu;
    r18 = r16 - r18;
    r16 = r19 + 2u;
    r19 = r18 & 0xFFFu;
    r18 = std::rotl(r16, 2) & 0xFFFFFFFCu;
    r19 = r19 + 2u;
    r19 = std::rotl(r19, 2) & 0xFFFFFFFCu;
    w9 = L32(r18 + r11); f9 = ToDouble(w9);
    f8 = Round(f9 * f8);
    w9 = L32(r1 + 296); f9 = ToDouble(w9);
    f31 = Round(f28 * f9);
    w13 = L32(r19 + r11); f13 = ToDouble(w13);
    f13 = Round(f13 * f7);
    SF(r8 + 20, f13);
    SF(r8 + 8, f8);
    r19 = L32(r11);
    r19 = r19 + 2u;
    r19 = std::rotl(r19, 2) & 0xFFFFFFFCu;
    SF(r19 + r11, f31);
    r19 = L32(r11);
    r19 = r19 + 1u;
    r19 = r19 & 0xFFFu;
    S32(r11, r19);
    r19 = L32(r1 + 352);
    r18 = L32(r19);
    w8 = L32(r19 + 4); f8 = ToDouble(w8);
    r18 = r18 & 0x1u;
    r18 = r18 + 4u;
    r18 = std::rotl(r18, 2) & 0xFFFFFFFCu;
    w13 = L32(r18 + r19); f13 = ToDouble(w13);
    f13 = Round(f13 * f8);
    SF(r19 + 8, f13);
    r19 = r19 + 12u;
    w13 = L32(r19 + 4); f13 = ToDouble(w13);
    S32(r19 + 8, w13);
    S32(r19 + 4, w27);
    r19 = L32(r1 + 304);
    r16 = L32(r29);
    r18 = r16;
    r14 = L32(r19);
    w8 = L32(r19 + 8); f8 = ToDouble(w8);
    w7 = L32(r19 + 4); f7 = ToDouble(w7);
    r16 = r16 - r14;
    r14 = r18 + 2u;
    r18 = r16 & 0x1FFu;
    r16 = std::rotl(r14, 2) & 0xFFFFFFFCu;
    r18 = r18 + 2u;
    r18 = std::rotl(r18, 2) & 0xFFFFFFFCu;
    w13 = L32(r18 + r29); f13 = ToDouble(w13);
    f12 = Fma(f8, f13, f12);
    f12 = Round(f12 + f30);
    SF(r16 + r29, f12);
    r18 = L32(r29);
    f13 = Fma(f12, f7, f13);
    r18 = r18 + 1u;
    f9 = Round(f22 * f9);
    r18 = r18 & 0x1FFu;
    S32(r29, r18);
    SF(r19 + 12, f13);
    r19 = L32(r1 + 360);
    r16 = L32(r28);
    r18 = r16;
    r14 = L32(r19);
    w12 = L32(r19 + 8); f12 = ToDouble(w12);
    w8 = L32(r19 + 4); f8 = ToDouble(w8);
    r16 = r16 - r14;
    r14 = r18 + 2u;
    r18 = r16 & 0x1FFu;
    r16 = std::rotl(r14, 2) & 0xFFFFFFFCu;
    r18 = r18 + 2u;
    r18 = std::rotl(r18, 2) & 0xFFFFFFFCu;
    w13 = L32(r18 + r28); f13 = ToDouble(w13);
    f12 = Fma(f12, f13, f26);
    SF(r16 + r28, f12);
    r18 = L32(r28);
    r18 = r18 + 1u;
    r18 = r18 & 0x1FFu;
    S32(r28, r18);
    f12 = Fma(f12, f8, f13);
    SF(r19 + 12, f12);
    r19 = L32(r1 + 312);
    f13 = Round(f1 + f25);
    r18 = r19 + 12u;
    r16 = L32(r19);
    w12 = L32(r19 + 4); f12 = ToDouble(w12);
    r16 = r16 & 0x1u;
    w8 = L32(r18 + 4); f8 = ToDouble(w8);
    r16 = r16 + 4u;
    r16 = std::rotl(r16, 2) & 0xFFFFFFFCu;
    w7 = L32(r16 + r19); f7 = ToDouble(w7);
    SF(r18 + 4, f13);
    f12 = Fma(f7, f12, f13);
    S32(r18 + 8, w8);
    SF(r19 + 8, f12);
    r19 = L32(r6);
    w8 = L32(r6 + 12); f8 = ToDouble(w8);
    r18 = r19 & 0x1u;
    w12 = L32(r6 + 8); f12 = ToDouble(w12);
    r19 = r6 + 20u;
    w7 = L32(r6 + 4); f7 = ToDouble(w7);
    r18 = r18 + 6u;
    r18 = std::rotl(r18, 2) & 0xFFFFFFFCu;
    w31 = L32(r19 + 4); f31 = ToDouble(w31);
    w13 = L32(r18 + r6); f13 = ToDouble(w13);
    f8 = Round(f13 * f8);
    S32(r19 + 8, w31);
    f13 = Fma(f13, f12, f24);
    SF(r19 + 4, f13);
    r19 = r21 + 16u;
    f13 = Fma(f7, f13, f8);
    SF(r6 + 16, f13);
    r18 = L32(r21);
    w13 = L32(r21 + 12); f13 = ToDouble(w13);
    w12 = L32(r19 + 4); f12 = ToDouble(w12);
    r18 = r18 & 0x1u;
    r18 = r18 + 5u;
    r18 = std::rotl(r18, 2) & 0xFFFFFFFCu;
    w8 = L32(r18 + r21); f8 = ToDouble(w8);
    f13 = Fma(f8, f13, f23);
    SF(r19 + 4, f13);
    S32(r19 + 8, w12);
    w12 = L32(r21 + 8); f12 = ToDouble(w12);
    f13 = Round(f12 * f13);
    SF(r21 + 4, f13);
    r19 = L32(r10);
    w8 = L32(r5 + 4); f8 = ToDouble(w8);
    r16 = L32(r5);
    w7 = L32(r5 + 16); f7 = ToDouble(w7);
    r14 = L32(r5 + 12);
    r18 = r19;
    r19 = r19 - r16;
    r16 = r18 - r14;
    r18 = r19 & 0xFFFu;
    r19 = r16 & 0xFFFu;
    r18 = r18 + 2u;
    r19 = r19 + 2u;
    r18 = std::rotl(r18, 2) & 0xFFFFFFFCu;
    r19 = std::rotl(r19, 2) & 0xFFFFFFFCu;
    w13 = L32(r18 + r10); f13 = ToDouble(w13);
    w12 = L32(r19 + r10); f12 = ToDouble(w12);
    f13 = Round(f8 * f13);
    SF(r5 + 8, f13);
    f13 = Round(f12 * f7);
    SF(r5 + 20, f13);
    r19 = L32(r10);
    f13 = Round(f0 + f20);
    r19 = r19 + 2u;
    r19 = std::rotl(r19, 2) & 0xFFFFFFFCu;
    SF(r19 + r10, f9);
    r19 = L32(r10);
    r19 = r19 + 1u;
    r19 = r19 & 0xFFFu;
    S32(r10, r19);
    r19 = L32(r1 + 368);
    r18 = L32(r19);
    w9 = L32(r19 + 4); f9 = ToDouble(w9);
    r18 = r18 & 0x1u;
    r18 = r18 + 4u;
    r18 = std::rotl(r18, 2) & 0xFFFFFFFCu;
    w12 = L32(r18 + r19); f12 = ToDouble(w12);
    f12 = Round(f12 * f9);
    SF(r19 + 8, f12);
    r19 = r19 + 12u;
    w12 = L32(r19 + 4); f12 = ToDouble(w12);
    S32(r19 + 8, w12);
    S32(r19 + 4, w21);
    r19 = L32(r1 + 320);
    r16 = L32(r26);
    r18 = r16;
    r14 = L32(r19);
    w9 = L32(r19 + 8); f9 = ToDouble(w9);
    w8 = L32(r19 + 4); f8 = ToDouble(w8);
    r16 = r16 - r14;
    r14 = r18 + 2u;
    r18 = r16 & 0x7FFu;
    r16 = std::rotl(r14, 2) & 0xFFFFFFFCu;
    r18 = r18 + 2u;
    r18 = std::rotl(r18, 2) & 0xFFFFFFFCu;
    w12 = L32(r18 + r26); f12 = ToDouble(w12);
    f9 = Fma(f12, f9, f6);
    f9 = Round(f9 + f2);
    f9 = Round(f9 + f3);
    SF(r16 + r26, f9);
    r18 = L32(r26);
    r18 = r18 + 1u;
    r18 = r18 & 0x7FFu;
    S32(r26, r18);
    f12 = Fma(f9, f8, f12);
    SF(r19 + 12, f12);
    r18 = L32(r27);
    r16 = L32(r20);
    w9 = L32(r20 + 12); f9 = ToDouble(w9);
    r19 = r18;
    w8 = L32(r20 + 4); f8 = ToDouble(w8);
    r18 = r18 - r16;
    w7 = L32(r20 + 8); f7 = ToDouble(w7);
    r16 = r19 + 2u;
    r19 = r18 & 0x7FFu;
    r18 = std::rotl(r16, 2) & 0xFFFFFFFCu;
    r19 = r19 + 2u;
    r19 = std::rotl(r19, 2) & 0xFFFFFFFCu;
    w12 = L32(r19 + r27); f12 = ToDouble(w12);
    f9 = Round(f12 * f9);
    f9 = Fma(f8, f13, f9);
    f13 = Fma(f12, f7, f13);
    SF(r18 + r27, f13);
    r19 = L32(r27);
    r19 = r19 + 1u;
    r19 = r19 & 0x7FFu;
    S32(r27, r19);
    SF(r20 + 16, f9);
    r16 = L32(r25);
    r19 = L32(r1 + 376);
    r14 = L32(r19);
    r18 = r16;
    w12 = L32(r19 + 8); f12 = ToDouble(w12);
    r16 = r16 - r14;
    w9 = L32(r19 + 4); f9 = ToDouble(w9);
    r14 = r18 + 2u;
    w8 = L32(r1 + 228); f8 = ToDouble(w8);
    r18 = r16 & 0x7FFu;
    r18 = r18 + 2u;
    r18 = std::rotl(r18, 2) & 0xFFFFFFFCu;
    w13 = L32(r18 + r25); f13 = ToDouble(w13);
    r18 = std::rotl(r14, 2) & 0xFFFFFFFCu;
    f12 = Fma(f13, f12, f19);
    SF(r18 + r25, f12);
    r18 = L32(r25);
    r18 = r18 + 1u;
    r18 = r18 & 0x7FFu;
    f13 = Fma(f12, f9, f13);
    w9 = L32(r1 + 364); f9 = ToDouble(w9);
    f10 = Round(f10 + f9);
    S32(r25, r18);
    SF(r19 + 12, f13);
    r18 = L32(r24);
    r19 = L32(r1 + 332);
    r18 = r18 + 2u;
    r14 = std::rotl(r18, 2) & 0xFFFFFFFCu;
    r18 = L32(r24);
    r16 = L32(r19);
    w12 = L32(r19 + 8); f12 = ToDouble(w12);
    w9 = L32(r19 + 4); f9 = ToDouble(w9);
    r18 = r18 - r16;
    r18 = r18 & 0x3FFu;
    r18 = r18 + 2u;
    r18 = std::rotl(r18, 2) & 0xFFFFFFFCu;
    w13 = L32(r18 + r24); f13 = ToDouble(w13);
    f12 = Fma(f13, f12, f0);
    f12 = Round(f12 + f8);
    SF(r14 + r24, f12);
    r18 = L32(r24);
    r18 = r18 + 1u;
    r18 = r18 & 0x3FFu;
    S32(r24, r18);
    f13 = Fma(f12, f9, f13);
    SF(r19 + 12, f13);
    r19 = L32(r9);
    r16 = L32(r4);
    w9 = L32(r4 + 4); f9 = ToDouble(w9);
    r18 = r19;
    r14 = L32(r4 + 12);
    r19 = r19 - r16;
    w8 = L32(r4 + 16); f8 = ToDouble(w8);
    r16 = r18 - r14;
    r18 = r19 & 0xFFFu;
    r19 = r16 & 0xFFFu;
    r18 = r18 + 2u;
    r19 = r19 + 2u;
    r18 = std::rotl(r18, 2) & 0xFFFFFFFCu;
    r19 = std::rotl(r19, 2) & 0xFFFFFFFCu;
    w13 = L32(r18 + r9); f13 = ToDouble(w13);
    w12 = L32(r19 + r9); f12 = ToDouble(w12);
    f13 = Round(f9 * f13);
    SF(r4 + 8, f13);
    f13 = Round(f8 * f12);
    SF(r4 + 20, f13);
    r19 = L32(r9);
    r19 = r19 + 2u;
    r19 = std::rotl(r19, 2) & 0xFFFFFFFCu;
    SF(r19 + r9, f10);
    r19 = L32(r9);
    r19 = r19 + 1u;
    r19 = r19 & 0xFFFu;
    S32(r9, r19);
    r19 = L32(r1 + 236);
    r18 = L32(r19);
    w13 = L32(r19 + 8); f13 = ToDouble(w13);
    w12 = L32(r19 + 12); f12 = ToDouble(w12);
    f13 = Round(f13 * f11);
    r16 = r18 & 0x1u;
    r18 = r19 + 16u;
    r16 = r16 + 5u;
    w10 = L32(r18 + 4); f10 = ToDouble(w10);
    r16 = std::rotl(r16, 2) & 0xFFFFFFFCu;
    w9 = L32(r16 + r19); f9 = ToDouble(w9);
    S32(r18 + 8, w10);
    f13 = Fma(f9, f12, f13);
    S32(r18 + 4, w11);
    SF(r19 + 4, f13);
    r19 = L32(r1 + 100);
    r19 = r19 & 0x1Fu;
    if (r19 == 0) {
      r19 = L32(r1 + 120);
      r19 = r19 + 128u;
      S32(r1 + 120, r19);
    }
    r19 = L32(r1 + 156);
    f11 = Round(f2 - f3);
    w13 = L32(r1 + 108); f13 = ToDouble(w13);
    f13 = Round(f6 + f13);
    r16 = L32(r19);
    w10 = L32(r19 + 8); f10 = ToDouble(w10);
    w9 = L32(r19 + 4); f9 = ToDouble(w9);
    r19 = r19 + 16u;
    r18 = L32(r19);
    r18 = r18 + 2u;
    r14 = std::rotl(r18, 2) & 0xFFFFFFFCu;
    r18 = L32(r19);
    r18 = r18 - r16;
    r18 = r18 & 0x7FFu;
    r18 = r18 + 2u;
    r18 = std::rotl(r18, 2) & 0xFFFFFFFCu;
    w12 = L32(r18 + r19); f12 = ToDouble(w12);
    f11 = Fma(f12, f10, f11);
    f0 = Round(f11 + f0);
    SF(r14 + r19, f0);
    r18 = L32(r19);
    r18 = r18 + 1u;
    r18 = r18 & 0x7FFu;
    S32(r19, r18);
    f0 = Fma(f0, f9, f12);
    r19 = L32(r1 + 156);
    r18 = L32(r1 + 140);
    SF(r19 + 12, f0);
    r19 = r18 + 20u;
    r16 = L32(r18);
    w11 = L32(r18 + 4); f11 = ToDouble(w11);
    w12 = L32(r18 + 12); f12 = ToDouble(w12);
    r14 = L32(r19);
    S32(r1 + 108, r16);
    r16 = r18;
    w10 = L32(r16 + 8); f10 = ToDouble(w10);
    r18 = L32(r1 + 108);
    r14 = r14 - r18;
    r18 = L32(r19);
    r18 = r18 + 2u;
    S32(r1 + 108, r18);
    r18 = r14 & 0x7FFu;
    r18 = r18 + 2u;
    r18 = std::rotl(r18, 2) & 0xFFFFFFFCu;
    w0 = L32(r18 + r19); f0 = ToDouble(w0);
    f12 = Round(f12 * f0);
    f0 = Fma(f0, f10, f13);
    f12 = Fma(f13, f11, f12);
    w11 = L32(r1 + 252); f11 = ToDouble(w11);
    r14 = L32(r1 + 108);
    r14 = std::rotl(r14, 2) & 0xFFFFFFFCu;
    SF(r14 + r19, f0);
    r18 = L32(r19);
    r18 = r18 + 1u;
    r18 = r18 & 0x7FFu;
    S32(r19, r18);
    SF(r16 + 16, f12);
    r18 = L32(r1 + 160);
    r19 = r18 + 16u;
    r14 = L32(r18);
    w13 = L32(r18 + 8); f13 = ToDouble(w13);
    w12 = L32(r18 + 4); f12 = ToDouble(w12);
    r16 = L32(r19);
    r18 = r16;
    r16 = r16 - r14;
    r14 = r18 + 2u;
    r18 = r16 & 0x7FFu;
    r16 = std::rotl(r14, 2) & 0xFFFFFFFCu;
    r18 = r18 + 2u;
    r18 = std::rotl(r18, 2) & 0xFFFFFFFCu;
    w0 = L32(r18 + r19); f0 = ToDouble(w0);
    f13 = Fma(f0, f13, f11);
    SF(r16 + r19, f13);
    r18 = L32(r19);
    r18 = r18 + 1u;
    r18 = r18 & 0x7FFu;
    S32(r19, r18);
    f0 = Fma(f12, f13, f0);
    r19 = L32(r1 + 160);
    r18 = L32(r1 + 84);
    SF(r19 + 12, f0);
    r19 = r18 + 16u;
    r14 = L32(r18);
    w12 = L32(r18 + 4); f12 = ToDouble(w12);
    r15 = r15 + 4u;
    w13 = L32(r18 + 8); f13 = ToDouble(w13);
    w0 = L32(r1 + 260); f0 = ToDouble(w0);
    f11 = Round(f1 + f0);
    w10 = L32(r1 + 268); f10 = ToDouble(w10);
    r16 = L32(r19);
    SF(r23, f16);
    S32(r1 + 96, r15);
    r18 = r16 - r14;
    r14 = L32(r1 + 104);
    r16 = r16 + 2u;
    r15 = L32(r1 + 100);
    r18 = r18 & 0x3FFu;
    r16 = std::rotl(r16, 2) & 0xFFFFFFFCu;
    r18 = r18 + 2u;
    SF(r14 + r23, f17);
    r14 = L32(r1 + 88);
    r18 = std::rotl(r18, 2) & 0xFFFFFFFCu;
    r15 = r15 + 1u;
    S32(r14 + r23, w5);
    r14 = L32(r1 + 92);
    w0 = L32(r18 + r19); f0 = ToDouble(w0);
    r23 = r23 + 4u;
    f13 = Fma(f0, f13, f6);
    S32(r1 + 100, r15);
    S32(r14, w4);
    f13 = Round(f13 + f10);
    SF(r16 + r19, f13);
    r18 = L32(r19);
    r18 = r18 + 1u;
    r18 = r18 & 0x3FFu;
    S32(r19, r18);
    f0 = Fma(f12, f13, f0);
    r19 = L32(r1 + 84);
    r18 = L32(r1 + 80);
    SF(r19 + 12, f0);
    r19 = r18 + 24u;
    w12 = L32(r18 + 4); f12 = ToDouble(w12);
    r14 = L32(r18);
    w10 = L32(r18 + 16); f10 = ToDouble(w10);
    r18 = L32(r18 + 12);
    r16 = L32(r19);
    r15 = r16;
    r16 = r16 - r14;
    r18 = r15 - r18;
    r16 = r16 & 0xFFFu;
    r18 = r18 & 0xFFFu;
    r16 = r16 + 2u;
    r18 = r18 + 2u;
    r16 = std::rotl(r16, 2) & 0xFFFFFFFCu;
    r18 = std::rotl(r18, 2) & 0xFFFFFFFCu;
    w0 = L32(r16 + r19); f0 = ToDouble(w0);
    w13 = L32(r18 + r19); f13 = ToDouble(w13);
    r18 = L32(r1 + 80);
    f0 = Round(f0 * f12);
    SF(r18 + 8, f0);
    f0 = Round(f10 * f13);
    SF(r18 + 20, f0);
    r18 = L32(r19);
    w13 = L32(r1 + 284); f13 = ToDouble(w13);
    r18 = r18 + 2u;
    r18 = std::rotl(r18, 2) & 0xFFFFFFFCu;
    SF(r18 + r19, f11);
    r18 = L32(r19);
    r18 = r18 + 1u;
    r18 = r18 & 0xFFFu;
    S32(r19, r18);
    r19 = L32(r1 + 276);
    r18 = L32(r19);
    w0 = L32(r19 + 8); f0 = ToDouble(w0);
    w12 = L32(r19 + 12); f12 = ToDouble(w12);
    f0 = Round(f0 * f13);
    r16 = r18 & 0x1u;
    r18 = r19 + 16u;
    r16 = r16 + 5u;
    r16 = std::rotl(r16, 2) & 0xFFFFFFFCu;
    w11 = L32(r18 + 4); f11 = ToDouble(w11);
    w10 = L32(r16 + r19); f10 = ToDouble(w10);
    S32(r18 + 8, w11);
    f0 = Fma(f10, f12, f0);
    S32(r18 + 4, w13);
    SF(r19 + 4, f0);
    r19 = L32(r1 + 112);
    r19 = r19 + 4u;
    const bool more = int32_t(r19) < 1024;
    S32(r1 + 112, r19);
    if (!more) {
      break;
    }
  }


  // Four 512-entry all-passes in place (+0x49130, +0x49948, +0x4A160,
  // +0x4A978) and the two crossfading 256-entry delay lines (+0x4B190 and
  // +0x4B5B0), each to its input less 8.
  r27 = L32(r1 + 220);
  r3 = r31 + 327680u;
  r4 = r27;
  r3 = r3 - 28368u;
  ReverbAllPass512(r3, r4);
  r3 = r31 + 327680u;
  r4 = r27;
  r3 = r3 - 26296u;
  ReverbAllPass512(r3, r4);
  r29 = L32(r1 + 208);
  r3 = r31 + 327680u;
  r4 = r29;
  r3 = r3 - 24224u;
  ReverbAllPass512(r3, r4);
  r3 = r31 + 327680u;
  r4 = r29;
  r3 = r3 - 22152u;
  ReverbAllPass512(r3, r4);
  r4 = L32(r1 + 216);
  r3 = r31 + 327680u;
  r30 = r4 - 8u;
  r3 = r3 - 20080u;
  r5 = r30;
  ReverbCrossfadeDelay256(r3, r4, r5, r1);
  r4 = L32(r1 + 212);
  r3 = r31 + 327680u;
  r28 = r4 - 8u;
  r3 = r3 - 19024u;
  r5 = r28;
  ReverbCrossfadeDelay256(r3, r4, r5, r1);

  // The outputs, eight frames a pass (32 passes): v0 the gain at +92 in
  // every lane, v13 the vector at 0x8264D540 less it, v12 twice it; the
  // first two outputs v13 x one buffer + v0 x another, the last two v12 x
  // the crossfaded lines' (in the original's order of loads and stores).
  // r3 as the original leaves it: its r30 (the word at 216 less 8) less its
  // r29 (the word at 208), in 64 bits.
  const uint64_t r30_64 = uint64_t(uint32_t(r30 + 8)) - 8;
  const uint64_t r29_64 = uint64_t(r29);
  Vec v0 = Lvlx(schema::ReverbCore(r31).gain_address());
  r11 = 0x8264D540u;
  r8 = L32(r1 + 144);
  r4 = r27 - r29;
  r6 = L32(r1 + 292);
  r7 = L32(r1 + 300);
  r31 = r28 - r29;
  r9 = L32(r1 + 148);
  v0 = Splat0(v0);
  const uint64_t r3_64 = r30_64 - r29_64;
  r3 = r30 - r29;
  r26 = r9 - r29;
  Vec v13 = Lvx(r11);
  r25 = r9 - r30;
  r10 = r30;
  r9 = L32(r1 + 316);
  r11 = r29 + 16;
  mode.Vector();
  v13 = Sub(v13, v0);
  r27 = r27 - r30;
  const Vec v12 = Add(v0, v0);
  r28 = r28 - r30;
  r29 = r8 - r29;
  r30 = r8 - r30;
  r8 = L32(r1 + 308);
  for (int pass = 0; pass < 32; pass++) {
    r24 = r11 - 16;
    Vec v11 = Lvx(r27 + r10);
    Vec v10 = Lvx(r4 + r11);
    v11 = Mul(v0, v11);
    Vec v9 = Lvx(r11);
    v10 = Mul(v0, v10);
    v9 = Mul(v0, v9);
    const Vec v7 = Lvx(r25 + r10);
    Vec v5 = Lvx(r10);
    r23 = r8 + 16;
    Vec v8 = Lvx(r24);
    v5 = Mul(v12, v5);
    v8 = Mul(v0, v8);
    Vec v3 = Lvx(r28 + r10);
    const Vec v1 = Lvx(r30 + r10);
    v3 = Mul(v12, v3);
    const Vec v6 = Lvx(r26 + r11);
    r24 = r9 + 16;
    Vec v4 = Lvx(r3 + r11);
    r22 = r7 + 16;
    Vec v2 = Lvx(r31 + r11);
    v4 = Mul(v12, v4);
    const Vec v31 = Lvx(r29 + r11);
    v2 = Mul(v12, v2);
    r21 = r6 + 16;
    v11 = Madd(v13, v7, v11);
    v10 = Madd(v13, v6, v10);
    r10 += 32;
    v9 = Madd(v13, v31, v9);
    r11 += 32;
    Stvx(r7, v5);
    r7 += 32;
    v8 = Madd(v13, v1, v8);
    Stvx(r6, v3);
    r6 += 32;
    Stvx(r22, v4);
    Stvx(r21, v2);
    Stvx(r9, v11);
    r9 += 32;
    Stvx(r24, v10);
    Stvx(r23, v9);
    Stvx(r8, v8);
    r8 += 32;
  }
  return r3_64;
}

}  // namespace

// The translated Process: reverb_native_core.cpp's reference and fallback.
uint64_t ReverbCoreProcessTranslated(uint64_t core64, uint32_t inputs, uint32_t outputs,
                                     uint32_t sp) {
  return Process(core64, inputs, outputs, sp, ITC_FLAG(reverb_core_fast));
}

}  // namespace xaudio
