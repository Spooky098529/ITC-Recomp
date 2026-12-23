// The rays' scene for vulkan-rt's own shaders (docs/ray-tracing.md): its
// descriptors (set 0), and what a ray's hit looks like. Included by the
// shaders in this folder; the other backends have none of it.
//
// A hit is shaded from the tables native/rt_scene.cpp fills every frame: the
// course as its shaders do (course_*.frag: the textures by the vertex color,
// and the point lights where the material takes them), the cars as
// cars/lit.frag does, both without highlights, reflections and shadows.

#extension GL_EXT_ray_query : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
#extension GL_EXT_nonuniform_qualifier : require

// native/rt_scene.cpp's Geometry.
struct Geometry {
  uvec2 base, words, indices;  // addresses: the vertices, their second region, the indices
  uint flags, variant;
  int base_vertex;
  uint lights;       // its first slot in `lights`
  uint textures[2];  // in `images`
  vec4 vertex_color, base_color, ambient_diffuse, texture_alpha;
  vec4 alpha_test;   // x the function, y the reference, z 1: a course material drawn alone
  vec4 offsets01, offsets23;  // (kMasked: offsets23.x the lights' mask, in `images`;
                              // kGlowing: offsets23.y the cars' neon and lamps' image)
};
const uint kCar = 1u, kIndex32 = 2u, kIndicesOdd = 4u, kMasked = 8u, kGlowing = 16u, kSky = 32u;  // Geometry::flags
// A course variant's bits (draws/course.h).
const uint kTwoTextures = 1u, kDetailBlend = 2u, kShadeBase = 4u, kShadeDetail = 8u,
           kShadeResult = 16u, kVertexAlpha = 32u, kColor = 64u, kPointLit = 1u << 16;
// A car program's (native/rt_scene.cpp's CarFeatures).
const uint kTx0 = 1u, kTx1 = 2u, kTx2 = 4u, kBaseColor = 8u, kBaseOver = 16u, kBaseAlpha = 32u,
           kTx1Over = 64u, kUnlit = 128u, kTexAlpha = 256u, kDirectional = 512u, kTwoSided = 1024u;

layout(set = 0, binding = 0) uniform accelerationStructureEXT scene;
layout(set = 0, binding = 1, std430) readonly buffer Geometries { Geometry geometries[]; };
// (Slot 0: the neon tubes' first slot and count, then the cars' own lights'. Slot 1:
// the rear-view camera's matrix's first slot, 0 for none, and its picture's number;
// then the street lamps that light the course's first slot and count, 0 when its light is
// its vertices'. Slot 2: how much of the vertices' light is kept, the lamps' grid's
// corner's x and z, and its first slot. Slot 3: the signs' first slot, their count, their
// grid's first slot. Slot 4: how bright the light from all around is, the road's
// reflections, how strong the bounced light is, the soft shadows' rays a lamp. Slot 6: the
// rays a pixel for the light from around on the course, on the cars, for the reflections, then
// how many times light bounces. Slot 5: the sky's
// four pictures' numbers, below 0 for none. Slot 7: the denoiser's numbers' first slot,
// 0 without it: rt_scene.cpp's AddDenoiser; then 1 for what the road reflects lit the cheap way,
// for the denoiser having the road's reflections too, for the bounced light the cheap way
// (either below 0: by one lamp picked at random, random_lamp).
// Slot 8: how strong the ambient shadows are, 1 as they are; how many of the road's pixels trace
// their reflection a frame, 1 all; how many lamps have rays at a place, 0 all; how
// many of the pixels trace the light from around and the bounced light a frame. Slot 9: how much
// the buildings' glass reflects, 1 as it is; then how many lamps and signs have rays at a place on a car and on
// what it reflects, 0 all.)
layout(set = 0, binding = 2, std430) readonly buffer Lights { vec4 lights[]; };
layout(set = 0, binding = 3) uniform sampler2DArray images[];

layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer Words { uint at[]; };

const int kMaxCandidates = 64;  // no ray goes through more cut-outs

struct Surface {
  vec3 color;  // unlit
  float alpha;
  vec3 light;      // what the course's vertices hold, or the car's vertex color
  vec4 detail;     // the course's second texture, its alpha the coverage
  vec3 normal;     // the mesh's space
  vec3 face;       // the triangle's own, the world's
};

vec2 half2(uint w) { return unpackHalf2x16(w); }
float f(Words w, uint i) { return uintBitsToFloat(w.at[i]); }
vec2 f2(Words w, uint i) { return vec2(f(w, i), f(w, i + 1u)); }
vec3 f3(Words w, uint i) { return vec3(f(w, i), f(w, i + 1u), f(w, i + 2u)); }
vec4 f4(Words w, uint i) { return vec4(f3(w, i), f(w, i + 3u)); }

uvec3 triangle(Geometry g, uint primitive) {
  Words w = Words(g.indices);
  uint i = primitive * 3u;
  uvec3 v;
  if ((g.flags & kIndex32) != 0u) {
    v = uvec3(w.at[i], w.at[i + 1u], w.at[i + 2u]);
  } else {
    if ((g.flags & kIndicesOdd) != 0u) i++;
    for (uint k = 0u; k < 3u; k++) v[k] = (w.at[(i + k) >> 1] >> (16u * ((i + k) & 1u))) & 0xFFFFu;
  }
  return v + uint(g.base_vertex);
}

// A texture at the mip a cone of `width` (where it meets the surface) covers;
// `area` the triangle's.
vec4 image(uint number, vec2 uv, uint layer, vec2 a, vec2 b, float area, float width) {
  vec2 size = vec2(textureSize(images[nonuniformEXT(number)], 0).xy);
  float texels = abs(a.x * b.y - a.y * b.x) * size.x * size.y;
  float level = 0.5 * log2(max(texels, 1e-12) / max(area, 1e-12)) + log2(max(width, 1e-12));
  return textureLod(images[nonuniformEXT(number)], vec3(uv, float(layer)), max(level, 0.0));
}

