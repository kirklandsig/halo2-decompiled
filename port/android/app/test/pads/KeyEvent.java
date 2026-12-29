// A key of a controller or of the phone, with Android's codes for those that the app or its tests look at.
package android.view;

public class KeyEvent {
    public static final int ACTION_DOWN = 0, ACTION_UP = 1;
    public static final int KEYCODE_BACK = 4;
    public static final int KEYCODE_DPAD_UP = 19, KEYCODE_DPAD_DOWN = 20, KEYCODE_DPAD_LEFT = 21, KEYCODE_DPAD_RIGHT = 22;
    public static final int KEYCODE_VOLUME_UP = 24;
    public static final int KEYCODE_BUTTON_A = 96, KEYCODE_BUTTON_L2 = 104, KEYCODE_BUTTON_R2 = 105;
    public static final int KEYCODE_BUTTON_SELECT = 109, KEYCODE_BUTTON_MODE = 110;
    private final int device, action, code;
    // How often Android has sent the press before, for a key that is held.
    public int repeats;

    // Make a key event for the given device. The tests use -1 for the phone's own keys.
    // getDevice returns null for a negative device ID.
    public KeyEvent(int device, int action, int code) {
        this.device = device;
        this.action = action;
        this.code = code;
    }

    public int getDeviceId() { return device; }
    public InputDevice getDevice() { return device < 0 ? null : new InputDevice(device); }
    public int getAction() { return action; }
    public int getKeyCode() { return code; }
    public int getRepeatCount() { return repeats; }
}
