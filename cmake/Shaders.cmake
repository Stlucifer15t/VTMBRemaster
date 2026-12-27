# Compiles HLSL shaders to SPIR-V headers at build time with glslang.
#
#   openbl_add_shader(<target> <file.hlsl> <stage> <entry point> <symbol> [<included file>...])
#
# Generates <symbol>.h in the target's binary directory, defining
# `const uint32_t <symbol>[]`, and adds that directory to the target's include path.
function(openbl_add_shader target source stage entry symbol)
    if(NOT OPENBL_BUILD_GAME)
        return()
    endif()
    if(NOT TARGET glslang-standalone)
        # The compiler is a program this build produces and runs during itself, so a
        # cross-build has none: glslang leaves its StandAlone out of an Android build,
        # and the CI run of 2026-12-27 said so at generate time ("No target
        # "glslang-standalone"", from src/editor/CMakeLists.txt:18).
        #
        # Skipping the call is what an Android build of Milestone 1 needs and nothing
        # more: `openbl::rhi` asks for a shader only for the Vulkan backend's gamma pass
        # (src/rhi/CMakeLists.txt:24, inside `if(OPENBL_RHI_VULKAN)`), and the GLES
        # backend does not compile a shader yet (docs/ANDROID_GLES.md §6). A source that
        # later includes a header that was not generated fails to compile, which is the
        # right place to discover it — and the day a host glslang is built for the
        # cross-build (docs/ANDROID_GLES.md §5's SPIRV-Cross route needs one too), this
        # branch stops being taken by itself.
        if(CMAKE_CROSSCOMPILING)
            message(STATUS "openbl_add_shader(${symbol}): no host glslang in a cross-build, skipped")
            return()
        endif()
        # A native build without it is a configuration mistake, not a platform fact.
        message(FATAL_ERROR
            "openbl_add_shader(${target}): there is no glslang-standalone target to compile ${source} with")
    endif()
    set(out_dir ${CMAKE_CURRENT_BINARY_DIR}/shaders)
    set(output ${out_dir}/${symbol}.h)
    get_filename_component(source_abs ${source} ABSOLUTE)
    set(shader_data_def)
    if(OPENBL_SHADER_DATA_TEXTURE)
        list(APPEND shader_data_def -DOPENBL_SHADER_DATA_TEXTURE=1)
    endif()
    add_custom_command(
        OUTPUT ${output}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${out_dir}
        # SPIR-V 1.3: Vulkan 1.1's ceiling (1.4 needs VK_KHR_spirv_1_4), so the
        # same shaders run on a 1.1 device with dynamic rendering and
        # synchronization2 (src/rhi/vulkan/vulkan_device.cpp) and on 1.3.
        COMMAND $<TARGET_FILE:glslang-standalone> -V -D ${shader_data_def} -S ${stage} -e ${entry} --target-env vulkan1.1
                -I${PROJECT_SOURCE_DIR}/shaders --vn ${symbol} -o ${output} ${source_abs}
        DEPENDS ${source_abs} ${PROJECT_SOURCE_DIR}/shaders/color.hlsli ${PROJECT_SOURCE_DIR}/shaders/shader_data.hlsli ${ARGN} glslang-standalone
        COMMENT "Compiling shader ${source} (${stage}, ${entry})"
        VERBATIM)
    target_sources(${target} PRIVATE ${output})
    target_include_directories(${target} PRIVATE ${out_dir})
endfunction()
