// Keep the brush's current style and color. Canvas records the fill color when the brush fills a circle.
// Every text measures 1 wide, so no label has to shrink.
package android.graphics;

public class Paint {
    public static final int ANTI_ALIAS_FLAG = 1;
    public enum Align { CENTER }
    public enum Style { FILL, STROKE }
    public Paint(int flags) {}
    public void setTextAlign(Align align) {}
    public Typeface setTypeface(Typeface face) { return face; }
    Style style;
    int color;
    public void setStyle(Style style) { this.style = style; }
    public void setColor(int color) { this.color = color; }
    public void setAlpha(int alpha) {}
    public void setStrokeWidth(float width) {}
    public void setTextSize(float size) {}
    public float getTextSize() { return 1; }
    public float measureText(String text) { return 1; }
    public float ascent() { return 0; }
    public float descent() { return 0; }
}
