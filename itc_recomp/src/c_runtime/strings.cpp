// The C runtime's string and character helpers natively (strings.h).

#include "c_runtime/strings.h"
#include "memory/host_copy.h"

#include "base/log.h"

#include "guest.h"
#include "schema/c_runtime.h"

#include <cstring>
#include <iterator>

namespace c_runtime {

uint32_t Wcslen(uint32_t string) {
  ITC_NATIVE_RUNNING("sub_825A9958 wcslen");
  uint32_t n = 0;
  while (guest::LoadU16(string + 2 * n) != 0) {
    n++;
  }
  return n;
}

void Wcscpy(uint32_t destination, uint32_t source) {
  for (;;) {
    const uint16_t unit = guest::LoadU16(source);
    guest::StoreU16(destination, unit);
    if (unit == 0) {
      return;
    }
    source += 2;
    destination += 2;
  }
}

void Wcscat(uint32_t destination, uint32_t source) {
  while (guest::LoadU16(destination) != 0) {
    destination += 2;
  }
  Wcscpy(destination, source);
}

int32_t Wcscmp(uint32_t a, uint32_t b) {
  ITC_NATIVE_RUNNING("sub_825A7EB0 wcscmp");
  for (;;) {
    const uint16_t x = guest::LoadU16(a);
    const uint16_t y = guest::LoadU16(b);
    if (x != y) {
      return x < y ? -1 : 1;
    }
    if (y == 0) {
      return 0;
    }
    a += 2;
    b += 2;
  }
}

int32_t Mbtowc(uint32_t wide, uint32_t bytes, uint32_t count) {
  ITC_NATIVE_RUNNING("sub_825B7EC8 mbtowc");
  if (bytes == 0 || count == 0) {
    return 0;
  }
  const uint8_t byte = guest::LoadU8(bytes);
  if (wide != 0) {
    guest::StoreU16(wide, byte);
  }
  return byte != 0 ? 1 : 0;
}

void Strncpy(uint32_t destination, uint32_t source, uint32_t count) {
  if (count == 0) {
    return;
  }
  for (;;) {
    const uint8_t byte = guest::LoadU8(source++);
    guest::StoreU8(destination++, byte);
    if (byte == 0) {
      break;
    }
    if (--count == 0) {
      return;
    }
  }
  // The terminator took one of the bytes left.
  for (uint32_t i = 1; i < count; i++) {
    guest::StoreU8(destination++, 0);
  }
}

bool StrcpyS(uint32_t destination, uint32_t size, uint32_t source) {
  ITC_NATIVE_RUNNING("sub_825A9DD8 strcpy_s");
  if (destination == 0 || size == 0 || source == 0) {
    return false;
  }
  uint32_t length = 0;  // fits when the terminator is within the first `size` bytes
  while (guest::LoadU8(source + length) != 0) {
    if (++length == size) {
      return false;
    }
  }
  if (destination > source && destination - source <= length) {
    return false;
  }
  for (uint32_t i = 0; i <= length; i++) {
    guest::StoreU8(destination + i, guest::LoadU8(source + i));
  }
  return true;
}

int32_t Strncmp(uint32_t a, uint32_t b, int32_t count) {
  if (count <= 0) {
    return 0;
  }
  for (uint32_t left = uint32_t(count);; a++, b++) {
    const uint8_t x = guest::LoadU8(a);
    const int32_t difference = int32_t(x) - int32_t(guest::LoadU8(b));
    if (--left == 0 || x == 0 || difference != 0) {
      return difference;
    }
  }
}

namespace {

int32_t FoldAscii(int32_t c) {
  return uint32_t(c - 'A') <= 25 ? c + 32 : c;
}

}  // namespace

int32_t Stricmp(uint32_t a, uint32_t b) {
  for (;; a++, b++) {
    const int32_t y = guest::LoadU8(b);
    const int32_t x = guest::LoadU8(a);
    if (y == 0) {
      return x - y;
    }
    if (x == y) {
      continue;
    }
    const int32_t difference = FoldAscii(x) - FoldAscii(y);
    if (difference != 0) {
      return difference;
    }
  }
}

int32_t AsciiStrnicmp(uint32_t a, uint32_t b, uint32_t count) {
  ITC_NATIVE_RUNNING("sub_825AC6B0 __ascii_strnicmp");
  if (count == 0) {
    return 0;
  }
  for (;; a++, b++) {
    const int32_t x = FoldAscii(guest::LoadU8(a));
    const int32_t y = FoldAscii(guest::LoadU8(b));
    if (--count == 0 || x == 0 || x != y) {
      return x - y;
    }
  }
}

int64_t Strstr(uint32_t string, uint32_t find) {
  if (guest::LoadU8(find) == 0) {
    return 0;
  }
  for (uint32_t at = 0; guest::LoadU8(string + at) != 0; at++) {
    uint32_t k = 0;
    while (guest::LoadU8(find + k) != 0 &&
           guest::LoadU8(string + at + k) == guest::LoadU8(find + k)) {
      k++;
      if (guest::LoadU8(string + at + k) == 0) {
        break;
      }
    }
    if (guest::LoadU8(find + k) == 0) {
      return at;
    }
  }
  return -1;
}

void CopyForward(uint32_t destination, uint32_t source, uint32_t count) {
  if (memory::CopyWithHandles(destination, source, count)) {
    return;
  }
  while (count != 0 && (destination & 3) != 0) {
    guest::StoreU8(destination++, guest::LoadU8(source++));
    count--;
  }
  for (uint32_t words = count >> 2; words != 0; words--) {
    // Read whole before it's written, as the original's word (or four
    // bytes, from an unaligned source) is.
    const uint32_t word = guest::LoadU32(source);
    guest::StoreU32(destination, word);
    source += 4;
    destination += 4;
  }
  for (uint32_t rest = count & 3; rest != 0; rest--) {
    guest::StoreU8(destination++, guest::LoadU8(source++));
  }
}

int32_t ToUpperStep(int32_t c) {
  return uint32_t(c - 'a') <= 25 ? -32 : 0;
}

int32_t ToLowerStep(int32_t c) {
  return uint32_t(c - 'A') <= 25 ? 32 : 0;
}

uint32_t CTypeC(uint32_t c, uint32_t mask) {
  const uint32_t table =
      schema::Locale(schema::CRuntimeGlobals::c_locale_address()).ctype_table();
  return guest::LoadU16(table + 2 * c) & mask;
}

uint32_t IsLeadByte(uint32_t c) {
  const uint32_t table = schema::CRuntimeGlobals::current_locale().ctype_table();
  return guest::LoadU16(table + 2 * (c & 0xFF)) & 0x8000;
}

bool StrToXl(uint32_t string, int32_t radix, uint32_t flags, bool want_end,
             uint32_t* end, uint64_t* result) {
  ITC_NATIVE_RUNNING("sub_825A82C8 strtoxl");
  if (string == 0 || (radix != 0 && (radix < 2 || radix > 36))) {
    return false;
  }
  const schema::Locale locale = schema::CRuntimeGlobals::current_locale();
  const uint32_t table = locale.ctype_table();
  auto type = [&](uint8_t c) { return guest::LoadU16(table + 2 * uint32_t(c)); };
  uint32_t next = string + 1;  // the byte after `c`
  uint8_t c = guest::LoadU8(string);
  for (;;) {
    if (locale.mb_cur_max() > 1) {
      return false;  // multibyte: sub_825AFD98, never seen in play
    }
    if ((type(c) & 8) == 0) {
      break;
    }
    c = guest::LoadU8(next++);
  }
  if (c == '-') {
    flags |= 2;
    c = guest::LoadU8(next++);
  } else if (c == '+') {
    c = guest::LoadU8(next++);
  }
  bool check_prefix = false;
  if (radix == 0) {
    if (c != '0') {
      radix = 10;
    } else {
      const uint8_t x = guest::LoadU8(next);
      if (x == 'x' || x == 'X') {
        radix = 16;
        check_prefix = true;
      } else {
        radix = 8;
      }
    }
  } else if (radix == 16) {
    check_prefix = true;
  }
  if (check_prefix && c == '0') {
    const uint8_t x = guest::LoadU8(next);
    if (x == 'x' || x == 'X') {
      c = guest::LoadU8(next + 1);
      next += 2;
    }
  }
  const uint32_t unsigned_radix = uint32_t(radix);
  const uint32_t limit = 0xFFFFFFFFu / unsigned_radix;
  uint32_t value = 0;
  for (;;) {
    const uint16_t t = type(c);
    int32_t digit;
    if (t & 4) {
      digit = int32_t(int8_t(c)) - '0';
    } else if (t & 0x103) {
      digit = int32_t(int8_t(c));
      if (digit >= 'a' && digit <= 'z') {
        digit -= 32;
      }
      digit -= 55;
    } else {
      break;
    }
    if (!(uint32_t(digit) < unsigned_radix)) {
      break;
    }
    flags |= 8;
    if (value < limit ||
        (value == limit && uint32_t(digit) <= 0xFFFFFFFFu - limit * unsigned_radix)) {
      value = value * unsigned_radix + uint32_t(digit);
    } else {
      flags |= 4;  // overflow: the rest of the digits are read without adding
      if (!want_end) {
        break;
      }
    }
    c = guest::LoadU8(next++);
  }
  next--;
  if ((flags & 8) == 0) {
    *end = string;
    *result = 0;
    return true;
  }
  if ((flags & 4) != 0) {
    return false;  // ERANGE through _errno, never seen in play
  }
  if ((flags & 1) == 0) {
    if ((flags & 2) != 0 ? value > 0x80000000u : value > 0x7FFFFFFFu) {
      return false;
    }
  }
  *end = next;
  *result = (flags & 2) != 0 ? 0 - uint64_t(value) : uint64_t(value);
  return true;
}

namespace {

// The guest's views of host memory and where each starts in the memory behind
// them (map_info in the SDK's src/system/xmemory.cpp): 0x7F000000 and the
// views from 0xA0000000 show the physical memory (from 0xE0000000 offset by
// 4 KB), 0x80000000 and 0x90000000 both the xex.
struct View {
  uint32_t start;
  uint64_t target;
};
constexpr View kViews[] = {
    {0x00000000, 0x000000000}, {0x40000000, 0x040000000}, {0x7F000000, 0x100000000},
    {0x80000000, 0x080000000}, {0x90000000, 0x080000000}, {0xA0000000, 0x100000000},
    {0xC0000000, 0x100000000}, {0xE0000000, 0x100001000},
};

// Where `size` bytes at `address` start in the memory behind the views;
// false when they cross into the next view (or past 4 GB). `view` is the
// view's index, when asked for.
bool Behind(uint32_t address, uint32_t size, uint64_t* start, size_t* view = nullptr) {
  size_t i = std::size(kViews) - 1;
  while (address < kViews[i].start) {
    i--;
  }
  const uint64_t end = i + 1 < std::size(kViews) ? kViews[i + 1].start : 0x100000000ull;
  if (uint64_t(address) + size > end) {
    return false;
  }
  *start = kViews[i].target + (address - kViews[i].start);
  if (view) {
    *view = i;
  }
  return true;
}

}  // namespace

bool InOneView(uint32_t address, uint32_t size) {
  uint64_t start;
  return Behind(address, size, &start);
}

bool MayShare(uint32_t a, uint32_t a_size, uint32_t b, uint32_t b_size) {
  uint64_t from_a, from_b;
  if (!Behind(a, a_size, &from_a) || !Behind(b, b_size, &from_b)) {
    return true;
  }
  return from_a < from_b + b_size && from_b < from_a + a_size;
}

// The bytes of [address, address + size) in the heap or the image, or
// nullptr. Their guest addresses are the memory behind them (views 0 and 3
// above), so two such ranges share memory exactly when their host bytes
// overlap, and neither is a handle.
namespace {
inline uint8_t* HeapOrImage(uint32_t address, uint32_t size) {
  const uint32_t heap = address - memory::kHeapStart;
  if (heap < memory::kHeapBytes && memory::kHeapBytes - heap >= size) [[likely]] {
    return memory::g_heap + heap;
  }
  const uint32_t image = address - memory::kImageStart;
  if (image < memory::kImageBytes && memory::kImageBytes - image >= size) {
    return memory::g_image + image;
  }
  return nullptr;
}
}  // namespace

bool Memcpy(uint32_t destination, uint32_t source, uint32_t size) {
  // The commonest copy by far (the camera passes' and scenes' matrices into
  // frames on the heap): both ranges in the heap or the image and apart,
  // copied as the path below would (no handle, the same disjoint check),
  // without CopyWithHandles' call and the views' walks.
  uint8_t* const to_bytes = HeapOrImage(destination, size);
  const uint8_t* const from_bytes = to_bytes ? HeapOrImage(source, size) : nullptr;
  if (from_bytes && !(to_bytes < from_bytes + size && from_bytes < to_bytes + size)) [[likely]] {
    std::memcpy(to_bytes, from_bytes, size);
    return true;
  }
  if (memory::CopyWithHandles(destination, source, size)) {
    return true;  // a host object on either side
  }
  if (size == 0) {
    return true;
  }
  uint64_t to, from;
  if (!Behind(destination, size, &to) || !Behind(source, size, &from)) {
    return false;
  }
  if (to < from + size && from < to + size) {
    return false;  // overlapping: the original's loop order decides
  }
  std::memcpy(guest::Pointer(destination), guest::Pointer(source), size);
  return true;
}

void XMemSet(uint32_t destination, uint32_t value, uint32_t bytes) {
  if (memory::FillWithHandles(destination, uint8_t(value), bytes)) {
    return;
  }
  ITC_NATIVE_RUNNING("sub_822962B0 XMemSet");
  const uint8_t byte = uint8_t(value);
  if (bytes < 16) {
    for (uint32_t i = 0; i < bytes; i++) {
      guest::StoreU8(destination + i, byte);
    }
    return;
  }
  const uint32_t stride = schema::CRuntimeGlobals::xmemset_stride();
  if (stride == 16) {
    guest::ForEachHostPart(destination, bytes, [&](uint8_t* host, uint32_t, uint32_t n) {
      std::memset(host, byte, n);
    });
    return;
  }
  // The translated code's steps (docs/functions/c-runtime.md).
  auto store16 = [&](uint32_t at) { std::memset(guest::Pointer(at & ~15u), byte, 16); };
  auto clear_line = [&](uint32_t at) { std::memset(guest::Pointer(at & ~127u), 0, 128); };
  uint32_t p = destination;
  uint32_t left = bytes;
  const uint32_t head = (0u - destination) & 15;
  uint32_t to_line = ((0u - destination) >> 4) & 7;
  if (head) {  // stvlx: up to the next 16-byte boundary
    for (uint32_t i = 0; i < head; i++) {
      guest::StoreU8(destination + i, byte);
    }
    left -= head;
    p = destination + head;
  }
  if ((left >> 4) < to_line) {
    to_line = left >> 4;
  }
  for (uint32_t i = 0; i < to_line; i++) {
    store16(p);
    p += stride;
  }
  left -= to_line << 4;
  const uint32_t lines = left >> 7;
  if (byte == 0) {
    for (uint32_t i = 0; i < lines; i++) {
      clear_line(p);
      p += 128;
    }
  } else {
    const uint32_t first = lines < 4 ? lines : 4;
    for (uint32_t i = 0; i < first; i++) {
      clear_line(p + (i << 7));
    }
    for (uint32_t i = 0; i < lines; i++) {
      if (i + 4 < lines) {
        clear_line(p + 512);
      }
      for (uint32_t j = 0; j < 8; j++) {
        store16(p + 16 * j);
      }
      p += 128;
    }
  }
  uint32_t rest = left - (lines << 7);
  if (rest >= 16) {
    for (uint32_t pieces = rest >> 4; pieces; pieces--) {
      store16(p);
      rest -= 16;
      p += stride;
    }
  }
  const uint32_t end = p + rest;  // stvrx: the bytes below `end` in its 16
  for (uint32_t i = 0; i < (end & 15); i++) {
    guest::StoreU8(end - i - 1, byte);
  }
}

std::optional<uint32_t> XMemCpyBytes(uint32_t source, uint32_t bytes) {
  if (bytes >= 16) {
    return bytes;
  }
  // The doubleword (8 or more, an 8-aligned source), the words (a word
  // aligned source, 4 or more left), then the byte loop's step.
  uint32_t at = 0;
  uint32_t left = bytes;
  if (left >= 8 && (source & 7) == 0) {
    at += 8;
    left -= 8;
  }
  if (((source + at) & 3) == 0 && left >= 4) {
    at += left & ~3u;
    left &= 3;
  }
  if (left != 0) {
    const uint32_t step = schema::CRuntimeGlobals::xmemcpy_step();
    if (step == 0 || left % step != 0) {
      return std::nullopt;
    }
    left /= step;
  }
  return at + left;
}

bool XMemCpyFits(uint32_t destination, uint32_t source, uint32_t bytes) {
  const auto copied = XMemCpyBytes(source, bytes);
  return copied && (*copied == 0 || !MayShare(destination, *copied, source, *copied));
}

bool XMemCpy(uint32_t destination, uint32_t source, uint32_t bytes) {
  if (memory::CopyWithHandles(destination, source, bytes)) {
    return true;
  }
  ITC_NATIVE_RUNNING("sub_82295890 XMemCpy");
  const auto copied = XMemCpyBytes(source, bytes);
  return copied && Memcpy(destination, source, *copied);
}

bool MemmoveDown(uint32_t destination, uint32_t source, uint32_t size) {
  if (memory::CopyWithHandles(destination, source, size)) {
    return true;
  }
  if (size == 0) {
    return true;
  }
  uint64_t to, from;
  size_t to_view, from_view;
  if (!Behind(destination, size, &to, &to_view) || !Behind(source, size, &from, &from_view)) {
    return false;
  }
  if (to < from + size && from < to + size) {
    if (to_view != from_view) {
      return false;  // the same memory through two views: the original decides
    }
    // One view: the guest's order is the host's, and the original's backward
    // copy gives what memmove does.
    std::memmove(guest::Pointer(destination), guest::Pointer(source), size);
    return true;
  }
  std::memcpy(guest::Pointer(destination), guest::Pointer(source), size);
  return true;
}

std::optional<uint32_t> MemmoveS(uint32_t destination, uint32_t size,
                                 uint32_t source, uint32_t count) {
  ITC_NATIVE_RUNNING("sub_825A7348 memmove_s");
  if (count == 0) {
    return 0;
  }
  if (destination == 0 || source == 0 || size < count) {
    return std::nullopt;
  }
  if (int32_t(destination) == int32_t(source)) {
    return 0;
  }
  if (int32_t(destination) < int32_t(source)) {
    if (destination >= 0xA0000000u || !Memcpy(destination, source, count)) {
      return std::nullopt;
    }
    return 0;
  }
  if (!MemmoveDown(destination, source, count)) {
    return std::nullopt;
  }
  return 0;
}

}  // namespace c_runtime
