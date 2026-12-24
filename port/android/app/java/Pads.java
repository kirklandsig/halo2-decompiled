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
    private final Slots slots = new Slots();
    private final Pad[] pads = new Pad[4];
    private final InputDevice[] devices = new InputDevice[4];
    private final Runnable changed;
    private boolean playing;

    Pads(InputManager manager, Runnable changed) {
        this.manager = manager;
        this.changed = changed;
    }

    private static boolean controller(InputDevice device) {
        return device != null && !device.isVirtual() &&
                (device.supportsSource(InputDevice.SOURCE_GAMEPAD) || device.supportsSource(InputDevice.SOURCE_JOYSTICK));
    }

    boolean connected() {
        for (int id : manager.getInputDeviceIds())
            if (controller(manager.getInputDevice(id)))
                return true;
        return false;
    }

    void listen(boolean game) {
        playing = game;
        manager.registerInputDeviceListener(this, null);
        refresh();
    }

    void close() {
        manager.unregisterInputDeviceListener(this);
        for (int i = 0; i < 4; i++)
            disconnect(i);
        playing = false;
    }

    private void disconnect(int i) {
        if (devices[i] != null) {
            devices[i].getVibrator().cancel();
            slots.remove(devices[i].getId());
            devices[i] = null;
            pads[i] = null;
            Bridge.pad(i, null);
        }
    }

    private void refresh() {
        if (playing) {
            for (int id : manager.getInputDeviceIds()) {
                InputDevice device = manager.getInputDevice(id);
                if (!controller(device))
                    continue;
                int i = slots.connect(id, device.getDescriptor());
                if (i >= 0 && pads[i] == null) {
                    devices[i] = device;
                    pads[i] = new Pad();
                    Bridge.pad(i, pads[i].snapshot());
                }
            }
        }
        changed.run();
    }

    public void onInputDeviceAdded(int id) { refresh(); }
    public void onInputDeviceChanged(int id) { onInputDeviceRemoved(id); }
    public void onInputDeviceRemoved(int id) {
        int i = slots.find(id);
        if (i >= 0)
            disconnect(i);
        refresh();
    }

    // Android translates vendor layouts to these logical buttons.
    private static final int[] buttons = {
        KEYCODE_DPAD_UP, KEYCODE_DPAD_DOWN, KEYCODE_DPAD_LEFT, KEYCODE_DPAD_RIGHT,
        KEYCODE_BUTTON_START, KEYCODE_BUTTON_SELECT, KEYCODE_BUTTON_THUMBL, KEYCODE_BUTTON_THUMBR,
        KEYCODE_BUTTON_A, KEYCODE_BUTTON_B, KEYCODE_BUTTON_X, KEYCODE_BUTTON_Y,
        KEYCODE_BUTTON_R1, KEYCODE_BUTTON_L1, KEYCODE_BUTTON_L2, KEYCODE_BUTTON_R2
    };

    boolean key(KeyEvent event) {
        int i = slots.find(event.getDeviceId());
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

    private static void stick(Pad pad, InputDevice device, MotionEvent event, int index, int axis) {
        MotionRange range = device.getMotionRange(axis, event.getSource());
        pad.stick(index, event.getAxisValue(axis), range == null ? 0 : range.getFlat());
    }

    private static float trigger(InputDevice device, MotionEvent event, int axis) {
        MotionRange range = device.getMotionRange(axis, event.getSource());
        if (range == null)
            return 0;
        float value = event.getAxisValue(axis) - range.getMin();
        return value <= range.getFlat() ? 0 : value / range.getRange();
    }

    boolean motion(MotionEvent event) {
        int i = slots.find(event.getDeviceId());
        if (i < 0 || !event.isFromSource(InputDevice.SOURCE_JOYSTICK))
            return false;
        Pad pad = pads[i];
        InputDevice device = devices[i];
        stick(pad, device, event, 0, AXIS_X);
        stick(pad, device, event, 1, AXIS_Y);
        boolean z = device.getMotionRange(AXIS_Z) != null && device.getMotionRange(AXIS_RZ) != null;
        stick(pad, device, event, 2, z ? AXIS_Z : AXIS_RX);
        stick(pad, device, event, 3, z ? AXIS_RZ : AXIS_RY);
        pad.trigger(0, Math.max(trigger(device, event, AXIS_LTRIGGER), trigger(device, event, AXIS_BRAKE)));
        pad.trigger(1, Math.max(trigger(device, event, AXIS_RTRIGGER), trigger(device, event, AXIS_GAS)));
        pad.direction(event.getAxisValue(AXIS_HAT_X), event.getAxisValue(AXIS_HAT_Y));
        Bridge.pad(i, pad.snapshot());
        return true;
    }

    void rumble() {
        for (int i = 0; i < 4; i++) {
            if (devices[i] == null)
                continue;
            Vibrator motor = devices[i].getVibrator();
            if (!motor.hasVibrator())
                continue;
            int force = Bridge.rumble(i);
            if (force == 0)
                motor.cancel();
            else
                motor.vibrate(VibrationEffect.createOneShot(100, Math.max(1, force / 257)));
        }
    }
}
