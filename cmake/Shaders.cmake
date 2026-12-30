# Compiles HLSL shaders to SPIR-V headers at build time with glslang, and (when
# the GLES backend is built) translates the same SPIR-V to GLSL ES with
# SPIRV-Cross. One generated header per entry point carries both backends'
# code and a ShaderCode constant joining them (cmake/EmbedShader.cmake).
#
#   openbl_add_shader(<target> <file.hlsl> <stage> <entry point> <symbol> [<included file>...])
#
# Generates <symbol>.h in the target's binary directory, defining
# `inline constexpr std::uint32_t <symbol>[]` (SPIR-V), `<symbol>_es` (ESSL,
# empty without the GLES backend), `<symbol>_es_images` (image name -> texture
# unit) and `inline constexpr openbl::rhi::ShaderCode <symbol>_code`, and adds
# that directory to the target's include path.
function(openbl_add_shader target source stage entry symbol)
    if(NOT OPENBL_BUILD_GAME)
        return()
    endif()
    if(CMAKE_CROSSCOMPILING)
        # The compiler is a program this build produces and runs during itself,
        # so a cross-build cannot use the target's own glslang: Dependencies.cmake
        # builds host copies of glslang and SPIRV-Cross from the same pinned
        # sources (cmake/host-tools).
        if(NOT OPENBL_HOST_GLSLANG OR (OPENBL_RHI_OPENGL AND NOT OPENBL_HOST_SPIRV_CROSS))
            message(FATAL_ERROR
                "openbl_add_shader(${symbol}): a cross-build needs the host shader tools "
                "(cmake/Dependencies.cmake builds them when OPENBL_BUILD_GAME is on)")
        endif()
        set(glslang_tool "${OPENBL_HOST_GLSLANG}")
        set(tool_deps openbl_host_shader_tools "${OPENBL_HOST_GLSLANG}")
        if(OPENBL_RHI_OPENGL)
            set(spirv_cross_tool "${OPENBL_HOST_SPIRV_CROSS}")
            list(APPEND tool_deps "${OPENBL_HOST_SPIRV_CROSS}")
        endif()
    else()
        if(NOT TARGET glslang-standalone)
            message(FATAL_ERROR
                "openbl_add_shader(${target}): there is no glslang-standalone target to compile ${source} with")
        endif()
        set(glslang_tool $<TARGET_FILE:glslang-standalone>)
        set(tool_deps glslang-standalone)
        if(OPENBL_RHI_OPENGL)
            if(NOT TARGET spirv-cross)
                message(FATAL_ERROR
                    "openbl_add_shader(${target}): the GLES backend needs the spirv-cross target")
            endif()
            set(spirv_cross_tool $<TARGET_FILE:spirv-cross>)
            list(APPEND tool_deps spirv-cross)
        endif()
    endif()

    set(out_dir ${CMAKE_CURRENT_BINARY_DIR}/shaders)
    set(spv ${out_dir}/${symbol}.spv)
    set(spv_header ${out_dir}/${symbol}.spv.h)
    set(essl ${out_dir}/${symbol}.essl)
    set(essl_version ${out_dir}/${symbol}.essl_version)
    set(reflect ${out_dir}/${symbol}.reflect.json)
    set(output ${out_dir}/${symbol}.h)
    get_filename_component(source_abs ${source} ABSOLUTE)
    set(shader_data_def)
    if(OPENBL_SHADER_DATA_TEXTURE)
        list(APPEND shader_data_def -DOPENBL_SHADER_DATA_TEXTURE=1)
    endif()

    # The GLES backend reads GLSL ES 3.10 (cmake/TranslateShader.cmake: varyings
    # link by layout(location), which 3.00 does not have). The clip-space fixup
    # keeps the reversed depth. No --flip-vert-y: the projection is already
    # Y-flipped for Vulkan, so the GL framebuffer is upside down in GL terms
    # (row 0 = the scene's top, as Vulkan's SV_Position expects) and
    # end_frame() flips it when presenting.
    set(essl_commands)
    set(storage_essl "")
    if(OPENBL_RHI_OPENGL)
        set(essl_commands
            COMMAND ${CMAKE_COMMAND}
                    -DSPIRV_CROSS=${spirv_cross_tool}
                    -DSPV=${spv}
                    -DESSL=${essl}
                    -DVERSION_FILE=${essl_version}
                    -P ${PROJECT_SOURCE_DIR}/cmake/TranslateShader.cmake
            COMMAND ${spirv_cross_tool} ${spv} --reflect --output ${reflect})
        set(storage_essl ${out_dir}/${symbol}.storage.essl)
        list(APPEND essl_commands
            COMMAND ${glslang_tool} -V -D -DOPENBL_SHADER_DATA_TEXTURE=1 -DOPENBL_SHADER_DATA_BUFFER_VIEW=1
                    -S ${stage} -e ${entry} --target-env vulkan1.1
                    -I${PROJECT_SOURCE_DIR}/shaders -o ${spv}.storage ${source_abs}
            COMMAND ${CMAKE_COMMAND} -DSPIRV_CROSS=${spirv_cross_tool} -DSPV=${spv}.storage
                    -DESSL=${storage_essl} -DVERSION_FILE=${essl_version}
                    -P ${PROJECT_SOURCE_DIR}/cmake/TranslateShader.cmake)
    endif()

    # Dual builds keep native Vulkan storage buffers. Only the module
    # translated to GLES needs the texture compatibility definitions.
    set(header_def ${shader_data_def})
    if(OPENBL_RHI_OPENGL AND OPENBL_RHI_VULKAN)
        set(header_def)
    endif()
    add_custom_command(
        OUTPUT ${output}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${out_dir}
        # SPIR-V 1.3: Vulkan 1.1's ceiling (1.4 needs VK_KHR_spirv_1_4), so the
        # same shaders run on a 1.1 device with dynamic rendering and
        # synchronization2 (src/rhi/vulkan/vulkan_device.cpp) and on 1.3.
        COMMAND ${glslang_tool} -V -D ${shader_data_def} -S ${stage} -e ${entry} --target-env vulkan1.1
                -I${PROJECT_SOURCE_DIR}/shaders -o ${spv} ${source_abs}
        COMMAND ${glslang_tool} -V -D ${header_def} -S ${stage} -e ${entry} --target-env vulkan1.1
                -I${PROJECT_SOURCE_DIR}/shaders --vn ${symbol} -o ${spv_header} ${source_abs}
        ${essl_commands}
        COMMAND ${CMAKE_COMMAND}
                -DSPV_HEADER=${spv_header}
                -DSTORAGE_ESSL=${storage_essl}
                -DESSL=${essl}
                -DREFLECT=${reflect}
                -DSYMBOL=${symbol}
                -DOUTPUT=${output}
                -DSOURCE=${source}
                -DSTAGE=${stage}
                -DENTRY=${entry}
                -DES_VERSION_FILE=${essl_version}
                -P ${PROJECT_SOURCE_DIR}/cmake/EmbedShader.cmake
        DEPENDS ${source_abs} ${PROJECT_SOURCE_DIR}/shaders/color.hlsli ${PROJECT_SOURCE_DIR}/shaders/envmap.hlsli ${PROJECT_SOURCE_DIR}/shaders/shader_data.hlsli
                ${PROJECT_SOURCE_DIR}/cmake/EmbedShader.cmake ${PROJECT_SOURCE_DIR}/cmake/TranslateShader.cmake
                ${ARGN} ${tool_deps}
        COMMENT "Compiling shader ${source} (${stage}, ${entry})"
        VERBATIM)
    target_sources(${target} PRIVATE ${output})
    target_include_directories(${target} PRIVATE ${out_dir})
endfunction()
