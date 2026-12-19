// The minimap's map (docs/archived_docs/shader-rework.md, step 5: the kind "fog"): the
// color faded to the fog color (the material block's kPixelC76, pixel c76:
// rgb the color, w the least of the fade) as it nears the range's far end.
//
// Written by hand over draws/course.h's contract; not a port of the game's
// shader.
#version 450

const int kPassColorScale = COURSE_PASS_COLOR_SCALE;  // x: the target's factor on the color
const int kPassSlots = COURSE_PASS_SLOTS;
layout(set = 1, binding = 0, std140) uniform CoursePass { vec4 pass_slots[kPassSlots]; };
const int kMaterialFogColor = COURSE_MATERIAL_PIXEL_C76;
const int kMaterialSlots = COURSE_MATERIAL_SLOTS;
layout(set = 1, binding = 3, std140) uniform CourseMaterial {
  vec4 material_slots[kMaterialSlots];
};

layout(location = 0) in vec4 in_color;
layout(location = 1) in float in_fade;

layout(location = 0) out vec4 out_color;

void main() {
  vec4 fog = material_slots[kMaterialFogColor];
  float fade = min(max(in_fade, fog.w), 1.0);
  vec3 color = (in_color.rgb - fog.rgb) * fade + fog.rgb;
  out_color = vec4(color, clamp(in_color.a, 0.0, 1.0)) * pass_slots[kPassColorScale].x;
}
