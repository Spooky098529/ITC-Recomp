// Helpers for hand-written code that works with guest (Xbox 360) state.
//
// The game's memory is big-endian and addressed by 32-bit guest addresses,
// each translated to the host block holding it (E5 steps 7 to 10: the heap,
// the image, the physical memory, the handles' objects). Guest functions are called through the dispatch table by
// address (lifted::Call; docs/archived_docs/rexglue-removal.md, "Before E1: the
// rewiring").

#pragma once

#include "guest_code.h"
#include "memory/handles.h"

#include <bit>
#include <cstdint>
#include <cstring>

#if defined(__SSSE3__)
#include <tmmintrin.h>
#elif defined(__SSE2__)
#include <emmintrin.h>
#elif defined(__aarch64__)
#include <arm_neon.h>
#endif

// Our register view (lifted/regs.h), declared here for the steps' and
// helpers' declarations that take one.
namespace lifted {
struct Regs;
}  // namespace lifted

namespace memory {
// A raw load or store reaching a host object through its handle
// (memory/host_copy.cpp): the bytes as the guest's would give them; logged
// once per type and offset (code still in guest shape, to convert).
uint64_t RawHandleLoad(uint32_t address, uint32_t width);
void RawHandleStore(uint32_t address, uint32_t width, uint64_t value);
// The same without the log line (memory/host_copy.h).
uint64_t OwnerLoad(uint32_t address, uint32_t width);
// `count` words at a handle's value (a host object's or a blob's), each as
// RawHandleLoad would give it, the handle looked up and the range put in the
// guest's order once (guest::LoadWords); false, nothing stored (LoadHandleWords
// may have filled part of `out`), when the range isn't inside one object (or
// array element) or is too big to take at once.
bool LoadHandleWords(uint32_t address, uint32_t count, uint32_t* out);
bool StoreHandleWords(uint32_t address, uint32_t count, const uint32_t* words);
// --log_raw_accesses: whether it's on, and a helper taking an address (a
// vector or matrix helper) handed a host object, counted by the helper's
// caller (ITC_NOTE_HOST_HELPER): the code to make typed.
bool RawAccessLogging();
void NoteHelperCaller(uint32_t address, bool store, uintptr_t caller);
}  // namespace memory

#define ITC_NOTE_HOST_HELPER(address, store)                                         \
  do {                                                                               \
    if (memory::IsHandle(address) && memory::RawAccessLogging()) [[unlikely]] {      \
      memory::NoteHelperCaller(address, store,                                       \
                               reinterpret_cast<uintptr_t>(__builtin_return_address(0))); \
    }                                                                                \
  } while (0)

namespace memory {
// The calling thread's own stack (E5 step 6): a blob (memory/handles.h), so
// its frames live in PC memory; set by our threads (threads/threads.cpp) when
// they start. Its bytes are found here first, without the handles' lookup:
// the stack is what the game's code touches most.
struct StackSpan {
  uint32_t start = 0;
  uint32_t size = 0;
  uint8_t* bytes = nullptr;
};
inline thread_local StackSpan t_stack;

// The physical memory (E5 step 7): the GPU's, mapped on its own outside
// guest memory (memory/mapping.cpp). The guest's addresses for it are
// translated: 0x7F000000 (physical 0-16 MB), 0xA0000000 and 0xC0000000 (the
// physical address), 0xE0000000 (the physical address + 4 KB).
inline uint8_t* g_physical = nullptr;
inline bool IsPhysical(uint32_t address) {
  return address >= 0xA0000000u || address - 0x7F000000u < 0x1000000u;
}
inline uint8_t* PhysicalPointer(uint32_t address) {
  if (address >= 0xE0000000u) {
    return g_physical + (address - 0xE0000000u) + 0x1000;
  }
  if (address >= 0xA0000000u) {
    return g_physical + (address & 0x1FFFFFFFu);
  }
  return g_physical + (address - 0x7F000000u);
}

// The heap and the image (E5 step 9): blocks of host memory of their own
// (memory/mapping.cpp), no longer in a guest mapping. The heap is our
// allocation layer's range (memory/heap.h), the image its data compiled in
// (image/image.h). Any other address (a null pointer's, below 0x10000, or
// one in no block) stops the program, named (memory::NoBlock, mapping.cpp).
constexpr uint32_t kHeapStart = 0x10000;
constexpr uint32_t kHeapBytes = 384u << 20;
constexpr uint32_t kImageStart = 0x82000000;
constexpr uint32_t kImageBytes = 0x9B0000;
[[noreturn]] void NoBlock(uint32_t address);
inline uint8_t* g_heap = nullptr;
inline uint8_t* g_image = nullptr;
inline uint8_t* BlockPointer(uint32_t address) {
  if (address - kHeapStart < kHeapBytes) [[likely]] {
    return g_heap + (address - kHeapStart);
  }
  if (address - kImageStart < kImageBytes) {
    return g_image + (address - kImageStart);
  }
  NoBlock(address);
}

// The host bytes of `width` bytes at `address` in the calling thread's
// stack, or nullptr.
inline uint8_t* StackBytes(uint32_t address, uint32_t width) {
  const uint32_t offset = address - t_stack.start;
  if (offset < t_stack.size && t_stack.size - offset >= width) [[likely]] {
    return t_stack.bytes + offset;
  }
  return nullptr;
}

// The host bytes of `width` bytes at a handle's value in a blob (every
// thread's stack is one), kept in the guest's order, or nullptr (a typed host
// object's handle: RawHandleLoad and Store). Through the blob table alone:
// the calling thread's stack span (StackBytes) costs a thread-local read,
// several dependent loads on Windows, before every access. Left to the
// compiler, which calls it out of line from the loads and stores: forced
// inline into every one, itc-compat.exe's main thread took ~5% more cycles
// (2026-11-29, three profiles each; the code grew).
inline uint8_t* HandleBytes(uint32_t address, uint32_t width) {
  return BlobBytes(address, width);
}
}  // namespace memory

