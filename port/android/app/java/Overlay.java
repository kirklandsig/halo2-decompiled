// Draw the touch controls and follow fingers on the UI thread.
// Start at onTouchEvent for the fingers, at arrange for the layout and at onDraw for the picture.
// Send button changes immediately and sample the accumulated drag on a timer.
// Start at onTouchEvent() for the fingers, at arrange() for the places and at onDraw() for the picture. enable() shows and
// hides the controls, and showForFinger() brings them back while a gamepad plays.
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
    private final Touch touch;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final String[][] labels;
    private final DisplayManager displays;
    private final Runnable read = this::sample;
    private static final int SAMPLE_MS = 33;    // about one of the game's frames
    private long sampleStart;       // when the sample that waits for its end began, or 0 when none does
    private int rotation;
    private boolean hints = true;   // The player has not moved or looked around in a level yet.
    private boolean mayLook;        // The player can look around now, by the game's own word.
    private boolean skipFinger;     // The next finger to come down presses nothing.
    private float unit;         // The pixels per layout unit of Touch, or 0 while there is no room for the controls.             // the pixels in a layout unit, or 0 while there is no room for the controls

    // Takes the player's camera speed, 1 for the usual one.
    Overlay(Context context, float cameraSpeed) {
        super(context);
        touch = new Touch(cameraSpeed);
        displays = context.getSystemService(DisplayManager.class);
        String[] controls = getResources().getStringArray(R.array.controls);
        labels = new String[controls.length][];
        for (int i = 0; i < controls.length; i++)
            labels[i] = controls[i].split("\n");
        paint.setTextAlign(Paint.Align.CENTER);
        paint.setTypeface(Typeface.DEFAULT_BOLD);
        setVisibility(INVISIBLE);
    }

    // Shows or hides the touch controls.
    // Android finds out at a layout which parts of the window have nothing over the game's picture, and may leave them out
    // when it shows the two together. A view that becomes visible brings no layout with it, so ask for one.
    // Otherwise the controls could be drawn and never seen.
    void enable(boolean on) {
        if (on == (getVisibility() == VISIBLE))
            return;
        setVisibility(on ? VISIBLE : INVISIBLE);
        requestLayout();
        reset();
    }

    // Shows the touch controls again because a finger is coming down. Call this before the view gets that finger's event.
    // The player could not see what lies under the finger, so it presses nothing. Every other finger presses as usual, even
    // while this one stays down.
    void showForFinger() {
        enable(true);
        skipFinger = true;
    }

    // Takes whether the player can look around in the game now. The hints that say where to drag are shown only then,
    // since they would cover the words of the game's menus.
    void setMayLook(boolean now) {
        if (mayLook == now)
            return;
        mayLook = now;
        if (hints)
            invalidate();
    }

    private void reset() {
        removeCallbacks(read);
        sampleStart = 0;
        skipFinger = false;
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

    // Return how far a button has to stay away from the edges to lie inside the screen's rounded corners.
    // A quarter circle meets its diagonal about 0.293 radii from either edge.
    private static float roundedCorner(WindowInsets insets) {
        float distance = 0;
        if (Build.VERSION.SDK_INT >= 31)
            for (int i = 0; i < 4; i++) {
                RoundedCorner c = insets.getRoundedCorner(i);
                if (c != null)
                    distance = Math.max(distance, .3f * c.getRadius());
            }
        return distance;
    }

    // Place the controls for the view's size, the safe edges, the game's counters and the screen's dots per inch.
    private void arrange(WindowInsets insets) {
        reset();
        // Thumbs start at the edges, where the system waits for its Back gesture.
        setSystemGestureExclusionRects(Collections.singletonList(new Rect(0, 0, getWidth(), getHeight())));
        DisplayMetrics metrics = getResources().getDisplayMetrics();
        float dpi = metrics.xdpi > 0 ? metrics.xdpi : metrics.densityDpi;
        float pixelsPerMm = dpi / 25.4f;
        Insets edges = Insets.NONE, camera = Insets.NONE;
        float corner = 0;
        if (insets != null) {
            edges = insets.getInsetsIgnoringVisibility(WindowInsets.Type.systemGestures()
                    | WindowInsets.Type.displayCutout() | WindowInsets.Type.systemBars());
            camera = insets.getInsetsIgnoringVisibility(WindowInsets.Type.displayCutout());
            corner = roundedCorner(insets);
        }
        // The picture leaves out the camera's strip (Play).
        float pictureWidth = getWidth() - camera.left - camera.right, pictureHeight = getHeight() - camera.top - camera.bottom;
        float wantedUnit = wantedUnit(pixelsPerMm, pictureHeight);
        // Every control stays at least 3 layout units away from each edge, also where the screen has no round corners.
        float margin = Math.max(corner, 3 * wantedUnit);
        // How far down the game's counters of grenades and ammunition reach: the controls begin below them.
        float countersBottom = camera.top + countersEnd(pictureWidth, pictureHeight);
        float left = Math.max(edges.left, margin);
        float top = Math.max(Math.max(edges.top, margin), countersBottom);
        float right = getWidth() - Math.max(edges.right, margin);
        float bottom = getHeight() - Math.max(edges.bottom, margin);
        unit = left < right && top < bottom ? touch.layout(left, top, right, bottom, wantedUnit, pixelsPerMm) : 0;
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
        if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) {
            if (!skipFinger)
                touch.down(id, event.getX(index), event.getY(index), now);
            skipFinger = false;
        }
        // The latest position includes the net travel of a batch.
        // An up event can carry the last part of a drag.
        for (int i = 0; i < event.getPointerCount(); i++)
            if (!canceled || i != index)
                touch.move(event.getPointerId(i), event.getX(i), event.getY(i));
        if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP)
            touch.up(id, canceled);
        // A finger beside the buttons of a menu has not shown that the player knows where to drag.
        if (hints && mayLook && (touch.places[MOVE].owner >= 0 || touch.places[LOOK].owner >= 0)) {
            hints = false;
            invalidate();
        }
        send(now);
        if (action != MotionEvent.ACTION_MOVE || touch.places[MOVE].owner >= 0)
            invalidate();
        return true;
    }

    // Sends the current touch controls to the game and schedules the next sample if needed.
    // Button presses go through immediately. A drag is sampled every SAMPLE_MS.
    private void send(long now) {
        Bridge.pad(0, touch.snapshot(now));
        if (sampleStart == 0 && touch.needsSample(now)) {
            sampleStart = now;
            postDelayed(read, SAMPLE_MS);
        }
    }

    private void sample() {
        long now = SystemClock.uptimeMillis();
        touch.sample((now - sampleStart) / 1000f);
        sampleStart = 0;
        send(now);
    }

    private static final int INK = 0xff142934, MINT = 0xff7de0ce, GOLD = 0xffffcd7a;

    // Draw a disc with a ring in its color, dark and half clear at rest and filled with the color while it is pressed.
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

    // Draw a label with its middle at x and y. The size is the height of its letters in layout units. They get smaller if
    // the label would be wider than the width, which is in pixels like x and y.
    // Draw a label with its middle at x and y. size is in layout units, and all other lengths are in pixels.
    // The label shrinks if it is wider than width.
    private void text(Canvas canvas, String label, float x, float y, float size, float width, int color) {
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(color);
        paint.setTextSize(size * unit);
        float measured = paint.measureText(label);
        if (measured > width)
            paint.setTextSize(paint.getTextSize() * width / measured);
        canvas.drawText(label, x, y - (paint.ascent() + paint.descent()) / 2, paint);
    }

    // Draw one of the two hints that say where to drag, over the middle of its place.
    private void hint(Canvas canvas, Place p, int message) {
        float w = 10 * unit, h = 2.6f * unit;
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(INK);
        paint.setAlpha(170);
        canvas.drawRoundRect(p.x - w, p.y - h, p.x + w, p.y + h, h, h, paint);
        text(canvas, getResources().getString(message), p.x, p.y, 2.2f, 1.7f * w, MINT);
    }

    // Draw the buttons with their labels, the stick while a thumb holds it, and in a level the hints until the player has
    // moved or looked around. A label of two lines has the larger letters on its second one, but A, B, X and Y have them
    // on the first.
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
            disc(canvas, touch.circleX, touch.circleY, stick.radius, MINT, false);
            disc(canvas, touch.circleX + dx / scale, touch.circleY + dy / scale, 3.5f * unit, MINT, true);
        }
        if (hints && mayLook) {
            hint(canvas, stick, R.string.move);
            hint(canvas, touch.places[LOOK], R.string.look);
        }
    }
}
