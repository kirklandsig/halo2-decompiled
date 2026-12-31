// Connect Android controllers to the game's four slots on the UI thread.
// Pass complete snapshots to the game and send its motor requests to each pad.
// Android's list of controllers alone changes nothing, since some phones list a part of the phone itself as one. A
// controller with a slot available starts playing on the first button press or push of a stick, trigger or direction.
// Start at use() and at finger(), by which the first player's place changes between a controller and the touch controls.
package io.github.kirklandsig.halo2port;

import android.hardware.input.InputManager;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.view.InputDevice;
import android.view.InputDevice.MotionRange;
import android.view.KeyEvent;
import android.view.MotionEvent;
import java.util.LinkedHashMap;
import java.util.Map;

import static android.view.KeyEvent.*;
import static android.view.MotionEvent.*;

final class Pads implements InputManager.InputDeviceListener {
    private final InputManager manager;
    private final Slots slots;
    private final Pushes pushes = new Pushes();
    private final PadList list = new PadList();
    private final Pad[] pads = new Pad[Slots.COUNT]; // one for each of the game's ports
    private final InputDevice[] devices = new InputDevice[pads.length];
    private final boolean[] vibrating = new boolean[devices.length];
    private final Overlay overlay;
    private final ButtonChoice choice;
    private boolean playing;

    // The choice says which of the console's buttons each button of a controller stands for.
    Pads(InputManager manager, Overlay overlay, ButtonChoice choice) {
        this.manager = manager;
        this.overlay = overlay;
        this.choice = choice;
        slots = new Slots(() -> overlay.enable(false));
        updateReportLine();
    }

    // Return true for a physical device that supports joystick input and has
    // an X axis. This rules out fingerprint readers and rows of buttons
    // that some phones also list as gamepads.
    static boolean controller(InputDevice device) {
        return device != null && !device.isVirtual() &&
                device.supportsSource(InputDevice.SOURCE_JOYSTICK) && device.getMotionRange(AXIS_X) != null;
    }

    // Whether the controller of a slot plays there. In slot zero the touch controls may play in its place.
    private boolean plays(int i) { return devices[i] != null && (i != 0 || !slots.touch()); }

    // Start watching for controller changes and show the touch controls if they play.
    // Look first which controllers with a slot are still there. They can disappear while the
    // listener is unregistered, and the others keep their slots.
    void listen() {
        playing = true;
        manager.registerInputDeviceListener(this, null);
        for (int i = 0; i < devices.length; i++) {
            if (devices[i] == null)
                continue;
            InputDevice current = manager.getInputDevice(devices[i].getId());
            if (controller(current))
                devices[i] = current;
            else
                disconnect(i);
        }
        refresh();
    }

    void pause() {
        if (!playing)
            return;
        playing = false;
        manager.unregisterInputDeviceListener(this);
        overlay.enable(false);

        // Clear held controls before the game acknowledges pause.
        if (slots.touch())
            Bridge.pad(0, new Pad(true).snapshot());
        letGo();
    }

    // Let go of everything that the players hold on their controllers, and stop the motors.
    void letGo() {
        for (int i = 0; i < devices.length; i++)
            if (plays(i))
                connect(i, devices[i]);
    }

    // Let the controller that the player just used play in its slot. A controller that already plays keeps its slot.
    // Slots gives a controller without a slot the first player's place if it is free, then the first free place
    // whose last controller has the same descriptor, then the first other free place.
    // A controller in the first player's place takes over from the touch controls.
    private void use(InputDevice device) {
        int id = device.getId(), i = slots.find(id);
        if (i >= 0 && plays(i))
            return;
        i = slots.connect(id, device.getDescriptor());
        if (i < 0)
            return;
        connect(i, device);
        list.use(id, name(device), i + 1);
        updateReportLine();
    }

    // The player puts a finger on the screen. Bring the touch controls back if a controller plays for the first player.
    // It gets the place again when it is used again. A finger during a film is for the film alone.
    void finger() {
        if (!playing || slots.touch() || Bridge.film(false))
            return;
        stopMotor(0);
        slots.useTouch();
        overlay.showForFinger();
    }

    // Stop the motors of the controller in a slot at once.
    private void stopMotor(int i) {
        devices[i].getVibrator().cancel();
        vibrating[i] = false;
    }

    // Stops the pad's motors and removes it from its slot.
    // Slot zero stays connected when switching between a pad and touch.
    // The new source sends a neutral snapshot.
    private void disconnect(int i) {
        stopMotor(i);
        slots.remove(devices[i].getId());
        pushes.remove(devices[i].getId());
        devices[i] = null;
        pads[i] = null;
        if (i != 0)
            Bridge.pad(i, null);
    }

