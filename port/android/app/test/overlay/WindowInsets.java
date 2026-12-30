// Let tests set Android's insets separately for the system bars, gesture areas and camera cutout.
// Each inset measures how much space a feature takes from a window edge, even with the bars hidden.
package android.view;

import android.graphics.Insets;

public class WindowInsets {
    public static class Type {
        public static int systemBars() { return 1; }
        public static int systemGestures() { return 2; }
        public static int displayCutout() { return 4; }
    }

    public RoundedCorner getRoundedCorner(int position) { return null; }

    public final Insets bars = new Insets(), gestures = new Insets(), camera = new Insets();

    public Insets getInsetsIgnoringVisibility(int types) {
        Insets result = new Insets();
        if ((types & Type.systemBars()) != 0)
            include(result, bars);
        if ((types & Type.systemGestures()) != 0)
            include(result, gestures);
        if ((types & Type.displayCutout()) != 0)
            include(result, camera);
        return result;
    }

    private static void include(Insets result, Insets part) {
        result.left = Math.max(result.left, part.left);
        result.top = Math.max(result.top, part.top);
        result.right = Math.max(result.right, part.right);
        result.bottom = Math.max(result.bottom, part.bottom);
    }
}
