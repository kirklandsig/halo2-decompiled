package io.github.kirklandsig.halo2port;

import android.hardware.input.InputManager;
import java.util.Arrays;

class Overlay {
    void enable(boolean on) {
        if (on)
            Bridge.pad(0, new Pad().snapshot());
    }
    void setAlpha(float value) {}
}

class Bridge {
    static int[][] states = new int[4][];
    static void pad(int slot, int[] state) { states[slot] = state; }
    static int rumble(int slot) { return 0; }
    static boolean film(boolean tap) { return false; }
}

public class PadsTest {
    public static void main(String[] args) {
        InputManager manager = new InputManager();
        Pads pads = new Pads(manager, new Overlay());
        for (int count : new int[]{0, 4, 2}) {
            manager.count = count;
            pads.listen();
            int connected = Math.max(1, count);
            for (int i = 0; i < 4; i++) {
                assert (Bridge.states[i] != null) == (i < connected);
                if (i < connected)
                    Bridge.states[i][0] = 1;
            }
            pads.pause();
            for (int i = 0; i < connected; i++)
                assert Arrays.equals(Bridge.states[i], new int[13]);
        }
        System.out.println("PASS neutral touch and four controllers on pause, two removed in background");
    }
}