Surface surface(Geometry g, uint primitive, vec2 at, mat4x3 to_world, float width) {
  uvec3 v = triangle(g, primitive);
  vec3 weights = vec3(1.0 - at.x - at.y, at);
  bool car = (g.flags & kCar) != 0u;
  uint stride = car ? 40u : 12u;  // words
  Words base = Words(g.base);
  vec3 position[3], normal = vec3(0.0);
  vec4 color = vec4(0.0);
  vec2 uv[3][3];
  for (int k = 0; k < 3; k++) {
    uint o = v[k] * stride;
    position[k] = f3(base, o);
    if (car) {
      normal += weights[k] * f3(base, o + 4u);
      color += weights[k] * f4(base, o + 12u);
      uv[0][k] = f2(base, o + 16u);
      uv[1][k] = f2(base, o + 20u);
      uv[2][k] = f2(base, o + 24u);
    } else {
      normal += weights[k] * vec3(half2(base.at[o + 4u]), half2(base.at[o + 5u]).x);
      color += weights[k] * unpackUnorm4x8(base.at[o + 8u]);
      uv[0][k] = half2(base.at[o + 9u]);
      uv[1][k] = half2(base.at[o + 10u]);
      uv[2][k] = half2(base.at[o + 11u]);
    }
  }
  uvec2 layers = uvec2(0u);
  vec4 offsets01 = g.offsets01;
  vec2 offsets23 = g.offsets23.xy;
  if (car) {
    uint o = v.x * stride;
    layers = uvec2(base.at[o + 28u], base.at[o + 29u]);
    offsets01 += f4(base, o + 30u);
    offsets23 += f2(base, o + 34u);
  } else if (g.alpha_test.z == 0.0) {
    Words words = Words(g.words);
    uint o = v.x * 10u;
    layers = uvec2(words.at[o], words.at[o + 1u]);
    offsets01 = f4(words, o + 2u);
  }
  color *= g.vertex_color;
  vec3 face = cross(mat3(to_world) * (position[1] - position[0]),
                    mat3(to_world) * (position[2] - position[0]));
  float area = length(face);
  vec2 place[3];
  vec2 edge1[3], edge2[3];
  for (int s = 0; s < 3; s++) {
    place[s] = weights.x * uv[s][0] + weights.y * uv[s][1] + weights.z * uv[s][2];
    edge1[s] = uv[s][1] - uv[s][0];
    edge2[s] = uv[s][2] - uv[s][0];
  }
  place[0] += offsets01.xy;
  place[1] += offsets01.zw;
  place[2] += offsets23;

  Surface o;
  o.normal = normal;
  o.face = face / max(area, 1e-20);
  o.light = color.rgb;
  o.detail = vec4(0.0);
  if (!car) {
    float scale = (g.variant & kVertexAlpha) != 0u ? color.a : 1.0;
    vec4 tx0 = image(g.textures[0], place[0], layers.x, edge1[0], edge2[0], area, width);
    o.color = tx0.rgb * g.texture_alpha.x;
    if ((g.variant & kTwoTextures) != 0u) {
      vec4 tx1 = image(g.textures[1], place[1], layers.y, edge1[1], edge2[1], area, width);
      o.detail = vec4(tx1.rgb * g.texture_alpha.y, tx1.a * scale);
      o.alpha = clamp(tx0.a + tx1.a, 0.0, 1.0);
    } else {
      o.alpha = clamp(tx0.a * scale, 0.0, 1.0);
    }
    return o;
  }
  // The cars (cars/lit.frag's surface_color, cars/unlit.frag).
  uint has = g.variant;
  vec3 scale = (has & kTexAlpha) != 0u ? g.texture_alpha.xyz : vec3(1.0);
  vec4 t0 = vec4(1.0), t1 = vec4(1.0), c = vec4(1.0);
  if ((has & kTx0) != 0u) t0 = image(g.textures[0], place[0], layers.x, edge1[0], edge2[0], area, width);
  if ((has & kTx1) != 0u) t1 = image(g.textures[1], place[1], layers.y, edge1[1], edge2[1], area, width);
  bool alpha_in = false;
  if ((has & kTx1Over) != 0u) {
    float a = max(t0.a, color.a);
    c.a = a + t1.a - a * t1.a;
    c.rgb = c.a > 0.001 ? (t1.rgb * t1.a + t0.rgb * a * (1.0 - t1.a)) / c.a : vec3(0.0);
    alpha_in = true;
  } else if ((has & (kTx0 | kTx1)) == (kTx0 | kTx1)) {
    float a = t0.a * scale.x, b = t1.a * scale.y;
    c = vec4(mix(t0.rgb, t1.rgb, b), 1.0 - (1.0 - a) * (1.0 - b));
  } else if ((has & kBaseColor) != 0u) {
    float a = t0.a * scale.x;
    c.rgb = (has & kBaseOver) != 0u ? mix(t0.rgb, g.base_color.rgb, a)
                                    : mix(g.base_color.rgb, t0.rgb, a);
    c.a = (has & kBaseAlpha) != 0u ? g.base_color.a : 1.0 - (1.0 - g.base_color.a) * (1.0 - a);
  } else if ((has & kTx0) != 0u) {
    c = vec4(t0.rgb, t0.a * scale.x);
  } else if ((has & kTx1) != 0u) {
    c = vec4(t1.rgb, t1.a * scale.y);
  } else if ((has & kTx2) != 0u) {
    vec4 t2 = image(g.textures[0], place[2], 0u, edge1[2], edge2[2], area, width);
    c = vec4(t2.rgb, t2.a * scale.z);
  }
  o.color = c.rgb;
  o.alpha = clamp(alpha_in ? c.a : c.a * color.a, 0.0, 1.0);
  return o;
}

bool alpha_passes(Geometry g, float alpha) {
  uint function = uint(g.alpha_test.x) & 7u;
  float reference = g.alpha_test.y;
  return function == 7u || (alpha < reference && (function & 1u) != 0u) ||
         (alpha == reference && (function & 2u) != 0u) ||
         (alpha > reference && (function & 4u) != 0u);
}

// The pass's lights in the game's order (draws/course.h's lights: pixel c5
// on): directions 0, point positions 3, falloffs 11, spot directions 19,
// cones 27, ambient 35, directional colors 36, point colors 42; for the
// course, then the point lights' mask spaces, 58, a matrix each, the lighting
// projector's space, 74, and its direction and height, 78. `mask`: the
// mask's number in `images`, -1 none.
float light_mask(uint first, int light, int mask, vec3 position) {
  if (mask < 0) return 1.0;
  uint at = first + 58u + 4u * uint(light);
  vec4 p = mat4(lights[at], lights[at + 1u], lights[at + 2u], lights[at + 3u]) * vec4(position, 1.0);
  p.xyz /= p.w;
  if (abs(p.x) >= 1.0 || abs(p.y) >= 1.0 || p.z <= 0.0 || p.z >= 1.0) return 0.0;
  return textureLod(images[nonuniformEXT(mask)], vec3(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5, 0.0), 0.0).x;
}
vec3 point_lights(uint first, vec3 position, vec3 normal, int count, bool switched, bool two_sided,
                  int mask) {
  vec3 light = vec3(0.0);
  for (int i = 0; i < count; i++) {
    vec4 color = lights[first + 42u + i];
    if (switched && color.w <= 0.5) continue;
    vec3 to_light = lights[first + 3u + i].xyz - position;
    float distance2 = max(dot(to_light, to_light), 1e-6);
    vec3 direction = to_light * inversesqrt(distance2);
    vec3 falloff = lights[first + 11u + i].xyz;
    float below = falloff.x * distance2 + falloff.y * sqrt(distance2) + falloff.z;
    vec4 cone = lights[first + 27u + i];
    float cosine = dot(direction, lights[first + 19u + i].xyz);
    float spot = cosine > cone.x ? 1.0 : (cosine - cone.y) * cone.z;
    if (spot <= 0.0 || below <= 0.0) continue;
    float facing = dot(normal, direction);
    light += color.rgb * (two_sided ? abs(facing) : max(facing, 0.0)) * (spot / below) *
             light_mask(first, i, mask, position);
  }
  return light;
}

// How strongly a street lamp lights what's `to_lamp` from it, before its color
// (which has its brightness) and the surface's angle: downward only, less with
// the distance squared.
const float kLampReach2 = 150.0 * 150.0;  // rt_scene.cpp's kLampReach
const float kLampNear2 = 4.0 * 4.0;     // no brighter than from about here
const float kLampShort = 1.5;           // a ray to a lamp ends before its housing
float lamp_strength(vec3 to_lamp) {
  float distance2 = dot(to_lamp, to_lamp);
  float left = clamp(1.0 - distance2 / kLampReach2, 0.0, 1.0);
  return left * left / (distance2 + kLampNear2) *
         smoothstep(0.05, 0.35, to_lamp.y * inversesqrt(distance2));
}

// Whether nothing `mask` names is in the way along a ray, seen from either side.
//
// The road's markings (and some of its layers) are sheets of their own a few centimeters over it,
// up to 25: they don't shade what's under them. A ray going up that ends at a level piece of the
// course this near over its start goes on from there.
const float kSheetHeight = 0.3;
bool first_free(vec3 origin, vec3 direction, float nearest, float farthest, float width, uint mask, out float sheet) {
  sheet = -1.0;
  rayQueryEXT query;
  rayQueryInitializeEXT(query, scene, gl_RayFlagsTerminateOnFirstHitEXT, mask, origin, nearest,
                        direction, farthest);
  for (int i = 0; i < kMaxCandidates && rayQueryProceedEXT(query); i++) {
    if (rayQueryGetIntersectionTypeEXT(query, false) !=
        gl_RayQueryCandidateIntersectionTriangleEXT) continue;
    Geometry g = geometries[rayQueryGetIntersectionInstanceCustomIndexEXT(query, false) +
                            rayQueryGetIntersectionGeometryIndexEXT(query, false)];
    Surface s = surface(g, rayQueryGetIntersectionPrimitiveIndexEXT(query, false),
                        rayQueryGetIntersectionBarycentricsEXT(query, false),
                        rayQueryGetIntersectionObjectToWorldEXT(query, false), width);
    if (alpha_passes(g, s.alpha)) rayQueryConfirmIntersectionEXT(query);
  }
  if (rayQueryGetIntersectionTypeEXT(query, true) == gl_RayQueryCommittedIntersectionNoneEXT) return true;
  float at = rayQueryGetIntersectionTEXT(query, true);
  if (direction.y > 0.0 && at * direction.y < kSheetHeight) {
    Geometry g = geometries[rayQueryGetIntersectionInstanceCustomIndexEXT(query, true) +
                            rayQueryGetIntersectionGeometryIndexEXT(query, true)];
    if ((g.flags & kCar) == 0u) {
      uvec3 v = triangle(g, rayQueryGetIntersectionPrimitiveIndexEXT(query, true));
      Words base = Words(g.base);
      vec3 a = f3(base, v.x * 12u);
      vec3 face = mat3(rayQueryGetIntersectionObjectToWorldEXT(query, true)) *
                  cross(f3(base, v.y * 12u) - a, f3(base, v.z * 12u) - a);
      if (abs(face.y) > 0.85 * length(face)) sheet = at;
    }
  }
  return false;
}
bool lit_by(vec3 origin, vec3 direction, float nearest, float farthest, float width, uint mask) {
  for (int i = 0; i < 4; i++) {
    if (farthest <= nearest) return true;
    float sheet;
    if (first_free(origin, direction, nearest, farthest, width, mask, sheet)) return true;
    if (sheet < 0.0) return false;
    nearest = sheet + 0.001;
  }
  return false;
}

