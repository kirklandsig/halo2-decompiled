// Stand in for a joystick with a stable ID and descriptor.
// Every axis spans one unit with no dead zone.
package android.view;

import android.os.Vibrator;

public class InputDevice {
    public static final int SOURCE_JOYSTICK = 1;
    private final int id;
    public InputDevice(int id) { this.id = id; }
    public boolean isVirtual() { return false; }
    public boolean supportsSource(int source) { return true; }
    public String getDescriptor() { return "pad" + id; }
    public int getId() { return id; }
    public Vibrator getVibrator() { return new Vibrator(); }
    public MotionRange getMotionRange(int... axes) { return new MotionRange(); }

    public static class MotionRange {
        public float getRange() { return 1; }
        public float getFlat() { return 0; }
        public float getMin() { return 0; }
    }
}
