// Check what the game gets from a controller: each button as the player chose it, and a trigger as an axis and as a key.
// Then check pauses, controllers that come and go, and the motors. The fake bridge records pad snapshots and supplies
// motor requests.
package io.github.kirklandsig.halo2port;

import android.hardware.input.InputManager;
import android.os.Vibrator;
import android.view.KeyEvent;
import android.view.MotionEvent;
import java.util.Arrays;

import static android.view.MotionEvent.*;
import static io.github.kirklandsig.halo2port.ButtonChoice.*;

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
    // The devices' numbers: the stand-in InputManager counts controllers from 0, and the stand-in KeyEvent takes a number
    // below 0 for the phone's own keys, which belong to no controller.
    private static final int CONTROLLER = 0, PHONE = -1;
    private static final int MAX_MOTOR_FORCE = 65535;
    // Pad.key's bits from here on have a word of their own in Pad.snapshot(). Those below share its first word.
    private static final int FIRST_PRESSURE_BIT = 8, FIRST_PRESSURE_WORD = 1;

    // One controller in play whose buttons stand for what the choice says.
    private static Pads playing(ButtonChoice choice) {
        InputManager manager = new InputManager();
        manager.count = 1;
        Pads pads = new Pads(manager, new Overlay(), choice);
        pads.listen();
        return pads;
    }

    // Press or release a key. Return whether the app took it.
    private static boolean key(Pads pads, int device, int code, boolean down) {
        return pads.key(new KeyEvent(device, down ? KeyEvent.ACTION_DOWN : KeyEvent.ACTION_UP, code));
    }

    // Move one axis of the controller and leave the others at rest. Return how hard the game sees the button pressed.
    private static int pull(Pads pads, int axis, float place, ConsoleButton seen) {
        assert pads.motion(new MotionEvent(CONTROLLER).with(axis, place));
        return pressure(seen);
    }

    // How hard the game sees one of the console's buttons pressed, 0 to 255. Start, Back and the stick buttons are 0 or 255.
    // Require every other button to be up.
    private static int pressure(ConsoleButton seen) {
        int[] state = Bridge.states[0].clone();
        int value;
        if (seen.bit < FIRST_PRESSURE_BIT) {
            value = (state[0] & 1 << seen.bit) != 0 ? 255 : 0;
            state[0] &= ~(1 << seen.bit);
        } else {
            int word = FIRST_PRESSURE_WORD + seen.bit - FIRST_PRESSURE_BIT;
            value = state[word];
            state[word] = 0;
        }
        assert Arrays.equals(state, new Pad(false).snapshot()) : seen + " " + Arrays.toString(state);
        return value;
    }

    // Press and release each button of the controller that stands for one of the console's: that one goes down
    // and up again, and nothing else changes.
    private static void checkKeys(ButtonChoice choice) {
        Pads pads = playing(choice);
        for (ConsoleButton one : ConsoleButton.values()) {
            assert key(pads, CONTROLLER, choice.button(one), true) && pressure(one) == 255;
            assert key(pads, CONTROLLER, choice.button(one), false) && pressure(one) == 0;
        }
    }

    private static void buttons() {
        ButtonChoice choice = new ButtonChoice();
        checkKeys(choice);
        choice.set(ConsoleButton.A, BUTTON_L2);
        choice.set(ConsoleButton.START, BUTTON_R1);
        choice.set(ConsoleButton.B, BUTTON_1);
        checkKeys(choice);
        Pads pads = playing(choice);
        assert key(pads, CONTROLLER, BUTTON_B, true) && key(pads, CONTROLLER, BUTTON_MODE, true) && pressure(ConsoleButton.B) == 0;
        assert key(pads, CONTROLLER, KeyEvent.KEYCODE_DPAD_UP, true) && Bridge.states[0][0] == 1 << Touch.UP;
        assert key(pads, CONTROLLER, KeyEvent.KEYCODE_DPAD_UP, false);
        System.out.println("PASS each button as chosen, and one that stands for nothing does nothing");

        // A controller's Back is a button like the others. The phone's own always goes to Android.
        choice.set(ConsoleButton.Y, BUTTON_SELECT);
        assert key(pads, CONTROLLER, KeyEvent.KEYCODE_BACK, true) && pressure(ConsoleButton.Y) == 255;
        assert key(pads, CONTROLLER, KeyEvent.KEYCODE_BACK, false) && pressure(ConsoleButton.Y) == 0;
        assert !key(pads, PHONE, KeyEvent.KEYCODE_BACK, true) && !key(pads, CONTROLLER, KeyEvent.KEYCODE_VOLUME_UP, true);
        System.out.println("PASS the controller's Back can be another button, and the phone's Back stays Android's");
    }

    // A trigger is an axis on one controller, a key on another and both on a third.
    private static void triggers() {
        ButtonChoice choice = new ButtonChoice();
        Pads pads = playing(choice);
        for (int axis : new int[]{AXIS_LTRIGGER, AXIS_BRAKE})
            assert pull(pads, axis, .5f, ConsoleButton.LEFT_TRIGGER) == 128;
        for (int axis : new int[]{AXIS_RTRIGGER, AXIS_GAS})
            assert pull(pads, axis, .25f, ConsoleButton.RIGHT_TRIGGER) == 64;
        assert pull(pads, AXIS_GAS, 0, ConsoleButton.RIGHT_TRIGGER) == 0;

        choice.set(ConsoleButton.A, BUTTON_L2);
        choice.set(ConsoleButton.LEFT_STICK, BUTTON_R2);
        assert pull(pads, AXIS_BRAKE, .5f, ConsoleButton.A) == 128;
        assert key(pads, CONTROLLER, BUTTON_L2, true) && pressure(ConsoleButton.A) == 255;
        assert pull(pads, AXIS_BRAKE, 0, ConsoleButton.A) == 255;
        assert key(pads, CONTROLLER, BUTTON_L2, false) && pressure(ConsoleButton.A) == 0;
        assert key(pads, CONTROLLER, BUTTON_A, true) && pressure(ConsoleButton.LEFT_TRIGGER) == 255;
        assert key(pads, CONTROLLER, BUTTON_A, false) && pressure(ConsoleButton.LEFT_TRIGGER) == 0;
        // A stick button goes down at half way and comes up again below a third. In between it stays as it was.
        float pressed = .6f, between = .4f, released = .3f;
        float[] places = {between, pressed, between, released, between, 1, 0};
        int[] seen = {0, 255, 255, 0, 0, 255, 0};
        for (int i = 0; i < places.length; i++)
            assert pull(pads, AXIS_RTRIGGER, places[i], ConsoleButton.LEFT_STICK) == seen[i];

        choice.set(ConsoleButton.A, BUTTON_1);
        assert pull(pads, AXIS_LTRIGGER, 1, ConsoleButton.A) == 0;
        System.out.println("PASS a trigger as an axis, as a key and as both, for a trigger, for A and for a stick button");
    }

    public static void main(String[] args) {
        buttons();
        triggers();
        InputManager manager = new InputManager();
        Pads pads = new Pads(manager, new Overlay(), new ButtonChoice());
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
