// The shader build's wrapper, without its debug comparison. (The display
// hardware's functions also dropped here went with Device::Swap:
// src/hooks/graphics_unreached.cpp.)

#include "guest.h"
#include "hooks/native_entry.h"
#include "lifted/sdk.h"

// The shader build's wrapper (14 calls at boot, from sub_822B8D28): on its
// first call it asked GetFileAttributes for "ShaderDumpxe:\CompareBackEnds"
// and, had the file been there, set 82953E28 to build each shader a second
// way and compare. The file never is, and nothing else reads either byte, so
// this is the build (sub_822B8230) with the arguments as they came. B4 in
// docs/archived_docs/rexglue-removal.md.
ITC_NATIVE_ENTRY_ALWAYS(822B8868) {
  
  lifted::CallFromContext(ctx, 0x822B8230);
}
