// Whether the player tries a second processor core for the drawing, and how the game is told.
package io.github.kirklandsig.halo2port;

final class SecondCoreChoice {
    boolean on;             // The drawing gets a thread of its own beside the game's. Otherwise one thread does both.

    // The choice in words, for the report that a player shares. Empty while it is off.
    String words() {
        return on ? "chosen: a second processor core for the drawing" : "";
    }

    // The game's setting for this choice, its name and its value. Nothing while it is off, as the game starts that way.
    String[] settings() {
        return on ? new String[] {"HALO2_PORT_SECOND_THREAD", "1"} : new String[0];
    }
}
