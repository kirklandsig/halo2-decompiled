// Expose the native game calls to the launcher and the game activity.
// The launcher asks about the graphics driver and about disc images. The game activity owns the running game.
package io.github.kirklandsig.halo2port;

import java.nio.charset.StandardCharsets;

final class Bridge {
    static void load() { System.loadLibrary("bridge"); }

    // The game's disc drive as a file that is open already, in the place of a folder's path (port/runtime/disc_image.h).
    // Keep the file open until stop() returns.
    static String openFile(int descriptor) { return "descriptor:" + descriptor; }

    // Asks the native library to start the game and returns zero if it accepts the request.
    // The player's settings are names and values by turns. Three pairs go before them: where the game's files are,
    // the save folder and the System Link switch. With more than 32 pairs in all (MOST_SETTINGS, bridge.c) it returns -1.
    // All go as null-terminated UTF-8 in one array because JNI strings use modified UTF-8.
    static int start(String game, String saves, boolean systemLink, String... settings) {
        StringBuilder text = new StringBuilder();
        text.append("HALO2_PORT_DRIVE_D\0").append(game).append("\0HALO2_PORT_ROOT\0").append(saves)
                .append("\0PORT_ONLINE_WIFI\0").append(systemLink ? '1' : '0').append('\0');
        for (String word : settings)
            text.append(word).append('\0');
        return launch(text.toString().getBytes(StandardCharsets.UTF_8));
    }

    private static native int launch(byte[] settings);

    // Return whether a film is showing. A tap during a film presses A
    // on the next read of slot zero if the film is still showing.
    static native boolean film(boolean tap);

    // Pause the game, let it go on, or stop it. Each returns 0 on success and -1 on failure.
    // Each can wait for a frame, so make these calls one after another on a thread that may wait.
    // After a failed stop, threads of the game may still run.
    static native int pause();
    static native int resume();
    static native int stop();

    // Ask the game to end as the close of a PC's window does. It is silent meanwhile. With HALO2_PORT_WINDOW_CLOSE=now
    // it stops at the next frame. Otherwise a solo campaign tries to save the last checkpoint. It waits six seconds
    // after leaving the level, or 30 seconds if the level stays open, counting at most one second between frames.
    // In a session with other machines it tries to leave first. Anywhere else it stops at its next frame.
    // Returns zero when it has asked, or -1 when there is no running game to ask.
    static native int close();

    // Closes the game and waits until it begins to stop. Returns true then. Returns false when the game could not be asked,
    // when it still runs after mostMs, when the Java heap comes too near to its memory or when this thread is interrupted.
    // Call stop() in any case. Not for the UI thread.
    static boolean closeAndWait(int mostMs) {
        if (close() != 0)
            return false;
        long began = System.nanoTime();
        while (!stoppingOrEnded()) {
            if (heapTooNear() || (System.nanoTime() - began) / 1000000 >= mostMs)
                return false;
            try {
                Thread.sleep(50);
            } catch (InterruptedException interrupted) {
                return false;
            }
        }
        return true;
    }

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
    // True while the player on the touch controls can fire a weapon in each hand.
    static native boolean twoWeapons();
    // The game's exit status once it has finished. The control calls above return their own status.
    static native int result();
    // Return the end of the game's log as UTF-8, with picture counts and times if the report can be built.
    // It can be read during a run and after it. Save it before the next start.
    static native byte[] last();
    // Give the game the Surface to draw on, or take it away with null. The call normally waits until the old Surface
    // is out of use. If the driver is late, the call can return sooner. The game keeps a reference to the old Surface
    // until the driver answers.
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
