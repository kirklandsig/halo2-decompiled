// Draw the touch controls, and find the part of the screen that is free for them. Play (Overlay) and the page that arranges
// the buttons (ArrangeView) both use it, so that the page shows the buttons in their places, even the hidden ones.
package io.github.kirklandsig.halo2port;

import android.content.res.Resources;
import android.graphics.*;
import android.os.Build;
import android.util.DisplayMetrics;
import android.view.*;
import java.util.Collections;

import static io.github.kirklandsig.halo2port.Touch.*;

final class TouchPicture {
    static final int INK = 0xff142934, MINT = 0xff7de0ce, GOLD = 0xffffcd7a;

    final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Resources resources;
    private final String[][] labels;

    // Hide the system bars in play and on the page that arranges the controls.
    // A swipe shows the bars temporarily.
    static void hideSystemBars(Window window) {
        WindowInsetsController bars = window.getInsetsController();
        bars.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
        bars.hide(WindowInsets.Type.systemBars());
    }

    TouchPicture(Resources resources) {
        this.resources = resources;
        String[] controls = resources.getStringArray(R.array.controls);
        labels = new String[controls.length][];
        for (int i = 0; i < controls.length; i++)
            labels[i] = controls[i].split("\n");
        paint.setTextAlign(Paint.Align.CENTER);
        paint.setTypeface(Typeface.DEFAULT_BOLD);
    }

    // Return the button labels on one line each for Settings and the arrangement page.
    static String[] singleLineLabels(Resources resources) {
        String[] labels = resources.getStringArray(R.array.controls);
        for (int i = 0; i < labels.length; i++)
            labels[i] = labels[i].replace('\n', ' ');
        return labels;
    }

    // Return the largest reported corner radius in pixels, or zero if none is available.
    // Using the largest keeps the same clearance after a half turn.
    private static float cornerRadius(WindowInsets insets) {
        float radius = 0;
        if (Build.VERSION.SDK_INT >= 31)
            for (int i = 0; i < 4; i++) {
                RoundedCorner c = insets.getRoundedCorner(i);
                if (c != null)
                    radius = Math.max(radius, c.getRadius());
            }
        return radius;
    }

    // Return what the camera takes from each side of a full-screen window. The picture leaves these strips out (Play).
    static Insets camera(WindowInsets insets) {
        return insets == null ? Insets.NONE : insets.getInsetsIgnoringVisibility(WindowInsets.Type.displayCutout());
    }

    private static TouchLayout.Bounds bounds(View view, Insets edges, float margin) {
        return new TouchLayout.Bounds(Math.max(edges.left, margin), Math.max(edges.top, margin),
                view.getWidth() - Math.max(edges.right, margin), view.getHeight() - Math.max(edges.bottom, margin));
    }

    // Return the part of a full-screen view that is free for the controls, by the view's size, the safe edges, the game's
    // counters and the screen's dots per inch. Return null while there is no room, as in a view without a size.
    // Also ask the system to keep its Back gesture out of the whole view.
    static TouchLayout.Area area(View view, WindowInsets insets) {
        // Thumbs start at the edges, where the system waits for its Back gesture.
        view.setSystemGestureExclusionRects(Collections.singletonList(new Rect(0, 0, view.getWidth(), view.getHeight())));
        DisplayMetrics metrics = view.getResources().getDisplayMetrics();
        float dpi = metrics.xdpi > 0 ? metrics.xdpi : metrics.densityDpi;
        float pixelsPerMm = dpi / 25.4f;
        Insets edges = Insets.NONE, gestures = Insets.NONE, camera = camera(insets);
        float corner = 0;
        if (insets != null) {
            int reserved = WindowInsets.Type.systemGestures() | WindowInsets.Type.displayCutout();
            gestures = insets.getInsetsIgnoringVisibility(reserved);
            edges = insets.getInsetsIgnoringVisibility(reserved | WindowInsets.Type.systemBars());
            corner = cornerRadius(insets);
        }
        float pictureWidth = view.getWidth() - camera.left - camera.right;
        float pictureHeight = view.getHeight() - camera.top - camera.bottom;
        float wantedUnit = TouchLayout.wantedUnit(pixelsPerMm, pictureHeight);
        // Android can take a swipe at the edge and still deliver a tap there. Free drags start outside that strip.
        // Moved buttons can reach into it. The usual layout still leaves room for hidden bars.
        TouchLayout.Bounds screen = new TouchLayout.Bounds(camera.left, camera.top,
                view.getWidth() - camera.right, view.getHeight() - camera.bottom, corner);
        // Keep the rectangular margins for drags and older saved places. A quarter circle meets
        // its diagonal about 0.293 radii from either edge.
        float margin = .3f * corner;
        TouchLayout.Bounds drags = bounds(view, gestures, margin);
        TouchLayout.Bounds margins = bounds(view, edges, Math.max(margin, 3 * wantedUnit));
        float countersBottom = camera.top + TouchLayout.countersEnd(pictureWidth, pictureHeight);
        float top = Math.max(margins.highest, countersBottom);
        if (margins.left >= margins.right || top >= margins.bottom)
            return null;
        TouchLayout.Area area = new TouchLayout.Area(margins, screen, drags, view.getWidth() / 2f, top, wantedUnit, pixelsPerMm);
        area.mayLook = Bridge::mayLook;
        area.twoWeapons = Bridge::twoWeapons;
        area.redraw = view::invalidate;
        return area;
    }

