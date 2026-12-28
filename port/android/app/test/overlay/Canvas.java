// Keep each disc that is drawn, once each, as the x and y of its middle and its radius, and each text.
package android.graphics;

import java.util.ArrayList;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Set;

public class Canvas {
    public final Set<List<Float>> discs = new LinkedHashSet<>();
    public final List<String> texts = new ArrayList<>();
    public void drawCircle(float x, float y, float radius, Paint paint) { discs.add(List.of(x, y, radius)); }
    public void drawRoundRect(float left, float top, float right, float bottom, float rx, float ry, Paint paint) {}
    public void drawText(String text, float x, float y, Paint paint) { texts.add(text); }
}
