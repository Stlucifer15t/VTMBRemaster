# Runs SPIRV-Cross on one SPIR-V module to GLSL ES 3.10.
#
# ESSL 3.10, not 3.00: the two shader stages are translated separately, and
# only 3.10 emits layout(location) on varyings, which the GLES 3.1+ linker uses
# to match vertex outputs with fragment inputs (3.00 matches them by name, and
# SPIRV-Cross names the two sides differently). The character-shadow pass also
# needs textureGather, another 3.10 feature. The phone's Mali is GLES 3.2.
# The version is written to VERSION_FILE for EmbedShader.cmake.
#
#   cmake -DSPIRV_CROSS=... -DSPV=... -DESSL=... -DVERSION_FILE=... -P TranslateShader.cmake

if(NOT SPIRV_CROSS OR NOT SPV OR NOT ESSL OR NOT VERSION_FILE)
    message(FATAL_ERROR "TranslateShader.cmake: SPIRV_CROSS, SPV, ESSL and VERSION_FILE are required")
endif()

execute_process(
    COMMAND "${SPIRV_CROSS}" "${SPV}" --es --version 310 --fixup-clipspace
            --glsl-emit-push-constant-as-ubo --combined-samplers-inherit-bindings
            --output "${ESSL}"
    RESULT_VARIABLE rc ERROR_VARIABLE err)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "SPIRV-Cross failed for ${SPV}: ${err}")
endif()
file(WRITE "${VERSION_FILE}" "310\n")
