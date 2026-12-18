// The render command handlers (the table at 0x8265EDE0; see
// docs/gpu-functions.md), wrapped to pass each command on before it runs.

#include "hooks/replay_commands.h"
#include "lifted/names.h"
#include "lifted/entries.h"
#include "lifted/originals.h"
#include "hooks/native_entry.h"

#include "debug/replay_stats.h"
#include "hooks/draw_packets.h"
#include "guest.h"
#include "native/renderer.h"
#include "native/state.h"

#include "base/flags.h"
#include "command_list/command_list.h"
#include "base/log.h"
#include "graphics/inline_draws.h"
#include "graphics/render_queue.h"
#include "graphics/resolve.h"
#include "graphics/video_output.h"
#include "hooks/guest_call.h"
#include "lifted/sdk.h"
#include "hooks/single_commands.h"
#include "render/state.h"

#include <iterator>
#include <set>
#include <utility>

ITC_FLAG_DECLARE(bool, native_single_commands);
ITC_FLAG_DECLARE(bool, native_device_shaders);
ITC_FLAG_BOOL(native_replay_commands, true, "ITC",
              "Run the render command replay's command handlers (the table 0x8265EDE0, "
              "docs/functions/functions.md's Command::* rows: sub_8258FBD0 to sub_82591798 and "
              "command 7's sub_8258FD48) and the frame's end resolve "
              "(VideoOutput::ResolveFrontBuffer sub_8258D998) natively inside their wraps "
              "instead of through the "
              "translated code (the same writes; the device's native setters called as plain "
              "C++, everything else a guest call; checked by frame dumps, as the render path's "
              "code is)");

ITC_FLAG_BOOL(native_inline_draws, true, "ITC",
              "Run the graphics library's BeginVertices (sub_825BD8F0), EndVertices "
              "(sub_825BDDA0), BeginIndexedVertices (sub_825BDDC0) and DrawVertices "
              "(sub_825BE300) natively inside their wraps (src/graphics/inline_draws.h): the "
              "dirty state's flush, the segment's end and the space reserved kept, their GPU "
              "packets and draw chain records dropped; checked by frame dumps");

ITC_FLAG_BOOL(native_resolve, true, "ITC",
              "Run the graphics library's Device::Resolve (sub_822AFA58) natively inside its "
              "wrap (src/graphics/resolve.h): the copy and clear registers in the register "
              "shadow, the dirty masks, the flags, the texture's fences and the fence list kept, "
              "its GPU packets dropped; checked by frame dumps");

namespace rc = graphics::replay_commands;
namespace inline_draws = graphics::inline_draws;

rc::GuestCall hooks::ReplayCall(lifted::Regs& ctx) {
  return [&ctx](uint32_t function, uint32_t sp, uint32_t return_address,
                      std::initializer_list<uint64_t> args, std::optional<double> f1) {
    const uint64_t stack = ctx.r1.u64;
    ctx.r1.u64 = sp;
    // r3 to r10, in order in the view.
    lifted::Temp* reg = &ctx.r3;
    for (uint64_t value : args) {
      (reg++)->u64 = value;
    }
    if (f1) {
      ctx.f1.f64 = *f1;
    }
    ctx.lr = return_address;
    lifted::CallFromContext(ctx, function);
    ctx.r1.u64 = stack;
    ctx.fpscr.disableFlushMode();
    return ctx.r3.u64;
  };
}

