// The render queue's constructor natively (src/graphics/device_shaders.h;
// docs/functions/device-shaders.md). The graphics device's shader setters
// that were here are dropped (src/hooks/graphics_dropped.cpp).

#include "guest.h"
#include "hooks/native_entry.h"

#include "graphics/device_shaders.h"

// r3: the queue, as given (the original returns it).
// Always the plain C++ (its host lists; the original, once run with
// --native_heap=false or an allocation refused, is gone).
ITC_NATIVE_ENTRY_ALWAYS(825915E0) {
  ctx.fpscr.disableFlushMode();
  graphics::device_shaders::RenderQueueConstruct(ctx.r3.u32);
}
