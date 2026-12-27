// What the player chose for the picture, and how the game is told.
package io.github.kirklandsig.halo2port;

final class PictureChoice {
    boolean wide;           // 16:9, as on a console that was set to a wide television. Otherwise 4:3.
    boolean stretched;      // Over the whole screen, whatever its shape. Otherwise in its own shape, with black bars.

    // The choice in words, for the report that a player shares. Empty for the normal picture in its own shape.
    String words() {
        if (stretched)
            return (wide ? "wide" : "normal") + " picture, stretched over the whole screen";
        return wide ? "wide picture" : "";
    }

    // The game's settings for this choice, names and values by turns.
    String[] settings() {
        return new String[] {
            "HALO2_PORT_WIDESCREEN", wide ? "1" : "0",
            "HALO2_PORT_WINDOW_FIT", stretched ? "stretch" : "any"
        };
    }
}