    // Connect a controller to its slot with nothing held.
    private void connect(int i, InputDevice device) {
        devices[i] = device;
        stopMotor(i);
        pads[i] = new Pad(false);
        Bridge.pad(i, pads[i].snapshot());
    }

    // Show the touch controls if they play, and note for the report what Android lists now.
    private void refresh() {
        if (slots.touch())
            overlay.enable(true);
        updateReportLine();
    }

    // Return a controller as the report names it.
    private static String name(InputDevice device) {
        return PadList.name(device.getName(), device.getVendorId(), device.getProductId());
    }

    // Write the report's line on the gamepads anew.
    private void updateReportLine() {
        Map<Integer, String> listed = new LinkedHashMap<>();
        for (int id : manager.getInputDeviceIds()) {
            InputDevice device = manager.getInputDevice(id);
            if (controller(device))
                listed.put(id, name(device));
        }
        list.update(listed);
    }

    // Return the report's line on the gamepads. Any thread may ask.
    String reportLine() { return list.line(); }

    public void onInputDeviceAdded(int id) {
        if (playing)
            refresh();
    }

    // Reconnect a changed controller if it plays in its slot. If touch plays there, just update the device.
    // Take the slot from a device that is no controller any more. For a controller without
    // a slot only forget its pushes and write the report's line anew.
    // A change of axes or buttons must not move player two into
    // player one's place while the touch controls are in use.
    public void onInputDeviceChanged(int id) {
        if (!playing)
            return;
        int i = slots.find(id);
        InputDevice device = manager.getInputDevice(id);
        if (i < 0 || !controller(device)) {
            onInputDeviceRemoved(id);
            return;
        }
        if (plays(i))
            connect(i, device);
        else
            devices[i] = device;
        updateReportLine();
    }

    public void onInputDeviceRemoved(int id) {
        if (!playing)
            return;
        int i = slots.find(id);
        if (i >= 0)
            disconnect(i);
        else
            pushes.remove(id);
        refresh();
    }

    // Return the button of a controller that a key event is about. Some controllers
    // send Android's Back for their own button of that name.
    static int button(KeyEvent event) {
        return event.getKeyCode() == KEYCODE_BACK ? KEYCODE_BUTTON_SELECT : event.getKeyCode();
    }

    // Return the bit for Pad.key() of a direction or of the console's button that
    // the controller's button stands for, or -1 if it stands for none.
    // Touch uses the same bits for its first sixteen controls.
    private int bit(int button) {
        switch (button) {
            case KEYCODE_DPAD_UP: return Touch.UP;
            case KEYCODE_DPAD_DOWN: return Touch.DOWN;
            case KEYCODE_DPAD_LEFT: return Touch.LEFT;
            case KEYCODE_DPAD_RIGHT: return Touch.RIGHT;
        }
        ConsoleButton wanted = choice.consoleButton(button);
        return wanted == null ? -1 : wanted.bit;
    }

    // Handle a key from a controller. Any button pressed lets the controller play. Return true if the app keeps the event.
    // Directions and the buttons that stand for one of the console's reach the game.
    // The app keeps the other buttons too, because Android can turn them into other
    // keys, such as B into Back. It keeps them all as long as the controller has a slot,
    // also while the touch controls play there. The keys of one without a slot go to Android.
    boolean key(KeyEvent event) {
        int button = button(event), bit = bit(button);
        if (!playing || (bit < 0 && !ButtonChoice.isButton(button)))
            return false;
        InputDevice device = manager.getInputDevice(event.getDeviceId());
        if (!controller(device))
            return false;
        boolean down = event.getAction() == KeyEvent.ACTION_DOWN;
        // Android repeats the press of a button that is held. That is no new use of the controller.
        if (down && event.getRepeatCount() == 0)
            use(device);
        int i = slots.find(device.getId());
        if (i >= 0 && plays(i) && bit >= 0) {
            pads[i].key(bit, down);
            Bridge.pad(i, pads[i].snapshot());
        }
        return i >= 0;
    }

    // Return how far the left or the right trigger is pulled, 0 to 1. Controllers use
    // one of two axes for each. A trigger that is a key comes to key() as L2 or R2.
    static float leftTrigger(InputDevice device, MotionEvent event) {
        return Math.max(trigger(device, event, AXIS_LTRIGGER), trigger(device, event, AXIS_BRAKE));
    }

