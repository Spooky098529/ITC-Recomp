// The color filter (the game's pair 31; the attract replay's sepia or
// grayscale, the fades): the scene (tx0) clamped to 0-1; with kFlags.y
// (USE_HSV_SCALE) the hue moved by kHsvScale.x (in turns) and the
// saturation and value scaled by .y and .z; the brightness (kCalibrate.x,
// added); with kFlags.x (USE_GAMMA) a gamma per channel (kGamma.xyz, as
// exponents); the contrast (kCalibrate.y, around 0.5); each clamped to
// 0-1. Last, the color moved toward its luminance by kCalibrate.z.
//
// Written by hand over draws/post/post.h's contract; not a port of the
// game's shader.
#version 450

// --- blocks (draws/post/post.h; set 1, std140 arrays of vec4) ---
// Block 1: the draw's constants (post::slots).
const int kTexelSize = POST_SLOTS_TEXEL_SIZE;
const int kParam0 = POST_SLOTS_PARAM0;
const int kParam1 = POST_SLOTS_PARAM1;
layout(set = 1, binding = 1, std140) uniform PostDraw { vec4 slots[POST_SLOTS_SLOTS]; };
// Block 2: each texture's reader scale, a float a binding (the render
// thread's: 0 as stored; above 0 times it and clamped to 0-1; below 0
// times its negation; how our texture cache keeps a resolved image).
layout(set = 1, binding = 2, std140) uniform PostTextureScales { vec4 texture_scales[3]; };

// Every fetch the game's shaders make is offset by 1.5/1024 of a texel (the
// console's rounding).
const float kTexelRounding = 0.0014648438;

vec4 reader_scaled(vec4 texel, int binding) {
  float scale = texture_scales[binding >> 2][binding & 3];
  if (scale > 0.0) return clamp(texel * scale, 0.0, 1.0);
  if (scale < 0.0) return texel * -scale;
  return texel;
}

const int kGamma = POST_SLOTS_GAMMA;
const int kCalibrate = POST_SLOTS_CALIBRATE;
const int kHsvScale = POST_SLOTS_HSV_SCALE;
const int kFlags = POST_SLOTS_FLAGS;

layout(set = 3, binding = 0) uniform texture2DArray tx0;
layout(set = 3, binding = 1) uniform sampler tx0_sampler;

layout(location = 0) in vec4 in_uv;

layout(location = 0) out vec4 out_color;

// Hue (0-1), saturation and value of a color.
vec3 rgb_to_hsv(vec3 color) {
  float value = max(max(color.r, color.g), color.b);
  float delta = value - min(min(color.r, color.g), color.b);
  if (delta == 0.0) return vec3(0.0, 0.0, value);
  vec3 below = ((value - color) / 6.0 + delta * 0.5) * (1.0 / delta);
  float hue;
  if (color.r == value) {
    hue = below.b - below.g;
  } else if (color.g == value) {
    hue = 1.0 / 3.0 + below.r - below.b;
  } else {
    hue = 2.0 / 3.0 + below.g - below.r;
  }
  if (hue < 0.0) hue += 1.0;
  if (hue > 1.0) hue -= 1.0;
  return vec3(hue, delta * (1.0 / value), value);
}

vec3 hsv_to_rgb(vec3 hsv) {
  float hue = fract(hsv.x), saturation = hsv.y, value = hsv.z;
  if (saturation == 0.0) return vec3(value);
  float h = hue * 6.0;
  float sector = floor(h);
  float f = h - sector;
  float p = value * (1.0 - saturation);
  float q = value * (1.0 - saturation * f);
  float t = value * (1.0 - saturation * (1.0 - f));
  if (sector == 0.0) return vec3(value, t, p);
  if (sector == 1.0) return vec3(q, value, p);
  if (sector == 2.0) return vec3(p, value, t);
  if (sector == 3.0) return vec3(p, q, value);
  if (sector == 4.0) return vec3(t, p, value);
  return vec3(value, p, q);
}

// 0 times anything is 0, even infinity (as the console multiplies).
float times(float a, float b) { return (a == 0.0 || b == 0.0) ? 0.0 : a * b; }

void main() {
  vec2 size = vec2(textureSize(sampler2DArray(tx0, tx0_sampler), 0).xy);
  vec4 color = clamp(reader_scaled(texture(sampler2DArray(tx0, tx0_sampler),
                                           vec3(in_uv.xy + kTexelRounding / size, 0.0)), 0),
                     0.0, 1.0);
  if (slots[kFlags].y != 0.0) {
    vec4 scale = slots[kHsvScale];
    vec3 hsv = rgb_to_hsv(color.rgb);
    color.rgb = hsv_to_rgb(vec3(hsv.x + scale.x, hsv.y * scale.y, hsv.z * scale.z));
  }
  vec4 calibration = slots[kCalibrate];
  color = clamp(color + calibration.x, 0.0, 1.0);
  if (slots[kFlags].x != 0.0) {
    // pow(color, gamma) as the console works it out: the log of the
    // absolute value, and 0 times the log of 0 is 0, giving 1.
    vec3 log_color = log2(abs(color.rgb));
    vec3 gamma = slots[kGamma].xyz;
    vec3 power = vec3(times(log_color.r, gamma.x), times(log_color.g, gamma.y),
                      times(log_color.b, gamma.z));
    color.rgb = clamp(exp2(power), 0.0, 1.0);
  }
  color = clamp((color - 0.5) * calibration.y + 0.5, 0.0, 1.0);
  float luminance = dot(color.rgb, vec3(0.299, 0.587, 0.114));
  color.rgb = mix(color.rgb, vec3(luminance), calibration.z);
  out_color = color;
}
