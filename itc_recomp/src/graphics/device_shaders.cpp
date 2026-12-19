// The graphics device's shader setters
// (docs/functions/device-shaders.md): see device_shaders.h. Every write
// matches the original's; the shader state's doublewords are ORed whole, as
// the originals' ld/or/std.

#include "graphics/device_shaders.h"

#include "guest.h"
#include "schema/device_shaders.h"
#include "schema/device_state.h"
#include "schema/shader_objects.h"

#include "base/log.h"
#include "native/buffers.h"
#include "memory/c_runtime_heap.h"
#include "model_animation/model_animation.h"
#include "native/refcount.h"

#include <cstdint>
#include <cstdlib>

#include "base/flags.h"

namespace graphics::device_shaders {

namespace {

using schema::Device;

constexpr uint64_t kVertexShaderBit = 1ull << 51;
constexpr uint64_t kPixelShaderBits[] = {1ull << 52, 1ull << 49};

// Where each shader's file header was copied: right after the object's fields.
constexpr uint32_t kVertexPatches = schema::VertexShader::kSize;  // 592
constexpr uint32_t kPixelPatches = schema::PixelShader::kSize;    // 56

void Or64(uint32_t address, uint64_t bits) {
  guest::StoreU64(address, guest::LoadU64(address) | bits);
}

// The patches at p (header + its +12): the constant mask ORed into the
// device's dirty mask at `mask` (an address), the render state's bit 1, then the records into the
// shadow. `r3` follows the original's: each memcpy leaves its destination.
// `at` is the memcpy call's return address in the original.
void ApplyPatches(const Device& d, uint32_t p, uint32_t mask, uint32_t at,
                  const ShaderCalls& calls, uint32_t& r3) {
  Or64(mask, guest::LoadU64(p + 0));
  if (guest::LoadU64(p + 8) != 0) {
    Or64(d.render_dirty_address(), 2);
  }
  uint32_t record = p + 24;
  const uint32_t end = guest::LoadU32(p + 16) + record;
  const uint32_t shadow = d.fetch_constants_address();  // the register shadow (0x4800 on)
  // The copy records, up to one with a count of 0.
  bool masked = false;
  while (record < end) {
    const uint16_t count = guest::LoadU16(record + 2);
    const uint16_t offset = guest::LoadU16(record + 0);
    record += 4;
    if (count == 0) {
      masked = true;
      break;
    }
    const uint32_t bytes = uint32_t(count) << 2;
    const uint32_t destination = offset + shadow;
    if (!native::Buffers_Memcpy(destination, record, bytes, at)) {
      calls.memcpy(destination, record, bytes, at);
    }
    r3 = destination;
    record += bytes;
  }
  if (!masked) {
    return;
  }
  // The masked records, up to another count of 0 or the end: a pair of
  // words a shadow word, the count going down by 2 (16 bits) until it's 0.
  while (record < end) {
    uint16_t count = guest::LoadU16(record + 2);
    const uint16_t offset = guest::LoadU16(record + 0);
    record += 4;
    if (count == 0) {
      return;
    }
    uint32_t word = offset + shadow;
    do {
      const uint32_t value = (guest::LoadU32(record + 0) & guest::LoadU32(word)) |
                             guest::LoadU32(record + 4);
      record += 8;
      guest::StoreU32(word, value);
      word += 4;
      count = uint16_t(count - 2);
    } while (count != 0);
  }
}

}  // namespace

uint32_t SetVertexShader(uint32_t device, uint32_t shader,
                         const ShaderCalls& calls) {
  ITC_NATIVE_RUNNING("sub_822A8808 Device::SetVertexShader");
  const Device d(device);
  uint32_t r3 = device;
  const uint32_t bound = d.vertex_shader();
  const bool same = shader != 0 && shader == bound;
  refcount::NoteSetVertexShader(same, shader);
  if (same) {
    // The rebind skip: AddRef and Release would leave the count as it is;
    // Release's r3 would be that count.
    r3 = schema::VertexShader(shader).reference_count();
  } else {
    if (shader != 0) {
      r3 = refcount::AddRef(shader);
    }
    // Read again after AddRef, as the original does.
    const uint32_t old = d.vertex_shader();
    r3 = old;
    if (old != 0) {
      r3 = calls.release(old);
    }
  }
  const uint8_t flags = d.flags2();
  d.set_vertex_shader(shader);
  d.set_flags2(flags & 0x7F);
  Or64(d.shader_dirty_address(), kVertexShaderBit);
  if (shader == 0) {
    return r3;
  }
  const uint32_t header = shader + kVertexPatches;
  if (header == 0) {
    return r3;  // the original's addic. on the sum
  }
  const uint32_t offset = guest::LoadU32(header + 12);
  if (offset == 0) {
    return r3;
  }
  ApplyPatches(d, offset + header, d.vertex_float_dirty_address(), 0x822A88EC, calls, r3);
  return r3;
}

uint32_t SetVertexShaderEntry(uint32_t device, uint32_t shader,
                              const ShaderCalls& calls) {
  ITC_NATIVE_RUNNING("sub_822A8958 D3DDevice_SetVertexShader");
  Device(device).set_entry_vertex_shader(shader);
  return SetVertexShader(device, shader, calls);
}

uint32_t SetPixelShader(uint32_t device, uint32_t shader,
                        const ShaderCalls& calls) {
  ITC_NATIVE_RUNNING("sub_822A8618 Device::SetPixelShader");
  const Device d(device);
  uint32_t r3 = device;
  d.set_pixel_shader(shader);
  for (uint64_t bit : kPixelShaderBits) {
    Or64(d.shader_dirty_address(), bit);
  }
  if (shader == 0) {
    return r3;
  }
  const uint32_t header = shader + kPixelPatches;
  const uint32_t offset = guest::LoadU32(header + 12);
  if (offset == 0) {
    return r3;
  }
  ApplyPatches(d, offset + header, d.pixel_float_dirty_address(), 0x822A86D4, calls, r3);
  return r3;
}

void SetVertexDeclaration(uint32_t device, uint32_t declaration) {
  ITC_NATIVE_RUNNING("sub_822A8960 Device::SetVertexDeclaration");
  const Device d(device);
  d.set_vertex_declaration(declaration);
  Or64(d.shader_dirty_address(), kVertexShaderBit);
}

}  // namespace graphics::device_shaders
