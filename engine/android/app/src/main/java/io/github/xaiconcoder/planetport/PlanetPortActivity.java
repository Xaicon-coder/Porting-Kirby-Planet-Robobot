package io.github.xaiconcoder.planetport;

import org.libsdl.app.SDLActivity;

/** SDL's activity, running libmain.so: the runtime and the game's recompiled code. */
public class PlanetPortActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        return new String[] {"SDL3", "main"};
    }
}
