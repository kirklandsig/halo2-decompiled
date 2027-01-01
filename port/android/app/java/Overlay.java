// Show the touch controls over the game's picture and follow fingers on the UI thread.
// Send button changes immediately and sample the accumulated drag on a timer.
// Start at onTouchEvent() for the fingers, at arrange() for the places and at onDraw() for the picture. enable() shows and
// hides the controls, and showForFinger() brings them back while a gamepad plays.
package io.github.kirklandsig.halo2port;

import android.content.Context;
import android.graphics.Canvas;
import android.hardware.display.DisplayManager;
import android.os.Build;
import android.os.SystemClock;
import android.view.*;

import static io.github.kirklandsig.halo2port.Touch.*;

final class Overlay extends View implements DisplayManager.DisplayListener {
    private final Touch touch;
    private final TouchPicture picture;
    private final DisplayManager displays;
    private final Runnable read = this::sample;
    private static final int SAMPLE_MS = 33;    // about one of the game's frames
    private long sampleStart;       // when the sample that waits for its end began, or 0 when none does
    private int rotation;
    private boolean hints = true;   // The player has yet to touch Move or Look while free to look around.
    private boolean mayLook;        // The player can look around now, by the game's own word.
    private boolean skipFinger;     // The next finger to come down presses nothing.
    private TouchLayout.Area area;  // the part of the screen for the controls, or null while there is no room for them

    // Takes the player's camera speed, 1 for the usual one, and the player's layout of the controls.
    Overlay(Context context, float cameraSpeed, TouchLayout layout) {
        super(context);
        touch = new Touch(cameraSpeed, layout);
        picture = new TouchPicture(getResources());
        displays = context.getSystemService(DisplayManager.class);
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
        if (!now && touch.releaseHolds())
            send(SystemClock.uptimeMillis());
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

    // Place the controls for the view's size and what the system and the camera take from its edges.
    private void arrange(WindowInsets insets) {
        reset();
        area = TouchPicture.area(this, insets);
        if (area != null)
            touch.layOut(area);
    }

    public boolean onTouchEvent(MotionEvent event) {
        if (getVisibility() != VISIBLE || !hasWindowFocus() || area == null)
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
            // A film can hide the controls mid-gesture. Keep taking releases, but no new fingers.
            if (!skipFinger && getAlpha() != 0)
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
    // Button presses go through immediately. Sample the drag that turns the view about every SAMPLE_MS.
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

    // Draw the labeled buttons and the stick while a thumb holds it.
    // Show the hints only while the player can look around. Dismiss both when a touch event
    // leaves a finger holding Move or Look while the player can look around.
    protected void onDraw(Canvas canvas) {
        if (area == null)
            return;
        for (int i = 0; i < MOVE; i++)
            picture.button(canvas, i, touch.places[i]);
        Place stick = touch.places[MOVE];
        if (stick.owner >= 0) {
            float dx = stick.lastX - stick.x, dy = stick.lastY - stick.y;
            float scale = (float)Math.max(1, Math.hypot(dx, dy) / stick.radius);
            picture.disc(canvas, touch.circleX, touch.circleY, stick.radius, stick.unit, TouchPicture.MINT, false);
            picture.disc(canvas, touch.circleX + dx / scale, touch.circleY + dy / scale, 3.5f * stick.unit, stick.unit,
                    TouchPicture.MINT, true);
        }
        if (hints && mayLook) {
            picture.hint(canvas, stick, R.string.move, area.unit);
            picture.hint(canvas, touch.places[LOOK], R.string.look, area.unit);
        }
    }
}
