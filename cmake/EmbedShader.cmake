# Turns the glslang SPIR-V header and the SPIRV-Cross GLSL ES output into the
# one header openbl_add_shader produces: the SPIR-V array, the ESSL source, the
# image table (name -> texture unit) and a ShaderCode constant joining them.
#
#   cmake -DSPV_HEADER=... -DESSL=... -DREFLECT=... -DSYMBOL=... -DOUTPUT=...
#         -DSOURCE=... -DSTAGE=... -DENTRY=... [-DES_VERSION=310] -P EmbedShader.cmake
#
# ESSL and REFLECT may be empty (a build without the GLES backend): the header
# then carries an empty ESSL source and an empty image table, so the same
# renderer code compiles for either backend.

cmake_policy(SET CMP0057 NEW)
if(NOT SPV_HEADER OR NOT SYMBOL OR NOT OUTPUT)
    message(FATAL_ERROR "EmbedShader.cmake: SPV_HEADER, SYMBOL and OUTPUT are required")
endif()

file(READ "${SPV_HEADER}" spv_text)
# The array is inline constexpr so the ShaderCode constant below can refer to
# it from every translation unit that includes this header (ODR-safe).
string(REPLACE "const uint32_t ${SYMBOL}[] =" "inline constexpr std::uint32_t ${SYMBOL}[] =" spv_text "${spv_text}")
string(REPLACE "#pragma once" "" spv_text "${spv_text}")

# The images the shader samples, from SPIRV-Cross's reflection JSON: each
# separate image's name and binding (the texture unit). The combined samplers
# SPIRV-Cross emits are named SPIRV_Cross_Combined<image><sampler>, so the
# backend matches the image name as a prefix. The sampler names are kept too:
# the ESSL cleanup below merges an image's dummy combined sampler (from Load/
# texelFetch) into its real sampler when the shader has both, because GLES
# counts every combined sampler uniform against the 16-sampler fragment limit.
set(images_text "")
set(image_count 0)
set(image_names "")
set(sampler_names "")
if(REFLECT AND EXISTS "${REFLECT}")
    file(READ "${REFLECT}" json)
    string(JSON n ERROR_VARIABLE json_err LENGTH "${json}" "separate_images")
    if(NOT json_err AND n GREATER 0)
        math(EXPR last "${n} - 1")
        foreach(i RANGE ${last})
            string(JSON name GET "${json}" "separate_images" ${i} "name")
            string(JSON binding GET "${json}" "separate_images" ${i} "binding")
            string(APPEND images_text "    {\"${name}\", ${binding}},\n")
            list(APPEND image_names "${name}")
            math(EXPR image_count "${image_count} + 1")
        endforeach()
    endif()
    string(JSON sn ERROR_VARIABLE json_s_err LENGTH "${json}" "separate_samplers")
    if(NOT json_s_err AND sn GREATER 0)
        math(EXPR slast "${sn} - 1")
        foreach(i RANGE ${slast})
            string(JSON sname GET "${json}" "separate_samplers" ${i} "name")
            list(APPEND sampler_names "${sname}")
        endforeach()
    endif()
endif()
if(image_count EQUAL 0)
    set(images_text "    {\"\", 0},\n")
endif()

# The ESSL source as a C string, in chunks small enough for MSVC's 64 KB
# string-literal limit (the largest shader is about 156 KB).
function(encode_source path result)
    set(es_text "")
    file(READ "${path}" raw)
    # The renderer needs highp for world coordinates and reversed depth
    # (docs/ANDROID_GLES.md §5); SPIRV-Cross's CLI has no precision option, so
    # raise the fragment stage's default here.
    string(REPLACE "precision mediump float;" "precision highp float;" raw "${raw}")
    # Merge an image's dummy combined sampler (Load/texelFetch) into its real
    # sampler when the shader uses the image both ways (the lightmap): both are
    # the same GL texture and unit, and each uniform counts against GLES's 16
    # fragment sampler limit (docs/ANDROID_GLES.md §15).
    foreach(img ${image_names})
        set(dummy "SPIRV_Cross_Combined${img}SPIRV_Cross_DummySampler")
        set(real "")
        foreach(smp ${sampler_names})
            set(candidate "SPIRV_Cross_Combined${img}${smp}")
            if(raw MATCHES "${candidate}")
                set(real "${candidate}")
            endif()
        endforeach()
        if(NOT real STREQUAL "" AND raw MATCHES "${dummy}")
            string(REGEX REPLACE "[^\n]*${dummy};[ \t\r]*\n" "" raw "${raw}")
            string(REPLACE "${dummy}" "${real}" raw "${raw}")
        endif()
    endforeach()
    string(LENGTH "${raw}" raw_len)
    set(chunk_size 8000)
    set(pos 0)
    while(pos LESS raw_len)
        string(SUBSTRING "${raw}" ${pos} ${chunk_size} chunk)
        string(REPLACE "\\" "\\\\" chunk "${chunk}")
        string(REPLACE "\"" "\\\"" chunk "${chunk}")
        string(REPLACE "\r" "\\r" chunk "${chunk}")
        string(REPLACE "\n" "\\n" chunk "${chunk}")
        string(APPEND es_text "    \"${chunk}\"\n")
        math(EXPR pos "${pos} + ${chunk_size}")
    endwhile()
    set(${result} "${es_text}" PARENT_SCOPE)
endfunction()
set(es_text "    \"\"\n")
set(storage_text "    \"\"\n")
if(ESSL AND EXISTS "${ESSL}")
    encode_source("${ESSL}" es_text)
    if(STORAGE_ESSL AND "openbl_shader_data" IN_LIST image_names)
        encode_source("${STORAGE_ESSL}" storage_text)
    endif()
endif()

if(ES_VERSION_FILE AND EXISTS "${ES_VERSION_FILE}")
    file(STRINGS "${ES_VERSION_FILE}" ES_VERSION LIMIT_COUNT 1)
endif()
if(NOT ES_VERSION)
    set(ES_VERSION 300)
endif()

set(header "// Generated by openbl_add_shader from ${SOURCE} (${STAGE}, ${ENTRY}). Do not edit.\n")
string(APPEND header "#pragma once\n\n")
string(APPEND header "#include <cstddef>\n#include <cstdint>\n#include <span>\n\n")
string(APPEND header "#include \"openbl/rhi/rhi.hpp\"\n\n")
string(APPEND header "${spv_text}\n")
string(APPEND header "inline constexpr char ${SYMBOL}_es[] =\n${es_text};\n\n")
string(APPEND header "inline constexpr char ${SYMBOL}_storage[] =\n${storage_text};\n\n")
string(APPEND header "inline constexpr openbl::rhi::ShaderImageBinding ${SYMBOL}_es_images[] = {\n${images_text}};\n")
string(APPEND header "inline constexpr std::size_t ${SYMBOL}_es_image_count = ${image_count};\n\n")
string(APPEND header "inline constexpr openbl::rhi::ShaderCode ${SYMBOL}_code = {\n")
string(APPEND header "    ${SYMBOL},\n")
string(APPEND header "    ${SYMBOL}_es,\n")
string(APPEND header "    std::span<const openbl::rhi::ShaderImageBinding>(${SYMBOL}_es_images, ${SYMBOL}_es_image_count),\n")
string(APPEND header "    ${ES_VERSION},\n")
string(APPEND header "    ${SYMBOL}_storage,\n")
string(APPEND header "};\n")

file(WRITE "${OUTPUT}" "${header}")
