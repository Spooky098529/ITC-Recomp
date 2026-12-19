// --scene_test_draw (docs/archived_docs/shader-rework.md, step 2): a quad drawn through
// our own path (draws/draws.h) into the main view, moving once a tick, to
// check the packet, the marker, blocks kept on the GPU and our pipelines.

#pragma once

#include <cstdint>

namespace draws {

// Game thread, where a main view draw is recorded (the merged course's
// group draws): the test list's number for its marker, made with its draw
// the first time in a frame's packet; UINT32_MAX when the flag is off.
uint32_t TestDrawList();
// With the frame's packet handed over.
void TestDrawHandedOver();

}  // namespace draws
