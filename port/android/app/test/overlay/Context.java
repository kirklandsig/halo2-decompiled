// Stand in for Android's Context, with the app's resources and no system service. Overlay asks for the display manager but
// uses it only when it is attached to a window or detached from one, which these tests never do.
package android.content;

import android.content.res.Resources;

public class Context {
    private final Resources resources = new Resources();
    public Resources getResources() { return resources; }
    public <T> T getSystemService(Class<T> service) { return null; }
}
