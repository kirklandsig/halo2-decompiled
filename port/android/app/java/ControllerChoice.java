// Which of the console's two controllers the player wants to see in the game's own pictures, and how the game is told.
package io.github.kirklandsig.halo2port;

final class ControllerChoice {
    boolean slim;           // The console's later, slimmer controller. Otherwise its first one, the big one.

    // The choice in words, for the report that a player shares. Empty for the big controller.
    String words() {
        return slim ? "pictures of the slim controller" : "";
    }

    // The game's setting for this choice, its name and its value.
    String[] settings() {
        return new String[] {"HALO2_PORT_GAMEPAD_KIND", slim ? "slim" : "big"};
    }
}