namespace guest {

// Guest memory's one spelling, for lifted code and hand ports alike
// (docs/archived_docs/e5-native.md, step 0): the 32-bit guest address, big-endian, through volatile accesses (as the generated code's macros
// did: the compiler neither merges nor drops them). Each address is
// translated to the block holding it (the physical memory, a handle's
// object, the heap or the image: memory/mapping.cpp).

// The host address of a guest address.
// A blob's handle (memory/handles.h: a file's data in PC memory, in the
// guest's byte order) gives the blob's bytes; a typed host object's handle
// stops the program, named (memory::NoBlock): its members are read through
// its view.
inline uint8_t* Pointer(uint32_t address) {
  if (memory::IsPhysical(address)) [[unlikely]] {
    return memory::PhysicalPointer(address);
  }
  if (memory::IsHandle(address)) [[unlikely]] {
    if (uint8_t* bytes = memory::StackBytes(address, 1)) {
      return bytes;
    }
    // Inside a blob, through the inline blob table; BlobPointer (out of
    // line) only for what that misses: a blob's end (one past its last byte,
    // which BlobPointer gives too) and a typed host object's handle.
    if (uint8_t* bytes = memory::BlobBytes(address, 1)) {
      return bytes;
    }
    if (uint8_t* bytes = memory::BlobPointer(address)) {
      return bytes;
    }
  }
  return memory::BlockPointer(address);
}

// The host bytes of [address, address + size) when the whole range lies in
// one plain block of host memory in the guest's byte order (the heap, the
// image, the physical memory, a blob or the calling thread's stack), else
// nullptr (a typed host object's handle among them): host
// code writing (or reading) a guest-shaped object there translates its
// address once and reaches the bytes directly, in the guest's order (big
// endian), rather than word by word through Load* and Store*.
// The heap, the image and the physical memory checked inline (the commonest
// by far on the main and render threads), the rest out of line
// (memory/mapping.cpp):
// whole, the compiler kept it out of line everywhere (565 bytes), ~2% of
// each busy thread (2026-11-29).
uint8_t* PlainRangeOther(uint32_t address, uint32_t size);
inline uint8_t* PlainRange(uint32_t address, uint32_t size) {
  const uint32_t heap = address - memory::kHeapStart;
  if (heap < memory::kHeapBytes && memory::kHeapBytes - heap >= size) [[likely]] {
    return memory::g_heap + heap;
  }
  // The image's data (the camera passes' matrices, read and written by
  // interpolation and the matrix math many times a frame).
  const uint32_t image = address - memory::kImageStart;
  if (image < memory::kImageBytes && memory::kImageBytes - image >= size) {
    return memory::g_image + image;
  }
  // The physical memory (data the GPU reads): its windows (0xA0000000,
  // 0xC0000000, 0xE0000000; 0x7F000000 out of line) each map contiguously,
  // so a range whose first and last bytes are in one window.
  if (address >= 0xA0000000u && size != 0) {
    const uint32_t last = address + (size - 1);
    auto window = [](uint32_t a) { return (a >= 0xC0000000u) + (a >= 0xE0000000u); };
    if (last >= address && window(last) == window(address)) {
      return memory::PhysicalPointer(address);
    }
    return nullptr;
  }
  return PlainRangeOther(address, size);
}

// A word stored at a host pointer in the guest's order.
inline void StoreU32At(uint8_t* p, uint32_t value) {
  const uint32_t v = __builtin_bswap32(value);
  std::memcpy(p, &v, 4);
}

inline uint8_t LoadU8(uint32_t address) {
  if (memory::IsPhysical(address)) [[unlikely]] {
    uint8_t v;
    std::memcpy(&v, memory::PhysicalPointer(address), 1);
    return v;
  }
  if (memory::IsHandle(address)) [[unlikely]] {
    if (const uint8_t* p = memory::HandleBytes(address, 1)) {
      uint8_t v;
      std::memcpy(&v, p, 1);
      return v;
    }
    return uint8_t(memory::RawHandleLoad(address, 1));
  }
  return *reinterpret_cast<volatile uint8_t*>(memory::BlockPointer(address));
}

inline void StoreU8(uint32_t address, uint8_t value) {
  if (memory::IsPhysical(address)) [[unlikely]] {
    const uint8_t v = value;
    std::memcpy(memory::PhysicalPointer(address), &v, 1);
    return;
  }
  if (memory::IsHandle(address)) [[unlikely]] {
    if (uint8_t* p = memory::HandleBytes(address, 1)) {
      const uint8_t v = value;
      std::memcpy(p, &v, 1);
      return;
    }
    memory::RawHandleStore(address, 1, value);
    return;
  }
  *reinterpret_cast<volatile uint8_t*>(memory::BlockPointer(address)) = value;
}

inline uint16_t LoadU16(uint32_t address) {
  if (memory::IsPhysical(address)) [[unlikely]] {
    uint16_t v;
    std::memcpy(&v, memory::PhysicalPointer(address), 2);
    return __builtin_bswap16(v);
  }
  if (memory::IsHandle(address)) [[unlikely]] {
    if (const uint8_t* p = memory::HandleBytes(address, 2)) {
      uint16_t v;
      std::memcpy(&v, p, 2);
      return __builtin_bswap16(v);
    }
    return uint16_t(memory::RawHandleLoad(address, 2));
  }
  return __builtin_bswap16(*reinterpret_cast<volatile uint16_t*>(memory::BlockPointer(address)));
}

inline void StoreU16(uint32_t address, uint16_t value) {
  if (memory::IsPhysical(address)) [[unlikely]] {
    const uint16_t v = __builtin_bswap16(value);
    std::memcpy(memory::PhysicalPointer(address), &v, 2);
    return;
  }
  if (memory::IsHandle(address)) [[unlikely]] {
    if (uint8_t* p = memory::HandleBytes(address, 2)) {
      const uint16_t v = __builtin_bswap16(value);
      std::memcpy(p, &v, 2);
      return;
    }
    memory::RawHandleStore(address, 2, value);
    return;
  }
  *reinterpret_cast<volatile uint16_t*>(memory::BlockPointer(address)) = __builtin_bswap16(value);
}

inline uint32_t LoadU32(uint32_t address) {
  if (memory::IsPhysical(address)) [[unlikely]] {
    uint32_t v;
    std::memcpy(&v, memory::PhysicalPointer(address), 4);
    return __builtin_bswap32(v);
  }
  if (memory::IsHandle(address)) [[unlikely]] {
    if (const uint8_t* p = memory::HandleBytes(address, 4)) {
      uint32_t v;
      std::memcpy(&v, p, 4);
      return __builtin_bswap32(v);
    }
    return uint32_t(memory::RawHandleLoad(address, 4));
  }
  return __builtin_bswap32(*reinterpret_cast<volatile uint32_t*>(memory::BlockPointer(address)));
}

inline void StoreU32(uint32_t address, uint32_t value) {
  if (memory::IsPhysical(address)) [[unlikely]] {
    const uint32_t v = __builtin_bswap32(value);
    std::memcpy(memory::PhysicalPointer(address), &v, 4);
    return;
  }
  if (memory::IsHandle(address)) [[unlikely]] {
    if (uint8_t* p = memory::HandleBytes(address, 4)) {
      const uint32_t v = __builtin_bswap32(value);
      std::memcpy(p, &v, 4);
      return;
    }
    memory::RawHandleStore(address, 4, value);
    return;
  }
  *reinterpret_cast<volatile uint32_t*>(memory::BlockPointer(address)) = __builtin_bswap32(value);
}

inline uint64_t LoadU64(uint32_t address) {
  if (memory::IsPhysical(address)) [[unlikely]] {
    uint64_t v;
    std::memcpy(&v, memory::PhysicalPointer(address), 8);
    return __builtin_bswap64(v);
  }
  if (memory::IsHandle(address)) [[unlikely]] {
    if (const uint8_t* p = memory::HandleBytes(address, 8)) {
      uint64_t v;
      std::memcpy(&v, p, 8);
      return __builtin_bswap64(v);
    }
    return uint64_t(memory::RawHandleLoad(address, 8));
  }
  return __builtin_bswap64(*reinterpret_cast<volatile uint64_t*>(memory::BlockPointer(address)));
}

inline void StoreU64(uint32_t address, uint64_t value) {
  if (memory::IsPhysical(address)) [[unlikely]] {
    const uint64_t v = __builtin_bswap64(value);
    std::memcpy(memory::PhysicalPointer(address), &v, 8);
    return;
  }
  if (memory::IsHandle(address)) [[unlikely]] {
    if (uint8_t* p = memory::HandleBytes(address, 8)) {
      const uint64_t v = __builtin_bswap64(value);
      std::memcpy(p, &v, 8);
      return;
    }
    memory::RawHandleStore(address, 8, value);
    return;
  }
  *reinterpret_cast<volatile uint64_t*>(memory::BlockPointer(address)) = __builtin_bswap64(value);
}

#if defined(__SSSE3__)
// Reverses the bytes of each of a vector's four words (pshufb), written by
// hand: the compiler left the loops below scalar once inlined into their
// callers (seen in PixelConstantBlender::Apply's disassembly).
inline __m128i SwapVector(__m128i v) {
  const __m128i kReverse = _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
  return _mm_shuffle_epi8(v, kReverse);
}
#elif defined(__SSE2__)
// SSE2 alone (Windows' build for CPUs without SSSE3, itc-compat): each
// 16-bit half's bytes exchanged, then each word's halves.
inline __m128i SwapVector(__m128i v) {
  v = _mm_or_si128(_mm_slli_epi16(v, 8), _mm_srli_epi16(v, 8));
  v = _mm_shufflelo_epi16(v, _MM_SHUFFLE(2, 3, 0, 1));
  return _mm_shufflehi_epi16(v, _MM_SHUFFLE(2, 3, 0, 1));
}
#endif

// Byte-swaps count words from in (host memory, contiguous) into out (four
// at a time, then the rest one by one): the words already swapped.
inline uint32_t SwapWords(const uint8_t* in, uint8_t* out, uint32_t count) {
  uint32_t i = 0;
#if defined(__SSE2__)
  for (; i + 4 <= count; i += 4) {
    __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(in + 4 * size_t(i)));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(out + 4 * size_t(i)), SwapVector(v));
  }
