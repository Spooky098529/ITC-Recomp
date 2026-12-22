#version 460
#extension GL_EXT_ray_query : require
// --rt_debug (docs/ray-tracing.md, step C): what each pixel's camera ray hits
// in the rays' scene, over the drawn frame, to see that the two line up.
// Only the vulkan-rt backend's. Compiled by hand into
// native/generated_rt_debug_frag.h (docs/shaders.md, "Fixing a shader"):
//   glslc -O --target-env=vulkan1.3 -mfmt=c debug.frag -o -

layout(set = 0, binding = 0) uniform accelerationStructureEXT scene;
layout(push_constant) uniform View {
  mat4 to_world;  // clip space to the world
  vec4 eye;
  vec4 area;      // the frame's x, y, width, height in the target
  ivec4 mode;     // x: 1 the whole frame, 2 its right half, 3 every other pixel
};
layout(location = 0) out vec4 out_color;

const int kMaxCandidates = 64;  // no ray goes through more

vec3 hue(uint n) {
  float h = fract(float(n) * 0.61803398875);
  return clamp(abs(fract(h + vec3(0.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0) - 1.0, 0.0, 1.0);
}

void main() {
  ivec2 pixel = ivec2(gl_FragCoord.xy);
  vec2 at = (gl_FragCoord.xy - area.xy) / area.zw * 2.0 - 1.0;
  bool shown = mode.x == 1 || (mode.x == 2 && at.x >= 0.0) ||
               (mode.x == 3 && ((pixel.x + pixel.y) & 1) == 0);
  // The game's clip space has y up.
  vec4 point = to_world * vec4(at.x, -at.y, 0.5, 1.0);
  vec3 direction = normalize(point.xyz / point.w - eye.xyz);

  rayQueryEXT query;
  rayQueryInitializeEXT(query, scene, gl_RayFlagsNoneEXT, 0xFF, eye.xyz, 0.01, direction, 20000.0);
  for (int i = 0; i < kMaxCandidates && rayQueryProceedEXT(query); i++) {
    if (rayQueryGetIntersectionTypeEXT(query, false) ==
        gl_RayQueryCandidateIntersectionTriangleEXT) {
      rayQueryConfirmIntersectionEXT(query);  // a cut-out: taken as solid here
    }
  }
  bool hit = rayQueryGetIntersectionTypeEXT(query, true) ==
             gl_RayQueryCommittedIntersectionTriangleEXT;
  float t = hit ? rayQueryGetIntersectionTEXT(query, true) : 20000.0;
  vec3 position = eye.xyz + direction * t;
  vec3 normal = cross(dFdx(position), dFdy(position));
  if (!shown) discard;
  if (!hit) {
    out_color = vec4(0.10, 0.0, 0.15, 1.0);
    return;
  }
  float facing = abs(dot(normal / max(length(normal), 1e-20), direction));
  // Cars (custom index 1 on) bright, a color a part; the course pale, a color
  // a material.
  uint car = rayQueryGetIntersectionInstanceCustomIndexEXT(query, true);
  uint geometry = rayQueryGetIntersectionGeometryIndexEXT(query, true);
  uint instance = rayQueryGetIntersectionInstanceIdEXT(query, true);
  vec3 color = car != 0u ? hue(car) : mix(vec3(0.6), hue(instance * 37u + geometry), 0.35);
  out_color = vec4(color * (0.35 + 0.65 * facing), 1.0);
}
