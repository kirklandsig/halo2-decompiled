// Draw the touch controls, and find the part of the screen that is free for them. Play (Overlay) and the page that arranges
// the buttons (ArrangeView) both use it, so that the page shows every button as it is in play.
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

    // Return what the camera takes from each side of a full-screen window. The picture leaves these strips out (Play).
    static Insets camera(WindowInsets insets) {
        return insets == null ? Insets.NONE : insets.getInsetsIgnoringVisibility(WindowInsets.Type.displayCutout());
    }

    // Return the part of a full-screen view that is free for the controls, by the view's size, the safe edges, the game's
    // counters and the screen's dots per inch. Return null while there is no room, as in a view without a size.
    static TouchLayout.Area area(View view, WindowInsets insets) {
        // Thumbs start at the edges, where the system waits for its Back gesture.
        view.setSystemGestureExclusionRects(Collections.singletonList(new Rect(0, 0, view.getWidth(), view.getHeight())));
        DisplayMetrics metrics = view.getResources().getDisplayMetrics();
        float dpi = metrics.xdpi > 0 ? metrics.xdpi : metrics.densityDpi;
        float pixelsPerMm = dpi / 25.4f;
        Insets edges = Insets.NONE, camera = camera(insets);
        float corner = 0;
        if (insets != null) {
            edges = insets.getInsetsIgnoringVisibility(WindowInsets.Type.systemGestures()
                    | WindowInsets.Type.displayCutout() | WindowInsets.Type.systemBars());
            corner = roundedCorner(insets);
        }
        float pictureWidth = view.getWidth() - camera.left - camera.right;
        float pictureHeight = view.getHeight() - camera.top - camera.bottom;
        float wantedUnit = TouchLayout.wantedUnit(pixelsPerMm, pictureHeight);
        // The layout stays at least 3 layout units away from each edge, also where the screen has no round corners.
        // The moving stick can reach into this margin.
        float margin = Math.max(corner, 3 * wantedUnit);
        // How far down the game's counters of grenades and ammunition reach: the usual layout begins below them.
        float countersBottom = camera.top + TouchLayout.countersEnd(pictureWidth, pictureHeight);
        float left = Math.max(edges.left, margin);
        float highest = Math.max(edges.top, margin);
        float top = Math.max(highest, countersBottom);
        float right = view.getWidth() - Math.max(edges.right, margin);
        float bottom = view.getHeight() - Math.max(edges.bottom, margin);
        return left < right && top < bottom ?
                new TouchLayout.Area(left, highest, top, right, bottom, wantedUnit, pixelsPerMm) : null;
    }

    // Draw a disc with a ring in its color, dark and half clear at rest and filled with the color while it is pressed.
    // unit is the pixels per layout unit, as in every method here.
    void disc(Canvas canvas, float x, float y, float r, float unit, int color, boolean pressed) {
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(pressed ? color : INK);
        paint.setAlpha(pressed ? 213 : 140);
        canvas.drawCircle(x, y, r, paint);
        ring(canvas, x, y, r, .26f * unit, color, pressed ? 255 : 172);
    }

    // Draw a ring of this width, in pixels, and this alpha, up to 255.
    void ring(Canvas canvas, float x, float y, float r, float width, int color, int alpha) {
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(width);
        paint.setColor(color);
        paint.setAlpha(alpha);
        canvas.drawCircle(x, y, r, paint);
    }

    // Draw a label with its middle at x and y. size is the height of its letters in layout units. All other lengths are in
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
        float w = 10 * unit, h = 2.6f * unit;
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(INK);
        paint.setAlpha(170);
        canvas.drawRoundRect(spot.x - w, spot.y - h, spot.x + w, spot.y + h, h, h, paint);
        text(canvas, resources.getString(message), spot.x, spot.y, 2.2f, 1.7f * w, unit, MINT);
    }

    // Draw a button with its label. A label of two lines has the larger letters on its second one, but A, B, X and Y have
    // them on the first.
    void button(Canvas canvas, int control, TouchLayout.Spot spot, boolean pressed) {
        float unit = spot.unit;
        int accent = control >= GRENADE ? GOLD : MINT;
        disc(canvas, spot.x, spot.y, spot.radius - .3f * unit, unit, accent, pressed);
        float width = 1.5f * spot.radius;
        int color = pressed ? INK : Color.WHITE;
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
