// The game's statically linked C runtime (docs/functions/c-runtime.md): the
// stack probe dropped, memset natively, and adapters in front of the string
// and character helpers in src/c_runtime/strings.cpp, and in front of the
// compiler's array helpers in src/c_runtime/arrays.cpp, and atexit and the
// exit lock in src/c_runtime/exit.cpp.

#include "memory/host_copy.h"
#include "guest.h"
#include "lifted/names.h"
#include "lifted/functions.h"
#include "lifted/entries.h"
#include "hooks/native_entry.h"
#include "lifted/originals.h"
#include "hooks/c_runtime.h"
#include "hooks/guest_call.h"
#include "hooks/heap.h"

#include "c_runtime/arrays.h"
#include "c_runtime/exit.h"
#include "c_runtime/format.h"
#include "c_runtime/parse.h"
#include "c_runtime/random.h"
#include "c_runtime/start_up.h"
#include "c_runtime/strings.h"
#include "schema/c_runtime.h"

#include "base/flags.h"

#include <cstring>
#include "lifted/sdk.h"




ITC_FLAG_BOOL(native_c_runtime, true, "ITC",
              "Run the C runtime's helpers natively instead of through the translated code: "
              "memset (sub_825A71D0); XAPI's vectorized memset (sub_822962B0, XMemSet) and copy (sub_82295890, XMemCpy, with its line copy sub_82296FE0 inside it); wcslen, wcscpy, wcscat and wcscmp "
              "(sub_825A9958, sub_825A7F30, sub_825A7EF8, sub_825A7EB0); mbtowc's single-byte "
              "path (sub_825B7EC8); strncpy, strcpy_s, strncmp, _stricmp, _strnicmp and its compare, "
              "strstr (sub_825A7F50, sub_825A9DD8, sub_825AACD0, sub_825AA100, sub_825AC710, "
              "sub_825AC6B0, sub_825A98A8); the second memcpy (sub_825A7830); memmove and memcpy_s "
              "(sub_825AA840, sub_825A7270); memmove_s (sub_825A7348); toupper, tolower, "
              "isalpha, isdigit, isalnum and isleadbyte (sub_825A8600, sub_825A8618, sub_825AB020, "
              "sub_825AB040, sub_825AB0A0, sub_825B6898); strtoul and strtoxl (sub_825A85E0, "
              "sub_825A82C8); ___dtold and _ld12tod (sub_825B6378, sub_825B69B8); atof, _atof_l, "
              "_fltin2, __strgtold12_l and __mtold12 (sub_825AB1C0, sub_825AB0C0, sub_825AFDC8, "
              "sub_825B36B8, sub_825B7F10); _fltout2 and $I10_OUTPUT (sub_825B6458, sub_825B8B48); %f's "
              "_cfltcvt_l, _cftof_l, _cftof2_l and _fptostr (sub_825AEB20, sub_825AE8E0, sub_825AE708, "
              "sub_825B61E8); write_char "
              "(sub_825AF000), write_multi_char (sub_825AF098), rand (sub_825A9BB8, the "
              "seed in the thread's guest C runtime data, found as _getptd does), sprintf and _vsnprintf (sub_825A93D0, "
              "sub_825AB010) with _vsnprintf_l and _output_l (sub_825AAF18, sub_825AF130), the wide write_char and _putwc_nolock "
              "(sub_825B1368, sub_825B7A80); __iob_func (sub_825AD4C0); the start-up's _cfltcvt_init (sub_825A6DB0, "
              "sub_825A6E48), _init_pointers (sub_825AA398) with its setters (sub_825AD140, "
              "sub_825AEE18, sub_825AFCB8, sub_825B3560, sub_825B3548: no adapters of their own), the empty "
              "destructor (sub_82106540), __initmbctable and setSBCS (sub_825B6958, sub_825B68C8); "
              "the compiler's vector constructor and destructor iterators (sub_820911A8, "
              "sub_820900C0: the elements' native functions called as plain C++, the empty "
              "destructor sub_82106540 skipped, any other called in the translated code); "
              "the exit lock (the C runtime's lock 8) as a host mutex for every user, through "
              "_lock sub_825B3430 and _unlock sub_825B32D0 for lock 8 (chosen at start-up, "
              "other locks the game's), and with --native_heap and --native_c_runtime_heap "
              "atexit (sub_825A7068) and _onexit (sub_825A6F60) over the game's table, and "
              "the table's set-up __onexitinit (sub_825A6F00) by the native calloc "
              "(checked by "
              "--run_harnesses=c_runtime and c_runtime_format). Those reached only from native callers have no "
              "adapters, and the flag switches their callers: wcslen, wcscmp, mbtowc, the wide write_char, "
              "strcpy_s, __ascii_strnicmp, "
              "strtoxl, ___dtold, _ld12tod, _atof_l, _fltin2, __strgtold12_l, __mtold12, $I10_OUTPUT, "
              "_fltout2, _cftof_l, _cftof2_l, _fptostr, _putwc_nolock, _cfltcvt_init, setSBCS, "
              "_onexit, _vsnprintf_l and _output_l");

