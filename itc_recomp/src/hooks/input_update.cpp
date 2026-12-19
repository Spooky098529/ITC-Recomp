// Input::Update (sub_820990F0) natively: the edge between the recompiled
// game and our plain C++ input (src/input/). In the recompiled order, it
//
// 1. reads the four physical pads (input::PhysicalPad_Read, replacing
//    sub_82591C18), copying each pad's fields in and out of guest memory;
// 2. builds the five logical pads (input::LogicalPad_*, replacing
//    sub_82591918) from their bound devices' values;
// 3. updates each processor and 4. each listener's first object
//    (input::InputProcessor_Update, replacing sub_82592188, for the class
//    every one of them has in a race; any other object is called).
//
// sub_82592188 is reached through a vtable, so its override below is an
// adapter for any recompiled caller.
//
// The manager is in host memory (E5 step 4), its pads and processors
// embedded objects reached through interior handles. The whole manager is
// translated once an update (owner_fields::Fields, memory/owner_fields.h)
// and every pad's, processor's, device's and listener list's fields read and
// written through that, the same bytes as the views' loads and stores by
// offset, which went out of line per field (the owner's layout found again
// each time); a Fields per pad and processor still cost ~25 lookups a tick.
// See "Input::Update" in docs/archived_docs/pause-menu-fix.md for the layout.

#include "input_update.h"
#include "action_mappers/action_mappers.h"
#include "lifted/originals.h"
#include "hooks/native_entry.h"

#include "input/input_processor.h"
#include "input/logical_pad.h"
#include "input/physical_pad.h"

#include "base/log.h"
#include "lifted/sdk.h"
#include "schema/app_states.h"
#include "schema/input.h"
#include "schema/action_mappers.h"
#include "schema/model_animation.h"

#include <bit>
#include <optional>

