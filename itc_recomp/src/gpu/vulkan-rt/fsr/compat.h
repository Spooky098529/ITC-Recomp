// Included ahead of each of FSR's sources (CMakeLists.txt, itc_fsr): what
// they take from Microsoft's C library, and the Vulkan functions they call by
// name, which are ours (glue.cpp), as we link no Vulkan library.

#pragma once

#include <algorithm>
#include <bit>
#include <cmath>
#include <codecvt>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <locale>
#include <string>

// FSR calls abs() on floats, which in Microsoft's library is the float one. Elsewhere the plain
// name can be C's, for whole numbers: its Lanczos table was 1 all the way from 0 to 1, and each
// frame blurred the last one a little (a still picture went soft).
using std::abs;

#define vkCreateBuffer itc_fsr_vkCreateBuffer
#define vkEnumerateDeviceExtensionProperties itc_fsr_vkEnumerateDeviceExtensionProperties
#define vkGetDeviceProcAddr itc_fsr_vkGetDeviceProcAddr
#define vkGetPhysicalDeviceFeatures itc_fsr_vkGetPhysicalDeviceFeatures
#define vkGetPhysicalDeviceFeatures2 itc_fsr_vkGetPhysicalDeviceFeatures2
#define vkGetPhysicalDeviceMemoryProperties itc_fsr_vkGetPhysicalDeviceMemoryProperties
#define vkGetPhysicalDeviceProperties itc_fsr_vkGetPhysicalDeviceProperties
#define vkGetPhysicalDeviceProperties2 itc_fsr_vkGetPhysicalDeviceProperties2

#ifndef _WIN32
#ifndef _countof
#define _countof(a) (sizeof(a) / sizeof((a)[0]))
#endif
inline int wcscpy_s(wchar_t* to, size_t n, const wchar_t* from) {
  std::wcsncpy(to, from, n - 1);
  to[n - 1] = 0;
  return 0;
}
template <size_t N>
inline int wcscpy_s(wchar_t (&to)[N], const wchar_t* from) {
  return wcscpy_s(to, N, from);
}
inline int strcpy_s(char* to, size_t n, const char* from) {
  std::strncpy(to, from, n - 1);
  to[n - 1] = 0;
  return 0;
}
template <size_t N>
inline int strcpy_s(char (&to)[N], const char* from) {
  return strcpy_s(to, N, from);
}
template <class... A>
inline int sprintf_s(char* to, size_t n, const char* format, A... a) {
  return std::snprintf(to, n, format, a...);
}
template <size_t N, class... A>
inline int sprintf_s(char (&to)[N], const char* format, A... a) {
  return std::snprintf(to, N, format, a...);
}
#endif

#include "gpu/vulkan-rt/fsr/context_size.h"
#include <FidelityFX/host/ffx_util.h>  // (FFX_UNUSED, which one file misses)

// ffx_vk.cpp's one alignas asks for 32 bytes for a structure it then places in
// its scratch memory by sizes alone, at a multiple of 8: the compiler's aligned
// writes crash there. Asked for as it's placed (nothing else needs the 32). The
// headers it uses come first, so theirs stand.
#include <mutex>
#include <vulkan/vulkan.h>
#define alignas(n) alignas(8)