// The street lamps on the course (native/rt_scene.cpp's AddCourseLamps), two
// slots each: the place and 1 for a tunnel's, then the color. A grid of squares around the camera says which
// reach each one: a square's first place in the list after the grid (four a slot) and how
// many, two squares a slot. `parts` rays each: more than one, the lamp is this wide, level.
const float kLampRadius = 0.35;
const float kTunnelReach2 = 40.0 * 40.0;  // rt_scene.cpp's kTunnelReach
const float kTunnelBounce = 0.15;         // by eye
const int kLampSquares = 64;       // rt_scene.cpp's
const float kLampSquare = 32.0;
bool course_traced() { return lights[1].w > 0.0; }
// The places in a grid's list of what reaches a point: the first and one past the last.
uvec2 in_grid(uint grid, vec3 position) {
  ivec2 square = ivec2(floor((position.xz - lights[2].yz) / kLampSquare));
  if (any(lessThan(square, ivec2(0))) || any(greaterThanEqual(square, ivec2(kLampSquares)))) return uvec2(0u);
  uint at = uint(square.y * kLampSquares + square.x);
  vec4 pair = lights[grid + (at >> 1)];
  uvec2 list = uvec2((at & 1u) != 0u ? pair.zw : pair.xy);
  return uvec2(list.x, list.x + list.y);
}
uint of_grid(uint grid, uint n) {
  return uint(lights[grid + uint(kLampSquares * kLampSquares) / 2u + (n >> 2)][n & 3u]);
}
const float kRoadRough = 0.45;
// What rough asphalt gives back of a light toward the eye, beside what it scatters
// (GGX): from low down it stretches toward the eye.
float road_lobe(vec3 normal, vec3 to_eye, vec3 to_light) {
  float nl = dot(normal, to_light), nv = max(dot(normal, to_eye), 0.02);
  if (nl <= 0.0) return 0.0;
  vec3 between = normalize(to_eye + to_light);
  float nh = dot(normal, between), a2 = kRoadRough * kRoadRough, d = nh * nh * (a2 - 1.0) + 1.0;
  float fresnel = 0.04 + 0.96 * pow(1.0 - max(dot(to_eye, between), 0.0), 5.0);
  float hidden = 0.5 / (nl * mix(nv, 1.0, kRoadRough) + nv * mix(nl, 1.0, kRoadRough));
  return a2 / (d * d) * hidden * fresnel * nl;
}

#ifdef RAY_CAP
// The cars' own limit (car_lit.frag; --rt_car_rays): so many lamps and so
// many signs' parts have rays for their shadows at a place, 0 all. The signs past it light it as if nothing were in the way.
int ray_cap = 0, sign_rays = 0;
void cap_rays(float most) {
  ray_cap = int(most);
  sign_rays = 0;
}
#endif
// --rt_lamp_limit (lights[8].z, 0 none): only so many lamps have rays for their shadows at a place,
// those that light it most; the others count as shadowed as those are on average.
const int kMostChecked = 30;
// How bright a lamp has to be there to be one of them, 0 for all. `list`: numbers in `grid`, or with
// no grid the lamps themselves. `to_eye`: of what the road gives back to it, 0 of what lights it.
float lamp_least(uint first, uint grid, uvec2 list, vec3 position, vec3 normal, vec3 to_eye) {
  int most = min(int(lights[8].z), kMostChecked), have = 0, dimmest = 0;
#ifdef RAY_CAP
  if (ray_cap > 0 && (most <= 0 || ray_cap < most)) most = ray_cap;
#endif
  if (most <= 0 || list.y - list.x <= uint(most)) return 0.0;
  bool glint = dot(to_eye, to_eye) > 0.0;
  float best[kMostChecked];
  for (uint n = list.x; n < list.y; n++) {
    uint i = grid != 0u ? of_grid(grid, n) : n;
    vec3 to_lamp = lights[first + 2u * i].xyz - position, direction = normalize(to_lamp), color = lights[first + 2u * i + 1u].rgb;
    if (grid != 0u && dot(to_lamp, to_lamp) >= (lights[first + 2u * i].w > 0.0 ? kTunnelReach2 : kLampReach2)) continue;
    float bright = max(color.r, max(color.g, color.b)) * lamp_strength(to_lamp) *
                   (glint ? road_lobe(normal, to_eye, direction) : max(dot(normal, direction), 0.0));
    if (have < most) {
      best[have] = bright;
      if (bright < best[dimmest]) dimmest = have;
      have++;
    } else if (bright > best[dimmest]) {
      best[dimmest] = bright;
      for (int k = 0; k < most; k++) {
        if (best[k] < best[dimmest]) dimmest = k;
      }
    }
  }
  return have < most ? 0.0 : best[dimmest] * 0.999;
}
struct LampShare {
  vec3 rest;           // the light of the ones with no rays
  float checked, seen;  // of the others: all of it, and what's in no shadow
};
bool not_checked(vec3 color, float least, inout LampShare share) {
  if (max(color.r, max(color.g, color.b)) >= least) return false;
  share.rest += color;
  return true;
}
void lamp_checked(vec3 color, float seen, inout LampShare share) {
  float bright = max(color.r, max(color.g, color.b));
  share.checked += bright;
  share.seen += bright * seen;
}
vec3 lamps_unchecked(LampShare share) { return share.rest * (share.seen / max(share.checked, 1e-6)); }

// Which lights a place has had a ray to and which of them it sees, a bit each: the road's glints
// (course_lit.frag's road_reflection) ask for the rays its light just had, from the same place.
struct Checked {
  uvec4 lamps, lamps_seen;  // by their place in the square's list
  uint cars, cars_seen;     // by their number
};
const Checked kNoneChecked = Checked(uvec4(0u), uvec4(0u), 0u, 0u);
bool lamp_known(Checked checked, uint n, out bool seen) {
  uint word = n >> 5, bit = 1u << (n & 31u);
  if (word > 3u || (checked.lamps[word] & bit) == 0u) return false;
  seen = (checked.lamps_seen[word] & bit) != 0u;
  return true;
}
bool car_light_known(Checked checked, uint i, out bool seen) {
  if (i > 31u || (checked.cars & (1u << i)) == 0u) return false;
  seen = (checked.cars_seen & (1u << i)) != 0u;
  return true;
}

