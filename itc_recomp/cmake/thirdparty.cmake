# Our own third-party libraries (A1 and E4's step 5 in docs/archived_docs/rexglue-removal.md):
# submodules in itc_recomp/thirdparty/, pinned to the versions the ReXGlue SDK
# used, built with the options it set. The SDK itself isn't part of our build.

set(ITC_THIRDPARTY ${CMAKE_CURRENT_LIST_DIR}/../thirdparty)

foreach(lib SDL Vulkan-Headers simde)
    if(NOT EXISTS ${ITC_THIRDPARTY}/${lib}/CMakeLists.txt AND NOT EXISTS ${ITC_THIRDPARTY}/${lib}/simde)
        message(FATAL_ERROR "Submodule missing: git submodule update --init itc_recomp/thirdparty/${lib}")
    endif()
endforeach()

# SDL3: the window, events, gamepads and audio output. Static, with the
# subsystems the SDK turned off left off (no SDL renderer or OpenGL: our
# renderer makes its Vulkan surface through SDL).
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
set(SDL_TEST OFF CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_UNIX_CONSOLE_BUILD ON CACHE BOOL "" FORCE)
set(SDL_VIDEO ON CACHE BOOL "" FORCE)
set(SDL_VULKAN ON CACHE BOOL "" FORCE)
set(SDL_METAL OFF CACHE BOOL "" FORCE)
set(SDL_RENDER OFF CACHE BOOL "" FORCE)
set(SDL_HAPTIC OFF CACHE BOOL "" FORCE)
set(SDL_SENSOR OFF CACHE BOOL "" FORCE)
set(SDL_POWER OFF CACHE BOOL "" FORCE)
set(SDL_FILESYSTEM OFF CACHE BOOL "" FORCE)
set(SDL_LOCALE ON CACHE BOOL "" FORCE)
set(SDL_FILE OFF CACHE BOOL "" FORCE)
set(SDL_MISC OFF CACHE BOOL "" FORCE)
set(SDL_DIALOG ON CACHE BOOL "" FORCE)
set(SDL_TRAY OFF CACHE BOOL "" FORCE)
set(SDL_CAMERA OFF CACHE BOOL "" FORCE)
set(SDL_GPU_OPENXR OFF CACHE BOOL "" FORCE)  # (the VR renderer opens OpenXR itself, src/vr/openxr.cpp)
set(SDL_OPENGL OFF CACHE BOOL "" FORCE)
set(SDL_OPENGLES OFF CACHE BOOL "" FORCE)
set(SDL_DISKAUDIO OFF CACHE BOOL "" FORCE)
set(SDL_DUMMYAUDIO OFF CACHE BOOL "" FORCE)
set(SDL_DUMMYVIDEO OFF CACHE BOOL "" FORCE)
add_subdirectory(${ITC_THIRDPARTY}/SDL ${CMAKE_BINARY_DIR}/thirdparty/SDL EXCLUDE_FROM_ALL)

# The Vulkan headers (our renderer loads Vulkan at run time).
add_library(itc_vulkan_headers INTERFACE)
target_include_directories(itc_vulkan_headers SYSTEM INTERFACE ${ITC_THIRDPARTY}/Vulkan-Headers/include)

# OpenXR's headers (the VR renderer opens its loader at run time).
add_library(itc_openxr_headers INTERFACE)
target_include_directories(itc_openxr_headers SYSTEM INTERFACE ${ITC_THIRDPARTY}/OpenXR-SDK/include)

# simde (header-only): the vector helpers' portable intrinsics.
add_library(itc_simde INTERFACE)
target_include_directories(itc_simde SYSTEM INTERFACE ${ITC_THIRDPARTY}/simde)
# The MSVC runtime's math.h, included before simde without <cmath>, makes
# simde take std::isnan, which only <cmath> declares: <cmath> first.
if(WIN32)
    target_compile_options(itc_simde INTERFACE $<$<COMPILE_LANGUAGE:CXX>:-include cmath>)
endif()

# OpenXR's loader for Windows, openxr_loader.dll, shipped beside itc.exe (Windows has none of its
# own; on Linux the system's is used). Our own target for the SDK's sources: its CMake files set
# up much more. The C++ runtime is linked in, as itc.exe's is.
if(WIN32 AND ITC_ENHANCED_RENDERING)
    set(ITC_OPENXR ${ITC_THIRDPARTY}/OpenXR-SDK/src)
    add_library(openxr_loader SHARED
        ${ITC_OPENXR}/loader/api_layer_interface.cpp
        ${ITC_OPENXR}/loader/loader_core.cpp
        ${ITC_OPENXR}/loader/loader_init_data.cpp
        ${ITC_OPENXR}/loader/loader_instance.cpp
        ${ITC_OPENXR}/loader/loader_logger.cpp
        ${ITC_OPENXR}/loader/loader_logger_recorders.cpp
        ${ITC_OPENXR}/loader/loader_properties.cpp
        ${ITC_OPENXR}/loader/manifest_file.cpp
        ${ITC_OPENXR}/loader/runtime_interface.cpp
        ${ITC_OPENXR}/loader/xr_generated_loader.cpp
        ${ITC_OPENXR}/xr_generated_dispatch_table_core.c
        ${ITC_OPENXR}/common/filesystem_utils.cpp
        ${ITC_OPENXR}/common/object_info.cpp
        ${ITC_OPENXR}/external/jsoncpp/src/lib_json/json_reader.cpp
        ${ITC_OPENXR}/external/jsoncpp/src/lib_json/json_value.cpp
        ${ITC_OPENXR}/external/jsoncpp/src/lib_json/json_writer.cpp)
    target_include_directories(openxr_loader PRIVATE ${ITC_OPENXR} ${ITC_OPENXR}/loader
        ${ITC_OPENXR}/common ${ITC_OPENXR}/external/jsoncpp/include
        ${ITC_THIRDPARTY}/OpenXR-SDK/include)
    target_compile_definitions(openxr_loader PRIVATE XR_OS_WINDOWS XR_USE_PLATFORM_WIN32
        XR_USE_GRAPHICS_API_VULKAN XRAPI_DLL_EXPORT XRLOADER_DISABLE_EXCEPTION_HANDLING
        JSON_USE_EXCEPTION=0 NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE
        _CRT_SECURE_NO_WARNINGS)
    target_compile_features(openxr_loader PRIVATE cxx_std_17)
    target_compile_options(openxr_loader PRIVATE -w)
    target_link_options(openxr_loader PRIVATE "LINKER:/DEF:${ITC_OPENXR}/loader/openxr-loader.def")
    target_link_libraries(openxr_loader PRIVATE itc_vulkan_headers advapi32 ole32 shell32)
    set_target_properties(openxr_loader PROPERTIES PREFIX "" OUTPUT_NAME openxr_loader
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
endif()
