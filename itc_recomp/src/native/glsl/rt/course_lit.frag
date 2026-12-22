#version 460
#extension GL_GOOGLE_include_directive : require
// The course lit by the street lamps (docs/ray-tracing.md), each with rays for its
// shadow, in place of the light in its vertices' color (of which `baked` is
// kept). One for every kind of course material but the minimap's: the surface is
// glsl/scene/course_*.frag's. The headlights, the neon and the other cars' lights
// are added after it (lamp_shadows.frag). Only the vulkan-rt backend's. Compiled by hand
// into native/generated_rt_course_lit.h, again after a change to scene.glsl, once
// for each set of textures (set 3: the views, then a sampler each):
//   VIEWS  how many; the first texture at 0, the second at 1 with TWO
//   BUMP   the normal map's place
//   ENV    the environment cube's place
//   OPAQUE no alpha test: hidden pixels are rejected before their rays

#include "scene.glsl"

#ifdef OPAQUE
layout(early_fragment_tests) in;
#endif

layout(push_constant) uniform CourseConstants {
  uint variant;      // draws/course.h's
  uint cars_first;   // the cars' places in `lights`, two slots each
  uint cars;
  float baked;       // how much of the vertex color's light is kept
};

layout(set = 1, binding = 0, std140) uniform CoursePass { vec4 pass_slots[12]; };
layout(set = 1, binding = 3, std140) uniform CourseMaterial { vec4 material_slots[10]; };

layout(set = 3, binding = 0) uniform texture2DArray tx0;
layout(set = 3, binding = VIEWS) uniform sampler tx0_sampler;
#ifdef TWO
layout(set = 3, binding = 1) uniform texture2DArray tx1;
layout(set = 3, binding = VIEWS + 1) uniform sampler tx1_sampler;
#endif
#ifdef BUMP
layout(set = 3, binding = BUMP) uniform texture2DArray btx0;
layout(set = 3, binding = VIEWS + BUMP) uniform sampler btx0_sampler;
#endif
#ifdef ENV
layout(set = 3, binding = ENV) uniform textureCube environment;
layout(set = 3, binding = VIEWS + ENV) uniform sampler environment_sampler;
#endif

layout(location = 0) in vec3 v_world;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec4 v_tangent;
layout(location = 3) in vec4 v_uv;
layout(location = 4) in vec4 v_color;
layout(location = 5) flat in uvec2 v_layers;
layout(location = 0) out vec4 out_color;

const float kNearCar = 14.0;  // soft shadows this near one

void main() {
  vec3 to_eye = normalize(pass_slots[8].xyz - v_world);
  vec3 face = normalize(cross(dFdx(v_world), dFdy(v_world)));
  if (dot(face, to_eye) < 0.0) face = -face;

  Surface s;
  float scale = (variant & kVertexAlpha) != 0u ? v_color.a : 1.0;
  vec4 base = texture(sampler2DArray(tx0, tx0_sampler), vec3(v_uv.xy, float(v_layers.x)));
  s.color = base.rgb * material_slots[5].x;
#ifdef TWO
  vec4 detail = texture(sampler2DArray(tx1, tx1_sampler), vec3(v_uv.zw, float(v_layers.y)));
  s.detail = vec4(detail.rgb * material_slots[5].y, detail.a * scale);
  s.alpha = clamp(base.a + detail.a, 0.0, 1.0);
#else
  s.detail = vec4(0.0);
  s.alpha = clamp(base.a * scale, 0.0, 1.0);
#endif

  // (Some materials' vertices have no normal: the triangle's own.)
  vec3 normal = dot(v_normal, v_normal) > 0.01 ? normalize(v_normal) : face;
#ifdef BUMP
#ifdef TWO
  vec4 bump = texture(sampler2DArray(btx0, btx0_sampler), vec3(v_uv.xy, 0.0));
#else
  vec4 bump = texture(sampler2DArray(btx0, btx0_sampler), vec3(v_uv.xy, float(v_layers.y)));
#endif
  vec3 b = bump.xyz * 2.0 - 1.0;
  vec3 mapped = b.x * v_tangent.xyz + b.y * cross(v_tangent.xyz, v_normal) * v_tangent.w + b.z * v_normal;
  if (dot(mapped, mapped) > 0.01) normal = normalize(mapped) * bump.a;
#endif
  if (dot(normal, face) < 0.0) normal = -normal;

#ifndef OPAQUE
  uint function = uint(material_slots[7].x) & 7u;
  float reference = material_slots[7].y;
  if (!(function == 7u || (s.alpha < reference && (function & 1u) != 0u) ||
        (s.alpha == reference && (function & 2u) != 0u) ||
        (s.alpha > reference && (function & 4u) != 0u))) discard;
#endif

  vec3 shade = vec3(1.0);  // (a material that reads no vertex color takes no light)
  if ((variant & kColor) != 0u) {
    bool near = false;
    for (uint i = 0u; i < cars; i++) {
      near = near || distance(lights[cars_first + 2u * i].xyz, v_world) < kNearCar;
    }
    shade = v_color.rgb * baked;
    if (!gl_HelperInvocation) shade += lamps_on(v_world + face * 0.02, normal, near ? 4 : 1);
  }
  vec3 color = course_color(variant, s, shade);
#ifdef ENV
  vec3 reflection = 2.0 * dot(to_eye, normal) * normal - to_eye;
  color += texture(samplerCube(environment, environment_sampler), reflection).rgb *
           material_slots[2].y * (1.0 - s.detail.a);
#endif
  out_color = vec4(max(color, vec3(0.0)), s.alpha) * pass_slots[11].x;
}
