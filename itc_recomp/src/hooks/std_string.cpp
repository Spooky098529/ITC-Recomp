// The C++ library's narrow string natively: adapters in front of
// src/std_string/std_string.cpp (docs/functions/std-string.md). The
// functions that allocate or free run natively only while --native_heap
// routes the game's heap to the allocation layer, and hand the paths left to
// the original (see std_string.h) back to it from the start, nothing having
// been done. allocator<char>::allocate (sub_820912B0), _Copy (sub_82091458)
// and _Grow (sub_82091540) have no adapters any more: only the plain C++ of
// their native callers (assign, append) calls them in play (a recompiled
// caller reaching them runs the original, and the flag switches those
// callers). The wildcard find (sub_82592970) and search (sub_82592740) have
// no adapters: only the wildcard replace's plain C++ calls them in play (a
// recompiled caller reaching them runs the original, and the flag switches
// the replace). The registers the originals leave that a caller could read (r3)
// are left the same.

#include "guest.h"
#include "lifted/originals.h"
#include "hooks/native_entry.h"

#include "base/flags.h"
#include "hooks/c_runtime.h"
#include "hooks/heap.h"
#include "schema/std_string.h"
#include "std_string/std_string.h"

ITC_FLAG_BOOL(native_std_string, true, "ITC",
              "Run the C++ library's narrow string (docs/functions/std-string.md: _Tidy "
              "sub_82091328, assign sub_82091720 and sub_82091808 and append sub_820A6F60 with "
              "allocator<char>::allocate sub_820912B0, _Copy sub_82091458 and _Grow sub_82091540 "
              "(no adapters of their own), with --native_heap; the constructors sub_825929E8, sub_825931D0, sub_82593248 and "
              "sub_82593040, the last three with --native_heap; the "
              "wildcard replace sub_82593088 with its find sub_82592970 and search "
              "sub_82592740, no adapters of their own; replace sub_82592E18, for a match, on "
              "the translated code; the global strings' static set-ups sub_825DA540 and "
              "sub_825DA580 with --native_heap and native atexit) "
              "natively instead of through the translated code (same results; checked by "
              "--run_harnesses=std_string)");

using namespace std_string;

namespace {

// The functions that free or allocate: only over the allocation layer.
bool NativeLifetime() {
  return ITC_FLAG(native_std_string) && hooks::NativeHeapActive();
}

}  // namespace

// _Tidy: r3 = the string, r4 = built (its low byte), r5 = the new length.
// The original leaves r3 as operator delete leaves it when it frees the
// block (the block: free's plain C++ keeps r3), else the string; a few
// callers return right after it, so r3 is kept the same.
ITC_NATIVE_ENTRY_ALWAYS(82091328) {
  
  const uint32_t string = ctx.r3.u32;
  const bool built = (ctx.r4.u32 & 0xFF) != 0;
  const schema::StdString s(string);
  const bool frees = built && s.capacity() >= kInPlace;
  const uint32_t block = s.block();
  if (!NativeLifetime() || !Tidy(string, built, ctx.r5.u32)) {
    lifted::original::c82091328(ctx);
    return;
  }
  if (frees) {
    ctx.r3.u64 = block;
  }
}

// assign(const string&, size_t, size_t): r3 = the string, r4 = the source,
// r5 = the offset, r6 = the count; r3 the string (left as it came).
ITC_NATIVE_ENTRY_ALWAYS(82091720) {
  
  if (!NativeLifetime() ||
      !AssignFrom(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32)) {
    lifted::original::c82091720(ctx);
  }
}

// assign(const char*, size_t): r3 = the string, r4 = the text, r5 = the
// count; r3 the string (left as it came).
ITC_NATIVE_ENTRY_ALWAYS(82091808) {
  
  if (!NativeLifetime() || !AssignText(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32)) {
    lifted::original::c82091808(ctx);
  }
}