// Command handlers, wrapped so the stats logger and the native renderer
// see every command. Command 7 (sub_8258FD48) has its own entry below.
// Ids 0, 36 and 37 (sub_82304258) aren't wrapped: that function is also
// used elsewhere, and they do nothing. Inside the wrap, the handler's work
// is its plain C++ (src/graphics/replay_commands.h) with
// --native_replay_commands; without it the program stops (the originals
// read the payloads in the 360's order, the slots are host order:
// command_list.h). `body` is the plain C++
// call, with payload (r3), arg1 (r4), arg2 (r5), sp (r1) and call (the
// guest calls) in scope; it leaves r3.
#define REPLAY_COUNTED_HANDLER(address, id, body)                                 \
  ITC_NATIVE_ENTRY_ALWAYS(address) {                                              \
    \
    uint32_t payload = ctx.r3.u32, arg1 = ctx.r4.u32, arg2 = ctx.r5.u32;           \
    debug::ReplayStats_OnCommand(id, payload, arg1, arg2);                    \
    native::Renderer_OnCommand(id, payload, arg1, arg2);                      \
    uint32_t outer_command = native::g_current_command;                             \
    native::g_current_command = id;                                                 \
    native::g_command_serial++;                                                     \
    if (ITC_FLAG(native_replay_commands)) {                                         \
      [[maybe_unused]] const uint32_t sp = ctx.r1.u32;                              \
      [[maybe_unused]] const rc::GuestCall call = hooks::ReplayCall(ctx);    \
      ctx.fpscr.disableFlushMode();                                                 \
      ctx.r3.u64 = (body);                                                          \
    } else {                                                                        \
      /* The originals read the payload in the 360's order; the list's */          \
      /* slots are host order (command_list.h). */                                  \
      command_list::HostOrderStop("a render command's original handler "            \
                                  "(--native_replay_commands off)");                \
    }                                                                               \
    native::g_current_command = outer_command;                                      \
  }

namespace native {
uint32_t g_current_command = 0;
uint32_t g_command_serial = 0;
}

// Inline vertex draws (DrawPrimitiveUP, command 19, and the helper object's
// draws, command 15; see "Inline vertex draws" in docs/gpu-functions.md):
// BeginVertices (sub_825BD8F0: device, primitive type, vertex count, stride
// in bytes) returns where in the command buffer the caller copies the
// vertices; End (sub_825BDDA0) follows the copy, so the native renderer
// draws them then.
namespace {
struct PendingInline {
  bool pending = false;
  uint32_t type, count, stride, data, caller;
} g_pending_inline;
// Library calls that draw or resolve made outside a replayed command (e.g.
// the front buffer resolve), logged once per function and caller.
std::set<std::pair<uint32_t, uint32_t>> g_logged_outside;
void LogOutside(const char* what, uint32_t function, uint32_t caller, uint32_t command) {
  if (!g_logged_outside.insert({function, caller}).second) {
    return;
  }
  ITC_LOG_INFO("native renderer: {} ({:08X}) called from {:08X} in command {}{}", what, function,
               caller, command, command ? "" : " (outside the command list)");
}
}  // namespace

ITC_NATIVE_ENTRY_ALWAYS(825BD8F0) {
  
  uint32_t type = ctx.r4.u32, count = ctx.r5.u32, stride = ctx.r6.u32;
  uint32_t caller = uint32_t(ctx.lr);
  if (ITC_FLAG(native_inline_draws)) {
    lifted::Enter(ctx, [](const lifted::Args& a) -> lifted::Result {
      return {inline_draws::BeginVertices(uint32_t(a.r1), a.r13, uint32_t(a.r[0]),
                                          uint32_t(a.r[2]), uint32_t(a.r[3])),
              a.f[0]};
    });
  } else {
    lifted::original::c825BD8F0(ctx);
  }
  g_pending_inline = {ctx.r3.u32 != 0, type, count, stride, ctx.r3.u32, caller};
}

ITC_NATIVE_ENTRY_ALWAYS(825BDDA0) {
  
  PendingInline draw = g_pending_inline;
  g_pending_inline.pending = false;
  // The replay's inline draws (commands 15 and 19) are our renderer's
  // (render::DrawUP); one made otherwise is logged, not drawn.
  if (draw.pending) {
    LogOutside("an inline vertex draw, not drawn, BeginVertices", 0x825BD8F0, draw.caller,
               native::g_current_command);
  }
  if (ITC_FLAG(native_inline_draws)) {
    inline_draws::EndVertices(ctx.r3.u32);  // r3 left as the device, as the original
    return;
  }
  lifted::original::c825BDDA0(ctx);
}

// Command 7, set shader constants (render thread): r3 = payload, r4 =
// register count, r5 = packed stage/type/start/count. The upload is
// Command::SetShaderConstants' plain C++ (src/graphics/replay_commands.h)
// with --native_replay_commands; without it the program stops (the slots
// are host order, command_list.h).
ITC_NATIVE_ENTRY_ALWAYS(8258FD48) {
  const uint32_t payload = ctx.r3.u32, count = ctx.r4.u32, packed = ctx.r5.u32;
  debug::ReplayStats_OnCommand(7, payload, count, packed);
  native::Renderer_OnCommand(7, payload, count, packed);
  if (!ITC_FLAG(native_replay_commands)) {
    command_list::HostOrderStop("Command::SetShaderConstants' original (sub_8258FD48)");
  }
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = rc::SetShaderConstants(payload, count, packed, ctx.r1.u32, hooks::ReplayCall(ctx));
}