    static float rightTrigger(InputDevice device, MotionEvent event) {
        return Math.max(trigger(device, event, AXIS_RTRIGGER), trigger(device, event, AXIS_GAS));
    }

    // Return the place of one axis between its ends, 0 to 1, or 0 for an axis that the controller has not.
    private static float trigger(InputDevice device, MotionEvent event, int axis) {
        MotionRange range = device.getMotionRange(axis, event.getSource());
        if (range == null)
            return 0;
        float value = event.getAxisValue(axis) - range.getMin();
        return value <= range.getFlat() ? 0 : value / range.getRange();
    }

    // Hand a trigger's pull on to the console's button that the trigger stands for, if it stands for any.
    private void pull(Pad pad, int button, float value) {
        int bit = bit(button);
        if (bit >= 0)
            pad.pull(bit, value);
    }

    // Return the horizontal axis of the right stick: Z on a controller that has Z and RZ, else RX.
    private static int rightX(InputDevice device) {
        return device.getMotionRange(AXIS_Z) != null && device.getMotionRange(AXIS_RZ) != null ? AXIS_Z : AXIS_RX;
    }

    private static int rightY(InputDevice device) { return rightX(device) == AXIS_Z ? AXIS_RZ : AXIS_RY; }

    // Return how far a stick or the directions are from rest, by the event's two axes.
    private static double distance(MotionEvent event, int x, int y) {
        return Math.hypot(event.getAxisValue(x), event.getAxisValue(y));
    }

    // Note how far the sticks, the triggers and the directions are pushed now. Return true if one of them has a new push.
    private boolean updatePushes(InputDevice device, MotionEvent event) {
        return pushes.update(device.getId(), distance(event, AXIS_X, AXIS_Y), distance(event, rightX(device), rightY(device)),
                leftTrigger(device, event), rightTrigger(device, event), distance(event, AXIS_HAT_X, AXIS_HAT_Y));
    }

    // Handle an event of a controller's sticks and triggers. A push lets the controller play. Return true if the app keeps
    // the event. It keeps those of a controller that does not play too: Android would make direction keys of them.
    // A canceled event lets go of everything that the controller holds. Android sends it when another window comes to the
    // front. It still has the sticks' last places, so they are not read.
    boolean motion(MotionEvent event) {
        if (!playing || !event.isFromSource(InputDevice.SOURCE_JOYSTICK))
            return false;
        InputDevice device = manager.getInputDevice(event.getDeviceId());
        if (!controller(device))
            return false;
        boolean canceled = event.getActionMasked() == ACTION_CANCEL;
        if (!canceled && updatePushes(device, event))
            use(device);
        int i = slots.find(device.getId());
        if (i < 0 || !plays(i))
            return true;
        if (canceled) {
            connect(i, device);
            return true;
        }
        Pad pad = pads[i];
        pad.stick(Pad.LEFT_X, event.getAxisValue(AXIS_X));
        pad.stick(Pad.LEFT_Y, event.getAxisValue(AXIS_Y));
        pad.stick(Pad.RIGHT_X, event.getAxisValue(rightX(device)));
        pad.stick(Pad.RIGHT_Y, event.getAxisValue(rightY(device)));

        pull(pad, KEYCODE_BUTTON_L2, leftTrigger(device, event));
        pull(pad, KEYCODE_BUTTON_R2, rightTrigger(device, event));
        pad.direction(event.getAxisValue(AXIS_HAT_X), event.getAxisValue(AXIS_HAT_Y));
        Bridge.pad(i, pad.snapshot());
        return true;
    }

    // Hide the touch controls while a film plays, tell them whether the player can look around, and hand the game's motor
    // requests on. Play calls this every 50 ms.
    void poll() {
        // Keep receiving releases for fingers already down when a film opens.
        boolean film = Bridge.film(false);
        overlay.setMayLook(!film && Bridge.mayLook());
        overlay.setAlpha(film ? 0 : 1);
        for (int i = 0; i < devices.length; i++) {
            if (!plays(i))
                continue;
            Vibrator motor = devices[i].getVibrator();
            if (!motor.hasVibrator())
                continue;
            int force = playing && overlay.hasWindowFocus() ? Bridge.rumble(i) : 0;
            // A 100 ms pulse spans two polls. Map 65535 to Android's 255
            // and send one stop when the game releases the motor.
            if (force != 0)
                motor.vibrate(VibrationEffect.createOneShot(100, Math.max(1, force / 257)));
            else if (vibrating[i])
                motor.cancel();
            vibrating[i] = force != 0;
        }
    }
}