#elif defined(__aarch64__)
  for (; i + 4 <= count; i += 4) {
    vst1q_u8(out + 4 * size_t(i), vrev32q_u8(vld1q_u8(in + 4 * size_t(i))));
  }
#endif
  return i;
}

// Byte-swaps count words from in (host memory, contiguous) into out;
// whether any differed from what out held. For CopyU32s.
inline bool SwapU32s(const uint8_t* in, uint32_t* out, uint32_t count) {
  uint32_t differ = 0;
  uint32_t i = 0;
#if defined(__SSE2__)
  __m128i differ_vector = _mm_setzero_si128();
  for (; i + 4 <= count; i += 4) {
    __m128i v = SwapVector(_mm_loadu_si128(reinterpret_cast<const __m128i*>(in + 4 * size_t(i))));
    __m128i* o = reinterpret_cast<__m128i*>(out + i);
    differ_vector = _mm_or_si128(differ_vector, _mm_xor_si128(_mm_loadu_si128(o), v));
    _mm_storeu_si128(o, v);
  }
  differ = uint32_t(_mm_movemask_epi8(_mm_cmpeq_epi8(differ_vector, _mm_setzero_si128())) != 0xFFFF);
#elif defined(__aarch64__)
  uint32x4_t differ_vector = vdupq_n_u32(0);
  for (; i + 4 <= count; i += 4) {
    const uint32x4_t v = vreinterpretq_u32_u8(vrev32q_u8(vld1q_u8(in + 4 * size_t(i))));
    differ_vector = vorrq_u32(differ_vector, veorq_u32(vld1q_u32(out + i), v));
    vst1q_u32(out + i, v);
  }
  differ = vmaxvq_u32(differ_vector) != 0;
#endif
  for (; i < count; i++) {
    uint32_t value;
    std::memcpy(&value, in + 4 * i, 4);
    value = __builtin_bswap32(value);
    differ |= out[i] ^ value;
    out[i] = value;
  }
  return differ != 0;
}