REPLAY_COUNTED_HANDLER(8258FBD0, 1, rc::SetRenderStates(payload, arg1, sp, call))
REPLAY_COUNTED_HANDLER(8258FC30, 2, rc::SetSamplerStates(payload, arg1, sp, call))
REPLAY_COUNTED_HANDLER(8258FC90, 3, rc::SetBlendControls(payload, arg1))
REPLAY_COUNTED_HANDLER(8258FCE0, 4, rc::SetTextures(payload, arg1, sp, call))
REPLAY_COUNTED_HANDLER(8258E9F8, 5, rc::InlineVertices(payload, arg1))
REPLAY_COUNTED_HANDLER(8258EA20, 6, rc::InlineIndices(payload, arg1, arg2))
REPLAY_COUNTED_HANDLER(8258FF50, 8, rc::SetVertexShaders(payload, arg1, sp, call))
REPLAY_COUNTED_HANDLER(8258FFA0, 9, rc::SetPixelShaders(payload, arg1, sp, call))
REPLAY_COUNTED_HANDLER(8258FFF0, 10, rc::SetVertexDeclarations(payload, arg1, sp, call))
REPLAY_COUNTED_HANDLER(82590040, 11, rc::SetStreamSources(payload, arg1, sp, call))
REPLAY_COUNTED_HANDLER(825900B8, 12, rc::SetIndices(payload, arg1, sp, call))
REPLAY_COUNTED_HANDLER(8258EA58, 13, rc::SetUpDrawer(payload, arg1, sp, call))  // also 14: one handler
REPLAY_COUNTED_HANDLER(82590108, 15, rc::DrawerDraw(arg1, sp, call))
REPLAY_COUNTED_HANDLER(825901B0, 16, rc::DrawerDrawIndexed(arg1, sp, call))
REPLAY_COUNTED_HANDLER(82590268, 17, rc::DrawVertices(payload, arg1, sp, call))
REPLAY_COUNTED_HANDLER(825902E0, 18, rc::DrawIndexedVertices(payload, arg1, sp, call))
REPLAY_COUNTED_HANDLER(82590360, 19, rc::DrawVerticesUP(payload, arg1, sp, call))
REPLAY_COUNTED_HANDLER(825903D8, 20, rc::ReleaseResources(payload, arg1, sp, call))
REPLAY_COUNTED_HANDLER(8258EAD0, 21, rc::Skip(arg1))
REPLAY_COUNTED_HANDLER(82591798, 22, rc::DeferRelease(payload, arg1, sp, call))
REPLAY_COUNTED_HANDLER(82590428, 23, rc::SetRenderTargets(payload, arg1))
REPLAY_COUNTED_HANDLER(82590478, 24, rc::SetDepthStencilSurfaces(payload, arg1))
REPLAY_COUNTED_HANDLER(825904C8, 25, rc::Resolves(payload, arg1, sp, call))
REPLAY_COUNTED_HANDLER(82590620, 26, rc::Clears(payload, arg1, sp, call))
REPLAY_COUNTED_HANDLER(82590698, 27, rc::DrawIndexedVerticesUP(payload, arg1, sp, call))
REPLAY_COUNTED_HANDLER(8258EAE0, 28, rc::Callbacks(payload, arg1, sp, call))
REPLAY_COUNTED_HANDLER(82590768, 29, rc::RestoreSurfaces(payload, arg1))
REPLAY_COUNTED_HANDLER(82590860, 30, rc::SetViewports(payload, arg1, sp))
REPLAY_COUNTED_HANDLER(825908E0, 31, rc::SetScissorRects(payload, arg1, sp))
REPLAY_COUNTED_HANDLER(82590968, 32, rc::BeginTiling(payload, arg1, sp, call))
REPLAY_COUNTED_HANDLER(825909E8, 33, rc::EndTiling(payload, arg1, sp, call))
REPLAY_COUNTED_HANDLER(82590A68, 34, rc::SaveSurfaces(arg1, sp, call))
REPLAY_COUNTED_HANDLER(82590AD0, 35, rc::RestoreSavedSurfaces(arg1))

