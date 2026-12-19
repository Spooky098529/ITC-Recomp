// The 360 graphics library's functions that are gone: our renderer draws
// from its own packets (src/draws/) and reads nothing of the library, so
// their ports were deleted. Lifted code that never runs (the replay of 360
// render commands' handlers and what only they reached) still names some of
// them directly, so each keeps an entry here that stops the program, named,
// if it's ever reached.

#include "hooks/native_entry.h"

#include "base/unreached.h"

#define ITC_GRAPHICS_UNREACHED(address, name) \
  ITC_NATIVE_ENTRY_ALWAYS(address) { base::Unreached("sub_" #address " " name); }

// Predicated tiling: only Device::BeginTiling (sub_825BED08) and
// Device::EndTiling (sub_825BF200) called them, reached only from the render
// commands 32 and 33, whose replay is gone. The menus' tiled views are ours
// (draws/frame: Chain::BeginTiling and EndTiling).
ITC_GRAPHICS_UNREACHED(825BEB80, "Device::SetPredication")
ITC_GRAPHICS_UNREACHED(822B6AD8, "Device::BeginTiledSegments")
ITC_GRAPHICS_UNREACHED(822B6BF8, "Device::EndTiledSegments")

// The vertex shader patcher: only the library's shader load
// (Device::LoadShaders sub_822AED18, lifted) called it, from the draws only
// the replay made. Our shaders are our own (docs/shaders.md).
ITC_GRAPHICS_UNREACHED(822AE340, "Device::PatchVertexShader")

// The tiling worker's job: woken only by the tiling's end callback
// (Device::WakeWorker sub_822B6A78, raised by no one: no GPU runs a command
// buffer); the worker thread's lifted original still names it.
ITC_GRAPHICS_UNREACHED(822B6780, "Device::WorkerJob")

// The video output's per-frame bookkeeping: FrameDriver::Present
// (frame_pacing/renderer_hooks.cpp) keeps only the front buffer index's flip
// and Scene::Draw (frame_driver/) no longer calls BeginFrame. Their lifted
// originals still name them.
ITC_GRAPHICS_UNREACHED(8258D958, "VideoOutput::BeginFrame")
ITC_GRAPHICS_UNREACHED(8258D9F8, "VideoOutput::UnbindAll")
ITC_GRAPHICS_UNREACHED(8258DAA8, "VideoOutput::WaitForVblank")

// The command buffer, the draws' packet writers, the library's draws and
// resolve, and the device's boot and present: the device is now a zeroed
// block with its default surfaces (hooks/video_mode.cpp), nothing writes a
// command buffer, and the frame is shown by our renderer. Lifted code that
// never runs (the library's own) still names them.
ITC_GRAPHICS_UNREACHED(8229E9D0, "Device::WriteCallback")
ITC_GRAPHICS_UNREACHED(8229E308, "Device::AllocateFromCommandBuffer")
ITC_GRAPHICS_UNREACHED(8229EB10, "CommandChain::NewBlock")
ITC_GRAPHICS_UNREACHED(8229F148, "Device::ReserveWords")
ITC_GRAPHICS_UNREACHED(8229F228, "Device::InsertCallback")
ITC_GRAPHICS_UNREACHED(8229F0E0, "Device::WriteIdlePackets")
ITC_GRAPHICS_UNREACHED(822AF978, "Device::WriteDefaultDrawRegisters")
ITC_GRAPHICS_UNREACHED(8229E5D0, "Device::WriteFlushPackets")
ITC_GRAPHICS_UNREACHED(822AC470, "the data cache flush")
ITC_GRAPHICS_UNREACHED(8229E3F0, "Device::Kick")
ITC_GRAPHICS_UNREACHED(8229E848, "Device::DeferredKick")
ITC_GRAPHICS_UNREACHED(822AE1D0, "the shader constants' packets")
ITC_GRAPHICS_UNREACHED(822ADE30, "the register blocks' packets")
ITC_GRAPHICS_UNREACHED(822ADEF0, "the register blocks' packets")
ITC_GRAPHICS_UNREACHED(822AE070, "the fetch constants' packets")
ITC_GRAPHICS_UNREACHED(822ADC08, "the HiZ and surface packets")
ITC_GRAPHICS_UNREACHED(8229EF48, "Device::EndSegment")
ITC_GRAPHICS_UNREACHED(825BE708, "DrawIndexedVertices")
ITC_GRAPHICS_UNREACHED(825BE300, "DrawVertices")
ITC_GRAPHICS_UNREACHED(825BD8F0, "BeginVertices")
ITC_GRAPHICS_UNREACHED(825BDDA0, "EndVertices")
ITC_GRAPHICS_UNREACHED(825BDDC0, "BeginIndexedVertices")
ITC_GRAPHICS_UNREACHED(822B2388, "RetrainEdram")
ITC_GRAPHICS_UNREACHED(822B3FE0, "Device::SetUpScaler")
ITC_GRAPHICS_UNREACHED(822B2610, "the scaler's notification")
ITC_GRAPHICS_UNREACHED(8229E768, "Device::WriteSegmentTail")
ITC_GRAPHICS_UNREACHED(8229E908, "Device::WaitForFence")
ITC_GRAPHICS_UNREACHED(8229DBF0, "Device::SaveSegment")
ITC_GRAPHICS_UNREACHED(8229DFB8, "CommandChain::Close")
ITC_GRAPHICS_UNREACHED(8229E0C0, "Device::RestoreSegment")
ITC_GRAPHICS_UNREACHED(8229E100, "Device::NextSpace")
ITC_GRAPHICS_UNREACHED(8229EC00, "Device::NextSegment")
ITC_GRAPHICS_UNREACHED(8229ED60, "CommandChain::Init")
ITC_GRAPHICS_UNREACHED(8229EDA8, "Device::KickSegment")
ITC_GRAPHICS_UNREACHED(822ACE00, "Device::SetUpDisplay")
ITC_GRAPHICS_UNREACHED(822AD298, "Device::Init")
ITC_GRAPHICS_UNREACHED(8229F280, "Device::SetUpRing")
ITC_GRAPHICS_UNREACHED(822AD0B0, "Device::SetDisplayMode")
ITC_GRAPHICS_UNREACHED(822A08A0, "Device::Swap")
ITC_GRAPHICS_UNREACHED(822AFA58, "Device::Resolve")
