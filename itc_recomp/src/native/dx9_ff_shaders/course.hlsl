// The course (draws/course.h): one or two textures, shaded by the vertex color
// and, for the lit kinds, the four spot lights worked out at the vertices. No
// environment cube, highlights, bump, shadows or projected images.
//
// Defines: TWO_TEXTURES, DETAIL_BLEND (else added), SHADE_BASE, SHADE_DETAIL,
// SHADE_RESULT, VERTEX_ALPHA, HAS_COLOR (course.h's variant bits), LIT, FOG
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
  float4 shade : COLOR0;    // half the shade (doubled in the pixel shader)
  float4 factors : COLOR1;  // rgb the base texture's factor, a the detail's
  float2 uv0 : TEXCOORD0;
#ifdef TWO_TEXTURES
  float2 uv1 : TEXCOORD1;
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
  o.factors = 1;
  o.uv0 = 0;
#else
#ifdef LIT
  color.rgb += spot_lights(v.position.xyz, normalize(v.normal.xyz), b2_3, b2_11, b2_19, b2_27,
                           b2_42);
#endif
#ifndef HAS_COLOR
  color.rgb = 1;
#endif
#ifndef VERTEX_ALPHA
  color.a = 1;
#endif
  o.shade = float4(color.rgb * 0.5, color.a);
  o.factors = b3_5[0].xxxy;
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

float4 main(float4 shade : COLOR0, float4 factors : COLOR1, float2 uv0 : TEXCOORD0
#ifdef TWO_TEXTURES
            , float2 uv1 : TEXCOORD1
#endif
            ) : COLOR {
#ifdef FOG
  return shade;
#else
  float4 base = tex2D(base_texture, uv0);
  float4 o;
  o.rgb = base.rgb * factors.rgb;
#ifdef SHADE_BASE
  o.rgb = 2 * o.rgb * shade.rgb;
#endif
#ifdef TWO_TEXTURES
  float4 detail = tex2D(detail_texture, uv1);
  float3 detail_color = detail.rgb * factors.a;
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
