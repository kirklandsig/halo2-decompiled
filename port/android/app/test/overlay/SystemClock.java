// A clock that stands still. The test never waits.
package android.os;

public class SystemClock {
    public static long uptimeMillis() { return 1000; }
}
