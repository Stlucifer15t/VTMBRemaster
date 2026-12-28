add_library(openbl_platform desktop.cpp window.cpp)
add_library(openbl::platform ALIAS openbl_platform)

target_include_directories(openbl_platform PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(openbl_platform PRIVATE openbl_options SDL3::SDL3-static Vulkan::Headers)
if(ANDROID)
    # __android_log_print: the log goes to logcat as well as to log.txt.
    find_library(OPENBL_PLATFORM_LOG_LIBRARY NAMES log)
    if(OPENBL_PLATFORM_LOG_LIBRARY)
        target_link_libraries(openbl_platform PRIVATE ${OPENBL_PLATFORM_LOG_LIBRARY})
    endif()
endif()
