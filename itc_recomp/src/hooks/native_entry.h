// A hand port's entry in the dispatch table (docs/archived_docs/rexglue-removal.md,
// "Before E1: the rewiring", stages 3 and 4): what was its adapter's body,
// run on our register view (lifted::Regs, named `ctx` so the body reads as
// it did) made from a call's arguments, without the SDK's context.
//
//   ITC_NATIVE_ENTRY(820B8CE0, ITC_FLAG(native_vehicle_accessors)) {
//     ctx.r3.u64 = uint32_t(ContactOtherObject(ctx.r3.u32));
//   }
//
// defines the entry and registers it under the address. The flag that once
// turned it on (off: the recompiled original) is no longer read: there's no
// recompiled code since the rewiring's stage 5. No override in the SDK's
// function table since stage 4: native code reaches it through the
// dispatch table (lifted::Call).
#pragma once

#include "guest.h"
#include "lifted/regs.h"
#include "lifted/sdk.h"

// The entry is `lifted::entry::e<address>` (declared for every entry in
// lifted/entries.h, written by tools/entry_list.py), so code that knows its
// callee calls it directly (docs/archived_docs/e5-native.md, step 0); it's also
// registered under its address for calls through pointers and vtables.
#define ITC_NATIVE_ENTRY_DEFINE(address, enabled)                                        \
  namespace lifted::entry {                                                              \
  lifted::Result e##address(const lifted::Args& args);                    \
  }                                                                                      \
  static void itc_entry_body_##address(lifted::Regs& ctx);                \
  lifted::Result lifted::entry::e##address(const lifted::Args& args) {    \
    lifted::Regs ctx(args);                                                              \
    itc_entry_body_##address(ctx);                                                 \
    return ctx.result();                                                                 \
  }                                                                                      \
  [[maybe_unused]] static const bool itc_entry_registered_##address =                    \
      lifted::RegisterEntry(0x##address, lifted::entry::e##address, (enabled));

#define ITC_NATIVE_ENTRY_BODY(address)                                                   \
  static void itc_entry_body_##address([[maybe_unused]] lifted::Regs& ctx)

#define ITC_NATIVE_ENTRY(address, flag)                                                  \
  ITC_NATIVE_ENTRY_DEFINE(address, &(flag))                                              \
  ITC_NATIVE_ENTRY_BODY(address)

// The same for an adapter whose body checks its own conditions (a flag
// among others, a diagnostic's skip): registered always on, the body's
// fallbacks to the original calling it through lifted::Sdk.
#define ITC_NATIVE_ENTRY_ALWAYS(address)                                                 \
  ITC_NATIVE_ENTRY_DEFINE(address, &lifted::kAlwaysOn)                                   \
  ITC_NATIVE_ENTRY_BODY(address)

// A hand port's direct entry (docs/archived_docs/missing-functions.md): the same
// `lifted::entry::e<address>` on our register view, but not registered in
// the dispatch table. For ports with no adapter that the fallback originals
// (lifted/originals.cpp) still call by a constant address: listed in
// lifted/entries.h, the originals call it directly.
// tools/entry_list.py finds it in src/ (a link-time optimized build drops
// it before anything calls it): an area's wrapper around it keeps DIRECT
// in its name and the address as its first argument.
#define ITC_DIRECT_ENTRY(address)                                                        \
  namespace lifted::entry {                                                              \
  lifted::Result e##address(const lifted::Args& args);                                   \
  }                                                                                      \
  static void itc_entry_body_##address(lifted::Regs& ctx);                               \
  lifted::Result lifted::entry::e##address(const lifted::Args& args) {                   \
    lifted::Regs ctx(args);                                                              \
    itc_entry_body_##address(ctx);                                                       \
    return ctx.result();                                                                 \
  }                                                                                      \
  ITC_NATIVE_ENTRY_BODY(address)

// An entry our threads start at (a thread's start routine: the list in
// "The kernel's entries"; once also an override in the SDK's function
// table, gone with the SDK's context in E4): an entry like any other.
#define ITC_KERNEL_ENTRY(address, flag) ITC_NATIVE_ENTRY(address, flag)
#define ITC_KERNEL_ENTRY_ALWAYS(address) ITC_NATIVE_ENTRY_ALWAYS(address)

// A step on our register view (an adapter's body split out):
// `name(lifted::Regs&)`. Followed by the body. (It once also
// defined a form on the SDK's context for the harnesses: gone in E4.)
#define ITC_REGS_STEP(name) \
  void name([[maybe_unused]] lifted::Regs& ctx)

// A step or an original named as a value (a table, a ternary, a
// std::function): its form on our register view.
#define ITC_REGS_FN(name) static_cast<void (*)(lifted::Regs&)>(&name)
