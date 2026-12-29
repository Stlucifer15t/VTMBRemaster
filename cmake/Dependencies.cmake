include(FetchContent)

# zlib: TTZ texture data is zlib-compressed.
option(OPENBL_USE_SYSTEM_ZLIB "Link the system zlib instead of building the pinned release" OFF)
if(OPENBL_USE_SYSTEM_ZLIB)
    find_package(ZLIB REQUIRED)
else()
    # SOURCE_SUBDIR points at a missing directory so zlib's own CMakeLists (which
    # predates CMake 3.5 and installs shared libs) is skipped; we build the sources ourselves.
    FetchContent_Declare(zlib
        URL https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz
        URL_HASH SHA256=9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23
        SOURCE_SUBDIR openbl-no-cmake)
    FetchContent_MakeAvailable(zlib)

    add_library(openbl_zlib STATIC
        ${zlib_SOURCE_DIR}/adler32.c
        ${zlib_SOURCE_DIR}/compress.c
        ${zlib_SOURCE_DIR}/crc32.c
        ${zlib_SOURCE_DIR}/deflate.c
        ${zlib_SOURCE_DIR}/infback.c
        ${zlib_SOURCE_DIR}/inffast.c
        ${zlib_SOURCE_DIR}/inflate.c
        ${zlib_SOURCE_DIR}/inftrees.c
        ${zlib_SOURCE_DIR}/trees.c
        ${zlib_SOURCE_DIR}/uncompr.c
        ${zlib_SOURCE_DIR}/zutil.c)
    target_include_directories(openbl_zlib SYSTEM PUBLIC ${zlib_SOURCE_DIR})
    if(MSVC)
        target_compile_definitions(openbl_zlib PRIVATE _CRT_SECURE_NO_DEPRECATE _CRT_NONSTDC_NO_DEPRECATE)
        target_compile_options(openbl_zlib PRIVATE /W0)
    endif()
    add_library(ZLIB::ZLIB ALIAS openbl_zlib)
endif()

# minimp3 (CC0, public domain): header-only MP3 decoder for the game's voice lines.
FetchContent_Declare(minimp3
    GIT_REPOSITORY https://github.com/lieff/minimp3.git
    GIT_TAG ea99364f61c14656440e8d77e9c233ccf3124633
    SOURCE_SUBDIR openbl-no-cmake)
FetchContent_MakeAvailable(minimp3)
add_library(openbl_minimp3 INTERFACE)
target_include_directories(openbl_minimp3 SYSTEM INTERFACE ${minimp3_SOURCE_DIR})

# FFmpeg (LGPL, dynamically linked): decodes the Bink intro movies. Windows
# uses a pinned prebuilt LGPL shared build; other platforms the system FFmpeg.
option(OPENBL_WITH_FFMPEG "Use FFmpeg (LGPL) to play Bink movies" ON)
if(OPENBL_WITH_FFMPEG AND CMAKE_SYSTEM_NAME STREQUAL "Android")
    # There is no FFmpeg to find with pkg-config in an Android cross-build, and
    # the intro movies are not what a phone build is for (docs/ANDROID_GLES.md §8).
    message(STATUS "FFmpeg is off: an Android build does not have one to find")
    set(OPENBL_WITH_FFMPEG OFF)
