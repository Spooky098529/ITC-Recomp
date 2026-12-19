// The 360 graphics library's device setters, dropped: our renderer draws
// from its own packets (src/draws/) and reads nothing of the device, so the
// render states, sampler states, bound textures, buffers, shaders, shader
// constants, viewport, scissor and render targets the game still sets go
// nowhere. Each entry does nothing and leaves r3 as it came (no caller reads
// a setter's r3). The two getters still called answer fixed values.

#include "guest.h"
#include "hooks/native_entry.h"

#include "display/display.h"

#define ITC_GRAPHICS_DROPPED(address) \
  ITC_NATIVE_ENTRY_ALWAYS(address) {}

ITC_GRAPHICS_DROPPED(822A18D8)  // Device::SetRenderState_ZEnable
ITC_GRAPHICS_DROPPED(822A1950)  // Device::SetRenderState_ZFunc
ITC_GRAPHICS_DROPPED(822A1920)  // Device::SetRenderState_ZWriteEnable
ITC_GRAPHICS_DROPPED(822A1290)  // Device::SetRenderState_FillMode
ITC_GRAPHICS_DROPPED(822A1260)  // Device::SetRenderState_CullMode
ITC_GRAPHICS_DROPPED(822A1300)  // Device::SetRenderState_AlphaBlendEnable
ITC_GRAPHICS_DROPPED(822A1690)  // Device::SetRenderState_SeparateAlphaBlendEnable
ITC_GRAPHICS_DROPPED(822A17C0)  // Device::SetRenderState_BlendFactor
ITC_GRAPHICS_DROPPED(822A1420)  // Device::SetRenderState_SrcBlend
ITC_GRAPHICS_DROPPED(822A14B0)  // Device::SetRenderState_DestBlend
ITC_GRAPHICS_DROPPED(822A1390)  // Device::SetRenderState_BlendOp
ITC_GRAPHICS_DROPPED(822A15B0)  // Device::SetRenderState_SrcBlendAlpha
ITC_GRAPHICS_DROPPED(822A1620)  // Device::SetRenderState_DestBlendAlpha
ITC_GRAPHICS_DROPPED(822A1540)  // Device::SetRenderState_BlendOpAlpha
ITC_GRAPHICS_DROPPED(822A12C0)  // Device::SetRenderState_AlphaTestEnable
ITC_GRAPHICS_DROPPED(822A1728)  // Device::SetRenderState_AlphaRef
ITC_GRAPHICS_DROPPED(822A1790)  // Device::SetRenderState_AlphaFunc
ITC_GRAPHICS_DROPPED(822A1990)  // Device::SetRenderState_StencilEnable
ITC_GRAPHICS_DROPPED(822A19D8)  // Device::SetRenderState_TwoSidedStencilMode
ITC_GRAPHICS_DROPPED(822A1A48)  // Device::SetRenderState_StencilFail
ITC_GRAPHICS_DROPPED(822A1A88)  // Device::SetRenderState_StencilZFail
ITC_GRAPHICS_DROPPED(822A1AC8)  // Device::SetRenderState_StencilPass
ITC_GRAPHICS_DROPPED(822A1A18)  // Device::SetRenderState_StencilFunc
ITC_GRAPHICS_DROPPED(822A1BD8)  // Device::SetRenderState_StencilRef
ITC_GRAPHICS_DROPPED(822A1BF8)  // Device::SetRenderState_StencilMask
ITC_GRAPHICS_DROPPED(822A1C18)  // Device::SetRenderState_StencilWriteMask
ITC_GRAPHICS_DROPPED(822A1B28)  // Device::SetRenderState_CcwStencilFail
ITC_GRAPHICS_DROPPED(822A1B68)  // Device::SetRenderState_CcwStencilZFail
ITC_GRAPHICS_DROPPED(822A1BA8)  // Device::SetRenderState_CcwStencilPass
ITC_GRAPHICS_DROPPED(822A1AF8)  // Device::SetRenderState_CcwStencilFunc
ITC_GRAPHICS_DROPPED(822A1C38)  // Device::SetRenderState_CcwStencilRef
ITC_GRAPHICS_DROPPED(822A1C58)  // Device::SetRenderState_CcwStencilMask
ITC_GRAPHICS_DROPPED(822A1C78)  // Device::SetRenderState_CcwStencilWriteMask
ITC_GRAPHICS_DROPPED(822A1C98)  // Device::SetRenderState_ClipPlaneEnable
ITC_GRAPHICS_DROPPED(822A1FA0)  // Device::SetRenderState_PointSize
ITC_GRAPHICS_DROPPED(822A2000)  // Device::SetRenderState_PointSizeMin
ITC_GRAPHICS_DROPPED(822A1F90)  // Device::SetRenderState_PointSpriteEnable
ITC_GRAPHICS_DROPPED(822A2058)  // Device::SetRenderState_PointSizeMax
ITC_GRAPHICS_DROPPED(822A1E60)  // Device::SetRenderState_MultiSampleAntiAlias
ITC_GRAPHICS_DROPPED(822A1E90)  // Device::SetRenderState_MultiSampleMask
ITC_GRAPHICS_DROPPED(822A1CF0)  // Device::SetRenderState_SlopeScaleDepthBias
ITC_GRAPHICS_DROPPED(822A1DB8)  // Device::SetRenderState_DepthBias
ITC_GRAPHICS_DROPPED(822A1EB0)  // Device::SetRenderState_ColorWriteEnable
ITC_GRAPHICS_DROPPED(822A1EE8)  // Device::SetRenderState_ColorWriteEnable1
ITC_GRAPHICS_DROPPED(822A1F20)  // Device::SetRenderState_ColorWriteEnable2
ITC_GRAPHICS_DROPPED(822A1F58)  // Device::SetRenderState_ColorWriteEnable3
ITC_GRAPHICS_DROPPED(822A27B0)  // Device::SetRenderState_TessellationMode
ITC_GRAPHICS_DROPPED(822A2740)  // Device::SetRenderState_MinTessellationLevel
ITC_GRAPHICS_DROPPED(822A2778)  // Device::SetRenderState_MaxTessellationLevel
ITC_GRAPHICS_DROPPED(822A20B0)  // Device::SetRenderState_Wrap0
ITC_GRAPHICS_DROPPED(822A20D8)  // Device::SetRenderState_Wrap1
ITC_GRAPHICS_DROPPED(822A2108)  // Device::SetRenderState_Wrap2
ITC_GRAPHICS_DROPPED(822A2138)  // Device::SetRenderState_Wrap3
ITC_GRAPHICS_DROPPED(822A2168)  // Device::SetRenderState_Wrap4
ITC_GRAPHICS_DROPPED(822A2198)  // Device::SetRenderState_Wrap5
ITC_GRAPHICS_DROPPED(822A21C8)  // Device::SetRenderState_Wrap6
ITC_GRAPHICS_DROPPED(822A21F8)  // Device::SetRenderState_Wrap7
ITC_GRAPHICS_DROPPED(822A2220)  // Device::SetRenderState_Wrap8
ITC_GRAPHICS_DROPPED(822A2248)  // Device::SetRenderState_Wrap9
ITC_GRAPHICS_DROPPED(822A2278)  // Device::SetRenderState_Wrap10
ITC_GRAPHICS_DROPPED(822A22A8)  // Device::SetRenderState_Wrap11
ITC_GRAPHICS_DROPPED(822A22D8)  // Device::SetRenderState_Wrap12
ITC_GRAPHICS_DROPPED(822A2308)  // Device::SetRenderState_Wrap13
ITC_GRAPHICS_DROPPED(822A2338)  // Device::SetRenderState_Wrap14
ITC_GRAPHICS_DROPPED(822A2368)  // Device::SetRenderState_Wrap15
ITC_GRAPHICS_DROPPED(822A2430)  // Device::SetRenderState_ViewportEnable
ITC_GRAPHICS_DROPPED(822A2480)  // Device::SetRenderState_HighPrecisionBlendEnable
ITC_GRAPHICS_DROPPED(822A2530)  // Device::SetRenderState_HighPrecisionBlendEnable1
ITC_GRAPHICS_DROPPED(822A25E0)  // Device::SetRenderState_HighPrecisionBlendEnable2
ITC_GRAPHICS_DROPPED(822A2690)  // Device::SetRenderState_HighPrecisionBlendEnable3
ITC_GRAPHICS_DROPPED(822A27E8)  // Device::SetRenderState_HalfPixelOffset
ITC_GRAPHICS_DROPPED(822A2820)  // Device::SetRenderState_PrimitiveResetEnable
ITC_GRAPHICS_DROPPED(822A2850)  // Device::SetRenderState_PrimitiveResetIndex
ITC_GRAPHICS_DROPPED(822A2870)  // Device::SetRenderState_AlphaToMaskEnable
ITC_GRAPHICS_DROPPED(822A28A0)  // Device::SetRenderState_AlphaToMaskOffsets
ITC_GRAPHICS_DROPPED(822A28D8)  // Device::SetRenderState_GuardBandX
ITC_GRAPHICS_DROPPED(822A2908)  // Device::SetRenderState_GuardBandY
ITC_GRAPHICS_DROPPED(822A2938)  // Device::SetRenderState_DiscardBandX
ITC_GRAPHICS_DROPPED(822A2960)  // Device::SetRenderState_DiscardBandY
ITC_GRAPHICS_DROPPED(822A2990)  // Device::SetRenderState_HiStencilEnable
ITC_GRAPHICS_DROPPED(822A29C0)  // Device::SetRenderState_HiStencilWriteEnable
ITC_GRAPHICS_DROPPED(822A29F0)  // Device::SetRenderState_HiStencilFunc
ITC_GRAPHICS_DROPPED(822A2A20)  // Device::SetRenderState_HiStencilRef
ITC_GRAPHICS_DROPPED(822A2A40)  // Device::SetRenderState_PresentInterval
ITC_GRAPHICS_DROPPED(822A2A50)  // Device::SetRenderState_PresentImmediateThreshold
ITC_GRAPHICS_DROPPED(822A31A0)  // Device::SetSamplerState_AddressU
ITC_GRAPHICS_DROPPED(822A31F0)  // Device::SetSamplerState_AddressV
ITC_GRAPHICS_DROPPED(822A3240)  // Device::SetSamplerState_AddressW
ITC_GRAPHICS_DROPPED(822A3130)  // Device::SetSamplerState_BorderColor
ITC_GRAPHICS_DROPPED(822A2BF8)  // Device::SetSamplerState_MagFilter
ITC_GRAPHICS_DROPPED(822A2A70)  // Device::SetSamplerState_MinFilter
ITC_GRAPHICS_DROPPED(822A2D80)  // Device::SetSamplerState_MipFilter
ITC_GRAPHICS_DROPPED(822A2F90)  // Device::SetSamplerState_MipMapLodBias
ITC_GRAPHICS_DROPPED(822A3030)  // Device::SetSamplerState_MaxMipLevel
ITC_GRAPHICS_DROPPED(822A2E70)  // Device::SetSamplerState_MaxAnisotropy
ITC_GRAPHICS_DROPPED(822A2CE8)  // Device::SetSamplerState_MagFilterZ
ITC_GRAPHICS_DROPPED(822A2B60)  // Device::SetSamplerState_MinFilterZ
ITC_GRAPHICS_DROPPED(822A2DD8)  // Device::SetSamplerState_SeparateZFilterEnable
ITC_GRAPHICS_DROPPED(822A30B0)  // Device::SetSamplerState_MinMipLevel
ITC_GRAPHICS_DROPPED(822A3290)  // Device::SetSamplerState_TrilinearThreshold
ITC_GRAPHICS_DROPPED(822A2EE8)  // Device::SetSamplerState_AnisotropyBias
ITC_GRAPHICS_DROPPED(822A32E8)  // Device::SetSamplerState_HGradientExpBias
ITC_GRAPHICS_DROPPED(822A3340)  // Device::SetSamplerState_VGradientExpBias
ITC_GRAPHICS_DROPPED(822A3398)  // Device::SetSamplerState_WhiteBorderColorW
ITC_GRAPHICS_DROPPED(822A33F0)  // Device::SetSamplerState_PointBorderEnable
ITC_GRAPHICS_DROPPED(822A3758)  // Device::SetStreamSource
ITC_GRAPHICS_DROPPED(822A3908)  // Device::SetIndices
ITC_GRAPHICS_DROPPED(822A6008)  // Device::SetTexture
ITC_GRAPHICS_DROPPED(822A3B30)  // Device::SetBlendControl
ITC_GRAPHICS_DROPPED(822A81F8)  // Device::SetVertexShaderConstantF
ITC_GRAPHICS_DROPPED(822A8308)  // Device::SetPixelShaderConstantF
ITC_GRAPHICS_DROPPED(822A8470)  // Device::SetPixelShaderConstantB
ITC_GRAPHICS_DROPPED(822A0F80)  // Device::SetScreenScissor
ITC_GRAPHICS_DROPPED(822A3450)  // Device::SetScissorRect
ITC_GRAPHICS_DROPPED(822A3D20)  // Device::SetRenderState_ScissorTestEnable
ITC_GRAPHICS_DROPPED(822A3518)  // Device::SetViewport
ITC_GRAPHICS_DROPPED(822A4340)  // Device::SetRenderTarget_External
ITC_GRAPHICS_DROPPED(822A4060)  // Device::SetDepthStencilSurface
ITC_GRAPHICS_DROPPED(822A3B90)  // Device::DirtyAllState
ITC_GRAPHICS_DROPPED(822A8A60)  // Device::SetShaderGprAllocation
ITC_GRAPHICS_DROPPED(822A8958)  // D3DDevice_SetVertexShader
ITC_GRAPHICS_DROPPED(822A8618)  // Device::SetPixelShader
ITC_GRAPHICS_DROPPED(822A8960)  // Device::SetVertexDeclaration
ITC_GRAPHICS_DROPPED(8229B7D8)  // sub_8229B7D8 (the register 0xF01 bits)
ITC_GRAPHICS_DROPPED(822A3C88)  // Device::SetSurfaceInfo
ITC_GRAPHICS_DROPPED(822AA0E8)  // Device::SetFVF
ITC_GRAPHICS_DROPPED(822A3D30)  // Device::SetRenderTarget
ITC_GRAPHICS_DROPPED(822ACB90)  // Device::SetDefaultState
ITC_GRAPHICS_DROPPED(8229F680)  // sub_8229F680 (the flush before the shader register split)

