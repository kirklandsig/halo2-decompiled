// Connect Android controllers to the game's four slots on the UI thread.
// Pass complete snapshots to the game and send its motor requests to each pad.
package io.github.kirklandsig.halo2port;

import android.hardware.input.InputManager;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.view.InputDevice;
import android.view.InputDevice.MotionRange;
import android.view.KeyEvent;
import android.view.MotionEvent;

import static android.view.KeyEvent.*;
import static android.view.MotionEvent.*;

final class Pads implements InputManager.InputDeviceListener {
    private final InputManager manager;
    private final Slots slots;
    private final Pad[] pads = new Pad[4]; // one for each of the game's ports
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
    }

    // Return true for a physical device that supports joystick input and has
    // an X axis. This rules out fingerprint readers and rows of buttons
    // that some phones also list as gamepads.
    static boolean controller(InputDevice device) {
        return device != null && !device.isVirtual() &&
                device.supportsSource(InputDevice.SOURCE_JOYSTICK) && device.getMotionRange(AXIS_X) != null;
    }

    // Start watching for controller changes and assign connected pads to slots.
    // Recheck assigned slots first. Devices can disappear while the
    // listener is unregistered, and surviving pads keep their slots.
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
        // Reconnecting each physical pad also stops its motors.
        if (slots.touch())
            Bridge.pad(0, new Pad(true).snapshot());
        for (int i = 0; i < devices.length; i++)
            if (devices[i] != null)
                connect(i, devices[i]);
    }

    // Stops the pad's motors and removes it from its slot.
    // Slot zero stays connected when switching between a pad and touch.
    // The new source sends a neutral snapshot.
    private void disconnect(int i) {
        if (devices[i] != null) {
            devices[i].getVibrator().cancel();
            slots.remove(devices[i].getId());
            devices[i] = null;
            pads[i] = null;
            if (i != 0)
                Bridge.pad(i, null);
        }
    }

    private void connect(int i, InputDevice device) {
        if (devices[i] != null)
            devices[i].getVibrator().cancel();
        devices[i] = device;
        vibrating[i] = false;
        pads[i] = new Pad(false);
        Bridge.pad(i, pads[i].snapshot());
    }

    private void refresh() {
        if (!playing)
            return;
        for (int id : manager.getInputDeviceIds()) {
            InputDevice device = manager.getInputDevice(id);
            if (!controller(device))
                continue;
            int i = slots.connect(id, device.getDescriptor());
            if (i >= 0 && pads[i] == null)
                connect(i, device);
        }
        if (slots.touch())
            overlay.enable(true);
    }

    public void onInputDeviceAdded(int id) { refresh(); }

    // Reconnect a changed controller in its current slot. Otherwise,
    // remove any old assignment and check the connected devices again.
    // A change of axes or buttons must not move player two into
    // player one's place while the touch controls are in use.
    public void onInputDeviceChanged(int id) {
        if (!playing)
            return;
        int i = slots.find(id);
        InputDevice device = manager.getInputDevice(id);
        if (i >= 0 && controller(device))
            connect(i, device);
        else
            onInputDeviceRemoved(id);
    }

    public void onInputDeviceRemoved(int id) {
        if (!playing)
            return;
        int i = slots.find(id);
        if (i >= 0)
            disconnect(i);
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

    // Handle a key from a controller in play. Return true if the app keeps the event.
    // Directions and the buttons that stand for one of the console's reach the game.
    // The app keeps the other buttons too, because Android can turn them into other
    // keys, such as B into Back.
    boolean key(KeyEvent event) {
        int i = playing ? slots.find(event.getDeviceId()) : -1;
        if (i < 0)
            return false;
        int button = button(event), bit = bit(button);
        if (bit >= 0) {
            pads[i].key(bit, event.getAction() == KeyEvent.ACTION_DOWN);
            Bridge.pad(i, pads[i].snapshot());
        }
        return bit >= 0 || ButtonChoice.isButton(button);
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

    boolean motion(MotionEvent event) {
        int i = playing ? slots.find(event.getDeviceId()) : -1;
        if (i < 0 || !event.isFromSource(InputDevice.SOURCE_JOYSTICK))
            return false;
        Pad pad = pads[i];
        InputDevice device = devices[i];
        pad.stick(Pad.LEFT_X, event.getAxisValue(AXIS_X));
        pad.stick(Pad.LEFT_Y, event.getAxisValue(AXIS_Y));

        boolean hasZPair = device.getMotionRange(AXIS_Z) != null && device.getMotionRange(AXIS_RZ) != null;
        pad.stick(Pad.RIGHT_X, event.getAxisValue(hasZPair ? AXIS_Z : AXIS_RX));
        pad.stick(Pad.RIGHT_Y, event.getAxisValue(hasZPair ? AXIS_RZ : AXIS_RY));

        pull(pad, KEYCODE_BUTTON_L2, leftTrigger(device, event));
        pull(pad, KEYCODE_BUTTON_R2, rightTrigger(device, event));
        pad.direction(event.getAxisValue(AXIS_HAT_X), event.getAxisValue(AXIS_HAT_Y));
        Bridge.pad(i, pad.snapshot());
        return true;
    }

    void poll() {
        // Keep receiving releases for fingers already down when a film opens.
        overlay.setAlpha(Bridge.film(false) ? 0 : 1);
        for (int i = 0; i < devices.length; i++) {
            if (devices[i] == null)
                continue;
            Vibrator motor = devices[i].getVibrator();
            if (!motor.hasVibrator())
                continue;
            int force = Bridge.rumble(i);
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
