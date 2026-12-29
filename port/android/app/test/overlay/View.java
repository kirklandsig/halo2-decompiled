// Stand in for a view over the game's picture. It keeps to Android's own rule for that place: what a layout found
// invisible stays unseen until the next layout, however often it is drawn. Android asks for a layout by itself only when a
// view changes to or from GONE, and this stand-in has no GONE. What was drawn stays as it is until the view asks to be
// drawn anew.
package android.view;

import android.content.Context;
import android.content.res.Resources;
import android.graphics.Canvas;
import android.graphics.Rect;
import android.os.SystemClock;
import java.util.List;

public class View {
    public static final int VISIBLE = 0, INVISIBLE = 4;
    private final Context context;
    private int visibility, width, height;
    private float alpha = 1;
    private boolean layoutRequested = true, foundVisible;
    private Canvas drawn;       // null when the view has to be drawn anew
    public boolean focused = true;

    public View(Context context) { this.context = context; }

    public int getVisibility() { return visibility; }
    public void setVisibility(int value) {
        visibility = value;
        invalidate();
    }
    public void setAlpha(float value) { alpha = value; }
    public float getAlpha() { return alpha; }
    public int getWidth() { return width; }
    public int getHeight() { return height; }
    public boolean hasWindowFocus() { return focused; }
    public Resources getResources() { return context.getResources(); }
    public Display getDisplay() { return null; }
    public WindowInsets getRootWindowInsets() { return null; }
    public void requestLayout() { layoutRequested = true; }
    public void requestApplyInsets() {}
    public void invalidate() { drawn = null; }
    public void setSystemGestureExclusionRects(List<Rect> places) {}
    // Overlay has one timer. Advance it by one sample, without sleeping.
    private Runnable next;
    private long delay;

    public boolean postDelayed(Runnable action, long milliseconds) {
        assert next == null;
        next = action;
        delay = milliseconds;
        return true;
    }

    public boolean removeCallbacks(Runnable action) {
        if (next == action)
            next = null;
        return true;
    }

    public void tick() {
        Runnable action = next;
        next = null;
        SystemClock.now += delay;
        action.run();
    }

    protected void onAttachedToWindow() {}
    protected void onDetachedFromWindow() {}
    protected void onSizeChanged(int newWidth, int newHeight, int oldWidth, int oldHeight) {}
    protected void onDraw(Canvas canvas) {}
    public void onWindowFocusChanged(boolean gained) {}

    // The window gives the view another size.
    public void resize(int newWidth, int newHeight) {
        int oldWidth = width, oldHeight = height;
        width = newWidth;
        height = newHeight;
        onSizeChanged(width, height, oldWidth, oldHeight);
        requestLayout();
        invalidate();
    }

    // The window takes away its focus or gives it back.
    public void focus(boolean gained) {
        focused = gained;
        onWindowFocusChanged(gained);
    }

    // Show the next picture of the window. Return what the player sees of this view in it.
    public Canvas picture() {
        if (layoutRequested)
            foundVisible = visibility == VISIBLE;
        layoutRequested = false;
        if (visibility != VISIBLE || !foundVisible || alpha == 0)
            return new Canvas();
        if (drawn == null) {
            drawn = new Canvas();
            onDraw(drawn);
        }
        return drawn;
    }
}