namespace {
// The handlers the direct path takes, by command id (the table 0x8265EDE0's
// entries for them); 0 for the others.
constexpr uint32_t kDirectHandlers[] = {
    0,           0x8258FBD0, 0x8258FC30, 0x8258FC90, 0x8258FCE0, 0,  // 0-5
    0,           0x8258FD48, 0x8258FF50, 0x8258FFA0, 0x8258FFF0, 0x82590040,  // 6-11
    0x825900B8,  0,          0,          0,          0,          0,  // 12-17
    0x825902E0,  // 18
};

// Command 8, Command::SetVertexShaders (sub_8258FF50; rc::SetVertexShaders'
// steps): in its 128-byte frame below `sp`, each item's shader set by
// D3DDevice_SetVertexShader as its guest call runs it
// (hooks::SetVertexShaderDirect: the call's registers made only for the
// guest calls it makes, `f1` carried from call to call), the float mode put
// back after one that made a guest call (the call's own step; otherwise
// already so), then our renderer's.
uint32_t SetVertexShaders(const lifted::Regs& replay, uint32_t items, uint32_t count,
                          uint32_t arg2, uint32_t sp, double& f1) {
  ITC_NATIVE_RUNNING("sub_8258FF50 Command::SetVertexShaders");
  const uint32_t frame = sp - 128;
  guest::StoreU32(frame, sp);
  for (uint32_t i = 0, item = items; i < count; i++, item += 16) {
    const uint32_t device = guest::LoadU32(0x8296BD90);  // rc::Device()
    const uint32_t shader = command_list::Load(item);  // host order
    bool called = false;
    hooks::SetVertexShaderDirect(replay, frame, device, shader, arg2, f1, called);
    if (called) {
      lifted::ScalarFloatMode();
    }
    render::SetVertexShader(command_list::Load(item));
  }
  return count;
}

}  // namespace

namespace {

// The direct bodies' `call`: they make none. At namespace scope, so taking
// it isn't a guarded static's check (a TLS read under Windows) per command.
const rc::GuestCall kNoCalls;

// Whether the direct path takes command `id`, whose handler in the table
// is `function`: its handler is the original's in the table (kDirectHandlers),
// --native_replay_commands is on (else the guest call, which stops),
// command 8 only with --native_device_shaders (else its call runs the
// recompiled SetVertexShader with refcount.cpp's skip).
bool TakesDirect(uint32_t id, uint32_t function) {
  if (id >= std::size(kDirectHandlers) || kDirectHandlers[id] != function || function == 0) {
    return false;
  }
  if (!ITC_FLAG(native_replay_commands)) {
    return false;
  }
  if (id == 8 && !ITC_FLAG(native_device_shaders)) {
    return false;
  }
  return true;
}

// One command the direct path takes, run as its entry runs it: its r3.
// `ctx` the replay's registers (command 8's guest calls are made from a
// copy of them), `f1` carried from command to command.
inline uint64_t RunDirect(const lifted::Regs& ctx, uint32_t id, uint32_t payload,
                          uint32_t arg1, uint32_t arg2, uint32_t sp, bool scalar, double& f1) {
  uint64_t r3 = 0;
  if (id == 7) {
    // Command 7, Command::SetShaderConstants: its entry's steps without the
    // frame times' variant: the hooks, then the upload.
    debug::ReplayStats_OnCommand(7, payload, arg1, arg2);
    native::Renderer_OnCommand(7, payload, arg1, arg2);
    if (!scalar) {
      lifted::ScalarFloatMode();
    }
    return rc::SetShaderConstants(payload, arg1, arg2, sp, kNoCalls);
  }
  // REPLAY_COUNTED_HANDLER's steps, in its order.
  debug::ReplayStats_OnCommand(id, payload, arg1, arg2);
  native::Renderer_OnCommand(id, payload, arg1, arg2);
  const uint32_t outer_command = native::g_current_command;
  native::g_current_command = id;
  native::g_command_serial++;
  if (!scalar) {
    lifted::ScalarFloatMode();
  }
  switch (id) {
    case 1: r3 = rc::SetRenderStates(payload, arg1, sp, kNoCalls); break;
    case 2: r3 = rc::SetSamplerStates(payload, arg1, sp, kNoCalls); break;
    case 3: r3 = rc::SetBlendControls(payload, arg1); break;
    case 4: r3 = rc::SetTextures(payload, arg1, sp, kNoCalls); break;
    case 8: r3 = SetVertexShaders(ctx, payload, arg1, arg2, sp, f1); break;
    case 9: r3 = rc::SetPixelShaders(payload, arg1, sp, kNoCalls); break;
    case 10: r3 = rc::SetVertexDeclarations(payload, arg1, sp, kNoCalls); break;
    case 11: r3 = rc::SetStreamSources(payload, arg1, sp, kNoCalls); break;
    case 12: r3 = rc::SetIndices(payload, arg1, sp, kNoCalls); break;
    case 18: r3 = rc::DrawIndexedVertices(payload, arg1, sp, kNoCalls); break;
  }
  native::g_current_command = outer_command;
  return r3;
}

}  // namespace

