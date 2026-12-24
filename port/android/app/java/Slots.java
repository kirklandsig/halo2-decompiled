package io.github.kirklandsig.halo2port;

import java.util.Arrays;

// Android can give a reconnected pad a new device ID. Prefer its former
// place, but never move a connected player or refuse a fourth player.
final class Slots {
    private final int[] ids = new int[4];
    private final String[] last = new String[4];

    Slots() { Arrays.fill(ids, -1); }

    int find(int id) {
        if (id < 0)
            return -1;
        for (int i = 0; i < ids.length; i++)
            if (ids[i] == id)
                return i;
        return -1;
    }

    int connect(int id, String descriptor) {
        int place = find(id);
        if (place >= 0)
            return place;
        for (int i = 0; i < ids.length; i++) {
            if (ids[i] != -1)
                continue;
            if (descriptor.equals(last[i])) {
                place = i;
                break;
            }
            if (place < 0)
                place = i;
        }
        if (place >= 0) {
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
