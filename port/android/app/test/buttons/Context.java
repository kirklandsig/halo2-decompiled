// The app's texts, as numbers and what is put into them.
package android.content;

import android.content.res.Resources;
import java.util.Arrays;

public class Context {
    public Resources getResources() { return new Resources(); }
    public String getString(int text) { return "text " + text; }
    public String getString(int text, Object... parts) { return Arrays.toString(parts); }
}
