// XGetVideoMode's callers, without the import: the display's answers are ours
// (src/display/display.h). See B3 in docs/archived_docs/rexglue-removal.md.

#include "guest.h"
#include "lifted/names.h"
#include "lifted/functions.h"
#include "lifted/entries.h"
#include "hooks/native_entry.h"
#include "guest_call.h"
#include "schema/device_state.h"
#include "schema/movies.h"
#include "schema/video_output.h"

#include <algorithm>

#include "display/display.h"
#include "graphics/default_surfaces.h"
#include "lifted/sdk.h"

using guest_call::InFrame;

namespace {

constexpr uint32_t kOutOfMemory = 0x8007000E;

// The safe area's edges as fractions of the screen (the game's constants at
// 82002204 and 82002A34).
constexpr float kSafeNear = 0.05f;
constexpr float kSafeFar = 0.95f;

// The aspect ratios the game picks from (its constants at 8204D2FC and
// 8204D300).
constexpr float kAspect4x3 = 4.0f / 3.0f;
constexpr float kAspect16x9 = 16.0f / 9.0f;

// The 360 graphics library's device: only its address is used now (the
// game passes it around, and 0 means it couldn't be made), its default
// render target and depth surface (below) and the copy of the presentation
// parameters sub_82482B18 reads. Its size as the library allocated it.
constexpr uint32_t kDeviceBytes = 20480;
constexpr uint32_t kDeviceParameters = 13188;  // a copy of the 124 bytes
constexpr uint32_t kDeviceRenderTarget0 = 12184;
constexpr uint32_t kDeviceDepthSurface = 12200;
constexpr uint32_t kPresentParameterBytes = 124;

// The kernel's VdGlobalDevice, as the image's import table points to it: the
// library stored the device there.
constexpr uint32_t kVdGlobalDeviceImport = 0x820007B0;

}  // namespace

// The default render target and depth surface, made once at boot: the size
// and formats from the presentation parameters (+8 the render target's
// format, +16 passed to both, +40 the depth surface's format). Stored where
// the library kept them (device +12184 and +12200). Returns false when one
// couldn't be made.
static bool MakeDefaultSurfaces(lifted::Regs& ctx, const schema::VideoOutput& vo,
                                uint32_t device) {
  auto surface = [&](uint32_t format, uint32_t return_address) {
    ctx.r3.u64 = vo.params_width();
    ctx.r4.u64 = vo.params_height();
    ctx.r5.u64 = format;
    ctx.r6.u64 = vo.params_surface_argument();
    ctx.r7.u64 = 0;
    ctx.lr = return_address;
    lifted::Enter(ctx, game::Device::CreateSurface);
    return ctx.r3.u32;
  };
  const uint32_t render_target = surface(vo.params_render_target_format(), 0x822ACF00);
  if (!render_target) {
    return false;
  }
  guest::StoreU32(device + kDeviceRenderTarget0, render_target);
  graphics::SetDefaultRenderTarget(render_target);
  const uint32_t depth = surface(vo.params_depth_format(), 0x822ACF3C);
  if (!depth) {
    return false;
  }
  guest::StoreU32(device + kDeviceDepthSurface, depth);
  graphics::SetDefaultDepthSurface(depth);
  return true;
}

// The graphics library's display set-up, once from FrameDriver::Init: r3 = the
// video output, r6 = the vblank interval (2). Fills the presentation
// parameters, makes the device (a zeroed block: see kDeviceBytes), its
// default render target and depth surface and the two front buffers, and
// works out the safe area. Returns the device, or 0 if it couldn't be made.
// Left out: the library's Device::Init (its command buffer, ring, worker
// threads, default state and display mode, which our renderer doesn't use),
// the physical blocks it was given for its ring and command buffer, the
// viewport and render states set after it, and the vblank callback.
// XGetVideoMode's answer at +152..+199, which nothing reads, is zeroed as the
// original did before asking.
ITC_NATIVE_ENTRY_ALWAYS(8258D568) {
  const uint32_t object = ctx.r3.u32, interval = ctx.r6.u32;
  const schema::VideoOutput vo(object);
  for (uint32_t i = 0; i < 48; i += 4) {
    guest::StoreU32(vo.video_mode_address() + i, 0);
  }
  const uint32_t parameters = vo.params_width_address();
  for (uint32_t i = 0; i < kPresentParameterBytes; i += 4) {
    guest::StoreU32(parameters + i, 0);
  }
  vo.set_params_width(display::kWidth);
  vo.set_params_height(display::kHeight);
  vo.set_params_render_target_format(0x18280186);
  vo.set_params_unknown_24(1);
  vo.set_params_depth_surface(1);
  vo.set_params_depth_format(0x1A220197);
  vo.set_params_unknown_52(0x80000000);
  vo.set_params_no_front_buffer(1);
  if (interval == 0 || interval == 1) {
    vo.set_vblank_interval(1);
  } else if (interval == 2) {
    vo.set_vblank_interval(2);
  } else if (interval == 4) {
    vo.set_vblank_interval(3);
  } else if (interval == 0x80000000) {
    vo.set_vblank_interval(0);
  }
  uint32_t result = 0;
  InFrame(ctx, 192, 0x8258D6C8, [&](uint32_t) {
    // The library's own allocation (sub_8229D850: zeroed, 128-byte aligned).
    const uint32_t device = uint32_t(
        lifted::f8229D850(ctx.r1.u64, ctx.r13.u64, kDeviceBytes, 128, 0, 0, 0, 0, 0, 0.0).r3);
    if (!device) {
      vo.set_device(0u);
      return;
    }
    vo.set_device(device);
    guest::StoreU32(guest::LoadU32(kVdGlobalDeviceImport), device);
    for (uint32_t i = 0; i < kPresentParameterBytes; i += 4) {
      guest::StoreU32(device + kDeviceParameters + i, guest::LoadU32(parameters + i));
    }
    if (!MakeDefaultSurfaces(ctx, vo, device)) {
      vo.set_device(0u);
      return;
    }
    const uint32_t width = vo.params_width(), height = vo.params_height();
    vo.set_display_width(width);
    vo.set_display_height(height);
    auto front_buffer = [&](uint32_t return_address) {
      ctx.r3.u64 = width;
      ctx.r4.u64 = height;
      ctx.r5.u64 = 1;
      ctx.r6.u64 = 1;
      ctx.r7.u64 = 0;
      ctx.r8.u64 = 0x28280106;
      ctx.r9.u64 = 0;
      ctx.r10.u64 = 3;
      ctx.lr = return_address;
      lifted::Enter(ctx, game::Device::CreateTexture);
      return ctx.r3.u32;
    };
    vo.set_front_buffer_0(front_buffer(0x8258D718));
    vo.set_front_buffer_1(front_buffer(0x8258D744));
    const float w = float(width), h = float(height);
    const int32_t x0 = int32_t(w * kSafeNear), x1 = int32_t(w * kSafeFar);
    const int32_t y0 = int32_t(h * kSafeNear), y1 = int32_t(h * kSafeFar);
    vo.set_safe_x(uint32_t(std::min(x0, x1)));
    vo.set_safe_y(uint32_t(std::min(y0, y1)));
    vo.set_safe_width(uint32_t(std::max(x0, x1) - std::min(x0, x1)));
    vo.set_safe_height(uint32_t(std::max(y0, y1) - std::min(y0, y1)));
    result = device;
  });
  ctx.r3.u64 = result;
}

