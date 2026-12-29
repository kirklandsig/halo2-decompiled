// The places of a controller's sticks and triggers, or those of the fingers on the screen.
// An axis that the test does not name is at rest.
package android.view;

import java.util.HashMap;
import java.util.Map;

public class MotionEvent {
    public static final int AXIS_X = 0, AXIS_Y = 1, AXIS_Z = 11, AXIS_RX = 12, AXIS_RY = 13, AXIS_RZ = 14;
    public static final int AXIS_HAT_X = 15, AXIS_HAT_Y = 16;
    public static final int AXIS_LTRIGGER = 17, AXIS_RTRIGGER = 18, AXIS_GAS = 22, AXIS_BRAKE = 23;
    public static final int ACTION_DOWN = 0, ACTION_UP = 1, ACTION_MOVE = 2, ACTION_CANCEL = 3;
    public static final int ACTION_POINTER_DOWN = 5, ACTION_POINTER_UP = 6;
    public static final int FLAG_CANCELED = 0x20;
    private final int device;
    private final Map<Integer, Float> places = new HashMap<>();
    private int action, finger;
    private float[] fingerPlaces = {};

    public MotionEvent(int device) { this.device = device; }

    public MotionEvent with(int axis, float place) {
        places.put(axis, place);
        return this;
    }

    // A copy of this event as Android sends it to cancel what the controller holds. It has the same places of the sticks
    // and triggers, though they no longer count.
    public MotionEvent canceled() {
        MotionEvent event = new MotionEvent(device);
        event.places.putAll(places);
        event.action = ACTION_CANCEL;
        return event;
    }

    // An action of one finger. The places are those of all fingers on the screen, x and y by turns. The fingers count
    // from 0 in that order, and the argument finger is the number of the one that acts.
    public static MotionEvent touch(int action, int finger, float... places) {
        MotionEvent event = new MotionEvent(-1);
        event.action = action;
        event.finger = finger;
        event.fingerPlaces = places;
        return event;
    }

    public int getDeviceId() { return device; }
    public InputDevice getDevice() { return new InputDevice(device); }
    public int getSource() { return InputDevice.SOURCE_JOYSTICK; }
    public boolean isFromSource(int source) { return source == InputDevice.SOURCE_JOYSTICK; }
    public float getAxisValue(int axis) { return places.getOrDefault(axis, 0f); }

    public int getActionMasked() { return action; }
    public int getActionIndex() { return finger; }
    public int getFlags() { return 0; }
    public int getPointerCount() { return fingerPlaces.length / 2; }
    public int getPointerId(int index) { return index; }
    public int findPointerIndex(int id) { return id >= 0 && id < getPointerCount() ? id : -1; }
    public float getX(int index) { return fingerPlaces[2 * index]; }
    public float getY(int index) { return fingerPlaces[2 * index + 1]; }
}