ITC_FLAG_BOOL(native_memcpy, true, "ITC",
              "Copy natively in the C runtime's memcpy (sub_825A7410), inside its override in "
              "src/native/buffers.cpp that records copies for the renderer's memory mirrors: the "
              "host's memcpy where the two ranges don't share memory, the translated code "
              "otherwise (checked by --run_harnesses=c_runtime)");

ITC_FLAG_DECLARE(bool, native_c_runtime_heap);

bool hooks::CRuntimeExitHostLock() {
  static const bool host = ITC_FLAG(native_c_runtime);
  return host;
}

bool hooks::NativeAtexit() {
  return ITC_FLAG(native_c_runtime) && hooks::CRuntimeExitHostLock() &&
         ITC_FLAG(native_c_runtime_heap) && hooks::NativeHeapActive();
}

// --- The exit lock ---
//
// For lock 8 only, whatever --native_c_runtime says now
// (hooks::CRuntimeExitHostLock is fixed for the run, from the first _lock
// call at boot): every user of it takes the host mutex, the recompiled ones
// (the exit path) here. Other locks go to the originals. Lock 8 is made at
// boot (its table entry's +4 is 1), so the original's lazy creation
// (sub_825B32F0) is never its path.

// _lock: r3 = the lock number; r3 = its critical section (the original's
// argument to RtlEnterCriticalSection, which leaves r3).
ITC_NATIVE_ENTRY_ALWAYS(825B3430) {
  
  if (hooks::CRuntimeExitHostLock() && ctx.r3.u32 == c_runtime::kExitLock) {
    ctx.r3.u64 = c_runtime::LockExit();
    return;
  }
  lifted::original::c825B3430(ctx);
}

// _unlock: r3 = the lock number; r3 = its critical section, as _lock's.
ITC_NATIVE_ENTRY_ALWAYS(825B32D0) {
  
  if (hooks::CRuntimeExitHostLock() && ctx.r3.u32 == c_runtime::kExitLock) {
    ctx.r3.u64 = c_runtime::UnlockExit();
    return;
  }
  lifted::original::c825B32D0(ctx);
}

// atexit: r3 = the function; returns 0, or -1 when the table can't take it.
// _onexit (sub_825A6F60) has no adapter: only atexit calls it.
ITC_NATIVE_ENTRY_ALWAYS(825A7068) {
  
  if (hooks::NativeAtexit()) {
    if (const auto result = c_runtime::Atexit(ctx.r3.u32)) {
      ctx.r3.s64 = *result;
      return;
    }
  }
  lifted::original::c825A7068(ctx);
}

