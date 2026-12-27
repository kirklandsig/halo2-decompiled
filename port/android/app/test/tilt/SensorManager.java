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
        // Android refuses more than 200 events a second without a permission.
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
