// The backend's own passes: a triangle over the target, and copies.
//
// Defines: COPY (as it is), MATRIX (rows c0-c2 of the red, green and blue out
// by the red, green and blue in; c3 the rgb added, its a the alpha added; c4.a
// the alpha's factor), CHANNEL (one channel, dot(rgb, c0), or the alpha with
// FROM_ALPHA, times c1 plus c2), CLEAR (c0), MOVIE.

#ifdef VERTEX
float4 half_pixel : register(c92);  // xy: -1 / width, 1 / height
float4 source : register(c93);      // xy the source's corner, zw its size (0-1)
void main(float2 corner : TEXCOORD0, out float4 position : POSITION, out float2 uv0 : TEXCOORD0,
          out float2 uv1 : TEXCOORD1, out float2 uv2 : TEXCOORD2) {
  position = float4(corner.x * 2 - 1 + half_pixel.x, 1 - corner.y * 2 + half_pixel.y, 0, 1);
  uv0 = uv1 = uv2 = source.xy + corner * source.zw;
}
#endif

#ifdef PIXEL
sampler2D texture0 : register(s0);
sampler2D texture1 : register(s1);
sampler2D texture2 : register(s2);
float4 c[5] : register(c0);

#ifdef CLEAR
float4 main() : COLOR { return c[0]; }
#endif
#ifdef COPY
float4 main(float2 uv : TEXCOORD0) : COLOR { return tex2D(texture0, uv); }
#endif
#ifdef MATRIX
float4 main(float2 uv : TEXCOORD0) : COLOR {
  float4 texel = tex2D(texture0, uv);
  float3 color = dot(texel.rgb, c[0].rgb) * float3(1, 0, 0);
  color += dot(texel.rgb, c[1].rgb) * float3(0, 1, 0);
  color += dot(texel.rgb, c[2].rgb) * float3(0, 0, 1);
  return float4(color + c[3].rgb, texel.a * c[4].a + c[3].a);
}
#endif
#ifdef CHANNEL
float4 main(float2 uv : TEXCOORD0) : COLOR {
  float4 texel = tex2D(texture0, uv);
#ifdef FROM_ALPHA
  return texel.a * c[1] + c[2];
#else
  return dot(texel.rgb, c[0].rgb) * c[1] + c[2];
#endif
}
#endif
#ifdef MOVIE
// BT.709 from three planes (y, u, v), worked out at half size. The weights are
// constants the backend sets: written here, the compiler works each component out
// alone, past ps_1_1's eight instructions.
float4 main(float2 uv0 : TEXCOORD0, float2 uv1 : TEXCOORD1, float2 uv2 : TEXCOORD2) : COLOR {
  float4 color = (tex2D(texture2, uv2) - 0.5) * c[0];
  color = (tex2D(texture1, uv1) - 0.5) * c[1] + color;
  color = color + c[2];
  color.rgb = 2 * (tex2D(texture0, uv0).rgb * c[3].rgb + color.rgb);
  color.a = c[3].a;
  return color;
}
#endif
#endif
