// Stand in for a joystick with a stable ID and descriptor. A number below 0 is Android's own keyboard, a virtual device.
// Every axis spans one unit with no dead zone.
package android.view;

import android.os.Vibrator;

public class InputDevice {
    public static final int SOURCE_JOYSTICK = 1;
    private final int id;
    public InputDevice(int id) { this.id = id; }
    public boolean isVirtual() { return id < 0; }
    public boolean supportsSource(int source) { return true; }
    public String getDescriptor() { return "pad" + id; }
    public String getName() { return "Pad " + id; }
    public int getVendorId() { return 0x45e; }
    public int getProductId() { return 0xb00 + id; }
    public int getId() { return id; }
    public Vibrator getVibrator() { return new Vibrator(); }
    public MotionRange getMotionRange(int... axes) { return new MotionRange(); }

    public static class MotionRange {
        public float getRange() { return 1; }
        public float getFlat() { return 0; }
        public float getMin() { return 0; }
    }
}
