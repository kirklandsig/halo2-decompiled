package io.github.kirklandsig.halo2port;

import java.util.Arrays;
import java.util.function.LongSupplier;

// Say who plays in each of the game's four slots. Slot zero is the first player's: the touch controls and one controller
// share it, and the one that was used last plays. Each other slot has a controller of its own.
// A controller gets its slot when the player uses it, not when Android lists it, and keeps it until it is gone.
final class Slots {
    static final int COUNT = 4;
    private static final int RETURN_MS = 60_000;
    private final LongSupplier elapsedMs;
    private long emptySince = -1;
    private final int[] ids = new int[COUNT];
    // The descriptor of the controller that had each slot last. A controller that comes back may have another number, but
    // it has the same descriptor, by which free() finds its old slot.
    private final String[] last = new String[COUNT];
    private final Runnable releaseTouch;
    private boolean touch = true;   // Whether the touch controls play in slot zero.

    // Run releaseTouch each time a controller takes slot zero over from the touch controls.
    Slots(Runnable releaseTouch, LongSupplier elapsedMs) {
        this.releaseTouch = releaseTouch;
        this.elapsedMs = elapsedMs;
        Arrays.fill(ids, -1);
    }

    // Return the slot of a controller, or -1 if it has none. The touch controls may play in slot zero all the same.
    int find(int id) {
        if (id < 0)
            return -1;
        for (int i = 0; i < ids.length; i++)
            if (ids[i] == id)
                return i;
        return -1;
    }

    // Tell whether the touch controls play in slot zero.
    boolean touch() { return touch; }

    // Let the touch controls play in slot zero. Its controller, if any, gets it back by its next connect().
    void useTouch() { touch = true; }

    // Find the slot of a controller that the player has just used, or give it one.
    // Return the slot, or -1 if other controllers have all four.
    // In slot zero the controller takes over from the touch controls.
    int connect(int id, String descriptor) {
        int place = find(id);
        if (place < 0)
            place = free(descriptor);
        if (place < 0)
            return -1;
        if (place == 0 && touch) {
            releaseTouch.run();
            touch = false;
        }
        ids[place] = id;
        last[place] = descriptor;
        emptySince = -1;
        return place;
    }

    // Prefer the controller's old slot to the first free one. If all controllers went to sleep,
    // give them a minute to wake in any order. After that the first one back plays for player one.
    private int free(String descriptor) {
        int place = -1;
        for (int i = 0; i < ids.length; i++) {
            if (ids[i] != -1)
                continue;
            if (descriptor.equals(last[i])) {
                if (emptySince >= 0 && elapsedMs.getAsLong() - emptySince >= RETURN_MS) {
                    last[i] = null;
                    return 0;
                }
                return i;
            }
            if (place < 0)
                place = i;
        }
        return place;
    }

    // Take the slot from a controller that is gone. Slot zero goes back to the touch controls.
    void remove(int id) {
        int place = find(id);
        if (place < 0)
            return;
        ids[place] = -1;
        if (place == 0)
            touch = true;
        for (int other : ids)
            if (other != -1)
                return;
        emptySince = elapsedMs.getAsLong();
    }
}