namespace input_hooks {
namespace {

using owner_fields::Fields;

// The manager's bytes translated once (or, for sub_82592188's adapter, the
// processor's), translated again after anything that may run game code (a
// device's or listener's slot called). An object outside the range gets a
// Fields of its own, as each object had before.
struct Scope {
  uint32_t start;
  uint32_t size;
  Fields f;
  Scope(uint32_t start_, uint32_t size_) : start(start_), size(size_), f(start_, size_) {}
  void Rebuild() { f = Fields(start, size); }
  bool Holds(uint32_t address, uint32_t bytes) const {
    return address - start < size && bytes <= size - (address - start);
  }
  Fields For(uint32_t address, uint32_t bytes) const {
    return Holds(address, bytes) ? f : Fields(address, bytes);
  }
  // An object's vtable word: through the range's Fields inside it (the same
  // bytes guest::VtableWord reads: the guest's order in a plain block or a
  // blob, the owner's layout's in a host owner), else VtableWord itself.
  uint32_t Vtable(uint32_t object) const {
    return Holds(object, 4) ? f.U32(object) : guest::VtableWord(object);
  }
};

// The devices' vtable slot 1 (their values' address) for the two kinds bound
// in every race (see "Step 0 results" in docs/archived_docs/pause-menu-fix.md), done here;
// any other device is called.
constexpr uint32_t kPhysicalPadValues = 0x820988B8;  // device + 8
constexpr uint32_t kLogicalPadValues = 0x82591B30;   // device + 36
// The processors' and listeners' slot 1 (vtable 0x8206C0C4).
constexpr uint32_t kProcessorUpdate = 0x82592188;

// The return addresses of the recompiled calls, for the guest code called.
constexpr uint32_t kReturnFromDeviceValues = 0x82591970;
constexpr uint32_t kReturnFromProcessor = 0x8209916C;
constexpr uint32_t kReturnFromListener = 0x820991C8;

// A motor: model-animation.toml's PhysicalPadRecord (+0 the speed, +4 held,
// +8 the ticks left), through its pad's Fields.
void LoadMotor(const Fields& f, uint32_t address, input::PadMotor& motor) {
  const schema::PhysicalPadRecord r(address);
  motor.speed = f.F32(r.unknown_0_address());
  motor.held = int32_t(f.U32(r.unknown_4_address()));
  motor.ticks_left = int32_t(f.U32(r.unknown_8_address()));
}

void StoreMotor(const Fields& f, uint32_t address, const input::PadMotor& motor) {
  const schema::PhysicalPadRecord r(address);
  f.SetF32(r.unknown_0_address(), motor.speed);
  f.SetU32(r.unknown_4_address(), uint32_t(motor.held));
  f.SetU32(r.unknown_8_address(), uint32_t(motor.ticks_left));
}

// The pad's XInput gamepad at `at` (inside the capabilities, by address).
void StoreGamepad(const Fields& f, uint32_t at, const input::XInputGamepad& gamepad) {
  f.SetU16(at + 0, gamepad.buttons);
  f.SetU8(at + 2, gamepad.left_trigger);
  f.SetU8(at + 3, gamepad.right_trigger);
  f.SetU16(at + 4, uint16_t(gamepad.thumb_lx));
  f.SetU16(at + 6, uint16_t(gamepad.thumb_ly));
  f.SetU16(at + 8, uint16_t(gamepad.thumb_rx));
  f.SetU16(at + 10, uint16_t(gamepad.thumb_ry));
}

// The first `count` of a device's 40 values at `values` (guest memory, or
// a host pad's: ActionPadValues is dual), into `out`.
void LoadValues(const Scope& s, uint32_t values, float* out, int count) {
  const Fields f = s.For(values, schema::ActionPadValues::kSize);
  for (int i = 0; i < count; i++) {
    out[i] = f.F32(values + 4 * i);
  }
}

// A physical pad (212 bytes): the fields PhysicalPad_Read touches, in and out
// (the read is plain C++ over the struct: no game code runs in it).
void ReadPhysicalPad(const Scope& s, uint32_t address, uint32_t user) {
  const schema::PhysicalPad g(address);
  const Fields f = s.For(address, schema::PhysicalPad::kSize);
  input::PhysicalPad pad;
  pad.flags = f.U32(g.unknown_4_address());
  LoadMotor(f, g.record_a().address, pad.motors[0]);
  LoadMotor(f, g.record_b().address, pad.motors[1]);
  bool caps_read = input::PhysicalPad_Read(pad, user);
  f.SetU32(g.unknown_4_address(), pad.flags);
  const uint32_t values = g.values().address;
  for (int i = 0; i < input::kPadValues; i++) {
    f.SetF32(values + 4 * i, pad.values[i]);
  }
  StoreMotor(f, g.record_a().address, pad.motors[0]);
  StoreMotor(f, g.record_b().address, pad.motors[1]);
  if (caps_read) {
    // The XInput capabilities at +192: no field in PhysicalPad yet.
    const uint32_t caps = address + 192;
    f.SetU8(caps + 0, pad.caps.type);
    f.SetU8(caps + 1, pad.caps.sub_type);
    f.SetU16(caps + 2, pad.caps.flags);
    StoreGamepad(f, caps + 4, pad.caps.gamepad);
    f.SetU16(caps + 16, pad.caps.left_motor);
    f.SetU16(caps + 18, pad.caps.right_motor);
  }
}

// A device's values' address: its vtable slot 1 (r3 = device). `called`,
// when given, is set when the slot was called (game code ran); the scope is
// translated again then.
uint32_t DeviceValues(lifted::Regs& ctx, Scope& s, uint32_t device, bool* called = nullptr) {
  // Its vtable: its first word (a logical or a physical pad's).
  uint32_t function = schema::InputDeviceVtable(s.Vtable(device)).values();
  if (function == kPhysicalPadValues) {
    return schema::PhysicalPad(device).values().address;
  }
  if (function == kLogicalPadValues) {
    return schema::LogicalPad(device).values().address;
  }
  ctx.r3.u64 = device;
  ctx.lr = kReturnFromDeviceValues;
  if (called) {
    *called = true;
  }
  lifted::CallFromContext(ctx, function);
  s.Rebuild();
  return ctx.r3.u32;
}

// A logical pad (196 bytes): four bindings {u8 enabled at +4 + 8k, device at
// +8 + 8k}, values at +36.
void BuildLogicalPad(lifted::Regs& ctx, Scope& s, uint32_t pad) {
  const schema::LogicalPad logical(pad);
  // Translated again after a device's slot runs game code (never in play:
  // both kinds of device bound in a race are done here).
  std::optional<Fields> f;
  f.emplace(s.For(pad, schema::LogicalPad::kSize));
  float values[input::kPadValues] = {};
  for (uint32_t k = 0; k < 4; k++) {
    const schema::InputPadBinding binding = logical.binding(k);
    uint32_t device = f->U32(binding.device_address());
    if (!f->U8(binding.enabled_address()) || !device) {
      continue;
    }
    float device_values[input::kPadValues];
    bool called = false;
    const uint32_t device_values_address = DeviceValues(ctx, s, device, &called);
    if (called) {
      f.emplace(s.For(pad, schema::LogicalPad::kSize));
    }
    LoadValues(s, device_values_address, device_values, input::kPadValues);
    input::LogicalPad_Add(values, device_values);
  }
  input::LogicalPad_Clamp(values);
  const uint32_t out = logical.values().address;
  for (int i = 0; i < input::kPadValues; i++) {
    f->SetF32(out + 4 * i, values[i]);
  }
}

// A processor (416 bytes): the fields InputProcessor_Update reads, in, and
// those it writes, out.
// The processor's offsets (schema/input.h's InputProcessor; in host memory,
// E5 step 4, its arrays read and written by offset).
constexpr uint32_t kRaw = 32;
constexpr uint32_t kAdjusted = 64;
constexpr uint32_t kLeftDirection = 96;
constexpr uint32_t kRightDirection = 112;
constexpr uint32_t kLengths = 128;
constexpr uint32_t kButtons = 136;
constexpr uint32_t kHeldTicks = 284;

void LoadProcessor(const Fields& f, uint32_t object, input::InputProcessor& p) {
  const schema::InputProcessor o(object);
  p.dead_zone[0] = f.F32(o.dead_zone_x_address());
  p.dead_zone[1] = f.F32(o.dead_zone_y_address());
  p.dead_zone[2] = f.F32(o.dead_zone_trigger_address());
  p.dead_zone[3] = f.F32(o.dead_zone_unused_address());
  p.held = f.U32(o.held_address());
  p.repeat_delay = int32_t(f.U32(o.repeat_delay_address()));
  p.repeat_period = int32_t(f.U32(o.repeat_period_address()));
  for (int i = 0; i < 32; i++) {
    p.held_ticks[i] = int32_t(f.U32(object + kHeldTicks + 4 * i));
  }
}

void StoreFloats(const Fields& f, uint32_t at, const float* values, int count) {
  for (int i = 0; i < count; i++) {
    f.SetF32(at + 4 * i, values[i]);
  }
}

void StoreProcessor(const Fields& f, uint32_t object, const input::InputProcessor& p) {
  const schema::InputProcessor o(object);
  StoreFloats(f, object + kRaw, p.raw, 8);
  StoreFloats(f, object + kAdjusted, p.adjusted, 8);
  StoreFloats(f, object + kLeftDirection, p.direction[0], 4);
  StoreFloats(f, object + kRightDirection, p.direction[1], 4);
  StoreFloats(f, object + kLengths, p.length, 2);
  StoreFloats(f, object + kButtons, p.buttons, 32);
  f.SetU32(o.pressed_address(), p.pressed);
  f.SetU32(o.released_address(), p.released);
  f.SetU32(o.held_address(), p.held);
  for (int i = 0; i < 32; i++) {
    f.SetU32(object + kHeldTicks + 4 * i, uint32_t(p.held_ticks[i]));
  }
}

// sub_82592188 natively (r3 = object, r4 = its logical pad). Returns the
// pad's values' address, which the original leaves in r3. The original
// stores the directions with stvx, which drops the address's low 4 bits;
// objects are 16-byte aligned, and any that isn't is left to the original.
bool UpdateProcessor(lifted::Regs& ctx, Scope& s, uint32_t object, uint32_t pad,
                     uint32_t* values_address) {
  if (object & 0xF) {
    return false;
  }
  *values_address = DeviceValues(ctx, s, pad);
  float values[input::kPadValues];
  LoadValues(s, *values_address, values, input::kPadValues);
  // After the device's slot (which may run game code: the scope is
  // translated again then).
  const Fields f = s.For(object, schema::InputProcessor::kSize);
  input::InputProcessor processor;
  LoadProcessor(f, object, processor);
  input::InputProcessor_Update(processor, values);
  StoreProcessor(f, object, processor);
  return true;
}

// Calls `object`'s vtable slot 1 with r4 = its logical pad.
void UpdateWithPad(lifted::Regs& ctx, Scope& s, uint32_t object, uint32_t pad,
                   uint32_t return_address) {
  // Its vtable word (a listener may be any object: read from either shape).
  uint32_t function = schema::InputProcessorVtable(s.Vtable(object)).update();
  uint32_t values_address;
  if (function == kProcessorUpdate && UpdateProcessor(ctx, s, object, pad, &values_address)) {
    return;
  }
  ctx.r3.u64 = object;
  ctx.r4.u64 = pad;
  ctx.lr = return_address;
  lifted::CallFromContext(ctx, function);
  s.Rebuild();
}

}  // namespace

ITC_REGS_STEP(InputUpdate_Run) {
  uint32_t manager = ctx.r3.u32;
  uint64_t saved_lr = ctx.lr;
  // The recompiled function's frame, so the guest code called finds the
  // stack as it did.
  guest::StackFrame frame(ctx, 144);

  const schema::InputManager m(manager);
  Scope s(manager, schema::InputManager::kSize);
  for (uint32_t i = 0; i < 4; i++) {
    ReadPhysicalPad(s, m.physical_pad(i).address, i);
  }
  for (uint32_t j = 0; j < 5; j++) {
    BuildLogicalPad(ctx, s, m.logical_pad(j).address);
  }
  for (uint32_t j = 0; j < 5; j++) {
    UpdateWithPad(ctx, s, m.processor(j).address, m.logical_pad(j).address,
                  kReturnFromProcessor);
  }
  for (uint32_t j = 0; j < 5; j++) {
    // A PtrList (app-states.toml's); only the head's previous node's object
    // is updated (the last listener, the only one in play).
    const schema::PtrList list = m.listener_list(j);
    const Fields lf = s.For(list.address, schema::PtrList::kSize);
    if (!lf.U32(list.size_address())) {
      continue;
    }
    const schema::PtrListNode head(lf.U32(list.head_address()));
    const schema::PtrListNode node = head.previous();
    if (node.address == head.address) {
      // An empty list with a count; the game traps here (twi 31).
      ITC_LOG_ERROR("Input::Update: listener slot {} has a count but no node", j);
      continue;
    }
    UpdateWithPad(ctx, s, node.value(), m.logical_pad(j).address, kReturnFromListener);
  }
  ctx.lr = saved_lr;
}

}  // namespace input_hooks

ITC_NATIVE_ENTRY_ALWAYS(82592188) {
  
  uint32_t values_address;
  input_hooks::Scope s(ctx.r3.u32, schema::InputProcessor::kSize);
  if (input_hooks::UpdateProcessor(ctx, s, ctx.r3.u32, ctx.r4.u32, &values_address)) {
    ctx.r3.u64 = values_address;
  } else {
    lifted::original::c82592188(ctx);
  }
}
