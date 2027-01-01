// Show the touch controls as they are in play, over a plain background with the picture's shape, and let a finger drag them.
// Start at onTouchEvent() for the finger and at onDraw() for the picture. ArrangePage has the keys that change the control
// which was touched last.
package io.github.kirklandsig.halo2port;

import android.content.Context;
import android.graphics.*;
import android.os.Build;
import android.view.*;

import static io.github.kirklandsig.halo2port.Touch.MOVE;

final class ArrangeView extends View {
    private static final int BARS = 0xff000000, PICTURE = 0xff33424b, COUNTER = 0xff52656f, RED = 0xffff5a4f;

    private final TouchPicture painter;
    private final PictureChoice shape;
    private final View keys;                // the page's keys and words, in the middle of the screen
    private final Runnable changed;         // tells the page of every change
    private TouchLayout layout;
    private TouchLayout.Area area;          // the part of the screen for the controls, or null while there is no room for them
    private Insets camera = Insets.NONE;
    private int marked = -1;                // the control that was touched last, or -1
    private int finger = -1;                // the ID of the finger that holds it, or -1
    private boolean dragging;               // That finger has moved far enough to take the control along.
    private int keysBefore;                 // whether the keys were shown before that drag, as a View's visibility
    private float startX, startY;           // where that finger came down
    private float grabbedX, grabbedY;       // where the control's middle was then
    private String before;                  // the layout as it was then

    // Build a view that lets the player edit layout over the chosen picture shape.
    // Hide the page's keys during a drag. Run changed after every change, including a change of the marked control.
    ArrangeView(Context context, TouchLayout layout, PictureChoice shape, View keys, Runnable changed) {
        super(context);
        this.layout = layout;
        this.shape = shape;
        this.keys = keys;
        this.changed = changed;
        painter = new TouchPicture(getResources());
    }

    TouchLayout layout() { return layout; }

    // Return the control that the keys change, by its number in Touch, or -1 before the first touch.
    int marked() { return marked; }

    // Return which controls overlap by more than one layout unit. Ignore hidden buttons.
    // A unit is about a millimeter on a phone and shrinks to fit small screens (TouchLayout.Area).
    boolean[] covered() {
        return area == null ? new boolean[MOVE + 1] : TouchLayout.covered(layout.spots(area), area);
    }

    // Make the marked control larger by a step, or smaller if steps is below zero.
    void resize(int steps) {
        if (marked >= 0 && area != null)
            layout.resize(marked, steps, area);
        show();
    }

    void resizeAll(int steps) {
        if (area != null)
            layout.resizeAll(steps, area);
        show();
    }

    void toggleButton() {
        layout.toggle(marked);
        show();
    }

    void toggleHold() {
        layout.setTapToHold(marked, !layout.tapToHold(marked));
        show();
    }

    void reset() {
        layout.reset();
        show();
    }

    private void show() {
        invalidate();
        changed.run();
    }

    public WindowInsets onApplyWindowInsets(WindowInsets insets) {
        arrange(insets);
        return insets;
    }

    protected void onSizeChanged(int width, int height, int oldWidth, int oldHeight) {
        arrange(getRootWindowInsets());
    }

    // Take the screen's new size or edges. A finger that is down lets go,
    // since its place belongs to the screen as it was before.
    private void arrange(WindowInsets insets) {
        letGo();
        area = TouchPicture.area(this, insets);
        camera = TouchPicture.camera(insets);
        show();
    }

    // Follow the first finger on a control. Return true for every event while the controls have room.
    // Other fingers can use the page's keys until the drag hides them.
    public boolean onTouchEvent(MotionEvent event) {
        if (area == null)
            return false;
        int action = event.getActionMasked(), index = event.getActionIndex();
        boolean canceled = action == MotionEvent.ACTION_CANCEL;
        if (Build.VERSION.SDK_INT >= 33)
            canceled |= (event.getFlags() & MotionEvent.FLAG_CANCELED) != 0;
        if (action == MotionEvent.ACTION_DOWN)
            letGo();
        if (finger < 0 && (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN))
            down(event.getPointerId(index), event.getX(index), event.getY(index));
        boolean lifts = action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL
                || action == MotionEvent.ACTION_POINTER_UP && event.getPointerId(index) == finger;
        if (canceled && lifts) {
            putBack();
        } else if (finger >= 0) {
            int dragIndex = event.findPointerIndex(finger);
            if (dragIndex >= 0)
                drag(event.getX(dragIndex), event.getY(dragIndex));
        }
        if (lifts)
            letGo();
        return true;
    }