vec3 lamps_on(vec3 position, vec3 normal, int parts, inout Checked checked) {
  vec3 light = vec3(0.0);
  uint first = uint(lights[1].z), grid = uint(lights[2].w);
  uvec2 list = in_grid(grid, position);
  float least = lamp_least(first, grid, list, position, normal, vec3(0.0));
  LampShare share = LampShare(vec3(0.0), 0.0, 0.0);
  for (uint n = list.x; n < list.y; n++) {
    uint i = of_grid(grid, n);
    vec3 to_lamp = lights[first + 2u * i].xyz - position;
    float distance2 = dot(to_lamp, to_lamp);
    bool tunnel = lights[first + 2u * i].w > 0.0;
    if (distance2 >= (tunnel ? kTunnelReach2 : kLampReach2)) continue;
    if (tunnel && lights[4].z <= 0.0) {  // (--rt_bounce traces it)
      // What the walls and the road throw back, the ceiling's only light: no rays, and
      // none on what faces away (the road over the tunnel).
      float left = 1.0 - distance2 / kTunnelReach2;
      light += lights[first + 2u * i + 1u].rgb * kTunnelBounce * left * left / (distance2 + kLampNear2) *
               smoothstep(-0.5, 0.0, dot(normal, to_lamp) * inversesqrt(max(distance2, 1e-4)));
    }
    vec3 color = lights[first + 2u * i + 1u].rgb * lamp_strength(to_lamp) *
                 max(dot(normal, normalize(to_lamp)), 0.0);
    if (max(color.r, max(color.g, color.b)) < 0.002) continue;
    if (not_checked(color, least, share)) continue;
    float seen = 0.0;
    for (int k = 0; k < parts; k++) {
      float turn = (float(k) + 0.5) * 6.2831853 / float(parts);
      vec3 to_part = to_lamp + (parts > 1 ? kLampRadius * vec3(cos(turn), 0.0, sin(turn)) : vec3(0.0));
      float distance = length(to_part);
      if (lit_by(position, to_part / distance, 0.0, distance - kLampShort, 0.0, 0xFFu)) seen += 1.0;
    }
    light += color * seen / float(parts);
    lamp_checked(color, seen / float(parts), share);
    uint at = n - list.x;
    if (parts == 1 && at < 128u) {  // (more parts: none of the rays went to its middle)
      checked.lamps[at >> 5] |= 1u << (at & 31u);
      if (seen > 0.0) checked.lamps_seen[at >> 5] |= 1u << (at & 31u);
    }
  }
  return light + lamps_unchecked(share);
}
vec3 lamps_on(vec3 position, vec3 normal, int parts) {
  Checked unused = kNoneChecked;
  return lamps_on(position, normal, parts, unused);
}

// A course vertex color that's white: the game shows the picture as bright as it
// is, whatever lights the place (its signs and billboards). They're lights here.
bool shines(vec3 vertex_color) { return min(vertex_color.r, min(vertex_color.g, vertex_color.b)) > 0.97; }

// The signs and the walls with lit windows (native/rt_scene.cpp's AddSigns), seven slots each: the middle and the
// geometry; half its width, a vector, and a vertex of it (for its layer and offsets);
// half its height, and its area by the brightness; the picture's coordinates in the
// middle and what half the width adds; what half the height adds, then for a wall a
// factor on its picture (0 for a sign) and how much of its second texture covers it; that
// texture's coordinates, as the first's. A wall's windows are its first texture where
// the second, the wall itself, doesn't cover it. Each lights as four
// parts, by its picture there, with a ray each; from far for its size as one.
const float kSignLeast = 0.02;  // rt_scene.cpp's
struct SignPart {
  vec3 direction;  // to it
  vec3 color;      // what reaches the point, before the surface's angle
};
// How many parts it lights the point as: 0, too little of it to see.
int sign_parts(uint sign, vec3 position, vec3 normal) {
  vec3 to = lights[sign].xyz - position, right = lights[sign + 1u].xyz, up = lights[sign + 2u].xyz;
  float size = dot(right, right) + dot(up, up);
  if (dot(cross(right, up), to) >= 0.0) return 0;  // behind it
  if (dot(normal, to) < -sqrt(size)) return 0;
  float distance2 = dot(to, to);
  if (lights[sign + 2u].w < kSignLeast * (distance2 + 0.25 * size)) return 0;
  return distance2 < 16.0 * size ? 4 : 1;
}
SignPart sign_part(uint sign, int part, int parts, vec3 position, vec3 normal, uint mask, float width) {
  vec4 middle = lights[sign], right = lights[sign + 1u], up = lights[sign + 2u], uv = lights[sign + 3u];
  vec2 at = parts == 1 ? vec2(0.0) : vec2((part & 1) != 0 ? 0.5 : -0.5, (part & 2) != 0 ? 0.5 : -0.5);
  vec3 out_of = normalize(cross(right.xyz, up.xyz));
  vec3 to_part = middle.xyz + right.xyz * at.x + up.xyz * at.y + out_of * 0.1 - position;
  float distance2 = dot(to_part, to_part), distance = sqrt(distance2);
  SignPart o = SignPart(to_part / max(distance, 1e-4), vec3(0.0));
  float facing = -dot(out_of, o.direction);
  if (facing <= 0.0 || dot(normal, o.direction) <= 0.0) return o;
  // (No brighter than right in front of it.)
  float size = dot(right.xyz, right.xyz) + dot(up.xyz, up.xyz);
  float strength = up.w / float(parts) * facing / (3.14159265 * distance2 + size);
  float least = 0.004 / float(parts);
  if (strength * dot(normal, o.direction) < least) return o;
  Geometry g = geometries[uint(middle.w)];
  uvec2 layer = uvec2(0u);
  vec4 offset = g.offsets01;
  if (g.alpha_test.z == 0.0) {
    Words words = Words(g.words);
    uint at = uint(right.w) * 10u;
    layer = uvec2(words.at[at], words.at[at + 1u]);
    offset = f4(words, at + 2u);
  }
  // The picture over this part of it.
  vec2 across = uv.zw, down = lights[sign + 4u].xy;
  vec2 texels = vec2(textureSize(images[nonuniformEXT(g.textures[0])], 0).xy);
  float level = log2(max(max(length(across * texels), length(down * texels)) * (parts == 1 ? 2.0 : 1.0), 1.0));
  vec3 color = textureLod(images[nonuniformEXT(g.textures[0])],
                          vec3(uv.xy + offset.xy + across * at.x + down * at.y, float(layer.x)), level).rgb *
               g.texture_alpha.x * strength;
  vec4 wall = lights[sign + 4u];
  if (wall.z == 0.0) {
    color *= g.vertex_color.rgb;
  } else {
    vec4 uv1 = lights[sign + 5u];
    vec2 down1 = lights[sign + 6u].xy;
    vec2 texels1 = vec2(textureSize(images[nonuniformEXT(g.textures[1])], 0).xy);
    float level1 = log2(max(max(length(uv1.zw * texels1), length(down1 * texels1)) * (parts == 1 ? 2.0 : 1.0), 1.0));
    float covered = textureLod(images[nonuniformEXT(g.textures[1])],
                               vec3(uv1.xy + offset.zw + uv1.zw * at.x + down1 * at.y, float(layer.y)), level1).a;
    color *= wall.z * (1.0 - clamp(covered * wall.w, 0.0, 1.0));
  }
  if (max(color.r, max(color.g, color.b)) * dot(normal, o.direction) < least) return o;
#ifdef RAY_CAP
  if (ray_cap > 0 && sign_rays >= ray_cap) {
    o.color = color;
    return o;
  }
  sign_rays++;
#endif
  if (!lit_by(position, o.direction, 0.0, distance, width, mask)) return o;
  o.color = color;
  return o;
}
vec3 signs_on(vec3 position, vec3 normal, float width) {
  vec3 light = vec3(0.0);
  if (lights[3].y == 0.0) return light;
  uint first = uint(lights[3].x), grid = uint(lights[3].z);
  uvec2 list = in_grid(grid, position);
  for (uint n = list.x; n < list.y; n++) {
    uint sign = first + 7u * of_grid(grid, n);
    int parts = sign_parts(sign, position, normal);
    for (int k = 0; k < parts; k++) {
      SignPart part = sign_part(sign, k, parts, position, normal, 0xFFu, width);
      light += part.color * max(dot(normal, part.direction), 0.0);
    }
  }
  return light;
}

// The light from all around on the course and the cars: the sky's, by its pictures' average, from
// above, and a little of the city's from the sides and below. (Kept: the same all frame, and asked
// for many times a pixel.)
vec3 sky_kept = vec3(-1.0);
vec3 sky_average() {
  vec3 color = vec3(0.0);
  for (int i = 0; i < 4; i++) {
    if (lights[5][i] < 0.0) return vec3(0.25);
    for (int k = 0; k < 4; k++) {
      vec2 at = vec2((k & 1) != 0 ? 0.75 : 0.25, (k & 2) != 0 ? 0.75 : 0.25);
      color += textureLod(images[nonuniformEXT(uint(lights[5][i]))], vec3(at, 0.0), 16.0).rgb;
    }
  }
  return color / 16.0;
}
vec3 sky_color() {
  if (sky_kept.x < 0.0) sky_kept = sky_average();
  return sky_kept;
}
const vec3 kCityColor = vec3(1.0, 0.82, 0.6) * 0.09;
vec3 from_around(vec3 sky, vec3 direction) {
  return mix(kCityColor, sky, smoothstep(-0.2, 0.6, direction.y)) * lights[4].x;
}
// On the cars too, in place of the game's own: a flat 0.25 and a white 0.5 from one side.
bool cars_ambient() { return course_traced() && lights[4].x > 0.0; }
// All of it on a surface with nothing in the way.
vec3 ambient_flat(vec3 normal) {
  return lights[4].x > 0.0 ? from_around(sky_color(), normal) * 0.7 : vec3(0.0);
}

