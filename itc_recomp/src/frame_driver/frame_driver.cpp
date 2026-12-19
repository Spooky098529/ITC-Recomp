// The frame driver and the app's scene (frame_driver.h,
// docs/functions/frame-driver.md): step for step as the recompiled functions,
// the handler map and request vector as the framework's plain C++
// (src/framework/run_loop.h), the guest calls through the adapters.

#include "frame_driver/frame_driver.h"

#include "guest.h"

#include "base/log.h"
#include "framework/run_loop.h"
#include "graphics/video_output.h"
#include "schema/frame_driver.h"
#include "schema/framework.h"
#include "schema/video_output.h"

namespace frame_driver {

namespace {

uint32_t Load(uint32_t address) { return guest::LoadU32(address); }
void Store(uint32_t address, uint32_t value) {
  guest::StoreU32(address, value);
}
uint64_t Load64(uint32_t address) {
  return (uint64_t(Load(address)) << 32) | Load(address + 4);
}
void Store64(uint32_t address, uint64_t value) {
  Store(address, uint32_t(value >> 32));
  Store(address + 4, uint32_t(value));
}

using G = schema::FrameDriverGlobals;
using Driver = schema::FrameDriver;
using Scene = schema::AppScene;

// The frame driver whose interface (+20) is at `interface`.
Driver DriverOfInterface(uint32_t interface) {
  return Driver(interface - Driver(0).interface_address());
}

}  // namespace

uint32_t GetVideoOutput(uint32_t object) {
  ITC_NATIVE_RUNNING("sub_824960E0 FrameDriver::GetVideoOutput");
  return object + 44;
}

std::optional<bool> AddListener(uint32_t interface, uint32_t key,
                                uint32_t delegate, uint32_t request,
                                const app_states::AppCalls& calls) {
  ITC_NATIVE_RUNNING("sub_820922B8 FrameDriver::AddListener");
  const schema::Request r(request);
  r.set_type(0);
  r.set_key(schema::FrameDriverListenerKey(key).key());
  r.set_delegate(calls.clone(delegate, 0x820922F0));
  return framework::RequestsPushBack(DriverOfInterface(interface).requests_address(),
                                     request);
}

std::optional<bool> ApplyRequest(uint32_t driver, uint32_t type, uint32_t key,
                                 uint32_t delegate) {
  if (type == 1) {
    return std::nullopt;  // a listener's removal: never seen in play
  }
  if (type == 0 &&
      !framework::MapInsertUniqueOf(Driver(driver).listeners_address(), key,
                                    delegate)) {
    return std::nullopt;
  }
  ITC_NATIVE_RUNNING("sub_82091FF0 FrameDriver::ApplyRequest");
  return type == 0;
}

uint32_t CallListener(uint32_t driver, uint64_t entry, uint32_t frame,
                      const app_states::AppCalls& calls) {
  ITC_NATIVE_RUNNING("sub_82091A98 FrameDriver::CallListener");
  Store64(frame + 96 + 24, entry);
  const Driver d(driver);
  const uint32_t interface = driver != 0 ? d.interface_address() : 0;
  const uint32_t device = d.device();
  const uint32_t delegate = Load(frame + 96 + 28);
  const uint32_t target = schema::RunLoopDelegate(delegate).vtable().invoke();
  return calls.call(target, delegate, interface, uint64_t(device), 0x82091AD4);
}

void DrawFrame(uint32_t driver, uint32_t frame,
               const app_states::AppCalls& calls) {
  ITC_NATIVE_RUNNING("sub_82091E58 FrameDriver::DrawFrame");
  namespace vo = graphics::video_output;
  const Driver d(driver);
  const uint32_t video_output = d.video_output_address();
  const uint32_t device = vo::LockDevice(video_output);
  const uint32_t map = d.listeners_address();
  Store(frame + 104, driver);
  Store(frame + 84, 0);
  Store(frame + 80, kCallListener);
  const uint64_t function = Load64(frame + 80);
  d.set_device(device);
  const uint32_t head = schema::FrameDriverListenerMap(map).head().address;
  Store(frame + 80, map);
  Store64(frame + 96, function);
  const uint64_t functor = Load64(frame + 96);
  const uint64_t adjust = Load64(frame + 104);  // its low word as the stack holds it
  Store(frame + 96, map);
  const uint32_t left = schema::FrameDriverMapNode(head).left().address;
  Store(frame + 84, head);
  const uint64_t last = Load64(frame + 80);
  Store(frame + 100, left);
  const uint64_t first = Load64(frame + 96);
  calls.set_register(29, d.device_address());
  calls.set_register(30, video_output);
  calls.set_register(31, driver);
  calls.in_frame(112, 0x82091EE4, [&](uint32_t inner) {
    app_states::HandlerMapForEach(frame + 96, first, last, functor, adjust, inner, calls);
  });
  vo::UnlockDevice(video_output, d.device_address());
}

void FlipPrimitiveWord() {
  ITC_NATIVE_RUNNING("sub_82591838 the primitive word's flip");
  G::set_primitive_flip(G::primitive_flip() == 1 ? 0 : 1);
}

void SceneUpdate(uint32_t scene, const app_states::AppCalls& calls) {
  ITC_NATIVE_RUNNING("sub_820988C8 Scene::Update");
  const Scene s(scene);
  FlipPrimitiveWord();
  const uint32_t queue = s.render_queue_address();
  calls.set_register(30, scene + 8);  // (the original's r30: the old list's address)
  calls.set_register(31, queue);
  calls.call(s.render_queue_vtable().flip(), queue, std::nullopt, std::nullopt, 0x82098910);
  calls.call(s.render_queue_vtable().clear_recording(), queue, std::nullopt, std::nullopt,
             0x82098924);
}

uint32_t SceneDraw(uint32_t scene, uint32_t interface, uint32_t device,
                   const app_states::AppCalls& calls) {
  ITC_NATIVE_RUNNING("sub_82098940 Scene::Draw");
  calls.set_register(29, device);
  calls.set_register(30, scene);
  const uint32_t target =
      schema::FrameDriverInterface(interface).vtable().get_video_output();
  const uint32_t video_output =
      target == kGetVideoOutput
          ? GetVideoOutput(interface)
          : calls.call(target, interface, std::nullopt, std::nullopt, 0x82098968);
  calls.set_register(31, video_output);
  const Scene s(scene);
  const uint32_t queue = s.render_queue_address();
  calls.call(s.render_queue_vtable().replay(), queue, uint64_t(device),
             uint64_t(video_output), 0x82098994);
  return video_output;
}

}  // namespace frame_driver
