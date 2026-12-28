# Runs SPIRV-Cross on one SPIR-V module, trying ESSL 3.00 first (the port's
# floor, docs/ANDROID_GLES.md §6) and falling back to ESSL 3.10 when the shader
# uses a construct ES 3.0 lacks (textureGather in the character-shadow pass).
# The version that succeeded is written to VERSION_FILE for EmbedShader.cmake.
#
#   cmake -DSPIRV_CROSS=... -DSPV=... -DESSL=... -DVERSION_FILE=... -P TranslateShader.cmake

if(NOT SPIRV_CROSS OR NOT SPV OR NOT ESSL OR NOT VERSION_FILE)
    message(FATAL_ERROR "TranslateShader.cmake: SPIRV_CROSS, SPV, ESSL and VERSION_FILE are required")
endif()

set(common --es --fixup-clipspace --glsl-emit-push-constant-as-ubo --combined-samplers-inherit-bindings)
execute_process(
    COMMAND "${SPIRV_CROSS}" "${SPV}" ${common} --version 300 --output "${ESSL}"
    RESULT_VARIABLE rc300 ERROR_VARIABLE err300)
if(rc300 EQUAL 0)
    file(WRITE "${VERSION_FILE}" "300\n")
    return()
endif()

execute_process(
    COMMAND "${SPIRV_CROSS}" "${SPV}" ${common} --version 310 --output "${ESSL}"
    RESULT_VARIABLE rc310 ERROR_VARIABLE err310)
if(rc310 EQUAL 0)
    file(WRITE "${VERSION_FILE}" "310\n")
    message(STATUS "TranslateShader: ESSL 310 needed: ${SPV}")
    return()
endif()

message(FATAL_ERROR "SPIRV-Cross failed for ${SPV}:\nESSL 300: ${err300}\nESSL 310: ${err310}")