// append(const char*, size_t): r3 = the string, r4 = the text, r5 = the
// count; r3 the string (left as it came).
ITC_NATIVE_ENTRY_ALWAYS(820A6F60) {
  
  if (!NativeLifetime() || !Append(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32)) {
    lifted::original::c820A6F60(ctx);
  }
}

// string(): r3 = the string, returned (r4, the allocator, not read). It
// neither allocates nor frees.
ITC_NATIVE_ENTRY(825929E8, ITC_FLAG(native_std_string)) {
  Construct(ctx.r3.u32);
}

// string(const char*): r3 = the string, r4 = the text; r3 the string (left
// as it came).
ITC_NATIVE_ENTRY_ALWAYS(825931D0) {
  
  if (!NativeLifetime() || !ConstructFromText(ctx.r3.u32, ctx.r4.u32)) {
    lifted::original::c825931D0(ctx);
  }
}

// string(const char*, const allocator&): r3 = the string, r4 = the text (r5,
// the allocator, not read); r3 the string (left as it came).
ITC_NATIVE_ENTRY_ALWAYS(82593248) {
  
  if (!NativeLifetime() || !ConstructFromTextWithAllocator(ctx.r3.u32, ctx.r4.u32)) {
    lifted::original::c82593248(ctx);
  }
}

// string(const string&, size_t, size_t): r3 = the string, r4 = the source,
// r5 = the offset, r6 = the count (r7, the allocator, not read); r3 the
// string (left as it came).
ITC_NATIVE_ENTRY_ALWAYS(82593040) {
  
  if (!NativeLifetime() ||
      !ConstructFrom(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32)) {
    lifted::original::c82593040(ctx);
  }
}

// The wildcard replace: r3 = the string, r4 = the pattern, r5 = the
// replacement, r6 = how many (0 for all); r3 the string's text. Its frame
// where the original's would be (144 bytes down). A match (replace, never in
// play) runs the original.
ITC_NATIVE_ENTRY_ALWAYS(82593088) {
  
  if (ITC_FLAG(native_std_string)) {
    if (const auto text = ReplaceAll(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32 - 144)) {
      ctx.r3.u64 = *text;
      return;
    }
  }
  lifted::original::c82593088(ctx);
}

// The global strings' static set-ups: no arguments; r3 = atexit's.
#define ITC_STD_STRING_STATIC_INIT(address, function)                    \
  ITC_NATIVE_ENTRY_ALWAYS(address) {                                   \
    \
    if (NativeLifetime() && hooks::NativeAtexit()) {                     \
      hooks::GuestAtexit guest{ctx};                               \
      if (const auto result = function(guest.Call())) {            \
        ctx.r3.s64 = *result;                                            \
        return;                                                          \
      }                                                                  \
    }                                                                    \
    lifted::original::c##address(ctx);                        \
  }

ITC_STD_STRING_STATIC_INIT(825DA540, InitGlobalString8265EE7C)
ITC_STD_STRING_STATIC_INIT(825DA580, InitGlobalString8265EE98)

// For the fallback originals (docs/archived_docs/missing-functions.md).
// _Grow: r3 = the string, r4 = the new length, r5 = trim (its low byte); r3
// 1 when the new length isn't 0, else 0. The original where the port
// declines or off the allocation layer.
ITC_DIRECT_ENTRY(82091540) {
  if (NativeLifetime()) {
    if (const auto grown = Grow(ctx.r3.u32, ctx.r4.u32, (ctx.r5.u32 & 0xFF) != 0)) {
      ctx.r3.u64 = *grown ? 1 : 0;
      return;
    }
  }
  lifted::original::c82091540(ctx);
}
// String::Find: r3 = the string, r4 = the pattern, r5 = the match's offset
// (in and out), r6 = its length (out), r7 = where to start; r3 = the match
// or 0. Neither allocates nor frees.
ITC_DIRECT_ENTRY(82592970) {
  ctx.r3.u64 = Find(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32);
}
