// The controller and overlay tests advance this clock themselves.
package android.os;

public class SystemClock {
    public static long now = 1000;
    public static long elapsedRealtime() { return now; }
    public static long uptimeMillis() { return now; }
}
