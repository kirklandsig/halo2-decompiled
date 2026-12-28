// Which of the game's two ways of working out colors the player wants, and how the game is told.
package io.github.kirklandsig.halo2port;

final class ShadingChoice {
    // In the order of the choices on the Settings page.
    static final int AUTOMATIC = 0, FASTER = 1, EXACT = 2;

    int way = AUTOMATIC;

    // The choice in words, for the report that a player shares. Empty while the game chooses by itself.
    String words() {
        if (way == AUTOMATIC)
            return "";
        return way == FASTER ? "chosen: the lighter, faster way of shading" : "chosen: the exact way of shading";
    }

    // The game's setting for this choice, its name and its value. Nothing while the game chooses by itself.
    String[] settings() {
        if (way == AUTOMATIC)
            return new String[0];
        return new String[] {"HALO2_PORT_VULKAN_LIGHT", way == FASTER ? "1" : "0"};
    }
}
