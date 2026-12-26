// Draw the touch controls and follow fingers on the UI thread.
// Send button changes immediately and sample the accumulated drag on a timer.
package io.github.kirklandsig.halo2port;

import android.content.Context;
import android.graphics.*;
import android.hardware.display.DisplayManager;
import android.os.Build;
import android.os.SystemClock;
import android.util.DisplayMetrics;
import android.view.*;
import java.util.Collections;

import static io.github.kirklandsig.halo2port.Touch.*;

final class Overlay extends View implements DisplayManager.DisplayListener {
    private final Touch touch = new Touch();
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final String[][] labels;
    private final DisplayManager displays;
    private final Runnable read = this::sample;
    private long previous;
    private int rotation;
    private boolean hints = true;
    private float unit;

    Overlay(Context context) {
        super(context);
        displays = context.getSystemService(DisplayManager.class);
        String[] controls = getResources().getStringArray(R.array.controls);
        labels = new String[controls.length][];
        for (int i = 0; i < controls.length; i++)
            labels[i] = controls[i].split("\n");
        paint.setTextAlign(Paint.Align.CENTER);
        paint.setTypeface(Typeface.DEFAULT_BOLD);
        setVisibility(INVISIBLE);
    }

    void enable(boolean on) {
        if (on == (getVisibility() == VISIBLE))
            return;
        setVisibility(on ? VISIBLE : INVISIBLE);
        reset();
    }

    private void reset() {
        removeCallbacks(read);
        previous = 0;
        touch.cancel();
        if (getVisibility() == VISIBLE) {
            Bridge.pad(0, touch.snapshot(0));
            invalidate();
        }
    }

    protected void onAttachedToWindow() {
        super.onAttachedToWindow();
        rotation = getDisplay().getRotation();
        displays.registerDisplayListener(this, null);
    }

    protected void onDetachedFromWindow() {
        displays.unregisterDisplayListener(this);
        reset();
        super.onDetachedFromWindow();
    }

    // Resets the touch controls and requests fresh insets when the display rotates.
    // A half-turn can move the cutout without changing the view's size.
    public void onDisplayChanged(int id) {
        if (getDisplay() != null && rotation != getDisplay().getRotation()) {
            rotation = getDisplay().getRotation();
            reset();
            requestApplyInsets();
        }
    }

    public void onDisplayAdded(int id) {}
    public void onDisplayRemoved(int id) {}

