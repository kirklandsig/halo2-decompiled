// The test advances this clock when it runs a delayed callback.
package android.os;

public class SystemClock {
    public static long now = 1000;
    public static long uptimeMillis() { return now; }
}