// What the lighting projector (a picture of the cars' neon seen from above) adds
// to the course (course_lit_projected.frag).
vec3 glow(uint first, int number, vec3 position, vec3 normal) {
  vec4 p = mat4(lights[first + 74u], lights[first + 75u], lights[first + 76u], lights[first + 77u]) *
           vec4(position, 1.0);
  vec4 from = lights[first + 78u];
  float reach = dot(normal, from.xyz) * (1.0 - clamp(abs(from.w - position.y) / 3.0, 0.0, 1.0));
  vec2 t = p.xy / p.w * 0.5 + 0.5;
  if (!(reach > 0.0) || p.z / p.w >= 1.0 || p.z <= 0.0 || any(lessThanEqual(t, vec2(0.0))) ||
      any(greaterThanEqual(t, vec2(1.0)))) return vec3(0.0);
  return textureLod(images[nonuniformEXT(number)], vec3(t.x, 1.0 - t.y, 0.0), 0.0).rgb * reach * 3.0;
}

// A course surface's color with a shade on it (course_*.frag).
vec3 course_color(uint has, Surface s, vec3 shade) {
  vec3 color = s.color;
  if ((has & kShadeBase) != 0u) color *= shade;
  if ((has & kTwoTextures) != 0u) {
    vec3 detail = (has & kShadeDetail) != 0u ? s.detail.rgb * shade : s.detail.rgb;
    color = (has & kDetailBlend) != 0u ? mix(color, detail, s.detail.a) : color + detail * s.detail.a;
  }
  if ((has & kShadeResult) != 0u) color *= shade;
  return color;
}

// The neon tubes under the cars (native/rt_scene.cpp's AddNeon), three slots each:
// one end and the brightness, the other and the texture's number, then the
// texture's coordinates at the middle and at the ends. A tube lights as this
// many points along it, each with a ray for its shadow (`shadows` false: none).
// One of an LED kit's lights has both ends at its place, and is one point.
const int kNeonParts = 8;
const float kLedStrength = 0.0375;  // as so many meters of a tube, by eye
bool is_led(uint tube) { return lights[tube].xyz == lights[tube + 1u].xyz; }
int neon_parts(uint tube) { return is_led(tube) ? 1 : kNeonParts; }
const float kNeonReach = 8.0;
struct NeonPart {
  vec3 direction;  // to it
  vec3 color;      // what reaches the point, before the surface's angle
};
bool near_neon(uint tube, vec3 position) {
  vec3 a = lights[tube].xyz, along = lights[tube + 1u].xyz - a;
  vec3 from = position - a - along * clamp(dot(position - a, along) / max(dot(along, along), 1e-8), 0.0, 1.0);
  return dot(from, from) < kNeonReach * kNeonReach;
}
NeonPart neon_part(uint tube, int part, vec3 position, vec3 normal, uint mask, bool shadows) {
  vec4 a = lights[tube], b = lights[tube + 1u], uv = lights[tube + 2u];
  float t = (float(part) + 0.5) / float(kNeonParts);
  vec3 to_part = mix(a.xyz, b.xyz, t) - position;
  float distance2 = dot(to_part, to_part), distance = sqrt(distance2);
  NeonPart o = NeonPart(to_part / max(distance, 1e-4), vec3(0.0));
  float left = clamp(1.0 - distance2 / (kNeonReach * kNeonReach), 0.0, 1.0);
  if (left <= 0.0 || dot(normal, o.direction) <= 0.0) return o;
  // Brightest straight out from the tube, nothing along it.
  float strength = a.w * left * left;
  if (is_led(tube)) {
    strength *= kLedStrength / (distance2 + 0.001);
  } else {
    float across = length(cross(normalize(b.xyz - a.xyz), o.direction));
    strength *= length(b.xyz - a.xyz) / float(kNeonParts) * across / (distance2 + 0.01);
  }
  vec3 color = textureLod(images[nonuniformEXT(uint(b.w))],
                          vec3(mix(uv.xy, uv.zw, abs(2.0 * t - 1.0)), 0.0), 0.0).rgb * strength;
  if (max(color.r, max(color.g, color.b)) < 0.0005) return o;
  if (shadows && !lit_by(position, o.direction, 0.01, distance - 0.03, 0.0, mask)) return o;
  o.color = color;
  return o;
}
// What to multiply the parts' light with so that together they light as the whole tube does: near
// one they'd show as dots. (The light summed over the line, by what the parts' sum is.)
float neon_even(uint tube, vec3 position, vec3 normal) {
  if (is_led(tube)) return 1.0;
  vec3 a = lights[tube].xyz - position, b = lights[tube + 1u].xyz - position;
  float whole = length(b - a);
  vec3 along = (b - a) / whole;
  float from = dot(a, along), to = from + whole;
  vec3 across = a - along * from;
  float p2 = dot(across, across) + 0.01, p = sqrt(p2), a2 = p2 + from * from, b2 = p2 + to * to;
  float line = dot(normal, across) * 0.5 * ((to / b2 - from / a2) / p + (atan(to / p) - atan(from / p)) / p2) +
               dot(normal, along) * 0.5 * p * (1.0 / a2 - 1.0 / b2);
  float parts = 0.0;
  for (int k = 0; k < kNeonParts; k++) {
    vec3 to_part = mix(a, b, (float(k) + 0.5) / float(kNeonParts));
    float distance2 = dot(to_part, to_part);
    parts += max(dot(normal, to_part), 0.0) * length(cross(along, to_part)) /
             (max(distance2, 1e-6) * (distance2 + 0.01));
  }
  parts *= whole / float(kNeonParts);
  return parts > 1e-6 && line > 0.0 ? min(line / parts, 8.0) : 1.0;
}
vec3 neon_light(vec3 position, vec3 normal, uint mask, bool shadows) {
  vec3 light = vec3(0.0);
  uint first = uint(lights[0].x), count = uint(lights[0].y);
  for (uint i = 0u; i < count; i++) {
    uint tube = first + 3u * i;
    if (!near_neon(tube, position)) continue;
    float even = neon_even(tube, position, normal);
    for (int k = 0; k < neon_parts(tube); k++) {
      NeonPart part = neon_part(tube, k, position, normal, mask, shadows);
      light += part.color * even * max(dot(normal, part.direction), 0.0);
    }
  }
  return light;
}

