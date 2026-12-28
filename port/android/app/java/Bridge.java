// Expose the native game calls to the two Android activities.
// The launcher asks for driver details. The game activity owns the running game.
package io.github.kirklandsig.halo2port;

import java.nio.charset.StandardCharsets;

final class Bridge {
    static void load() { System.loadLibrary("bridge"); }

    // The game's disc drive as a file that is open already, in the place of a folder's path (port/runtime/disc_image.h).
    // Keep the file open until the game has stopped.
    static String openFile(int descriptor) { return "descriptor:" + descriptor; }

    // Asks the native library to start the game and returns zero if it accepts the request.
    // The player's settings are names and values by turns. All go as null-terminated UTF-8 in one
    // array because JNI strings use modified UTF-8.
    static int start(String game, String saves, String... settings) {
        StringBuilder text = new StringBuilder();
        text.append("HALO2_PORT_DRIVE_D\0").append(game).append("\0HALO2_PORT_ROOT\0").append(saves)
                .append("\0PORT_ONLINE_ADDRESS\0off\0");
        for (String word : settings)
            text.append(word).append('\0');
        return launch(text.toString().getBytes(StandardCharsets.UTF_8));
    }

    private static native int launch(byte[] settings);

    // Return whether a film is showing. A tap during a film presses A
    // on the next read of slot zero if the film is still showing.
    static native boolean film(boolean tap);

    static native int pause();
    static native int resume();
    static native int stop();

    // True when the Java heap of this process may have come close to the game's memory: it has grown up to the part that has
    // to stay empty, or the system does not say (heap_loan.h). Stop the game then.
    static native boolean heapTooNear();

    // True as soon as the game starts stopping. Still call stop() before another start.
    static native boolean stoppingOrEnded();
    // Return true when the running game waits at least two seconds for the first
    // visible menu or level picture and no film is showing.
    static native boolean preparing();
    // Return true while the first player can look around in a level: not in a menu, a pause, a film or a scene that holds
    // the view.
    static native boolean mayLook();
    // The game's exit status once it has finished. The control calls above return their own status.
    static native int result();
    static native byte[] last();
    static native void window(Object surface);
    // Copy a Pad.snapshot() into the slot, or disconnect it if state is null.
    static native void pad(int slot, int[] state);
    // Return the stronger of the two motors, from 0 to 65535.
    static native int rumble(int slot);
    // Hand on a turn of the phone in radians, to the right and down as the player sees the picture.
    // Return whether the game takes such turns now. Two zeros only ask.
    static native boolean tilt(float right, float down);
    static native byte[] driver();
    // Say whether an open file is an image of the player's disc that the game can play from, by the name the player knows.
    // The first line is "whole", and each other one has where a file of the game begins in the image, its length and its
    // name. Or it is "unusable", and the second line says why.
    static native byte[] image(int descriptor, byte[] name);
}
