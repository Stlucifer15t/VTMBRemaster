# The rendering hardware interface: the objects, and one backend each (rhi.hpp).
#
# Which backends are built is chosen by the options in the top-level
# CMakeLists.txt (OPENBL_RHI_VULKAN, OPENBL_RHI_OPENGL, OPENBL_SHADER_DATA_TEXTURE),
# so Dependencies.cmake can see them before this directory is added.

if(NOT OPENBL_RHI_VULKAN AND NOT OPENBL_RHI_OPENGL)
    message(FATAL_ERROR "rhi: at least one backend must be built (OPENBL_RHI_VULKAN or OPENBL_RHI_OPENGL)")
endif()

add_library(openbl_rhi format.cpp)
add_library(openbl::rhi ALIAS openbl_rhi)

target_include_directories(openbl_rhi PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(openbl_rhi PUBLIC openbl::platform PRIVATE openbl::core openbl_options)

# The output gamma's pass (Device::set_output_gamma), used by both backends.
openbl_add_shader(openbl_rhi ${PROJECT_SOURCE_DIR}/shaders/gamma.hlsl vert vs_main openbl_gamma_vs)
openbl_add_shader(openbl_rhi ${PROJECT_SOURCE_DIR}/shaders/gamma.hlsl frag ps_main openbl_gamma_ps)
# GLES presents the offscreen frame with a full-screen textured draw rather than
# a blit to the EGL window surface.
openbl_add_shader(openbl_rhi ${PROJECT_SOURCE_DIR}/shaders/present.hlsl vert vs_main openbl_present_vs)
openbl_add_shader(openbl_rhi ${PROJECT_SOURCE_DIR}/shaders/present.hlsl frag ps_main openbl_present_ps)
if(OPENBL_SHADER_DATA_TEXTURE AND NOT OPENBL_RHI_OPENGL)
    target_compile_definitions(openbl_rhi PRIVATE OPENBL_SHADER_DATA_TEXTURE=1)
endif()

if(OPENBL_RHI_VULKAN)
    target_sources(openbl_rhi PRIVATE vulkan/vulkan_device.cpp vulkan/vma_impl.cpp)
    target_compile_definitions(openbl_rhi PUBLIC OPENBL_HAVE_VULKAN_BACKEND=1)
    target_link_libraries(openbl_rhi PRIVATE volk openbl_vma)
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
    # Lets a caller (src/app/main.cpp) know --backend gles can be used.
    target_compile_definitions(openbl_rhi PUBLIC OPENBL_HAVE_GLES_BACKEND=1)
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