// The cars' own lights (native/rt_scene.cpp's AddCarLights), six slots each:
// the place and the kind; the way it shines and the game's falloff's x; the
// color and the beam's picture's number (-1 none); up and the picture's
// half-angle's tangent; the falloff's y and z and the cone's x and y; the
// cone's z, its car's number (0: not one that's drawn) and how far it reaches.
const float kRearReach = 20.0;  // (a headlight's is in its record: --rt_headlight_distance)
const float kCarLightShort = 0.35;  // a ray to one ends before its glass and housing
struct CarLight {
  vec3 direction;  // to it
  float distance;
  vec3 color;      // what reaches the point, before the surface's angle and shadows
  bool head;
};
uint car_lights() { return uint(lights[0].w); }
uint car_light_owner(uint i) { return uint(lights[uint(lights[0].z) + 6u * i + 5u].y); }
CarLight car_light(uint i, vec3 position) {
  uint at = uint(lights[0].z) + 6u * i;
  vec4 place = lights[at], shines = lights[at + 1u], color = lights[at + 2u];
  vec3 to_light = place.xyz - position;
  float distance2 = max(dot(to_light, to_light), 1e-6), distance = sqrt(distance2);
  CarLight o = CarLight(to_light / distance, distance, vec3(0.0), place.w == 0.0);
  float reach = o.head ? lights[at + 5u].z : kRearReach;
  float left = clamp(1.0 - distance2 / (reach * reach), 0.0, 1.0);
  float facing = -dot(o.direction, shines.xyz);
  if (left <= 0.0 || facing <= 0.0) return o;
  if (!o.head) {
    // A lens glowing: brightest straight back, nothing past its sides.
    o.color = color.rgb * facing * left * left / (distance2 + 0.25);
    return o;
  }
  vec4 up = lights[at + 3u], more = lights[at + 4u];
  float spot = facing > more.z ? 1.0 : (facing - more.w) * lights[at + 5u].x;
  if (spot <= 0.0) return o;
  if (color.w >= 0.0) {
    // The game's picture of a beam, thrown from the lamp itself.
    vec3 right = normalize(cross(up.xyz, shines.xyz)), top = cross(shines.xyz, right);
    vec2 p = vec2(dot(-o.direction, right), dot(-o.direction, top)) / (facing * up.w);
    if (abs(p.x) >= 1.0 || abs(p.y) >= 1.0) return o;
    spot *= textureLod(images[nonuniformEXT(uint(color.w))], vec3(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5, 0.0), 0.0).x;
  }
  o.color = color.rgb * spot * left / (shines.w * distance2 + more.x * distance + more.y);
  return o;
}
// All of them on a surface, with shadows.
vec3 car_lights_on(vec3 position, vec3 normal, float width, inout Checked checked) {
  vec3 light = vec3(0.0);
  for (uint i = 0u; i < car_lights(); i++) {
    CarLight l = car_light(i, position);
    vec3 color = l.color * max(dot(normal, l.direction), 0.0);
    if (max(color.r, max(color.g, color.b)) < 0.002) continue;
    bool seen = lit_by(position, l.direction, 0.02, l.distance - kCarLightShort, width, 0xFFu);
    if (seen) light += color;
    if (i < 32u) {
      checked.cars |= 1u << i;
      if (seen) checked.cars_seen |= 1u << i;
    }
  }
  return light;
}
vec3 car_lights_on(vec3 position, vec3 normal, float width) {
  Checked unused = kNoneChecked;
  return car_lights_on(position, normal, width, unused);
}

struct Hit {
  bool there;
  float distance;
  vec3 color;     // linear with the frame's own, not clamped
  vec3 added;     // what of it the cars' own lights add to the course
  vec3 surface;   // its color with a light of 1 on it
  vec3 normal;    // facing the ray
  uint geometry;  // in `geometries`
  vec3 face;      // the triangle's own normal
  bool car;
  uint instance;  // in the scene
  vec3 around;    // what of `color` is ambient_flat's
};

// The nearest hit along a ray, shaded. `spread`: the ray's cone's growth a
// unit of distance (a pixel's angle), `width` its width at the start.
Hit trace(vec3 origin, vec3 direction, float nearest, float farthest, uint mask, float width,
          float spread) {
  Hit hit = Hit(false, farthest, vec3(0.0), vec3(0.0), vec3(0.0), vec3(0.0), 0u, vec3(0.0), false, 0u, vec3(0.0));
  rayQueryEXT query;
  rayQueryInitializeEXT(query, scene, gl_RayFlagsCullBackFacingTrianglesEXT, mask, origin, nearest, direction,
                        farthest);
  for (int i = 0; i < kMaxCandidates && rayQueryProceedEXT(query); i++) {
    if (rayQueryGetIntersectionTypeEXT(query, false) !=
        gl_RayQueryCandidateIntersectionTriangleEXT) continue;
    Geometry g = geometries[rayQueryGetIntersectionInstanceCustomIndexEXT(query, false) +
                            rayQueryGetIntersectionGeometryIndexEXT(query, false)];
    Surface s = surface(g, rayQueryGetIntersectionPrimitiveIndexEXT(query, false),
                        rayQueryGetIntersectionBarycentricsEXT(query, false),
                        rayQueryGetIntersectionObjectToWorldEXT(query, false),
                        width + spread * rayQueryGetIntersectionTEXT(query, false));
    if (alpha_passes(g, s.alpha)) rayQueryConfirmIntersectionEXT(query);
  }
  if (rayQueryGetIntersectionTypeEXT(query, true) !=
      gl_RayQueryCommittedIntersectionTriangleEXT) return hit;
  hit.there = true;
  hit.distance = rayQueryGetIntersectionTEXT(query, true);
  hit.geometry = rayQueryGetIntersectionInstanceCustomIndexEXT(query, true) +
                 rayQueryGetIntersectionGeometryIndexEXT(query, true);
  hit.instance = rayQueryGetIntersectionInstanceIdEXT(query, true);
  Geometry g = geometries[hit.geometry];
  hit.car = (g.flags & kCar) != 0u;
  mat4x3 to_world = rayQueryGetIntersectionObjectToWorldEXT(query, true);
  Surface s = surface(g, rayQueryGetIntersectionPrimitiveIndexEXT(query, true),
                      rayQueryGetIntersectionBarycentricsEXT(query, true), to_world,
                      width + spread * hit.distance);
  hit.face = s.face;
  vec3 position = origin + direction * hit.distance;
  vec3 normal = mat3(to_world) * s.normal;
  float size = dot(normal, normal);
  normal = size > 0.0 ? normal * inversesqrt(size) : vec3(0.0);
  hit.normal = size > 0.0 ? normal : s.face;
  if (dot(hit.normal, direction) > 0.0) hit.normal = -hit.normal;
  uint has = g.variant;
  if (hit.car) {
    hit.surface = (has & kUnlit) != 0u ? vec3(0.0) : s.color * s.light * g.ambient_diffuse.w;
    if ((has & kUnlit) != 0u) {
      hit.color = s.color * s.light;
      return hit;
    }
    bool two_sided = (has & kTwoSided) != 0u;
    vec3 light = vec3(0.0);
    if ((has & kDirectional) != 0u && !cars_ambient()) {
      for (uint i = 0u; i < 3u; i++) {
        float facing = dot(normal, lights[g.lights + i].xyz);
        light += lights[g.lights + 36u + i].rgb * (two_sided ? abs(facing) : max(facing, 0.0));
      }
    }
    light += point_lights(g.lights, position, normal, two_sided ? 2 : 4, false, two_sided, -1);
    if (cars_ambient()) hit.around = s.color * s.light * ambient_flat(hit.normal);
    hit.color = s.color * s.light *
                ((cars_ambient() ? ambient_flat(hit.normal) : lights[g.lights + 35u].rgb) +
                 g.ambient_diffuse.rgb + light * g.ambient_diffuse.w);
    return hit;
  }
  vec3 shade = (has & kColor) != 0u ? s.light : vec3(1.0);
  if ((has & (kPointLit | kColor)) == (kPointLit | kColor)) {
    vec3 lit = point_lights(g.lights, position, normal, 4, true, false,
                            (g.flags & kMasked) != 0u ? int(g.offsets23.x) : -1);
    hit.added = course_color(has, s, shade + lit) - course_color(has, s, shade);
  }
  if ((g.flags & kGlowing) != 0u) {
    hit.added += glow(g.lights, int(g.offsets23.y), position, normal);
  }
  if ((g.flags & kSky) != 0u) {
    hit.color = course_color(has, s, shade);
    hit.surface = vec3(0.0);
    return hit;
  }
  if (course_traced()) {
    // Lit by lamps_on, by whoever asked: here only what takes no light, and
    // the vertices' light that's kept.
    bool sign = lights[3].w != 0.0 && shines(s.light);
    if ((has & kColor) != 0u && !sign) shade = s.light * lights[2].x;
    hit.added = vec3(0.0);
    hit.color = course_color(has, s, shade);
    hit.surface = sign ? vec3(0.0) : course_color(has, s, vec3(1.0)) - course_color(has, s, vec3(0.0));
    hit.around = hit.surface * ambient_flat(hit.normal);
    hit.color += hit.around;
    return hit;
  }
  hit.color = course_color(has, s, shade) + hit.added;
  hit.surface = course_color(has, s, vec3(1.0));
  return hit;
}