// Copies count words from guest memory at address into out, in host byte
// order, and returns whether any differed from what out held. One vectorized
// loop, unlike LoadU32's volatile loads one by one. The host
// offset is taken once, so a range with words starting both below
// 0xE0000000 and at or above it (where it changes, by each word's start as
// in LoadU32) is copied in two parts.
inline bool CopyU32s(uint32_t address, uint32_t* out, uint32_t count) {
  constexpr uint32_t kOffsetChange = 0xE0000000u;
  if (count && address < kOffsetChange &&
      uint64_t(address) + 4 * uint64_t(count - 1) >= kOffsetChange) {
    uint32_t below = (kOffsetChange - address + 3) / 4;
    bool differ = SwapU32s(guest::Pointer(address), out, below);
    uint32_t rest = address + 4 * below;
    return SwapU32s(guest::Pointer(rest), out + below, count - below) || differ;
  }
  return SwapU32s(guest::Pointer(address), out, count);
}

// CopyU32s for floats (no comparison).
inline void SwapFloats(const uint8_t* in, float* out, uint32_t count) {
  for (uint32_t i = SwapWords(in, reinterpret_cast<uint8_t*>(out), count); i < count; i++) {
    uint32_t value;
    std::memcpy(&value, in + 4 * i, 4);
    out[i] = std::bit_cast<float>(__builtin_bswap32(value));
  }
}

