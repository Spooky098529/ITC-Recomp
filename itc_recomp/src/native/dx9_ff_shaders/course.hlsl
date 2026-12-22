// The course (draws/course.h): one or two textures, shaded by the vertex color
// and, for the lit kinds, the spot lights. No environment cube, highlights, bump,
// shadows or projected images.
//
// The player's headlights (light 0) are two textures, so that they don't step from
// one of the road's large polygons to the next (Backend::MakeBeam bakes them):
//   the beam, projected from the car: sqrt(mask * cone * c), c the cosine between
//     the direction to the point and the beam's axis;
//   the reach, by the distance w along the axis and the light's height h over the
//     surface: sqrt(h / w / 1.6 * falloff).
// Their product squared is N.L * mask * cone * falloff / 1.6, as N.L = h / d and
// d = w / c. h is the same all over a flat polygon, w linear: nothing is lost
// between the vertices. The other lights are worked out at the vertices.
//
// Defines: TWO_TEXTURES, DETAIL_BLEND (else added), SHADE_BASE, SHADE_DETAIL,
// SHADE_RESULT, NO_FACTORS and NO_BASE_FACTOR (the textures' factors taken as 1, for
// ps_1_1's eight instructions), VERTEX_ALPHA, HAS_COLOR (course.h's variant bits), LIT, FOG
// (the minimap's map).

#ifdef VERTEX
float4 b0_0[4] : register(c0);   // the view-projection's rows
float4 b3_0[1] : register(c4);   // MatColorVS
float4 b3_5[1] : register(c5);   // the textures' factors (x, y)
float4 b3_8[1] : register(c6);   // the uv offsets
#ifdef FOG
float4 b0_9[1] : register(c7);   // near, far, 1 / (far - near)
float4 b3_6[1] : register(c8);   // the fog color; w the least of the fade
#endif
#ifdef LIT
float4 b2_3[4] : register(c7);    // positions
float4 b2_11[4] : register(c11);  // falloffs
float4 b2_19[4] : register(c15);  // directions
float4 b2_27[4] : register(c19);  // cones
float4 b2_42[4] : register(c23);  // colors
float4 b2_70[4] : register(c27);  // light 0's projection, its columns
#endif

struct Input {
  float4 position : TEXCOORD0;
#ifdef LIT
  float4 normal : TEXCOORD1;
#endif
  float4 color : TEXCOORD3;  // read as a D3DCOLOR: red and blue exchanged
  float2 uv0 : TEXCOORD4;
#ifdef TWO_TEXTURES
  float2 uv1 : TEXCOORD5;
#endif
};
struct Output {
  float4 position : POSITION;
  // Half the shade (doubled in the pixel shader). The textures' factors: unlit,
  // the base's in second.rgb and the detail's in second.a; lit, in the two
  // alphas (no lit kind has a vertex alpha), read there for free.
  float4 shade : COLOR0;
  float4 second : COLOR1;
  float2 uv0 : TEXCOORD0;
#ifdef TWO_TEXTURES
  float2 uv1 : TEXCOORD1;
#endif
#ifdef LIT
  float4 beam : BEAM_UV;       // divided by w by the texture stage
  float2 reach : REACH_UV;
#endif
};

Output main(Input v) {
  Output o;
  float4 clip = mul(v.position, rows(b0_0[0], b0_0[1], b0_0[2], b0_0[3]));
  o.position = fixed_position(clip);
  float4 color = v.color.bgra * b3_0[0];
#ifdef FOG
  float fade = min(max((b0_9[0].y - clip.w) * b0_9[0].z, b3_6[0].w), 1);
  o.shade = float4(lerp(b3_6[0].rgb, color.rgb, fade), color.a);
  o.second = 1;
  o.uv0 = 0;
#else
#ifdef LIT
  float3 normal = normalize(v.normal.xyz);
  color.a = b3_5[0].x;
  color.rgb += spot_lights(v.position.xyz, normal, b2_3, b2_11, b2_19, b2_27, b2_42, 1);
  float4 beam = v.position.x * b2_70[0] + v.position.y * b2_70[1] + v.position.z * b2_70[2] +
                b2_70[3];
  o.beam = float4(0.5 * (beam.w + beam.x), 0.5 * (beam.w - beam.y), 0, beam.w);
  // The table's axes: w to 150 units, h as h / (h + 4) (MakeBeam's too).
  float height = max(dot(normal, b2_3[0].xyz - v.position.xyz), 0);
  o.reach = float2(beam.w / 150, height / (height + 4));
#endif
#ifndef HAS_COLOR
  color.rgb = 1;
#endif
#if !defined(VERTEX_ALPHA) && !defined(LIT)
  color.a = 1;
#endif
  o.shade = float4(color.rgb * 0.5, color.a);
#ifdef LIT
  // Half the shade, the table's 1.6 and the pixel shader's x4: 0.5 * 1.6 / 4.
  o.second = float4(b2_42[0].rgb * 0.2, b3_5[0].y);
#else
  o.second = b3_5[0].xxxy;
#endif
  o.uv0 = v.uv0 + b3_8[0].xy;
#ifdef TWO_TEXTURES
  o.uv1 = v.uv1 + b3_8[0].zw;
#endif
#endif
  return o;
}
#endif

#ifdef PIXEL
sampler2D base_texture : register(s0);
sampler2D detail_texture : register(s1);
#ifdef LIT
sampler2D beam_texture : register(BEAM_SAMPLER);
sampler2D reach_texture : register(REACH_SAMPLER);
#endif

float4 main(float4 shade : COLOR0, float4 second : COLOR1, float2 uv0 : TEXCOORD0
#ifdef TWO_TEXTURES
            , float2 uv1 : TEXCOORD1
#endif
#ifdef LIT
            , float2 beam_uv : BEAM_UV, float2 reach_uv : REACH_UV
#endif
            ) : COLOR {
#ifdef FOG
  return shade;
#else
  float4 base = tex2D(base_texture, uv0);
  float4 o;
#ifdef LIT
  float3 light = tex2D(beam_texture, beam_uv).rgb * tex2D(reach_texture, reach_uv).rgb;
  light = 4 * light * light;
  shade.rgb = light * second.rgb + shade.rgb;
#endif
#if defined(NO_FACTORS) || defined(NO_BASE_FACTOR)
  o.rgb = base.rgb;
#elif defined(LIT)
  o.rgb = base.rgb * shade.a;
#else
  o.rgb = base.rgb * second.rgb;
#endif
#ifdef SHADE_BASE
  o.rgb = 2 * o.rgb * shade.rgb;
#endif
#ifdef TWO_TEXTURES
  float4 detail = tex2D(detail_texture, uv1);
#ifdef NO_FACTORS
  float3 detail_color = detail.rgb;
#else
  float3 detail_color = detail.rgb * second.a;
#endif
#ifdef SHADE_DETAIL
  detail_color = 2 * detail_color * shade.rgb;
#endif
#ifdef VERTEX_ALPHA
  float coverage = detail.a * shade.a;
#else
  float coverage = detail.a;
#endif
#ifdef DETAIL_BLEND
  o.rgb = lerp(o.rgb, detail_color, coverage);
#else
  o.rgb += detail_color * coverage;
#endif
  o.a = base.a + detail.a;
#elif defined(LIT)
  o.a = base.a;
#else
  o.a = base.a * shade.a;
#endif
#ifdef SHADE_RESULT
  o.rgb = 2 * o.rgb * shade.rgb;
#endif
  return o;
#endif
}
#endif
