// Stand in for the app's resources: a label of two lines for each control, a different text for each number in R.string,
// and the screen's dots per inch.
package android.content.res;

import android.util.DisplayMetrics;
import java.util.Arrays;

public class Resources {
    private static final int BUTTON_COUNT = 16;  // The buttons before Touch.MOVE in the app's package.

    public String[] getStringArray(int id) {
        String[] texts = new String[BUTTON_COUNT];
        Arrays.fill(texts, "one\ntwo");
        return texts;
    }
    public String getString(int id) { return "text " + id; }
    public DisplayMetrics getDisplayMetrics() { return new DisplayMetrics(); }
}
