# Cross-compiling the Windows build on Linux, with clang targeting the MSVC
# ABI and lld-link. The Microsoft CRT and Windows SDK come from
# `xwin splat --use-winsysroot-style --preserve-ms-arch-notation` (see
# docs/archived_docs/windows.md); point XWIN_DIR at its output. clang's
# -Xmicrosoft-windows-sys-root (clang-cl's /winsysroot) then finds the
# headers, after its own built-in ones, and the libraries.

set(CMAKE_SYSTEM_NAME Windows)
# ITC_WIN_X86: the 32-bit build (the win-x86-cross-release preset, for
# Windows XP; docs/windows.md), with the x86 CRT and SDK in their own xwin
# output, itc_recomp/out/xwin-sdk-x86.
if(ITC_WIN_X86)
    set(CMAKE_SYSTEM_PROCESSOR X86)
else()
    set(CMAKE_SYSTEM_PROCESSOR AMD64)
endif()
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES ITC_WIN_X86)

if(NOT XWIN_DIR)
    if(ITC_WIN_X86)
        set(XWIN_DIR "${CMAKE_CURRENT_LIST_DIR}/../out/xwin-sdk-x86")
    else()
        set(XWIN_DIR "${CMAKE_CURRENT_LIST_DIR}/../out/xwin-sdk")
    endif()
endif()
get_filename_component(XWIN_DIR "${XWIN_DIR}" ABSOLUTE)
# try_compile projects reread this file; pass the directory on to them.
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES XWIN_DIR)
# xwin leaves out the debug CRT (msvcrtd.lib), which Debug test builds link.
set(CMAKE_TRY_COMPILE_CONFIGURATION Release)

# The C and C++ runtimes linked in (/MT): nothing for the zip to carry, and
# no Universal CRT update needed on Windows 7 (KB2999226). MSVC 14.44's STL
# still supports Windows 7.
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded)

if(ITC_WIN_X86)
    set(ITC_WIN_TARGET i686-pc-windows-msvc)
else()
    set(ITC_WIN_TARGET x86_64-pc-windows-msvc)
endif()
set(CMAKE_C_COMPILER clang)
set(CMAKE_CXX_COMPILER clang++)
set(CMAKE_C_COMPILER_TARGET ${ITC_WIN_TARGET})
set(CMAKE_CXX_COMPILER_TARGET ${ITC_WIN_TARGET})
set(CMAKE_RC_COMPILER llvm-rc)
set(CMAKE_MT llvm-mt)
# CMake drives GNU-style clang's archiver with ar arguments (qc).
set(CMAKE_AR llvm-ar)
set(CMAKE_RANLIB llvm-ranlib)
set(CMAKE_LINKER lld-link)

# The CPU baseline: x86-64-v2 (SSE4.2, POPCNT), or for CPUs without SSSE3 and
# SSE4 (AMD's K10, Intel's Pentium D) x86-64 with SSE3 only (the itc-compat
# preset, ITC_COMPAT_CPU): no POPCNT, CX16 or LAHF/SAHF, which nothing needs
# and early 64-bit CPUs lack. The 32-bit build: SSE3 as compat, on the
# Pentium 4 Prescott's 32-bit baseline (scalar floats in SSE, not x87).
if(ITC_WIN_X86)
    set(ITC_WIN_MARCH "-march=prescott -mfpmath=sse")
elseif(ITC_COMPAT_CPU)
    set(ITC_WIN_MARCH "-march=x86-64 -msse3")
else()
    set(ITC_WIN_MARCH "-march=x86-64-v2")
endif()
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES ITC_COMPAT_CPU)
# The preset leaves CMAKE_<LANG>_FLAGS unset so these reach the compiler.
set(ITC_WIN_FLAGS "${ITC_WIN_MARCH} -Xmicrosoft-windows-sys-root \"${XWIN_DIR}\"")
set(CMAKE_C_FLAGS_INIT "${ITC_WIN_FLAGS}")
set(CMAKE_CXX_FLAGS_INIT "${ITC_WIN_FLAGS}")

file(GLOB ITC_WIN_SDK_INCLUDE LIST_DIRECTORIES true "${XWIN_DIR}/Windows Kits/10/Include/*")
file(GLOB ITC_WIN_CRT_INCLUDE LIST_DIRECTORIES true "${XWIN_DIR}/VC/Tools/MSVC/*/include")
# Resources (SDL's version resource) need the SDK headers too. CMake
# preprocesses them with clang++ before llvm-rc, so -I, not /I.
set(CMAKE_RC_FLAGS_INIT "")
foreach(dir "${ITC_WIN_SDK_INCLUDE}/um" "${ITC_WIN_SDK_INCLUDE}/shared"
        "${ITC_WIN_SDK_INCLUDE}/ucrt" "${ITC_WIN_CRT_INCLUDE}")
    string(APPEND CMAKE_RC_FLAGS_INIT " -I \"${dir}\"")
endforeach()

set(ITC_WIN_LINK_FLAGS "-fuse-ld=lld -Xmicrosoft-windows-sys-root \"${XWIN_DIR}\"")
if(ITC_WIN_X86)
    # 4 GB of address space under 64-bit Windows, 3 GB on 32-bit Windows
    # booted with /3GB, instead of 2 GB.
    string(APPEND ITC_WIN_LINK_FLAGS " -Wl,/LARGEADDRESSAWARE")
endif()
set(CMAKE_EXE_LINKER_FLAGS_INIT "${ITC_WIN_LINK_FLAGS}")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "${ITC_WIN_LINK_FLAGS}")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "${ITC_WIN_LINK_FLAGS}")

set(CMAKE_FIND_ROOT_PATH "${XWIN_DIR}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
