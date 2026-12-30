// The player can try a second drawing thread, the fast cores, or both.
package io.github.kirklandsig.halo2port;

import java.util.ArrayList;
import java.util.List;

final class SecondCoreChoice {
    boolean on;
    boolean fast;

    String words() {
        List<String> lines = new ArrayList<>();
        if (on)
            lines.add("chosen: a second processor core for the drawing");
        if (fast)
            lines.add("chosen: keep the game on the fast processor cores");
        return String.join("\n", lines);
    }

    // A clear box leaves the game's default in place.
    String[] settings() {
        List<String> pairs = new ArrayList<>();
        if (on) {
            pairs.add("HALO2_PORT_SECOND_THREAD");
            pairs.add("1");
        }
        if (fast) {
            pairs.add("HALO2_PORT_FAST_CORES");
            pairs.add("1");
        }
        return pairs.toArray(new String[0]);
    }
}
