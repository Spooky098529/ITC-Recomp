// Interpolated game state for drawing.
//
// Each main-loop pass delivers the game's Draw message (see
// frame_pacing/game_messages.h). Game logic ticks at 30 Hz, so drawing shows
// a blend of the last two ticks: the cameras are blended around the Draw
// message, and each object's world matrix as the per-object recorder is
// handed it. Originals are put back afterwards, so game logic never sees the
// blends. See blend_state.cpp.

#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <vector>

#include "base/function_ref.h"

#include "sprites/billboards.h"

namespace vector_library {
struct Mat4;
}  // namespace vector_library

namespace interpolation {

// A matrix operand handed to the notes (the host-order plan's wave D): its
// identity and its data, apart.
// - `id`: the 32-bit number interpolation keys and pairs the operand by,
//   exactly the number it was before (its 360 address: a heap or image
//   address, a handle, or a guest stack frame address). Only a key: nothing
//   is read or stored there.
// - `data`: its 16 floats in host order (row-major, 16-byte rows, as
//   vector_library::Mat4), as they are after the multiply or copy (an
//   operand that is also the output holds the output). Read during the call
//   only.
// - `guest_order` (NotedMatrix::Guest): `data` is the matrix's 64 bytes in
//   the 360's byte order instead (a plain range or a blob's, where the
//   bytes at `id` are), byte-swapped only when interpolation reads it.
struct NotedMatrix {
  uint32_t id;
  const float* data;
  bool guest_order = false;
  NotedMatrix(uint32_t id, const float* data) : id(id), data(data) {}
  NotedMatrix(uint32_t id, const vector_library::Mat4& m)
      : id(id), data(reinterpret_cast<const float*>(&m)) {}
  static NotedMatrix Guest(uint32_t id, const uint8_t* bytes) {
    NotedMatrix m(id, reinterpret_cast<const float*>(bytes));
    m.guest_order = true;
    return m;
  }
};

// Main thread, before a logic pass (one that runs game logic) starts.
void BlendState_OnLogicPassStart();

// After a matrix multiply out = a * b (Matrix::Multiply, sub_8209BD50) done
// by native code calling matrix_math::Multiply directly: notes it as the
// multiply's wrapper does, `caller` the guest return address of the call it
// replaces (any thread: only the main thread's are noted).
void BlendState_OnMultiply(uint32_t out, uint32_t a, uint32_t b,
                           uint32_t caller);
// The same with the operands' data from the caller (NotedMatrix): for a
// product whose matrices are host-order values (a host struct's fields, host
// locals), noted under the identities they had. Notes exactly what the
// address version notes when the bytes at the identities, read in the 360's
// order, would be these matrices.
void BlendState_OnMultiply(NotedMatrix out, NotedMatrix a, NotedMatrix b, uint32_t caller);

// After a matrix copy dst = src (Matrix::Copy, sub_820A0AC0) done by native
// code calling matrix_math::Copy directly: notes it as the copy's wrapper
// does, `caller` the guest return address of the call it replaces (any
// thread: only the main thread's are noted). Not for the motion blur's copy
// (caller 0x8213653C), which the wrapper notes under another source.
void BlendState_OnCopy(uint32_t dst, uint32_t src, uint32_t caller);
// The same with the data from the caller (NotedMatrix, after the copy).
void BlendState_OnCopy(NotedMatrix dst, NotedMatrix src, uint32_t caller);

// Billboards::BuildVertices (sub_8209C6E0) for a native caller
// (Billboards::Record): sprites::BuildBillboardVertices between the frame's
// camera blend and its undoing, as the vertex builder's adapter runs it.
// Returns the vertices counted. Flush-to-zero off at entry.
uint32_t BlendState_BuildBillboardVertices(uint32_t set, uint32_t material,
                                           const sprites::SlotAllocator& slots);

// The motion blur's copy of its previous view-projection (Matrix::Copy at
// return 0x8213653C in MotionBlur::Record, `view` the motion blur) done by
// native code: logged and noted as the copy's wrapper does it for that
// caller, the copy made natively (matrix_math::Copy).
void BlendState_MotionBlurCopy(uint32_t view, uint32_t dst, uint32_t src);
// The same for host-order matrices: `dst` = `src` copied here
// (matrix_math::Copy's host overload), noted under `dst_id` and `src_id`.
// When the copy is noted under the logic pass's source instead
// (--motion_blur_by_tick), that source is read by its identity (a handle or
// 360-order memory: interpolation's LoadMatrix takes either).
void BlendState_MotionBlurCopy(uint32_t view, vector_library::Mat4& dst, uint32_t dst_id,
                               const vector_library::Mat4& src, uint32_t src_id);

// Main thread: the message handler being run (its target), 0 after it.
// Diagnostics (--log_overlay_uploads): after the race overlays recorded on a
// logic pass, logs every slot they allocated, every 3 s.
void BlendState_LogOverlayAllocations();

void BlendState_SetHandler(uint32_t handler);

// Main thread, around the delivery of a Draw message.
void BlendState_BeforeDraw(bool render_only_pass);
void BlendState_AfterDraw();

// Main thread, around a draw posed by our own code (the cockpit dials,
// hooks/cockpit_dials.cpp): drawn with the tick's pose, so it pairs and is
// culled as the game's own, with `world` (16 floats) its world matrix for the
// frame being drawn. The products it records are replayed with that world
// matrix and the frame's camera. nullptr after the draw.
void BlendState_SetLivePose(const float* world);
// Diagnostics (--log_in_car_blend), main thread: the draw whose products are
// noted now (the draw function's address; 0 after), reported apart once a
// tick. Returns the tag before, to put back.
uint32_t BlendState_SetDiagnosticTag(uint32_t tag);
struct DiagnosticTagScope {
  explicit DiagnosticTagScope(uint32_t tag) : before(BlendState_SetDiagnosticTag(tag)) {}
  ~DiagnosticTagScope() { BlendState_SetDiagnosticTag(before); }
  DiagnosticTagScope(const DiagnosticTagScope&) = delete;
  DiagnosticTagScope& operator=(const DiagnosticTagScope&) = delete;
  uint32_t before;
};
// With --tick_replay=on, beside the live pose: how it was made (16 floats
// each: the part on the car, and the car's world at the last two ticks), so a
// kept frame poses it on the car blended to its own amount. nullptr after.
void BlendState_SetLiveCar(const float* on_car, const float* car_before, const float* car_now);
// Main thread, during Draw: how far between its two ticks the frame being
// drawn is (what its products are blended by; 1 without interpolation).
float BlendState_Amount();

// Main thread, around the per-object recorder (sub_825953D0): r4 is the
// camera's view-projection matrix and r5 the object's world matrix.
void BlendState_BeforeRecordObject(uint32_t view_projection, uint32_t world);
void BlendState_AfterRecordObject();
// Main thread: while the per-object recorder records natively for a native
// caller, the caller's return address and r24-r31 at the call it replaces
// (what its wrapper keeps for pairing products); cleared with all zeros.
void BlendState_SetRecordContext(const std::array<uint32_t, 9>& context);

// Render thread diagnostics (--log_replayed_constants): a frame starting
// (after a logic tick, or not), and each shader constant upload replayed.
void BlendState_OnReplayFrameStart();
void BlendState_OnReplayTick();

// Render thread, around a shader constant upload (command 7) being replayed:
// gives constants recorded with a tick's camera the frame's blended camera.
// `upload` runs once, before it returns.
void BlendState_ReplayConstants(uint32_t payload, uint32_t packed,
                                base::FunctionRef<void()> upload);

// The tick replay (docs/tick-replay.md, "How interpolation feeds the kept
// draws"), render thread. What an in-between frame writes into a register a
// kept frame's upload filled with a blend: the components in `mask`.
enum KeptSourceKind : uint8_t {
  kKeptProduct,         // c0-c3 of a camera product
  kKeptWorld,           // the per-object upload's world matrix (c4-c7)
  kKeptEye,             // its camera position (c8.xyz)
  kKeptPixel,           // a blended pixel register
  kKeptPixelLightSlot,  // one of a lighting upload's light slots
};
struct KeptSourceValue {
  float v[4];
  uint8_t mask;
  KeptSourceKind kind;
};
class KeptSources;
// A kept frame starts (true) or none is kept (false): its uploads' blends
// are noted as sources, and the registers they fill marked
// (render::SetConstantSource).
void BlendState_KeepSources(bool keep);
// At the kept frame's end: its sources (null if none were kept).
std::shared_ptr<const KeptSources> BlendState_TakeKeptSources();
uint32_t BlendState_KeptSourceCount(const KeptSources& sources);
// Each source's value at `amount` (out[source - 1]).
void BlendState_EvaluateKeptSources(const KeptSources& sources, float amount,
                                    std::vector<KeptSourceValue>& out);
// --tick_replay=on, main thread, while a world sprite records on a logic
// pass: one of its corners as recorded (`at`, blended by the pass's amount)
// and at its last two ticks, so the kept frame's in-between frames can put
// it at their own amount (the inline vertices that carry it are found by
// its value).
void BlendState_NoteSpriteCorner(const float at[3], const float before[3], const float now[3]);
struct KeptSpriteCorner {
  uint32_t at[3];  // the recorded value's bits
  float before[3], now[3];
};
// The kept frame's sprite corners. Render thread.
std::span<const KeptSpriteCorner> BlendState_KeptSpriteCorners(const KeptSources& sources);
// The frame being replayed: its amount and tick.
float BlendState_ReplayAmount();
// Render thread, before a list's frame is drawn: its tick's time on the
// game's grid, and the amount it's drawn at (the frame pacer's, by when it
// reaches the screen, in place of the one recorded with it).
std::chrono::steady_clock::time_point BlendState_NextReplayTickTime();
void BlendState_SetNextReplayAmount(float amount);
uint64_t BlendState_ReplayTick();

// Diagnostics (--log_frame_times): render thread time spent replaying
// constant uploads since the last call, in ours (blending) and in the
// uploads themselves, in nanoseconds.
void BlendState_TakeReplayTimes(int64_t& blend_ns, int64_t& upload_ns);

}  // namespace interpolation
