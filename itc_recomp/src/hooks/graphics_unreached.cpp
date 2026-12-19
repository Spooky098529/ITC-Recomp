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