bool hooks::DirectReplayCommands(void* context, uint32_t* command, uint32_t sp,
                                 uint32_t return_address, bool scalar) {
  namespace rq = graphics::render_queue;
  const rq::CommandHandlers handler_of;
  uint32_t at = *command;
  rq::CommandWords c = rq::ReadCommand(at);
  uint32_t function = handler_of(c.id);
  if (!TakesDirect(c.id, function)) {
    return false;
  }
  lifted::Regs& ctx = *static_cast<lifted::Regs*>(context);
  double f1 = ctx.f1.f64;
  uint64_t r3, r4, r5;
  uint32_t last_function;
  // The commands one after another, as RunCommands would call them (r3 the
  // payload, r4 and r5 the command's words), each advancing by its r3.
  // The registers a call would leave are written once, after the last: none
  // of the bodies reads them (command 8's guest calls are made from a copy
  // whose r1, r3 to r5, f1, lr and ctr it sets itself; the others make
  // none).
  for (;;) {
    r4 = c.arg0;
    r5 = c.arg1;
    last_function = function;
    r3 = RunDirect(ctx, c.id, at + 16, c.arg0, c.arg1, sp, scalar, f1);
    scalar = true;
    at += uint32_t(r3 + 1) << 4;
    c = rq::ReadCommand(at);
    if (int32_t(c.id) == int32_t(rq::kEndCommand)) {
      break;
    }
    function = handler_of(c.id);
    if (!TakesDirect(c.id, function)) {
      break;
    }
  }
  // The registers the last call would leave in the replay's
  // (hooks::RenderQueueCall): r3 the answer, r4 and r5 as given, lr and
  // ctr, f1 (as it was but for command 8's guest calls); r1 put back. The
  // scalar float mode it puts back after a call is already set (none of the
  // direct bodies turns flushing on: only Matrix_Multiply's entry does, on
  // the main thread; command 8 puts it back after its guest calls), so
  // MXCSR isn't read again.
  ctx.r3.u64 = r3;
  ctx.r4.u64 = r4;
  ctx.r5.u64 = r5;
  ctx.lr = return_address;
  ctx.ctr.u64 = last_function;
  ctx.f1.f64 = f1;
  *command = at;
  return true;
}


// The chain walker (sub_8258EE98) also has items of single commands, a
// slot each ([id, arguments]), dispatched by sub_8258E630 through a second
// table at 0x8265ED48 with the same ids. In a race only 5, 7, 13 and 15
// come this way (a few a frame: the minimap's player triangle). Its 15,
// the helper object's draw, is marked as command 15 so the native renderer
// draws its inline vertices; the others reach the device's shadow, which
// the renderer reads anyway. Its body is native with
// --native_single_commands (src/graphics/single_commands.h; RunSingles'
// plain C++ calls it directly, marked the same way: hooks::SingleCommands).
ITC_NATIVE_ENTRY_ALWAYS(8258F5C0) {
  
  if (ITC_FLAG(native_single_commands)) {
    hooks::NativeSingleDrawerDraw(ctx);
    return;
  }
  uint32_t outer_command = native::g_current_command;
  native::g_current_command = 15;
  lifted::original::c8258F5C0(ctx);
  native::g_current_command = outer_command;
}

