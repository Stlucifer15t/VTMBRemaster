cmake_minimum_required(VERSION 3.25)

project(OpenBL
    VERSION 0.0.1
    DESCRIPTION "Open-source engine reimplementation compatible with Bloodlines game data"
    LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# No C++20 modules are used; scanning for them makes Ninja see a cycle in SDL's precompiled header.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "OpenBL is 64-bit only.")
endif()

option(OPENBL_BUILD_TESTS "Build unit tests" ON)
option(OPENBL_BUILD_TOOLS "Build command-line tools" ON)
option(OPENBL_BUILD_GAME "Build the renderer and the game (VTMBRemastered) (fetches SDL3, Vulkan headers, glslang, ...)" ON)
# Milestone 1 of docs/ANDROID_GLES.md: a program of its own that only opens a
# window, makes an OpenGL ES context and says what the driver can do. It needs
# neither the renderer nor the shader step nor the script host, so an Android
# bring-up build can be made before those cross-compile.
option(OPENBL_BUILD_PROBE "Build the bring-up probe (VTMBProbe)" OFF)
option(OPENBL_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

# Which rendering backends are built (src/rhi/CMakeLists.txt). Defined here so
# Dependencies.cmake can fetch SPIRV-Cross and build the host shader tools for
# a cross-build before the rhi directory is added.
option(OPENBL_RHI_VULKAN "Build the Vulkan backend (needs volk, VMA and the Vulkan headers)" ON)
option(OPENBL_RHI_OPENGL "Build the OpenGL ES backend (Android)" OFF)
# GLES 3.0 has no SSBOs: per-draw shader data (CommandList::set_shader_data)
# goes into a RGBA32UI texture instead of a structured buffer, and the shaders
# read it with texelFetch (shaders/shader_data.hlsli). The Vulkan backend also
# implements this path so it can be built and compared against the default.
option(OPENBL_SHADER_DATA_TEXTURE "Store per-draw shader data in an RGBA32UI texture (GLES mode)" OFF)
if(OPENBL_RHI_OPENGL)
    # The GLES backend has no structured buffers; its shaders always use the
    # texture path (docs/ANDROID_GLES.md §6).
    set(OPENBL_SHADER_DATA_TEXTURE ON CACHE BOOL "Store per-draw shader data in an RGBA32UI texture (GLES mode)" FORCE)
endif()

# The release preset (RelWithDebInfo) inlines with MSVC as Release does:
# CMake's /Ob1 inlines only what is marked inline, which leaves std::min,
# std::max and small helpers as calls in hot loops; /Ob2 made frames 9-13%
# shorter on la_hub_1 and ch_hub_1 (docs/ARCHITECTURE.md, decision 9).
# Set here, not in the preset, so build folders made before take it too.
if(MSVC)
    foreach(lang C CXX)
        string(REPLACE "/Ob1" "/Ob2" CMAKE_${lang}_FLAGS_RELWITHDEBINFO "${CMAKE_${lang}_FLAGS_RELWITHDEBINFO}")
    endforeach()
endif()

# Shared compile options for all first-party targets.
add_library(openbl_options INTERFACE)
if(MSVC)
    target_compile_options(openbl_options INTERFACE /W4 /permissive- /utf-8 /Zc:__cplusplus)
    target_compile_definitions(openbl_options INTERFACE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
    if(OPENBL_WARNINGS_AS_ERRORS)
        target_compile_options(openbl_options INTERFACE /WX)
    endif()
else()
    target_compile_options(openbl_options INTERFACE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    if(OPENBL_WARNINGS_AS_ERRORS)
        target_compile_options(openbl_options INTERFACE -Werror)
    endif()
endif()

include(cmake/Dependencies.cmake)
include(cmake/Python21.cmake)
include(cmake/Shaders.cmake)

add_subdirectory(src)

if(OPENBL_BUILD_TOOLS)
    add_subdirectory(tools)
endif()

if(OPENBL_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