    public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if (!focused)
            reset();
    }

    public WindowInsets onApplyWindowInsets(WindowInsets insets) {
        arrange(insets);
        return insets;
    }

    protected void onSizeChanged(int width, int height, int oldWidth, int oldHeight) {
        arrange(getRootWindowInsets());
    }

    private void arrange(WindowInsets insets) {
        reset();
        // Thumbs start at the edges, where the system waits for its Back gesture.
        setSystemGestureExclusionRects(Collections.singletonList(new Rect(0, 0, getWidth(), getHeight())));
        DisplayMetrics metrics = getResources().getDisplayMetrics();
        float dpi = metrics.xdpi > 0 ? metrics.xdpi : metrics.densityDpi;
        float pixelsPerMm = dpi / 25.4f;
        Insets edges = Insets.NONE;
        float corner = 3 * pixelsPerMm;
        if (insets != null) {
            edges = insets.getInsetsIgnoringVisibility(WindowInsets.Type.systemGestures()
                    | WindowInsets.Type.displayCutout() | WindowInsets.Type.systemBars());
            if (Build.VERSION.SDK_INT >= 31) {
                // A quarter circle meets its diagonal about 0.293 radii
                // from either edge. Keep the whole button inside it.
                for (int i = 0; i < 4; i++) {
                    RoundedCorner c = insets.getRoundedCorner(i);
                    if (c != null)
                        corner = Math.max(corner, .3f * c.getRadius());
                }
            }
        }
        float left = Math.max(edges.left, corner);
        float top = Math.max(edges.top, corner);
        float right = getWidth() - Math.max(edges.right, corner);
        float bottom = getHeight() - Math.max(edges.bottom, corner);
        unit = left < right && top < bottom ? touch.layout(left, top, right, bottom, pixelsPerMm) : 0;
    }

    public boolean onTouchEvent(MotionEvent event) {
        if (getVisibility() != VISIBLE || !hasWindowFocus() || unit == 0)
            return false;
        int action = event.getActionMasked();
        boolean canceled = false;
        if (Build.VERSION.SDK_INT >= 33)
            canceled = (event.getFlags() & MotionEvent.FLAG_CANCELED) != 0;
        if (action == MotionEvent.ACTION_CANCEL || (action == MotionEvent.ACTION_UP && canceled)) {
            reset();
            return true;
        }

        // A missing finger means we lost its release. A new gesture must
        // also clear any fingers left over from the previous one.
        int present = 0;
        for (int i = 0; i < event.getPointerCount(); i++)
            present |= 1 << event.getPointerId(i);
        if (touch.missing(action == MotionEvent.ACTION_DOWN ? 0 : present)) {
            reset();
            if (action != MotionEvent.ACTION_DOWN)
                return true;
        }

        long now = SystemClock.uptimeMillis();
        int index = event.getActionIndex();
        int id = event.getPointerId(index);
        if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN)
            touch.down(id, event.getX(index), event.getY(index), now);
        // The latest position includes the net travel of a batch.
        // An up event can carry the last part of a drag.
        for (int i = 0; i < event.getPointerCount(); i++)
            if (!canceled || i != index)
                touch.move(event.getPointerId(i), event.getX(i), event.getY(i));
        if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP)
            touch.up(id, canceled);
        if (touch.places[MOVE].owner >= 0 || touch.places[LOOK].owner >= 0)
            hints = false;
        send(now);
        if (action != MotionEvent.ACTION_MOVE || touch.places[MOVE].owner >= 0)
            invalidate();
        return true;
    }

    // Sends the current touch controls to the game and schedules the next sample if needed.
    // Button presses go through immediately. Each drag sample lasts about one game frame.
    // A nonzero previous marks the start of a pending sample.
    private void send(long now) {
        Bridge.pad(0, touch.snapshot(now));
        if (previous == 0 && touch.needsSample(now)) {
            previous = now;
            postDelayed(read, 33);
        }
    }

    private void sample() {
        long now = SystemClock.uptimeMillis();
        touch.sample((now - previous) / 1000f);
        previous = 0;
        send(now);
    }

    private static final int INK = 0xff142934, MINT = 0xff7de0ce, GOLD = 0xffffcd7a;

    private void disc(Canvas canvas, float x, float y, float r, int color, boolean pressed) {
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(pressed ? color : INK);
        paint.setAlpha(pressed ? 213 : 140);
        canvas.drawCircle(x, y, r, paint);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(.26f * unit);
        paint.setColor(color);
        paint.setAlpha(pressed ? 255 : 172);
        canvas.drawCircle(x, y, r, paint);
    }

    private void text(Canvas canvas, String label, float x, float y, float size, float width, int color) {
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(color);
        paint.setTextSize(size * unit);
        float measured = paint.measureText(label);
        if (measured > width)
            paint.setTextSize(paint.getTextSize() * width / measured);
        canvas.drawText(label, x, y - (paint.ascent() + paint.descent()) / 2, paint);
    }

    private void hint(Canvas canvas, Place p, int message) {
        float w = 10 * unit, h = 2.6f * unit;
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(INK);
        paint.setAlpha(170);
        canvas.drawRoundRect(p.x - w, p.y - h, p.x + w, p.y + h, h, h, paint);
        text(canvas, getResources().getString(message), p.x, p.y, 2.2f, 1.7f * w, MINT);
    }

    protected void onDraw(Canvas canvas) {
        if (unit == 0)
            return;
        for (int i = 0; i < MOVE; i++) {
            Place p = touch.places[i];
            boolean pressed = p.owner >= 0;
            int accent = i >= GRENADE ? GOLD : MINT;
            disc(canvas, p.x, p.y, p.radius - .3f * unit, accent, pressed);
            float width = 1.5f * p.radius;
            int color = pressed ? INK : Color.WHITE;
            String[] label = labels[i];
            if (label.length == 1) {
                text(canvas, label[0], p.x, p.y, i <= RIGHT ? 3.2f : 2.3f, width, color);
            } else {
                boolean face = i >= A && i <= Touch.Y;
                text(canvas, label[0], p.x, p.y - 1.1f * unit, face ? 3.6f : 2, width, pressed ? INK : accent);
                text(canvas, label[1], p.x, p.y + (face ? 1.7f : 1.2f) * unit, face ? 1.7f : 2.7f, width, color);
            }
        }
        Place stick = touch.places[MOVE];
        if (stick.owner >= 0) {
            float dx = stick.lastX - stick.x, dy = stick.lastY - stick.y;
            float scale = (float)Math.max(1, Math.hypot(dx, dy) / stick.radius);
            disc(canvas, stick.x, stick.y, stick.radius, MINT, false);
            disc(canvas, stick.x + dx / scale, stick.y + dy / scale, 3.5f * unit, MINT, true);
        }
        if (hints) {
            hint(canvas, stick, R.string.move);
            hint(canvas, touch.places[LOOK], R.string.look);
        }
    }
}