// The lamps' and the cars' lights on what a bounce's ray hits, each with its shadow. `cheap`
// (--rt_cheap_bounce, --rt_cheap_reflections): one shadow ray, to the one
// that lights it most, stands for all of them. The neon has its own: without them it shone
// through its car onto the road beside it, and from there on the fences. (Not the signs'.)
#ifdef RANDOM_LAMP
vec3 random_lamp(vec3 position, vec3 normal, bool cars);
#endif
vec3 bounce_light(vec3 position, vec3 normal, bool cheap) {
#ifdef RANDOM_LAMP
  if (!cheap && lights[7].w < 0.0) return random_lamp(position, normal, true) + neon_light(position, normal, 0xFEu, true);
#endif
  if (!cheap) {
    return lamps_on(position, normal, 1) + car_lights_on(position, normal, 0.0) +
           neon_light(position, normal, 0xFEu, true);
  }
  vec3 light = vec3(0.0), direction = vec3(0.0);
  float most = 0.0, away = 0.0;
  uint first = uint(lights[1].z), grid = uint(lights[2].w);
  uvec2 list = in_grid(grid, position);
  for (uint n = list.x; n < list.y; n++) {
    uint i = of_grid(grid, n);
    vec3 to_lamp = lights[first + 2u * i].xyz - position;
    float distance2 = dot(to_lamp, to_lamp);
    if (distance2 >= (lights[first + 2u * i].w > 0.0 ? kTunnelReach2 : kLampReach2)) continue;
    float distance = sqrt(distance2);
    vec3 color = lights[first + 2u * i + 1u].rgb * lamp_strength(to_lamp) * max(dot(normal, to_lamp) / distance, 0.0);
    light += color;
    if (color.g > most) {
      most = color.g;
      direction = to_lamp / distance;
      away = distance - kLampShort;
    }
  }
  for (uint i = 0u; i < car_lights(); i++) {
    CarLight l = car_light(i, position);
    vec3 color = l.color * max(dot(normal, l.direction), 0.0);
    light += color;
    float size = max(color.r, color.g);
    if (size > most) {
      most = size;
      direction = l.direction;
      away = l.distance - kCarLightShort;
    }
  }
  if (most < 0.002 || !lit_by(position, direction, 0.02, away, 0.0, 0xFFu)) light = vec3(0.0);
  return light + neon_light(position, normal, 0xFEu, true);
}

#ifdef RANDOM_LAMP
// --rt_random_lamp (lights[7].w and lights[7].y below 0; the denoiser's rays only): one of the lamps, and with
// `cars` the cars' lights, picked by how much each would light the place with no shadow, stands for
// all of them with its own shadow ray. Right on average, whichever is hidden.
uint lamp_seed = 0u;  // (whoever calls sets it: the same for the pixels that take last frame's rays again)
uint hash(uint v);
float unit(uint v);
// Whether this one takes the place of the one picked so far. `r`: used again for the next.
bool picks(float bright, inout float all, inout float r) {
  all += bright;
  float share = bright / all;
  if (r < share) {
    r /= share;
    return true;
  }
  r = (r - share) / max(1.0 - share, 1e-6);
  return false;
}
vec3 random_lamp(vec3 position, vec3 normal, bool cars) {
  lamp_seed = hash(lamp_seed + 0x9e3779b9u);
  float r = unit(lamp_seed), all = 0.0, away = 0.0, nearest = 0.0, bright = 1.0;
  vec3 light = vec3(0.0), color = vec3(0.0), direction = vec3(0.0);
  uint first = uint(lights[1].z), grid = uint(lights[2].w);
  uvec2 list = in_grid(grid, position);
  for (uint n = list.x; n < list.y; n++) {
    uint i = of_grid(grid, n);
    vec3 to_lamp = lights[first + 2u * i].xyz - position;
    float distance2 = dot(to_lamp, to_lamp);
    bool tunnel = lights[first + 2u * i].w > 0.0;
    if (distance2 >= (tunnel ? kTunnelReach2 : kLampReach2)) continue;
    if (tunnel && lights[4].z <= 0.0) {  // (as lamps_on)
      float left = 1.0 - distance2 / kTunnelReach2;
      light += lights[first + 2u * i + 1u].rgb * kTunnelBounce * left * left / (distance2 + kLampNear2) *
               smoothstep(-0.5, 0.0, dot(normal, to_lamp) * inversesqrt(max(distance2, 1e-4)));
    }
    float distance = sqrt(distance2);
    vec3 one = lights[first + 2u * i + 1u].rgb * lamp_strength(to_lamp) * max(dot(normal, to_lamp) / distance, 0.0);
    float most = max(one.r, max(one.g, one.b));
    if (most < 0.002 || !picks(most, all, r)) continue;
    color = one;
    bright = most;
    direction = to_lamp / distance;
    away = distance - kLampShort;
    nearest = 0.0;
  }
  if (cars) {
    for (uint i = 0u; i < car_lights(); i++) {
      CarLight l = car_light(i, position);
      vec3 one = l.color * max(dot(normal, l.direction), 0.0);
      float most = max(one.r, max(one.g, one.b));
      if (most < 0.002 || !picks(most, all, r)) continue;
      color = one;
      bright = most;
      direction = l.direction;
      away = l.distance - kCarLightShort;
      nearest = 0.02;
    }
  }
  if (all > 0.0 && lit_by(position, direction, nearest, away, 0.0, 0xFFu)) light += color * (all / bright);
  return light;
}
#endif

const float kAmbientReach = 6.0, kBounceReach = 30.0;
// Two directions across `normal` that turn smoothly with it, so no line shows on a curve.
void across(vec3 normal, out vec3 side, out vec3 up) {
  float a = 1.0 / max(1.0 + normal.y, 1e-3);
  side = normalize(vec3(1.0 - normal.x * normal.x * a, -normal.x, -normal.x * normal.z * a));
  up = cross(normal, side);
}
uint hash(uint v) {
  v = v * 747796405u + 2891336453u;
  v = ((v >> ((v >> 28u) + 4u)) ^ v) * 277803737u;
  return (v >> 22u) ^ v;
}
float unit(uint v) { return float(v >> 8u) / 16777216.0; }
// What comes along one ray: the light from around if nothing's near in its way, and what that
// gives back of the light on it (--rt_bounce, lights[4].z; 0: it's dark). With more bounces
// (--rt_bounces, lights[6].w) a ray goes on from there, one way by `seed`, in place of the flat
// light from around, which is what the last takes for all the light that's left.
// `open`: how far it is to what's in the ray's way, 1 from kShadowReach on.
const float kShadowReach = 3.0;
vec3 ambient_ray(vec3 position, vec3 ray, vec3 sky, float spread, uint seed, out float open) {
  vec3 light = vec3(0.0), left = vec3(1.0);
  open = 1.0;
  int bounces = lights[4].z > 0.0 ? int(lights[6].w) : 0;
  for (int i = 0; i < bounces; i++) {
    Hit hit = trace(position, ray, 0.0, kBounceReach, 0xFFu, 0.0, spread);
    if (!hit.there) break;
    if (i == 0) open = min(hit.distance / kShadowReach, 1.0);
    if (max(hit.surface.r, max(hit.surface.g, hit.surface.b)) <= 0.0) {
      // A sign takes no light. It lights what's near by itself (signs_on), but not what a
      // bounce lands on, so from there on it's seen. (Not the cars' lamps: bounce_light's.)
      return i > 0 && !hit.car ? light + left * min(hit.color, vec3(1.0)) : light;
    }
    vec3 at = position + ray * hit.distance + hit.normal * 0.02;
    bool last = i == bounces - 1;
    light += left * lights[4].z * (clamp(hit.color - (last ? vec3(0.0) : hit.around), 0.0, 1.0) +
                                   hit.surface * bounce_light(at, hit.normal, lights[7].w > 0.0));
    left *= min(hit.surface, vec3(1.0)) * lights[4].z;
    if (last || max(left.r, max(left.g, left.b)) < 0.01) return light;
    vec3 side, up;
    across(hit.normal, side, up);
    seed = hash(seed);
    float r = unit(seed);
    seed = hash(seed);
    float turn = unit(seed) * 6.28318531;
    ray = sqrt(r) * (cos(turn) * side + sin(turn) * up) + sqrt(1.0 - r) * hit.normal;
    position = at;
    spread = 0.5;
  }
  // (`trace` doesn't see the backs of things: this does.)
  if (lit_by(position, ray, 0.0, kAmbientReach, 0.0, 0xFFu)) return light + left * from_around(sky, ray);
  // (Only --rt_ambient_shadows asks how far, where it isn't 100%.)
  if (lights[8].x != 1.0 && left == vec3(1.0)) open = lit_by(position, ray, 0.0, kShadowReach, 0.0, 0xFFu) ? 1.0 : 0.3;
  return light;
}
// The light from all around and the bounced light with no denoiser: `rays` of them spread by the
// cosine, the same for every pixel (no noise). `far` 1: too far away for that to be seen, no rays.
vec3 ambient_on(vec3 position, vec3 normal, float far, int rays, out float open) {
  open = 1.0;
  if (lights[4].x <= 0.0 && lights[4].z <= 0.0) return vec3(0.0);
  vec3 whole = ambient_flat(normal);
  if (far >= 1.0 || rays <= 0) return whole;
  vec3 sky = sky_color(), side, up, light = vec3(0.0);
  across(normal, side, up);
  float opens = 0.0, one;
  for (int i = 0; i < rays; i++) {
    float r2 = (float(i) + 0.5) / float(rays), turn = float(i) * 2.39996323;
    vec3 ray = sqrt(r2) * (cos(turn) * side + sin(turn) * up) + sqrt(1.0 - r2) * normal;
    light += ambient_ray(position, ray, sky, 1.0 / sqrt(float(rays)), hash(uint(i)), one);
    opens += one;
  }
  open = mix(opens / float(rays), 1.0, far);
  return mix(light / float(rays), whole, far);
}

