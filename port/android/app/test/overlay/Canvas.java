// Record the circles, text and plain rectangles drawn by the touch controls. Count circles with the same center and
// radius once, so a disc and its ring count as one. Keep each rectangle's left, top, right and bottom edges.
// Ignore rounded rectangles.
package android.graphics;

import java.util.ArrayList;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Set;

public class Canvas {
    public final Set<List<Float>> discs = new LinkedHashSet<>();
    public final List<Integer> fills = new ArrayList<>();
    public final List<String> texts = new ArrayList<>();
    public final List<List<Float>> rectangles = new ArrayList<>();
    public void drawColor(int color) {}
    public void drawRect(float left, float top, float right, float bottom, Paint paint) {
        rectangles.add(List.of(left, top, right, bottom));
    }
    public void drawCircle(float x, float y, float radius, Paint paint) {
        discs.add(List.of(x, y, radius));
        if (paint.style == Paint.Style.FILL)
            fills.add(paint.color);
    }
    public void drawRoundRect(float left, float top, float right, float bottom, float rx, float ry, Paint paint) {}
    public void drawText(String text, float x, float y, Paint paint) { texts.add(text); }
}
