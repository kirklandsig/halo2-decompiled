// A line of the page with the text that a player reads there.
package android.widget;

import android.view.View;

public class Button extends View {
    public String text;
    public void setText(CharSequence text) { this.text = text.toString(); }
}