    // Draw a disc with a ring in its color, dark at rest (alpha 140) and filled with the color while pressed.
    // unit is the pixels per layout unit, as in every method here.
    void disc(Canvas canvas, float x, float y, float r, float unit, int color, boolean pressed) {
        disc(canvas, x, y, r, unit, color, pressed, false);
    }

    private void disc(Canvas canvas, float x, float y, float r, float unit, int color, boolean pressed, boolean faint) {
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(pressed ? color : INK);
        paint.setAlpha(faint ? 48 : pressed ? 213 : 140);
        canvas.drawCircle(x, y, r, paint);
        ring(canvas, x, y, r, .26f * unit, color, faint ? 65 : pressed ? 255 : 172);
    }

    // Draw a ring of this width, in pixels, and this alpha, up to 255.
    void ring(Canvas canvas, float x, float y, float r, float width, int color, int alpha) {
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(width);
        paint.setColor(color);
        paint.setAlpha(alpha);
        canvas.drawCircle(x, y, r, paint);
    }

    // Draw a label with its middle at x and y. size is the starting text size in layout units. All other lengths are in
    // pixels. The label shrinks if it is wider than width.
    void text(Canvas canvas, String label, float x, float y, float size, float width, float unit, int color) {
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(color);
        paint.setTextSize(size * unit);
        float measured = paint.measureText(label);
        if (measured > width)
            paint.setTextSize(paint.getTextSize() * width / measured);
        canvas.drawText(label, x, y - (paint.ascent() + paint.descent()) / 2, paint);
    }

    // Draw one of the two hints that say where to drag, over the middle of its place. message is a string resource.
    void hint(Canvas canvas, TouchLayout.Spot spot, int message, float unit) {
        float halfWidth = 10 * unit, halfHeight = 2.6f * unit;
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(INK);
        paint.setAlpha(170);
        canvas.drawRoundRect(spot.x - halfWidth, spot.y - halfHeight, spot.x + halfWidth, spot.y + halfHeight,
                halfHeight, halfHeight, paint);
        text(canvas, resources.getString(message), spot.x, spot.y, 2.2f, 1.7f * halfWidth, unit, MINT);
    }

    // In play, leave out hidden buttons altogether.
    void button(Canvas canvas, int control, Place spot) {
        if (!spot.hidden)
            drawButton(canvas, control, spot, spot.lit());
    }

    // The arrangement page draws every button. A hidden one's label and ring stay faint when marked.
    // Before fitting the lines to the button, the second has the larger size except on A, B, X and Y.
    void drawButton(Canvas canvas, int control, TouchLayout.Spot spot, boolean pressed) {
        float unit = spot.unit;
        int accent = control >= GRENADE ? GOLD : MINT;
        int color = pressed ? INK : Color.WHITE;
        if (spot.hidden) {
            pressed = false;
            color = 0x66ffffff;
            accent &= 0x66ffffff;
        }
        disc(canvas, spot.x, spot.y, spot.radius - .3f * unit, unit, accent, pressed, spot.hidden);
        float width = 1.5f * spot.radius;
        String[] label = labels[control];
        if (label.length == 1) {
            text(canvas, label[0], spot.x, spot.y, control <= RIGHT ? 3.2f : 2.3f, width, unit, color);
        } else {
            boolean face = control >= A && control <= Y;
            text(canvas, label[0], spot.x, spot.y - 1.1f * unit, face ? 3.6f : 2, width, unit, pressed ? INK : accent);
            text(canvas, label[1], spot.x, spot.y + (face ? 1.7f : 1.2f) * unit, face ? 1.7f : 2.7f, width, unit, color);
        }
    }
}
