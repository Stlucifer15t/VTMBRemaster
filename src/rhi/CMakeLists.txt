# The rendering hardware interface: the objects, and one backend each (rhi.hpp).
#
# Which backends are built is a build choice, not a source one: a desktop build
# has Vulkan, an Android build has OpenGL ES, and a build of both is what
# docs/ANDROID_GLES.md §4.2 plans for. `openbl::rhi` is one target either way, so
# nothing above it changes.
option(OPENBL_RHI_VULKAN "Build the Vulkan backend (needs volk, VMA and the Vulkan headers)" ON)
option(OPENBL_RHI_OPENGL "Build the OpenGL ES backend (Android)" OFF)
# GLES 3.0 has no SSBOs: per-draw shader data (CommandList::set_shader_data)
# goes into a RGBA32UI texture instead of a structured buffer, and the shaders
# read it with texelFetch (shaders/shader_data.hlsli). The Vulkan backend also
# implements this path so it can be built and compared against the default.
option(OPENBL_SHADER_DATA_TEXTURE "Store per-draw shader data in an RGBA32UI texture (GLES mode)" OFF)

if(NOT OPENBL_RHI_VULKAN AND NOT OPENBL_RHI_OPENGL)
    message(FATAL_ERROR "rhi: at least one backend must be built (OPENBL_RHI_VULKAN or OPENBL_RHI_OPENGL)")
endif()

add_library(openbl_rhi format.cpp)
add_library(openbl::rhi ALIAS openbl_rhi)

target_include_directories(openbl_rhi PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(openbl_rhi PUBLIC openbl::platform PRIVATE openbl::core openbl_options)

if(OPENBL_RHI_VULKAN)
    target_sources(openbl_rhi PRIVATE vulkan/vulkan_device.cpp vulkan/vma_impl.cpp)
    target_link_libraries(openbl_rhi PRIVATE volk openbl_vma)
    # The output gamma's pass (Device::set_output_gamma).
    openbl_add_shader(openbl_rhi ${PROJECT_SOURCE_DIR}/shaders/gamma.hlsl vert vs_main openbl_gamma_vs)
    openbl_add_shader(openbl_rhi ${PROJECT_SOURCE_DIR}/shaders/gamma.hlsl frag ps_main openbl_gamma_ps)
    if(OPENBL_SHADER_DATA_TEXTURE)
        target_compile_definitions(openbl_rhi PRIVATE OPENBL_SHADER_DATA_TEXTURE=1)
    endif()
    # Vulkan functions come from volk; VMA must not link or fetch them itself.
    target_compile_definitions(openbl_rhi PRIVATE VMA_STATIC_VULKAN_FUNCTIONS=0 VMA_DYNAMIC_VULKAN_FUNCTIONS=0)

    if(MSVC)
        set_source_files_properties(vulkan/vma_impl.cpp PROPERTIES COMPILE_OPTIONS "/W0")
    else()
        set_source_files_properties(vulkan/vma_impl.cpp PROPERTIES COMPILE_OPTIONS "-w")
    endif()
endif()

if(OPENBL_RHI_OPENGL)
    target_sources(openbl_rhi PRIVATE opengl/gles_device.cpp)
    if(CMAKE_SYSTEM_NAME STREQUAL "Android")
        # The NDK's headers and stub library: the real driver comes from the
        # device at run time. The context itself is SDL's (platform::GlesContext),
        # so EGL is not needed here.
        find_library(OPENBL_GLES3_LIBRARY NAMES GLESv3)
        if(NOT OPENBL_GLES3_LIBRARY)
            message(FATAL_ERROR "rhi: this NDK has no libGLESv3 to link against")
        endif()
        target_link_libraries(openbl_rhi PRIVATE ${OPENBL_GLES3_LIBRARY})
        target_compile_definitions(openbl_rhi PRIVATE OPENBL_HAVE_GLES=1)
    endif()
endif()
