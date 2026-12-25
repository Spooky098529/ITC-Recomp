// The light glows' billboards (glsl/scene/sprites/billboard.vert, a copy) with the street lamps'
// small near the eye, where their beams are drawn (lamp_beams.*); as they were past the beams.
// Compiled by hand into native/generated_enhanced_lamp_beams.h.
#version 450

// --- blocks (draws/sprites/sprites.h; set 1, std140 arrays of vec4) ---
// Block 0: the transform.
const int kTransform = 0;  // 4 slots, the game's rows
layout(set = 1, binding = 0, std140) uniform SpritePass {
  vec4 pass_slots[4];
};
// Block 1: the camera's values.
const int kRight = 0;
const int kUp = 1;
const int kForward = 2;
const int kEye = 3;    // w: the size scale
const int kLook = 4;  // x, z: the look direction; y: the draw distance squared
layout(set = 1, binding = 1, std140) uniform SpriteBillboard {
  vec4 billboard_slots[5];
};

// --- the instance: a light (draws/sprites/sprites.h's instance locations) ---
layout(location = 0) in vec4 in_position;  // x, y, z
layout(location = 1) in vec4 in_color;     // r, g, b, a as 0-255
layout(location = 2) in vec2 in_size;      // width, height

// --- to the pixel stage (sprite.frag's) ---
layout(location = 0) out vec4 out_color;
layout(location = 1) out vec2 out_uv;

void main() {
  // The quad's corner: +right +up (u, v 1, 1), -right +up (0, 1), -right
  // -up (0, 0), +right -up (1, 0).
  int index = gl_VertexIndex;
  int corner = index < 3 ? index : (index == 3 ? 0 : index - 2);
  float right_sign = (corner == 0 || corner == 3) ? 1.0 : -1.0;
  float up_sign = corner < 2 ? 1.0 : -1.0;

#ifdef CAMERA_RELATIVE
  // (native/generated_camera_relative.h: the block's values are measured from there too.)
  vec3 position = in_position.xyz - vec3(billboard_slots[kRight].w, billboard_slots[kUp].w,
                                         billboard_slots[kForward].w);
#else
  vec3 position = in_position.xyz;
#endif
  vec3 eye = billboard_slots[kEye].xyz;
  vec3 offset = eye - position;
  // The look direction is flattened in y; so is the direction to the light.
  vec2 to_light = vec2(-offset.x, -offset.z);
  float length_squared = dot(to_light, to_light);
  vec2 to_light_unit = length_squared == 0.0 ? vec2(0.0) : to_light * inversesqrt(length_squared);
  float facing = dot(billboard_slots[kLook].xz, to_light_unit);
  bool sized = in_size.x > 0.0 || in_size.y > 0.0;
  bool beyond = billboard_slots[kLook].y < dot(offset, offset);
  if (!sized || beyond || facing < 0.0) {
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);  // outside the clip volume: dropped
    out_color = vec4(0.0);
    out_uv = vec2(0.0);
    return;
  }

  float size_scale = billboard_slots[kEye].w;
  // (LampBeams' kStreetLamp, kFade and kFarthest: what's no street lamp stays.)
  if (in_size.x > 5.0) {
    size_scale *= mix(0.4, 1.0, smoothstep(150.0, 220.0, length(offset)));
  }
  vec3 right = billboard_slots[kRight].xyz * (in_size.x * size_scale);
  vec3 up = billboard_slots[kUp].xyz * (in_size.y * size_scale);
  vec3 corner_position = (position + right_sign * right) + up_sign * up +
                         billboard_slots[kForward].xyz;

  // The game's matrices are rows applied to a row vector (v * M); built as
  // columns, mat4 * v gives the same.
  mat4 transform = mat4(pass_slots[kTransform], pass_slots[kTransform + 1],
                        pass_slots[kTransform + 2], pass_slots[kTransform + 3]);
  vec4 clip = transform * vec4(corner_position, 1.0);
  // Vulkan's y points down (the HLSL has no flip).
  gl_Position = vec4(clip.x, -clip.y, clip.z, clip.w);

  // The color as BuildVertices packed it: each channel truncated to an
  // integer, ((a << 8 | r) << 8 | g) << 8 | b, then read back as bytes.
  uint r = uint(int(in_color.r));
  uint g = uint(int(in_color.g));
  uint b = uint(int(in_color.b));
  uint a = uint(int(in_color.a));
  uint packed = (((((a << 8) | r) << 8) | g) << 8) | b;
  out_color = vec4(float((packed >> 16) & 255u), float((packed >> 8) & 255u),
                   float(packed & 255u), float(packed >> 24)) / 255.0;
  out_uv = vec2((corner == 0 || corner == 3) ? 1.0 : 0.0, corner < 2 ? 1.0 : 0.0);
}