// From sub_82483130 at boot: r3 = the object (+56 the device). Stores the
// back buffer's size as floats (+132, +136) and the display's aspect over
// the back buffer's (+140), makes a 6-index buffer (+60, indices 0-5), a
// 120-byte vertex buffer (+64) and a vertex declaration (+68), then calls
// the object's vtable +96. Returns that call's result, or E_OUTOFMEMORY if
// a resource couldn't be made. The original asked XGetVideoMode only for
// is_widescreen.
ITC_NATIVE_ENTRY_ALWAYS(82482B18) {
  
  const uint32_t object = ctx.r3.u32;
  const schema::MovieLib82482B18R3 self(object);
  // The back buffer's size: the display's (src/display/display.h), which
  // Device::SetUpDisplay makes the back buffer (the original read the
  // device's copy of the presentation parameters, +13188 and +13192).
  const float width = float(display::kWidth);
  const float height = float(display::kHeight);
  self.set_unknown_132(width);
  self.set_unknown_136(height);
  const float display_aspect = display::kWidescreen ? kAspect16x9 : kAspect4x3;
  self.set_unknown_140(display_aspect / (width / height));
  uint32_t result = kOutOfMemory;
  InFrame(ctx, 192, 0x82482BE4, [&](uint32_t) {
    ctx.r3.u64 = 12;
    ctx.r4.u64 = 0;
    ctx.r5.u64 = 1;
    ctx.r6.u64 = 0;
    ctx.lr = 0x82482BE4;
    lifted::Enter(ctx, game::Device::CreateIndexBuffer);  // probably CreateIndexBuffer
    const uint32_t indices = ctx.r3.u32;
    self.set_unknown_60(indices);
    if (!indices) {
      return;
    }
    ctx.r3.u64 = indices;
    ctx.r4.u64 = 0;
    ctx.r5.u64 = 0;
    ctx.r6.u64 = 0;
    ctx.lr = 0x82482C10;
    lifted::Enter(ctx, game::IndexBuffer::Lock);  // probably Lock
    const uint32_t data = ctx.r3.u32;
    for (uint16_t i = 0; i < 6; i++) {
      guest::StoreU16(data + 2 * i, i);
    }
    ctx.r3.u64 = self.unknown_60();
    ctx.lr = 0x82482C44;
    lifted::Enter(ctx, game::IndexBuffer::Unlock);  // probably Unlock
    ctx.r3.u64 = 120;
    ctx.r4.u64 = 0;
    ctx.r5.u64 = 0;
    ctx.lr = 0x82482C54;
    lifted::Enter(ctx, game::Device::CreateVertexBuffer);  // probably CreateVertexBuffer
    self.set_unknown_64(ctx.r3.u32);
    if (!ctx.r3.u32) {
      return;
    }
    ctx.r3.u64 = 0x8264D550;  // the declaration's elements
    ctx.lr = 0x82482C6C;
    lifted::Enter(ctx, game::CreateVertexDeclaration);  // probably CreateVertexDeclaration
    self.set_unknown_68(ctx.r3.u32);
    if (!ctx.r3.u32) {
      return;
    }
    const uint32_t vtable = self.unknown_0();
    ctx.r3.u64 = object;
    ctx.lr = 0x82482C8C;
    lifted::CallFromContext(ctx, schema::MovieLib82482B18R3At0(vtable).unknown_96());
    result = ctx.r3.u32;
  });
  ctx.r3.u64 = result;
}
