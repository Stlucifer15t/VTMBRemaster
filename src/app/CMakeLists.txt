# The game itself.
if(ANDROID)
    # On Android SDL's Java side loads the program as a shared library
    # (android/game's activity: org.libsdl.app.SDLActivity.getLibraries()).
    add_library(openbl_vtmb SHARED main.cpp camera.cpp drive.cpp render_thread.cpp)
    # The Android game packages this single native library. Keep its load
    # segments compatible with 4 KB and 16 KB devices even with NDK r27.
    target_link_options(openbl_vtmb PRIVATE "-Wl,-z,max-page-size=16384" "-Wl,-z,common-page-size=16384")
    set(OPENBL_GAME_TARGET openbl_vtmb)
else()
    add_executable(VTMBRemastered main.cpp camera.cpp drive.cpp render_thread.cpp)
    set(OPENBL_GAME_TARGET VTMBRemastered)
endif()
target_link_libraries(${OPENBL_GAME_TARGET} PRIVATE openbl::core openbl::render openbl::sim openbl::script openbl::game openbl::ui openbl::audio openbl::vfs openbl::platform openbl_glm openbl_options SDL3::SDL3-static)
if(MSVC)
    # main.cpp holds more sections than an object file takes by default.
    target_compile_options(${OPENBL_GAME_TARGET} PRIVATE /bigobj)
endif()

openbl_add_shader(${OPENBL_GAME_TARGET} ${PROJECT_SOURCE_DIR}/shaders/textured.hlsl vert vs_main openbl_textured_vs)
openbl_add_shader(${OPENBL_GAME_TARGET} ${PROJECT_SOURCE_DIR}/shaders/textured.hlsl frag ps_main openbl_textured_ps)

if(WIN32)
    # A console program, so that a terminal shows its output and waits for it;
    # started from the desktop it has no console window (app.manifest,
    # platform::log_without_terminal). SDL3 does not need SDL_main with a
    # plain main().
    target_sources(${OPENBL_GAME_TARGET} PRIVATE app.manifest)
    set_target_properties(${OPENBL_GAME_TARGET} PROPERTIES WIN32_EXECUTABLE OFF)
endif()
