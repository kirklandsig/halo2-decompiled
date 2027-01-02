// Check how the app sends controller input to the game and switches between a controller and touch controls.
// Start at main for the order of the tests and at takeTurns for the switch.
// The tests cover button choices, triggers reported as axes or keys or both, several players, devices that Android lists
// but nobody uses, pauses, controllers that come and go, and the motors.
package io.github.kirklandsig.halo2port;

import android.hardware.input.InputManager;
import android.os.SystemClock;
import android.os.Vibrator;
import android.view.KeyEvent;
import android.view.MotionEvent;
import java.util.Arrays;

import static android.view.MotionEvent.*;
import static io.github.kirklandsig.halo2port.ButtonChoice.*;

// Stand in for the touch controls: whether they are on the screen, and nothing held.
class Overlay {
    boolean shown, focused = true;
    boolean hasWindowFocus() { return focused; }

    void enable(boolean on) {
        shown = on;
        if (on)
            Bridge.pad(0, new Pad(true).snapshot());
    }
    void beforeFinger(boolean reveal) { if (reveal) enable(true); }
    void setAlpha(float value) {}
    void setMayLook(boolean now) {}
}

public class PadsTest {
    // The devices' numbers: the stand-in InputManager counts controllers from 0, and the stand-in KeyEvent takes a number
    // below 0 for the phone's own keys, which belong to no controller.
    private static final int CONTROLLER = 0, FIFTH_CONTROLLER = 4, PHONE = -1;
    private static final int MAX_MOTOR_FORCE = 65535;
    // Pad.key's bits from here on have a word of their own in Pad.snapshot(). Those below share its first word.
    private static final int FIRST_PRESSURE_BIT = 8, FIRST_PRESSURE_WORD = 1;
    // The words with the horizontal places of the sticks.
    private static final int LEFT_X = Pad.STICKS + Pad.LEFT_X, RIGHT_X = Pad.STICKS + Pad.RIGHT_X;

    // Start listening to the listed controllers and keep the device list and touch controls available to the test.
    private static final class ListeningPads {
        final InputManager manager = new InputManager();
        final Overlay overlay = new Overlay();
        final Pads pads;

        ListeningPads(int count, ButtonChoice choice) {
            manager.count = count;
            pads = new Pads(manager, overlay, choice);
            pads.listen();
        }
    }

