package org.openbl.probe;

import org.libsdl.app.SDLActivity;

/**
 * SDL loads its own Java side and then the native library this names.
 *
 * SDL3 is built static (cmake/Dependencies.cmake sets SDL_SHARED OFF), so there
 * is no libSDL3.so to load: the default getLibraries() of {"SDL3", "main"} is
 * wrong for this program and says what is really there instead.
 */
public class VTMBProbeActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        return new String[] { "openbl_probe" };
    }
}
