# VTMBProbe: Milestone 1 of docs/ANDROID_GLES.md. A window, a GLES context, the
# driver's own account of itself, and a log file the user can send without a PC.
#
# On Android this is a shared library, because SDL's Java side loads the program
# as `libopenbl_probe.so` (android/VTMBProbeActivity.getLibraries()); elsewhere it
# is an ordinary executable, so the same code can be run on a desktop to check the
# log's shape before a phone is involved.
set(OPENBL_PROBE_SOURCES main.cpp mount_probe.cpp vulkan_probe.cpp)

if(ANDROID)
    add_library(openbl_probe SHARED ${OPENBL_PROBE_SOURCES})
else()
    add_executable(openbl_probe ${OPENBL_PROBE_SOURCES})
endif()
target_link_libraries(openbl_probe PRIVATE
    openbl::core openbl::formats openbl::platform openbl::rhi openbl::vfs openbl_options
    SDL3::SDL3-static ${CMAKE_DL_LIBS})

if(ANDROID)
    # __android_log_print, so that the same lines reach logcat.
    find_library(OPENBL_ANDROID_LOG_LIBRARY NAMES log)
    if(OPENBL_ANDROID_LOG_LIBRARY)
        target_link_libraries(openbl_probe PRIVATE ${OPENBL_ANDROID_LOG_LIBRARY})
    endif()
endif()

# src/probe/vulkan_probe.cpp asks the driver what it supports (docs/ANDROID_GLES.md
# §1.1). It needs only the headers: the loader is opened at run time, so a device
# without Vulkan is answered in the log rather than at link time.
if(TARGET Vulkan::Headers)
    target_link_libraries(openbl_probe PRIVATE Vulkan::Headers)
    target_compile_definitions(openbl_probe PRIVATE OPENBL_HAVE_VULKAN_HEADERS=1)
endif()
