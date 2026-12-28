package io.github.kirklandsig.halo2port;

import java.util.HashMap;
import java.util.Map;

// Tell when the player pushes a part of a controller: a stick, a trigger or the directions.
// A part counts when it gets half way from its rest, and not again before it has come back. So a part that never comes
// back, as on a device that is no real controller, counts once at most.
final class Pushes {
    // From where on a part counts as pushed, and below which place as let go. In between it stays what it was.
    static final float PUSHED = 1 / 2f, LET_GO = 1 / 3f;
    // The parts that are pushed now, a bit for each, by their controller's number. All are at rest at first.
    private final Map<Integer, Integer> pushed = new HashMap<>();

    // Take how far each part of a controller is from its rest now, always in the same order.
    // 0 is at rest and 1 is the end of an axis. A diagonal can give more than 1.
    // Return true if one of them has been pushed since the last call.
    boolean update(int controller, double... distances) {
        int before = pushed.getOrDefault(controller, 0), now = 0;
        for (int part = 0; part < distances.length; part++)
            if (distances[part] >= ((before & 1 << part) != 0 ? LET_GO : PUSHED))
                now |= 1 << part;
        pushed.put(controller, now);
        return (now & ~before) != 0;
    }

    // Forget a controller that is gone.
    void remove(int controller) { pushed.remove(controller); }
}
