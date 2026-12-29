// What the player chose for aiming by tilting the phone, and how the game is told.
package io.github.kirklandsig.halo2port;

final class TiltChoice {
    // The choices on the Settings page in their order, and the words of HALO2_PORT_TILT_AIM for them.
    static final int OFF = 0, ALWAYS = 1, ZOOMED = 2;
    private static final String[] MODES = {"off", "always", "zoomed"};

    int mode = OFF;
    int speed = 10;     // In tenths. At 10 the turn keeps its size before any reduction for zoom or stun.
    boolean invertHorizontal, invertVertical;

    // The speed as the page shows it and the game reads it.
    String speedText() {
        return tenthsText(speed);
    }

    // A number of tenths as a text, with a point in every language: 25 is "2.5".
    static String tenthsText(int tenths) {
        return tenths / 10 + "." + tenths % 10;
    }

    // The choice in words, for the report that a player shares.
    String words() {
        if (mode == OFF)
            return "tilt aiming off";
        return "tilt aiming " + MODES[mode] + ", speed " + speedText() +
                (invertHorizontal ? ", left and right swapped" : "") + (invertVertical ? ", up and down swapped" : "");
    }

    // The game's settings for this choice, names and values by turns.
    String[] settings() {
        return new String[] {
            "HALO2_PORT_TILT_AIM", MODES[mode],
            "HALO2_PORT_TILT_AIM_SPEED", speedText(),
            "HALO2_PORT_TILT_AIM_INVERT_HORIZONTAL", invertHorizontal ? "1" : "0",
            "HALO2_PORT_TILT_AIM_INVERT_VERTICAL", invertVertical ? "1" : "0"
        };
    }
}
