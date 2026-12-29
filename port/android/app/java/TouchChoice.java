// What the player chose for looking around by touch. Touch works with it, and the game gets no setting for it.
package io.github.kirklandsig.halo2port;

final class TouchChoice {
    // The speeds that the slider on the Settings page offers, in tenths. The usual one is in the middle.
    static final int[] SPEEDS = {2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 15, 20, 25, 30, 40, 50, 60};
    static final int USUAL = 10;

    int speed = USUAL;

    // Returns the index of the first speed in SPEEDS at least as fast as the saved speed.
    // If the saved speed exceeds them all, returns the last index.
    int place() {
        int place = 0;
        while (place < SPEEDS.length - 1 && SPEEDS[place] < speed)
            place++;
        return place;
    }

    // The speed as the page and the report show it.
    String speedText() {
        return TiltChoice.tenthsText(speed);
    }

    // The choice in words, for the report that a player shares. Empty while the speed is the usual one.
    String words() {
        return speed == USUAL ? "" : "camera speed by touch " + speedText();
    }
}
