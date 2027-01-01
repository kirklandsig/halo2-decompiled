// Ask the graphics chip to show pictures directly when it can. Otherwise the game sends a copy.
package io.github.kirklandsig.halo2port;

final class DirectWindowChoice {
    boolean on;

    String words() {
        return on ? "chosen: let the graphics chip show the picture" : "";
    }

    String[] settings() {
        return on ? new String[] {"HALO2_PORT_WINDOW_DIRECT", "1"} : new String[0];
    }
}
