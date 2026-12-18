// The render command replay's command handlers: see replay_commands.h.

#include "graphics/replay_commands.h"

#include "guest.h"

#include "base/log.h"
#include "command_list/command_list.h"
#include "graphics/device_state.h"
#include "graphics/resources.h"
#include "helpers/debug_output.h"
#include "native/refcount.h"
#include "render/state.h"

#include <algorithm>
#include <set>
#include <string>
#include <format>
#include <cstdint>
#include <cstring>

namespace graphics::replay_commands {

namespace {

namespace ds = device_state;

constexpr uint32_t kDevice = 0x8296BD90;
constexpr uint32_t kReleaseList = 0x8296BD8C;
constexpr uint32_t kSavedSurfaces = 0x8296BD60;  // 34 and 35's: the viewport, +24..+40, +48 the device
constexpr uint32_t kDrawer = 0x82970BB8;
constexpr uint32_t kDrawerState = 0x82970BBC;
constexpr uint32_t kRestoreSet = 0x82970BC0;     // 29's saved render targets and depth surface
constexpr uint32_t kPrimitiveCounts = 0x82000950;  // per type: multiplier, addend
constexpr uint32_t kByteToFloat = 0x82002200;    // 25's clear color scale (1/255)
constexpr uint32_t kTilingFloat = 0x82000A34;    // 32 and 33's clear values and Z

// A frame of `bytes` below `sp`, with its back chain.
uint32_t Frame(uint32_t sp, uint32_t bytes) {
  const uint32_t frame = sp - bytes;
  guest::StoreU32(frame, sp);
  return frame;
}

uint32_t Device() { return guest::LoadU32(kDevice); }

// 1 << 63 shifted right by the low 7 bits of `shift` (srd: 0 from 64 on).
uint64_t HighBitShifted(uint32_t shift) {
  shift &= 0x7F;
  return shift > 63 ? 0 : (0x8000000000000000ull >> shift);
}

// The vertex or index count for `primitives` of a primitive type.
uint32_t PrimitiveCount(uint32_t type, uint32_t primitives) {
  const uint32_t entry = kPrimitiveCounts + type * 8;
  return guest::LoadU32(entry) * primitives + guest::LoadU32(entry + 4);
}

// Each of `count` items `stride` bytes apart from `items` (in the command
// list: host-order words, command_list.h), its first `words` words handed
// to `f`.
template <uint32_t kWords, typename F>
void ForItems(uint32_t items, uint32_t count, uint32_t stride, F&& f) {
  if (count == 0) {
    return;
  }
  uint32_t w[kWords];
  const uint8_t* p = command_list::Bytes(items);
  for (uint32_t i = 0; i < count; i++, p += stride) {
    std::memcpy(w, p, kWords * 4);
    f(w);
  }
}

}  // namespace

// TEMP diagnostic (hud agent): distinct replay states at drawer draws.
void TmpUiStateLog(uint32_t vs, uint32_t ps, uint32_t type) {
  static std::set<std::string> seen;
  const render::RenderStates& s = render::States();
  const render::Targets& t = render::BoundTargets();
  std::string k = std::format("vs {} ps {} type {} z {} {} {} cull {} fcw {} hpo {} blend {:08X} en {} cw {:X} at {} {} {} rt {:08X} ds {:08X} vp {} {} {} {} {} {} sc {}",
    vs, ps, type, s.z_enable, s.z_write, int(s.z_func), int(s.cull), s.front_clockwise, s.half_pixel_offset,
    s.blend[0].fields, s.blend[0].enable, s.color_write[0], s.alpha_test, int(s.alpha_func), s.alpha_ref,
    t.color[0], t.depth, t.viewport.x, t.viewport.y, t.viewport.width, t.viewport.height, t.viewport.min_z, t.viewport.max_z, s.scissor_enable);
  const render::SamplerState& m = render::StageSampler(0);
  k += std::format(" smp mag {} min {} mip {} base {} addr {} {} {} aniso {} bias {} border {} vpen {}", int(m.mag_filter), int(m.min_filter), int(m.mip_mode), m.base_level_only, int(m.address[0]), int(m.address[1]), int(m.address[2]), m.max_anisotropy, m.mip_lod_bias, int(m.border), s.viewport_enable);
  if (seen.insert(k).second && seen.size() < 200) ITC_LOG_INFO("TMPUI {}", k);
}

uint32_t SetRenderStates(uint32_t items, uint32_t count, uint32_t sp,
                         const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8258FBD0 Command::SetRenderStates");
  // Our renderer's (the device's setters no longer called: nothing else
  // reads what they wrote).
  ForItems<2>(items, count, 16, [](const uint32_t* w) { render::SetRenderState(w[0], w[1]); });
  return count;
}

uint32_t SetSamplerStates(uint32_t items, uint32_t count, uint32_t sp,
                          const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8258FC30 Command::SetSamplerStates");
  // Our renderer's (the device's setters no longer called).
  ForItems<3>(items, count, 16,
              [](const uint32_t* w) { render::SetSamplerState(w[0], w[1], w[2]); });
  return count;
}

uint32_t SetBlendControls(uint32_t items, uint32_t count) {
  ITC_NATIVE_RUNNING("sub_8258FC90 Command::SetBlendControls");
  ForItems<2>(items, count, 16, [](const uint32_t* w) { render::SetBlendControl(w[0], w[1]); });
  return count;
}

uint32_t SetTextures(uint32_t items, uint32_t count, uint32_t sp,
                     const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8258FCE0 Command::SetTextures");
  // Our renderer's (the device's SetTexture no longer called: nothing else
  // reads its slots, and its fences fed only the dropped GPU waits).
  ForItems<2>(items, count, 16, [](const uint32_t* w) { render::SetTexture(w[0], w[1]); });
  return count;
}

uint32_t InlineVertices(uint32_t items, uint32_t count) {
  ITC_NATIVE_RUNNING("sub_8258E9F8 Command::InlineVertices");
  const uint32_t state = guest::LoadU32(kDrawerState);
  guest::StoreU32(state + 12, items);
  guest::StoreU32(state + 16, count);
  return uint32_t(count * 24u + 15u) >> 4;
}

uint32_t InlineIndices(uint32_t items, uint32_t count, uint32_t third) {
  ITC_NATIVE_RUNNING("sub_8258EA20 Command::InlineIndices");
  const uint32_t size = third != 0 ? 4 : 2;
  const uint32_t state = guest::LoadU32(kDrawerState);
  guest::StoreU32(state + 20, items);
  guest::StoreU32(state + 24, count);
  guest::StoreU32(state + 28, third);
  return uint32_t(size * count + 15u) >> 4;
}

uint32_t SetShaderConstants(uint32_t payload, uint32_t count, uint32_t packed,
                            uint32_t sp, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8258FD48 Command::SetShaderConstants");
  const uint32_t frame = Frame(sp, 96);
  const int32_t stage = int32_t(packed) >> 24;
  if (stage != 0 && stage != 1) {
    return 0;
  }
  const bool vertex = stage == 0;
  const uint32_t type = uint32_t(int32_t(packed << 8) >> 24);
  const uint32_t first = (packed >> 8) & 0xFF;
  // Our renderer's (the device's constant setters no longer called). The
  // payload is in the list: host order.
  render::SetConstants(vertex, type, first, count, payload, true);
  (void)frame;
  switch (type) {
    case 3:  // OutputDebugStringA("aaaa...\n") (0x8206CB64), which goes nowhere
      helpers::DebugOutput(nullptr);
      break;
    default:  // above 3 (unsigned): nothing
      break;
  }
  return count;
}

uint32_t SetVertexShaders(uint32_t items, uint32_t count, uint32_t sp,
                          const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8258FF50 Command::SetVertexShaders");
  const uint32_t frame = Frame(sp, 128);
  for (uint32_t i = 0, item = items; i < count; i++, item += 16) {
    call(0x822A8958, frame, 0x8258FF80, {Device(), command_list::Load(item)},
         std::nullopt);
    render::SetVertexShader(command_list::Load(item));
  }
  return count;
}

uint32_t SetPixelShaders(uint32_t items, uint32_t count, uint32_t sp,
                         const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8258FFA0 Command::SetPixelShaders");
  // Our renderer's (the device's SetPixelShader, which takes no reference,
  // no longer called).
  ForItems<1>(items, count, 16, [](const uint32_t* w) { render::SetPixelShader(w[0]); });
  return count;
}

uint32_t SetVertexDeclarations(uint32_t items, uint32_t count, uint32_t sp,
                               const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8258FFF0 Command::SetVertexDeclarations");
  ForItems<1>(items, count, 16, [](const uint32_t* w) { render::SetVertexLayout(w[0]); });
  return count;
}

uint32_t SetStreamSources(uint32_t items, uint32_t count, uint32_t sp,
                          const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82590040 Command::SetStreamSources");
  // Our renderer's (the device's SetStreamSource no longer called).
  ForItems<4>(items, count, 16,
              [](const uint32_t* w) { render::SetVertexBuffer(w[0], w[1], w[2], w[3]); });
  return count;
}

uint32_t SetIndices(uint32_t items, uint32_t count, uint32_t sp,
                    const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_825900B8 Command::SetIndices");
  // Our renderer's (the device's SetIndices no longer called).
  ForItems<1>(items, count, 16, [](const uint32_t* w) { render::SetIndexBuffer(w[0]); });
  return count;
}

uint32_t SetUpDrawer(uint32_t items, uint32_t count, uint32_t sp,
                     const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8258EA58 Command::SetUpDrawer");
  const uint32_t frame = Frame(sp, 128);
  for (uint32_t i = 0, item = items; i < count; i++, item += 16) {
    const uint32_t state = guest::LoadU32(kDrawerState);
    const uint32_t vertex_shader = command_list::Load(item + 4);
    const uint32_t pixel_shader = command_list::Load(item + 8);
    const uint32_t type = command_list::Load(item);
    const uint32_t drawer = guest::LoadU32(kDrawer);
    const uint32_t device = Device();
    guest::StoreU32(state + 4, vertex_shader);
    guest::StoreU32(state + 8, pixel_shader);
    guest::StoreU32(state + 0, type);
    // The drawer's SetShaders (sub_825A16B0): its shaders from two tables
    // of 12-byte entries (the shader at +8), the vertex shader's by item +4
    // (0 or 1), the pixel shader's by item +8 (0 to 4).
    render::SetVertexShader(guest::LoadU32(0x82970F2C + 8 + 12 * (vertex_shader ? 1 : 0)));
    render::SetPixelShader(guest::LoadU32(0x82970F44 + 8 + 12 * std::min(pixel_shader, 4u)));
    const uint32_t set_shaders = guest::LoadU32(guest::LoadU32(drawer) + 8);
    call(set_shaders, frame, 0x8258EAB4, {drawer, device, vertex_shader, pixel_shader},
         std::nullopt);
  }
  return count;
}

uint32_t DrawerDraw(uint32_t count, uint32_t sp, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82590108 Command::DrawerDraw");
  const uint32_t frame = Frame(sp, 112);
  for (uint32_t i = 0; i < count; i++) {
    if (guest::LoadU32(guest::LoadU32(kDrawerState) + 16) == 0) {
      continue;
    }
    {
      const uint32_t state = guest::LoadU32(kDrawerState);
      const uint32_t on = int32_t(guest::LoadU32(state + 4)) == 1 ? 0 : 1;
      render::SetRenderState(304, on);
    }
    {
      const uint32_t drawer = guest::LoadU32(kDrawer);
      // The drawer's draws set its declaration, [[drawer +4]].
      render::SetVertexLayout(guest::LoadU32(guest::LoadU32(drawer + 4)));
      // The drawer's Draw (sub_825A17A0, no longer called): its vertices
      // (state +12, 24 bytes each, state +16 of them) drawn inline as the
      // state's +0 type.
      const uint32_t state = guest::LoadU32(kDrawerState);
      TmpUiStateLog(guest::LoadU32(state + 4), guest::LoadU32(state + 8), guest::LoadU32(state + 0));
      render::DrawUP(guest::LoadU32(state + 0), guest::LoadU32(state + 16), 24,
                     guest::LoadU32(state + 12));
    }
    render::SetRenderState(304, 1);
  }
  return count;
}

uint32_t DrawerDrawIndexed(uint32_t count, uint32_t sp, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_825901B0 Command::DrawerDrawIndexed");
  const uint32_t frame = Frame(sp, 128);
  for (uint32_t i = 0; i < count; i++) {
    if (guest::LoadU32(guest::LoadU32(kDrawerState) + 16) == 0) {
      continue;
    }
    const uint32_t viewport = render::States().viewport_enable ? 1 : 0;
    {
      const uint32_t state = guest::LoadU32(kDrawerState);
      const uint32_t on = int32_t(guest::LoadU32(state + 4)) == 1 ? 0 : 1;
      render::SetRenderState(304, on);
    }
    {
      const uint32_t drawer = guest::LoadU32(kDrawer);
      // The drawer's draws set its declaration, [[drawer +4]].
      render::SetVertexLayout(guest::LoadU32(guest::LoadU32(drawer + 4)));
      const uint32_t state = guest::LoadU32(kDrawerState);
      const uint32_t device = Device();
      const uint32_t draw = guest::LoadU32(guest::LoadU32(drawer) + 16);
      call(draw, frame, 0x82590244,
           {drawer, device, guest::LoadU32(state + 0), guest::LoadU32(state + 12),
            guest::LoadU32(state + 16), guest::LoadU32(state + 20),
            guest::LoadU32(state + 24), guest::LoadU32(state + 28)},
           std::nullopt);
    }
    render::SetRenderState(304, viewport);
  }
  return count;
}

uint32_t DrawVertices(uint32_t items, uint32_t count, uint32_t sp,
                      const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82590268 Command::DrawVertices");
  const uint32_t frame = Frame(sp, 128);
  for (uint32_t i = 0, item = items; i < count; i++, item += 16) {
    const uint32_t type = command_list::Load(item);
    const uint32_t start = command_list::Load(item + 4);
    const uint32_t vertices = PrimitiveCount(type, command_list::Load(item + 8));
    call(0x825BE300, frame, 0x825902C0, {Device(), type, start, vertices}, std::nullopt);
  }
  return count;
}

uint32_t DrawIndexedVertices(uint32_t items, uint32_t count, uint32_t sp,
                             const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_825902E0 Command::DrawIndexedVertices");
  // Drawn by our renderer (the library's DrawIndexedVertices, sub_825BE708,
  // no longer called: its shader load and dirty masks fed only the GPU).
  ForItems<3>(items, count, 12,
              [](const uint32_t* w) { render::DrawIndexed(w[0], w[1], w[2]); });
  return count;
}

uint32_t DrawVerticesUP(uint32_t items, uint32_t count, uint32_t sp,
                        const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82590360 Command::DrawVerticesUP");
  // Drawn by our renderer from the item's vertices (the library's
  // BeginVertices, memcpy into the command buffer and EndVertices no longer
  // called).
  for (uint32_t i = 0, item = items; i < count; i++, item += 12) {
    // The item's halfwords +4 (count) and +6 (stride) through the list's
    // swizzle; the vertices (+8) host order wherever they are.
    if (command_list::LoadU16(item + 6) == 24 && !render::States().viewport_enable) TmpUiStateLog(99, 99, command_list::Load(item));
    render::DrawUP(command_list::Load(item), command_list::LoadU16(item + 4),
                   command_list::LoadU16(item + 6), command_list::Load(item + 8));
  }
  return count;
}

uint32_t ReleaseResources(uint32_t items, uint32_t count, uint32_t sp,
                          const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_825903D8 Command::ReleaseResources");
  const uint32_t frame = Frame(sp, 112);
  for (uint32_t i = 0, item = items; i < count; i++, item += 16) {
    if (const uint32_t resource = command_list::Load(item)) {
      call(0x822A67B0, frame, 0x82590408, {resource}, std::nullopt);
    }
  }
  return count;
}

uint32_t Skip(uint32_t count) {
  ITC_NATIVE_RUNNING("sub_8258EAD0 Command::Skip");
  return uint32_t(count + 15u) >> 4;
}

uint32_t DeferRelease(uint32_t items, uint32_t count, uint32_t sp,
                      const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82591798 Command::DeferRelease");
  const uint32_t frame = Frame(sp, 128);
  // Slot `slot` of the object at `entry` (r3 the object only: the
  // original's other registers are what they are, as here).
  auto slot = [&](uint32_t entry, uint32_t slot_offset, uint32_t return_address) {
    const uint32_t object = command_list::Load(entry);
    const uint32_t function = guest::LoadU32(guest::VtableWord(object) + slot_offset);
    return call(function, frame, return_address, {object}, std::nullopt);
  };
  for (uint32_t i = 0, entry = items + 4; i < count; i++, entry += 16) {
    if ((slot(entry, 8, 0x825917D0) & 0xFF) != 0) {
      continue;
    }
    if (command_list::Load(entry + 4) != 1) {
      continue;
    }
    slot(entry, 4, 0x825917FC);
    // PtrVector::PushBack reads the value at r4 in the 360's order (its
    // original too), but the entry is host order (command_list.h): the value
    // handed over from a 360-order copy in this frame's +80 (nothing else
    // uses it; PushBack copies the value, not its address).
    guest::StoreU32(frame + 80, command_list::Load(entry));
    call(0x82591540, frame, 0x82591808, {guest::LoadU32(kReleaseList), frame + 80},
         std::nullopt);
    slot(entry, 12, 0x8259181C);
  }
  return count;
}

uint32_t SetRenderTargets(uint32_t items, uint32_t count) {
  ITC_NATIVE_RUNNING("sub_82590428 Command::SetRenderTargets");
  for (uint32_t i = 0, item = items; i < count; i++, item += 16) {
    render::SetRenderTarget(command_list::Load(item), command_list::Load(item + 4));
  }
  return count;
}

uint32_t SetDepthStencilSurfaces(uint32_t items, uint32_t count) {
  ITC_NATIVE_RUNNING("sub_82590478 Command::SetDepthStencilSurfaces");
  for (uint32_t i = 0, item = items; i < count; i++, item += 16) {
    render::SetDepthTarget(command_list::Load(item));
  }
  return count;
}

uint32_t Resolves(uint32_t items, uint32_t count, uint32_t sp,
                  const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_825904C8 Command::Resolves");
  const uint32_t frame = Frame(sp, 224);
  const float scale = guest::LoadFloat(kByteToFloat);
  for (uint32_t i = 0, item = items; i < count; i++, item += 68) {
    // The clear color's bytes as floats times the scale, at the frame's
    // +144 (whether or not the flags pass it).
    const uint32_t bytes[4] = {command_list::LoadU8(item + 44), command_list::LoadU8(item + 45),
                               command_list::LoadU8(item + 46), command_list::LoadU8(item + 47)};
    for (int c = 0; c < 4; c++) {
      guest::StoreFloat(frame + 144 + 4 * c, float(double(bytes[c])) * scale);
    }
    const uint32_t which = command_list::Load(item);
    const uint32_t source_rect = (which & 1) ? item + 8 : 0;
    const uint32_t texture = (which & 2) ? command_list::Load(item + 24) : 0;
    const uint32_t point = (which & 4) ? item + 28 : 0;
    const uint32_t color = (which & 8) ? frame + 144 : 0;
    const uint32_t parameters = (which & 16) ? item + 56 : 0;
    const uint32_t word52 = command_list::Load(item + 52);
    const double z = double(command_list::LoadFloat(item + 48));
    const uint32_t slice = command_list::Load(item + 40);
    const uint32_t level = command_list::Load(item + 36);
    const uint32_t device = Device();
    const uint32_t flags = command_list::Load(item + 4);
    // Made by our renderer (the library's Resolve, sub_822AFA58, no longer
    // called from here: its register and command buffer work fed only the
    // GPU). The clear color as the library takes it (the bytes times the
    // scale, 1/255).
    (void)device;
    (void)parameters;
    (void)word52;
    (void)color;
    int32_t rect[4], at[2];
    for (uint32_t k = 0; k < 4; k++) {
      rect[k] = int32_t(command_list::Load(item + 8 + 4 * k));
    }
    at[0] = int32_t(command_list::Load(item + 28));
    at[1] = int32_t(command_list::Load(item + 32));
    float clear_color[4] = {};
    for (int c = 0; (which & 8) && c < 4; c++) {
      clear_color[c] = float(double(bytes[c])) * scale;
    }
    render::Resolve(flags, source_rect ? rect : nullptr, texture, point ? at : nullptr,
                    level != 0 || slice != 0, clear_color, float(z), word52);
  }
  return uint32_t(count * 68u + 15u) >> 4;
}

uint32_t Clears(uint32_t items, uint32_t count, uint32_t sp,
                const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82590620 Command::Clears");
  const uint32_t frame = Frame(sp, 128);
  for (uint32_t i = 0, item = items; i < count; i++, item += 280) {
    const uint32_t rects = command_list::Load(item + 4);
    const uint32_t rect_data = rects != 0 ? item + 12 : 0;
    const uint32_t stencil = command_list::Load(item + 276);
    const double z = double(command_list::LoadFloat(item + 272));
    const uint32_t color = command_list::Load(item + 268);
    const uint32_t device = Device();
    const uint32_t flags = command_list::Load(item + 8);
    // Made by our renderer (the library's Clear, sub_822A04F8, no longer
    // called: its work fed only the GPU).
    (void)device;
    (void)rect_data;
    (void)frame;
    render::Clear(flags, color, float(z), stencil, rects != 0);
  }
  return uint32_t(count * 280u + 15u) >> 4;
}

uint32_t DrawIndexedVerticesUP(uint32_t items, uint32_t count, uint32_t sp,
                               const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82590698 Command::DrawIndexedVerticesUP");
  const uint32_t frame = Frame(sp, 160);
  for (uint32_t i = 0, item = items; i < count; i++, item += 32) {
    const uint32_t index_format = command_list::Load(item + 16);
    const uint32_t vertex_stride = command_list::Load(item + 20);
    guest::StoreU32(frame + 96, 0);
    guest::StoreU32(frame + 100, 0);
    guest::StoreU32(frame + 84, frame + 100);
    const uint32_t result = uint32_t(call(
        0x825BDDC0, frame, 0x825906F4,
        {Device(), command_list::Load(item), command_list::Load(item + 4),
         command_list::Load(item + 8), command_list::Load(item + 12), index_format,
         vertex_stride, frame + 96},
        std::nullopt));
    if (int32_t(result) != 0) {
      continue;
    }
    // The indices and vertices (+24, +28: never seen in play) copied as
    // bytes into the command buffer, which nothing draws (BeginIndexedVertices'
    // space: our renderer draws neither); data in the list is host order.
    const uint32_t index_size = int32_t(command_list::Load(item + 16)) == 1 ? 2 : 4;
    call(0x825A7410, frame, 0x82590724,
         {guest::LoadU32(frame + 96), command_list::Load(item + 24),
          command_list::Load(item + 12) * index_size},
         std::nullopt);
    call(0x825A7410, frame, 0x8259073C,
         {guest::LoadU32(frame + 100), command_list::Load(item + 28),
          command_list::Load(item + 20) * command_list::Load(item + 8)},
         std::nullopt);
    call(0x825BDDA0, frame, 0x82590744, {Device()}, std::nullopt);
  }
  return uint32_t((count << 5) + 15u) >> 4;
}

uint32_t Callbacks(uint32_t items, uint32_t count, uint32_t sp,
                   const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8258EAE0 Command::Callbacks");
  const uint32_t frame = Frame(sp, 128);
  for (uint32_t i = 0, item = items; i < count; i++, item += 16) {
    const uint32_t object = command_list::Load(item + 4);
    const uint32_t device = Device();
    const uint32_t function = guest::LoadU32(guest::LoadU32(object));
    call(function, frame, 0x8258EB1C, {object, device}, std::nullopt);
  }
  return count;
}

uint32_t RestoreSurfaces(uint32_t items, uint32_t count) {
  ITC_NATIVE_RUNNING("sub_82590768 Command::RestoreSurfaces");
  for (uint32_t i = 0, item = items; i < count; i++, item += 4) {
    for (uint32_t target = 0; target < 4; target++) {
      if (command_list::Load(item) & (1u << target)) {
        const uint32_t set = guest::LoadU32(kRestoreSet);
        render::SetRenderTarget(target, guest::LoadU32(set + 4 * target));
      }
    }
    if (command_list::Load(item) & 0x80) {
      const uint32_t set = guest::LoadU32(kRestoreSet);
      render::SetDepthTarget(guest::LoadU32(set + 16));
    }
  }
  return count;
}

uint32_t SetViewports(uint32_t items, uint32_t count, uint32_t sp) {
  ITC_NATIVE_RUNNING("sub_82590860 Command::SetViewports");
  const uint32_t frame = Frame(sp, 144);
  const uint32_t viewport = frame + 80;
  for (uint32_t i = 0, item = items; i < count; i++, item += 16) {
    guest::StoreFloat(viewport + 16, command_list::LoadFloat(item + 8));
    guest::StoreFloat(viewport + 20, command_list::LoadFloat(item + 12));
    guest::StoreU32(viewport + 0, command_list::LoadU16(item + 0));
    guest::StoreU32(viewport + 4, command_list::LoadU16(item + 2));
    guest::StoreU32(viewport + 8, command_list::LoadU16(item + 4));
    guest::StoreU32(viewport + 12, command_list::LoadU16(item + 6));
    render::SetViewport(command_list::LoadU16(item + 0), command_list::LoadU16(item + 2),
                        command_list::LoadU16(item + 4), command_list::LoadU16(item + 6),
                        command_list::LoadFloat(item + 8), command_list::LoadFloat(item + 12));
  }
  return count;
}

uint32_t SetScissorRects(uint32_t items, uint32_t count, uint32_t sp) {
  ITC_NATIVE_RUNNING("sub_825908E0 Command::SetScissorRects");
  const uint32_t frame = Frame(sp, 144);
  const uint32_t rect = frame + 80;
  for (uint32_t i = 0, item = items; i < count; i++, item += 8) {
    for (uint32_t c = 0; c < 4; c++) {
      const int32_t value = int16_t(command_list::LoadU16(item + 2 * c));
      guest::StoreU32(rect + 4 * c, uint32_t(value));
    }
    render::SetRenderState(200, 1);
    render::SetScissorRect(int32_t(guest::LoadU32(rect)), int32_t(guest::LoadU32(rect + 4)),
                           int32_t(guest::LoadU32(rect + 8)),
                           int32_t(guest::LoadU32(rect + 12)));
  }
  return count;
}

uint32_t BeginTiling(uint32_t items, uint32_t count, uint32_t sp,
                     const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82590968 Command::BeginTiling");
  const uint32_t frame = Frame(sp, 144);
  const float value = guest::LoadFloat(kTilingFloat);
  for (uint32_t c = 0; c < 4; c++) {
    guest::StoreFloat(frame + 80 + 4 * c, value);
  }
  {
    // The tiles' extent together: item +4 the count, +8 the rectangles
    // (left, top, right, bottom).
    const uint32_t tiles = command_list::Load(items + 4), rects = command_list::Load(items + 8);
    uint32_t width = 0, height = 0;
    for (uint32_t t = 0; rects && t < tiles && t < 16; t++) {
      width = std::max(width, uint32_t(std::max(int32_t(guest::LoadU32(rects + 16 * t + 8)), 0)));
      height =
          std::max(height, uint32_t(std::max(int32_t(guest::LoadU32(rects + 16 * t + 12)), 0)));
    }
    // Each pass takes the first item, as the original (the library's
    // BeginTiling, sub_825BED08, no longer called: our renderer draws the
    // tiled target whole).
    for (uint32_t i = 0; i < count; i++) {
      render::BeginTiling(width, height, value);
    }
  }
  return count;
}

uint32_t EndTiling(uint32_t items, uint32_t count, uint32_t sp,
                   const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_825909E8 Command::EndTiling");
  const uint32_t frame = Frame(sp, 144);
  const float value = guest::LoadFloat(kTilingFloat);
  for (uint32_t c = 0; c < 4; c++) {
    guest::StoreFloat(frame + 80 + 4 * c, value);
  }
  // As BeginTiling: the first item each pass (the library's EndTiling,
  // sub_825BF200, no longer called: one resolve of the whole tiled target
  // to item +4 with item +0's flags).
  (void)frame;
  for (uint32_t i = 0; i < count; i++) {
    render::EndTiling(command_list::Load(items), command_list::Load(items + 4), value);
  }
  return count;
}

uint32_t SaveSurfaces(uint32_t count, uint32_t sp, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82590A68 Command::SaveSurfaces");
  (void)sp;
  (void)call;
  // The bound targets kept in the saved set, each with a reference taken as
  // Device::GetRenderTarget and GetDepthStencilSurface take them (the
  // render::'s bound surfaces: the replay no longer binds them on the
  // device, whose bound surfaces only the boot reads; docs/pc-renderer.md,
  // step 3). The device's viewport, which only 35 read, isn't saved.
  const uint32_t saved = kSavedSurfaces;
  const render::Targets& bound = render::BoundTargets();
  for (uint32_t target = 0; target < 4; target++) {
    const uint32_t surface = bound.color[target];
    if (surface != 0) {
      refcount::AddRef(surface);
    }
    guest::StoreU32(saved + 24 + 4 * target, surface);
  }
  if (bound.depth != 0) {
    refcount::AddRef(bound.depth);
  }
  guest::StoreU32(saved + 40, bound.depth);
  render::SaveTargets();
  return count;
}

uint32_t RestoreSavedSurfaces(uint32_t count) {
  ITC_NATIVE_RUNNING("sub_82590AD0 Command::RestoreSavedSurfaces");
  render::RestoreTargets();
  return count;
}

}  // namespace graphics::replay_commands
