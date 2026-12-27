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
    private final Pad[] pads = new Pad[4];
    private final InputDevice[] devices = new InputDevice[4];
    private final boolean[] vibrating = new boolean[devices.length];
    private final Overlay overlay;
    private boolean playing;

    Pads(InputManager manager, Overlay overlay) {
        this.manager = manager;
        this.overlay = overlay;
        slots = new Slots(() -> overlay.enable(false));
    }

    // Return true for a physical device that supports joystick input and has
    // an X axis. This rules out fingerprint readers and rows of buttons
    // that some phones also list as gamepads.
    private static boolean controller(InputDevice device) {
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

    // Each entry's index is the bit passed to Pad.key().
    // Touch uses the same order for its first sixteen controls.
    private static final int[] buttons = {
        KEYCODE_DPAD_UP, KEYCODE_DPAD_DOWN, KEYCODE_DPAD_LEFT, KEYCODE_DPAD_RIGHT,
        KEYCODE_BUTTON_START, KEYCODE_BUTTON_SELECT, KEYCODE_BUTTON_THUMBL, KEYCODE_BUTTON_THUMBR,
        KEYCODE_BUTTON_A, KEYCODE_BUTTON_B, KEYCODE_BUTTON_X, KEYCODE_BUTTON_Y,
        KEYCODE_BUTTON_R1, KEYCODE_BUTTON_L1, KEYCODE_BUTTON_L2, KEYCODE_BUTTON_R2
    };

    boolean key(KeyEvent event) {
        int i = playing ? slots.find(event.getDeviceId()) : -1;
        if (i < 0)
            return false;
        int code = event.getKeyCode();
        if (code == KEYCODE_BACK)
            code = KEYCODE_BUTTON_SELECT;
        for (int bit = 0; bit < buttons.length; bit++) {
            if (code == buttons[bit]) {
                pads[i].key(bit, event.getAction() == KeyEvent.ACTION_DOWN);
                Bridge.pad(i, pads[i].snapshot());
                return true;
            }
        }
        return false;
    }

    private static float trigger(InputDevice device, MotionEvent event, int axis) {
        MotionRange range = device.getMotionRange(axis, event.getSource());
        if (range == null)
            return 0;
        float value = event.getAxisValue(axis) - range.getMin();
        return value <= range.getFlat() ? 0 : value / range.getRange();
    }

    boolean motion(MotionEvent event) {
        int i = playing ? slots.find(event.getDeviceId()) : -1;
        if (i < 0 || !event.isFromSource(InputDevice.SOURCE_JOYSTICK))
            return false;
        Pad pad = pads[i];
        InputDevice device = devices[i];
        pad.stick(0, event.getAxisValue(AXIS_X));
        pad.stick(1, event.getAxisValue(AXIS_Y));

        boolean hasZPair = device.getMotionRange(AXIS_Z) != null && device.getMotionRange(AXIS_RZ) != null;
        pad.stick(2, event.getAxisValue(hasZPair ? AXIS_Z : AXIS_RX));
        pad.stick(3, event.getAxisValue(hasZPair ? AXIS_RZ : AXIS_RY));

        pad.trigger(0, Math.max(trigger(device, event, AXIS_LTRIGGER), trigger(device, event, AXIS_BRAKE)));
        pad.trigger(1, Math.max(trigger(device, event, AXIS_RTRIGGER), trigger(device, event, AXIS_GAS)));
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
