// The race's screen objects natively (docs/functions/screen-objects.md):
// the ring points' texture coordinates kept in their map (uv_trees.h), the
// rings built at set-up, the strength set every tick, and the object's
// teardown. Plain C++ over guest memory (the objects are shared with
// recompiled code); the device lock's video output and Resource::Release,
// which still take the context, go through the callbacks the adapters
// (src/hooks/screen_objects.cpp) give. The object's constructor is plain
// C++ here; Init under it stays lifted. Its draw
// (ScreenObject::Record) is lift.py's translation (record.cpp).

#pragma once

#include "lifted/lifted.h"

#include <cstdint>
#include <functional>
#include <optional>

namespace screen_objects {

// The object's fields are the schema's (itc_recomp/schema/screen-objects.toml,
// ScreenObject).
constexpr uint32_t kRingPoints = 20 * 36 * 2;

// ScreenObject::ScreenObject (sub_82133000): +88 and +92 = 0, the UvMap at
// +76124 made (UvMap::UvMap's entry), then ScreenObject::Init (lifted) with
// the same arguments, but for the rectangle (`width`, `height`, `x`, `y`:
// RaceScene::SetUp's 1024 by 288 or 576), mapped from the 360's 1024x576
// view onto our 1280x720 one; `pass` the camera pass, `key` the
// sort key (599 or 601). r1 the caller's stack pointer (the original's
// 144-byte frame below it), r13 and f1 passed on. Returns r3 = the object and
// f1 as Init leaves it.
lifted::Result Construct(uint64_t r1, uint64_t r13, uint32_t object, uint32_t width,
                         uint32_t height, uint32_t x, uint32_t y, uint32_t pass, uint32_t key,
                         double f1);

// ScreenObject::AddRingPoint (sub_82132778): the point's keys (x and y
// rounded to 0.001: floor(v x 1000 + 0.5) x 0.001) and its (u, v) added to
// the object's map: a new column under x when x's isn't there, else (u, v)
// under y in x's column unless y is there. `stack` is the caller's r1: the
// original's temporaries (three columns, the value and the pair) go in its
// 272-byte frame below it. Returns r3 as the original leaves it (the first
// temporary column's freed head for a new column, else the frame's iterator
// out at +80 or +112); nullopt, with nothing done, where the original must
// run (no process heap, a map or column at its size limit).
std::optional<uint32_t> AddRingPoint(uint32_t object, double x, double y, double u, double v,
                  uint32_t stack);

// ScreenObject::BuildRings (sub_821329B8): 20 rings of 36 points at radii
// i x 0.035 and (i + 1) x 0.035 about the center, each point's vertex
// (width x u, height x v, white, u, v) appended at +76136 (the count at
// +127976) and added with AddRingPoint. `stack` is the caller's r1. Returns
// the last AddRingPoint's r3 (as the original leaves it); nullopt, with
// nothing done, unless the object's map is empty (as it is at set-up, the
// only call) and nodes can be allocated.
std::optional<uint32_t> BuildRings(uint32_t object, uint32_t stack);

// ScreenObject::SetSpeed (sub_8212FCC8): +27 = 1, +76 = the strength clamped
// to [0.0, 1.0] (the floats at 0x82000A34 and 0x82000A30). False, with
// nothing done, when the object is running (+24: the original calls
// sub_8212F778 first, never seen in play).
bool SetSpeed(uint32_t object, double strength);

// The guest calls ScreenObject::Release makes: the video output (the
// object at [0x8266D088]'s slot 7, then that one's slot 3; `which` 0 before
// the lock, 1 after the releases), and Resource::Release on a resource.
struct ReleaseCalls {
  std::function<uint32_t(int which)> video_output;
  std::function<void(uint32_t resource)> release;
};

// ScreenObject::Release (sub_8212F0B8): with the device locked
// (VideoOutput::LockDevice, its word at `frame` + 80, the original's local),
// Resource::Release on the vertex declaration +0 and the texture +4, both
// then 0; the lock given back. Returns the video output (r3 as left).
uint32_t Release(uint32_t object, uint32_t frame, const ReleaseCalls& calls);

// ScreenObject::~ScreenObject (sub_82132FC8): Release (its frame 128 bytes
// below `frame`, this one's), then UvMap::~UvMap on +76124. Returns r3 as the original leaves it (the
// map's head, freed).
uint32_t Destroy(uint32_t object, uint32_t frame, const ReleaseCalls& calls);

// ScreenObject::Record (sub_82130978): r3 the screen object. Returns at
// once while it isn't running (+24 clear); else the frame resolved into its
// texture and the fan or rings drawn over it into its own chunk of the
// scene's command list (screen-objects.md). lift.py's translation of
// generated/ (record.cpp): r1 the stack pointer, r4 to r10 and f1 the
// caller's (the calls through vtables pass them on); returns r3 and f1 as
// the original leaves them.
lifted::Result Record(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4,
                      uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9,
                      uint64_t r10, double f1);

// The lifted bodies with the fan and rings written in host order
// (vertex_arrays.cpp). ScreenObject::BuildFan (sub_8212F148): the fan of
// 720 triangles (screen-objects.md); r3 the object.
lifted::Result BuildFan(uint64_t r1, uint64_t r13, uint64_t r3, double f1);
// sub_8212F538, the fan's texture coordinates (probably: its offsets at
// +60100 scaled into each triangle's edge vertices).
lifted::Result UpdateFanCoordinates(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4,
                                    uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8,
                                    double f1);
// sub_82130618, the rings' texture coordinates (probably: each ring vertex's
// x and y through sub_82130490, its u and v written when that answers).
// Returns r3 and f1 as the original leaves them.
lifted::Result UpdateRingCoordinates(uint64_t r1, uint64_t r13, uint64_t r3);

}  // namespace screen_objects
