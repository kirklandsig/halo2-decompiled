package io.github.kirklandsig.halo2port;

import java.util.Arrays;

// Assign controllers to four player slots. A new connection takes slot zero
// from touch first, then prefers a free slot with the same device descriptor.
final class Slots {
    private final int[] ids = new int[4];
    private final String[] last = new String[4];
    private final Runnable releaseTouch;

    Slots(Runnable releaseTouch) {
        this.releaseTouch = releaseTouch;
        Arrays.fill(ids, -1);
    }

    int find(int id) {
        if (id < 0)
            return -1;
        for (int i = 0; i < ids.length; i++)
            if (ids[i] == id)
                return i;
        return -1;
    }

    boolean touch() { return ids[0] == -1; }

    int connect(int id, String descriptor) {
        int place = find(id);
        if (place >= 0)
            return place;
        for (int i = 0; i < ids.length; i++) {
            if (ids[i] != -1)
                continue;
            if (i == 0 || descriptor.equals(last[i])) {
                place = i;
                break;
            }
            if (place < 0)
                place = i;
        }
        if (place >= 0) {
            if (place == 0)
                releaseTouch.run();
            ids[place] = id;
            last[place] = descriptor;
        }
        return place;
    }

    void remove(int id) {
        int place = find(id);
        if (place >= 0)
            ids[place] = -1;
    }
}