inline void CopyFloats(uint32_t address, float* out, uint32_t count) {
  constexpr uint32_t kOffsetChange = 0xE0000000u;
  if (count && address < kOffsetChange &&
      uint64_t(address) + 4 * uint64_t(count - 1) >= kOffsetChange) {
    uint32_t below = (kOffsetChange - address + 3) / 4;
    SwapFloats(guest::Pointer(address), out, below);
    uint32_t rest = address + 4 * below;
    SwapFloats(guest::Pointer(rest), out + below, count - below);
    return;
  }
  SwapFloats(guest::Pointer(address), out, count);
}

// Byte-swaps count words from in into guest memory at out (host memory,
// contiguous). For StoreU32s.
inline void SwapStoreU32s(uint8_t* out, const uint8_t* in, uint32_t count) {
  for (uint32_t i = SwapWords(in, out, count); i < count; i++) {
    uint32_t value;
    std::memcpy(&value, in + 4 * i, 4);
    value = __builtin_bswap32(value);
    std::memcpy(out + 4 * i, &value, 4);
  }
}

// The host memory for `bytes` bytes of guest memory at `address`, as one or
// two contiguous parts (split at 0xE0000000, where the host offset changes, as
// in CopyU32s): calls part(host, offset into the range, part's bytes). For
// bulk copies such as file reads (no byte swap).
template <typename Part>
inline void ForEachHostPart(uint32_t address, uint32_t bytes, Part part) {
  constexpr uint32_t kOffsetChange = 0xE0000000u;
  if (bytes && address < kOffsetChange && uint64_t(address) + bytes > kOffsetChange) {
    uint32_t below = kOffsetChange - address;
    part(guest::Pointer(address), 0u, below);
    part(guest::Pointer(kOffsetChange), below, bytes - below);
    return;
  }
  part(guest::Pointer(address), 0u, bytes);
}

// Stores count words (floats or integers, in host byte order) to guest
// memory at address, as StoreU32 would one by one, in one vectorized loop.
// Split at 0xE0000000 as CopyU32s.
inline void StoreU32s(uint32_t address, const void* words, uint32_t count) {
  const uint8_t* in = static_cast<const uint8_t*>(words);
  constexpr uint32_t kOffsetChange = 0xE0000000u;
  if (count && address < kOffsetChange &&
      uint64_t(address) + 4 * uint64_t(count - 1) >= kOffsetChange) {
    uint32_t below = (kOffsetChange - address + 3) / 4;
    SwapStoreU32s(guest::Pointer(address), in, below);
    uint32_t rest = address + 4 * below;
    SwapStoreU32s(guest::Pointer(rest), in + 4 * below, count - below);
    return;
  }
  SwapStoreU32s(guest::Pointer(address), in, count);
}

