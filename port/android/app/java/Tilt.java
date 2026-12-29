// Turn the view with the phone: hand the gyroscope's turns to the game while it asks for them.
// A turn of the phone by an angle goes on as that angle, along the edges of the picture as the player sees it.
package io.github.kirklandsig.halo2port;

import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import android.view.Surface;
import java.util.function.IntSupplier;

final class Tilt implements SensorEventListener {
    // Request 100 events per second, about three per game picture.
    // Android requires permission only for more than 200 per second.
    private static final int PERIOD_US = 10000;
    // Ignore turns below 0.3 degrees per second as hand tremor or sensor noise. Count all others in full.
    private static final double TREMBLING = Math.toRadians(.3);
    // Events further apart than this have others missing between them, and nobody knows the turn in the gap.
    private static final long LONGEST_STEP_NS = 100000000;

    private final SensorManager manager;
    private final IntSupplier rotation;
    private Sensor gyroscope;
    private boolean listening;
    private int lastRotation;
    private long lastEvent;     // Zero until the first event, which only starts the clock.

    // The second argument returns the display's rotation, one of the Surface.ROTATION constants.
    Tilt(SensorManager manager, IntSupplier rotation) {
        this.manager = manager;
        this.rotation = rotation;
    }

    // Starts or stops the gyroscope as the game requests. Tilt waits until the game asks for turns
    // before it looks for the sensor.
    void poll() {
        boolean wanted = Bridge.tilt(0, 0);
        if (wanted == listening)
            return;
        if (!wanted) {
            pause();
            return;
        }
        if (gyroscope == null)
            gyroscope = manager.getDefaultSensor(Sensor.TYPE_GYROSCOPE);
        lastEvent = 0;
        listening = gyroscope != null && manager.registerListener(this, gyroscope, PERIOD_US);
    }

    // Stops the gyroscope at once. The next poll can start it again.
    void pause() {
        if (listening)
            manager.unregisterListener(this);
        listening = false;
    }

    // Adds the turn since the event before. The rates are radians a second around the phone's own axes:
    // x to the right and y to the top of the phone held upright, counterclockwise when seen from the axis's tip.
    public void onSensorChanged(SensorEvent event) {
        int turned = rotation.getAsInt();
        long step = event.timestamp - lastEvent;
        boolean follows = lastEvent != 0 && turned == lastRotation && step > 0 && step <= LONGEST_STEP_NS;
        lastEvent = event.timestamp;
        lastRotation = turned;
        if (!listening || !follows)
            return;
        double x = event.values[0], y = event.values[1];
        double aroundRight, aroundTop;  // The same rates around the picture's axes.
        switch (turned) {
            case Surface.ROTATION_90: aroundRight = -y; aroundTop = x; break;
            case Surface.ROTATION_180: aroundRight = -x; aroundTop = -y; break;
            case Surface.ROTATION_270: aroundRight = y; aroundTop = -x; break;
            default: aroundRight = x; aroundTop = y;
        }
        if (Math.hypot(aroundRight, aroundTop) < TREMBLING)
            return;
        double seconds = step / 1e9;
        Bridge.tilt((float)(-aroundTop * seconds), (float)(-aroundRight * seconds));
    }

    public void onAccuracyChanged(Sensor sensor, int accuracy) {}
}
