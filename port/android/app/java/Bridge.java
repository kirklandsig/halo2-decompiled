// Expose the native game calls to the two Android activities.
// The launcher asks for driver details. The game activity owns the running game.
package io.github.kirklandsig.halo2port;

import java.nio.charset.StandardCharsets;

final class Bridge {
    static void load() { System.loadLibrary("bridge"); }

    // JNI strings use modified UTF-8. Both paths and log bytes use ordinary UTF-8.
    static int start(String game, String saves) {
        return launch((game + '\0').getBytes(StandardCharsets.UTF_8),
                (saves + '\0').getBytes(StandardCharsets.UTF_8));
    }

    private static native int launch(byte[] game, byte[] saves);
    static native boolean film(boolean tap);
    static native int pause();
    static native int resume();
    static native int stop();
    static native boolean ended();
    static native boolean preparing();
    static native int result();
    static native byte[] last();
    static native void window(Object surface);
    static native void pad(int slot, int[] state);
    static native int rumble(int slot);
    static native byte[] driver();
}
