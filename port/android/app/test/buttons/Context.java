// Stand in for Android's Context, which gives the page its texts. A text without parts is "text" and its number.
// A text with parts is the list of its parts alone, such as "[name 0, name 1]".
package android.content;

import android.content.res.Resources;
import java.util.Arrays;

public class Context {
    public Resources getResources() { return new Resources(); }
    public String getString(int text) { return "text " + text; }
    public String getString(int text, Object... parts) { return Arrays.toString(parts); }
}
