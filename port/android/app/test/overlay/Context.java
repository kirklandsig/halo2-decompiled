package android.content;

import android.content.res.Resources;

public class Context {
    private final Resources resources = new Resources();
    public Resources getResources() { return resources; }
    public <T> T getSystemService(Class<T> service) { return null; }
}
