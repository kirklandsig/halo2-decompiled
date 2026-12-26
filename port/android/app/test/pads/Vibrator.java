// Count pulses and stops across the simulated controllers.
// The test reads these totals after each round of motor requests.
package android.os;

public class Vibrator {
    public static int pulses, stops;
    public boolean hasVibrator() { return true; }
    public void vibrate(VibrationEffect effect) { pulses++; }
    public void cancel() { stops++; }
}
