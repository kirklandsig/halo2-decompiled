// Check aiming by tilting with made-up events of the gyroscope: the axes for each way the phone is held,
// the angle, trembling, pauses and gaps, when the sensor runs, and a phone without one.
package io.github.kirklandsig.halo2port;

import android.hardware.*;
import android.view.Surface;

// The game: whether it takes turns now, and the sum of those it got.
class Bridge {
    static boolean wanted;
    static double right, down;

    static boolean tilt(float moreRight, float moreDown) {
        if (wanted) {
            right += moreRight;
            down += moreDown;
        }
        return wanted;
    }
}

public class TiltTest {
    private static final long MS = 1000000;
    private static int rotation = Surface.ROTATION_90;
    private static long now = 5000 * MS;

    // Turns the phone for some milliseconds, at degrees a second around its own axes, with an event every step.
    private static void turn(SensorManager phone, int milliseconds, int step, double x, double y, double z) {
        for (int at = 0; at < milliseconds; at += step) {
            now += step * MS;
            phone.listener.onSensorChanged(new SensorEvent(now, Math.toRadians(x), Math.toRadians(y), Math.toRadians(z)));
        }
    }

    // Whether the game got this turn, in degrees, since the last check.
    private static boolean turned(double right, double down) {
        boolean same = Math.abs(Math.toDegrees(Bridge.right) - right) < 1e-3
                && Math.abs(Math.toDegrees(Bridge.down) - down) < 1e-3;
        if (!same)
            System.out.println("turned " + Math.toDegrees(Bridge.right) + " right and " + Math.toDegrees(Bridge.down) + " down");
        Bridge.right = Bridge.down = 0;
        return same;
    }

    private static void sensorUse(SensorManager phone, Tilt tilt) {
        for (int i = 0; i < 100; i++)
            tilt.poll();
        tilt.pause();
        assert phone.asked == 0 && phone.starts == 0 && phone.stops == 0;
        Bridge.wanted = true;
        tilt.poll();
        tilt.poll();
        assert phone.asked == 1 && phone.starts == 1 && phone.listener == tilt;
        Bridge.wanted = false;
        tilt.poll();
        assert phone.stops == 1 && phone.listener == null;
        System.out.println("PASS no sensor is looked for while the setting is off, and it rests outside a level");
    }

    // Check which way the view turns in each display orientation. Turning the phone like a wheel leaves the view still.
    // The first event after a start or after a turn of the picture only sets the time, so the phone is at rest for it.
    private static void axes(SensorManager phone) {
        turn(phone, 10, 10, 0, 0, 0);
        // Turned a quarter to the left, the phone's top points left and its right edge up.
        turn(phone, 500, 10, -60, 0, 0);
        assert turned(30, 0);
        turn(phone, 500, 10, 0, 20, 0);
        assert turned(0, 10);
        // Turned a quarter to the right, both point the other way.
        rotation = Surface.ROTATION_270;
        turn(phone, 10, 10, 0, 0, 0);
        turn(phone, 500, 10, 60, 0, 0);
        assert turned(30, 0);
        turn(phone, 500, 10, 0, -20, 0);
        assert turned(0, 10);
        // A tablet's picture can stand the way its axes do, or upside down.
        rotation = Surface.ROTATION_0;
        turn(phone, 10, 10, 0, 0, 0);
        turn(phone, 500, 10, -20, -60, 0);
        assert turned(30, 10);
        rotation = Surface.ROTATION_180;
        turn(phone, 10, 10, 0, 0, 0);
        turn(phone, 500, 10, 20, 60, 0);
        assert turned(30, 10);
        rotation = Surface.ROTATION_90;
        turn(phone, 10, 10, 0, 0, 0);
        turn(phone, 500, 10, 0, 0, 90);
        assert turned(0, 0);
        System.out.println("PASS right and down for each way the phone is held, and none for turning it like a wheel");
    }

    private static void angles(SensorManager phone) {
        for (int step : new int[]{5, 10, 20}) {
            turn(phone, step, step, 0, 0, 0);
            turn(phone, 1000, step, -40, 0, 0);
            assert turned(40, 0);
        }
        turn(phone, 10000, 10, -.2, .2, 5);
        assert turned(0, 0);
        turn(phone, 1000, 10, -.3, .3, 0);
        assert turned(.3, .3);
        turn(phone, 100, 10, -40, 0, 0);
        turn(phone, 100, 10, 40, 0, 0);
        assert turned(0, 0);
        System.out.println("PASS the same angle at 50 to 200 events a second, and no trembling below 0.3 degrees a second");
    }

    private static void gaps(SensorManager phone, Tilt tilt) {
        turn(phone, 10, 10, -40, 0, 0);
        assert turned(.4, 0);
        turn(phone, 2000, 2000, -40, 0, 0);
        assert turned(0, 0);
        turn(phone, 50, 10, -40, 0, 0);
        assert turned(2, 0);
        // A half turn of the phone turns the picture: the event between belongs to neither way.
        rotation = Surface.ROTATION_270;
        turn(phone, 10, 10, -40, 0, 0);
        assert turned(0, 0);
        rotation = Surface.ROTATION_90;
        turn(phone, 10, 10, 0, 0, 0);

        SensorEventListener before = phone.listener;
        tilt.pause();
        assert phone.listener == null;
        // Events that were on their way when the app paused, then the first ones after it.
        now += 10 * MS;
        before.onSensorChanged(new SensorEvent(now, -1, 0, 0));
        assert turned(0, 0);
        tilt.poll();
        turn(phone, 10, 10, -40, 0, 0);
        assert turned(0, 0);
        turn(phone, 50, 10, -40, 0, 0);
        assert turned(2, 0);
        System.out.println("PASS no jump after a pause, lost events or a turn of the picture");
    }

    private static void noSensor() {
        SensorManager phone = new SensorManager();
        Tilt tilt = new Tilt(phone, () -> rotation);
        phone.refuses = true;
        tilt.poll();
        assert phone.starts == 0;
        phone.refuses = false;
        tilt.poll();
        assert phone.starts == 1;
        SensorManager without = new SensorManager();
        without.gyroscope = null;
        tilt = new Tilt(without, () -> rotation);
        tilt.poll();
        tilt.pause();
        assert without.starts == 0 && without.stops == 0;
        System.out.println("PASS a phone without a gyroscope, and one that refuses it once");
    }

    public static void main(String[] args) {
        SensorManager phone = new SensorManager();
        Tilt tilt = new Tilt(phone, () -> rotation);
        sensorUse(phone, tilt);
        Bridge.wanted = true;
        tilt.poll();
        axes(phone);
        angles(phone);
        gaps(phone, tilt);
        noSensor();
    }
}
