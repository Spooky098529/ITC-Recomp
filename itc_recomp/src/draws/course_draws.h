// The course's merged group draws through our renderer (docs/shader-rework.md,
// step 3): a group SceneryModel::RecordShape would draw with the 360 command
// list's marker and draw commands is drawn from our list instead, its mesh
// range (course_meshes), program (scene_programs), and blocks (course_frame's
// pass and lights, a material block a group) given here.
//
// Behind --scene_course_draws (off: the replay draws them as before). Game
// thread only.

#pragma once

#include <cstdint>
#include <optional>

namespace scenery_batches {
struct Shape;
struct Group;
}  // namespace scenery_batches

namespace draws::course_draws {

bool Enabled();

// What the recorder has for a group's draw (its first material's record).
struct GroupDraw {
  const scenery_batches::Shape* shape = nullptr;
  const scenery_batches::Group* group = nullptr;
  // The shader objects it sets (0: none set by the shape: not drawn here).
  uint32_t vertex_object = 0, pixel_object = 0;
  // Vertex c13 (MatColorVS), pixel c63-c67 (20 words), pixel c76 (when set),
  // all float bits in host order.
  uint32_t c13[4] = {};
  uint32_t pixel[20] = {};
  bool has_c76 = false;
  uint32_t c76[4] = {};
  // Render states 96 and 100 (AlphaTestEnable, AlphaRef 0-255).
  bool alpha_test = false;
  uint32_t alpha_ref = 0;
  // The textures it sets at stages 0-3 and 6 (game texture objects; stages 0
  // and 1 are the group's layer classes instead), and stages 0-3's sampler
  // states (AddressU, AddressV; MipFilter, Min/MagFilter shared).
  uint32_t textures[4] = {};
  uint32_t environment = 0;
  uint32_t address_u[4] = {}, address_v[4] = {};
  uint32_t mip_filter = 0, filter = 0;
};

// The list whose marker stands in for the group's marker and draw, or none
// (the replay draws it: no program known for its shaders yet, no pass set
// up, no mesh).
std::optional<uint32_t> Record(const GroupDraw& draw);

// A group's material block no longer used (its group reset or freed): kept
// for the next group made.
void ReleaseBlock(uint32_t block);

}  // namespace draws::course_draws
