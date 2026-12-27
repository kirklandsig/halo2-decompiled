// A made-up event of the gyroscope: radians a second around the phone's x, y and z, and when, in nanoseconds.
package android.hardware;

public class SensorEvent {
    public final float[] values;
    public final long timestamp;

    public SensorEvent(long timestamp, double x, double y, double z) {
        this.timestamp = timestamp;
        values = new float[]{(float)x, (float)y, (float)z};
    }
}
