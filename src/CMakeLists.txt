add_subdirectory(core)
add_subdirectory(formats)
add_subdirectory(vfs)
add_subdirectory(anim)
add_subdirectory(particles)
add_subdirectory(sim)
add_subdirectory(script)
add_subdirectory(game)
add_subdirectory(modding)
if(OPENBL_WITH_FFMPEG)
    add_subdirectory(media)
endif()

# The window and the device are what the probe of Milestone 1 is made of, so
# they come with either build (docs/ANDROID_GLES.md §9).
if(OPENBL_BUILD_GAME OR OPENBL_BUILD_PROBE)
    add_subdirectory(platform)
    add_subdirectory(rhi)
endif()

if(OPENBL_BUILD_GAME)
    add_subdirectory(audio)
    add_subdirectory(render)
    add_subdirectory(ui)
    add_subdirectory(app)
    if(NOT ANDROID)
        # The mod editor is a desktop program (docs/ANDROID_GLES.md §8).
        add_subdirectory(editor)
    endif()
endif()

if(OPENBL_BUILD_PROBE)
    add_subdirectory(probe)
endif()
