// Expose the native game calls to the two Android activities.
// The launcher asks for driver details. The game activity owns the running game.
package io.github.kirklandsig.halo2port;

import java.nio.charset.StandardCharsets;

final class Bridge {
    static void load() { System.loadLibrary("bridge"); }

    // Asks the native library to start the game and returns zero if it accepts the request.
    // The game and save paths use null-terminated UTF-8 because JNI strings use modified UTF-8.
    static int start(String game, String saves) {
        return launch((game + '\0').getBytes(StandardCharsets.UTF_8),
                (saves + '\0').getBytes(StandardCharsets.UTF_8));
    }

    private static native int launch(byte[] game, byte[] saves);

    // Return whether a film is showing. A tap during a film presses A
    // on the next read of slot zero if the film is still showing.
    static native boolean film(boolean tap);

    static native int pause();
    static native int resume();
    static native int stop();

    // True as soon as the game starts stopping. Still call stop() before another start.
    static native boolean stoppingOrEnded();
    // Return true when the running game waits at least two seconds for the first
    // visible menu or level picture and no film is showing.
    static native boolean preparing();
    // The game's exit status once it has finished. The control calls above return their own status.
    static native int result();
    static native byte[] last();
    static native void window(Object surface);
    // Copy a Pad.snapshot() into the slot, or disconnect it if state is null.
    static native void pad(int slot, int[] state);
    // Return the stronger of the two motors, from 0 to 65535.
    static native int rumble(int slot);
    static native byte[] driver();
}
