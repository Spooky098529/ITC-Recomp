// The frame driver at framework + 76 and the app's scene at framework + 80 as
// plain C++ (B7 in docs/archived_docs/rexglue-removal.md; the functions are in
// docs/functions/frame-driver.md, the fields in docs/known-data.md, "driver"
// and "app scene"). Both are guest objects the recompiled code shares
// (FrameDriver::Init, WaitForFrame and StartFrame stay recompiled, blocked by
// the core's Event:: functions, the user's call 2026-10-24), so these work
// on guest memory with the originals' loads and stores. Their virtual calls
// and functors stay guest calls, made through app_states::AppCalls by the
// adapters (src/hooks/frame_driver.cpp), from frames like the
// originals'.

#pragma once

#include <cstdint>
#include <functional>
#include <optional>

#include "app_states/app.h"

namespace frame_driver {

// The frame driver (400 bytes; `FrameDriver::Create` keeps driver + 20) and
// the app's scene: their fields are schema::FrameDriver's and
// schema::AppScene's (itc_recomp/schema/frame-driver.toml).
// The functor FrameDriver::DrawFrame hands HandlerMap::ForEach.
constexpr uint32_t kCallListener = 0x82091A98;

// sub_824960E0 FrameDriver::GetVideoOutput (the interface's slot 3; folded:
// any `this + 44` getter): `object` + 44.
uint32_t GetVideoOutput(uint32_t object);

// sub_820922B8 FrameDriver::AddListener (the interface's slot 1): the request
// {0, the key at `key`, the delegate's copy (its slot 2, `calls.clone` with
// the return address 0x820922F0)} built at `request` (the original's r1 +
// 80) and pushed on the request vector (interface + 20). Whether PushBack
// took Insert, or nullopt when it hands back (the request is then built:
// the caller runs the original PushBack on it).
std::optional<bool> AddListener(uint32_t interface, uint32_t key,
                                uint32_t delegate, uint32_t request,
                                const app_states::AppCalls& calls);

// sub_82091FF0 FrameDriver::ApplyRequest (FrameDriver::WaitForFrame's functor):
// type 0 inserts the delegate under the key in the listener map
// (HandlerMap::Insert); types above 1 do nothing. Whether it inserted, or
// nullopt for type 1 (a listener's removal, never seen in play: the
// original runs, as RunLoop::ApplyRequest's and App::ApplyRequest's
// removals) or an insert handed back.
std::optional<bool> ApplyRequest(uint32_t driver, uint32_t type, uint32_t key,
                                 uint32_t delegate);

// sub_82091A98 FrameDriver::CallListener (DrawFrame's functor): `entry` (the
// map node's key in the high word, its delegate in the low) stored at the
// caller's r1 + 24 (`frame` + 120, `frame` the original's 96-byte frame),
// then the delegate's slot 1 with r4 = driver + 20 (0 for no driver)
// and r5 = the device (+384), returning to 0x82091AD4. Its r3.
uint32_t CallListener(uint32_t driver, uint64_t entry, uint32_t frame,
                      const app_states::AppCalls& calls);

// sub_82091E58 FrameDriver::DrawFrame (the render thread's frame): the device
// locked (VideoOutput::LockDevice on +64) and kept at +384,
// HandlerMap::ForEach over the listener map with FrameDriver::CallListener
// (the iterators and the functor stored in `frame`, the original's 144-byte
// frame, as it stores them; r29 to r31 as it sets them), then the device
// unlocked with the word at +384.
void DrawFrame(uint32_t driver, uint32_t frame,
               const app_states::AppCalls& calls);

constexpr uint32_t kGetVideoOutput = 0x824960E0;

// sub_82591838: [0x82970BC4] = 0 when it was 1, else 1.
void FlipPrimitiveWord();

// sub_820988C8 Scene::Update (tick handler 18): sub_82591838 (the 360
// command list at +8, which the original flipped and began here, is gone), then the render queue's (+64) slots 6 (RenderQueue::Flip,
// returning to 0x82098910) and 2 (ClearRecording, 0x82098924) as guest
// calls, r30 and r31 as the original sets them.
void SceneUpdate(uint32_t scene, const app_states::AppCalls& calls);

// sub_82098940 Scene::Draw (the frame driver's listener 1): the video output
// from `interface`'s slot 3 (FrameDriver::GetVideoOutput's plain C++ where the
// slot is it, else a guest call returning to 0x82098968), the empty
// sub_82106540 and VideoOutput::BeginFrame (the device's shader register
// split and a vblank count nothing reads) left out, then the render queue's slot 5
// (RenderQueue::Replay with the device and the video output, a guest call
// returning to 0x82098994: its per-frame replay wrap kept). r29 to r31 as
// the original sets them. Returns the video output (the original's r3, as
// the empty call leaves it).
uint32_t SceneDraw(uint32_t scene, uint32_t interface, uint32_t device,
                   const app_states::AppCalls& calls);

}  // namespace frame_driver
