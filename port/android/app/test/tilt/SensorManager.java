// Stand in for the phone's sensors: one gyroscope or none, and who listens to it.
package android.hardware;

public class SensorManager {
    public Sensor gyroscope = new Sensor();
    public SensorEventListener listener;
    public int asked, starts, stops;
    public boolean refuses;

    public Sensor getDefaultSensor(int type) {
        assert type == Sensor.TYPE_GYROSCOPE;
        asked++;
        return gyroscope;
    }

    public boolean registerListener(SensorEventListener listener, Sensor sensor, int microseconds) {
        // Keep within the 200 Hz limit for this app on Android 12 and later.
        assert sensor == gyroscope && microseconds >= 5000 && this.listener == null;
        if (refuses)
            return false;
        starts++;
        this.listener = listener;
        return true;
    }

    public void unregisterListener(SensorEventListener listener) {
        assert this.listener == listener;
        stops++;
        this.listener = null;
    }
}
