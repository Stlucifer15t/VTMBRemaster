# Host copies of the shader compilers, built by a cross-build (Android) from the
# sources the main build already fetched (cmake/Dependencies.cmake). The main
# build's own glslang/SPIRV-Cross targets are for the target architecture and
# cannot be executed on the build machine.
cmake_minimum_required(VERSION 3.25)
project(openbl_host_tools LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

if(NOT GLSLANG_SOURCE_DIR)
    message(FATAL_ERROR "openbl_host_tools: GLSLANG_SOURCE_DIR is required")
endif()

set(ENABLE_OPT OFF CACHE BOOL "" FORCE)
set(GLSLANG_TESTS OFF CACHE BOOL "" FORCE)
set(GLSLANG_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(ENABLE_SPVREMAPPER OFF CACHE BOOL "" FORCE)
set(ENABLE_HLSL ON CACHE BOOL "" FORCE)
add_subdirectory("${GLSLANG_SOURCE_DIR}" glslang)

if(OPENBL_HOST_SPIRV_CROSS)
    if(NOT SPIRV_CROSS_SOURCE_DIR)
        message(FATAL_ERROR "openbl_host_tools: SPIRV_CROSS_SOURCE_DIR is required")
    endif()
    set(SPIRV_CROSS_CLI ON CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
    # The CLI's CMake requires all four language targets enabled.
    set(SPIRV_CROSS_ENABLE_HLSL ON CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_MSL ON CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_CPP ON CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_C_API OFF CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_UTIL OFF CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_GLSL ON CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_REFLECT ON CACHE BOOL "" FORCE)
    add_subdirectory("${SPIRV_CROSS_SOURCE_DIR}" spirv-cross)
endif()