endif()
set(OPENBL_FFMPEG_DLLS "")
if(OPENBL_WITH_FFMPEG)
    add_library(openbl_ffmpeg INTERFACE)
    if(WIN32)
        FetchContent_Declare(ffmpeg_prebuilt
            URL https://github.com/BtbN/FFmpeg-Builds/releases/download/autobuild-2026-10-07-13-07/ffmpeg-n8.1.3-14-g330caae0c1-win64-lgpl-shared-8.1.zip
            URL_HASH SHA256=30fdaaeb116730fdd6432c2663af0e9ecdf1d6cc387ac085cc1faf8494942510
            SOURCE_SUBDIR openbl-no-cmake)
        FetchContent_MakeAvailable(ffmpeg_prebuilt)
        set(_ff ${ffmpeg_prebuilt_SOURCE_DIR})
        target_include_directories(openbl_ffmpeg SYSTEM INTERFACE ${_ff}/include)
        foreach(lib avformat avcodec avutil swscale swresample)
            target_link_libraries(openbl_ffmpeg INTERFACE ${_ff}/lib/${lib}.lib)
        endforeach()
        file(GLOB OPENBL_FFMPEG_DLLS ${_ff}/bin/*.dll)
    else()
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(OPENBL_FFMPEG_PC REQUIRED IMPORTED_TARGET
            libavformat libavcodec libavutil libswscale libswresample)
        target_link_libraries(openbl_ffmpeg INTERFACE PkgConfig::OPENBL_FFMPEG_PC)
    endif()
endif()

# Copies the FFmpeg DLLs next to an executable (Windows only).
function(openbl_copy_ffmpeg_dlls target)
    if(OPENBL_FFMPEG_DLLS)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${OPENBL_FFMPEG_DLLS} $<TARGET_FILE_DIR:${target}>
            VERBATIM)
    endif()
endfunction()

# OPENBL_BUILD_PROBE does not save a configure on its own: `openbl-cli` and the
# tests already need the game libraries, so an Android build of the probe turns
# the game on and simply builds one target of it (docs/ANDROID_GLES.md §9).
if(NOT OPENBL_BUILD_GAME)
    return()
endif()

# --- Renderer and game dependencies (all GPLv3-compatible licenses) ---

# SDL3 (zlib license): window, input, Vulkan surface creation.
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG release-3.4.18
    GIT_SHALLOW TRUE
    SYSTEM)

# Vulkan headers (Apache-2.0): the window's surface calls take VkSurfaceKHR by
# name, and src/probe asks the driver what it supports (docs/ANDROID_GLES.md §1.1).
FetchContent_Declare(VulkanHeaders
    GIT_REPOSITORY https://github.com/KhronosGroup/Vulkan-Headers.git
    GIT_TAG vulkan-sdk-1.4.363.0
    GIT_SHALLOW TRUE
    SYSTEM)
FetchContent_Declare(volk
    GIT_REPOSITORY https://github.com/zeux/volk.git
    GIT_TAG vulkan-sdk-1.4.363.0
    GIT_SHALLOW TRUE
    SYSTEM)

# Header-only libraries; their own CMake projects are skipped.
FetchContent_Declare(vma
    GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git
    GIT_TAG v3.4.0
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR openbl-no-cmake)
FetchContent_Declare(glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG 1.0.3
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR openbl-no-cmake)

# glslang (BSD/Apache): used only at build time to compile HLSL shaders to SPIR-V.
set(ENABLE_OPT OFF CACHE BOOL "" FORCE)
set(GLSLANG_TESTS OFF CACHE BOOL "" FORCE)
set(GLSLANG_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(ENABLE_SPVREMAPPER OFF CACHE BOOL "" FORCE)
set(ENABLE_HLSL ON CACHE BOOL "" FORCE)
if(CMAKE_CROSSCOMPILING)
    # A cross-build cannot run an Android glslang: only fetch the sources here,
    # and cmake/host-tools builds the compiler for the host below.
    FetchContent_Declare(glslang
        GIT_REPOSITORY https://github.com/KhronosGroup/glslang.git
        GIT_TAG vulkan-sdk-1.4.363.0
        GIT_SHALLOW TRUE
        SOURCE_SUBDIR openbl-no-cmake
        SYSTEM)
else()
    FetchContent_Declare(glslang
        GIT_REPOSITORY https://github.com/KhronosGroup/glslang.git
        GIT_TAG vulkan-sdk-1.4.363.0
        GIT_SHALLOW TRUE
        SYSTEM)
endif()

# SPIRV-Cross (Apache-2.0): translates the same SPIR-V to GLSL ES for the GLES
# backend (docs/ANDROID_GLES.md §4.1, §5). Only fetched when that backend is on.
if(OPENBL_RHI_OPENGL)
    set(SPIRV_CROSS_CLI ON CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
    # The CLI's CMake requires all four language targets enabled.
    set(SPIRV_CROSS_ENABLE_HLSL ON CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_MSL ON CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_CPP ON CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_C_API OFF CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_UTIL ON CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_GLSL ON CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_REFLECT ON CACHE BOOL "" FORCE)
    if(CMAKE_CROSSCOMPILING)
        FetchContent_Declare(SPIRVCross
            GIT_REPOSITORY https://github.com/KhronosGroup/SPIRV-Cross.git
            GIT_TAG vulkan-sdk-1.4.363.0
            GIT_SHALLOW TRUE
            SOURCE_SUBDIR openbl-no-cmake
            SYSTEM)
    else()
        FetchContent_Declare(SPIRVCross
            GIT_REPOSITORY https://github.com/KhronosGroup/SPIRV-Cross.git
            GIT_TAG vulkan-sdk-1.4.363.0
            GIT_SHALLOW TRUE
            SYSTEM)
    endif()
endif()

# Dear ImGui (MIT): the mod editor's interface (src/editor). It has no CMake
# project of its own.
FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.93.1-docking
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR openbl-no-cmake)

FetchContent_MakeAvailable(SDL3 VulkanHeaders volk vma glm glslang imgui)
if(OPENBL_RHI_OPENGL)
    FetchContent_MakeAvailable(SPIRVCross)
endif()

# Arm astc-encoder (Apache-2.0): transcodes DXT textures to ASTC 4x4 for GPUs
# without BC texture support (render/texture_upload.cpp). Only the static
# encoder library is built; NEON on Android arm64, scalar elsewhere (desktop
# GPUs sample BC natively, so the transcoder is only exercised by tests there).
set(ASTCENC_CLI OFF CACHE BOOL "" FORCE)
set(ASTCENC_SHAREDLIB OFF CACHE BOOL "" FORCE)
set(ASTCENC_DECOMPRESSOR OFF CACHE BOOL "" FORCE)
set(ASTCENC_UNITTEST OFF CACHE BOOL "" FORCE)
set(ASTCENC_WERROR OFF CACHE BOOL "" FORCE)
if(ANDROID AND ANDROID_ABI STREQUAL "arm64-v8a")
    set(ASTCENC_ISA_NEON ON CACHE BOOL "" FORCE)
    set(OPENBL_ASTCENC_TARGET astcenc-neon-static)
else()
    set(ASTCENC_ISA_NONE ON CACHE BOOL "" FORCE)
    set(OPENBL_ASTCENC_TARGET astcenc-none-static)
endif()
FetchContent_Declare(astcenc
    GIT_REPOSITORY https://github.com/ARM-software/astc-encoder.git
    GIT_TAG 5.7.1
    GIT_SHALLOW TRUE
    SYSTEM)
FetchContent_MakeAvailable(astcenc)
set_target_properties(${OPENBL_ASTCENC_TARGET} PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(${OPENBL_ASTCENC_TARGET} PRIVATE $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-w>)

# A cross-build (Android) cannot execute the shader compilers it builds for the
# target, so build host copies from the same fetched sources. The shader rules
# (cmake/Shaders.cmake) run these and depend on the target below.
if(CMAKE_CROSSCOMPILING)
    include(ExternalProject)
    set(host_tools_bin ${CMAKE_BINARY_DIR}/host-tools)
    if(CMAKE_HOST_WIN32)
        set(host_exe .exe)
    else()
        set(host_exe "")
    endif()
    set(host_glslang ${host_tools_bin}/glslang/StandAlone/glslang${host_exe})
    set(host_spirv_cross ${host_tools_bin}/spirv-cross/spirv-cross${host_exe})
    set(host_tools_args
        -DCMAKE_BUILD_TYPE=Release
        -DGLSLANG_SOURCE_DIR=${glslang_SOURCE_DIR}
        -DOPENBL_HOST_SPIRV_CROSS=${OPENBL_RHI_OPENGL})
    set(host_byproducts ${host_glslang})
    if(OPENBL_RHI_OPENGL)
        list(APPEND host_tools_args -DSPIRV_CROSS_SOURCE_DIR=${spirvcross_SOURCE_DIR})
        list(APPEND host_byproducts ${host_spirv_cross})
        set(OPENBL_HOST_SPIRV_CROSS ${host_spirv_cross})
    endif()
    ExternalProject_Add(openbl_host_shader_tools
        SOURCE_DIR ${CMAKE_SOURCE_DIR}/cmake/host-tools
        BINARY_DIR ${host_tools_bin}
        CMAKE_ARGS ${host_tools_args}
        INSTALL_COMMAND ""
        BUILD_BYPRODUCTS ${host_byproducts}
        EXCLUDE_FROM_ALL TRUE)
    set(OPENBL_HOST_GLSLANG ${host_glslang})
endif()

add_library(openbl_vma INTERFACE)
target_include_directories(openbl_vma SYSTEM INTERFACE ${vma_SOURCE_DIR}/include)

add_library(openbl_glm INTERFACE)
target_include_directories(openbl_glm SYSTEM INTERFACE ${glm_SOURCE_DIR})
target_compile_definitions(openbl_glm INTERFACE GLM_FORCE_DEPTH_ZERO_TO_ONE GLM_FORCE_RADIANS GLM_ENABLE_EXPERIMENTAL)
