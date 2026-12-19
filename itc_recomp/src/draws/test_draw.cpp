// See test_draw.h.

#include "draws/test_draw.h"

#include <cmath>
#include <cstring>

#include "base/flags.h"
#include "draws/draws.h"

ITC_FLAG_BOOL(scene_test_draw, false, "ITC",
              "A debugging aid (docs/archived_docs/shader-rework.md): a quad drawn into the main view "
              "through our own draws' path, moving once a frame");

namespace draws {

namespace {
bool g_made = false;
uint32_t g_mesh = 0, g_material = 0, g_frame_block = 0;
uint32_t g_list = UINT32_MAX;  // this packet's
uint64_t g_frames = 0;
}  // namespace

uint32_t TestDrawList() {
  if (!ITC_FLAG(scene_test_draw)) {
    return UINT32_MAX;
  }
  if (g_list != UINT32_MAX) {
    return g_list;
  }
  if (!g_made) {
    g_made = true;
    // A quad in clip space, a fifth of the screen wide, near the top left.
    const float vertices[4][4] = {
        {-0.9f, -0.9f, 0, 1}, {-0.5f, -0.9f, 0, 1}, {-0.5f, -0.5f, 0, 1}, {-0.9f, -0.5f, 0, 1}};
    const uint32_t indices[6] = {0, 1, 2, 0, 2, 3};
    uint8_t bytes[sizeof(vertices)];
    std::memcpy(bytes, vertices, sizeof(vertices));
    g_mesh = MakeMesh(bytes, 16, indices);
    g_material = NewBlock();
    const float color[4] = {1.0f, 0.2f, 0.8f, 1.0f};
    UpdateBlock(g_material, color, sizeof(color), false);  // set once
    g_frame_block = NewBlock();
  }
  // The frame block: the quad sliding left and right.
  const float offset[4] = {0.3f * float(std::sin(double(g_frames) * 0.05)), 0, 0, 0};
  UpdateBlock(g_frame_block, offset, sizeof(offset));
  g_list = OpenList(Target::kMainView);
  Draw d{};
  d.program = Program::kTest;
  d.state.cull = 0;
  d.mesh = g_mesh;
  d.index_count = 6;
  d.blocks[0] = g_frame_block;
  d.blocks[3] = g_material;
  Add(g_list, d);
  return g_list;
}

void TestDrawHandedOver() {
  g_list = UINT32_MAX;
  g_frames++;
}

}  // namespace draws
