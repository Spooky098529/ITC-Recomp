// The flat things: the UI (draws/ui/ui.h), the sprites and light glows
// (draws/sprites/sprites.h) and the screen rectangles (draws/post/post.h).
//
// Defines: UI, SPRITE, BILLBOARD or RECT (PIXEL_CENTER: its primitive drawer's
// half pixel); TEXTURED, FONT_CHANNEL (float4 picking one), VERTEX_COLOR_ONLY.

#ifdef VERTEX
struct Output {
  float4 position : POSITION;
  float4 color : COLOR0;
  float2 uv : TEXCOORD0;
};

#ifdef UI
float4 b0_0[1] : register(c0);  // xy 2 / the screen's size, z the pixels' offset
Output main(float4 position : TEXCOORD0, float4 color : TEXCOORD1, float2 uv : TEXCOORD2) {
  Output o;
  float2 at = (position.xy - b0_0[0].z) * b0_0[0].xy - 1;
#ifdef FLAT_Z
  float z = 0;
#else
  float z = position.z;
#endif
  o.position = fixed_position(float4(at.x, -at.y, z, 1));
  o.color = color;  // a D3DCOLOR
  o.uv = uv;
  return o;
}
#endif

#ifdef SPRITE
float4 b0_0[4] : register(c0);
Output main(float3 position : TEXCOORD0, float4 color : TEXCOORD1, float2 uv : TEXCOORD2) {
  Output o;
  o.position = fixed_position(
      mul(float4(position, 1), rows(b0_0[0], b0_0[1], b0_0[2], b0_0[3])));
  o.color = color;
  o.uv = uv;
  return o;
}
#endif

#ifdef BILLBOARD
// A light's camera-facing quad: the backend repeats each light for its six
// vertices with the corner's signs (Backend::Expanded), as there's no
// instancing. A light not drawn (no size, too far, behind) has a quad of no size.
float4 b0_0[4] : register(c0);
float4 b1_0[5] : register(c4);  // right, up, forward, eye (w the size scale), look (y distance^2)
Output main(float4 position : TEXCOORD0, float4 color : TEXCOORD1, float2 size : TEXCOORD2,
            float2 corner : TEXCOORD3) {
  Output o;
  float3 offset = b1_0[3].xyz - position.xyz;
  float shown = step(dot(offset, offset), b1_0[4].y) *
                step(0, -dot(b1_0[4].xz, offset.xz));
  float2 by = corner * size * (b1_0[3].w * shown);
  float3 at = position.xyz + b1_0[0].xyz * by.x + b1_0[1].xyz * by.y + b1_0[2].xyz;
  o.position = fixed_position(
      mul(float4(at, 1), rows(b0_0[0], b0_0[1], b0_0[2], b0_0[3])));
  o.color = color / 255;
  o.uv = corner * 0.5 + 0.5;
  return o;
}
#endif

#ifdef RECT
float4 b2_0[1] : register(c0);  // x: the texture's reader scale (0: as stored)
Output main(float4 position : TEXCOORD0, float4 color : TEXCOORD1, float2 uv : TEXCOORD2) {
  Output o;
  // Pixels, y down, from the middle of a viewport 8192 pixels wide.
#ifdef PIXEL_CENTER
  position = float4(position.xy - 0.5, position.z, 1);
#endif
  o.position = fixed_position(
      float4(position.x * (2.0 / 8192), position.y * (-2.0 / 8192), position.zw));
  float scale = abs(b2_0[0].x);
  scale += scale < 0.00001;
  o.color = float4(color.rgb * (scale * 0.5), color.a);
  o.uv = uv;
  return o;
}
#endif
#endif

#ifdef PIXEL
sampler2D picture : register(s0);

float4 main(float4 color : COLOR0, float2 uv : TEXCOORD0) : COLOR {
#ifdef VERTEX_COLOR_ONLY
  return color;
#elif defined(FONT_CHANNEL)
  float4 texel = tex2D(picture, uv);
#if FONT_CHANNEL == 3
  return float4(color.rgb, texel.a * color.a);
#elif FONT_CHANNEL == 2
  return float4(color.rgb, texel.b * color.a);
#elif FONT_CHANNEL == 1
  return float4(color.rgb, dot(texel.rgb, float3(0, 1, 0)) * color.a);
#else
  return float4(color.rgb, dot(texel.rgb, float3(1, 0, 0)) * color.a);
#endif
#elif defined(RECT)
  float4 texel = tex2D(picture, uv);
#ifdef VERTEX_ALPHA_ONLY
  return float4(2 * texel.rgb * color.rgb, color.a);
#else
  return float4(2 * texel.rgb * color.rgb, texel.a * color.a);
#endif
#else
  return tex2D(picture, uv) * color;
#endif
}
#endif