inline float LoadFloat(uint32_t address) {
  return std::bit_cast<float>(guest::LoadU32(address));
}

inline void StoreFloat(uint32_t address, float value) {
  guest::StoreU32(address, std::bit_cast<uint32_t>(value));
}

// `count` consecutive words from `address`, each as LoadU32 gives it (and
// StoreWords: each stored as StoreU32 would), in order. A range in plain
// memory is translated once, and one in a host object looked up and swapped
// once, instead of word by word (2026-11-29:
// vectors and matrices read float by float through their handles were most
// of an Athlon II's raw accesses).
inline void LoadWords(uint32_t address, uint32_t count, uint32_t* out) {
  // Plain memory (the heap, the image, the physical memory, a blob or the
  // stack): translated once, the words byte-swapped straight out of it,
  // four at a time through SwapWords (left scalar by the compiler once
  // inlined), the rest one by one.
  if (const uint8_t* p = PlainRange(address, 4 * count)) [[likely]] {
    for (uint32_t i = SwapWords(p, reinterpret_cast<uint8_t*>(out), count); i < count; i++) {
      uint32_t v;
      std::memcpy(&v, p + 4 * i, 4);
      out[i] = __builtin_bswap32(v);
    }
    return;
  }
  if (memory::IsHandle(address) && !memory::StackBytes(address, 4 * count) &&
      memory::LoadHandleWords(address, count, out)) [[unlikely]] {
    return;
  }
  for (uint32_t i = 0; i < count; i++) {
    out[i] = guest::LoadU32(address + 4 * i);
  }
}

inline void StoreWords(uint32_t address, uint32_t count, const uint32_t* words) {
  if (uint8_t* p = PlainRange(address, 4 * count)) [[likely]] {
    SwapStoreU32s(p, reinterpret_cast<const uint8_t*>(words), count);
    return;
  }
  if (memory::IsHandle(address) && !memory::StackBytes(address, 4 * count) &&
      memory::StoreHandleWords(address, count, words)) [[unlikely]] {
    return;
  }
  for (uint32_t i = 0; i < count; i++) {
    guest::StoreU32(address + 4 * i, words[i]);
  }
}

// An object's vtable word (its +0) for a virtual call (docs/archived_docs/loops/e5-loop.md,
// step 4): from guest memory, or from the host object a handle names (host
// structs keep the guest offsets and hold the word, still the image table's
// guest address, in host order). An interface's address inside an object
// (handle + offset) reads that interface's word.
inline uint32_t VtableWord(uint32_t object) {
  if (memory::IsHandle(object)) {
    // An object inside a blob (E5 step 5: the save slots in their operator
    // new[] block) keeps the guest's byte order: its word read in place
    // through the inline blob table, as guest::LoadU32 does. A word running
    // past a blob's end goes to OwnerLoad, which stops the program with the
    // message LoadU32's RawHandleLoad gave (the same RawObject check).
    if (const uint8_t* p = memory::BlobBytes(object, 4)) [[unlikely]] {
      uint32_t v;
      std::memcpy(&v, p, 4);
      return __builtin_bswap32(v);
    }
    // A host object, or one inside a host owner: the word as the owner's
    // layout orders it (memory::OwnerLoad).
    return uint32_t(memory::OwnerLoad(object, 4));
  }
  return guest::LoadU32(object);
}

// Reserves space on the guest stack for the lifetime of the object, for
// guest functions that take pointers to locals. Mirrors a guest prologue.
// `Context` is our register view (lifted::Regs).
template <typename Context>
class StackFrame {
 public:
  StackFrame(Context& ctx, uint32_t size) : ctx_(ctx), size_(size) {
    ctx_.r1.u32 -= size_;
  }
  ~StackFrame() { ctx_.r1.u32 += size_; }
  StackFrame(const StackFrame&) = delete;
  StackFrame& operator=(const StackFrame&) = delete;

  // Guest address of a local at `offset` within the frame. Offsets below 80
  // belong to the callee's linkage area, so locals start at 80.
  uint32_t Local(uint32_t offset) const { return ctx_.r1.u32 + offset; }

 private:
  Context& ctx_;
  uint32_t size_;
};

}  // namespace guest
