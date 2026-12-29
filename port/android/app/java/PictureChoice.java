// What the player chose for the picture, and how the game is told.
package io.github.kirklandsig.halo2port;

final class PictureChoice {
    // The game's counters in its picture: the grenades or the left weapon's ammunition in the one upper corner, and the
    // weapon's ammunition in the other. Each has its left, upper, right and lower edge as parts of the picture's width and
    // height. The wide picture has them at the same places.
    static final float[][] COUNTERS =
            {{47 / 640f, 36 / 480f, 152 / 640f, 78 / 480f}, {489 / 640f, 36 / 480f, 592 / 640f, 78 / 480f}};

    boolean wide;           // 16:9, as on a console that was set to a wide television. Otherwise 4:3.
    boolean stretched;      // Over the whole screen, whatever its shape. Otherwise in its own shape, with black bars.

    // The choice in words, for the report that a player shares. Empty for the normal picture in its own shape.
    String words() {
        if (stretched)
            return (wide ? "wide" : "normal") + " picture, stretched over the whole screen";
        return wide ? "wide picture" : "";
    }

    // Where the picture lies on a surface of this size: its left and upper edge, its width and its height.
    float[] place(float width, float height) {
        float shape = stretched ? width / height : wide ? 16 / 9f : 4 / 3f;
        float shownWidth = Math.min(width, height * shape), shownHeight = Math.min(height, width / shape);
        return new float[] {(width - shownWidth) / 2, (height - shownHeight) / 2, shownWidth, shownHeight};
    }

    // The game's settings for this choice, names and values by turns.
    String[] settings() {
        return new String[] {
            "HALO2_PORT_WIDESCREEN", wide ? "1" : "0",
            "HALO2_PORT_WINDOW_FIT", stretched ? "stretch" : "any"
        };
    }
}
