// The places of a controller's sticks and triggers. An axis that the test does not name is at rest.
package android.view;

import java.util.HashMap;
import java.util.Map;

public class MotionEvent {
    public static final int AXIS_X = 0, AXIS_Y = 1, AXIS_Z = 11, AXIS_RX = 12, AXIS_RY = 13, AXIS_RZ = 14;
    public static final int AXIS_HAT_X = 15, AXIS_HAT_Y = 16;
    public static final int AXIS_LTRIGGER = 17, AXIS_RTRIGGER = 18, AXIS_GAS = 22, AXIS_BRAKE = 23;
    private final int device;
    private final Map<Integer, Float> places = new HashMap<>();

    public MotionEvent(int device) { this.device = device; }

    public MotionEvent with(int axis, float place) {
        places.put(axis, place);
        return this;
    }

    public int getDeviceId() { return device; }
    public InputDevice getDevice() { return new InputDevice(device); }
    public int getSource() { return InputDevice.SOURCE_JOYSTICK; }
    public boolean isFromSource(int source) { return source == InputDevice.SOURCE_JOYSTICK; }
    public float getAxisValue(int axis) { return places.getOrDefault(axis, 0f); }
}
