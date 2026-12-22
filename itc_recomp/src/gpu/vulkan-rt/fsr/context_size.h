// FSR's context holds names in wchar_t: 4 bytes outside Windows, where the
// SDK's size for it is too small. Before any other of FSR's headers.

#pragma once

#include <bit>  // (its headers use it without)

#include <FidelityFX/host/ffx_types.h>
#undef FFX_SDK_DEFAULT_CONTEXT_SIZE
#define FFX_SDK_DEFAULT_CONTEXT_SIZE (1024 * 256)
