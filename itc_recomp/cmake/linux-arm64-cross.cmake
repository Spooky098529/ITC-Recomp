# Cross-compiling the ARM Linux build on an x86 Linux PC (docs/archived_docs/arm-port.md):
# clang targeting aarch64-linux-gnu, lld, and the sysroot
# tools/aarch64_sysroot.sh makes (Ubuntu 22.04's arm64 packages, as the
# CI's arm64 job has). Point ITC_ARM_SYSROOT elsewhere to use another.

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

if(NOT ITC_ARM_SYSROOT)
    set(ITC_ARM_SYSROOT "${CMAKE_CURRENT_LIST_DIR}/../out/aarch64-sysroot")
endif()
get_filename_component(ITC_ARM_SYSROOT "${ITC_ARM_SYSROOT}" ABSOLUTE)
# try_compile projects reread this file; pass the directory on to them.
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES ITC_ARM_SYSROOT)

set(CMAKE_SYSROOT ${ITC_ARM_SYSROOT})
set(CMAKE_C_COMPILER clang)
set(CMAKE_CXX_COMPILER clang++)
set(CMAKE_C_COMPILER_TARGET aarch64-linux-gnu)
set(CMAKE_CXX_COMPILER_TARGET aarch64-linux-gnu)
set(CMAKE_AR llvm-ar)
set(CMAKE_RANLIB llvm-ranlib)
foreach(kind EXE SHARED MODULE)
    set(CMAKE_${kind}_LINKER_FLAGS_INIT "-fuse-ld=lld")
endforeach()

# Libraries and headers from the sysroot only; programs from this PC.
set(CMAKE_FIND_ROOT_PATH ${ITC_ARM_SYSROOT})
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# pkg-config (SDL's Wayland, PipeWire and the like) reads the sysroot's.
set(ENV{PKG_CONFIG_SYSROOT_DIR} ${ITC_ARM_SYSROOT})
set(ENV{PKG_CONFIG_LIBDIR}
    "${ITC_ARM_SYSROOT}/usr/lib/aarch64-linux-gnu/pkgconfig:${ITC_ARM_SYSROOT}/usr/share/pkgconfig")