// The frame's end (see "The end of a frame" in docs/gpu-functions.md):
// sub_8258D998(video output) resolves render target 0 into one of two front
// buffer textures (video output + 4 * (68 + *(+268))) with the library's
// Resolve, outside command 25; the native renderer shows that target.
ITC_NATIVE_ENTRY_ALWAYS(8258D998) {
  
  uint32_t video_output = ctx.r3.u32;
  uint32_t front_buffer =
      guest::LoadU32(video_output + 4 * (68 + guest::LoadU32(video_output + 268)));
  native::Renderer_FrontBufferResolve(guest::LoadU32(video_output + 140), front_buffer);
  if (!ITC_FLAG(native_replay_commands)) {
    lifted::original::c8258D998(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = graphics::video_output::ResolveFrontBuffer(video_output, ctx.r1.u32,
                                                          hooks::ReplayCall(ctx));
}

// The library's other draws and Resolve: logged when called outside the
// commands that are known to make them (18, 17, 27, 25). DrawVertices and
// BeginIndexedVertices (never seen in play; our renderer draws neither) run
// natively with --native_inline_draws.
ITC_NATIVE_ENTRY_ALWAYS(825BE300) {
  
  if (native::g_current_command != 17) {
    LogOutside("DrawVertices", 0x825BE300, uint32_t(ctx.lr), native::g_current_command);
  }
  if (!ITC_FLAG(native_inline_draws)) {
    lifted::original::c825BE300(ctx);
    return;
  }
  // r3 left as the device (its callers don't read it).
  lifted::Enter(ctx, [](const lifted::Args& a) -> lifted::Result {
    inline_draws::DrawVertices(uint32_t(a.r1), a.r13, uint32_t(a.r[0]), uint32_t(a.r[1]),
                               uint32_t(a.r[2]), uint32_t(a.r[3]));
    return {a.r[0], a.f[0]};
  });
}
ITC_NATIVE_ENTRY_ALWAYS(825BDDC0) {
  
  if (native::g_current_command != 27) {
    LogOutside("BeginIndexedVertices", 0x825BDDC0, uint32_t(ctx.lr), native::g_current_command);
  }
  if (!ITC_FLAG(native_inline_draws)) {
    lifted::original::c825BDDC0(ctx);
    return;
  }
  lifted::Enter(ctx, [](const lifted::Args& a) -> lifted::Result {
    return {inline_draws::BeginIndexedVertices(uint32_t(a.r1), a.r13, uint32_t(a.r[0]),
                                               uint32_t(a.r[3]), uint32_t(a.r[4]),
                                               uint32_t(a.r[5]), uint32_t(a.r[6]),
                                               uint32_t(a.r[7])),
            a.f[0]};
  });
}

// DrawIndexedVertices: in exclusive mode without its packets (see
// draw_packets.cpp).
ITC_NATIVE_ENTRY_ALWAYS(825BE708) {
  
  if (native::g_current_command != 18) {
    LogOutside("DrawIndexedVertices", 0x825BE708, uint32_t(ctx.lr), native::g_current_command);
  }
  native::DrawPackets_IndexedDraw(ctx);
}

// The library's Resolve (r3 device, r4 flags, r5 source rect, r6
// destination texture, r7 destination point, r8 level, r9 slice, r10 clear
// color as 4 floats, f1 clear Z). Command 25's are handled from its items;
// command 33 (EndTiling, see "Predicated tiling" in docs/gpu-functions.md)
// makes one per tile (the tile count at device +12488), passed on here.
ITC_NATIVE_ENTRY_ALWAYS(822AFA58) {
  
  // The replay's resolves (commands 25 and 33) are our renderer's
  // (render::Resolve, render::EndTiling); the front buffer's comes here.
  LogOutside("Resolve", 0x822AFA58, uint32_t(ctx.lr), native::g_current_command);
  if (!ITC_FLAG(native_resolve)) {
    lifted::original::c822AFA58(ctx);
    return;
  }
  lifted::Enter(ctx, [](const lifted::Args& a) -> lifted::Result {
    graphics::resolve::Resolve(uint32_t(a.r1), a.r13, uint32_t(a.r[0]), uint32_t(a.r[1]),
                               uint32_t(a.r[2]), uint32_t(a.r[3]), uint32_t(a.r[4]),
                               uint32_t(a.r[5]), uint32_t(a.r[6]), uint32_t(a.r[7]), a.f[0]);
    return {a.r[0], a.f[0]};  // r3 not kept (no caller reads it)
  });
}