    // One controller that Android lists, whose buttons stand for what the choice says.
    private static Pads playing(ButtonChoice choice) {
        return new ListeningPads(1, choice).pads;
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

    // Move the left stick of a controller sideways. Return whether the app took the event.
    private static boolean stick(Pads pads, int device, float place) {
        return pads.motion(new MotionEvent(device).with(AXIS_X, place));
    }

    // Press and release the A button of a controller. Return whether the app took both.
    private static boolean tapA(Pads pads, int device) {
        return key(pads, device, BUTTON_A, true) & key(pads, device, BUTTON_A, false);
    }

    // Whether the touch controls are on the screen and play for the first player with nothing held.
    private static boolean touchPlays(Overlay overlay) {
        return overlay.shown && Arrays.equals(Bridge.states[0], new Pad(true).snapshot());
    }

    // Whether a controller plays in a slot of the game with nothing held.
    private static boolean controllerPlays(int slot) {
        return Bridge.states[slot] != null && Arrays.equals(Bridge.states[slot], new Pad(false).snapshot());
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

    // Try a trigger as an axis, a key and both on the same controller.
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

    // A phone may list a part of itself as a gamepad. It never sends anything, or only what does not count as using it: a
    // small move of a stick, the release of a button, a volume key.
    // The touch controls stay, and a real gamepad is player one all the same.
    private static void phantom() {
        Arrays.fill(Bridge.states, null);
        ListeningPads input = new ListeningPads(1, new ButtonChoice());
        Pads pads = input.pads;
        Overlay overlay = input.overlay;
        assert touchPlays(overlay);
        pads.onInputDeviceAdded(CONTROLLER);
        pads.onInputDeviceChanged(CONTROLLER);
        assert touchPlays(overlay);
        // The app takes the small stick move without giving the controller a slot.
        assert stick(pads, CONTROLLER, .3f) && !key(pads, CONTROLLER, BUTTON_A, false);
        assert !key(pads, CONTROLLER, KeyEvent.KEYCODE_VOLUME_UP, true) && touchPlays(overlay);
        pads.pause();
        assert !overlay.shown;
        pads.listen();
        assert touchPlays(overlay) && Bridge.states[1] == null;
        assert pads.reportLine().equals("gamepads: Pad 0 045e:0b00, not used");

        int real = 1;
        input.manager.count = 2;
        pads.onInputDeviceAdded(real);
        assert touchPlays(overlay);
        assert key(pads, real, BUTTON_A, true) && !overlay.shown;
        assert pressure(ConsoleButton.A) == 255 && Bridge.states[1] == null;
        assert pads.reportLine().equals("gamepads: Pad 0 045e:0b00, not used; Pad 1 045e:0b01, used as player 1");
        System.out.println("PASS a gamepad that only stands in Android's list takes neither the buttons nor a player's place");
    }

    // Check how a button, stick, trigger or direction gives the controller the first player's place and a finger takes it back.
    // A control that stays held cannot take the place back by itself. If another stick takes it back, the game gets both sticks.
    private static void takeTurns() {
        ListeningPads input = new ListeningPads(1, new ButtonChoice());
        Pads pads = input.pads;
        Overlay overlay = input.overlay;
        int[] axes = {AXIS_X, AXIS_Y, AXIS_Z, AXIS_RZ, AXIS_LTRIGGER, AXIS_RTRIGGER, AXIS_HAT_X, AXIS_HAT_Y};
        for (int axis : axes) {
            assert pads.motion(new MotionEvent(CONTROLLER).with(axis, .4f)) && touchPlays(overlay) : axis;
            assert pads.motion(new MotionEvent(CONTROLLER).with(axis, 1)) && !overlay.shown : axis;
            assert !Arrays.equals(Bridge.states[0], new Pad(false).snapshot()) : axis;
            pads.finger();
            assert touchPlays(overlay) : axis;
            // It is still held and trembles, as a part of a device that is no real controller may do. At .4 it is not let go
            // yet (Pushes.LET_GO), so the way back up is no new push.
            for (float place : new float[]{.9f, 1, .4f, 1})
                assert pads.motion(new MotionEvent(CONTROLLER).with(axis, place)) && touchPlays(overlay) : axis;
            assert pads.motion(new MotionEvent(CONTROLLER)) && touchPlays(overlay) : axis;
        }

        // One stick is held. The other one is a use of its own, and the game gets both.
        pads.motion(new MotionEvent(CONTROLLER).with(AXIS_X, 1));
        pads.finger();
        pads.motion(new MotionEvent(CONTROLLER).with(AXIS_X, 1).with(AXIS_Z, -1));
        assert !overlay.shown && Bridge.states[0][LEFT_X] == 32767 && Bridge.states[0][RIGHT_X] == -32768;
        pads.motion(new MotionEvent(CONTROLLER));

        assert key(pads, CONTROLLER, BUTTON_A, true);
        pads.finger();
        KeyEvent held = new KeyEvent(CONTROLLER, KeyEvent.ACTION_DOWN, BUTTON_A);
        held.repeats = 1;
        assert touchPlays(overlay) && pads.key(held) && touchPlays(overlay);
        assert key(pads, CONTROLLER, BUTTON_A, false) && touchPlays(overlay);
        assert key(pads, CONTROLLER, BUTTON_B, true) && !overlay.shown && pressure(ConsoleButton.B) == 255;
        assert key(pads, CONTROLLER, BUTTON_B, false) && controllerPlays(0);

        // A finger cannot take the controller's place during a film, and a pause leaves the place as it is.
        Bridge.film = true;
        pads.finger();
        assert !overlay.shown && controllerPlays(0);
        Bridge.film = false;
        pads.pause();
        pads.finger();
        assert !overlay.shown && controllerPlays(0);
        pads.listen();
        assert !overlay.shown && controllerPlays(0);
        pads.finger();
        pads.pause();
        assert !overlay.shown && Arrays.equals(Bridge.states[0], new Pad(true).snapshot());
        pads.listen();
        assert touchPlays(overlay);
        System.out.println("PASS a finger brings the buttons back until the gamepad is used again, and nothing stays held");
    }

    // Controllers become player one, two and so on as they are first used, and keep their places while a finger plays.
    // A fifth one gets no place as long as four have theirs. Its buttons go to Android, but the app keeps the events of its
    // sticks, of which Android would make direction keys.
    private static void severalPlayers() {
        Arrays.fill(Bridge.states, null);
        ListeningPads input = new ListeningPads(5, new ButtonChoice());
        Pads pads = input.pads;
        Overlay overlay = input.overlay;
        int[] used = {2, 0, 3, 1};
        for (int player = 0; player < used.length; player++) {
            assert (player == 0 ? touchPlays(overlay) : Bridge.states[player] == null);
            assert tapA(pads, used[player]) && controllerPlays(player) && !overlay.shown;
        }
        assert !tapA(pads, FIFTH_CONTROLLER) && stick(pads, FIFTH_CONTROLLER, 1);
        for (int player = 0; player < used.length; player++)
            assert controllerPlays(player);

        pads.finger();
        for (int player = 1; player < used.length; player++) {
            assert key(pads, used[player], BUTTON_A, true) && Bridge.states[player][FIRST_PRESSURE_WORD] == 255;
            assert key(pads, used[player], BUTTON_A, false) && controllerPlays(player) && touchPlays(overlay);
        }
        assert tapA(pads, used[0]) && !overlay.shown && controllerPlays(0);

        // The first player's controller goes, once while it plays and once while a finger does. Nobody else moves up.
        for (boolean finger : new boolean[]{false, true}) {
            if (finger)
                pads.finger();
            input.manager.gone.add(used[0]);
            pads.onInputDeviceRemoved(used[0]);
            assert touchPlays(overlay) && controllerPlays(1) && tapA(pads, used[1]) && touchPlays(overlay);
            input.manager.gone.clear();
            pads.onInputDeviceAdded(used[0]);
            assert touchPlays(overlay) && tapA(pads, used[0]) && controllerPlays(0) && !overlay.shown;
        }
        // The third player's place is free now. The controller that had none gets it.
        input.manager.gone.add(used[2]);
        pads.onInputDeviceRemoved(used[2]);
        assert Bridge.states[2] == null && !overlay.shown && tapA(pads, FIFTH_CONTROLLER) && controllerPlays(2);
        assert pads.reportLine().equals("gamepads: Pad 0 045e:0b00, used as player 2; Pad 1 045e:0b01, used as player 4; " +
                "Pad 2 045e:0b02, used as player 1; Pad 4 045e:0b04, used as player 3; " +
                "Pad 3 045e:0b03, used as player 3, gone");
        System.out.println("PASS four players by first use, their places while a finger plays, and a place given back");
    }

    // Two controllers fall asleep. The second wakes first and can press A while the first player uses touch.
    private static void wakeUp() {
        ListeningPads input = new ListeningPads(3, new ButtonChoice());
        Pads pads = input.pads;
        assert tapA(pads, 0) && tapA(pads, 1);
        pads.onInputDeviceRemoved(0);
        SystemClock.now += 60_000;
        pads.onInputDeviceRemoved(1);
        SystemClock.now += 59_999;
        assert key(pads, 1, BUTTON_A, true) && touchPlays(input.overlay);
        assert Bridge.states[1][FIRST_PRESSURE_WORD] == 255;
        assert key(pads, 1, BUTTON_A, false);
        assert tapA(pads, 2) && controllerPlays(0) && !input.overlay.shown;

        pads.onInputDeviceRemoved(1);
        pads.onInputDeviceRemoved(2);
        SystemClock.now += 60_000;
        assert tapA(pads, 1) && controllerPlays(0) && Bridge.states[1] == null;
        System.out.println("PASS player two wakes first, a new pad takes player one, and a pad alone after a minute");
    }

    // Removing a controller clears its held stick even if all four slots were taken when it pushed.
    private static void forgetPushes() {
        InputManager manager = new InputManager();
        manager.count = 5;
        Pads pads = new Pads(manager, new Overlay(), new ButtonChoice());
        pads.listen();
        for (int id = 0; id < FIFTH_CONTROLLER; id++)
            assert tapA(pads, id);
        assert stick(pads, FIFTH_CONTROLLER, 1);
        pads.onInputDeviceRemoved(CONTROLLER);
        // The fifth controller has no slot on its first removal and slot zero on its second.
        for (int attempt = 0; attempt < 2; attempt++) {
            pads.onInputDeviceRemoved(FIFTH_CONTROLLER);
            pads.onInputDeviceAdded(FIFTH_CONTROLLER);
            assert stick(pads, FIFTH_CONTROLLER, 1) && Bridge.states[0][LEFT_X] > 0;
        }
    }

    // Check that nothing stays held when another window comes to the front, and that the stick works afterwards. The player
    // lets a stick and a button go there, and this window never hears of it. Android's last event still has the stick's old
    // place. It may come before or after letGo(), which Play calls when its window loses focus
    // while runRequested is true.
    private static void anotherWindow() {
        MotionEvent pushed = new MotionEvent(CONTROLLER).with(AXIS_X, 1).with(AXIS_RTRIGGER, 1);
        for (boolean eventFirst : new boolean[]{false, true}) {
            Pads pads = playing(new ButtonChoice());
            assert pads.motion(pushed) && key(pads, CONTROLLER, BUTTON_A, true) && !controllerPlays(0);
            MotionEvent last = pushed.canceled();
            if (eventFirst)
                assert pads.motion(last) && controllerPlays(0);
            pads.letGo();
            assert controllerPlays(0);
            assert pads.motion(last) && controllerPlays(0);
            assert stick(pads, CONTROLLER, 1) && Bridge.states[0][LEFT_X] == 32767;
        }
        System.out.println("PASS nothing stays held when another window comes to the front, and the stick works after it");
    }

    // A pause lets go of everything, also when controllers went while the app was away. A controller with a motor
    // gets pulses while it plays, the window has focus and the game asks for them.
    private static void pausesAndMotors() {
        // Keep the same Pads across pauses and change the device list before each listen.
        InputManager manager = new InputManager();
        Pads pads = new Pads(manager, new Overlay(), new ButtonChoice());
        Arrays.fill(Bridge.states, null);
        for (int count : new int[]{0, 4, 2}) {
            manager.count = count;
            pads.listen();
            for (int i = 0; i < count; i++)
                assert tapA(pads, i);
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
        // A controller does not shake for a player who uses the screen.
        Bridge.force = MAX_MOTOR_FORCE;
        pads.poll();
        pads.finger();
        assert Vibrator.pulses == 3 && Vibrator.stops == stops + 2;
        pads.poll();
        assert Vibrator.pulses == 3;
        pads.pause();
        System.out.println("PASS repeated pulses, one stop and no idle motor requests");
    }

    public static void main(String[] args) {
        buttons();
        triggers();
        phantom();
        takeTurns();
        severalPlayers();
        wakeUp();
        forgetPushes();
        anotherWindow();
        pausesAndMotors();
    }
}
