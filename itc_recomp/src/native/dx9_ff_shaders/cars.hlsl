// The cars (draws/cars/car.h): a color texture or two, lit at the vertices by
// the three directional lights and the four spot lights, with a highlight of the
// first directional light. No reflections, normal, specular or shadow maps.
//
// Defines: UNLIT; STAGE0_UV, STAGE1_UV (uv0, uv1, uv2: the coordinates each
// texture reads); LAYERS (0 no texture, 1 one, 2 the second blended over the
// first); TX1_OVER, BASE_COLOR, BASE_COLOR_OVER, BASE_ALPHA, SPECULAR,
// TWO_SIDED, HAS_DLightDir, HAS_PntLightPos (native/glsl/scene/cars/lit.frag's);
// ALPHA_SCALE and ALPHA_SCALE1 (the slot 5 component scaling each texture's
// alpha).

#ifdef VERTEX
float4 b1_0[8] : register(c0);    // world-view-projection's rows, then the world's
float4 b3_0[9] : register(c8);    // the material
float4 b0_40[7] : register(c17);  // ambient, then the directional lights' colors, highlights
float4 b0_4[4] : register(c24);   // the eye, then the directional lights' directions
float4 b0_8[4] : register(c28);   // the spot lights: positions
float4 b0_16[4] : register(c32);  // falloffs
float4 b0_24[4] : register(c36);  // directions
float4 b0_32[4] : register(c40);  // cones
float4 b0_47[4] : register(c44);  // colors

struct Input {
  float4 position : TEXCOORD0;
  float4 normal : TEXCOORD1;
  float4 color : TEXCOORD3;
  float4 uv0 : TEXCOORD4;
  float4 uv1 : TEXCOORD5;
  float4 uv2 : TEXCOORD6;
};
struct Output {
  float4 position : POSITION;
  float4 light : COLOR0;      // half the light times the vertex color
  float4 highlight : COLOR1;  // a: the scale of the last texture's alpha
#if LAYERS > 0
  float2 uv0 : TEXCOORD0;
#endif
#if LAYERS > 1
  float2 uv1 : TEXCOORD1;
#endif
};

Output main(Input v) {
  Output o;
  float4 position = float4(v.position.xyz, 1);
  o.position = fixed_position(mul(position, rows(b1_0[0], b1_0[1], b1_0[2], b1_0[3])));
  float4 color = v.color * b3_0[0];
  float3 highlight = 0;
#ifdef UNLIT
  color.rgb *= 0.5;
#else
  float3 world = mul(position, rows(b1_0[4], b1_0[5], b1_0[6], b1_0[7])).xyz;
  float3 normal = normalize(mul(v.normal.xyz, float3x3(b1_0[4].xyz, b1_0[5].xyz, b1_0[6].xyz)));
  float3 diffuse = 0;
#ifdef HAS_DLightDir
  float3 facing = mul(float3x3(b0_4[1].xyz, b0_4[2].xyz, b0_4[3].xyz), normal);
#ifdef TWO_SIDED
  facing = abs(facing);
#else
  facing = max(facing, 0);
#endif
  diffuse += b0_40[1].rgb * facing.x + b0_40[2].rgb * facing.y + b0_40[3].rgb * facing.z;
#ifdef SPECULAR
  float3 to_eye = normalize(b0_4[0].xyz - world);
  float3 reflected = 2 * dot(to_eye, normal) * normal - to_eye;
  highlight = b0_40[4].rgb * b3_0[4].rgb *
              lit(1, dot(reflected, b0_4[1].xyz), b3_0[2].x).z;
#endif
#endif
#ifdef HAS_PntLightPos
  diffuse += spot_lights(world, normal, b0_8, b0_16, b0_24, b0_32, b0_47, 0);
#endif
  color.rgb *= (b0_40[0].rgb + b3_0[3].rgb + diffuse * b3_0[3].w) * 0.5;
#endif
#ifdef BASE_ALPHA
  color.a *= b3_0[1].a;
#elif defined(ALPHA_SCALE) && LAYERS == 1 && !defined(BASE_COLOR)
  color.a *= b3_0[5].ALPHA_SCALE;
#endif
  o.light = color;
#if defined(ALPHA_SCALE1) && LAYERS > 1
  o.highlight = float4(highlight, b3_0[5].ALPHA_SCALE1);
#elif defined(ALPHA_SCALE)
  o.highlight = float4(highlight, b3_0[5].ALPHA_SCALE);
#else
  o.highlight = float4(highlight, 1);
#endif
#if LAYERS > 0
  float2 uv0 = v.uv0.xy + b3_0[7].xy;
  float2 uv1 = v.uv1.xy + b3_0[7].zw;
  float2 uv2 = v.uv2.xy + b3_0[8].xy;
  o.uv0 = STAGE0_UV;
#if LAYERS > 1
  o.uv1 = STAGE1_UV;
#endif
#endif
  return o;
}
#endif

#ifdef PIXEL
sampler2D texture0 : register(s0);
sampler2D texture1 : register(s1);
#ifdef BASE_COLOR
float4 b3_1[1] : register(c0);
#endif

float4 main(float4 light : COLOR0, float4 highlight : COLOR1
#if LAYERS > 0
            , float2 uv0 : TEXCOORD0
#endif
#if LAYERS > 1
            , float2 uv1 : TEXCOORD1
#endif
            ) : COLOR {
  float4 o;
#if LAYERS == 0
  o = float4(2 * light.rgb, light.a);
#elif LAYERS == 1
  float4 surface = tex2D(texture0, uv0);
#ifdef BASE_COLOR
  float over = surface.a * highlight.a;
#ifdef BASE_COLOR_OVER
  o.rgb = lerp(surface.rgb, b3_1[0].rgb, over);
#else
  o.rgb = lerp(b3_1[0].rgb, surface.rgb, over);
#endif
#ifdef BASE_ALPHA
  o.a = light.a;
#else
  o.a = lerp(over, 1, b3_1[0].a) * light.a;
#endif
  o.rgb = 2 * o.rgb * light.rgb;
#else
  o = float4(2 * surface.rgb * light.rgb, surface.a * light.a);
#endif
#else
  float4 base = tex2D(texture0, uv0);
  float4 detail = tex2D(texture1, uv1);
  float over = detail.a * highlight.a;
  o.rgb = lerp(base.rgb, detail.rgb, over);
  o.rgb = 2 * o.rgb * light.rgb;
#ifdef TX1_OVER
  o.a = lerp(light.a, 1, over);
#else
  o.a = lerp(base.a, 1, over) * light.a;
#endif
#endif
#ifdef SPECULAR
  o.rgb += highlight.rgb;
#endif
  return o;
}
#endif