// __onexitinit: no arguments; r3 = 0, or 24 when calloc fails. Natively
// with --native_c_runtime and the C runtime's heap on the layer (the native
// calloc).
ITC_NATIVE_ENTRY_ALWAYS(825A6F00) {
  
  if (ITC_FLAG(native_c_runtime) && ITC_FLAG(native_c_runtime_heap) &&
      hooks::NativeHeapActive()) {
    if (const auto result = c_runtime::InitExitTable()) {
      ctx.r3.u64 = *result;
      return;
    }
  }
  lifted::original::c825A6F00(ctx);
}

int32_t hooks::GuestAtexit::Run(void* self, uint32_t function) {
  auto& call = *static_cast<GuestAtexit*>(self);
  call.ctx.r3.u64 = function;
  lifted::original::c825A7068(call.ctx);
  return call.ctx.r3.s32;
}

// __chkstk: r12 = minus the frame about to be made (4 KB or more). Reads one
// word every 4,096 bytes below r1 down to the new frame, touching the guard
// pages on the 360; the guest stack here is ordinary memory, so the reads do
// nothing and are left out. The callers only use r12 and r1 after it, both
// unchanged either way. Dropped: no fallback to the original.
ITC_NATIVE_ENTRY_ALWAYS(825A9934) {
  
}

// memset: r3 = destination, r4 = the value (its low byte), r5 = the count
// (32 bits); returns r3. The original stores bytes up to a word boundary,
// then words, then bytes: the same bytes in the end.
ITC_NATIVE_ENTRY(825A71D0, ITC_FLAG(native_c_runtime)) {
  const uint8_t value = ctx.r4.u8;
  if (memory::FillWithHandles(ctx.r3.u32, value, ctx.r5.u32)) {
    return;  // a host object
  }
  guest::ForEachHostPart(ctx.r3.u32, ctx.r5.u32,
                         [&](uint8_t* host, uint32_t, uint32_t bytes) {
                           std::memset(host, value, bytes);
                         });
}