// The road's reflections, of what rays can hit: how rough it is, how far from the eye they show,
// and what's road: level, and the course's.
const float kRoadFar = 200.0, kSeenFar = 20000.0;
bool road_reflects(vec3 face, float eye_distance) {
  return lights[7].z > 0.0 && face.y > 0.85 && eye_distance < kRoadFar;
}
// A ray off one of the little faces its roughness is made of (GGX's without its farthest fifth),
// by two numbers from 0 to 1. False: it goes into the road.
bool road_ray(vec3 normal, vec3 to_eye, vec2 r, out vec3 ray) {
  vec3 along = normalize(to_eye - normal * dot(to_eye, normal) + vec3(1e-5, 0.0, 0.0));
  float u = 0.8 * r.x, turn = r.y * 6.28318531;
  vec3 tilted = normalize(normal + kRoadRough * sqrt(u / (1.0 - u)) * (cos(turn) * along + sin(turn) * cross(normal, along)));
  ray = 2.0 * dot(to_eye, tilted) * tilted - to_eye;
  return dot(ray, normal) > 0.005;
}
// The light on what a reflection's ray hits: each lamp's and sign's with its shadow, or with
// --rt_cheap_reflections the bounced light's way.
vec3 light_on_seen(vec3 at, vec3 normal) {
  if (lights[7].y > 0.0) return bounce_light(at, normal, true);
#ifdef RANDOM_LAMP
  if (lights[7].y < 0.0) return random_lamp(at, normal, false) + signs_on(at, normal, 0.0);
#endif
  return lamps_on(at, normal, 1) + signs_on(at, normal, 0.0);
}
vec3 road_seen(vec3 position, vec3 ray, out float distance) {
  Hit hit = trace(position, ray, 0.02, kSeenFar, 0xFFu, 0.0, 0.5 * kRoadRough);
  distance = hit.distance;
  if (!hit.there) return vec3(0.0);
  vec3 color = hit.color;
  if (max(hit.surface.r, max(hit.surface.g, hit.surface.b)) > 0.0) {
    color += hit.surface * light_on_seen(position + ray * hit.distance + hit.normal * 0.02, hit.normal);
  }
  return clamp(color, 0.0, 1.0);
}

// The denoiser's (denoise.comp), its numbers from slot lights[7].x: 0 to 3 the camera's clip space
// to the world, 4 its eye, 5 to 13 the last frame's camera's (the world to its clip space, back,
// its eye), 14 the frame, whether the last one's light is there, the cars' first instance and
// the result's number in `images`, 15 the size, the cars' moves' first slot and count.
// (By a point at the far distance, depth 0: one near the eye, 2 cm in a parking area, is lost
// in the rounding of places kilometers from the world's middle.)
vec3 camera_ray(vec2 pixel) {
  uint n = uint(lights[7].x);
  vec2 at = pixel / lights[n + 15u].xy * 2.0 - 1.0;  // (the game's clip space has y up)
  vec4 p = mat4(lights[n], lights[n + 1u], lights[n + 2u], lights[n + 3u]) * vec4(at.x, -at.y, 0.0, 1.0);
  return normalize(p.xyz / p.w - lights[n + 4u].xyz);
}
// The denoiser's light at the pixel drawn, from the pixels around `at` that show this surface, and
// their normal. `layer`: 0 the light from around, 2 the road's reflections, 3 how open it is. False with none (what
// the rays' scene lacks).
bool denoised(vec2 at, vec3 position, vec3 normal, int layer, out vec3 light_here, out vec3 facing) {
  uint n = uint(lights[7].x), picture = uint(lights[n + 14u].w);
  ivec2 size = ivec2(lights[n + 15u].xy), middle = ivec2(at);
  vec3 sum = vec3(0.0);
  facing = light_here = vec3(0.0);
  float total = 0.0;
  // Else what's nearly this surface: a badge or a sticker takes the light of what it's on.
  vec3 near_sum = vec3(0.0), near_facing = vec3(0.0);
  float near_total = 0.0;
  const ivec2 kAround[5] = ivec2[](ivec2(0), ivec2(1, 0), ivec2(-1, 0), ivec2(0, 1), ivec2(0, -1));
  for (int i = 0; i < 5; i++) {
    ivec2 p = middle + kAround[i];
    if (any(lessThan(p, ivec2(0))) || any(greaterThanEqual(p, size))) continue;
    vec4 light = texelFetch(images[picture], ivec3(p, 0), 0);
    if (light.a <= 0.0) continue;
    vec3 there = texelFetch(images[picture], ivec3(p, 1), 0).xyz;
    vec3 place = lights[n + 4u].xyz + camera_ray(vec2(p) + 0.5) * light.a;
    float off = abs(dot(place - position, there));
    if (off > 0.25 + 0.03 * light.a) continue;
    float w = pow(max(dot(there, normal), 0.0), 4.0) * (i == 0 ? 1.0 : 0.05);
    bool near = off > 0.06 + 0.01 * light.a || w < 0.01;
    if (near) w = max(dot(there, normal) + 0.3, 0.0) * (i == 0 ? 1.0 : 0.05);
    if (layer != 0) {
      light = texelFetch(images[picture], ivec3(p, layer), 0);
      if (light.a <= 0.0) continue;
    }
    if (near) {
      near_sum += light.rgb * w;
      near_facing += there * w;
      near_total += w;
      continue;
    }
    sum += light.rgb * w;
    facing += there * w;
    total += w;
    if (i == 0 && w > 0.5) break;
  }
  if (total < 0.01) {
    if (near_total < 0.01) return false;
    sum = near_sum;
    facing = near_facing;
    total = near_total;
  }
  light_here = sum / total;
  facing = normalize(facing);
  return true;
}
// --rt_ambient_shadows: the light from around on a pixel, darker the more closed in it is (`open`,
// 1 with nothing near), however much bounces there; or below 1 with what's kept out of it given back.
vec3 ambient_shadowed(vec3 light, vec3 whole, float open) {
  float strength = lights[8].x;
  if (strength >= 1.0) return light * pow(clamp(open, 0.05, 1.0), strength - 1.0);
  return light + whole * (1.0 - clamp(open, 0.0, 1.0)) * (1.0 - strength);
}
// The light from around at the pixel drawn: the denoiser's, or by rays from here.
vec3 ambient_here(vec2 at, vec3 position, vec3 normal, float far, int rays) {
  vec3 light, facing;
  if (lights[7].x <= 0.0 || !denoised(at, position, normal, 0, light, facing)) {
    float open;
    light = ambient_on(position, normal, far, lights[7].x <= 0.0 ? rays : min(rays, 4), open);
    return ambient_shadowed(light, ambient_flat(normal), open);
  }
  // (Its normal is the shape's: what the pixel's own, from its bump map, changes.)
  vec3 own = ambient_flat(normal), shape = ambient_flat(facing);
  if (lights[8].x != 1.0) {
    vec3 open, unused;
    if (denoised(at, position, normal, 3, open, unused)) light = ambient_shadowed(light, shape, open.x);
  }
  return light * clamp(own / max(shape, vec3(1e-4)), vec3(0.5), vec3(2.0));
}