// Device::GetRenderState_ViewportEnable (through the render state table):
// the viewport is always on (the library's default state).
ITC_NATIVE_ENTRY_ALWAYS(822A2470) { ctx.r3.u64 = 1; }

// Device::GetViewport: r4 the viewport to fill (x, y, width, height, min
// and max Z): the whole screen, depth 0 to 1, as the display set-up's.
// Returns r4, as the original's memcpy.
ITC_NATIVE_ENTRY_ALWAYS(822A3740) {
  const uint32_t viewport = ctx.r4.u32;
  guest::StoreU32(viewport, 0);
  guest::StoreU32(viewport + 4, 0);
  guest::StoreU32(viewport + 8, display::kWidth);
  guest::StoreU32(viewport + 12, display::kHeight);
  guest::StoreFloat(viewport + 16, 0.0f);
  guest::StoreFloat(viewport + 20, 1.0f);
  ctx.r3.u64 = viewport;
}

// Device::WaitForIdle: the frame driver's listener 3 (sub_82091BC0, lifted)
// still calls it after VideoOutput::ResolveFrontBuffer, every frame. There's
// no GPU of the library's to wait for.
ITC_GRAPHICS_DROPPED(8229F1B0)

// The device's owning thread word (+10760), which nothing reads:
// Device::AcquireThreadOwnership and ReleaseThreadOwnership. VideoOutput::
// LockDevice and UnlockDevice (src/graphics/video_output.h) no longer call
// them; lifted code still does (FrameDriver::Init's sub_820923F4 call).
ITC_GRAPHICS_DROPPED(8229D9D0)
ITC_GRAPHICS_DROPPED(8229DA10)
