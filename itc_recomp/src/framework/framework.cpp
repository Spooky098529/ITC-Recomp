// The app framework natively (docs/functions/framework.md).

#include "framework/framework.h"

#include "guest.h"

#include "base/log.h"
#include "file_layer/file_layer.h"
#include "framework/run_loop.h"
#include "models/xpr.h"
#include "memory/c_runtime_heap.h"
#include "memory/handles.h"
#include "memory/host_copy.h"
#include "memory/object_words.h"
#include "schema/app_states.h"
#include "schema/framework.h"

#include <algorithm>
#include <array>
#include <cstring>

namespace framework {

namespace {

// A getter's word: the Framework's directly, else the view's read.
template <uint32_t Offset>
uint32_t GetterWord(uint32_t object, uint32_t (schema::FrameworkGetterSelf::*read)() const) {
  uint32_t word;
  // Called on the framework and its interfaces at + 8, + 20 and + 24.
  if (HostWord(object + Offset, schema::kFrameworkLayout, &word)) {
    return word;
  }
  return (schema::FrameworkGetterSelf(object).*read)();
}

}  // namespace

namespace {

// The bytes where a layout's table (memory/host_copy.cpp's ExactTable, which
// memory::LoadLoneWord reads) gives a 4-byte field no other field overlaps,
// worked out at compile time the same way: the fields covering each byte
// (counted to 2), and a field of up to 8 bytes covered by itself alone
// marks its first byte with its width. Past the last field: none.
constexpr uint32_t LayoutEnd(const memory::Layout& layout) {
  uint32_t end = 0;
  for (uint32_t i = 0; i < layout.count; i++) {
    end = std::max(end, layout.fields[i].offset + layout.fields[i].width);
  }
  return end;
}
template <uint32_t End>
constexpr std::array<bool, End> LoneWordsOf(const memory::Layout& layout) {
  std::array<uint8_t, End> covers{};
  for (uint32_t i = 0; i < layout.count; i++) {
    const memory::LayoutField& f = layout.fields[i];
    for (uint32_t b = 0; b < f.width; b++) {
      covers[f.offset + b] = uint8_t(std::min(covers[f.offset + b] + 1, 2));
    }
  }
  // As the table's classes, the later field written last (the width at its
  // first byte only where it's alone).
  std::array<uint8_t, End> classes{};
  for (uint32_t i = 0; i < layout.count; i++) {
    const memory::LayoutField& f = layout.fields[i];
    bool alone = f.width <= 8;
    for (uint32_t b = 0; b < f.width && alone; b++) {
      alone = covers[f.offset + b] == 1;
    }
    for (uint32_t b = 0; b < f.width; b++) {
      classes[f.offset + b] = !alone ? 0xFF : b == 0 ? uint8_t(f.width) : 0x80;
    }
  }
  std::array<bool, End> lone{};
  for (uint32_t o = 0; o < End; o++) {
    lone[o] = classes[o] == 4;
  }
  return lone;
}
constexpr uint32_t kAppEnd = LayoutEnd(schema::kAppLayout);
constexpr uint32_t kFrameworkEnd = LayoutEnd(schema::kFrameworkLayout);
constexpr auto kAppLone = LoneWordsOf<kAppEnd>(schema::kAppLayout);
constexpr auto kFrameworkLone = LoneWordsOf<kFrameworkEnd>(schema::kFrameworkLayout);
// Both layouts are lone words at multiples of 4 (the App's with no field at
// +112): the words the render manager's slots read are among them.
static_assert(kAppLone[16] && kAppLone[24] && !kAppLone[25] && !kAppLone[112]);
static_assert(kFrameworkLone[36] && kFrameworkLone[80] && !kFrameworkLone[38]);

}  // namespace

bool HostWord(uint32_t address, const memory::Layout& layout, uint32_t* out,
              const memory::Layout* other) {
  // memory::LoadLoneWord's checks, inline (the render manager's slots and
  // the framework's getters run per draw: each had been a call, and a
  // lookup of the layout's table), for the App's and the Framework's
  // layouts, whose tables are known at compile time; any other layout
  // through LoadLoneWord itself.
  memory::HandleInfo info;
  if (!memory::DescribeHandle(address, &info) ||
      (info.layout != &layout && (!other || info.layout != other)) ||
      uint64_t(info.offset) + 4 > info.size) {
    return false;
  }
  const uint32_t inside = info.offset < info.element ? info.offset : info.offset % info.element;
  bool lone;
  if (info.layout == &schema::kAppLayout) {
    lone = inside < kAppEnd && kAppLone[inside];
  } else if (info.layout == &schema::kFrameworkLayout) {
    lone = inside < kFrameworkEnd && kFrameworkLone[inside];
  } else {
    return memory::LoadLoneWord(address, layout, other, out);
  }
  if (!lone) {
    return false;
  }
  std::memcpy(out, static_cast<const uint8_t*>(info.object) + info.offset, 4);
  return true;
}

uint32_t Flag133(uint32_t object) {
  ITC_NATIVE_RUNNING("sub_82090760 Framework flag +133");
  return schema::Framework(object).restart_requested();
}

uint32_t Flag134(uint32_t object) {
  ITC_NATIVE_RUNNING("sub_82090768 Framework flag +134");
  return schema::Framework(object).app_finished();
}

uint32_t Word60(uint32_t object) {
  ITC_NATIVE_RUNNING("sub_82090770 word +60");
  return GetterWord<60>(object, &schema::FrameworkGetterSelf::word_60);
}

uint32_t Word64(uint32_t object) {
  ITC_NATIVE_RUNNING("sub_82090778 word +64");
  return GetterWord<64>(object, &schema::FrameworkGetterSelf::word_64);
}

uint32_t Word88(uint32_t object) {
  ITC_NATIVE_RUNNING("sub_82090788 word +88");
  return GetterWord<88>(object, &schema::FrameworkGetterSelf::word_88);
}

uint32_t Word68(uint32_t object) {
  ITC_NATIVE_RUNNING("sub_8248F030 word +68");
  return GetterWord<68>(object, &schema::FrameworkGetterSelf::word_68);
}

uint32_t Word44(uint32_t object) {
  ITC_NATIVE_RUNNING("sub_824892F8 word +44");
  return GetterWord<44>(object, &schema::FrameworkGetterSelf::word_44);
}

uint32_t InputManagerFrom36(uint32_t self) {
  ITC_NATIVE_RUNNING("sub_82090830 Framework +36 slot 1");
  return Word64(self - 12);
}

uint32_t RendererFrom52(uint32_t self) {
  ITC_NATIVE_RUNNING("sub_82090828 Framework +52 slot 2");
  return Word68(self - 44);
}

uint32_t WorkerPoolFrom52(uint32_t self) {
  ITC_NATIVE_RUNNING("sub_82090838 Framework +52 slot 1");
  return Word44(self - 28);
}

uint32_t RendererOrTextFrom24(uint32_t self) {
  ITC_NATIVE_RUNNING("sub_82090860 Framework +24 slot 4");
  return Word68(self - 16);
}

uint32_t SceneFrom52(uint32_t self) {
  ITC_NATIVE_RUNNING("sub_82090868 Framework +52 slot 3");
  return Word60(self - 32);
}

uint32_t RendererFrom36(uint32_t self) {
  ITC_NATIVE_RUNNING("sub_820908E0 Framework +36 slot 2");
  return Word68(self - 28);
}

uint32_t WorkerPoolFrom36(uint32_t self) {
  ITC_NATIVE_RUNNING("sub_820908E8 Framework +36 slot 4");
  return Word44(self - 12);
}

uint32_t SceneFrom36(uint32_t self) {
  ITC_NATIVE_RUNNING("sub_82090908 Framework +36 slot 3");
  return Word60(self - 16);
}

void DebugFontSetPosition(uint32_t x, uint32_t y) {
  ITC_NATIVE_RUNNING("sub_8258BE08 DebugFont::SetPosition");
  using Globals = schema::FrameworkGlobals;
  Globals::set_debug_font_line_x(x);
  Globals::set_debug_font_line_y(y);
  Globals::set_debug_font_cursor_x(x);
  Globals::set_debug_font_cursor_y(y);
}

uint64_t DebugFontInit(uint32_t data, uint32_t sp, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8258BD58 DebugFont::Init");
  constexpr uint32_t kNew = 0x825A6880, kXprCreate = 0x82596F68;
  // The original's 112-byte frame held only its back chain: the guest calls
  // below get `sp` (E5 step 6).
  using Globals = schema::FrameworkGlobals;
  Globals::set_debug_font_loaded(1);
  Globals::set_debug_font_cursor_x(0);
  Globals::set_debug_font_cursor_y(0);
  Globals::set_debug_font_line_x(0);
  Globals::set_debug_font_line_y(0);
  Globals::set_debug_font_word_16(0);
  Globals::set_debug_font_line_x(32);
  Globals::set_debug_font_line_y(0);
  Globals::set_debug_font_cursor_x(32);
  Globals::set_debug_font_cursor_y(0);
  Globals::set_debug_font_byte_16(255);
  Globals::set_debug_font_byte_17(255);
  Globals::set_debug_font_byte_18(255);
  Globals::set_debug_font_byte_19(255);
  uint32_t xpr;
  if (const auto block = memory::crt::OperatorNew(24)) {
    xpr = *block;
  } else {
    xpr = uint32_t(call(kNew, sp, 0x8258BDD0, 24, 0, 0));
  }
  if (xpr != 0) {
    models::XprConstruct(xpr);
  }
  Globals::set_debug_font_xpr(xpr);
  const uint64_t r3 = call(kXprCreate, sp, 0x8258BDF0, xpr, data, 0);
  // lfs and two stfs: the float through a double and back.
  const float scale = float(double(Globals::debug_font_default_scale()));
  Globals::set_debug_font_scale_x(scale);
  Globals::set_debug_font_scale_y(scale);
  return r3;
}

uint32_t DebugTextLoadFont(uint32_t text, uint32_t sp, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82090CC0 DebugText::LoadFont");
  constexpr uint32_t kOpen = 0x820A6AB8, kNew = 0x825A6940, kRead = 0x8258C820;
  constexpr uint32_t kClose = 0x8258C718;
  constexpr uint32_t kName = 0x82000BB0;  // game:\DATA\DEBUG\DEBFONT.XPR
  const uint32_t frame = sp - 128;
  guest::StoreU32(frame, sp);
  const uint32_t file = frame + 96;
  file_layer::GameFileConstruct(file);
  guest::StoreU8(frame + 80, 0);
  if ((call(kOpen, frame, 0x82090CF8, file, kName, frame + 80) & 0xFF) != 0) {
    const uint32_t size = file_layer::FileGetSize(file);
    const schema::DebugText debug_text(text);
    debug_text.set_font_size(size);
    uint32_t buffer;
    if (const auto block = memory::crt::OperatorNew(size)) {
      buffer = *block;
    } else {
      buffer = uint32_t(call(kNew, frame, 0x82090D10, size, 0, 0));
    }
    guest::StoreU32(frame + 84, debug_text.font_size());
    debug_text.set_font_data(buffer);
    call(kRead, frame, 0x82090D2C, file, buffer, frame + 84);
    call(kClose, frame, 0x82090D34, file, 0, 0);
    DebugFontInit(debug_text.font_data(), frame, call);
    schema::FrameworkGlobals::set_debug_font_word_40(681);  // sub_8258BE48(681)
  }
  file_layer::GameFileDestruct(file);
  return file;
}

void DebugTextSetPosition(uint32_t x, uint32_t y) {
  ITC_NATIVE_RUNNING("sub_82091050 DebugText::SetPosition");
  DebugFontSetPosition(schema::DebugTextCoordinate(x).value(),
                       schema::DebugTextCoordinate(y).value());
}

uint32_t VirtualTarget(uint32_t object, uint32_t offset) {
  return guest::LoadU32(guest::VtableWord(object) + offset);
}

namespace {

// Each thunk's "native running" line, once whichever form ran it.
void NoteDelegateInvoke() { ITC_NATIVE_RUNNING("sub_8223A3F0 Delegate::Invoke"); }
void NoteMemberDelegateInvoke() { ITC_NATIVE_RUNNING("sub_82233460 MemberDelegate::Invoke"); }
void NoteTickHandlerInvoke() { ITC_NATIVE_RUNNING("sub_82099A98 TickHandler::Invoke"); }

}  // namespace

uint32_t DelegateInvokeObject(uint32_t delegate) {
  NoteDelegateInvoke();
  return guest::LoadU32(delegate + 4);
}

uint32_t DelegateInvokeObject(const memory::ObjectWords& words, uint32_t at) {
  NoteDelegateInvoke();
  return words.U32(at + 4);
}

uint32_t DelegateInvokeObject(const schema::AppDelegateData& delegate) {
  NoteDelegateInvoke();
  return delegate.object;
}

MemberDelegateCall MemberDelegateInvokeCall(uint32_t delegate) {
  NoteMemberDelegateInvoke();
  // The original's order: +12, +4, +8.
  const uint32_t offset = guest::LoadU32(delegate + 12);
  const uint32_t object = guest::LoadU32(delegate + 4);
  const uint32_t function = guest::LoadU32(delegate + 8);
  return {uint64_t(offset) + uint64_t(object), object, function};
}

MemberDelegateCall MemberDelegateInvokeCall(const memory::ObjectWords& words, uint32_t at) {
  NoteMemberDelegateInvoke();
  const uint32_t offset = words.U32(at + 12);
  const uint32_t object = words.U32(at + 4);
  const uint32_t function = words.U32(at + 8);
  return {uint64_t(offset) + uint64_t(object), object, function};
}

// The object's vtable word: the frame start's (host memory, the target in
// play) read straight, else through DelegateTarget's view as before (on a
// FrameStart handle that view went out of line, the owner's layout looked
// up for the word on every tick).
namespace {
uint32_t DelegateTargetVtableOf(uint32_t object) {
  if (const schema::FrameStartData* frame_start = schema::FrameStart(object).direct()) {
    return frame_start->vtable;
  }
  return schema::DelegateTarget(object).vtable_bits();
}
}  // namespace

uint32_t DelegateSlot0Target(uint32_t object) {
  ITC_NATIVE_RUNNING("sub_82096330 Delegate slot 0 thunk");
  return schema::DelegateTargetVtable(DelegateTargetVtableOf(object)).slot_0();
}

uint32_t DelegateSlot1Target(uint32_t object) {
  ITC_NATIVE_RUNNING("sub_82096340 Delegate slot 1 thunk");
  return schema::DelegateTargetVtable(DelegateTargetVtableOf(object)).slot_1();
}

uint32_t TickHandlerTarget(uint32_t delegate) {
  NoteTickHandlerInvoke();
  return schema::RunLoopDelegate(delegate).vtable().invoke();
}

uint32_t TickHandlerTarget(const memory::ObjectWords& delegate) {
  NoteTickHandlerInvoke();
  return schema::RunLoopDelegateVtable(delegate.U32(0)).invoke();
}

uint32_t TickHandlerTarget(const schema::AppDelegateData& delegate) {
  NoteTickHandlerInvoke();
  return schema::RunLoopDelegateVtable(delegate.vtable).invoke();
}

VirtualCall FrameworkStartCall(uint32_t framework) {
  ITC_NATIVE_RUNNING("sub_820902B0 Framework::Start");
  const schema::FrameworkAppInterface app = schema::Framework(framework).app();
  return {app.address, app.vtable().start()};
}

VirtualCall AppInputSourceCall(uint32_t self) {
  ITC_NATIVE_RUNNING("sub_82094350 App input source");
  const schema::FrameworkInterface source = schema::AppPart4(self).framework_interface();
  return {source.address, source.vtable().slot_1()};
}

VirtualCall AppInputSourceFrom16Call(uint32_t self) {
  ITC_NATIVE_RUNNING("sub_820944C8 App +16 slot +36");
  return AppInputSourceCall(self - 12);
}

void FrameworkOnTick(uint32_t framework, uint32_t loop, uint32_t key,
                     const OnTickCalls& calls) {
  ITC_NATIVE_RUNNING("sub_820902C8 Framework::OnTick");
  const schema::Framework fw(framework);
  guest::StoreU32(key, 0);
  calls.get_processor(fw.input_manager(), key);
  const uint32_t app = fw.app().address;
  fw.set_restart_requested(0);
  if ((calls.app_continues(app) & 0xFF) == 0) {
    guest::StoreU32(key, 7);
    calls.remove_tick_handler(loop, key);
    fw.set_app_finished(1);
  }
}

std::optional<bool> RunLoopAddRequest(uint32_t loop, uint32_t type, uint32_t key,
                                      uint32_t delegate, uint32_t request,
                                      const std::function<uint32_t(uint32_t)>& clone) {
  if (type == 0) {
    ITC_NATIVE_RUNNING("sub_8209AAA8 RunLoop::AddTickHandler");
  } else {
    ITC_NATIVE_RUNNING("sub_8209AB48 RunLoop::AddListener");
  }
  const schema::Request built(request);
  built.set_type(type);
  built.set_key(schema::RunLoopHandlerKey(key).key());
  built.set_delegate(clone(delegate));
  return RequestsPushBack(schema::RunLoop(loop).requests_address(), request);
}

void FrameworkConstruct(uint32_t framework) {
  ITC_NATIVE_RUNNING("sub_82090420 Framework::Framework");
  static constexpr uint32_t kVtables[16] = {
      0x82000B90, 0x82000B8C, 0x82000B84, 0x82000B80, 0x82000B7C, 0x82000B70,
      0x82000B4C, 0x82000B38, 0x82000B28, 0x82000AFC, 0x82000AF4, 0x82000AEC,
      0x82000AE4, 0x82000AD4, 0x82000ACC, 0x82000AC8};
  // The sixteen interfaces' vtable words, +0 to +60 in order.
  const schema::Framework fw(framework);
  using Set = void (schema::Framework::*)(uint32_t) const;
  static constexpr Set kSetters[16] = {
      &schema::Framework::set_vtable,    &schema::Framework::set_vtable_4,
      &schema::Framework::set_vtable_8,  &schema::Framework::set_vtable_12,
      &schema::Framework::set_vtable_16, &schema::Framework::set_vtable_20,
      &schema::Framework::set_vtable_24, &schema::Framework::set_vtable_28,
      &schema::Framework::set_vtable_32, &schema::Framework::set_vtable_36,
      &schema::Framework::set_vtable_40, &schema::Framework::set_vtable_44,
      &schema::Framework::set_vtable_48, &schema::Framework::set_vtable_52,
      &schema::Framework::set_vtable_56, &schema::Framework::set_vtable_60};
  for (uint32_t i = 0; i < 16; i++) {
    (fw.*kSetters[i])(kVtables[i]);
  }
  fw.set_run_loop(0u);
  fw.set_frame_driver(0);
  fw.set_scene(0);
  fw.set_worker_pool(0u);
  fw.set_worker_pool_2(0u);
  fw.set_input_manager(0);
  fw.set_debug_text(0u);
  fw.set_unknown_96(0);
  fw.set_unknown_100(0);
  fw.set_unknown_104(0);
  fw.set_save_devices(0);
  fw.set_users(0);
  fw.set_unknown_132(0);
  fw.set_restart_requested(0);
  fw.set_app_finished(0);
}

VirtualCall FrameworkDeleteCall(uint32_t holder) {
  ITC_NATIVE_RUNNING("sub_82090350 Framework delete");
  const uint32_t framework = schema::FrameworkHolder(holder).framework().address;
  if (framework == 0) {
    return {0, 0};
  }
  return {framework, VirtualTarget(framework, 0)};
}

void FrameworkDestruct(uint32_t framework) {
  ITC_NATIVE_RUNNING("sub_820905E0 Framework::~Framework");
  using Set = void (schema::Framework::*)(uint32_t) const;
  struct Store {
    Set set;
    uint32_t value;
  };
  using F = schema::Framework;
  // The original's stores, in its order.
  static constexpr Store kStores[] = {
      {&F::set_vtable_40_bits, 0x82000AF4}, {&F::set_vtable_4_bits, 0x82000B8C},
      {&F::set_vtable_8_bits, 0x82000B84},  {&F::set_vtable_12_bits, 0x82000B80},
      {&F::set_vtable_16_bits, 0x82000B7C}, {&F::set_vtable_20_bits, 0x82000B70},
      {&F::set_vtable_24_bits, 0x82000B4C}, {&F::set_vtable_28_bits, 0x82000B38},
      {&F::set_vtable_32_bits, 0x82000B28}, {&F::set_vtable_36_bits, 0x82000AFC},
      {&F::set_vtable_44_bits, 0x82000AEC}, {&F::set_vtable_48_bits, 0x82000AE4},
      {&F::set_vtable_52_bits, 0x82000AD4}, {&F::set_vtable_56_bits, 0x82000ACC},
      {&F::set_vtable_60_bits, 0x82000AC8}, {&F::set_vtable_60_bits, 0x82010B5C},
      {&F::set_vtable_56_bits, 0x82000AB4}, {&F::set_vtable_52_bits, 0x82000D48},
      {&F::set_vtable_48_bits, 0x82000AB4}, {&F::set_vtable_44_bits, 0x82000AB4},
      {&F::set_vtable_40_bits, 0x82000AB4}, {&F::set_vtable_36_bits, 0x82000A88},
      {&F::set_vtable_32_bits, 0x82000D48}, {&F::set_vtable_28_bits, 0x82000A74},
      {&F::set_vtable_24_bits, 0x82000A50}, {&F::set_vtable_20_bits, 0x82000ABC},
      {&F::set_vtable_16_bits, 0x82010B5C}, {&F::set_vtable_12_bits, 0x82010B5C},
      {&F::set_vtable_8_bits, 0x82000AB4},  {&F::set_vtable_4_bits, 0x82010B5C},
      {&F::set_vtable_bits, 0x82000A38}};
  const F fw(framework);
  for (const Store& store : kStores) {
    (fw.*store.set)(store.value);
  }
}

uint32_t FrameworkInit(uint32_t framework, uint32_t loop, uint32_t frame,
                       const InitCalls& calls) {
  ITC_NATIVE_RUNNING("sub_82090A08 Framework::Init");
  const schema::Framework fw(framework);
  const auto store = [&](uint32_t offset, uint32_t value) {
    guest::StoreU32(frame + offset, value);
  };
  // The users' block (+144) and the worker pools' thread tables (+136,
  // +160).
  store(168, 5);
  store(136, 2);
  store(140, 2);
  fw.set_run_loop_bits(loop);
  store(164, 2);
  store(160, 3);
  store(172, 2);
  store(144, loop);
  store(148, framework + 60);
  store(152, 0);
  store(156, 0);
  // Users::Create (r4 the run loop, as the caller left it).
  uint32_t made = calls.call({0x82099A08, frame + 144, {}, {}, {}, {}, 0x82090A64});
  store(176, loop);
  fw.set_users_bits(made);
  store(180, framework + 56);
  store(184, 1);
  store(188, 1);
  // SaveDevices::Create.
  made = calls.call({0x820A63C8, frame + 176, 100, {}, {}, framework + 56, 0x82090A90});
  store(224, loop);
  store(244, 1);
  store(232, 13);
  fw.set_save_devices_bits(made);
  store(228, framework + 12);
  store(236, 4);
  store(240, frame + 136);
  // WorkerPool::Create, twice.
  made = calls.call({0x82095620, frame + 224, {}, {}, {}, frame + 136, 0x82090AC8});
  store(192, loop);
  store(196, framework + 12);
  store(204, 3);
  store(212, 2);
  store(200, 12);
  fw.set_worker_pool_bits(made);
  store(208, frame + 160);
  made = calls.call({0x82095620, frame + 192, {}, {}, {}, frame + 160, 0x82090AF8});
  store(128, loop);
  fw.set_worker_pool_2_bits(made);
  store(132, framework + 4);
  // FrameDriver::Create.
  made = calls.call({0x820925A0, frame + 128, {}, {}, {}, framework + 4, 0x82090B14});
  store(112, loop);
  fw.set_frame_driver_bits(made);
  store(116, framework + 40);
  // The frame start: operator new(8) (in host memory), FrameStart::FrameStart.
  uint32_t object = schema::FrameStart::New().address;
  calls.host_alloc();
  uint32_t service = 0;
  if (object != 0) {
    service = calls.call({0x82092710, object, frame + 112, {}, {}, framework + 40, 0x82090B40});
  }
  store(96, loop);
  fw.set_frame_start_bits(service);
  store(100, framework + 8);
  // Scene::Create, Input::Create, DebugText::Create.
  made = calls.call({0x82098C70, frame + 96, {}, {}, {}, framework + 8, 0x82090B64});
  store(272, loop);
  fw.set_scene_bits(made);
  store(276, framework + 16);
  made = calls.call({0x820993E8, frame + 272, {}, {}, {}, framework + 16, 0x82090B80});
  const uint32_t pool = fw.worker_pool_bits();
  store(108, pool);
  fw.set_input_manager_bits(made);
  store(104, framework + 20);
  made = calls.call({0x82091160, frame + 104, {}, {}, {}, framework + 20, 0x82090BA0});
  store(120, loop);
  fw.set_debug_text_bits(made);
  store(124, framework + 52);
  // The frame passes: operator new(44), FramePasses::FramePasses.
  object = calls.call({0x825A6880, 44, {}, {}, {}, framework + 52, 0x82090BBC});
  service = 0;
  if (object != 0) {
    service = calls.call({0x82098630, object, frame + 120, {}, {}, {}, 0x82090BCC});
  }
  fw.set_frame_passes_bits(service);
  // The two pool makers: operator new(8) each (in host memory), then
  // PoolMaker::PoolMaker and sub_820AC848.
  object = schema::MorphJobMaker::New().address;
  calls.host_alloc();
  service = 0;
  if (object != 0) {
    service = calls.call({0x820AC8F8, object, framework + 44, {}, {}, {}, 0x82090BF4});
  }
  fw.set_pool_maker_bits(service);
  object = schema::MorphJobMaker::New().address;
  calls.host_alloc();
  service = 0;
  if (object != 0) {
    service = calls.call({0x820AC848, object, framework + 48, {}, {}, {}, 0x82090C1C});
  }
  fw.set_morph_job_maker_bits(service);
  // App::Create, the makers also kept in the globals.
  const uint32_t pool_maker = fw.pool_maker_bits();
  store(88, loop);
  store(92, framework + 36);
  schema::FrameworkGlobals::set_pool_maker(pool_maker);
  schema::FrameworkGlobals::set_morph_job_maker(fw.morph_job_maker_bits());
  made = calls.call({0x82094AB8, frame + 88, {}, {}, {}, 0x82970000, 0x82090C58});
  // Tick handler 7: Framework::OnTick on the framework, a member delegate
  // (vtable 0x8200833C, its offset 0) at +256, the key at +80.
  constexpr uint32_t kOnTick = 0x820902C8;
  store(84, 0);
  store(260, framework);
  store(80, kOnTick);
  store(256, 0x8200833C);
  const uint64_t function = guest::LoadU64(frame + 80);
  fw.set_app_bits(made);
  const uint32_t vtable = guest::VtableWord(loop);
  guest::StoreU64(frame + 264, function);
  const uint32_t add = guest::LoadU32(schema::RunLoopVtable(vtable).add_tick_handler_address());
  store(80, 7);
  calls.call({add, loop, frame + 80, frame + 256, kOnTick, 7, 0x82090CAC});
  return 1;
}

std::optional<uint32_t> FrameworkCreate(uint32_t holder) {
  if (!CanAllocate()) {
    return std::nullopt;
  }
  // Host memory (E5 step 4).
  const auto block = std::optional<uint32_t>(schema::Framework::New().address);
  if (!block) {
    return std::nullopt;
  }
  ITC_NATIVE_RUNNING("sub_820909B8 Framework::Create");
  uint32_t framework = 0;
  if (*block != 0) {
    FrameworkConstruct(*block);
    framework = *block;
  }
  schema::FrameworkHolder(holder).set_framework(framework);
  return holder;
}

uint32_t PoolMakerConstruct(uint32_t maker, uint32_t vtable, uint32_t interface,
                            const std::function<uint32_t(uint32_t)>& pool) {
  if (vtable == 0x82002848) {
    ITC_NATIVE_RUNNING("sub_820AC8F8 PoolMaker::PoolMaker");
  } else {
    ITC_NATIVE_RUNNING("sub_820AC848 PoolMaker2::PoolMaker2");
  }
  // The first maker's layout (PoolMaker, morph-jobs.md) is the same.
  const schema::MorphJobMaker made(maker);
  made.set_vtable(vtable);
  made.set_worker_pool(pool(interface));
  return maker;
}

uint32_t FrameStartConstruct(uint32_t frame_start, uint32_t block, uint32_t frame,
                             const std::function<void(uint32_t loop, uint32_t offset,
                                                      uint32_t key, uint32_t delegate)>& add) {
  ITC_NATIVE_RUNNING("sub_82092710 FrameStart::FrameStart");
  constexpr uint32_t kDelegateVtable = 0x82002850;
  const uint32_t key = frame + 80;
  const uint32_t tick = frame + 88;
  const uint32_t listener = frame + 104;
  // The delegates are in the frame (Delegate's layout, RunLoopDelegate).
  const schema::RunLoopDelegate tick_delegate(tick), listener_delegate(listener);
  const schema::FrameStart made(frame_start);
  const schema::FrameStartBlock set_up(block);
  tick_delegate.set_object(frame_start);
  made.set_vtable(schema::FrameStart::kVtable);
  tick_delegate.set_vtable(kDelegateVtable);
  guest::StoreU32(key, 4);
  tick_delegate.set_function(0x82096330);
  made.set_framework_interface(set_up.framework_interface());
  add(set_up.run_loop().address, 8, key, tick);
  // The tick handler's delegate destroyed (its base vtable), the listener's
  // built.
  listener_delegate.set_object(frame_start);
  tick_delegate.set_vtable(0x82000ABC);
  listener_delegate.set_vtable(kDelegateVtable);
  listener_delegate.set_function(0x82096340);
  guest::StoreU32(key, 2);
  add(set_up.run_loop().address, 4, key, listener);
  return frame_start;
}

uint32_t DebugTextConstruct(uint32_t text, uint32_t block, uint32_t stack_word,
                            const std::function<void(uint32_t interface, uint32_t job)>& post) {
  ITC_NATIVE_RUNNING("sub_82090EA8 DebugText::DebugText");
  const schema::DebugText made(text);
  const schema::DebugTextBlock set_up(block);
  made.set_vtable(schema::DebugText::kVtable);
  made.set_framework_interface(set_up.framework_interface());
  made.set_job_vtable(0x820066DC);
  made.set_job_vtable_4(0x82002908);
  made.set_job_unknown_8(0);
  made.set_job_state(0);
  made.set_job_unknown_16(0);
  made.set_job_unknown_17(1);
  made.set_job_unknown_18(0);
  made.set_job_unknown_20(stack_word);
  made.set_job_delegate_vtable(0x82002850);
  made.set_job_delegate_object(text);
  made.set_job_delegate_function(0x82090CC0);  // the debug font's load
  made.set_font_data(0);
  schema::FrameworkGlobals::set_debug_text(text);
  post(set_up.worker_pool().address, made.job_vtable_address());
  return text;
}

std::optional<uint32_t> DebugTextCreate(
    uint32_t block, uint32_t stack_word,
    const std::function<void(uint32_t interface, uint32_t job)>& post) {
  if (!CanAllocate()) {
    return std::nullopt;
  }
  // Host memory (E5 step 5).
  const auto text = std::optional<uint32_t>(schema::DebugText::New().address);
  if (!text) {
    return std::nullopt;
  }
  ITC_NATIVE_RUNNING("sub_82091160 DebugText::Create");
  if (*text == 0) {
    return 0u;
  }
  return DebugTextConstruct(*text, block, stack_word, post);
}

}  // namespace framework