    // Take hold of the control under a finger and mark it. A finger beside all of them shows or hides the page's keys, since
    // a control may lie under these.
    private void down(int id, float x, float y) {
        TouchLayout.Spot[] spots = layout.spots(area);
        int control = TouchLayout.buttonAt(spots, x, y, true);
        if (control < 0 && spots[MOVE].contains(x, y))
            control = MOVE;
        if (control < 0) {
            keys.setVisibility(keys.getVisibility() == VISIBLE ? INVISIBLE : VISIBLE);
            return;
        }
        marked = control;
        finger = id;
        startX = x;
        startY = y;
        grabbedX = spots[control].x;
        grabbedY = spots[control].y;
        before = layout.text();
        show();
    }

    // Take the control along and hide the keys so it can move under them. The layout limits where it can go.
    // A finger that only touches a control trembles a little. Dragging starts at one layout unit and uses the full movement.
    private void drag(float x, float y) {
        if (!dragging && Math.hypot(x - startX, y - startY) < area.unit)
            return;
        if (!dragging) {
            dragging = true;
            keysBefore = keys.getVisibility();
            keys.setVisibility(INVISIBLE);
        }
        layout.moveTo(marked, grabbedX + x - startX, grabbedY + y - startY, area);
        show();
    }

    // Undo the drag of a finger that Android has taken back, as it does with a palm or for its own Back gesture.
    private void putBack() {
        if (dragging)
            layout = TouchLayout.read(before);
        show();
    }

    private void letGo() {
        if (dragging)
            keys.setVisibility(keysBefore);
        finger = -1;
        dragging = false;
    }

    // Draw the picture's place between its black bars and the game's counters in it, then the controls. A ring in white is
    // round the marked one. Red rings show overlaps of more than one layout unit between visible controls.
    protected void onDraw(Canvas canvas) {
        canvas.drawColor(BARS);
        if (area == null)
            return;
        float unit = area.unit;
        drawShape(canvas, unit);
        TouchLayout.Spot[] spots = layout.spots(area);
        TouchLayout.Spot stick = spots[MOVE];
        painter.disc(canvas, stick.x, stick.y, stick.radius, stick.unit, TouchPicture.MINT, false);
        painter.hint(canvas, stick, R.string.move, unit);
        for (int i = 0; i < MOVE; i++)
            painter.drawButton(canvas, i, spots[i], i == marked);
        boolean[] covered = TouchLayout.covered(spots, area);
        for (int i = 0; i <= MOVE; i++)
            if (covered[i])
                painter.ring(canvas, spots[i].x, spots[i].y, spots[i].radius, .5f * unit, RED, 255);
        if (marked >= 0)
            painter.ring(canvas, spots[marked].x, spots[marked].y, spots[marked].radius + .6f * unit, .4f * unit,
                    Color.WHITE, 255);
    }

    private void drawShape(Canvas canvas, float unit) {
        float[] place = shape.place(getWidth() - camera.left - camera.right, getHeight() - camera.top - camera.bottom);
        float x = camera.left + place[0], y = camera.top + place[1], width = place[2], height = place[3];
        fill(canvas, PICTURE, x, y, x + width, y + height);
        for (float[] box : PictureChoice.COUNTERS) {
            float left = x + box[0] * width, top = y + box[1] * height;
            float right = x + box[2] * width, bottom = y + box[3] * height;
            fill(canvas, COUNTER, left, top, right, bottom);
            painter.text(canvas, getResources().getString(R.string.counter), (left + right) / 2, (top + bottom) / 2, 2.2f,
                    .9f * (right - left), unit, Color.WHITE);
        }
    }

    private void fill(Canvas canvas, int color, float left, float top, float right, float bottom) {
        painter.paint.setStyle(Paint.Style.FILL);
        painter.paint.setColor(color);
        canvas.drawRect(left, top, right, bottom, painter.paint);
    }
}
