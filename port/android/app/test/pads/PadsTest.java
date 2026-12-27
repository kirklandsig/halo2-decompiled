// Check controller state across a pause and device changes.
// The fake bridge records pad snapshots and supplies motor requests.
package io.github.kirklandsig.halo2port;

import android.hardware.input.InputManager;
import android.os.Vibrator;
import java.util.Arrays;

class Overlay {
    void enable(boolean on) {
        if (on)
            Bridge.pad(0, new Pad(true).snapshot());
    }
    void setAlpha(float value) {}
}

class Bridge {
    static int[][] states = new int[4][];
    static void pad(int slot, int[] state) { states[slot] = state; }
    static int force;
    static int rumble(int slot) { return slot == 0 ? force : 0; }
    static boolean film(boolean tap) { return false; }
}

public class PadsTest {
    private static final int MAX_MOTOR_FORCE = 65535;

    public static void main(String[] args) {
        InputManager manager = new InputManager();
        Pads pads = new Pads(manager, new Overlay());
        for (int count : new int[]{0, 4, 2}) {
            manager.count = count;
            pads.listen();
            // Touch keeps slot zero connected when there are no controllers.
            int connected = Math.max(1, count);
            for (int i = 0; i < 4; i++) {
                assert (Bridge.states[i] != null) == (i < connected);
                // Leave a button held in every connected slot for pause() to clear.
                if (i < connected)
                    Bridge.states[i][0] = 1;
            }
            pads.pause();
            int[] neutral = new Pad(count == 0).snapshot();
            for (int i = 0; i < connected; i++)
                assert Arrays.equals(Bridge.states[i], neutral);
        }
        System.out.println("PASS neutral touch and four controllers on pause, two removed in background");

        pads.listen();
        int stops = Vibrator.stops;
        pads.poll();
        pads.poll();
        assert Vibrator.stops == stops;
        Bridge.force = MAX_MOTOR_FORCE;
        pads.poll();
        pads.poll();
        assert Vibrator.pulses == 2 && Vibrator.stops == stops;
        Bridge.force = 0;
        pads.poll();
        pads.poll();
        assert Vibrator.stops == stops + 1;
        pads.pause();
        System.out.println("PASS repeated pulses, one stop and no idle motor requests");
    }
}