// XAPI's vectorized memset (probably XMemSet): r3 = destination, r4 = the
// value (its low byte), r5 = the count (32 bits); r3 comes back unchanged.
// The original's scratch below r1 (its vector and counters, dead after it
// returns) isn't written.
ITC_NATIVE_ENTRY(822962B0, ITC_FLAG(native_c_runtime)) {
  c_runtime::XMemSet(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
}

// XAPI's vectorized copy (probably XMemCpy): r3 = destination, r4 = source,
// r5 = the count (32 bits); r3 comes back unchanged. Ranges that may share
// memory, and a byte loop step that never counts down to 0, go to the
// original. Its scratch below r1 isn't written; like the original, its copies
// aren't recorded for the renderer's mirrors (memcpy's wrapper does that).
ITC_NATIVE_ENTRY_ALWAYS(82295890) {
  
  if (!ITC_FLAG(native_c_runtime) ||
      !c_runtime::XMemCpy(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32)) {
    lifted::original::c82295890(ctx);
  }
}

// wcscpy: r3 = destination, r4 = source; returns r3 (left as it is).
ITC_NATIVE_ENTRY(825A7F30, ITC_FLAG(native_c_runtime)) {
  c_runtime::Wcscpy(ctx.r3.u32, ctx.r4.u32);
}

// wcscat: r3 = destination, r4 = source; returns r3 (left as it is).
ITC_NATIVE_ENTRY(825A7EF8, ITC_FLAG(native_c_runtime)) {
  c_runtime::Wcscat(ctx.r3.u32, ctx.r4.u32);
}

// strncpy: r3 = destination, r4 = source, r5 = count; returns r3.
ITC_NATIVE_ENTRY(825A7F50, ITC_FLAG(native_c_runtime)) {
  c_runtime::Strncpy(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
}

// strncmp: r3, r4 = strings, r5 = count.
ITC_NATIVE_ENTRY(825AACD0, ITC_FLAG(native_c_runtime)) {
  ctx.r3.s64 = c_runtime::Strncmp(ctx.r3.u32, ctx.r4.u32, ctx.r5.s32);
}

// _stricmp: r3, r4 = strings.
ITC_NATIVE_ENTRY(825AA100, ITC_FLAG(native_c_runtime)) {
  ctx.r3.s64 = c_runtime::Stricmp(ctx.r3.u32, ctx.r4.u32);
}

// _strnicmp: r3, r4 = strings, r5 = count. A null string or a count above
// INT_MAX (EINVAL through _errno, never seen in play) stays on the
// recompiled path.
ITC_NATIVE_ENTRY_ALWAYS(825AC710) {
  
  if (!ITC_FLAG(native_c_runtime) || ctx.r3.u32 == 0 || ctx.r4.u32 == 0 ||
      ctx.r5.u32 > 0x7FFFFFFFu) {
    lifted::original::c825AC710(ctx);
    return;
  }
  ctx.r3.s64 = c_runtime::AsciiStrnicmp(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
}

// strstr: r3 = string, r4 = what to find; returns the match (r3 moved on by
// its offset, as the original's register is) or 0.
ITC_NATIVE_ENTRY(825A98A8, ITC_FLAG(native_c_runtime)) {
  const int64_t offset = c_runtime::Strstr(ctx.r3.u32, ctx.r4.u32);
  ctx.r3.u64 = offset < 0 ? 0 : ctx.r3.u64 + uint64_t(offset);
}

// The second memcpy: r3 = destination, r4 = source, r5 = count; returns r3.
// Like the original, not seen by the native renderer's memory mirrors
// (unlike sub_825A7410's wrapper).
ITC_NATIVE_ENTRY(825A7830, ITC_FLAG(native_c_runtime)) {
  c_runtime::CopyForward(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
}

// memmove: r3 = destination, r4 = source, r5 = count; returns r3 (left as it
// is). Equal (as signed words, the original's cmpw) does nothing; a
// destination below the source is the original's tail call to memcpy (its
// override, which the mirrors' bookkeeping sees); above it, the backward
// copy natively where c_runtime::MemmoveDown can tell it gives the same
// bytes, else the original. The original also leaves r0, r4, r5, r7 to r10,
// ctr and cr0 changed; no caller reads them before setting them.
ITC_NATIVE_ENTRY(825AA840, ITC_FLAG(native_c_runtime)) {
  if (ctx.r3.s32 == ctx.r4.s32) {
    return;
  }
  if (ctx.r3.s32 < ctx.r4.s32) {
    lifted::Enter(ctx, game::memcpy_825A7410);
    return;
  }
  if (!c_runtime::MemmoveDown(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32)) {
    lifted::original::c825AA840(ctx);
  }
}

// memmove_s: r3 = destination, r4 = its size, r5 = source, r6 = count; r3 =
// 0. The paths c_runtime::MemmoveS leaves to the original (its errors, a
// copy memcpy's override records for the mirrors, a copy its checks refuse)
// run it from the start, nothing having been copied.
ITC_NATIVE_ENTRY_ALWAYS(825A7348) {
  
  if (ITC_FLAG(native_c_runtime)) {
    if (const auto r3 = c_runtime::MemmoveS(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32,
                                            ctx.r6.u32)) {
      ctx.r3.u64 = *r3;
      return;
    }
  }
  lifted::original::c825A7348(ctx);
}

// memcpy_s: r3 = destination, r4 = its size, r5 = source, r6 = count;
// returns 0. A count of 0 does nothing; otherwise the copy is memcpy's (its
// override, called from where the original calls it, so the mirrors'
// bookkeeping sees the same caller). A null destination or source or a
// count above the size (memset, then EINVAL or ERANGE through _errno and
// _invalid_parameter, never seen in play) stays on the recompiled path. Its
// callers read no register but r3 after it.
ITC_NATIVE_ENTRY(825A7270, ITC_FLAG(native_c_runtime)) {
  if (ctx.r6.u32 == 0) {
    ctx.r3.u64 = 0;
    return;
  }
  if (ctx.r3.u32 == 0 || ctx.r5.u32 == 0 || ctx.r4.u32 < ctx.r6.u32) {
    lifted::original::c825A7270(ctx);
    return;
  }
  const uint64_t lr = ctx.lr;
  ctx.r4.u64 = ctx.r5.u64;
  ctx.r5.u64 = ctx.r6.u64;
  ctx.lr = 0x825A72F0;
  lifted::Enter(ctx, game::memcpy_825A7410);
  ctx.lr = lr;
  ctx.r3.u64 = 0;
}

// toupper and tolower: r3 = character; the step added to the whole
// register, as the originals do.
ITC_NATIVE_ENTRY(825A8600, ITC_FLAG(native_c_runtime)) {
  ctx.r3.u64 += uint64_t(int64_t(c_runtime::ToUpperStep(ctx.r3.s32)));
}

ITC_NATIVE_ENTRY(825A8618, ITC_FLAG(native_c_runtime)) {
  ctx.r3.u64 += uint64_t(int64_t(c_runtime::ToLowerStep(ctx.r3.s32)));
}

// isalpha, isdigit and isalnum: r3 = character; the C locale's table.
ITC_NATIVE_ENTRY(825AB020, ITC_FLAG(native_c_runtime)) {
  ctx.r3.u64 = c_runtime::CTypeC(ctx.r3.u32, 0x103);
}

ITC_NATIVE_ENTRY(825AB040, ITC_FLAG(native_c_runtime)) {
  ctx.r3.u64 = c_runtime::CTypeC(ctx.r3.u32, 4);
}

ITC_NATIVE_ENTRY(825AB0A0, ITC_FLAG(native_c_runtime)) {
  ctx.r3.u64 = c_runtime::CTypeC(ctx.r3.u32, 0x107);
}

// isleadbyte: r3 = character; the current locale's table.
ITC_NATIVE_ENTRY(825B6898, ITC_FLAG(native_c_runtime)) {
  ctx.r3.u64 = c_runtime::IsLeadByte(ctx.r3.u32);
}

// strtoxl's work for strtoul (strtoxl itself has no adapter: strtoul, its
// only caller in play, is native): the string, the end pointer out, the
// base and the flags. Its _errno paths and a multibyte locale stay on the
// recompiled path.
namespace {

bool StrToXl(uint32_t string, uint32_t end_out, int32_t radix, uint32_t flags,
             uint64_t* result) {
  uint32_t end = 0;
  if (!c_runtime::StrToXl(string, radix, flags, end_out != 0, &end, result)) {
    return false;
  }
  if (end_out != 0) {
    schema::EndPointerOut(end_out).set_end(end);
  }
  return true;
}

}  // namespace

// strtoul: r3 = string, r4 = end pointer out, r5 = base; strtoxl unsigned.
ITC_NATIVE_ENTRY_ALWAYS(825A85E0) {
  
  uint64_t result = 0;
  if (!ITC_FLAG(native_c_runtime) ||
      !StrToXl(ctx.r3.u32, ctx.r4.u32, ctx.r5.s32, 1, &result)) {
    lifted::original::c825A85E0(ctx);
    return;
  }
  ctx.r3.u64 = result;
}

// atof: r3 = the string; returns the double in f1 (_atof_l's work: _atof_l
// has no adapter, as atof is its only caller in play). A null string and a
// multibyte locale's space test run the original. Its callers read only f1
// after it (the original leaves r3 pointing into its finished frame).
namespace {

bool Atof(lifted::Regs& ctx) {
  uint64_t bits;
  if (!ITC_FLAG(native_c_runtime) || !c_runtime::AtofL(ctx.r3.u32, &bits)) {
    return false;
  }
  ctx.fpscr.disableFlushMode();
  ctx.f1.u64 = bits;
  return true;
}

}  // namespace

ITC_NATIVE_ENTRY_ALWAYS(825AB1C0) {
  
  if (!Atof(ctx)) {
    lifted::original::c825AB1C0(ctx);
  }
}

// _cftof_l's work for _cfltcvt_l (_cftof_l has no adapter: _cfltcvt_l's 'f'
// is its only call in play). r3 = the double's address, r4 = the buffer, r5
// = its size, r6 = the precision, r7 = the locale (not used); returns 0.
// c_runtime::Cftof does _fltout2, _fptostr and _cftof2_l natively; where it
// can't (the error paths through _errno, never seen in play; a buffer in the
// physical views or across two views), the original runs. The original
// leaves r4 to r12 changed; its callers (_cfltcvt_l's and sub_825AEB70's
// tail calls, so _output_l) read none of them. (Its frame, with _fltout2's
// result and digits, is below the caller's stack pointer: not written.)
namespace {
ITC_REGS_STEP(CftofL) {
  if (!c_runtime::Cftof(schema::DoubleValue(ctx.r3.u32).bits(), ctx.r4.u32, ctx.r5.u32,
                        ctx.r6.s32)) {
    lifted::original::c825AE8E0(ctx);
    return;
  }
  ctx.r3.u64 = 0;
}
}  // namespace

// _cfltcvt_l: r3 = the double's address, r4 = the buffer, r5 = its size, r6
// = the format character, r7 = the precision, r8 = caps, r9 = the locale.
// The original's dispatch, with its register moves: 'e' and 'E' to
// sub_825AE1A8, 'f' to _cftof_l (natively, above), 'a' and 'A' to
// sub_825AE2C0, the rest ('g', 'G') to sub_825AE9D0; only 'f' was seen in
// play, the others stay recompiled. Its one caller, _output_l's indirect
// call through the table at 0x8266BA5C, reads no register after it.
ITC_NATIVE_ENTRY(825AEB20, ITC_FLAG(native_c_runtime)) {
  const int32_t format = ctx.r6.s32;
  // (r11 = r6, the original's switch value, was a leftover: none reads it)
  ctx.r6.u64 = ctx.r7.u64;
  ctx.r7.u64 = ctx.r8.u64;
  ctx.r8.u64 = ctx.r9.u64;
  if (format == 'e' || format == 'E') {
    lifted::Enter(ctx, game::_cftoe_l);
  } else if (format == 'f') {
    ctx.r7.u64 = ctx.r8.u64;
    CftofL(ctx);
  } else if (format == 'a' || format == 'A') {
    lifted::Enter(ctx, lifted::e825AE2C0);
  } else {
    lifted::Enter(ctx, game::_cftog_l);
  }
}

// write_char: r3 = the character, r4 = the stream, r5 = the count. Where
// the original would call _flsbuf (no room left; never seen in play), the
// original runs instead. r3 as the original leaves it: the byte when stored.
ITC_NATIVE_ENTRY(825AF000, ITC_FLAG(native_c_runtime)) {
  const int32_t done = c_runtime::WriteChar(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
  if (done < 0) {
    lifted::original::c825AF000(ctx);
    return;
  }
  if (done == 1) {
    ctx.r3.u64 = ctx.r3.u32 & 0xFF;
  }
}

// write_multi_char: r3 = the string, r4 = its length, r5 = the stream, r6 =
// the count. Where the original might reach _flsbuf or _errno (never seen in
// play), or the buffer lands on the stream or the count, the original runs.
// r3 is left as the original leaves it (the last character written, when
// any); its callers read no register it changes.
ITC_NATIVE_ENTRY_ALWAYS(825AF098) {
  
  int32_t last;
  if (!ITC_FLAG(native_c_runtime) ||
      !c_runtime::WriteMultiChar(ctx.r3.u32, ctx.r4.s32, ctx.r5.u32, ctx.r6.u32, &last)) {
    lifted::original::c825AF098(ctx);
    return;
  }
  if (last >= 0) {
    ctx.r3.u64 = uint32_t(last);
  }
}

// sprintf: r3 = the buffer, r4 = the format, r5 to r10 and the stack the
// arguments: stored into the caller's parameter area (r1 + 32 to + 72) as
// the original does, the va_list from there; _output_l's frame where the
// original's would be (144 and 1,328 bytes down). r3 the count
// (zero-extended, as the original's lwz leaves it). Where the native
// version declines (format.h), the original runs.
ITC_NATIVE_ENTRY(825A93D0, ITC_FLAG(native_c_runtime)) {
  const uint64_t registers[6] = {ctx.r5.u64, ctx.r6.u64, ctx.r7.u64,
                                 ctx.r8.u64, ctx.r9.u64, ctx.r10.u64};
  for (uint32_t i = 0; i < 6; i++) {
    guest::StoreU32(ctx.r1.u32 + 32 + 8 * i, uint32_t(registers[i] >> 32));
    guest::StoreU32(ctx.r1.u32 + 36 + 8 * i, uint32_t(registers[i]));
  }
  int32_t count;
  if (!c_runtime::Sprintf(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32 + 32,
                          ctx.r1.u32 - 144 - 1328, &count)) {
    lifted::original::c825A93D0(ctx);
    return;
  }
  ctx.r3.u64 = uint32_t(count);
}

// _vsnprintf: r3 = the buffer, r4 = the count, r5 = the format, r6 = the
// va_list: _vsnprintf_l's work with no locale (it tail-calls it, so
// _output_l's frame is 144 and 1,328 bytes down). r3 the count
// (zero-extended). Where the native version declines (format.h), the
// original runs.
ITC_NATIVE_ENTRY_ALWAYS(825AB010) {
  
  int32_t count;
  if (!ITC_FLAG(native_c_runtime) ||
      !c_runtime::Vsnprintf(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32,
                            ctx.r1.u32 - 144 - 1328, &count)) {
    lifted::original::c825AB010(ctx);
    return;
  }
  ctx.r3.u64 = uint32_t(count);
}

// __iob_func: returns the stream table (sign-extended, as the original's
// lis and addi leave it).
ITC_NATIVE_ENTRY(825AD4C0, ITC_FLAG(native_c_runtime)) {
  ctx.r3.s64 = int32_t(c_runtime::kStreams);
}

// The start-up's pieces (src/c_runtime/start_up.cpp), each run once at boot.

// Branches to _cfltcvt_init.
ITC_NATIVE_ENTRY(825A6E48, ITC_FLAG(native_c_runtime)) {
  c_runtime::InitFloatConversions();
}

// _init_pointers' setters (sub_825AD140, sub_825AEE18, sub_825AFCB8,
// sub_825B3560, sub_825B3548) have no adapters: only _init_pointers' plain
// C++ calls them.

// _init_pointers: no arguments; r3 left 0, as the original's last setter
// call leaves it.
ITC_NATIVE_ENTRY(825AA398, ITC_FLAG(native_c_runtime)) {
  c_runtime::InitPointers();
  ctx.r3.u64 = 0;
}

// The empty destructor (blr): every register left.
ITC_NATIVE_ENTRY(82106540, ITC_FLAG(native_c_runtime)) {
  c_runtime::EmptyDestructor();
}

// __initmbctable: returns 0.
ITC_NATIVE_ENTRY(825B6958, ITC_FLAG(native_c_runtime)) {
  ctx.r3.s64 = c_runtime::InitMbcTable();
}


// --- The compiler's array helpers (src/c_runtime/arrays.cpp) ---

namespace {

struct ArrayCall {
  lifted::Regs* ctx;
  uint32_t return_address;  // after the original's bctrl
};

// An element's function the native code doesn't know (none in play since
// sub_82101D20, the race data's records', is native), called through its
// pointer from a frame
// like the original's (128 bytes, its back chain written), r3 = the element.
void CallElement(void* user, uint64_t function, uint64_t element) {
  auto& call = *static_cast<ArrayCall*>(user);
  lifted::Regs& ctx = *call.ctx;
  guest_call::InFrame(ctx, 128, call.return_address, [&](uint32_t) {
    ctx.r3.u64 = element;
    ctx.ctr.u64 = function;
    lifted::CallFromContext(ctx, ctx.ctr.u32);
  });
}

}  // namespace

// `vector constructor iterator': r3 = the array, r4 = the element size,
// r5 = the count, r6 = the constructor.
ITC_NATIVE_ENTRY(820911A8, ITC_FLAG(native_c_runtime)) {
  ArrayCall call{&ctx, 0x820911D4};
  c_runtime::VectorConstruct(ctx.r3.u64, ctx.r4.u64, ctx.r5.u64, ctx.r6.u64, CallElement,
                             &call);
}

// `vector destructor iterator': r3 = the array, r4 = the element size,
// r5 = the count, r6 = the destructor.
ITC_NATIVE_ENTRY(820900C0, ITC_FLAG(native_c_runtime)) {
  ArrayCall call{&ctx, 0x820900F4};
  c_runtime::VectorDestruct(ctx.r3.u64, ctx.r4.u64, ctx.r5.u64, ctx.r6.u64, CallElement,
                            &call);
}

// rand: the guest calls of the per-thread data's lookup through the function
// table (r1, r3 and r4 as set, lr), r1 and lr put back.
namespace {
struct ThreadDataUser {
  lifted::Regs& ctx;
};
uint64_t ThreadDataGuest(void* user, uint32_t function, uint32_t r1, uint32_t lr, int set,
                         uint64_t r3, uint64_t r4) {
  auto& self = *static_cast<ThreadDataUser*>(user);
  lifted::Regs& ctx = self.ctx;
  const uint64_t stack = ctx.r1.u64, saved_lr = ctx.lr;
  ctx.r1.u64 = r1;
  if (set >= 1) {
    ctx.r3.u64 = r3;
  }
  if (set >= 2) {
    ctx.r4.u64 = r4;
  }
  ctx.lr = lr;
  lifted::CallFromContext(ctx, function);
  ctx.r1.u64 = stack;
  ctx.lr = saved_lr;
  return ctx.r3.u64;
}
}  // namespace

void hooks::CRuntimeRand(lifted::Regs& ctx) {
  ThreadDataUser user{ctx};
  const c_runtime::ThreadDataCall call{&ThreadDataGuest, &user};
  const uint64_t r3 = c_runtime::Rand(ctx.r1.u32, call);
  ctx.r3.u64 = r3;
}

ITC_NATIVE_ENTRY(825A9BB8, ITC_FLAG(native_c_runtime)) {
  hooks::CRuntimeRand(ctx);
}

// For the fallback originals (docs/archived_docs/missing-functions.md): _putwc_nolock, as
// its removed adapter did. r3 = the UTF-16 unit, r4 = the stream; r3 left as
// it came. Only string streams natively: the console, file streams and no
// room left (_flswbuf) run the original. (The original also stores the unit
// in its caller's frame, at r1 + 22: no caller reads it.)
ITC_DIRECT_ENTRY(825B7A80) {
  if (!ITC_FLAG(native_c_runtime) || !c_runtime::PutwcString(ctx.r3.u16, ctx.r4.u32)) {
    lifted::original::c825B7A80(ctx);
  }
}

// For the fallback originals (docs/archived_docs/missing-functions.md): _cftof_l, as the
// step above (r3 = the double's address, r4 = the buffer, r5 = its size, r6 =
// the precision; r3 0, the original where the port declines).
ITC_DIRECT_ENTRY(825AE8E0) { CftofL(ctx); }
